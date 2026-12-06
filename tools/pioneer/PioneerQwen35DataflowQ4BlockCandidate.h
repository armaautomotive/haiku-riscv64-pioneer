/* SPDX-License-Identifier: MIT */
#ifndef PIONEER_QWEN35_DATAFLOW_Q4_BLOCK_CANDIDATE_H
#define PIONEER_QWEN35_DATAFLOW_Q4_BLOCK_CANDIDATE_H

#include "PioneerQ38BinaryScale.h"
#include "PioneerQwen35DataflowProgram.h"

#if !defined(PIONEER_QWEN35_Q4_BLOCK_INTEGER_CANDIDATE) \
 || !defined(PIONEER_QWEN35_TTSIM_UNPROFILED_COMPILE_ONLY)
#error Q4 block integer candidate is restricted to its unprofiled TTSim image
#endif

struct PioneerQwen35Q4BlockParameters {
	uint16_t d;
	uint16_t dmin;
	unsigned scale;
	unsigned minimum;
};

struct PioneerQwen35Q4BlockCandidateState {
	int32_t integerDot[16];
	int32_t integerMinimum[16];
	int32_t previousDot[16];
	int32_t previousSum;
	float outputAccumulator[16];
};

enum : unsigned { PioneerQwen35Q4BlockCandidateScratchAddress=0x89080 };
static_assert(PioneerQwen35Q4BlockCandidateScratchAddress
	==PioneerQwen35::DataflowQueueStateAddress+PioneerQwen35::DataflowQueueStateBytes+32
	&& (PioneerQwen35Q4BlockCandidateScratchAddress&63)==0
	&& PioneerQwen35Q4BlockCandidateScratchAddress
	+sizeof(PioneerQwen35Q4BlockCandidateState)<=PioneerQwen35::DataflowWeightBufferAddress,
	"aligned simulator candidate state must fit the unassigned per-core L1 gap");

static bool PioneerQwen35Q4BlockParametersAt(const uint8_t* tile,unsigned bytes,
	unsigned row,unsigned group,PioneerQwen35Q4BlockParameters& result)
{
	if (!tile || bytes!=16*144 || row>=16 || group>=8) return false;
	const unsigned s0=PioneerQ38PanelByte(tile,(4+group)*16+row);
	const unsigned s1=PioneerQ38PanelByte(tile,(8+group)*16+row);
	unsigned scale,minimum;
	if (group<4) {
		scale=s0&63;
		minimum=s1&63;
	} else {
		scale=(s1&15)|((PioneerQ38PanelByte(tile,group*16+row)>>6)<<4);
		minimum=(s1>>4)|((s0>>6)<<4);
	}
	const uint16_t d=uint16_t(PioneerQ38PanelByte(tile,row)
		|(PioneerQ38PanelByte(tile,16+row)<<8));
	const uint16_t dmin=uint16_t(PioneerQ38PanelByte(tile,32+row)
		|(PioneerQ38PanelByte(tile,48+row)<<8));
	if (scale>63 || minimum>63 || ((d>>10)&31)==31 || ((dmin>>10)&31)==31)
		return false;
	result={d,dmin,scale,minimum};
	return true;
}

#endif
