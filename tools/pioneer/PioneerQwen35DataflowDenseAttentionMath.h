/* SPDX-License-Identifier: MIT */
#ifndef PIONEER_QWEN35_DATAFLOW_DENSE_ATTENTION_MATH_H
#define PIONEER_QWEN35_DATAFLOW_DENSE_ATTENTION_MATH_H

#include "PioneerQwen35DataflowRms.h"
#include "PioneerGraphFma.h"

namespace PioneerQwen35 {

inline bool DataflowDenseFinite(float value)
{
	return (PioneerAttentionBits(value)&0x7f800000U)!=0x7f800000U;
}

inline bool DataflowDenseRoundedMean(const DataflowRmsSum& sum,float& mean)
{
	if (!(sum.high|sum.low)) {
		mean=0;
		return true;
	}
	uint32_t mantissa=(sum.high<<3)|(sum.low>>29);
	const uint32_t tail=sum.low&0x1fffffffU;
	int exponent=sum.exponent-8;
	if (tail>0x10000000U || (tail==0x10000000U && (mantissa&1))) mantissa++;
	if (mantissa==0x01000000U) { mantissa>>=1; exponent++; }
	if (exponent>127) return false;
	mean=exponent< -126?0.0f:PioneerAttentionFloat(
		(uint32_t(exponent+127)<<23)|(mantissa&0x7fffffU));
	return true;
}

// Device-side Q/K RMS for one dense head; it matches the pinned 256-wide
// operator's rounded-square sum and output multiply order.
inline bool DataflowDenseNormalize(const float* input,const float* weight,
	float* output)
{
	if (!input || !weight || !output) return false;
	DataflowRmsSum sum;
	for (unsigned lane=0;lane<DenseHeadWidth;lane++) {
		if (!DataflowRmsDomain(input[lane]) || !DataflowRmsDomain(weight[lane])
			|| !sum.Add(PioneerQ38PrepareFlush(input[lane]*input[lane]))) return false;
	}
	float mean=0;
	if (!DataflowDenseRoundedMean(sum,mean)) return false;
	const float denominator=PioneerGraphSqrtPositive(mean+1e-6f);
	if (!(denominator>0) || !DataflowDenseFinite(denominator)) return false;
	const float scale=PioneerGraphDividePositive(1.0f,denominator);
	if (!(scale>0) || !DataflowRmsDomain(scale)) return false;
	for (unsigned lane=0;lane<DenseHeadWidth;lane++) {
		const float value=(input[lane]*scale)*weight[lane];
		if (!DataflowDenseFinite(value)) return false;
		output[lane]=value;
	}
	return true;
}

inline bool DataflowDenseRotate(float* head,const float* rope)
{
	if (!head || !rope) return false;
	for (unsigned pair=0;pair<Rotary/2;pair++) {
		const float a=head[pair],b=head[pair+Rotary/2];
		const float cosine=rope[2*pair],sine=rope[2*pair+1];
		head[pair]=PioneerGraphFma(a,cosine,-b*sine);
		head[pair+Rotary/2]=PioneerGraphFma(a,sine,b*cosine);
	}
	for (unsigned lane=0;lane<Rotary;lane++)
		if (!DataflowDenseFinite(head[lane])) return false;
	return true;
}

inline bool DataflowDensePackHead(const float* head,uint32_t* packed)
{
	if (!head || !packed) return false;
	for (unsigned pair=0;pair<DenseHeadWidth/2;pair++) {
		const unsigned low=PioneerAttentionToHalf(head[pair*2]);
		const unsigned high=PioneerAttentionToHalf(head[pair*2+1]);
		if ((low&0x7c00U)==0x7c00U || (high&0x7c00U)==0x7c00U)
			return false;
		packed[pair]=low|(high<<16);
	}
	return true;
}

inline float DataflowDenseUnpackLane(const uint32_t* packed,unsigned lane)
{
	return PioneerAttentionHalf(uint16_t(packed[lane/2]>>((lane&1)*16)));
}

// Match the pinned CPU's native-F16 QK reduction: four eight-lane half
// accumulators, eight 32-value blocks, half-rounded FMA and pairwise half
// reduction before the final float reduction. A scalar float sum changes
// attention scores enough to perturb the two-position warm context.
#if defined(PIONEER_QWEN35_EXTERNAL_FLASH_QK_SCORE)
float DataflowFlashQkScore(const float* query,const uint32_t* key);
#else
#if defined(PIONEER_QWEN35_FLASH_QK_SCORE_IMPLEMENTATION)
float DataflowFlashQkScore(const float* query,const uint32_t* key)
#else
inline float DataflowFlashQkScore(const float* query,const uint32_t* key)
#endif
{
	float accumulators[4][8]{};
	for (unsigned base=0;base<DenseHeadWidth;base+=32)
		for (unsigned group=0;group<4;group++)
			for (unsigned lane=0;lane<8;lane++) {
				const unsigned index=base+group*8+lane;
				const float q=PioneerAttentionHalf(PioneerAttentionToHalf(query[index]));
				const float k=DataflowDenseUnpackLane(key,index);
				accumulators[group][lane]=PioneerAttentionHalf(PioneerAttentionToHalf(
					PioneerGraphFma(q,k,accumulators[group][lane])));
			}
	for (unsigned lane=0;lane<8;lane++) {
		accumulators[0][lane]=PioneerAttentionHalf(PioneerAttentionToHalf(
			accumulators[0][lane]+accumulators[2][lane]));
		accumulators[1][lane]=PioneerAttentionHalf(PioneerAttentionToHalf(
			accumulators[1][lane]+accumulators[3][lane]));
		accumulators[0][lane]=PioneerAttentionHalf(PioneerAttentionToHalf(
			accumulators[0][lane]+accumulators[1][lane]));
	}
	const float t0=accumulators[0][0]+accumulators[0][4];
	const float t1=accumulators[0][1]+accumulators[0][5];
	const float t2=accumulators[0][2]+accumulators[0][6];
	const float t3=accumulators[0][3]+accumulators[0][7];
	return ((t0+t1)+(t2+t3))*0.0625f;
}
#endif

struct DataflowDenseAttentionRow {
	float* sums;
	float maximum=0,denominator=0;
	bool f16Accumulator=false;

	bool AddSlice(const float* query,const uint32_t* key,const uint32_t* value,
		unsigned first,unsigned count)
	{
		if (!sums || !query || !key || !value || !count
			|| first>=DenseHeadWidth || count>DenseHeadWidth-first) return false;
		const float score=DataflowFlashQkScore(query,key);
		if (!DataflowDenseFinite(score)) return false;
		float old=0,current=1;
		if (denominator==0)
			maximum=score;
		else if (score>maximum) {
			old=PioneerQ38PrepareNegativeExp(maximum-score);
			maximum=score;
		} else {
			old=1;
			current=PioneerQ38PrepareNegativeExp(score-maximum);
		}
		const float oldFactor=f16Accumulator
			?PioneerAttentionHalf(PioneerAttentionToHalf(old)):old;
		const float currentFactor=f16Accumulator
			?PioneerAttentionHalf(PioneerAttentionToHalf(current)):current;
		for (unsigned lane=first;lane<first+count;lane++) {
			const float element=DataflowDenseUnpackLane(value,lane);
			if (!DataflowDenseFinite(element)) return false;
			float scaled=denominator==0?0.0f:oldFactor*sums[lane];
			if (f16Accumulator)
				scaled=PioneerAttentionHalf(PioneerAttentionToHalf(scaled));
			// llama.cpp's F16 path calls ggml_vec_mad_f16, whose ARM
			// implementation performs a fused half-precision multiply-add.
			const float updated=PioneerGraphFma(currentFactor,element,scaled);
			sums[lane]=f16Accumulator
				?PioneerAttentionHalf(PioneerAttentionToHalf(updated)):updated;
		}
		denominator=old*denominator+current;
		return denominator>0 && DataflowDenseFinite(denominator);
	}

	bool Add(const float* query,const uint32_t* key,const uint32_t* value)
	{
		return AddSlice(query,key,value,0,DenseHeadWidth);
	}

	bool FinishSlice(const float* gate,unsigned first,unsigned count)
	{
		if (!sums || !gate || !(denominator>0)
			|| !DataflowDenseFinite(denominator) || !count
			|| first>=DenseHeadWidth || count>DenseHeadWidth-first) return false;
		for (unsigned lane=first;lane<first+count;lane++)
			if (!DataflowDenseFinite(gate[lane])) return false;
		const float inverse=PioneerGraphDividePositive(1.0f,denominator);
		for (unsigned lane=first;lane<first+count;lane++) {
			const float magnitude=PioneerAttentionFloat(
				PioneerAttentionBits(gate[lane])&0x7fffffffU);
			const float exponential=PioneerQ38PrepareNegativeExp(-magnitude);
			const float sigmoid=PioneerGraphDividePositive(
				gate[lane]>=0?1.0f:exponential,1.0f+exponential);
			sums[lane]=(sums[lane]*inverse)*sigmoid;
			if (!DataflowDenseFinite(sums[lane])) return false;
		}
		return true;
	}

	bool Finish(const float* gate)
	{
		return FinishSlice(gate,0,DenseHeadWidth);
	}
};

} // namespace PioneerQwen35

#endif
