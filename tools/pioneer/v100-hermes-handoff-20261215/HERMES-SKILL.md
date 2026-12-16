---
name: pioneer-qwen35-seam-analysis
description: Use for Pioneer Qwen35 seam/boundary numerics analysis.
version: 1
author: Hermes Agent
license: MIT
metadata:
  hermes:
    tags: [pioneer, haiku, qwen35, numerics, simulator, ttsim]
    related_skills: [github, codebase-inspection]
---

# Pioneer Qwen 3.5 4B seam / boundary numerics

## When to use

Working on why a specific layer-to-layer boundary in the 32-layer Qwen 3.5 4B
simulator passes or fails the same-input audit, quantifying Q8_K activation
rounding-boundary risk, extending `q35-rank1-fit` / the seam census tools, or
writing a `tools/pioneer/benchmarks/*` evidence note for that analysis.

Simulator and CPU-oracle work only. Never present a simulated or host result as
physical-card evidence, and end every generated artifact line with
`NO HARDWARE, NO THROUGHPUT`.

## Layout

- Repo: `/home/jon/haiku-p100a-hermes` (branch `hermes/p100a`). Read
  `HERMES-CHECKPOINT.md` first, then `git status --short`.
- Sim tree: `/home/jon/pioneer-sim-env/` — `models/`, `snapshots/q35-pair-full-linux-1/`,
  `fixtures/`, `refs/`, `audit-out/`, `seamtrace-*/`, `slice-evidence/`, `sim-out/`,
  `build/`, `llama-build/` (static ggml+llama), `logs/`.
- Evidence notes: `tools/pioneer/benchmarks/qwen35-<topic>-<yyyymmdd>/EVIDENCE.md`;
  hash every artifact with a self-excluding `SHA256SUMS.txt`:
  `find . -type f ! -name SHA256SUMS.txt | sort | xargs sha256sum > SHA256SUMS.txt`.

## Pipeline

1. CPU oracle per boundary, same-input condition:
   `q35-llama-layer-reference <gguf> <outdir> --replace-layer N snapshots/.../layerN.bin --trace-layer N+1`
   (batched by `run_seam_traces.sh`, `-P 6`).
2. Boundary audit: `sh run_full_audit.sh <token>` → `audit-out/*/summary.json`. Pass rule
   is per-row `|got-want| / max(1,|want|) <= 2e-5` in
   `pioneer_qwen35_ttsim_service_test.py:compare_recorded_layer`; failing checks store
   text in `detail`, passing ones `max_absolute_error`.
3. Rounding-boundary census + realised flips:
   `tools/pioneer/tests/pioneer_qwen35_seam_tie_census.py {census,validate,selftest}`.
4. Exact counterfactual: `tools/pioneer/tests/pioneer_qwen35_projection_rank1_fit.cpp`
   → `build/q35-rank1-fit` via `sh build_rank1_fit.sh`. Modes: `--list`, `--selftest`,
   positional fit, `--seam`, `--q8k-selftest`.
   `--seam`'s `<delta>` MUST be the O-projection OUTPUT difference (isolated slice replay
   export minus `trace-attn_residual-N.bin`). Feeding a full layer-boundary capture
   difference instead keeps the seam prediction L2 identical but inflates the observed D
   ~7x, so "explained energy" collapses to ~0.02 and cos^2 to ~0.01 and the flip looks
   unexplained when it is in fact exactly explained (correct frame: residual 1e-6,
   0 rows over 2e-5). The in-run seam export carries only the projection INPUT, so
   predicate (iii) of the gate policy cannot be evaluated in-run for a new prompt; a
   slice fixture per prompt would be needed.
5. Offline gate for both quantiser mirrors plus the published evidence directory:
   `sh tools/pioneer/tests/run_pioneer_qwen35_seam_risk_tests.sh`.
5b. Host-only refresh of flip measurements, no simulator run:
   `bash refresh_validate_exports.sh <layers>` — picks the same file pairs as
   `run_seam_counterfactual.sh` and writes `slice-evidence/export-pairs.txt`
   (layer, export path, sha256). Card-quantiser differential over all exports:
   `bash run_q8k_differential_all.sh`.
5d. Dense seams (layers 3,7,...,31) device export path — added 2026-11-28, evidence
   `tools/pioneer/benchmarks/qwen35-seam-dense-oproj-20261128/`: the slice fixture now
   also matches the `AttentionOut` invocation (`outputRows==Hidden`,
   `inputs==inputRows==4096`, `inputBase==0`, input rowspace == Up workspace, 9216 rows)
   and exports rows [0,4096); recurrent keeps rows [4096,8192) of the 8192-row QKV space.
   The `A`-fragment contract in `pioneer_qwen35_ttsim_service_test.py` is width-4096 either
   way, so the runner needed no change; the auditor crops from the per-kind base.
   Batch drivers: `run_dense_risk_slices.sh <layers>` (gen+audit+sim+validate, uses
   `trace-attn_gated-<layer>.bin`) and `run_dense_seam_counterfactual.sh` (tensor
   `blk.N.attn_output.weight`). Merging published + dense batches:
   `merge_seam_counterfactual.py`, then `seam_risk_table31.py` / `flip_rate_arithmetic31.py`
   / `seam_margin_shift31.py` (all-31 join schema `q35-seam-risk-join-2` with per-layer
   `seam` key). Never mix stage names across kinds when validating a seam.
5e. Deep warm (position >= 2) dense-attention replay pipeline, added 2026-11-29:
   `sh deepchain_run.sh` builds the chain-mode oracle ISOLATED in
   `$root/deepchain/build`, proves pos0 byte-identity vs published refs, refuses
   malformed `chain N` forms (rc 2), then writes `$root/deepchain/chain-32/` with
   `pos<P>-layer<L>.bin`, `pos<P>-token.txt`, and per dense layer
   `pos<P>-dense-{k,v,gated,residual}-<L>.bin` (Kcur/Vcur 1024 F32, attn_gated 4096,
   attn_residual 2560). `pioneer_qwen35_deep_kv_builder.py <chain> <P> <outdir>`
   assembles 131072-B `K-layer<L>.bin` images (8 head rows x 32 slots x 512 B,
   oracle F16-rounded history in slots <P, zeros at and beyond P; device KV row
   stride is 16384 = the whole context, head-major). Runners:
   `bash run_deep_warm.sh <L> <P>` (simulator replay with
   `--recorded-warm-position P`, exports `position<P>-*` windows + seam, prints
   device-vs-oracle seam delta), `bash run_attention_emulator.sh <L> <P>` (auto
   deep paths for P>=2), `python3 analysis/attn_f64_ref.py <blob> <dev> <orc>`.
   `bash batch_deep.sh` fills `deepwindow/summary.txt` and is resumable (skips
   combos already in the summary; run_deep_warm skips when the seam exists).
   Measured: layer 3/7 at P=17,31 the emulator reproduces the device seam
   BYTE-FOR-BYTE and device-vs-F64 max abs ~1e-6 (F32 epsilon) vs oracle-vs-F64
   ~7-11e-4 — deep positions discriminate the rounding sources exactly like P=1.
5f. Deep warm GDN (linear-attention) replay, added 2026-11-29, evidence
   `tools/pioneer/benchmarks/qwen35-gdn-deep-position-20261129/`: the chain oracle
   takes trailing `--with-gdn-state` and adds `pos<P>-gdn-{conv-state,delta-state,final,residual}-<L>.bin`
   for the 24 recurrent layers (24576/524288/4096/2560 F32; capture-only via the
   same ask-callback — build_rs is a VIEW, so capture is inert, proven 130/130).
   `pioneer_qwen35_deep_gdn_state.py <chain> <P> <out> [layers]` writes whole-live-state
   `H-layer<L>.bin`/`D-layer<L>.bin` images (no per-slot assembly, no separate P=1
   convention for GDN). Driver `bash run_gdn_deep.sh <L> <P>` (honours
   GDN_OUT_ROOT / GDN_STATE_ROOT for fresh rerun roots); batch `batch_gdn2.sh`.
   Runner `validate_recorded_state_layout` accepts optional mirror kinds 'C'/'S'
   (the ping-pong READ slots) beside their primary; import writes the same payload
   to both. Device-vs-oracle at P in {1,17,24,31}: 1.5e-07..5.2e-06 max abs, no
   oracle-kernel pathology (unlike dense softmax), all reruns byte-identical.
   Wide matrix (`batch_gdn_wide.sh`, classifier `gdn_wide_classify.py`,
   package check `gdn_pkg_verify.py`) closed all 23 deep-testable layers at
   P=17/24: 38/42 pass; the 4 rc=1 are single seam Q8_K tie-flips, fully
   explained — see findings-20261129-gdn-deep.md.
   CAUTION: the fixture tool must be the parity-mirror build
   (`deepgdn/build/q35-layer-slice-fixture`); old warm GDN fixtures live in
   `fixtures/slice-gdn-*-warm-1.preparity` and are invalid for even positions.
6. Oracle grammar additions must be excluded from the positional `--replace-*`
   parse block (`&& !chainSteps && argc>option`), or any new trailing mode is
   swallowed and dies with rc=2 and an empty log. Capture additions must keep the
   `ask` return and the size validation in sync, and a chain run's pos0 outputs
   must byte-match the published refs — that is the capture-inertness proof.
5c. `census --json` refuses to overwrite (open mode `x`): `rm -f` the target first.
   The published census runs *unfiltered* (no `--names`), covering every
   quantisation-eligible stage: 451 seam vectors over 18 stage names.
6. Architecture: layers 3,7,11,…,31 are standard (dense) attention; the rest are
   linear attention. Name a seam by **what the quantiser reads**, not by the stage that
   shares the projection's name: the dense O-projection input is the 4096-wide
   `attn_gated` stage (`io.Project(layer, AttentionOut, work.gated, DenseHeads*width, …,
   Hidden)`, `DenseHeads=16`, `DenseHeadWidth=256`), while `attn_output` (2560) is the
   Hidden=2560). The linear-attention analogue is `final_output` (4096) feeding
      `blk.N.ssm_out.weight`.

See `references/findings-20261127.md` for the measured results and open items,
`references/findings-20261128-dense.md` for the all-31 completion state,
`references/findings-20261129-warm.md` for the warm position-one attention defect and
the three causes already excluded, and `references/findings-20261129-deep-warm.md`
for the position-17/31 full-context validation (device exact at depth; P=1 slot-pack
scare explained as input drift), and `references/findings-20261129-gdn-deep.md`
for the GDN both-parity matrix and the conv/delta ping-pong import defect + fix.

## Numerics rules that cost time once

- The recurrent CONV HISTORY and DELTA STATE panels PING-PONG: the device reads
  slot `position & 1` and writes the other (`ConvProgram.h:136`,
  `DeltaProgram.h:229-230`). A warm layout exported from a position-zero record
  pins only the slot that record WROTE (slot 1), so even-position replays import
  into a slot they never read: symptoms are rel error ~0.9 with zero exact lanes
  at every seam, while all odd positions pass. Always mirror both slots when
  importing state for arbitrary replay positions.

- Unit is the **code step** of the element's own Q8_K block: product `x·127/amax` against
  half-integers, so margin ∈ [0, 0.5]. Python `math.ulp` is binary64 and gives nonsense
  here — round every intermediate with explicit binary32.
- `quantize_row_q8_K_ref`: first strictly-greatest |x| wins ties; `iscale = -127/maximum`
  (signed), `d = 1/iscale`, code `= MIN(127, nearest_int(iscale·x))` ties-to-even
  (`std::nearbyint` under default FE_TONEAREST). A drifting block max shifts *every* code
  in that block, so compare block scales too, not only the element.
- The flip test is **directional**: margin is the distance to the next half-integer in the
  direction the element actually moved. Absolute near-ties routinely pass (an element
  3.8e-06 from a boundary can drift away from it), so a distance-only gate is wrong.

- GGUF tensor streaming must seek to `gguf_get_data_offset(ctx) +
  gguf_get_tensor_offset(ctx, index)`; without it rows decode from the wrong file position
  and the output is NaN/garbage rather than an obvious error.

## Session and shell constraints

- In unattended (`-q`) sessions both `execute_code` and `python3 -c`/`-e` are blocked.
  Write a temp `.py` file (scratch dir) and run it.
- Repo shell scripts run under `sh`/dash: `export -f` fails (`Illegal option -f`), and
  `$(CDPATH= cd -- ...)` needs the space after `CDPATH=`. Invoke bash-only helpers with
  `bash` explicitly.
- Foreground terminal caps at 600 s; longer batches get promoted to background with
  `notify_on_complete` — do not re-run them, poll instead. `notify` is rejected unless
  `background=true` is also passed, and a plain foreground call dies at the default
  180 s, which silently kills a multi-hour capture: launch long runs with
  `background=true` (or `setsid nohup ... &`). A tool-level timeout (even one you set
  below the cap, e.g. 420 s) kills the wrapper but can leave batch children running:
  a resumed batch then races the orphan over the same blob/summary paths and writes
  bogus DIFFERS rows. After any timeout/kill, wait for full quiescence
  (`pgrep -f <pattern>` == 0), verify verdicts from the artifacts (cmp the seam) and
  purge suspect summary rows before resuming.
- In `set -eu` shell scripts, `[ -d x ] && rm -f x/*` ABORTS the script when x does
  not exist (test status becomes the statement status on the false short-circuit).
  Use `if [ -d x ]; then ...; fi`. Same family: a batch invoking `"$root/script.sh"`
  without the exec bit records 'Permission denied' into the captured output, which
  grep-based classifiers misreport as a numerical DIFFERS — chmod +x every driver.
  When a result is suspicious, rerun that one case manually before believing it.
- The user's `llama-server` routinely holds ~250 GB of the 503 GB box, so the systemd
  `user.slice` OOM killer claims the oracle trace children (18 `oom_kill`s seen). Cap
  `-P` at 2 when a simulator capture is live, and after any parallel trace batch verify
  every `boundary-NN/trace-<stage>-<layer>.bin` exists — an empty dir with a written
  `oracle.log` is the killed-child signature.
- `rm -rf`, `find -delete` and `xargs rm` are refused unattended; move stale scratch
  directories aside (`mv`) and bump the output tag rather than deleting.
- In-run seam capture of one 32-layer decode is ~4.5 min/layer (~2.4 h) single-core.
- After rebuilding an analysis tool, re-run its previously documented invocation and
  require byte-identical output before trusting a new mode. That check caught a real
  regression (dropped seek) in `q35-rank1-fit`.
- `build_oracle.sh` ignores any `out=` you pass: it hard-codes `$sim/build`, so
  rebuilding replaces `$sim/build/q35-llama-layer-reference` in place, which is the
  executable many scripts reference. Check `sha256sum` before and after, keep the
  pinned historical copy (`q35-llama-layer-reference.b<bash>`) untouched, and prove
  behavioural invariance by replay instead of trusting the path.
- Extending the oracle argument grammar: strip optional trailing `--flag value` pairs
  into the existing local `std::vector<char*> arguments` *before* the positional arity
  checks, so every historical arity stays byte-identical. When a `nullptr` sentinel is
  pushed, set `argc` to `size() - 1` — counting the sentinel makes every new form fail
  with `rc=2` and an empty log.
- `xargs -P N -I{} bash -c 'fn {}'` children do **not** inherit the parent's `set -e`,
  so a failing oracle invocation looks like a completed run with a zero-length log.
  Every batch loop must check the exit status and the expected output file inside the
  function.
- llama.cpp refuses a decode whose position does not advance past what the KV cache
  holds (`llama_decode` returns -1), so a warm token cannot be pinned back to an
  earlier position; forward pinning works and `llama_batch_init` + explicit
  `pos/n_seq_id/seq_id/logits` is the way to build such a batch (the struct field is
  `embd`, and `seq_id` is `llama_seq_id **`).
- Do not rewrite an existing source file from partial reads; read it end to end first, or
  extend it with targeted `patch` calls.
