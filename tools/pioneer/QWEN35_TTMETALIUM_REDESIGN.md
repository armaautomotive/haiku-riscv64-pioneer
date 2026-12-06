> **Status update (2026-11-23):** This document describes the original redesign and the older Work path as it existed when the plan was written. The rewrite has since built separate resident reader and writer role images and a queued Tensix compute path; the 120-worker service has been exercised in simulation, but not yet as a complete inference service on hardware. A restricted one-worker local-RAM restore qualification has passed on the Pioneer. It does not establish full-service execution, no-reboot fault recovery, model output or throughput. See [rewrite status](QWEN35_TTMETALIUM_REWRITE_STATUS.md) and [latest progress](QWEN35_4B_NEXT_SESSION.md). The Haiku implementation adapts Tenstorrent design patterns and does not link the TT-Metalium runtime.

> **Processor identity correction:** the deployed resident worker runs on TRISC0, not BRISC: the boot word is at `0x6000` and the physical owner releases reset `0x46800`. References below to the tt-lab BRISC pattern identify an inspiration; they do not mean that BRISC executes this Haiku image.

# Qwen3.5 Work: Tenstorrent device-program redesign

This note records the implementation change requested after the Tag75 timing
showed that local command-register tuning was not addressing the bottleneck.

## Upstream pattern

TT-Metalium builds a device `Program` from per-core reader, compute, and writer
kernels, circular-buffer definitions, and runtime arguments. Tenstorrent's
open `tt-lab` also demonstrates a per-worker BRISC firmware pattern that
coordinates explicit NoC movement and Tensix instructions. The Haiku rewrite
adopts this per-worker pattern because its current freestanding build has one
RISC-V firmware image and no NCRISC/TRISC compiler integration. It does not
link the TT-Metalium runtime. The long-term target remains resident weights,
recurrent state, KV cache, and reusable decode programs.

References:

- [TT-Metalium single-core matmul](https://github.com/tenstorrent/tt-metal/blob/main/docs/source/tt-metalium/tt_metal/examples/matmul_single_core.rst)
- [TT-Metalium matmul lab and reader/compute/writer dataflow](https://github.com/tenstorrent/tt-metal/blob/main/docs/source/tt-metalium/tt_metal/labs/matmul/lab1/lab1.rst)
- [TT-Metal model performance optimizations](https://github.com/tenstorrent/tt-metal/blob/main/tech_reports/AdvancedPerformanceOptimizationsForModels/AdvancedPerformanceOptimizationsForModels.md)
- [TT-Metal LLM implementation guide](https://github.com/tenstorrent/tt-metal/blob/main/tech_reports/LLMs/llms.md)
- [TT-Transformers](https://github.com/tenstorrent/tt-metal/tree/main/models/tt_transformers)

## What the current Work path does

The current Haiku backend is a custom freestanding Blackhole image, not the
TT-Metalium host runtime. `DeviceIO::StageBand` builds work in batches of at
most 16 row groups per peer. The ROOT then writes a descriptor and doorbell to
each peer, waits for peers, reads their proof/output records, and gathers each
projection result back into ROOT L1 before the next model operation. The peer
image is resident, but it executes one projection assignment and returns to
its wait loop.

Tag75 verified two exact warm outputs at 0.120546 and 0.120550 decode tok/s.
Each request spent about 97.442 s in peer completion and physical proof and
55.800 s in command issuance plus ROOT matrix work. Exact command-register
reuse did not change that shape. This is a scheduling and dataflow design
problem, not a model-load problem.

## Target architecture

Keep the Haiku driver as the control plane and keep inference on the card.
Port the Tenstorrent per-worker program pattern into the freestanding
Blackhole images:

1. Give each of the 120 Tensix cores a stable shard and a persistent TRISC0
   entry. The host materializes one immutable invocation per core; each worker
   processes its projection tile loop locally.
2. Each worker reads activations and quantized weights with NoC 0, issues
   projection operations to the Tensix matrix engine, and writes its output
   shard with NoC 1. It uses two fixed L1 weight pages to prefetch the next
   tile while the matrix engine consumes the current one. Activation packing
   and output writes are still synchronous.
3. Keep intermediate activations in sharded device buffers. Pass buffer
   addresses and shape/stride metadata to the next program rather than
   collecting every projection into ROOT L1 and redistributing it.
4. Use one device-side completion barrier per program/fused operation. Check
   per-core identity, source, counters, and physical PCs when admitting the
   resident session and when closing it. On an error, stop issuing new work,
   retain the current fault-pending path, and run the full physical recovery
   proof before cleanup. Do not weaken clean unload or no-reboot recovery.
5. Keep model weights, recurrent state, and the attention KV cache resident
   across warm requests. Use fixed-size decode programs with runtime position
   arguments so each token does not rebuild or reload the model.

## Porting sequence

1. Build a single-projection dataflow prototype using one core and a small
   verified Q4_K/Q5_K/Q6_K matrix. Check the tiled result against the existing
   scalar oracle and the current Work projection path.
2. Add a stable per-core shard plus circular-buffer reader/compute/writer
   roles. Measure a full 119-peer projection and validate output bytes before
   enabling the path in Work mode.
3. Keep sharded outputs on device for the next projection; remove ROOT gather
   from one two-operation chain and compare it against the existing path.
4. Fuse independent operations that share the same input, then move a complete
   Qwen3.5 layer group onto the program graph. Preserve the exact Q4_K_M model
   and its original quantized coefficients.
5. Run two valid warm requests, report load/prompt/decode separately, verify
   all-core participation, and require measured decode throughput to improve
   before promoting each candidate. The final target remains 100 decode tok/s.

The public TT-Metalium C++ runtime is not currently used by this Haiku driver.
The current implementation adapts the open [tt-lab BRISC worker
pattern](https://github.com/tenstorrent/tt-lab/blob/main/src/brisc.cpp) to the
available freestanding image. Numeric projections are issued to Tensix; there
is no CPU inference or host fallback.

## Performance budget and activation storage

P100A is specified for 448 GB/s GDDR6 bandwidth. The pinned 4B artifact has
2,740,937,888 bytes; reading each weight byte once per generated token would
require about 274 GB/s to reach 100 tokens/s, before KV/state and other traffic.
That is about 61% of peak bandwidth. Tag91's measured 0.123282 decode tok/s is
therefore not explained by the card's raw bandwidth limit alone: a resident,
parallel reader/compute/writer program and elimination of the per-projection
ROOT round trips are required. The roofline estimate assumes one full weight
read per token and is not a measured bandwidth result. See Tenstorrent's
[P100A specifications](https://docs.tenstorrent.com/aibs/blackhole/installation.html).

The new offline sharded activation allocator works over the seven 64 MiB
workspace regions already reserved by `PioneerQwen35PackedPlan`. It can reserve
the bank-0 prefix used by the existing RoPE table, page-aligns each bank
fragment, stripes 16-row groups across banks, supports resolving a row range
only when it stays inside one fragment, and tracks allocated ranges to reject
overlap. The initial use is a pair of ping-pong row buffers large enough for
the tied vocabulary projection. Its bounds/coverage test passes.
This is storage planning only: the Work image does not allocate or use these
buffers yet, and no hardware performance is claimed. The next implementation
step is the device-side writer/reader path that lets a projection publish one
sharded output for the next projection without gathering it through ROOT.

```sh
c++ -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined \
  tools/pioneer/tests/pioneer_qwen35_activation_plan_test.cpp \
  -o /private/tmp/pioneer-qwen35-activation-plan
/private/tmp/pioneer-qwen35-activation-plan
```

## Prototype status

`PioneerQwen35DataflowBlackholeWorker.h` now contains a resident per-core
service and concrete worker body. It binds the invocation, fetches and packs
activation locally, alternates two weight pages, prefetches the next weight
tile over NoC 0 while Tensix consumes the current tile, and writes each
completed 16-row result over NoC 1. Its 64-byte mailbox uses monotonic
command/completion/acknowledgement sequences; the worker remains resident
between invocations and permits a new one only after the host acknowledges
completion or has audited a fault. After acknowledgement, it verifies each
queue is drained and rebases equal queue counters so another projection can
run. A version-2 mailbox shutdown request parks the resident worker after a
clean drain for verified unload. The standalone image builder produces a
freestanding image with no unresolved imports. `PioneerQwen35DataflowOwner.h`
specifies the host-side all-core sequencing and recovery contract, with a
passing offline mock. The bounded PCI helper is tested offline, but its
`PioneerSessionIO` binding, physical route/idle audit, and all-core graph
ownership remain to be implemented; the image has not been loaded or run on
the card.

`PioneerQwen35ProgramSchedule.h` builds a stable 120-core partition for a
whole projection. It assigns contiguous logical row ranges and splits a
core's work only at physical bank-fragment boundaries. The schedule is still
not consumed by the current Work image, so it makes no speed claim.

Tag76 added a checked one-tile lookahead to the active peer. Its plan test
passed 5,136 cases and the cross-build succeeded, but the hardware run faulted
before prefill. The peer started the next original-size weight-tile NoC read,
then fell through to the legacy synchronous `FetchBlock` call. Fault evidence
places a peer in that fetch path. The wrapper unloaded the client and restored
stable driver55 at generation32 without reboot. Tag76 produced no valid output
or decode measurement.

Tag77 fixes that dispatch fallthrough. The candidate cross-build and plan
test pass, and disassembly confirms that the Qwen35 prefetch path proceeds
directly to projection work. It produced two exact warm outputs and cleanly
restored stable driver55. Decode measured 0.120852 and 0.120861 tok/s across
the full 120-core layout, only about 0.25% above tag75. The peer completion
and proof phase still consumes about 96.75 s per request, while issue plus
ROOT matrix work consumes 55.80 s. The 100 tok/s goal remains about 827 times
above this result. The full TT reader/compute/writer program graph and
sharded activations remain unimplemented.

Tag90 tried to place the Qwen35 Work runtime descriptor and peer wake sequence
in the same 64-byte packet. Offline tests and cross-build passed, but hardware
faulted in the first projection before prefill. The peer reported projection
precheck reason `0x90`; the saved fault snapshot showed the descriptor was
eventually complete, which is consistent with the trailing wake sequence
becoming visible before preceding packet words. This race diagnosis remains
a hypothesis. The one-packet protocol is rejected and the Tag91 candidate
restores the previously tested separate descriptor-then-doorbell order. Tag90
did not produce output or a decode rate; the failure and recovery are recorded
in `benchmarks/qwen35-work-tag290-20261120/RUN.md`.

Tag90's fault was followed by a generic dispatch STOP failure at close phase
30. The driver retained the owner and set its cold-recovery latch; a cold power
cycle was then needed before the guarded stable-driver restore. The exact peer
or packet that prevented STOP completion is not established. Tag91 restores
the proven descriptor-then-doorbell path and completed two warm requests with
clean unload and stable restoration without reboot.

Tag92 adds a Work-only recovery path for the phase30 STOP failure. It requires
two complete all-core physical audits, a fault-parked ROOT with a stable fault
marker, each peer at either its prior wait loop or expected STOP park, exact
code and source proofs, and idle NoC queues before holding any core. Offline
close tests pass both payload builds, including mixed waiting/stopped peers
and negative cases that must quarantine without a reset. The Tag92 candidate
cross-build passes and retains Tag91's ROOT/peer images and client. It has not
been installed or tested on the card, so this is not yet a physical recovery
claim. Other retained-owner failures and other close phases still quarantine;
there is no general root-only recovery ioctl.

Tag91's latest hardware result is 0.123282 decode tok/s. The 100 tok/s goal is
about 811 times higher. Tag92 changes only the faulted STOP cleanup path and
does not claim a throughput gain. The next performance step remains an
executable resident device program with sharded activations between
projections and fewer ROOT/peer synchronization waves.

## 2026-11-20: rewrite checkpoint

The rewrite now has a resident per-core worker image, a stable 120-core
projection schedule, an all-core projection owner, and a service owner that
stages/verifies the image, waits for all workers, stops them, audits state,
restores saved L1/reset state, and resumes the prior fleet. The projection
owner now requires the IO adapter to authorize each program before it writes
invocations or publishes commands; denial leaves the sequence and device
untouched. `DataflowProjectionMatchesLayout` provides the concrete range gate:
it requires one exact manifest weight, two distinct declared activation
buffers, and the audited per-bank NoC routes. Its caller must already have
validated the full model manifest and physical routes. Tests reject forged
weight/input ranges, activation aliasing, and route mismatches. The
authorization state machine tracks the two ping-pong buffers: it requires an
initialized input, invalidates output before staging, and commits output only
after completion audit and acknowledgement. Four offline worker/owner tests
pass with AddressSanitizer and UndefinedBehaviorSanitizer, and the freestanding
RV32IMF target compile passes without atomics or unresolved runtime helpers.

This is still an offline prototype. The physical PCI IO adapter that binds the
validated model and audited routes, proves activation writes/readbacks, and
invokes this state machine has not been implemented; neither has Work-mode
integration. No rewritten projection has run on the P100A, so the rewrite has
no valid-output, warm-run, decode-rate, or physical-unload result. Next is the
PCI adapter and its route/idle/snapshot/recovery proofs, then a small verified
projection before model-graph integration or benchmarking.

The first bounded PCI L1 memory transport is now implemented as a standalone
driver helper. It only accepts the service text, queue state, invocation,
mailbox, and boot-word ranges; requires a held core for install and restore
writes; captures the full local-memory view and boot/reset state; and restores
and verifies that
snapshot while held. A fake-PCI test passes the bounds, idle-gate, snapshot,
and restore cases under AddressSanitizer and UndefinedBehaviorSanitizer. For
resident workers, it permits writes only to the invocation and the individual
command/acknowledgement words, requires reset to remain released, and asks the
platform adapter for the exact wait/receipt and idle-NoC proof before the
write. Worker-owned mailbox status fields remain read-only to the host. The
helper also implements the resident service owner's per-core snapshot calls.
Its stop path first audits all 120 cores, requests shutdown only from cores
running the exact resident image, waits for their stopped receipts, then holds
the fleet before restoration. The fake-PCI test mixes resident workers with
original dispatcher waiters and held cores, checks clean stop/restore/resume,
and rejects fleet resume when any snapshot is missing. It is now connected to
`PioneerSessionIO` under the separate driver60 build identity
(`2026112000010099`). The binding verifies the original all-core dispatch
images and wait receipts before takeover, validates the compiled service image
and local physical node ID while resident, and gates writes on stable ready
mailboxes, drained queues, and idle NoCs. It restores all saved L1 panels and
boot words before resuming the original reset states. The separate build
rejects both Qwen Work implementations at compile time.

The offline driver60 cross-build, reload-guard build, and default-driver
control build pass. Candidate SHA-256:
`160a0b85cbe6f01c9ab6a1f3469da94a44f67c96090a2e6bcad72656844530e8`; service
text SHA-256 remains
`10d9737cb1835c36acc546d778aee96f68c276ba5651f569f1622d25cb344dd7`. The
PCI mock passes the all-core capture, stop, restore, and resume audit. The
binding covers install and clean unload only; model upload, projection
authorization/auditing, in-flight projection recovery, and token decoding are
still unimplemented. No image has been loaded on the card and no rewrite speed
has been measured.
The standalone service image builder completes with no imports, a 4-byte boot
stub, and 25,532 bytes of worker text (SHA-256
`10d9737cb1835c36acc546d778aee96f68c276ba5651f569f1622d25cb344dd7`). This
confirms the updated shutdown-capable freestanding image only; it has not been
loaded on the P100A.

The driver60 binding now has a public, root-only support/query/install/close
protocol. INSTALL prepares the all-core dispatch wait lease internally and
then installs the resident dataflow service; QUERY reports its lifecycle and
projection sequence; CLOSE audits and restores the previous core state. The
rewrite driver rejects the generic dispatch RUN opcode, so this interface has
no route back to the old inference path. The offline driver60 cross-build
passes with this control path; candidate SHA-256:
`da07aeca4e6c57e146fc87d3c241171461e25a60409fa9e14d66b2c625a78d2a`.

The rewrite now has root-only model-bind, activation-seed, projection, and
recovery controls. Model bind validates the full 4B manifest against the
initialized-page ledger before preparing the all-core dispatch lease, then
binds an immutable manifest copy after the route proof. Activation seed moves
caller-supplied finite float rows into only the declared activation extent,
page by page, using the checked bank transport and readback; it does not
perform model arithmetic. The projection request contains only layer, role,
and activation-slot indices. The driver builds its own 120-core schedule from
the immutable manifest and route table. The projection owner now audits the
terminal mailbox/queue/image state before acknowledgement and marks the output
usable only after every worker returns ready. Activation authority tracks the
number of initialized rows so a short projection result cannot feed a wider
projection. Recovery double-audits the whole fleet before acknowledging
terminal workers; uncertain or non-idle NoC state remains quarantined. A
root-only activation-read opcode now reads only initialized float rows through
the checked resident-bank page transport, after an all-120-core idle audit and
before a second idle audit. The support ABI advertises readback, matrix
projection, device token embedding, and hidden RMS normalization as
input/layer primitives; it does not advertise token generation.

## Current rewrite progress (2026-11-20)

The device-side Q6_K embedding-panel decoder and manifest-bound schedule are
now executed by the resident worker command. A token lookup is split into 160
output panels across all 120 workers (40 handle two panels, 80 handle one).
Workers read only the needed Q6_K tiles through NoC 0, unpack their assigned
panels locally, and write disjoint activation rows through NoC 1. The driver
now has a root-only `EMBED_TOKEN` operation, verifies the request against the
bound manifest, stages and reads back each worker invocation, audits all 120
terminal receipts and queues, and marks the activation ready only after clean
acknowledgement. Its support response advertises token embedding and hidden
RMS normalization as input/layer primitives; neither is token generation.

The hidden-width RMS path is now manifest-bound and dispatched by the resident
worker. Core 0 computes the reference-compatible scale and publishes a
sequence/checksum-validated 64-byte record in an unused activation group.
Every core waits for that record, reads its own input and learned-weight panel,
and writes its disjoint output panel. The builder binds only F32 hidden
normalization weights, distinct activation slots, audited bank routes, and a
scratch group beyond the 2560 output rows. The root-only `RMS_NORM` control
uses the same invocation readback, fleet receipts, queue audit, clean
acknowledgement, and activation commit as embedding and projection.

ASan/UBSan fixtures cover exact hidden RMS math, descriptor validity and
all-120-core output coverage, worker simulation, authority commit, and a
resident-service sequence containing projection, embedding, and RMS. The
RV32IMF role compile passes without A atomics or unresolved runtime helpers.
The offline driver60, reload-guard, and default-control builds pass; the
driver60 binary SHA-256 is
`de0d340564d71168b8909e0f38ee061f5a7ea120374f622d94cd2d7044c0040c`, and the
service-image text SHA-256 is
`025c0012bbc31697ddd181cc802dc796e5ced0cfb2431a699587c3ffec93ce7e`.

The rewrite model-bind ABI now carries a separate, validated graph-workspace
sidecar while keeping the retained two-buffer model-layout ABI unchanged. The
sidecar reserves an FP32 residual tensor (Hidden rows) and an FP32 up-projection
tensor (Ffn rows) after the two existing Ffn-sized activation spaces. Its
builder replays the pinned activation allocator and checks exact placement;
model bind checks sequential bank extents, untouched page-ledger state, and
the existing per-bank workspace limit before authority retains the immutable
sidecar. ASan/UBSan activation-plan and dataflow-authority tests pass, and the
GGUF manifest test compiles with positive and tampered-sidecar checks. The
driver60, reload-guard, and default-control builds pass; the updated driver60
binary SHA-256 is
`bbaa3cfab9d9a9c5333dc32c091162879619a2fd323980d836cf51a6d26d3fd7`.

The projection control accepts graph output selectors for the exact layer Up,
recurrent QKV, and recurrent gate tensors. Each selector maps to its matching
manifest-bound sidecar; recurrent targets are limited to non-dense layers and
their named roles. Readiness is tracked per sidecar so beginning or recovering
one projection cannot mark another scratch tensor valid. The normal 120-core
projection invocation and Tensix path are reused. ASan/UBSan checks cover the
Up/QKV/gate target mapping, exact role authorization, and readiness transitions.
The Haiku RV32IMF role compile and offline driver60, reload-guard, and
default-control builds pass. This enables recurrent QKV/gate projections;
recurrent convolution, delta-state math, state IO, and the complete attention
path remain unimplemented.

The device-side SiLU×Up operation is implemented and pushed in `8ed176883c`. Its
manifest-bound program divides all 576 sixteen-row panels among all 120
resident workers. Each worker reads gate and Up panels over NoC, computes
SiLU(gate)×Up on the device, and writes the gate activation in place. The
root-only `SILU` control validates that the exact Up projection and gate
activation are ready; its all-core owner stages/readbacks descriptors, checks
terminal receipts, runtime state, and drained queues, then commits the gate
activation. An error invalidates the gate and Up readiness before recoverable
service close. No host inference or fallback path was added.

ASan/UBSan math, descriptor coverage, worker simulation (each panel written
exactly once), authority, and 120-core owner checks pass. The RV32IMF target
compile passes without A atomics or unresolved runtime helpers. Offline
driver60, reload-guard, and default-control builds pass; the driver60 SHA-256
is `d8435142c513f9b94290a706a17d440449fea8b8dd957c27ece2bf128a9873f2`.
These checks do not include a physical run. The residual save/add operation
is implemented and pushed in `019b7fb29e`. Its manifest-bound schedule assigns
all 160 Hidden-width panels over the 120 workers (40 cores handle two and 80
handle one). `SAVE` copies the activation into graph residual scratch; `ADD`
adds the saved residual into the activation in place. Authority tracks
residual readiness separately, consumes it before add, and commits only after
the all-core invocation, receipt, runtime, and queue audit completes. The
root-only `RESIDUAL` opcode exposes both modes without host math or fallback.
ASan/UBSan worker, authority, and owner checks pass; the RV32IMF compile and
offline driver60/reload-guard/default-control builds pass. The driver60
SHA-256 is
`5b1aff677a77cc86b75e725e0bd16c2e2a2c34aeb3b277cabbe5164be1c0961a`.
`DataflowFfnSequence`, pushed in `2a2405752a`, now composes residual save,
post-attention RMS, Gate/Up Tensix projections, SiLU×Up, Down projection, and
residual add behind a rewrite-only root opcode. Host ASan/UBSan checks confirm
ordering, invalid request handling, and stopping at the first failed command.
The Haiku RV32IMF
compile and offline driver60/reload-guard/default-control builds pass; the
driver60 SHA-256 is
`5b59a99ea3346af23399ec273bd810c3f9730bb4f5aa8c8cce0c131264045ed9`.
This sequence only submits validated resident-worker operations; it adds no
host tensor math or legacy Work fallback. The next rewrite work is recurrent
and dense attention, recurrent/KV state, and full decoder output. The full
GGUF manifest test was not run because no local pinned-model path was
available.

Checkpoint `ef1279b585` extends the checked graph-workspace sidecar from two
to six FP32 regions: residual, FFN Up, recurrent QKV, recurrent gate, Alpha,
and Beta. Manifest validation checks their shapes and ordered placement, and
the model-bind ABI is version 3. Checkpoint `cd35b0db45` adds exact graph
projection selectors and per-buffer readiness for recurrent QKV and gate
weights, reusing the resident 120-core Tensix projection path. The projection
authority/program ASan/UBSan check, RV32IMF role compile, and offline
driver60/reload-guard/default-control builds pass. Driver60 SHA-256:
`35c2c1e0f5ae691f5943ec56aa18a21a90e3a5bb69c3c691cb919696bf08b90a`.
Recurrent convolution, delta-state math, Alpha/Beta projection, dense attention,
KV/state IO, and token output remain to be implemented. The full GGUF fixture
test was not run because no local pinned-model path is available.

This remains a rewrite prototype. The recurrent/dense model graph, state
updates, tied-vocabulary readout, tokenizer client, and generation loop are
not integrated. No model has been loaded on the Pioneer, no rewritten
projection or embedding has run physically, and there is no valid generated
text, decode rate, or physical unload result yet. The Pioneer remains
untouched. Work remains focused on completing this rewrite before benchmark
and assistant integration.

## Recurrent convolution rewrite checkpoint `a769eea54c` (2026-11-20)

The recurrent path now has a manifest-bound four-tap convolution program,
resident per-core worker operation, authority commit/abort handling, an
all-120-worker owner sequence, and a rewrite-only driver ioctl. Each core
handles four or five 16-channel panels from the 512-panel QKV tensor. It reads
the current QKV values, four convolution coefficients per channel, and (after
position zero) the previous three values from NoC 0; then applies the causal
convolution and SiLU on the device worker and writes the alternate history
slot and transformed QKV over NoC 1. The preceding QKV projection uses the
existing Tensix matrix path. This channelwise convolution is firmware scalar
math, so it is not evidence of a Tensix matrix operation.

The offline test checks zero-history position 0, warm history position 1,
ping-pong state selection, exactly-once coverage over all 512 panels, authority
state transitions, and owner orchestration. ASan/UBSan host tests, the
RV32IMF target compile, and offline driver60/reload-guard/default-control
builds pass. Driver60 SHA-256 is
`15e433e1b5c15fa1c2bba19255d9268c8b0e2f91e1e6b4826f518ed5383b18c2`.
This has not been loaded or run on the Pioneer. Delta-rule state update,
Alpha/Beta projections, dense attention, state/KV handling, final vocabulary
readout, and generation remain open rewrite work; benchmarking and assistant
integration remain deferred.

## Alpha/Beta projection checkpoint `281ca54aab` (2026-11-20)

The recurrent Alpha and Beta output slots now map to their exact manifest
weight roles and reserved graph-workspace buffers. The Tensix projection
builder supports small outputs with fewer active matrix workers while keeping
the all-120-worker resident command, receipt, and acknowledgement barrier.
For each 32-row Alpha/Beta projection, two workers own the 16-row panels and
the other 118 workers validate the command and complete without reading the
full input or touching Tensix. Offline authority/program checks and the
mocked all-core owner path pass under ASan/UBSan, as do recurrent convolution
checks and the Haiku RV32IMF role compile. Offline driver60 SHA-256 is
`a001c424f14e1c09dc8c67dba326732bcc7dc33b475941b1477b8cc971e2e59c` and
service-image text SHA-256 is
`507aa854644964ec091fb7a19271d87edcad0dbf794481125ff0eda593db76b2`.
No rewritten code has run on the Pioneer. Delta-state math, dense attention,
state/KV IO, final vocabulary readout, and generation remain before the
hardware benchmark and assistant integration phases.

## Recurrent position guard `307c9d134b` (2026-11-20)

The rewrite authority now tracks the next recurrent position independently
for each layer. It admits only position zero at request start and increments
after an audited convolution commit; a replay, gap, or out-of-order position
is refused. `ResetRecurrentState()` resets this bookkeeping and invalidates
recurrent graph scratch at the request boundary. It leaves the resident
ping-pong memory in place: position zero must ignore the prior request's
cells, and the convolution worker already substitutes zero history on that
position. The delta-state worker now likewise substitutes zero for its prior
state slot at position zero. ASan/UBSan tests cover position advance, replay
rejection, reset, and reprojection. The Haiku RV32IMF role compile and
offline driver60/reload-guard/default-control builds pass. Driver60 SHA-256:
`a7cd35960b48c7844910e8f2f0df72b661ce19dd014d8b5ca4c1f96d4a715d15`.
This is offline evidence only.

## Delta-state worker `221022cc34` (2026-11-21)

The rewrite now builds and dispatches the recurrent delta-state operator
through the resident 120-core service. Its validated descriptor binds the
current QKV, gate, Alpha/Beta projections, learned decay/bias vectors, layer,
position, and alternate state slots. At this checkpoint, the 256 state panels
were divided across the 120 workers. TRISC0 firmware performed Q/K
normalization, decay and beta gates, prediction, state update, and readout;
model projections continued to use the Tensix matrix path. Position zero used
zero state regardless of stale ping-pong memory.

The authority requires all matching projections and convolution to commit
before delta dispatch and advances recurrent position only after the all-core
owner audit and acknowledgements. A driver opcode exposes the command.
ASan/UBSan arithmetic, descriptor, authority, and owner fixtures passed; the
Haiku RV32IMF worker compile passed. The 56,760-byte service image fit its
57,344-byte L1 limit at that checkpoint. No Pioneer access, silicon output, or
throughput result was produced.

## Delta RMS and SiLU gate fusion `061aa5c8ef` (2026-11-21)

The delta worker now reads the learned DeltaNorm vector and recurrent gate
projection, normalizes each complete head with the pinned Qwen35 RMS rounding,
applies the gate sigmoid, and stores gated values back to the QKV V region.
One worker owns each of the 32 heads and all eight state panels for that head,
so no partial RMS reduction or in-place cross-core race is required. All 120
workers still receive and acknowledge the command; matrix projections use all
120 Tensix engines.

The ASan/UBSan arithmetic check compares all 128 outputs bit-for-bit against
the root RMS-plus-SiLU reference. The program/authority/all-core owner check
and RV32IMF worker compile pass. The size-optimized service image is 43,964
bytes with no unresolved imports. Offline driver60 SHA-256:
`d523169a4c46c51406a7d2c5b63847383095648e23681866b81b230ff4596578`;
service text SHA-256:
`8363fdcc559620eee9553a37c8061ab8ce9e7166595e90120dec1d277eca3d0f`.
No hardware output or performance result exists. Recurrent output projection,
dense attention/KV, final vocabulary readout, and token generation remain open.

Hardware benchmarking and assistant integration remain deferred until the
rewrite graph is implemented and offline-validated.

## Recurrent output projection `00b34e48eb` (2026-11-21)

RecurrentOut now runs through the existing Tensix projection worker using the
V channels retained in the recurrent QKV workspace. The invocation carries a
row offset, and the TRISC0 reader maps that subrange across the source's
manifest-bound fragments. The authority requires the same layer's completed
delta step, invalidates the output before dispatch, then consumes QKV after
projection commit. It rejects shifted offsets and repeated projection after
commit. All 120 matrix engines own output panels; all 120 resident workers
still participate in command and receipt auditing.

The ASan/UBSan recurrent delta-program/authority fixture and existing
projection/authority fixture pass. The Haiku RV32IMF compile passes without A
atomics or runtime helpers. The service image is 44,224 bytes, has no unresolved
imports, and fits its 57,344-byte region. Offline driver60 build tag
`2026112000010099` passes with SHA-256
`e39be4fb33c5d614cc8959d7dd8a5c60510fe33c4ce6960d73c759c1c0af378d`; service
text SHA-256 is
`7eea8370b070336d98ffd28897e2ce44fec519249f533b1e83506f80da58f950`.
Dense attention/KV, full decoder orchestration, final vocabulary readout, and
generation remain. No Pioneer run or throughput measurement has been made.

## Recurrent decoder layer sequence `cd6c25e985` (2026-11-21)

The rewrite now exposes one complete recurrent decoder layer sequence through
a new root ioctl and build tag `2026112100010100`. It performs residual save,
attention RMS, the QKV/gate/Alpha/Beta Tensix projections, convolution, delta
state update, V-slice RecurrentOut projection, attention residual add, and the
existing feed-forward sequence. The root only constructs authorized
descriptors and submits resident worker commands; it does no tensor math. The
sequence rejects dense layers and invalid positions, stops on the first failed
stage, and reports the nested FFN stage.

ASan/UBSan tests cover complete ordering, invalid-layer rejection, and stopping
after delta failure. The Haiku RV32IMF compile passes without A atomics or
runtime helpers. The offline driver60 build at tag `2026112100010100` passes
with SHA-256
`057b487b6543f4103934e8c24bc4f05a0af939b35d2013f4fe74b4e53c0772bc`; reload
guard and default-control builds pass. Dense attention/KV, final vocabulary
readout, and token generation remain. No Pioneer run or throughput result is
available.

## Warm GDN simulator state audit (2026-12-05)

Added an isolated warm-layer export for recurrent state after the terminal
120-worker audit. The regenerated layer-5 fixture passes the independent
13-record replay/layout test. The simulator completed the replay and exported
both recurrent state buffers; its layer output still differs from the CPU
reference on 861/2,560 rows (maximum absolute error `8.18222761e-05`).

The simulator's position-one GDN state output matches the saved CPU GDN
capture across all 524,288 floats, with maximum absolute difference
`1.1920929e-07`. This narrows the remaining layer-output mismatch beyond the
large recurrent state update, but does not yet validate the GDN readout or the
full layer. The simulator's 29.9 million instructions / 211.9 simulated
seconds is not a hardware throughput measurement. No Pioneer access,
rewritten end-to-end output, 100-token/s result, or hardware benchmark was
produced; benchmark and Assistant integration remain deferred.

Follow-up: a six-record slice that stopped after delta normalization compared
the normalized/gated simulator buffer against the CPU's pre-normalization GDN
output; that comparison was invalid and is not evidence of a math failure. A
new five-record slice now stops after the raw recurrent update and compares
the correct 4,096-value CPU GDN output. All values match, maximum absolute
difference `6.51925802e-09`; the simulator also exports the post-update state,
which matches the CPU capture to `1.1920929e-07`. The 9.1 million instructions
and 63.7 simulated seconds are simulator diagnostics, not tokens/sec. The
existing full-layer mismatch remains unresolved and now lies downstream of
the validated raw GDN output; gated normalization and later layer work still
need separate CPU comparisons. No hardware was accessed.

The normalized/gated output was then checked against a formula oracle built
from the captured CPU raw GDN vector, the captured `z` gate projection, and
the pinned model's `blk.5.ssm_norm.weight` tensor. The worker output differs
by at most `9.6823673e-07` across 4,096 values, with no errors above `2e-5`.
This is an independent arithmetic check, not a captured CPU output tensor.
The remaining `861/2,560` full-layer output mismatches are downstream of the
raw GDN readout; RecurrentOut projection, residual, and FFN boundaries remain
to isolate against CPU traces.

## Warm layer-5 downstream slices (2026-12-05)

Added isolated fixture modes for the recurrent V-slice output projection and
the FFN-only tail, with record/layout checks for the cropped 4,096-row
projection input. The fixture generator compiles with warnings as errors; its
recurrent projection slice and FFN-only slice both pass the independent
120-worker record/layout auditor. The service runner's Python syntax check and
`git diff --check` also pass.

The recurrent output projection matches the CPU `linear_attn_out` trace across
all 2,560 values (maximum absolute error `1.1920929e-07`). The simulated
attention residual differs from its CPU trace by at most `5.7220459e-06`.
As a stronger isolation, a fresh resident-image replay injected the
CPU-derived normalized/gated GDN vector into the recurrent projection; all
2,560 outputs again matched the CPU trace within `1.1920929e-07`. That replay
reported 21.6 simulated seconds, which is not a decode-throughput result.
Running the FFN slice with the CPU residual matches the CPU layer output within
`1.63912773e-07`; running it with the simulated residual is bit-exact with the
previous full TTSim layer result. This localizes the existing full-layer
`861/2,560` output mismatch (maximum `8.18222761e-05`) to the small upstream
residual difference being propagated by the FFN, rather than an independent
FFN mismatch. The localization is supported by the boundary comparisons, not
a proof of the specific rounding source.

A separate scalar recheck initially used RMS epsilon `1e-5`, which was wrong
for this pinned model. The GGUF metadata and model log specify `1e-6`. With
GGML's float-product/double-sum RMS order and scalar float SiLU, the CPU
normalized/gated oracle is reproduced within `1.1920929e-07`; the TTSim
normalized/gated output differs from that scalar oracle by at most
`8.34465027e-07`, with no values above the established `2e-5` slice tolerance.
The earlier `9.6823673e-07` formula-oracle comparison remains consistent with
this result. The incorrect-epsilon probe was an analysis mistake, not a
driver or model-code change.

These isolated warm slices still do not constitute a complete decode. The
full two-position TTSim run remains numerically divergent at layer boundaries
and did not produce two valid warm model outputs. Dense attention/KV and the
final vocabulary/token-generation path remain open rewrite work. No Pioneer
hardware was accessed, no physical timings or 100-token/s result exist, and
model-load/prompt/decode reporting plus clean hardware unload remain
unverified. Benchmark and Assistant integration remain deferred.

Follow-up: added a dedicated `--delta-readout` slice that stops after the
normalized/gated GDN output and exposes only its 4,096-value V slice. The
generated warm layer-5 fixture passes the independent 120-worker record and
layout audit. A resident-image replay using the layer-4 input and audited
layer-5 warm state matches the current-source CPU `trace-final_output-5.bin`
across all 4,096 values, with maximum absolute error `8.34465027e-07`; the
service also confirms its injected-fault record is intentionally rejected.
The replay's 7.6 million instructions / 54.6 simulated seconds are simulator
diagnostics, not physical throughput. This validates the GDN readout boundary
but does not resolve the small attention-residual difference that the FFN
amplifies in the full layer. No Pioneer hardware was accessed; end-to-end
decode, 100-token/s, physical timing, and clean unload remain unverified.

## Layer-5 recurrent gate projection boundary (2026-12-05)

Added a recurrent-gate projection fixture and its independent layout and
service checks. The 4,096-row gate projection slice passes the 120-worker
record/layout audit. A separate attention-RMS slice matches the same-input CPU
trace exactly across 2,560 values. Feeding that exact normalized input to the
gate projection produces a maximum absolute difference of `3.33786011e-06`
over the 4,096 gate outputs (`3,787` values differ; RMS error
`3.70608686e-07`). The first measured divergence is therefore the recurrent
gate matrix result itself, after an identical normalized input reaches the
projection. Its precise arithmetic source remains to be isolated.

The rest of the layer-5 boundary checks now separate cleanly: raw GDN output
matches the CPU trace within `6.51925802e-09`; normalized/gated GDN output
differs by at most `8.34465027e-07`; RecurrentOut using the exact simulator
GDN vector matches its CPU projection within `4.47034836e-08`; and residual
addition matches the sum of the injected input and simulator projection within
`1.78813934e-07`. The gate projection difference propagates to a `5.60283661e-06`
RecurrentOut difference and the existing `8.18222761e-05` full-layer output
mismatch. These are simulator/reference checks, not physical timings. No
Pioneer hardware was accessed; full decode, two valid warm outputs, 100-token/s,
physical timing, and clean unload remain unverified.

The normalized layer-5 activation was then quantized independently by the
TTSim Q8_K packer and llama.cpp's `quantize_row_q8_K_ref`. All 10 256-value
blocks were byte-identical (including scales, sums, and quantized values).
This rules out activation quantization and Q8_K packing as the source of the
gate projection difference. The next localization target is the Q4_K matrix
dot and its per-group affine accumulation. This remains simulator-only evidence;
the Pioneer was not accessed.

Follow-up: the Q4_K gate arithmetic was reconstructed from the recorded
per-core weight assignments and all 4,096 gate outputs. A software emulation
of the Tensix 16-value panel order and FP32 affine steps matches TTSim
bit-for-bit across all outputs. A separate emulation of llama.cpp's generic
Q4_K/Q8_K integer-bucket dot matches the CPU trace within `1.90734863e-06`
maximum absolute error (`2.38094668e-07` RMS). TTSim versus the CPU trace has
the previously measured `3.33786011e-06` maximum (`3.70608686e-07` RMS).
This resolves the gate projection boundary: the Q4_K layout and matrix result
are consistent, and the remaining small delta follows the different FP32
accumulation order. It does not explain the full-layer mismatch. The next
numerical boundary is the recurrent normalization/gating output feeding the
residual; its simulator output differs from the CPU trace by up to
`8.34465027e-07`, and the attention residual by up to `5.24520874e-06`.
No Pioneer hardware was accessed.

Follow-up: re-evaluating the saved raw GDN vector and `z` gate through the same
`PioneerQ38GdnGatedNormHalf` arithmetic reproduces the simulator's normalized /
gated output within `1.49011612e-07` maximum (`7.74595458e-09` RMS). Feeding
the CPU raw GDN vector and CPU `z` trace through that arithmetic reproduces
the CPU `trace-final_output-5.bin` within `1.19209290e-07` maximum
(`2.93047743e-09` RMS). This confirms the normalization/gating kernel; the
remaining normalized-output and residual drift comes from upstream input
differences, led by the Q4_K `z` projection's FP32 accumulation order. The
full-layer output mismatch is still open.

Follow-up: an offline numerical oracle also combined each pair of 16-value
Tensix panels into a single 32-value Q4_K group before applying the affine
scale, matching the quantization group's width. This did not improve the
gate projection against the CPU trace: maximum error changed from
`3.33786011e-06` to `3.81469727e-06`, while RMS changed from
`3.70608686e-07` to `2.92748828e-07`. The existing panel-by-panel arithmetic
remains the closer maximum-error result; the layer-5 full-output mismatch and
the layer-7 activation-threshold divergence remain unresolved. No inference
code was changed and no Pioneer hardware was accessed.

Follow-up: a separate all-4,096-row oracle compared a different operation
order. It first accumulates the integer Q4_K `scale * dot` for each 32-value
group, then applies the FP32 Q4_K and Q8_K block scales and the per-block
minimum correction. Against the CPU trace, this candidate reduced maximum
error to `1.90734863e-06` and RMS to `2.17701792e-07`, from the current
TTSim-vs-CPU `3.33786011e-06` maximum and `3.70608686e-07` RMS. This is a
software emulation from the actual recorded weights and activation; it has not
been implemented in SFPU, run in TTSim, or checked through the full layer. It
is a candidate for the next Tensix arithmetic prototype, not a validated fix.

Follow-up: a block-level variant of that oracle keeps one integer
`sum(scale_g * dot32_g)` and one `sum(minimum_g * activation_sum32_g)` per
output row and Q4_K block, then applies the FP32 weight and activation scales
once per block. Across all 4,096 recurrent-gate outputs, its CPU-trace error
is `1.90734863e-06` maximum and `1.97523858e-07` RMS. This is lower RMS than
the per-group affine order above (`2.17701792e-07`) and the existing
Tensix-panel-order emulation (`3.70608686e-07`), with the same `1.90734863e-06`
maximum as the per-group oracle. It uses actual recorded weights and
activations, but remains offline arithmetic only: it has not been implemented
on a Tensix worker, run in TTSim, or checked through a full layer. It is a
concrete candidate for a compile-guarded compute-path prototype; it does not
resolve the full-layer mismatch or the layer-7 activation-threshold drift.

## Q4 block integer candidate on 120-worker TTSim (2026-12-05)

The candidate is now implemented in the resident compute worker behind
`PIONEER_QWEN35_Q4_BLOCK_INTEGER_CANDIDATE`. Tensix MVMUL continues to produce
every 16-value panel dot; each worker's RISC-V core pairs adjacent panel dots,
accumulates the Q4 group scale/minimum in integers for one 256-value block,
and applies the Q4_K and Q8_K block scales. The compact builder rejects this
option for profiled or qualification images and emits an explicit marker for
the non-loadable unprofiled TTSim image. The 260-byte per-worker state is
64-byte aligned and statically bounded to the unused L1 range between queue
records and weights.

The matching dense-K/V image passed the compact builder, including its
`8112/8192` resident stack envelope with the candidate helper counted. A
layer-5 recurrent-gate projection slice then passed on all 120 TTSim workers.
Against the captured same-input CPU trace, all 4,096 values are within the
`2e-5` scaled tolerance (maximum absolute error `1.90734863e-06`, RMS
`1.97523858e-07`); the error statistics match the offline candidate oracle.
The default compact image also builds with the candidate macro absent and
retains its `8016/8192` stack envelope. These are one-projection simulator
results. The full layer, warm decode, physical hardware, and 100 tokens/s
remain unverified.

## Candidate warm layer-5 continuation (2026-12-05)

The candidate was replayed through the complete warm layer-5 fixture with the
audited first-position recurrent state and the exact TTSim layer-4 activation.
The full layer still fails at `861/2560` rows (maximum error
`8.18446279e-05`, RMS `2.09192403e-05`), effectively the baseline's
`8.18222761e-05` / `2.09200889e-05` failure. The candidate projection changes
the result but does not correct it.

The matching attention-only continuation passes all 2,560 CPU attention-
residual rows within `5.7220459e-06`. The FFN-only continuation given the CPU
residual before normalization matches the CPU layer output within
`9.68575478e-08`; given the candidate's simulated residual, it reproduces the
candidate full-layer output bit-for-bit. These checks localize the boundary
failure to the small upstream residual difference propagated through the FFN.
They do not identify the source of that residual difference. All runs were
simulator-only and ended at the intentional fault record; their simulated
times are not model throughput. No Pioneer hardware was accessed.

## Explicit fused GDN accumulation candidate (2026-12-05)

Added a TTSim-only candidate that uses explicit fused multiply-add for the
GDN prediction, state-update, and readout accumulations. Its unprofiled
non-loadable image built with an `8112/8192` resident graph stack envelope.
On warm layer 5, it reduced the attention-residual maximum error slightly
(`5.24520874e-06` versus `5.7220459e-06`), while the full-layer boundary still
failed at `861/2560` rows and its maximum error moved slightly up to
`8.18520784e-05`. This experiment does not validate the hypothesized FMA
rounding fix; keep the variant diagnostic-only and continue tracing the
residual difference. No Pioneer hardware or throughput measurement.
