/* SPDX-License-Identifier: MIT */
// Simulator-only focused replay from an authenticated recorded decode graph.
#define main q35_slice_handoff_fixture_main
#include "pioneer_qwen35_ttsim_decode_handoff_verify.cpp"
#undef main
#include "../PioneerQwen35DataflowRmsSave.h"
#include <cstdlib>
#include <string>
#include <unistd.h>

static bool EmitSpace(FILE* output,char kind,const RowSpace& space) {
    if (!space.Valid() || space.rows!=Ffn || space.rowBytes!=4 || space.unit!=16) return false;
    for (unsigned i=0;i<space.count;i++) {
        const auto& p=space.parts[i];
        if (std::fprintf(output,"%c %u %u %u %u\n",kind,p.bank,p.address,p.firstRow,p.rows)<0) return false;
    }
    return true;
}
static bool EmitOutputPrefix(FILE* output,char kind,const RowSpace& space,unsigned wanted) {
    if (!space.Bounded() || space.rows<wanted || !wanted || (wanted&15) || space.rowBytes!=4 || space.unit!=16) return false;
    unsigned emitted=0,seen=0;
    for (unsigned i=0;i<space.count && emitted<wanted;i++) {
        const auto& p=space.parts[i];
        const unsigned rows=p.rows<wanted-emitted?p.rows:wanted-emitted;
        if (p.bank>=Banks || (seen&(1U<<p.bank)) || p.address<BankBase || p.address>=BankLimit || (p.address&63)
            || p.firstRow!=emitted || !rows || (rows&15) || rows*space.rowBytes>BankLimit-p.address
            || std::fprintf(output,"%c %u %u %u %u\n",kind,p.bank,p.address,p.firstRow,rows)<0) return false;
        seen|=1U<<p.bank;
        emitted+=rows;
    }
    return emitted==wanted;
}
static bool SliceRows(const RowSpace& source,unsigned first,unsigned wanted,RowSpace& result) {
    if (!source.Valid() || !wanted || first>source.rows || wanted>source.rows-first
        || ((first|wanted)&15) || source.rowBytes!=4 || source.unit!=16) return false;
    RowSpace slice{};slice.rows=wanted;slice.rowBytes=source.rowBytes;slice.unit=source.unit;
    const unsigned end=first+wanted;
    for (unsigned i=0;i<source.count;i++) {
        const auto& part=source.parts[i];const unsigned partEnd=part.firstRow+part.rows;
        const unsigned beginRow=part.firstRow>first?part.firstRow:first;
        const unsigned endRow=partEnd<end?partEnd:end;
        if (beginRow>=endRow) continue;
        auto& out=slice.parts[slice.count++];
        out.bank=part.bank;out.address=part.address+(beginRow-part.firstRow)*source.rowBytes;
        out.firstRow=beginRow-first;out.rows=endRow-beginRow;
    }
    unsigned emitted=0;
    for (unsigned i=0;i<slice.count;i++) {
        if (slice.parts[i].firstRow!=emitted) return false;
        emitted+=slice.parts[i].rows;
    }
    result=slice;return emitted==wanted;
}
static bool EmitZeroSpace(FILE* output,const RowSpace& space) {
    if (!space.Valid()) return false;
    for (unsigned i=0;i<space.count;i++) {
        const auto& p=space.parts[i];
        const uint64_t bytes=uint64_t(p.rows)*space.rowBytes;
        if (!bytes || bytes>UINT32_MAX || std::fprintf(output,"Z %u %u %u\n",
                p.bank,p.address,unsigned(bytes))<0) return false;
    }
    return true;
}
static bool EmitWarmSpace(FILE* output,char kind,unsigned layer,const RowSpace& space) {
    if (!space.Valid()) return false;
    for (unsigned i=0;i<space.count;i++) {
        const auto& p=space.parts[i];
        if (std::fprintf(output,"%c %u %u %u %u %u %u\n",kind,layer,space.rowBytes,
                p.bank,p.address,p.firstRow,p.rows)<0) return false;
    }
    return true;
}
static bool Mark(const std::string& path) {
    FILE* f=std::fopen(path.c_str(),"wbx");return f && std::fclose(f)==0;
}
int main(int argc,char** argv) {
    (void)&q35_slice_handoff_fixture_main;
    if (argc<4 || argc>7) {std::fprintf(stderr,"usage: %s full-fixture empty-output-directory layer [--warm-state] [--attention-only|--ffn-only|--attention-context|--attention-norm|--ffn-norm|--delta-only|--delta-readout|--conv-only|--query-projection|--key-projection|--value-projection|--attention-output-projection|--recurrent-qkv-projection|--recurrent-alpha-projection|--recurrent-beta-projection|--recurrent-output-projection|--recurrent-gate-projection|--ffn-gate-projection|--ffn-up-projection|--ffn-down-projection]\n",argv[0]);return 2;}
    bool warm=false,attentionOnly=false,ffnOnly=false,attentionContext=false,attentionNorm=false,ffnNorm=false,deltaOnly=false,deltaReadout=false,convOnly=false;unsigned projection=0;
    for (int i=4;i<argc;i++) {
        if (!std::strcmp(argv[i],"--warm-state") && !warm) warm=true;
        else if (!std::strcmp(argv[i],"--attention-only") && !attentionOnly) attentionOnly=true;
        else if (!std::strcmp(argv[i],"--ffn-only") && !ffnOnly) ffnOnly=true;
        else if (!std::strcmp(argv[i],"--attention-context") && !attentionContext) attentionContext=true;
        else if (!std::strcmp(argv[i],"--attention-norm") && !attentionNorm) attentionNorm=true;
        else if (!std::strcmp(argv[i],"--ffn-norm") && !ffnNorm) ffnNorm=true;
        else if (!std::strcmp(argv[i],"--delta-only") && !deltaOnly) deltaOnly=true;
        else if (!std::strcmp(argv[i],"--delta-readout") && !deltaReadout) deltaReadout=true;
        else if (!std::strcmp(argv[i],"--conv-only") && !convOnly) convOnly=true;
        else if (!std::strcmp(argv[i],"--query-projection") && !projection) projection=1;
        else if (!std::strcmp(argv[i],"--key-projection") && !projection) projection=2;
        else if (!std::strcmp(argv[i],"--value-projection") && !projection) projection=3;
        else if (!std::strcmp(argv[i],"--attention-output-projection") && !projection) projection=4;
        else if (!std::strcmp(argv[i],"--recurrent-output-projection") && !projection) projection=5;
        else if (!std::strcmp(argv[i],"--recurrent-gate-projection") && !projection) projection=6;
        else if (!std::strcmp(argv[i],"--ffn-gate-projection") && !projection) projection=7;
        else if (!std::strcmp(argv[i],"--ffn-up-projection") && !projection) projection=8;
        else if (!std::strcmp(argv[i],"--ffn-down-projection") && !projection) projection=12;
        else if (!std::strcmp(argv[i],"--recurrent-qkv-projection") && !projection) projection=9;
        else if (!std::strcmp(argv[i],"--recurrent-alpha-projection") && !projection) projection=10;
        else if (!std::strcmp(argv[i],"--recurrent-beta-projection") && !projection) projection=11;
        else return 2;
    }
    if (unsigned(attentionOnly)+unsigned(ffnOnly)+unsigned(attentionContext)+unsigned(attentionNorm)+unsigned(ffnNorm)+unsigned(deltaOnly)+unsigned(deltaReadout)+unsigned(convOnly)+unsigned(projection!=0)>1) return 2;
    char* end=nullptr;const unsigned long parsed=std::strtoul(argv[3],&end,10);
    if (!argv[3][0] || *end || parsed>=Layers) return 2;
    const unsigned layer=unsigned(parsed);const std::string source=argv[1],output=argv[2];
    if ((attentionContext || (projection && projection<=4)) && !Dense(layer)) return 2;
    if (projection==6 && Dense(layer)) return 2;
    if (projection==5 && Dense(layer)) return 2;
    if (projection==9 && Dense(layer)) return 2;
    if ((projection==10 || projection==11) && Dense(layer)) return 2;
    std::vector<DataflowGraphRunDescriptor> descriptors(DataflowCoreCount);
    if (!ReadExact((source+"/templates.bin").c_str(),descriptors.data(),descriptors.size()*sizeof(descriptors[0]))) {
        std::fprintf(stderr,"cannot read %u-byte template set from %s/templates.bin\n",
            unsigned(descriptors.size()*sizeof(descriptors[0])),source.c_str());return 1;
    }
    FILE* input=std::fopen((source+"/records.bin").c_str(),"rb");if (!input) {
        std::fprintf(stderr,"cannot open %s/records.bin\n",source.c_str());return 1;
    }
    if (fseeko(input,0,SEEK_END)) {std::fprintf(stderr,"cannot size source records\n");return 1;}
    const off_t inputBytes=ftello(input);
    const uint64_t recordsPerCoreBytes=uint64_t(DataflowCoreCount)*sizeof(DataflowStreamRecord);
    if (inputBytes<=0 || uint64_t(inputBytes)%recordsPerCoreBytes) {
        std::fprintf(stderr,"invalid source record size: %lld bytes\n",static_cast<long long>(inputBytes));return 1;
    }
    const unsigned sourceStride=unsigned(uint64_t(inputBytes)/recordsPerCoreBytes);
    if ((sourceStride!=DataflowGraphPromptSteps && sourceStride!=DataflowGraphDecodeSteps)
        || fseeko(input,0,SEEK_SET)) {
        std::fprintf(stderr,"unsupported source stream stride %u\n",sourceStride);return 1;
    }
    const bool ffnProjection=projection==7 || projection==8;
    const bool ffnDownProjection=projection==12;
    unsigned start=layer?sourceStride:1,finish=sourceStride,adds=0;
    for (unsigned step=0;step<sourceStride;step++) {
        DataflowStreamRecord record{};
        if (std::fread(&record,1,sizeof(record),input)!=sizeof(record)
            || !DataflowStreamRecordStructureValid(record,descriptors[0].binding.epoch,step+1,0)) {
            std::fprintf(stderr,"invalid source record at step %u\n",step);return 1;
        }
        if (record.header[5]==DataflowResidualMagic) {
            DataflowResidualInvocation invocation{};DataflowDynamicRead(record,invocation);
            if (!invocation.Valid()) return 1;
            if (invocation.mode==DataflowResidualAdd) {
                ++adds;
                if (layer && adds==2*layer+((ffnOnly||ffnNorm||ffnProjection||ffnDownProjection)?1U:0U)) start=step+1;
                if (ffnOnly && adds==2*layer+2) {finish=step+1;break;}
                if (!attentionContext && !deltaOnly && !ffnOnly && !projection
                    && adds==2*layer+(attentionOnly?1U:2U)) {finish=step+1;break;}
            }
        }
        if ((deltaOnly || deltaReadout) && start<sourceStride && record.header[5]==DataflowDeltaShardMagic) {
            DataflowDeltaShardInvocation invocation{};DataflowDynamicRead(record,invocation);
            if (!invocation.Valid() || invocation.program.layer!=layer) return 1;
            if ((deltaOnly && invocation.phase==DataflowDeltaShardUpdate)
                || (deltaReadout && invocation.phase==DataflowDeltaShardNormalize)) {finish=step+1;break;}
        }
        if (convOnly && start<sourceStride && record.header[5]==DataflowConvMagic) {
            DataflowConvInvocation invocation{};DataflowDynamicRead(record,invocation);
            if (!invocation.Valid() || invocation.layer!=layer || invocation.position!=0) return 1;
            start=step;finish=step+1;break;
        }
        if (attentionNorm && start<sourceStride && step>=start) {
            if (record.header[5]==DataflowRmsSaveMagic) {
                DataflowRmsSaveInvocation invocation{};DataflowDynamicRead(record,invocation);
                if (!invocation.Valid() || invocation.rms.layer!=layer
                    || invocation.rms.role!=AttentionNorm) continue;
                finish=step+1;break;
            }
            if (record.header[5]==DataflowRmsMagic) {
                DataflowRmsInvocation invocation{};DataflowDynamicRead(record,invocation);
                if (!invocation.Valid() || invocation.layer!=layer
                    || invocation.role!=AttentionNorm) continue;
                finish=step+1;break;
            }
        }
        if (ffnNorm && start<sourceStride && step>=start) {
            if (record.header[5]!=DataflowRmsSaveMagic) return 1;
            DataflowRmsSaveInvocation invocation{};DataflowDynamicRead(record,invocation);
            if (!invocation.Valid() || invocation.rms.layer!=layer
                || invocation.rms.role!=PostAttentionNorm) return 1;
            finish=step+1;break;
        }
#ifdef PIONEER_QWEN35_FLASH_DECODE_COMPILE_ONLY
        if (attentionContext && start<sourceStride && record.header[5]==DataflowFlashHybridMagic) {
            DataflowFlashHybridInvocation invocation{};DataflowDynamicRead(record,invocation);
            if (!invocation.Valid() || invocation.program.layer!=layer) return 1;
            if (invocation.phase==DataflowFlashHybridReducer) {finish=step+1;break;}
        }
#endif
    }
    if (projection) {
        const unsigned layerStart=start;
        const unsigned wantedRows=(projection==1 || projection==9)?8192U
            :(projection==10 || projection==11)?32U:(projection==4 || projection==5)?Hidden
            :projection==6?4096U:ffnDownProjection?Hidden:(ffnProjection?Ffn:1024U);
        // The paired K/V step uses different workspace shapes on its two
        // worker groups; distinguish them by the recorded output rowspace.
        const unsigned wantedSpaceRows=projection==2?DeltaInner
            :projection==3 || projection==4 || projection==5 || ffnProjection?Ffn
            :projection==6?4096U:0U;
        const unsigned wantedInputs=projection==4 || projection==5?DeltaInner:ffnDownProjection?Ffn:Hidden;
        const unsigned targetCore=projection==8?DataflowCoreCount/2
            :projection==10?116U:projection==11?118U:0U;
        bool found=false;
        for (unsigned core=targetCore;core<DataflowCoreCount && !found;core++) {
            if ((ffnProjection || projection==10 || projection==11)
                && core>=targetCore+(projection==10 || projection==11?2U:1U)) break;
            const uint64_t offset=(uint64_t(core)*sourceStride+layerStart)*sizeof(DataflowStreamRecord);
            if (fseeko(input,off_t(offset),SEEK_SET)) return 1;
            for (unsigned step=layerStart;step<sourceStride;step++) {
                DataflowStreamRecord record{};
                if (std::fread(&record,1,sizeof(record),input)!=sizeof(record)
                    || !DataflowStreamRecordStructureValid(record,descriptors[core].binding.epoch,step+1,core)) return 1;
                if (record.header[5]!=DataflowProgramMagic) continue;
                DataflowCoreInvocation invocation{};DataflowDynamicRead(record,invocation);
                if (!invocation.Valid()) return 1;
                if (invocation.outputRows==wantedRows && invocation.inputs==wantedInputs
                    && (!wantedSpaceRows || invocation.output.rows==wantedSpaceRows)) {
                    if (projection==4 || projection==5 || projection==6 || projection==9
                        || projection==10 || projection==11 || ffnProjection || ffnDownProjection) start=step;
                    finish=step+1;found=true;break;
                }
            }
        }
        if (!found) {
            std::fprintf(stderr,"projection slice target not found: layer=%u kind=%u start=%u inputs=%u rows=%u space=%u\n",
                layer,projection,layerStart,wantedInputs,wantedRows,wantedSpaceRows);
            return 1;
        }
    }
    if (start>=finish || finish>sourceStride || finish-start>=sourceStride) {
        std::fprintf(stderr,"invalid slice bounds: start=%u finish=%u\n",start,finish);return 1;
    }
    const unsigned executed=finish-start;
    FILE* records=std::fopen((output+"/records.bin").c_str(),"wbx");if (!records) {
        std::fprintf(stderr,"cannot create isolated fixture records at %s\n",output.c_str());return 1;
    }
    RowSpace expectedInput{},expectedOutput{},historyRead{},historyWrite{},stateRead{},stateWrite{},denseKv{};
    for (unsigned core=0;core<DataflowCoreCount;core++) {
        const uint64_t offset=(uint64_t(core)*sourceStride+start)*sizeof(DataflowStreamRecord);
        if (fseeko(input,off_t(offset),SEEK_SET)) return 1;
        for (unsigned step=0;step<executed;step++) {
            DataflowStreamRecord record{};
            if (std::fread(&record,1,sizeof(record),input)!=sizeof(record)
                || !DataflowStreamRecordStructureValid(record,descriptors[core].binding.epoch,start+step+1,core)) {
                std::fprintf(stderr,"invalid slice record core=%u step=%u kind=%08x\n",core,step,record.header[5]);return 1;
            }
            if (convOnly && step+1==executed) {
                DataflowConvInvocation invocation{};DataflowDynamicRead(record,invocation);
                if (!invocation.Valid() || invocation.layer!=layer || invocation.position!=0
                    || invocation.qkv.rows!=ConvChannels) return 1;
                expectedInput=invocation.qkv;
                expectedOutput=invocation.qkv;
            }
            if (!convOnly && (!step || (step+1==executed && !attentionContext && !projection))) {
                RowSpace activation{};
                if (!step && (projection==4 || projection==5 || projection==6 || projection==9
                    || projection==10 || projection==11 || ffnProjection || ffnDownProjection) && record.header[5]==DataflowProgramMagic) {
                    DataflowCoreInvocation invocation{};DataflowDynamicRead(record,invocation);
                    if (!invocation.Valid() || invocation.inputs!=(projection==4 || projection==5?DeltaInner:ffnDownProjection?Ffn:Hidden)
                        || (projection==9 || projection==10 || projection==11
                            ? (invocation.outputRows!=8192U && invocation.outputRows!=32U)
                            : invocation.outputRows!=(projection==4 || projection==5?Hidden:projection==6?4096U:ffnDownProjection?Hidden:ffnProjection?Ffn:Hidden))) {
                        std::fprintf(stderr,"invalid projection input core=%u kind=%u valid=%u inputs=%u rows=%u\n",
                            core,projection,invocation.Valid(),invocation.inputs,invocation.outputRows);return 1;
                    }
                    if (projection==5) {
                        if (!SliceRows(invocation.input,DataflowProjectionRecurrentVBase,DeltaInner,activation)) return 1;
                    } else if (projection==6) {
                        if (!SliceRows(invocation.input,0,Hidden,activation)) return 1;
                    } else activation=invocation.input;
                } else if (!step && record.header[5]==DataflowEmbeddingMagic) {
                    DataflowEmbeddingInvocation invocation{};DataflowDynamicRead(record,invocation);
                    if (!invocation.Valid() || invocation.output.rows<Hidden) {
                        std::fprintf(stderr,"invalid embedding input core=%u step=%u rows=%u\n",core,step,invocation.output.rows);return 1;
                    }
                    activation=invocation.output;
                } else if (!step && (attentionNorm||ffnNorm)
                    && record.header[5]==DataflowRmsMagic) {
                    DataflowRmsInvocation invocation{};DataflowDynamicRead(record,invocation);
                    if (!invocation.Valid() || invocation.layer!=layer) return 1;
                    activation=invocation.input;
                } else if (!step && (attentionNorm||ffnNorm)
                    && record.header[5]==DataflowRmsSaveMagic) {
                    DataflowRmsSaveInvocation invocation{};DataflowDynamicRead(record,invocation);
                    if (!invocation.Valid() || invocation.rms.layer!=layer) return 1;
                    activation=invocation.rms.input;
                } else if (step+1==executed && (attentionNorm||ffnNorm)
                    && record.header[5]==DataflowRmsMagic) {
                    DataflowRmsInvocation invocation{};DataflowDynamicRead(record,invocation);
                    if (!invocation.Valid() || invocation.layer!=layer) return 1;
                    activation=invocation.output;
                } else if (step+1==executed && (attentionNorm||ffnNorm)
                    && record.header[5]==DataflowRmsSaveMagic) {
                    DataflowRmsSaveInvocation invocation{};DataflowDynamicRead(record,invocation);
                    if (!invocation.Valid() || invocation.rms.layer!=layer) return 1;
                    activation=invocation.rms.output;
                } else if (!step && record.header[5]==DataflowResidualMagic) {
                    DataflowResidualInvocation invocation{};DataflowDynamicRead(record,invocation);
                    if (!invocation.Valid() || invocation.mode!=DataflowResidualSave) return 1;
                    activation=invocation.activation;
                }
#ifdef PIONEER_QWEN35_FUSED_RMS_SAVE_COMPILE_ONLY
                else if (!step && record.header[5]==DataflowRmsSaveMagic) {
                    DataflowRmsSaveInvocation invocation{};DataflowDynamicRead(record,invocation);
                    if (!invocation.Valid()) return 1;
                    activation=invocation.residual.activation;
                }
#endif
                else if (step+1==executed && record.header[5]==DataflowResidualMagic) {
                    DataflowResidualInvocation invocation{};DataflowDynamicRead(record,invocation);
                    if (!invocation.Valid() || invocation.mode!=DataflowResidualAdd) return 1;
                    activation=invocation.activation;
                } else if (step+1==executed && deltaOnly && record.header[5]==DataflowDeltaShardMagic) {
                    DataflowDeltaShardInvocation invocation{};DataflowDynamicRead(record,invocation);
                    if (!invocation.Valid() || invocation.program.layer!=layer
                        || !SliceRows(invocation.program.qkv,DataflowDeltaVBase,DeltaInner,activation)) return 1;
                } else if (step+1==executed && deltaReadout && record.header[5]==DataflowDeltaShardMagic) {
                    DataflowDeltaShardInvocation invocation{};DataflowDynamicRead(record,invocation);
                    if (!invocation.Valid() || invocation.phase!=DataflowDeltaShardNormalize
                        || invocation.program.layer!=layer
                        || !SliceRows(invocation.program.qkv,DataflowDeltaVBase,DeltaInner,activation)) return 1;
                } else {
                    std::fprintf(stderr,"unrecognized slice activation core=%u step=%u kind=%08x\n",core,step,record.header[5]);return 1;
                }
                RowSpace& expected=!step?expectedInput:expectedOutput;
                if (!core) expected=activation;
                else if (((deltaOnly || deltaReadout) && step+1==executed) || (projection==5 && !step)
                    ? std::memcmp(&expected,&activation,sizeof(expected))!=0
                    : !DataflowRowSpaceMatches(expected,activation)) {
                    std::fprintf(stderr,"slice activation layout mismatch core=%u step=%u kind=%08x rows=%u/%u\n",
                        core,step,record.header[5],expected.rows,activation.rows);return 1;
                }
            }
#ifdef PIONEER_QWEN35_FLASH_DECODE_COMPILE_ONLY
            if (attentionContext && step+1==executed) {
                DataflowFlashHybridInvocation invocation{};DataflowDynamicRead(record,invocation);
                if (!invocation.Valid() || invocation.program.layer!=layer
                    || invocation.phase!=DataflowFlashHybridReducer) return 1;
                if (!core) expectedOutput=invocation.program.contextOutput;
                else if (!DataflowRowSpaceMatches(expectedOutput,invocation.program.contextOutput)) return 1;
            }
#endif
            if (projection && step+1==executed) {
                DataflowCoreInvocation invocation{};DataflowDynamicRead(record,invocation);
                if (!invocation.Valid()) return 1;
                const unsigned wantedRows=(projection==1 || projection==9)?8192U
                    :(projection==10 || projection==11)?32U:(projection==4 || projection==5)?Hidden
                    :projection==6?4096U:ffnDownProjection?Hidden:ffnProjection?Ffn:1024U;
                const unsigned wantedSpaceRows=projection==2?DeltaInner
                    :projection==3 || projection==4 || projection==5 || ffnProjection?Ffn
                    :projection==6?4096U:0U;
                const unsigned wantedInputs=projection==4 || projection==5?DeltaInner:ffnDownProjection?Ffn:Hidden;
                const bool selectedFfnCore=projection==10?(core>=116 && core<118)
                    :projection==11?(core>=118 && core<120):!ffnProjection
                    || (projection==7?core<DataflowCoreCount/2:core>=DataflowCoreCount/2);
                if (selectedFfnCore && invocation.outputRows==wantedRows && invocation.inputs==wantedInputs
                    && (!wantedSpaceRows || invocation.output.rows==wantedSpaceRows)) {
                    if (!expectedOutput.count) expectedOutput=invocation.output;
                    else if (!DataflowRowSpaceMatches(expectedOutput,invocation.output)) return 1;
                }
            }
            if ((attentionNorm||ffnNorm) && step+1==executed) {
                const unsigned role=attentionNorm?AttentionNorm:PostAttentionNorm;
                if (record.header[5]==DataflowRmsSaveMagic) {
                    DataflowRmsSaveInvocation invocation{};DataflowDynamicRead(record,invocation);
                    if (!invocation.Valid() || invocation.rms.layer!=layer
                        || invocation.rms.role!=role) return 1;
                    if (!core) expectedOutput=invocation.rms.output;
                    else if (!DataflowRowSpaceMatches(expectedOutput,invocation.rms.output)) return 1;
                } else if (record.header[5]==DataflowRmsMagic) {
                    DataflowRmsInvocation invocation{};DataflowDynamicRead(record,invocation);
                    if (!invocation.Valid() || invocation.layer!=layer || invocation.role!=role) return 1;
                    if (!core) expectedOutput=invocation.output;
                    else if (!DataflowRowSpaceMatches(expectedOutput,invocation.output)) return 1;
                } else {
                    std::fprintf(stderr,"missing RMS record core=%u step=%u kind=%08x\n",core,step,record.header[5]);return 1;
                }
            }
            if (record.header[5]==DataflowConvMagic) {
                DataflowConvInvocation invocation{};DataflowDynamicRead(record,invocation);
                if (!invocation.Valid() || invocation.layer!=layer || invocation.position!=0) return 1;
                const auto& inputState=warm?invocation.historyWrite:invocation.historyRead;
                const auto& outputState=warm?invocation.historyRead:invocation.historyWrite;
                if (!core) {historyRead=inputState;historyWrite=outputState;}
                else if (!DataflowRowSpaceMatches(historyRead,inputState)
                    || !DataflowRowSpaceMatches(historyWrite,outputState)) return 1;
            }
            if (record.header[5]==DataflowDeltaShardMagic) {
                DataflowDeltaShardInvocation invocation{};DataflowDynamicRead(record,invocation);
                if (!invocation.Valid() || invocation.program.layer!=layer || invocation.program.position!=0) return 1;
                const auto& inputState=warm?invocation.program.stateWrite:invocation.program.stateRead;
                const auto& outputState=warm?invocation.program.stateRead:invocation.program.stateWrite;
                if (!core) {stateRead=inputState;stateWrite=outputState;}
                else if (!DataflowRowSpaceMatches(stateRead,inputState)
                    || !DataflowRowSpaceMatches(stateWrite,outputState)) return 1;
            }
            if (warm && record.header[5]==DataflowDenseAttentionMagic) {
                DataflowDenseAttentionInvocation invocation{};DataflowDynamicRead(record,invocation);
                if (!invocation.Valid() || invocation.program.layer!=layer || invocation.program.position!=0
                    || !Dense(layer)) return 1;
                if (!denseKv.count) denseKv=invocation.program.kv;
                else if (!DataflowRowSpaceMatches(denseKv,invocation.program.kv)) return 1;
            }
            record.header[3]=step+1;
            if (!DataflowStreamRecordStructureValid(record,descriptors[core].binding.epoch,step+1,core)
                || std::fwrite(&record,1,sizeof(record),records)!=sizeof(record)) {
                std::fprintf(stderr,"failed to append slice record core=%u step=%u kind=%08x\n",core,step,record.header[5]);return 1;
            }
        }
        DataflowStreamRecord fault{};
        if (std::fwrite(&fault,1,sizeof(fault),records)!=sizeof(fault)) return 1;
    }
    if (std::fclose(records) || std::fclose(input)) return 1;
    FILE* oldLayout=std::fopen((source+"/layout.txt").c_str(),"r");
    FILE* newLayout=std::fopen((output+"/layout.txt").c_str(),"wx");
    if (!oldLayout || !newLayout || std::fprintf(newLayout,"C %u %u %u 0\n",layer+1,executed,executed+1)<0) return 1;
    char line[256];unsigned weights=0,streams=0;
    while (std::fgets(line,sizeof(line),oldLayout)) {
        if ((line[0]=='W' || line[0]=='S') && line[1]==' ') {
            if (line[0]=='W') ++weights;else ++streams;
            if (std::fputs(line,newLayout)<0) return 1;
        }
    }
    if (std::ferror(oldLayout) || !weights || streams!=DataflowCoreCount
        || ((projection==5 || projection==6)?!EmitOutputPrefix(newLayout,'I',expectedInput,projection==5?DeltaInner:Hidden)
            :ffnDownProjection?!EmitOutputPrefix(newLayout,'I',expectedInput,Ffn)
            :(ffnProjection || projection==9 || projection==10 || projection==11)?!EmitOutputPrefix(newLayout,'I',expectedInput,Hidden)
            :(attentionNorm||ffnNorm||attentionOnly||ffnOnly)?!EmitOutputPrefix(newLayout,'I',expectedInput,Hidden)
            :convOnly?!EmitOutputPrefix(newLayout,'I',expectedInput,ConvChannels)
            :!EmitSpace(newLayout,'I',expectedInput))
        || ((attentionContext || deltaOnly || deltaReadout)?!EmitOutputPrefix(newLayout,'O',expectedOutput,DeltaInner)
            :(attentionNorm||ffnNorm||attentionOnly||ffnOnly)?!EmitOutputPrefix(newLayout,'O',expectedOutput,Hidden)
            :convOnly?!EmitOutputPrefix(newLayout,'O',expectedOutput,ConvChannels)
            :projection?!EmitOutputPrefix(newLayout,'O',expectedOutput,
                (projection==1 || projection==9)?8192:(projection==10 || projection==11)?32
                    :(projection==4 || projection==5 || ffnDownProjection)?Hidden:projection==6?4096:ffnProjection?Ffn:1024)
            :!EmitSpace(newLayout,'O',expectedOutput))
        // A projection slice replays only its recorded matrix input; no
        // recurrent state is consumed or needs to be initialized here.
        || (!warm && (projection ? false : Dense(layer) ? (historyRead.count || stateRead.count)
                         : convOnly ? !EmitZeroSpace(newLayout,historyRead)
                         : (!EmitZeroSpace(newLayout,historyRead) || !EmitZeroSpace(newLayout,stateRead)))
            )
        || std::fclose(oldLayout) || std::fclose(newLayout)) return 1;
    if (warm && (projection || attentionNorm || ffnNorm || ffnOnly)) {
        if (!Mark(output+"/warm-layer.marker") || !Mark(output+"/warm-stateless.marker")) return 1;
    } else if (warm) {
        FILE* state=std::fopen((output+"/warm-state-layout.txt").c_str(),"wx");
        if (!state || (Dense(layer)?!EmitWarmSpace(state,'K',layer,denseKv)
                :convOnly?!EmitWarmSpace(state,'H',layer,historyRead)
                :(!EmitWarmSpace(state,'H',layer,historyRead) || !EmitWarmSpace(state,'D',layer,stateRead)))
            || std::fclose(state)
            || !Mark(output+"/warm-layer.marker")) return 1;
        if (!Dense(layer)) {
            FILE* stateOutput=std::fopen((output+"/warm-state-output-layout.txt").c_str(),"wx");
            if (!stateOutput || !EmitWarmSpace(stateOutput,'H',layer,historyWrite)
                || (!convOnly && !EmitWarmSpace(stateOutput,'D',layer,stateWrite))
                || std::fclose(stateOutput)) return 1;
        }
    }
    for (const char* file:{"weights.bin","templates.bin","command.bin"})
        if (link((source+"/"+file).c_str(),(output+"/"+file).c_str())) return 1;
    if (!Mark(output+"/layer-slice.marker")) return 1;
    if (attentionOnly && !Mark(output+"/attention-only.marker")) return 1;
    if (ffnOnly && !Mark(output+"/ffn-only.marker")) return 1;
    if (attentionContext && !Mark(output+"/attention-context.marker")) return 1;
    if (attentionNorm && !Mark(output+"/attention-norm.marker")) return 1;
    if (ffnNorm && !Mark(output+"/ffn-norm.marker")) return 1;
    if (deltaOnly && !Mark(output+"/delta-only.marker")) return 1;
    if (deltaReadout && !Mark(output+"/delta-readout.marker")) return 1;
    if (convOnly && !Mark(output+"/conv-only.marker")) return 1;
    if (projection && !Mark(output+(projection==1?"/query-projection.marker"
        :projection==2?"/key-projection.marker"
        :projection==3?"/value-projection.marker"
        :projection==4?"/attention-output-projection.marker"
        :projection==5?"/recurrent-output-projection.marker":projection==6?"/recurrent-gate-projection.marker"
        :projection==7?"/ffn-gate-projection.marker":projection==8?"/ffn-up-projection.marker":projection==12?"/ffn-down-projection.marker"
        :projection==9?"/recurrent-qkv-projection.marker":projection==10?"/recurrent-alpha-projection.marker":"/recurrent-beta-projection.marker"))) return 1;
    for (const char* marker:{"fused-rms-save.marker","dense-kv-pair.marker"}) {
        const std::string path=source+"/"+marker;
        if (access(path.c_str(),F_OK)==0 && !Mark(output+"/"+marker)) return 1;
    }
#ifdef PIONEER_QWEN35_FLASH_DECODE_COMPILE_ONLY
    if (!Mark(output+"/flash-hybrid.marker")) return 1;
#endif
#ifdef PIONEER_QWEN35_FFN_PAIR_COMPILE_ONLY
    if (!Mark(output+"/ffn-pair.marker")) return 1;
#endif
    std::printf("prepared isolated layer %u: original steps %u..%u, %u replay records; SIMULATOR ONLY\n",
        layer,start,finish-1,executed);
}
