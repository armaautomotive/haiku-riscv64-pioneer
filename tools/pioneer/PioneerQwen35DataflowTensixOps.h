/* SPDX-License-Identifier: MIT */
#ifndef PIONEER_QWEN35_DATAFLOW_TENSIX_OPS_H
#define PIONEER_QWEN35_DATAFLOW_TENSIX_OPS_H

#include "PioneerQ38SfpuAccumulator.h"
#include "PioneerQ38VectorDstInit.h"
#include "PioneerQwen35DataflowAffine.h"
#include "PioneerQwen35DataflowKernels.h"
#include "PioneerQwen35DataflowVectorUnpack.h"
#include "PioneerQwen35DataflowTensixInit.h"
#include "PioneerQwen35DataflowTensixPhases.h"
#include "PioneerQwen35DataflowActivationSums.h"
#include "PioneerQ38ProjectionInput.h"
#ifdef PIONEER_QWEN35_Q4_BLOCK_INTEGER_CANDIDATE
#include "PioneerQwen35DataflowQ4BlockCandidate.h"
#endif
#ifdef PIONEER_QWEN35_QUEUED_COMPUTE
#include "PioneerQwen35DataflowQueuedInput.h"
#endif
#ifdef PIONEER_QWEN35_DEVICE_DISPATCH
#include "PioneerQwen35DataflowGraphTrace.h"
#endif

namespace PioneerQwen35 {

// Bounded command emitter for the rewrite's compute role. A failed config
// readback or Tensix drain latches failure; every later op becomes a no-op so
// the role can publish its queue error and return to the owner.
class DataflowBlackholeTensixEmitter {
	bool fGood=true;

	static volatile uint32_t* Words(uint32_t address)
	{
		return reinterpret_cast<volatile uint32_t*>(static_cast<uintptr_t>(address));
	}

	static void Fence()
	{
		asm volatile("fence rw,rw" ::: "memory");
	}

public:
	void Op(uint32_t instruction)
	{
		if (fGood) *Words(0xffe40000)=instruction;
	}

	void Config(unsigned index,uint32_t value)
	{
		if (!fGood) return;
		if (index>=224) { fGood=false; return; }
		volatile uint32_t* target=Words(0xffef0000+index*4);
		*target=value;
		if (*target!=value) fGood=false;
	}

	void Drain()
	{
		if (!fGood) return;
		volatile uint32_t* ack=Words(0xffe000fc);
		*ack=0; (void)*ack; Fence();
		Op(0xa2101816); Op(0x4500017e);
		for (unsigned attempt=0;attempt<1000000;attempt++) {
			if (*ack) { Fence(); return; }
		}
		fGood=false;
	}

	bool Good() const { return fGood; }
};

class DataflowBlackholeTensixOps {
	enum : unsigned {
		TensixDstInitSource=0xa0000,
		TensixDstInitSourceBytes=0x400,
		TensixActivationPanel=DataflowTensixSourceBTile,
		TensixDotReadback=0xffbd8800,
		TensixOutputReadback=0xffbd9b00
	};

	const DataflowCoreInvocation* fProgram=nullptr;
	DataflowBlackholeTensixEmitter fEmitter;
	bool fBound=false,fSetup=false,fOutputActive=false,fSharedActivationSums=false;
	unsigned fNextBlock=0;
#ifdef PIONEER_QWEN35_Q4_BLOCK_INTEGER_CANDIDATE
	static PioneerQwen35Q4BlockCandidateState* Q4CandidateState()
	{
		return reinterpret_cast<PioneerQwen35Q4BlockCandidateState*>(
			static_cast<uintptr_t>(PioneerQwen35Q4BlockCandidateScratchAddress));
	}

	bool UseQ4Candidate() const
	{
		return fProgram && fProgram->type==12
			&& !(fProgram->inputs==2560 && fProgram->outputRows==9216);
	}
#endif

	static volatile uint32_t* Words(uint32_t address)
	{
		return reinterpret_cast<volatile uint32_t*>(static_cast<uintptr_t>(address));
	}

	static void Fence()
	{
		asm volatile("fence rw,rw" ::: "memory");
	}

	bool Setup()
	{
		fEmitter.Op(0xb2000000); fEmitter.Drain();
		for (unsigned i=1;i<68;i++) fEmitter.Op(0xb2000000|(i<<16));
		fEmitter.Op(0xb2020001); fEmitter.Op(0xb2030001);
		fEmitter.Op(0xb2050004); fEmitter.Drain();
		static const uint8_t indices[]={0,1,2,3,6,7,220,20,24,28,50,56,59,
			64,65,72,73,76,84,86,112,113,120,121,124};
		static const uint32_t values[]={0x4231,0xa0220000,0,0x10000,0,0,0,0,
			0xffff,0x100,0x100,0x100000,0x100,0x100011,16,1,3,0x7070,
			0x400040,0x100010,0x100011,8,1,3,0x7091};
		static_assert(sizeof(indices)==sizeof(values)/sizeof(values[0]),
			"one exact setup value for each Tensix config register");
		for (unsigned i=0;i<sizeof(indices);i++)
			fEmitter.Config(indices[i],values[i]);
		fEmitter.Op(0x5e23fc00); fEmitter.Op(0x5e41fc00);
		fEmitter.Drain();
		DataflowTensixInitializeSourceWindows(Words(DataflowTensixSourceAHeader),
			Words(DataflowTensixSourceBHeader),
			Words(TensixActivationPanel));
		DataflowL1StoresVisible(Words(TensixActivationPanel)+63);
		// This range is reserved outside the role queues, stream staging and
		// program. Initialize it once per projection; every output group can
		// reuse it until the compute role returns to the coordinator.
		static_assert(unsigned(TensixDstInitSource)>=unsigned(DataflowLocalBufferEnd)
			&& TensixDstInitSource+TensixDstInitSourceBytes==0xa0400
			&& TensixDstInitSource+TensixDstInitSourceBytes<=DataflowProgramAddress,
			"destination-init source must not overlap mutable dataflow regions");
		for (unsigned word=0;word<TensixDstInitSourceBytes/4;word++)
			Words(TensixDstInitSource)[word]=0;
		DataflowL1StoresVisible(Words(TensixDstInitSource)+TensixDstInitSourceBytes/4-1);
		// Match the qualified startup state before defining the Dst rows.
		fEmitter.Op(0x10180000); fEmitter.Drain();
		return fEmitter.Good();
	}

	bool InitOutputAccumulator()
	{
		// Setup initializes the reserved source once; the unpack operation
		// reads it with AllDatumsAreZero and does not modify the source.
		PioneerQ38VectorDstInit(fEmitter,false,true,true);
		return fEmitter.Good();
	}

#ifdef PIONEER_QWEN35_DEVICE_DISPATCH
	bool TraceFirstProjection(unsigned block,unsigned panel) const
	{
		const auto* progress=Words(DataflowGraphProgressAddress);
		return fProgram && fProgram->core==0 && !block && !panel
			&& DataflowLoadAcquire(*progress)==DataflowGraphProgressWord(3,DataflowGraphProgressExecute);
	}
	__attribute__((noinline)) void TraceProjection(unsigned slot,const volatile uint32_t* values) const
	{
		auto* record=Words(DataflowGraphTraceAddress
			+slot*sizeof(DataflowGraphTraceRecord));
		DataflowGraphTracePendingSample(record,values);
	}
#endif

	bool MatrixPanel(unsigned type)
	{
		fEmitter.Op(0x3700000f);
		fEmitter.Op(0x10080004); fEmitter.Op(0x10080005);
		fEmitter.Drain();
		fEmitter.Op(0x5160000a); fEmitter.Op(0x5460000f);
		fEmitter.Op(0x428000c1); fEmitter.Drain();
		DataflowTensixPhases(fEmitter,type);
		return fEmitter.Good();
	}

	bool LoadAffine(unsigned type,const uint8_t* weightPage,unsigned bytes,
		unsigned panel)
	{
		auto* metadata=reinterpret_cast<PioneerQ38Panel*>(
			static_cast<uintptr_t>(DataflowAffinePanelScratchAddress));
		if (!PioneerQwen35DataflowAffineOnly(type,weightPage,bytes,panel,
			metadata)) return false;
		DataflowL1StoresVisible(Words(DataflowAffineMinimumAddress)+15);
		return true;
	}

#ifdef PIONEER_QWEN35_Q4_BLOCK_INTEGER_CANDIDATE
	static float Binary32(uint32_t bits)
	{
		union { uint32_t u; float f; } value={bits};
		return value.f;
	}
	static uint32_t FloatBits(float bits)
	{
		union { uint32_t u; float f; } value;
		value.f=bits;
		return value.u;
	}

	__attribute__((noinline)) bool FinishQ4Block(
		const uint8_t* weightPage,unsigned weightBytes,uint32_t activationScale)
	{
		const unsigned scaleMagnitude=activationScale&0x7fffffff;
		if (scaleMagnitude && (scaleMagnitude<0x2f800000
			|| scaleMagnitude>0x47800000)) return false;
		const float inputScale=Binary32(activationScale);
		auto* state=Q4CandidateState();
		for (unsigned row=0;row<16;row++) {
			PioneerQwen35Q4BlockParameters p{};
			if (!PioneerQwen35Q4BlockParametersAt(weightPage,weightBytes,row,0,p))
				return false;
			uint32_t dBits=0,dminBits=0;
			if (!PioneerQ38BinaryScale(p.d,1,dBits)
				|| !PioneerQ38BinaryScale(p.dmin,1,dminBits)) return false;
			volatile float weightScale=Binary32(dBits)*inputScale;
			volatile float minimumScale=-Binary32(dminBits)*inputScale;
			volatile float dotTerm=weightScale*float(state->integerDot[row]);
			volatile float minimumTerm=minimumScale*float(state->integerMinimum[row]);
			volatile float blockTerm=dotTerm+minimumTerm;
			volatile float output=state->outputAccumulator[row]+blockTerm;
			union { float f; uint32_t u; } outputBits={output};
			if ((outputBits.u&0x7f800000)==0x7f800000)
				return false;
			state->outputAccumulator[row]=output;
		}
		return true;
	}
#endif

	bool LoadActivationPanel(unsigned type,unsigned block,unsigned panel,
		const PioneerQ38ProjectionInput& input,uint32_t& scale,int& sum)
	{
		const unsigned wordBase=type==8?(block%8)*16+panel*8:panel*8;
		const unsigned scaleIndex=type==8?block%8:0;
		if (wordBase>128-8 || scaleIndex>=16) return false;
		volatile uint32_t* destination=Words(TensixActivationPanel);
		sum=fSharedActivationSums?DataflowActivationSum(
			reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(DataflowActivationCacheAddress)),
			type,block,panel):0;
		for (unsigned word=0;word<8;word++) {
			const uint32_t value=input.operand[wordBase+word];
			destination[word]=value;
			if (!fSharedActivationSums) for (unsigned lane=0;lane<2;lane++) {
				const uint16_t encoded=uint16_t(value>>(lane*16));
				if (!PioneerInt8OperandValid(encoded)) return false;
				const int magnitude=int(encoded&1023);
				sum+=(encoded&0x8000)?-magnitude:magnitude;
			}
		}
		DataflowL1StoresVisible(destination+7);
		scale=input.scale[scaleIndex];
		return sum>=-2048 && sum<=2048;
	}

public:
	enum { TensixMatrixEngine=1 };

	// Only the shared reader publishes a validated sidecar before ready.
	void UseSharedActivationSums() { if (!fBound) fSharedActivationSums=true; }

	bool Bind(const DataflowCoreInvocation& program)
	{
		if (fBound || !program.Valid()) return false;
		fProgram=&program; fBound=true;
		return true;
	}

	// The graph linker places this helper in the saved dispatch image.
	__attribute__((noinline)) bool TensixBeginOutput(unsigned type)
	{
		if (!fBound || !fProgram || fOutputActive || type!=fProgram->type
			|| !fEmitter.Good()) return false;
		if (!fSetup) {
			if (!Setup()) return false;
			DataflowTensixPhaseSetup(fEmitter,type);
			if (!fEmitter.Good()) return false;
			fSetup=true;
		}
		if (!InitOutputAccumulator()) return false;
		fNextBlock=0;
#ifdef PIONEER_QWEN35_Q4_BLOCK_INTEGER_CANDIDATE
		auto* state=Q4CandidateState();
		for (unsigned row=0;row<16;row++) state->outputAccumulator[row]=0.0f;
#endif
		fOutputActive=true;
		return true;
	}

	bool TensixMatmul(unsigned type,unsigned block,const uint8_t* weightPage,
		const uint8_t* inputPage)
	{
		if (!fOutputActive || !fProgram || type!=fProgram->type
			|| block!=fNextBlock || block>=fProgram->blocks || !weightPage
			|| !inputPage || !fEmitter.Good()) return false;
		const uintptr_t weightAddress=reinterpret_cast<uintptr_t>(weightPage);
		const uintptr_t inputAddress=reinterpret_cast<uintptr_t>(inputPage);
#ifdef PIONEER_QWEN35_QUEUED_COMPUTE
		// The offline separate-role image consumes matching, ticket-owned pages.
		// Its role launcher and device lifecycle have not yet been qualified.
		if (!DataflowQueuedInputPairValid(weightAddress,inputAddress)) return false;
#else
		const uint8_t* const expectedInput=DataflowPackedActivationPage(
			reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(DataflowActivationCacheAddress)),
			type,fProgram->inputs,block);
		if ((weightAddress!=DataflowWeightBufferAddress
			&& weightAddress!=DataflowWeightBufferAddress+DataflowWeightBufferPageStride)
			|| !expectedInput || inputAddress!=reinterpret_cast<uintptr_t>(expectedInput))
			return false;
#endif
		const unsigned weightBytes=fProgram->circularBuffer[0].pageBytes;
		const unsigned panels=type==8?2:16;
		const unsigned affineType=type==13?12:type;
		const auto& input=*reinterpret_cast<const PioneerQ38ProjectionInput*>(inputPage);
		for (unsigned panel=0;panel<panels;panel++) {
			const bool loadMetadata=type==14 || !(panel&1);
#ifdef PIONEER_QWEN35_Q4_BLOCK_INTEGER_CANDIDATE
			const bool q4Candidate=UseQ4Candidate();
#else
			const bool q4Candidate=false;
#endif
			if (loadMetadata && !q4Candidate && !LoadAffine(type,weightPage,weightBytes,panel))
				return false;
			uint32_t scale=0; int sum=0;
			if (!LoadActivationPanel(type,block,panel,input,scale,sum)) return false;
#ifdef PIONEER_QWEN35_DEVICE_DISPATCH
			const bool trace=TraceFirstProjection(block,panel);
			if (trace) {
				TraceProjection(8,input.operand);
				TraceProjection(9,input.scale);
				TraceProjection(11,Words(DataflowAffineCoefficientAddress));
			}
#endif
			if (!PioneerQwen35DataflowVectorUnpack(fEmitter,type,panel,
				unsigned(weightAddress)) || !fEmitter.Good()) return false;
			if (!MatrixPanel(type)) return false;
			volatile uint32_t* dots=Words(TensixDotReadback);
#ifdef PIONEER_QWEN35_DEVICE_DISPATCH
			if (trace) TraceProjection(10,dots);
#endif
			for (unsigned row=0;row<16;row++) {
				const int32_t dot=int32_t(dots[row]);
				if (dot<-262144 || dot>262144) return false;
			}
#ifdef PIONEER_QWEN35_Q4_BLOCK_INTEGER_CANDIDATE
			if (q4Candidate) {
				auto* state=Q4CandidateState();
				if (panel==0) for (unsigned row=0;row<16;row++) {
					state->integerDot[row]=0;
					state->integerMinimum[row]=0;
				}
				if (!(panel&1)) {
					for (unsigned row=0;row<16;row++)
						state->previousDot[row]=int32_t(dots[row]);
					state->previousSum=sum;
				} else {
					const unsigned group=panel/2;
					const int pairedSum=state->previousSum+sum;
					if (pairedSum<-4096 || pairedSum>4096) return false;
					// Eight groups of paired, bounded matrix dots stay below 2^31;
					// the matching weighted activation sums stay below 2^22.
					for (unsigned row=0;row<16;row++) {
						PioneerQwen35Q4BlockParameters p{};
						if (!PioneerQwen35Q4BlockParametersAt(weightPage,weightBytes,row,group,p))
							return false;
						const int32_t dot=state->previousDot[row]+int32_t(dots[row]);
						state->integerDot[row]+=int32_t(p.scale)*dot;
						state->integerMinimum[row]+=int32_t(p.minimum)*pairedSum;
					}
				}
			} else
#endif
			{
				DataflowTensixPrepareAffineMetadata(fEmitter,loadMetadata);
				if (!fEmitter.Good()) return false;
				if (!PioneerQ38SfpuAccumulator<DataflowBlackholeTensixEmitter,true>(
					fEmitter,affineType,block==0 && panel==0,loadMetadata,scale,sum)
					|| !fEmitter.Good()) return false;
			}
#ifdef PIONEER_QWEN35_DEVICE_DISPATCH
			if (trace) {
				// The accumulator drained above. Sample raw FP32, then restore
				// signed-integer dot conversion before the next matrix panel.
				DataflowTensixSelectReadback(fEmitter,true);
				if (!fEmitter.Good()) return false;
				TraceProjection(12,Words(0xffbd9800)); // coefficient row 96
				TraceProjection(13,Words(0xffbd9900)); // minimum row 100
				TraceProjection(14,Words(TensixOutputReadback)); // accumulator row 108
				DataflowTensixSelectReadback(fEmitter,false);
				if (!fEmitter.Good()) return false;
			}
#endif
		}
#ifdef PIONEER_QWEN35_Q4_BLOCK_INTEGER_CANDIDATE
		if (UseQ4Candidate()
			&& !FinishQ4Block(weightPage,weightBytes,input.scale[0]))
			return false;
#endif
		fNextBlock++;
		return true;
	}

	bool TensixFinishOutput(uint8_t* outputPage,unsigned bytes)
	{
		if (!fOutputActive || !fProgram || !outputPage
			|| bytes!=DataflowOutputPageBytes || fNextBlock!=fProgram->blocks
			|| !fEmitter.Good()) return false;
#ifdef PIONEER_QWEN35_Q4_BLOCK_INTEGER_CANDIDATE
		if (!UseQ4Candidate()) {
			DataflowTensixSelectReadback(fEmitter,true);
			if (!fEmitter.Good()) return false;
		}
#else
		DataflowTensixSelectReadback(fEmitter,true);
		if (!fEmitter.Good()) return false;
#endif
		auto* output=reinterpret_cast<volatile uint32_t*>(outputPage);
		bool finite=true;
		for (unsigned row=0;row<16;row++) {
#ifdef PIONEER_QWEN35_Q4_BLOCK_INTEGER_CANDIDATE
			const uint32_t value=UseQ4Candidate()
				?FloatBits(Q4CandidateState()->outputAccumulator[row])
				:Words(TensixOutputReadback)[row];
#else
			const uint32_t value=Words(TensixOutputReadback)[row];
#endif
			if ((value&0x7f800000)==0x7f800000) finite=false;
			output[row]=value;
		}
		Fence();
		DataflowTensixSelectReadback(fEmitter,false);
		fOutputActive=false;
		return finite && fEmitter.Good();
	}
};

} // namespace PioneerQwen35

#endif
