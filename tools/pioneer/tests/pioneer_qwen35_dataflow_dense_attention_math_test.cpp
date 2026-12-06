/* SPDX-License-Identifier: MIT */
#define PIONEER_Q35_OPERATOR_TEST
#define PIONEER_QWEN35_FLASH_DECODE_COMPILE_ONLY
#define PIONEER_QWEN35_RECOVERY_COMPILE_ONLY
#include "../PioneerQwen35Operators.h"
#include "../PioneerQwen35DataflowDenseAttentionMath.h"
#include "../PioneerQwen35DataflowDenseAttentionPartial.h"

#include <assert.h>
#include <cmath>
#include <cstring>

using namespace PioneerQwen35;

static float Sample(unsigned index,unsigned salt)
{
	const int centered=int((index*17+salt*11)%97)-48;
	return float(centered)*0.0007f;
}

static float CpuFlashHalf(float value)
{
	return PioneerAttentionHalf(PioneerAttentionToHalf(value));
}

static void CpuFlashF16Reference(float* sums,const float* query,
	const uint32_t* key,const uint32_t* value,float& maximum,float& denominator)
{
	float accumulators[4][8]{};
	for (unsigned base=0;base<DenseHeadWidth;base+=32)
		for (unsigned group=0;group<4;group++)
			for (unsigned lane=0;lane<8;lane++) {
				const unsigned index=base+group*8+lane;
				accumulators[group][lane]=CpuFlashHalf(std::fma(
					CpuFlashHalf(query[index]),DataflowDenseUnpackLane(key,index),
					accumulators[group][lane]));
			}
	for (unsigned lane=0;lane<8;lane++) {
		accumulators[0][lane]=CpuFlashHalf(accumulators[0][lane]
			+accumulators[2][lane]);
		accumulators[1][lane]=CpuFlashHalf(accumulators[1][lane]
			+accumulators[3][lane]);
		accumulators[0][lane]=CpuFlashHalf(accumulators[0][lane]
			+accumulators[1][lane]);
	}
	const float t0=accumulators[0][0]+accumulators[0][4];
	const float t1=accumulators[0][1]+accumulators[0][5];
	const float t2=accumulators[0][2]+accumulators[0][6];
	const float t3=accumulators[0][3]+accumulators[0][7];
	const float score=((t0+t1)+(t2+t3))*0.0625f;
	float old=0,current=1;
	if (denominator==0) maximum=score;
	else if (score>maximum) {
		old=std::exp(maximum-score);
		maximum=score;
	} else {
		old=1;
		current=std::exp(score-maximum);
	}
	for (unsigned lane=0;lane<DenseHeadWidth;lane++) {
		const float oldHalf=CpuFlashHalf(old);
		const float currentHalf=CpuFlashHalf(current);
		const float scaled=denominator==0?0.0f:CpuFlashHalf(oldHalf*sums[lane]);
		sums[lane]=CpuFlashHalf(std::fma(currentHalf,
			DataflowDenseUnpackLane(value,lane),scaled));
	}
	denominator=old*denominator+current;
}

int main()
{
	float input[DenseHeadWidth],weight[DenseHeadWidth];
	float expected[DenseHeadWidth],actual[DenseHeadWidth];
	for (unsigned lane=0;lane<DenseHeadWidth;lane++) {
		input[lane]=Sample(lane,1);
		weight[lane]=0.7f+float(lane%29)*0.003f;
	}
	assert(Rms<DenseHeadWidth>(input,weight,expected));
	assert(DataflowDenseNormalize(input,weight,actual));
	assert(!std::memcmp(expected,actual,sizeof(actual)));

	float expectedRope[Rotary],actualRope[Rotary];
	for (unsigned lane=0;lane<DenseHeadWidth;lane++)
		expected[lane]=actual[lane]=Sample(lane,2);
	for (unsigned lane=0;lane<Rotary;lane++)
		expectedRope[lane]=float(int(lane%13)-6)*0.025f;
	std::memcpy(actualRope,expectedRope,sizeof(actualRope));
	assert(Rotate(expected,expectedRope));
	assert(DataflowDenseRotate(actual,actualRope));
	assert(!std::memcmp(expected,actual,sizeof(actual)));

	uint32_t expectedPacked[DenseHeadWidth/2],actualPacked[DenseHeadWidth/2];
	assert(PackHead(expected,expectedPacked));
	assert(DataflowDensePackHead(actual,actualPacked));
	assert(!std::memcmp(expectedPacked,actualPacked,sizeof(actualPacked)));
	for (unsigned lane=0;lane<DenseHeadWidth;lane++)
		assert(DataflowDenseUnpackLane(actualPacked,lane)==UnpackLane(expectedPacked,lane));

	float expectedSums[DenseHeadWidth]{},actualSums[DenseHeadWidth]{};
	DataflowDenseAttentionRow candidate{actualSums,0,0,true};
	float maximum=0,denominator=0;
	float queries[3][DenseHeadWidth],values[3][DenseHeadWidth];
	uint32_t keys[3][DenseHeadWidth/2],vals[3][DenseHeadWidth/2];
	for (unsigned at=0;at<3;at++) {
		for (unsigned lane=0;lane<DenseHeadWidth;lane++) {
			queries[at][lane]=Sample(lane,3);
			values[at][lane]=Sample(lane,at+4);
		}
		assert(PackHead(queries[at],keys[at]));
		assert(PackHead(values[at],vals[at]));
		CpuFlashF16Reference(expectedSums,queries[at],keys[at],vals[at],maximum,denominator);
		assert(candidate.Add(queries[at],keys[at],vals[at]));
	}
	float gate[DenseHeadWidth];
	for (unsigned lane=0;lane<DenseHeadWidth;lane++) gate[lane]=Sample(lane,8);
	const float inverse=PioneerGraphDividePositive(1.0f,denominator);
	for (unsigned lane=0;lane<DenseHeadWidth;lane++)
		expectedSums[lane]=(expectedSums[lane]*inverse)*Sigmoid(gate[lane]);
	assert(candidate.Finish(gate));
	assert(!std::memcmp(expectedSums,actualSums,sizeof(actualSums)));

	// The production position-one hybrid path computes each token in a
	// separate worker, then merges the two F16 partials in token order.
	float expectedTwoToken[DenseHeadWidth]{},firstPartial[DenseHeadWidth]{},
		secondPartial[DenseHeadWidth]{};
	float expectedMaximum=0,expectedDenominator=0;
	DataflowDenseAttentionRow firstRow{firstPartial,0,0,true};
	DataflowDenseAttentionRow secondRow{secondPartial,0,0,true};
	assert(firstRow.Add(queries[0],keys[0],vals[0]));
	assert(secondRow.Add(queries[1],keys[1],vals[1]));
	CpuFlashF16Reference(expectedTwoToken,queries[0],keys[0],vals[0],
		expectedMaximum,expectedDenominator);
	CpuFlashF16Reference(expectedTwoToken,queries[1],keys[1],vals[1],
		expectedMaximum,expectedDenominator);
	assert(DataflowFlashMergeTwoTokenF16(firstRow,secondRow));
	assert(!std::memcmp(expectedTwoToken,firstPartial,sizeof(firstPartial)));
	assert(firstRow.maximum==expectedMaximum);
	assert(firstRow.denominator==expectedDenominator);
	return 0;
}
