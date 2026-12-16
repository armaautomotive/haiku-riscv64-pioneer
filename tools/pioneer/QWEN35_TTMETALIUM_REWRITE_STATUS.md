# Codex takeover, 2026-12-15

The V100 Hermes run has exited. Its checkpoint, source overlay, simulator
evidence and offline comparisons are captured in
[the takeover record](v100-hermes-handoff-20261215/TAKEOVER.md).
The eight-position teacher-forced run passed state accounting but returned
**NOT A PASS** for numerical differences. No physical run or throughput has
been established. Review the overlapping source changes before integrating
the Hermes overlay.

# Latest offline checks, 2026-12-06

## Q4 gate/up dispatch isolation (2026-12-06)

The full replay using the earlier down-only dispatch image is still running;
it is not a test of the current source selection. The original mixed selection
sent every Q4 projection except the 9,216-input down projection through the
standard path, changing projections that had matched in the prior candidate.
The source now selects the Q4 block-integer candidate for Q4 projections
except the specific 2,560-input by 9,216-row FFN gate/up shape. This retains
the candidate for the other projections while avoiding the observed gate/up
near-half quantization crossing. The exception is based on the layer-19
isolation evidence and is not yet validated over a full replay.

Built a new unprofiled 120-worker TTSim witness with the dense-K/V fixture
markers and replayed the isolated layer-19 FFN slice using the actual recorded
attention residual. All 2,560 output values match the verified CPU continuation
reference; maximum absolute error is `2.38418579e-07`. The five graph steps took
91.0 simulated seconds at 134.0 KHz. This is simulator instruction throughput,
not decode tokens/sec; the image is explicitly non-loadable and no Pioneer
hardware was accessed. The full prompt and warm replay with this narrowed
dispatch remains to be run after the earlier diagnostic exits.

## Follow-up: isolate Q4 down-projection accumulation (2026-12-06)

Rebuilt the unprofiled, non-loadable candidate with Q4 down-projection
accumulation performed group by group instead of combining all integer group
dots before applying the floating-point scale. Replayed the exact layer-19
down-projection fixture on 120 TTSim workers with the TTSim-derived SwiGLU
activation. It still differs at 358/2,560 outputs with the same maximum
absolute error, `4.89130616e-05`, as the earlier candidate. The output remains
finite and in the expected range. This rules out that accumulation regrouping
as the source of the mismatch; the Q8_K activation representation produced
from the slightly different gate/up/SwiGLU values remains the leading cause.
The experiment was reverted and left no source change. Captured output:
`/private/tmp/q35-layer19-down-groupfp-signed-output-20261206.bin`. Simulation
only; not a device run or a tokens/sec measurement.

## Follow-up: separate projection rounding from SiLU (2026-12-06)

Ran the CPU layer-19 gate/up traces through the rewrite's host implementation
of `DataflowSiluProduct`, then fed that 9,216-value activation to the same
120-worker TTSim down-projection slice. The SiLU values differ from the CPU
trace by at most `1.1920929e-07`; Q8_K packing changes 13/36 block-scale words
but no quantized operand words; the down projection passes all 2,560 outputs
with maximum absolute error `1.78813934e-07`. This shows those scale-word
rounding differences alone do not cause the layer failure.

With the TTSim-produced gate/up projections, Q8_K packing changes 26/36
scales and one operand word. The changed word is in activation block 25; its
scale changes from `0x3ab18252` to `0x3ab18253`, and input values at lanes 6524
and 6525 differ from CPU by only `-5.96046448e-08` and `1.1920929e-07` in the
gate projection, and `-1.49011612e-08` and `-4.47034836e-08` in the up
projection. The down projection then reproduces the `4.89130616e-05`
discrepancy. This narrows the cause to gate/up projection rounding before
SwiGLU/Q8_K; it does not yet identify an arithmetic change that fixes it.
TTSim only; no hardware or throughput result.

Built a second isolated Q4 candidate with group-wise float accumulation and
replayed the layer-19 gate and up projections. They pass all 9,216 outputs at
maximum errors `9.53674316e-07` and `8.34465027e-07`; the generated SwiGLU
activation is within `8.34465027e-07` of CPU. Q8_K still changes one operand
word in block 25 even though that block's scale now matches exactly. At lane
6525, the CPU gated value quantizes from `-33.5000125` to `-34`, while the
candidate value quantizes from `-33.4999932` to `-33`. This confirms the
remaining block-25 mismatch is a near-halfway quantization crossing caused by
small gate/up projection errors. Group-wise accumulation does not resolve it.
The image and exports are simulator-only and non-loadable.

## Full-model status and layer-19 isolation

The two-position, 32-layer Q4 block-integer TTSim replay has exited. It
selected tokens `261` and `89598`, both matching the CPU reference, but neither
position passed final-hidden comparison. Position zero differs at 2,558/2,560
values (maximum absolute error `0.425130367`); position one differs at
2,558/2,560 values (maximum absolute error `0.191139668`). Matching token IDs
do not qualify these as valid outputs. The prompt replay also reaches layer 31
but fails its final hidden comparison. The completed two-position simulation
reported 1,553,600,000 instructions over 11,546.6 simulated seconds (about
134.6 KHz); this is simulator instruction throughput, not decode tokens/sec.
The old command-session handles are no longer live. These are simulator-only
results; no Pioneer inference or performance is established.

The exact-input CPU continuation audit passes every checked boundary except
dense layer 19. Its FFN-only slice still differs at 357/2,560 values, with
maximum absolute error `4.89130616e-05`, when given the exact TTSim attention
residual and compared with a CPU continuation using that same residual.
Substage checks now show:

- Layer-19 attention-only slice: all 2,560 values pass, maximum error
  `3.81469727e-06`.
- FFN RMS output: exact match.
- Gate and up projections: 9,216 values each pass, maximum errors
  `1.07288361e-06` and `5.96046448e-07`.
- Down projection: with the exact CPU gated activation as input, all 2,560
  outputs pass, maximum error `2.38418579e-07`.
- Recomputed SiLU using the exact TTSim gate/up projection outputs and the
  rewrite's `DataflowSiluProduct`: the resulting 9,216 values remain within
  `7.15255737e-07` of the CPU SiLU trace. Feeding this activation to the
  isolated TTSim down projection reproduces the FFN discrepancy: 358/2,560
  rows differ, maximum error `4.89130616e-05`.
- Comparing CPU and TTSim-derived gated activations after the production
  Q8_K packer shows 26/36 activation block scales differ (maximum relative
  difference `8.44649151e-07`), with one packed operand word differing.
  This strongly points to small upstream projection rounding differences
  changing Q8_K block scales before the down projection. Direct TTSim SiLU
  execution is still unverified, so the scale sensitivity is the leading
  mechanism, not a fully isolated runtime cause.

The layer-slice builder and validators now support the prompt fixture's
425-step stream and isolate the FFN down projection. A separate direct SiLU
TTSim run failed during worker startup before the operation, so it supplies no
numerical result. No hardware was accessed.

## Deployability and hardware gate

The rewrite is still not ready for Pioneer Work mode. Before any card access,
the strict, pinned Haiku SSH preflight was repeated read-only: hrev99999 was
reachable; the prior inference/diagnostic process was absent; stable driver55
reported generation 1, `quiesced0 cold0 active_owner0 open_count1 guard1`; and
the known 4B and 27B trial locks were absent. The 27B GGUF remains at
18,973,870,528 bytes and the pinned 4B GGUF at 2,740,937,888 bytes. No model,
driver, or Tensix operation was issued. Repeat this preflight immediately
before any future model load. The rewrite is still not ready for Pioneer Work
mode. Full-model output correctness, two valid warm runs, separate load/prompt/
decode timings, clean unload, and the 100 decode tokens/sec target remain
unverified. The 27B setup remains preserved.

The latest tested source edits are limited to the simulator-only layer-slice
fixture and its validators. The full prompt replay fixture is at
`/private/tmp/q35-full-prompt-snapshot-fixture-20261206`; exact layer-19 CPU
traces are at
`/private/tmp/q35-cpu-layer19-after-ttsim-attn-residual-20261206`.

## Q4 block-integer candidate removes layer-2 Q8_0 flip (2026-12-06)

Ran the non-packageable Q4 block-integer resident candidate on 120 simulated
workers and captured first-position boundaries 0–3. The prefix-only diagnostic
was deliberately stopped after layer 3; its partial output is not a full
replay pass. Against the independent CPU prefix, the four boundaries differ
by maxima `1.1920929e-07`, `2.38418579e-07`, `9.53674316e-07`, and
`1.90734863e-06` respectively. A same-input CPU continuation using the exact
simulator layer-1 activation matches the candidate layer-2 output within
`9.53674316e-07` maximum / `3.75296955e-08` RMS.

For layer 2, the candidate's normalized input differs from the ordinary CPU
path by at most `2.86102295e-06` / `3.41830885e-07` RMS, yet the pinned
`ggml_quantize_row_q8_0_ref` produces identical scales and all 2,560 Q8_0
lanes. Thus this candidate removes the previously observed layer-2 threshold
flip without changing quantization semantics. The full-model effect is not
known yet; a two-position TTSim continuation is running. The candidate remains
simulator-only and non-packageable. No Pioneer hardware was accessed.

## Haiku rewrite build orchestration check (2026-12-06)

The current checkout at `1354628dd5` was archived to the reachable Pioneer at
`/boot/home/develop/qwen35-rewrite-1354628`. A follow-up strict, pinned Haiku
SSH inspection found no compile process or output directory. The Haiku RISC-V
compiler and the SDK-header symlink used by the compact witness builder are
present, but `python3` is unavailable on Haiku; the builder itself is a Python
orchestrator, so that invocation did not produce a build. This witness is
explicitly non-packageable in any case. No driver was installed and no card
inference was run. The next deployability step needs host-side orchestration
that invokes the Pioneer compiler, followed by integration into the
production-loadable driver path; compiling this witness alone cannot qualify
the rewrite for Work mode.

## First-position layer-0 scalar projections (2026-12-06)

Fixed the simulator-only isolated-slice generator so stateless projection
slices do not require irrelevant recurrent-state zero ranges. Rebuilt the
version-7 Alpha and Beta projection slices from the authenticated full replay.
A fresh CPU trace-only run for the token-42 input produced the layer-0
normalized activation; the saved TTSim token-42 norm output matches it exactly.
Running both scalar matrix projections on that same activation and comparing
with the fresh CPU traces passes on all 120 TTSim workers: Alpha maximum
absolute error `3.33786011e-06`, Beta `1.90734863e-06`. This supports the
projection kernels for this input but does not explain the remaining full
replay hidden/state drift. Older two-position CPU trace artifacts have a
different layer-0 normalization despite identical saved layer-0 boundary
files, so those internal traces are not used as matched-input references until
their provenance is resolved. The full replay remains numerically invalid,
and the current image remains non-packageable. TTSim timing is not decode
tokens/sec; no Pioneer hardware was accessed.

## Fresh two-position CPU oracle and state recheck (2026-12-06)

Re-ran the standalone CPU oracle into new output directories using the pinned
GGUF. It again selected token `261` for position zero and `89598` for position
one. Comparing the saved full TTSim replay against this clean run reproduces
the same final-hidden errors: position zero max `0.370739102` / RMS
`0.081839131`, position one max `0.188119173` / RMS `0.0441634168`; TTSim
selects `1850` at position one. The clean CPU layer-boundary files are
byte-identical to the prior CPU run, confirming that the end-to-end failure is
not caused by a stale final-output reference.

Exported fresh recurrent state from the same two-position CPU run. TTSim's
captured layer-0 first-position state differs from the CPU state consumed by
position one in 496,389/524,288 delta values (max `1.07288361e-06`, RMS
`3.98254382e-09`) and 7,318/24,576 convolution values (max `7.62939453e-06`,
RMS `2.97774442e-07`). These small state differences are confirmed against a
fresh run, but their arithmetic source remains unresolved. No Pioneer
hardware was accessed.

## Layer-0 projection and convolution slices (2026-12-06)

Using the fresh token-42 CPU layer trace and matching normalized activation,
the layer-0 recurrent QKV projection passes all 8,192 values on 120 TTSim
workers (maximum absolute error `7.62939453e-06`), and the 4,096-value gate
projection passes within `3.81469727e-06`. With the CPU QKV vector and the
zero position-0 convolution history, the 8,192-value convolution/SiLU output
passes within `2.38418579e-07`. Together with the Alpha/Beta checks above,
these isolate the unresolved layer-0 recurrent-state discrepancy to the
delta-state update or accumulated input rounding, rather than the tested
projection or convolution kernels. The isolated runs intentionally fault
after capture and are simulator-only; no hardware was accessed.

## Deployability gap in the current full-replay candidate

The live full-model TTSim replay uses the compact resident image built by
`build_qwen35_compact_resident_ttsim.py`; that builder explicitly describes
its output as a non-packageable witness. The existing
`build_qwen35_dataflow.py --build-device-dispatch-trial` route cannot include
the resident-service and delta-shard compile-only prototypes, which it rejects
as incompatible with that trial build. These artifacts therefore do not form
a loadable Pioneer candidate. The next rewrite gate is to integrate the
validated resident graph and role kernels into a production driver/image
build, then repeat correctness checks against that exact loadable candidate.
No hardware inference or performance is established by the current replay.

## Full two-position TTSim replay failed (2026-12-06)

The 32-layer, 428-step replay completed both positions on 120 simulated
workers, using the independent CPU oracle files in
`/private/tmp/q35-cpu-layer0-state-reference-current/`. Position zero selected
token `261`, matching the CPU token, but 2,558/2,560 final hidden values failed
comparison (maximum absolute error `0.370739102`, RMS `0.081839131`). Position
one selected `1850` instead of CPU token `89598`; 2,559/2,560 final values
failed (maximum `0.188119173`, RMS `0.0441634168`). The actual token and final
hidden files are in
`/private/tmp/q35-current-full-two-position-ttsim-diagnostic/`. The runner
exited with `diagnostic decodes completed with numerical mismatches; NOT A
PASS`; diagnostic continuation did not turn these into valid outputs. TTSim
reported 1,793,000,000 instructions over 13,212.3 simulated seconds
(135.7 KHz), not decode tokens/sec. No Pioneer hardware was accessed.

## Sequential warm layers 21–23 pass (2026-12-06)

Matched-input position-one TTSim replays pass consecutively through layers
21, 22, and 23. Each replay receives the exact preceding TTSim activation and
audited first-position recurrent H/D or dense KV state. The independent
120-worker fixture audits pass. Maximum absolute errors across the 2,560-value
hidden boundary are `1.43051147e-06`, `1.43051147e-06`, and `9.23871994e-07`.
Layer 23 is dense and passes with imported KV state. These remain isolated
simulator checks; earlier numerical failures still prevent claiming a
complete valid decode. No Pioneer hardware was used.

## Sequential warm layers 18–20 (2026-12-06)

Extended matched-input position-one replay through layers 18, 19, and 20 using
the exact preceding TTSim output and the audited first-position recurrent or
dense KV state. Layer 18 passes all 2,560 values with maximum error
`1.43051147e-06`; dense layer 19 fails 368/2,560 values with maximum error
`5.65797091e-05`; recurrent layer 20 passes with maximum error
`9.53674316e-07`. All fixture worker/layout audits pass, and each slice
intentionally faults at its terminal record. These are isolated simulator
checks; the layer-19 discrepancy and earlier full-boundary failures remain
open. No Pioneer hardware was used.

## Layers 16–17 warm replay results (2026-12-06)

Layer 16 passes its matched-input position-one full boundary across all 2,560
values with maximum absolute error `1.86264515e-07`. Layer 17's matched-input
full boundary fails at 2,381/2,560 values (maximum `0.000818528235`). Its
4,096-value GDN readout matches CPU within `1.31130219e-06`; recurrent output
projection and attention residual differ by at most `1.28149986e-05` and
`1.29938126e-05`, respectively. Injecting the exact TTSim attention residual
into the CPU oracle makes the downstream full layer match within
`4.76837158e-07`, showing that the small upstream difference is amplified by
the downstream FFN. These are simulator-only checks; the strict full layer-17
boundary remains a failure. No Pioneer hardware was used.

## Sequential warm layers 13–15 pass (2026-12-06)

Extended the matched-input position-one TTSim boundary replay through layers
13, 14, and 15. Each receives the exact previous TTSim layer output and its
audited first-position recurrent H/D state or dense KV state. The 120-worker
record/layout audits pass for each slice. All 2,560 hidden values match their
CPU boundary references with maximum absolute errors `1.41561031e-07`,
`2.38418579e-07`, and `1.41561031e-07`, respectively. Layer 15 is a dense
attention layer and passes with imported first-position KV state. These are
independent simulator slices; the layer-11 and layer-12 full-boundary drifts
above remain unresolved. No Pioneer hardware was used.

## Layer 12 warm boundary localized (2026-12-06)

The matched-input position-one recurrent layer-12 replay receives the exact
layer-11 TTSim activation and audited first-position H/D state. Its full hidden
boundary fails at 2,482/2,560 values (maximum absolute error `0.0020251181`).
The 4,096-value GDN readout matches CPU within `3.57627869e-07`. RecurrentOut
differs by up to `0.00213104486` when compared with the CPU projection driven by
the CPU GDN trace, but matches within `7.4505806e-08` when CPU receives the
exact TTSim GDN vector. The attention residual differs by up to
`0.00213098526`; replacing it with the exact TTSim residual makes the
downstream full layer match within `1.2665987e-07`. As with layer 8, this
localizes the full-boundary drift to small upstream numerical differences
amplified by recurrent projection and FFN; the complete warm layer remains a
failure. No Pioneer hardware was used.

## Layer 11 dense warm boundary localized (2026-12-06)

The matched-input position-one layer-11 replay imports its audited first-position
KV state and receives the exact layer-10 TTSim activation. Its full hidden
boundary fails at 2,424/2,560 values (maximum absolute error `0.00144949555`).
The attention RMS output matches the CPU trace exactly. The 8,192-value dense
query-and-gate projection, key projection, and value projection pass with
maximum errors `6.67572021e-06`, `1.66893005e-06`, and `2.38418579e-06`.

Captured the TTSim attention residual and injected that exact tensor into the
CPU oracle before the remaining layer operations; the resulting full layer
matches TTSim within `1.49011612e-07`. This places the layer-11 mismatch before
the attention residual, in the dense attention/KV path, while the downstream
normalization and FFN agree when given identical input. The complete warm
layer remains a numerical failure. The simulator fixture audit was corrected
to account for its 9,216-row query input allocation and 2,560-row attention
slice output. No Pioneer hardware was used.

## Sequential warm layers 9 and 10 pass (2026-12-06)

Extended the matched-input position-one TTSim replay through recurrent layers
9 and 10. Each layer received the exact preceding TTSim hidden output and its
audited first-position H/D state; independent worker/layout audits passed on
all 120 workers. Layer 9 matches the CPU boundary across all 2,560 values with
maximum absolute error `2.38418579e-07`; layer 10 matches with
`4.76837158e-07`. Each isolated slice then intentionally faults at its
terminal record. The separate layer-8 warm boundary remains outside the
`2e-5` tolerance as described below. These are simulator-only results; no
Pioneer hardware or throughput measurement was used.

## Layer 8 warm boundary localized (2026-12-06)

Built a position-one layer-8 replay using the exact TTSim layer-7 activation
and audited first-position H/D state. The 8,192-value recurrent QKV projection
matches its CPU trace within `4.76837158e-06`; the convolution output matches
within `5.36441803e-07`; and the 4,096-value GDN readout matches within
`8.34465027e-07`. RecurrentOut also matches CPU within `8.94069672e-08` when
the CPU oracle is given the exact TTSim GDN vector.

The full warm layer boundary still fails the strict `2e-5` comparison at
2,394/2,560 values (maximum `0.00129111111`). Against the CPU continuation
using the same layer-7 input and imported state, TTSim's GDN output differs by
at most `8.34465027e-07`; that grows to `7.45356083e-05` at RecurrentOut and
`7.48634338e-05` at the attention residual. Feeding the exact TTSim attention
residual into the CPU oracle makes the downstream full layer match TTSim within
`4.76837158e-07`. This localizes the remaining layer-8 boundary drift to small
upstream numerical differences amplified by the recurrent projection and FFN;
it does not establish a strict full-layer pass. No Pioneer hardware was used.

## Exact-input warm layer-7 dense replay passes (2026-12-06)

The first layer-7 warm replay appeared to fail against a CPU continuation that
had computed its own layers 0–6. Regenerated the CPU continuation with layer 6
replaced by the exact TTSim warm activation and layer 7's first-position KV
state injected from the audited TTSim state. The same 14-step TTSim layer-7
replay then matched the CPU layer boundary across 2,560 values with maximum
absolute error `1.90734863e-06`. The apparent large layer-7 error was therefore
caused by comparing different upstream inputs; it is not evidence of a layer-7
worker arithmetic defect. Later layers and full-model token validity remain
unverified. No Pioneer hardware was used.

## Seven consecutive complete warm layers pass on TTSim (2026-12-06)

Extended the complete warm boundary replay through layer 6. Layers 0–6 match
the CPU continuation across all 2,560 boundary values, with maximum absolute
errors `4.76837158e-07`, `7.15255737e-07`, `8.34465027e-07`,
`2.38418579e-07`, `2.38418579e-07`, `9.53674316e-07`, and `5.36441803e-07`,
respectively. Layer 0 starts from token 261's embedding; each subsequent
layer uses the preceding TTSim warm activation and imported first-position
state. Every slice passed its all-120-worker record, memory-range, and
weight-separation audit, then intentionally faulted at its terminal record.
This validates sequential warm layer boundaries through layer 6; layer 7 now
also passes when the CPU oracle receives the exact TTSim input and state. No
full-model output, physical-card run, unload, or throughput result is
established. No Pioneer hardware was used.

## Two consecutive complete warm recurrent layers pass on TTSim (2026-12-06)

Replayed layer 0 from token 261's embedding with imported first-position
convolution and delta state. The complete 13-step layer, through recurrent
attention, residual, post-attention normalization, and FFN, matched the CPU
position-one boundary across 2,560 values with maximum absolute error
`4.76837158e-07`. Then replayed layer 1 using TTSim's warm layer-0 activation
and its imported first-position state; its complete 13-step layer matched the
CPU continuation across 2,560 values with maximum absolute error
`7.15255737e-07`. Both isolated fixtures passed their all-120-worker record,
memory-range, and weight-separation audits before simulation. Each replay
intentionally faults at its terminal record. These passes establish two
consecutive warm recurrent layer boundaries on TTSim; they do not establish
later dense layers, full-model output, physical-card execution, clean unload,
or throughput. No Pioneer hardware was used.

Separate layer-0 checks also passed the complete six-step GDN readout against
CPU `final_output` (`3.57627869e-07` maximum absolute error) and its recurrent
output projection against CPU `linear_attn_out` (`4.76837158e-07`).

## Warm layer-0 recurrent convolution pass on TTSim (2026-12-06)

Applied the new convolution-only replay to the first recurrent layer with the
TTSim QKV projection output and first-position convolution state. Its 8,192
activated QKV outputs matched the CPU warm-import trace with maximum absolute
error `1.43051147e-06`; all 24,576 exported history values matched the exact
shift/update with zero mismatches. This rules out a large layer-0 convolution
or history-write error in the simulator path, while leaving small upstream
rounding differences and later quantization sensitivity unresolved. The
simulator replay used the same verified 120-worker audit and faulted only at
its intentional terminal record. No Pioneer hardware was used.

## Warm recurrent convolution and history write pass on TTSim (2026-12-06)

Added a convolution-only warm slice to the recorded-layer fixture and TTSim
runner. The slice audit verified its single convolution invocation, QKV input
and output spaces, and recurrent history ranges across all 120 worker records.
Running the layer-1 position-one replay with the previously audited
first-position history and TTSim QKV projection matched the CPU continuation's
`conv_output_silu` trace across 8,192 values, with maximum absolute error
`5.96046448e-07`. Exported history matched the exact expected shift/update
across all 24,576 floats with zero mismatches. Artifacts are under
`/private/tmp/q35-layer1-conv-warm-slice-v2/` and
`/private/tmp/q35-layer1-conv-state-output-v2/`.

This validates the isolated warm convolution and its recurrent history write
on TTSim, not the complete recurrent layer, dense-attention layers, full model,
physical Tensix behavior, unload, or throughput. No Pioneer hardware was used.

## Warm layer-1 convolution narrowing (2026-12-06)

Compared the paired CPU traces in `/private/tmp/q35-current-layer1-sim-input`
and `/private/tmp/q35-current-layer1-cpu-input`. Their imported layer-1
convolution and delta state inputs are byte-identical. The recurrent QKV
inputs differ on 7,587/8,192 values, with maximum absolute difference
`1.90734863e-06`; CPU convolution raw outputs then differ by at most
`4.76837158e-07`, and SiLU outputs by at most `8.94069672e-08`. Alpha and
beta traces are identical. This narrows the effect of the observed layer-1
QKV drift when replayed through CPU convolution, but it does not validate the
Tensix convolution result or explain later full-model divergence.

That CPU-only comparison did not establish the Tensix convolution result; the
later convolution-only warm TTSim replay below addresses that evidence gap.
No device access occurred.

## Layer-0 RMS and recurrent QKV match on TTSim (2026-12-06)

Corrected the isolated comparison inputs to match the graph fixture's token
42 at position zero. The earlier large layer-0 RMS/QKV mismatches came from
pairing a warm CPU trace (whose actual position-one input is token 261) with
the token-42 or token-89598 embedding; those runs were invalid comparisons,
not numerical failures. A standalone CPU trace captured layer 0 before
replacing layer 31, so the diagnostic replacement does not affect the
measured layer.

On the matrix-exploration TTSim, the fused RMS/save output matched the CPU
layer-0 `attn_norm` trace bit-for-bit across 2,560 values. The following
recurrent QKV program then matched all 8,192 CPU projection outputs with a
maximum absolute error of `7.62939453e-06`. The audited graph slice spans all
120 workers: 116 matrix projection workers plus four 32-row scalar workers.
A separate projection-only replay, fed the exact CPU normalized activation,
also passed all 8,192 values with maximum absolute error `5.7220459e-06`.
The fused RMS/save and QKV slice also passed for the warm token 261 against its
natural position-one CPU trace, with maximum absolute error `5.7220459e-06`.
For recurrent layer 1, a projection-only warm replay passed all 8,192 values
with maximum absolute error `3.33786011e-06` against the CPU QKV trace.
Repeating layer 1 with its upstream activation taken from the TTSim-driven CPU
continuation produced a CPU layer boundary within `7.15255737e-07` of the
captured TTSim boundary, then matched the recurrent QKV projection within
`2.38418579e-06`. Separate all-worker checks for its 32-value alpha and beta
projections each passed with maximum absolute error `9.53674316e-07`.
The layer-slice audit verifies the records, input/output ranges, and weight
separation; these simulator runs intentionally fault at their terminal
record.

These checks validate only layer-0 normalization and the recurrent QKV
projection on TTSim. They do not validate convolution/recurrent state updates,
later layers, complete warm-token output, physical-card execution, clean
unload, load/prompt/decode timing, or the 100 tokens/s target. No Pioneer
hardware was accessed.

## Live Haiku preflight (2026-12-06)

Strict SSH with the saved Haiku key and pinned Haiku host key succeeded for
`10.0.0.247`. The process list contained no 27B diagnostic or Qwen inference
client, `/boot/home/.pioneer-q38-head-csr-exclusive` was absent, and the
trusted stable driver reported `driver55 tag2026102100010012 generation1
quiesced0 cold0 active_owner0 open_count1 guard1;CPU_METADATA_ONLY`. This
clears the required idle preflight at that time only. No driver, model file,
hardware state, or power state was changed; no card inference was run. Repeat
the preflight immediately before any future device operation.

The local pinned 4B artifact was reauthenticated on the same open handle:
2,740,937,888 bytes, 426 tensors, publisher revision
`e87f176479d0855a907a41277aca2f8ee7a09523`, SHA-256
`00fe7986ff5f6b463e62455821146049db6f9313603938a70800d1fb69ef11a4`. The
layout verifier and its nine negative checks passed. This is artifact
authentication and host layout evidence only, not model execution.

### Read-only Pioneer preflight and model preservation recheck (2026-12-06)

Repeated strict Haiku SSH to `10.0.0.247` with the saved identity and pinned
host key. The live process list contained no 27B diagnostic or Qwen inference
client; the Q38, Qwen35 dataflow, and model-preload exclusive locks were
absent. Stable driver55 remained idle at generation 1 with
`quiesced0 cold0 active_owner0 open_count1 guard1;CPU_METADATA_ONLY`. Remote
SHA-256 checks matched the pinned 4B model (`00fe7986ff5f6b463e62455821146049db6f9313603938a70800d1fb69ef11a4`),
the preserved 27B model (`c600de0300ae8a0eb3a6c0b8b5561b8b96f16bd2c863c2a66c42de29d391a747`),
and the installed stable driver (`041fef189829c58791a7e4a86e2b15b182fa1a6c9cc9f03a91037ba15b353403`).
The 27B file remains 18,973,870,528 bytes. This was read-only verification;
no driver, model, card, or power state was changed. Repeat the process and
driver preflight immediately before any device operation.

## Warm layer-2 mismatch isolated to its upstream activation (2026-12-06)

Built a fresh CPU-only llama.cpp host library from the checked-out source and
compiled the standalone layer-reference tool against it. This avoids the older
generated library that could not load Qwen3.5 metadata. On the pinned 4B GGUF,
the tool loaded the model and produced the expected warm-position token
`89598` in controlled continuation runs.

With TTSim's exact position-one layer-1 activation and layer-2 recurrent state
injected, the CPU layer-2 output matches the TTSim snapshot across all 2,560
values (maximum error `1.63912773e-07`, zero values outside the `2e-5`
normalized tolerance). Substituting the CPU position-one layer-2 recurrent
state while keeping the TTSim activation gives the same pass. The layer-2
worker arithmetic and that layer's recurrent-state input are therefore not
the source of the observed warm mismatch.

Using the CPU warm layer-1 activation instead produces the previously observed
layer-2 error (`2,498/2,560` values outside tolerance; maximum
`0.00576830`). Comparing CPU traces shows the first consequential quantization
change: layer-2 Q8_0 activation lane 192 changes from `82` to `83` when its
source moves from `1.30385458` to `1.30385470`, a `1.2e-7` difference. That
single lane changes the Q8_0 `ssm_alpha` projection by up to `9.29474831e-4`
and `ssm_beta` by `5.29766083e-4`. The layer-2 Q8_K QKV input has nine scale
differences but no changed quantized lanes.

Tracing layer 1 with its TTSim layer-0 activation and TTSim recurrent state
produces a CPU continuation within `2.38418579e-07` maximum of the TTSim
layer-1 snapshot. Feeding that CPU layer-1 continuation into layer 2 keeps the
Q8_0 activation bytes identical and matches the TTSim layer-2 snapshot within
`1.97440386e-07`. In contrast, the CPU layer-0 activation changes seven
layer-1 Q8_K block scales (no quantized-lane changes), which shifts the
layer-1 QKV projection by up to `1.90734863e-06`. This narrows the next rewrite
target to the tiny CPU/Tensix divergence at warm layer 0 and its propagation
through layer-1 Q5_K projection scales; the precise layer-0 arithmetic source
is not yet isolated.

The first-position boundary comparison gives context for that drift: TTSim and
CPU hidden outputs differ by at most `8.94069672e-08` at layer 0,
`2.38418579e-07` at layer 1, and `4.76837158e-06` at layer 6. Dense layer 7
is the first large boundary divergence (`0.00240517` maximum). The captured
position-zero recurrent state is already not bit-identical to the CPU
position-one input state at layer 0 (conv maximum `7.62939453e-06`, delta
maximum `1.07288361e-06`), despite both being close under the previous broad
state tolerance. The next investigation must compare exact warm layer-0 state
updates and hidden arithmetic, then retest the Q8_0 lane-192 threshold; the
existing tolerance leaves these exact state differences and their token
sensitivity unresolved.

These are controlled offline CPU/TTSim-boundary checks. They do not establish
full warm-token correctness, physical-card behavior, load/prompt/decode timing,
clean unload, or the 100 tokens/s target. No Pioneer hardware was accessed.

## Layer-3 SiLU follow-up and simulator startup failure (2026-12-06)

The layer-3 FFN gate/up projection fixtures each matched their CPU traces,
and the next isolated operation was gated SiLU using the recorded 9,216-row
CPU gate and up vectors. The fixture generator compiled and produced the
expected 120 invocation records and input buffers. An attempted runner bypass
for the unrelated dense K/V pairing guard exposed a deeper incompatibility:
the selected graph service requires a valid per-core run descriptor before
startup, while the standalone SiLU path only supplies direct worker
invocations. That bypass was removed; the full graph path needs to own this
operation before it can be tested with that service image.

The selected simulator image did not reach the operation: worker 0 became
fatal with `(state=6, failure=4, phase=6)` before the runner could submit a
SiLU command. The same happened with the Dec-4 attention-F16 image and its
matching role binaries. The role mailboxes had started, but this is not a
SiLU numerical result; the service/fixture startup path must be made
compatible before the isolated device calculation can run. The operation was
not run on Pioneer hardware.

Three host-side checks compiled and passed: SiLU arithmetic over its input
range, the 120-core invocation/program layout, and the worker's complete
9,216-row schedule against the high-precision reference. These checks cover
the host worker and reference math only; they do not validate device SFU
execution or the complete model. The 100 tokens/s goal and two warm outputs
remain unverified.

## Layer-5 Q5_K model projection against CPU trace (2026-12-05)

Built an isolated fixture from the authenticated pinned 4B `blk.5.attn_qkv.weight`
tensor and injected the CPU layer-5 `attn_norm` trace as the 2,560-element
projection input. On the compact qualification image in the matrix-exploration
TTSim, two separate projection commands across all 120 simulated workers
matched the first 1,920 outputs against the CPU `linear_attn_qkv_mixed` trace.
Both runs had maximum absolute error `2.86102295e-06` and maximum relative
error against `max(1, abs(reference))` of `1.05135369e-06`; the service and
reader/writer roles then passed their clean stop handshake. The fixture and
raw output are under `/private/tmp/q35-layer5-qkv-projection-20261205/`.

The initial Python Q5_K reference disagreed with both the CPU trace and TTSim
because it multiplied the weights by raw F32 activations while the projection
worker quantizes model activations to Q8_K. Updated the model-projection
reference to quantize a reference-only activation copy to Q8_K, leaving the
uploaded fixture unchanged. With that oracle, the reference itself matches
the CPU trace within `2.06554359e-06` absolute error. A second two-run TTSim
check used a temporary copy of the updated runner with the digest for this
authenticated layer-5 slice pinned in place of its default fixture digest;
both runs passed the production normalized tolerance, with maximum absolute
error `2.38418579e-06` and maximum normalized error `1.06949088e-07`. The
120-worker service and reader/writer roles again passed the clean stop
handshake. The generic layer-5 fixture selector remains an isolated temporary
experiment; no production model-fixture selector was added. This establishes
only this first 1,920-row projection slice with an injected CPU activation in
TTSim. It does not establish convolution/recurrent execution, end-to-end
inference, physical-card behavior, driver recovery, or throughput. No Pioneer
hardware was used.

Applied the same activation-format correction to the fused-model reference:
Q5_K QKV uses Q8_K activations, while the Q8_0 Alpha/Beta weights use Q8_0
activations, matching the worker's selected pack format. The cached checkout
does not contain the pinned fused fixture, so this additional reference path
has not yet been run through TTSim.

## GDN Q/K normalization trace (2026-12-05)

Extended the standalone CPU oracle to export the logical values of the
non-contiguous `q_conv_predelta`, `k_conv_predelta`, and `v_conv_predelta`
views. The current helper compiled against the current host llama/ggml build
and captured all three layer-5 tensors from the pinned 4B GGUF. A host replay
of the Tensix `DataflowDeltaNormalizeQk` routine on the CPU `conv_output_silu`
input produced zero bit differences against the CPU Q/K traces after applying
the CPU GDN query scale (`1/sqrt(128)`). This checks the head grouping, norm
epsilon clamp, and scale placement when both paths receive identical
convolution values; it does not show that the TTSim projection/convolution
produces those same values. The normalization math is therefore not the
current mismatch target. Next compare the TTSim layer-5 QKV projection and
convolution outputs to these new CPU traces, then revisit recurrent dot/update
accumulation only if the upstream inputs match. No Pioneer hardware was used.

## Post-attention normalization boundary and NEON-order probe (2026-12-05)

Added an isolated `--ffn-norm` layer fixture so the post-attention RMS output
can be compared independently from the following FFN. With the exact CPU
attention residual injected, all 2,560 normalized values match the CPU trace
bit-for-bit. With the warm TTSim attention residual, the output misses 34 of
2,560 values at the `2e-5` tolerance; maximum absolute error is
`3.07261944e-05`. The attention residual itself differs by at most
`5.7220459e-06`.

Q8_K packing of the CPU, FMA-candidate, and NEON-order post-attention norm
outputs keeps every quantized lane and block sum identical across all ten
blocks; only the per-block floating scale differs. This localizes the
activation packing change to scale values, not integer threshold flips. The
NEON-order candidate yields 34 out-of-tolerance values (maximum
`3.07261944e-05`), versus 35 for the FMA candidate (maximum
`3.08156013e-05`), too small a change to resolve the boundary. The candidate
was removed; keep `--ffn-norm` as a diagnostic fixture. All runs used TTSim,
not the Pioneer; they provide no hardware output or throughput evidence.

## GDN SiLU arithmetic probe (2026-12-05)

The host's actual `ggml_vec_silu_f32` uses the ARM NEON exp polynomial and
`vdivq_f32`, rather than scalar `expf`. A scalar copy of that source matched
the built ggml CPU SiLU bit-for-bit over the 4,096 captured layer-5 gate
values. The existing stable reciprocal form differed on 1,965 values
(maximum `2.38418579e-07`); direct division with the current device exponential
reduced that to 1,204 values (maximum `1.19209290e-07`).

Neither direct-division TTSim variant improved the full GDN boundary. With
direct SiLU, the 4,096-value gated output differed from the CPU trace by
maximum `2.38418579e-07`, compared with `1.63912773e-07` for the existing FMA
candidate. A port of the exact NEON polynomial also produced
`2.38418579e-07` maximum error. The attention residual remained within
`5.24520874e-06`, while post-attention RMS still failed on 35/2,560 values at
maximum `3.07857990e-05`. The diagnostic candidate was removed; SiLU rounding
alone does not explain or fix the warm boundary. No hardware was accessed.

## Explicit fused GDN accumulation candidate (2026-12-05)

Added `--gdn-fma-candidate` to the compact TTSim builder. It compiles an
unprofiled, non-loadable variant using explicit RV32 `fmaf` for the GDN
prediction, state update, and readout sums. The matching Q4 block-integer and
dense-K/V image built with an `8112/8192` resident graph stack envelope; text
SHA-256 is `32b7dbf7c7239329febfe1ca5416c089a105b0bd5bb4b49842fda832032d61a7`.

On the warm layer-5 attention-only replay, the FMA candidate matched the CPU
residual trace within `5.24520874e-06` maximum / `1.14701574e-06` RMS, versus
`5.7220459e-06` / `1.14795641e-06` for the non-FMA Q4 candidate. The full
warm-layer replay still failed on `861/2560` rows, with maximum/RMS
`8.18520784e-05` / `2.09198038e-05`; the non-FMA candidate was
`8.18446279e-05` / `2.09192403e-05`. Thus explicit FMA slightly changes the
residual but does not fix the amplified layer boundary. Keep it as a diagnostic
variant only; the remaining accumulation difference is not solved. No hardware
was accessed and there is no throughput result.

## Candidate warm layer-5 continuation (2026-12-05)

The Q4 block-integer candidate was replayed through the matched warm layer-5
fixture, using the audited first-position state and the exact TTSim layer-4
activation (`033d489b04d308d6cec7f936093ac14c640a86570afa050f5ebd366fc7621af0`).
The full layer still fails its CPU continuation comparison at the same
`861/2560` rows as the baseline. Candidate maximum error is `8.18446279e-05`
and RMS is `2.09192403e-05`; baseline maximum/RMS are `8.18222761e-05` /
`2.09200889e-05`. The candidate changes the output slightly but does not fix
the boundary. Candidate output SHA-256 is
`91fa3f4cf87b88b902f7d129282199da168ded5e048e5f06e5c23b26b957a4a9`.

Two matching isolated warm continuations locate the mismatch more narrowly.
The attention-only slice matches the CPU attention-residual trace across all
2,560 values at maximum absolute error `5.7220459e-06`. The FFN-only slice,
given the CPU attention residual before FFN normalization, matches the CPU
layer output within `9.68575478e-08`. Feeding the candidate's own attention
residual through the same FFN-only slice reproduces the candidate full-layer
output bit-for-bit. This confirms the FFN path and shows that the small
attention-residual difference is propagated into the observed full-layer
mismatch; it does not identify or correct the upstream rounding source.
Outputs are under `/private/tmp/q35-candidate-warm-{full,attention,ffn}-layer5*`.
All runs were isolated TTSim checks that faulted on the intentional final
record; their simulated seconds are not decode throughput. No Pioneer
hardware was accessed.

## Q4 block integer candidate on 120-worker TTSim (2026-12-05)

Implemented the block-level integer candidate in the resident compute worker.
Each Q4_K/Q8_K panel dot is still produced by Tensix MVMUL; the per-core
RISC-V worker accumulates each pair of 16-value panels with the Q4 group
scale/minimum, then applies the block weight and activation scales. The path
is behind `PIONEER_QWEN35_Q4_BLOCK_INTEGER_CANDIDATE`, which the compact
builder permits only in its explicitly marked, unprofiled, non-loadable
TTSim image. Its 260-byte working state occupies the statically bounded,
64-byte-aligned per-core L1 gap after queue records and before the weight
buffer.

The matched dense-K/V resident image built with GCC16 RV32 tooling and header
stubs; its resident graph stack envelope is `8112/8192` bytes, including the
new block-finalization helper. On the pinned matrix-exploration TTSim
(`libttsim.so` SHA-256
`1dbc4a6b269aa743870dcb7be5d89e9c6db142f27140296ea68bc00e41ec6d67`), the
layer-5 recurrent-gate projection slice completed across 120 workers and
passed the terminal intentional-fault check. All 4,096 outputs passed the
`2e-5` scaled tolerance against the same-input CPU trace: maximum absolute
error `1.90734863e-06`, RMS `1.97523858e-07`, with 3,452 non-bit-identical
values. This matches the offline block-accumulation oracle and improves on
the existing panel-order maximum error `3.33786011e-06` / RMS
`3.70608686e-07`.

A first combined-image attempt used the old dense-K/V marker with a candidate
image compiled without that feature and failed before reaching the projection.
Rebuilding with the matching `--dense-kv-pair` option fixed the image/fixture
mismatch; the successful run used the generated matching marker. The normal
compact image was rebuilt separately with the candidate macro absent and
passed its link, instruction, and stack checks (`8016/8192` bytes). This is
one projection boundary only: the full layer and two-position decode remain
numerically unresolved; no Pioneer hardware, physical throughput, clean
hardware unload, or 100-token/s result is established.

## Q4_K block-level integer accumulation oracle (2026-12-05)

Using the authenticated recurrent-gate weights, the exact normalized input,
and its byte-identical Q8_K activation packing, an additional all-4,096-row
offline oracle accumulated `scale_g * dot32_g` and `minimum_g * sum32_g` as
integers for each Q4_K block, then applied the FP32 weight and activation
scales once per block. Against the current CPU trace this produced maximum
absolute error `1.90734863e-06` and RMS `1.97523858e-07`; the existing
Tensix-panel-order emulation is `3.33786011e-06` maximum and
`3.70608686e-07` RMS. This is a software arithmetic oracle over captured
matrix results, not a Tensix/RISC-V implementation or TTSim execution. It
does not establish the full-layer fix; layer-5 output and layer-7 activation
threshold drift remain unresolved. No Pioneer hardware was accessed.

## Live Haiku preflight (2026-12-05)

Strict SSH using the saved Haiku identity and pinned Haiku host key succeeded
for `10.0.0.247`. The Haiku-native process list contained no 27B diagnostic or
Qwen inference client. The read-only reload status reports stable driver55,
tag `2026102100010012`, generation 1, `quiesced0 cold0 active_owner0
open_count1 guard1`; the exclusive trial lock is absent. The Linux host-key pin
rejected the Haiku endpoint as expected, so no host-key checking was relaxed.
This establishes the preflight gate only. No card access, model load, inference,
benchmark, driver swap, or power action occurred.

## Current CPU-reference build constraint (2026-12-05)

The current `src/libs/llama.cpp` Qwen3.5 oracle helper was extended to support
warm-state injection together with layer tracing, and the modified source
compiled. Its runtime attempt stopped while loading the pinned model because
the linked host `libllama` was built from the older
`generated.pioneer/clover/upstream` tree and lacks the current Qwen3.5 metadata.
The only cached CMake build and compile databases also point at that older
tree. CMake is not installed on this host; a user-local package install could
not reach the package index. The mounted Haiku cross-toolchain is available,
but is not a replacement for a current host reference build. This leaves the
FMA/rounding diagnosis unverified. No hardware inference or throughput result
was produced.

## Delta worker arithmetic code generation (2026-12-05)

Inspection of the exact TTSim image's RV32 disassembly for
`DataflowDeltaUpdatePanel` shows separate `fmul.s` and `fadd.s` instructions
for the recurrent prediction and readout accumulations; it contains no
`fmadd.s`. A follow-up source audit found that llama.cpp's ARM reference GDN
uses `ggml_vec_dot_f32` and `ggml_vec_mad_f32`; its ARM SIMD paths use fused
multiply-add and parallel vector reductions. The differing accumulation order
is therefore a plausible source of the small first warm mismatch at layer 5
(`8.18222761e-05` maximum). This model-specific hypothesis has not yet been
tested, and the mismatch remains unresolved.

## Layer 7 activation threshold trace (2026-12-05)

Two standalone CPU traces were run with layer 6 replaced by either the exact
simulator activation or the independent CPU activation, then tracing layer 7.
With the exact simulator layer-6 input, the CPU layer-7 output matches the
simulator layer-7 output within `8.94069672e-07`. Comparing the two traced
paths shows the layer-6 hidden input differs by at most `4.76837158e-06`; after
dense attention RMS normalization the maximum difference is `1.52587891e-05`.
That small change flips one Q8_K activation in block 8, lane 233, from `-32` to
`-33` (`0.295303732` versus `0.295304298`). The Q projection then differs by
up to `9.58204269e-04`, and the layer-7 attention output by `2.16364861e-03`.
This localizes the large independent-reference layer-7 error to a quantization
threshold exposed by accumulated upstream rounding; it does not implicate the
layer-7 worker with an exact matching input. The upstream drift remains
unresolved. Companion layer-6 traces from CPU and simulator layer-5 inputs
show at most `3.43322754e-05` difference after attention RMS and
`1.90734863e-05` after post-attention RMS, but their Q8_K activation blocks are
identical at both projection points. The first observed Q8_K integer change
is therefore at layer 7. Trace artifacts are under
`/private/tmp/q35-riscv32-probe-20261204/cpu-p0-{cpurefinput,siminput}-layer6-trace7-current/`.
The layer-6 traces are in the corresponding `*-layer5-trace6-current/` directories.

## Layer 6 same-input boundary confirmation (2026-12-05)

The saved position-zero TTSim layer-6 output was compared against a standalone
CPU continuation fed the exact TTSim layer-5 output. The layer-5 input capture
matched byte-for-byte; all 2,560 layer-6 outputs remain within the established
`2e-5` slice tolerance (maximum absolute error `9.53674316e-06`, RMS
`2.44448053e-07`). This does not validate every internal layer-6 operation,
but it provides no evidence of a large layer-6 worker error. The layer-7 Q8_K
flip follows the small upstream boundary difference and its quantization
threshold. No inference code changed and no Pioneer hardware was accessed.

## Exact simulator-state warm audit (2026-12-05)

A fresh two-position 428-step TTSim replay exported the full first-position
state only after its worker audit: 24 recurrent H/D pairs plus all 8 dense
K/V states. The 392-entry state destination map was regenerated from the
current fixture; command/templates/records/weights hashes match the pinned
combined fixture, and the map SHA-256 is
`75ee2a19c50a39fac9de034f103b9fe236fbbd36fbbc859c97d3871b8b6f6c83`.

Position zero selected reference token `261`, but its final hidden tensor
still differs from the independent CPU trace at 2,558/2,560 values (max
absolute error `0.370739102`). Warm position one selected `1850` rather than
the reference trace's `89598`; its final tensor differs from that independent
trace at 2,558/2,560 values (max `0.162712514`). Neither full decode is a
numerical pass.

A separate state-aware CPU boundary audit then injected the simulator's
captured first-position recurrent and K/V state while feeding each exact
simulator warm activation into the next CPU layer. This continuation also
selected token `1850`, matching the simulator token. Layer 31's final hidden
comparison passed the layer tolerance (max absolute error `1.71661377e-05`),
but intermediate layer checks failed at layers 5, 8, 11, 12, 17, 19, and 30.
The first failure is layer 5 (`861/2560`, max `8.18222761e-05`); layer 8 is
`2394/2560`, max `0.00129111111`; layer 11 is `2424/2560`, max `0.00144949555`;
layer 12 is `2482/2560`, max `0.0020251181`; layer 17 is `2381/2560`, max
`0.000818528235`; layer 19 is `368/2560`, max `5.65797091e-05`; layer 30 is
`1942/2560`, max `0.00057220459`. The state-aware report is still FAIL even
though the final token matches. This narrows the warm issue to layer-boundary
math/state behavior rather than a missing simulator prior state.

The matching CPU warm-state export also identifies the first position-zero
state drift. TTSim hidden boundaries 0–6 match CPU within `5.24520874e-06`;
layer 7 is the first boundary outside tolerance (`2514/2560`, max
`0.00240516663`, RMSE `0.000385219517`). The recurrent H/D state comparison
matches through layers 0–7 and first differs at layer 8 (conv `8181/24576`,
max `0.0408887863`; delta `20307/524288`, max `0.0306868553`). Crucially, a
same-input CPU continuation injected with the exact TTSim layer-7 activation
reproduces TTSim layer 8 within `1.19209290e-07`. This shows the position-zero
layer-8 state discrepancy follows the already-diverged layer-7 activation;
it does not by itself implicate the layer-8 worker. The exact-state warm
failures listed above remain separate and unresolved.

Artifacts are under `/private/tmp/q35-riscv32-probe-20261204/`:
`full-run-state-first/`, `full-run-state-prefix/`,
`full-run-state-warm/`, `full-run-state-diagnostic/`, and
`warm-state-aware-oracle-current/summary.json`, plus
`cpu-warm-state-reference-current/` and
`first-state-vs-cpu-current.json`. These are exploratory TTSim and CPU-oracle
diagnostics, not physical P100A evidence. No load/prompt/decode hardware
timing, 100 tokens/sec result, clean hardware unload, or 27B preservation
check is established here.

## Two-position full TTSim replay diagnostic (2026-12-05, latest)

The full 428-step, two-position replay completed in one 120-worker simulated
resident process using the relaxed GCC16 RV32 image and the pinned full-model
fixture. The runner was explicitly allowed to continue after a mismatch to
capture both positions. Position zero emitted token `261`, matching its
reference, but its final 2,560-value hidden tensor failed: 2,558 values differ,
maximum absolute error `0.370739102`, RMSE `0.081839131`. Position one emitted
token `1850`, which differs from the supplied reference token `89598`; its
final hidden tensor also failed, with 2,558 values differing, maximum absolute
error `0.162712514`, RMSE `0.044207251`. The runner exited with its expected
diagnostic-failure status. A token match at position zero does not qualify as a
correctness pass.

Captured vectors and token files are retained under
`/private/tmp/q35-riscv32-probe-20261204/full-run-diagnostic/` as
`position0-layer31.bin`, `position0-token.txt`, `position1-layer31.bin`, and
`position1-token.txt`. TTSim reported `1,792,300,000` simulated instructions
over `13,199.1` simulated seconds (`135.8 KHz`); this is not decode
tokens/sec. This is a simulator diagnostic, not a Haiku SDK package or
physical P100A run. No Pioneer hardware was accessed; load/prompt/decode
timings, two valid warm outputs, 100 tokens/sec, clean unload, and 27B
preservation remain unverified. Next rewrite work should trace the first
same-input layer divergence and investigate why the current warm-token
reference is `89598` while the simulator selected `1850`.

## Warm replay and dense-attention diagnosis

The 428-step two-position graph completed on one exploratory 120-worker TTSim
fleet. Warm position one selected token `1850`, matching the CPU oracle, but
the final hidden tensor failed (`2559/2560` values differ; maximum absolute
error `0.232055187`). A matching token is not a numerical correctness pass.
The simulator reported `1,887,853,100` instructions over `13,870.8` simulated
seconds (`136.1 KHz`); this is simulator clock throughput, not decode
tokens/sec. The image uses temporary GCC16 RV32 tooling and is not a loadable
Pioneer package. No Pioneer hardware was accessed.

The earlier warm-boundary comparison used different CPU and simulator inputs
and is superseded. With the exact saved position-one layer-2 input and CPU-
derived packed K/V state, the isolated full layer-3 output still fails
(`2507/2560` values, max absolute error `0.00258238614`, RMSE `0.000715134`).
An isolated attention-context run with that same CPU-derived K/V state also
fails (`355/4096` values, max absolute error `0.000427827239`, RMSE
`2.2150e-05`). The attention-only residual output also fails against the CPU
trace (`2312/2560`, max absolute error `0.000575274229`, RMSE
`0.000155835`).

The focused 120-worker projection fixtures now account for paired K/V work:
60 workers write the key workspace and 60 write the value workspace. Their
record and layout audits pass. Against the fresh CPU trace and exact layer-2
input, Q projection matches 8,192 values within `6.67572021e-06`; key matches
1,024 values within `2.86102295e-06`; value matches 1,024 values within
`1.43051147e-06`. Fused attention RMS/save is bit exact across 2,560 values.
A separate attention output-projection fixture injected the exact 4,096-value
TTSim context into its input; all 2,560 output values match the CPU oracle
within `2.38418579e-07`. Using the exported position-one KV state, packed V
matches the CPU trace bit-for-bit and packed K matches 1,023/1,024 F16 values
(max difference `6.103515625e-05`). An offline replay of the exact query
normalization weights and position-one RoPE table matches the CPU query-normalized
and query-rotated traces bit-for-bit across 4,096 values each. The remaining
context mismatch is therefore in score/softmax/partial reduction or its
interaction with the one differing packed K value; the full attention layer
remains incorrect.

A focused CPU-row arithmetic sweep compared the current approximate negative
exponential with `expf`, single-precision with double-precision Q·K
accumulation, and split multiply-add with fused multiply-add. None materially
changed the gated-context comparison (maximum absolute error remained
`0.000427827239`, RMSE `2.2153e-05`). The exponential approximation and simple
dot-accumulator precision are not the cause; the remaining candidates are
F16 accumulator/reduction semantics, row/state alignment, and the single K
rounding difference. This sweep is diagnostic only and does not qualify the
attention worker. A separate candidate that rounded the softmax factors to
F16 before the online value update made the comparison worse (maximum error
`0.000549376`, RMSE `2.3152e-05`) and was rejected.

These results are offline simulator checks only. No two valid warm Pioneer
outputs, physical decode rate of 100 tokens/sec, separate model-load/prompt/
decode timings, clean hardware unload, or 27B preservation has been verified.

## Full simulator replay after attention precision change (2026-12-05)

The combined 428-record graph was replayed from the pinned 4B GGUF through
layers 0–30 on the rebuilt exploratory TTSim image. The first seven layer
boundaries (0–6) match the independent CPU reference within
`5.24520874e-06`. The first mismatch is dense layer 7 (`2455/2560` values,
maximum absolute error `0.00240516663`); later boundaries also diverge. These
are ordinary CPU-boundary comparisons, not same-input continuation checks.
The error matches the earlier layer-7 quantization-sensitivity result
`0.00240516663`, whose isolated same-input CPU continuation passed, but that
historical evidence does not verify this current graph. Layer 31 and candidate
token comparison were not retained: the runner reached its token-reference
read with a directory argument, then stopped with `IsADirectoryError`. The
warm pass did not run. No valid two-run result or hardware performance was
established.

The run used a temporary GCC16 RV32 build and compact linker script because
the Haiku SDK is unavailable; it is an exploratory simulator image, not a
loadable Pioneer package. A stack sample showed active simulated RV32 and
Tensix MVMUL/SFPU instructions. The simulator reported `943,725,200`
instructions over `6,926.4` simulated seconds (`136.3 KHz`); this is not
decode tokens/sec. No Pioneer access occurred.

The simulator CLI now rejects layer/token reference paths that are not regular
files before loading TTSim, with focused regression coverage. The failed
directory-path invocation exposed this guard gap. A corrected replay must use
`layer31.bin`, `token.txt`, `position1-layer31.bin`, and
`position1-token.txt` as file paths. This does not alter model inference code.

## Experimental dense-attention precision correction (2026-12-04)

The dense-attention query is now rounded to binary16 before its Q·K score,
matching the pinned llama.cpp F16 flash-attention conversion when K is F16.
The direct dense worker also models the CPU's F16 online value accumulator,
including its intermediate rounding after max rescaling. For the two-token
warm case, the hybrid reducer joins the two ordered one-token partials with
that same F16 update. Longer hybrid histories still use the parallel F32
partial merge and are not yet proven numerically equivalent to the CPU F16
accumulator.

The independent scalar reference, dense worker, and full dense-shard suite
pass; the flash decode partial suite also passes, including the position-one
hybrid worker test. The changed attention math compiles in an RV32IMF target
probe with the available `riscv64-elf-g++`. This is not the Haiku SDK build,
and the current matching service/role images could not be built with the
Haiku SDK. The updated math was later replayed through the combined simulator
image; that run stopped at the final token-reference read after capturing
layers 0–30, as recorded above. This edit remains a candidate correction, not a
verified model fix. No Pioneer hardware was accessed and no decode throughput,
100 tokens/sec, load/prompt timing, clean hardware unload, or 27B preservation
was established.

## Independent two-position simulator replay (2026-12-04)

The same 428-step graph completed a second time on one 120-worker simulated
resident fleet. Position zero selected token `261` and matched its verified
final hidden tensor exactly; its recurrent and dense state passed the worker
audit. Warm position one selected token `1850` and also matched the verified
simulator final hidden tensor exactly. This confirms a repeatable simulator
trace, not physical execution or throughput.

The full CPU warm-boundary audit again passes 23/32 layer checks and selects
the same token `1850`. It reproduces failures at layers 3, 7, 11, 15, 19, 23,
25, 27, and 31; maximum absolute error is `0.0262496471`. This is still a
numerical correctness failure even though the final token matches. The
simulator's `2,401,666,700` instructions over `17,173.2` simulated seconds
(`139.8 KHz`) are not decode tokens/sec. No Pioneer hardware was accessed,
and physical load/prompt/decode times, 100 tokens/sec, clean hardware unload,
and 27B preservation have not been verified in this run. Full repeat artifacts
are in
[`paired-two-decode-warm-repeat-audit-20261204.json`](benchmarks/qwen35-compact-resident-20261126/paired-two-decode-warm-repeat-audit-20261204.json)
and
[`paired-two-decode-warm-repeat-simulator-20261204.log`](benchmarks/qwen35-compact-resident-20261126/paired-two-decode-warm-repeat-simulator-20261204.log).

## Current checkpoint

The pinned 4B model SHA-256 matches the saved model identity. Its combined
paired K/V, paired FFN, fused RMS/save and flash-hybrid graph ran to the final
layer in the exploratory simulator. The 428-step decode captured all 32
layer boundaries; each is byte-identical to both the earlier full simulator
capture and the fused RMS/save reference. Layer 31 SHA-256 is
`cd98788adf4debf5984949e0bad9186caa090f02b518e7600b07d31bfcc3b272`. The
completed run used one simulated fleet and the reference token was 261. This
is one simulator decode, not two warm runs or P100A execution. A separate
same-input CPU audit still fails layer 8→9 and 17→18, so byte-for-byte graph
equivalence does not establish full-model numerical correctness. Full
artifact hashes and all 32 layer hashes are in
`benchmarks/qwen35-compact-resident-20261126/full-combined-simulator-audit-20261126.json`.

The position-zero state-layout extractor now uses the same paired K/V,
paired FFN and fused RMS/save compile flags as that combined image. Replaying
it over all 120 worker streams from the exact 428-step fixture validates all
record structures and extracts 392 state fragments. The resulting layout is
byte-identical to the previous map, but is now tied to the combined fixture's
template/record hashes. This establishes destination geometry only; no state
was captured and the layer 8→9 and 17→18 numerical audit failures remain.
See `benchmarks/qwen35-compact-resident-20261126/paired-combined-state-layout-20261129.json`.

A second execution of that exact 428-step fixture completed its terminal
120-worker audit, selected token 261, and matched the saved final hidden
activation exactly. After the audit it captured and validated all 56
position-zero state groups (24 history, 24 delta, 8 dense KV), 52,723,712
bytes total, with finite values and exact sizes. State-file hashes and the
run summary are in
`benchmarks/qwen35-compact-resident-20261126/paired-combined-state-capture-20261129.json`.
This is simulator state only; warm position correctness and physical execution
remain unverified.

The position-one command builder previously rejected the combined graph's
428-step ticket even though the simulator runner accepted it. The allowlist
now includes 428, and the focused handoff test passes for the new sequence
(`trigger 2`, `epoch 23`, `first sequence 429`, position 1, token 261). A
provisional CPU warm-state audit was run with position-zero simulator
snapshots as its comparison tensors. Those are not position-one outputs, so
its mismatches and 1,850 token comparator are not valid warm correctness
evidence. The earlier cold-snapshot comparison is superseded; the actual
position-one trace is recorded below. See
`benchmarks/qwen35-compact-resident-20261126/paired-warm-state-cpu-audit-20261129.json`.

## Two-position simulator trace (2026-11-30)

The full 428-step graph completed position zero and one in the same resident
simulator session. Position zero selected token 261 and matched the saved
final hidden tensor exactly. Position one selected token 1850, matching the
CPU oracle's warm token 1850. The position-one boundary audit passes 23 of 32
checks; recurrent layers 0–2 match within `4.8e-7`, while all seven dense-
attention layers and layers 25 and 31 fail numerical tolerance. The largest
final-hidden difference is `0.0262496471`. This is a simulator token match,
not a full numerical pass, a physical run, or a throughput result. See
`benchmarks/qwen35-compact-resident-20261126/paired-two-decode-warm-audit-20261130.json`.

A provisional same-input CPU audit used the pinned model and authenticated
oracle. Initial layer 0 and 14 of 15 transitions through layer 15 passed; the
layer 8→9 transition repeated the existing 36/2,560-value mismatch (maximum
absolute error `2.74516642e-05`). All 15 CPU continuation runs selected token
261. A targeted same-input replay from layer 17 reproduced the existing layer
17→18 failure: 2,469/2,560 values differ, maximum absolute error
`0.00355863571`; CPU token remains 261. A targeted layer 24→25 CPU replay
passed with maximum absolute error `1.90734863e-06`, also selecting token
261. A CPU continuation from the candidate layer-30 activation passed the
final-layer reference with maximum absolute error `1.90734863e-05` and
selected token 261. The completed simulator later captured layer 31 with the
same reference hash. The layer 9 and 18 mismatches remain numerical audit
failures, not full-model passes.
Reports are
`benchmarks/qwen35-compact-resident-20261126/provisional-same-input-audit-20261126.json`,
`benchmarks/qwen35-compact-resident-20261126/provisional-layer18-audit-20261126.json`,
`benchmarks/qwen35-compact-resident-20261126/provisional-layer25-audit-20261126.json`,
and `benchmarks/qwen35-compact-resident-20261126/provisional-layer31-cpu-audit-20261126.json`.
See the benchmark evidence for the existing quantization-threshold
investigation.

The last strict Haiku SSH preflight on Nov 26 returned `No route to host`;
the separate strict Linux profile timed out. On Nov 29, the user asked for a
power-down and then said they had it; no SSH or relay action was performed by
the assistant afterward. Current Pioneer power, process, lock, and stable-driver
state are unknown. Recheck the matching read-only preflight before any card
access.

The combined paired K/V, paired FFN, fused RMS/save and flash-hybrid graph
completed one 32-layer simulator decode. All captured layers match prior
simulator references byte-for-byte, but the independent same-input CPU audit
still fails at layers 9 and 18. No two-warm-run result, physical rate, or clean
physical unload is established. A separate paired-FFN-only diagnostic also
failed its final-hidden comparison; its log is
`/private/tmp/q35-ffn-pair-two-decodes-sim-20261126.log`.

A fresh strict Haiku SSH preflight timed out before connecting. The last
successful same-day read-only check reported no 27B/4B inference process, no
exclusive lock, and stable driver55 generation 2 `cold0 active_owner0`; do
not treat that earlier observation as current. No accelerator access or
power action occurred. Repeat the process, lock, and driver-idle preflight
before any future device access. See
`benchmarks/qwen35-haiku-idle-20261126/EVIDENCE.md` and
`benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The paired dense K/V graph now has a passing four-layer simulator result. A
matched marker ties the 54-step fixture to its stream-version-7 image; the
full worker audit completed, and all 2,560 final values were bit-identical to
the previously CPU-validated four-layer output. Its 55th record faulted as
designed. This does not establish full-model correctness, physical execution,
recovery, or decode tokens/sec. See
`benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The guarded paired dense K/V variant now compiles and links on the Pioneer
with its installed Haiku RISC-V GCC/binutils. The output is a non-loadable
RV32IMF/ILP32 compile-only witness from source commit `e154a69362`; section
sizes are 4/56,428/37,472 bytes and the existing compiler stack-envelope
checks pass (maximum reported envelope 7,648/8,192 bytes including allowance).
The board lacks Python, so the builder's compile/link commands were reproduced
directly and its unchanged stack checker was run on locally copied compiler
reports. This does not execute the paired graph or establish valid full-model
output, hardware recovery, or tokens/sec. See
`benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The guarded dense K/V pairing recorder now builds its own stream version 7
schedule (428 decode / 425 prompt steps). ASan/UBSan graph tests check all
eight dense layers pair 60 key and 60 value projection workers, then pack from
their disjoint scratch regions. A worker-level mock confirms the PackValue
path's 128 half-precision outputs and rejects workspace aliasing in other
attention modes. Both driver-header packagers and the generic numerical
simulator runner reject the marked image unless a matching numerical fixture
is supplied. The four-layer simulator run now passes as recorded above; no
full-model output is established.
The target Haiku cross-toolchain is not present in the workspace; an on-board
compile/link now passes as recorded above. See
`benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

An audit of the recorded compact 436-step decode found 153 projection steps
with 120 active matrix workers and 16 with 64; the latter are separate dense
key and value projections that currently share scratch. The weight requests
total 2,734,387,200 bytes per decode under this schedule. This is a fixture
analysis, not measured bandwidth or throughput. Pairing K/V with disjoint
scratch is a direct rewrite opportunity to use all cores on those steps;
state ordering and correctness must be established. See
`benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The exact normal-counter resident image rebuilt byte-for-byte with compiler
stack call-graph output. The merged compilation graphs show a longest known
static chain of 4,656 bytes from the resident entry, with no unresolved,
dynamic or cyclic nodes in that compiler audit. This is not a whole-device
stack or physical-execution proof. See
`benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The compile-only retained recovery adapter now waits two seconds before its
first ASIC-reset PCI poll, including after a resumed pending operation, then
polls at 100 ms. Simulations using the actual reset routine and adapter cover
an interrupted wait and resume without a repeated trigger; the fused Haiku
build still rejects loading. The earlier root AER appeared before endpoint
polling, so this timing change is not proof of a fix or physical recovery.
See `benchmarks/qwen35-pin-kernel-20261125/EVIDENCE.md`.

The warm same-input auditor can now inject both prior simulated KV and the
preceding activation for dense layers, as well as recurrent state for other
layers. Real 4B CPU self-injection controls with CPU and separately captured
simulator KV each reproduced all 68 artifacts. This prepares a stronger
comparison for the running capture; it does not make that capture or any
hardware execution a pass. See
`benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

A second full simulator diagnostic now requests first- and second-position
layer boundaries plus all first-position state, using the validated full-graph
state map; session `46629` is running alongside the earlier capture. The
capture checker now rejects non-finite half-precision KV as well as recurrent
state, but this process started before that fix and must be independently
validated before use. The results remain provisional and simulator-only. See
`benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

The compile-only retained recovery gateway and link-reset witness now build
together. Simulated tests cover the actual recovery orchestration and, in a
separate composition with a stubbed recovery operation, the retained lease,
pins and link-reset algorithm across retries and faults. No link pulse was
replayed. The physical retirement proof still denies; this is not evidence of
physical recovery. See `benchmarks/qwen35-pin-kernel-20261125/EVIDENCE.md`.

The ongoing full two-position diagnostic selected reference token 261 at its
first position, but failed the strict hidden-state comparison for 2,558 of
2,560 values. It proceeded only under explicit diagnostic acknowledgment;
position one is running and its first layer snapshot is provisional until the
fleet and candidate audit. It is not a valid warm run. See
`benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

The exact normal-counter compact resident image started and stopped on all
120 simulated workers; a corrupt template faulted its designated worker
while the others stopped. A separately guarded four-layer graph check using
the same image completed all 55 steps on 120 simulated workers, matching all
2,560 reference values within `5.00679016e-06` before its deliberate fault.
These use the patched simulator and do not establish physical launch,
recovery, valid full-model output or speed. See `benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The exact normal-counter compact qualification image linked into the
non-loadable driver completed two 120-worker standalone model-weight
projections for each of Q4_K, Q5_K and Q6_K in the exploratory simulator.
All 1,920 values per command passed and the simulated roles stopped. The
path did not execute cycle-counter profiling, and the simulator is patched;
this is not physical execution, recovery or throughput. See
`benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The separately marked unprofiled compact qualification service completed
two Q4_K, Q5_K and Q6_K projections using 4B model weights on 120 simulated
workers; each command checked 1,920 values, and all simulated roles stopped.
An older role image failed on an unsupported NoC read and a second failed
startup; the successful role bytes match a fresh current-source build. This
uses a modified exploratory simulator and a different image from the
normal-counter driver build, not physical inference or throughput. See
`benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The fused Haiku driver now compiles and links with both the actual compact
resident service and a newly built matching compact standalone qualification
service, replacing the older placeholder in this compile check. Shared graph
objects matched byte-for-byte, both qualification builds reproduced, and the
linked driver retained its no-I/O `B_NOT_ALLOWED` guard. Header and unsafe
build-option tests passed. The images remain non-loadable; qualification
execution, physical ownership, recovery and speed remain unverified. See
`benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The warm boundary auditor now accepts any available audited recurrent-state
pairs, checks their exact readback and hashes, and labels all other layers as
using CPU prior state. Synthetic full-graph tests cover mixed state sources,
readback failure and incomplete inputs. The currently running full capture did
not request state snapshots, so the enhanced mode has not audited that run.

For the isolated warm dense layer-3 replay, the offline CPU continuation
using the exact simulated gated attention matched all 2,560 simulator layer
outputs within `2.38418579e-07`; its residual matched within `1.04308128e-07`.
The attention and full-layer captures were separate audited simulator runs
using the same input and prior KV. Self-injection and invalid-input tests
passed. A continuation with independently calculated float attention also
matched the layer within `2.38418579e-07`, using simulator projections and
prior KV. This narrows the isolated mismatch; it is not a full-model or
hardware pass. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

Warm recurrent layers 0, 1 and 2 each matched all 2,560 simulated outputs with
maximum absolute error `4.76837158e-07` when the offline CPU reference was
given the same input and previously audited simulator history and delta state.
Layer 0 used a separate first-layer fixture; layers 1 and 2 used the four-layer
capture. Self-injection, sensitivity and loader rejection checks passed.
These are isolated replays, not a full-model or hardware pass. See
`benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

The simulator runner now accepts separate first- and second-position snapshot
destinations in one execution; destination and existing boundary tests pass.
The current capture predates the change and requests only warm snapshots.
The paired mode has not yet been exercised with the actual simulator image.

The boundary auditor can now check each warm simulator layer using the exact
preceding simulator activation. Synthetic tests cover 32 layers, a mismatch
and an incorrect first token. Its CPU retains CPU position-zero state, so the
report explicitly does not claim same-state comparisons. The full simulator
capture is still running; this is not a new model or hardware pass.

The warm query, key and value projection slices passed CPU comparisons. An
independent float attention calculation using CPU-normalized/rotated injected
simulator projections and the simulated prior KV matched all 4,096 simulated
context values within `5.36441803e-07`; the CPU F16 flash-attention result
differed on 170 values. This supports an attention-precision explanation for
the isolated context difference, not a full-model pass. The offline CPU
selected `[261, 89598]` with flash/F16 KV and `[261, 1850]` with non-flash/F16
KV; the failed simulator diagnostic also selected `[261, 1850]`, but its
strict hidden-state comparison remains failed. The full two-position capture
remains session `45891`. No hardware access or throughput measurement occurred.

The focused nine-step warm dense-attention replay failed its context check on
171/4,096 values, maximum absolute error `0.000502943993`, after its
120-worker terminal audit. The discrepancy is present before the output
projection and FFN. The full two-position capture remains session `45891`.
No hardware output or throughput was measured.

The isolated warm dense layer-3 replay failed on 2,489/2,560 output values,
maximum error `0.00480294228`; its attention-residual slice also failed.
Injecting its exact prior simulated KV into the CPU reference left the CPU
layer output unchanged, so that earlier KV difference does not explain this
isolated failure. A host same-input position-one rotary check matched CPU
queries and keys bit-for-bit, without establishing device execution. The
focused hybrid-attention-context result is recorded above; the full
two-position capture remains session `45891`. No hardware result.
See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

Isolated warm replays for layers 1 and 2 each completed the 120-worker audit
and matched all 2,560 CPU output values, maximum absolute error
`7.15255737e-07`. They used captured position-zero simulator state and fresh
simulator fleets. The analogous dense layer-3 warm replay failed as described
above; its captured prior KV had two strict comparison failures.
The full two-position capture remains session `45891`.
See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

The four-layer simulator capture passed its worker and final-hidden checks;
all six position-zero recurrent-state comparisons for layers 0–2 passed.
Layer 3's dense KV check failed on two of 2,048 half values at the existing
tolerance. Injecting a separately captured simulator layer-2 boundary into
the CPU reference left the same two failures; all four remaining differing
half values are close to rounding midpoints. The exact layer-2 input for this
capture was not independently observed, so the cause remains unproven.
See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

The separate token-261 warm layer-0 simulator replay completed its 120-worker
audit and matched all 2,560 independent CPU reference values, maximum
absolute error `2.38418579e-07`. It imported the earlier simulated token-42
state and used a separately authenticated embedding tile. This narrows the
investigation but does not validate the failed full-model run, later layers,
physical inference or throughput. See
`benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

The reference captures position-one convolution and delta input state for all
24 recurrent layers without changing its existing outputs. A saved, separate
first-layer simulator handoff passed comparison for all 24,576 convolution
and 524,288 delta values at the existing tolerance. The focused replay of that
state with actual next token 261 has completed as described above. The
four-layer graph state capture has also completed, as described above. The
full two-position capture remains active in session `45891`.
The token-261 embedding tile matched authenticated raw GGUF rows and rejected
corruption. These are simulator and offline-reference checks, not full-model
or hardware validation. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

An offline experiment replaced all 32 first-position CPU layer boundaries
with the audited simulator boundaries before running position one. It still
selected the reference's second token 89598, rather than simulated 1850; an
all-layer self-injection reproduced all 68 baseline files. This suggests the
boundary drift alone is insufficient to reproduce the mismatch in this CPU
experiment, but the CPU's recurrent and KV state are not the simulator's.
The in-progress simulator capture is still needed to investigate that state
and subsequent device operations. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

The offline reference now supports injecting a captured layer output into the
second position while retaining its own first-position recurrent state. A
self-injection reproduced all 68 two-position output artifacts byte-for-byte;
a changed injection left the first 34 files unchanged and changed the second
final layer. This prepares a same-input investigation of the pending simulator
capture, but the CPU and simulator may have different recurrent state. See
`benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

The two-position unpaired simulator diagnostic failed: position zero selected
reference token 261 but failed the strict hidden check, then position one
selected 1850 instead of reference 89598. The runner audited the second
candidate but rejected it before collecting that hidden state. An explicit
diagnostic-only repeat now captures the second position's layer boundaries
and terminal output even on a final-token mismatch, while still exiting with
failure. It is running as session `45891`; no result is available. First-token
mismatch, invalid fleet receipts and missed snapshot windows remain hard
failures. The earlier mismatch alone does not distinguish numerical drift
from incorrect state handoff. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

The Pioneer is again reachable through its pinned Haiku SSH identity. A
read-only process listing found no inference process; the recorded stable
driver, guard and administrative utility hashes matched, and its CPU-only
status reported driver55 generation2, cold0, active_owner0 and guard1. Both
project locks were absent; both model files had their recorded sizes and file
metadata. Model contents were not freshly hashed and the card was not
accessed. Repeat the complete preflight immediately before any card use.

The device-manager `find_child_node` wrapper now also holds the recursive
manager lock while releasing the last iteration cursor. The saved code
released it after the lock was dropped, allowing final destruction to mutate
a parent's child list without that lock. The extracted methods reproduce the
old unlocked release on simulated nodes and pass with the fix. With both
tree fixes, two retained-pin Haiku/RISC-V builds produced the same kernel;
the saved ordinary and spin-idle controls reproduced byte-for-byte. Neither
new kernel candidate was installed or booted. This is not physical-removal,
firmware or DMA exclusion. See `benchmarks/qwen35-pin-kernel-20261125/EVIDENCE.md`.

Haiku's device-manager registration checked for duplicate children before
taking its lock, allowing concurrent PCI reservation attempts to pass the
check together. The check and insertion now share the existing recursive
manager lock. A deterministic 16-thread simulated-node test reproduced 16
accepted duplicates with the saved baseline and one acceptance with the fix;
it also checked root registration and a reentrant caller. A second test
using the actual PCI reservation function reproduced the 16-way baseline
failure and admitted one claimant with the fix. The saved ordinary
and spin-idle control kernels reproduced byte-for-byte, and Haiku/RISC-V
pin-service kernels linked with and without the retained service. These
kernel candidates were not installed or booted. The fix makes software
reservation admission atomic; it does not prove device presence or exclude
firmware, DMA or raw MMIO writers. See
`benchmarks/qwen35-pin-kernel-20261125/EVIDENCE.md`.

The compile-only retained recovery sequence now keeps the persistent guard
cold and the PCI reservation held while the controller lease, pins and
physical-retirement proof are pending. Only after lease and pin retirement
does it attempt unreserve once and complete the guard. Failed unreserve or
guard completion stays cold; a fault raised during context destruction also
keeps the cookie quarantined and prevents a success report. Focused tests
exercised the actual guard and recovery code against simulated resources;
the gateway checks its reservation ledger before every retry and refuses to
resume after a simulated loss. The physical proof still denies retirement and
no hardware was accessed.

The compact two-region simulator completed its 436-step worker and candidate
audit and selected reference token 261. All 32 captured layer outputs are
byte-identical to the previously audited three-region fused run. Its strict
final hidden-state comparison still failed on 2558/2560 values, maximum
absolute error 0.370739102. This is not a valid hardware or warm-run result
and gives no decode rate. See `benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The compile-only recovery ioctl now routes through a persistent gateway that
holds the pin and controller modules, validated node pins and controller lease
across calls. It checks the ordinary recovery-owner admission before acquiring
them, refuses to adopt an already-started reset, and accepts retries only for
the same validated guard ticket. It retains ownership on uncertain
failure and waits before completing the guard without reporting success.
The production hardware-retirement proof currently always returns false;
there is no physical recovery or reusable hardware path yet. The actual
gateway passed simulated retry, missing-module, topology-mismatch,
partial-acquisition and proof-gated retirement tests; simulated proof is
injected only in the test. The full compact Haiku driver linked with the
gateway and still refuses initialization; unsafe flag combinations failed
to compile. Nothing was installed, booted or run on the card. See
`benchmarks/qwen35-pin-kernel-20261125/EVIDENCE.md`.

The retained ECAM service now exports begin, park, resume and finish to a
driver adapter in an explicitly non-loadable configuration. Simulated tests
compose the actual device-manager service, actual ECAM service and controller
lease through the driver-side binding across retry threads; an injected
controller-finish failure re-parks the lease and retains both pins. The
validated PCI
profile can hand the card and root-port nodes to a callback that acquires its
own retained pins before the existing temporary pins are released. The actual
profile/pin handoff passed simulated positive and identity-refusal tests. The
compact resident driver linked with this binding; the ECAM component linked
and its controller initialization still rejects use. The saved ECAM baseline
was reproduced before a separate fixed-probe qualification control was built.
No candidate was installed or booted. In the compile-only retained mode,
recovery completion now keeps the owner and cold latch until the caller has
retired the controller lease and both pins; it reports incomplete recovery to
the caller until then. The actual recovery sequence and deferred finalizer
passed simulated tests. The ordinary loadable recovery ioctl does not use
this non-loadable gateway and no physical release proof exists. Physical
removal, firmware and DMA/MMIO exclusion remain unproven.

An opt-in Haiku device-manager module now retains initialized card or root
nodes across recovery calls using monotonic IDs and owner/session checks.
Its actual implementation passed simulated concurrent, reentrant, stale-ID,
removal and reference-count tests; both the retained-service and ordinary
pin-service Haiku/RISC-V kernels linked after reproducing the saved control
kernels. Neither candidate was installed or booted. This only retains
software lifetimes: the recovery gateway does not use it yet, and physical
removal, DMA/MMIO and firmware exclusion and reset safety are not established.
See `benchmarks/qwen35-pin-kernel-20261125/EVIDENCE.md`.

The fused 32-layer simulator reached its audited token 261, matching the
reference, but failed the existing strict hidden-state comparison on 2558 of
2560 values (maximum absolute difference 0.370739102). Its 32 captured layer
boundaries match the baseline byte-for-byte. The completed same-input audit
passed 30 of 32 layers, with layers 9 and 18 failing. This is not a valid warm
hardware run or a throughput measurement.

The fused tree Haiku driver now also links with the actual compact resident
image and no unresolved symbols. The temporary linked artifact retained the
exact compact bytes and the no-I/O `B_NOT_ALLOWED` initialization guard; its
qualification image remains an older placeholder. It was deleted without
installation. This is not hardware launch, recovery or throughput evidence.
See `benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The full fused tree Haiku driver also compiles to a temporary object
containing the actual normal-counter compact resident text and dispatch, each
verified byte-for-byte in the object. The qualification image is still an
older placeholder. The generated header is restricted to compile-only mode,
and disassembly confirms `init_hardware` returns `B_NOT_ALLOWED` without I/O;
existing image packagers still reject compact images. This does not validate
the counter-enabled image in simulation, physical ownership, launch, recovery
or throughput. See `benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The complete Haiku driver source now compiles with the fused tree resident
configuration: incompatible old host-per-operation sequence handlers are
explicitly denied in that configuration. The ordinary configuration passed
a syntax control, the fused tree configuration produced an unlinked RISC-V
object, and a focused test confirmed all four denied handlers. The compile
used older image headers only as placeholders; the result is non-loadable and
does not validate image compatibility, physical launch, recovery or speed.
See `benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The fused tree graph's template installer and held-service integration passed
with fake per-core MMIO, and the fused tree resident-model host probe
cross-compiled for Haiku/RISC-V. Both are now included in the target suite.
The prior broad target suite exited zero, but overlapped fixture and test
edits; the affected checks were separately rerun. No physical launch,
recovery or decode rate is established.

The compact graph's higher-level resident runner and driver owner now pass
simulated tests in fused and tree-fused modes. The fake service fixture was
extended to clear and verify both previously unmodeled activation-sharing
packets before worker startup. Additional tree-fused tests cover simulated
transport reuse across tokens, retained failed close and proof-gated owner
retirement. The broader target suite overlaps these test edits, so focused
reruns validate the changed tests. All physical ownership, launch and
recovery requirements remain open; no card was accessed. See
`benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`.

The completed baseline's all-layer same-input audit passed 30/32 checks and
failed layers 9 and 18 under the unchanged tolerance. The separate CPU token
check from the exact final simulated hidden state matched the audited token
`261`. Earlier input-specific counterfactuals explain the observed layer-9
and layer-18 differences; the audit still fails and does not establish warm
output, hardware correctness or throughput. The full report is committed as
`benchmarks/qwen35-mixed-full-sim-20261125/baseline-same-input-audit-20261126.json`.

The baseline 524-step full simulation completed its worker/candidate audit
and selected reference token `261`, but failed the unchanged final hidden
state comparison on 2,558/2,560 rows (maximum absolute difference
`0.370739102`). The independently audited layer-31 replay reproduced that
full hidden state byte-for-byte. See above for the completed same-input audit.
This is not a full numerical pass, a warm run, hardware inference, recovery
or throughput. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

The resident host graph metadata now handles the fused RMS/save operation and
counts the flash dense-attention producer and reducer separately. Previously
the optimized graph could execute in simulation but its host transaction
could not prepare the matching graph. Fused recorded and predicted states
match for prompt and decode across two positions; real host transaction and
session simulations passed for ordinary, paired, hybrid and fused modes, and
the fused host probe cross-compiled for Haiku/RISC-V. The full target suite is
running. The unpaired two-position diagnostic selected first token `261`, but
failed the fixed-reference hidden-state check; it has continued only for
diagnosis. These do not establish a full-model pass, physical ownership,
no-reboot recovery or throughput. See
`benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md` and
`benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

An isolated final-layer replay from the baseline's captured layer-30 input
passed the 120-worker audit and all 2,560 reference comparisons (maximum
absolute difference `1.90734863e-05`). An independent offline CPU reference
selected token `261` after retaining the exact replay output. This does not
yet establish the running full simulator's own final output or candidate;
the layer-30 capture remains provisional. No card was accessed.

The baseline simulation's six additional same-input checks from layer 24→25
through 29→30 passed the existing tolerance. The 32-layer capture is still
running, so these snapshots remain provisional until its worker and candidate
audit completes. The compact and fused captures matched all overlapping
baseline snapshots byte-for-byte when checked. This does not establish a
completed full-model run or any hardware result.

The layer-18 Z, alpha, beta, convolution and recurrent-update slices also
passed their independent references. A CPU counterfactual found one changed
Q8_K integer in the following output projection; the resulting projected
residual matches the simulated residual within `9.53674316e-07` for this
input. A CPU continuation from the exact simulated residual also matches all
2,560 final-layer values within the existing tolerance (maximum absolute
error `1.14440918e-05`), supporting the same explanation for this input's
larger final-layer discrepancy. These are offline diagnostics, not hardware
correctness or performance results.

The mixed-optimization, two-region resident image passed a four-layer
simulation on all 120 simulated workers; all 2,560 values matched the reference
within `5.00679016e-06` and were byte-identical to the size-optimized image.
The layer-18 same-input replay reproduced the captured discrepancy: attention
normalization passed bit-for-bit, but the attention residual and final layer
failed the existing numerical tolerance. The QKV projection slice passed all
8,192 rows with maximum error `5.00679016e-06`; see the newer counterfactual
above. These checks do not establish full-model correctness,
physical recovery or throughput. No card was accessed. Continue only the
resident rewrite and recovery before benchmarking and Assistant integration.
See `benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md` and
`benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`.

> **Provisional layer-18 discrepancy (2026-11-26):** The ongoing baseline capture's same-input CPU checks passed transitions 15→16, 16→17 and 18→19 through 23→24. Transition 17→18 failed on 2,469/2,560 rows, with maximum absolute error `0.00355863571`; its cause is unknown. The captured layers remain provisional until the full fleet audit. An independently audited complete layer-18 replay and an attention-only replay using the exact layer-17 simulator input are active as sessions `85356` and `38101`. The original simulator source labels the required cycle CSR unsupported; a temporary counter experiment was discarded, the original simulator was rebuilt from its unchanged exploratory source, and existing runs remained live. Do not enable the profiled image in ttsim by bypassing that restriction. No card was accessed; see `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Compact two-region simulator image (2026-11-26):** An `-Oz` fused hybrid resident build fits in the service owner's declared text and dispatch limits and passed all 2,560 values of an authenticated four-layer simulation on 120 simulated workers (maximum error `5.00679016e-06`); its output matched the prior three-region fused image byte for byte. Its full 32-layer simulation is active as session `98440`. A mixed-optimization four-layer run remains active as session `99286`. Both `-Oz` and mixed images also compile with the normal cycle-counter path enabled; the largest dispatch is 39,236 bytes and its conservative graph stack envelope is 7,920/8,192 bytes including allowance, not a whole-program proof. Fake-IO service-owner checks passed at this size; explicit markers prevent driver packaging and simulator execution of the profiled build. No physical ownership, recovery, hardware execution or decode rate is established. Other full-model simulations remain active. No card was accessed; see `benchmarks/qwen35-compact-resident-20261126/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Layer-9 quantization diagnosis (2026-11-26):** The isolated 9,216-value SwiGLU replay passed at maximum absolute error `2.38418579e-07`. Its difference from the CPU trace changed one Q8_K integer and block sum before the layer-9 Q6_K down projection; an independent counterfactual reproduced a `2.74332124e-05` maximum projection change, versus `1.19209290e-07` from scale changes alone. Injecting the exact simulated SwiGLU into the authenticated offline CPU oracle and adding the exact simulated residual matched the simulated final layer within `1.19209290e-07`; a self-injection control reproduced 50 artifacts byte for byte. This supports a quantization-threshold explanation for this particular layer/input, without relaxing the existing final-output check or establishing full-model correctness. Provisional baseline same-input transitions 10→11 through 14→15 also passed; the full baseline, fused full-model and two-token diagnostic simulations remain active. No card was accessed and no hardware rate or recovery was established. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Layer-9 feed-forward diagnosis (2026-11-26):** The isolated attention residual and post-attention normalization passed the strict all-row comparison (maximum absolute errors `1.90734863e-06` and `3.81469727e-06`). An offline CPU oracle was extended to inject the exact simulated attention residual: even from this identical feed-forward input, the isolated simulated final layer still failed on 36 rows, maximum absolute error `2.74404883e-05`. The oracle's self-injection control reproduced 47 existing tensors, logits and token byte for byte; additional FFN tracing preserved the existing recurrent and dense control outputs. The simulator runner now supports an explicitly isolated 9,216-row comparison; see the newer status for its result. These are simulator-only diagnostics, not full-model correctness, hardware execution, recovery or throughput. No card was accessed. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Fused four-layer pass and layer-9 discrepancy (2026-11-26):** The authenticated fused four-layer simulator completed 55 recorded steps on 120 simulated workers, then hit the intentional record-56 fault; all 2,560 values passed the independent reference, with maximum absolute error `5.00679016e-06`. The fused 436-step full-model simulation is active in session `20202`, with intermediate snapshots pending. In the separate, still-running baseline capture, provisional same-input checks passed transitions 7→8 and 9→10, but 8→9 failed the existing tolerance on 36/2,560 rows (maximum absolute error `2.74516642e-05`). The audited isolated layer-9 replay reproduced the same failure, and its output matched the captured layer-9 tensor byte for byte. A separate attention-residual replay passed (maximum error `1.90734863e-06`); see the newer status for the post-normalization result. The paired full-decode simulation selected the reference first token `261`, but failed its strict final hidden-state comparison and did not run the second token. These are simulator-only observations, not a full-model pass, hardware execution, recovery or throughput. No card was accessed. See `benchmarks/qwen35-fused-rms-save-20261126/EVIDENCE.md` and `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Fused full fixture prepared (2026-11-26):** The authenticated fused 32-layer decode fixture contains 436 records and 2,740,473,856 staged bytes; its weight digest matches the earlier full fixture, and all 31 intermediate boundary layouts passed the 120-worker audit. This was preparation, not a full-model execution; see the newer status above for subsequent runs. No card was accessed. See `benchmarks/qwen35-fused-rms-save-20261126/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Fused boundary auditing (2026-11-26):** The simulator observer now validates fused RMS/save boundary records across all 120 workers, including disjoint input, normalization-output and residual ranges. The authenticated four-layer fixture passed its record-layout audit; negative tests rejected wrong cores, modes and overlapping writes, and the fixed record ABI cross-compiled for RV32. The fused four-layer execution is still active and has no numerical result. Full-model and two-token simulations remain active. No card was accessed. See `benchmarks/qwen35-fused-rms-save-20261126/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Fused RMS/save graph recorded (2026-11-26):** The non-loadable paired hybrid graph now records 64 fused residual-save/RMS steps across 120 workers, reducing decode records from 500 to 436; full prompt/decode recorder and partial-stage abort tests passed under ASan/UBSan. The linked experimental resident image fits its regions after an initial code-size failure; packaging guards reject it as a driver image. An authenticated four-layer simulator run is active in session `13066` with 55 steps, but has no numerical result yet. The 32-layer capture and two-token diagnostics remain active. No card was accessed. See `benchmarks/qwen35-fused-rms-save-20261126/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Eight same-input layers pass; fused RMS/save candidate (2026-11-26):** All eight captured position-zero layer transitions passed independent same-input CPU comparisons; the final tensor matched the earlier eight-layer simulated output byte-for-byte. The usual fixed-reference layer-7 comparison still fails at the documented quantization threshold. A new fused residual-save/RMS worker, stream opcode and dispatch branch passed 120-worker ASan/UBSan host tests and RV32 cross-compilation; the model recorder does not yet emit it and no full image or ttsim run uses it. The 32-layer capture and two-token diagnostics remain active. No card was accessed. See `benchmarks/qwen35-fused-rms-save-20261126/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Full-model boundary capture and same-input audit (2026-11-26):** The chained layer-7 replay passed and reproduced the original eight-layer simulated output byte for byte. An all-32-layer position-zero simulator capture is active in session `75817`; an independent batch oracle compares each captured layer against the next CPU layer from the exact same preceding simulator input. Its four-layer control and mismatch/incomplete-capture negative tests passed. This is simulator-only diagnostic evidence; the full capture, warm positions, hardware recovery and 100 tokens/sec remain unverified. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. No card was accessed; continue only rewrite and recovery before benchmarking and Assistant integration.

> **Chained layer-7 replay passed (2026-11-26):** Replaying layer 7 with the actual chained layer-6 simulator output matched the independent same-input CPU continuation within `8.94069672e-07`; its complete result was byte-identical to the earlier sequential eight-layer output. The layer-7 Q8_K counterfactual identifies a one-value quantization threshold for this input. This validates that boundary in the exploratory simulator, not the later layers, warm positions or hardware. The instrumented eight-layer and two full-decode diagnostics remain active. No card was accessed. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Six-layer pass; layer-7 quantization sensitivity (2026-11-26):** The 120-worker sequential six-layer simulation passed all 2,560 values (maximum absolute error `5.00679016e-06`); the sixteen-layer run failed its first reported row. Isolated layers 6 and 7 and layer 6 with the actual six-layer simulator input passed. An independent CPU continuation from that chained layer-6 output matched the failing sequential eight-layer output within `8.94069672e-07`; a single changed Q8_K integer explains the layer-7 Q projection jump in this input. This does not validate the full model or hardware. The four-layer snapshot control passed; the instrumented eight-layer run, a chained layer-7 replay, and a two-token diagnostic remain active. No card was accessed. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Isolated layers 4 and 5 passed (2026-11-26):** With independent reference inputs and cleared position-zero recurrent state, layer 4 matched all 2,560 values with maximum absolute error `4.76837158e-07`, and layer 5 with `7.15255737e-07`, on 120 simulated workers. The sequential six-layer prefix remains active; these isolated tests do not prove it passes. Four- and eight-layer capture runs are active and provisional. No card was accessed. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **First provisional boundary capture (2026-11-26):** The revised four-layer simulator control captured layer 0 at a checked root progress window; its maximum absolute difference from reference is `8.94069672e-08`. The run is still active, so the capture is provisional. A parallel eight-layer instrumented prefix started in session `50479`; compare it only after the worker terminal audit and control finish. No card was accessed. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Layer-4 replay started (2026-11-26):** An isolated position-zero layer-4 simulator run is active in session `80579`, using independent layer-3 input and cleared recurrent state after the 120-worker record/range audit. Layer 5 passed the analogous test. The six-layer sequential run and revised four-layer boundary-capture control remain active; neither has a result yet. No card was accessed. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Snapshot control timing fix (2026-11-26):** The first four-layer simulator capture missed its layer-0 safe window and correctly failed without accepting a snapshot. The runner now uses shorter simulator clock chunks near each boundary; its synthetic timing and rejection checks pass, and a fresh four-layer control is active in session `96447`. Captured intermediate values are not yet validated. The separate six-layer and full-model simulations remain active; no card was accessed. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Layer-5 isolation passed (2026-11-26):** With independent layer-4 input and cleared position-zero state, layer 5 matched all 2,560 reference values with maximum absolute error `7.15255737e-07` on 120 simulated workers. The six-layer sequential prefix remains active. A new simulator-only intermediate-boundary capture checks all 120 recorded save/add boundaries and fails closed on a missed timing window; its four-layer control run is still active, so its captured outputs are not yet qualified. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. No card was accessed. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Eight-layer boundary failed (2026-11-26):** The baseline 120-worker simulator completed 131 records, but 2,455 of 2,560 values exceeded tolerance at layer 7; maximum absolute error was `0.00240516663`. The four-layer boundary had passed. An offline CPU injection of the retained eight-layer output amplifies the difference later but does not reproduce the full simulator row or prove its cause. A six-layer prefix (session `80390`) and independently initialized layer-5 replay (session `47385`) are running; the latter passed the 120-worker record and protected-range audit. No card was accessed. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Q8_K sensitivity localized (2026-11-26):** In the offline layer-25 comparison, one changed Q8_K activation value and its block sum account for almost all of the projection jump; retaining original quantized values while changing only scales reduced the maximum projection differences below `2e-06`. The traced complete outputs match the untraced runs byte-for-byte. This is a single CPU diagnostic, not proof of the separate full-simulator failure or a reason to relax correctness checks. No card was accessed. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only rewrite and recovery before benchmarking and Assistant integration.

> **Offline sensitivity diagnosis (2026-11-26):** Injecting the isolated simulated layer-15 output into the authenticated standalone CPU oracle changed its input by at most `2.68220901e-07`; the first large divergence appeared in the oracle's layer-25 recurrent attention and grew to maximum absolute `0.198349595` by layer 31. The original and injected runs both selected token `261`. A same-input control and traced/untraced comparisons were byte-identical, and the replacement was read back after insertion. This demonstrates sensitivity for this particular input, not the cause of the failed full simulation or a license to relax correctness checks. No card was accessed. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`; continue only rewrite and recovery before benchmarking and Assistant integration.

> **Isolated recurrent layers passed (2026-11-26):** With independent inputs and explicitly zeroed position-zero state, baseline layer 14 matched all 2,560 reference values with maximum absolute error `4.76837158e-07`, and layer 30 with `3.81469727e-06`. Both used 120 simulated workers and then deliberately faulted at record 17. Together with the isolated layer-15 and layer-31 passes, this narrows but does not explain the failed full decode; preceding layers, accumulated error and runtime writes remain possible. The 8-/16-layer prefixes and hybrid full simulations remain active. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. No card was accessed; continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Isolated dense layers passed; recurrent slices running (2026-11-26):** Using independent position-zero inputs, baseline layer 15 matched all 2,560 reference values with maximum absolute error `2.68220901e-07`, and layer 31 with `1.04904175e-05`; both completed 17 simulated records followed by the deliberate fault. These single-layer passes do not explain the failed full decode or prove its correctness. The adjacent recurrent layers 14 and 30 are now running with explicitly zeroed initial history and state, after 120-worker record and protected-range audits. The 8-/16-layer prefixes and both hybrid full runs remain active. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. No card was accessed; continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Isolated-layer mismatch diagnosis (2026-11-26):** The 120 recorded final residual, final-normalization and vocabulary-output ranges are disjoint in the baseline, hybrid and paired full graphs; this metadata audit does not rule out runtime corruption. Simulator-only fixtures now replay individual layers from independent reference inputs. Their relocated records, input/output ranges and separation from weights and streams were independently checked for all 120 workers. Baseline layer-15 and layer-31 replays, 8-/16-layer prefixes, and both hybrid full runs are active; no result from those runs is available yet. The first replay attempt stopped before execution because the new input-layout rows were missing from the runner count; that validation bug was fixed before restarting it. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. No card was accessed; continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Full-model numerical mismatch under investigation (2026-11-26):** The earlier non-hybrid 524-step exploratory simulator run completed and selected the reference token `261`, but failed the hidden-state check: row 0 was `-2.2534914017` versus `-2.3027868271`, far outside tolerance. This is not a valid full-model pass. The standalone offline llama.cpp oracle now exports all 32 layer outputs; layers 0, 3 and 31 and the token matched prior reference files byte-for-byte. A 16-layer simulator prefix is running against its layer-15 reference to narrow the divergence; the two hybrid full runs remain active. The runner can now retain one simulated output and report aggregate mismatch statistics. No new card access or hardware rate was established. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Paired four-layer simulator pass; retained route ledger (2026-11-26):** The compiled paired-FFN image ran the authenticated first four layers on all 120 simulated workers: all 2,560 final values matched the independent reference, maximum absolute difference `5.00679016e-06`, followed by the intentional record-64 fault. The full paired two-decode simulation has started but has no result yet. The guarded role/flash route now retains uncertain writes in a separate ledger that survives temporary adapter recreation, binds to the same retained view and guard objects, and requires independent drainage; the physical lifetime and guard proofs are still absent. Fake-MMIO and Haiku/RV64 checks passed. No card was accessed and no hardware rate is established. See `benchmarks/qwen35-ffn-pair-20261126/EVIDENCE.md` and `benchmarks/qwen35-flash-role-composition-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Shared role/flash route and uncertain-write retention (2026-11-26):** The guarded PCI composition now requires the role and flash adapters to prove the same selected worker. If that proof is lost after a flash write, it retains uncertainty, blocks further role/flash access and restoration, and requires an independent cross-adapter drain proof after any view-level drain. Fake-MMIO tests exercised route drift and both drain layers, and the complete held-fleet simulated transaction passed with a shared mock selector. ASan/UBSan tests and Haiku/RV64 compile checks passed. These proofs remain unimplemented for real hardware; no card was accessed and recovery or throughput is not established. See `benchmarks/qwen35-flash-role-composition-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Paired full-decode fixture and second-token audit (2026-11-26):** The authenticated 4B paired-FFN 32-layer decode fixture now has 500 records per worker. Its 2,740,473,856 staged weight bytes are byte-identical to the prior authenticated full fixture. An ASan/UBSan verifier checked the real command expansion and dynamic patch of all 60,000 records for the next token, including 120 embedding, 2,880 convolution, 5,760 recurrent, 1,920 dense-pack and 1,920 hybrid-attention records. Baseline and unpaired hybrid verifier regressions also passed. The paired four-layer numerical simulation remains active; no full-model output, hardware run or throughput is established. See `benchmarks/qwen35-ffn-pair-20261126/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Paired FFN simulator image and authenticated fixture (2026-11-26):** The non-loadable paired-FFN experiment now builds a marked RV32 resident image and a matching authenticated four-layer 4B fixture (63 executed records, then deliberate fault). The simulator run is active; numerical results are not yet available. Builders and runner reject incompatible image/fixture markers, and both driver-header builders reject the paired marker. The ordinary hybrid resident image rebuilt byte-for-byte unchanged. The sanitizer suite, header guards, handoff test, RV32 builds and mismatch tests passed. No physical card access or speed result was established. See `benchmarks/qwen35-ffn-pair-20261126/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Paired FFN graph experiment and model hashes (2026-11-26):** An isolated, non-loadable hybrid graph experiment assigns 60 workers to gate and 60 to up in the same step, reducing the recorded prompt/decode graphs from 529/532 to 497/500 steps. ASan/UBSan recorded both complete graphs, verified all 32 pairs and all 120 assignments, patched records for the next position, and tested build/run failure paths. A Haiku/RV64 sequence compile and the original unpaired regression passed. The experiment has not run numerical model inference or on hardware and has no measured speed result. Both saved 4B and 27B model SHA-256 hashes now match. See `benchmarks/qwen35-ffn-pair-20261126/EVIDENCE.md` and `benchmarks/qwen35-haiku-idle-20261126/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Held fleet through actual PCI adapters and Haiku idle check (2026-11-26):** Using simulated per-core MMIO and simulated authority, the actual role PCI adapter, flash view and recovery owner completed capture, image staging and restoration for all 120 held workers; both fake memory regions matched their originals and processor release was refused. The sanitizer suite and Haiku/RV64 compile passed. Separately, pinned SSH found Haiku online, the earlier diagnostic absent, stable55 generation2 idle, expected stable/guard hashes and no exclusive lock. The 4B hash matches; the 27B full hash is still running. No physical card access, recovery or throughput was established. See `benchmarks/qwen35-flash-role-composition-20261125/EVIDENCE.md` and `benchmarks/qwen35-haiku-idle-20261126/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Actual role PCI adapter composition, offline (2026-11-26):** The flash scope and held recovery owner now type-check with the actual Haiku role PCI adapter. A conflicting legacy compile witness is excluded only when the flash-owner witness is enabled. ASan/UBSan fake-MMIO tests checked routing through both real adapters and rejected an out-of-range flash access; the ordinary role-adapter regression passed, and the combined test cross-compiled for Haiku/RV64. No physical guard, processor release, hardware run or new throughput is established. See `benchmarks/qwen35-flash-role-composition-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Flash BAR and role recovery adapter, offline (2026-11-25):** A guarded adapter now routes the additional fixed code window through the actual flash PCI view while retaining the role IO interface for existing images. A combined fake-platform test exercises the actual held-only recovery owner, PCI view and adapter, including a partial write, sticky uncertainty and independently authorized drain before rollback. The Haiku/RV64 compile probe leaves physical guards and IO unresolved. No processor release, hardware recovery, model output or new throughput is proven. See `benchmarks/qwen35-flash-role-composition-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Held-only flash code and role recovery composition, offline (2026-11-25):** The guarded extra code-window owner is now composed with the existing role-image and recovery owners for a held fleet. Fake-platform tests cover disjoint snapshots, cross-region misroutes, partial writes and guarded rollback; the Haiku/RV64 compile probe still leaves the physical guard and IO methods unresolved. Processor release and general recovery remain disabled in this path. No card was touched, no full-model result or decode rate was established, and the two full-model simulations remain running. See `benchmarks/qwen35-flash-role-composition-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Guarded failed-unmap reconciliation, offline (2026-11-25):** The flash code PCI-view witness now retains an uncertain failed close and allows progress only if an independent guard proves the original mapping is absent or exactly the same retained mapping. A proved match permits a guarded close retry; an unproved or reused area does not. Fake-platform tests covered both outcomes and denial without proof, and the Haiku/RV64 wrapper compiled with the guard methods unresolved. No real area-lifetime proof or driver recovery path exists, and no card was touched. See `benchmarks/qwen35-flash-code-owner-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Real four-layer hybrid simulator pass and code-window ownership witness (2026-11-25):** All 120 simulated workers executed the authenticated model's first four layers, including hybrid dense attention; all 2,560 final values matched the independent reference (maximum absolute error `5.00679016e-06`). Two consecutive complete hybrid decodes are now running in the exploratory simulator; neither result is available yet. A separate non-loadable fleet code-window owner and guarded PCI-view composition passed fake-platform capture, stage, restore, misroute and uncertain-write/drain tests, and cross-compiled with all physical guard methods unresolved. Actual driver integration, ownership, retry and failed-unmap recovery remain unproved. See `benchmarks/qwen35-flash-resident-sim-20261125/EVIDENCE.md` and `benchmarks/qwen35-flash-code-owner-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Hybrid dense attention integrated in simulator (2026-11-25):** The guarded 529-step prompt / 532-step decode recorder now emits adjacent producer and reducer records around graph barriers. The compiled simulator-only image completed synthetic positions 2/4 and 33/64 with all 120 producer workers; all KV bytes and 9,216 output values matched the reference (maximum absolute error `1.86264515e-09`). Key/value packing still uses four workers each. The real-model four-layer hybrid run is active, and the authenticated 532-record full-model fixture is prepared but unexecuted. Its extra code region overlaps the old ROOT scratch and is strictly non-packageable; real hardware ownership, save/restore, recovery, clean unload and speed remain unproved. See `benchmarks/qwen35-flash-resident-sim-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Hybrid partial transport, guarded witness (2026-11-25):** Fixed per-worker L1 packets now carry producer-step, epoch, layer, position, source and lane identity with committed headers and a non-cryptographic payload checksum. A restricted NoC1 adapter permits only the reducer's exact peer and fixed read ranges; the active graph context remains an unresolved external authority. Sanitizer tests covered 2,552 allowed peer routes, malformed/torn data and failures, and composed the actual producer, packet protocol and reducer sequentially on simulated L1/NoC at two positions. The normal profiled resident image rebuilt byte-for-byte unchanged; the candidate cross-compiled but is not linked or connected to a real barrier or driver. Source-packet lifetime, activation-cache exclusion, physical visibility and recovery still need proof. No card access, full-model output or speed result was established. See `benchmarks/qwen35-flash-partial-transport-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Hybrid dense producer and reducer, simulated IO (2026-11-25):** Guarded worker functions now normalize/rotate assigned queries, reuse each K/V tile over the assigned query-head slices, publish partials, and reduce each output slice after a caller-provided visibility barrier. ASan/UBSan tests ran all 120 workers sequentially with in-memory transport at positions 0, 1, 2, 4, 7, 14, 29, 33, 63 and 127; every output lane matched the existing sequential worker, with maximum absolute error `6.70552254e-08`. Read, publication, malformed partial and uncertain partial-write failures were rejected. RV32IMF producer/reducer wrappers cross-compiled (individual frames 224/144 bytes); the 27,904-byte scratch fits the 36,864-byte cache on paper. No real partial transport, visibility proof, graph integration, physical execution or performance result exists. See `benchmarks/qwen35-flash-hybrid-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Hybrid all-worker dense schedule, offline (2026-11-25):** A guarded hybrid assignment partitions each KV head across both positions and aligned output lanes, giving all 120 workers nonempty assignments even at position zero. At 30 or more positions, each KV-history partition can be reused for four query heads. Sanitizer tests checked coverage at partition transitions and maximum context; synthetic partial attention through position 127 matched the sequential result within `2.38418579e-7`. RV32IMF assignment/range wrappers cross-compiled. This is scheduling and numerical evidence only: no connected device worker, partial transport, hardware execution or speedup has been established. See `benchmarks/qwen35-flash-hybrid-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Full recorded second-token patch audit, offline (2026-11-25):** The sanitizer-built verifier applied the actual dynamic patcher to all 62,880 records in the authenticated full decode fixture for the next token. It checked the tied-embedding address, 120 embedding records, 2,880 convolution history swaps, 5,760 sharded recurrent-state swaps and 2,880 dense-attention position changes; all remaining records were byte-identical. The new ticket was accepted for all 120 recorded descriptors, while a corrupted ticket was refused. This verifies record transformation only; the two-token full-model execution has not yet run and no physical inference, recovery, unload or speed was established. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Second decode handoff prepared, offline (2026-11-25):** The recorded simulator runner can acknowledge a verified first decode and submit a fresh second ticket using its actual selected token while retaining the loaded model, fleet and state. A sanitizer-built verifier checked the generated ticket against the actual resident command reader and all 120 authenticated recorder descriptors, including stale sequence/epoch rejection; the Python framing tests also reject corrupt, exhausted and out-of-range tickets. The full two-token run has not yet been executed; the first full recorded decode remains in progress. This is simulator-only preparation, not physical inference, warm-output proof, recovery or speed evidence. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Four real mixed layers on 120 simulated workers (2026-11-25):** The production recorder executed three recurrent layers and the first dense layer from the authenticated 4B model across seven simulated banks. All 2,560 final values matched an independent offline llama.cpp reference; maximum absolute error was `5.00679016e-06`. The full 524-step decode simulation is running but has not yet produced a verified result. A simulator-only, explicitly non-packageable image disables cycle profiling because the exploratory simulator lacks the `cycleh` CSR; the ordinary profiled image is unchanged. No Work-mode CPU fallback, card inference, recovery, clean unload or decode rate is demonstrated. See `benchmarks/qwen35-mixed-full-sim-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Actual recorded model layer on seven simulated banks (2026-11-25):** The pinned 4B GGUF was SHA-256 authenticated and used to build the production packed plan, full prompt recorder and resident descriptors. The fixture stages token 42's embedding and every layer-0 weight into their actual proposed seven-bank locations, executes the first 17 real graph steps, and deliberately faults on the next record. All 120 simulated workers reached the expected fault after 17 barriers; all 2,560 final layer values exactly matched a separately simulated first-layer fixture whose intermediates and output were checked against host references. The optimized and ASan/UBSan fixture generators produced identical files, and a separate simulator test confirmed seven distinct bank routes across a TLB boundary. The recorder produced all 521 prompt steps but only the first layer ran; it is not full-model output, a warm model run, physical card evidence, clean unload, no-reboot recovery or throughput. The matrix simulator has exploratory patches. See `benchmarks/qwen35-recorded-first-layer-sim-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **FlashDecode-style partial reduction, offline (2026-11-25):** A guarded, unconnected temporal partition assigns 30 candidate workers to each of four KV heads and groups the four corresponding query heads per KV history. An online-softmax merge combines disjoint partial sums using their maxima and denominators. ASan/UBSan tested partitions through the maximum position, forward/reverse reduction, empty shards, invalid data and synthetic attention across positions 0–127 against the existing sequential calculation (maximum absolute difference `2.683e-7`) and double-precision reference at positions 0, 33 and 127 (`4.439e-7`). The math and assignment cross-compiled to RV32; no inter-core transfer, visibility proof, resident device kernel or matrix attention has been implemented. Short contexts leave some history shards empty. This follows the partition-and-reduction direction of [Tenstorrent's FlashDecode report](https://github.com/tenstorrent/tt-metal/blob/main/tech_reports/FlashAttention/FlashDecode.md), not a tested port, and gives no hardware performance evidence. See `benchmarks/qwen35-flash-decode-partials-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **120-worker dense attention output shards, non-loadable (2026-11-25):** The experimental stream v4 splits the 16 query heads into 120 nonoverlapping 16-lane-aligned output slices (eight workers per head for eight heads, seven for the others). Each shard repeats the full query/key score and online softmax for its head, accumulates its slice and writes only that slice. The actual full-graph recorder emits the new invocation for all eight dense attention layers; key/value packing stays at four workers each. ASan/UBSan covered 0, 2, 33 and 63 positions, exact per-lane ownership, failure and dynamic patching of all 120 records. The RV32 resident image and simulator passed synthetic positions 2/4 and 33/64 against a separate host operator reference, with maximum output error `1.863e-9`; output and KV checks, four barriers and an intentional terminal fault were observed. Its text/dispatch have only 296/304 bytes spare; the generic stack envelope is `7968/8192` and a dense-specific estimate is `5056/8192`, neither a complete stack proof. The sharded attention issues 7.5 times as many logical KV reads as the 16-worker path; performance is unknown and this is not yet evidence of a speedup. The image is explicitly non-loadable, header packaging rejects it, and simulator image/fixture mismatch is rejected. No full model, physical inference, no-reboot recovery or throughput was verified. See `benchmarks/qwen35-dense-attention-shards-sim-20261125/EVIDENCE.md`. Continue the rewrite and recovery, then benchmark and Assistant integration.

> **Dense attention resident simulation (2026-11-25):** Synthetic commands executed key packing, a residual-copy workspace replacement with distinct value data, value packing and attention on the compiled 120-worker service. Positions 2/4 and 33/64 matched a separate host operator reference for the complete KV buffer and all output storage (maximum absolute output error `1.863e-9`); the latter crosses the 32-position KV read-tile boundary. All workers passed four barriers before an intentional fifth-record fault. The current schedule performs useful key/value packing on only 4 workers and attention on only 16; the other workers participate in barriers. This is a real outstanding utilization problem for the all-core goal. Generator ASan/UBSan and prior delta-shard simulator regression passed. Inputs are synthetic, host and device math share approximation primitives, and no dense projection or full layer was executed. No hardware access, model output, throughput or no-reboot recovery was demonstrated. See `benchmarks/qwen35-dense-attention-resident-sim-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Retained pins and controller lease, isolated integration witness (2026-11-25):** A non-loadable scope nests the actual retained card and root driver-pin callbacks around the actual SG2042 retained lease. A simulated pending operation parks the lease before both pin postchecks, wakes a competing config caller with `B_DEV_NOT_READY`, and resumes under the same ticket on a different simulated thread. Tests also reject a reused pin object, retain on a stale generation or root removal, and reject further steps after completion or failure. The scope never releases its pins or lease; test cleanup uses fake nodes only. It is not connected to any driver or recovery gateway, and the caller must prove device/controller identity, owner and thread lifetime, physical removal safety, all external-writer exclusion, retry semantics and safe release. No hardware access, no-reboot recovery, full-model output or throughput was established. See `benchmarks/qwen35-retained-pins-lease-integration-20261125/EVIDENCE.md`. Continue only rewrite and recovery, then benchmark and Assistant integration.

> **Retained device-manager pin, unexported witness (2026-11-25):** A compile-only pin now retains the actual initialized device node and its ancestors across calls, binds it to an owner/session and monotonic generation, refuses release during a callback, and permanently invalidates its use if node removal is observed. ASan/UBSan tests covered real device-manager lifetime methods with simulated nodes, removal, reentry, stale identity and generation exhaustion. The real Haiku/RISC-V source compiled with warnings-as-errors; a temporary emitted-method wrapper required downgrading its include-specific `subobject-linkage` warning. The existing pin-kernel builder reproduced its control kernels, while its new ordinary pin candidate has a different hash and was not booted. No module exports the retained pin and no recovery path uses it. Removal can still race callbacks; pin/owner lifetime, thread exit, controller lease coupling and actual release proof remain unresolved. No hardware recovery, model output or throughput was established. See `benchmarks/qwen35-retained-device-pin-witness-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Retained controller lease, non-loadable witness (2026-11-25):** The isolated ECAM witness can now park a pending recovery lease, wake blocked config callers with `B_DEV_NOT_READY`, and resume under the same kernel-owned identity, session and ticket without opening a config-access gap. Its generic lease end cannot release a retained lease; an explicit caller authorization is required. ASan/UBSan tests exercised actual extracted controller/config methods with fake MMIO, including blocked readers, parked read/write refusal, stale identities/tickets, wrong root, resume and release. The Haiku/RISC-V controller object compiled and its init refuses loading. The pinned fixed-probe builder reproduced its previous qualification binary byte for byte. The release flag is not proof: owner lifetime and identity uniqueness, thread exit/ID reuse, device removal, pre-lease profiling, firmware, MMIO, DMA and lock ordering remain unresolved. No module exports this API and no recovery gateway uses it; do not load it or infer no-reboot recovery, model output or throughput. See `benchmarks/qwen35-retained-ecam-witness-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Two consecutive prompt commands on one simulated fleet (2026-11-25):** One exploratory ttsim process kept all 120 compiled resident workers running across two full-count 521-step prompt tickets, acknowledging the first candidate before submitting a new epoch and non-overlapping sequence range. Each ticket executed the real first-layer fixture plus 500 synthetic residual-copy steps. Both candidates passed simulated worker-mailbox and sender-receipt checks; the second state matched independent references across all 524,288 values (maximum absolute error `3.302e-7`) and all 2,560 final layer outputs (maximum normalized error `9.500e-8`). The checks are not a full physical fleet audit; the simulator was ended without explicitly testing fleet shutdown. This is not full-model output, hardware execution, no-reboot recovery, a clean physical unload or throughput. See `benchmarks/qwen35-two-resident-prompts-sim-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Controller lease continuity gap (2026-11-25):** The non-loadable root-gateway witness acquires the SG2042 lease for one synchronous recovery callback and releases it when that callback returns. A reset timeout may preserve the recovery ticket and return `B_DEV_NOT_READY` for a later ioctl; the lease is therefore absent between retries, and the driver-local lock does not exclude other PCI clients. The profile also runs before acquiring the lease. The existing live contention test proves exclusion only while its fixed lease is held; it does not close either gap or exclude firmware/MMIO/DMA. Do not enable this gateway for hardware recovery until a retained, fail-closed controller authority, lifetime and lock-order design covers the complete reset including retries and teardown. An ASan/UBSan negative control exercised the actual controller methods: after a pending callback, the lease was inactive and a different simulated thread could read config. This is not proof of the observed error cause. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Two-position first-layer state handoff in simulation (2026-11-25):** Two separate simulated 120-worker runs now carry the actual layer-0 convolution history and recurrent state from position 0 into position 1 while reusing the same position-zero graph templates and stream records. The second command changes only position and checksum; dynamic patching swaps state buffers. Independent references checked all 524,288 recurrent-state values (maximum absolute error `3.302e-7`) and all 2,560 final layer outputs (maximum normalized error `9.500e-8`); both runs completed 21 barriers and deliberately faulted at record 22. Snapshot corruption and invalid commands were rejected by the helper test. The processes restarted the simulator, so this is not persistent-service warm execution, whole-model output, hardware evidence or throughput. See `benchmarks/qwen35-state-handoff-sim-20261125/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Retained reset-trace continuity (2026-11-25):** The timer-reset trace now retains its first-trigger, first-delay and first endpoint-read state in the recovery context across resumed ioctls, instead of discarding it with each temporary adapter. Evidence version 2 adds an attempted-sample bitmap, distinguishing an unattempted sample from an attempted but unavailable one; the client falls back to version 1 for older drivers. The real captured sample was clean immediately after the trigger and dirty before the first endpoint poll, so that first poll did not initiate the observed error, but another actor or the reset itself remains possible. An ASan/UBSan replay using both actual reset and root-readiness code confirmed that a simulated persistent root error suppresses endpoint polling and preserves the one-trigger rule even if a hypothetical endpoint marker clears; the hardware marker was not observed. A focused retained-context/evidence test and a version-1 fallback client test passed; the restricted Haiku cross-build passed (driver SHA-256 `e4dead8b50e3a9c8f602b34b5d1f21dc0433553ae82b391584093ec4a82e1f40`). Its tag was already consumed and the binary must not be installed or run. These changes do not establish the error cause, controller-wide exclusion, no-reboot recovery, model output or throughput. See `benchmarks/qwen35-asic-root-qualify-20261125-a/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **ASIC timer-reset qualification failed (2026-11-25):** After the 27B/idle preflight, the unique restricted empty-session candidate loaded, but its timer reset timed out; root trace captured device status `0x0006` and uncorrectable status `0x00000001`. The original reset was followed by bounded resume polling, not a second trigger. Both project locks and the stable backup were retained; the host remained responsive. After an authorized power cycle, the verified 64-CPU Haiku boot restored stable55 generation 2; an independent postflight found it idle with both locks absent and both model files at their recorded sizes (not freshly hashed). The root-first sample did not establish continuous link health or controller-wide exclusion. Do not repeat the reset until the failure and exclusion are understood. No no-reboot recovery, model output or throughput is established. See `benchmarks/qwen35-asic-root-qualify-20261125-a/EVIDENCE.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **ASIC reset root-first polling (2026-11-25):** The actual timer-reset path now checks root identity, bus-master state, PCIe link and root error status before endpoint config reads and around reset writes; it rechecks the root between vendor and marker reads and before accepting completion. ASan/UBSan simulated root-down, loss at read/write boundaries, bounded timeout and polling without a second trigger. The qualification driver and fused/tree/sharded/link-reset non-loadable witness cross-built. A guarded live root-only probe returned `ready=1 endpoint_reads=0`, removed its image/registration/lock and left stable55 generation1 idle; model files retained their sizes, not fresh hashes. The broader simulated recovery regression passed but started before later probe/wrapper edits, which were checked separately. A root-ready sample cannot guarantee link continuity; no reset, DMA exclusion, no-reboot recovery, valid model output or throughput is proven. See `benchmarks/qwen35-asic-root-ready-20261125/EVIDENCE.md`. Continue only the rewrite and recovery; repeat 27B/idle preflight before card access.

> **Complete first recurrent layer in simulation (2026-11-25):** The authenticated 4B fixture now continues through the attention residual, post-attention RMS, Q4_K FFN gate/up, gated SiLU, Q6_K down projection and final residual. For position 0 and position 1 with synthetic nonzero prior state, all 120 simulated workers completed 17 model operations and four diagnostic copies, then faulted on the intentional invalid 22nd record without publishing a token candidate. Independent references checked 9,216 up and gated activation values and all 2,560 final outputs; maximum normalized final-output errors were `1.045e-7` and `1.338e-7`. The three FFN tensors matched independent raw-GGUF transposes, and the norm matched the raw tensor. Position-one fixture generation passed ASan/UBSan and matched optimized bytes; corrupted FFN weights were rejected and the non-sharded fixture was byte-identical. These separate runs use the unqualified exploratory simulator and synthetic state; they are not sequential warm model runs, the full 32-layer recorder, physical recovery, complete model output or throughput. See `QWEN35_TTSIM.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Recurrent output projection in resident simulation (2026-11-25):** The authenticated 4B first-layer fixture now runs the Q5_K `ssm_out.weight` projection after the sharded recurrent update, writing into the reused normalized activation buffer. A diagnostic RMS copy is inserted before reuse. For both fresh and synthetic nonzero state, all 120 simulated workers reached ten barriers (nine model operations plus the copy), then faulted on an intentionally invalid eleventh record without a token candidate. All 2,560 projected values matched independent Q5_K references with maximum normalized errors `5.035e-8` and `8.177e-8`; the full tiled weight matched an independent raw-GGUF transpose. The position-one fixture passed ASan/UBSan and reproduced optimized bytes, a corrupted output tensor was rejected, and the non-sharded fixture remained byte-identical. These runs use the unqualified exploratory simulator and synthetic state, not sequential warm model runs, the full graph recorder, physical recovery, full-model output or throughput. See `QWEN35_TTSIM.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Model-weight recurrent update in resident simulation (2026-11-25):** Extended the authenticated 4B synthetic first-layer sequence through sharded recurrent update and normalization. All 120 simulated workers completed eight barriers before the intentionally invalid ninth record without a token candidate. Using actual layer-0 recurrent parameters and synthetic state, independent double-precision references checked all 524,288 state values and 4,096 outputs: maximum absolute state/output errors were `1.260e-7`/`3.536e-7` at position 0 and `2.005e-7`/`1.075e-6` at position 1. The position-one generator passed ASan/UBSan and matched optimized bytes; changed parameters and a mismatched image were rejected. This uses an explicitly unqualified exploratory simulator, not sequential warm model runs, the full graph recorder, physical recovery, complete model output or throughput. See `QWEN35_TTSIM.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Recurrent convolution in resident simulation (2026-11-25):** Extended the authenticated 4B synthetic graph through layer 0’s F32 convolution, after the fused and gate projections. All 120 simulated workers completed six barriers before the intentional seventh-record fault, without publishing a token candidate. Independent references checked all 8,192 outputs and 24,576 history entries for position 0 (nonzero prior history ignored; maximum absolute error `1.806e-7`) and position 1 (synthetic nonzero history shifted; maximum absolute error `1.494e-7`). The position-one fixture passed ASan/UBSan and matched optimized bytes; corrupt history was rejected, and the actual convolution tensor matched an independent raw-GGUF read. These separate runs use the unqualified exploratory simulator, not sequential warm model runs, the full graph recorder, physical recovery, full-model output or throughput. See `QWEN35_TTSIM.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Five dependent resident steps in simulation (2026-11-25):** Extended the authenticated 4B synthetic sequence through layer 0’s Q4_K recurrent gate projection, following the fused QKV/Alpha/Beta step. All 120 simulated workers completed five barriers and faulted on the intentionally invalid sixth record without publishing a token candidate. The 4,096 gate values matched an independent quantized reference with maximum normalized error `9.035e-8`; the gate tensor’s tiled hash also matched an independent raw-GGUF transpose. Two compatible role-image simulator runs passed, and the fixture generator passed ASan/UBSan and reproduced identical files. The run uses the explicitly unqualified exploratory simulator patches; it is not the full graph recorder, full-model output, physical-card evidence, recovery or throughput. See `QWEN35_TTSIM.md`. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Live ECAM contention passed (2026-11-25):** The isolated, hash-verified candidate booted and its 75 exported symbol tuples match the candidate, not a full running-image hash. After stable driver55 generation1 idle and no diagnostic/lock preflight, the guarded read-only test observed the specific competing reader wait under the fixed lease and complete after release (`observed=1 holder_ok=1 reader_ok=1 state_idle=1 clean=1`). The probe, registration, lock and verified staged files were removed, stable55 remained idle, and both model files retained their recorded sizes (not fresh hashes). The final-tree reload regression passed with simulated hardware. No PCI write or accelerator execution occurred. Device removal, firmware/MMIO/DMA exclusion, reset, no-reboot recovery, valid output and throughput remain unverified. See `benchmarks/qwen35-ecam-contention-20261125/EVIDENCE.md`. Continue only the rewrite and recovery; repeat 27B/idle preflight before card access.

> **Bounded ECAM contention candidate (2026-11-25):** A separate qualification-only module adds a two-second timeout hold and metadata identifying the specific waiting thread; the general recovery callback still refuses. The probe validates same-team semaphore ownership, and the wrapper retains its lock and temporary driver on an uncertain contention failure. ASan/UBSan simulations covered actual controller wait/wake and timeout, semaphore checks, driver binding, client success/no-block rejection, and wrapper cleanup/retention. Two Jam builds reproduced the old controller and matched candidate `190980822c2587dc013326e1ae144851f26a2ecc70b303c4eb392ebd15c6f3a2`; the private BFS `fdc7539b245e64ce12b5db8f28abc037210ecb2b4f7c539b0f1c8e02fc019dba` and separate helper `d6e533802cb1f94ea08e331648c45360e09fc5193313cc2f0ec295ff22cdc7b7` are prepared but not uploaded or booted. On the current fixed-probe controller, a guarded metadata-only negative control confirmed the new module is absent, cleaned up and left stable55 idle. See `benchmarks/qwen35-ecam-contention-20261125/EVIDENCE.md`. Physical contention, PCI reset, firmware/DMA exclusion, no-reboot recovery, model output and throughput remain unverified. Continue only rewrite and recovery; repeat 27B/idle preflight before card access.

> **ECAM qualification regression complete (2026-11-25):** The final idle-path recovery regression completed with exit 0 (`/private/tmp/q35-ecam-early-final-reload-20261125.log`); its hardware operations are simulated. The live fixed no-op lease result remains narrower: it did not test a competing PCI configuration access, reset, DMA or firmware exclusion. Continue only the resident rewrite and recovery; repeat 27B/idle preflight before card access.

> **ECAM fixed lease passed on Pioneer (2026-11-25):** The separate helper verified its inputs and booted the idle-path candidate BFS `c4f7223d...`; Haiku reported 64 host CPUs and stable driver55 generation1 idle. The loaded ECAM's 68 exported symbol tuples match candidate `138f9738...` and not the recorded control; a symbol match is not a full running-image hash. After 27B/process and stable-idle preflight, the guarded read-only profile found one card and reached stage 6. The fixed lease ran its no-op callback once and the general recovery entry returned `B_NOT_ALLOWED` without invoking its callback. The probe, registration, lock and temporary files were removed; stable55 stayed idle and the two model files retained their recorded sizes. Recent serial segments show approximately 37–41 `P340` pre-VM store-fault traces per boot, including earlier boots; source routes them to the VM handler and no fatal marker appeared in those segments, but this does not individually prove resolution of each fault. No reset, concurrency-under-lease test, physical firmware/DMA exclusion, no-reboot recovery, model output or throughput was established. See `benchmarks/qwen35-ecam-qualification-20261125/EVIDENCE.md`; repeat 27B/idle preflight before card access. Continue only the rewrite and recovery.

> **ECAM idle-path refinement (2026-11-25):** While the controller lock is held, an inactive recovery lease now returns immediately before looking up the current thread. This preserves the normal PCI configuration path during startup and avoids per-access lookup when no lease exists. The final code passed the focused actual-controller ASan/UBSan test, including an invalid thread ID while idle, and the witness build plus incompatible-flag refusal checks. Two Jam-action builds reproduced the recorded control and produced candidate `138f97383da9db05288ab451621442c58d7733d6fd8f389c9156eccc658a8757`. Its rebuilt BFS is `c4f7223d4f7542068b7c58ecaf4aca9f9a1321ae92ed042898af0d47e96d47f3` and separate helper is `03a95c8d60741677c738c371ff4b37aa6f9064d4e4671ec3d2ab068c2ddabe34`; these supersede `bdaafd15...`, `ed37c2b1...` and `39e08ba8...`. Nothing from this candidate was uploaded or booted. The broader suite started before this refinement, so only the focused tests and new builds cover it. Continue the resident rewrite and recovery; repeat 27B/idle preflight before card access.

> **Fixed ECAM lease qualification prepared (2026-11-25):** The recorded controller `23e65e2a...` reproduced byte for byte from its saved Jam action; three builds of the pinned qualification variant matched `bdaafd15529776acb04dd9f0b3acda39138a1faf093dd64c34f1c1cc92c6b5ab`. This variant may initialize and exposes only a fixed no-op lease probe; the general recovery callback remains disabled. Focused simulated controller and callback tests and Haiku cross-builds passed. On the currently booted pin kernel with original ECAM, a guarded read-only PCI/FDT probe found one card, reached profile stage 6, and confirmed the new service is absent; the driver, lock and staged files were removed and stable55 remained idle. A private candidate BFS `ed37c2b13f940dad5561553b88c5acdaf3bdda60cb83c87d7e5557fb042cf79f` and separate helper `39e08ba817707a74d30d26f6c34a9ad8f0095489745734962fafac80e5647539` passed local packaging and profile checks; they have not been uploaded or booted. Full reload regression is running (`/private/tmp/q35-ecam-qualifier-final-reload-20261125.log`). See `benchmarks/qwen35-ecam-qualification-20261125/EVIDENCE.md`. The test does not prove PCI reset, firmware/DMA exclusion, no-reboot recovery, inference or speed. Continue only the rewrite and recovery, and repeat the 27B/idle preflight before card access.

> **Live card/root-port software pin check (2026-11-25):** The actual recovery profile and an isolated metadata probe now share `PioneerWithPinnedPciNodes`, which finds the P100A node, holds its driver reference, then pins its root-port sibling for a nested callback. The probe checks the two already-initialized driver module names and cookies only; it calls no PCI driver method and performs no configuration, MMIO, DMA or firmware operation. With the experimental kernel booted, a guarded trial verified stable driver55 generation1 `cold0 active_owner0` and no diagnostic process before and after, and reported `manager=0 pin=0 card=0 port=0 callbacks=1 drivers=1`; the temporary driver, device, lock and files were removed. Both model files retained recorded sizes, not fresh hashes. Actual shared-profile tests passed ASan/UBSan simulations, including changed-node and pin-refusal cases; the modified Haiku profile and probe cross-compiled. The complete fused/tree/link-reset resident witness cross-build passed as non-loadable (driver SHA-256 `e9c3ed638cad6dd088235cace286c947066c35f3718817c42a722b5deca769e1`, `/private/tmp/q35-pinned-nodes-witness-20261125.log`). The earlier reload suite overlapped a test edit; the focused final test passed and the clean final-tree reload suite completed with exit 0 (`/private/tmp/q35-pinned-nodes-final-reload-20261125.log`). The pinned references protect software lifetime only; they do not exclude device removal, firmware or DMA and do not prove PCI reset, no-reboot recovery, model output or throughput. Repeat the 27B/idle preflight before any card access. Continue the rewrite and recovery only.

> **Pin-service candidate booted and probed (2026-11-25):** The isolated helper verified its inputs and kexec-booted candidate BFS `3bc90218...`; Haiku reported 64 host CPUs and stable driver55 generation1 `cold0 active_owner0`. Its 4,841 exported symbol tuples match candidate kernel `6b43356b...` and differ from the prior control; a symbol match is not a full running binary hash. The card-independent probe reported `pin=0 manager=0 invalid=-2147483643 root=0 callback=-2147483636 count=1` and passed cleanup, demonstrating service lookup, invalid-argument rejection and one callback with the root node. The temporary driver, registration and staged probe files were removed; both model files retained their recorded sizes. This is not proof of physical card/root-port ownership, firmware/DMA exclusion, PCI reset, no-reboot recovery, model output or throughput. No accelerator operation was performed. See `benchmarks/qwen35-pin-kernel-20261125/EVIDENCE.md`; repeat 27B/idle preflight immediately before card access. Continue only the resident rewrite and recovery.

> **Recorded-package candidate and Linux recovery check (2026-11-25):** An authorized Haiku reboot reached pinned Linux 6.1.31. The recovery helper `pioneer_linux_boot_haiku_smp-20261115-codex.sh` matches `8e85463e...`; its recorded control BFS matches `233a2d66...`, and the kexec slot is empty. The saved private package `7a830442...` was copied read-only and compared locally against the earlier candidate: 5,857 extracted entries matched in contents, symlink targets and POSIX modes except the intended kernel. The bundle builder now starts from that exact private package and replaces only the kernel; its BFS `3bc902182084edd40b8b98032a57e2f86f44b362be144117e08d0373763d30bf` passed path, hash, BFS and package roundtrip checks. The separately generated helper now pins this new BFS and has SHA-256 `d39f631eba34876f0ba1b064ebec215147962203f376c206783eea08dbf5d8fd`; it supersedes the earlier `28fc6cbc...` helper and `9e569f8c...` BFS. The candidate is not uploaded, kexec-loaded or booted. Package attributes are not proven by the extracted comparison. No card execution or inference occurred. Recheck 27B and stable-driver idle before any future card operation.

> **Separate candidate boot helper (2026-11-25):** `build_qwen35_pin_boot_helper.py` requires the exact recorded Linux recovery helper (`8e85463e...`) and generates a separate helper adding a 64-CPU, 128-GiB, no-SD qualification profile for the private bundle `9e569f8c...`; the original control profile and bundle are unchanged. Generated helper SHA-256 is `28fc6cbc180be7b3e9e2dd49e403ef0cf19021b4e4e0d2b66d0e8cae5a9555c2`. Offline tests passed profile selection, control preservation, wrong CPU count, altered source and existing output refusals; the original boot-helper suite passed. Nothing was uploaded, kexec-loaded or booted. Before any candidate boot, compare against the recorded Linux-side private package, verify the pinned rollback and console routes, and prepare a fresh staging plan; repeat 27B/idle preflight immediately before card access. Continue only the rewrite and recovery.

> **Card-independent pin-service probe (2026-11-25):** A small Haiku driver/client tests service lookup, bad-argument rejection and a root-node callback without PCI enumeration or accelerator IO. ASan/UBSan tested its actual driver hooks against simulated modules and balanced references. Haiku cross-build hashes are driver `ef04ada6a47cfbf80b5255d06b0a96b69697e3500d2b4d8775a605735f7cf180` and client `b9538dc24c2ee076cbceb3418d73237f7b5824f5967cbdc97bf48b5f92645b9a`. On the currently running baseline kernel, the pinned trial verified `B_ENTRY_NOT_FOUND` for the experimental service, then confirmed device registration and driver image were gone; temporary files were removed. A first attempt opened the device before it appeared and did not test the service. This negative control does not qualify the unbooted candidate or prove card recovery. The trial script supports a separate `present` check for a later candidate boot. Continue only the rewrite and recovery; recheck 27B and stable idle before card access.

> **Corrected spin-idle pin candidate (2026-11-25):** The earlier `0aca1f85...` candidate used the ordinary kernel; do not use it for the recorded 64-CPU spin-idle profile. The running kernel's 4,840 exported symbol tuples match the saved spin-idle image, but do not prove its full hash. The updated builder reproduced the ordinary and spin-idle controls byte for byte; independent builds produced candidate `6b43356be4b4f5974c555b06599b89d8008825fcbc26b40e8eb57b5edfde1372`. A private local RAM bundle from the preserved base package and original ECAM passed its path-list, replacement-hash, filesystem and package-roundtrip checks. Neither candidate nor bundle was installed or booted. They do not establish physical recovery or inference. See `tools/pioneer/benchmarks/qwen35-pin-kernel-20261125/EVIDENCE.md`. Continue only the resident rewrite and recovery, then benchmark and Assistant integration; repeat the 27B/idle preflight before card access.

> **Isolated pin-service kernel candidate (2026-11-25):** Restored Haiku Jam from buildtools revision `33d46bf5c300bd34cd07c596431e4545c754ac03` into temporary storage. `tools/pioneer/build_qwen35_pin_kernel.py` uses the saved RISC-V build objects and actual Jam actions, first requiring the control kernel to reproduce SHA-256 `90d6a7f5ccb2a93f42bb0256b050dbd1363ed05bdb3169820676fa45b08e5de8` byte for byte, then recompiles only the device-manager and module units with the pin-service flag. It checks that workspace source differs from the saved mirror only by the pin changes and that the resulting built-in module table actually references the service. Two independent runs produced candidate SHA-256 `0aca1f8546c7da59859b5869c8e5a941638011e846a02792b37d3018e2ffce94`; manifests and logs remain in `/private/tmp/q35-pin-kernel-final1-20261125` and `final2`. The script rejects existing outputs and outputs inside the saved build. The Pioneer was reachable in Haiku, stable driver55 was `cold0 active_owner0`, and no 27B diagnostic process appeared. Its installed `/boot/system/kernel_riscv64` has SHA-256 `38d4a4245db6a8ec4e2baa44c7705cdcdd5d4e66a8d43da97f3157699449a65b`, different from the saved baseline; its ELF data-segment offset is `0x194000`, while the running image lists text-to-data offset `0x195000`, matching the saved baseline layout but not proving its identity. Establish the active boot artifact and rollback path before testing this candidate. It was not installed, booted or used on the card. ECAM qualification, controller lock ordering, PCIe link reset, physical recovery, model output and throughput remain unverified. Continue only the resident rewrite and recovery, then benchmark and Assistant integration; recheck the prior 27B diagnostic and stable idle immediately before any card operation.

> **PCIe link-reset ordering, non-loadable (2026-11-25):** The resident recovery witness now has an opt-in, root-lease-only secondary-bus pulse before the ASIC reset, following [Tenstorrent tt-kmd](https://github.com/tenstorrent/tt-kmd/blob/bfdd0333462c38e05c360386734d56c9f822bcf1/pcie.c). It asserts for 2 ms, attempts one deassertion even after a readback or delay failure while authority remains, waits 500 ms and polls up to 10 seconds. It checks root-link readiness before endpoint config reads; this does not guarantee that an endpoint read cannot trigger AER. The root bridge write omits discard-status bit 10, which is write-one-to-clear on some PCI bridges ([TI example](https://www.ti.com/lit/ds/symlink/xio2001.pdf)); SG2042 semantics still require physical qualification. On link return the path requires clean root AER, restores fixed PCI layout and payload settings, rechecks bus mastering, and only then issues the ASIC reset. A failed pulse or restore retains the owner and cannot automatically re-pulse; a later pending ASIC/firmware-reset resume does not re-pulse. ASan/UBSan covered the actual pulse, SG2042 subword-to-dword writes, guarded PCI restoration with authority loss, and the extracted recovery flow with simulated PCI and restore operations, including firmware timeout/resume. The earlier full offline reload suite passed while the final root-readiness and diagnostic changes were subsequently tested separately. The non-loadable Haiku build and refusal checks passed (driver SHA-256 `4915008efa38827ecc0d2a51741919ff9730171c37b6d7e860d9a91b255ddd2d`); `tools/pioneer/tests/run_pioneer_pcie_link_reset_tests.sh` reproduces focused tests. No kernel or driver was installed and no card was accessed. The sequence does not prove downstream device ownership, drained DMA, firmware/MMIO exclusion, lock-order safety, exact SG2042 pulse semantics, post-reset state, or no-reboot recovery. No new model output or decode rate was measured. Continue only the resident rewrite and recovery, then benchmark and Assistant integration; repeat the 27B/idle preflight before card use.

> **Device-manager driver lifetime pin, offline (2026-11-25):** The non-loadable recovery gateway now requires an experimental built-in device-manager service that takes an initialization reference before invoking a synchronous callback and drops the manager lock while the callback runs. The profile pins both the card node and its root-port sibling (each pin also retains initialized ancestors), then re-finds and compares the exact nodes before using their driver pointers. Missing service, refused pin, changed node or bad FDT fails closed. A removal can still notify drivers and invalidate hardware while the references are held; the pin only protects software lifetime. ASan/UBSan tests exercised the actual pin function and the real Haiku `device_node::InitDriver`/`UninitDriver` methods with simulated nodes, including removal on another thread during the callback and final ancestor release. The actual PCI profile and pin function were also composed over simulated nodes, testing root-port refusal and identity drift. Both real kernel source units cross-compiled in control and witness configurations and were partially linked; no complete kernel was linked, installed or booted (`tools/pioneer/build_device_manager_pin_witness.sh`). The non-loadable resident driver cross-build passed and refuses initialization (SHA-256 `22d86ca2c2074018258aa79bda897e02cd455168cc60b357106bff22900a3f11`). The full offline reload suite is running separately; the focused pin and profile tests passed. Device removal, downstream DMA/MMIO and firmware exclusion, lock ordering, PCIe secondary-bus reset, physical no-reboot recovery, complete output and decode rate remain unverified. Continue only the resident rewrite and recovery, then benchmark and Assistant integration; repeat the 27B/idle preflight before any card operation.

> **PCI controller recovery gateway, non-loadable (2026-11-25):** The rewrite recovery request can now route through the controller selected by the real Pioneer PCI/FDT profile and a synchronous SG2042 configuration lease. The controller gateway is a separate compile-only witness; both it and the snapshot driver reject initialization, and the ordinary ECAM module does not export the service. Tests execute the actual profile logic against a simulated device tree and check node references during the callback, FDT rejection, status propagation, controller identity checks and quarantine after an ambiguous lease release. Haiku/RISC-V builds and the ECAM witness checks passed. **A referenced device node does not pin its driver cookie:** Haiku `get_driver` returns the current pointer without taking an initialization reference, and device removal can uninitialize the driver. A real lifetime pin or controller-owned registry is still required. The callback currently spans the entire recovery, so its lock ordering and waits also require review; this lease does not exclude firmware, MMIO, DMA or topology changes and does not implement the upstream pre-reset secondary-bus operation. Do not enable or run this path on hardware. The Haiku host was reachable, the stable driver reported `driver55`, generation 4, `cold0 active_owner0`, no 27B diagnostic appeared in `ps`, and both model files had their recorded sizes; repeat that preflight immediately before any card access. No card operation, no-reboot recovery, model output or rewrite decode rate was established. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **120-worker recurrent update witness (2026-11-25):** The fused resident rewrite now has an opt-in two-stage delta schedule. The first stage assigns all 120 workers disjoint panels across 32 heads (four workers for each of 24 heads, three for each of eight); a device barrier precedes normalization by one worker per head, followed by a second barrier. Full graph recording emits both stages for each of 24 recurrent layers, increasing the fused prompt/decode schedules from 497/500 to 521/524 steps. It uses stream version 3 and image-marker guards; the direct single-command delta owner fails closed in this mode. Host ASan/UBSan compared both fresh and nonzero state against the existing full-head worker bit for bit, exercised all panel assignments in reverse order, rejected forged/misaligned inputs and tested partial write failure. The actual compiled resident image ran both steps on 120 simulated workers with nonzero synthetic state; all 524,288 state and 8,192 QKV values matched the full-head reference exactly before an intentional third-record fault (`/private/tmp/q35-delta-shards-final4-sim.log`). This uses pinned `ttsim` with only the zero-upper-length patch, not the matrix exploratory patch. The complete graph recorder and speculative metadata tests cover all 24 phase pairs and dynamic state-slot swapping; image-mismatch guards passed. The non-loadable Haiku helper build passed with driver SHA-256 `4a13a7061a0015f22b32b675ecb5fc0c7a00a910f095cd25816295ce1ad9254f` (`/private/tmp/q35-delta-shard-helper-final4.log`); image text/dispatch sizes are 56,124/28,004 bytes and the separately checked shard stack envelope is 4,256/8,192 bytes (`/private/tmp/q35-delta-shard-resident-stack-final.log`). These are simulation and conservative stack estimates, not physical proof. The extra barrier and repeated Q/K work have unmeasured performance costs; physical ownership, recovery without reboot, full-model output and 100 tokens/sec remain unverified. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Four dependent resident graph steps in simulation (2026-11-25):** The actual resident graph service fetched and ran embedding, residual save, attention RMS and the fused QKV/Alpha/Beta projections in sequence, completing a device barrier after each on all 120 simulated workers. The authenticated 4B fixture uses token 42's Q6_K embedding, layer 0's F32 attention norm and its full Q5_K/Q8_0 projections; records are built with the production program/triple binders, activation-sharing planner and stream encoder on a synthetic one-bank layout. Independent references checked 2,560 embedding and residual values exactly, RMS within `5.133e-7` absolute, and all 8,256 projection values within maximum normalized errors `1.219e-7`, `3.598e-8` and `7.884e-8` (`/private/tmp/q35-resident-sequence-four-final.log`). The projection reference independently quantizes the verified RMS output to Q8_K/Q8_0; its quantizers also matched the separate native IEEE host oracle on 2,560 values each. An intentionally invalid fifth record produced retained faults after exactly four steps, with no token completion candidate. The fixture generator passed ASan/UBSan and reproduced identical files. The first attempt used a stale resident image and reproduced TEN-3868; the corrected resident image contains the earlier source fix. An initial comparison omitted activation quantization and was corrected before the final pass. The matrix run uses the unqualified experimental simulator patches, not the full graph recorder, full model, physical card or throughput; ownership and no-reboot recovery remain incomplete. Continue only the rewrite and recovery, then benchmark and Assistant integration; see `QWEN35_TTSIM.md`.

> **Resident graph startup and fault path in simulation (2026-11-25):** The compiled sharing-enabled fused resident graph service and reader/writer roles started and stopped on all 120 workers under unmodified pinned Blackhole `ttsim`, using synthetic per-core graph templates. A deliberately corrupted template made worker 67 retain the expected startup fault while the other 119 services and all roles stopped (`/private/tmp/q35-resident-startup-final.log`, `/private/tmp/q35-resident-bad-template-final.log`). With the separately documented zero-upper-length simulator patch, one root command fanned out through the device tree to all 120 workers; explicitly invalid first stream records produced retained fetch faults on every worker and no root completion candidate (`/private/tmp/q35-resident-fault-final.log`). The fixture builds the actual graph descriptors and command, passes ASan/UBSan and reproduces the same bytes; standalone service startup/stop still passes. See `QWEN35_TTSIM.md` for commands. These are simulated fault-path checks, not successful graph execution, real writer exclusion, physical no-reboot recovery, model output or a speed measurement. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Full-width QKV/Alpha/Beta in simulation (2026-11-25):** An authenticated 4B fixture uses the production tiled reader, triple binder and activation-sharing planner to assign 116 simulated workers to the complete 8,192-row Q5_K QKV projection and two each to the 32-row Q8_0 Alpha and Beta projections. The two weight formats use separate sharing groups. Independent raw-GGUF transposes match all three pinned tiled hashes. Two standalone resident commands using sign-reversed synthetic inputs matched all 8,256 results per command against independent quantized references, with maximum normalized errors of `1.252e-7`, `5.824e-8` and `2.692e-8`; see `QWEN35_TTSIM.md` and `/private/tmp/q35-fused-tracked-final.log`. The earlier Q4_K and Q6_K projection tests also pass after adding the fused test. This is an explicitly unqualified experimental simulator, not the complete graph recorder or model, a physical-card result, a throughput measurement, or proof of no-reboot recovery. Physical ownership and recovery remain unfinished. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Authenticated 4B Q5_K and Q6_K projections in simulation (2026-11-25):** The fixture builder now authenticates the pinned model, uses the actual tiled reader and builds 120-core projection descriptors for Q4_K (`blk.0.ffn_gate.weight`), Q5_K (`blk.0.attn_qkv.weight`), and Q6_K (`token_embd.weight`, tied output head). An independent raw-GGUF transpose matched the Q5 and Q6 tiled SHA-256 digests recorded by the test. For each format, two resident commands with sign-reversed synthetic inputs compared 1,920 rows against an independent quantized-weight decoder; worst error divided by the sum of absolute products was `1.573e-7`, `1.216e-7`, and `8.096e-8`, respectively, below `2e-6` (`/private/tmp/q35-kfinal-q4.log`, `q35-kfinal-q5.log`, `q35-kfinal-q6.log`). All results rely on the explicitly unqualified experimental simulator and cover one slice per format, not full inference. Q8_0, physical ownership, no-reboot recovery, output and throughput remain unverified. The fused recurrence scheduler assigns narrow Alpha/Beta projections alongside QKV, but that composition has not yet been demonstrated in device-instruction simulation. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Authenticated 4B tensor projection in simulation (2026-11-25):** The actual tiled reader authenticated the complete pinned 4B GGUF and converted the first 1,920 rows of `blk.0.ffn_gate.weight`; an independent raw-GGUF transpose matched tiled SHA-256 `550cc5316cf0f1bf1427a0f2d269cc1b74736e6fe9f04751629deb7e1b2ab26d`. The compiled rewrite then ran two 120-core resident projections with different synthetic 2,560-element inputs against those model weights in the experimental patched simulator. An independent Q4_K decoder checked every output with tolerance `2e-6 * max(1, sum(abs(weight*input)))`; the maximum normalized error was `1.573e-7` in each run (`/private/tmp/q35-real-model-projection-final.log`). The test rejects a wrong fixture hash. Reproduce via `QWEN35_TTSIM.md`. This covers one weight slice and a synthetic input only; the simulator changes are unqualified and no physical card, full-model output, recovery, or throughput was verified. Review of current Tenstorrent `tt-kmd` at `bfdd0333462c38e05c360386734d56c9f822bcf1` confirms its Blackhole ASIC reset uses the PCI parity marker and timer trigger already present in `BlackholeAsicReset.h`, followed by firmware reinitialization; this does not prove the Haiku ownership/recovery implementation. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Two resident Q4_K projection simulations (2026-11-25):** The actual standalone service and reader/writer images completed two successive fixed synthetic Q4_K projections on all 120 simulated workers without reloading. Each command matched all 1,920 expected results; inputs were sign-reversed and output sentinels reset for the second command. A separate host reference decoded the byte-major Q4_K blocks and checked the fixture independently; it rejected a deliberately corrupted weight. The result uses a heavily modified exploratory simulator, not upstream ttsim: its extra instruction implementations and assumptions about unmodelled zero state are not independently qualified. The same pinned checkout and two tracked patches rebuilt to the identical simulator SHA-256 `1dbc4a6b269aa743870dcb7be5d89e9c6db142f27140296ea68bc00e41ec6d67`; the actual standalone text image SHA-256 is `9773fc7a08752239a27b4e6d565402d50b45cb5032de296923198f6f6eea750f`. Logs: `/private/tmp/q35-projection-independent-warm.log` and `/private/tmp/q35-ttsim-reproduce-build.log`. The synthetic one-bank fixture is not a full model, a general numerical proof, a hardware test, or a speed measurement. Physical firmware/DMA exclusion, matrix qualification on the card, no-reboot recovery, valid model outputs, and throughput remain unverified. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **SrcA bank handoff erratum, offline (2026-11-25):** Tenstorrent documents TEN-3868: giving SrcA with a flip during an unpack to Dst can desynchronize bank selectors. The rewrite now unpacks without flipping and uses Blackhole clear-and-give before the SFPU moves the decoded values into SrcA. An instruction-order test covers Q8/Q4/Q5/Q6 and both weight pages; the Q5 arithmetic test and non-loadable standalone/resident RV32 builds passed. The original image reproduced TEN-3868 in a heavily modified *exploratory*, unqualified `ttsim` (`/private/tmp/q35-ten3868-before-final.log`); the updated image passes that check and stops at unsupported `SFPMUL` modifier 2 (`/private/tmp/q35-ten3868-vector-final.log`). The assumptions and separate simulator patches are documented in `QWEN35_TTSIM.md`; they are not a golden reference or numerical matrix result. Two SiLU and two RMS runs across 120 simulated workers still match their references, and the unmodified simulator passes startup/stop. The previous target suite session 3849 exited 0 but overlapped this source change and does not validate it. Physical ownership/recovery, matrix correctness, full-model output and throughput are not verified. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Resident operation simulation (2026-11-25):** The original compiled service ran two successive synthetic SiLU commands on all 120 Blackhole simulator workers, with all 9,216 outputs per run matching an independent reference; two resident RMS commands also matched all 2,560 values per run, including root-worker scale distribution. These operation tests use the simulator patched only for the zero upper NoC length register, documented in `QWEN35_TTSIM.md`; the unmodified simulator separately passed service/role startup and stop. They are not full-model runs, matrix-projection proof, physical recovery or throughput measurements. The production projection remains blocked by unsupported simulator SETC16 state. Physical ownership and recovery remain unproved; continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Correction to thread configuration, offline (2026-11-25):** The previous checkpoint skipped SETC16 indices absent from `ttsim`, but Tenstorrent’s pinned [Blackhole register definitions](https://github.com/tenstorrent/tt-metal/blob/81989dcdb8f9b340c932ae7a71a346f4f08703eb/tt_metal/hw/inc/blackhole/cfg_defines.h) name fields at indices including 4, 6, 8, 9 and 10. The simulator models only a subset, so the full original 0–67 thread initialization is restored; the previous sparse selection must not be used as physical evidence. Both final non-loadable Haiku/RV32 builds passed (sharing driver SHA-256 `cb3fb09230ca41165c32e2ce8b9f10c065cade26a35e1875ff7ad64d4e592973`, control `ec06b67b02b9411d417d7d780451708f953f380e74ceadc1f8c58baf86b777b0`, logs `/private/tmp/q35-original-config-restored-20261125.log` and `/private/tmp/q35-original-config-control-20261125.log`); the actual compiled service and roles still start and stop on 120 cores in the unmodified simulator. With the separately patched upper-length simulator, the restored fixed projection stops at unsupported `setc16_reg=4` (`/private/tmp/q35-ttsim-original-config-projection-20261125.log`), with no numerical result. A temporary image with multiple changes made solely to explore simulator coverage also stopped on untested unpack functionality; it is not the production kernel or equivalence evidence. Fresh target suite `3849` runs from the corrected code (`/private/tmp/q35-original-config-final-target-20261125.log`) using the pre-existing modified target probe; older suite `49069` overlaps this correction. No hardware card operation, physical recovery, valid rewrite output or decode speed was demonstrated. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Blackhole device-instruction simulation and NoC completion (2026-11-25):** Tenstorrent's public `ttsim` at `71a685c91f864223682680df021f779042f7135d` built natively on macOS arm64. Using its unmodified Blackhole library, the actual sharing-enabled service plus BRISC/NCRISC reader/writer images copied and checked both simulated private RAMs, started, and stopped on all 120 simulated logical workers (`pioneer_qwen35_ttsim_service_test.py`); this is device-instruction simulation, not a model result or hardware measurement. The real fixed Q4_K qualification reached NoC transfers, then stopped at unimplemented counter `0x210`. The rewrite now tracks the two documented end-to-end completion counters, read response and non-posted write acknowledgement, with exclusive NIU ownership, FIFO and outstanding-ID checks still required. Its two-request pipeline admits a request only on that fresh ID becoming outstanding or on the total read-response count reaching the issued count; tests cover immediate completion, dropped requests, previous responses, wraparound and out-of-order completion. A rerun stopped on SETC16 indices absent from the simulator model. An initial attempt to skip them was reverted: Tenstorrent’s pinned Blackhole `cfg_defines.h` names fields in that range, so the original full hardware initialization is preserved and the simulator limitation is not treated as a hardware fact. With that subsequently reverted skip, the fixed projection advanced to matrix setup but the simulator rejected `ALU_FORMAT_SPEC_REG_Dstacc_override` as `UnsupportedFunctionality`; this does not validate the restored production code. For this projection attempt only, the simulator had a local patch for a zero upper-length register (documented in `tests/ttsim-blackhole-zero-upper-length.patch`); the unsupported matrix mode was not bypassed, and no numerical output was validated. Reproduce with the fixture generator and optional `--projection-fixture` argument to the test. The safe startup test uses the unmodified simulator. The sharing and non-sharing non-loadable Haiku/RV32 builds at checkpoint `bf5244c9ff` passed, but preceded restoration of the original thread initialization; fresh rebuilds are in progress. Focused NoC and Tensix tests passed; the activation pipeline suite passed but overlapped the final small acceptance-check edit, which was tested separately. The target suite `74417` ended with differing trial/normal images after overlapping source changes, and suite `92827` also overlapped a later change. Fresh target suite `49069` is running (`/private/tmp/q35-noc-compact-final-target-20261125.log`) with the pre-existing modified target probe. Strict SSH reached Haiku and CPU-only metadata reported stable driver55 tag `2026102100010012`, generation4, cold0, active_owner0; the process listing had no model or diagnostic. Recheck immediately before any card use. Hardware recovery, model output and decode rate remain unverified; continue only the resident rewrite and recovery, then benchmark and Assistant integration. Sources: [NoC completion counters](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/NoC/Counters.md), [thread configuration](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/TensixTile/TensixCoprocessor/BackendConfiguration.md), [ttsim](https://github.com/tenstorrent/ttsim).

> **Recovery matrix qualification ordering, offline (2026-11-25):** The fixed diagnostic transaction now offers a receipt callback after output verification, scratch restoration and service close but before retiring the qualification holder; bad output never seals a receipt, and a failed seal retains the owner. The retained fabric role sequence now requests the diagnostic after role restoration and cannot close the fresh transport without a matching ticket-bound matrix receipt and independently established post-diagnostic role restoration. A generic composition connects the actual fresh-context qualification transaction to the real receipt API in the non-loadable sharing compile witness. Its surrounding admission/access checks are metadata only: a real recovery qualification scope must still guard every hardware access and prove ownership. The compile witness intentionally denies that authority; the normal qualification scope rejects the cold recovery state and requires a prepared dispatcher absent from the fresh recovery session. The receipt's independently maintained ownership evidence also must survive fresh-session destruction. No live recovery callback or physical role-restoration proof exists, so this is not a working recovery or launch path. Focused ASan/UBSan transaction, receipt ordering, missing-matrix close refusal, full fresh-session and guarded recovery tests passed with simulated IO (`/private/tmp/q35-matrix-guarded-suite-20261125.log`). Sharing and non-sharing non-loadable Haiku/RV32 cross-builds passed (driver SHA-256 `ae5e5caaaf804f65cd5d5117dcd57a95c8c3535d468c43a6b6952a4c2746b69d` and `5a3ff9e6f19bcb8076a38d529a71aab6fd18a44ed08acb4c0e2a2161a01efb94`; logs `/private/tmp/q35-matrix-composed-final-20261125.log` and `/private/tmp/q35-matrix-composed-control-20261125.log`). The earlier suite `66799` exited 0 but overlapped source edits; a replacement target suite is running in session `74417` (`/private/tmp/q35-matrix-wiring-target-20261125.log`) with the pre-existing locally modified target probe. No card access, real recovery, model output or throughput was established. Continue only the rewrite and recovery, then benchmark and Assistant integration.

> **Separate recovery qualification image, offline (2026-11-25):** The sharing-enabled non-loadable build now packages the standalone qualification service under unique symbols after checking its image bounds, sharing/fused markers, entry symbols and stopped-park instruction. The resident and qualification image selection is latched before service allocation; active service, memory or role owners reject a change, and a new selection clears all cached core image matches. Image loading, exact image comparison, program-counter bounds, role readiness, acknowledgement and stopped-park audits use the selected image. A failed fresh image comparison clears its cached match. The image package/compile guards and actual selection, wrong-image, busy-owner and failed-recheck paths passed offline tests with simulated IO; the extracted fault-role check passed. The sharing Haiku/RV32 non-loadable cross-build passed (driver SHA-256 `33b6df81e5cf8bc51b964d38784a6f5550d6a8b7f4f9415cbb7b99f1969e3ad8`, log `/private/tmp/q35-selected-image-final-20261125.log`). The non-sharing non-loadable control build also passed (driver SHA-256 `b1c826de5ba4f62102a22e7568732bb04933ced4569032ec30d279f587504742`, log `/private/tmp/q35-selected-image-baseline-20261125.log`). The prior target suite session `66799` overlaps these changes and is not evidence for them. A recovery-owned flow still must arrange scratch and service staging, run and audit the diagnostic on all 120 actual cores, restore state, bind its receipt to the retained ticket, and prove real firmware/DMA exclusion. The physical scope still denies access; no card was used and no recovery, model output or speed was verified. Continue only the resident rewrite and recovery, then benchmark and Assistant integration.

> **Matrix recovery proof and qualification wiring, offline (2026-11-25):** Tenstorrent's [Blackhole soft-reset documentation](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/TensixTile/SoftReset.md#matrix-unit-fpu-soft-reset) distinguishes the RISC reset bits from matrix-unit reset and warns that pulsing matrix-reset bit 10 can leave the matrix unit faulty until chip reset. The candidate `0x47800` held state sets RISC bits but not bit 10; the separate ARC fabric toggle may reset more, but the pinned firmware test checks a scratch bit rather than proving matrix computation. Tenstorrent also reports a [Blackhole stalled-math recovery issue](https://github.com/tenstorrent/tt-metal/issues/64272), not a verified result on this P100A. Therefore fabric recovery cannot be reported complete merely from held-core, NoC and PCIe samples. The non-loadable guard now requires a separate ticket-bound matrix qualification receipt; its one-shot seal requires the actual fixed-projection owner, an audited 120-core program, all numerical outputs verified and scratch restored, with scope and guard rechecked. Finish refuses a missing/lost receipt before PCI unreserve and before guard completion. The current compile scope denies physical ownership and no live recovery scope or call site runs the qualification. The fixed diagnostic adapter now stages exact sharing memberships, and standalone worker commands use a high-step namespace distinct from graph records; its 120-core adapter test passed using simulated IO. The resident service and standalone diagnostic have different entry images, so a recovery-owned diagnostic image selection/staging/restoration path and real ownership proof remain to be implemented before physical testing. The fused sharing Haiku/RV32 non-loadable build passed (driver SHA-256 `d0c404e0d22b48e65554128501c1864f9742d4e8b2db2bfad02166b2f253b6ca`; `/private/tmp/q35-matrix-qualification-final-build-20261125.log`). The activation suite, baseline qualification simulation, matrix receipt, finish and guard sanitizer tests passed; guarded and reload suites passed, with the final receipt and finish cases also checked separately after their test-only edits. The fresh target regression is running in session `66799` (`/private/tmp/q35-matrix-qualification-target-20261125.log`), with the pre-existing locally modified target probe; the earlier suite `42734` exited 0 but overlapped source edits. No card access, verified no-reboot recovery, model output or new speed was established. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **120-core sharing and barrier simulation (2026-11-25):** ASan/UBSan exercised the actual activation receive protocol and device tree-barrier state machine concurrently across 120 synthetic workers, first as one sharing group and then as two interleaved groups with different inputs. Three successive epoch/step pairs, delayed branches and separate packed-data, sums and ready publication checked that every worker finishes its prior transfer before any worker advances, and that no group consumes another's data. The final standalone test passed (`/private/tmp/q35-share-fleet-final-test`); the activation pipeline suite including the preceding version exited 0 (`/private/tmp/q35-share-fleet-suite-20261125.log`). The broader target suite remains in session `42734` (`/private/tmp/q35-share-peer-full-target-20261125.log`); it started before this test was added to the runner. This is simulated L1/NoC and does not prove physical transport, cache visibility, recoverable errors, output or throughput. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Peer activation transfer, non-loadable witness (2026-11-25):** the resident reader candidate now lets each sharing-group leader load and pack its activation, while followers fetch the packed pages and sums from their exact four-way-tree parent over bounded NoC1 reads and publish their own ready record; valid previous-step local caches can also publish. Ready packets compare the full membership, packing, input consistency key, producer, epoch and step. All ready/scratch packets are cleared with held-core readback before release, and uncertain or timed-out transfers fault the reader without fallback. These rules rely on a sealed graph and do not authenticate the input key. The fused sharing witness uses a separately snapshotted `0xb0000..0xbd000` role region, with reader/writer code and restore paths kept disjoint; generated headers reject mixing it with the baseline layout. The fused Haiku/RV32 compile-only build passed (driver SHA-256 `12b0c4a3a131ec0060a0e435d22526565e86003dc8a84bc5fc3f67f76a1be54f`, `/private/tmp/q35-share-peer-final-build-20261125.log`); its baseline control and mixed-layout refusal tests passed. Reader code is 22,116 bytes; the role frame-sum estimate is 7,616/8,192 bytes, not a whole-program stack proof. ASan/UBSan tests exercise the actual reader and receive control flow using simulated memory and NoC, including stale packets, maximum-width chunking, partial failures, cache reuse and startup clearing. The focused suite exited 0 (`/private/tmp/q35-share-peer-final-suite-20261125.log`); a fresh broader target suite is running as session `42734` (`/private/tmp/q35-share-peer-full-target-20261125.log`) and uses the pre-existing modified target probe. The prior broad session `20961` exited 0 but overlapped subsequent edits. No physical NoC ownership, fleet cache/route visibility, recoverable fault, full inference, 100-token/s result, or hardware validation is claimed. Keep all physical proof gates closed. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Activation-sharing tree, offline (2026-11-25):** the rewrite now has a deterministic four-way unicast tree over each sealed membership mask, including noncontiguous core groups. Every non-leader has one lower-ranked parent in its own group; the leader has no parent. ASan/UBSan checked dense and sparse groups, malformed masks and leaders, and every recorded group in the ordinary, paired and fused synthetic schedules; the focused activation pipeline suite passed (`/private/tmp/q35-share-tree-suite-20261125.log`). This is topology only, not an enabled transfer, hardware proof, or a claim that four-way unicast achieves the 100-token/s goal. Peer authorization, publication and completion, startup clearing, buffer lifetime, physical ownership and no-reboot recovery remain to be established before a card trial. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Blackhole broadcast constraint, reference review (2026-11-25):** current Tenstorrent [Blackhole NoC register documentation](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/NoC/MemoryMap.md#noc_cmd_ctrl) warns that a path-reserving broadcast can lose a flit and hang if a needed reservation is refused because another broadcast occupies the channel; software must keep competing broadcasts off its route until completion. The [receiver rules](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/NoC/README.md#broadcast-receivers) say a rectangle delivers to every non-opted-out tile, not an arbitrary per-command worker bitset, and a non-opted-out tile with its clock off can stall the broadcast. Firmware may itself send broadcasts, so the Haiku host lock does not by itself prove serialization. The recorded fused fixture has noncontiguous groups and multiple packing groups, so a transfer plan must establish exact receivers, live route masks/clock state, competing traffic and completion/acknowledgement rules before using broadcast; a hash or a range of logical cores is insufficient. A non-reserving broadcast has its own deadlock obligations. This reference does not identify the installed firmware or qualify hardware; the rewrite has not enabled shared-input broadcast. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Activation membership recorded in commands, offline (2026-11-25):** under `PIONEER_QWEN35_ACTIVATION_SHARING_COMPILE_ONLY=1`, the actual speculative graph recorder now binds each projection fleet once, builds its exact sharing groups, and embeds each active worker's 120-bit mask, lowest-core leader, packing and short input key in that worker's typed invocation before staging. The normal stream payload checksum covers those bytes. Version 2 streams and version 4 projection commands are confined to the non-loadable shared graph/owner witness; baseline remains version 1/3. The input key is only a consistency check, not authentication or proof of peer authority. Missing or malformed membership is rejected before execution, and failed partial staging aborts the speculative recording. ASan/UBSan simulations checked masks against every peer for baseline, paired and fused schedules, stale versions, payload corruption, warm short reads, overlap rejection, partial writes, and the actual protected page store; dynamic token patches matched freshly recorded graphs at positions 1 and 2. The expanded focused suite passed (`/private/tmp/q35-sharing-record-final2-suite-20261125.log`). The fused/tree Haiku host and RV32 worker compile-only build passed (driver SHA-256 `b8f20dc714cc1c70d7295825b673518ee21525c8e3444b11d2b6f4ba655334af`, log `/private/tmp/q35-sharing-witness-driver-final-20261125.log`); role images use `-Os` and the existing freestanding copy helper to fit the separate restore image. The resident image uses primary `0xddcc/0xe000` and dispatch `0x62f4/0x6400`; dispatch ends below the `0xaa000` invocation. Stack estimates are not whole-program proofs. Image markers and generated-header guards reject mixing baseline and sharing formats. The new complete target suite is running in session `20961` (`/private/tmp/q35-sharing-record-full-target-20261125.log`), using the locally modified target probe; poll the handle before claiming success. No producer, NoC sharing, peer agreement, physical ownership, no-reboot recovery, hardware output or speedup exists yet. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Activation sharing membership planner, offline (2026-11-25):** the resident rewrite now has a host-side planner that takes exactly one valid projection invocation per logical core, groups active workers by the complete input row space, input slice, packing and NoC0 bank routes, and produces a 120-bit membership mask and lowest-core leader for each group. It rejects duplicates, incomplete fleets and any projection output overlapping any group input. The 32-bit source key is only an accidental-disagreement check, never authentication or physical authority. The 39,496-byte planner must be allocated off the Haiku kernel stack. ASan/UBSan simulations fed it all actual records from the synthetic baseline, paired and fused graphs, checked exact masks against every peer, reverse insertion order, invalid/duplicate/incomplete inputs and an overlapping output (`/private/tmp/q35-share-plan-{base,paired,fused}-final2-20261125`). A Haiku RISC-V type-check of the actual planner passed (`/private/tmp/q35-share-plan-target-final-20261125.o`). The activation pipeline suite now includes the inventory and planner for all three graph variants and passed (`/private/tmp/q35-sharing-pipeline-suite-20261125.log`); the target suite also compiles the planner for the Haiku host. The preceding broader target suite completed successfully (`/private/tmp/q35-resident-trace-target-20261125.log`) before those suite additions and used the locally modified compile probe. The planner is not yet connected to model stream recording, and the membership has not been bound to a sealed command. The reader/producer, NoC transfer, peer agreement, completion, physical ownership and error recovery are not implemented; no actual input traffic, output or throughput changed. The stream format currently requires reserved header words to be zero and checksums only the typed payload; bind any future membership into an authenticated model-owned record, and do not use a hash alone as equality or authorization. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Activation sharing inventory, offline (2026-11-25):** `tests/pioneer_qwen35_activation_sharing_inventory.cpp` walks a recorded synthetic fixture using the Qwen3.5 role shapes, groups each active projection shard by the complete input row space, slice, packing format and NoC0 bank routes, and checks every group against every output in the same step for overlap. For the fused decode schedule it found 23,224 active shards in 201 steps but 225 groups; 24 fused steps each split into a 116-worker Q4-style group and a four-worker Q8-style group. Sixteen groups are noncontiguous in logical core order, so first/last ranges alone cannot encode membership. Counting one raw-input read per shard gives 363,642,880 bytes; one per group gives 3,352,576 bytes. These are theoretical fixture counts that exclude existing previous-step activation reuse, fanout cost and all measured hardware effects; they are not actual traffic or speed predictions. ASan/UBSan passed the inventory for baseline, paired and fused schedules (`/private/tmp/q35-sharing-{base,paired,fused}-final-20261125`). This identifies a target for Tenstorrent-style device sharing, but does not yet implement a producer, membership protocol, NoC transfer, ownership or hardware launch. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Resident projection tracing build fix, offline (2026-11-25):** the shared compute object in the resident graph was compiled without the graph feature flags, silently omitting its projection trace and giving the inline Tensix code a different dispatch configuration. The graph builder and its target compile test now pass the same graph flags to that object, and the resident link checks for calls to the actual trace and matrix helpers. The complete fused/tree image initially exceeded the primary L1 region; moving the matrix helper into the saved dispatch image and allowing the dispatch to end at most at `0xa6400` keeps it below the invocation at `0xaa000`. The fused/tree linked image uses `0xdfbc/0xe000` primary bytes and `0x5d08/0x6000` dispatch bytes, leaving only 68 primary bytes; the stack envelope is `7008/8192`, not a whole-program proof. The header packager tests both the new maximum and one word beyond it. Paired and fused/tree resident images linked, and the fused/tree Haiku driver cross-build passed as a non-loadable witness (SHA-256 `e4d50d5daa452b79b16e5a8ccb75501efb608df79fcfbde4063fc914d090e4c5`; `/private/tmp/q35-resident-trace-driver-20261125.log`). The broader target compile suite is running in session `61504` (`/private/tmp/q35-resident-trace-target-20261125.log`); poll that handle before claiming it passed. No card access, live trace, no-reboot recovery, output or throughput was demonstrated. Physical ownership and recovery gates remain disabled; continue the rewrite and recovery, then benchmark and assistant integration.

> **Resident host mailbox batching, offline (2026-11-25):** the tree-settlement witness batches guarded candidate and output mailbox reads and the three non-commit acknowledgement writes. It still compares two full snapshots, validates every acknowledgement word and publishes its marker last. Batching requires exclusive ownership throughout each group; boundary checks alone do not prove that ownership. In simulated PCI tests a ready candidate retained 17 data reads while session checks fell from 71 to 15. Lost authority is detected after the current bounded group and retains the transaction; dropped acknowledgement writes and torn candidate snapshots are rejected. ASan/UBSan baseline-host, tree-candidate and tree-audit simulations passed, including paired recurrence. The fused/tree Haiku driver cross-build passed as a non-loadable witness (SHA-256 `f72c045966115c436cffceb66983ea64f5c6b486311e1a2d4a24e7ca0395c93e`; `/private/tmp/q35-host-batch-build-20261125.log`). The physical lifetime proof, device execution and no-reboot recovery remain incomplete; this is not a measured hardware speedup. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fabric recovery coordinator, offline (2026-11-25):** the non-loadable resident witness now connects fresh-role session allocation and preparation, the ordered role/parent restore sequence, session detachment, one-shot role-owner release, retained graph/bank retirement and the distinct fabric-guard finalizer. It checks the same host parties, ticket and guard-provider identity before beginning, and reasserts cold if an intermediate failure follows session detachment. The session pointer is never used after successful detachment; the old context and graph/bank claim survive until final guard completion. No live ioctl or physical scope calls this coordinator. ASan/UBSan tests exercised ordered stages, partial session setup, every stage failure and 20 simulated ticket-loss boundaries through the actual coordinator bindings (`/private/tmp/q35-fabric-coordinator-test-final-20261125`, `/private/tmp/q35-fabric-coordinator-binding-final-20261125`); the final focused suite also passed (`/private/tmp/q35-fabric-coordinator-focused-final-20261125.log`). The actual Haiku owner types cross-built as a non-loadable witness (driver SHA-256 `09247996e2a6e6c08132f142bbb5f1761f7181a61ba173e5f58d2826cabff74e`; `/private/tmp/q35-fabric-coordinator-build-final-20261125.log`). A real physical scope must still prove continuous firmware/DMA exclusion, mapping ownership and no external references, including after PCI unreserve. The fabric guard and rewrite remain non-loadable, and physical recovery, output and throughput are unverified. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fabric guard finalization, offline (2026-11-25):** the non-loadable resident witness now has a distinct fabric-proof finalizer. It checks the same guard provider/ticket and exact retained graph/bank claim, logically retired role, detached fresh session and completed mapping evidence; unreserves PCI once; repeats the graph/ownership checks with a separate post-unreserve host-scope state; then asks the fabric guard to complete before destroying the old context. The graph/sink and its sticky bank claim remain alive through guard completion and context destruction. A failed unreserve or lost ticket retains the old context and is not replayed. If context destruction faults after guard completion, the new generation is faulted again and cold stays set. The ASan/UBSan finalizer test uses the real reload-state proof and simulated host/PCI resources, covering all eight ticket-loss boundaries, failed unreserve, changed evidence, guard failure, wrong inspector/provider, invalid generation, a distinct retained owner and destructor fault (`/private/tmp/q35-fabric-finalize-test-latest-20261125`; the full focused suite is `/private/tmp/q35-fabric-finalize-focused-20261125.log`). The actual host-scope simulation checked both reservation phases and party identity (`/private/tmp/q35-fabric-finalize-host-final-20261125.log`); actual resident-owner tests passed all three modes (`/private/tmp/q35-fabric-finalize-resident-20261125.log`). The fused/tree Haiku cross-build passed as a non-loadable witness (driver SHA-256 `e1e181f37b05630a03ab406e1d6f4ca725e567afdc0594c28063f254587200a7`; `/private/tmp/q35-fabric-finalize-build-final-20261125.log`). The caller must independently prove uninterrupted firmware/DMA exclusion and no external users even after PCI unreserve. No such physical scope or live caller exists; the experimental fabric guard itself rejects loading. No physical recovery, model output or throughput was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Retained graph/bank teardown ordering, offline (2026-11-25):** the graph owns the sink whose address is the sticky stream-bank claim, so it must remain alive until the old bank/context is destroyed. The actual graph retirement check now validates the exact sealed claim and all 120 ranges even when the bank is quarantined; it requires the detached role owner to have a completed guarded-release receipt. A one-shot context receipt records graph readiness without freeing the graph or bank. Role-release attempted/completed evidence is published separately, and stale cleanup flags prevent starting a new fabric reset. ASan/UBSan tests cover the actual bank resolver across 120 retained ranges, graph-identity and guard failures, release failures and stale reset admission (`/private/tmp/q35-fabric-graph-claim-focused-20261125.log`, `/private/tmp/q35-fabric-graph-claim-bank-final-20261125.log`, `/private/tmp/q35-fabric-graph-claim-host-final-20261125.log`). The real shared-role binding test passed (`/private/tmp/q35-fabric-graph-claim-binding-20261125.log`), and the fused/tree Haiku cross-build passed as a non-loadable witness (driver SHA-256 `a3760a22ed27b47d7c7c9f3e5f286dd4a801b006a56eff8f4ab90ccb2b05be65`; `/private/tmp/q35-fabric-graph-claim-build-20261125.log`). Physical writer exclusion, full context/guard/PCI-reservation finalization and a live recovery controller remain unfinished. No card operation, model output or throughput was measured. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Guarded fabric role-owner release, offline (2026-11-25):** fresh-session retirement now records a detach receipt in the actual role binding before the session is removed. A separate one-shot CPU-memory release checks that receipt, the same retired graph and recovery ticket, closed role views, disposed old host buffers and held reservation before freeing the role owner and its snapshots. The caller must supply a metadata-only guard proving the retained owner, reservation and physical exclusion; the graph, service, bank claim, PCI reservation and cold latch remain. Loss before deletion retains the owner without replay; loss after deletion leaves the context retained with the role pointer cleared. ASan/UBSan tests exercised all ticket-loss boundaries and a changed graph identity through the actual release controller with simulated owners, plus the fresh-session path (`/private/tmp/q35-fabric-role-owner-release-focused-20261125.log` and the final standalone identity test); the actual binding test denies release without the receipts (`/private/tmp/q35-fabric-role-owner-release-binding-final-20261125.log`). The fused/tree Haiku cross-build passed as a non-loadable witness (driver SHA-256 `48995a0318de6f41f9cb720bcda2c873d5a10a6958b5b8bfb36f35c0f96d83f5`; `/private/tmp/q35-fabric-role-owner-release-build-20261125.log`). Real physical exclusion and no-stale-reference scopes, graph/service/bank teardown, reservation release and a live controller remain unfinished. No card operation, model output or throughput was measured. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fresh role-session retirement, offline (2026-11-25):** the retained role session now verifies its own completed cleanup, the exact role-owner retirement receipt and matching resident graph retirement before detaching and deleting its fresh context. The old role and graph owners, their snapshots and bank claims, the PCI reservation and cold latch remain retained for later explicit cleanup. If the ticket, receipt or metadata-only scope is lost, the session remains attached and quarantined. The focused ASan/UBSan suite exercised successful simulated detachment, every ticket-loss boundary and denied/revoked receipt (`/private/tmp/q35-role-session-detach-focused-20261125.log`); the actual shared-role binding test rejects missing retirement evidence (`/private/tmp/q35-role-session-detach-binding-20261125.log`). The fused/tree Haiku cross-build passed as a non-loadable witness (driver SHA-256 `0767c5d2bc7732b7c1cec0e453b0687c132f1246e4575caca9de457eab9cdc29`; `/private/tmp/q35-role-session-detach-build-20261125.log`). No real scope proves physical exclusion or absence of fresh-session references, and final role/graph owner destruction, reservation release and a live controller remain unfinished. No card operation, model output or throughput was measured. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Retained role-owner retirement receipt, offline (2026-11-25):** the fabric sequence now records retirement of the exact role owner only after the resident graph has recorded fabric retirement for the same ticket, its parent snapshots and roles were restored, role views and fresh transport were closed, old mappings were disposed, and the fresh host page was released. The role binding and session remain allocated and the PCI reservation remains held; this is an intermediate receipt, not complete recovery. The focused ASan/UBSan suite covered 44 sequence guard checks, all stage failures and eight role-owner ticket-loss boundaries; the actual resident-owner test checked wrong-ticket and ASIC-versus-fabric retirement in ordinary, paired and tree modes (`/private/tmp/q35-role-owner-retirement-focused-20261125.log`, `/private/tmp/q35-role-owner-retirement-resident-20261125.log`). The actual shared-role binding rejects retirement without a receipt (`/private/tmp/q35-role-owner-retirement-binding-20261125.log`). The fused/tree Haiku cross-build passed as a non-loadable witness (driver SHA-256 `fc2df2d8b1ad6a566c9ed8206f45c0e878b1db0f5c576c1e43097a3e85108823`; `/private/tmp/q35-role-owner-retirement-build-20261125.log`). The real writer-exclusion scope, final session/owner teardown, reservation release and live controller remain unfinished. No card operation, output or throughput was measured. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Ordered resident fabric restoration, offline (2026-11-25):** a single intermediate sequence now connects fresh role-view open, core-local fleet restoration, graph parent restoration, post-parent role audit, view and transport close, old mapping disposal, graph-run retirement and fresh host-page release. It keeps exact owner/session/ticket identities throughout, stops on any failure, retains the session and never claims full recovery or releases the PCI reservation. Sequence callbacks must be metadata-only; the separate bar, role and parent scopes must guard their hardware access and prove lifetime writer/DMA exclusion. Simulated owners exercised every stage failure, protected-area denial, changed identity and 42 ticket-loss checks; the complete focused ASan/UBSan suite passed (`/private/tmp/q35-ordered-role-sequence-focused-20261125.log`). The actual Haiku role/graph/session types cross-compiled with synthetic scopes in a non-loadable witness (driver SHA-256 `87f32ca14c07258d285cb9e1630b804b6841a3b6b3e6a0b093a62081dd30d185`; `/private/tmp/q35-ordered-role-sequence-build-20261125.log`). On a separate read-only check, the Pioneer answered as Haiku, the prior diagnostic was absent, driver55 tag `2026102100010012` reported generation 4 idle with `cold0 active_owner0 guard1`, stable SHA-256 `041fef189829c58791a7e4a86e2b15b182fa1a6c9cc9f03a91037ba15b353403`, and the trial lock was absent. This status must be rechecked immediately before card use. No physical scope or live recovery controller exists yet; role/session/reservation retirement remains unfinished. No card operation, model output or speed measurement occurred. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fresh role host-page release, offline (2026-11-25):** after graph-run retirement, the fresh role session can release its single DMA host page exactly once under the same retained ticket. The actual IO metadata rejects a missing or previously attempted page, quarantine, unclosed MMIO, and unexpected output/wide owners; completion rechecks the disarmed page and release ledger. A lost ticket, failed delete or denied completion retains the session and PCI reservation without retry. ASan/UBSan simulations cover every session ticket-loss boundary, admission/completion denial, delete failure and actual IO readiness predicates (`/private/tmp/q35-fresh-role-page-release-focused-20261125.log`). The fused/tree Haiku cross-build passed as a non-loadable witness (driver SHA-256 `4975d6be303d3d2f011fd04a679bd090e837d3136ee6feedd1df6c092d08fec5`; `/private/tmp/q35-fresh-role-page-release-build-20261125.log`). The scope still requires real DMA/writer-exclusion and owner-reference proofs; role/session and reservation retirement and the live controller remain unfinished. No card operation, model output or speed measurement occurred. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Role/parent restoration receipt, offline (2026-11-25):** the actual shared-role owner now refuses its post-parent role audit unless the same graph owner has completed parent snapshot restoration. A successful audit records the exact graph, fresh session and ticket; the fresh session accepts role restoration only while that receipt, both owner identities, restored role state and closed role views still match. The scope must still independently prove continuous physical writer exclusion. The ASan/UBSan session simulations reject missing and revoked role evidence (`/private/tmp/q35-role-parent-evidence-focused-20261125.log`); the actual role-binding test checks that mapping closure alone cannot produce a receipt (`/private/tmp/q35-role-parent-evidence-binding-20261125.log`). The fused/tree Haiku cross-build passed as a non-loadable witness (driver SHA-256 `1d4d9a0198b21f7faa5b6b68ba3e32b696a4d4acacb11336979ab97f0aee10a6`; `/private/tmp/q35-role-parent-evidence-build-20261125.log`). These tests do not establish a physical scope or a real end-to-end owner restoration; role/session/reservation cleanup and the live controller remain unfinished. No card operation, model output or speed measurement occurred. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Retained graph-run retirement, offline (2026-11-25):** the fresh role recovery session now invokes the actual fabric graph-owner retirement only after role/parent restoration, fresh transport closure and old mapping disposal are evidenced under the same ticket. It keeps the graph and role owners, fresh host page and PCI reservation alive; failed or interrupted retirement is retained and never replayed automatically. ASan/UBSan session tests covered every simulated ticket-loss boundary and denied admission, owner release failure and completion denial; actual resident-owner recovery simulations passed ordinary, paired and tree modes (`/private/tmp/q35-role-graph-retire-20261125.log`, `/private/tmp/q35-role-graph-owner-20261125.log`). The fused/tree Haiku cross-build passed as a non-loadable witness (driver SHA-256 `a5498ed05c517edc8f864ff65b27e9e3b20f955c33a5f15921b6435b9df12ff9`; `/private/tmp/q35-role-graph-retire-build-20261125.log`). The previous reload suite 44311 completed successfully but overlapped a test-only edit. Physical writer exclusion and a real controller remain absent; role/session/PCI reservation retirement and physical recovery are unfinished. No card operation, new output or throughput was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Guarded old host-buffer disposal and fabric evidence, offline (2026-11-25):** after fresh role transport closure, the actual retained session can now request one-shot disposal of the old quarantined host, output and wide DMA areas. The IO owner checks exact-area aliases and a metadata-only scope, records all release attempts before any deletion, and leaves partial failures retained; it does not release the fresh host page, snapshots, graph/role owners or PCI reservation. A separate scope-gated session operation publishes `OLD_MAPPINGS_DISPOSED` only after old MMIO/host disposal and fresh transport close; losing the ticket or completion proof rolls that bit back. The resident graph owner additionally requires the host-disposal ledger as well as the full fabric proof. ASan/UBSan simulations exercised actual area disposal at every guard boundary, partial deletes and aliases, role-session failure/retention and the real fabric-proof bitmask (`/private/tmp/q35-fabric-host-proof-real-focused-20261125.log`); the actual resident-owner recovery test passed all three build modes (`/private/tmp/q35-fabric-host-owner-test-20261125.log`). The fused/tree Haiku cross-build passed and rejects loading (driver SHA-256 `d76c0e6dc7e33291eb32c7c897508373333aee00fe3f88d6f430a1bb0fcab4de`; `/private/tmp/q35-fabric-host-proof-checked-build-20261125.log`); the non-fabric control build passed with the unchanged stable guard hash `adbc86495803654471b83330ea8f2591f0433f8d71e083d6e9f790685bc985a4`. Reload suite 44311 remains live and overlaps a test-only change. Scope callbacks still need real writer-exclusion and owner-reference proofs; no real controller calls the new steps, role/session/reservation retirement remains unfinished, and no physical recovery, model output or throughput was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fabric graph-owner retirement wiring, offline (2026-11-25):** the resident owner's fabric proof previously required `postResetDisposeComplete`, the ASIC-reset-only flag, while a valid fabric session explicitly requires that flag to be false. Fabric retirement now requires `fabricOldMmioDisposeComplete` and rejects the ASIC flag; the separate proof still requires the full old-mapping-disposed bit, matching ticket, firmware and fleet/DMA/PCIe evidence, and a held PCI reservation. The actual graph owner now forwards fabric retirement to the resident owner only after its fresh parent snapshots have been restored; the retained-owner release remains distinct from final role/session/reservation retirement. The actual resident-owner simulated test passed ordinary, paired and tree-paired modes with separate valid and wrong ASIC/fabric disposal states (`/private/tmp/q35-fabric-owner-dispose-final-20261125.log`). The fused/tree Haiku cross-build passed and rejects loading (driver SHA-256 `56aed9c97592a17407905477010f236e24787bb6e285843f501a0bb65fd4e656`; `/private/tmp/q35-fabric-owner-retirement-build-20261125.log`). Target suite 50704 remains live and overlaps these edits. There is still no real fabric-proof producer for complete retirement, no controller calling these methods, no physical writer-exclusion scope and no live recovery, model output or throughput. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fresh parent snapshot restoration, offline (2026-11-25):** the graph owner now has a non-loadable fabric recovery bridge that restores its old compute-core snapshots through a separately allocated fresh-session PCI adapter. The adapter checks the same sticky authority around TLB selection, both NoC clock/route samples, reset, panel and boot accesses, and invalidates the old owner's service-image metadata. Each saved-core restore is one-shot and retained on uncertainty; missing snapshots require an explicitly empty ledger plus an independent untouched-core proof. After the parent writes its overlapping L1 range, the shared-role binding exposes a fresh-session re-audit of the restored role state. ASan/UBSan simulated the actual retained snapshot owner and fresh adapter on all 120 cores with distinct per-core L1/boot images, plus denied admission, a lost ticket after a posted write, dropped write, corrupted readback and no replay (`/private/tmp/q35-fresh-parent-bridge-final-focused-20261125.log`; the stronger distinct-core test passed separately). The fused/tree Haiku cross-build passed and explicitly rejects loading (driver SHA-256 `8f69f3974c98df27fdb8e388ed041de397fa0bf3073a1f39fd6291d89cdb488d`; `/private/tmp/q35-fresh-parent-bridge-final-build-20261125.log`). Target suite 50704 remains live and overlaps these edits. Scope callbacks still need genuine hardware writer exclusion and independently guarded access; no real controller calls the parent bridge or role re-audit, and role/graph owner retirement remains unfinished. No card operation, physical recovery, model output or throughput was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fresh role transport close, offline (2026-11-25):** the prepared fabric-role session now enables the fresh context's fixed 120-core routing; otherwise its guarded role adapter rejected every selection. After an explicitly supplied role/graph restoration receipt, the session can close only its fresh transport. It checks a separate role-close admission, reselects root under the ticket before ending the root NIU lease, requires separate post-lease role/graph audits, audits the fleet and DMA, and performs guarded PCI close. The old role and graph owners, PCI reservation, snapshots, banks and host pages remain retained; role-owner retirement is not implemented. ASan/UBSan exercised ten role-close scenarios and all 90 simulated ticket-loss boundaries, plus all 120 guarded root/worker routes (`/private/tmp/q35-role-transport-final-focused-20261125.log`). The non-loadable fused/tree Haiku cross-build passed (driver SHA-256 `a79946d2c5cb90d456b1599e65f36bf0d49a873a450c702bafffacbeb1bdc7ee`; `/private/tmp/q35-role-transport-build-20261125.log`). The updated target suite runs in session 50704 (`/private/tmp/q35-role-transport-final-target-20261125.log`); prior 60772 exited 0 but overlapped edits. The receipt and post-lease proofs are scope-supplied simulations: no real controller, physical writer exclusion, parent graph restoration, role-specific owner retirement or successful live recovery exists yet. No card operation, model output or throughput was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fresh-session core-local fleet sequence, offline (2026-11-25):** the actual shared-role binding now exposes a single-use `RestoreFabricCoreFleet` that runs the retained owner against the exact fresh session and its ticket-checked adapter. It stages each pending core's saved restore shims, prepares its handoff, records and issues the release, waits for completion, records and issues the hold, marks local RAM restored, restores the handoff, and finally restores/audits fleet images and reset controls. Already auto-restored and uncaptured cores are not re-released. An uncertain step retains the sequence and cannot be replayed. ASan/UBSan simulation exercised a mixed already-restored/pending fleet, timeout, uncertain release/hold, ticket loss after release, and a complete 120-pending-core restoration of saved RAM/images/reset state (`/private/tmp/q35-fabric-core-sequence-final-focused-20261125.log`; ticket-loss case passed separately). The final fused/tree Haiku cross-build passed and rejects loading (driver SHA-256 `d74c6e32d420750609c85164c8c5fbd848ef663e9e336e073065606c281d83bc`; `/private/tmp/q35-fabric-core-sequence-final-build-20261125.log`). Target suite 60772 and the actual binding admission regression 6885 remain live; 60772 overlaps later changes. This sequence still has no real caller or physical writer-exclusion scope; scope callback internals, fresh transport close, parent graph restoration and owner retirement remain unfinished. No physical operation, no-reboot recovery, valid model output or decode rate was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fresh-session role handoff, offline (2026-11-25):** the fabric role adapter no longer uses `ReadCoreMemory` for restore-handoff observations: a newly allocated recovery context has no graph-memory owner, so that path always refused the read. Its guarded selector reads the three fixed handoff words through the already-selected fresh panel, twice with route checks, and publishes the result only after matching reads. Restore-handoff writes/readback, restore completion NoC/reset samples, and the one-shot restore release/hold calls also use the sticky ticket check; the existing owner still records an attempted write or release before issuing it. ASan/UBSan tested the actual fleet adapter with graph-memory reads deliberately forbidden, and injected ticket loss at all 2,320 read and 2,246 write boundaries; pre/post reset-call revocation and ordinary snapshot fleet tests passed (`/private/tmp/q35-fresh-role-handoff-focused-20261125.log`). The fused/tree Haiku cross-build passed and rejects loading (driver SHA-256 `0b7d95a8cbdf5d630068228e1f5a82aa22d3fea2d0b93047b64c5d581881bfbb`; `/private/tmp/q35-fresh-role-handoff-build-20261125.log`). Target suite 60772 remains live and overlaps these changes. Scope callback internals, physical writer exclusion, the actual fresh role controller, role/graph retirement and live recovery remain unfinished; the new adapter is not a physical safety proof. No card operation, valid output or throughput was demonstrated. Continue the rewrite and recovery, then benchmark and assistant integration.

> **Guarded retained image reads, offline (2026-11-25):** the actual role-view `Matches` and `CopyWords` loops now consult a recovery guard before and after each word, while retaining the existing 64-word route checks. The fleet route guard and running-image guard propagate the same sticky ticket; a failed post-read check does not publish that word. ASan/UBSan simulated both operations across 130 words, interrupting every pre/post word boundary; an actual fleet-adapter/view integration test stopped on all 672 route, TLB, NoC and image-read authority boundaries (`/private/tmp/q35-guarded-role-image-focused-20261125.log`). Ordinary view and snapshot fleet regressions passed. The fused/tree Haiku cross-build passed and explicitly refuses loading (driver SHA-256 `247e1472ea7c4fb89459b69494ed3b38e6c6088da18d7a111ea8a39a199b0f1f`; `/private/tmp/q35-guarded-role-image-build-20261125.log`). Target suite 60772 (`/private/tmp/q35-guarded-held-fleet-target-20261125.log`) remains live but overlaps these edits; after it completes, add the image test to that suite and rerun against a fixed source. Scope callbacks may still access hardware without a per-access ticket check, and physical writer exclusion, real fresh-session scope, role/graph restoration and retirement remain incomplete. No card operation, no-reboot recovery, valid output or throughput was demonstrated. Continue the rewrite and recovery, then benchmark and assistant integration.

> **Guarded held-fleet recovery audit, offline (2026-11-25):** the fabric recovery adapter now uses its sticky ticket/scope check for TLB and NoC route checks, selected-clock sampling, and the held-fleet NoC/reset reads, including the reset samples in default-boot routing. It checks around the CPU-only panel mapping call. Simulated actual fleet IO stopped after each of 526 injected authority-loss points; focused guarded setup and ordinary/snapshot fleet regressions passed (`/private/tmp/q35-guarded-held-fleet-focused-20261125.log`). The fused/tree Haiku cross-build passed and explicitly rejects loading (driver SHA-256 `85c19750876a7b3e1d84129297b683a8e80cf0c6c8317dca0e4998626e2265d0`; `/private/tmp/q35-guarded-held-fleet-build-20261125.log`). The prior target suite 39506 exited 0 but overlapped earlier source changes; the updated suite is session 60772 (`/private/tmp/q35-guarded-held-fleet-target-20261125.log`) and includes the guarded host-page and role tests. Scope callbacks may themselves access hardware; bounded image-copy loops still perform up to 64 reads between checks. Guard those accesses, supply an actual writer-exclusion scope and connect restoration and retirement before any live recovery. No card operation, no-reboot recovery, model output or throughput was demonstrated. Continue the rewrite and recovery, then benchmark and assistant integration.

> **Guarded recovery role selection, offline (2026-11-25):** the actual fabric role-conversion adapter now selects a worker through a sticky ticket/scope guard around each TLB read and write instead of the unguarded `SelectRuntimeCore`. A lost check suppresses subsequent selection accesses, preserves the old host `runtimeCore`, poisons the conversion, and retains the one-shot recovery state; a dropped TLB write is detected before selecting the second route. ASan/UBSan checked all 120 routes, all 26 guard boundaries, a dropped write, and the real fleet adapter with a simulated scope (`/private/tmp/q35-guarded-role-select-checked-focused-20261125.log`). Ordinary and snapshot fleet-adapter regressions passed. The fused/tree Haiku cross-build passed with the adjusted stack-audit matcher; its driver SHA-256 is `56ab6030c7842b620f892177e1648714f1ed686998f2ae63e039fee4d4f57ed9` (`/private/tmp/q35-guarded-role-select-checked-build-20261125.log`), and it explicitly rejects loading. The previous reload suite 34197 and reload suite 86679 exited 0; target suite 39506 still runs but overlaps these changes. The selector guards only route selection: other role MMIO, live writer exclusion, the actual fresh recovery scope, role/graph restoration and retirement remain unfinished. No physical card operation, no-reboot recovery, valid model output or decode rate was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Guarded fresh host-page preparation, offline (2026-11-25):** the non-loadable fabric session now runs the actual CPU-only transfer-page allocation, physical-map query, cache setup and pattern checks under the retained ticket and scope. If the check is lost immediately after a successful allocation, the result records the allocation and the fresh context quarantines it; no page release or device DMA is attempted. ASan/UBSan exercised all 8,202 check boundaries, including post-allocation loss, and the complete guarded setup runner passed (`/private/tmp/q35-guarded-host-page-focused-20261125.log`). The non-loadable fused/tree Haiku cross-build passed (driver SHA-256 `84c71c901bf35e1af09cf7edadc896da5e1d1cd7b41f6866acbfb23f77cd4237`; `/private/tmp/q35-guarded-host-page-build-20261125.log`). The updated reload suite is running in session 34197 (`/private/tmp/q35-guarded-host-page-reload-20261125.log`); earlier target 39506 and reload 86679 overlap these edits. The actual recovery scope still must establish physical writer exclusion and safe owner retirement, and role/graph restoration remains unconnected. No card access, no-reboot recovery, valid output or decode throughput was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Guarded fresh PCI close, offline (2026-11-25):** after the fresh scratch transfer, guarded lease close and post-transfer audits, the non-loadable fabric session now returns PCI to the saved layout through a sticky ticket/scope adapter. It checks the baseline and lease restoration ledger, then uses the actual guarded area-disposal routine for CPU mappings without performing hidden MMIO cleanup; old and fresh host buffers and scope-protected areas stay owned. Lost authority, an aliased/protected area, incomplete lease or partial unmap stops the one-shot close and retains the session. On SG2042 both guarded setup and close now issue root command writes as zero-status dwords, preserving W1C status bits. ASan/UBSan exercised every close check using both simulated unmaps and the actual disposal code over simulated areas, plus session-level guard-loss, pending-lease, protected-area and no-replay cases. The guarded-setup runner passed (`/private/tmp/q35-guarded-pci-close-final-focused-20261125.log`); the fused/tree Haiku cross-build passed (driver SHA-256 `0aa81a31d2c2e3963820fde2640f20dbb7d534872886dbfeef74c9157cccde63`; `/private/tmp/q35-guarded-fresh-pci-close-final-build-20261125.log`). Target suite 48576 exited 0 but overlapped earlier edits; final-source target and reload suites run in sessions 39506 and 86679 (`/private/tmp/q35-guarded-pci-close-final-target-20261125.log`, `/private/tmp/q35-guarded-pci-close-final-reload-20261125.log`). The scope remains synthetic: physical writer exclusion, role restoration, graph retirement and a complete no-reboot recovery are not established. No card operation, output or throughput was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Guarded fresh device baseline, offline (2026-11-25):** the fabric recovery session now executes the actual ARC scratch/telemetry, held Tensix, read-only DRAM routes, compute NoC, host-path and DMA audit probes through one sticky retained-ticket and metadata-scope adapter. Checks wrap their individual PCI, NoC and TLB accesses; losing authority suppresses later access, invalidates restoration claims and retains the session. An ASan/UBSan register model passed all 6,996 ticket-loss boundaries across the complete real probe chain, refused nonmatching node, operating mode, DRAM writes and target coordinates without IO, and confirmed no DRAM payload access. Fresh-session ordering, guarded host-audit and guarded PCI-begin regressions also passed. The non-loadable fused/tree Haiku cross-build passed (driver SHA-256 `918552be4411b82ad3d693f561276dffecfd3da277bbc010ebffde780a48fed5`; `/private/tmp/q35-guarded-baseline-build-20261125.log`). The prior reload suite 34688 exited 0 but overlaps these edits; the updated reload suite is session 57372 (`/private/tmp/q35-guarded-baseline-reload-20261125.log`). The focused guarded-setup runner exited 0 (`/private/tmp/q35-guarded-baseline-focused-20261125.log`); target suite 48576 overlaps these edits. Host-page preparation and PCI close still require recovery-safe ownership handling, and the physical writer-exclusion scope and role/graph retirement are unfinished. No card operation, no-reboot recovery, output or throughput was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Guarded fresh PCI setup, offline (2026-11-25):** the non-loadable fabric recovery session now runs the real Blackhole PCI/MMIO begin transaction through a sticky retained-ticket and scope check around each PCI config or node-ID access. The actual `PioneerSessionIO::Map` creates virtual mappings without register accesses; it is checked before and after as one allocation operation, and any partial map remains attached to the retained context. The real transaction passed ASan/UBSan simulation with revocation at all 126 check points, including a partial-map failure, and the fresh-session ordering test passed. The fused resident/tree Haiku cross-build passed (driver SHA-256 `bc44b129554e88dfa69700897da7977b8857b39f1bf483a2ed04e665f9220461`; `/private/tmp/q35-guarded-fresh-mmio-build-20261125.log`). The prior reload suite 99333 exited 0 but overlaps these edits; the updated reload suite runs in session 34688 (`/private/tmp/q35-guarded-fresh-mmio-reload-20261125.log`). Target suite 48576 also overlaps these edits. The prior ARC, Tensix, DRAM and NoC baseline probes, host-page setup and PCI close remain multi-access operations requiring further guarding. There is no real physical writer-exclusion scope or complete role and graph retirement. No card operation, no-reboot recovery, valid model output or decode throughput was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fused recurrent projection schedule, offline (2026-11-25):** the non-loadable resident rewrite has an opt-in `PIONEER_QWEN35_FUSED_RECURRENCE_COMPILE_ONLY=1` schedule that executes recurrent QKV, alpha and beta in one fleet step. The core-limited scheduler assigns 116 cores to QKV and two to each small projection; each is still its original full-input Tensix projection with independent, nonoverlapping output and weight ranges. The graph recorder and model-authority prediction now support this single step, reducing the paired decode/prompt schedules from 524/521 to 500/497 steps. Simulated full-graph coverage shows every projection step using 64–120 cores, with all 120 cores receiving work; these are scheduler counts, not measured utilization. ASan/UBSan checks cover every core budget 1–120, exact per-row coverage for all 24 recurrent layers, overlapping-output rejection, retained recorder failures, three positions versus sequential metadata, and dynamic token patches for all 120 cores and 500 steps. The offline fused RV32/Haiku fabric/tree cross-build passed (driver SHA-256 `225abd9bd3e3d462d2b3db7ebf1755086331ce64ac8dba57d42a3d8928390a45`; `/private/tmp/q35-fused-recurrence-final-build-20261125.log`); host/device graph-image marker mismatch tests rejected both mixed configurations. The final focused suite passed (`/private/tmp/q35-fused-recurrence-final-tests-20261125.log`); final-source target and reload suites run in sessions 48576 and 99333 (`/private/tmp/q35-fused-recurrence-final-target-20261125.log`, `/private/tmp/q35-fused-recurrence-final-reload-20261125.log`). Earlier suites 22579 and 73782 overlap source edits. The ordinary paired non-loadable control cross-build also passed (SHA-256 `8d5c05d8e0df1074c62d0db866b902bf2a1d1a5fc23f80362ac6dce2186c10bd`; `/private/tmp/q35-fused-recurrence-control-build-20261125.log`). This is not a measured speedup, a hardware output, a physical release/ownership proof or no-reboot recovery; the fused path remains non-loadable. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Pipelined activation reads across the model schedule, offline (2026-11-25):** an ASan/UBSan graph-level test now builds the pinned Qwen3.5 geometry with a simulated layout, records every worker invocation and checks each pipelined read range against the independent RowSpace resolver. Both ordinary and paired schedules pass; each covers 23,320 active projection invocations across all 120 workers, with every active invocation issuing two reads before retirement. In the paired schedule, projection steps use 4–120 workers and 24 of 225 projection steps use at most eight; this is a structural observation, not a hardware-utilization or timing measurement. Run `sh tools/pioneer/tests/run_pioneer_qwen35_activation_pipeline_tests.sh` for the pipeline and both graph variants. The final-source reload suite 19732 exited 0 (`/private/tmp/q35-activation-pipeline-reload-20261125.log`); target suite 62711 overlaps previous code edits and remains running (`/private/tmp/q35-guarded-host-audits-target-20261125.log`). No physical access, correct model output or throughput result was produced by these tests. The resident path and no-reboot recovery remain unfinished; continue only the rewrite and recovery, then benchmark and assistant integration.

> **Pipelined separate-role activation reads, offline (2026-11-25):** the shared reader now walks its validated activation row slice across bank and 16 KiB transfer boundaries, issuing up to two NoC reads before retiring the oldest. It validates the full slice and routes before the first request; any failed or uncertain pipeline operation faults the role without replaying the transfer. The legacy single-worker path retains its existing reader. ASan/UBSan tests cover exact partial-fragment and long-fragment ranges, two outstanding requests, all operation failures and invalid preflight; a register-level simulation composes the scheduler with the actual NoC pipeline. The fixed-address RV32 reader/writer images build without runtime imports (reader SHA-256 `712f669ab2f8c463a0c0fe88fb4649a9483206bddf91657271f216adaf611d3e`; `/private/tmp/q35-activation-pipeline-roles2-20261125.log`), and the non-loadable fabric/tree Haiku driver cross-build passed (SHA-256 `9af2d2c2613b5460301e804f95919b8b2aa234649cbd3389f937656c9a5ac2e6`; `/private/tmp/q35-activation-pipeline-build2-20261125.log`). The initial RV32 build failed on a generated `memset`; initialization was corrected and both builds repeated successfully. The Q4_K 120-worker numerical simulation and the shared-role program regression passed. The earlier updated reload suite 31651 exited 0 but overlaps these edits; target suite 62711 overlaps these edits and remains running. The updated reload suite runs in session 19732 (`/private/tmp/q35-activation-pipeline-reload-20261125.log`). No hardware access, throughput change or 100 tokens/sec claim was established. The resident service still lacks a physical ownership scope, qualified recovery and full device execution. Continue the rewrite and recovery, then benchmark and assistant integration.

> **Guarded host-path and DMA audits, offline (2026-11-25):** the non-loadable fresh fabric session now invokes the actual host-path and firmware-DMA audit helpers through a sticky per-access ticket and scope adapter. Lost authority stops subsequent PCI, MMIO and TLB operations and invalidates restoration claims while retaining the fresh session. ASan/UBSan exercised all 4,251 guard boundaries with simulated hardware; the composed fresh-session ordering and retention test passed. The non-loadable Haiku fabric/tree driver cross-build passed (SHA-256 `1145f353846e6aca97d7b9e28ce0ce512da0ed6c4b9ba0e8ee35876147cb81f9`; `/private/tmp/q35-guarded-host-audits-build-20261125.log`). The prior reload and target suites exited 0; updated suites are running in sessions 31651 and 62711 (`/private/tmp/q35-guarded-host-audits-reload-20261125.log`, `/private/tmp/q35-guarded-host-audits-target-20261125.log`). An initial build tag was rejected by the existing allowlist before compilation; the admitted non-loadable tag was used for the successful build. MMIO mapping, earlier ARC/Tensix/DRAM/NoC baseline probes, host-page preparation and PCI close still contain unguarded multi-access operations. Real ownership scope, physical writer exclusion, role restoration and owner retirement remain unfinished. No card access, no-reboot recovery, model output or throughput was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Guarded resident recovery setup, offline (2026-11-25):** the non-loadable fabric session now checks its retained ticket and scope around each access made by the actual idle-baseline and resident-lease-begin helpers. A lost check is sticky, stops later accesses and retains the session and recovery state. ASan/UBSan simulations exercised every check boundary of idle, lease begin and lease end, plus composed fresh-session failure cases and the existing guarded page transfer. The non-loadable fabric/tree Haiku cross-build passed (driver SHA-256 `ad388640ccfc6baf93a2b030012f7fa7522a2b5d76879c27159db82089a8a0a7`; `/private/tmp/q35-guarded-role-setup-build-20261125.log`). The preceding reload suite exited 0; the updated suite is running in session 15307 (`/private/tmp/q35-guarded-role-setup-reload-20261125.log`). These are simulations, not physical writer exclusion. MMIO mapping, AfterNodeId, host-page preparation and PCI close still contain unguarded multi-access operations; the real ownership scope, full role restoration and owner retirement remain unfinished. No card access, no-reboot recovery, model output or decode throughput was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fresh session for retained resident roles, offline (2026-11-25):** the non-loadable fresh recovery session now has a distinct fabric role purpose that pins the exact retained role binding and graph owner without requiring the diagnostic scratch owner. It requires the controller's same-ticket old-role-view disposal record; the record is published only after disposal and a final guard check, and revoked if that check fails. Fresh role views and conversion now require a ready role-purpose session with the same ticket. The role-restoration receipt is an intermediate scope-supplied result and releases no owner or DMA buffer. ASan/UBSan simulations covered role/graph identity changes at every setup boundary, absent disposition, missing or changed owners, rejected scope and ticket loss, as well as controller flag rollback and the actual binding with simulated resources. The non-loadable fabric/tree Haiku cross-build passed (driver SHA-256 `c63c33e4e3612f9ceff2bab17900134973ed39a329d9cd24a186c63b2974d410`; `/private/tmp/q35-fresh-resident-session-build-20261125.log`). Target suite 84877 overlaps these edits; focused tests were run separately. The updated reload suite runs in session 47242 (`/private/tmp/q35-fresh-resident-session-reload-20261125.log`). The role session has no real controller or physical ownership scope, its setup and PCI close still contain unguarded multi-access operations, and no full role restoration or owner retirement is connected. No card access, no-reboot recovery, model output or throughput was demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Mixed auto/core-local fabric recovery, offline (2026-11-25):** the resident role-fleet owner can now transition an interrupted auto-restore when some captured cores were already restored or cancelled. Each such core is revalidated against its retained RAM snapshot and separately owned parent handoff; pending captured cores continue through the existing core-local shim path, and retirement rechecks both kinds. The real binding exposes which cores are already restored only while the exact fresh session remains usable. ASan/UBSan simulations covered a restored or cancelled core alongside a pending core through full role-state retirement, loss of the parent-handoff proof, corrupted already-restored RAM, and all 120 cores alternating restored/cancelled through simulated image and reset-control retirement. The old non-fabric role-owner regression passed. The non-loadable fabric/tree Haiku cross-build passed (driver SHA-256 `072481be4794bf4f1429202162e74a87a14ad1199c2487c1125522df607a18a3`; `/private/tmp/q35-fabric-partial-auto-final-build-20261125.log`). The previous reload suite 69457 reached its final PASS marker but its process handle was no longer available for exit status. The updated target suite 84877 (`/private/tmp/q35-fabric-partial-auto-target-20261125.log`) began before the final test-only 120-core case; that case passed independently. These are simulations with supplied IO proofs, not live writer exclusion or physical restoration. Fresh role-session authority, graph-owner retirement, no-reboot recovery, model output and decode speed remain unverified. No card access occurred. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Interrupted resident auto-restore to core-local recovery, offline (2026-11-25):** the real role-fleet owner can now make a one-shot transition from interrupted auto-restore mode to its core-local recovery sequence after a fabric hold. It refuses recorded auto-restores/cancellations or prior core-recovery work, and requires the supplied IO scope to bind the retained ticket and parent handoff, all held routes, saved-copy identities, reset controls and untouched uncaptured cores. A failed audit retains auto mode and cannot be replayed. The actual shared-role binding requires the exact fresh session IO and fresh views, and poisons admission if authority is lost after conversion; its concrete physical scope still denies the operation. ASan/UBSan simulated a complete single-captured-core conversion, core-local RAM/handoff/image restoration and original-state verification; it also checked a 120-captured-core conversion and staging of core 119, and loss of each conversion check, altered copies/reset controls, missing uncaptured-core proof and already-completed auto restore. This is not a 120-core end-to-end restore or physical evidence. The existing role-owner regression passed. The non-loadable fabric/tree Haiku cross-build passed (driver SHA-256 `a5c9031aa586f91d41af5d9a7dd7b9fb5109c285e43db42b14398de58e2ca849`; `/private/tmp/q35-fabric-auto-role-final-build-20261125.log`). The prior reload run 35538 reached its final PASS marker but its process handle was gone, so exit status was not observed; the updated reload suite runs in session 69457 (`/private/tmp/q35-fabric-auto-role-reload-20261125.log`). Target suite 50906 overlaps these edits. No card access occurred. Fresh role-session ownership, real writer exclusion, partially completed auto-restore cases, full graph-owner retirement, no-reboot recovery and model output remain unfinished. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fresh resident role views, offline (2026-11-25):** the retained role-view owner and actual shared-role binding now have separate guarded, one-shot fresh-map and fresh-close operations using the exact pinned BAR windows after old role views were removed. The fresh session, PCI reservation, fabric metadata and caller-supplied area-exclusion/ownership checks are required; partial maps or closes remain retained, ordinary close/reopen cannot bypass the one-shot, and saved role snapshots remain allocated. Prior unconfirmed image-write evidence remains sticky across remapping. ASan/UBSan simulations exercised every guard boundary, map failure, null view, duplicate/protected area, close failure, unconfirmed write and the actual role binding with a simulated fresh session. The non-loadable fabric/tree Haiku cross-build passed (driver SHA-256 `5629bf78e644d6740736cd0daf492e0147674b5488f4035d472bb36a2f424b43`; `/private/tmp/q35-fabric-fresh-role-final-build-20261125.log`). The prior controller reload suite 67115 exited 0 with final PASS output; target suite 50906 overlaps these edits. The updated reload suite runs in session 35538 (`/private/tmp/q35-fabric-fresh-role-reload-20261125.log`). Additional fresh-close unmap and alias failure cases were added after the updated suite started and passed separately. The fresh-view API is only type-checked in the non-loadable driver; no real ownership scope/controller calls it, and no role RAM/image restoration, physical writer exclusion, no-reboot recovery or model output has been established. No card access occurred. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fabric controller retains and disconnects role views, offline (2026-11-25):** the non-loadable fabric controller now checks role-view area IDs for duplicates and overlap against all old session MMIO and retained host-buffer areas before deleting any old session mapping. After guarded PCI idle, audit-object release and the bounded PCIe health samples, it invokes the actual role-binding cleanup under the same host scope, context, guard and ticket; the role owner, its code/RAM snapshots, PCI reservation and cold state remain retained. Failures stop the one-shot path. ASan/UBSan simulations exercised the actual controller plus host scope with simulated role operations, the real binding plus simulated scope, duplicate/alias checks, unmap failures and ticket loss. A non-loadable fabric/tree Haiku cross-build passed (driver SHA-256 `3a1e539bfd7c49f413b15ed86e7ef866a20ac8927b40634b5c6124bdd93e961e`; `/private/tmp/q35-fabric-role-controller-build-20261125.log`). Prior reload suite 24845 and target suite 25553 exited 0 with final PASS evidence but overlapped later edits; fresh reload and target suites run in sessions 67115 and 50906 (`/private/tmp/q35-fabric-role-controller-reload-20261125.log`, `/private/tmp/q35-fabric-role-controller-target-20261125.log`). A final test-only alias-check revocation case was added after these suites started and passed separately. No card operation occurred. The controller still stops with recovery pending: fresh role mappings, saved role-state restoration, writer exclusion and graph-owner retirement are not implemented or physically qualified. There is no no-reboot recovery, rewrite output or decode-rate result. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Retain resident role snapshots while retiring old views, offline (2026-11-25):** the actual role-view owner now supports a fabric-only, one-shot guarded removal of its CPU mappings. It rejects duplicate or protected area IDs before any unmap, stops on a lost check or unmap failure, and denies ordinary close/reopen after an attempted fabric removal. The real shared-role binding checks retained fabric metadata and the host-buffer area IDs, keeps the code and RAM snapshot allocations attached, and refuses ordinary owner destruction after any attempted fabric close. ASan/UBSan tests covered every check boundary, each unmap failure, aliases and the actual binding with a simulated proof; the existing ordinary role-view regression also passed. The non-loadable fabric/tree Haiku cross-build passed (driver SHA-256 `1db5441b3492b5e59f3971f9c8c1062da43e61929be6c5dd05d44b7d46d74529`; `/private/tmp/q35-fabric-role-views-build-20261125.log`). The reload regression is running in session 24845 (`/private/tmp/q35-fabric-role-views-reload-20261125.log`); the earlier target suite 25553 overlaps later source changes. This method is compile-witness only and is not invoked by the recovery controller: the controller must first check role-view IDs against all old session areas before removing either owner, and a fresh role mapping, guarded role-state restoration and physical ownership proof remain missing. No card operation, no-reboot recovery, model output or throughput has been demonstrated. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Pioneer reachable after power interruption (2026-11-25):** strict SSH with the saved Haiku host pin and identity now reaches Haiku hrev99999 at `10.0.0.247`; the Linux pin correctly rejects that different host key. A read-only process listing showed no 27B, 4B, or diagnostic process. The stable driver CPU-only metadata reported `driver55 tag2026102100010012 generation4 quiesced0 cold0 active_owner0 open_count1 guard1`; the rewrite exclusive lock was absent. Installed driver and guard hashes matched `041fef189829c58791a7e4a86e2b15b182fa1a6c9cc9f03a91037ba15b353403` and `adbc86495803654471b83330ea8f2591f0433f8d71e083d6e9f790685bc985a4`. The 4B and 27B model files retained their expected ownership, permissions and sizes; this check did not rehash their contents. No card access, relay operation, reboot or inference occurred. Recheck process and driver state immediately before any eventual card access; the resident rewrite and recoverable lifecycle remain unfinished. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Guarded fabric scratch transfers, offline (2026-11-25 UTC):** the non-loadable fresh fabric recovery path checks its actual session ticket and a separate metadata scope around individual scratch-page PCI, NoC, L1, host-page and mapping accesses. A revoked check is sticky, preserves uncertain DMA and bank ownership, and prevents subsequent underlying accesses; the existing ASIC-reset witness keeps its separate path. Simulations under ASan/UBSan exercised a full 680-page restore, ticket and scope revocation within a page, and page read/write revocations sampled throughout plus immediately before and after every PCI command write and NoC doorbell. The non-loadable fabric/tree Haiku cross-build passed (driver SHA-256 `b8ba7d287319579ad978dfcfde36fb2c84fede307ff5d3ba05508f33f0e66a0c`; `/private/tmp/q35-guarded-ticket-page-build-20261125.log`). The earlier target suite 2842 is not a pass: despite the process handle reporting exit 0, its log ends with a shell parse error because its script was edited while it ran. A replacement target suite is running in session 25553 (`/private/tmp/q35-guarded-page-target-20261125.log`); it started before the final ticket-callback changes, so the focused tests and final build are the evidence for those changes. No card was accessed. The real ownership scope, guarded fresh setup and PCI close, role-owner retirement and physical writer exclusion remain unfinished; no hardware recovery, rewrite output or throughput has been verified. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Guarded fabric lease close, offline (2026-11-25 UTC):** the non-loadable fresh fabric session now wraps the real resident lease-close helper with sticky ticket and metadata admission checks around each PCI, NoC, L1, reset and TLB access. On revocation it makes no further underlying accesses, marks recovery required and invalidates any bookkeeping restoration claims. A simulated transient revocation at every check across a full L1, NIU and TLB close passed under ASan/UBSan; the composed fresh-session test covered lease-admission failures and retention. The non-loadable fabric/tree Haiku cross-build passed (driver SHA-256 `244534759cfc903a26dc9067f5010dd4d2c3b75b04a63d1de3e00077593e1013`; log `/private/tmp/q35-guarded-lease-build-20261125.log`). The target suite started before these changes and thus overlaps them; the new focused tests passed separately. Scope admission remains synthetic and is not physical writer exclusion; fresh mapping setup, page transfers, and PCI close still require guarded operations, and resident graph/role retirement is unresolved. The hardware path stays disabled; no model output, no-reboot recovery or decode speed has been established. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Guarded fresh-session audit, offline (2026-11-25 UTC):** the non-loadable fabric scratch-recovery session now uses the existing guarded mapping, firmware, fleet, L2, host-DMA, root-AER and mapping-close routines after transfers. A metadata-only scope callback and recovery ticket are checked around individual audit accesses, with sticky revocation; an uncertain result retains the audit mapping and owners. ASan/UBSan session simulations exercised each callback and guard-loss boundary and each audit phase; separate actual guarded-mapping simulations passed. The non-loadable fabric/tree Haiku driver cross-build passed (SHA-256 `0f829edc6a43668b520ced9b77d4b29261c9ac3815d5301237536d612fde2c33`, log `/private/tmp/q35-fresh-guard-build-20261125.log`). The prior reload regression exited 0; the updated target suite is running in session `2842` (`/private/tmp/q35-fresh-guard-target-20261125.log`). The scope is still synthetic and the lease close, transfer, mapping setup and PCI close are not yet guarded at each hardware access. Physical writer exclusion and the retained role-owner retirement remain unresolved, so no hardware recovery or model run is authorized by this evidence. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Bounded idle-PCIe evidence, offline (2026-11-25 UTC):** after guarded fabric cleanup and PCI idle, the non-loadable controller now samples the saved PCI layout, both PCIe Device Status registers and negotiated link ends, mandatory root AER and optional endpoint AER three times. It checks ticket/owner around every config read, rejects link training, invalid/unstable speed or width, reported Device Status errors, nonzero AER, missing root AER and malformed capability lists, and never clears error bits. When supported, active-link reporting is required; absence of endpoint AER is accepted only when its extended-capability list is valid. Only after all samples pass does it record the fabric PCIe-health bit, allowing the metadata proof for fresh scratch admission to become complete; this is point-in-time evidence, not ongoing hardware or firmware exclusion, and no live fresh-session scope or controller exists. The actual audit's ASan/UBSan simulation covered every ticket-loss boundary in permanent/transient modes, unchanged config writes, simulated `0x8081` link status at both ends, errors appearing on the final sample, link mismatch/training, reporting-capability handling, optional/malformed endpoint AER and missing root AER. The real fabric host-scope/transaction/controller simulation set the bit only on success and removed it if the guard was lost before or just after recording; the final added host case passed separately. The Linux PCI register definitions informed the link masks: https://github.com/torvalds/linux/blob/master/include/uapi/linux/pci_regs.h. The non-loadable fabric/tree Haiku cross-build passed (driver SHA-256 `c7ef0fde789bd686099b7fa27f71ee686c5cfa4a3b4e43b6695645805448c58c`; stack estimates are not whole-program proofs). The prior fresh-recovery target suite `19697` exited 0 after this source changed and is overlapping evidence; the reload suite `75822` (`/private/tmp/q35-pcie-idle-evidence-reload-20261125.log`) began before a final test-only host case, which passed independently. No card was accessed. Physical PCIe health, writer exclusion, no-reboot recovery, model output and decode speed remain unverified. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fabric proof carried through fresh scratch recovery, offline (2026-11-25 UTC):** the non-loadable fresh transfer session, modified-scratch coordinator and qualification-owner retirement now accept a separate Tensix-fabric proof without claiming an ASIC reset. Admission requires the exact retained ticket, guarded PCI-idle and audit-object cleanup, completed old CPU-MMIO removal, retained old DMA buffers and PCI reservation, and a fabric proof including independently established PCIe health. The current fabric transaction does not set that PCIe-health bit, and no physical scope or controller invokes the new coordinator; existing multi-access transfer/close operations still need guard and hardware-ownership qualification. Simulated actual scratch restoration used the real bank and transfer code to restore and reread all 680 pages under a fabricated complete fabric proof, rejecting missing PCIe health and wrong tickets. Separate ASan/UBSan tests exercised the real fresh-session/coordinator composition with simulated transfers, all coordinator failure stages, both proof types, qualification-owner retirement, and loss of fabric evidence. Non-loadable fabric/tree and non-fabric Haiku builds passed (driver SHA-256 `0006a6d902995f9d89b4cb27cc9d8b6d2e6714be5b503c68b843bd618bf1b02b` and `83a78f00991fabbafba4fcdfe4cfa86f12a3307756d55ca2ce01cb98ac935808`); stack estimates are not whole-program proofs. The prior old-MMIO reload suite exited 0 (`/private/tmp/q35-fabric-old-mmio-reload-20261125.log`); the updated rewrite target suite is running in session `19697` (`/private/tmp/q35-fabric-fresh-target-20261125.log`) and uses the existing user-owned whitespace modification in its compile probe. No hardware was accessed. Physical no-reboot recovery, model output and decode speed remain unverified. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Retire old CPU MMIO and closed audit objects, offline (2026-11-25 UTC):** after the retained fabric controller reaches its guarded PCI-idle step, it now attempts one-shot deletion of the old session's CPU MMIO areas, validating the ticket and owner before and after each deletion. It refuses aliases with the retained host DMA buffers and leaves those buffers, role-owner mappings, bank claims and scratch snapshots allocated. The ordinary ASIC disposal path refuses to run after this distinct fabric cleanup starts. Once MMIO cleanup completes, the controller verifies the ARC owner is retired and its audit mapping closed, then deletes those inert audit objects under the same ticket; losses between deletions remain quarantined and are not retried. Neither partial cleanup sets the complete-old-mappings proof or clears cold state. Actual session-area deletion tests passed under ASan/UBSan with every ticket-loss boundary, each deletion failure, duplicate/host-buffer aliases and preserved DMA pages. The real host-scope and fabric transaction/controller tests passed with simulated PCI and deletion, including guard loss while deleting each audit object; the actual ioctl wrapper passed. The prior PCI-idle reload suite exited 0 (`/private/tmp/q35-fabric-pci-idle-reload-final-20261125.log`); the updated reload suite is running in session `22836` (`/private/tmp/q35-fabric-old-mmio-reload-20261125.log`), and earlier target suite `53830` overlapped source changes. Non-loadable fabric/tree and non-fabric resident Haiku builds passed (driver SHA-256 `e95a88c16a6a5ef11c3171f654a706954a3efd53b339d7f255d6eafab7cd416f` and `ed81882616e8037d1c2b645cfd95017879d02c15236224fe2edbc4c423a3db8c`); stack estimates are not whole-program proofs. No hardware was accessed. Fresh scratch restoration, role mappings, host-buffer retirement, PCIe proof, physical no-reboot recovery, model output and decode speed remain unverified. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Guarded PCI idle after fabric audit, offline (2026-11-25 UTC):** the non-loadable retained fabric controller now attempts the original session's fixed idle PCI layout after the fabric, firmware, AER and host-DMA audits and audit-mapping close. Its guard checks the same ticket around every config access, skips already-correct values, immediately reads back each changed write, and suppresses later accesses after a lost ticket or mismatched readback. An attempted or uncertain transition keeps the mapping object, original owner, snapshots, reservation and cold state and cannot be replayed; even a successful PCI-idle transition remains incomplete recovery. ASan/UBSan PCI simulations passed every injected ticket-loss point, dropped changed writes, invalid saved layout and W1C status preservation. Controller and real host-scope/transaction tests passed with simulated PCI completion; the actual request wrapper passed separately. The first reload suite failed on a stale request-test expectation, which was corrected; the final reload suite is running in session `56879` (`/private/tmp/q35-fabric-pci-idle-reload-final-20261125.log`). An initial Haiku build failed its stack checker because the compiler inlined a graph metadata frame; a noinline boundary made the frame measurable, its focused test passed, and the non-loadable resident/tree/fabric-guard cross-build then passed (driver SHA-256 `cc03f9dd3e15bec9af43e98b3f8689b21fa949594e0b07dfab4719d3bd77822c`; stack estimates are not whole-program proofs). Earlier suites `62759`, `53830` and `15841` overlapped source edits; `15841` exited 0. No physical card operation occurred. Old mappings, scratch restoration, complete fabric evidence, physical no-reboot recovery, model output and decode speed remain unverified. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Retained resident-run retirement connected, offline (2026-11-25 UTC):** the real non-loadable resident graph owner can now hand a faulted run to its existing retirement operation when the same locked session has matching recorded recovery evidence, a live v2 guard ticket, disposed session mappings, and the exact owner/reservation/cold state. The ASIC proof and Tensix-fabric proof remain distinct types; incomplete fabric evidence is rejected. On simulated success the service stays faulted for teardown, idle caches own only retired objects, and a repeat with the same evidence is idempotent. A lost ticket during retirement leaves the owner quarantined. The ordinary ASIC-reset finish path now routes to the resident owner; the fabric method has no controller caller yet, and the current fabric evidence lacks PCIe-health and old-mapping-disposal flags. Idle resident sessions and complete fabric scratch/owner restoration are still unresolved. ASan/UBSan tests of the actual owner with simulated hardware/proof passed ordinary, paired and tree-paired modes, covering wrong ticket, lost guard, mapping/owner denial, partial proof, both proof types, type mismatch, idempotence and post-retirement guard loss. The Haiku non-loadable fabric/tree and non-fabric resident snapshot builds passed (driver SHA-256 `da7305f60023bcabac211436802282450b6b29d4a2f7b220be5c7204fc931882` and `5bac729cfd3407bf1af92086f1340055191a958631d60788ba124b04c51ddc13`); stack estimates are not whole-program proofs. The preceding target suite `62759` overlapped these source changes; the updated reload suite is `15841` (`/private/tmp/q35-resident-recovery-reload-20261125.log`) and target suite is `53830` (`/private/tmp/q35-resident-recovery-target-20261125.log`). The final tree-paired test was added while the target suite ran and passed separately. No physical reset or inference occurred. The previously failing ASIC reset remains physically unqualified; no-reboot recovery, model output and decode rate are unverified. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Reuse resident per-token host objects, offline (2026-11-25 UTC):** the non-loadable resident graph owner now keeps one idle aligned transport and one idle model-authority object, reconstructing each in place before reuse. After initial setup and the first successful token, completed runs alternate between the two authority objects instead of allocating/freeing these two objects on every token. Active or retained runs are never put in the idle pool, live-authority aliases are rejected, and normal owner destruction releases its idle objects. This reduces two allocation operations per warm token in that code path; it is not a measured throughput improvement and does not eliminate per-token metadata planning. An ASan/UBSan test composes the actual owner, host transport, service and session with simulated runtime/fleet admission and simulated device output: an invalid preflight followed by three tokens reuses the same transport and alternates authority identities; a dropped submission retains both objects and refuses another run. Ordinary, paired and tree-paired cases passed; the injected admission is test-only. Existing real-owner deny/failed-close tests passed. The resident/tree/fabric-guard Haiku witness cross-build passed and rejects loading (driver SHA-256 `18617f6156151c863f4ace14c6ff7eba8b1aaf4ed2c5ff4a0c14a409a57df9a9`; stack estimates are not whole-program proofs). The preceding fabric AER reload suite exited 0 before this rewrite change (`/private/tmp/q35-fabric-aer-reload-20261125.log`). The rewrite target suite with the new test is running in session `62759` (`/private/tmp/q35-resident-cache-suite-final-20261125.log`); its compile probe has an existing user-owned whitespace modification. An initial suite invocation omitted its build-directory argument and exited before tests. No card operation occurred; startup, no-reboot recovery, physical projection, valid output and decode speed remain unverified. Continue only the Tenstorrent-pattern rewrite and recovery, then benchmark and assistant integration.

> **Root-port AER gate for fabric recovery, offline (2026-11-25 UTC):** the retained Tensix fabric transaction now reads the SG2042 root port's uncorrectable AER register three times, after fleet/host-DMA audits and firmware revalidation, and requires all samples to be clear before retiring its mapping. An earlier physical ASIC-reset attempt recorded root AER `0x00000001`, even though the newer fabric sequence had not been checked against that register. Each config read is guarded by the same retained ticket; lost authority stops subsequent reads, and errors or a malformed capability list retain the owner and cold state. The tests use the actual mapping and bounded AER walker over simulated PCI, cover every ticket-check loss, an error in the last sample, malformed capability traversal and stale-evidence invalidation; a composed host-scope test confirms a failed AER check stops before owner retirement. A clear sample is not a general PCIe-health proof and does not exclude future errors or device writers; the fabric proof's PCIe-health bit remains unset. ASan/UBSan focused tests passed, and the final non-loadable resident/tree/fabric-guard Haiku cross-build passed (driver SHA-256 `699cbbcdae61cd036d07af6078c662d2f7b4cc93292fae5f56754ac7277e6b53`; stack estimates are not a whole-program proof). The previous reload suite exited 0 before this change (`/private/tmp/q35-fabric-master-reload-20261125.log`); the updated suite is running in session `67859` (`/private/tmp/q35-fabric-aer-reload-20261125.log`). No card operation or inference occurred. Physical recovery, scratch and owner retirement, resident compute, model output and decode rate remain unverified. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Guarded fabric bus-master disable, offline (2026-11-25 UTC):** the non-loadable retained fabric controller now attempts the existing fixed PCI bus-master disable before opening its audit mapping. It checks the retained-session ticket around each PCI config access, stops further accesses after any lost check, verifies both command registers, and keeps the ticket, mapping and cold owner after a failed or uncertain transition. This handles a failed session that left bus mastering enabled; disabling it does not prove that outstanding DMA has drained. The guarded PCI model passed ASan/UBSan for every injected ticket-loss point, dropped endpoint/root writes and invalid identity; the controller test retains a failed disable without retry. The Haiku resident/tree/fabric-guard witness cross-build passed and explicitly rejects loading (driver SHA-256 `36d306dae7b712a21eb1b737df85bed9b041de7cca671a1d005c75da8d86564f`; stack estimates are not a whole-program proof). The earlier reload suite exited 0 after source editing started; the updated suite is running in session `26132` (`/private/tmp/q35-fabric-master-reload-20261125.log`). Its new guarded PCI test passed; a stronger ticket-check assertion was added while the suite ran and passed separately. The first build used the wrong build directory and failed before compilation; the correct SDK build passed. No physical card operation or inference was performed. Scratch/owner retirement, physical recovery and resident compute remain incomplete; no model output or decode rate is established. Continue the Tenstorrent-pattern rewrite and recovery, then benchmark and assistant integration.

> **Retained fabric controller connected, offline (2026-11-25 UTC):** the non-loadable snapshot witness now routes a distinct private fabric-recovery request through the real retained session, v2 ticket and host scope. It opens the fixed mapping and checks firmware/topology under per-access guard checks, then invokes the actual Tensix fabric transaction once. Failures retain the ticket, mapping and cold owner; an audited sequence still returns an incomplete-recovery result with no new generation because scratch restoration and owner retirement remain unfinished. The new ioctl is `0x61eb`, distinct from the fleet inspection and other qualification commands. ASan/UBSan tests passed for guarded mapping/firmware preparation, lost authority, dropped route writes, request admission, stale tickets, failed unlock, live or retained owners, and an injected reset-unit failure using the actual host scope, transaction and fabric owner with simulated hardware. The first cross-build exposed an include-order issue and an initial ioctl value collided with fleet inspection; both were corrected and the focused tests rerun. The final fabric-guard Haiku witness cross-build passed (driver SHA-256 `55df6110882120d0b24e30184cfd31b3eab59a87247bba8bddaa5dd972796ceb`); it rejects loading and the reported stack checks are not a whole-program proof. The preceding reload suite in session `5470` overlapped source edits; a final-source reload suite is in session `41153` (`/private/tmp/q35-fabric-controller-final2-suite-20261125.log`). No card reset or inference was performed. This does not establish physical no-reboot recovery, a projection, model output or a decode rate. Continue the rewrite and recovery, then benchmark and assistant integration.

> **Post-fabric firmware revalidation, offline (2026-11-25 UTC):** the retained Tensix-only fabric recovery transaction now rechecks firmware boot state, queue and telemetry addresses, and the pinned firmware/topology telemetry after the 120-core, L2 and DMA audits. Its guarded adapter verifies each temporary TLB write and stops device accesses on a failed write or lost ticket; only a successful recheck records the firmware-ready evidence for the same ticket. The remaining recovery proof is incomplete and the owner, mapping, reservation and cold latch remain retained. ASan/UBSan tests of the actual mapping reject changed bundle and queue identity, injected route writes and transient or permanent lost authority; the real host scope and transaction simulation rejects firmware-audit failure. The final non-loadable fabric-guard and resident/tree Haiku cross-builds passed (driver SHA-256 `25c53991ff2fddafb5cb96eb83c6d8f6896c2b63b1a222f74c7091ab5eb881df` and `bcf0fe71983a463a6364271bb226d096ee1264bdf57e0368b6a55c77fea375cb`). The reload regression is running in session `2283` (`/private/tmp/q35-fabric-firmware-reload-suite-20261125.log`); the target suite in session `36481` overlapped source edits. Read-only Haiku preflight found no 27B/inference process or exclusive lock, stable55 generation4 `cold0 active_owner0`, and the same P100A-only enumerated downstream PCI topology. No reset or inference was attempted. Fabric recovery has no live controller and is unqualified on this board; physical projection, valid output and decode speed remain unverified. Continue the Tenstorrent-pattern rewrite and no-reboot recovery, then benchmark and assistant integration.

> **Held preservation preparation wired, offline (2026-11-25 UTC):** the fixed qualification's actual service now stages the captured reset-preservation values while all 120 cores are held, then independently checks the still-denied physical release gate. The stage authority is bound to the installing qualification and permits only the captured value to preservation-mask transition; failed or uncertain writes remain retained. If release is denied, the faulted service restores the saved controls and images through the existing pre-release rollback. The actual shared binding and the composed real service/binding test passed under ASan/UBSan with per-tile simulated BAR windows: they verify all 120 prepared control values, the denied release, the restored images and controls, and no processor-release writes. The fleet owner and extracted arm-order regressions passed. Resident/tree, nonresident and exclusive Haiku cross-builds passed as non-loadable witnesses (driver SHA-256 `7a471d6eed7f251e6fedf53fa479e5ddc629999366c9e3987f3777ea4c28c3c3`, `d1db01d907779f9e450ae00cefc1ae46fb746921a05ab322dbe83c4924370389`, `c6f0bdfe641e11cad0e34f2053067e70bebcb99afd92b38f13ed619ea796e734`). The preceding suite remains in session `21501` (`/private/tmp/q35-preservation-rollback-suite-20261125.log`) and overlapped source changes; the final-source suite is in session `36481` (`/private/tmp/q35-held-prepare-suite-20261125.log`). No hardware was accessed. Post-release recovery, physical projection, model output and decode speed are unverified. Continue only the Tenstorrent-pattern rewrite and recovery, then benchmark and assistant integration.

> **Pre-release preservation rollback, offline (2026-11-25 UTC):** the fixed qualification can now attempt to restore each held core's saved reset-preservation control before image rollback if preparation touched the controls but copy-aware release has not begun. The writable views keep a sticky unconfirmed-control-write ledger; an uncertain store, missing rollback authority, release attempt or mismatched saved value denies cleanup. The real binding and scope restored per-core control and image windows for all 120 simulated tiles after a simulated preparation; preparation itself was injected because the physical release gate remains denied. Separate ASan/UBSan tests cover sticky control-write uncertainty, successful and partial preparation, strict saved-value transitions, and denial after release ownership begins. Fixture corrections were needed for disabled reset-PC overrides and the armed-to-faulted transition before control restoration; the final focused test passed. The resident/tree Haiku cross-build passed as a non-loadable witness (driver SHA-256 `1b662b2e4d3728a1646ab1a3ad68451cf4c1517124552b63a02c6676a47f9417`). The preceding suite exited 0 (`/private/tmp/q35-composed-fault-suite-20261125.log`) while sources were changing; the current suite with the new binding case is running in session `21501` (`/private/tmp/q35-preservation-rollback-suite-20261125.log`). This has not run on hardware, does not authorize compute release, and does not prove post-release or general no-reboot recovery, projection, model output or speed. Continue only the Tenstorrent-pattern rewrite and recovery, then benchmark and assistant integration.

> **Composed service cleanup, offline (2026-11-25 UTC):** a new ASan/UBSan test composes the actual service owner, shared-role binding, scope and 120 per-tile role windows. It starts with a simulated held fleet, stages role and service images, reaches the intentionally denied physical release, enters the real service fault state, restores every saved role image and simulated service state, closes the mappings, and leaves all workers held. The qualification-admission predicates and service worker IO are simulated, so this does not prove the full driver failure branch or physical no-reboot recovery. The first composed run exposed a test-model bug: unmapping discarded the last selected tile; the mock now persists that tile and the final focused run passed. Baseline and exclusive binding regressions also passed. The preceding target suite exited 0 (`/private/tmp/q35-faulted-stage-suite-20261125.log`) while test fixtures were being edited; a new suite including this regression is running in session `97689` (`/private/tmp/q35-composed-fault-suite-20261125.log`). No hardware was accessed. Compute release and recovery after any processor runs, a real projection, valid output and a decode rate remain unverified. Continue only the Tenstorrent-pattern rewrite and recovery, then benchmark and assistant integration.

> **Faulted pre-release image rollback, offline (2026-11-25 UTC):** the fixed qualification can now attempt audited cleanup after a service fault with staged held-role images, provided no release or reset-preservation attempt occurred and both service held writes and role-image writes have confirmed readback. The service write ledger remains unconfirmed after an uncertain store; unrelated unsafe state still denies rollback. A simulated 120-tile test using the actual shared binding and role scope staged and restored the images after a simulated service fault, and rejected release attempts, a non-held reset, the cold latch and missing rollback admission. Separate service/qualification and PCI tests covered faulted-owner admission, uncertain held writes, and failure retention. The first fixture run failed because it did not restore the simulated capture state; the corrected final run passed. Resident/tree and nonresident Haiku cross-builds passed as non-loadable witnesses (driver SHA-256 `0160982b135e58b63d5800bcee44507806ad36237bed92f65dad0a8a9170aa32` and `3846e655159f6a52e1a287d6013fa9cb9249fd3b9bb566f26582ee6cda80b4df`). The preceding full target suite exited 0 but overlapped source changes (`/private/tmp/q35-held-stage-suite-final-20261125.log`); a current-source suite is running in session `46871` (`/private/tmp/q35-faulted-stage-suite-20261125.log`). These are simulated pre-release checks, not proof of complete service cleanup, physical no-reboot recovery, a physical projection, valid model output or a decode rate. Continue only the Tenstorrent-pattern rewrite and recovery, then benchmark and assistant integration.

> **Held image stage and pre-release rollback, offline (2026-11-25 UTC):** the fixed qualification now connects the saved-image owner to a bounded held-core staging transaction. Only the exact locked binding can enter its stage or rollback interval; each role-image write still checks its selected route and held/quiet core, and reset writes and processor release remain separately denied. A simulated 120-tile run using the real binding, scope, adapter and per-core BAR windows captured, staged and restored the selected auto-restore role images without releasing a processor; the owner audited the full restored images and reset-control values. Owner tests also rejected a missing stage/rollback admission and an unconfirmed partial write, retaining the snapshots. These are simulated results; the current rollback authority works during the installation callback, and cleanup after the service has faulted or a processor has run remains unfinished. The resident/tree and exclusive Haiku cross-builds passed and are non-loadable (driver SHA-256 `1df3a107f30f6122b4958af41c8168aa128e056cb927b93a066e421897f56322` and `6977470a2089f0807f29c9a5e476684a51b29588598671c505c10e13db78bafd`). The first target suite failed because its standalone target probe lacked the new rollback interface; that probe was updated and a rerun is in session `91502` (`/private/tmp/q35-held-stage-suite-final-20261125.log`). The focused final 120-tile test passed after selecting the auto-restore images. No hardware was accessed and no physical projection, valid model output, decode speed or general no-reboot recovery has been established. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Unstaged qualification cleanup, offline (2026-11-25 UTC):** if the fixed-projection installer captured the held fleet but declined staging before any role image or reset write or role release, the binding can now admit an attempt to close the faulted service. Admission checks the exact retained snapshot owner, open/confirmed views, unchanged route and held reset, no release attempt, and the locked session. The ordinary service close still audits and restores every saved worker; the qualification then reselects worker zero under the held owner before scratch rollback. A denied admission, failed close, uncertain route selection or failed route restoration retains the session; other fault stages still use existing retention. ASan/UBSan tests composed the actual service install/close state machine with the extracted driver failure branch, covered successful cleanup and restore/resume/route failures, and exercised the real scope route restoration and real binding admission over simulated hardware. These tests do not prove a physical no-reboot recovery or a complete post-staging fault recovery. Resident/tree, nonresident snapshot and exclusive Haiku cross-builds passed (driver SHA-256 `945f24621b46a3d23c1fc878c446585bc57b7de04b84b5d30e8039548a9ded4e`, `b2a380c9363cf9337c6318e31ca236267b839bb241a5abf8889bf43c8e040931`, `7c88004ac9f6a14246d86aeb72649dbcba426b1e27be1fcac5483909759b4d79`); they are non-loadable witnesses. The previous target suite exited 0 (`/private/tmp/q35-held-images-capture-suite-20261125.log`), overlapping subsequent source edits; a final-source suite with the new regression is running in session `91708` (`/private/tmp/q35-unstaged-abort-suite-20261125.log`). No card was accessed and no projection, model output or decode speed has been established. Continue the rewrite and recovery, then benchmark and assistant integration.

> **Held fleet image capture wired, offline (2026-11-25 UTC):** the fixed-projection installation now uses the actual shared binding and fleet recovery owner to capture the 120 held cores' image and reset-control snapshots without requiring a future release proof just to read. The preparation scope still checks the locked scratch owner and held fleet; the existing stronger preparation check remains mandatory before image staging and release. In a composed ASan/UBSan simulation, the real binding and inspector captured the fleet, kept all reset/image writes at zero, stopped at the still-denied staging proof and closed its untouched mappings. The fleet owner test independently confirmed no private-RAM reads or writes and verified that staging remains denied without that proof. The qualification scope and non-snapshot binding tests also passed. The resident/tree Haiku cross-build passed and rejects loading (driver SHA-256 `ba55e8984b9b805cce24c0379521f233fb70ae9bebe4d98b949eff227995da1e`). The full target suite for this source is running in session `98021` (`/private/tmp/q35-held-images-capture-suite-20261125.log`). This is read-only simulated progress: image staging, physical launch, safe service abort, no-reboot error recovery, valid model output and a decode rate remain unfinished. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Qualification capture route restored, offline (2026-11-25 UTC):** the service's 120-core hold loop leaves worker 119 selected, and the held-fleet inspector deliberately restores that incoming selection. The binding previously requested a selected-worker-zero held proof immediately afterward, which rejected the valid setup before opening the image views. The fixed qualification now checks the exact held-owner admission and current route, selects worker zero, verifies the new route and admission, and only then asks for worker zero's held proof. A partial selection or failed post-selection check sets the cold-recovery latch and is not retried. The actual shared binding and inspector passed ASan/UBSan simulations starting from worker 119, including denied owner, invalid initial route, already-selected root, partial TLB write and the real capture callback reaching its still-denied later preparation gate; image views closed cleanly in the simulation. The non-snapshot binding regression passed. The resident/tree Haiku cross-build passed and rejects loading (driver SHA-256 `69beebd6f93f98f614ca7d2912d936aedfce3fd377f1e10016883b001c182355`). No card was accessed; the preparation, stage-write, release and recovery proofs remain unfinished. No physical rewrite projection, model output or decode rate has been established. Continue the rewrite and recovery, then benchmark and assistant integration.

> **Held image snapshot reads, offline (2026-11-25 UTC):** the active fixed-projection install can now read the selected held tile's fixed code, shim and boot image windows through the real borrowed scope and fleet adapter. Admission requires the exact locked qualification owner, attached binding, service in its shared-role capture callback, matching firmware, held reset, quiet NoCs and the selected route. Private-RAM reads, image writes, reset-control writes and processor release remain denied; image-write and restoration authority must still be implemented before installation can finish. An ASan/UBSan test used the actual scope, mapper and adapter to read code, shim and boot windows on all 120 simulated tiles and reject writes and control writes; it also checked wrong selection, missing binding and non-installing service. The non-snapshot binding regression passed, and the non-loadable resident/tree Haiku cross-build passed (driver SHA-256 `1f906987e0792b585b72d102d6f9c85b6a73b6bd711d95a4dba773fc0e2cc35e`). The preceding broader suite exited 0 (`/private/tmp/q35-held-observation-full-suite-20261125.log`); it started before the later installation-routing and image-read changes. The routing test is now registered in the target suite, and the exact added suite section passed in both resident and nonresident variants. No hardware was accessed. There is no physical projection, valid model output, decode measurement or verified no-reboot recovery. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fixed qualification install routing, offline (2026-11-25 UTC):** in the resident-service build, the fixed projection qualification explicitly forbids a graph owner, but service installation previously always called the graph-owner installer. It therefore returned invalid before reaching the service. Installation now takes an explicit fixed-qualification choice, checks the active non-retained internal scratch owner and absence of a graph owner, and calls the qualification's service directly; normal resident installation still goes through its graph owner. Tests using the real service owner and simulated IO reproduce the prior resident failure, pass the corrected resident and nonresident routes, and reject missing or retained ownership and a conflicting graph. Resident/tree and nonresident Haiku cross-builds passed and both reject loading (driver SHA-256 `79d526ac4f45fd20b2e00d74a381e95d549832273f51dd8d5aef59c009a89380` and `573d885527b599f84973d9d74871ed1803925f89cceda4736d078ecbeb17a72c`). The preceding full suite remains running at `/private/tmp/q35-held-observation-full-suite-20261125.log` in session `65176`; it started before this routing change, which is covered by focused tests. Register `pioneer_qwen35_qualification_install_route_test.cpp` in the target suite after the running shell script exits. Source review also confirms Tenstorrent UMD claims the chip, asserts worker resets on start, and asserts them again and unmaps on close; it does not establish that our Haiku recovery is complete. The earlier P100A qualification ran and restored all 120 reader/writer pairs with TRISCs held. The rewrite still lacks qualified compute startup, physical projection, model output, a decode rate and no-reboot error recovery. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Qualification installation observation, offline (2026-11-25 UTC):** fixed a circular admission check that rejected held-core observations during the service's own shared-role capture callback. Only the exact installing service may bypass its own unsafe-service status, and only for the qualification-held observation, while the same active internal scratch owner and both service bindings exist; all other context safety checks still apply. The actual service install callback, actual qualification admission and extracted driver guard were composed over simulated state: ordinary `Unsafe()` stayed true, the intended observation passed, missing bindings, unrelated unsafe state, loss of internal admission and faulted service were rejected, and the test stopped before staging or releasing a role. Focused guard variants and the existing scope test passed under ASan/UBSan. The resident/tree Haiku cross-build passed and rejects loading (driver SHA-256 `489b86f3a9714481f4e9cb48c813036b8f4e767fceae820e40dc6f14fa319c21`); the nonresident snapshot build also passed and rejects loading (driver SHA-256 `c7a42cddba65816dbb1bc90d043b06c6be73b33fbf671e11b72eeb84e8007d96`). The earlier broader suite exited 0 (`/private/tmp/q35-select-route-suite-20261125.log`); its source changed after it started, so the focused final-source results are recorded separately. A final-source suite including the new composed test is running in session `65176` (`/private/tmp/q35-held-observation-full-suite-20261125.log`). No card was accessed. Stackless preparation, memory access, startup, release and recovery still require physical proof; there is no rewrite projection, valid model output, measured decode rate or verified no-reboot recovery. Continue the rewrite and recovery, then benchmark and assistant integration.

> **Held-core selection ordering fixed, offline (2026-11-25 UTC):** the snapshot adapter previously checked the selected core's held/quiet state before selecting the requested core, so a fleet scan could fail as soon as it moved to another core. It now checks session authority before selecting, then verifies the newly selected core's held/quiet state. The actual borrowed scope and adapter traversed all 120 simulated cores; denied authority prevented selection, and denied held-state proof stopped after selection. Focused baseline, snapshot, exclusive and real-scope ASan/UBSan tests passed. The resident/tree Haiku cross-build passed and explicitly rejects loading (driver SHA-256 `74ab0a6ab9a54ff7b8de42c7f4764df5fc09c05dd7f13f88e027182ea9fad7ba`). The wider dataflow suite is running at `/private/tmp/q35-select-route-suite-20261125.log`; a final test-only negative case was added while it ran and passed separately. The prior fabric evidence reload suite exited 0 (`/private/tmp/q35-fabric-evidence-reload-20261125.log`). No hardware was accessed. Startup, physical ownership and release gates remain denied; qualification-owner admission also rejects the service's installation phase and needs a narrow fix. No rewrite projection, model output, decode rate or no-reboot recovery has been demonstrated. Continue the rewrite and recovery, then benchmark and assistant integration.

> **Fabric transaction evidence attached to retained session, offline (2026-11-25 UTC):** the opt-in non-loadable snapshot driver now records a partial fabric proof only after the actual retained transaction finishes its fixed reset sequence, all 120 tile holds, two-pass fleet/NoC audit, L2 observation, host-DMA audit, clock restoration and guarded mapping close. It checks the exact ticket, retained owner, complete reset/tile write ledgers and audit results before recording. Firmware revalidation, PCIe health, old-mapping disposal, reservation release and owner retirement remain unset, so the record cannot retire the session or clear the guard. The real host scope, transaction, owner and guard state passed simulated success and corrupt-audit, dropped-write and lost-ticket cases; the guard rejected the resulting partial record. The opt-in Haiku driver and guard cross-builds passed and both explicitly reject loading (driver SHA-256 `f58ee9869a02f3346941a047821e8bde2343e1da8da01822107c3f3d6740b529`, guard `03d6f6a56263132ebfdb7e21ad810410ba20e439b2a3a20c7a717546a5e0062b`); the baseline snapshot driver cross-build passed (`05c622e979f897ad1e516623b24f340faf5726721bb247e9ce91087964f54fbb`) and its ordinary guard still matches stable `adbc86495803654471b83330ea8f2591f0433f8d71e083d6e9f790685bc985a4`. The prior fixed-source reload suite exited 0 before the evidence changes; a new suite is running in session `60446` at `/private/tmp/q35-fabric-evidence-reload-20261125.log`. These are simulations and compile-only evidence. There is no live fabric ioctl, qualified physical reset, complete recovery, model output or decode measurement. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Distinct fabric-recovery guard witness, offline (2026-11-25 UTC):** a separate in-kernel fabric proof and opt-in guard export now distinguish the fixed Tensix reset sequence from the existing full-ASIC reset proof. The fabric contract requires its own reset sequence, firmware and PCIe health, clock restoration, all 120 held cores, idle NoC and host DMA, disposed mappings, released PCI reservation and released owners, with matching recovery ticket and fault epoch. The actual guard code rejected incomplete or cross-typed proofs, stale tickets and faults racing completion in simulation; its existing v1/v2 interfaces retain their full-ASIC contract. A kernel build of the experimental guard rejects module initialization for all its exports. The Haiku resident/tree snapshot cross-build passed and its builder verified both the driver and experimental guard refuse loading (guard SHA-256 `03d6f6a56263132ebfdb7e21ad810410ba20e439b2a3a20c7a717546a5e0062b`; driver `e8ce8e1bd92c16c115d22500cca992563e569f43b8af4d65818e520d7cfd86a9`). The default guard cross-build still matched the installed stable guard hash `adbc86495803654471b83330ea8f2591f0433f8d71e083d6e9f790685bc985a4`. The earlier reload suite overlapped test-script edits and failed at a shell command; its final two script tests passed separately. The fixed-source reload suite is running in session `66113` (`/private/tmp/q35-fabric-guard-reload-final-20261125.log`). No physical proof producer, live fabric ioctl, actual reset or no-reboot recovery exists yet. The stable guard was not replaced, no card was accessed, and no model output or decode rate was measured. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Fabric-reset host scope, offline (2026-11-25 UTC):** the non-loadable Haiku snapshot rewrite now binds the fixed Tensix-fabric recovery transaction to the exact retained cookie, PCI reservation, mapping, guard ticket, driver generation and calling thread. Its stage checks admit only the matching reset, clock, tile and retirement phases; the existing owner continues to check routes, clock, reset-unit writes, all 120 tile holds, firmware queue and post-reset audits. The cold latch and retained owner remain in place even when that transaction completes. The actual host scope, recovery transaction and fabric owner completed together in simulated hardware; injected dropped reset-unit and tile writes and a lost recovery ticket retained the session; reused or incorrect owners were rejected. The focused host-scope test and Haiku resident/tree snapshot cross-build passed (driver SHA-256 `e8ce8e1bd92c16c115d22500cca992563e569f43b8af4d65818e520d7cfd86a9`); this build explicitly rejects loading. The reload regression is running in session `44012`, log `/private/tmp/q35-fabric-host-reload-20261125.log`; the composed test was subsequently extended and passed separately. This is bounded operational admission, not proof that firmware or another device-side writer cannot interfere. There is still no live fabric-recovery ioctl, verified in-place reset, complete retained-owner retirement, physical projection or model output. Continue the rewrite and recovery, then benchmark and assistant integration.

> **Single-marker candidate polling, offline (2026-11-25 UTC):** the opt-in tree host reads only the root candidate’s commit word while waiting for the current trigger; an older marker remains pending, a future marker retains the transaction, and a matching marker still requires two complete, matching candidate reads and the existing audit before ACK. In the simulated actual PCI host this reduces a waiting poll from 16 candidate-word reads to one; the ready poll reads 17 words. Ordinary and paired ASan/UBSan tests cover old, future, torn and corrupt candidates and successful output. Compact publication, root-only audit and baseline full-fleet host tests also passed. The opt-in and baseline non-loadable Haiku snapshot cross-builds passed (SHA-256 `63f0de260a87e263e14ba53e82065e70b9d2dea6318bbe1a325dd76cde4303cc` and `01972cfe1c781e59bfc9864313bd0fd5901f6dfe7fbf672ffbfd75b5c4c39bcf`); the selected host stack estimate is `15120/18432` bytes including allowance, with physical scope denied and no whole-program proof. The isolated suite (`/private/tmp/q35-candidate-poll-wip-suite-20261125.log`) and workspace suite (`/private/tmp/q35-candidate-poll-main-suite-20261125.log`) both reached the target script’s final PASS marker; their process exit codes were not captured. These are simulated read counts, not a decode rate. Exact physical ownership, recovery, valid device output and clean unload are still unproven. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Compact root command publication, offline (2026-11-25 UTC):** the opt-in tree witness publishes the root command with 16 host writes instead of 33: it invalidates the root marker, verifies five reserved payload words are zero, writes and reads back the 11 command words and three marker words in bounded groups, and commits the epoch last. Only the root reads the compact four-word marker; child fanout continues to use the full 64-byte NoC packet. Ordinary and paired ASan/UBSan tests using the actual host transaction and root parser reject each dropped write, each injected readback error, lost scope, corrupted payload and stale or torn marker; a prior full marker cannot be accepted as a new child command. The 120-actor tree simulation and root-only host audit passed. The actual physical scope still denies publication: batched writes require proof of uninterrupted exclusive mapping and ownership, which these tests do not provide. The opt-in and baseline resident snapshot builds passed from both the workspace and isolated copy, and a nonresident compatibility build passed; all reject loading (SHA-256 `75d40de34738fab8731c67921fc50091502eeac5c3ded610731e358aa4779140`, `01972cfe1c781e59bfc9864313bd0fd5901f6dfe7fbf672ffbfd75b5c4c39bcf`, `965584472afde533efcac4fb58813b1b63101fd27879643a7b7c75c35ad7a6b9`). The opt-in build estimates root parsing stack at `2832/8192` and resident host stack at `14944/18432`, including allowances and without a whole-program proof. The isolated and workspace full suites exited 0 (`/private/tmp/q35-compact-root-wip-suite-20261125.log` and `/private/tmp/q35-compact-root-main-suite-20261125.log`). These are publication write counts, not a decode speed. No hardware access, inference, verified recovery or clean physical unload has occurred. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Root-only host audit for the opt-in settlement tree, offline (2026-11-25 UTC):** the optional tree worker publishes candidate protocol v2; the baseline worker uses v1, and each host rejects the other version. Only the non-loadable tree build selects the new root-only PCI audit. In simulated transactions it reads four stable root samples (32 component reads), compared with 480 stable core samples (3,840 component reads) for the existing two-pass fleet audit; this excludes the host’s other command/output reads and is not a throughput measurement. The actual driver uses the tree audit only behind an independent image, route and firmware-exclusion predicate that deliberately returns false; the normal build still selects the full fleet audit. The root audit rechecks receipt, result, role/queue state, root runtime and scope, withholds ACK on any failure, and has no fallback. A deliberately dishonest mock proof can conceal a failed non-root worker, demonstrating why real lifetime exclusion and exact installed-image proof are mandatory. Ordinary and paired ASan/UBSan tests passed for the real host/PCI adapter, version mismatch, root faults, lost scope and retained close; baseline fleet/sender tests passed. Opt-in, baseline resident and nonresident snapshot Haiku builds passed and reject loading (SHA-256 `889fba112cd9d4452501c3610afbec3bae287fabf05383e7b466f7c49046347e`, `01972cfe1c781e59bfc9864313bd0fd5901f6dfe7fbf672ffbfd75b5c4c39bcf`, `965584472afde533efcac4fb58813b1b63101fd27879643a7b7c75c35ad7a6b9`). The selected driver’s conservative resident stack estimate is `14544/18432` bytes with physical admission denied; this is not a whole-program proof. The isolated WIP suite `68133` consumed source changes during its run and is not evidence for this checkpoint; the clean isolated and workspace suites exited 0 (`/private/tmp/q35-root-tree-audit-final-suite-20261125.log` and `/private/tmp/q35-root-tree-audit-main-suite-20261125.log`). No hardware, model output, clean physical unload, recovery or decode rate was established. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Optional on-device sender settlement tree, offline (2026-11-25 UTC):** an explicitly selected non-loadable resident witness can make each parent read only its direct children’s fixed sender-receipt block over NoC 1 and wait for two matching, current receipts before forwarding the gather. This addresses the simulated case where a gather arrives but its sender reports failure; it may eventually avoid per-token host scans, but the full 120-core host audit remains enabled and this prototype adds reads until hardware qualification. The parent/child route, destination, local address and 64-byte size are fixed and exhaustively checked; the 120-worker simulation covers consecutive tokens, delivered-but-failed sends at several tree depths, delayed, corrupt and torn receipts, and failed peer reads. The 120 route calculations match an independent coordinate table. Ordinary and paired ASan/UBSan tests and existing host sender/audit tests passed. The opt-in, baseline resident and nonresident snapshot Haiku cross-builds passed and reject loading (SHA-256 `e5ea9c89f045c06a36cdfe19fc4edc88ee265be9e34e684ead291739b6317480`, `01972cfe1c781e59bfc9864313bd0fd5901f6dfe7fbf672ffbfd75b5c4c39bcf` and `965584472afde533efcac4fb58813b1b63101fd27879643a7b7c75c35ad7a6b9`). The opt-in RV32 image uses primary `0xdedc/0xe000`, dispatch `0x59f8/0x5c00`, and a conservative settlement stack estimate `3232/8192` bytes including allowance; this is not a whole-program proof. Full suites exited 0: `/private/tmp/q35-tree-settlement-wip-suite-20261125.log`, `/private/tmp/q35-tree-settlement-optin-suite-20261125.log` and `/private/tmp/q35-tree-settlement-main-suite-20261125.log`. Haiku was reachable with no inference/27B team, stable driver55 tag `2026102100010012` generation4 idle and the exclusive lock absent; repeat the full preflight, including hashes, immediately before any card access. No device graph, model output, no-reboot recovery or decode rate was measured. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Resident failed-run retirement, offline (2026-11-25 UTC):** the rewrite adds a proof-gated retirement operation for the exact retained resident run. It rechecks the session, service, run and model pointers after the proof callback, rejects re-entry and missing or changed live authority, clears retained references before releasing non-live state, and leaves the service faulted. Ordinary and paired ASan/UBSan tests and a Haiku SDK target probe passed with simulated proof; selected and compatibility snapshot cross-builds passed and reject loading (SHA-256 `3f942a50b4027c743afabe21bb152b513733654f45fb47d40c284d0942ea6f7f` and `c3e7a6cea32e27d3cfd532ae44cc31438fa0a95893c40b5d4b2fab086120a3b5`). The isolated target suite reached its final PASS (`/private/tmp/q35-resident-retire-wip-suite-20261125.log`); the changes have been copied to the main worktree after the preceding workspace suite exited 0; the matching workspace suite reached its final PASS (`/private/tmp/q35-resident-retire-final-suite-20261125.log`). This is bookkeeping only: it is not connected to the real driver recovery operation and no physical restoration proof, no-reboot recovery, clean unload or model output is established. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Resident driver-owner close, offline (2026-11-25 UTC):** the snapshot driver's close action now reaches the exact resident owner and its service's guarded close. The context's controlled unsafe-state exception is limited to the exact idle resident session; a wrong session or lost owner is denied. The real physical close predicate remains false, so no live stop is authorized. A simulated driver-owner test verifies denied close leaves the reservation intact without writes, and a private test copy substitutes only the physical predicate to simulate a stop failure: the actual owner retains the fault, blocks another close and refuses destruction. Extracted actual-context tests cover close routing, binding and memory retention, and the narrow unsafe-state exception. Ordinary and paired ASan/UBSan tests passed; selected and compatibility non-loadable Haiku snapshot cross-builds passed from both the workspace and isolated copy (SHA-256 `33298ccc130757d62a947ef65e16cc1d78f08c6ffe441caa052a36ab21a11815` and `c3e7a6cea32e27d3cfd532ae44cc31438fa0a95893c40b5d4b2fab086120a3b5`, respectively). The previous resident-close suite exited 0 (`/private/tmp/q35-resident-clean-close-suite-20261125.log`); the isolated integration suite exited 0 (`/private/tmp/q35-resident-owner-close-wip-suite-20261125.log`). Its input does not contain the separate injected-fault test, which passed independently. A workspace suite including that test exited 0 (`/private/tmp/q35-resident-owner-close-final-suite-20261125.log`). Physical runtime/close admission, sender and firmware exclusion, recovery and clean physical unload remain unfinished. No hardware, model output or decode rate was measured. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Resident close transition, offline (2026-11-25 UTC):** the service owner has a separate, scope-gated close for its exact idle resident session. It blocks close while a run is active and prevents generic close or another stop after an uncertain stop, restore or resume; the owner remains retained for a future recovery path. The existing stop mailbox checks require the root's output receipt to be cleared after acknowledgement. Ordinary and paired ASan/UBSan simulations passed for denied admission, wrong session, active run and stop/restore/resume failures; existing resident ownership, graph and scratch-close simulations also passed. The actual service template was compiled against the Haiku kernel SDK with inert IO; this is not a physical proof. The selected and compatibility non-loadable snapshot drivers cross-built from the workspace (SHA-256 `e7c3872fe9b41212b2c449cecbeb608ae5ed05478cd6ff8dc304a7cd0b77e509` and `c3e7a6cea32e27d3cfd532ae44cc31438fa0a95893c40b5d4b2fab086120a3b5`, respectively); the close template is not yet connected to the live driver owner and the real physical scope is absent. The graph-owner target suite for `88d61f4764` exited 0 (`/private/tmp/q35-resident-bound-owner-suite-20261125.log`); the updated suite exited 0 (`/private/tmp/q35-resident-clean-close-suite-20261125.log`). No card was accessed and no inference, decode rate, clean physical unload or no-reboot recovery was established. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Resident graph-owner binding, offline (2026-11-25 UTC):** the actual snapshot-driver graph owner now binds the sealed plan to a separately owned resident session, runner and fleet audit, reserves the resident service, and retains uncertain operations. Its physical runtime admission deliberately returns false, so it cannot publish commands to the card. Simulations using the actual owner passed ordinary and paired ASan/UBSan tests for binding, denied publication without MMIO writes, invalid ownership and retained destruction; they do not prove physical operation. The resident selected-image and compatibility Haiku snapshot builds passed and explicitly reject loading: SHA-256 `185febc83a84dae46fc44a1b3f398fad83f7752389413d27443bd0f609d51ec3` and `c3e7a6cea32e27d3cfd532ae44cc31438fa0a95893c40b5d4b2fab086120a3b5`, respectively. The selected build estimates its resident run stack envelope at 13,888/18,432 bytes including allowance, with physical admission disabled and without whole-program proof. The target suite exited 0, log `/private/tmp/q35-resident-bound-owner-suite-20261125.log`. Physical release, worker/firmware exclusion, route and sender proofs, resident clean stop and no-reboot recovery remain unfinished. No card was accessed, and no model output or decode rate was established. Continue only the rewrite and recovery, then benchmark and assistant integration.

> **Local sender-settlement receipts, offline (2026-11-25 UTC):** each resident worker now clears a private L1 receipt at startup and publishes its core, trigger and epoch only after its final gather send reports success. The host's two-pass fleet audit waits boundedly for each current receipt, checks the exact sender identity and retains on a missing, corrupt or future receipt. The PCI adapter reads this fixed range without allowing running host writes, retries bounded torn snapshots and restores the root route before acknowledgement. A combined 120-actor simulation reproduced a gather delivered to the root while sender 119 reports failure: that sender publishes no receipt and the fleet audit rejects the otherwise ready-looking candidate. Ordinary and paired ASan/UBSan tests passed for that case, delayed receipt publication, torn reads, invalid receipts and host acknowledgement. The worker image linked within its fixed regions: primary 56,876/57,344 bytes and dispatch 23,492/23,552 bytes; its graph stack envelope remains 7,040/8,192 bytes with allowance, not a whole-program proof. The selected-image Haiku snapshot driver cross-build passed and rejects loading (SHA-256 `3c5652244cc184a6b48f939e4b3d9cbb3aff694fc09fbb18df5770fc725a80d7`, `/private/tmp/q35-resident-sender-audited-final-20261125.log`); the nonresident compatibility snapshot also passed (`87db7721541e01ff9d354f427fb84052c5af03747c704b7676e51f86c789431b`). The prior fleet-audit target suite exited 0 (`/private/tmp/q35-resident-fleet-final-suite-20261125.log`); the updated suite exited 0 at `/private/tmp/q35-resident-sender-final-suite-20261125.log`; the audit confirmation code and fixture changed while it was running, and their final focused tests and cross-builds passed separately. A marker is meaningful only with verified worker code, cache visibility, route ownership and exclusion of external writers; these physical proofs, clean stop and no-reboot recovery remain unqualified. No card was accessed and no model output or decode rate was established. Continue only the resident rewrite and recovery, then benchmark and assistant integration.

> **Resident fleet completion audit, offline (2026-11-25 UTC):** the new heap-owned candidate audit takes two stable samples of all 120 worker mailboxes, role mailboxes and queues, validates the root argmax, checks exact trigger and route/runtime proofs, and requires the PCI adapter to restore the root route before host acknowledgement. A real `PioneerSessionIO` adapter is instantiated in the non-loadable driver under a compile-only scope whose admission pointer defaults to null and which no live operation constructs. Ordinary and paired ASan/UBSan simulations covered torn reads, wrong core, route loss, role or queue faults, audit denial and acknowledgement withholding. The tests also demonstrate that two scans alone can miss a sender failure after its sample: a real physical sender-settlement and exclusion proof is still required. The selected-image Haiku cross-build passed with SHA-256 `8e25997a2c4c97a4d1be5f1e440c3cbf3b723f269366d92be04e10789ef63183`; the compatibility snapshot build passed with SHA-256 `9bcf92a940ad27a08b0eac927320923224645c630e2a9674547c7352ae2d43ca`; both reject loading. The previous service-owner target suite exited 0 (`/private/tmp/q35-resident-service-owner-suite-20261125.log`); the audit-extended suite is running in session `8673` at `/private/tmp/q35-resident-fleet-final-suite-20261125.log`. The scan and its actual scope are not connected to a live graph owner, and the 120-core scan has no measured performance. No card was accessed and no model output or decode rate was established. Continue only the resident rewrite and recovery, then benchmark and assistant integration.

> **Resident service reservation and sequence adoption, offline (2026-11-25 UTC):** fixed a reproduced bug where a model preflight failure consumed a worker trigger before publication; retries now retain the next trigger until successful promotion. The non-loadable service owner reserves itself for the resident session between runs, preventing generic commands or close, and adopts each exact trigger only after the matching host transaction is audited and acknowledged and its model state is promoted. An owned runner keeps its host/run and both authorities on uncertain operations or failed service commit and exposes a token only after service sequence adoption. Simulated ordinary and paired tests combine the real service, resident session, metadata and root host transaction; they cover preflight retry, timeout, denied audit, mismatched ownership, post-ack model drift, attempted cancellation after publication, allocation failure and denied final commit. The Haiku SDK compiled the owned-runner/host/service probe (the single probe frame was 192 bytes, not a whole-program stack proof); the selected-image non-loadable driver cross-build passed with SHA-256 `cda978d7d3f9fcc25e19f4a1b302648ef06be0a069d9d5c132c66d2266529bf2` (`/private/tmp/q35-resident-owner-sequence-20261125.log`). The preceding full suite was intentionally interrupted on user pause; the current target suite is running in session `64545`, log `/private/tmp/q35-resident-service-owner-suite-20261125.log`. These ownership pieces are not yet attached to the real graph owner or a physical fleet/sender audit, and resident clean stop and no-reboot recovery remain unqualified. No card was accessed and no model output or decode rate was measured. Continue only the resident rewrite and recovery, then benchmark and assistant integration.

> **Resident token session and state promotion, offline (2026-11-24 UTC):** a new resident graph session binds an immutable sealed plan, issues fresh bounded epoch/step/trigger values, submits one root command through the actual host PCI transaction, waits for its candidate, requires the host's independent fleet audit and exact acknowledgement, then promotes the matching candidate model authority and returns the result. Its one-shot run and host remain owned on uncertain writes, failed audit, timeout, changed session safety or failed promotion, including failure after acknowledgement. A separate model transaction rejects different host/command identities, changed authority state and unaudited or unacknowledged output. Tests with simulated MMIO and simulated fleet audit passed ordinary and paired prompt/decode sequences, dropped writes, corrupt output, denied audit, timeout and loss of session proof; these tests do not execute the device graph. Haiku SDK cross-probes compiled the real host class with both new components; the session Run frame was 1,040 bytes, not a full stack proof. The prior graph-owner target regression exited 0 (`/private/tmp/q35-resident-owner-target-20261124.log`, existing modified compile probe); these new tests were run separately and have now been added to that suite. The session is not yet bound to the actual driver, the physical sender/fleet audit still denies, and startup, stop, fault recovery and no-reboot recovery are unqualified. Current per-token metadata planning and fleet audit have not been performance measured. No card was accessed and no model output or decode rate was established. Continue only the resident rewrite and recovery, then benchmark and assistant integration.

> **Recorded graph bound to held resident setup, offline (2026-11-24 UTC):** the non-loadable resident-service build now routes service installation through the graph owner's exact sealed plan, live manifest seed and audited bank routes. Its installation scope rechecks session/owner identity and held-core access for each descriptor; the existing shared-role scope must still establish physical capture/release safety. The old host-driven graph-session bind explicitly returns false in this resident build until resident command submission is integrated. A simulation compiles the actual driver install method with the real service and template installer: all 120 workers stage on success, while a dropped descriptor, corruption after arm, stale seal, wrong runtime owner and mismatched IO prevent release. ASan/UBSan passed this test and the existing service integration test. The selected-image Haiku cross-build passed and rejects loading (driver SHA-256 `509a4d9f92b4c2d901413d197580a80fa804807313fc83146ca98da4b294fd43`, `/private/tmp/q35-resident-owner-final-20261124.log`); its newly checked resident install stack envelope is 12,112/18,432 bytes including a 4,096-byte helper allowance, not a whole-program proof. The full target regression is running in session `10465`, log `/private/tmp/q35-resident-owner-target-20261124.log`, using the existing modified compile probe. The physical role release proof remains denied; resident command submission, sender fault audit, clean stop and no-reboot recovery are not yet connected or qualified. Held staging invalidates cached image trust; the existing staged-fleet audit rereads the selected full image and runtime trust still rechecks it, but neither proves firmware exclusion. No card was accessed and no output or decode rate was measured. Continue only the resident rewrite and recovery, then benchmark and assistant integration.

> **Resident worker image selected in non-loadable driver, offline (2026-11-24 UTC):** `--compile-resident-service-prototype` now builds the real resident RV32 graph image and selects a guarded header before the old worker image, so the driver loader, code readback and stopped-PC references use the same new image. The generated header checks the fixed boot jump, L1 ranges, graph symbols and actual stopped-park instruction, and refuses compilation outside the non-loadable snapshot/shared-owner witness or with trial/qualification flags. The Haiku cross-build verifies that its initialization rejects loading and that the exact text and dispatch binaries each occur once in the driver (SHA-256 `9444c2eddc23232d7eb606ed4a9397ca07c745b7d3c7e0ee5165450a60b0d245`; log `/private/tmp/q35-resident-selected-normal-build-20261124.log`). The focused packaging and guard tests passed, including corrupt layout, missing flags and incompatible flags. The previous resident-template full target suite exited 0 (`/private/tmp/q35-resident-template-target-20261124.log`), using the workspace's already modified target compile probe; build scripts were edited while its final tests were running. This image selection is compile-only: the actual graph owner still does not pass the template setup, held writes invalidate the image trust and require safe revalidation, and the resident protocol, physical fleet audit, compute startup, clean stop and no-reboot recovery are not connected or qualified. No card was accessed and no model output or decode rate was established. Continue only the resident rewrite and recovery, then benchmark and assistant integration.

> **Held resident templates integrated with service install, offline (2026-11-24 UTC):** the service owner now offers a pre-release setup hook; the resident setup validates the exact sealed plan through its supplied scope, installs one graph descriptor on each of 120 held workers, verifies all descriptors after staging, and verifies them again after the shared-role release is armed but before the first core starts. Partial writes, cross-core corruption, lost authorization or a failed final audit retain the owner. Simulation composes the actual service owner and resident setup/installer over per-core L1; a separate test exercises the actual held PCI L1 writer. They cover successful all-core staging, a failed core write and corruption after arm, with no worker released in the failure cases. The actual Haiku `PioneerSessionIO` instantiation cross-built in a non-loadable driver (SHA-256 `2986e4ee51da4803107388ecbee8b894569ce000abfa2753b6eb2611b48a8680`); its physical fleet scope always denies, and no live graph owner supplies this setup yet. The prior host-handoff target suite exited 0 (`/private/tmp/q35-resident-host-final-target-20261124.log`); the new full suite is running (`/private/tmp/q35-resident-template-target-20261124.log`), and focused ASan/UBSan tests passed. The resident image is not yet embedded/selected by the driver, the recorded plan is not bound to the real setup, and host submission, physical fleet audit, matrix startup, clean stop and no-reboot recovery remain incomplete. In particular, held L1 writes invalidate the existing service-image trust, and the current image verifier still names the old image; correct resident-image selection and revalidation are required before startup. No card was accessed and no model output or decode speed was established. Continue only the resident rewrite and recovery, then benchmark and assistant integration.

> **Root token handoff and result lifetime, offline (2026-11-24 UTC):** the first resident service prototype cleared the root mailbox before the host could read argmax; the rewrite now preserves a decode result until the root sees the exact audited sequence/epoch acknowledgement. The candidate is withheld for a missing or invalid argmax, and the root rechecks the result before clearing it. A new root-only host PCI transaction writes the 64-byte command and commit in ordered one-shot stores, reads a stable candidate and the root's validated argmax, invokes an independent fleet-fault audit, rechecks the candidate and output, then publishes a sequence/epoch acknowledgement. It exposes the token only after acknowledgement; uncertain selections/writes, corrupt results, changed output and failed audits retain the owner. A simulated test composes the actual resident mailbox transition with the host transport, including malformed results, lost writes, fault audit rejection and no retry. A compile-only scope instantiates the transport against actual Haiku `PioneerSessionIO`, but its fleet audit deliberately always denies and no live driver operation calls it. The standalone resident RV32 link with the result fix passed: primary text 56,668/57,344 bytes, dispatch 23,448/23,552 bytes, and graph stack envelope 7,040/8,192 including allowance (not a whole-program proof). The prior resident-service target suite exited 0 (`/private/tmp/q35-resident-service-target-20261124.log`). The exact non-loadable Haiku cross-build passed (`/private/tmp/q35-resident-host-final-build-20261124.log`, driver SHA-256 `4cfbc75aaddc80420f6dbf84e0a70c2bea896018bbf3b82eabd9b9032d758148`), while the updated full suite is running (`/private/tmp/q35-resident-host-final-target-20261124.log`); focused ASan/UBSan tests passed. Host template installation, real audit and graph-session ownership, loadable driver integration, compute startup, clean stop and no-reboot recovery remain unfinished. The safety audit still scans the fleet; no decode speed is measured or claimed. No card was accessed. Continue only the resident rewrite and recovery, then benchmark and assistant integration.

> **Resident worker service linked offline (2026-11-24 UTC):** a separate RV32 shared-role entry now composes compact command receipt, the device graph entrypoint, per-core mailbox/role/queue transitions, fixed-tree completion and a root candidate record. The root waits for an exact sequence/epoch acknowledgement before forwarding another command; the future kernel owner must audit all workers and faults before writing it. Candidate receipt, acknowledgement and fanout are not evidence that every sender observed successful NoC completion. A simulated 120-worker test covers two command cycles through the real service state machine, delayed/failing peers, malformed commands and candidate/ack validation; the graph callback is simulated and no inference is performed. The real worker code and existing matrix graph link together in a reproducible offline witness (`build_qwen35_resident_service_witness.sh`) with no unresolved imports or unsupported atomics: primary text 57,192/57,344 bytes and dispatch 23,120/23,552 bytes, leaving only 152 and 432 bytes respectively. The conservative graph stack envelope is 7,008/8,192 bytes including a 1,024-byte allowance; this is not a whole-program proof. The current stable-driver build does not load this witness; model/template installation, host submission/ack, independent sender-fault audit, startup, clean stop and no-reboot recovery remain unfinished. The prior lifecycle regression reached its final PASS marker (`/private/tmp/q35-resident-lifecycle-target-20261124.log`), though its process exit status was not observed because the session handle disappeared. The updated full target suite is running (`/private/tmp/q35-resident-service-target-20261124.log`); focused service/lifecycle ASan/UBSan tests and the standalone link passed. No card was accessed and no model output or decode rate was established. Continue only the resident rewrite and recovery, then benchmark and assistant integration.

> **Resident completion and readiness gather, offline (2026-11-24 UTC):** the new resident lifecycle coordinates a completed local graph through a full-worker completion barrier, validates/resets each worker's real mailbox/role/queue state, runs a readiness barrier, then gathers receipts up the fixed tree. The gather is necessary because a parent can finish forwarding a release before its descendants consume it; immediately sending the next token could otherwise overwrite that release. Two successive lifecycle cycles passed on all 120 simulated workers in both ordinary and paired/shared-barrier modes, including a deliberately delayed child. Missing graph completion and failed local queue readiness retain the run. A separate ASan/UBSan test exercises the actual mailbox and role/queue checks; an RV32 probe compiles the actual worker mailbox, NoC transport and lifecycle composition (not linked or run). A deliberately delivered NoC send that reports failure showed that root can still receive the gather while the sender retains its fault. Therefore `Gathered` is explicitly only a candidate, not authority to report clean completion, reuse the fleet or unload; an independent sender-fault mechanism or audit is still required. The lifecycle, worker receive/forward loop, host submission and recovery remain unconnected, and the driver remains non-loadable. The previous checkpoint's full target suite exited 0 (`/private/tmp/q35-resident-dispatch-target-final-20261124.log`) using the workspace's existing modified target compile probe. The current non-loadable Haiku cross-build passed (`/private/tmp/q35-resident-lifecycle-build-20261124.log`; driver SHA-256 `ca2073ee10566e511b0c0bb7a73e66217ca83cfe14ec5c86a3d755cb74b6266f`, unchanged because the new lifecycle probe is not linked); its full target suite is running (`/private/tmp/q35-resident-lifecycle-target-20261124.log`). Focused tests and the standalone RV32 probe passed separately. No hardware was accessed, no graph was actually executed in this test, and no output or decode rate was established. Continue the resident rewrite and recovery, then benchmark and assistant integration.

> **Resident token fanout started, offline (2026-11-24 UTC):** the current graph remains resident across tokens, but its host publisher still stages and triggers all 120 workers per token and the completion path polls, audits and acknowledges all workers. Sparse updates still issue seven descriptor-word writes per worker in the simulated warm path; these are operation counts, not a measured rate. A new 64-byte dynamic token command can be validated and expanded against each worker's installed graph descriptor, then sent once per fixed parent/child tree edge through the existing NoC1 barrier transport. The one-shot fanout retains uncertainty on a failed send. The 120-core simulated test compares every reconstructed descriptor to the existing graph builder and rejects stale, torn, corrupt, out-of-range and partial-fanout cases; normal and paired-recurrence variants pass with ASan/UBSan. A real RV32 compile probe instantiates the Blackhole NoC transport and descriptor expansion; it is not linked into the service. The prior full scratch-transfer regression exited 0 (`/private/tmp/q35-held-transaction-target-20261124.log`) using the workspace's existing modified target compile probe. A regression for this checkpoint is being rerun after an earlier run was disrupted by modifying its build script while it was executing. Crucially, host submission, resident-worker receive/forward, device completion/ack aggregation, stop/fault recovery and the new command are not connected: the current runtime still has the 120-worker host loops and remains non-loadable. The Pioneer answers SSH in Haiku; CPU-only stable-driver metadata reports driver55 generation4, cold0 and active_owner0, but the complete idle, diagnostic, model-hash and recovery-bundle preflight must be repeated immediately before card use. No card was accessed, no model output or decode rate was established. Continue the rewrite and recovery, then benchmark and assistant integration.

> **Bounded held-fleet scratch transfers, offline (2026-11-24 UTC):** capture, staging, output inspection and restoration now open a scratch-transfer transaction under the exact retained session and bank claim, audit all 120 held cores at entry and exit, and sample worker zero's route, clock, reset and NoC together with the session, lease and host page before each 4 KiB transfer. Any failed boundary or page check retains the scratch owner and claim; a failed or uncertain page transfer is not retried. Previously every page scanned all 120 workers: the 2,720 capture/stage/restore/readback pages alone implied at least 23,500,800 NoC status reads. The new path samples one worker per page plus boundary and other audits; this is a code-path comparison, not measured load time or decode speed. As before, point-in-time samples do not prove firmware exclusion between checks. The actual qualification scope simulation passed capture/stage/restore, verified no per-page fleet reselection, detected a non-root core failure at the closing audit, and rejected loss of root/owner; scratch simulations covered failed entry and exit, transfer failures and full restoration. The snapshot service integration simulation passed. Snapshot and dedicated non-loadable Haiku cross-builds passed (driver SHA-256 `ca2073ee10566e511b0c0bb7a73e66217ca83cfe14ec5c86a3d755cb74b6266f` and `ccd0ea5e968a9ecabdd1de26dcdc97cf9b07a1037946959e2462bd2a2d0789f7`). The full target suite exited 0 (`/private/tmp/q35-held-transaction-target-20261124.log`) using the workspace's existing modified target compile probe; the final non-root closing-audit test passed separately. No hardware was accessed. Compute startup, role-image staging, clean stop and no-reboot recovery remain incomplete; no output or decode rate was established. Continue only the Tenstorrent-style rewrite, then benchmark and assistant integration.

> **Held scratch admission connected, offline (2026-11-24 UTC):** the non-loadable fixed-projection transaction can now observe each selected held worker using the same guarded route, clock, reset, NoC FIFO and outstanding-request checks used for the tag0021 fleet qualification. This is restricted to the exact locked diagnostic owner with a retained PCI reservation, prepared 120-core fleet, matching bank source, idle lease and host page, and either no service or a held/closed service. It permits the existing scratch capture/stage/restore path to progress rather than rejecting every held-core check. The actual borrowed scope passed 120 selected-core simulations and rejected a wrong core, active NoC request, wrong reset, disabled clock and lost owner/firmware; the actual qualification admission separately rejected changed PCI, bank, session, fleet and lease metadata. The current implementation sweeps all 120 cores before every page transfer. Capture, staging, restore and restore readback cover 2,720 pages, implying at least 23,500,800 individual NoC command/outstanding-register reads from the 72 reads per core, before other checks; this is a code-path count, not a measured time or decode rate. Reduce that preflight overhead with a properly scoped held-fleet transaction and per-transfer checks before a physical trial. These are bounded samples, not proof against future firmware activity. Scratch admission explicitly denies role-image reads and writes; role image staging, stackless release, clean stop and recovery remain independently incomplete; init still rejects loading. The latest non-loadable snapshot cross-build passed (driver SHA-256 `afe14abe062855a9145a1d79c97fa5bf4d81ec0265c592108d89a05ce6e21fa9`), and the dedicated variant cross-built (driver SHA-256 `cee0628352df680b8320bc96217edfcf61c98a6a0bce6185e9c6453288a4a833`). The full target suite exited 0 (`/private/tmp/q35-held-scratch-target-20261124.log`) using the workspace's existing modified target compile probe; final focused owner/source and 120-core checks passed separately. The exact final snapshot source also cross-built with the same driver hash. No card was accessed; no compute launch, model output or decode speed was established. Continue the rewrite and recovery, then benchmark and integrate the assistant.

> **Observed in-flight projection admission, offline (2026-11-24 UTC):** the non-loadable snapshot rewrite now checks the exact running diagnostic/program/scratch and retained PCI reservation, requires the actual binding's 120-core release/handoff/running-image ledger with no stop or hold underway, and samples the root's reset, clock and selected routes before and after the check. Unlike an idle-fleet check, this admits the diagnostic's active NoC requests. The actual binding/scope ASan/UBSan simulation passed positive admission and denial for missing startup flags on cores 0, 37 and 119, early stop/hold/restore, missing or changed owner, invalid route, disabled clock, wrong reset, missing firmware identity and wrong service state; it did not touch hardware. The first focused run found that generic inspection admission also allowed an installing service; the final version explicitly requires Ready and passed. The non-loadable Haiku cross-build passed (driver SHA-256 `5cca8b23de0db3a293e83ed913bcc404f19e6130601db44f414960416d1baaba`). The dedicated non-loadable variant also cross-built (driver SHA-256 `cee0628352df680b8320bc96217edfcf61c98a6a0bce6185e9c6453288a4a833`). The full target suite exited 0 (`/private/tmp/q35-running-ledger-target-20261124.log`) using the workspace's existing modified target compile probe; the last route/clock and lifecycle focused cases passed separately. These are bounded host and point-in-time observations, not proof that firmware cannot change state. Next implement held-fleet and stackless-start admission using the tag0021 observed lifecycle and the actual snapshot owner; connect compute startup and clean stop with partial-start fault retention before a uniquely tagged hardware qualification. The held-fleet, startup, clean-stop and recovery gates remain incomplete and init still rejects loading; no compute launch, physical projection, model output or speed was established. Continue the rewrite and recovery, then benchmark and integrate the assistant.

> **Projection launch permits active workers, offline (2026-11-24 UTC):** the fixed-projection service now performs its fleet-readiness check before publication, then switches to a separate in-flight check before the first command write is attempted. This avoids asking for idle/quiet workers after earlier shards may already have started, while preserving the final all-worker receipt/queue audit. The actual Haiku scope binds the in-flight check to its exact running qualification, program, scratch owner and retained session; its independent physical traffic permission still denies the path, so this does not enable hardware. Simulated 120-worker runs passed with an idle-only check that rejects any attempt to reuse it after publication. Loss of permission before the first write or after workers 0 and 37, and an ambiguous first publication that writes then returns failure, all retained the owner without publishing another worker. Routed and normal/snapshot scratch-restoration simulations passed. The non-loadable Haiku cross-build passed (driver SHA-256 `a44e6c9ea09cbe946f67c7821fbf9144c5f17d61ac0adea40c1e1082abacc0ce`). The full target rewrite suite exited 0 (`/private/tmp/q35-projection-inflight-target-20261124.log`) using the workspace's existing modified target compile probe; focused tests separately passed the later first-publication recheck and injected failures. Next connect the in-flight permission to the actual retained session, all-core release ledger, fixed program and scratch claim, with per-core route/receipt checks that allow the diagnostic's own NoC traffic; do not treat a point-in-time idle sample as permanent firmware exclusion. Qualify compute startup and clean stop using the proven tag0021 reader/writer lifecycle, with a uniquely tagged candidate and staged recovery. Physical in-flight ownership, compute launch, recovery, actual output and speed remain unverified. No card was accessed. Continue the rewrite and recovery, then benchmark and integrate the assistant.

> **Signed all-core fixed projection fixture, offline (2026-11-24 UTC):** the rewrite's fixed Q4_K qualification now generates alternating positive and negative weights and outputs within every worker's 16-row group, with changing nonzero Q4_K minimum corrections. The exact FP32 oracle checks every output sign as well as its magnitude. Independent canonical GGUF Q4_K decoding and concurrent 120-worker reader/compute/writer simulation passed; deliberate loss of an output sign and omission of the affine minimum were rejected. Simulated routed-service and scratch-restoration integrations passed, including the snapshot variant. The non-loadable Haiku cross-build passed (driver SHA-256 `99617bbef8bc54fd2d295fdf23cdf84614b81962b3ce64011968f8912aca923b`); the full target rewrite suite exited 0 (`/private/tmp/q35-signed-projection-target-suite-20261124.log`) using the workspace's existing modified target compile probe. The prior physical tag0021 used the exact resident reader/writer code and cleanly restored 120 cores but held all compute processors; connecting and qualifying the compute launch is still required. No card was accessed, no physical projection or model output was established, and no decode throughput was measured. Continue only the rewrite and recovery, then benchmark and integrate the assistant.

> **Retained host identity witness, offline (2026-11-24 UTC):** the non-loadable snapshot build now has a metadata-only fabric recovery scope bound to the exact owner, exclusive inspector, context, mapping, PCI reservation, generation, thread, team and recovery ticket. Sanitizer tests cover the live-owner and separately retained-owner cases and rejection of changed identities or lost reservation/ticket. The scope deliberately rejects every fabric recovery admission: it is not connected to a live operation and host identity does not establish firmware or other device-writer exclusion. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `13899abbda9e9e8b55357c8146d5d4b09e028bc57b4ec5f210286ee01cf95539`); the full reload suite exited 0 (`/private/tmp/q35-fabric-host-scope-reload-20261124.log`); it started before the last focused test additions, which passed separately. Source inspection clarifies the prior PCI-release note: in this checkout `unregister_node` calls `DeviceRemoved` even when it returns `B_BUSY`, and `register_node`'s duplicate check ignores nodes marked removed. Thus delayed node destruction alone does not block a new reservation in these sources; actual kernel version and competing claimants still matter. The physical scope, fabric-specific guard proof, scratch restoration and live controller routing remain unfinished. No card was accessed and no inference or decode speed was measured. Continue only the rewrite and recovery.

> **Retained PCI reservation for fabric recovery, offline (2026-11-24 UTC):** the non-loadable snapshot session records its PCI reservation after successful `reserve_device`. The retained fabric transaction now requires that record and a not-yet-attempted release at admission and around every stage. Both normal teardown and generic reset completion use a one-shot unreserve helper that invalidates the record before the uncertain call; a failed unreserve retains the context and cannot be automatically replayed. Sanitizer tests passed successful and failed release, rejection of repeat release, lost reservation during the transaction, and the composed real-owner sequence. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `7c973e7b37e66be3ce09a784e2ee63c50bf92bcfe1a5cb5898104e3454bf99d1`); the full reload suite exited 0 (`/private/tmp/q35-pci-reservation-reload-20261124.log`). Haiku `pci_unreserve_device` requests device-node removal but returns `B_OK` even when `unregister_node` reports `B_BUSY` and destruction is pending; a successful return alone is not proof of immediate destruction. Before completing recovery, verify that the removed reservation no longer blocks a new claim under the device-manager semantics and preserve the cold owner on uncertainty. This tracks host-driver ownership under the lock, not firmware or external writer exclusion. The physical scope, fabric-specific guard proof, scratch restoration and live controller routing remain unfinished. No card was accessed and no inference or decode speed was measured. Continue only the rewrite and recovery.

> **Guarded recovery mapping close, offline (2026-11-24 UTC):** after successful fabric reset, fleet/L2/DMA audits and private ARC-view retirement, the retained-context transaction now verifies both selected translation routes, restores the saved host-DMA and worker TLB entries, and closes the seven mapping areas under the recovery ticket. It retains the context, retired fabric owner, mapping object, PCI reservation and cold latch; it does not claim scratch restoration or completed driver recovery. Any failed TLB restore, lost authority or uncertain area deletion makes close one-shot, and ordinary close also refuses a partial Q35 close. Focused ASan/UBSan tests passed persistent/transient authority loss, both dropped TLB restores, every failed area deletion, invalid or aliased area IDs, and successful restoration; the composed transaction test passed in simulation. The first Haiku build failed on misleading indentation; after correction the non-loadable snapshot build passed (driver SHA-256 `143395ffcba9cc975744be9494a490d0c54ff36dad7de89431ec287f5b943203`). The full reload suite exited 0 (`/private/tmp/q35-guarded-close-reload-20261124.log`); it began before the final area-alias checks, which passed separately. The physical scope, fabric-specific guard proof, scratch restoration and live controller routing remain unfinished. No card was accessed and no inference or decode speed was measured. Continue only the rewrite and recovery.

> **Guarded fabric recovery audits, offline (2026-11-24 UTC):** the retained-context transaction now uses Q35-specific fleet, L2CPU and host-DMA audits that recheck the recovery ticket/scope around individual PCI and MMIO accesses. The fabric owner's ARC transport, reset-unit access, tile coverage and retirement use those guarded PCI/source checks as well; an observed transient authority failure is latched and never resumed. Sanitizer simulations passed normal 120-worker audits, persistent and transient permit loss at representative PCI/MMIO boundaries with no subsequent simulated device access, busy DMA/PCI, altered routes, queue interruption and composed sequence failure retention. The existing non-Q35 post-reset mapping regression also passed. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `1f40eaf768f87ed7e31d640f2e6ab4ec442e349782ae4a07b6392b0e895d2ad2`); full reload suite exited 0 (`/private/tmp/q35-all-recovery-fenced-reload-20261124.log`) and began before the final added sleep-failure test, which passed separately. The scope must still establish actual physical ownership and exclude conflicting firmware writers; the fabric-specific recovery proof, mapping close, controller routing and model-scratch restoration remain unfinished. No card was accessed, reset was not physically tested, and no model output or decode speed was established. Continue only the rewrite and recovery.

> **Fabric sequence attached to retained context, offline (2026-11-24 UTC):** the non-loadable snapshot driver now has a `PioneerStoreContext::RunQ35FabricRecovery` transaction that attaches the actual fabric owner before its first operation, executes the fixed clock/reset/120-worker sequence, audits the fleet, L2CPU state and host DMA, and retires the ARC views. The retained context, mapping, PCI reservation and cold latch survive even on success; the result is not presented as an ASIC reset or a completed recovery proof. It checks the owner, mapping, ticket and scope around every stage and never replays a partial sequence. Sanitizer tests exercised every stage failure and scope rejection; a separate composed test ran the actual owner with simulated ARC, topology and mapping, including a failure after retirement. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `b6ae04e08f59b320722b94b0826d5a87cc01d6af2cbb152b5831ab29fa30313c`). The reload suite exited 0 (`/private/tmp/q35-fabric-transaction-reload-20261124.log`); it began before the final identity and focused test changes, which passed separately. The current scope denies physical access and no driver operation calls this transaction. The existing fleet/L2/DMA audit internals are only fenced at stage boundaries; continuous ticket and ownership fencing, a live scope, fabric-specific guard proof, scratch restoration and controller routing remain unfinished. No card was accessed and no inference or decode rate was measured. Continue only the rewrite and recovery.

> **All-120 fabric reset coverage, offline (2026-11-24 UTC):** the retained recovery owner now checks that its exact twelve logical worker columns and ten rows map uniquely to the pinned P100 physical-column mask, with no harvested or translated-out rows or columns. The check is repeated during the per-worker pass alongside existing live source-table and NoC route checks. Route observation now revalidates admission between individual NoC reads, stopping when coverage changes before any subsequent device access. ASan/UBSan simulations passed valid 120-worker traversal, missing/aliased/harvested translations, and coverage loss at workers 0, 63 and 119. The real non-loadable Haiku snapshot cross-build passed (driver SHA-256 `2b5407bb3439b0e45bd9ff8eb2ed50177cc2adfb486754bb642dd62f8f28283b`); full reload regression exited 0 (`/private/tmp/q35-fabric-fleet-coverage-reload-20261124.log`). A subsequent focused sanitizer run used the real translation decoder and the captured P100A table instead of simulated coordinate translation; it also passed. The checked topology matches the pinned Blackhole P100 documentation and the existing hardware-observed topology table. This still requires a real locked ownership scope and a fabric recovery controller before hardware reset, and does not establish reset recovery, model output or speed. No card was accessed. Continue only the rewrite and recovery.

> **Fabric ARC queue drain check, offline (2026-11-24 UTC):** the retained recovery owner now stores the final acknowledged automatic-clock query receipt. After fresh fleet and host-DMA audits, retirement temporarily selects the ARC CSM route, compares the queue descriptor and empty header twice to that receipt, and verifies restoration of the selected worker route before unmapping. It issues no queue command or notification. Changed descriptors/headers, changes between samples, lost guard tickets and effective dropped TLB writes retain the owner with no retry; successful simulated retirement leaves the worker route restored and queue writes unchanged. The scope must still prove exclusive writers and card identity: two stable samples do not establish lifetime exclusion. Focused ASan/UBSan tests and the non-loadable Haiku snapshot cross-build passed (driver SHA-256 `7882558fe48cf6e6736cd2ee82b2d7a32e5412ed0c3e1e25ae8f488e08d7e44d`); the reload suite passed (`/private/tmp/q35-fabric-drain-audit-reload-20261124.log`). The pinned [Blackhole coordinate description](https://github.com/tenstorrent/tt-isa-documentation/blob/8a34e25e04d1ad7dd129ac9231e126b85923fac3/BlackholeA0/NoC/Coordinates.md) documents the same 120 translated P100 worker locations as `PioneerWorkerX/Y`; the existing topology builder also verifies unique expected physical columns and unchanged source tables. This establishes a topology basis, not live writer exclusion or a recovery authorization. No card was accessed, no controller was run, and no inference or speed was measured. Continue only the rewrite and recovery.

> **Fabric recovery mapping retirement, offline (2026-11-24 UTC):** the retained ARC owner now invalidates earlier fleet/DMA audits when automatic clock mode is verified after its reset sequence. Its new one-shot retirement requires fresh fleet and host-DMA audits, the exact selected read-only worker route, a still-valid guard ticket, stable PCI/source identity, and an independent scope proof covering completed ARC traffic, writer exclusion and identity. It deletes the four private views in order and permits the surrounding mapping to close only after all succeed; a lost proof, wrong route or uncertain deletion permanently retains the remaining resources. ASan/UBSan simulation passed admission, stale/partial audits, bad routes, source loss, every deletion failure and ticket loss after each deletion; the latest non-loadable Haiku snapshot cross-build passed (driver SHA-256 `2a36f25f641c6e9ec4356c61febe381f881d3f1f7e9f5a7c68441929e4077889`). The actual compile scope denies retirement and no real controller invokes it: physical queue-drain and ownership proofs, a live recovery controller and clean reset remain unfinished. The broader reload suite exited 0 (`/private/tmp/q35-fabric-retirement-reload-suite-20261124.log`); it began before the final focused test changes, which passed separately. No card access, model output or decode throughput was measured. Continue only the Tenstorrent-style rewrite and recovery.

> **RISC reset-unit observation passed on hardware (2026-11-24 UTC):** dedicated tag `2026112400030023` inspected the held 120-core fleet and sampled the eight fixed ARC reset-unit words twice; all read `ffffffff`, the temporary TLB route restored, and the empty session ended cleanly. Stable driver55 returned idle at generation4 without reboot, with no Q35 lock or inference process and the pinned driver/guard hashes. Both complete model hashes matched before touching the card and again in an independent post-run check. The tag is consumed. Evidence: `benchmarks/qwen35-risc-sample-20261124-af/RUN.md`. This supports only the observed baseline, not reset-write authority or a verified recovery. No model inference, valid warm output, or decode throughput has been established. Continue only the Tenstorrent-style rewrite and recovery.

> **Fixed read-only RISC reset-unit qualification, staged (2026-11-24 UTC):** dedicated tag `2026112400030023` adds a one-shot sample of the eight fixed ARC reset-unit words following held-fleet inspection. The sampling has no user-selected address and issues no reset or inference; uncertain TLB restoration retains the owner and cold latch. The dedicated Haiku build passed (driver SHA-256 `ef3ec14e432cd71f0c58b5c30ca4c56c4fc67fd32dc74b41ac0e37973918b893`, client `930ad7bc907bda364c5edb5f6520e649f947bb09ebb9f280303fbe074d4af918`). The full reload suite and focused ASan/UBSan fail-stop control tests passed on simulated hardware. The candidate, client, wrapper, recovery helper and hash-verified stable restore bundle are staged at `/boot/home/pioneer-q35-risc-sample-20261124-af`; the card observation has not yet been run. CPU-only status showed stable55 generation 2, no active owner, no inference processes and no Q35 lock. Full model hash verification is in progress. This does not establish a no-reboot recovery, model output or throughput; continue only the rewrite and recovery.

> **Fabric recovery clock checks and tile NoC guards, offline (2026-11-24 UTC):** the Q35-only ARC mode now permits the fixed read-only AICLK query. The retained owner requires an automatic-mode baseline before forcing the clock, reports and requires 250 MHz/forced mode before touching the eight reset words, and verifies automatic mode after releasing the force. Before each tile reset write or read, it checks both NoC logical routes and samples both NIUs for enabled clocks and empty enabled request FIFOs; disabled clocks or busy FIFOs stop before tile access. ASan/UBSan simulations passed full sequencing, bad baseline/forced/restored clock states, both disabled NoCs, both busy FIFOs, wrong routes, retained failures and existing ARC queue compatibility. The non-loadable Haiku build with real adapter instantiations passed (driver SHA-256 `c457424aef534a3b8589a6d78da47c1ea9ed650fd72c7210f3d6405d041012de`). The full dataflow regression for `bc1143b377` passed (`/private/tmp/q35-fabric-reset-suite-20261124.log`), as did the full reload regression for `7dae407877` (`/private/tmp/q35-fabric-120-reload-suite-20261124.log`). The current reload suite is running in session `75337`; the dataflow suite for `7dae407877` is session `20436`. A CPU-only SSH status check reported stable driver55 generation2, `cold0 active_owner0`, no Q35 lock and no 27B diagnostic process; no card access or model hash was performed. The physical ownership scope, live controller, PCI/NoC audits, reset-unit readback assumptions and mapping retirement remain unfinished. No inference or throughput was measured. Continue only the rewrite and recovery.

> **120-worker soft-reset pass, offline (2026-11-24 UTC):** the non-loadable fabric owner now maps a writable tile-reset aperture and, after NoC reinitialization, writes the upstream `0x47800` value to each of 120 independently selected worker routes, then rereads every worker in a second pass before permitting the RISC reset-unit release. Each access rechecks ticket, PCI identity, topology, route ID and externally supplied coverage/exclusion; a partial write or route failure retains the owner and prohibits retry. This is unicast rather than the upstream broadcast, and its physical coverage must still be established. ASan/UBSan simulation passed all 120 routes, representative dropped writes across all four bitmaps, wrong-route and second-pass corruption, plus hold/release faults. The actual adapter was instantiated in the deny-all non-loadable Haiku cross-build (driver SHA-256 `cb5c8e2578f573025406df1323f845f4fc60fdf9c853d074ccff935a97b60a1e`). The full dataflow suite for `2debc51fc2` exited 0 (`/private/tmp/q35-fabric-owner-suite-20261124.log`), and the full reload suite for `bc1143b377` exited 0 (`/private/tmp/q35-fabric-reset-reload-suite-20261124.log`). Dataflow suite sessions `5635` and `20436` and reload session `84034` remain running for the reset and current tile changes. No hardware was accessed. The actual coverage/ownership scope, live recovery controller, post-reset audits and safe retirement remain absent; the reset-unit all-ones readback assumption is not yet verified on this card. No inference or speed was established. Continue only the rewrite and recovery.

> **Eight Tensix RISC reset-unit words, offline (2026-11-24 UTC):** the retained, non-loadable fabric ARC owner now maps the actual ARC reset-unit aperture, requires the forced-clock phase before writing the eight RISC reset words to zero, and requires a separately supplied all-tile-held proof before writing them to `0xffffffff`. It checks the saved TLB, writable ARC route, ARC boot word and each register before/after the one-shot writes; any uncertain write or route change poisons the owner and preserves the mappings. Its fixed firmware messages cannot advance past these steps. Simulated ASan/UBSan tests passed for the full ordering, each of the eight dropped hold and release writes, wrong initial register/boot state, denied phase, timeout, mapping failure and scope loss. The target build explicitly instantiates the real mapping adapter under the deny-all compile scope and passed (driver SHA-256 `cdcf8581b1abfcd43af7af182d64862d6bc8d3c0e1d70033b245b6322057cb04`). The full reload suite for `2debc51fc2` passed; the updated reload suite is running in session `97461` at `/private/tmp/q35-fabric-reset-reload-suite-20261124.log`. Isolated dataflow suites are running in sessions `61294` (prior owner) and `5635` (current reset code; workspace's modified target compile probe copied). Actual tile soft-reset/broadcast, the physical phase scope, live recovery ioctl, post-reset route/state audit and retained-map retirement are still missing. No physical reset, inference or speed was measured. Continue only the rewrite and recovery.

> **Fabric ARC owner retained by rewrite context, offline (2026-11-24 UTC):** the non-loadable snapshot driver now has a context-owned ARC recovery object that retains its exact ticket and actual post-reset queue/notification mappings, admits the four fixed messages in sequence through a separately supplied physical-phase scope, and poisons itself on any uncertain queue operation. The normal session-end, unsafe-state, generic-reset and generic-finish guards retain this owner instead of releasing the context. ASan/UBSan simulations exercised the real mapping adapter with wrapped queue pointers, wrong ticket, denied phase, failed/aliased mappings, timeout and lost scope, plus the extracted actual lifecycle guards. The earlier full reload suite for `aa5c45bb1a` exited 0; the updated reload suite is running in session `3622` at `/private/tmp/q35-fabric-owner-reload-suite-20261124.log`. The complete isolated dataflow suite for these changes is running in session `61294` at `/private/tmp/q35-fabric-owner-suite-20261124.log` (with the existing locally modified compile probe copied). The non-loadable Haiku snapshot build instantiates the real adapter under a deny-all compile scope (driver SHA-256 `8e08d09f9d5bee1f73931f023b22b0f7f92689dfc65a813215bfff6f9ebb561a`). No real scope or recovery ioctl constructs the owner: reset-unit writes, tile reset, NoC reinitialization audits and safe retirement remain unfinished. No hardware or throughput test was performed. Continue only the rewrite and recovery.

> **Fixed Tensix-fabric ARC messages, offline (2026-11-24 UTC):** the shared strict ARC queue has a separate opt-in Q35 recovery mode that admits only `0x33/250`, `0xaf/0`, `0x20/0` and `0x33/0` on kernel queue 0. It writes the clock argument into request word 1 and preserves the existing fail-stop behavior on uncertain queue/TLB operations. The existing application and other recovery modes reject these messages and nonzero arguments. ASan/UBSan simulations passed for every request/response wrap pair, a complete four-message exchange, invalid requests and dropped queue/TLB writes and timeouts; the existing ARC queue compatibility suite passed. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `dcdb5232f66ebb2360664d6bfbbd387010696072b84a293ad08619eff0efbc72`). The reload regression is running in session `56764`, log `/private/tmp/q35-fabric-reload-suite-20261124.log`. The complete isolated dataflow regression for `c5a2253b93`, including its delta test, exited 0 (`/private/tmp/q35-delta-l2-suite-20261124.log`; existing locally modified compile probe copied into the isolated tree). Queue support does not enforce reset ordering or provide a retained-owner controller, register writes, broadcast, post-reset audits or physical recovery. It is not connected to a live Q35 recovery operation; no card, inference or speed was measured. Continue only the resident rewrite and recovery.

> **Tensix-only recovery sequence located (2026-11-24 UTC):** pinned upstream v18.5.0 firmware tests specify a complete sequence that holds the eight Tensix RISC reset-unit words, sends firmware messages `0xaf` and `0x20`, reasserts per-tile soft reset, and restores RISC reset and clock control. This differs from the failed ASIC+DMC reset and may avoid that PCIe reset path. `REINIT_TENSIX` clears NoC translation and reprograms nodes beyond Tensix, so existing routes and retained state need fresh audit; the upstream test proves only its own scratch-bit check, not this Pioneer's recovery. The installed firmware family is not a binary hash. Details and requirements for connecting the real recovery owner are in `QWEN35_TENSIX_FABRIC_RECOVERY.md`. No card was accessed; this sequence is not implemented or qualified and inference and throughput remain unproven. Continue only the rewrite and recovery.

> **Recurrent Q/K normalization corrected, offline (2026-11-24 UTC):** the resident delta worker previously used `1/sqrt(sum + epsilon)`, which differs materially from Qwen3.5's `1/max(sqrt(sum), epsilon)` for small vectors. It now accumulates FP32 square products in software binary64, rounds the sum to FP32, applies the reference norm clamp, and scales the normalized query separately. ASan/UBSan tests passed for zero and small-to-large inputs against an independent host reference, and for the delta program. The new delta test is included in the full target regression, running in session `84836` at `/private/tmp/q35-delta-l2-suite-20261124.log` with the workspace's existing modified target compile probe. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `12032a7d357bb746b954c5e0a2c0300d5d3b7a72baf1cfc7fa6909d6e6c14a6f`). No hardware was accessed and no inference or speed was established. Continue only the resident rewrite and recovery.

> **Audited graph-fault close path connected, offline (2026-11-24 UTC):** a graph that settled its fault audit previously entered close without the clean-stop marker, so the snapshot scope denied the role/compute stop even after the exact retained graph was authorized to close. The service now records a distinct audited-fault stop phase, preserves it across a partial-stop retry, and the scope connects both clean and failed role stop, compute stop and held-state checks to the exact promoted graph owner and run. The independent physical fault-audit proof still denies hardware access; this is not yet no-reboot recovery. ASan/UBSan simulations passed for a published graph with a failed worker, all-core fault acknowledgement, partial-close retry, the actual shared binding and snapshot PCI adapter; normal and dedicated variants also passed. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `65e2b93d87912553eb686c7e912c3faf897159034e2884ef2e434a228abfa2e3`). The full isolated regression is running in session `73270`, log `/private/tmp/q35-fault-close-suite-final-20261124.log`, with the existing locally modified target compile probe copied into the test tree. An earlier suite was terminated after discovering its test fixture used the wrong previous sequence; the corrected focused test passed. No card was accessed and no model output or speed was measured. Continue only the resident rewrite and recovery.

> **Uncertain inspection routes retained, offline (2026-11-24 UTC):** a failed fleet or host-DMA worker selection could previously issue another route selection even if the first TLB programming had only partly succeeded. The actual inspection helpers now report restoration uncertain without another selection; their existing callers retain the owner on that condition. ASan/UBSan simulations passed for the held-fleet sampler and normal, snapshot and dedicated shared bindings, including a partial selection and no retry. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `3b1fcd10e06058c92ca01f9c83ae0a074c1895e91969b0c681f4108a2cc6f076`). The full target regression for `04aff9a439` exited 0 (`/private/tmp/q35-affine-qualification-suite-20261124.log`), using the existing locally modified target compile probe; it predates this change. Inspection of pinned upstream KMD also distinguishes the last firmware reset trial (`0x56`, argument 3: ASIC plus DMC/M3) from UMD's default timer-triggered ASIC reset; both Haiku methods have failed without the optional preceding link reset. This is not proof of a cause or fix. No card was accessed, and physical no-reboot recovery, inference and throughput remain unverified. Continue the resident rewrite and recovery.

> **Retained role-RAM sources bound to recovery owner, offline (2026-11-24 UTC):** the real snapshot binding can now identify the exact retained reader/writer RAM allocations for a captured worker, or explicitly identify an uncaptured worker, through the same fleet recovery owner that captured them. The scope independently requires the correct session, firmware, held fleet and reset-continuity/uncaptured-tile protection before returning those sources; those physical proofs still deny the path. The actual 120-core recovery ledger passed ASan/UBSan checks for exact per-core pointers, uncaptured cores, wrong storage, out-of-range cores and owner retirement; the actual shared binding passed denial checks. The Haiku snapshot cross-build passed and remains non-loadable (driver SHA-256 `57b8f02ad8e4da7920d73e046e8b3f7411ed9f26de4cf8e9dd0b0bad5ddeca88`). The full target regression for `04aff9a439` is running at `/private/tmp/q35-affine-qualification-suite-20261124.log` with the workspace's existing modified compile probe. No card access, no-reboot recovery, inference or decode speed was established. Continue only the resident rewrite and recovery.

> **All-core Q4_K qualification now tests affine minima, offline (2026-11-24 UTC):** the actual fixed projection fixture previously encoded zero Q4_K minimum terms, so a compute path omitting the affine correction could pass. Its weights now use nonzero minima varying across all eight Q4_K groups, with quant values adjusted to retain the same exact, distinct output for each of 1,920 rows. The simulated matrix model includes the activation-sum/minimum correction. A deliberate omission of that correction produces rejected output even when all role operations succeed. ASan/UBSan passed for the 120-worker fixture, the service and route integrations, and both normal and snapshot scratch/restore integrations. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `f3659ecd94d02bb8dbb1be021199b2cd0b05a63a01a759c1708762bc28f288be`). This strengthens the future hardware projection qualification; no physical card, model inference or decode-rate result is claimed. Physical ownership and no-reboot recovery remain unfinished. Continue only the resident rewrite and recovery.

> **Authenticated real-model rewrite layout check, offline (2026-11-24 UTC):** the pinned 4B GGUF was independently SHA-256 checked and passed a new opt-in rewrite test that uses the actual packed plan and tiled page reader. It checked 19 embedding tokens across the seven shard boundaries (3,040 Q6_K panels) against the original GGUF block decoder, and sampled one tile from each of four distinct real tensors per Q8, Q4_K, Q5_K and Q6_K format through the rewrite's simulated SFPU unpack and affine paths. The check passed with ASan and UBSan. The model file is not included in the test or Git. This is CPU reference validation and SFPU simulation only; it is not Work inference, a physical projection, a speed measurement, or proof of a full decoded response. The full isolated target suite for `7b583ff505` exited 0 (`/private/tmp/q35-snapshot-fleet-hold-suite-20261124.log`), using the workspace's existing modified target compile probe. To repeat the real-model check on macOS, compile `tools/pioneer/tests/pioneer_qwen35_real_model_layout_test.cpp` together with `tools/pioneer/PioneerModelWeightCache.cpp` using C++17 and `-ffp-contract=off`, then run the binary with the authenticated GGUF path. Continue only the resident rewrite and recovery; physical ownership and no-reboot recovery remain unfinished.

> **Snapshot startup observation separated from authority, offline (2026-11-24 UTC):** the actual shared binding now collects bounded running compute-mailbox/queue and reader/writer PC samples before asking the existing runtime safety proof to authorize readiness. An exact-binding marker makes the observation visible only during that locked call; it is cleared before return. The observation requires the attached exclusive owner, current firmware and the installing/ready/running service, and does not grant a command, acknowledgement or other write: the existing runtime proof is still false. ASan/UBSan adapter simulations verify samples can succeed while the normal runtime check still denies readiness; actual-binding tests cover ownership, service, firmware and marker lifetime. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `7300b9800068a6b7ace716a4cda0b2c2b28653d5a94e0ca14b4634adb2095f43`). The full suite for `7b583ff505` is running at `/private/tmp/q35-snapshot-fleet-hold-suite-20261124.log` with the workspace's existing modified compile probe. Hardware startup, firmware exclusion, recovery, inference and throughput remain unproven. Continue only the resident rewrite and recovery.

> **Snapshot hold transition bound to stop ledger, offline (2026-11-24 UTC):** the actual shared-role binding records when its full role/compute parked audit has completed. Its snapshot hold admission now requires that record, the same attached binding and mappings, the specific worker's confirmed release, stop token, auto-restore park and compute-stop attempt, and distinguishes a new hold from observing an already attempted hold. The scope also requires the separate clean-stop/runtime proof, which still returns false; the ledger alone does not authorize hardware access or establish NoC/firmware exclusion. The actual binding's ASan/UBSan ledger simulation passed for missing entries, wrong owner and one-shot hold state; the dedicated binding test also passed. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `fc93152a797caa75bfb4089fe05aeab3ad293d0cbd7441ad5a43c4454e57155b`). The full isolated target suite for `0fcc2546b5` exited 0 (`/private/tmp/q35-preflight-inspection-suite-20261124.log`); it used the workspace's existing locally modified target compile probe. The actual end-to-end snapshot shutdown, firmware exclusion, recovery, inference and throughput are not yet proven. Continue only the resident rewrite and recovery.

> **Snapshot clean-stop sequencing, offline (2026-11-24 UTC):** the snapshot service's clean-stop marker now reaches the role post-stop and compute stop/park checks as well as the role-stop request; each still requires the separate runtime safety proof, which remains unavailable. The snapshot PCI adapter now checks the target compute worker is ready and its queues are drained on both sides of the role stop preparation, before it writes a stop request. Normal, snapshot and dedicated PCI-adapter ASan/UBSan simulations passed, including refusal with queued work or a non-ready compute worker. The actual shared-binding simulation passed and the non-loadable Haiku snapshot cross-build passed (driver SHA-256 `4038434a0e8b233ff0f7a23ef4716eb66fdba46c406144de4de740fb1d689a2b`). Snapshot hold/restore and the independent runtime/ownership proofs are still unfinished. No card access, inference, no-reboot recovery or throughput was established. Continue only the resident rewrite and recovery.

> **Resident fleet inspection connected to qualification, offline (2026-11-24 UTC):** the snapshot qualification scope can now request the existing read-only 120-worker, L2CPU and host-DMA inspection before installing a service, under its exact exclusive owner and a short-lived inspection permission. A failed temporary-route restoration retains the scratch and bank lease for recovery and sets the cold latch. The separate held-fleet and preparation proofs still deny the real path, and the snapshot driver remains non-loadable; this does not authorize a card operation or demonstrate physical inference. Focused ASan/UBSan simulations passed for the real inspection helper, permission lifetime, failed route restoration and qualification retention. The non-loadable Haiku cross-build passed (driver SHA-256 `efbb27f0797846ab2f7e9b3e608657733b4ed6976f60bf82454122ceb15b2541`). The earlier snapshot-stop full target suite for `5366b90a77` exited 0 (`/private/tmp/q35-snapshot-stop-suite-20261124.log`), including the workspace's existing locally modified target compile probe. No hardware or throughput test was performed. Continue only the resident rewrite and recovery.

> **Snapshot stop admission ends before resume, offline (2026-11-24 UTC):** the clean-stop marker is now invalid once the service has restored the fleet, including while `FinishScratchClose` temporarily uses the faulted phase to resume. The actual lifecycle simulation checks clean-stop visibility during an initial stop and retry, its absence during ordinary and scratch-held resume, and refusal after a failed startup. ASan/UBSan passed; the non-loadable Haiku snapshot build passed (driver SHA-256 `4a20e2aa98aa89cc2aa876cd63671bba05f57688e6b1961d3d9c89ae584ac49c`). The full graph-preflight target suite for `0fba971c34` exited 0 (`/private/tmp/q35-graph-preflight-suite-20261124.log`, using the workspace's existing modified compile probe). The snapshot-stop suite remains in progress. This does not establish physical startup, no-reboot recovery or throughput. Continue the resident rewrite.

> **Retained graph fault role-image audit, offline (2026-11-24 UTC):** the actual shared-role fault path now requires the reader and writer boot words, shims and code to match their generated images after the worker's settled-state check and before accepting its running PCs. The scope permits this read-only comparison during a retained-fault audit only when the independent fault-audit safety proof passes; that proof still returns false, so it does not grant physical access, acknowledge a fault or establish no-reboot recovery. ASan/UBSan tests passed for the actual binding's order and failed checks, the existing 120-route image/corruption adapter tests and shared-binding denial. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `584115567d190172ddb5ba7980534bf8ab9b34793be6a28644cd23d553232fdf`). The earlier graph-preflight and snapshot-stop full target regressions remain running. No hardware inference or throughput was measured. Continue only the resident rewrite and recovery.

> **Snapshot service clean-stop lifecycle, offline (2026-11-24 UTC):** the actual shared service now records when a stop began from Ready, preserves that marker across a partial-stop retry, and does not set it for a failed startup. Its Haiku scope can recognize that snapshot clean-stop state for a normal role-stop request only if the separate runtime safety proof also passes. That physical proof still returns false; the other stop/hold/restore proofs also remain unfinished, so this grants no present card access. Actual service-lifecycle and shared-binding ASan/UBSan simulations passed for clean close, retained stop failure/retry, failed startup and denial despite the marker. The non-loadable Haiku snapshot build passed (driver SHA-256 `261744a12cf75e8416fa5ca0d33c63f9e0ea00e876eaf107be58c45f0307c3d7`). The full target regression for the earlier graph-preflight checkpoint is running separately. No card access, inference or token rate was established. Continue the resident rewrite and recovery.

> **All-core graph preflight and redundant build fix, offline (2026-11-24 UTC):** per-token graph preflight now checks each stream binding against its actual target core before staging any worker. Previously two internally valid but swapped binding/lease pairs could pass the first pass and fail only after earlier workers had been staged. The same preflight validates descriptor inputs directly, avoiding a throwaway 512-byte descriptor construction and checksum pass per worker; the staged descriptors and device-side validation are unchanged. ASan/UBSan graph publication, completion, authorization, state transaction, stage ledger and sparse-update tests passed, including a swapped pair rejected with zero staged writes. The non-loadable Haiku snapshot build passed (driver SHA-256 `c459737938d45c728592fa8ed160496174c12a7000d14cc5da29eeafb3f44aac`). This is not a hardware performance measurement; physical fleet ownership, matrix execution and recovery remain unfinished. Continue the resident rewrite.

> **Pioneer reset-path evidence (2026-11-24 UTC):** read-only Haiku status showed stable driver55 tag `2026102100010012`, generation 2, `cold0 active_owner0`, no exclusive lock and no model/diagnostic process. `listdev -d` enumerated the SG2042 root at domain 1 bus 0 and the P100A at domain 1 bus 1 as the only two PCI nodes under that controller; the relevant excerpt is `benchmarks/qwen35-pcie-reset-analysis-20261124/haiku-device-tree.txt`. This is an OS enumeration snapshot, not proof that hotplug, firmware, DMA or all downstream traffic are excluded. The existing `GetPioneerPciProfile` also expects exactly the root and card nodes; it does not serialize the bus or authorize a reset. The isolated full target suite for checkpoint `114f887793` completed with exit 0 (`/private/tmp/q35-reset-transition-suite-fixed-20261124.log`); it included the workspace's existing locally modified target-compile probe. No reset, hardware inference or throughput test was performed.

> **Tenstorrent PCIe reset sequencing comparison (2026-11-24 UTC):** inspected the locally pinned upstream `tt-umd` revision `5c9ea40f8e29f84c32dde2646f93e19e1d13dd9a` and `tt-kmd` revision `22cca4cb33455d962cf8340a8f5b896dae696fd7`. Their generic warm-reset path optionally requests a secondary-bus PCIe link reset before the ASIC reset; the public UMD API defaults that option on. The Linux KMD asserts the bridge reset, delays, deasserts it, waits for link return and restores PCI state. The Haiku timer and firmware qualification paths attempted so far do not perform this pre-reset link operation. This is a design difference, not proof of the SG2042 AER cause or a validated fix. A bridge reset can affect every device below the bridge; verify the complete downstream topology, device/DMA ownership, host-controller serialization and its actual bridge-reset semantics before designing or attempting a hardware trial. The existing SG2042 root-lease module is compile-only and rejects calls, and does not by itself stop DMA or MMIO. No reset or device access was performed. Continue the resident rewrite and no-reboot recovery. Sources: [UMD reset order](https://github.com/tenstorrent/tt-umd/blob/5c9ea40f8e29f84c32dde2646f93e19e1d13dd9a/device/warm_reset.cpp), [KMD PCIe link reset](https://github.com/tenstorrent/tt-kmd/blob/22cca4cb33455d962cf8340a8f5b896dae696fd7/pcie.c), [KMD Blackhole reset](https://github.com/tenstorrent/tt-kmd/blob/22cca4cb33455d962cf8340a8f5b896dae696fd7/blackhole.c).

> **Resident install cleanup retention, offline (2026-11-24 UTC):** the service installation cleanup now retains the shared binding, service and mapped-memory owner together, sets the cold latch and reports restore failure if binding retirement is refused. Previously this branch dropped the binding pointer and related owners after a failed retirement. An extracted actual-branch ASan/UBSan fault-injection test passed for successful startup, clean preflight cleanup and refused retirement; the Haiku snapshot cross-build passed (driver SHA-256 `1e36761638c0b7c1ba6bd01f19c8961f784b39778f83e66d42f82b859782386a`) and remains non-loadable. The regression suite for the preceding reset-control configuration fix is still running; this change did not touch hardware and does not establish no-reboot recovery, inference or throughput. Continue only the rewrite and recovery work.

> **Reset-control configuration regression (2026-11-24 UTC):** the isolated target suite for `0f7116e2c9` exited 1 because its snapshot-only PCI-adapter test does not define the shared-role owner. The new reset-control method now requires both build options and otherwise remains denied; the previously failing 120-route adapter test and the actual-method test passed under ASan/UBSan. The broader suite must be rerun for this fix. No hardware was touched and no inference or throughput was established.

> **Resident worker reset-control binding, offline (2026-11-24 UTC):** the shared-role scope now checks reset-preservation writes against the exact per-core values captured by its recovery owner, with held-fleet and hardware-read checks on both sides. The fleet-held proof remains deliberately unavailable, so this does not authorize device writes or worker release. Focused ASan/UBSan simulations passed for 120-core arm/restore transitions, wrong values and lost proofs, including the actual shared binding and scope method. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `820d0b95b54ed0c4533e93093a7047f60336fb8c0b17669f4886778220b483ed`); no hardware was touched. Real fleet ownership, recovery and matrix inference remain unfinished. Continue only the resident rewrite and driver recovery.

> **SG2042 status fix regression update (2026-11-24 UTC):** the full reload/recovery suite started before the final Pioneer-root restriction completed with exit 0 (`/private/tmp/q35-sg2042-w1c-reload-suite-20261124.log`). The final restricted access code and mismatch-root cases separately passed ASan/UBSan and both normal/non-loadable-witness Haiku ECAM cross-builds. Neither ECAM build was installed. This protects PCI status evidence but does not resolve the observed post-trigger PCIe/AER fault or establish reboot-free recovery. Continue the resident rewrite and driver recovery.

> **SG2042 root command/status preservation, offline (2026-11-24 UTC):** the Pioneer root requires aligned 32-bit configuration accesses, and its prior narrow-write emulation merged the entire readback into a dword write. A command-byte or command-word update could therefore write back set write-one-to-clear PCI status bits and erase error evidence; a narrow status write could also clear unaddressed status bits. The actual SG2042 controller now zeroes the unaddressed status half before merging the requested byte/word, restricted to the recorded Pioneer root (bus range `0x80..0xbf`, configuration aperture `0x4800000000`). Explicitly addressed status bits and full-dword writes retain their caller-supplied semantics; other roots are unchanged. The actual access methods passed ASan/UBSan simulation for command bytes/words, targeted status writes, full writes, other roots and lease concurrency. Normal and non-loadable witness Haiku ECAM cross-builds passed (normal SHA-256 `47c324ed9faf29b561fd6e20047d0b7b45ad3ff47a0311767cf0829a4ff70e64`, witness `9faafb3aed1524dad9aaa869d34d764f2b771ecc03f3f3fbae8e699624cf0c4f`); neither was installed. The older full recovery regression started before the final narrowing of this fix and remains in session `66683`, log `/private/tmp/q35-sg2042-w1c-reload-suite-20261124.log`. This preserves PCI status evidence; it does not clear, explain or fix the separate PCIe Device Status/AER error observed before the first endpoint poll, and no no-reboot recovery is established. Stable55 remains installed and idle after the previous test, with both model hashes verified. Continue only the resident rewrite and driver recovery.

> **Trace trial postflight complete (2026-11-24 UTC):** both full post-recovery model hashes match the pinned 4B and preserved 27B files (`tools/pioneer/benchmarks/qwen35-firmware-trace-20261124-ae/post-model-hashes.txt`). Stable driver55 generation2 is idle, expected driver/guard hashes match, the lock is absent and no inference/diagnostic remains. The traced firmware reset failed and needed an authorized OFF/ON recovery; sample7 establishes that the root error was present before the first endpoint polling read, but its cause remains unknown. No projection, model output or throughput was measured. Do not reuse tag `2026112400030022`. Continue only the resident rewrite and no-reboot recovery.

> **Stable driver restored after trace trial (2026-11-24 UTC):** after one authorized OFF/ON cycle, Fedora booted and the pinned identity-based NVMe handoff returned to Haiku. The optional journal-view profile rejected changed Linux disk enumeration before writing; the normal pinned-ID read-only profile succeeded. The staged recovery script restored stable driver55 generation2. Independent status is `cold0 active_owner0`, expected stable/guard hashes match, the lock is absent and no inference or diagnostic remains. Post-recovery full model hashes are running in sessions `19644` (4B) and `5847` (27B); poll both exact handles before claiming preservation. Trace evidence is in `tools/pioneer/benchmarks/qwen35-firmware-trace-20261124-ae/`; errors appeared before first endpoint poll. The physical recovery still needed a reboot, and no projection, model output or throughput was measured. Continue only the rewrite and requested driver recovery.

> **Pioneer ON sent after failed trace trial (2026-11-24 UTC):** a single OFF press completed at about 12:37:17 UTC; Haiku SSH subsequently timed out. After more than three minutes, a single ON press completed at about 12:40:24 UTC. The first pinned Linux SSH check timed out; allow boot time and observe without another relay pulse. Candidate tag `2026112400030022` remains retained; see `tools/pioneer/benchmarks/qwen35-firmware-trace-20261124-ae/`. Once Fedora is reachable, use the saved pinned no-SD NVMe/kexec handoff and staged restore script, then verify stable driver, lock and both full model hashes. Do not repeat OFF or ON based solely on an SSH timeout.

> **Trace trial failed; physical recovery in progress (2026-11-24 UTC):** candidate tag `2026112400030022` is consumed. The one-shot test returned failure with root Device Status `0x0006` and AER Uncorrectable `0x00000001`; CPU-only status showed driver60 generation5 `cold1 active_owner1`, the diagnostic exited, and the lock and restore bundle remain retained. New trace sample7 observed those errors after the first delay **before** the first endpoint vendor/marker poll, while sample6 immediately after trigger was clear. This narrows the error interval but does not prove its cause. Raw evidence and details: `tools/pioneer/benchmarks/qwen35-firmware-trace-20261124-ae/`. A single authorized OFF press completed at approximately 12:37:17 UTC; do not issue another OFF. Wait at least a few minutes, check SSH/power evidence, then send one ON if the board is off. Do not change SD cards, wiring or mains. On boot return to Haiku using the saved NVMe/kexec procedure, then run the staged `restore-after-boot.sh` for `/boot/home/pioneer-q35-recovery-qualify-20261123-trace`, verify stable driver and both model hashes, and clear the lock only through that procedure. No no-reboot recovery, projection, inference or token rate was established. Continue only the rewrite and requested recovery.

> **One-shot recovery trial running (2026-11-24 UTC):** the full recovery regression passed, both independent model hashes matched, and the staged `--prepare-existing-guard 4` preflight succeeded with stable driver55 generation4 idle. The trace stage holds the exclusive lock. Its one-shot `--run 4` is running in SSH session `36680`; it rechecks both full hashes, processes, stable driver and backups before swapping the candidate. Poll this exact session and do not start a second trial or interfere with the card. On success confirm stable restoration, lock release and postflight hashes; on failure retain the stage/evidence and follow the staged post-boot restore procedure if needed. This tests reset/recovery only, not the Qwen projection or throughput.

> **Recovery preflight running (2026-11-24 UTC):** the full offline reload/recovery suite for the trace candidate exited 0 (`/private/tmp/q35-firmware-trace-0022-reload-suite-20261124.log`) and the fixed-tag negative build guards passed. Both independent model hashes matched. The staged one-shot `--prepare-existing-guard 4` preflight is running in SSH session `87716`; it repeats the full model hashes and checks the stable driver, processes and lock before acquiring its lock. Poll that exact session before taking any further action. The uniquely tagged candidate and verified restore bundle are staged; no reset or inference has been issued. After a successful preflight, recheck the procedure and run only its one-shot `--run 4`; on uncertain failure preserve the lock/evidence and follow the staged recovery procedure. This is the requested rewrite driver recovery work; physical recovery, projection and decode speed remain unverified.

> **Trace-build guard check (2026-11-24 UTC):** the fresh firmware-reset tag `2026112400030022` passed offline negative build tests for missing reset/recovery/role ownership flags, conflicting fleet or dispatch modes, and an unapproved tag. The candidate and updated recovery bundle remain staged but not installed; full model hashes match and the full offline recovery suite remains live in session `59024`. Its completion and a new stable-driver/process/lock check are required before the one-shot trial. No hardware projection, model output or token rate is established.

> **Recovery trial preflight update (2026-11-24 UTC):** independent full-content hashes now match for both the verified 4B and preserved 27B models. The staged post-boot restore script also handles a power interruption during the candidate swap (`RESTORE_REQUIRED`) after verifying the exact candidate, lock, fresh-boot generation and host health; this path and normal/rejected/failed trial outcomes pass simulated host tests. The updated staged restore script SHA-256 is `97ae806e0f091a09b26fb9c19aa78ce2574eca9f18c9e03d2fe355572ddf5b50`. The full reload suite is still running in session `59024` (`/private/tmp/q35-firmware-trace-0022-reload-suite-20261124.log`). Candidate tag `2026112400030022` remains staged only: run the one-shot trial only after that suite passes and after a fresh stable-driver, lock and process check. Its script separately rechecks both full hashes before any swap. No card reset, projection, inference or throughput result yet. Continue only the rewrite and requested driver recovery.

> **Fresh firmware-reset trace candidate staged (2026-11-24 UTC):** the earlier tag0002 physical reset reached firmware restart but left root PCIe errors, so it did not qualify recovery. The now-connected first-poll trace has been built as a separately restricted candidate tag `2026112400030022` (driver SHA-256 `19d22e32d4665ffc1dd9ac367284e09daa7505e3b3b12e073c74f3437e5c6d45`, client `11a6b6406ab4368336455d9390d03a6913002c037bb077122367f748c5f7604e`). Its client identity gates, error retention and one-shot staging/restore script passed simulation, including a deliberately incorrect model hash. The candidate, client, original and active guard backups, one-shot script and post-boot restore script are staged and hash-verified at `/boot/home/pioneer-q35-recovery-qualify-20261123-trace`; the installed driver was not changed. Read-only preflight found stable driver55 generation4 idle, no model/diagnostic process and no exclusive lock. The 4B full hash matched; the 27B full hash is still running in session `78918`. The full offline reload suite is running in session `59024`, log `/private/tmp/q35-firmware-trace-0022-reload-suite-20261124.log`. Do not run the trial until that suite and the full 27B hash pass and a fresh idle/guard preflight succeeds. The script independently hashes both models before swap and after recovery; uncertain reset leaves its lock and original owner retained. A successful reset, resident projection, model inference and throughput have not been established. Continue only the resident rewrite and requested recovery work.

> **Pre-launch cleanup result, offline (2026-11-24 UTC):** the fixed projection transaction now reports cleanup complete when a pre-launch failure successfully restores and abandons its unrun scratch. The restricted control clears that result and retains the owner if a resource remains unsafe or the qualification owner is still active. The client ends a same-generation non-cold bank session for a verified clean pre-launch failure, and still refuses cleanup for an uncertain or inconsistent reply. Actual transaction, control and client failure paths passed ASan/UBSan simulation. The Haiku cross-build passed and rejects loading (driver SHA-256 `1f6b9c350f36206c6976ee4fda863c5bd3efc49f45e098f4fbbb66f298dee9e5`, client `119100f266ca26bd1921a09610318ccf24427986c45a7710b6059f5fe0d988c8`). The preceding fixed-control isolated suite exited 0 (`/private/tmp/q35-projection-control-suite-20261124.log`), and the preceding full reload/recovery suite exited 0 (`/private/tmp/q35-projection-client-reload-tests-20261124.log`); those suites ran on the earlier checkpoint, before this cleanup fix. This change has not run on the card. Fleet ownership, physical recovery, model output and throughput remain unverified. Continue only the resident rewrite.

> **Fixed projection client, offline (2026-11-24 UTC):**the dataflow client now exposes `--qualify-fixed-projection TAG GENERATION` for the restricted fixed all-worker Q4_K driver control. It requires an exact 16-digit hexadecimal build tag and decimal generation, checks exclusive open and idle same-generation driver status, starts an empty bank session, and treats numerical verification and full cleanup as separate conditions. A lost or incomplete projection reply never initiates ordinary bank cleanup; clean but incorrect output still closes the bank and fails the test. The actual client passed ASan/UBSan simulations for identity, begin, reply, numerical, cleanup and close failures. The Haiku client and non-loadable snapshot driver cross-build passed (client SHA-256 `6e114be2159ff9f8409443bf3915c90df75e9f1d22555e31f45b604d3386e8f3`; driver SHA-256 `227aa6d2863e84d657b475a30200774b35e89671f18a8cab3fd1c8bb01eff2d8`); the build rejects loading. Full recovery suite session `2845` and the isolated fixed-control suite session `21547` are running; check their terminal results. The physical fleet and recovery scopes still deny execution; no card was touched and no inference or throughput was measured. Continue only the resident rewrite.

> **Fixed projection control integration, offline (2026-11-24 UTC):** the actual locked dataflow handler now routes a restricted fixed all-120-worker Q4_K projection request into `RunDataflowQualificationTransaction`, after the dedicated fleet preparation. The ABI accepts no user code, addresses, model or tensor payload; it reports numerical verification and cleanup independently and retains uncertain preparation, active scratch or cleanup faults. It is routed only in the non-loadable snapshot witness; the real physical fleet and recovery scope still deny execution and a user-facing qualification client is not yet connected. The actual extracted control branch passed admission, failure, cleanup and retention simulations; the Haiku snapshot build passed (driver SHA-256 `c5433da6f2f87d528248bf292905c60c6515632d961de0e1840eb7ddd2adfe15`). The isolated full suite for auto-arm checkpoint `a4d07be94a` exited 0 (`/private/tmp/q35-auto-arm-suite-20261124.log`). No card or model run occurred, and no throughput is available. Continue only the resident rewrite.

> **Dedicated fleet to projection route handoff, offline (2026-11-24 UTC):** preparing the 120 held workers previously left the selected route on worker 119, while the projection scratch scope requires worker 0 at its first fleet check. The actual dedicated fleet preparation now selects worker 0 after all peer preparations and rechecks its held dispatch sources; an uncertain final selection or source audit quarantines the fleet. The actual driver preparation binding, dedicated peer/lease tests, snapshot service lifecycle, and fault-injected final-route tests passed in simulation. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `2ea25f5458d6e013e17cf0f06663324501e27e8f0e5326f9b11176554b759210`). The physical scope and reset-controller integration are still incomplete; no hardware projection or throughput was measured. Continue only the resident rewrite.

> **Held role image access in the native scope, offline (2026-11-24 UTC):** the actual snapshot scope now composes exclusive session identity, firmware identity, the held-fleet proof, selected tile clock/reset checks and fixed role-image range checks for boot, shim and extra-code access. The separate fleet-held proof still returns false, so this grants no present hardware access; host reads and writes of B/NC private RAM remain refused, including the read that failed in stage-r. Focused real-scope and shared-binding simulations passed, and the non-loadable Haiku snapshot build passed (driver SHA-256 `bbd0cf840232637c91cfc03308c6de753197a4b1388981d0ee6abf312ac66325`). The full isolated suite for `a4d07be94a` is running at `/private/tmp/q35-auto-arm-suite-20261124.log` with its terminal status in the adjacent `.exit` file. No card access or new throughput was measured. Continue the resident rewrite and implement the real fleet ownership and recovery scope.

> **Resident auto-restore arm integration, offline (2026-11-24 UTC):** the actual shared-role binding no longer unconditionally rejects the auto-restore mode selected by the projection owner. It first requires the selected RAM-preservation mode, a valid selected worker, and the scope's existing partial-start release/recovery proof; the fleet owner then arms and checks its retained-image and reset-preservation ledgers. Each physical tile release still independently requires its scope proof. The real Haiku scope returns false, so this change does not enable hardware or establish firmware exclusion, successful recovery, or throughput. The actual binding denial test, 120-core restoration ledger, extracted actual-method prerequisite/failure-order test, and non-loadable Haiku snapshot cross-build passed (driver SHA-256 `b04e013a35ca443551a8503a29f37a4136dd4c42753a523fe9119dfa631007f5`). Continue only the resident rewrite: implement the real physical scope and reset-controller integration.

> **Firmware-reset PCIe poll evidence, offline (2026-11-24 UTC):** stage-k used the firmware-driven reset transport, so its samples before the first endpoint poll and after the first vendor and marker reads were never connected to the existing trace. The actual firmware transport now emits those three one-shot read-only observations through the existing qualification evidence interface; a simulated timeout and retry does not duplicate them. The full reload/recovery suite exited 0 (`/private/tmp/q35-firmware-poll-trace-reload-20261124.log`), and the Haiku shared-role snapshot cross-build passed (driver SHA-256 `b7aec52a4bcfa284b81626ef0405c192f31cdc63ef65360a12d9539c434e1454`). The Haiku firmware-reset qualification cross-build passed (driver SHA-256 `56c06492cb5bc5ecc0af9a6a008381c430bb727d5df0e9a2efec3916d40d53d9`). The build uses the previously consumed qualification tag `2026112300030002` and MUST NOT be installed; a physical trial needs a unique tag, full preflight and separately staged recovery. Reading root status may change timing and does not identify the underlying PCIe fault or establish a successful in-place reset. No hardware, inference or throughput test was performed. Continue only the rewrite.

> **Shared compute reset preservation, offline (2026-11-24 UTC):** the actual non-loadable shared-role binding now selects bit 0 of `RISCV_DEBUG_REG_DISABLE_RESET` as well as B/NC bits 6–9 before releasing T0, B and NC. The guarded T0 release checks that bit across the selected tile, and the owner restores the original control value after the roles are held. The restricted B/NC-only stage retains its original mask. This is intended to prevent the documented reset-time clearing of T0 local RAM; it does not snapshot that RAM or prove that the compute program and other agents leave it untouched, nor does it preserve T0's complete register/CSR or matrix-engine state. [Blackhole reset semantics](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/TensixTile/SoftReset.md). Focused ASan/UBSan owner, shared-service, writable-view, scope and three PCI-adapter simulations passed, including an absent T0 bit and partial startup. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `ac725748e8de15506057d74ac4c066294c86af64ef7dddb2ba31bcb6aaf9bd00`). The isolated modified-transaction suite at `13fc144997` exited 0 (`/private/tmp/q35-modified-transaction-suite-20261124.log`). The full suite for `e5030c590a` initially exited 134 at a route-guard assertion that still prohibited bit 0; the assertion now checks the newly permitted bit and rejects T0 debug bit 1. The focused route-guard test and the full isolated suite for `e1f9184d09` then passed (exit 0, `/private/tmp/q35-t0-final-suite-20261124.log`). The remaining lifetime scope and recovery controller still deny the hardware projection; no card access or new throughput. Continue only the rewrite.

> **Next implementation focus (2026-11-24 UTC):** advance the actual resident Tensix projection and connect the completed recovery transaction to the native reset controller, rather than adding another detached prototype. Start with the verified tag0021 120-pair lifecycle and the fixed Q4_K projection; implement the native owner/epoch, PCI reservation, firmware and NoC checks needed for that path, release old role views before a fresh recovery session, and preserve the exact retained snapshots and one-shot fault behavior. [Tenstorrent’s Blackhole architecture documentation](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/README.md) describes P100 as having no Ethernet tiles and says ARC/security cores are not involved in customer workload dispatch; tag0021 observed all four L2CPU reset bits held. These facts narrow the management-activity question but do not prove that firmware cannot reset, gate clocks or issue other traffic. Keep a restricted hardware trial bounded and independently audited, and distinguish observations from lifetime guarantees. Before any card operation recheck stable driver, no 27B diagnostic, exclusive lock, model hashes and staged recovery bundle. No projection or decode throughput is yet established. Continue only the rewrite.

> **Post-reset L2CPU observation, offline (2026-11-24 UTC):** the non-loadable fresh recovery transport now samples the four active-low L2CPU reset bits after the 120-core NoC audit and before the host-DMA audit. It checks stable ARC boot/reset reads, restores the selected TLB with readback, and retains the audit mapping if ownership or restoration becomes uncertain. This is a point-in-time observation, not firmware-writer exclusion or a recovery authorization. Focused ASan/UBSan tests passed for all-held, released or unstable L2CPU state, lost access and failed TLB restoration; the composed session test covers L2-audit failure and ticket loss. The Haiku snapshot cross-build passed (driver SHA-256 `39b7d99399f29de24e505209cafaf6b88f334281202fa61356431fe0eaefa250`); it remains non-loadable. No physical reset, projection or inference was run. The real recovery scope and controller hookup are still missing. Continue only the rewrite.

> **Modified-scratch recovery transaction, offline (2026-11-24 UTC):** a non-loadable transaction now composes the fresh session's setup, exact scratch restore, post-transfer audit/PCI close and owner retirement. It refuses to begin while old shared-role or graph mappings remain and retains the session if attachment is lost or any stage fails. Reset eligibility verifies the original snapshot and every sticky bank range, including for a quarantined owner. Focused ASan/UBSan tests passed for transaction order, admission and allocation failures, retained and lost attachments, wrong bank ranges and the actual owner-retirement guard. The non-loadable Haiku snapshot build passed (driver SHA-256 `2fb230aa35ea83492487d8007497a64558b71e140523bc4786fcb64e5de923e9`), and its init rejects loading. The isolated suites for `bf6fcdfcd4` and `9e25c5013a` reached their final PASS markers (`/private/tmp/q35-fresh-composed-suite-20261124.log` and `/private/tmp/q35-fresh-retirement-suite-20261124.log`); their process handles were gone at the final poll, so separate exit codes were unavailable. The generic reset controller still rejects modified scratch: real physical-identity/firmware exclusion and controller hookup are unfinished. No physical reset, projection or decode speed was established. Continue only the rewrite.

> **Fresh recovery owner retirement, offline (2026-11-24 UTC):** after the composed scratch restore, fresh fleet/DMA audit and PCI-idle transition, the non-loadable session can now release its retained host page and retire the exact modified-scratch owner under repeated guard-ticket and receipt checks. The fresh bank context is destroyed first; the original scratch snapshot remains allocated until its original bank claim is destroyed. The cold latch remains set for the generic recovery controller to finish. Simulated ASan/UBSan tests cover early retirement refusal, failure at each release step, both sides of every final ticket check, lost bank ownership, changed receipt and retained failures; the actual owner-retirement method is tested with a staged 680-page scratch fixture. The Haiku snapshot cross-build passed (driver SHA-256 `604b4fe8023c22c0eef7de549bd30b28b32323cf9872c48b34accf1df289fcb8`) and remains non-loadable. The full target suite for earlier fresh-session checkpoint `3395b0317a` passed (`/private/tmp/q35-fresh-session-suite-20261124.log`); the suite for composed transport `bf6fcdfcd4` is running. Real physical-identity/firmware scope and recovery-controller integration remain unfinished; no physical reset, projection or speed is established. Continue only the rewrite.

> **Composed post-reset scratch restore and transport close, offline (2026-11-24 UTC):** the fresh session now requires the exact complete modified-scratch snapshot, owns the existing 680-page restore/readback helper, and only closes after its verified receipt. The one-shot close ends the fresh lease, opens a separate post-transfer audit mapping, verifies firmware and the saved NoC source, audits both NoCs on all 120 held cores and host DMA, restores the temporary mappings, and returns PCI to idle. Its host page, new bank claim and original snapshot remain retained; owner retirement and a real physical-identity/firmware scope are not implemented. Simulated ASan/UBSan tests cover every setup, restore, audit and close failure, ticket loss at every boundary, mismatched source and no replay; the underlying 680-page restore tests passed separately. The real-session non-loadable Haiku cross-build passed (driver SHA-256 `2779b0d499b2a089d1c4a044da9d19cfea7aa7cffbac90159b10a27bf4e3fa7c`). This is not wired into the recovery controller and no card reset or inference was performed. Continue only the rewrite.

> **Fresh post-reset transfer session, offline (2026-11-24 UTC):** the non-loadable snapshot witness now contains an owned fresh session that reuses the original PCI reservation, copies the old initialized-page ledger, creates a fresh MMIO/baseline/host page/resident lease, and compares all bank routes before admitting transfers. The reset ticket and retained owner are revalidated before and after each stage. Any uncertain stage retains and quarantines both contexts; generic reset, normal teardown and reset completion refuse while that session exists. Focused ASan/UBSan tests cover setup order, allocation and admission rejection, every operation/boundary failure, all ticket-validation boundaries, changed routes and retained-owner guards. The real-session Haiku snapshot cross-build passed (driver SHA-256 `14dcf55e726551489590f0433007187b7640cdd1f37f5ea23e529bc8aca1ea90`) with load entrypoints rejecting use. This session is not invoked by the reset controller and has no audited post-transfer close or real physical-identity/firmware-exclusion scope yet; it does not demonstrate physical recovery or model inference. A read-only SSH check found Haiku reachable, stable55 generation4 idle, no 27B diagnostic or lock. Continue only the rewrite.

> **Blackhole reset constraints (2026-11-24 UTC):** [Tenstorrent’s Blackhole soft-reset documentation](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/TensixTile/SoftReset.md) cautions against asserting matrix-unit reset bit 10; [tt-metal issue #64272](https://github.com/tenstorrent/tt-metal/issues/64272) reports that TRISC reset did not clear a particular stalled math-thread condition on P150B machines. This does not establish that the P100A has the same failure or that a full ASIC reset will recover it. The dedicated Q35 reader/writer/compute role transitions use `0x6000`, `0x7000` and `0x47800`, all with bit 10 clear; a compile-time assertion now guards those exact values. The non-loadable snapshot and offline fleet-qualification cross-builds passed; the snapshot binary hash remains `fe666dfcfcdf9d89518fd19d9741fb1cb282649c52f66adf3cce28f34100fad5`, identical to before this compile-time-only change. No hardware was used. The separate legacy Q38/Work path uses the broad `0x87ffff` value and must not be substituted for the dedicated rewrite fleet. General no-reboot recovery still requires a proven reset, firmware/NoC/DMA reinitialization and fault test. Continue only the rewrite.

> **Route-binding full regression passed (2026-11-24 UTC):** the isolated target suite for checkpoint `5ba6cca83b` completed successfully (`/private/tmp/q35-reset-routes-suite-20261124.log`), including RV32 role builds and simulated projection/recovery tests. Additional independent-source and completion-drift cases subsequently passed the focused ASan/UBSan test. No card access, physical recovery, projection or throughput was established. Continue only the rewrite.

> **Decode performance risk in the rewrite (2026-11-24 UTC):** the baseline simulated full decode stream records 548 steps (the paired-recurrence variant has 524), and `DataflowDeviceGraph::Tick` starts a fleet barrier after each step. `DataflowGraphSession::Run` also replays the full graph metadata on the host and publishes a run to all 120 workers once per token. This metadata replay is planning rather than CPU model inference, but it adds host work to the decode path. The graph is resident but these operations are still present. At the requested 100 decode tokens/s the entire token budget is 10 ms; 548 barriers would average at most about 18 microseconds each even if all other work cost nothing. This is a budget calculation, not a measured barrier latency or throughput result. Once functional projection and graph execution are qualified, measure these costs and reduce unnecessary fleet barriers and host publication without weakening device-side dependencies. Continue only the rewrite; benchmark and assistant integration follow the rewrite.

> **Fresh-session integration detail (2026-11-24 UTC):** `PioneerPostResetPciFinish` restores the original fixed PCI idle layout, which is the layout expected by `BlackholePioneerMmioBegin`. However, `BeginResidentSession` also reserves the PCI device and installs a new global owner, so calling it directly from an already-owned reset would collide with or replace the retained original owner. A recovery transfer session needs its own setup and cleanup under the original reservation, lock and guard ticket, with the old context and saved snapshot kept alive until the fresh bank claim is retired. Do not call ordinary session end on that fresh object or free it on an uncertain mapping/DMA operation. No card access or physical recovery was performed. Continue only the rewrite.

> **Regression update (2026-11-24 UTC):** the isolated full target suite for post-reset restore checkpoint `e28d569216` passed (`/private/tmp/q35-postreset-suite-20261124.log`), including RV32 compilation and simulated recovery. The newer route-binding checkpoint `5ba6cca83b` passed its focused ASan/UBSan test and Haiku cross-build; its isolated full suite is running. An additional focused check confirms independently valid but different saved/fresh source metadata is rejected. These are offline checks, not physical inference or reset recovery. Continue only the rewrite.

> **Post-reset bank-route binding, offline (2026-11-24 UTC):** the scratch-restore prototype now verifies that the original bank authority is bound to the exact original baseline and that its cached NoC source and all seven routes match a fresh, independently bound baseline. This metadata check works with a quarantined old owner, grants no device access, and cannot prove physical card identity. It is repeated around every transfer and after final verification; a changed route retains and quarantines both owners without issuing the next transfer. ASan/UBSan simulation passed for wrong baseline, altered routes and route changes during transfer authorization, alongside the 680-page restore and fault cases. The non-loadable Haiku cross-build passed (driver SHA-256 `fe666dfcfcdf9d89518fd19d9741fb1cb282649c52f66adf3cce28f34100fad5`); no card or hardware reset was used. The fresh session, card identity and post-transfer audit remain unfinished. Continue only the rewrite.

> **Post-reset transfer-session gap (2026-11-24 UTC):** source inspection shows the existing fresh `PioneerPostResetMapping` is an audit/firmware mapping, not a scratch transfer session. The controller closes that mapping, returns PCI to idle and disposes the old session mappings before owner retirement. The recovery prototype therefore cannot safely reuse the old `PioneerSessionIO` or treat the earlier fleet/DMA audit as a final audit after new transfers. A future real recovery must own a fresh post-reset session, independently establish the same card and GDDR-bank routes, allocate and retain a new host page, obtain a fresh NoC/DRAM baseline and resident lease, restore and reread the saved scratch, end the lease, then repeat fleet/DMA/PCI-idle and guard-ticket checks before disposing either session or retiring owners. Keep the modified-owner reset admission closed until that complete lifecycle is implemented and qualified. Continue only the rewrite.

> **Post-reset modified-scratch restore prototype, offline (2026-11-24 UTC):** a separate non-loadable, heap-owned recovery helper now accepts only a complete saved 680-page scratch snapshot, the exact old sticky claim and a distinct fresh bank lease, with a reset/firmware/fleet/NoC/DMA proof and scope checks for ticket, owner, snapshot, both exact claims, host/NoC/lease identity and mapping at admission, each transfer and completion. It writes every saved page and rereads every page before producing a receipt; failure quarantines both bank owners, retains the recovery and is not replayed. A receipt does not clear cold state or retire either claim. ASan/UBSan simulations passed for full restore, a prior failed transfer, incomplete capture, wrong proof, snapshot or lease, pending transfer, occupied pages, quarantine, lost authority, corrupt restored data and failed completion. The non-loadable real-session-IO cross-build passed (SHA-256 `5e91d06d34daf147266dd2c46caccfaab2540bcf1a21816086658edd9b4be64a`), with init rejecting load. The helper is not wired into the reset controller; real post-reset bank identity, fresh mapping/host resources, ticket continuity and safe owner retirement remain unimplemented. No card reset or physical recovery occurred. Continue only the rewrite.

> **Narrow unmodified-scratch reset recovery, offline (2026-11-24 UTC):** the non-loadable recovery path can now admit an active diagnostic only if scratch is empty or fully captured but never staged, its exact bank claim is unquarantined, the lease is quiescent, and no service, binding or graph owner exists. After the exact reset/firmware/fleet/NoC/DMA proof, old-mapping disposal and guard-ticket validation, it retires the still-owned scratch metadata without freeing it before bank teardown; the ticket is validated again. Staged, launched, pending, quarantined or otherwise uncertain scratch still blocks this recovery. Focused ASan/UBSan tests passed for the actual pre-reset guard, exact post-reset finish ordering, unmodified claims and rejection cases. The non-loadable Haiku snapshot build passed (SHA-256 `d8b70328d71199504e8bc590222bd65436b91c64156386144bc7c8d79ad46022`) with init rejecting loading. Full regression session `12750` and the reload/recovery suite passed in simulation (`/private/tmp/q35-unmodified-suite-20261124.log`, `/private/tmp/q35-unmodified-reload-20261124.log`). No ASIC reset or no-reboot recovery was tested on the card; recovery after a modified projection remains unresolved. Continue only the rewrite.

> **Projection fault recovery gap (2026-11-24 UTC; unmodified case now handled offline):** the original in-driver reset path rejected any active projection scratch owner. A narrow unmodified case now has a proof-gated offline path, but a staged or launched projection fault still cannot be recovered by this path without a reboot. Recovery must preserve the exact owner and sticky bank claim, establish the reset/firmware/NoC and DMA state, and either restore and verify the captured scratch through a revalidated mapping or establish a separately justified safe discard before retiring it. Do not clear the owner or reset guard merely because a reset was requested; preserve the 27B setup.

> **Upstream ownership reference (2026-11-24 UTC):** [Tenstorrent KMD 2.10 release notes](https://github.com/tenstorrent/tt-kmd/releases/tag/ttkmd-2.10.0) describe exclusive device-open arbitration, a reset issuer retaining its descriptor across reset-generation changes, invalidation of other descriptors, and serialization of reset against open/close. [tt-lab](https://github.com/tenstorrent/tt-lab) requires exclusive ownership for silicon inference. The Haiku session has an exclusive cookie, lock and generation checks, but these upstream mechanisms do not by themselves prove Haiku firmware/NoC exclusion or its no-reboot recovery; match and test the lifecycle rather than treating an earlier diagnostic observation as a durable proof.

> **Retirement and resume use live fleet proof, offline (2026-11-24 UTC):** the actual Haiku qualification scope now requires the restored scratch, exact bank owner, fully restored role ledger, held service and a fresh transfer/fleet check both when preparing retirement and before resume. The real borrowed `ProveRoleFleetHeldAndQuiet` still returns false, so these checks do not grant hardware access. The extracted actual predicates passed ASan/UBSan simulations for missing ownership, ledger, restoration, service state and live proof; the scratch/service integration and Haiku scope denial tests passed. The non-loadable snapshot cross-build passed (SHA-256 `8d3555a642b5c0bfdf5547da5c157058a5f4910360da0601cf7c188694454466`), init rejects loading. Full regression session `91520` passed from an isolated source copy (`/private/tmp/q35-retirement-suite-20261124.log`). No physical projection or throughput has been measured. Continue only the rewrite.

> **Restored fleet ledger bound to held qualification, offline (2026-11-24 UTC):** the role owner now distinguishes a fully captured, armed and restored 120-core fleet from partial/cancelled cleanup. The actual binding requires that ledger and its own 120 stop/restore records; held qualification also requires the exact owner, bank claim and separate live fleet/NoC proof. `ScratchStopped` now uses that combined check instead of reusing a pre-restoration stop proof. The real borrowed fleet proof still returns false, so no hardware access is enabled. Focused ASan/UBSan tests passed for all 120 restored roles, partial restoration, failed re-audit, the binding admission and real-scope denial. The non-loadable Haiku snapshot cross-build passed (SHA-256 `3de5154056a0b9c3adc84a7ed796595ad019533e2ed9b8e04e9a6c5e001b1639`); init rejects loading. Full regression session `49128` passed from an isolated source copy (`/private/tmp/q35-fleet-ledger-suite-20261124.log`). No physical projection, inference, fault recovery or speed is established. Continue only the rewrite.

> **Held and resumed route restoration, offline (2026-11-24 UTC):** snapshot service close now returns the selected route to worker zero before the held proof, and successful one-shot resume does so before binding cleanup and retirement. Both transitions require the exact owner and service phase; uncertain route failures retain the owner and do not replay resume. Focused ASan/UBSan lifecycle, integration and real-scope denial tests passed, including simulated route failure after resume. The non-loadable Haiku snapshot cross-build passed (SHA-256 `f6e4e01b3b7fc068e8e24c7489af532e36ab476fa441b83567d3cb8d93ad25c4`), init rejects loading. Full regression session `5193` passed from an isolated source copy (`/private/tmp/q35-held-route-suite-20261124.log`). Real held-fleet, firmware/NoC and retirement proofs remain denied; no hardware projection, inference or speed has been established. Continue only the rewrite.

> **Per-worker diagnostic route restoration, offline (2026-11-24 UTC):** the fixed-projection adapter now restores worker zero after each successful per-core IO or receipt audit, and retains the qualification without issuing a competing selection after failed IO or route restoration. The actual Haiku scope checks the locked owner, service, program, bank claim and mapping before returning the route; its real fleet runtime proof still denies execution. ASan/UBSan simulations passed for 120 routed workers, correct output and failed IO/route restoration; the existing integration and Haiku scope tests passed. The non-loadable snapshot cross-build passed (SHA-256 `d1743e945d73a6c9abab887ed8e1ef36c27b76238b851534e475e547b973e2c1`) with init rejecting loading. This diagnostic remains quadratic in fleet checks and must not become the Work decode hot path. Full regression session `60086` passed (`/private/tmp/q35-recenter-suite-20261124.log`). Held-close and post-resume route transitions are now tested offline; lifetime proofs remain open, and no physical projection or speed has been measured. Continue only the rewrite.

> **Earlier per-operation routing finding, now fixed offline (2026-11-24 UTC):** the actual projection adapter checks `RuntimeReady` before each per-core operation; that check requires worker zero, but the underlying per-core IO may leave the selected route on that worker. Successful nonzero-worker operations now return to worker zero before the next check; an uncertain failure retains ownership. The routed simulation now models this route mutation. The diagnostic also scans the fleet in `RuntimeReady` for each individual operation, yielding at least quadratic route checks for a projection; this is a qualification path and must not become the per-token Work fast path. Devise a bounded device-side dispatch path after correctness and safety are established.

> **Earlier held/resume route finding, now fixed offline (2026-11-24 UTC):** review of the actual close sequence found that its all-core restoration/verification walks can leave a nonzero runtime route selected. The real held and post-resume retirement checks require worker zero before `CheckFleet`; the new simulated lifecycle tests model the route transition. The non-loadable scope now selects worker zero at the held-audit boundary and after successful resume, retaining the owner on an uncertain route write; real admission remains denied. Separately bind stopped-state proof to the retained restoration ledger and current held observations: a prior parked receipt alone does not prove continued ownership. Do not replace the denied real proofs with unconditional success.

> **Single-session projection sequence, offline (2026-11-24 UTC):** the actual non-loadable Haiku context now composes scratch capture and staging, fleet route audit, service install and run, held close, output check, full scratch restoration, one-shot resume and retirement. It reports output validity separately from cleanup; failed numerical output still permits safe cleanup but cannot succeed. Failed post-launch actions retain the owner, while prelaunch failures attempt only guarded restoration and abandonment. The extracted sequence passed ASan/UBSan simulations including failures at every stage, bad output, failed cleanup and retained transfers. The real scope still denies the necessary held/NoC and retirement proofs; no card projection or speed is established. The Haiku snapshot cross-build passed (SHA-256 `ebfca3a38b4301d1d0f143e49ca3e5b5438b404c5a50cbe66737c2148477e400`), init rejects loading. Full suite session `20301` passed (`/private/tmp/q35-transaction-suite-20261124.log`). Continue only the rewrite.

> **Projection route restoration, offline (2026-11-24 UTC):** the real context route-audit wrapper now returns the selected runtime route to worker zero before the subsequent scratch operation; previously the 120-core audit ended at core 119, which the transfer scope rejects. Audit, root-select or mapping failures retain the scratch owner rather than proceeding after an uncertain route change. The extracted actual wrapper passed ASan/UBSan simulations for success and failure cases; the non-loadable Haiku snapshot cross-build passed (SHA-256 `fa76005f19df91836175e938a453e574c32c681111c4fc6e5e6b66cc7b2b2ae0`), init rejects loading. This is not a physical projection or a speed result. Continue only the rewrite.

> **Projection output check is one-shot, offline (2026-11-24 UTC):** a failed numerical comparison cannot be retried against a changed output buffer to make the same run pass. Scratch restoration remains permitted after numerical failure and does not convert the run to success. Focused scratch and 120-worker integration simulations passed with ASan/UBSan; the non-loadable Haiku snapshot cross-build passed (SHA-256 `bb20eca7bef521f9131f25076c0783e24144c7250b3dd39e396ac68c0ab9f71a`), with init rejecting loading. No physical projection or speed was measured. Continue only the rewrite.

> **Projection context finish, offline (2026-11-24 UTC):** the non-loadable snapshot context now prepares retirement while held, resumes only after the matching restored owner and separate scope proof, and cleans the binding after a successful resume. An already-closed service now still releases its binding and memory; failed cleanup retains them and reports failure. Focused ASan/UBSan simulations passed, including denied proofs, one-shot resume, resume failure and binding cleanup failure. The Haiku snapshot cross-build passed (SHA-256 `e4476840e55ca9816f2c7ffa278666860ea242c50c236bd903b882d9077bb4b2`); its init rejects loading. Real held/NoC, worker-zero transfer and post-resume retirement proofs remain denied, so this is not hardware qualification, inference or a speed result. Complete suite session `46382` passed at commit `ac882607ce` (`/private/tmp/q35-finish-suite-final-20261124.log`); two prior suites were invalidated by editing their shell script while running and ended with shell syntax errors. Continue only the rewrite.

> **Corrected 120-pair fleet qualification passed (2026-11-24 UTC):** tag `2026112300030021` inspected, started and audited all 120 reader/writer pairs, then stopped them, restored fleet images, closed mappings and reported `stage=13 captured=1 staged=1 restored=1 mappings_closed=1`, `clean_end=1`. The wrapper exited 0 and hot-reloaded stable55 generation4 without reboot. Independent postflight confirmed `cold0 active_owner0`, no lock or diagnostic process, matching stable/guard hashes and expected 4B/27B model metadata. Evidence is in `benchmarks/qwen35-role-fleet-20261124-ad`; both full post-run model hashes match (`benchmarks/qwen35-role-fleet-20261124-ad/post-model-hashes.txt`). Tag21 is consumed. TRISCs remained held: no projection, inference, warm outputs, general fault recovery or decode speed was established. Continue only the rewrite, then benchmark and integrate the assistant. Before card work verify both post-run model hashes and fresh idle/27B preflight.

> **Projection context enters scratch-held close, offline (2026-11-24 UTC):** the actual snapshot-witness qualification close now enters the held service path and retains the binding and snapshots. Controlled `Unsafe()` admits a held service only inside the active, non-retained qualification owner; the real scratch scope can consider that held state but still denies the held, retirement-preparation and resume proofs. The exact extracted context close, unsafe guard and full scratch/projection/retirement simulation passed, as did the actual Haiku scope denial test. The non-loadable Haiku snapshot cross-build passed (SHA-256 `7ea3f51953be676c597cab3649a63e728893a4d516723a0f4aea687e02ab4d52`; init rejects loading). Full suite session `61460` ended with a shell syntax error after its script was edited during execution; rerun required. A real held/NoC proof, safe worker-zero transfers, post-resume retirement proof and hardware qualification remain missing. This is rewrite work only, not an inference or speed result.

> **Held scratch retirement preparation, offline (2026-11-24 UTC):** the snapshot-witness qualification owner now requires one-time retirement preparation while the exact bank claim and restored scratch are still held, before the normal retirement path can succeed. A simulated 120-worker fixed-projection lifecycle now holds the service, verifies output and restores scratch, rejects wrong bank identity and missing resume proof, prepares retirement, resumes once and retires. The real Haiku scope's preparation proof remains explicitly false; the service hold is not yet connected to real scratch transfers, so this grants no hardware authority. Focused ASan/UBSan integration passed; the non-loadable Haiku snapshot build passed (SHA-256 `f283113efa549c84486790fa09be1ef117138cc27cc4239bad5ddeae914d7bf3`). Full suite session `5294` ended with a shell syntax error after its script was edited during execution; rerun required. Failed numerical validation must remain distinct from safe cleanup. Continue only the rewrite.

> **Scratch-held service close foundation, offline (2026-11-24 UTC):** the non-loadable snapshot witness now supports a separate close that stops and restores the fleet but retains snapshots and the exact scratch owner before any fleet resume. It requires caller proofs before and after reaching the held point and before a one-shot resume. Ordinary close cannot bypass the hold; stop, restore, held-proof or resume failures retain the owner and never auto-replay resume. The actual service owner passed ASan/UBSan simulations including wrong owner and all these failures; the normal close regression passed. A real-session-IO compile witness using synthetic admissions built successfully in a driver whose init rejects loading (SHA-256 `eba58399fb72d1e7df0582153d69c985182ae5cae4873a7562590649b67b61d6`). Full suite session `99874` passed (`/private/tmp/q35-scratch-held-proof-suite-20261124.log`). This API is not yet connected to the real projection scratch transaction, and no physical admission, scratch transfer safety, firmware exclusion or general no-reboot recovery is established. Continue only the rewrite.

> **Fixed-projection cleanup ownership gap (2026-11-24 UTC):** review after the successful 120-pair role test found that the current compile-only projection path does not yet establish scratch exclusivity across service close. `DataflowServiceOwner::Close` restores and resumes the old fleet, while `PioneerStoreContext::CloseDataflowRewrite` destroys the shared-role binding; only afterward does `MarkDataflowQualificationStopped` ask the borrowed scope to prove stopped state before scratch output verification and restoration. That proof currently fails closed. The existing scratch/service integration simulation sets its fake stopped proof explicitly and therefore does not prove this real transition. Before a physical projection, implement and test a retained ownership/cleanup protocol covering the interval through scratch verification and restoration, including firmware/NoC exclusion and worker-zero transfers; do not merely change the scope stub to return true. This is part of the rewrite, not inference or a benchmark.

> **Corrected fleet qualification ad running (2026-11-24 UTC):** tag `2026112300030021` started exactly once at `/boot/home/pioneer-q35-role-fleet-20261124-ad`, parent PID `578`, wrapper PID `579`. Both full model hashes passed; restricted driver60 generation3 hotloaded and client PID `681` is running. Fleet inspection prepared 120 cores, all 120 reader/writer pairs started and passed the corrected audit, and serial reports 120 stop completions. Stage 6 fleet-image restoration is running; final post-restore checks, mapping closure, stable-driver reload and clean end are not yet established. The complete target suite `63785`, reload suite `35680`, guard and wrapper/recovery tests passed; both post-ac model hashes matched. Independent preflight confirmed stable55 generation2 idle, no lock or inference/27B diagnostic, expected model metadata and matching staged bundle hashes (`benchmarks/qwen35-role-fleet-20261124-ad/preflight.txt`). Poll the same process, logs, state and serial from the saved offset; never restart or reuse tag21. Recovery script and stable backup are staged and hash-verified. On a retained or unknown failure capture evidence before recovery. This tests all 120 reader/writer pairs with TRISCs held, not inference or decode speed. Work only on the rewrite, then benchmark and integrate the assistant.

> **General resident-role loop bounds, offline (2026-11-24 UTC):** the rewrite exports exact service-loop symbols from shared and exclusive shims, use those bounds in the real shared-role binding, and make missing bounds reject shim PCs rather than accept startup/park code. Snapshot restore tails remain outside the running code range. Basic boundary and 120-pair fleet simulation tests passed and the non-loadable Haiku snapshot witness cross-build passed (SHA-256 `174e09e6fda62d7abcfebf448d03e36fbb1b01e5a4ccf3d6695c4fb8cd6788f8`; its init entrypoints reject loading). Full suite session `54800` passed (`/private/tmp/q35-runtime-loop-bounds-suite-20261124.log`). The live tag21 ad qualification uses its original staged binary and cannot include this offline change. Physical fleet success, inference and general no-reboot recovery remain unproven.

> **Fleet audit ac failed; valid shim PC identified (2026-11-24 UTC):** tag `2026112300030020` inspected and started all 120 pairs, then failed the audit on core1. The reader samples were `0xb4968,0x700cc`; `0x700cc` disassembles to the reader's valid shim service loop (`0x700b4` through `0x700d0`), while its error park is `0x700e4`. The old audit wrongly allowed only main code. Logs and trace are in `benchmarks/qwen35-role-fleet-20261124-ac`; the driver retained `cold1 active_owner1` and the lock. A single OFF pulse was sent after saving logs and verifying the recovery bundle; after the shutdown interval and SSH timeout, a single ON pulse was sent. Haiku booted via the pinned no-SD profile; the verified recovery script restored stable55 generation2. Independent postflight confirms `cold0 active_owner0`, matching stable/guard hashes and no lock. Both full post-run model hashes match (`benchmarks/qwen35-role-fleet-20261124-ac/post-model-hashes.txt`). Tag20 is consumed. A corrected audit accepting linker-exported exact service-loop bounds and rejecting park/restore code is being developed and tested offline; do not modify or rerun the consumed tag. No inference or decode speed was measured.

> **Corrected fleet qualification ad staged (2026-11-24 UTC):** fresh tag `2026112300030021` includes the linker-bounded shim-loop audit fix and confirmed mailbox rollback. Its Haiku cross-build passed (candidate SHA-256 `8e95744222cc234bc46d85500a8dbcfd6f0795e3f68ad6a6c1a4b2a3539f3ee9`, client `0e949a6bd166b97d90d44b017b2718677374327aec7074905aa983ff806c9251`; selected-frame envelope `18288/18432` with 4096-byte allowance, not whole-program proof). Build guard and ad/ac/ab one-shot/recovery simulations passed. Candidate, client, wrapper, recovery script and stable backup were staged and hash-verified at `/boot/home/pioneer-q35-role-fleet-20261124-ad`; see `benchmarks/qwen35-role-fleet-20261124-ad/staged-hashes.txt`. Tag21 has not run. Reload suite `35680` and full target suite `63785` passed; both post-ac full model hashes match. Before hardware use require both pinned hashes, passed suites, stable55 idle, no 27B diagnostic or lock, and fresh recovery-bundle hashes. The wrapper repeats both full model hashes and idle checks before its driver swap. This tests roles only with TRISCs held, not inference or throughput. Work only on the rewrite, then benchmark and integrate the assistant.

> **Corrected service-loop audit, offline (2026-11-24 UTC):** the rewrite exports exact per-role service-loop bounds from the linked shim, validate them in the image builder, and accept only those aligned loop PCs or the actual service text in startup/fleet audits; error park and restore code remain excluded. The focused ASan/UBSan fleet simulation passed using observed reader PC `0x700cc`, and separately rejected the error park; the Haiku restricted cross-build passed (offline SHA-256 `60117efbfe70e53842368e9f5bbd41c1bd6abfbcf3c44ae6c59b82192fe075f2`, selected-frame envelope `18288/18432` with 4096-byte allowance, not whole-program proof). Full target suite session `87281` passed (`/private/tmp/q35-service-loop-suite-20261124.log`). This offline build uses consumed tag20 for compile checking only: never install it. Physical fleet success and no-reboot recovery are still unproven.

> **Fleet audit qualification ac running (2026-11-24 UTC):** tag `2026112300030020` was launched exactly once at `/boot/home/pioneer-q35-role-fleet-20261124-ac` with parent shell PID `585` and wrapper PID `586`; the model hashes completed, driver60 generation3 hotloaded, and client PID `695` is running. Serial has completed held-core image capture and reached stage 5 image staging; no worker release is yet reported. The full rewrite suite `12238`, reload suite `60196`, tag guard, wrapper/recovery simulations and cross-build passed. Post-ab full model hashes matched. Independent preflight confirmed stable55 generation2 idle, no lock or inference/27B diagnostic, expected metadata, tag unused, and matching candidate, client, wrapper, recovery and stable-backup hashes (`benchmarks/qwen35-role-fleet-20261124-ac/preflight.txt`). Poll the same process, wrapper exit/state/logs, and serial from the saved offset; do not restart or reuse tag20. The staged recovery script and stable backup are hash-verified. If retained or unknown failure occurs, capture evidence before recovery; general no-reboot recovery is not proven. TRISCs remain held; this is not inference or a decode benchmark. Work only on the rewrite, then benchmark and integrate the assistant.

> **Mailbox pre-release rollback, offline (2026-11-24 UTC):** the rewrite now restores confirmed mailbox-initialization writes only when the affected core remains held and no handoff, reset, or release was attempted. They then stop the already-started prefix once and recheck original mailbox, handoff, reset and fleet images. Unconfirmed writes and failed restoration retain the owner. The Haiku cross-build passed (offline SHA-256 `8578e3e8e9824da62748834e01edf02bcc3c3a936f3608edf5679b611c965093`, selected-frame envelope `18288/18432` with 4096-byte allowance, not whole-program proof). The focused ASan/UBSan controller test `59639` passed for confirmed-write recovery, failed restore and unconfirmed-write retention; full suite session `54265` passed (`/private/tmp/q35-fleet-mailbox-rollback-suite-20261124.log`). The build uses tag20 only for offline compilation; never install or run it. The already-running ac hardware test uses its original staged binary and cannot include this change. No general no-reboot recovery is established.

> **120-pair hardware qualification failed (2026-11-24 UTC):** one-shot tag `2026112300030019` ran at `/boot/home/pioneer-q35-role-fleet-20261124-ab`. Inspection prepared 120 cores and all 120 pairs reached pre-stack phase 3, but the fleet service audit failed on core 0. The wrapper exited 1 and reported driver60 generation7 `cold1 active_owner1`; stage 9 had captured and staged images but had not restored them or closed mappings. The exclusive lock remains retained. Evidence is in `tools/pioneer/benchmarks/qwen35-role-fleet-20261124-ab`; do not restart or reuse the tag. After verifying recovery-script and stable-backup hashes and syncing, one authorized front-panel OFF pulse was sent, SSH remained unreachable through the shutdown interval, and one ON pulse was sent. Haiku booted, and the hash-verified recovery script restored stable55 generation2. Independent postflight confirms `cold0 active_owner0`, the stable and guard hashes, no lock or diagnostic process, and expected model metadata; both full post-run model hashes match their pinned values (`benchmarks/qwen35-role-fleet-20261124-ab/post-model-hashes.txt`). Preflight stable55 generation6 was idle, lock absent, no 27B diagnostic, and target suite `92744`, reload suite `33926`, and fleet simulation `87504` passed. TRISCs stayed held; no inference or decode rate was measured. Continue only the rewrite, then benchmark and assistant integration.

> **Next fleet audit qualification preparing (2026-11-24 UTC):** fresh tag `2026112300030020` builds the same restricted 120-pair role qualification with the new audit phase and readiness flags; tag0019 remains consumed and the build guard rejects it. Cross-build passed (candidate SHA-256 `89ac5cfae3d116b8b2ffdaced5f1e56e672c877918a309d11a8bb48736ae8e95`, client `5b7278b870007299331dffa2d34b930f05b3e152bc2eac347eacf02a4e9618c8`, selected-frame envelope `18064/18432` with 4096-byte allowance, not whole-program proof). Tag20 build guards and the ac/ab one-shot plus recovery simulations passed. The intended wrapper SHA-256 is `4861bcc240b97819da93d2f2f58fa7f30d157f405a55a2d1a1a7a4785d563a00`, recovery script `0cf751df4a50f82d1a5d5edc0452839a39ac00f0d89c45078518c62f807840d7`. Both full post-ab model hashes match. Reload suite session `60196` and full rewrite suite session `12238` passed. The candidate, client, one-shot wrapper, stable backup, and recovery script are staged with matching hashes in `/boot/home/pioneer-q35-role-fleet-20261124-ac` (see `benchmarks/qwen35-role-fleet-20261124-ac/staged-hashes.txt`). Tag20 has not run. Before any card work verify both full model hashes, completed suites, stable driver idle, no 27B diagnostic or lock, and recheck the staged recovery bundle. TRISCs stay held; no inference or decode rate. Continue only the rewrite, then benchmark and assistant integration.

> **Fleet mailbox audit detail, offline (2026-11-24 UTC):** the phase-3 readiness failure now reports a predicate bitmask, not raw mailbox contents: bit 0 header, bits 1–2 reader/writer startup receipts, bits 3–5 command/ack/stop, bits 6–7 completion, bits 8–9 stop receipts, and bits 10–11 role status. The actual ASan/UBSan controller simulation distinguished a missing writer-start receipt (phase 3, bit 2) from an out-of-range reader PC (phase 4) and retained the owner. The Haiku restricted fleet cross-build passed with SHA-256 `98fb0a914b19c61f3e04ad5d0e9cae8df46f4fdf2753594dab9050bf7e11bef4` and selected-frame envelope `18064/18432` including a 4096-byte allowance, not a whole-program proof. That build uses consumed tag0019 for compilation only; never install or run it. No new hardware execution occurred.

> **Fleet audit diagnostics, offline (2026-11-24 UTC):** the actual fleet audit now records which admission, mailbox, PC-range, stable-mailbox, or final-route check failed, including fixed code PCs for a PC-range failure. ASan/UBSan controller simulation passed with injected missing writer-start receipt and out-of-range reader PC, each retaining the owner. The Haiku restricted fleet qualification cross-build passed (driver SHA-256 `aa3e62215d196abe34753d0209e6fbfdde2bd52f7be862daea48851810cce4b5`, selected-frame envelope `18064/18432` including 4096-byte allowance, not whole-program proof). This was built offline with consumed tag0019 for compilation only: never install or run that build. The tag0019 failure cannot be diagnosed retrospectively from its old logs; no hardware inference or general no-reboot recovery was established.

> **Snapshot service selects restore images, offline (2026-11-24 UTC):** the real service-resource installation now selects the snapshot-backed stop-and-restore reader/writer images before any capture or release. If selection fails, it destroys only a clean binding; failed destruction retains the owner and marks cold rather than freeing dependent resources. The full target suite passed (`/private/tmp/q35-auto-restore-select-suite-20261124.log`), including the extracted actual-install ASan/UBSan test and actual shared-binding simulation, and the non-loadable Haiku snapshot build passed with driver SHA-256 `c2f1711dc57e6b9e9a0aa2086ed5346e18f7755da5cdd918143219ceee85eccc`; its load entrypoints still reject hardware. The running tag0019 candidate is unchanged. Runtime release, physical ownership and general fault recovery remain unqualified.

> **Read-only partial-start recovery, offline (2026-11-24 UTC):** if a fleet start fails on a core before that core attempted any write or release, the controller now stops and restores the already-started prefix once, verifies their saved state and the full held-fleet images, and ends the failed transaction cleanly. An uncertain release or failed stop still retains the owner. ASan/UBSan tests covered a read mismatch on core7, all seven earlier pairs restored, original images and handoffs, and an injected stop failure that remains cold. The Haiku cross-build passed (`18064/18432` selected-frame envelope plus 4096-byte allowance, not a whole-program proof; driver SHA-256 `a8df403ed055b9a5317a4abb3fbcfec75771ba43460a783e92751b665a1f9caa`). This is for a future candidate; the tag0019 hardware run uses its original binary. No general no-reboot recovery is proven.

> **Pre-release fleet staging rollback, offline (2026-11-24 UTC):** for a confirmed image-staging failure before any fleet worker is attempted, the owner can now restore and audit the held fleet images, close mappings and allow clean bank teardown without setting cold. The actual controller simulation covered a one-time route failure and verified all 120 original images; an uncertain release still retains the owner. The ASan/UBSan fleet test and Haiku qualification cross-build passed (`17984/18432` selected-frame envelope, not a whole-program proof; driver SHA-256 `10c97414358df08c319bcf944c91abb0066f12cdc6ce99072850596061643312`). This is local work for a future candidate, not the tag0019 binary currently running; no new hardware or general no-reboot recovery is established.

> **120-pair hardware qualification staged (2026-11-24 UTC):** restricted tag `2026112300030019` admits only fixed resident-role staging/start/audit/stop/restore, with TRISCs held and no inference. The Haiku candidate cross-build and its stack check passed (`17984/18432`, selected frames plus 4096-byte allowance; not a whole-program proof). Driver SHA-256 `df25adf3c02ad8fe30a01233ea84797e1b6ad6dec21d9123c57b0a1be0d944e4`; client `069bc9a37aa36c193b6b337a3ef73e475f41d2ee8a692b13900d24a735a67089`. Client, build-guard and one-shot/recovery wrapper simulations passed, including a running marker after a verified fresh boot. Candidate, client, stable backup and recovery script are hash-verified in `/boot/home/pioneer-q35-role-fleet-20261124-ab`; wrapper SHA-256 `4f0c4a0c216bed92d4667081b4eabad36fcd6917c348552c33db40f33c60a6c0`, recovery SHA-256 `42d32dbe9ee6d01edbf6b57c8f82d0c8d3285e323df5d0369d520d9632ab983c`. Stable55 generation6 was idle with no lock or 27B diagnostic on staging. Target suite session `92744`, reload suite `33926` and final fleet simulation `87504` all passed; repeat idle/27B preflight before the one-shot. Serial starts at the offset in `tools/pioneer/benchmarks/qwen35-role-fleet-20261124-ab/serial-start-offset.txt`. Tag0019 has not run. Failed partial-fleet recovery can still require a power cycle. Continue only the rewrite, then benchmark and assistant integration.

> **120-pair resident startup, simulated (2026-11-24 UTC):** the fixed-image role controller can now start the reader/writer pair on every core, audit all pairs after the last start and before any stop, then stop and restore each tile and the captured fleet images. The actual controller and PCI adapter passed ASan/UBSan with per-tile code, private RAM, reset controls, mailboxes and PCs; tests also cover an uncertain release and a missing startup receipt, retaining the owner on either failure. The fleet variant was barred from kernel builds for this simulation; the TRISCs remain held and no projection or inference is performed. The complete target suite passed (`/private/tmp/q35-fleet-service-suite-20261124.log`), followed by final single-worker pre-stack, service and fault tests and the fleet test after the stack-frame refactor. Haiku service and fault compatibility builds passed with selected-frame envelopes `17696/18432` and `18272/18432`; these sums include a 4096-byte allowance, not a whole-program proof. Partial-fleet recovery, physical launch and general no-reboot recovery remain incomplete.

> **Partial-start cancellation wait, offline (2026-11-24 UTC):** the shared-role binding now waits a bounded number of polls for both stackless shim receipts when cleanup reaches a tile during startup. The PCI adapter rechecks owner, route, reset, cancellation authority and, when applicable, drainage of the earlier stack release; unexpected handoff values fail closed. It still consumes at most one cancellation write, retaining an uncertain attempt instead of resending it. Simulated PCI tests cover delayed readiness, deadline, missing authority, malformed handoff and an uncertain write, with the actual adapter run under ASan/UBSan in all three build variants. The full target suite passed (`/private/tmp/q35-cancel-wait-suite-20261124.log`), as did the final non-loadable Haiku snapshot-witness build (`/private/tmp/q35-cancel-wait-build-final-20261124.log`, driver SHA-256 `de1f129f53ec0b4244f4609325282b2e55a0bc8fe66ab85326912d729a913561`; its load entrypoints reject hardware). These are simulated checks, not physical proof of launch or general no-reboot recovery. Continue only the rewrite, then benchmark and assistant integration.

> **Actual-model preload passed (2026-11-24 UTC):** restricted tag `2026112300030018` authenticated the actual 4B GGUF and uploaded 2740498432 bytes with strict span verification; the client reported `load_seconds=507.263910 clean_end=1`. The wrapper restored stable55 generation6 without reboot; independent postflight confirmed idle, correct stable/guard hashes, no exclusive lock or inference/diagnostic process, and expected model metadata. Both full post-run model hashes matched their pinned values. Evidence: `tools/pioneer/benchmarks/qwen35-model-preload-20261124-aa/RUN.md`. Tag0018 is consumed. This proves preload and teardown only, not projection, inference, general recovery, warm output or decode speed. Continue only the rewrite, then benchmark and assistant integration.

> **Actual-model preload qualification aa started (2026-11-24 UTC):** complete rewrite suite session `42675` passed; both post-z full model hashes matched. Independent preflight saw stable55 generation4 idle, no lock and no 27B diagnostic. The hash-verified tag `2026112300030018` one-shot wrapper ran as Haiku process 859 at `/boot/home/pioneer-q35-model-preload-20261124-aa`; it repeated full model hashes and idle checks before driver swap. The stable backup and recovery script were staged and hash-verified.

> **Actual-model preload qualification staged (2026-11-24 UTC):** restricted tag `2026112300030018` and its client authenticate the pinned 4B GGUF, build the rewrite layout, upload its exact 2740498432 payload bytes using the same strict seven-bank span path, then end the span and bank sessions; no graph, tokenization, inference or CPU fallback is admitted. The Haiku cross-build passed (driver SHA-256 `0dcabe55d701e1288ad97fb3a8ac61500b9d1b09b804582c36303de644973109`, client `dfb25a19e906bf7031e5dbb22ce093edff12b5cd672cd2dcbd2f09d2ce016842`). Actual-client begin and session simulations cover missing support, lost/failed operations, close-only uncertainty and clean bank teardown after a completed upload with invalid final metadata. Build guard negatives and the one-shot recovery wrapper tests pass. Candidate, client, stable backup, wrapper and recovery script are staged and hash-verified at `/boot/home/pioneer-q35-model-preload-20261124-aa`; wrapper SHA-256 `cfae26a7af142f64b544e8584d673519202b925e43209a0f25a77cb724b1632b`, recovery SHA-256 `d7d7980247dc787e0536de1aea343a4ff0c5029b48b07cefd67de517099ec754`. Full rewrite suite session `42675` is running. Before any card operation, await it, freshly verify stable55 idle, no 27B diagnostic or lock, and both model hashes; the wrapper repeats preflight and verifies restoration. Tag0018 has not run. No inference or throughput is measured. Continue only the rewrite, then benchmark and assistant integration.

> **Seven-bank strict preload passed on hardware (2026-11-24 UTC):** after full preflight and the snapshot fix, tag `2026112300030017` loaded as driver60 generation3. Seven fixed 4096-byte transfers, one per bank, each completed with exact device readback and host echo; the snapshot/image was restored and both span and bank sessions ended. The wrapper hot-restored stable55 generation4 without reboot. Independent postflight confirmed `cold0 active_owner0`, expected stable/guard hashes, no lock or diagnostic process, and expected model metadata. Evidence: `tools/pioneer/benchmarks/qwen35-supported-span-20261124-z/RUN.md`. Both full post-run model hashes matched; evidence is in `tools/pioneer/benchmarks/qwen35-supported-span-20261124-z/post-model-hashes.txt`. This is not a full model upload, larger-span qualification, projection, inference, general recovery or throughput result. Continue only the rewrite, then benchmark and assistant integration.

> **Snapshot-fix qualification z running (2026-11-24 UTC):** after y recovery, both full model hashes matched and the complete updated rewrite suite session `21937` passed. The staged tag `2026112300030017` wrapper is running as Haiku process 580 and repeating both full model hashes before any card operation. Poll that same PID, `/boot/home/pioneer-q35-supported-span-20261124-z/{wrapper.exit,state,wrapper.stdout,wrapper.stderr}`, and the serial trace from the offset in `tools/pioneer/benchmarks/qwen35-supported-span-20261124-z/serial-start-offset.txt`; do not restart or reuse the tag. Stable55 generation2 was idle before the wrapper. If it retains a cold owner, save the trace and use the verified pre-staged recovery script; general no-reboot fault recovery remains unqualified. No inference or throughput has been measured. Continue only the rewrite, then benchmark and assistant integration.

> **Snapshot fix staged for qualification z (2026-11-24 UTC):** after y recovery, stable55 generation2 is idle, the exclusive lock is absent and model metadata matches. Tag `2026112300030017`, fixed client, stable backup, one-shot wrapper and y/z-aware recovery script are staged and hash-verified at `/boot/home/pioneer-q35-supported-span-20261124-z`. Wrapper SHA-256 `69616000942340059170ae8573c32cec9639d9c682784ee478a823e4536288da`, recovery script SHA-256 `f4d1b9683bc329e0f33dd38b936e4e60600dea5386e89a77bc3c1c2c2947a25d`. Full post-recovery model hashes session `33267` and full rewrite suite `21937` are still running; poll them and do not touch the card until both pass, then fresh idle/lock and full preflight checks remain required. Tag0017 has not run. No inference or throughput measured. Continue only the rewrite, then benchmark and assistant integration.

> **Stable55 restored after preload qualification y (2026-11-24 UTC):** one authorized OFF/ON cycle and pinned Fedora-to-Haiku handoff completed. The pre-staged y recovery script restored stable55 generation2; independent postflight shows `cold0 active_owner0`, expected stable/guard hashes, no lock or diagnostic process, and expected model metadata. Both full post-recovery model hashes matched; evidence is in `tools/pioneer/benchmarks/qwen35-supported-span-20261124-y/post-model-hashes.txt`. The root preload snapshot fix is checkpoint `21ea6f3a75`, and its full updated suite passed in session `21937`. The 0017 candidate must not touch the card until its tests, both model hashes, fresh idle check and staged recovery verification pass. Evidence: `tools/pioneer/benchmarks/qwen35-supported-span-20261124-y/RUN.md`. No model output or throughput has been measured. Continue only the rewrite, then benchmark and assistant integration.

> **Preload snapshot defect fixed; y recovery running (2026-11-24 UTC):** restricted tag `2026112300030016` failed before device program release: trace shows root resident lease and host buffers prepared, then span preparation entered without reaching source verification; receipt `started=0 completed=0 nonce=0 recovery=1`. The exclusive-takeover build omitted the root panel snapshot required by preload. `MapQ38Panel` now allocates exactly that one root snapshot for preload and no fleet snapshots; `BeginResidentSession` preallocates it before PCI reservation, so its allocation failure returns before touching the card. An extracted test of the actual mapping rejects the old code and passes the fix; a simulated pre-reservation allocation failure makes no device reservation. Fresh tag0017 Haiku cross-build passed (driver SHA-256 `dde75fc1700b9c542ffc6b21aef8d6920d7ce27603ce984fe041782b21732011`, client `696c41afab92c7808fe0a34ff4aa7ffeb3e4028e2149032a1479d2c80c803676`); full updated suite session `21937` is running. The y owner was retained cold and its logs/staged recovery files were verified; one authorized OFF/ON cycle was sent and Fedora booted. Restore stable55 using the pinned no-SD Haiku handoff and staged y recovery script before any further card access. Evidence: `tools/pioneer/benchmarks/qwen35-supported-span-20261124-y/RUN.md`. No inference or throughput measured. Continue only the rewrite, then benchmark and assistant integration.

> **Instrumented preload qualification y running (2026-11-24 UTC):** stable55 generation2 was idle, no diagnostic/lock was present, and both post-recovery model hashes matched. Candidate tag `2026112300030016`, client, stable recovery copy, wrapper and recovery script are staged and hash-verified at `/boot/home/pioneer-q35-supported-span-20261124-y`. The one-shot wrapper is running as Haiku process 568, performing its own full model hashes before any card operation; poll that same process, `wrapper.exit`, `state`, and logs. Serial capture `/private/tmp/pioneer-haiku-recovery.kFZP6j/screenlog.0` begins at the offset in `tools/pioneer/benchmarks/qwen35-supported-span-20261124-y/serial-start-offset.txt`. Do not restart the wrapper or reuse tag0016. If it retains cold, preserve evidence and use the pre-staged hash-verified recovery procedure; no-reboot recovery is not yet qualified. No inference or throughput has been measured. Continue only the rewrite, then benchmark and assistant integration.

> **Preload failure localization candidate (2026-11-24 UTC):** tag `2026112300030016` adds qualification-only serial milestones across resident lease, host buffers, image preparation, device release, completion and readback; it does not change the transfer checks or authorize inference. The client logs the returned upload receipt only when the ioctl replied, and labels an absent reply separately. Driver SHA-256 `2c43af6bbe0e709ae20c03f4e48e3d0fb33a13f39e53662537e14a530b4b6475`, client `696c41afab92c7808fe0a34ff4aa7ffeb3e4028e2149032a1479d2c80c803676`, selected stack envelope 13296/18432 bytes (not a whole-program proof). Haiku cross-build, supported-counter image/controller/service simulations, exclusive-open and guard negatives, and y one-shot/retained-recovery host simulations passed. This candidate has not run on the card; no-reboot recovery for a retained upload fault remains unimplemented. After confirming both post-recovery hashes and fresh idle state, stage and verify the recovery bundle before any one-shot. Continue only the rewrite, then benchmark and assistant integration.

> **Stable driver restored after qualification x (2026-11-24 UTC):** the authorized single OFF/ON cycle and pinned Fedora-to-Haiku handoff returned the machine to Haiku; the verified staged script restored stable55 generation2. Independent postflight shows `cold0 active_owner0`, expected stable/guard hashes, no exclusive lock or diagnostic process, and unchanged model metadata. Both full post-recovery model hashes matched; evidence is in `tools/pioneer/benchmarks/qwen35-supported-span-20261123-x/post-model-hashes.txt`. The first bank preload failure remains unexplained; tag0015 is consumed. No-reboot recovery for this failure is not implemented. Full offline rewrite suite session `12344` passed. Continue only the rewrite, then benchmark and assistant integration.

> **Supported-counter qualification x retained cold (2026-11-24 UTC):** after fresh idle/lock/model-hash preflight, tag `2026112300030015` loaded and the exclusive client failed at bank0 strict span upload. It produced no successful receipt; driver60 generation13 became `cold1 active_owner1` and retained its owner and exclusive lock. This candidate exposes no recovery ioctl; no-reboot recovery is not available for this fault. Evidence: `tools/pioneer/benchmarks/qwen35-supported-span-20261123-x/RUN.md`. The staged recovery script, stable driver copies and candidate hashes were verified, logs were saved, and one authorized front-panel OFF hold was sent. SSH timed out after the hold. Allow the board to settle, check power-state evidence, then send ON once; do not repeat OFF. Follow the pinned Fedora NVMe/kexec path and staged recovery procedure; no SD or hardware changes. Tag0015 is consumed. The full rewrite test suite passed offline in session `12344`; it does not qualify this physical failure. No inference or throughput was measured. Continue only the rewrite, then benchmark and assistant integration.

> **Supported-counter physical qualification w failed cleanly (2026-11-23):** after verified full preflight hashes and an idle stable driver, restricted tag `2026112300030014` loaded on driver60 generation11; its fixed-transfer client exited 1 without diagnostic output or a success receipt. The stable driver55 hot-restored at generation12 with `cold0 active_owner0`, no lock and no diagnostic process; both post-run model hashes matched. The client omitted the exclusive open required by `BeginResidentSession`, a concrete defect and likely cause, but the uninstrumented run does not establish its precise failure stage. No transfer or inference is qualified. Evidence: `tools/pioneer/benchmarks/qwen35-supported-span-20261123-w/RUN.md`. The client now uses and verifies `O_EXCL`, reports failed stages, and a fresh tag `2026112300030015` has been cross-built; offline exclusive-open, close-only and guard tests pass. Candidate driver SHA-256 `e0cd6d579fbb2622ec37dc70567c55602b2e5dabd2ec85afafcc51c920213949`, client `731efea4edb6381e969397856d8303e0915cc00c94524fa874ab940cad105447`. Do not reuse tag0014. No model output or throughput has been measured. Continue only the rewrite, then benchmark and assistant integration.

> **Supported-counter preload qualification prepared (2026-11-23):** added a separately tagged Haiku driver that exposes only strict preload, bank-session and reload operations, with exactly one fixed 4 KiB pattern per bank in bank order. It uses the actual supported-counter image and checks the same readback receipt as model preload. The Haiku cross-build and simulated fixed-client, malformed-reply and build-guard checks pass; a reload routing test rejects inference and recovery operations. Driver SHA-256 `7fee6e7322394343c54acb628b1ab5d3fcff938cffb873d8e9979a76821f36f2`, qualification client `1a6cf9547a3087f74171584702ddf6d49267ce847bcea46a1e3c849464e525dd`; conservative selected-frame stack estimate 13264/18432 bytes, not a whole-program proof. Candidate, client, stable driver and recovery script are staged and hash-verified on Haiku at `/boot/home/pioneer-q35-supported-span-20261123-w`; stable55 was idle at generation10 and both model hashes matched. This is not yet a card test, model upload, inference, recovery proof or throughput measurement. Continue only the rewrite, then benchmark and assistant integration.

> **Verified model preload, offline (2026-11-23):** the dataflow client now uses the strict span transport during initial model loading and requires the device readback/host echo to match every uploaded word before accepting each span. Work inference remains device-side; this CPU byte comparison is load verification, not inference. This may increase model-load time and does not establish decode speed. The actual Q35 span ioctl, service, controller and generated RV32 image passed ASan/UBSan simulation across seven banks and page/hash publication; a corrupted device write was rejected and retained before publication. The normal build entry point now offers `--compile-supported-span-prototype` only with a non-loadable device-dispatch witness. The combined Haiku build passed and rejects loading (driver SHA-256 `7bd6ce064f3fc3d9692b0af9176741fabc75f965af4156409d22924bc4d16216`, client `fedbc13c4ce28be11cde124c0bdc71349777840888a1d47b943113385a9a9de9`); the default control is unchanged. The expanded preload tests passed; the full rewrite suite passed in session `60890`, log `/private/tmp/q35-verified-preload-suite-20261123.log`. The candidate has not run on the card; fleet ownership, no-reboot recovery, model output and throughput remain unverified. Continue only the rewrite, then benchmark and assistant integration.

> **Supported-counter Q35 preload candidate, offline (2026-11-23):** the rewrite's model loader uses a separate span firmware and host controller, which also read unsupported register `0x20c`. Added a separate Q35 firmware image and matching host summary that avoid the register, check supported response/request and write counters, and reserve the unused summary slot as zero. An opt-in `PIONEER_QWEN35_SUPPORTED_SPAN_COMPILE_ONLY=1` build generates and embeds the image only in the non-loadable rewrite witness; both recovery qualification and device-dispatch trial builds are explicitly rejected. The candidate is not selected by the normal runtime and has not been run on the card. The actual generated RV32 image and host controller passed ASan/UBSan simulation across all seven banks, 4 KiB to 1 MiB, strict and Work transfers, exact simulated bytes, corrupt summaries, missing responses and retained faults; both forbidden build-guard tests passed. The old strict and Work span images rebuilt to their original hashes and passed their existing controller/image controls. The Q35 image text SHA-256 is `517c0be9ab3c8c33815ae55e3bbc81562b1a2c88c14c25c1427649f45088ca6b`; the non-loadable integrated driver is `7bd6ce064f3fc3d9692b0af9176741fabc75f965af4156409d22924bc4d16216`, and the default control remains `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. Full rewrite suite session `41698` passed with the image tests included; log `/private/tmp/q35-integrated-span-suite-20261123.log`. The fleet proof gates and no-reboot recovery remain incomplete. No new hardware inference or throughput was measured. Continue only the rewrite, then benchmark and assistant integration.

> **Blackhole supported read counters, offline (2026-11-23):** the private Q35 scratch and graph-stream bank transfers no longer read NoC register `0x20c`, which Tenstorrent's [Blackhole counter documentation](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/NoC/Counters.md) marks unsupported. They use the supported read-response, accepted and read-request counters together with the existing outstanding/idle checks; the historical 27B path is unchanged. The retained-transfer observer also skips `0x20c`; its unused counter slot is zero. A simulated Blackhole mock that rejects that register failed on the previous code and passes with this change, including all three upload stages, graph-stream verification and an accepted request with no read response. The legacy store test and ASan/UBSan rewrite tests passed. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `3b138e660970be2d83652c005028bb9b576cbebdfe264304df09e0453f055ad2`, unchanged default control `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`). Full suite session `68058` passed; log `/private/tmp/q35-supported-counter-suite-20261123.log`. No card run has verified these counters, and the fleet proof gates still deny launch. Continue only the rewrite, then benchmark and assistant integration.

> **Fleet-check route restoration, offline (2026-11-23):** the diagnostic's held, installation, runtime and stop checks now share a fleet sweep that returns to worker zero after a denied per-core proof. A failed or partially applied selection, failed return, lost session identity or wrong starting route retains the scratch owner and quarantines the bank, host page and lease; an uncertain selection is not followed by a competing TLB write. The real Haiku scope passed focused ASan/UBSan tests with simulated fleet proofs, including failures at worker seven, during return, and after identity loss. The non-loadable Haiku snapshot cross-build passed (driver SHA-256 `b1f92196fc47dabe12b8f5ae40cf3d61da9aa1c636b59e952780aa46a98e5153`, unchanged default control `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`). The prior expanded suite session `67535` passed before this fleet-route change; the final change passed the focused scope test and cross-build. The fleet proof gates still deny real service launch, and no new inference or throughput was measured. Continue only the rewrite, then benchmark and assistant integration.

> **Retained transfer observation, offline (2026-11-23):** a still-attached diagnostic session can now read the retained transfer's command and sample its NoC counters twice under the original caller/generation and retained-owner checks. It checks the held worker, route, mappings, PCI status and exact counter deltas, and rejects unsafe dispatch, changed commands, changed counters, lost authority or a still-pending request. Even matching samples leave the bank, host page and lease quarantined: they are observations, not lifetime exclusion or permission to restore, retry or unload. There is no ioctl, no ability to reattach after detachment, and no completed no-reboot recovery. Focused ASan/UBSan tests passed for capture and all upload stages and for the real scope over simulated IO; the non-loadable Haiku snapshot cross-build passed (driver SHA-256 `07a9dbc5c9fbd29f3bea52829e41d6ae2abe6f16ab3ab6b0ca157d5f35418bd1`, unchanged default control `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`). Updated suite session `67535` passed, log `/private/tmp/q35-late-observation-suite-20261123.log`; it started before the final scope and test refinements, which passed separately. No card access or throughput measurement occurred. Continue only the rewrite, then benchmark and assistant integration.

> **Retained NoC command evidence, offline (2026-11-23):** the private scratch failure record now includes the exact ten command words, transfer direction and stage recorded immediately before an attempted NoC doorbell. The trace is cleared before each command, so a rejected command cannot inherit an earlier command's evidence. Simulated timeout tests check capture reads and all three upload stages; a scope denial has no issued trace. The default resident-store regression and scratch ASan/UBSan tests pass. The non-loadable snapshot Haiku cross-build passed (driver SHA-256 `feca11f04eab2bad4b4dd9992693d6a32820b55331f09b96adadb04d834ea078`; unchanged default control `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`). The full updated suite passed in session `45239`, log `/private/tmp/q35-command-trace-suite-20261123.log`; the previous suite reached its final PASS marker, though its exit status was not preserved. The trace does not prove completion or authorize a retry, release, or no-reboot recovery; the real fleet proof gates still deny execution. No card access or throughput measurement occurred. Continue only the rewrite, then benchmark and assistant integration.

> **Retained scratch-transfer failure evidence, offline (2026-11-23):** the scratch owner now keeps the failed page, operation and transaction phase, captured/attempted page counts, the pre-quarantine lease flags, and the underlying resident transfer result including NoC counters. This distinguishes a denied transfer, a capture read timeout, a host-to-L1 timeout, a potentially issued GDDR write and a restore mismatch. ASan/UBSan tests inject these cases and confirm the retained session owner still exposes the receipt. The information is internal only: no diagnostic ioctl, late-completion proof, retry authority or no-reboot fault recovery is implemented. The non-loadable Haiku snapshot witness cross-build passed with driver SHA-256 `7b682e63f0e3b6a813eacdddf88082b481c45c9a585637d5588e9c2aa38673af`, unchanged default control `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`; stack estimates do not cover a real ioctl caller. The expanded suite reached its final PASS marker, log `/private/tmp/q35-transfer-receipt-suite-20261123.log`; its process exit status was not preserved. No physical card use or decode speed measurement occurred. Continue only the rewrite, then benchmark and assistant integration.

> **Captured but unmodified scratch cancellation, offline (2026-11-23):** a diagnostic may now abandon after snapshot capture and before staging if the program is unstarted, the private claim still matches and the Haiku scope independently approves the held/quiet session. The sticky claim and holder survive until bank-context destruction; no bank writes are needed for this cancellation. The actual session abort wrapper and Haiku scope passed ASan/UBSan tests with simulated fleet proofs, including checking all 680 pages remain unchanged. The separate staged-then-restored unstarted abort and published-run refusal also passed focused tests. The snapshot witness cross-build passed with driver SHA-256 `158b60a4540cb8b347fa15b392375b6bdaba3ccc76cf1f2d1051e5d3f566f2d0`, unchanged default control `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. Full suite session `22896` passed; log `/private/tmp/q35-real-scope-final-suite-20261123.log`. Physical fleet proofs still deny access; post-start no-reboot recovery, hardware output and decode speed remain unverified. Continue only the rewrite, then benchmark and assistant integration.

> **Haiku diagnostic scope and pre-run cancellation, offline (2026-11-23):** the non-loadable witness now uses a concrete Haiku scope that checks the borrowed session identity, exclusive bank claim, firmware status, and existing per-worker held/quiet and runtime proof gates. Those fleet proofs still fail closed, so this is not permission to access or launch the card. Scratch operations run through the actual session wrapper with checked, scoped internal admission. After a staged but unstarted run, the owner may retire only after all scratch pages are restored and verified; a rejected run preflight leaves that clean-abort option, while started or uncertain work remains retained. ASan/UBSan tests execute the real scope and extracted session wrappers with simulated proofs, including denied fleet proof before reservation, identity loss/quarantine, complete scratch restoration and bound-but-unstarted cancellation. The snapshot Haiku cross-build passed with driver SHA-256 `ebb441132c29c6e224515ae31c9b7e58ad111df4b5e522fe8fd772f065b90a88`; the non-snapshot shared-role build passed with `2e610d2f573ac005af06c9613ecb26b9f1b6e3e20ec203935a87274eca4de04b`; default control remains `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. Stack estimates do not prove a real ioctl caller. Expanded suite session `11325` passed after it began before the last test-script edits; log `/private/tmp/q35-haiku-scope-stable-suite-20261123.log`. A fresh final suite is running in session `22896`. Hardware ownership, fleet release, post-start fault recovery and output remain unverified. No card use or throughput measurement occurred. Continue only the rewrite, then benchmark and assistant integration.

> **Diagnostic ownership and teardown, non-loadable witness (2026-11-23):** the Haiku store context now owns the diagnostic scratch, fixed program and saved-page buffer in a holder declared before the bank object, so the sticky bank claim is destroyed before its owner. An active holder blocks ordinary session use and session-end teardown; checked diagnostic calls bracket a temporary internal admission. Clean retirement requires an audited projection, stopped service, verified scratch restoration, a matching claim and scope approval. Tests execute the actual extracted Unsafe, session-end and reset guards and cover unclaimed abandonment, retained transfer failure and full simulated scratch/service retirement. Generic reset is intentionally rejected while this holder is active, and its finish path refuses to free an active holder: no-reboot recovery for this diagnostic is still missing. The scope is compile-only and does not establish hardware ownership; the witness rejects loading. Haiku cross-build SHA-256 `59fe6fb60d8d90e2d361369b31814c21366f3a2dc7a2c711d3c664fdbc72d83e`, unchanged default control `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`; the estimates do not cover a real ioctl caller. Expanded suite session `30516` passed; log `/private/tmp/q35-owned-session-suite-20261123.log`. The final reset guard was added after that suite started and passed its focused test separately. No card access, inference or throughput measurement occurred. Continue only the rewrite, then benchmark and assistant integration.

> **Fixed-projection resident installer, non-loadable witness (2026-11-23):** factored the existing resident-service allocation/install body behind its original model-authority and program-workspace checks, and added a separate compile-only diagnostic entry that requires the staged scratch owner, a scope admission, no model/graph authority and the real fleet-route preflight before using that same installer. The witness compiles these calls with `PioneerSessionIO`; its scope is a stub and the driver rejects loading. The actual locked scope, retained owner, hardware release/stop and recovery are not implemented, and this does not run on the card. The Haiku cross-build passed with driver SHA-256 `68752f8ea7ce17eaee050280663810d714e3a8e3be9c28351a394d54af81a196` and unchanged default control `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`; stack estimates do not cover a real diagnostic ioctl caller. The route-compatible full suite passed; it started before the installer refactor, which was separately cross-built. Log: `/private/tmp/q35-route-compatible-suite-20261123.log`. No physical card use, inference or speed measurement occurred. Continue only the rewrite, then benchmark and assistant integration.

> **Diagnostic scratch and fleet-route audit compatibility (2026-11-23):** the real `ProveFleetRoutes` resolves page zero of every bank, so the previous bank-zero scratch claim at offset zero would have made installation fail. The fixed diagnostic now starts at bank-zero offset 4096 (`0x04001000`), leaving page zero available. The driver and simulated scratch test share the exact bank-route audit helper: the test confirms an offset-zero claim fails the audit and the new claim passes it, then runs the fixed 120-worker projection and full scratch restoration in simulation. The Haiku non-loadable snapshot witness cross-build passed with driver SHA-256 `b86f7641709b60cc9726ac14fe118d52da07f2f0f1ce292866f1d3cb81fdcf08` and unchanged default control `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. The route-compatible full suite passed; log `/private/tmp/q35-route-compatible-suite-20261123.log`. This fixes a real integration conflict but does not authorize the diagnostic, prove the rest of fleet preflight, execute hardware or measure throughput. Continue only the rewrite, then benchmark and assistant integration.

> **Fixed projection service and claimed scratch joined, offline (2026-11-23):** a one-shot diagnostic owner now binds only its internally built Q4_K program to the staged scratch lease, checks the live bank claim before launch and requires a scope-provided all-worker completion audit. A separate bank-owner identity check supports repeated authorization without scanning all pages on every command; sealed-stream behavior remains covered by the existing test. The diagnostic retains failed or partially published runs. ASan/UBSan tests cover successful 120-worker simulated reader/compute/writer execution, exact numerical results, wrong leases, copied programs, failed receipts/audits, loss of scope after publication, and a combined scratch capture/stage/run/close/output/680-page restore. The test matrix and NoC are simulated. A non-loadable Haiku witness instantiates the adapter with `PioneerSessionIO` and the actual projection receipt audit (driver SHA-256 `3f60ca6d70eff6c14af9664de65385fa78ae7600f668c4ccc6188fe06318aeb2`; default control `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`). The expanded dataflow suite passed, including both new diagnostic service tests and the scratch test; log `/private/tmp/q35-qualification-service-suite-20261123.log`. No physical control or real authority scope is connected: locked session, scope/owner lifetime, firmware/reset continuity, full-fleet start/stop, no-reboot recovery and hardware output remain unverified. No card was accessed or decode speed measured. Continue only the rewrite, then benchmark and assistant integration.

> **Private fixed-projection scratch, offline (2026-11-23):** the qualification now has a heap-owned 680-page transaction using the existing sticky Q35 bank claim and the production `PioneerResidentStorePage` transfers. It captures all original pages before staging, denies transfer while the simulated fleet runs, validates every output, restores the full range and re-reads every page after the final write. Simulated NoC tests cover claimed-page exclusion, initialized-page rejection, output mismatch, an uncertain transfer and corruption of an earlier page during a later restore. The claim and snapshots remain retained on failures; actual no-reboot recovery is not established. A non-loadable Haiku witness instantiates the transaction with real `PioneerSessionIO`; cross-build SHA-256 `6591749287bdaed3f31932b6e6da3421d424926ec95b679fdd6b3b0a93726591`, normal control `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. The normal model-control install rejects this active bank claim; a separate guarded diagnostic control, real session scope, scratch-owner lifetime/retention, service authorization, fleet-stop and recovery proofs are still missing. The expanded suite is running in local session `45946`, log `/private/tmp/q35-scratch-suite-20261123.log`; poll it rather than restart. No physical card access, model inference or speed measurement occurred. Continue only the rewrite, then benchmark and assistant integration.

> **Next fixed-projection hardware integration:** `PioneerResidentStorePage` uses worker-zero L1 and NoC resources; capture and stage every scratch page before resident service installation, then read output and restore/verify all saved pages only after the service has stopped and worker-zero ownership is re-established. The current held-fleet role-stage qualification requires `uploadedPages == 0`, so ordinary public bank uploads cannot be used to bypass that gate. Implement a private, exclusively owned scratch transaction with retained snapshots and failure handling before connecting this fixture to hardware; do not release or reuse an uncertain range. This is an implementation constraint, not hardware execution or an ownership proof.

> **Resident projection service integration, offline (2026-11-23):** the fixed 120-worker Q4_K fixture now runs through the real service owner and scheduler with simulated device I/O and concurrent reader, compute and writer queue functions. ASan/UBSan verifies all output rows, a failed worker receipt without result commit, simulated recovery, a subsequent correct projection and clean service close. The driver completion and queue audit has been separated from model authorization for later reuse by a fixed diagnostic; model authorization remains in place, and the diagnostic is not connected to live hardware. The existing full dataflow suite passed before this refactor, the new integration test passed separately, and the non-loadable snapshot driver cross-build passed (SHA-256 `91e5013b59a2e3aa6650019b4bd2bc6ce87e9f9f65640c13866533a08197293c`; selected stack bounds are not a whole-program proof). No physical card use or throughput measurement occurred. Next: bind exclusive scratch and the fixed diagnostic to the real driver under the outstanding ownership/recovery gates. Continue only the rewrite, then benchmark and integrate the assistant.

> **All-worker Q4_K projection fixture, offline (2026-11-23):** a fixed synthetic projection now builds through the resident graph scheduler with one 16-row group per each of 120 workers. Its expected output is distinct for every row. An independently decoded GGUF Q4_K reference and concurrent simulated reader, compute and writer roles passed under ASan/UBSan. This is a host simulation only: it has not run on the card, measured throughput or provided a CPU inference fallback. The next hardware qualification requires an exclusive scratch lease and saved-state restoration plus real resident-service ownership and recovery proofs; the fixture alone does not grant card access. Continue only the rewrite, then benchmark and integrate the assistant. Repeat idle-driver and 27B preflight before card use.

> **Resident role fixed-fault passed on Pioneer (2026-11-23):** restricted tag `2026112300030013` captured all 120 held workers, deliberately submitted an invalid fixed command to worker zero’s actual B/NC resident roles with TRISCs held, observed both failure receipts and expected queue failures, audited NoC quiet, requested fault stop and observed both stop and local-restore receipts and parked PCs. It restored the invocation, queue controls, mailbox, handoff, reset-preservation word and fleet images, closed mappings and cleanly ended the session. The wrapper hot-reloaded stable55 without reboot; independent postflight found generation 10 idle with no diagnostic process or lock and expected driver/guard hashes and model metadata. See [stage-v evidence](benchmarks/qwen35-role-fault-20261123-v/RUN.md). Both complete model SHA-256 hashes matched before and after the run; see [post-run hashes](benchmarks/qwen35-role-fault-20261123-v/post-model-hashes.txt). This verifies one deliberately rejected command on one worker only: no TRISC release, projection, full graph, general fault recovery, firmware exclusion or decode speed is established. Continue only the rewrite, then benchmark and assistant integration; perform a fresh idle/27B preflight immediately before any further card use.

> **Resident role fault one-shot running (2026-11-23):** after final process/lock checks, stable55 generation 8 idle, exact staged/recovery/driver hashes and both full model hashes matched, the single version 5/tag `2026112300030013` wrapper was started in local session `57329`. Output is `tools/pioneer/benchmarks/qwen35-role-fault-20261123-v/wrapper-output.txt` and `wrapper-error.txt`; preflight and model hash evidence are in the same directory. The wrapper repeats both full model hashes before touching the card, then runs its fixed one-worker fault and guarded stable-driver restoration. Poll the existing session; do not start it again or repeat the one-shot marker. If it retains cold or unknown, do not write/copy files to the Pioneer until the authorized power-cycle recovery is revalidated against the pre-staged script hash `8110467433fee194b9eb670362da3aedc09e9a961b741f55df7bad70b3a58453`. This is a rewrite qualification, not inference or throughput evidence. Continue only the rewrite, then benchmark and assistant integration.

> **Resident role fault candidate staged (2026-11-23):** separately guarded version 5/tag `2026112300030013` is built reproducibly and staged at `/boot/home/pioneer-q35-role-fault-20261123-v`. Candidate SHA-256 `a5c45df13f5a4ba8c352167b99f308a4b81f03930a930e325415a4cc3af41e22`, client `b74d14e2dc9b4ee0a8ee2b082bac5c7632782f76557c27b845cd87d86d7f32c2`, one-shot wrapper `ac1ce6c20ae6b743069bcfef278f985700d9cbe02c0e5785242d00cedd5254b6`, pre-staged recovery `8110467433fee194b9eb670362da3aedc09e9a961b741f55df7bad70b3a58453`; remote hashes matched. The selected kernel frame sum plus 4096-byte allowance is `18208/18432`, not a whole-program proof. Guard negatives and simulated one-shot/recovery tests passed. A read-only check found stable55 generation 8 idle, no diagnostic and no exclusive lock. The independent full-model hash check is in local session `21079`, and the final offline suite is in session `25981`; poll these existing sessions and require both exact model hashes and suite success. Immediately before one run, repeat driver/process/lock/staged-file preflight; the wrapper independently repeats both full model hashes and idle checks. Never rerun the one-shot marker. The physical fault test has not yet run; no inference or throughput is claimed. Continue only the rewrite, then benchmark and assistant integration.

> **Resident role fault exercise, offline only (2026-11-23):** a separately guarded controller now saves the fixed invocation buffer-address word and all 24 queue-control words, forces address zero, releases the actual resident roles, requires both failed receipts and exact role-owned queue failures, samples quiet NoC FIFOs/doorbells/outstanding slots, requests a fault stop, then requires local restore and reinstates and rechecks the saved words. Simulated controller tests cover a successful fault/cleanup, a missing receipt, a nonquiet NoC, and failed preparation or restore stores. An RV32 interpreter executed the actual linked reader and writer ticks with the rejected invocation, confirmed failure and wait/stop receipts and only role-owned L1 writes, and rejected any NoC/MMIO access. The full offline dataflow suite and the final extended controller and RV32 tests passed. This is simulated, not hardware: the experimental fault code explicitly refuses kernel builds, and no no-reboot fault recovery or inference is established. The normal idle-service qualification cross-build still passes (driver SHA-256 `acb5caf14225180a700e7a4f857f99f808f7de2507253cab09c58ee4b97364b7`) but differs from the physically tested stage-u binary; the original hardware evidence applies only to its pinned binary. The stable default control remains `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. A separately tagged physical candidate, full build guards, safe staged recovery and fresh idle/27B/model-hash preflight remain necessary. Continue only the resident rewrite, then benchmark and integrate the assistant. No hardware access or throughput measurement occurred.

> **Resident partial-start cancellation, offline (2026-11-23):** the copy-aware recovery ledger now records a captured worker as cancelled only after stackless cancel/park and held-reset evidence, independent retained-source and intact-RAM proof, and either no stack-release attempt or proof that its attempted write was drained and absent. A possibly outstanding release remains retained. Retirement distinguishes cancellation from an actual stop-to-restore, and the resident binding carries each result through fleet cleanup. Focused ASan/UBSan simulations cover mixed restored/cancelled fleets, unarmed and armed cancellations, posted releases, wrong pointers, changed RAM, missing scope proof and incorrect retirement type. The guarded Haiku snapshot build passed and rejects loading (driver SHA-256 `6e37ae2764102dfb2ea25e2cb048c8a7ab9d57bb3ebc71f0af4e3ad90852b489`, normal control `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`); selected kernel stack estimate `17888/18432` is not a whole-program proof. The real scope still denies the necessary firmware, writer, source and reset-continuity guarantees, and incomplete shim startup and physical fault recovery remain unqualified; auto-release stays disabled. The full offline dataflow suite passed; the final ledger test extension also passed independently. No hardware access or throughput measurement occurred. Continue only the rewrite, then benchmark and integrate the assistant; repeat idle-driver and 27B preflight before card use.

> **Resident auto-restore ledger, offline (2026-11-23):** the snapshot binding now selects a separate one-shot ledger before a role stack release, records a restore only after the expected stop/restore park and held reset, and routes cleanup through a parent-handoff-aware retirement path. The previous separately released restore-shim path cannot be used for this mode. Before any release ledger starts, the binding can restore staged images through the held-state path. Focused ASan/UBSan simulations cover stale admission, duplicate arming, wrong retained pointers, missing restore, partial fleets, failed image-retirement writes, proof loss and retry; the Haiku snapshot witness cross-build passed and rejects loading (driver SHA-256 `4aeb975cdd7c75d26c837c381aa48d205897c42af04650d9e1b71fb1a456e89c`, normal control `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`). This path still explicitly denies service release: the real scope has no lifetime proof for firmware, source, handoff and writer exclusion; cancelled or uncertain starts and physical fault recovery remain unresolved. The full offline dataflow suite passed; the final early-cleanup change also passed the focused recovery-owner and binding tests. No hardware access or throughput measurement occurred. Continue only the rewrite, then benchmark and integrate the assistant; repeat idle-driver and 27B preflight before card use.

> **Snapshot auto-restore binding, offline work in progress (2026-11-23):** the snapshot rewrite can explicitly select the physically qualified resident service plus stop-to-restore images; its running-PC range excludes the restore tail, and the stop observer checks stable role and restore receipts and exact restore park PCs. The normal image remains the default. The new path cannot release roles: its retained-RAM lifecycle ledger and scope proof of source, writer and firmware exclusion are not yet connected. Focused simulated checks pass, and the snapshot Haiku build rejects loading (driver SHA-256 `b5b05a69fdb18356df89d62b1ef6a414a4846f809a87889883412767240abaae`). No card access, fault-recovery qualification or throughput measurement occurred. Continue only the resident rewrite; connect and test the complete lifecycle before any hardware use, then benchmark and integrate the assistant. Repeat the idle-driver and 27B preflight immediately before card access.

> **Resident reader/writer idle-stop passed on the Pioneer (2026-11-23):** restricted tag12 captured all 120 held workers, staged worker zero's actual resident role code, and with TRISCs held started both B/NC service loops, observed their startup receipts and running PCs, requested idle stop, then observed stop receipts and exact stackless local-RAM restore receipts and parked PCs. The original mailbox, handoff, reset-preservation setting and fleet images were restored; mappings closed and the bank session ended cleanly. The wrapper hot-reloaded stable55 without reboot. Independent postflight found generation 8 idle, no diagnostic or exclusive lock, expected stable-driver hash and model metadata; see [stage-u evidence](benchmarks/qwen35-role-service-20261123-u/RUN.md). Both full model hashes matched before and after the run; see [postflight hashes](benchmarks/qwen35-role-service-20261123-u/post-model-hashes.txt). This verifies a one-worker idle lifecycle only; projection work, the two-read pipeline, TRISC release, firmware exclusion, fault recovery and inference remain unqualified. Continue only the rewrite, then benchmark and assistant integration; no new decode speed was measured.

> **Resident role idle-stop/restore qualification prepared (2026-11-23):** separately guarded tag `2026112300030012` stages the exact shared reader/writer service code on worker zero, captures both private-RAM copies, releases B/NC with TRISCs held, waits for their actual startup receipts, requests an idle mailbox stop, and has each stopped role jump to the exact previously qualified local-RAM restore code. It verifies restore receipts and parked PCs, restores the original mailbox, handoff, reset-preservation word and fleet images, then closes the bank and hot-restores stable55. The actual controller passed simulated startup, stop, cleanup and retained-stop-failure tests; the linked shims and exact restore instructions passed RV32 interpretation with simulated role ticks, and normal role-code bytes match the current resident images. The full dataflow suite, six build-guard negative tests, wrapper/recovery tests and reproducible Haiku build passed. Candidate SHA-256 `eb035341f505dc5c406e0e45946fd87b379b857ba58b5ba6fb3b2b1e503fb08a`; client `30b493d051eda2cb72a3a80ad937c2d4ad02109c8e1e8a2dbedfdc844e617944`; selected kernel frame sum plus 4096-byte allowance `18016/18432`, not a whole-program proof. These, the one-shot wrapper (SHA-256 `ad4c9d8da8ccb5e69e7219a1cb489ebbc955533bd55ad7743c385b2e63b6ea51`) and pre-staged recovery (SHA-256 `eeb93bd48a6cabfe8f546a88009b38f8c3a417a4985f0342fc090fb61b3e9429`) are hash-verified at `/boot/home/pioneer-q35-role-service-20261123-u`. Fresh preflight showed stable55 generation 6 idle, no 27B diagnostic or lock; the independent model hashes are running in session `96165` with output `/private/tmp/q35-role-service-preflight-models.txt`. Before one card run, require both exact hashes and fresh driver/process/lock/staged-file preflight; the wrapper repeats both full model hashes. Never rerun its one-shot marker. This is not graph inference, a firmware-exclusion proof, no-reboot fault recovery or throughput evidence. Continue only the rewrite, then benchmark and assistant integration.

> **Two in-flight weight reads, offline rewrite (2026-11-23):** the shared reader now keeps up to two assigned weight pages in flight using NoC transaction IDs 0 and 1, while preserving ordered page publication and overlapping activation packing and matrix work. A one-shot pipeline verifies initiator acceptance before publication, waits for FIFO drainage and the corresponding outstanding-ID count, checks exact accumulated counters and a quiet NoC at completion, and retains faults without reusing uncertain pages. The protocol requires exclusive NIU/ID ownership and stable routing for the whole projection; the real hardware scope still does not establish that guarantee. Simulations cover two in-flight requests, reversed completion, 512 requests with repeated ID reuse, FIFO and counter faults, dropped doorbells, uncertain issues, counter wrap, ordered page contents and reader/compute/writer coordination. The final non-loadable Haiku exclusive-takeover build passed (driver SHA-256 `464f120a96dafc5c60dcb180117e3ea26121812b93923a3d5acda8cb114bd918`, client SHA-256 `67b0e73d0d2bb4a86ff8537179ef598e87e741d8038e70e4a60fe4fc2d547c02`); reader code is 19,936/20,480 bytes and the selected frame sum is 5,952/8,192 bytes, not a whole-program proof. The full dataflow suite passed in session `98251`; the additional retained-in-flight fault test also passed under ASan/UBSan. This path has not run on hardware, no new throughput has been measured, and firmware exclusion and fault recovery remain unqualified. Continue only the rewrite, then benchmark and assistant integration.

> **Retry pre-reset preparation, offline (2026-11-23 local):** a failure while disabling PCI bus mastering or obtaining two matching PCIe payload snapshots no longer automatically ends the non-loadable recovery attempt before an ASIC reset is issued. The recovery owner retains the same guard ticket and unopened post-reset mapping object, repeats the full identity/layout and idempotent master-disable checks, and validates the ticket again before issuing the reset. The client recognizes a specific preparation-wait detail and retries with its existing bound. Simulations cover dropped card/root command writes, repeated preparation failures, changing payload reads, stale tickets and exactly one eventual reset; an unrecognized error is not retried by the client. Failure after an uncertain reset trigger remains a separate path. The reload/recovery suite, complete offline target suite and non-loadable Haiku cross-build passed; driver SHA-256 `17dc586dee137d876def13c2d8c9b09b5a95fc517dbfb31a69832fdd3dfb6604`, client SHA-256 `4a79a42f954a1686621c853ab836dd8f813fbd40a335458efe1e855dadd47d4f`, default control unchanged at `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. Physical reset, firmware reinitialization and no-reboot recovery remain unqualified; the driver is non-loadable. No card was accessed and no throughput measured. Continue only the rewrite until ready, then benchmark and integrate the assistant; repeat the idle/27B preflight immediately before card use.

> **Observed dedicated clean stop, offline (2026-11-23 local):** the non-loadable rewrite now preserves a clean-stop marker only when closing an idle ready service; failed startup or a retained fault does not acquire it, and retries retain it. The dedicated role binding can use that scoped observation to run its existing ordered clean-stop path. Before each role stop it verifies a stable idle compute mailbox and empty queues; it then checks role receipts and park PCs, requests compute stop, checks stopped receipts and PCs, holds workers and audits the held fleet. The actual binding and per-tile simulated MMIO exercised the complete path for all 120 workers and confirmed a retry does not duplicate stop or hold writes. Targeted tests also reject occupied queues and non-ready workers. This is not a physical NoC/firmware exclusion proof, physical shutdown or no-reboot recovery: partial or uncertain releases and faulted graphs remain separate, and the takeover remains retained until reset/reinitialization. The full offline target suite and non-loadable Haiku cross-build passed; driver SHA-256 `05adc3b7d65f37ed186d8b8641784087d8460ac430bf390005a4954f35229b16`, client SHA-256 `1a11bbbcc578ef29a2211809292428508a0c26a7e1545a308020cd0507423019`, default control unchanged at `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. No card was accessed and no throughput measured. Continue only the rewrite until ready, then benchmark and integrate the assistant; repeat the idle/27B preflight immediately before card use.

> **Observed dedicated runtime, offline (2026-11-23 local):** the non-loadable dedicated binding can now perform its bounded runtime checks during installation, ready and graph-running phases under its real session/firmware admission; the older snapshot-path proof remains denied. The real binding and per-tile simulated BAR storage now carry 120 workers through staged-image verification, release and startup-readiness checks using simulated worker receipts and PCs. A simulated warm state with advanced independent worker/role sequences also passes; missing role startup, an occupied queue, a parked role, mismatched firmware and an invalid service phase are rejected. These are observations only: they do not establish physical image or firmware write exclusion, graph continuity, NoC quiescence or recoverability. Fault auditing, shutdown, reset/reinitialization and physical launch remain unqualified, and the driver is non-loadable. The full offline target suite and non-loadable Haiku cross-build passed; driver SHA-256 `21e5ad71b2867d11e8f8568057d1624b20141a57446a891863b0a1a413eb4dc8`, client SHA-256 `1a11bbbcc578ef29a2211809292428508a0c26a7e1545a308020cd0507423019`, default control unchanged at `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. No card access or throughput measurement occurred; simulated readiness is not model inference. Continue only the rewrite until ready, then benchmark and integrate the assistant; repeat the idle/27B preflight immediately before card use.

> **Observed dedicated release, offline (2026-11-23 local):** the non-loadable dedicated prototype now reaches release through its own scoped admission after stage observations, a complete image re-verification and the one-shot release ledger; the earlier test-only fabricated authorization has been removed. The actual binding, per-tile BAR simulation and adapter exercise all 120 releases, reject an unexpected firmware identity and out-of-order starts, and retain an uncertain partial release without retry. A close attempt revokes release admission and authorization before stop, preventing the remaining fleet from being started after cleanup begins. This admission is based on point-in-time observations: it is not proof of firmware write exclusion, physical release safety or recoverability. Stop, runtime, release-write drainage and ASIC reset/reinitialization are not physically qualified, and the driver remains non-loadable. The complete offline target suite and non-loadable Haiku cross-build passed; driver SHA-256 `f4bfd3abc796bde71975fefa85c295380806ae638a09e3ea2efe00ba59bbabb7`, client SHA-256 `1a11bbbcc578ef29a2211809292428508a0c26a7e1545a308020cd0507423019`, default control unchanged at `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. The Pioneer answered SSH in Haiku and its process list showed no Qwen/Pioneer diagnostic; stable-driver idle was not checked in this turn. No card was accessed or throughput measured. Continue only the rewrite until ready, then benchmark and integrate the assistant; repeat the full idle/27B preflight immediately before card use.

> **Dedicated release binding and held-stop audit, offline (2026-11-23 local):** the actual Haiku shared-role binding and PCI adapter now exercise all 120 per-tile releases in simulation under an explicitly injected test-only authorization; a second run drops one release and checks the retained, non-retryable partial ledger. The test-only authorization is rejected when compiling for RISC-V, and the real release proof still returns false. This exercise exposed a shutdown bug: the final held-worker audit previously reused staging admission, which is revoked on first release. Dedicated stop now uses a separate read-only check of owner, firmware, route, clock, reset and local NoC status, including for held cores that were never released. The real binding simulation confirms that check works after capture ends and rejects running tiles and firmware mismatch; samples do not prove that another agent cannot write or establish a completed physical shutdown. Actual stop authorization, release-write drainage, runtime ownership and device reset/reinitialization remain unqualified. The complete offline target suite and non-loadable Haiku cross-build passed; driver SHA-256 `7a213170b36b2176f01d51bec77f577138e3f667a189a22100e52092b33e02cb`, client SHA-256 `1a11bbbcc578ef29a2211809292428508a0c26a7e1545a308020cd0507423019`, default control unchanged at `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. No card was accessed and no throughput was measured. Continue only the rewrite until ready, then benchmark and integrate the assistant; repeat the idle/27B preflight immediately before card use.

> **Per-tile staging and release clock checks, offline (2026-11-23 local):** the actual Haiku binding and mapper now have a simulation with distinct backing memory for all 120 workers. It verifies both boot entries and the generated reader/writer shims and code on every tile. A one-write BAR misroute with normal-looking route status is detected before any boot entry is written; the partial takeover remains reset-required and release is denied. The dedicated release adapter also rechecks the selected clock before reset access and after an attempted release; simulated clock loss before the write leaves it unattempted, while clock loss after the write retains the uncertain attempt without reading a disabled tile. Clock samples cannot exclude concurrent external changes. The full offline target suite and non-loadable Haiku cross-build passed; driver SHA-256 `660a4736f66db4d2ab0e5c021d8fde9c949143d32e26406fd37685cee4ce2623`, client SHA-256 `1a11bbbcc578ef29a2211809292428508a0c26a7e1545a308020cd0507423019`, default control unchanged at `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. Physical ownership, release, startup and no-reboot recovery remain unqualified; the driver is non-loadable. No card was accessed and no throughput was measured. Continue only the rewrite until ready, then benchmark and integrate the assistant; repeat the idle/27B preflight immediately before card use.

> **Dedicated observed staging, offline (2026-11-22 local):** the compile-only dedicated binding now reaches role-image staging after exclusive-owner and firmware-identity checks and sampled L2CPU reset, held fleet/NoC and host-DMA checks, with per-tile route, clock and held-reset checks. The actual binding and adapters traversed 120 workers in simulation using shared mock backing storage; separate fleet tests exercise per-core storage. Disabled-clock, firmware, range and route rejection and a simulated reset change after partial staging were exercised; partial state remains reset-required and retry is denied. These point-in-time observations do not prove firmware or other NoC agents cannot write. Release is still denied, the driver is non-loadable, and physical startup and no-reboot recovery remain unqualified. The offline target suite and non-loadable Haiku build passed; driver SHA-256 `6e291be15375bbcd1a870e9a07670d06fa250fa98354766c51d61dd29170e770`, client SHA-256 `1a11bbbcc578ef29a2211809292428508a0c26a7e1545a308020cd0507423019`, default control unchanged at `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. No card access or throughput measurement occurred. Continue only the rewrite until ready, then benchmark and integrate the assistant; repeat the idle/27B preflight immediately before card use.

> **Adjacent projection activation reuse, offline (2026-11-22 local):** the shared reader keeps packed activations across adjacent graph steps when their epoch, input rows, base and packing format match, and the preceding projection's complete output bank ranges do not overlap the input. Q4_K/Q5_K/Q6_K share the Q8_K packing; Q8_0 remains separate. A run resets the cache, non-adjacent steps cannot hit, and inactive or failed readers do not publish a reusable result. Concurrent simulated role tests compare packed values across all formats; range overlap, changed input, skipped steps, epochs and quantization changes are covered. A synthetic model-layout recording across 120 workers and 548 steps had `7280/23320` active projections eligible to skip a reload and repack; this is a simulation count, not a measured speedup. The complete offline target suite and non-loadable Haiku build passed, and exported reader and graph images were checked for the metadata address. Driver SHA-256 `8654feaa3366c91c099bb780c4b60d852ab6c2111fdcc23c18fa80f366c499c1`, client SHA-256 `1a11bbbcc578ef29a2211809292428508a0c26a7e1545a308020cd0507423019`, default control unchanged at `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. Physical role ownership, L1 visibility, launch and no-reboot recovery remain unqualified; no card was accessed and no throughput was measured. Continue only the rewrite until ready, then benchmark and integrate the assistant; repeat the idle/27B preflight immediately before card use.

> **Shared-role compact barrier, offline (2026-11-22 local):** successful tree-barrier messages now send one repeated epoch/step marker and reconstruct the known success payload at the receiver. Failures use a distinct marker and retain ordered payload-plus-marker writes. Simulations exercise 120 workers for 548 steps, 65,536 old/new marker word mixtures, graph execution and failure propagation, partial sends and malformed data. Successful simulated decode-barrier traffic changes from `260848` writes to `130424`, a message count rather than measured throughput. The target suite and non-loadable Haiku cross-build passed; driver SHA-256 `22598f10341fd214d58ed71273eac3d712323fb6068d6893cd1c9f389d6ef0ae`, client SHA-256 `1a11bbbcc578ef29a2211809292428508a0c26a7e1545a308020cd0507423019`. The shared graph worker stack envelope is `6256/8192`, not a whole-program proof. Physical launch, L1/NoC visibility and no-reboot recovery remain unqualified; no card was accessed and no throughput measured. Continue only the rewrite until ready, then benchmark and integrate the assistant.

> **Post-reset mapping retry, offline (2026-11-22 local):** a failed post-reset mapping allocation returning `B_NO_MEMORY` can now be cleaned up and retried under the same reset ticket, without another reset or PCI restore. The path requires successful unmapping and a stable PCI route; other errors and uncertain cleanup are not retried. The client recognizes the explicit pending detail. Simulations cover all seven allocation points, repeated waits, cleanup/route failures, invalid tickets and a subsequent firmware wait. The recovery suite and non-loadable Haiku cross-build passed; driver SHA-256 `69354c372acf3d4bf2cfdccc01f975982fb90668974522dc914a1dc64b797a04`, client SHA-256 `1a11bbbcc578ef29a2211809292428508a0c26a7e1545a308020cd0507423019`, default control unchanged at `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. Real reset, firmware reinitialization, launch and full no-reboot recovery remain unqualified; no card was accessed and no throughput measured. Continue only the rewrite until ready, then benchmark and integrate the assistant.

> **Shared writer output coalescing, offline (2026-11-22 local):** the resident writer combines two already-ready adjacent 64-byte output pages into one NoC write when they are contiguous in the queue and belong to the same destination segment. It never waits for a second page, and it retains both queue pages on a failed transfer. Simulations cover paired writes, immediate singles, ring wrap, destination segment boundaries, transfer failure and concurrent role execution. The full offline target suite and non-loadable Haiku cross-build pass; driver SHA-256 `2609220bff2feed96de192c870e73922f6fa45adae2343ebdc93b1bd3b1a17e0`, client SHA-256 `486fb45075c7a661f0f2b2260d15bf9cdcc568a6183f250745720410e50e3675`; default control remains `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. One NoC write replaces two only when both pages are ready; occurrence and performance are unmeasured. Physical launch and no-reboot recovery remain unqualified. No card was accessed. Continue only the rewrite until ready, then benchmark and integrate the assistant.

> **Resident stream lengths, offline (2026-11-22 local):** each shared-role compute worker now caches the validated length of each graph record in a bounded L1 region after its first complete fetch. Later graph executions read only the 64-byte-aligned prefix containing the full typed invocation; header, checksum, fetched padding and copied command are still validated. The cache is invalidated on worker startup, bound to the sealed stream identity, and rejects inconsistent lengths. An actual-record simulation across all 548 decode steps and 120 cores reduced total per-graph record bytes from `134676480` on the first pass to `58913280` on a warm pass, a transfer count, not measured speed. Tests cover changed token/position, all invocation families, wrong lengths, corrupt payload/padding and stale cache identity. The shared graph and its stream/barrier objects now compile with the shared-role flags; the independent image test verifies the exported graph actually calls the cache binding and samples FIFO status. Full offline target and recovery suites and the non-loadable Haiku build passed. Driver SHA-256 `102684dd6a3e6d7be2e79e2b1f94ce504b196c859e93caf475f2eacbc2fb5cb1`, client SHA-256 `486fb45075c7a661f0f2b2260d15bf9cdcc568a6183f250745720410e50e3675`; default control remains `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. No card was accessed, no new tokens/sec measured, and physical launch and no-reboot recovery remain unqualified. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Resumable post-reset firmware wait, offline (2026-11-22 local):** when an ASIC reset has completed but firmware has not yet booted after a bounded poll, the dedicated rewrite now retains the same guard ticket and fresh mapping and allows the client to resume that poll without issuing a second reset or remapping PCI. This is allowed only after each scratch probe restored its TLB, the saved TLB still matches, and PCI remains stable; interruption, drift, telemetry failure and uncertain restoration remain non-retryable. An explicit response detail distinguishes the resumable wait from other firmware failures. Simulations cover repeated waits followed by success, stale tickets, TLB drift, client retry limits and retained failures. The recovery suite and non-loadable Haiku driver/client cross-build passed: driver SHA-256 `4fd0e6b7b46b8efc3f5eba17f75dc6f639b0af9dd12a237b02017dde65b9d018`, client SHA-256 `486fb45075c7a661f0f2b2260d15bf9cdcc568a6183f250745720410e50e3675`. Physical reset/reinitialization and no-reboot recovery remain unqualified; no model run or accelerator command was issued. At 2026-11-23 05:35 UTC strict Haiku SSH showed no 27B/4B diagnostic, installed stable driver SHA-256 `041fef189829c58791a7e4a86e2b15b182fa1a6c9cc9f03a91037ba15b353403`, and CPU-only guard status driver55 generation1 `quiesced0 cold0 active_owner0 open_count1 guard1`. Repeat the preflight immediately before any future card access. Continue only the rewrite until ready, then benchmark and integrate the assistant.

> **Audited resident descriptors, offline (2026-11-22):** the dedicated rewrite can reuse a one-shot previous descriptor receipt after the existing full completion audit, compare the eight mutable words, and write/read back only changed words. A composed test of the actual ledger and PCI transport across 120 simulated cores reduced warm-update old-record reads from 15,360 to 960 per graph, excluding unchanged write-readbacks; the completion audit still reads the full descriptors. Tests cover missing/stale/reused receipts, mutable drift, static corruption detected by device descriptor validation, and partial writes. This source-level count is not a throughput measurement. The optimized path remains disabled: the real scope explicitly denies the necessary lifetime-spanning descriptor ownership proof across audits, ioctls and publication, so the driver retains the full-read path. Full offline rewrite and recovery suites, focused fleet and guard tests, and the non-loadable Haiku cross-build passed. Driver SHA-256 `57530e2a50b1e6fcf999887debcb1e22d5da393659fefc8ac6b839c8b7d16546`; default-control SHA-256 `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85` matches the previous build. Physical ownership, launch, reset/reinitialization and stable-driver/27B restoration remain unqualified; no card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Route-only peer leases, offline (2026-11-22):** the exclusive rewrite now configures each held peer’s NoC without reading or allocating an 8 KiB L1 backup. Before service installation, cleanup audits the held fleet, refuses an unexpected dirty L1 or command, and restores the recorded NoC and TLB state; uncertain operations retain/quarantine the owner. The removed old peer-lease loop read 2,048 words on each of 119 peers (243,712 32-bit reads), a source-level setup count, not a measured throughput change. Actual lease and composed 120-worker simulations cover success, dropped configuration, unexpected commands/dirty state and failed TLB restoration; the full offline rewrite and recovery suites and non-loadable Haiku cross-build passed. Driver SHA-256 `90abfc3ae9c4a84ba8acb315fb8f1fe86d86e918abdd19311315c21f8b67a493`; the default control driver is unchanged. Physical ownership, release, reset/reinitialization and stable-driver/27B restoration are unqualified. No card was accessed and no throughput measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Dedicated held-fleet preparation, offline (2026-11-22):** model binding for the exclusive rewrite now prepares the 120 held workers’ NoC/store leases without staging or booting the older Q38 dispatcher. Preflight and route checks accept the dedicated held state, and the panel mapping no longer allocates old per-core panel snapshots. If the service never starts, a fleet-wide held audit precedes reverse-order peer lease restoration; uncertain preparation or close retains/quarantines the owner. The client can request guarded reset after a failed pre-service BANK_END. Simulations exercise the actual extracted preparation entry point, rejection of an old booted owner, partial preparation, pre-service close failure and recovery; the full offline rewrite and recovery suites and non-loadable Haiku cross-build passed. Driver SHA-256 `8e54212202bbe54bb7165f223ad88e8b7e6a3bb7ae90bd2c3b30f613fc2ec8ee`, client SHA-256 `2b000245f136195748cee4f87f364e9b446c19773f4e1041d7a487158b9b778c`. The separate default control driver hash remains unchanged. Physical ownership, release, reset/reinitialization and stable-driver/27B restoration remain unqualified; no card was accessed and no throughput measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Dedicated compute takeover without legacy snapshots, offline (2026-11-22):** the exclusive resident service no longer captures prior compute L1/boot state or initializes the snapshot-handoff mailbox. It marks reset retirement necessary before its first hold attempt, so a failed hold, role stage, partial launch or clean stop cannot fall through to old-state restore/resume. The dedicated build requires the shared role owner and reset-retirement path. In a successful prior install, the removed snapshot loop performed two reads of 264 KiB per core: 16,220,160 32-bit reads over 120 cores, a source-level setup count rather than a decode-speed measurement. Dedicated simulations cover all 120 workers, a failed hold that took effect, failed role staging, partial release and reset-required close; the complete offline rewrite and recovery suites and the non-loadable Haiku cross-build passed. Driver SHA-256 `69c1f955b1e669c10c32ddbf3ad7a71ba9dad98903edab75c55c691bc2ff1895`. Real ownership/release, ASIC reset/reinitialization and restoration of stable-driver/27B usability remain unqualified. No card was accessed and no throughput measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Dedicated release contract, offline (2026-11-22):** the exclusive takeover no longer calls the older snapshot-path release proof. Its independent gate must still establish exclusive ownership, partial-fleet stop/hold and reset/reinitialization, and is still hard-denied for hardware. The simulated PCI adapter test requires dedicated release to work with the snapshot proof disabled, while refusing an unavailable dedicated proof and an uncertain retry; it rejects the preceding implementation. The full offline rewrite suite and takeover Haiku cross-build pass, and the driver hash stays `b5ea23fa0e40db9a6b4cd6b3965b1c8a99e286e0a2472f3eb0f57e5e1529444d` because the physical dedicated gate remains false. The [Tenstorrent tt-lab reference](https://github.com/tenstorrent/tt-lab/blob/f601ace5228d2db166fedd9c9c2db7dae51c89e2/src/tt_backend.cpp) takes exclusive ownership and holds, stages and releases workers; that reference does not qualify this Haiku implementation. Physical launch and reboot-free recovery remain unverified. No card was accessed and no throughput measured. Continue only the rewrite until ready, then benchmark and integrate the assistant.

> **Post-reset MMIO mapping attributes, offline (2026-11-22):** the fresh post-reset audit, ARC queue, notification and DBI mappings now pass `B_UNCACHED_MEMORY` in Haiku’s address-specification argument rather than the protection argument. The actual mapping adapter test checks both arguments for every simulated window; it rejects the preceding code and passes with the fix. The recovery suite and non-loadable takeover Haiku cross-build passed; driver SHA-256 `b5ea23fa0e40db9a6b4cd6b3965b1c8a99e286e0a2472f3eb0f57e5e1529444d`. RISC-V currently defaults an unspecified physical mapping to uncached, so the old placement does not by itself prove the old mapping was cached. Physical ownership, launch and reset/reinitialization remain unqualified, no card was accessed, and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Cold/graph fault recovery admission, offline (2026-11-22):** the explicit live-owner reset now admits a retained graph fault even if the service still reports ready, and a cold exclusive session even if service installation did not finish. If close cannot return a result, the client can request the same fault-gated reset; the driver still verifies exclusive ownership, team, generation and detached role scope before quarantine or reset. Simulations cover both new driver states, a rejected healthy session, and close-transport failure with successful and failed recovery. The reload suite and non-loadable Haiku cross-build passed; driver SHA-256 `4ca4d6cc4f7b9deaebf4640aafd4ab8edc4e7e842072a4f74ec70cf0f9d895f2`, client SHA-256 `984202a0a3b72857c9b90f8788d5bbcb763e128b9f7572a269a32eeb95a9acea`. Physical ownership/release, ASIC reinitialization, no-reboot recovery, and stable-driver/27B restoration are unqualified; no card was accessed and no throughput measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Live fault reset handoff, offline (2026-11-22):** the dedicated rewrite prototype now offers an explicit request to abandon and quarantine a faulted exclusive session when normal stop/recovery fails. It checks caller, sole ownership, build/generation, detached role scope and fault state before using the existing ticketed reset and PCI/firmware/fleet/DMA audits. A timeout or owner-cleanup retry resumes the same transaction without issuing another reset. The client requests the fault path only after an indicated shutdown fault and verifies idle state and the new generation. Simulated tests cover refusals, timeout/cleanup retry, lost replies and failed unload; the reload suite and non-loadable Haiku cross-build passed. Driver SHA-256 `41cf4bbf43fe72f19f56f73d3553ec19cd13d31bfc294b381face081a06170f4`, client SHA-256 `acf8565d40b9220d32d1dbdb38fc65f5cdfb98e7996c279e6d65edff2f18c9e5`. This remains compile-only: the physical ownership and release gates are closed and real reset/reinitialization and stable-driver/27B restoration are unqualified. No card was accessed and no throughput measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Same-owner reset handoff, offline (2026-11-22):** after the dedicated role/compute fleet has stopped and the takeover still requires reset, the service now reports an explicit reset-required result and retains/quarantines its session. The existing ticketed reset/reinitialization operation can accept that same live exclusive owner only when the service reports stopped-reset readiness, the borrowed control scope is detached and all ordinary owner/generation checks pass. Successful retirement disposes the context but preserves the still-open cookie; if the fd closes during a pending reset, a separate inspector can resume the same ticket. The rewrite client recognizes the result, requests bounded recovery, handles a lost reply by checking guard state rather than reissuing an unknown reset, verifies the new idle generation, and skips normal BANK_END after successful reset. Simulated tests cover live-cookie lifetime, rejected scope/owner states, cleanup retry without another reset, transfer to a separate inspector, lost replies, timeouts, idle/generation checks and actual client unload outcomes. The reload/recovery suite, full offline dataflow suite and takeover-specific non-loadable Haiku cross-build passed; driver SHA-256 `851cd2cf79cf7718d34a4e35e86771d12fc95ea06ed119a48b0a15547decbe41`, client SHA-256 `0fae1e4978d1da45ca081b70c1ced78358c23d4a562b05998ee8479005823199`, conservative stack estimate 17872/18432 bytes (not a whole-program proof). These are simulated transitions: physical ownership, release, stop, ASIC reset/reinitialization and stable-driver/27B usability remain unqualified; release gates remain closed. No card was accessed and no throughput measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Dedicated role stop and partial-start retention, offline (2026-11-22):** the non-loadable takeover binding now uses a dedicated stop owner instead of immediately refusing after release. For an unconfirmed reset release, it requires the exact attempted release to be drained before classifying the worker as held or running. It requests reader/writer stop, observes their receipts and park samples, requests compute stop, observes its receipt and park sample, then holds and audits the fleet. Issued stop or hold writes are recorded before IO and only observed on retries, never reissued. Simulations cover all 120 workers, mixed held/running partial starts, absent drainage proof, and delayed or uncertain role, compute and hold writes. The full offline suite and takeover-specific non-loadable Haiku cross-build passed; driver SHA-256 `b1803ee573a079366d8c89ac437ccbae9b117899c2f8907fc6c44f5b9b4348b8`, conservative kernel stack estimate 17872/18432 bytes (not a whole-program proof). This is not a hardware stop/recovery proof: the actual release, stop, drainage and ownership gates still deny operations, and touched takeover state still requires verified ASIC reset/reinitialization before retirement. The clean no-reboot unload path, physical recovery and stable-driver/27B restoration remain unqualified. No card was accessed and no throughput measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Dedicated startup sequencing, offline (2026-11-22):** the takeover prototype now has a one-shot ordered release ledger for all 120 workers, a dedicated fixed reset-release adapter that does not require preserving old private RAM, and a service path that starts the new role shims without the old stack-copy handoff. Ready checks inspect the dedicated role images and startup receipts; the takeover running-write filter rejects the obsolete snapshot-release word. An uncertain release cannot be retried or skipped. Dedicated stop currently refuses to proceed after any release attempt, retaining the owner for the separately ticket-checked reset path; the real dedicated-release and other physical ownership proofs still return false. Simulations cover all 120 sequential releases, ordering violations, dropped reset writes, missing recovery authority, no-handoff startup and retained partial startup. The complete offline suite and takeover-specific non-loadable Haiku cross-build passed; driver SHA-256 `689590b039bafbbc32651b6c812dc1a5127489fd95d2f874d7786c5181cf1c52`, conservative stack estimate 17872/18432 bytes (not a whole-program proof). No physical launch or reboot-free reset has been verified. Implement dedicated clean/fault stop and reset/reinitialization, then qualify ownership and stable-driver/27B restoration before hardware use. No card was accessed and no throughput measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Dedicated fleet staging, offline (2026-11-22):** the non-loadable shared-role binding now has an explicitly selected dedicated takeover prototype. It stages the exported takeover reader/writer images across all 120 held workers without saving role private RAM, checks the full code and shim payload before writing any boot entry, then verifies all payload and boot entries again after staging. Any attempted write marks the owner as requiring reset-based retirement; ordinary snapshot restoration and destruction remain denied, while the existing ticket-checked post-reset cleanup can retire it after its mappings close. Release is explicitly disabled, and the actual held/quiet and write proofs still deny physical operations. Simulations exercise the real generated images on all 120 workers, rejected preflight, partial writes, silently dropped code/shim writes, late misrouting, retained bindings, wrong reset tickets and failed mapping cleanup. The full offline suite and the separate `--compile-exclusive-takeover-prototype` Haiku cross-build passed; driver SHA-256 `4ea432abfc1dade6727000a135359692e1879da343d410017388d90be489878a`, conservative stack estimate 17872/18432 bytes (not a whole-program proof). The ordinary build does not select this prototype. Complete dedicated launch, role shutdown, physical ASIC reset/reinitialization and restoration of stable-driver/27B usability before hardware use. No card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Dedicated takeover role entries, offline (2026-11-22):** the rewrite now builds separate BRISC and NCRISC entry shims for an exclusively owned, idle fleet. Each sets and verifies the L1 cache-bypass bit, initializes its own local tick state, runs the existing resident role loop, and parks on stop or invalid state. Unlike the snapshot lifecycle, these entries intentionally do not copy prior private RAM or wait for a host snapshot handoff. Tenstorrent documents that each RISC stalls if it accesses its own local RAM while reset initialization is in progress ([Blackhole local RAM](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/TensixTile/BabyRISCV/README.md#local-data-ram)); this says nothing about host or NoC accesses to that RAM. The build exports a distinctly named `PioneerQwen35ExclusiveRoleImages.h` and verifies the linked reader/writer bodies are byte-identical to the existing shared code. Instruction-level tests execute both actual linked shims, covering stop, invalid state, ongoing ticks, and failed cache bypass, and reject any unintended memory access. The full offline dataflow suite and non-loadable Haiku cross-build passed. Reader shim SHA-256 `8663124426bc62f06abe006934ae9454c20fdf943ecc801acccb24cbafa8c98d`; writer shim `48db7fed8a6775c9ebb8afb106d4477cfdbe1212082c0918d4e57b43cf72ecaf`; non-loadable driver `f67017fa7924593021c8be0ddb0e1b5a506fc82557eac0aef4c7bd4dda8c0f03` is unchanged because the new entries are not connected to it. Implement the dedicated fleet staging, launch, shutdown and recovery lifecycle before using these images; verify that stable driver and 27B use can be restored after takeover. No card was accessed and no throughput measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Exclusive rewrite ownership, offline (2026-11-22):** the rewrite driver now implements opt-in exclusive device opens, requires the exclusive cookie for a bank-only resident session and for its borrowed role scope, and releases that file-level exclusion on final free even when a faulted owner is retained for a separate recovery inspector. The rewrite client requests exclusive access and verifies that a second ordinary open is rejected before any upload or device setup; it fails closed on older drivers or unexpected open errors. This follows the [Tenstorrent tt-lab Blackhole runtime](https://github.com/tenstorrent/tt-lab/blob/f601ace5228d2db166fedd9c9c2db7dae51c89e2/src/tt_backend.cpp), which tests exclusive KMD ownership, stages persistent firmware and resets worker RISCs on shutdown. Host ownership is not proof that firmware or another NoC agent cannot write, and tt-lab's tested configuration does not qualify this Pioneer or its firmware. Actual driver-hook tests cover competing and concurrent opens plus retained-fault inspection; the actual client test rejects a driver that ignores O_EXCL. The offline reload and complete dataflow suites and non-loadable Haiku cross-build passed. Driver SHA-256 `f67017fa7924593021c8be0ddb0e1b5a506fc82557eac0aef4c7bd4dda8c0f03`, client SHA-256 `71e20a3c09092f64cf118fa79bef9b9e75d8ebd39c663434c38ae3211b4f2deb`. Hardware launch, reset/recovery and the remaining ownership gates are not qualified; no card was accessed and no new throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Reference design follow-up:** tt-lab takes an idle dedicated device, overwrites worker L1/firmware, and holds its used RISCs in reset at shutdown rather than snapshotting their old private RAM. Evaluate whether a dedicated, reset-and-reinitialize takeover can replace this rewrite's elaborate dormant-role snapshot protocol while preserving the 27B files and its ability to use the card afterward. Do not treat the reference alone as proof that Haiku's stable driver can safely resume from that state, or bypass actual PCI, firmware, fleet and fault recovery qualification.

> **Fresh firmware DMA observation, offline (2026-11-22):** the non-loadable shared-role staging path now checks the firmware HDMA channel after model loading and the held-fleet sweep, immediately before its still-denied fleet ownership gate. The official v18.5.0 [PCIe DMA handler](https://github.com/tenstorrent/tt-system-firmware/blob/80b056af360a58730756467d5cc8df8db789640d/lib/tenstorrent/bh_arc/pcie_dma.c) accepts a requested chip address, so the original session-start audit alone is not a fresh observation at staging. The new check requires the retained baseline, PCI identity, routes, disabled bus mastering and stable idle channel 0 readings; its temporary TLB window is restored and verified, with uncertain restoration retaining the cold latch. The actual binding simulation exercises busy channels, changing readings, lost source stability and failed restoration; the full offline target suite and non-loadable Haiku cross-build passed. Driver SHA-256 `839833701cb00321b7a1007828d2f86818cf5013ec3efe6f0c971b3c469424ba`; conservative stack estimate 17888/18432 bytes (not a whole-program proof). This is a point-in-time sample, not proof against later DMA commands, other NoC writers, firmware reset, or a different installed binary. The independent ownership and launch proofs remain disabled. No card was accessed and no new throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Resume a timed-out reset wait, offline:** the non-loadable recovery operation now retains the v2 ticket and the exact reset result after the marker and both timer writes were issued but the marker wait timed out. A later request must validate that ticket before performing bounded read-only polling; it does not reissue any reset write. Completion also requires the expected card/root identity and bus mastering to remain disabled, followed by the existing PCI, firmware, fleet and DMA audits. Pre-trigger failures and uncertain PCI/mapping restoration are still quarantined, and a stale or newly faulted ticket prevents the poll. Simulated tests cover delayed marker clearance, repeated timeouts, invalid evidence, bus mastering, wrong identity and stale-ticket refusal. The full offline target suite, recovery suite and non-loadable Haiku cross-build passed; driver SHA-256 `940c5b6c60d2ac92bf5a7863b0abdae2d5afac860235d6c00ab455ef9d15c35e`. Physical reset/recovery is not qualified, the new guard has not been installed, and no card was accessed or throughput measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Retryable post-reset cleanup, offline:** the non-loadable recovery operation now uses the v2 guard and retains its existing reset ticket after a failed host-side shared-role or graph cleanup. A retry validates the same ticket and fault epoch, resumes cleanup without issuing another ASIC reset, and repeats PCI, firmware, fleet and host-DMA audits before unreserving the device and asking the guard to clear quarantine. A stale ticket, failed re-audit, uncertain unreserve or failed final guard check keeps the cold latch; the context and cookie remain retained if the final guard check fails. At that checkpoint reset timeouts and earlier PCI/mapping failures remained one-shot. Simulated tests cover cleanup retry with exactly one reset, stale or newly faulted tickets, failed re-audit, missing v2 guard and failure at each original stage. The full offline target suite, recovery suite and non-loadable Haiku cross-build passed; driver SHA-256 `8aed490e7932fafb52c1cac62316f930dacfa84b4342e94badee9775e8ca4185`. Physical ownership, reset and recovery remain unqualified, the new guard has not been installed, and no card was accessed or throughput measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Recovery ticket validation, offline:** the pinned-guard implementation now requires both reset and firmware proof generations to match the active recovery ticket before clearing quarantine. A separately versioned v2 recovery module adds a point-in-time check that the retained ticket, driver generation and fault epoch still match; the existing v1 interface remains exported. Tests cover stale or mismatched tickets, mismatched reset/firmware evidence, abort, completion and a new fault. The reload suite and non-loadable Haiku cross-build passed; the guard SHA-256 is `adbc86495803654471b83330ea8f2591f0433f8d71e083d6e9f790685bc985a4`. At that checkpoint the recovery operation did not yet use v2 or retry cleanup; this work has not installed or verified the new pinned guard on the Pioneer. The check is only a point-in-time observation; final fault-epoch validation and physical recovery remain necessary. No card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Shared-role reset retirement, offline:** the non-loadable ASIC recovery path now retires the shared-role binding before releasing the graph or context. The role owner checks the same verified reset/firmware ticket, confirms the post-reset mapping is closed and ordinary session mappings were disposed, and unmaps its own BAR areas without restoring stale pre-reset tile snapshots. A failed unmap retains the binding and prevents guard completion. The actual binding simulation checks wrong tickets, incomplete proof, an open recovery mapping, incomplete session disposal, partial unmap failure and a subsequent primitive-level cleanup retry. The extracted reset-operation simulation checks that a role-cleanup failure retains the owner and cold latch and prevents graph release. At that checkpoint the reset operation was one-shot after failure; physical reset/reinitialization and role ownership remain unqualified, and this is not proof of reboot-free recovery. The full offline target suite, reload suite and non-loadable Haiku cross-build passed; driver SHA-256 `ceaa7f3cf4eba7fa25779a243e720361cf4ba1c14bbfda86673f036e6d956124`. No card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Previously open shared-role reset cleanup gap:** the disabled in-place ASIC reset path disposes session mappings and the graph owner, but does not explicitly retire the shared-role binding before deleting its context. If that binding retains role mappings or snapshots, its destructor can refuse destruction, yet the reset path can continue toward clearing the cold latch. Do not enable this recovery path until shared-role mappings and the retained binding are safely disposed under the same verified reset ticket, cleanup failures retain ownership, and the guard cannot complete early. The current role hardware gates and reset operation remain disabled.

> **Binding-enforced tile startup, offline:** the actual non-loadable shared-role binding now consumes a one-shot release/handoff order before issuing each operation. It permits the next tile only after the current release is confirmed, both stackless snapshots have been retained and the stack handoff is confirmed. A release or handoff that fails before confirmation cannot be retried or bypassed through this binding, and stop/restore closes the sequence. Focused simulated tests cover all 120 tiles, out-of-order calls, uncertain release or handoff, and closing during cleanup. The full offline target suite and Haiku cross-build passed with driver SHA-256 `7e8cc46635ee5fcc31baf9fce8cda88f06e819d56f98196b963fef560b4a04ef`. This enforces software call ordering only; physical ownership, write drainage, launch and recovery remain disabled and unverified. No card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Device graph record validation, offline:** the dynamic fetch path now uses the full record validation already performed immediately before its private token patch, instead of repeating that same validation inside the patcher. The patched record is still validated before command publication, and the graph authorization check still validates it before execution; standalone patch callers also retain the full input check. The unchecked patch function is private to the checked/fetch paths. On a complete 548-step decode across 120 workers this removes 65,760 redundant validation calls by design; this is a static call count, not a throughput measurement. Simulated comparisons cover all nine recorded invocation types on cores 0 and 119 and reject corrupt input, alongside the existing full recorded-graph comparisons. The full offline target suite and non-loadable Haiku cross-build passed with driver SHA-256 `d51afe9fab470c11328326a5e26bd86bac8dd59509b21b9d43b0cc9817cb5d15`. Physical ownership, launch and recovery proofs remain disabled; no card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Sequential role release, offline:** after staging and auditing the whole fleet, the shared service now releases one tile, captures both stackless role-RAM copies and completes its handoff before issuing the next tile release. For driver-issued releases this limits a partial launch to at most the current tile lacking a completed RAM snapshot; firmware resets, misrouting, uncertain posted writes and external agents still require independent protection. Focused ASan/UBSan simulations verify the release/handoff order, a copy failure at tile 3, a later failed release, retention of earlier snapshots, restoration and retry across the 120-tile service. The full offline target suite and non-loadable Haiku cross-build passed, with driver SHA-256 `d6f7696283871c202b6e4770a7b9b95a2182b8dbcff9a6a8ed88e4c468d41542`. Physical ownership, launch and recovery proofs remain disabled; no card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Stackless RAM timing evidence, offline:** the rewrite records successful per-tile capture of both verified pre-stack role copies. Each linked role shim executes at least 10,240 instructions before publishing its ready receipt; Tenstorrent documents the baby RISCs as in-order, single-issue cores and local-RAM initialization as taking at most 2,048 cycles after reset release. The interpreter now checks that instruction bound, and the actual scope requires the captured-copy observation as well as held/quiet ownership and a separate reset-continuity proof. That continuity proof still denies access: a later reset invalidates the observation, and held/reset samples alone cannot rule it out. The reported v18.5.0 firmware family is not a binary hash; in the pinned official v18.5.0 source, PCIe error interrupts can request a chip reset and explicit requests can reset or reinitialize Tensix, so the driver's lock cannot establish firmware continuity. See [baby-RISC timing](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/TensixTile/BabyRISCV/README.md#local-data-ram), [firmware reset requests](https://github.com/tenstorrent/tt-system-firmware/blob/80b056af360a58730756467d5cc8df8db789640d/lib/tenstorrent/bh_arc/cm2dm_msg.c), and [PCIe error interrupt registration](https://github.com/tenstorrent/tt-system-firmware/blob/80b056af360a58730756467d5cc8df8db789640d/lib/tenstorrent/bh_arc/init_common.c). The full offline target suite and non-loadable Haiku cross-build passed; the driver SHA-256 is `084ac022b36d0d3bc9d93063827e8dded0b0e5b56e8cbb0d11c24e3787f658a4`. The real hardware authority, launch and recovery gates remain disabled; no card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Deferred stackless binding, offline:** the non-loadable shared-role binding now selects deferred fleet RAM capture: it stages owned images and reset-preservation controls without initial slow private-RAM reads, captures each role's L1 copies after its pre-stack receipt, and marks that tile's snapshot dirty before attempting stack release. Recovery restores captured RAM while images and handoff evidence remain available, then restores images and rechecks RAM and reset state. The new preparation and unsnapshotted-RAM protection proofs in the actual Haiku scope remain false; this path cannot run on hardware. Composed service simulations cover all 120 tiles, no initial private-RAM reads, a partial copy failure after earlier stack releases, clean restoration and retry. The full offline suite, final focused ASan/UBSan owner/service tests (including exported role images), RV32 target probe without unresolved imports, and non-loadable Haiku cross-build passed; driver SHA-256 `7433bbea26350462a2f4118fd380c72477a48074c6c30e96ff38ea57d0e95088`. These tests do not prove physical reset timing, exclusive firmware ownership, unsnapshotted-tile protection, write drainage or reboot-free recovery. No card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Deferred fleet RAM ledger, offline:** the fleet RAM owner now has a separate stackless mode that reserves host storage before release, captures and marks each tile independently, and retains completed snapshots after a partial capture or release failure. Recovery restores captured tiles only while an independent proof protects every unsnapshotted tile throughout each bounded private-RAM operation; loss of that proof prevents or stops restoration. A final audit rechecks all captured snapshots and the unsnapshotted protection after later writes. Tests cover all 120 simulated tiles without initial private-RAM reads, partial capture, loss of authority, a failed restore, later cross-core corruption and retry. The full offline suite, final focused ASan/UBSan test, RV32 target probe with no unresolved imports, and non-loadable Haiku cross-build passed; driver SHA-256 `6c4d82743d32d412dfb3293740990df7b0410fd77398ac4f7842ff19a74bf45a`. This fleet mode is not connected to the real service binding: its proof that unsnapshotted RAM remains protected, including against misrouted writes and uncertain releases, is not implemented, and the current binding still performs initial NoC RAM snapshots. No card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Stackless snapshot adoption, offline:** the per-tile private-RAM owner can now capture both role-produced L1 copies into host storage without a slow private-RAM NoC read. It checks the guarded handoff throughout, reads each bounded chunk twice, then rereads the full copies before publishing the snapshot; failed or partial capture exposes no snapshot. A separate dirty transition retains the snapshot before any stack-release attempt. The actual role PCI adapter implements the L1-only copy using guarded bounded reads, but its independent stackless-snapshot authority remains false. Tests cover no private-RAM reads, partial transfer, changes after an earlier chunk, lost authority, restoration and adapter range/route failures. The full offline suite, final focused ASan/UBSan tests and non-loadable Haiku cross-build passed; driver SHA-256 `4b4162235b64c7eb3ea35e39d483a5800170a5d2f77d5a5410db071ea77e9415`. This is a per-tile building block, not yet the fleet lifecycle: the actual binding still captures the original private RAM through the NoC before release. Partial/uncertain fleet launch, no-writer ownership and the physical timing and recovery proofs remain open; no card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Tile timestamp investigation, offline:** [Tenstorrent's timer helper](https://github.com/tenstorrent/tt-metal/blob/main/tt_metal/hw/inc/internal/tt-1xx/risc_common.h) waits using the tile wall-clock registers, but its `get_timestamp()` also states that reading the low word samples/freezes the shared upper-word readback. A low-word read therefore has a side effect on other timestamp readers and cannot be treated as an unowned, read-only probe. The currently audited role-register allowlist excludes that offset; a focused test now enforces the exclusion. The cited sources do not establish the counter's relationship to private-RAM reset cycles across the relevant clock/reset states or exclude concurrent timestamp readers, so a 2048-tick observation is not yet a physical timing proof. The safer direction remains the role-local, pre-stack snapshots together with partial-release ownership and recovery. No card was accessed, no driver was built or loaded, and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Stack-release issue ledger, offline:** the shared-role transport now marks a stack-release MMIO attempt immediately before calling the panel write, after address, mapping, reset and write-authority checks. A separate one-shot submission flag prevents retries even if a pre-write check fails. Cleanup can therefore take the existing never-issued cancellation branch after a pre-write failure; a write call that returned with uncertain completion still requires the independent drain proof. The ledger is conservative: it records an attempted MMIO call, not device receipt or completion. Simulated PCI tests exercise denied authority, lost mapping, held reset, a dropped/delayed write, no retry, and a separate successful tile, checking that the ledger is set before the write callback. The full offline suite, focused ASan/UBSan test and non-loadable Haiku cross-build passed; driver SHA-256 `6a12e92bbc22132b0720555957e21a92519a6b971b0cd05e6ad0daf94067bcca`. The real cancellation, ownership and write-drain proofs remain disabled, and the initial private-RAM NoC snapshots remain in use. No card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Unconfirmed stack-release recovery, offline:** after an unconfirmed stack-release write, shared-role cleanup can now inspect the handoff only if an independent proof fences that particular write and excludes later writers. A stable released value routes the tile through the normal role-stop path; a stable zero permits cancellation, with the write-drain proof rechecked before cancellation. Invalid or changing handoffs and unavailable proofs retain the fault. The actual Haiku write-drain proof still returns false, so this is not physical recovery or evidence that a role started. Simulated adapter tests cover released/absent values, bad or changing records, proof loss and cancellation denial without proof. The complete offline suite, final focused ASan/UBSan test and non-loadable Haiku cross-build passed; driver SHA-256 `b50fbd85716bdf972f48b10a18918869a9d0623000de23f99afa8d5ddff2c30b`. Next investigate tracking whether the MMIO write was actually issued so pre-write failures can be distinguished without claiming posted-write drainage, then finish the physical ownership and deferred RAM-snapshot design. No card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Explicit uncached Haiku mappings, offline:** the rewrite role mapper now passes `B_UNCACHED_MEMORY` in the address-mode argument to `map_physical_memory`, rather than in the protection argument. The shared-role build does the same for its Q38 panel view; other driver variants retain their existing call. The API contract is visible in `headers/os/drivers/KernelExport.h` and the address-mode mask in `src/system/kernel/vm/vm.cpp`. The current RISC-V mapping path already defaults unspecified physical mappings to uncached, so the old placement alone does not prove the existing live mapping was cached. T-Head page attributes are conditional on `gRiscvTHeadMae`; actual hardware mapping and PCI/NoC write drainage remain unverified. Updated read/write mapping mocks enforce the argument contract and reject the preceding mapper. The full offline suite and non-loadable Haiku cross-build passed; driver SHA-256 `29d818adc55e5ab666d1280d2a5f2d9b1ee8eff5b0b6ce00f37cc8e3117944b7`. The separately built default control driver matched its preceding SHA-256 `07b59c292cd38926e29d45ef7c9bde655ad1db20237f8fdf30ce8e81975f2f85`. No card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Stackless cancellation, offline:** role shims now publish individual cancellation receipts after seeing the explicit cancel value and park without touching private stacks. The shared-role cleanup is wired to issue cancellation once on released tiles whose stack-release write was never attempted, check both receipts and role PC samples, and then use the existing compute-stop and fleet-hold sequence. A possibly posted stack-release write is not cancelled; a failed cancellation write is only observed on retry, never reissued. A tile with a stack-release or cancellation attempt is no longer classified as never released. The linked RV32 shims passed interpreter checks for release, cancellation, invalid values and no stack write before release; the preceding shim is rejected. Simulated PCI-adapter tests cover missing/changing receipts, wrong or changing PCs, denied scope and a delayed cancellation write. The full offline suite, final focused ASan/UBSan adapter test and non-loadable Haiku cross-build passed; driver SHA-256 `fa47d0863c4629a1d74544b3e63b7ce1c449b8ebf35ee7628c7792d63ee02cbc`. The actual scope still denies cancellation and stopped proofs: ownership, incoming traffic, reset/write drainage, roles that never publish ready, uncertain stack release and reboot-free physical recovery remain unresolved. The composed real binding path has not run on a card. No card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Pre-stack role handoff, offline:** BRISC and NCRISC now publish separate L1 receipts after copying their private RAM and wait without stack writes for a host release. Any other nonzero release value parks the shim; a host cancellation/recovery path is not yet implemented. The service initializes and audits the handoff before release, and its host binding waits for stable receipts, checks the running images and both RAM copies against already retained host snapshots, and consumes a one-shot release attempt before writing. Runtime access also requires confirmed stack release. An RV32 instruction interpreter exercises the linked shims through waiting, release, cancellation and failed cache bypass, and rejects the earlier shim. Simulated adapter tests reject missing, changed or already released receipts; service tests retain a partial handoff failure. The full offline suite, final focused ASan/UBSan tests and non-loadable Haiku cross-build passed; driver SHA-256 `b8829c26c95f3b61587804f7ec9c7f6dee2d0d3f1451f69e1b97d8913b254087`. These are simulation and compilation, not hardware proof. The existing initial host NoC snapshots remain necessary; firmware ownership, 2048-cycle timing, posted-write drainage, partial-fleet cancellation/hold and reboot-free recovery are still unresolved, and the real handoff scope continues to deny use. No card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Stackless role RAM copies, offline:** the BRISC and NCRISC startup shims copy their respective 8 KiB private RAM into disjoint L1 regions before the first stack write. The role L1 owner saves and restores the additional 16 KiB per worker and checks it is unchanged before release. After both startup receipts, the host binding compares each copy twice against its existing host snapshot before accepting CoreReady. An RV32 instruction interpreter tests the linked images for copy and stack order, the L1 fence and dependency, and cache-bypass failure; it rejects the earlier shim. Adapter simulations detect corruption and changes between passes. The full offline suite, focused ASan/UBSan checks, and non-loadable Haiku cross-build passed; driver SHA-256 `2485faba1c33a6bb1d6b19246a0225d02173914557696ac319f0229559d1a745`. These simulations and compilation do not establish physical ordering. This is not yet a replacement for the initial NoC RAM snapshot: it still occurs before role release, and the required 2048-cycle timing proof remains unavailable. A pre-stack completion marker and handling for uncertain or partial release are needed before relying solely on role copies; firmware ownership, no-writer and recovery proofs remain open. No card was accessed and no throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **First weight prefetch, offline rewrite:** on an active shared-role projection, the BRISC reader now reserves its first weight page and starts its NoC read before packing the activation. It publishes the activation-ready ticket after packing, then completes the weight read before publishing that page; the compute role can begin its setup while the read finishes. Later pages retain the existing reader/compute queue behavior. If starting or packing fails after a possible issue, the reader attempts one drain and leaves failure retained; a failed completion is not retried or published. Concurrent simulated tests cover Q8_0, Q4_K, Q5_K and Q6_K across repeated commands, page contents and generation, early-publication rejection, packing failure, and an uncertain start; they reject both the previous non-prefetch code and an intentionally early publication. The full offline target suite, final focused ASan/UBSan test and non-loadable Haiku cross-build passed; driver SHA-256 `6aa19bd538b7297d4dc0818abad341f547667863c46a637c859d08dabdb31a83`, reader code SHA-256 `98217af995cf169e8b146e5696cc6dfea2f7d57623c8ef3359d721537da046e1`, role frame-sum estimate 5680/8192 bytes (not a whole-program proof). These are simulations and compilation, not physical output or speed evidence. Hardware ownership, release and recovery remain unfinished; no card access or throughput measurement occurred. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Role access clock preflight, offline:** the shared-role PCI adapter now samples both NoC routes and tile-clock status before held-state role boot, code, private-RAM and reset-control accesses, and before the reset read in role release, unconfirmed-release recovery and hold observation. The NIU status registers remain accessible while the tile clock is disabled; [Tenstorrent warns](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/NoC/MemoryMap.md#tile-clock-disable) that a RISC/L1 access in that state can wedge the NoC. The focused simulated test checks each NoC and all four paths, verifies no reset read or release write occurs when disabled, and rejects four independent regressions that omit the new checks. The full offline target suite and non-loadable Haiku cross-build passed; driver SHA-256 `d197a359229b2f2bb56322e78785c479bff4eea54e67019716947894aad297b4`. These are point-in-time observations and do not prevent a later clock change or establish incoming traffic, ownership, private-RAM timing, physical recovery or throughput. No card was accessed. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Multi-worker private-RAM recovery audit, offline:** a stable saved-state mismatch is now distinguished from an unreadable or unsafe worker. The fleet audit records mismatches on every worker in one pass, allowing one subsequent restore instead of discovering only the first mismatch on each retry. An unreadable worker or loss of its stable-RAM proof still stops the scan immediately, with no writes during the failed audit. A focused ASan/UBSan test covers simultaneous corruption on all 120 simulated workers, read failure, loss of stability and verified restoration; the multiple-corruption regression fails with the previous code. The full offline target suite, final focused test and non-loadable Haiku cross-build passed. Driver SHA-256 remains `707599da511e007ba913ffb9be765b707c56f8b468283f9620bccf94f18ad6cd`: the real scope still denies this path and the compile-only build removes unreachable code, so this is not a live recovery implementation or a hardware result. Physical ownership, release and recovery gates remain unfinished; no card access or throughput measurement occurred. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Projection source initialization, offline:** the Tensix compute role now initializes its reserved 1 KiB destination-init source once during each projection setup and reuses it for later output groups. The source is outside the dataflow queues and saved dispatch image, and its L1 visibility fence remains before Tensix use. This removes 256 repeated stores for every additional output group; the amount of any hardware speedup is unknown. The setup entry is explicitly non-inlined to keep the non-shared graph's existing saved-dispatch placement check valid. The full offline target suite and non-loadable Haiku cross-build passed; the linked shared-role image passed a focused source-order/placement check that rejects the prior image. Cross-build driver SHA-256 `707599da511e007ba913ffb9be765b707c56f8b468283f9620bccf94f18ad6cd`. These are compile/simulation checks, not physical numeric or speed evidence. Physical ownership, release and recovery gates remain disabled; no card was accessed. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Running reader/writer image observation, offline:** during installation, after the role release is confirmed, the binding is wired to compare each worker's BRISC and NCRISC boot words, exported shims and code twice through bounded mapped views. Route and read authority are checked around chunks of at most 64 words; an observation is cached only after the separate readiness and PC checks succeed. Tests cover all 120 simulated routes, denied inspection, boot/shim/code corruption, image changes between passes and route drift; inspection performs no writes. The actual Haiku mapper and borrowed scope compile, the complete offline target suite passed, and the non-loadable cross-build's driver SHA-256 is `c26911ba31ce6e1ec5167c0412ab8464e9ca988385ed09efd82a4b8d65b2c1e6`. This startup snapshot cannot prove ownership or exclude later writes; independent physical held, release and runtime proofs still deny the path. No card access or new throughput measurement occurred. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Running reader/writer PC observations, offline:** the shared-role binding is wired to take two BRISC and NCRISC PC snapshots once the independent runtime proof permits checking startup readiness, runtime state, retained faults and acknowledgement, and rejects PCs outside their own exported shim/text image or at that role's stop/failure park loop. Bounds derive from the actual generated images, and simulations cover wrong-role addresses, invalid bounds, changing snapshots and both normal/fault scopes. [Tenstorrent documents](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/TensixTile/BabyRISCV/README.md#riscv-pc-snapshot) that these snapshots may be speculative: they do not prove an instruction executed, an image is uncorrupted, a processor stopped, NoCs are quiet, or the device is recoverable. They may also cause false rejection and their runtime overhead is unmeasured. The independent physical ownership/runtime proofs remain false. The runtime/stop selection also checks tile-clock status before reading reset. The full offline target suite and non-loadable cross-build passed; driver SHA-256 `1619ca4c208f923aad13e18e5a8d30ee01118ddb6b65096bc388472b7edd1cc0`. No card access or new throughput measurement occurred. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Earlier tile-clock guard, offline:** the shared-role driver's `ProveFleetRoutes` now verifies the selected route and clock-enable bit on both NoCs before it calls the existing dispatcher audit that reads reset and L1. The check uses NIU-only reads, which [Tenstorrent documents](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/NoC/MemoryMap.md#tile-clock-disable) remain accessible while a tile clock is disabled. Tests cover all 120 selected routes, a disabled or changing clock on either NoC, lost mapping, wrong route and the actual session read filter; the callback making a RISC/L1 read is not invoked on failure. The full offline target suite, final focused clock test and non-loadable cross-build passed; driver SHA-256 `28213f7057684b2d221dea1ab3f20f2f5a0b82cdd62c70d8c30eee54897b2a78`. This sample does not stop a later clock change or protect unrelated operations performed before this rewrite preflight. Incoming traffic, firmware ownership, role launch and physical recovery still require work; no card access or throughput measurement occurred. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Real FIFO-status read filter, offline:** `PioneerSessionIO::ResidentNocRead` uses `BlackholeResidentReadRegister`; the earlier mock had bypassed that filter, so enabled request FIFOs falsely failed the new held-fleet audit because offsets `0x64` and `0x68` were rejected. The non-loadable shared-role build now permits exactly those two read-only NIU status offsets on both NoCs. The simulated session uses the real filter, tests both enabled/empty FIFOs through the actual shared binding, rejects busy/overflow and neighboring/write offsets, and fails on the previous code. The full offline target suite and non-loadable Haiku cross-build passed; driver SHA-256 `c9329241af1c9da36b29b98227066ecc0d1440af46113846b6d8b8b32f52a319`. This corrects the physical adapter path but does not establish incoming-NoC or firmware ownership, release, physical recovery, or throughput. No card was accessed. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **FIFO-aware device transfers, offline:** the shared reader/writer images and graph service now check each enabled NIU request FIFO is empty and has not overflowed before reading completion counters. The shared NoC check is also used by the host held-fleet sample. This follows [Tenstorrent's documented ordering](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/NoC/MemoryMap.md#niu-request-fifos): queued requests are not yet reflected in those counters, and availability must return and be tested before counter reads. A host test confirms busy/overflow FIFOs suppress every counter read; RV32 disassembly tests check the exported reader, writer and graph images and reject the preceding versions. The full offline target suite and non-loadable cross-build passed; driver SHA-256 `1091f4df1ab9077f950c5538ff350c0b2052eb1def16aee91884f5db869f4eee`. This assumes exclusive NIU configuration; it does not prove ownership, stop incoming traffic, prove physical recovery, or measure performance. No card was accessed. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **NoC FIFO and clock sampling, offline:** the held-fleet and selected-role PCI audits now sample both NIU configurations before reading the tile reset register. A disabled tile clock, changing clock/FIFO configuration, nonempty enabled request FIFO, or sticky FIFO overflow rejects the sample. Tenstorrent's [NIU documentation](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/NoC/MemoryMap.md#niu-request-fifos) says queued requests do not appear in outstanding counters and doorbell zero does not prove an enabled FIFO empty; it also warns that RISC/L1 access to a clock-disabled tile may wedge a NoC. Simulations cover both NoCs, empty and busy FIFOs, overflow and config drift; the clock/FIFO regression rejects the preceding code. The full offline target suite and non-loadable Haiku cross-build passed; driver SHA-256 `3d36c6f0402e3e3b6a0937ea7a4903a1eff228d6a93c9d1e70af5b2ccfb24dc9`. These samples do not prevent a later clock change, audit accesses earlier in installation, prove incoming traffic absent, rule out 8-bit counter wrap, or bound a stuck MMIO read. Firmware ownership, role launch and physical recovery remain incomplete; no card access or new throughput measurement occurred. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Stage-preflight recovery, offline:** after a complete role-state capture, failed held/reset-routing checks at per-tile, 120-tile, or composed image staging now retain original snapshots in a faulted, retryable recovery state. Simulated tests cover pre-write and mid-fleet failures, blocked restore while safety checks fail, later corruption, and complete restoration; each of six focused tests rejects the previous code. The full offline target suite and non-loadable Haiku cross-build passed; driver SHA-256 `69ab68c3f2ad7ec3110c1e296ba00b3c7c167b597241ea56ba2b15354665efc2`. This is not yet physical driver recovery: actual hardware ownership, startup and restoration gates remain incomplete. No card access or new throughput measurement occurred. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Boot routing inspection, offline:** the shared-role adapter now checks stable TRISC0/NCRISC reset-PC override selectors through the actual guarded control views, with held-reset reads before and after and a renewed fleet/route check. The borrowed scope authorizes only these fixed status reads for the selected session/core and reported firmware family; it does not claim that selectors are default. This replaces the unconditional false boot-routing scope stub, while the independent fleet ownership, memory, launch and recovery gates still refuse hardware use. Simulated tests cover both override bits, unrelated held-TRISC selectors, a reset change during inspection, selector drift, wrong core/thread/firmware, and all 120 routes. The full offline target suite, final focused fault tests and non-loadable Haiku cross-build passed; driver SHA-256 `69ab68c3f2ad7ec3110c1e296ba00b3c7c167b597241ea56ba2b15354665efc2`, conservative stack estimate 17968/18432 bytes (not a whole-program proof). No card was accessed and no new throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Firmware family verified, 2026-11-22:** after confirming the 27B/4B diagnostics absent and stable driver55 generation20 idle, the existing bounded operating-telemetry query reported bundle `12050001` (18.5.0, suffix 01), CM `000e0000`, with PCI/ARC/TLB restoration successful. The post-query stable driver was independently idle again. See [`benchmarks/qwen35-role-firmware-preflight-20261122/RUN.md`](benchmarks/qwen35-role-firmware-preflight-20261122/RUN.md). The official v18.5.0 source resolves to `80b056af360a58730756467d5cc8df8db789640d`; its normal initialization leaves L2CPU RISC reset asserted and it registers Tensix reset/reinitialization requests. Reported version is not a firmware hash and does not prove the installed binary, all future traffic, or exclusive firmware control. The non-loadable role-status scope now requires both expected reported firmware values from its existing session health baseline before any status inspection; tests reject missing/changed fields. The full offline target suite and final targeted binding test passed. Its global ownership proof remains false and no role was launched. Cross-build SHA-256 `6d73c44a383f35ac106ea98e6c4681fbd6ecec28f43e88322a553a47096def7f`. No new inference or throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Guarded held-fleet status sweep, offline:** during the non-loadable shared-role install callback, the driver can now sample both NoC identities, four initiator doorbells and 32 outstanding/outgoing-ID counters, plus reset state, twice across all 120 selected workers. It requires the borrowed session scope and exact selected route, then reselects and verifies the original route; uncertain restoration latches cold recovery. The separate incoming-NoC and firmware ownership proof still returns false, so these snapshots do not authorize role mappings or launch, guarantee later quiet, identify installed firmware or bound a stuck MMIO read. Host simulations cover every busy register, failed/partial selection, second-pass changes, route drift and scope loss; an actual binding simulation confirms both sweeps run while role launch stays denied. Full offline suite and combined Haiku/RISC-V cross-build passed; conservative kernel stack estimate 17904/18432 bytes (not a whole-program proof), non-loadable driver SHA-256 `0d37f1de459c478a7ab30c618adeea89518ddc5f5c78df96f8c075dad96fbb2b`. No card was accessed and no new throughput was measured. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **Real activation packing in concurrent roles, offline:** the persistent reader/compute/writer test now packs mixed-sign, changing activation vectors with the actual `PioneerQ38ProjectionQuantize` routine and compares every compute input chunk against a separately packed copy of the original vector across 64 commands per case, cycling Q8_0, Q4_K, Q5_K and Q6_K. An intentionally corrupted expected packed word was rejected; ASan/UBSan test passed without corruption. Weight transfers, matrix math, timing and hardware remain simulated, so this is a cross-role data-lifetime test, not inference correctness or a throughput result. Tenstorrent’s [NoC counter documentation](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/NoC/Counters.md#read-requests) states read-response count advances after its L1 writes complete, supporting the existing reader completion handoff subject to physical qualification. The raw [memory-map table](https://raw.githubusercontent.com/tenstorrent/tt-isa-documentation/main/BlackholeA0/TensixTile/BabyRISCV/README.md) uses merged cells: BRISC and NCRISC have the full 8 KiB fast local RAM; the 4 KiB limit applies to TRISCs. No card was accessed. Continue only the Tenstorrent-style rewrite until ready, then benchmark and integrate the assistant.

> **L2CPU reset observation, offline:** the non-loadable shared-role install witness now samples the ARC L2CPU reset register after the service's worker-hold sequence, requiring the exact session owner and selected PCI route. It checks stable firmware-boot and reset readings, rejects a RISC that is not held in reset, and restores and verifies the prior TLB mapping; uncertain restoration latches cold recovery. Tests simulate changed readings, an incomplete mapping, failed restoration and lost ownership. This observes reset state only: it does not prove earlier NoC traffic drained, prevent firmware from releasing a processor, identify the card's firmware, or bound a stuck MMIO transaction. The actual fleet ownership proof still denies role installation; this witness is not loadable or hardware tested. Non-loadable cross-build SHA-256 `ce6874481b8093371b7ae4dce6478b1dc91e0c1e9c99aa425f642a99d9090199`. No card access or new throughput measurement occurred. Continue only the Tenstorrent-style rewrite until it is ready, then benchmark and integrate the assistant.

> **Failed-graph queue cleanup, offline:** when the retained graph's independent all-core, image, route and NoC audit has authorized a failed-command acknowledgement, the shared worker can now discard a bounded number of unconsumed queue pages after both role bodies have returned. Invalid occupancy, missing role receipts, unaudited cleanup and pending pages on successful work are rejected. The shared driver backend uses this role-aware audit instead of applying the old unconditional balanced-queue check a second time. This clears local queue records only; it does not commit the failed graph or prove a stuck NoC safe. The real physical NoC/role audit still returns false, so this is not yet on-card or reboot-free recovery. The simulated persistent-role test now runs 64 changing-data commands per type case, cycles through all four quantization types, and exercises a reader failure after seven successful commands followed by audited cleanup and stop. The combined non-loadable driver SHA-256 is `291bfacf4922535a151be00a89636f87d526825f41a511af280df4288c33c737`. No card access or new throughput measurement occurred.

> **Tensix source visibility fix, offline:** the compute role now waits for its own L1 stores to be processed before the matrix engine can consume the initialized source tile, destination-init window, affine metadata or activation panel. This uses the same fence/read/dependent-instruction sequence as the NoC fix, in a shared helper; a fence alone does not order stores to L1 against a later instruction-FIFO store. The exported RV32 graph image was checked for all four actual source addresses and the dependent read. The non-loadable Haiku driver SHA-256 is `75050747451fc594d98c6ac8aa8b3c7241df717d8a47c7a69c721a1417685c04`. The full target suite and an independent disassembly positive/negative check were run offline. Physical role ownership, safe startup/stop and recovery remain incomplete; no new hardware result or throughput is claimed.

> **NoC source visibility fix, offline:** every device NoC write now follows the local store-queue fence with a volatile read from its L1 source and a dependent RV32 instruction before ringing the NoC doorbell. This also covers graph barrier outbox payloads: [Blackhole memory-ordering documentation](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/TensixTile/BabyRISCV/MemoryOrdering.md#instructing-the-noc) says the NoC can otherwise read old L1 data even after a RISC fence. The existing transfer still waits for its NoC completion before the source may be reused. The target suite passed, and a new disassembly check confirms the read/dependency/NoC1 write sequence in the actual exported writer image; a deliberately altered disassembly was rejected. The combined non-loadable driver SHA-256 is `e88b8fd77c832413872986f8f90d8af13880934da09d4e852b17c19442ddfe3b`. This fixes one ordering gap; physical ownership, launch and recovery proofs remain incomplete, and no hardware output or throughput was measured.

> **Ownership evidence, 2026-11-22:** upstream [Blackhole CMFW throttler](https://github.com/tenstorrent/tt-system-firmware/blob/6a3c136f20a2c93d7afef46dcfa4234513a9e5b9/lib/tenstorrent/bh_arc/throttler.c) broadcasts a 32-bit throttle value to Tensix L1 address `0x10` on initialization and state changes; absolute absence of incoming traffic is therefore not a valid general ownership contract. The role boot owner writes only address `0x0`, with its other images at `0x12000` and above; this observed non-overlap is not proof that all firmware writes are restricted to `0x10`. Upstream firmware also has explicit Tensix reset/reinitialization paths, so the driver's lock alone cannot exclude all firmware control operations.
>
> The same firmware's [reset binding](https://github.com/tenstorrent/tt-system-firmware/blob/6a3c136f20a2c93d7afef46dcfa4234513a9e5b9/include/zephyr/dt-bindings/reset/tt-bh-reset.h) identifies `0x80030014` as L2CPU reset: bits 0..3 are tile resets and bits 4..7 are RISC resets. Its [reset driver](https://github.com/tenstorrent/tt-system-firmware/blob/6a3c136f20a2c93d7afef46dcfa4234513a9e5b9/drivers/reset/reset_tt_bh.c) reads these bits active-low. The existing ARC scratch view maps the corresponding `0x80030000` page when TLB201 is configured to ARC; sampling the register still needs exact route, serialization, restoration and stuck-MMIO handling. Reset status does not establish that earlier L2CPU NoC traffic drained or that firmware cannot subsequently release a core. The cited upstream source is not an identification of the firmware installed on this card.
>
> The current host TLB helper encodes `0x40` in its high word, corresponding to strict ordering in the [Blackhole TLB definition](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/PCIExpressTile/HostToDeviceTLBs.md). Tenstorrent's [baby-RISC fence documentation](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/TensixTile/BabyRISCV/InstructionSet.md) also states that a device fence alone does not guarantee a store to a different destination has completed. Continue by establishing range-specific ownership and fenced source lifetimes, rather than claiming global NoC silence from Tensix outgoing counters. No card was accessed.

> **Unconfirmed release recovery, offline:** a release attempt that has not been confirmed can now be classified as still held only when an independent proof says that particular reset write has drained and no later release is possible, and two routed reset reads show `0x47800`. Such a tile skips role/compute stop requests and is rechecked before the all-core held audit. The real write-drain proof still returns false: repeated held reads do not fence a posted write, and this change does not enable hardware recovery. Adapter simulations cover denied drain proof, held reset and a release that occurred. The non-loadable Haiku witness compiled with SHA-256 `0985fee58cefcc120db5bce457376d7027b245fb6a3645e7bf0e564a2300b5bf`. No card access or throughput measurement occurred.

> **Role-aware retained-graph audit, offline:** the fault backend now checks each retained tile's stable compute snapshot, both reader/writer terminal receipts or an idle role mailbox, and balanced queues before it can settle a graph fault. Queue failure flags are permitted only for fault auditing; live or partially received role work is rejected. Fault acknowledgement is confined to the retained audit scope and to the exact core and sequence after both all-core audit passes; the authorization is revoked when the acknowledgement loop exits. The separate physical role/NoC proof still deliberately returns false. Normal graph writes cannot use the fault path. Simulations cover pending roles, terminal failures, balanced/imbalanced queues and denied acknowledgements. The non-loadable driver SHA-256 is `9f09d220efce2d6f9c66952b0798430756ef1d2d6fc27610c60543ba40468c9b`. Physical image/NoC safety and handling unsettled queues remain incomplete; no card was accessed.

> **Retained graph recovery scope, offline:** the borrowed lock scope now admits a fault audit only for the exact context-owned graph, retained run and service-owned publisher, and can promote it to a close transaction only when that run's existing fault audit is settled. The scope is one-shot, checks thread/team/generation and exact owner/run throughout, and is explicitly ended before unlock; role memory and control writes remain denied. Simulated tests cover wrong owner/run, attempted reuse, graph replacement, premature promotion, successful promotion and a failed close followed by retry. The role-aware fault audit is now wired but its physical NoC and acknowledgement proofs are still missing, so this does not yet recover a graph on hardware. Non-loadable driver SHA-256 `8339af9efb3c967872084c0c2e4334179733213a459ac6ae9a2da4073b058abd`; no card was accessed.

> **Three-role graph I/O and completion, offline:** the shared build now uses reset `0x6000` for permitted running writes and sparse warm descriptor updates; original dispatcher save/restore retains its separate reset values. Successful graph completion and acknowledgement additionally require stable reader/writer receipts and balanced queues, while the existing compute image, route and NoC audits remain in place. Missing shared ownership never falls back to the single-role path. Tests cover both reset modes, sparse descriptor updates, pending role work, queue imbalance and failed compute. The real role-image/NoC runtime proof still rejects the path, and fault acknowledgement/retained-graph recovery remain incomplete. Non-loadable driver SHA-256 `55bf39bf106c7c536d2e10315b65f7d8fb762c77453d5d55515db8f292e1ab65`; no card access or throughput measurement.

> **Three-role runtime readiness, offline:** shared-owner `CoreReady` now checks the confirmed release, the exact worker snapshot, a stable idle role mailbox (including nonzero role sequences), cleared queues and compute PC within the generated image, instead of accepting the old `0x46800` single-controller state. The shared build always dispatches to this check and rejects a missing shared owner; generation now borrows the existing exclusive lock for its lifetime and releases it with error tracking. The actual image/NoC runtime proof still denies readiness. Later guarded graph audit and running descriptor/ack paths recognize the shared reset, but still need physical runtime and fault proofs before execution. The combined driver remains non-loadable (SHA-256 `addd65ffde67247246283ed64d45628559a5acaaac360e5042ea7a0fe0c7741f`); no card was accessed and there is no new throughput result.

> **Guarded compute stop and three-role hold, offline:** after reader/writer stop receipts and park checks, the shared binding now publishes one TRISC0 shutdown request, waits for a stopped mailbox, cleared queues and the generated compute park PC (`0x7bef8`), then records and attempts each three-role hold and audits the held fleet. Retry observes previously attempted writes instead of resending. The shared graph image build verifies that the named compute park is a self-loop. Simulated tests cover missing proofs, failed/delayed stop and hold writes, nonempty queues and wrong PCs. The real compute/hold/fleet proofs still deny access; role-aware retained-graph fault audit, uncertain release that left a tile held, cross-fleet NoC quiescence, full stack proof and physical qualification remain unfinished. Non-loadable driver SHA-256 `ae8dba9e4a221bb2a8ee09dcb715d7a096810b16341b636446aea1272e4df892`; no hardware access or new throughput measurement.

> **Guarded role-stop publication and park checks, offline:** the shared binding can now publish exactly one reader/writer stop token per released tile after a separate clean- or fault-settlement proof, retain uncertain writes, and observe a later completion without resending. It checks both role stop receipts and two B/NC PC snapshots against the exported firmware park addresses (`0x70044` / `0x700c4`); the image build verifies each address contains a self-loop. The real stop and post-stop fleet/NoC proofs still deny access. The later guarded TRISC0 stop and hold path is still disabled; held-after-uncertain-release handling and role-aware retained-graph fault audit remain incomplete, so this cannot run or recover the card yet. Simulated tests exercise clean/fault tokens, uncertain writes, receipt and PC checks; the non-loadable driver SHA-256 is `bf046a87b1e65f02e62d532f5911591f05420001f2a377de9c75e46723089ed8`. No card access or new throughput result.

> **Guarded three-role reset release, offline:** the shared role binding now has a per-tile release path that checks the pinned route, exact `0x47800` held reset and local-RAM preservation bits, records the tile attempt before MMIO, then writes the fixed `0x6000` reset value to release BRISC, NCRISC and TRISC0. It refuses a second attempt after an uncertain write. A release attempt also prevents the old TRISC-only stop path from claiming cleanup; retained state cannot yet be recovered by that path. The real release authorization remains false until a three-role stop/hold, parked-PC and NoC audit and partial-fleet recovery exist. Tests exercised all 120 simulated routes and dropped reset writes. The non-loadable Haiku build SHA-256 is `ee6e0747aa23b1f4f9e66dc942b82ebb1747b74bbd8457858d014cd5bcf83b97`; no card was touched and no throughput is claimed.

> **Driver startup receipt check, offline:** the shared-role service owner now waits on each of the 120 tiles for two stable role-mailbox reads containing both distinct startup receipts and an unchanged ready compute snapshot. It retries bounded transient snapshot or mailbox changes and rejects failed compute or missing role receipts; simulated tests cover a writer starting between reads, temporary unreadable snapshots, a missing writer and a stale completed compute sequence. The updated owner also compiles against an inert Haiku SDK probe (752-byte install frame). The combined non-loadable Haiku driver compiles with SHA-256 `42285634ce8522e75a856c97ce06ad850fdcff2d6ddf7deb09ec0250daa30459`. This check does not establish PC/NoC safety; physical role reset/release, role-aware driver readiness and fault cleanup remain disabled and no card was accessed.

> **Role startup receipts, offline rewrite:** each reader/writer tick publishes a distinct receipt only after its startup shim has disabled the L0 cache and initialized the private stack. The version-2 role mailbox remains 64 bytes; the coordinator refuses projection issuance until both receipts exist, and a startup-snapshot predicate rejects missing, swapped or non-idle receipts. Tests exercise delayed and concurrent startup and role handoffs. The generated shared firmware header SHA-256 is `c564fc7990d353f9c2e6bc746543720aac36757672810f685d1b4b2de23a8feb`; the graph text and dispatch hashes are `dfbf876580743ee663264f4185db31791296538245e483732cb5f13483053673` and `ca9a8a8780129214c2b308d800702590a1c2c204458140fa548f04bfd64d4100`. The non-loadable combined driver SHA-256 is `9718dccba621cf4926debe696744923e51f502e82f441c47a3eae4ce5e2ad6d1`. The physical startup, driver readiness audit and role-aware reset recovery remain incomplete; no hardware or throughput result is claimed.

> **Shared role owner in Haiku, fail-closed build:** the guarded Qwen35 install and close paths now retain the actual role recovery owner and its snapshot buffers, connecting the borrowed lock to Haiku mappings and the generated reader/writer firmware. The real fleet, RAM and write proofs still deny access, so role capture stops before role mappings, role TLB selection or role writes; the existing install sequence would already have held the compute fleet. Role start and readiness also deliberately fail. A partially failed unmap can remap its missing views for another audit and cleanup attempt. The non-loadable driver compiled with SHA-256 `e7934d2a39a3f837706571cb196c10e873af0ee1ceef700ca106487be2ecbb15`; its `18000/18432` conservative stack estimate is not a whole-program proof. No hardware was accessed and no new throughput was measured.

> **Role recovery-to-PCI adapter, non-loadable witness:** `PioneerQwen35RoleFleetPciIO` translates the actual role owner's exact boot, shim, extra-code, B/NC local-RAM and reset-disable operations into fixed Haiku BAR views, selecting and rechecking the pinned tile route. It samples the held reset state and both NoC IDs/command and outstanding counters twice, and checks stable default TRISC0/NCRISC boot routing; those local checks do not prove the fleet or incoming traffic is quiet. A compile witness instantiates the adapter with the actual `PioneerSessionIO`, borrowed scope, Haiku mapper and role owner; host tests exercise all 120 simulated routes, busy NoCs, boot overrides, valid/invalid ranges and denied proofs. Real held/quiet, default boot, RAM-stability, snapshot and write proofs still return false; a later guarded install caller remains fail-closed. The full non-loadable driver SHA-256 is `c5a1c6349e5fc3e84fc31e4c34799283b667cadf1f274efa6aa807a66e5c2f22`; its conservative `18016/18432` stack estimate does not cover a real role callback path. No hardware access occurred.

> **Borrowed install lock, non-loadable witness:** `Qwen35DataflowControl` now creates a one-shot role scope only after its existing session lock is acquired, checks owner/team/thread/generation and detaches it before unlock. A failed detach or semaphore release latches recovery. The scope is available during installation without requiring the resident service to be Ready, but it denies every role-memory and control write. A later exact-run fault scope admits the retained graph for audit and promotes close only after the existing graph audit settles. Simulated tests cover thread/team/generation changes, retained graph denial, repeated attach and unlock failure. The earlier non-loadable driver compiled with SHA-256 `32824d7e35355b3884160df227094003b9b647db3f8e975e61f791e1a2f4ac5f`, graph-install stack envelope `16448/18432` with a 2048-byte allowance (not whole-program proof). No role mapper/reset is invoked by this scope.

> **Writable role views, non-loadable Haiku witness:** scoped writable mappings cover only fixed role boot words, low shims, extra code, private B/NC RAM and `DISABLE_RESET`; register writes may change only bits 6–9 and soft-reset/NoC/PC writes are excluded. Access checks the pinned BAR and route before and after each word and requires caller-provided held/snapshot proofs; failed writes or unmaps remain the owner's responsibility. Real Haiku mapper, session and route-guard types now compile together, but the real scope deliberately denies **all** role memory and control writes. Earlier recovery+dispatch+role-write driver witness SHA-256 `310a324b301d0637edeb08c38d08825adfddb360f9e9932bc031d3845455a7fc` rejects load in `init_driver`; no writable-view ioctl existed in that earlier witness. Simulated tests cover ranges, masks, stale routes, partial writes and map cleanup. A later guarded install binding remains fail-closed; no card was accessed.

> **Reproducible shared-role firmware, offline:** the recovery-only `build_qwen35_shared_role_images.sh` exports fixed-address reader/writer code and startup shims into `PioneerQwen35SharedRoleImages.h`, checking resolved symbols, entry/park/tick addresses, supported instructions, placement limits and stack estimates. A guarded `PIONEER_QWEN35_SHARED_ROLE_GRAPH_COMPILE_ONLY=1` path in `build_qwen35_dataflow_service_image.sh` exports the actual graph/coordinator image and rejects the old single-controller projection. A simulated adapter stages and verifies the actual exported reader/writer images and boot words on all 120 tiles through the service and recovery owners, then restores snapshots. Both builds require dispatch and recovery compile-only flags. The latest shared graph text SHA-256 is `342e7e3561f85db731bb5eb3636c76468ddf51be06bf322bab5175d1b7584ec8`, dispatch SHA-256 `40ab598f452724689f5fdf217a4f460b53adfe671a75c8190860d80a48d62d55`, and reader/writer header SHA-256 `61973e43dd1a3a5979bd26d75daecab205e1ad1b5016fd276c34af10d9a52c2f`. These are non-loadable witnesses; no on-card correctness or throughput result exists.

> **Shared-role service lifecycle, guarded witness:** the existing `DataflowServiceOwner` now has a recovery-only compile path for an already-locked role lifecycle. It asks IO to capture/stage all role state while held, initializes and reads back each role mailbox, consumes the role release ledger, rechecks all 120 resident images/boot/queues/mailboxes/barrier slots, then uses role-aware startup/readiness callbacks. Close requires a role-aware stop/hold and role restore before resident restoration, then rechecks both role and resident snapshots before resume. Fault-injection tests cover stage/arm/start/stop/restore failures, corrupted mailboxes and cross-tile staging. A separate simulated adapter joins the actual service owner to the actual role recovery owner and covers partial start, partial reset-control writes and resident-restore corruption with successful retries. The Haiku SDK compile with fake IO reports audit/install frames of 624/752 bytes; this is not a complete kernel stack proof. Only the guarded PCI L1 range was extended for held role-mailbox access; running writes remain denied. **A later fail-closed Haiku build binds the role owner and callbacks; no role-aware reset is performed and no new service was loaded.**

> **Role reset preservation, simulated:** per [Blackhole soft-reset documentation](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/TensixTile/SoftReset.md), `RISCV_DEBUG_REG_DISABLE_RESET` bits 6–9 preserve BRISC/NCRISC local RAM and debug `DR` registers across reset exit. The role fleet owner snapshots each complete word, sets only those four bits before consuming the one-shot release ledger, double-checks all 120, and restores and rechecks the original words during teardown. Simulated partial writes, cross-tile corruption and later resident-restore corruption retain the owner for retry. The owner also rechecks all role images/RAM/control after resident restore. None of this proves physical release, PC/NoC quiet, timing or complete recoverability: IO/control writes remain unbound and no hardware was accessed.

> **Lifecycle integration constraint:** the read-only Haiku scope described below is a separate lock-acquiring witness for a `Ready` service. Actual installation already holds the session lock and changes the service to `PhaseInstalling` before holding the fleet, so that witness cannot be reused by simply calling it: doing so would reacquire the same lock and its Ready proof would fail. Additional role snapshots/staging belong inside the existing locked install, after all TRISC cores are held and before any starts; teardown must settle the additional roles before restoring or resuming the old fleet. The existing PCI memory `StartCore` and `StopAndAuditAll` only understand the single-controller `0x47800`/`0x46800` reset states and require a role-aware lifecycle before BRISC/NCRISC can run. The later guarded binding supplies the integration scaffold but not role-aware startup or fault recovery.

> **Graph-to-role bridge, compile-only:** the actual graph worker executor now conditionally dispatches projections to the shared-activation compute coordinator, using a contiguous role-mailbox sequence independent of graph steps and retaining failure rather than falling back. A concurrent host test interleaves projection and non-projection steps, checks consecutive role sequences, and rejects pending, stopped and exhausted mailboxes. This path is guarded by both the dispatch and recovery-witness flags; a build missing the recovery flag is rejected. The role graph's TRISC0 service disables and verifies L0 cache before touching shared state. The existing graph, barrier, executor and shared-role compute link together in the reserved L1 code regions, without the old single-controller projection. This is a non-loadable witness only: the B/NC images, boot/reset, fleet ownership, fault quiescence, NoC/cache visibility, stack bound and end-to-end behavior still require physical integration and qualification.

> **Shared-role cache policy, offline:** [Blackhole cfg0](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/TensixTile/BabyRISCV/CSRs.md#cfg0) resets with `DisLowCash` clear, enabling the non-coherent L0 data cache; the default in [Tenstorrent firmware](https://github.com/tenstorrent/tt-metal/blob/main/tt_metal/hw/inc/internal/tt-1xx/risc_common.h) is to disable it. The shared-role BRISC/NCRISC startup shims and TRISC0 compute coordinator now fence, set only that bit and read it back before reading shared state, parking or failing if it is clear. RV32 target disassembly is checked. This is not a running service: shared visibility, NoC completion/flush, the live TRISC0 lifecycle and restoration of prior machine state still require hardware integration and testing.

> **Selected-tile held/NoC samples, non-loadable witness:** the actual Haiku view samples reset `0x47800`, both logical tile IDs, all four initiator doorbells and 32 outstanding-request counters on each NoC twice through the guarded read-only mappings. Host tests cover all 120 tile routes, both NoCs, each busy slot and wrong reset/IDs. This samples a selected tile only: it does not establish fleet-wide quiet, prevent incoming traffic, or prove the local-RAM initialization window has elapsed, and it grants no RAM access. No ioctl or live call is registered. A full non-loadable driver compile succeeded (SHA-256 `3bc066501ce05df368915f2de16909266888eb70e5b84932665bc63d925ae62c`; kernel stack estimate `17968/18432`, not whole-program proof). Do not install it. Tenstorrent's [Blackhole guide](https://github.com/tenstorrent/tt-metal/blob/main/tech_reports/Blackhole/BlackholeBringUpProgrammingGuide.md#l1-data-cache) also requires the reader to invalidate previously read cached L1 data and explicit NoC flushes in relevant cases; this rewrite's real cache and publication policy remains unproved.

> **Actual Haiku session types, non-loadable witness:** the read-only view and selected-route guard now compile against the real driver session, same-owner lock, cookie/team, generation and stable-service types. The scope deliberately denies all boot/L1/private-RAM reads until held/NoC/RAM-stability proofs are implemented. Host mocks exercise lock, team, read-only mapping flags, partial-map cleanup and failed lock release. A full driver build with both recovery and graph compile-only flags succeeded; `init_driver` rejects that binary, and no ioctl or card operation is registered. Witness driver SHA-256 `1c1a0d39e7d73e66fc954fc72aa5f9ffd6b962c04019ca2a930fbef756c6b47d`, conservative kernel stack estimate 17968/18432 bytes, not a whole-program proof. This is not the tested tag0168 driver.

> **Selected-route guard, compile-only:** the read-only mapping guard checks the pinned Pioneer BAR profile, an injected exclusive rewrite-session proof, both current TLB translations before and after, and two matching NoC logical tile IDs. Mocks cover all 120 routes, stale TLBs, unstable IDs and missing ownership; the real exclusive-session scope is wired only into the non-loadable witness above, and this is not an idle or write-safety proof.

> **Haiku read-only role mapping, compile-only:** fixed BAR window planning covers both boot pages, low shims, extra code, private B/NC RAM, control, PCs and both NoCs. The mapping lifecycle uses read-only Haiku mappings, fences reads, validates BAR bounds, restricts reads to owned memory and known status registers, and requires caller-supplied route and memory-safety proofs; partial map/unmap failures remain tracked. Mock tests and Haiku kernel SDK compilation pass. A real route guard is connected only in the non-loadable witness above; no live ioctl, mapping call or card access is connected, and idle and write authority are not established.

> **Fleet image and private-RAM recovery, simulated:** both 8 KiB private B/NC RAMs per tile are snapshotted and marked dirty before a one-shot release ledger can be consumed. Restoration requires held roles and a proven completed RAM-initialization window; image and RAM regions are rechecked after all writes. Tests simulate reset-cleared RAM, partial/misrouted writes and cross-region corruption. The IO, reset/release, PC/NoC audits, cache setup and existing TRISC0 restoration remain unbound, so this is not yet no-reboot driver recovery.

> **Composed 120-tile image ownership, simulated:** extra code, boot words and shims are captured before staging; the complete fleet is checked after staging. Restoration puts boot entries back before code and rechecks both regions afterward. Tests inject cross-region corruption and require a retry before claiming these images restored. Local RAM, reset, NoCs, queues and physical PCI access remain outside this contract, so it is not a complete driver recovery path.

> **120-tile boot/shim recovery, simulated:** all boot/shim snapshots precede staging; the fleet is checked again after staging and after restoration, including untouched tiles. Partial and misrouted writes retain snapshots for retry. The subsequent simulated image owner composes this with the extra-code owner; neither is bound to physical hardware.

> **Boot and shim owner, simulation only:** a per-tile transaction double-reads both original boot words and the low shim range, requires default reset-PC routing and held roles, verifies both shims and untouched bytes before changing boot words, and restores the original boot words before the shim snapshot. Tests inject partial writes, bad reset routing and shim corruption. It is not connected to PCI, does not restore local RAM or reset, and does not provide fleet-level boot recovery.

> **120-tile role-code recovery contract, simulated:** capture all extra L1 snapshots before staging; verify all staged images and untouched bytes across the fleet; retain snapshots on partial writes; restore and recheck every captured tile. Tests inject partial writes, corruption of an earlier restored tile, and corruption of an otherwise untouched tile. This only covers the additional code region. It is not bound to PCI and does not establish boot, shims, local RAM, reset, NoC or full-driver recovery.

> **Shared-role startup witnesses:** two 52-byte low-L1 shims set an 8 KiB private B/NC stack, repeatedly invoke the bounded role tick, and enter a fixed park loop after stop or invalid state. Both link with their shared-activation role bodies; a conservative sum of compiler-reported frames plus a 1024-byte allowance is 5456/8192 bytes, not a recursion or whole-program proof. There is no boot image, reset control, physical owner, cache qualification or safe-release proof, so these witnesses must not be loaded.

> **Boot-address caveat:** offline RISC-V jump encoding reaches proposed low-L1 shim slots from the default BRISC/NCRISC reset PCs. These shim slots lie below `0x80000`, matching the earlier official Metal firmware-base bound, but the shims themselves, their onward branches to higher code, and safe boot on the installed firmware are unverified. The existing snapshot covers the proposed shims, while its PCI write gate does not admit them. No boot words or reset controls are touched.

> **Shared activation variant, offline:** the reader publishes one readiness ticket after packing the activation once, and the Tensix compute role reads immutable packed chunks directly while consuming weight pages. This avoids copying an activation page per weight tile in the queued-input prototype. Concurrent mocked Q4/Q5/Q6/Q8 queue-loop tests verify direct cache pointers and hold the readiness ticket through every matmul; an injected reader failure retains the command. Separately linked reader and writer witnesses fit the provisional slots. This variant is not deployed, does not yet prove cross-RISC cache/NoC visibility, and has no measured speedup.

> **Coordinated queue-loop simulation:** the real reader/compute/writer queue loops now run under the per-tile coordinator in a concurrent mock; the coordinator waits for both role receipts, checks and rebases the queues, and then acknowledges. The mock uses synthetic operations, not numerical inference or hardware, and the physical service remains unintegrated.

> **Inactive queued shards:** reader roles for cores assigned no output groups now acknowledge without fetching or packing the activation. The behavior is covered by an inactive-core mock; the existing single-worker hardware path already skipped such cores. This is not yet a hardware performance result.

> **Role coordinator, simulated:** a bounded coordinator issues one per-tile handoff, runs a supplied compute body, waits for both terminal role receipts, and acknowledges only after clean queue audit/reset. A failed compute, failed role, failed queue audit or missing receipt retains the command. Concurrent mock tests exercise clean reuse and failure paths. A compile-only adapter now binds the real queued Tensix compute body; it is not connected to the live graph, and the proofs and shutdown are not hardware-qualified.

> **Role service decision, simulated:** a bounded single-step service decision now handles idle, one command, wait-for-acknowledgement, retained fault and stop request without retrying a failed body. The later offline shim witnesses contain a loop and park point, but are not loadable processor images; the physical owner still needs to implement safe launch, bounded polling, parked-PC/NoC audit and full restoration.

> **Role command adapters, offline:** reader/writer once-only adapters now invoke their concrete queued bodies and publish a terminal mailbox receipt only after the body returns. A body failure retains a failed receipt and cannot be acknowledged as clean. With those adapters linked, the proposed reader/writer slots use 17,076 / 8,204 bytes of 20,480 / 12,288 bytes respectively when linked through the bounded service tick. The later offline shim witnesses add a separate low-L1 loop and park point; physical startup remains unimplemented. These link witnesses remain unowned and non-deployable; safe startup, stop, and recovery are not implemented.

> **Per-tile role handoff, simulated:** a 64-byte single-writer-per-field mailbox fits in the already-saved L1 view after graph traces. It uses monotonically increasing command/acknowledgement sequences and separate reader/writer receipts; failed or incomplete roles cannot be acknowledged as clean. Tests cover concurrent reader/writer handoffs, reuse, out-of-order commands, missing compute/queue proofs, failed roles and sequence limits. The protocol also models clean stop receipts and a separate fault-stop request only after both roles return and a trusted caller proves compute and queue writers settled. Fault-stop does not acknowledge the failed command. These are receipts, not proof of parked PCs or quiet NoCs: the protocol neither launches roles nor proves queue visibility, hardware recovery or safe resource release.

> **Role code snapshot contract, simulated:** a new isolated owner double-reads the proposed extra L1 region, keeps its snapshot after uncertain partial writes, requires held-role checks during staging/restoration, rechecks both staged images before a future launch, and verifies the entire restored region after all writes. Tests inject unstable reads, partial transfers, release of a role, and late corruption. This contract is not bound to the driver; it does not save or restore boot words, local RAM, reset, caches or NoC state, and is not a safe-release or no-reboot recovery proof.

> **Tag0168 hardware:** the exact phase-reduction candidate generated correct ` Paris.` at 0.247897 tokens/s for one decoded token, with 610.801086 s load and 18.771527 s prompt. The guard passed; clean unload and stable driver55 generation20 independently verified. This is approximately 3.5% faster than the previous short profile, not a sustained benchmark; 100 tokens/s remains unmet. See `benchmarks/qwen35-dataflow-tag0168-20261122/RUN.md`.

> **Offline role placement:** proposed reader `0xb0000..0xb4fff` and writer `0xb5000..0xb7fff` are disjoint and link within their size limits. The current PCI owner ends at `0xb0000` and cannot load them. The plan requires snapshots and verified restoration of the additional L1, boot and processor state before launch; no role image is installed by this change.

> **Concrete queued role bodies, offline:** the reader, Tensix-compute, and writer entry bodies compile for RV32IMF without unresolved imports or A-extension instructions. Separate link-size witnesses at a shared hypothetical base measure 15,228 / 18,069 / 6,864 bytes respectively; they are not placed together, not service images, and have no boot or owner. Their stack budgets and safe shared-L1 allocation still need an end-to-end audit before any hardware use. Tenstorrent documents an 8 KiB private local data RAM for each BRISC/NCRISC, a potential stack location; their reset clears local RAM, so save/restore and startup ordering must be proven, and a single-frame stack measurement is not a call-chain bound. The hypothetical code base lies outside the current owner’s saved L1 view. See the [BabyRISCV memory map](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/TensixTile/BabyRISCV/README.md#local-data-ram).

> **Processor identity correction:** the current image enters through the TRISC0 boot word at `0x6000`; the driver releases TRISC0 with reset value `0x46800`. Earlier notes calling this resident worker BRISC were incorrect. Each tile still uses its Tensix matrix engine for projections. The BRISC/NoC reference describes an upstream inspiration, not the processor running this image. See `PioneerQwen35DataflowPciMemory.h` and `TENSTORRENT_PORT.md` for the reset contract.

> **Separate-role rewrite, offline only:** the earlier generic reader and writer did not bind the concrete NoC operations, and the concrete Tensix compute adapter accepted only the single-worker activation cache. Reader/writer now bind their shard, with rejection propagated through role failure, and an isolated compile-only compute variant checks that the weight and activation queue pages have the same ticket-owned index. Concurrent mock role tests and target checks cover the contracts. This is not yet a device program: separate RISC images, safe launch/stop, L1 ownership and fault recovery still need implementation and hardware qualification. The currently running tag0168 binary predates these changes.

The next device lifecycle must retain and audit each additional RISC's boot, reset and code state, give its stack and shared queues disjoint saved L1 ownership, and prove all roles stopped before restoring any image. Queue publication must account for Blackhole's optional L1 data cache and its NoC completion/flush rules; ordinary host simulation does not prove cross-RISC visibility. The current owner starts TRISC0 only and must not be treated as an implementation of this lifecycle. See Tenstorrent's [Blackhole bring-up guide](https://github.com/tenstorrent/tt-metal/blob/main/tech_reports/Blackhole/BlackholeBringUpProgrammingGuide.md) and [reader/compute/writer lab](https://github.com/tenstorrent/tt-metal/blob/main/docs/source/tt-metalium/tt_metal/labs/matmul/lab1/lab1.rst).

> **Tag0168 candidate:** within the rewrite, Q4_K/Q5_K panels skip two matrix fidelity phases that are zero for their operand range; Q6_K/Q8_0 retain four. Exact arithmetic and target image tests pass. The subsequent hardware diagnostic and clean unload are recorded above.

> **Tag0167 profile completed:** one correct ` Paris.` diagnostic at 0.239486 decode tokens/s; load 610.592493 s, prompt 19.426467 s, decode 4.175606 s. Core0 projection accounted for 57.975% and sync/other for 36.774% of recorded cycles, including movement and instrumentation respectively. Clean unload; stable driver55 generation18 independently idle. See `benchmarks/qwen35-dataflow-tag0167-20261122/RUN.md`.

> **Bandwidth planning, not a measurement:** Tenstorrent lists the [P100A](https://docs.tenstorrent.com/aibs/blackhole/index.html) with 120 Tensix cores, 28 GB GDDR6 and 448 GB/s peak memory bandwidth. The authenticated upload in tag0166 was about 2.74 GB. As a rough thought experiment, reading that many bytes once per token at 100 tokens/s would require about 274 GB/s, or 61% of the listed peak, before other traffic. The actual bytes read per token have not been measured and need not equal uploaded bytes; do not treat this as a measured bandwidth or a performance guarantee.

> **Performance design reference:** Tenstorrent’s [LLM bring-up guide](https://github.com/tenstorrent/tt-metal/blob/main/tech_reports/LLMs/llms.md) describes decode matmuls with activations/results width-sharded in L1 and weights sharded across DRAM, using multicast and reusable matmul programs. The current rewrite retains a resident graph and 120-worker sharding, but its projection worker still reads and packs an activation on each core and serially drives many small matrix panels. The tag0167 timing experiment measured projection operations and synchronization/other on one decode; core0 timings are not a whole-fleet utilization measurement. Preserve Q4_K_M numerical validation and no CPU fallback when adapting the design.

> **Tag0166 two warm runs verified:** both produced ` Paris.`; model load 614.806798 s, prompts 19.469486/19.464716 s, decode 0.239027/0.238991 tokens/s. Guard passed and stable driver55 generation16 was verified idle after clean unload. The 100 tokens/s goal remains unmet; the subsequent tag0167 profile completed cleanly.

> **Tag0167 timing candidate:** device-only core0 cycle bins for a completed decode, including projections, recurrent operators, record fetch, authorization and synchronization/other. It is for diagnosis, not a fleet-utilization proof, and adds measurement overhead. Full target suite/builds pass; the profile completed with correct output and a clean unload, as recorded above. See `QWEN35_4B_NEXT_SESSION.md` for hashes.

> **Tag0166 first correct output:** verified ` Paris.` (`11751,13`); load 617.160613 s, prompt 19.503739 s, one decode 4.190600 s (0.238629 tokens/s). Client exit0 and clean unload; wrapper restored stable driver but its final awk validator had a syntax error. A corrected validator passed self-test on Haiku and the two-warm-run guard subsequently passed. Performance remains far below 100 tokens/s. See `benchmarks/qwen35-dataflow-tag0166-20261122/RUN.md`.

> **Tag0165 hardware:** graph deadline at step8, no output; the graph recovered with same-owner close and clean unload without reboot. Stable driver55 generation12 was verified idle. The build still had incorrect FP32 readback, fixed in tag0166; see `benchmarks/qwen35-dataflow-tag0165-20261122/RUN.md`.

> **Tag0166 readback correction prepared:** the rewrite left config3 in signed-integer conversion mode while exporting SFPU FP32 values. Tag0164 Dst zero readouts were therefore inconclusive; tag0166 switches to raw FP32 for output and trace, then restores integer mode for dot checks. The prior metadata-selector and alias corrections remain included. The full target suite and trial/normal/non-loadable witness builds pass; hardware impact is unverified.

> **Tag0165 selector fix:** tag0164 observed zero Dst readback values, but later review showed readback was in integer-conversion mode, so those FP32 samples are inconclusive. The rewrite now restores the fixed-format Dst metadata selector (config73 `0x13`) before the SFPU accumulator metadata load; ordinary vector unpack had reset it to `3`. This is in addition to the affine alias fix. Full target suite/builds pass; hardware effect remains unverified. See `QWEN35_4B_NEXT_SESSION.md` for exact current artifact hashes.

> **Tag0165 prepared fix:** the earlier affine staging copy overwrote the source minima with coefficients because `PioneerQ38Panel` has a 512-byte operand prefix, not the offline Q5 tile's 576-byte prefix. The rewrite now places the panel so its fields directly match the SFPU source addresses, with compile-time layout checks and a distinct-values test. Full target suite and builds pass; hardware impact is unverified. Tag0164 unloaded cleanly and stable driver55 generation10 was verified idle.

> **Tag0164 trace:** Dst samples read zero with integer conversion enabled and are inconclusive about FP32 data. The run unloaded cleanly; see `benchmarks/qwen35-dataflow-tag0164-20261122/RUN.md`.

> **Tag0163 candidate:** restored qualified Tensix source-window initialization and destination clear, and added bounded core0 first-projection samples for packed activation, scale, dot, and coefficient. Tag0163 hardware showed matching nonzero matrix dots but zero projection output; see `benchmarks/qwen35-dataflow-tag0163-20261122/RUN.md`.

> **Tag0162 hardware trace:** token0 embedding samples match the independently decoded GGUF; layer0 and final RMS samples are nonzero, while sampled first QKV, gate, and final output projection pages are all zero. Output remains incorrect; unload was clean and stable driver55 generation6 is idle. See `benchmarks/qwen35-dataflow-tag0162-20261122/RUN.md`. Continue only the rewrite and investigate the projection path.

# Qwen3.5 Tenstorrent device-program rewrite

Tag0162 adds a diagnostic-only root-worker trace at eight graph steps and
a CPU-side query for the last audited argmax score. It reads raw device bits
only after graph completion, checks two stable copies and verifies each sample's
sequence against the audited result. The trace is not an inference input or
release proof. An independent Q6_K decode of token0 from a hash-matched GGUF
prefix gives rows16/31 as `0xbd2f21c0`/`0x3cb4c800`; these apply to the trace
only when its last graph input is token0. Trace, protocol, PCI range and full
target tests pass, as do normal, trial and non-loadable witness builds. No
tag0162 hardware result existed at the time of that entry.


Tag0161 passed the former convolution stall and completed one graph run, but
generated `0,0` (`!!`) instead of the verified `11751,13` (` Paris.`). The
raw one-token decode rate was 0.242095 tokens/s after 19.186788 s prompt
processing and 612.118705 s load; because output is incorrect, this is not an
acceptance benchmark. Unload succeeded and stable driver55 was restored idle
without reboot. See the [tag0161 record](benchmarks/qwen35-dataflow-tag0161-20261122/RUN.md).
The rounding-independent SiLU follow-up was not in tag0161; model numerical
correctness remains the next rewrite problem.


The [Blackhole BabyRISCV instruction set](https://github.com/tenstorrent/tt-isa-documentation/blob/e0b765516b78f8faf34004f93d68ad49c59f4725/BlackholeA0/TensixTile/BabyRISCV/InstructionSet.md)
confirms that `fdiv.s`/`fsqrt.s` are not implemented and that float rounding
mode bits are ignored. The SiLU exponent calculation previously emitted
`fcvt.w.s ... rtz`; it now decodes the small exponent with integer operations
so its truncation does not depend on hardware rounding mode. The worker-image
audit rejects these conversions as well as unsupported divide/square root.
SiLU and convolution numerical tests, the graph service image build and the
full target suite pass. This follow-up has not yet run on hardware.


Tag0160 traced the first convolution stall to arithmetic on group0. Its exact
worker disassembly contains `fdiv.s` inside `DataflowSiluProduct`; the device's
existing qualified math uses software division. Tag0161 replaces the runtime
floating divides with that helper and adds an image build guard rejecting
floating divide and square-root instructions. SiLU, convolution and one million
independent software-division comparisons pass; the target suite and all three
Haiku builds pass. This diagnosis and fix still require hardware confirmation.
Tag0160 needed an NVMe power cycle to restore stable driver55; no token or
decode rate was obtained. See [the run record](benchmarks/qwen35-dataflow-tag0160-20261122/RUN.md).


The rewrite client now performs up to four bounded recovery attempts when a
captured graph fault specifically returns `RECOVERY_PENDING`, keeping the
original owner open while workers may settle. Every retry uses the existing
fence and all-core fault audit; all other errors stop retrying. The retry
policy and real teardown integration pass simulation and target builds. This
has not been exercised on the card and does not recover a permanently stuck
NoC or qualify the disabled ASIC-reset prototype.


Tag0160 adds correlated, read-only per-group convolution progress markers for
validation, reads, arithmetic and writes. The progress-aware wait recognizes
forward group/phase movement without treating the marker as a completion or
recovery proof. A simulated all-120-core convolution test verifies marker
order and the regular target suite now includes it. The target suite and
normal, qualification, and non-loadable reset-witness builds pass. Hardware
qualification has not run. The qualification driver SHA-256 is
`8c524d28bcb59107d6772d9a7831ff4c1dec6929978e7c2b66f24eb5c3ab4fc7`.


The guarded tag0159 run reached step7 (layer0 recurrent convolution), after
embedding, residual save, normalization, and four projections, then timed
out with worker0 executing. No token or decode throughput was produced.
In-place recovery failed for this unsettled graph; an authorized NVMe power
cycle restored stable driver55 and preserved the recorded model-file sizes.
The progress receipt is diagnostic and proves neither numerical correctness
nor safe idle. See the [tag0159 record](benchmarks/qwen35-dataflow-tag0159-20261122/RUN.md).


Tag0158 timed out after 8.258036 s with a worker still running; no token or
decode rate was produced. Its unsettled graph could not be recovered in place.
An authorized NVMe power cycle restored stable driver55 idle and preserved both
model files at their recorded sizes. Tag0159 adds read-only, non-authoritative
worker step/phase observations in a separate saved L1 word, and a bounded
progress-aware host wait (30 s inactivity, 600 s total). Tests cover the
progress encoding, idle and total deadlines, terminal and invalid states, and
separation from host-running writes. The target suite and all three target
builds pass; tag0159 has not yet run on the card. The ASIC-reset recovery
prototype remains unqualified. See the [tag0158 record](benchmarks/qwen35-dataflow-tag0158-20261122/RUN.md).


## Scope

Rewrite the Qwen3.5 Work execution path around one resident TRISC0 worker per
Tensix core. Each worker owns one immutable shard, performs bounded NoC 0
reads, issues projections to the Tensix matrix engine, and sends results with
NoC 1. Keep two alternating L1 pages for weight and activation staging, sharded
intermediate activations, and no host inference path. This follows
Tenstorrent's per-worker BRISC programming pattern; it is not a claim that the
Haiku image runs TT-Metalium or its separate NCRISC/TRISC kernels. Keep the
checkpoint history on `codex/qwen35-4b-p100a`.

Complete the device-program rewrite before benchmarking; integrate with the
assistant only after the hardware generation and throughput gates pass.

## Current status (2026-11-22)

The active work remains the Tenstorrent-style device-program rewrite. It uses
120 resident TRISC0 workers and Tensix matrix engines, with no CPU inference
or fallback. Pioneer boots from its existing NVMe: Fedora hands off to Haiku
with kexec. The user confirmed SD cards are no longer used; do not use or
recommend an SD-card workflow.

Tag0153's first hardware qualification loaded the verified 4B model and
installed the graph, but the first prompt graph failed with a retained
session before any token. The no-reboot recovery reached restored-fleet resume
and failed; a second close attempted the old stop audit after restoration.
An authorized NVMe cold recovery restored stable driver55, idle and without a
recovery lock. See [the run record](benchmarks/qwen35-dataflow-tag0153-20261122/RUN.md).

Tag0154 adds graph phase/core failure codes, preserves an exact
settled-graph proof across close retries, and retries only the final fleet
audit after all restored workers have started. A partial start remains
retained and is not replayed. Recovery responses now expose the service-close
failure details. Host simulations and the RV32IMF target suite pass; this
change was qualified in the diagnostic described below. The exact cause of
tag0153's graph failure remains unknown.
Before another card operation, recheck that the 27B diagnostic has exited and
the stable driver is idle.

Tag0154's diagnostic reached worker 0's graph-completion check without a
token. Its recovery failure identified stale service-image trust after the
original dispatcher image was restored, because both images have the same
boot word. Tag0155 invalidates the cached proof before held-core writes and
restoration, and records a device-graph fault receipt for a CPU-only host
query. Partial restoration and timeout cases retain ownership. The 0155
target/simulation suite and all three builds pass; hardware qualification
remains open. The card is back on stable driver55 with no lock after NVMe
cold recovery. See [the tag0154 run record](benchmarks/qwen35-dataflow-tag0154-20261122/RUN.md).

Tag0155 narrowed the graph fault to worker 0's first graph-record fetch and
successfully recovered that settled fault, unloaded the bank and restored the
stable driver without rebooting. No token was generated. Tag0156 adds the
fetch/NoC stage diagnostics needed to localize the remaining error; simulated
tests and all builds pass, but tag0156 has not run on hardware. See
[the tag0155 run record](benchmarks/qwen35-dataflow-tag0155-20261122/RUN.md).

Tag0156 traced the first graph fetch failure to the driver's exact-match check
on NoC counter `0x20c`. Tenstorrent documents that counter as unsupported to
read on Blackhole; the other recorded counters matched and the graph fault
again recovered without reboot. The next rewrite omits that register while
retaining all supported checks; it needs hardware qualification. See
[the tag0156 run record](benchmarks/qwen35-dataflow-tag0156-20261122/RUN.md).

Tag0157 passed the initial graph fetch and two steps, then worker 0 failed in
the first RMS step. The card again recovered and unloaded without reboot. The
next rewrite stages RMS scale records in the NoC-accessible input page rather
than on the worker stack, and adds a receipt for the RMS failure stage; that
fix requires hardware qualification. See
[the tag0157 run record](benchmarks/qwen35-dataflow-tag0157-20261122/RUN.md).

Tag0154's qualification driver SHA-256 is
`152edda1d9214b869eb74299010d1e973da91c6070e7f8f191a4cbb6f597c223`
and its standalone client SHA-256 is
`21e63fed6cdcc05bc3b168d022042245ba3e6eae0c153aaaeb49ad9a23c2f564`.
The normal and non-loadable graph/recovery witness builds also passed. The
worker stack envelope is `7632/8192` and the graph ioctl envelope is
`13856/18432` including the helper allowance; neither is a whole-program proof.

Tag0147's offline fault-recovery work added a bounded graph settlement audit
and a service transition that permits closing but never resumes inference on
the faulted model. A successful audit requires a host-write fence, stable
receipts and backend proofs for both NoCs, queues, worker image, routes, and
graph peer/fetch traffic for all 120 cores before acknowledgements. The
fixture tests failure retention and partial acknowledgements in simulation.
At tag0147 the backend, driver ioctl integration, restored-fleet release and
hardware qualification remained open. The target suite and both Haiku/RISC-V builds pass; the normal
tag0147 driver SHA-256 is
`48ba20fbd4f3118cf1d8a099f37bad8d505a61e3e45eadf3d2dfb5bed337e7ba`,
and the non-loadable graph witness is
`24eca47a2b71b115147bc4263a486960619b20e81827b915e36d67f1c909fa31`.

Tag0148 updates the real non-loadable graph staging adapter to avoid
rewriting unchanged descriptor words on warm runs. It validates the entire
old record and its completed sequence, rejects changes outside the allowed
dynamic words, verifies each changed write, and retains the graph on any
uncertainty. The publisher still reads and compares the complete new record
before any trigger. In a simulated prompt-to-decode transition this reduces
descriptor writes from 128 to seven per core; multiple full-record reads and
the host's per-step metadata replay remain. The target suite and both Haiku
builds pass. The normal driver SHA-256 is
`96c8f9b2d749c54cce873be27d2b6fc184dd3bc4827a1e02c9f48c8d3d83646b`,
and the non-loadable graph witness is
`343a690d5ab7e6a189e1bfbee13df75f7ed53b6988e47494f23464d114f4490e`.
No hardware throughput is implied.

Tag0149 connects that audit to the graph owner's RECOVER request in the
non-loadable build. It checks the owned stream and surrounding context, fences
the last host writes with a same-device read, audits both NoCs and each
worker's stable mailbox and queues, and acknowledges terminal workers only
after the entire fleet passes. A settled session can close but cannot run a
new graph. The service restores and resumes saved worker state before the
retained graph run and candidate are released. Failed or partial audits keep
the owner; later attempts start with another fence and re-audit all workers.
Simulated integration covers audit refusal, retry, all-core acknowledgement,
close and release. The implementation remains non-loadable and has not run
on Pioneer; uncertain outstanding traffic can still prevent recovery. The
target and reload suites and both Haiku/RISC-V builds pass. The recovery
call-path envelope is `6608/18432`, including a 2,048-byte helper allowance;
it is not a whole-program proof. Normal driver SHA-256:
`fdab1921ab9ed3f439ed78d8bef826dc1c881709ed709aae3e8caca6a12b30f6`;
non-loadable graph witness:
`61063443a267b8e7b10e15a57107429e53bac6ee29b92ce4c91e74ea52e615bf`.

Tag0150 builds a distinct graph qualification driver without enabling the
ASIC-reset prototype. Its dedicated tag is `2026112100020150`; a build that
combines the trial and reset-witness modes is rejected. The actual graph
service sections match the non-loadable graph witness byte for byte. Offline
target/reload tests and normal, witness and trial cross-builds pass; no trial
has been installed or run. Trial driver SHA-256:
`aaf92ec23d14be2b62edadf230f1c3fc317e4d2bee67f76647a55cdb814a15f6`;
normal and non-loadable witness drivers:
`385db06798142123d7efe56bbe8f671217f8a9525d1faab455901df8603681f1` and
`2e7c2b32598dfa51ff026fba5750782bfe4a44f764c0cf69aba4b9935ee3a05f`.

An important tag0150 performance limit was its barrier: 548 decode
steps times 119 peers times two blocking release writes makes 130,424
sequential coordinator writes per token. Ten milliseconds per token would
allow roughly 77 ns per write if every other operation cost zero. This is a
source-level count, not a measurement. Continue the rewrite toward the
Tenstorrent-style multicast/semaphore pattern, with explicit proof of the
actual router masks, NoC1 coordinate mapping, receiver set, acknowledgement
accounting and data-before-commit ordering. Do not run a benchmark until the
rewrite is complete.

Tag0151 replaces the serial root release loop with a fixed four-way unicast
tree. The coordinator still gathers all 120 receipts; every receiver checks
its committed release before forwarding to its fixed children, and arbitrary
peer release edges are rejected. All 120 cores remain compute workers. The
NoC1 audit now checks translation for all used worker coordinates at each
sender. Root release sends fall from 130,424 to 4,384 64-byte transactions per
decode token; total unicast releases across the fleet are unchanged. Simulation
covers out-of-order scheduling, partial relay failure, malformed and torn
releases, route restrictions and drift. The target/reload suites and normal,
non-loadable witness and qualification Haiku cross-builds pass, but this is
not a hardware result or a throughput measurement. Qualification driver tag
`2026112100020151` SHA-256:
`d3580922016123209304a033ac25ca56a25b3630688673a26714125d1cdf090a`;
normal and witness drivers:
`ac7945b2b377c2da2ffc0f4eef2b0a48b5dc59ffafe7220c3fe9acb15bcb2bb0` and
`1fa285843b4615fffb638e451df5c1353beaf2f05d1dd19219dc18c00f0beb6d`.

Tag0152 extends the tree to collect arrivals. Every node checks the committed
receipts from its own children, aggregates the earliest failing worker and
sends one receipt to its parent. Worker 0 therefore polls four child receipts
instead of 119 direct receipts at each graph step. Arrival slots are cleared
and checked on every relevant held core, and the transport admits only a
child-to-parent arrival or a parent-to-child release. Failure identities
outside the reporting subtree and releases that erase known failures are
rejected. The target/reload suites, all-core simulated failure and scheduling
tests, and normal/witness/qualification cross-builds pass. These checks do not
measure hardware speed; fleet-wide unicast traffic and host audits remain.
The worker stack envelope is `7632/8192` including a 1,024-byte helper
allowance, not a whole-program proof. Qualification driver SHA-256:
`1d527077af67276ca9024f8011f91f56e9fde8b7f053fe4268000cea041da82d`;
normal and witness driver SHA-256:
`dc31e3e98d3f0fd84e2f44baecb06534d7360f87a8439aaa6e6c2ce2d4dabb70` and
`7d0b349751e8324769fb71400eca5d23a24cd08b846201e5260c8c01fe64c121`.

Tag0153 removes two redundant pre-command full descriptor reads per worker.
The physical staging path already proves the initial descriptor word by word
or compares the whole old descriptor and verifies every changed warm word. A
new graph-session ledger records the exact descriptor only after those checks
and the marker write succeed, requires matching fleet-wide ticket/token and
all 120 staged cores, and permits each command once in order. The session lock,
sealed stream and restricted peer write ranges protect staged records until
publication; the post-run full descriptor audit is retained. By source count
this eliminates 30,720 32-bit MMIO reads per graph, while the ledger adds 61,440
bytes to the aligned, heap-owned graph object. Simulated tests cover stale,
forged, partial, duplicate and ordered publication across two runs. Target
and reload suites and all three Haiku cross-builds pass; there is no hardware
measurement. Qualification driver SHA-256:
`7d2319caa8c40a57913f567a13e1639b8a10f54ab2aa5ceac2bfd8793601f6b5`;
normal and witness driver SHA-256:
`f8a88cffab42bacab19c07c6aa0cf7084e0a2b85a771719dbe956fdd965c6dc0` and
`23b00c9419c017301e7eca6dea9a11218b553c9eb3bf266194a0bcac1992d146`.

After the tag0120 diagnostic exited cold, a single authorized power-off/on
cycle and the verified NVMe Fedora-to-Haiku handoff restored a fresh Haiku
boot. The saved hash-verified recovery script restored stable driver55:
tag `2026102100010012`, generation2, `quiesced0 cold0 active_owner0
open_count1 guard1`. The recovery lock is absent and no inference/dataflow
client is running. The 4B file remains `2740937888` bytes and the preserved
27B file remains `18973870528` bytes. No model diagnostic has run after this
recovery. Details are in
[`tag0124 recovery`](benchmarks/qwen35-dataflow-tag0124-20261122/RECOVERY.md).

Tag0120 failed the first core0 embedding read: NoC0 response counter index36
observed `0x00029066`, expected `0x00029067`; completion mask `0xfe`, busy
initiator mask `0x0`, and outstanding transaction-ID mask `0x00000001`. The
request was address `0x04185380`, route `0x312`, size `3392` bytes. It
produced no token; decode timing is unavailable.

Candidate tag0122 fixes a concrete resident-worker routing defect found by
comparing the Blackhole register definitions with Tenstorrent's NoC code.
Tag0120 used command-buffer `NOC_RET_ADDR_HI` at offset `0x14` as the local
coordinate. That register is mutable command state, not the core identity;
it could route a read response to another core. The worker and host audit now
use `NOC_CFG(NOC_ID_LOGICAL)` at `0x148`, and the NoC commands use marked,
static-VC1 read and nonposted write control fields. See Tenstorrent's
[Blackhole register definitions](https://github.com/tenstorrent/tt-metal/blob/main/tt_metal/hw/inc/internal/tt-1xx/blackhole/noc/noc_parameters.h)
and [NoC initialization and transfers](https://github.com/tenstorrent/tt-metal/blob/main/tt_metal/hw/inc/internal/tt-1xx/blackhole/noc_nonblocking_api.h).
This is a plausible cause of tag0120's missing response, not a confirmed
hardware diagnosis. A host fixture checks the stale-command-register case and
the read/write command fields; the RV32IMF role build and Haiku/RISC-V target
build pass. Tag0122 is not installed or hardware-tested. Its default driver
SHA-256 is `6a4c03b152b01ec623b078755992b8fc342a558af41567e2d8775a1e9b2c9957`;
the service text hash is
`6af17124c1859b34166617577dce72bbbafb06e094146a796546a2650db51089`.

Tag0123 strengthens that fix: the logical ID's upper 20 bits belong to
firmware and are ignored when decoding its coordinates; the NoC0 coordinate
must also match the selected worker before launch. Completion checks ignore
only documented hardware-mutated reserved bits in `NOC_CTRL`, while still
checking the request type, VC and all other software-controlled fields.
Without this, a successful transfer could be rejected after hardware changes
those bits. Tests cover all 120 worker-coordinate mappings, nonzero upper ID
bits, changed control fields, and allowed reserved-bit changes. The authoritative
[Blackhole NoC memory map](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/NoC/MemoryMap.md)
documents both behaviors. Tag0123 has not run on the card; in particular,
the NoC1 logical-route and destination-translation assumptions remain to be
verified. Its normal driver SHA-256 is
`5163d79689ce225100913bbc26b4bc8329e9de22642d5641808c805de839130f`.

Tag0124 adds a read-only NoC1 fleet audit before starting the dataflow service.
The previous route proof copied the NoC0 bank routes to NoC1 without checking
the second NIU's translation. The new audit samples each worker twice, checks
its NoC1 identity and idle state, and verifies all seven bank routes against
the independently established NoC0 geometry and the reversed 17-by-12 NoC
coordinate system. It refuses unsupported DDR translation modes and FIFO
state. The NoC1 aperture is read-only and is present only in the dedicated
dataflow build. Simulated tests cover all 120 workers, altered bank routes,
changing registers, busy traffic and invalid identities. The Haiku/RISC-V
target builds pass, but this audit has not been exercised on the Pioneer.
See Tenstorrent's [Blackhole coordinate documentation](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/NoC/Coordinates.md).
The tag0124 normal driver SHA-256 is
`3336b78873687f2c491314751e39e0f2942a0bcf0dfccd2d3f9bcdf4f4cc79ea`.

Tag0125 connects the disabled recovery prototype to a bounded ARC state0
exchange on firmware queue 0 after reset and telemetry checks. The transport
uses fresh mappings, validates queue ownership, and retains the mappings and
cold latch if publication or completion is uncertain. Simulated tests cover
pointer wrap, every dropped queue write, timeout, bad replies and partial
mapping; the existing 27B application-queue tests still pass. The state0
operation follows Tenstorrent's [Blackhole initialization](https://github.com/tenstorrent/tt-kmd/blob/main/blackhole.c)
and [firmware queue protocol](https://github.com/tenstorrent/tt-kmd/blob/main/msgqueue.c).
This is only one part of firmware reinitialization and has not run on the
card. Full PCI/DBI restoration, remaining firmware setup, resumable failure
handling and physical qualification remain open. The normal driver SHA-256 is
`fc736ae48530f37785f11ca2be56626077e549cae05e3a321db841ecd9caa366`;
the enabled prototype remains non-loadable and is used only to compile-check.

Tag0126 connects the DBI payload snapshot and restore to the non-loadable
recovery witness. The healthy-session adapter checks the fixed PCIe identity,
BARs, NoC route and status before mapping the control register read-only. The
post-reset path audits both NoCs across the held fleet and the pinned firmware
HDMA, then uses a fresh writable mapping and restores its fresh TLB snapshot.
The owner and mapping are retained on uncertainty. Fake-device tests cover
the real session adapter, mapping and recovery orchestration, including lost
writes, route changes, busy DMA and failed TLB restore. Normal and non-loadable
Haiku/RISC-V builds pass; the dataflow stack bound remains `15712/18432`.
The normal driver SHA-256 is
`51b8ccacdb2efaa1a7d65588040aa9e8a835fe265463d0eedb48c331660faad3`;
the non-loadable witness is
`43bd02e3763c49866f24ebbd9fbef9236ea0edb649d82c914f7981ec0975979f`.
This remains untested on Pioneer, is not complete PCI/firmware recovery, and
does not establish a new decode rate.

Tag0127 removes a repeated per-block 576-byte activation copy in the resident
projection worker. It passes the exact packed L1 cache chunk directly to the
existing Tensix code, with bounds tied to the format, input width and block.
ASan/UBSan tests check all bytes and chunk reuse for Q8_0, Q4_K, Q5_K and Q6_K;
the RV32IMF worker compile and normal and non-loadable Haiku builds pass. The
normal driver SHA-256 is
`f6c6ef24e5e41bbcd97a960cf85e49f458776655e1718af7eb1a4aedbeeee4e9` and
service text SHA-256 is
`529c47979f45426c2114241e7063b2e74fc03403a296cb0afd4a19fbe8492ff9`.
There is no physical correctness or throughput evidence for this change.

The host still performs a separate all-core dispatch lifecycle for each of
548 resident operations per generated token. This source-level count is not
a timing measurement. Moving the checked graph and synchronization onto the
device is the major outstanding architectural work toward 100 tokens/s.

Tag0128 starts that work with a device-side 120-worker barrier and restricted
NoC1 peer transport. Worker 0 continues to compute, then collects one receipt
per peer and distributes a release. Two ordered transfers separate each
payload from its commit marker; stale/torn markers, timeouts and partial sends
fail closed. A partial release can permit earlier peers to advance, so the
entire graph must be retained on uncertainty. The barrier's fixed L1 slots are
within each core's existing saved snapshot; clear/readback is included only in
the non-loadable device-dispatch witness. Simulated tests exercise all workers,
failure selection, stale/torn records, send failures, held-core setup and L1
restore. RV32IMF compilation of the real transport has no atomic instructions
or runtime helpers. Normal and non-loadable Haiku builds pass; their driver
SHA-256 values are `6ae463bb56390e8e1693c57bbdf9b11684b54742e74b379e598d322e1af8b4b7`
and `dfa3472ad3714c1276bc88e072185c9a3c8574278eb16dce41e466c89f6de1e1`.
The worker service does not yet invoke this barrier; queued descriptor fetch,
epoch ownership, timeout/fault integration and hardware qualification remain.

The queued rewrite now includes a 2 KiB per-core descriptor record, a
bounded NoC0 fetch into the idle second weight page, and a planner for 120
non-overlapping streams in the packed model workspace. Fetch checks record
identity, sequence, core, size and an accidental-corruption checksum; it
invalidates the old command before reading and publishes the new magic last.
Synthetic tests cover actual embedding/projection records, all stream leases,
workspace overlap/capacity, malformed records and read failure. The concrete
fetch compiles for RV32IMF with no runtime helper or A-extension instruction.
The checksum is not authorization: trusted kernel lease validation, typed
model-bound command authorization, immutable storage, dynamic token/position
handling, worker execution, and hardware tests remain to be implemented. A
full 548-record stream for all cores occupies 134,676,480 bytes; rebuilding it
for each token would create substantial transfer overhead, so fixed records
must be reused and only dynamic fields updated.

The primary worker has only 2,892 bytes of unused code space. A separate
offline linker witness places the existing 54,452-byte primary image at
`0x72000` and the 7,308-byte stream/barrier compile probes at `0xa0400`,
before the invocation slot at `0xaa000`; both fit and have no unresolved
imports. The entire range is covered by the existing L1 snapshot. Tag0129's
non-loadable witness now writes and reads back both segments while the fleet
is held, includes the second segment in image verification and accepted
program-counter ranges, and prohibits writes to it while cores are running.
Simulated tests exercise dropped writes, failed and corrupt readbacks and the
held/running access boundary. The second segment still contains compile probes,
not the actual queued service, and no tag0129 image has run on Pioneer. The
normal driver SHA-256 is
`8f7a25dc4b2cbddeaf8b6d691a9342386f7e8e5e4c9d565f7b3e766f4ca5eb31`;
the non-loadable witness SHA-256 is
`22f4d211d27e3ae0a49c6040a6a3b02871b55e94c98d2fc1997f85f8f6248072`.

Tag0130 extracts execution of one local command from the service loop for
reuse by the future queued worker. The existing service still supplies the
command and retains its publication, completion and acknowledgment protocol;
the new executor does not itself authorize queued commands or coordinate the
fleet. The RV32IMF image is 54,536 bytes, the synthetic role tests pass, and
both normal and non-loadable Haiku builds pass. Their driver SHA-256 values are
`66fc673b05a400cf090de5d621840c1ef73a42c68b1222b1d7c21c24d766d75d`
and `c9b51667a271c350701729e240af5f90af06d50ddcb7e0a7b8249635d15a27e8`.
This has not run on the card and does not establish a decode rate.

Tag0131 adds a per-worker control loop for stream fetch, exact-command
authority, execution and fleet barrier. Bounded polling and any uncertain
step retain the whole graph; local completion is not fleet completion. A
120-worker simulation uses real encoded embedding records, the stream fetch
and the barrier, with fake execution and authority. It covers successful
two-step execution, rejected authority, failed reads, uncertain execution,
reported worker failure, partial release, queue failure and deadlines. A
non-loadable RV32IMF witness links the loop with real NoC transport and the
worker executor, but its authorization hook rejects every command and the
service never calls it. Its primary and dispatch sections use 54,652 and
8,164 bytes respectively. Normal and witness builds pass; their driver
SHA-256 values are
`9046b4e81acb393102d79c6c4c1b533819cde9f1b0b2e579393fff7caa5e947c`
and `8d40af3f685cb64b584da5841cc8faa86cfb7c6f46b28d4b677f6b596e19d362`.
The kernel must still authorize and protect the exact stream, bind fresh
epochs, update dynamic fields efficiently, audit fleet completion and report
faults. Nothing here establishes correctness or speed on Pioneer.

Tag0132 adds a separate metadata-only stream recorder. It clones the checked
model authority into an isolated planning candidate, runs the existing full
decoder sequence, binds each program to all 120 cores, and emits encoded
records to a write/readback/seal interface. The candidate is speculative and
must not be promoted to live state without a full physical audit. A synthetic
full-shape model test produces 548 steps for two positions and covers all nine
invocation kinds, forged worker IDs, failed writes and failed begin/seal. It
uses fake storage and performs no inference. The test caught a real stream
format bug: RMS stores its core field at a different offset; validation now
uses each invocation's declared offset. A separate RV64 kernel-shaped planner
compile reports 3,488 bytes as its largest single frame, not a call-chain
bound. Storage ownership, sealing, dynamic updates, full stack audit and the
device authorization hook remain open; the recorder is not linked to either
driver. Normal and non-loadable tag0132 drivers build successfully, with
SHA-256 values
`b082707b8dafdfc3e2e76bd2b99349d7d02a6bd4a7180114ee54ff71448aa1b4`
and `3ffaf3a86e85d45aaa3a067f4d9f9ffc2a0d8e410c89b1e9ca2a65c9db60c313`.
No new hardware measurement exists.

Tag0133 adds a non-loadable private bank-page sink. It reconstructs workspace
bounds from the already-validated live manifest, validates the stream plan,
claims 120 disjoint uninitialized ranges in the bank owner, and buffers two
records per page. The existing page transfer writes and reads back each full
page; an odd final record is zero-padded. Generic bank access cannot enter a
claimed range, the owner cannot write it after sealing, and an uncertain
transfer quarantines the bank owner. Tests exercise the actual bank resolver
and transfer using simulated hardware, including partial/failed transfer,
overlap, occupied pages, incorrect ownership and sealing. The normal seven-bank
control tests and both Haiku builds pass. The adapter is compile-only and no
recorder is connected to it. Other mutation paths, ownership across the
entire graph, fresh epochs, efficient token updates, completion audit and
hardware qualification still need work. Normal and witness driver SHA-256:
`761d8c9458d7f8d80a2ccfbde53987129edbb76ff203f0d9ebc659cf08152108`
and `b717dfff0fee41c63f7fc6861e483a47ff0edadccd85e4c1fe157e832aabf1a4`.

Tag0134 composes the real model-bound recorder, workspace validation and
private page-transfer sink in the non-loadable driver witness. A synthetic
548-step/120-core test reaches the real bank/store implementation against
simulated hardware and checks first and last records on every core; prompt-only
planning produces 545 steps. Public bank/span and legacy uploads and old
Qwen35 dataflow actions are gated once the claim exists. The actual bank
control test covers denied outside-lease uploads. Other diagnostic and cleanup
paths still require an ownership audit. The combined build's conservative
recorder stack envelope is `17408/18432` bytes including a 2,048-byte
allowance, without a future ioctl caller; the witness's normal dataflow envelope
is `18160/18432`. There is no public graph entry, retained session lifecycle,
device authority, final fleet audit or physical qualification. The current
32,880 page writes per token also make fixed-record reuse essential. Normal
and non-loadable driver SHA-256 values are
`8966cc4906c61d36dfc8c76fec02c1917f034a190bbaffba0426d41b93717dc5`
and `a41ba66116553b520bc08ca37d152faad379e5687f9142b422eb582b6aae8514`.

Tag0135 prototypes fixed-record reuse. The worker fetches and checks a sealed
template, patches token/embedding, position and recurrent ping-pong fields in
local staging, then publishes the command. Synthetic full-shape tests compare
every core and operation against freshly generated authorized records for
positions 1 and 2 and an embedding-shard change; typed-builder comparisons
cover the last context position and last vocabulary token. Failed patches do
not publish command magic. The non-loadable RV32IMF worker witness links the
dynamic fetch but its graph authorization hook denies execution. Its primary
and dispatch code use 54,652 and 9,996 bytes.

The template epoch is now separate from per-run barrier epochs and command
sequence ranges. RMS and argmax receipts also require fresh sequences; an
unbound ticket allocator prototype issues non-overlapping ranges and rejects
exhaustion. Neither tickets nor the trusted dynamic run context are connected
to an owned live session, and fleet completion, failure retention, clean
release, mutation-path audit and hardware qualification remain incomplete.
The normal and non-loadable tag0135 driver SHA-256 values are
`90ef29e142c91a321b32d48dd2a99ae464345969ccb5c1bc3f2dce9dbe752d67`
and `93fd0da9854f76674f12980c0d26288458e1d8701dea0057daf3257e724ffe27`.

Tag0136 adds a 512-byte graph-run descriptor in each worker's saved L1. A
non-loadable resident worker recognizes the graph marker and enters the
graph loop with a checked local descriptor copy. The host publisher checks
all workers, stages and reads back all 120 descriptors and markers, then
issues triggers; partial publication is retained as a graph fault. Simulated
tests cover malformed descriptors, failed readback, partial triggers and
idle-only descriptor writes. The graph authorization hook still denies all
commands and no live session invokes the publisher. The worker's conservative
stack envelope is `7824/8192` bytes including a 1,024-byte helper allowance;
it is not a whole-program proof. The recorder envelope is `17424/18432` with
a 2,048-byte allowance, excluding a real ioctl caller. Run ownership, trusted
ticket/context binding, completion/failure audits, cleanup, the remaining
mutation paths and hardware qualification remain open. Normal and non-loadable
tag0136 driver SHA-256 values are
`7e89661ffae9792945a07b4583a2de876e588e0653ec084d2e1666d3e15e2951`
and `7984c3bd895bf9341289537ed2d1f6128a73a1ad479e55b74df860fca64fcf03`.

Tag0137 fixes a repeated-run readiness check: a fully acknowledged worker may
have a nonzero command sequence, so requiring the startup mailbox's zero
sequences rejected a ready worker after its first command. The new check
requires an idle mailbox matching a stable ready snapshot, and rejects stale
snapshots, shutdown and unexpected reserved fields. This is a code-level fix;
it does not establish the cause of tag0120's embedding failure.

A non-loadable graph completion prototype now waits for all 120 terminal
workers, audits their descriptors, final commands, runtime and NoC state, and
checks a stable argmax for decode before acknowledging any worker. It retains
the graph on incomplete, inconsistent or partially acknowledged results.
Simulated decode and prompt tests cover success and fault cases. The actual
driver's ownership gate still rejects every graph, and completion does not
commit model state. A real session must establish immutable model and ticket
ownership, connect authorization and completion, commit model state exactly
once, and implement safe cleanup before hardware use. The normal and
non-loadable Haiku/RISC-V builds and the resident-bank regressions pass. Their
driver SHA-256 values are
`d11e3806d24913a1b248d612b0b06dd78413b3f324009a342464c1b83f31c9ea`
and `4d5bddfc3b5f5e576c00ee585a24c31acfbd8af67da0af184271d34cdca52dbc`.
The non-loadable build's reported conservative kernel stack is `18160/18432`;
the existing recorder and worker envelopes still exclude a real caller and
whole-program proof respectively. This work has not run on the card and
provides no throughput measurement.

The next offline component replays the graph's authority transitions into a
private candidate without regenerating the 120 per-core records. Simulated
prompt and decode tests compare the candidate with the full recorder for two
successive positions and verify that the original authority remains unchanged.
The standalone Haiku/RISC-V kernel compile passes; its largest individual
frame is 3,536 bytes, not a call-chain stack bound. This component is not
connected to the driver or allowed to promote state, and does not prove device
execution or measure decode speed.

Tag0138 makes one sealed 548-record decode template usable for prompt tokens:
the descriptor carries a 545-step prompt ticket or a 548-step decode ticket,
and each device worker executes exactly that many records. This avoids a
second protected stream claim and upload. Full-shape simulated recording
compares all 120 cores' first 545 records against independently recorded
prompt programs at positions zero and one, including a dynamic token patch;
the fleet simulator also checks prefix termination and count bounds. Before
staging any worker, publication now requires the ownership callback to bind
the sealed stream, model, token, ticket and fixed activation slot. The real
callback still denies all publication; recording that fixed slot in the live
session and establishing the immutable ownership proof remain necessary.

The target test suite and normal and non-loadable Haiku/RISC-V builds pass.
The normal and non-loadable driver SHA-256 values are
`5996e2b386eea9c8df5660830186458cc2ab98e17e57ed6f76468126b03640c6`
and `f56bd0561a08005dd5e80a77bb98fc0ffe3dcc812879f4af6c316aa431f71ae6`.
The non-loadable kernel stack estimate is `18160/18432`, and the worker
envelope remains `7824/8192` with a 1,024-byte allowance, not a whole-program
proof. This change is not hardware-qualified and gives no throughput result.

Tag0139 adds a read-only sealed-stream identity proof. The recording witness
retains its template slot and audited routes; the sink compares the complete
plan against its recorded copy, and the bank ledger checks the exact owner and
120 claimed ranges, sealing, current baseline and quarantine state. Simulated
tests reject altered ranges, changed stream bindings, a different owner, a
drifting baseline and quarantine. This proves only stream identity: the
future session must separately prove service safety, model identity, fresh
ticket ownership and model-state commit. In particular, the existing general
`Unsafe()` check treats an installed service as unsafe and cannot by itself
authorize a resident graph. The publication callback still denies all runs.
The target suite and 27B shared-bank regression pass, as do normal and
non-loadable Haiku/RISC-V builds. Driver SHA-256 values:
`305bed311286cb667932385e755129f7dfe08be450779d08a11d20fc71d21236`
and `55d17dccbe446ac1adea65ff7738933b5dc241463266552a3ddb7df385db841c`.
No card run or speed measurement has been made.

Tag0140 adds a graph phase to the resident service in the non-loadable
dispatch build. It reserves the next worker-mailbox trigger, binds one
publisher, blocks normal work and close while the graph is in progress, and
adopts the new service sequence only after that publisher's completion has
been audited and the model-state commit callback succeeds. An inert preflight
may cancel with the same publisher; staged or uncertain graphs retain a fault
and cannot use the old projection-recovery or close paths. The simulated test
exercises consecutive prompt/decode graphs, duplicate commit, wrong-publisher
cancellation, an unaudited result, partial staging and commit failure. The
real driver commit callback remains deny-all: there is no live candidate
promotion or complete graph-fault recovery yet. The service owner must retain
the publisher and all graph resources through the fault.

The graph lifecycle test, full target test suite and normal/non-loadable
Haiku/RISC-V builds pass. Normal and non-loadable driver SHA-256 values:
`e90017ffe37b80e4e8f3ffa20318aaa5c7a929cf114010958b069f7eabb305cc`
and `df9177d08b62e3989ba3b23edf41db799e3b8a4fbf92e9cb15802cc54b635788`.
The graph worker and recorder stack envelopes retain the previously documented
limitations. This is simulation and compilation only, with no decode result.

Tag0141 adds a session-lock-scoped model transaction for the queued graph.
It builds a private candidate from the current model, binds the exact token,
ticket, activation slot and publisher, and captures compact snapshots of all
mutable metadata for both original and candidate. Promotion swaps the live
authority pointer exactly once only after the matching publisher is audited
and both snapshots still match. The retired authority stays owned by the
session until references are ruled out. Static layout and routes are immutable
after binding and still require the separate sealed-stream/session proof.
The simulated service test connects this transaction through a prompt and a
decode step; other tests reject forged token layout, changed live or candidate
state, wrong publisher, missing audit and repeated commit. No tensor work is
performed by this host metadata transaction.

The real driver's publication and commit callbacks still deny execution: the
transaction, its candidate, ticket issuer and sealed recording are not yet
owned by an actual driver session, and device authorization and graph-fault
cleanup remain open. The target suite and normal/non-loadable Haiku builds
pass. Normal and non-loadable driver SHA-256 values:
`9207eb940020793ef91e0510f7fdb8051cde16aa5854003d3f2ca3d6ddd06eb1`
and `a2abbd831a7841ed3325e4af7f289d29e845c1ff020314c59e353a7d0cd6656c`.
The new model-planning stack envelope is `9472/18432`, including a 2,048-byte
helper allowance but excluding a real ioctl caller. No hardware or speed
result exists for this change.

Tag0142 composes the sealed stream, fresh ticket issuer, resident service,
publisher, all-core completion audit and model transaction into a synchronous
graph-session coordinator. One recording can be claimed by only one session,
preventing a second issuer from reusing its barrier epochs. The coordinator
returns output only after the state commit; uncertain publication or audit
retains the run, candidate and service fault. Simulated tests exercise two
successive prompt/decode runs, duplicate stream claims, failed preflight and
an audit fault. A non-loadable driver witness now connects this coordinator to
the real recording's bank proof and the PCI transport. Its controlled context
safety check permits only this ready/running dataflow service while preserving
the other `Unsafe()` checks; it also verifies the runtime owner, cold/reload
state and seven-bank model session. This code has not run on the card.

There is still no actual session allocation, public graph request or retained
object teardown, and the device's per-command authorization hook denies all
commands. Those must be implemented before a hardware trial. The target suite,
27B shared-bank regression and both Haiku builds pass. Normal and non-loadable
driver SHA-256 values:
`60f47279614f341405f471e35dcdf578d7cf0d16124676ab2eebc919447378cd`
and `d5d1959ceadfa18e2ca0577747334dd34ea2fd8eeae04e5c7057a962e4d9ca66`.
The coordinator stack envelope is `13552/18432`, including a 2,048-byte helper
allowance but excluding the future ioctl caller. No decode rate is available.

Tag0143 replaces the non-loadable worker's unconditional graph-command denial
with a local fetched-command consistency check. After the descriptor has been
validated and the sealed record fetched and patched, it checks the record's
core, step, structure and checksum, then compares the staged invocation with
the published L1 program before calling the typed Tensix worker. The check is
not model authorization: that depends on the host's validated recording,
disjoint sealed bank claim, private descriptor and session ownership. There is
still no live session allocation, public graph request, or fault-safe graph
teardown, and no card run has established the memory/route assumptions. The
dispatcher has moved from the test directory into the rewrite sources.

Simulated tests cover corrupt headers and payloads, altered program words,
wrong core/step, prompt bounds and all nine invocation families from a
dynamically patched recording. The target suite and both Haiku builds pass.
Normal and non-loadable driver SHA-256 values:
`ae683b12983e8fd759a0231f6216b6f85342fe72220dd76ede07352ea243f3d4`
and `48e65c1b0c8a52e92be259c8c997b3b85f01069174fe78d7d08a9f8737b43eb5`.
The worker witness has a `7792/8192` stack envelope including a 1,024-byte
helper allowance; it is not a whole-program proof. These checks add work per
command and have not been benchmarked.

Tag0144 adds a context-owned graph lifetime in the non-loadable driver. It
retains the recording and session, allocates each run and candidate, transfers
the candidate into the live model only on success, and retains uncertain runs
instead of freeing their resources. The context's ordinary unsafe check now
also catches that retained graph. Normal successful runs free their run object
and retired authority under the session lock. A simulated allocator/runner
test covers allocation failure, two promotions, retained fault and release
only after a simulated restoration proof. The real graph-restoration proof
still denies release, and graph-fault recovery without reboot is not complete.

The kernel lacks C++17 aligned delete, so 64-byte-aligned graph objects now use
a checked placement allocation with matching destruction; the ordinary model
authority keeps its existing new/delete convention. The allocator test, target
suite, shared 27B bank regression and Haiku builds pass. Normal and non-loadable
driver SHA-256 values:
`d35020cfd9200901d585f9f163e44a1d4ea3536273f301f931178819a966d2d6`
and `f56e29a6a6ddb5e29b580a247a2c95fec5f343f7207d4d5ec201f5e320eafa00`.
The recording and graph-run stack envelopes are `17552/18432` and
`13744/18432`, respectively, including 2,048-byte helper allowances and
excluding a real ioctl caller. Recording, binding and running this owner are
still compile witnesses, not a public generation path or hardware result.

Tag0145 connects the context-owned graph to the existing install and generation
requests in the non-loadable dispatch build. Install records a sealed decode
template for activation slot 0, starts the resident service and binds the
graph session. Generation uses only the graph runner: prompt tokens use the
545-step prefix, the last prompt token and decode tokens use 548 steps, and
there is no host tensor inference fallback. Prompt time includes the first
selected token; decode time covers the remaining output tokens, matching the
client's `(output_count-1)/decode_seconds` calculation. Recording is included
in model-load time. Requests for another activation slot are rejected.

Simulation covers token ordering, EOS, invalid output, separate timing, two
warm requests through the owned runner and retained audit failure. The target
suite and normal/non-loadable Haiku builds pass. Normal and non-loadable driver
SHA-256 values:
`813d44299bb77faeb02bc3d45f805afbe4d499fdd9456f87aeec5bfa22557582`
and `6d4d5c72f94fc90187df7889b4cf6022ef2dcc7b0632af991e42e746e1c149d7`.
The measured install and generation call-path envelopes are `16400/18432`
and `15872/18432`, respectively, each including a 2,048-byte helper allowance;
neither is a whole-program stack proof. The driver remains non-loadable pending
fault recovery, teardown review and physical qualification. No card run or
decode throughput exists for this path.

Tag0146 connects retained graph heap objects to the existing non-loadable
ASIC-reset recovery prototype. Their release is allowed only after the same
locked recovery ticket has proved reset, firmware readiness, all 120 cores and
NoCs quiet, host DMA idle, the temporary mapping closed and the old owner's
mapping disposal completed. The release is CPU-only and occurs before PCI
unreserve; a failed proof or release keeps the cold latch. Mapping disposal
now records completion separately from an attempted or partial disposal.
Simulated recovery tests exercise the graph-release ordering and refusal, and
the existing failure-injection suite keeps the owner/cold latch on earlier
failures. This is not yet an in-place recovery guarantee: the ASIC-reset and
firmware sequence is non-loadable and unqualified on Pioneer, ordinary graph
faults still lack a bounded no-reset teardown, and no hardware trial occurred.

The recovery tests, target suite and both Haiku builds pass. Normal and
non-loadable driver SHA-256 values:
`44817035ee8ff1728fbf5052c1711c288858727cbbd2aee9dbc70058fd8db93f`
and `48ed831cec7bf16e01ac42d9965d1539683e81c7d678307b8b8ee7f6aec0b3d3`.
The graph generation call-path envelope is `15920/18432` with a 2,048-byte
helper allowance, not a whole-program proof. No decode rate is available.

Offline recovery-guard work now defines a 48-byte proof requiring ASIC reset,
post-reset firmware readiness, restored PCI state and mappings, all 120 cores
held, idle NoC and host DMA, and released retained owners. The resident guard
requires a ticket tied to the fault epoch, so a concurrent fault denies
recovery. The extracted tests pass, as does the full Haiku/RISC-V target
build (`15712/18432` kernel-stack audit); recovery guard hash after its atomic
fault-state and module-path fixes:
`8b29c57ac8b47f1c6218dcdf31733cd736f63727ad0527daae3cd12e4fc906aa`.
An isolated Blackhole reset helper now encodes the exact three PCI config
writes used by Tenstorrent's KMD, rejects bus mastering or a stale reset marker,
and waits a bounded number of times for the marker to clear. Its fake-PCI
ASan/UBSan test passes with the reload-guard fixture. A prototype ioctl
connects it to the recovery sequence but is disabled by default. Complete
PCIe capability restoration, remaining firmware initialization, physical recovery,
and silicon validation remain open. A compiled PCI restoration helper
reestablishes the fixed active BAR and bridge layout after the reset marker
clears, while refusing bus mastering, an uncleared marker, unsafe interrupt
state, and unexpected identities. Simulated PCI tests exercise the real BAR
plan, dropped writes, and decoder ordering. It does not by itself restore all
PCI capabilities or establish firmware readiness. The currently loaded legacy guard
is `B_KEEP_LOADED` and cannot be upgraded in place. The completed clean boot
still loaded that legacy guard; after staging the new guard, another fresh
Haiku kernel boot through the NVMe/kexec path will be required to activate it.

The post-reset mapping now polls ARC scratch readiness with a bounded wait,
reads the fresh firmware telemetry table, and requires the pinned firmware
bundle and harvesting values before the fleet audit. Simulated tests cover a
delayed boot, timeout, ARC error, wrong firmware, interrupted wait, and TLB
restore failure. This confirms only the selected scratch and telemetry
contract; the queue state0 exchange is now wired to the disabled prototype,
while the complete recovery lifecycle still needs hardware qualification.

The post-reset audit checks both NoC banks on all 120 cores twice, with
explicit read failures and busy/outstanding transaction checks. A dedicated
mapping implementation validates PCI BARs, captures the TLB only after reset,
checks the fresh topology and each selected core's identity, and restores the
post-reset TLB value before releasing mappings. Simulated-MMIO fixtures cover
both networks, PCI/BAR rejection, partial map failure, wrong core identity,
and retained mappings on failed cleanup. The implementation is wired into the
default-disabled prototype but has not been exercised on the card. A single atomic
word publishes the guard's fault epoch and cold latch together; an injected
fault during latch clearing leaves the previous generation recoverable. These
checks do not qualify a physical reset.

The post-reset mapping backend now also checks both PCIe endpoints for pending
transactions and errors, and checks the pinned firmware's read/write HDMA
channel 0 enables and states in three stable samples. It requires the fleet
audit first and restores a TLB value captured after reset. Simulated MMIO tests
cover busy DMA, a changing DMA state, pending transactions at either PCIe end,
and restoration. This evidence is limited to the pinned channel-0 firmware
contract; the prototype connects it to owner release but remains disabled by
default and has not been tested on silicon.

The failed owner retains its cookie, PCI reservation, snapshots and
quarantined host buffers after the client exits. The recovery operation must
distinguish a final-freed owner from a still-live file descriptor and revoke
old generation access before retiring those resources. Host buffers must stay
wired until the reset, PCI pending-transaction and host-DMA idle proofs pass.
The PCI, mapping, DMA audit, guard, firmware and ownership steps now have a
single prototype recovery operation. The default driver refuses that
operation before any card access: complete PCIe capability restoration and
remaining firmware initialization still need implementation and the sequence
has not been hardware-qualified. An extracted test runs the real
operation body against simulated hardware and injects a failure at every stage;
a separate test verifies the default gate performs no hardware action. A
separate compile-only build includes the prototype but cannot load as a driver.
Failed recovery attempts remain cold and are not yet resumable.

The prototype now captures the endpoint PCIe maximum payload and read-request
settings twice before reset and restores those configuration-space fields
afterward with bus mastering disabled. Simulated tests cover malformed or
cyclic capability lists, invalid sizes, dropped writes, and recovery refusal.
This does not yet restore the device-internal DBI payload shadow or the rest
of PCI capability state. Tenstorrent's Blackhole driver saves and restores its
internal payload value and reinitializes hardware after reset; see its
[Blackhole implementation](https://github.com/tenstorrent/tt-kmd/blob/main/blackhole.c)
and [reset path](https://github.com/tenstorrent/tt-kmd/blob/main/chardev.c).
The new path is included only in the disabled prototype and is not qualified
on the card.

Dedicated candidate tag0121 now records the retained owner's final file
descriptor free while holding the driver lock. A read-only status ioctl
reports the owner-lifetime prerequisites only when the exact driver tag and
generation match; it refuses the lifetime condition with extra open
descriptors, a live owner, or a quiesced driver. Extracted real close/status
fixtures and the target build pass. This status does not initiate a reset,
release any owner or host buffer, or grant hardware recovery. Tag0121 is not
installed; its historical default driver SHA-256 is
`35b04d1f2b2f4654e615a6b343bda8dcbb443c4455eb6178f42c6e73cb29906a`
and its measured stack bound is `15712/18432` bytes. Stable55 is now loaded
and idle after the authorized cold recovery.

The recovery guard export now uses a name beneath the existing reload-guard
image path. Haiku's module resolver stops at the first regular file, so the
previous distinct path would not have found the shared pinned image. The
module fixture verifies both names resolve through the same image path.

A post-audit PCI teardown restores the original fixed idle BAR and bridge
state without calling the pre-reset mapping cleanup, which could restore stale
TLB contents. Simulated PCI tests exercise invalid snapshots and dropped
writes. The teardown is connected to the default-disabled recovery prototype
and is not qualified on the board.

Tag0121 also contains an in-kernel retirement method for the dedicated
dataflow session's mapped areas and host buffers. It requires the reset,
firmware, PCI, core, NoC and DMA evidence with exactly one retained owner,
rejects duplicate area IDs, and releases host buffers only after other mapped
areas. On a deletion failure it retains the remaining areas and rejects a
repeat attempt. Simulated OS tests cover invalid proof, duplicate IDs, release
order and partial failure. The prototype ioctl calls it only after its other
checks; the ioctl is disabled by default and has not run on the Pioneer. No
retained owner or buffer has yet been freed by it.

No valid output, two warm runs, clean unload, or decode-rate measurement has
been established; 100 tokens/s remains unmet. The two-warm benchmark and
assistant integration stay gated until the rewrite and physical recovery path
are complete. See
[`tag0117 RUN`](benchmarks/qwen35-dataflow-tag0117-20261121/RUN.md),
[`tag0118 BUILD`](benchmarks/qwen35-dataflow-tag0118-20261121/BUILD.md),
[`tag0118 RUN`](benchmarks/qwen35-dataflow-tag0118-20261121/RUN.md),
[`tag0119 BUILD`](benchmarks/qwen35-dataflow-tag0119-20261121/BUILD.md),
[`tag0119 RUN`](benchmarks/qwen35-dataflow-tag0119-20261121/RUN.md), and
[`tag0120 BUILD`](benchmarks/qwen35-dataflow-tag0120-20261121/BUILD.md) /
[`RUN`](benchmarks/qwen35-dataflow-tag0120-20261121/RUN.md).
Tag0109 passed guarded preflight and uploaded all
`2,740,498,432` resident bytes. Authentication took `100.467732` s, prompt
tokenization `13.243073` s, and model load/upload `334.616263` s. Generation
ioctl `0xAF56` returned `EINVAL`; the client diagnostic printed the request
fields, but no prompt processing, valid output, decode timing, or tokens/s was
produced. Offline inspection found the cause: `ProbeControl` routed Qwen35
operations only through `RESIDUAL`, omitting the FFN-through-generation ioctl
range. The generation command never reached its validation handler. Unload
also failed at stage9/core0, resume phase3, with resume detail2
(`DataflowServiceResumeIdleProofFailed`). The client exited; the guarded
wrapper retained the exclusive lock and stable-driver backup while the
candidate reported generation3 `cold1 active_owner1`. The guarded recovery
helper restored stable driver55 at generation2; the lock is absent, and
postflight confirmed both model sizes, 64 CPUs, and full RAM. Run details and
raw evidence are in
[`benchmarks/qwen35-dataflow-tag0109-20261121/RUN.md`](benchmarks/qwen35-dataflow-tag0109-20261121/RUN.md).

Tag0110 routes the complete ioctl range, adds compile-time range checks,
reports returned request fields and precise restore subchecks, skips the
running-idle proof for the fully restored reset-held root, and retries
recoverable close failures while the owner retains its snapshots. Its full
offline variant-60 build passes; owner and PCI-memory ASan/UBSan fixtures and
the RV32IMF compile pass. The guarded hardware run uploaded the full model,
then failed at the first prompt token in the embedding operation
(`position0`, `DataflowDecoderEmbeddingRunFailed`). No valid output or decode
rate was produced; close failed the core0 stop audit. Recovery restored stable
driver55 generation2 on Haiku, cleared the lock, and confirmed both model
sizes intact. Continue the rewrite offline before another benchmark. Run and
recovery evidence are in
[`benchmarks/qwen35-dataflow-tag0110-20261121/RUN.md`](benchmarks/qwen35-dataflow-tag0110-20261121/RUN.md).
Tag0110 build details are in
[`benchmarks/qwen35-dataflow-tag0110-20261121/BUILD.md`](benchmarks/qwen35-dataflow-tag0110-20261121/BUILD.md).

Tag0111 added worker-level embedding failure receipts to QUERY/RECOVER,
abortable pending embeddings after the all-core audit, and same-owner recovery
before service close. It built and passed its focused offline tests, but its
guarded hardware trial panicked in generation. Offline stack-usage evidence
showed a 194800-byte FFN frame and a 75808-byte projection-builder frame,
among several others larger than the whole 20 KiB kernel stack. The card was
recovered to stable55 generation2 idle and the 4B/27B model files remain
intact. The trial had no valid output or decode-rate result; see
[`benchmarks/qwen35-dataflow-tag0111-20261121/RUN.md`](benchmarks/qwen35-dataflow-tag0111-20261121/RUN.md).

Tag0112 reuses a heap-owned projection descriptor across the layer sequences,
keeps the 120-core schedule in the heap-owned authority, and builds directly
into the supplied descriptor without a large temporary copy. The offline
variant-60 driver/client/service build passes. The builder checks the measured
kernel stack chain and rejects any Qwen35 frame over 8192 bytes; the
conservative chain is 15696 bytes against an 18432-byte budget. Seven focused
ASan/UBSan tests pass, and the RV32IMF compile has no A atomics or unresolved
runtime helpers. Tag0112's hardware run uploaded the model, then failed during
the first prompt embedding: core0 reported worker state4, reader failure1,
phase5. The lower-level cause was not exposed by that receipt. QUERY/RECOVER
returned pending and service close failed its core0 stop audit; a cold recovery
restored stable55 generation2 and preserved both model files. There is no valid
output or decode rate. Build details are in
[`benchmarks/qwen35-dataflow-tag0112-20261121/BUILD.md`](benchmarks/qwen35-dataflow-tag0112-20261121/BUILD.md); run details are in
[`benchmarks/qwen35-dataflow-tag0112-20261121/RUN.md`](benchmarks/qwen35-dataflow-tag0112-20261121/RUN.md).

Tag0113 added worker-level embedding failure codes and recovery audit
stage/core reporting while preserving the fixed worker mailbox and ioctl
request sizes. It reproduced the first prompt embedding failure on core0:
failure7 (`EmbeddingWeightRead`), phase5. The all-core runtime audit failed at
stage6/core0, QUERY/RECOVER remained pending, and CLOSE failed at the core0
stop audit. The guarded wrapper retained the lock and backup when the driver
reported `cold1 active_owner1`. Its run record has the distinct authentication,
vocabulary, model-load, and failed-prompt timings; decode was not reached.
See [`tag0113 RUN`](benchmarks/qwen35-dataflow-tag0113-20261121/RUN.md).

Tag0114 is the hardware-tested recovery-diagnostic checkpoint. It preserved
the fixed 64-byte mailbox and ioctl request size, and added the subcheck
detail. Its failed card run and timings are in
[`benchmarks/qwen35-dataflow-tag0114-20261121/RUN.md`](benchmarks/qwen35-dataflow-tag0114-20261121/RUN.md).
Tag0115 adds the bounded read-only NoC drain wait for failure7 before
repeating the strict audit. The full variant-60 build, focused recovery
ASan/UBSan test, RV32IMF compile, and `15456/18432` stack bound pass. Its
hardware result identified a persistently busy NoC0 queue0 status; see
[`tag0115 RUN`](benchmarks/qwen35-dataflow-tag0115-20261121/RUN.md). Driver SHA-256 is
`52a4a16ceb170767089edac960925aac0fa549160f47cfd949ba657f25e21885`; client
SHA-256 is `80d28f4d75a48612773b07339010308ced09e8c8debf8e7708c35b85f7908da5`.
The card is currently stable55 generation2 after the guarded post-cycle
restore. See [`benchmarks/qwen35-dataflow-tag0115-20261121/BUILD.md`](benchmarks/qwen35-dataflow-tag0115-20261121/BUILD.md).

Tag0116 records the exact NoC transfer stage, failing index, and raw status
value for an embedding read failure using two existing mailbox reserved words.
It keeps mailbox and ioctl sizes unchanged and retains the strict recovery
audit. The full build, RV32IMF compile, and ASan/UBSan fixtures pass; the
conservative stack bound is `15712/18432`. Driver SHA-256 is
`2acf08ecf6578adcd3529c65259489eb92b4ceca5ffdcb78f6e75f1f0034e710` and
client SHA-256 is `52097a6efb88e89181b96a7476a291fb8afb1d7c828cc9bbf03c1c401c857106`.
It has not been installed on the card. Details are in
[`benchmarks/qwen35-dataflow-tag0116-20261121/BUILD.md`](benchmarks/qwen35-dataflow-tag0116-20261121/BUILD.md).

Tag0117 adds a guarded one-run client option that requests two tokens and
skips the second generation. This lets the rewrite validate a full prompt and
one decode step without running the throughput test. The variant-60 build,
target compile, sanitizer fixtures, and wrapper syntax checks pass. Driver
SHA-256 is `e5387ede717a52354f64fe8cb41ca73bf9a9cc1bc5ab86de0155dca6ec59283c`;
client SHA-256 is `7faaabe33f14399c717b91efc1f690c7defbb7a1d3b74f981d91ced47510276f`.
The one-run card diagnostic failed in the first prompt embedding. It preserved
the expected completion counter (`0x00029067`) beside the observed value
(`0x00029066`) and was recovered to stable55 generation2. See
[`benchmarks/qwen35-dataflow-tag0117-20261121/BUILD.md`](benchmarks/qwen35-dataflow-tag0117-20261121/BUILD.md).

## Progress

- 2026-11-21 (tag0115, bounded read recovery): Added a wait that reads only
  the four resident NoC initiator command registers and 32 queue-status
  registers, and only for worker failure7 (`EmbeddingWeightRead`). A stuck
  status returns a register-index detail without modifying hardware state; a
  quiet status still must pass the existing runtime audit. The fixed mailbox
  and request sizes are unchanged. The recovery ASan/UBSan test, RV32IMF
  compile, complete build, and `15456/18432` conservative stack audit pass.
  Driver SHA-256 is
  `52a4a16ceb170767089edac960925aac0fa549160f47cfd949ba657f25e21885`.
  Hardware trial timed out on NoC0 queue0 and required guarded post-cycle
  restoration to stable55 generation2. Details are in
  `benchmarks/qwen35-dataflow-tag0115-20261121/BUILD.md`.

- 2026-11-21 (tag0115, hardware result): Authentication took `99.897654` s,
  vocabulary/tokenization `13.042067` s, model load `330.400460` s, and the
  failed prompt operation `0.611537` s. Core0 reported embedding weight read
  failure7; the bounded recovery scan timed out on NoC0 queue0 (index4/detail
  `260`), with no output or decode time. The wrapper retained the cold
  candidate, stable backup, and lock. The guarded post-cycle helper restored
  stable55 generation2 and cleared the lock. See
  `benchmarks/qwen35-dataflow-tag0115-20261121/RUN.md`.

- 2026-11-21 (tag0116, failure-detail rewrite): Added exact NoC transfer
  stages and captured register values to the existing failed-embedding receipt.
  The host packs stage/index into its existing recovery detail and reports the
  raw value from the existing request result word. The mailbox remains 64
  bytes, the ioctl request size is unchanged, and the recovery path still only
  waits and audits; it does not clear commands or reset cores. Full build,
  target role compile, and recovery/embedding/owner/service-owner ASan/UBSan
  fixtures pass. Stack use is `15712/18432`. The candidate remains offline;
  Haiku is stable55 generation2 and idle. See
  `benchmarks/qwen35-dataflow-tag0116-20261121/BUILD.md`.

- 2026-11-21 (tag0117, single-run diagnostic): Added a client mode that
  validates one full prompt and a two-token output, skipping the second run.
  It loaded the full model and failed the first embedding NoC read at
  counter0/index36 (`observed=0x00029066`). No token or decode rate was
  produced. Recovery restored stable55 generation2 after the accidental
  power reset; the lock was cleared and both model files remain intact. See
  `benchmarks/qwen35-dataflow-tag0117-20261121/RUN.md`.

- 2026-11-21 (tag0118, expected-counter diagnostic): Captures the expected
  completion counter beside the observed value, carrying it through mailbox
  reserved word3 and a read-only `QUERY_EXPECTED` action. Fixed mailbox and
  ioctl sizes remain unchanged; dataflow ABI is 4. Full build, focused
  sanitizer tests, RV32IMF role compile, and `15712/18432` stack audit pass.
  The guarded diagnostic failed with observed counter0 `0x00029066` versus
  expected `0x00029067`; recovery restored stable55 generation2 and cleared
  the lock. See `benchmarks/qwen35-dataflow-tag0118-20261121/BUILD.md` and
  `benchmarks/qwen35-dataflow-tag0118-20261121/RUN.md`.

- 2026-11-21 (tag0118, hardware result and recovery): Authentication took
  `68.186682` s, prompt tokenization `13.766015` s, full model load
  `334.004328` s, and failed prompt processing `0.615329` s. The first core0
  embedding NoC read timed out with counter0/index36 observed at `0x00029066`
  and expected `0x00029067`; output and decode time are zero. QUERY/RECOVER
  reported audit stage6/core0/detail1508 and CLOSE failed the core0 stop
  audit. The cold-latched candidate was quiesced after a fresh Haiku boot;
  guarded recovery restored stable55 generation2, removed the lock, and
  verified both model files. No valid output exists. Details and raw evidence
  are in `benchmarks/qwen35-dataflow-tag0118-20261121/RUN.md`.

- 2026-11-21 (tag0119, read-only NoC failure receipt): Captures an 8-slot
  completion-counter match mask, four-initiator busy mask, and 32-slot
  outstanding transaction-ID mask in the fixed 64-byte mailbox; a read-only
  `QUERY_NOC` returns it through the existing 36-byte ioctl request. Also corrects receipt cleanup to clear
  only the six reserved words, preserving `logicalCore`. Full variant-60
  driver/service/client build passes at `15712/18432` stack bytes. Service
  owner, owner, embedding-worker ASan/UBSan, and runtime-recovery tests pass.
  The one-run diagnostic is recorded in its run file: the response counter
  timed out and the candidate cold-latched. Guarded recovery remains pending
  because the Pioneer has not answered SSH since the reboot. See
  `benchmarks/qwen35-dataflow-tag0119-20261121/BUILD.md`.

- 2026-11-21 (tag0114, hardware result): Authentication took `99.340053` s,
  vocabulary load and prompt tokenization `13.168584` s, full model load
  `329.758232` s, and the failed prompt operation `0.609034` s. Core0 failed
  embedding weight read (failure7, phase5); no valid output or decode rate was
  produced. QUERY/RECOVER stopped at stage6/detail11 (resident NoC idle), and
  CLOSE failed the core0 stop audit. The accidental power reset left the
  Haiku candidate at generation3 `cold1 active_owner1`. The authorized host
  reboot reached pinned Linux for the SD-free recovery handoff. See
  `benchmarks/qwen35-dataflow-tag0114-20261121/RUN.md`.

- 2026-11-21 (tag0114, recovery subcheck diagnostic): Split the all-core
  runtime-stability predicate into named failure details and returned the
  failing subcheck in unused low bits of the existing owner diagnostic. The
  fixed 64-byte worker mailbox and ioctl request size did not change, and no
  safety predicate was relaxed. Focused ASan/UBSan owner and service-owner
  tests pass, as does the RV32IMF compile. The full variant-60 driver/client/
  service build passes at 15456/18432 conservative stack bytes. Driver
  SHA-256 is `ea4fa51d250c143bd5144156aa6aba71f43e11c9f1c89ece41280ba7a08c3964`;
  client SHA-256 is `80d28f4d75a48612773b07339010308ced09e8c8debf8e7708c35b85f7908da5`.
  It is not installed or hardware-tested yet. Stable55 is idle at generation2
  after the guarded tag0113 post-boot restore; the lock is cleared and the
  stable backup matches. Details are in
  `benchmarks/qwen35-dataflow-tag0114-20261121/BUILD.md`.

- 2026-11-21 (tag0113, first hardware failure): Authentication took
  `98.782252` s, vocabulary and prompt tokenization `14.065504` s, and model
  load `330.909273` s for 2740498432 resident bytes. Prompt embedding failed
  after `0.612365` s on core0 with `EmbeddingWeightRead` failure7, phase5.
  No token or decode time was produced. QUERY/RECOVER failed at runtime audit
  stage6/core0; close failed the core0 stop audit. The wrapper retained tag0113,
  its lock, and the stable55 backup at `cold1 active_owner1`. The recovery
  details and hashes are in
  `benchmarks/qwen35-dataflow-tag0113-20261121/RUN.md`.

- 2026-11-21 (tag0113, failure and recovery diagnostics): Added distinct
  embedding worker failure codes and recovery-audit stage/core receipts while
  preserving the fixed worker mailbox and request sizes. The full variant-60
  driver/client/service build, RV32IMF compile, and focused ASan/UBSan owner,
  service-owner, and embedding-worker tests pass. The conservative stack bound
  is 15456/18432 bytes, with the generation sequence inlined into the measured
  ioctl frame. Driver SHA-256 is
  `e2f7d4bb865cab020c6e52cb411eb99b15ec204b1faa7b1c683496493a0d42cf`; client
  SHA-256 is
  `152c5136d707b899e139ed674d3cfb43c85f74f9058c8773795ed6becbbf94e3`. No
  tag0113 hardware result yet. See
  `benchmarks/qwen35-dataflow-tag0113-20261121/BUILD.md`.

- 2026-11-21 (tag0112, offline stack rewrite): Moved the reusable projection
  descriptor to session-owned heap storage, placed the core schedule scratch
  in the heap-owned projection authority, and made the builder fill the
  supplied descriptor instead of stacking and copying a second 64 KiB object.
  Seven focused ASan/UBSan tests pass, as does the RV32IMF compile without A
  atomics or runtime helpers. The full variant-60 driver/client/service build
  passes; its stack audit reports a conservative 15696-byte chain against the
  18432-byte budget, with no Qwen35 frame above 8192 bytes. Tag0112 driver
  SHA-256 is `b2f3a6be660a07a5c76b363b7ab116ba81b68095126e221c5a741f972a37f664`;
  the client remains `a043d2c1ba96ed28133bbf46ced63e6e1b9e70811d0ce5fedac764c3011419ae`.
  The guarded hardware run then loaded 2740498432 packed bytes in
  `328.264191` s after `98.363993` s authentication and `13.123478` s
  tokenization. The first prompt embedding failed: result31/stage4, worker
  core0 state4/reader1/phase5, partial failed-prompt time `0.612929` s,
  output0, decode time0. QUERY/RECOVER returned pending; close failed the
  core0 stop audit and the wrapper retained its lock and stable backup. The
  authorized cold recovery restored stable55 generation2, cleared the lock,
  and verified the 4B/27B files and 64-CPU/full-RAM profile. No valid output,
  completed prompt time, decode time, or tokens/s exists; the 100 tokens/s
  target remains unmet. See `benchmarks/qwen35-dataflow-tag0112-20261121/RUN.md`.
- 2026-11-21 (tag0111, hardware failure): The candidate installed after a
  clean idle preflight, then Haiku panicked during the generation ioctl. The
  compiler stack report exposed frames of 194800 bytes (FFN) and 75808 bytes
  (projection builder), exceeding Haiku's 20 KiB kernel stack. After reboot
  and the pinned SD-free handoff, recovery restored stable driver55 generation2
  idle and verified the 4B/27B file sizes. Authentication was `99.830468` s,
  tokenization `13.752066` s; an upload-progress sample reached 2657021952 of
  2740498432 payload bytes. Damaged logs prevent a completed model-load time;
  no valid output or decode rate exists. See
  `benchmarks/qwen35-dataflow-tag0111-20261121/RUN.md`.
- 2026-11-21 (tag0111, offline rewrite): Added worker-level embedding failure
  receipts to QUERY/RECOVER, made a pending embedding safely abortable after
  the all-core recovery audit, and moved recovery into the same open service
  ownership window before CLOSE. The complete offline build and focused
  ASan/UBSan tests passed. Driver SHA-256 was
  `34b8680b70b9664176492832be457a26bc82263efaf2be39a233f3e1bad29bd4`; the
  client SHA-256 remains
  `a043d2c1ba96ed28133bbf46ced63e6e1b9e70811d0ce5fedac764c3011419ae`.
- 2026-11-21 (tag0110): The tag0109 `EINVAL` was traced to a missing outer
  ioctl route for operations after `RESIDUAL`. `ProbeControl` now routes the
  contiguous rewrite range through generation. Added compile-time range
  assertions, returned request diagnostics, detailed restored-core idle
  subchecks, held-root restore proof handling, and bounded close retry after a
  resume failure. The complete offline driver/client build passes; owner and
  PCI-memory ASan/UBSan tests and the RV32IMF compile pass. Driver SHA-256 is
  `a9b79420fd351bfb7cbcdda2e70565455973a80a154ca54ba985b1d714f3bd5d`, and
  client SHA-256 is
  `b90f94175aa8a847f360b9ac2a118596d1cd092d37e475ea7043f0281a9d43fe`.
  Tag0110 uploaded the full model in `326.685735` s after `99.320494` s
  authentication and `12.779983` s tokenization. Generation failed on prompt
  position0 during embedding (`stage=4`); `0.609649` s is partial failed
  prompt time. No output, completed prompt timing, decode time, or tokens/s
  exists. Close failed the core0 stop audit. The recovery helper restored
  stable55 generation2 after the authorized power cycle and pinned SD-free
  handoff; postflight confirmed 64 CPUs, full RAM, cleared lock, and both
  model sizes. Continue offline rewrite before another hardware run. See
  `benchmarks/qwen35-dataflow-tag0110-20261121/RUN.md`.
- 2026-11-21 (tag0109): Added structured generation-ioctl rejection details
  and split fleet-resume diagnostics, plus a bounded 10,000-spin settle window
  before restored-core idle checks. The all-core Tensix rewrite still has no
  CPU inference path. The full offline variant-60 driver/client build passes;
  owner and PCI-memory ASan/UBSan fixtures pass; the RV32IMF role compile and
  both guarded-script syntax checks pass. Driver SHA-256 is
  `b87123aab5ff32e7080f14addf7e8e8a945c100e6380032eb52745e6a0387f84`, and
  client SHA-256 is
  `d55bed03a653529c78383c04d19584def654fda83d874257e06ab48e406be4a0`.
  Tag0109 silicon evidence is now recorded. It still has not passed generation
  or clean unload. See
  `benchmarks/qwen35-dataflow-tag0109-20261121/BUILD.md`.
- 2026-11-21: Added the standalone resident-dataflow benchmark client and
  builder. It authenticates the pinned GGUF, uploads the packed model, binds
  its manifest and graph workspace, installs the 120-core resident service,
  requests two repeatable greedy generations, reports model-load, prompt, and
  decode timings separately, checks the known `11751,13` output prefix, and
  explicitly closes the service and seven-bank session. Variant 60 now enables
  the required span uploader under its fixed build tag without enabling the
  legacy Work path. The Haiku RV64 client and variant-60 driver build offline;
  driver SHA-256 is
  `0f9e9b04ebcd66509f05da5053f47bd21c323122fd9e41db9ce5934e532cae7a`, client
  SHA-256 is
  `b2f45646e69e4ae7c83bff3f0572ed60c4ea97d822bebfda158f4456f1a49c08`, and
  service text SHA-256 remains
  `2e0e144040f9c29f9679d5300ff923847c75216b3bf0e577366be4e929e5f8c8`.
  Read-only Haiku preflight found no 27B diagnostic process and reported stable
  driver55 tag `2026102100010012`, generation14, `quiesced0 cold0
  active_owner0 open_count1 guard1`. No model inference has run yet. Build and
  preflight evidence is in
  `benchmarks/qwen35-dataflow-tag0102-20261121/BUILD.md`.
- 2026-11-21: Added the request-level greedy generation ioctl at `0x8847`.
  It accepts prompt token IDs, skips unused vocabulary projection for prompt
  positions before the last, returns generated token IDs, stops at an optional
  EOS token, and enforces the model context bound. The model ABI is now 5. The
  response separates prompt time (through selection of the first output
  token) from decode time (subsequent generated tokens), so decode throughput
  is computed from `output_count - 1` over `decode_time_us`. ASan/UBSan checks
  cover prompt head skipping, bounded positions, EOS, and timing fields; the
  RV32IMF target compile and offline variant-60/default-control build pass at
  tag `2026112100010102`. Driver SHA-256 is
  `fea103ea9e5290da1742c2efe3585564eddf5dd627a95b54f904a7ab53582b87`; service
  text remains 52,900 bytes with SHA-256
  `2e0e144040f9c29f9679d5300ff923847c75216b3bf0e577366be4e929e5f8c8`.
  This code is not yet validated on the Pioneer.
- 2026-11-21: Added device-side greedy token selection after the tied Q6_K
  vocabulary projection. The resident TRISC0 worker scans the on-card FP32
  logits and writes a checked token/score/sequence record to core 0's mailbox;
  all 120 workers still receive, complete, and acknowledge the command. The
  host owner verifies each invocation readback, the stable result record, all
  worker receipts, runtime state, and drained queues before committing the
  selected token. The decoder ioctl now returns `output_token` in its existing
  40-byte ABI record. ASan/UBSan checks pass for stable greedy ties, NaN
  rejection, all-core owner choreography, vocabulary authorization, and the
  full mixed decoder sequence. The Haiku RV32IMF target compile passes with no
  A-extension instructions or runtime helpers. An offline variant-60 build at
  tag `2026112100010101` passes: driver SHA-256
  `1cacb820faa496a9d72eabad3d551fbd166ef7ecc9aa5a40b92bb3977550bedf`,
  resident service text SHA-256
  `2e0e144040f9c29f9679d5300ff923847c75216b3bf0e577366be4e929e5f8c8`
  (52,900 bytes of the 57,344-byte limit), reload guard SHA-256
  `d1ce2aa4d4d0f83a711c848e911005622fcb684cd38edbb5cc9c104c0acc7229`, and
  default-control SHA-256
  `5740484449bc285500813b847b6170e2bb292a8fc4d30eccb834a304698f0c0d`.
  This was offline evidence only; the subsequent entry adds the request loop.
  Pioneer correctness and decode rate remain unmeasured.
- 2026-11-20: Added `PioneerQwen35DataflowTensixOps.h` as the concrete
  compute-role adapter. It binds one immutable core invocation, selects the
  right 16-value activation panel and scale, issues the Q8_0/Q4_K/Q5_K/Q6_K
  unpack and four Tensix matrix phases, validates bounded integer dot
  readbacks, runs the SFPU affine accumulator, and publishes a 16-row FP32
  page. Q5 affine scale/minimum extraction is isolated in the rewrite's
  metadata helper; packed Q5 operand expansion and all projection dots remain
  on the Tensix path. The MMIO emitter latches config/drain failures and
  returns through the queue failure channel instead of parking. The compute
  contract now requires explicit `Bind`. ASan/UBSan host role checks pass,
  and the Haiku RV32IMF probe instantiates the concrete Q5 and full compute
  paths without A-extension instructions or runtime helpers. This is compile
  and instruction-model evidence only: separate runnable device images,
  resident all-core ownership, and silicon validation are still missing. No
  Pioneer access or benchmark was performed.
- 2026-11-20: Added a rewrite-only Q5_K Tensix unpack path. The new panel
  span selects the original `qs` and `qh` byte-major windows from either
  double-buffered weight page; its SFPU instructions combine each low nibble
  with the selected high bit and write the existing lossless integer overlay
  into Dst for the matrix source path. The offline vector-layout machine
  matches the scalar reference across 2,048 panels and 524,288 operands, and
  the Haiku RV32IMF compile probe instantiates the Q5 path. These checks cover
	operand decoding and compile lowering only at that checkpoint: no native
	image or silicon qualification existed then. No Pioneer access or benchmark
	was performed.
- 2026-11-20 status review: the rewrite is at the pushed NoC-role checkpoint
  `eb6518f8a7`; no Tensix compute backend, runnable role images, or resident
  all-core owner exists yet, so this rewrite has no valid tokens/sec result.
  At the time of that review, the immediate model blocker was Q5_K: the
  rewrite vector unpacker
  accepts Q8_0/Q4_K/Q6_K, while the only Q5_K panel packers are explicitly
  scalar/offline references. Since Qwen3.5-4B Q4_K_M uses Q5_K tensors, those
  helpers cannot be put on the Work path. No Pioneer access, benchmark, or
  assistant integration was performed during that review.
- 2026-11-20: Added version-2 per-core descriptors with separate bank route
  tables for NoC 0 and NoC 1. Each table is checked for valid, unique XY
  routes and copied into the immutable core invocation; the future device
  owner must provide independently audited routes for both fabrics. Added
  `PioneerQwen35DataflowBlackholeIO.h`: its reader operations issue bounded,
  counter-proved NoC 0 reads for the core's activation fragments and assigned
  weight tiles, and perform exact Q8 activation packing; its writer operations
  issue bounded, counter-proved NoC 1 writes for only the core's assigned
  output rows. This follows the Blackhole BRISC/NoC 0 and NCRISC/NoC 1 data
  movement split described in the [TT-Metalium watcher guide](https://github.com/tenstorrent/tt-metal/blob/main/docs/source/tt-metalium/tools/watcher.rst)
  and [Blackhole NIU memory map](https://github.com/tenstorrent/tt-isa-documentation/blob/main/BlackholeA0/NoC/MemoryMap.md).
  The host role test passes under ASan/UBSan, and the Haiku target compile
  check now instantiates these actual NoC transfer paths. Its matching route
  fixtures are offline geometry only, not measured NoC 1 routes. Reader and
  writer operations are not yet installed as separate device images; the
  Tensix compute backend and resident all-core program owner remain to be
  implemented. No card work or benchmark was performed.
- 2026-11-20: Replaced the queue's compare-exchange first-error word with
  per-role first-error slots. Each Reader, Compute, or Writer image is the
  sole writer to its role slot, and queue polling checks all slots. The L1
  queue-state reservation now uses 32-byte aligned records. RV32 builds use
  explicit `fence` instructions and aligned volatile 32-bit loads/stores, so
  the queue protocol does not require the RISC-V A extension or a libatomic
  helper. Host checks retain compiler atomics for concurrent test coverage.
  The returned queue error uses fixed Reader/Compute/Writer priority when
  multiple roles fail; each role's first error remains preserved in its slot.
  On RV32, the four failure slots are scanned with one acquire fence after the
  reads, keeping the normal polling path from issuing four fences per check.
  The concurrent role exercise and Q5 panel check pass under ASan/UBSan. A
  compile-only adapter now instantiates the three role templates using the
  Haiku cross-toolchain with the Work image's `rv32imf_zicsr` flags; the
  repeatable check is `tests/run_pioneer_qwen35_dataflow_target_compile_test.sh`.
  The ELF32 object has no unresolved helpers or A-extension instructions, and
  its acquire/release fences are present in disassembly. This checks the role
  contracts' target lowering, not a device backend or runnable image.
- 2026-11-20: User confirmed the work order: finish the Tenstorrent-style code
  rewrite first; only then proceed to hardware benchmarking and assistant
  integration. Keep this file updated as the rewrite's checkpoint log. No
  benchmark or assistant-integration work belongs in the current phase.
- 2026-11-20: Moved the immutable per-core invocation from `0xa0000` to
  `0xaa000`. The prior address overlaps the existing Tensix destination-init
  source window (`0xa0000..0xa03ff`); the new 4 KiB invocation region ends at
  `0xab000`, before root scratch at `0xb0000`. The circular-buffer area still
  ends at `0xa0000`.
- 2026-11-20: Changed queue state publication to acquire/release atomics. A
  producer publishes page writes before advancing `produced`; a consumer
  publishes completion before the producer can reuse the page. Failure
  propagation atomically preserves the first role error. The offline test
  checks the first-error rule and verifies the queue refuses further work
  after failure. A separate ASan/UBSan SPSC stress check exchanged 50,000
  ordered pages between concurrent producer and consumer threads without loss
  or reordering.
- 2026-11-20: Added Q5_K (`type=13`) to the offline dataflow-program and
  activation-packing checks. Its projection tiles use the same Q8_K activation
  packing as Q4_K/Q6_K; Q8_0 remains a separate activation format. This closes
  the Q5 descriptor/activation-plan gap, while its Tensix matrix operation is
  still an unimplemented backend gate. Expanded the descriptor check across
  all eight Qwen3.5-4B quantization/width combinations and rebound every shape
  to all 120 core invocations.
- 2026-11-20: Added an offline-only Q5_K panel-layout reference that preserves
  exact integer weights and FP32 coefficient/minimum metadata in the Tensix Q8
  panel-zero layout. A compile guard keeps this scalar reference out of Work
  code; the eventual backend must produce the layout with device Tensix
  operations. The offline test decodes the synthetic tile through the Tensix
  panel decoder and checks every operand plus metadata.
- 2026-11-20: Reworked the per-core L1 map after finding that two adjacent
  maximum Q6_K weight pages would overlap the existing affine metadata at
  `0x91200..0x91280`. Weight pages now ping-pong between `0x90000` and
  `0x98000` with a checked `0x8000` stride, matching the Qwen35 tile-prefetch
  plan; activation cache and queue state occupy `0x80000..0x89030`, and
  input/output queues start at `0x92000` and `0x92800`. Both the full program
  and copied core invocation reject any page
  layout that overlaps affine metadata, queue state, activation cache, or
  another buffer. Added a rewrite-only vector-unpack entry that accepts the
  current page address and validates both ping-pong slots; its offline check
  verifies every Q8/Q4/Q6 panel source address. Reserved `0x90fc0..0x91280`
  for the Q5 repacker's Q8 panel-zero tile plus affine metadata; compile-time
  offset checks bind its coefficient/minimum fields to `0x91200`/`0x91240`,
  and only Q8 panel zero may unpack from that staging address. The compute Ops
  adapter still does not call these helpers.
  The dataflow and Q5 panel tests both pass under AddressSanitizer and
  UndefinedBehaviorSanitizer after the L1 layout change. A negative compile
  check also confirms the scalar Q5 reference is rejected unless its
  test-only macro is set.
- 2026-11-20: Added `PioneerQwen35DataflowKernels.h` with separate reader,
  Tensix-compute, and writer role contracts over two-page single-producer,
  single-consumer local queues. The compute template requires an explicit
  Tensix-matrix-engine capability, and each role validates its core's shard
  descriptor before touching device data. Role setup errors publish a queue
  failure so a neighboring role can leave its bounded wait.
- 2026-11-20: Added a host-only concurrent reader/compute/writer exercise over
  a complete Q5_K shard using the real queue and role loops. It checks packed
  activation chunks, weight reads, Tensix-call counts, output-page counts, and
  queue drain. This exposed a reader address bug: groups of 16 rows must
  advance by `16 * rowBytes`; the reader now bounds each group and block with
  that stride. The mock Ops validate choreography only and do not perform
  inference. The exercise passes with AddressSanitizer and
  UndefinedBehaviorSanitizer.
- The reader packs each 256-value activation chunk once in local memory and
  reuses that packed chunk across its assigned output groups. Q8_0 weight
  blocks map eight-at-a-time to the same 256-value activation chunk.
- Added `DataflowCoreInvocation`: the full 120-core schedule remains host-side,
  while each core gets only its own immutable shard assignment in the bounded
  4 KiB local region at `0xaa000`. The per-core object is size-checked and
  revalidates its local buffers, queue layout, and bank ranges.
- Added a device-side local-L1 binder for the invocation, queue controls,
  circular buffers, and activation cache at their fixed addresses. It is
  compile-checked only; no Blackhole role image consumes it yet.
- Added reader, compute, and writer entry wrappers that bind that local
  context and publish a role failure to shared queue state if binding fails.
- Expanded the offline program test to compile all three role interfaces and
  check 9,216-row output shards and a 9,216-value Q4_K input across all 120
  per-core materializations. It also checks Q6_K and Q8_0 plans, shard
  coverage, queue address binding, queue publish/consume, ticket wraparound,
  in-place activation packing, Q8 block mapping, and malformed-descriptor
  rejection. The host test passes with AddressSanitizer and
  UndefinedBehaviorSanitizer.
- The existing Work dispatcher and ROOT gather path are retained as the
  checkpoint; no changes to that path are part of this rewrite phase.
- Added `PioneerQwen35DataflowProgram.h`: a 120-core program descriptor and
  builder that maps each projection shard to its weight bank, sharded
  activation input/output ranges, and double-buffered reader/compute/writer
  circular-buffer layout.
- The lower-level concurrent reader/compute/writer loops remain offline
  contracts. The current device implementation is the resident TRISC0 service
  image and per-core projection worker described below; it overlaps the next
  NoC 0 weight prefetch with Tensix work. The host PCI image loader and physical
  mailbox/recovery adapter are not implemented.

## Rewrite gates

1. Complete offline descriptor and per-core worker checks.
2. Build the concrete resident worker image with its NoC and Tensix operations
   for the Haiku RV32 image, with no CPU inference or fallback.
3. Wire the new host owner to the physical PCI transport so it loads the image
   across all 120 cores, materializes per-core descriptors, drives the mailbox,
   and preserves sharded activations across dependent operations.
4. Complete offline target and full-graph correctness gates. Only then begin
   the hardware benchmark and assistant integration phases.

## Latest rewrite work

- 2026-11-20: Added `PioneerQwen35DataflowBlackholeWorker.h`, a concrete
  one-TRISC0-worker-per-core projection path. Each core reads its input and
  weight shard over NoC 0, packs Q8 activation chunks locally, alternates its
  two L1 weight/input pages, issues each output group through the Tensix
  matrix engine, and writes the sharded result over NoC 1. It validates the
  fixed per-core queue state before use and publishes bounded Reader, Compute,
  or Writer failure slots before returning. No host dot-product or inference
  fallback exists. The target compile probe now instantiates this worker, and
  the Haiku RV32IMF cross-compile passes without A-extension instructions or
  runtime helpers. At this initial worker checkpoint, the service loop and
  standalone image builder had not yet been added. No Pioneer access,
  benchmark, or assistant integration was performed.
- 2026-11-20: Added a 64-byte per-core mailbox ABI and a resident TRISC0 service
  loop. The service verifies its local XY route against the immutable core
  assignment, executes one projection invocation, publishes completion or a
  role failure, then accepts another only after host acknowledgement. On that
  acknowledgement it verifies the local queues are drained and clears their
  error slots. Two weight pages now overlap a NoC 0 prefetch with Tensix work.
  The standalone image builder passes and emits a 25,024-byte RV32 image with no
  unresolved imports; the target compile probe still passes without A-extension
  instructions or runtime helpers. The offline mailbox/route check also passes
  under AddressSanitizer and UndefinedBehaviorSanitizer. This is offline image
  evidence only: the physical host launch/acknowledgement owner is missing,
  and the image has not been loaded or run on the card. No benchmark or
  assistant integration was performed.
- 2026-11-20: Added `PioneerQwen35DataflowOwner.h`, a host-side projection
  coordinator contract. It checks all 120 workers, materializes and reads back
  every immutable invocation before publishing any command, waits for terminal
  receipts from the whole shard set, and only acknowledges after the backend
  audit succeeds. Ambiguous partial publication moves the owner into a faulted
  state; `Recover()` requires an all-core backend recovery audit before it
  acknowledges completed workers and resumes with a higher mailbox sequence.
  ASan/UBSan mock coverage passes normal two-projection execution and partial
  launch recovery, including workers resynchronizing across skipped sequence
  values. This is the orchestration contract and mock only: its physical PCI
  transport, image load, recovery proof, and all-core graph are still missing.
  No Pioneer access, benchmark, or assistant integration was performed.
- 2026-11-20: Added `PioneerQwen35DataflowServiceOwner.h` to own the resident
  image lifecycle around that projection coordinator. It requires an idle
  session and a checked 120-route map, captures all core state before writes,
  holds every core, stages the worker image in bounded 256-byte chunks, and
  reads back code, queue controls, mailbox, and boot word before starting any
  worker. It waits for every worker's ready receipt, then delegates projection
  commands. Close stops and audits the fleet, restores and verifies all
  captured L1 and boot state while cores remain held, then resumes each core's
  captured reset state only after the whole fleet matches. The ASan/UBSan mock
  passes full-fleet startup, preflight refusal, partial-start close, stop-audit
  retry, projection, restoration, and original running/held-state recovery. A
  Haiku RV32IMF compile of the service owner also passes. This is still an IO
  contract and mock: the Haiku PCI/L1/reset
  adapter, generated-image packaging, full model graph, and physical recovery
  proof remain unimplemented. No Pioneer access, benchmark, or assistant
  integration was performed.

The pre-rewrite Work baseline is `1b2b57c561`; the branch tip immediately
before adding the resident worker was `830ec1011e`. Rewrite checkpoints are pushed
incrementally to `codex/qwen35-4b-p100a`; use that branch's current tip for the
latest checkpoint.

The Haiku RV32 cross-compiler is available at
`/Volumes/HaikuBuildLocal/generated.riscv64`; use
`tests/run_pioneer_qwen35_dataflow_target_compile_test.sh` for the checked
worker compile. The local Apple Clang 17 build has no RISC-V target.

The lower-level queue role templates remain offline contracts. The concrete
per-core path is `PioneerQwen35DataflowBlackholeWorkerEntry`, which binds
TRISC0-side NoC operations and Tensix matrix operations into one bounded worker.
It prefetches the next weight tile over NoC 0 while the matrix engine processes
the current tile. Tenstorrent's open `tt-lab` worker pattern is the closest fit
for this freestanding Haiku image ([project](https://github.com/tenstorrent/tt-lab),
[BRISC firmware](https://github.com/tenstorrent/tt-lab/blob/main/src/brisc.cpp)).
The resident all-120-worker owner, driver command path, offline generated-image
validation, full decoder sequence, and request-level greedy generation are now
implemented. Silicon correctness and performance evidence remain open.

## Current checkpoint: 2026-11-21

Checkpoint `55df940409` is pushed with device-side greedy token selection and
the full decoder sequence. The current local rewrite adds the bounded
request-level generation ioctl: token IDs go in, generated token IDs come out,
and prompt and decode time are returned separately. Prompt timing includes the
first output token; decode timing covers later output tokens, with throughput
reported as `(output_count - 1) / decode_time`. Tied projections use all 120
Tensix matrix engines. The TRISC0 argmax worker scans logits; all 120 resident
workers take part in each command barrier and receipt protocol. The driver
uses build tag `2026112100010102`.

Offline ASan/UBSan tests cover deterministic tie selection, non-finite-logit
rejection, argmax authorization and owner barriers, full decoder sequencing,
prompt generation, EOS, context bounds, and phase timing. The RV32IMF target
compile and variant-60 driver, resident service image, reload-guard, and
default-control builds pass. The resident service text is 52,900 bytes and
fits the 57,344-byte region. Tag0105 was the first hardware install attempt for
this request-level client. It uploaded and bound the model but failed before
worker readiness, so no silicon output, prompt time, or decode throughput was
produced. The verified failure and post-cycle recovery state are recorded in
`benchmarks/qwen35-dataflow-tag0105-20261121/`.

The offline request/generation loop and standalone benchmark client are
implemented. The initial preflight verified that the prior 27B diagnostic
had exited and stable driver55 was idle. The first tag0105 hardware trial
reached service startup and reported worker-readiness failure. Stable driver55
has been restored at generation2 with the recovery lock removed. Next, add
per-worker readiness diagnostics and bounded startup rollback before another
guarded hardware trial.

The dense-attention baseline `e533c033ef` includes
Tensix matrix projections, device-side Q6_K token embedding and hidden RMS
normalization, manifest-bound graph projections, SiLU×Up, residual save/add,
feed-forward sequencing, recurrent convolution, Alpha/Beta projections,
delta-state update, fused per-head RMS normalization plus SiLU gating, and
dense attention/KV. RecurrentOut uses the Tensix projection path with an
explicit input offset into the retained QKV V channels. Recurrent and dense
layer sequences are implemented. Mixed dense/recurrent full-model
orchestration, vocabulary readout, and token selection remain incomplete. No
hardware test or decode rate is available.

Checkpoint `6e0f12b4ff` adds exact authorization and readiness
tracking for the dense QueryAndGate, Key, and Value Tensix projections. The
projection test now checks the required QG -> K -> V order, workspace role and
layer ownership, and all 120 active Tensix assignments for QueryAndGate. The
focused host test passes with ASan/UBSan, and the Haiku RV32IMF compile check
passes without A atomics or runtime helpers. Dense RoPE, K/V cache packing and
writes, attention, AttentionOut, mixed-layer sequencing, vocabulary readout,
and token generation remain open; there is still no model output or decode-rate
measurement.

Checkpoint `e533c033ef` adds the dense-attention path. A manifest-bound
descriptor reserves the model's rotary table, per-layer KV cache, Q/K norms,
QKV output, gate input, and attention-output scratch. TRISC0 workers perform
Q/K RMS normalization, RoPE, half-precision K/V cache packing, and grouped
query attention with tiled NoC reads and online softmax; the AttentionOut
matrix projection remains on the Tensix path. Every command materializes and
reads back all 120 worker invocations and audits receipts before committing
authority state. Four workers own the K/V heads and sixteen own query heads;
the all-core barrier keeps the resident service synchronized.

`DataflowDenseLayerSequence` now composes residual save, attention norm,
QueryAndGate/Key/Value projections, K/V cache writes, attention, AttentionOut,
residual add, and the existing FFN sequence. Driver commands `0x8844` and
`0x8845` expose the dense-attention primitives and full dense-layer sequence.
ASan/UBSan checks pass for the dense math, worker, program/authority/owner, and
sequence fixtures. The math fixture matches the pinned operators exactly for
RMS, RoPE, F16 conversion, and online softmax. The RV32IMF target compile
passes without A atomics or runtime helpers. Offline resident-service-image,
reload-guard, and default-control builds pass; service text SHA-256 is
`1166102743dc8017be249c1d6a83a7a55642bc425ebbfa3b8eda74e4dbc98a59`,
reload guard SHA-256 is
`d1ce2aa4d4d0f83a711c848e911005622fcb684cd38edbb5cc9c104c0acc7229`, and
default-control SHA-256 is
`5740484449bc285500813b847b6170e2bb292a8fc4d30eccb834a304698f0c0d`.
These are offline checks only. Mixed recurrent/dense model orchestration,
vocabulary readout and token selection remain before full-model output.
No Pioneer run or benchmark has been performed.

The graph workspace participates in the projection path. The request can
select the Up, recurrent QKV, or recurrent gate sidecar; the authority maps
each selector to its exact model role and rejects recurrent targets on dense
layers. It tracks readiness per scratch tensor, independently from activation
buffers and from other scratch tensors. ASan/UBSan projection and authority
checks, the Haiku RV32IMF role compile, and driver60, reload-guard, and
default-control builds pass. The driver60 SHA-256 is
`35c2c1e0f5ae691f5943ec56aa18a21a90e3a5bb69c3c691cb919696bf08b90a`.
These selectors make QKV and recurrent-gate projections available through
the existing 120-core Tensix path. No legacy Work changes are part of this
step.

Checkpoint `00b34e48eb` adds the recurrent output projection. Its descriptor
keeps the whole manifest-bound QKV RowSpace and selects the 4096-row V slice
through `inputBase`; the offset is copied to every core invocation and the
reader maps it across source fragments. Only the exact same-layer RecurrentOut
tensor and a successfully completed delta step are accepted. The authority
invalidates the destination before work and consumes QKV after a successful
commit or audited abort. ASan/UBSan delta-authority tests cover the exact V
offset, rejection of a shifted offset, all 120 matrix-worker assignments, and
one-time completion. Existing projection/authority checks pass. The RV32IMF
role compile passes without A atomics or runtime helpers. The resident service
image is 44,224 bytes with no unresolved imports and fits the fixed 57,344-byte
region. The offline driver60 build at tag `2026112000010099` passes; its SHA-256
is `e39be4fb33c5d614cc8959d7dd8a5c60510fe33c4ce6960d73c759c1c0af378d`.
Service text SHA-256 is
`7eea8370b070336d98ffd28897e2ce44fec519249f533b1e83506f80da58f950`; reload
guard and default-control builds pass. These remain offline checks; there is no
Pioneer output or performance measurement.

Checkpoint `cd6c25e985` adds a rewrite-only recurrent layer sequence and ioctl
at `0x8843`, using new driver build tag `2026112100010100`. It composes the
attention norm, four exact graph projections, recurrent convolution and delta
step, V-slice RecurrentOut, attention residual add, and the existing FFN
sequence. The sequence rejects dense layers and invalid positions, preserves
the first failing stage, and performs no tensor math itself. ASan/UBSan tests
cover operation ordering, invalid dense-layer requests, and stopping after a
delta failure. The Haiku RV32IMF role compile passes without A atomics or
runtime helpers. The offline driver60 build passes with SHA-256
`057b487b6543f4103934e8c24bc4f05a0af939b35d2013f4fe74b4e53c0772bc`; reload
guard and default-control builds pass. This is still offline-only: dense
attention/KV and final token generation remain before end-to-end model runs.

The device-side SiLU×Up step is implemented and pushed in `8ed176883c`. Its
manifest-bound schedule assigns all 576 sixteen-row panels over the 120
resident workers (96 workers handle five panels and 24 handle four). Each
worker reads its gate and graph Up panels over NoC, computes SiLU(gate)×Up on
the device, and writes the gate activation in place. The authority requires a
completed exact Up projection and initialized gate activation, invalidates
both inputs before execution, and commits the gate only after the owner audits
all worker receipts, invocation readbacks, and queues. A root-only `SILU`
control opcode exposes this primitive; it does not add generation or a CPU
fallback.

ASan/UBSan checks pass for the SiLU approximation, 120-core descriptor
coverage, exactly-once worker simulation, authority state transitions, and
owner orchestration. The Haiku RV32IMF compile passes with no A atomics or
runtime helpers. The offline driver60, reload-guard, and default-control
builds pass; driver60 SHA-256 is
`d8435142c513f9b94290a706a17d440449fea8b8dd957c27ece2bf128a9873f2`, reload
guard is `d1ce2aa4d4d0f83a711c848e911005622fcb684cd38edbb5cc9c104c0acc7229`,
and default-control is
`5740484449bc285500813b847b6170e2bb292a8fc4d30eccb834a304698f0c0d`.
These are offline checks only.

The residual save/add operation is implemented and pushed in `019b7fb29e`. The
manifest-bound schedule assigns all 160 hidden-width panels across the 120
workers (40 workers handle two panels and 80 handle one). `SAVE` copies an
initialized Hidden-row activation into residual scratch; `ADD` adds that saved
residual into the activation in place. The authority invalidates residual
readiness before save and consumes it before add, then commits only after
all-core invocation readback, terminal receipts, runtime/queue audit, and
acknowledgement. The root-only `RESIDUAL` opcode exposes the two explicit
modes without host math or fallback.

ASan/UBSan checks pass for exactly-once coverage and save/add arithmetic on
all 160 panels, authority save/add transitions, and owner orchestration across
both modes. The RV32IMF compile passes without A atomics or runtime helpers;
the offline driver60, reload-guard, and default-control builds pass. The new
driver60 SHA-256 is
`5b1aff677a77cc86b75e725e0bd16c2e2a2c34aeb3b277cabbe5164be1c0961a`; the
service text SHA-256 is
`279cac1dddbc27f0c6621fec07b248d267714073355fb0cf83b812d6cc3cf9fe`.

The rewrite step in `2a2405752a` adds `DataflowFfnSequence`, which composes
those device operations into a complete feed-forward sublayer: residual save,
post-attention RMS, Gate and Up projections, SiLU×Up, Down projection, and
residual add. A rewrite-only root opcode exposes this sequence and reports the
failing stage. The coordinator only builds authorized programs and submits
resident worker commands; it performs no tensor arithmetic. Host ASan/UBSan
checks cover complete ordering, invalid requests, and stop-on-first-failure.
The RV32IMF sequence compile check passes without A atomics or runtime helpers.
The offline driver60, reload-guard, and default-control builds pass; the
driver60 SHA-256 is
`5b59a99ea3346af23399ec273bd810c3f9730bb4f5aa8c8cce0c131264045ed9`.
This is an offline-checked, pushed rewrite checkpoint; recurrent/dense
attention, state updates, final vocabulary readout, and token generation
remain unimplemented. No Pioneer access or benchmark was performed.

Checkpoint `ef1279b585` extends the validated graph-workspace sidecar to six
FP32 tensors: Hidden residual, FFN Up, recurrent QKV (`ConvChannels`),
recurrent gate (`DeltaInner`), and 32-row Alpha and Beta vectors. Manifest
validation requires all six regions in allocator order; the model-bind ABI is
now version 3. This gives the recurrent projection and state operators
reserved, bounded output storage. Checkpoint `cd35b0db45` adds the first
recurrent projection targets (QKV and gate); the projection state machine now
commits or invalidates each target independently. ASan/UBSan projection and
authority checks pass, as does the RV32IMF role compile. The offline driver60,
reload-guard, and default-control builds pass. The updated driver60 SHA-256 is
`35c2c1e0f5ae691f5943ec56aa18a21a90e3a5bb69c3c691cb919696bf08b90a`.
Recurrent convolution, delta-state math, dense attention, KV/state IO, final
vocabulary readout, and token generation remain unimplemented. The GGUF
fixture test was not run because no local pinned-model path is available. No
Pioneer access or benchmark was performed.

2026-11-20 rewrite progress: added the manifest-bound recurrent convolution
operator and its resident worker command in checkpoint `a769eea54c`. It reads
the completed recurrent QKV sidecar, the model's four-tap convolution weights,
and the selected
ping-pong history over NoC 0; each of the 120 cores owns four or five of the
512 channel panels and writes updated history plus the SiLU result over NoC 1.
The projection feeding this operation remains the rewrite's Tensix matrix
path; this convolution step is channelwise firmware math, not a matrix
projection. The new authority transition invalidates QKV while state is
updated and commits it only after all-core completion, invocation readback,
queue/runtime audit, acknowledgement, and ready-state checks. A rewrite-only
driver ioctl exposes the command. The offline fixture checks exact position-0
and warm-position arithmetic, ping-pong history, complete 120-core coverage,
authority transitions, and owner sequencing. ASan/UBSan worker/owner and
existing dataflow tests pass, the Haiku RV32IMF compile passes without A
atomics/runtime helpers, and the offline driver60, reload-guard, and
default-control builds pass. Driver60 SHA-256:
`15e433e1b5c15fa1c2bba19255d9268c8b0e2f91e1e6b4826f518ed5383b18c2`.
This is offline-only evidence. No Pioneer access, silicon validation,
generated output, benchmark, or assistant integration was done. Delta-state
math and Alpha/Beta projections, dense attention, state/KV IO, vocabulary
readout, and token generation remain to be implemented before benchmarking.

Checkpoint `281ca54aab` connects the reserved recurrent Alpha and Beta
workspaces to their exact model roles in the existing Tensix projection
builder. The scheduler now permits fewer than 120 output panels: all 120
resident workers still receive, validate, and acknowledge the command, while
the two workers owning a 32-row gate projection issue matrix work and the
remaining 118 complete as bounded no-op workers. The graph authority tracks
each sidecar independently. Offline tests verify Alpha/Beta role and
workspace binding, active/inactive invocation coverage, and the all-core
owner barrier. ASan/UBSan projection, owner, and recurrent-convolution tests
pass; the RV32IMF role compile passes without A atomics or runtime helpers.
Offline driver60 SHA-256:
`a001c424f14e1c09dc8c67dba326732bcc7dc33b475941b1477b8cc971e2e59c`;
service-image text SHA-256:
`507aa854644964ec091fb7a19271d87edcad0dbf794481125ff0eda593db76b2`.
The driver, reload-guard, and default-control package builds pass. These
remain offline checks; no hardware work or performance result exists.

Checkpoint `307c9d134b` adds per-layer recurrent position tracking to the
authority. A convolution can run only at that layer's next committed position;
replay, skipping, and out-of-order requests are rejected. The new
`ResetRecurrentState()` request boundary resets position tracking and
invalidates recurrent scratch without writing the large resident state
regions. This is safe because position-zero convolution substitutes zero
history instead of reading the old ping-pong slot; the delta-state worker
likewise substitutes zero state at position zero. ASan/UBSan tests cover successful advance,
replay rejection, reset, and reprojection before a new position zero. The
RV32IMF role compile passes, and offline driver60, reload-guard, and
default-control builds pass. Driver60 SHA-256:
`a7cd35960b48c7844910e8f2f0df72b661ce19dd014d8b5ca4c1f96d4a715d15`.
No hardware validation or throughput evidence was produced.

## Delta-state worker `221022cc34` (2026-11-21)

At checkpoint `221022cc34`, the manifest-bound delta program validated QKV,
gate, Alpha/Beta, learned decay/bias vectors, and state ping-pong ranges. It
partitioned 256 sixteen-value panels across all 120 workers. The TRISC0 worker
performed Q/K normalization, decay and beta gates, state update, and readout;
projections remained on the Tensix matrix path. The following checkpoint
extends this step with per-head RMS normalization and SiLU gating.

The projection authority permits a delta command only after matching QKV,
gate, Alpha, and Beta projections plus the same-position convolution have
committed. It invalidates QKV and consumes Alpha/Beta while the command is in
flight, then advances the delta position only after all 120 invocations,
worker receipts, runtime/queue audits, and acknowledgements pass. Position
zero ignores stale state and writes the alternate slot. Driver opcode
`0x8842` exposes this operation through the resident service.

The `061aa5c8ef` checkpoint assigns each of 32 recurrent heads to one TRISC0
worker. Each owns all eight state panels plus the complete 128-value RMS
normalization group; gated values are stored back after all source panels for
that head are read. The 120-worker command/receipt/acknowledgement barrier is
unchanged, and projections still use all 120 Tensix matrix engines.

Offline ASan/UBSan fixtures pass for zero-state and warm-state recurrence,
head gates, bit-for-bit RMS-plus-SiLU comparison with the root operator,
descriptor coverage, authority transitions, and the all-core owner barrier.
The Haiku RV32IMF worker compile passes without A-extension instructions. The
size-optimized service image is 43,964 bytes, has no unresolved imports, and
fits the fixed 57,344-byte region. Offline driver60 SHA-256:
`d523169a4c46c51406a7d2c5b63847383095648e23681866b81b230ff4596578`;
service text SHA-256:
`8363fdcc559620eee9553a37c8061ab8ce9e7166595e90120dec1d277eca3d0f`;
reload guard SHA-256:
`d1ce2aa4d4d0f83a711c848e911005622fcb684cd38edbb5cc9c104c0acc7229`;
default-control SHA-256:
`5740484449bc285500813b847b6170e2bb292a8fc4d30eccb834a304698f0c0d`.
These are offline checks only. The operation has not run on the Pioneer and
has no silicon correctness or performance evidence.

The earlier checkpoints below describe implementation history. Hardware
correctness, warm-run output, measured throughput, and assistant integration
remain separate milestones. Do not report legacy Work measurements as rewrite
performance.

## Current rewrite progress (2026-11-21)

The tag0106 silicon trial authenticated, tokenized, uploaded the full 4B model,
and bound its manifest, then stopped at worker 0 startup with the local-core
route check failing. It produced no inference output or model-load, prompt, or
decode timing. The post-cycle recovery helper restored stable driver55 at
generation2 and removed the recovery lock. A read-only check confirmed the
Pioneer is idle, with both the 4B and 27B model files intact.

The next rewrite change drains startup results from all 120 workers after the
first readiness failure, retaining the earliest worker diagnostic. This gives
later workers time to reach a stable ready or startup-fatal state before the
existing all-core stop audit runs. The focused owner and PCI-memory tests pass
with AddressSanitizer and UndefinedBehaviorSanitizer, the RV32IMF role compile
passes without A atomics or runtime helpers, and the offline driver/package
build passes. The rebuilt driver SHA-256 is
`531f419a9c6d213cdf75da0afd0e27e327c6750086cda0375d59e3684d8fd420`; the
service text is unchanged. These checks do not establish silicon recovery.
At that checkpoint the route mismatch and exact cleanup failure still needed
hardware evidence; tag0107 later captured raw route `0x312` and a resume
failure, as recorded below. No warm output or decode rate exists; the 100
tokens/s goal remains unmet. Assistant integration remains deferred until the
rewrite and benchmark are complete.

### Tag0107 recovery and route diagnostics

Tag0107 now records the phase-2 worker's raw local route, waits for the full
120-core startup scan, and reports the stop-audit stage/core. Its special
recovery proof admits only that exact route-fatal state when the selected
physical core, service image, captured NoC sources, raw route, queues, and
idle NoC are stable; it does not admit the route for inference. The protocol
is ABI 2. Owner and PCI-memory ASan/UBSan tests pass, the RV32IMF service
compile passes without A atomics/runtime helpers, and the offline package
build passes. Driver SHA-256:
`176aacf58aeb972aabbe05d5c3ca6f89f5af1a1f3648ba96d7c932abea085668`; client
SHA-256: `232a98fd41c77f3e559e5de983a156febb65ff483c16da5181dcc28f268d72cd`.
The guarded tag0107 trial and post-cycle recovery helper were run on the card.
The trial authenticated, tokenized the prompt, uploaded
the complete 4B model, and bound its manifest. Startup again stopped at worker
0: phase 2 rejected raw local route `0x312` (786). No prompt execution or model
load/prompt/decode timing was produced. Cleanup stopped after the client
reported `close_failed result=18` (resident-service resume failure); the
client descriptor closed, but the guarded wrapper correctly refused to swap
drivers while the candidate reported `cold1 active_owner1`. The current card
state is tag0107 driver60, generation3, `cold1 active_owner1 open_count1`, with
the recovery lock retained. The stable driver has not yet been restored.

This run confirms the route-fatal branch is reached and the driver does not
silently fall back to CPU inference, but it does not verify the attempted
no-reboot cleanup path. The next rewrite checkpoint needs a precise
restore/resume failure stage and core, then a corrected worker identity/route
contract before another model run. No valid output, warm run, or decode rate
exists; the 100 tokens/s goal remains unmet. The 27B setup was verified intact
at preflight and was not accessed by this 4B run. Assistant integration remains
deferred until the rewrite and benchmark are complete.

### Tag0108 route and cleanup rewrite (2026-11-21)

Tag0108 no longer derives a logical worker number from the firmware's raw
local NoC register. The kernel writes the selected core ID into the startup
mailbox; each worker validates that assignment and checks invocation ownership
against it. During the all-core preflight the host now captures a stable,
unique local route for each selected core and requires that route to remain
unchanged during inference. Projections still have no CPU fallback and use
the Tensix matrix engine across the 120-core service fleet. Close now reports
the exact core and substage when restoring or resuming the fleet fails.

The new mailbox/client protocol is ABI 3. Five focused sanitizer tests pass,
the RV32IMF compile passes without A atomics or runtime helpers, and the full
offline package build passes. Tag0108 driver SHA-256 is
`62d64043cf5f3e2110b96446839efdfe2c61a945c8d87cd21d9d9a52072de1dc`; client
SHA-256 is `cbee1483b73fa8e08754fbd04d1f78376e725ae7dc6e078ad271fdc2a58a256a`.
The guarded two-warm and post-cycle recovery scripts are prepared.

The guarded tag0108 trial passed preflight from stable driver55 generation2
idle, installed candidate generation3, and uploaded all 2,740,498,432 model
bytes. Authentication took 100.027643 s, vocabulary/prompt tokenization
13.277220 s, and model load/upload 334.815789 s. The first generation ioctl
returned `EINVAL`; no generation completed, so there is no valid output,
prompt-processing timing, decode timing, warm-run rate, or tokens/s. The
client's prefix/repeatability messages are failure checks after the rejected
request, not generated text.

Cleanup returned `DataflowServiceResumeFailed` (result18), diagnostic
stage9/core0, resume phase3, resume detail2 (the final idle-core proof failed);
unload was not clean, and the wrapper correctly kept
the lock and stable backup while tag0108 reported `cold1 active_owner1`.
After verifying the client had exited, one authorized power cycle and the
pinned SD-free Linux-to-Haiku handoff allowed the tag0108 recovery helper to
quiesce the fresh generation1 candidate and restore stable driver55 at
generation2. A read-only postflight confirmed stable55 idle, the lock absent,
both model files intact, and 64 CPUs/full RAM. Raw logs and exact post-recovery
hashes are in
[`benchmarks/qwen35-dataflow-tag0108-20261121/RUN.md`](benchmarks/qwen35-dataflow-tag0108-20261121/RUN.md).

The next code-only rewrite step is to add a precise receipt for the rejected
generation request and resolve the core0 resume phase3 failure before another
hardware trial. The 100 decode tokens/s target remains unmet. Assistant
integration remains deferred until the rewrite and benchmark are complete.

### Tag0119 NoC response-counter diagnostics (2026-11-21)

Tag0119 added a read-only NoC snapshot to the existing 64-byte worker mailbox:
an eight-slot completion-counter match mask, four-initiator busy mask, and
32-slot outstanding transaction-ID mask. It also fixes worker receipt cleanup
to clear exactly the six declared reserved words, preserving `logicalCore`.
The full variant-60 driver/service/client build and focused owner,
embedding-worker, and runtime-recovery sanitizer fixtures pass. The compiled
service uses no A-extension atomics and fits its fixed region.

The one-run hardware diagnostic authenticated, tokenized, and loaded the full
4B model, then failed on prompt embedding read stage 7/index 36. The response
counter observed `0x00029066` where `0x00029067` was expected; the match mask
was `0xfe`, initiator-busy mask `0x0`, and outstanding-ID mask `0x00000001`.
The raw tag0119 client called that last field `failed_read_queue_busy_mask`;
that label was incorrect. Per the Blackhole counter map, bit 0 is outstanding
transaction ID 0. Together with the missing read-response counter and the
advanced command-accepted/request-sent counters, this shows the read request
was sent but its response was not received by the initiating NIU; it does not
yet distinguish a target-address/route issue from a missing return response.
This is a read-only observation; no counter reset, request retry, or Tensix
reset was issued. Authentication took 100.664302 s, tokenization 13.757776 s, load
333.142334 s, and the failed prompt 0.615593 s. No output token was produced,
so decode throughput is unavailable and 100 tokens/s remains unmet.

The tag0119 candidate cold-latched and clean unload failed; the trial preserved
the stable-driver backup and recovery lock. The 4B and preserved 27B model
files were verified intact, and the client process had exited. Haiku accepted
a reboot request, but both pinned SSH profiles later timed out; the existing
serial console showed shutdown-device teardown without a new boot banner.
The user's accidental power reset was reported during this recovery window.
No relay pulse was sent while the current board power state remained unclear.
Stable driver55 generation2 must be verified restored before any next
hardware trial. The two-warm throughput benchmark and assistant integration
remain deferred. Full evidence is in
[`benchmarks/qwen35-dataflow-tag0119-20261121/RUN.md`](benchmarks/qwen35-dataflow-tag0119-20261121/RUN.md).

### Tag0120 request-identity receipt (2026-11-21)

Tag0120 clarifies the tag0119 counters and extends the failed-read receipt.
The fixed worker mailbox remains 64 bytes and the control request remains 36
bytes. The six existing reserved words now preserve the failed read's remote
address, target route, byte count, stage/index, observed and expected
completion counter, counter/initiator masks, and 32 outstanding transaction-ID
slots. A new read-only `QUERY_READ_REQUEST` action returns the read address,
route, and size; it performs no NoC transaction, reset, retry, or counter
clear. The normal owner and 120-worker command barriers are unchanged.

The correctly tagged variant-60 driver/service/client build passes with
runtime tag `2026112100010120` and a `15712/18432`-byte conservative kernel
stack. The RV32IMF role compile has no A-extension atomics or unresolved
helpers. The embedding-worker and service-owner ASan/UBSan fixtures verify
request identity and receipt propagation; the runtime-recovery fixture passes.
Driver SHA-256 is
`153748972239101302603e71f4ba3a3cd665fb6e63d51a7cb4094df91c538d7c`, client
SHA-256 is `73cd7e9b47711866d67bd50eb8cb0ad358138760d2bb3d5cda54cfdf8802a60b`,
and service text SHA-256 is
`2025572629309596d727bbc3aec55b458f643930fbe0f1766633e168c20c4dcd`.

Tag0120 was installed and run after stable55 generation2 had been recovered
and verified idle. Its diagnostic reproduced the missing core0 embedding-read
response and left the candidate cold-latched at generation3 with an active
owner. The recovery lock and stable55 backup were retained. The SD-free NVMe
Linux-to-Haiku kexec handoff is verified and remains the recovery route; no
SD-card steps are required. The driver has no verified in-place ASIC reset
and post-reset initialization path yet. No token output, decode rate, warm-run
result, or clean unload has been established; 100 tokens/s remains unmet.
Assistant integration remains deferred. Build and run evidence are in
[`benchmarks/qwen35-dataflow-tag0120-20261121/BUILD.md`](benchmarks/qwen35-dataflow-tag0120-20261121/BUILD.md).

### In-place recovery guard foundation (2026-11-21)

The official `tt-kmd` Blackhole driver exposes an ASIC reset that sends the
PCIe interface timer interrupt after setting a reset marker. Its chardev
serializes the operation, invalidates the reset generation, zaps mappings,
reclaims TLB windows and iATUs, then marks hardware initialization and firmware
readiness as required. A separate POST_RESET wait/poll path gates reuse until
firmware is ready. Sources: [Blackhole reset callback](https://github.com/tenstorrent/tt-kmd/blob/6d84325ad6ba3c032c01adac2be01c9eb642fd1c/blackhole.c),
[reset ioctl lifecycle](https://github.com/tenstorrent/tt-kmd/blob/6d84325ad6ba3c032c01adac2be01c9eb642fd1c/chardev.c),
[PCIe reset marker and timer trigger](https://github.com/tenstorrent/tt-kmd/blob/6d84325ad6ba3c032c01adac2be01c9eb642fd1c/pcie.c).
This is the design reference, not yet a Haiku ASIC-reset implementation. The
new resident proof gate is compiled and unit-tested, and an isolated
fake-PCI-tested helper encodes the three-write reset trigger. Neither one is
connected to a driver operation: they do not reset the ASIC, restore PCI
state, rebuild mappings, prove firmware readiness, or clear the currently
loaded tag0120 guard. A safe port must also account for Haiku's retained Qwen35
owner, host pages, mapped PCI windows, and persistent cold latch. It must not
merely clear the latch or retry the stuck NoC request.

The tag0120 incident above was subsequently recovered. See the latest entry in
`QWEN35_4B_NEXT_SESSION.md` for the newer qualification failure and restoration.
On 2026-11-23 a restricted empty-session reset qualification failed without
recording its failure stage; it retained a cold owner. A later diagnostic
attempt reached firmware reinitialization but its detail did not identify the
failing operation. After full power cycles and verified NVMe-to-Haiku boots,
stable55 was restored, and it reports generation 2,
`cold0 active_owner0`, and no exclusive lock. The new recovery guard is loaded;
the old guard is backed up. This is not a successful no-reboot recovery and
does not establish model correctness or performance. Model-file metadata was
checked, not a fresh full-content hash. No SD cards were used.

### Dense attention CPU F16 arithmetic match (2026-12-05)

An offline replay isolated the warm-context mismatch to dense attention's Q·K
reduction and softmax value scaling. The pinned ARM CPU path uses four groups
of eight F16 accumulators, F16-rounded factors, and half-precision accumulation.
The rewrite now emulates that reduction in `DataflowFlashQkScore` and rounds
the online softmax factors to F16. Against saved layer-3 CPU/TTSim inputs, the
focused row check matched 2,417/4,096 gated context values with maximum error
`5.96046448e-08` and RMSE `1.97990297e-09`. This is an offline numerical
comparison, not an end-to-end token match.

The online value update now uses one fused multiply-add followed by F16
rounding, matching the pinned CPU `ggml_vec_mad_f16` path. The focused row
reference and dense-worker reference now model the pinned four-group F16 Q·K
reduction, F16 softmax factors, and fused value update. The focused dense
attention suite passes under ASan/UBSan, including shard coverage, graph
recording, row arithmetic, worker output, and compile guards. This remains
component evidence: the compact resident TTSim image predates this edit, and
this workspace has no configured Haiku SDK/toolchain to rebuild it. Rerun the
full warm replay against the updated image before claiming the dense-layer
mismatch is fixed. No card was accessed or throughput measured.

The flash score helper is compiled into a separate dispatch object so the
linker places it in the resident image's dispatch region. An initial manual
`-mno-relax` size probe produced `.text=0xed6c`, above the `0xe000` limit.
The compact builder now compiles and links with RISC-V relaxation enabled, and
accepts the resulting direct `jal` calls in its call audit. Running the full
builder with GCC 16 and the test Haiku-header stubs passes its symbol,
instruction, and stack-envelope checks: `.text=51,736` bytes and
`.dispatch=37,648` bytes, both within their fixed linker regions. The actual
configured Haiku cross-toolchain/SDK is not present in this workspace, so this
is a GCC 16 target-toolchain build with stubs, not a Haiku SDK build.

The focused flash decode suite passes, including 120-worker producer/reducer,
full-layer aggregate, and fail-closed image/fixture checks. The first full
32-layer, 428-step TTSim decode completed and produced token `261`, matching
the saved CPU token reference. Its final 2,560-value hidden output did not
match the CPU reference: 2,558 values exceeded tolerance, with maximum
absolute error `0.370739102`. Since the runner was not asked to continue after
that mismatch, it stopped before position one. The token match is useful
end-to-end evidence, but the hidden-state difference and second decode remain
unresolved. No Pioneer hardware was accessed. Two verified warm hardware
outputs, decode throughput, clean unload, and the 100 tokens/s target remain
unverified.

### Warm layer-5 accumulation-order experiment (2026-12-05)

Built the isolated warm layer-5 simulator image with the mounted Haiku
RISC-V toolchain and ran the 13-step fixture across the 120-worker TTSim
configuration. Replacing the serial dot loops with an ARM-style 4x4 FMA
accumulation and pairwise reduction did not change the observed mismatch:
861/2,560 outputs differ, maximum absolute error `8.18222761e-05`, matching
the scalar baseline. Disassembly confirms the image executed separate FMA
accumulators in `DataflowDeltaUpdatePanel`; the changed output differs from the
FMA-only candidate in 2,148/2,560 rows, but by at most `4.76837158e-07`.
Accumulation order therefore does not explain the warm-reference error. The
experiment was reverted. Next isolate GDN gate/update intermediates against
the saved CPU trace before another arithmetic change. TTSim reported
`29,900,000` instructions over `211.8` simulated seconds (`141.2 KHz`), which
is not decode tokens/sec. No Pioneer hardware was accessed.

### Dense-attention F16 full-replay check (2026-12-06, CPU mismatch)

The compact simulator-only candidate ran the 32-layer, 428-step fixture on
120 workers. Its command-line comparison files were from
`full-run-diagnostic/`, a previous TTSim replay (tokens `261` and `1850`), not
the independent CPU oracle. The run therefore established replay consistency,
not CPU correctness. Position zero returned token `261`, but its saved final
hidden tensor is byte-identical to the old TTSim output and differs from the
CPU oracle in all 2,560 values (maximum error `0.370739102`, RMSE
`0.081839131`). The CPU oracle's position-zero token is also `261`.

The first-position worker audit and state-layout checks passed. The captured
state has 24 D files (2,097,152 bytes each), 24 H files (98,304 bytes each),
8 packed K files (4,096 bytes each), and the complete-worker marker. Its 56
state files are byte-identical to the prior TTSim state. Comparing against the
CPU state consumed by position one still shows the first recurrent-state
divergence at layer 8 (conv max `0.0408887863`, delta max `0.0306868553`). In
the CPU graph, `conv_states` is selected from recurrent memory before the
separate `conv_state_update`, so this is the position-one input state. A
focused comparison of the saved layer-0 state found 7,318/24,576 convolution
values and 496,389/524,288 delta values differ, with maximum absolute errors
`7.62939453e-06` and `1.07288361e-06` respectively. The largest convolution
difference is at flat index 18,551; the largest delta difference is at index
373,680. These counts confirm the drift is widespread but small before the
later layer-8 divergence; they do not identify the arithmetic source or
establish a correctness fix.

Position one was stopped after capturing warm layers 0–7 because the current
candidate already failed the CPU final-hidden comparison. The correctly
prefixed CPU outputs show warm layers 0–1 within `9.53674316e-07` maximum
error, then layer 2 first diverges (`0.00576853752` max, `0.000647043272`
RMSE); layer 7 is `0.0231342316` max / `0.00348527373` RMSE. The CPU
position-one token is `89598`; this run did not reach a warm token or final
hidden result. The dense-attention change did not improve the end-to-end
position-zero output. Future full replays must use the CPU oracle's
`layer31.bin`, `position1-layer31.bin`, `token.txt`, and
`position1-token.txt`, not the prior TTSim diagnostics.

No Pioneer hardware was accessed. This is not a Haiku-loadable image and
produces no hardware timing, unload evidence, or decode-rate result.

### Warm layer-25 matched-input replay (2026-12-06)

The isolated warm layer-25 fixture was audited against its original full-run
records and replayed on all 120 TTSim workers. The simulator input was the
exact TTSim layer-24 output; the CPU oracle imported that same activation and
the saved first-position recurrent state. All 2,560 layer outputs match the
independent CPU reference within `1.43051147e-06` maximum absolute error. The
fixture's terminal record intentionally faults after the result is captured.
TTSim reported 23,800,000 instructions over 173.0 simulated seconds; this is
not decode tokens/sec. This matched-input layer pass does not resolve the
known full warm-decode divergence. No Pioneer hardware was accessed.

### Warm layer-26 matched-input replay (2026-12-06)

The isolated warm layer-26 fixture passed its record/layout audit and ran on
all 120 TTSim workers. As in layer 25, the CPU oracle used the exact preceding
TTSim activation and the saved first-position recurrent state. All 2,560
outputs match within `9.53674316e-06` maximum absolute error. The terminal
fixture record intentionally faults after output capture. TTSim reported
23,800,000 instructions over 173.4 simulated seconds; this is not decode
tokens/sec and does not establish a correct end-to-end warm decode. No Pioneer
hardware was accessed.

### Matched-state warm layers 1–2 diagnosis (2026-12-06)

The full warm replay's layer-2 mismatch was reproduced with isolated
same-input references. When the CPU oracle imports the exact TTSim layer-1
activation and first-position state, simulated layer 2 matches all 2,560 CPU
outputs within `1.63912773e-07` maximum absolute error. Against the ordinary
CPU warm trace, the same TTSim layer-2 output differs by `0.00576853752`
maximum / `0.000647043272` RMS; the CPU layer-1 activation entering that path
differs from the TTSim activation by only `9.53674316e-07` maximum.

With the exact TTSim layer-0 output and first-position layer-1 state injected,
the CPU layer-1 output differs from TTSim by `2.38418579e-07` maximum, and
both resulting layer-1 convolution and delta states are byte-identical. The
large layer-2 boundary error therefore disappears when its input activation
is matched; it does not indicate a layer-2 recurrence failure. The remaining
issue is the small upstream hidden-activation numerical difference and its
sensitivity through later layers. All checks were simulator/offline oracle
work; no Pioneer hardware or throughput was measured.

### First-position layer-0 hidden and state comparison (2026-12-06)

Compared the captured TTSim first-position recurrent state with an independent
CPU two-position run from the same pinned GGUF. At layer 0, the hidden output
differs by at most `2.38418579e-07` (RMS `2.28549435e-08`); the 24,576-value
convolution state differs by at most `7.62939453e-06` (RMS
`2.97774442e-07`), and the 524,288-value delta state by at most
`1.07288361e-06` (RMS `3.98254382e-09`). These are small numerical differences,
but the state is not byte-identical. This refines the earlier layer-8
observation: layer 8 is where a large recurrent-state divergence first
appears, while smaller layer-0 rounding differences are already present.
Their effect on the later Q8_0 threshold remains to be controlled. This is
offline CPU/TTSim evidence only; no card execution or throughput was measured.

### Layer-2 Q8_0 threshold reproduced (2026-12-06)

Compared fresh CPU traces for layer 2 with ordinary CPU warm activations and
with the exact TTSim layer-1 output. At normalized activation lane 192, the
inputs are `1.30385470` and `1.30385458`; the `1.19e-07` change flips exactly
one Q8_0 quantized lane (`83` versus `82`). The 32 block scales are unchanged.
The corresponding CPU Q8_0 Alpha projection changes by up to `9.29534435e-04`
and Beta by `5.29646873e-04`. The layer-2 matrix and recurrence checks already
pass when both sides receive the TTSim activation. This confirms that the
large downstream error is triggered by one upstream near-threshold value;
the unresolved work is matching the small layer-0/1 hidden arithmetic closely
enough to control that threshold. This is CPU/TTSim diagnostic evidence, not
hardware inference or throughput.

### Position-zero exact-input layer continuation audit (2026-12-06)

The full-prefix 120-worker TTSim run now has provisional snapshots through
layer 9. Each TTSim layer output was independently checked by feeding its
captured input layer output into the standalone CPU oracle, then comparing the
following layer boundary. Layers 1 through 9 pass the existing layer-slice
tolerance: maximum absolute errors are `2.38418579e-07` (layer 1),
`9.53674316e-07` (layer 2), `5.72204590e-06` (layer 3),
`1.19209290e-06` (layer 4), `4.76837158e-07` (layer 5),
`1.19209290e-06` (layer 6), `1.37090683e-06` (layer 7),
`1.19209290e-07` (layer 8), and `6.55651093e-07` (layer 9). Layer 0 was
the injected exact replacement. This shows that the large independent-reference
error first seen at layer 6 is not reproduced when that layer receives the
TTSim hidden input; later individual layer boundaries likewise pass on their
captured inputs. The full-prefix boundary errors still grow after small
upstream differences, consistent with the already reproduced quantization
threshold sensitivity. The exact arithmetic source of the early rounding
difference and its impact on warm generated text remain unresolved.

Artifacts are under `/private/tmp/q35-q4-position0-full-prefix-snapshots-20261206`
and `/private/tmp/q35-cpu-exact-sim-layer*-to-layer*-20261206`. The main
two-position decode replay and full-prefix snapshot replay remained active
during this audit. These are offline CPU/TTSim correctness checks only; no
Pioneer hardware execution, valid warm generated output, or throughput was
measured.

### Exact-input layer continuation extended through layer 13 (2026-12-06)

The same position-zero TTSim snapshots were continued through the standalone
CPU oracle with each preceding Tensix hidden output injected as the layer
input. Layers 10, 11, 12, and 13 pass the existing slice tolerance with
maximum absolute errors `1.90734863e-06`, `5.06639481e-07`,
`2.38418579e-07`, and `1.19209290e-07`, respectively. Combined with the
previous layer-1-through-9 audit, every checked individual layer boundary
through layer 13 passes when fed the exact TTSim hidden input. This does not
resolve the independent-reference drift after accumulated small rounding
differences, nor prove the recurrent state or warm position-one output across
the complete model. The remaining layers are being audited as their live
snapshots arrive. No hardware or throughput was measured.

### Exact-input layer continuation extended through layer 16 (2026-12-06)

The live position-zero TTSim snapshots and exact-input CPU continuations now
pass through layer 16. Layers 14, 15, and 16 have maximum absolute errors
`1.75088644e-07`, `1.90734863e-06`, and `1.19209290e-07`, respectively,
within the existing layer-slice tolerance. The audit is still running through
the rest of the 32-layer stack; the independent full-prefix accumulated drift
and warm generated output remain unresolved.

Source inspection confirms the projection worker has a compile-time requirement
for a Tensix matrix engine and invokes `TensixMatmul`; the matrix path reads the
Tensix dot-result registers. The graph declares 120 Blackhole cores. This
verifies the intended code path and core geometry, not execution on the P100A.
No Pioneer hardware or throughput has been measured.

### Position-zero exact-input continuation through layer 25 (2026-12-06)

The live 120-worker full-prefix TTSim run has produced snapshots through layer
25. The independent CPU continuation receives each preceding TTSim hidden
output as its exact input. Layers 17 and 18 pass with maximum absolute errors
`2.98023224e-07` and `7.62939453e-06`; layer 19 fails at 357/2,560 values with
maximum absolute error `4.89577651e-05`; layers 20 through 24 pass with maximum
absolute errors `4.76837158e-07`, `4.76837158e-07`, `7.62939453e-06`,
`3.81469727e-06`, and `2.86102295e-06`; layer 25 passes with maximum absolute
error `1.90734863e-06`. Thus the dense layer-19 mismatch remains even with its
exact TTSim input, unlike the upstream accumulated-drift cases. The audit
continues through the remaining layers.

The separate full two-position TTSim replay completed after a long final RMS
step. It emitted tokens `261` and `89598`, both matching the CPU argmax
references, but is diagnostic-only: the second-position final hidden output
differs at 2,558/2,560 values, with maximum absolute error `0.191139668` at row
2196. The simulator reported 1,553,600,000 instructions over 11,546.6 simulated
seconds (134.6 KHz); this is simulator execution rate, not decode tokens/sec.
Because the full hidden-state comparison fails, this does not qualify as valid
warm model output. No Pioneer hardware, physical throughput, or unload has
been verified.
