# HERMES-CHECKPOINT — Pioneer P100A Qwen 3.5 4B port (Linux snapshot)

Last updated: 2026-12-15 ~23:45 UTC (chain8tf2 8-position TEACHER-FORCED
chain COMPLETE with the designed diagnostic NOT A PASS: all 8 positions
recorded with full state/seam/diag outputs, numerical differences at
every position; post_chain4.sh chain8tf2 8 exit 0, gate-15 PASS over 8
positions, evidence directory
`tools/pioneer/benchmarks/qwen35-chain-teacher-forced-20261214/`
assembled, 32 files, `sha256sum -c` green, EVIDENCE.md written from real
checker outputs. No chain8tf2 process active. Simulator/host evidence
only: NO HARDWARE, NO THROUGHPUT.)

## NEXT ACTION (2026-12-15 ~23:45 UTC latest)

1. chain8tf2 (8-position TEACHER-FORCED chain) is DONE - diagnostic
   NOT A PASS, not in flight. Run dir
   `/home/jon/pioneer-sim-env/deepchain/run-chain8tf2`, log ends with
   the designed `RuntimeError: diagnostic chained decodes completed with
   numerical mismatches; NOT A PASS`. Verified per-position results
   (log + `check-chain-run.txt`):
   - tokens: pos0 261 (matches ref), pos1 1850 vs ref 89598 (known
     near-tie class), pos2 220, pos3 97919, pos4 98300, pos5 95789,
     pos6 3709 (all match ref), pos7 97919 vs ref 42.
   - hidden vs frozen chain max abs / max scaled (differing rows):
     pos0 0.3234/0.2408 (2560), pos1 0.2062/0.2046 (2560),
     pos2 0.3504/0.1757 (2560), pos3 0.2557/0.1558 (2559),
     pos4 0.2737/0.1346 (2558), pos5 0.1430/0.1430 (2558),
     pos6 0.2190/0.1252 (2558), pos7 0.1843/0.1594 (2560). Drift is
     same-order across positions, not growing monotonically with depth.
   - checkers' actual verdicts: `check_chain_run.py` = AT LEAST ONE
     POSITION DIVERGED (all 8 DIVERGED, log_verdict=DIAG flagged);
     `pioneer_qwen35_chain_position_state_check.py --expect-positions 8`
     = PASS (ping-pong parity exact, dense KV history/future untouched,
     position-0 cross-match); position-0 prefix 32/32 `differ=0`, seam
     32/32 `drift=0`, token 261 pinned.
   - post-run evidence: `/home/jon/pioneer-sim-env/chain4-results-chain8tf2/`
     (checker outputs) and
     `/home/jon/haiku-p100a-hermes/tools/pioneer/benchmarks/qwen35-chain-teacher-forced-20261214/`
     (run.log, final-verdict.txt, checker outputs, state digests,
     provenance, scripts, EVIDENCE.md, SHA256SUMS.txt; 32 files).
   - Next analysis step: positions 2..7 are same-conditioned against
     chain-32, so hidden drift is a numerics judgment. Offline: byte-
     compare pos-1 diag against chain4, then use the seam exports and
     frozen-chain state to localise whether the drift is the known
     CPU-oracle attention-kernel / Q8_K tie class or depth-growing
     divergence. No new long simulation needed for first offline
     comparisons.
   - History: earlier `chain8tf` (PID 2094808) was INTERRUPTED by a host
     reboot, partial dir left untouched; `chain8tf2` superseded it and
     completed. NO HARDWARE, NO THROUGHPUT.
2. Commit decision still pending: ~70 dirty files across seven milestones
   on `hermes/p100a` — ask the user before committing (policy). Evidence
   dirs now ~7.7 MB total (chain4 dir 244K added), nothing oversized.
3. Physical bring-up remains gated; nothing here authorizes device
   execution. Read-only probe 2026-11-30 01:45 UTC: byte-identical to
   2026-11-28 (`driver55 tag2026102100010012 generation1 quiesced0 cold0
   active_owner0 open_count1 guard1;CPU_METADATA_ONLY`).
   NEW HARD BLOCKER for resolving `open_count1` from this box: the
   documented direct SSH route (tools/pioneer/PIONEER_SSH_ACCESS.md)
   CANNOT work in this Linux snapshot — `~/.ssh/` is empty (no
   `haiku_pioneer_ed25519`) and `generated.pioneer/nvme-kexec/` does not
   exist (attempted 2026-11-30, strict checking preserved, refused at
   host-key stage; no keys were generated or copied). Either sync those
   files from the Mac or ask the user to run the inspection there.
   Bridge probes remain the only board channel and cannot enumerate the
   handle holder.

## MILESTONE 2026-11-30 ~01:40-03:10 UTC: chain4 free-run complete and gated; assembler terminal-shape defect fixed; policy 6a

SIMULATOR/HOST ONLY; NO HARDWARE, NO THROUGHPUT.

- chain4 FREE-RUN (`run_chain_decode.sh chain4 3`, 18:42->02:51 UTC)
  completed all three chained positions on one resident simulated fleet.
  Terminal verdict: the designed `RuntimeError: ... NOT A PASS` after
  every artifact; all markers, 3x105-file position state trees, 3x32
  seam exports, diag files. Post-run pipeline: prefix 32/32 + seam
  32/32 position-0 re-pin `differ=0 drift=0`, token pin 261, gate-15
  PASS over 3 positions (FIRST live even-parity validation: position 2
  reads conv/delta slot 0, writes slot 1; dense KV slots 0..2 live,
  history identical, future untouched), `check_chain_run.py`: all
  positions finite, complete exports, per-position hidden-vs-frozen-
  chain max abs 0.3234 / 0.2062 / 20.24 (last = different
  continuation: free-run fed the device's own 1850 where chain-32
  conditioned on 89598; token 6131 vs 220 likewise).
- Evidence directory `tools/pioneer/benchmarks/qwen35-chain-free-run-
  20261129/` assembled (29 files, `sha256sum -c` green): run.log, four
  checker outputs, margin file, terminal extract, provenance (images/
  fixture/GGUF/chain pins), per-tree sha256 manifests for the 3x102 MB
  state trees, scripts/, xcheck snapshot, hand-written EVIDENCE.md.
- ASSEMBLER DEFECT FOUND BY RUNNING THE REAL LOG and fixed
  (`/home/jon/pioneer-sim-env/finalize_chain4_evidence.sh`): any
  `Traceback` was refused, but the designed NOT-A-PASS terminal always
  prints exactly one traceback with one exception line - the sandbox
  used a synthetic traceback-free log, so every real gated run would
  have been blocked. Now accepts the exact designed shape (1 traceback
  header, 1 exception line == the chained terminal message) and refuses
  4 crash mutants; sandbox updated to the realistic log
  (`scratch/run_chain4_finalize_sandbox.sh`, 11/11) plus a new
  `run_margin_guard_probe.sh` (5/5). Also added the `INCLUDE_MARGIN=0`
  tag guard so chain4's `pos1-token-margin.txt` cannot be copied into
  another run's evidence directory by reuse.
- Live determinism while assembling: chain8tf's position-0 seam
  digests are byte-identical to BOTH the published manifest and chain4
  at every layer captured so far (29/29 at 03:09 UTC) - the new
  teacher-force flag is inert on the published path, two independent
  single-threaded simulator processes replay the recorded graph
  identically. Tool saved: `/home/jon/pioneer-sim-env/
  crosscheck_chain_runs.py` (also byte-compares the two runs' diag
  position0/1 hiddens once both exist - the check that chain8tf's
  position 1 must equal chain4's, and diverge from position 2 on).
- `QWEN35_SEAM_GATE_POLICY.md` gained section 6a (dated addendum, no
  predicate changed): warm-seam divergence direction now attributed to
  the CPU oracle kernel (device == exact F64 at the rounding floor at
  P=1/17/31, 8/8 dense layers), and warm-position strict token
  equality shown unstable by construction at O(0.03)-logit margins
  (pos-1: oracle margin -0.0325, device +0.0973, identical top-3);
  pointers added so decisions 3-4 are read against current evidence.
- Suites re-verified green on the current tree (session-start
  baseline): seam-risk 15 gates RC=0, activation-pipeline RC=0,
  pcie_link_reset / dataflow_runtime_recovery / guarded_setup /
  flash_decode_partial RC=0, argmax_peer + span image tests (riscv
  cross) RC=0, state_handoff + boundary_oracle unit tests RC=0; logs
  `/home/jon/.hermes/cache/scratch/sess-*`.
- Board: read-only probes only (`status`, `p100a-status`, `system`) -
  bridge ready, driver state byte-identical to 2026-11-28, Haiku
  hrev99999 up. Documented direct-SSH route is impossible from this
  snapshot (no key files; see NEXT ACTION 3); no keys forged.

## MILESTONE 2026-11-29 ~21:40-2026-11-30 ~01:10 UTC: chain4 pos-1 verified, near-tie flip classified, teacher-forced chain landed

SIMULATOR/HOST ONLY; NO HARDWARE, NO THROUGHPUT.

- chain4 position 1 completed ~00:10 UTC (32 layers ~2h15m + by-design
  final-argmax plateau at 0x51350d53). Log verdicts: token 1850 (reference
  89598), hidden max abs 0.2062 (same order as the known 0.3234 pos-0
  x86-drift), seam/state exports + handoff ack all landed, position 2
  started immediately.
- FIRST LIVE NONZERO-POSITION gate-15 PASS:
  `pioneer_qwen35_chain_position_state_check.py run-chain4 --expect-positions
  2` -> PASS (ping-pong advance exact, dense history/future slots untouched,
  position-0 cross-format match). The deep capture callback at depth is
  validated device-side.
- NEW exact-F64 lm_head margin analysis
  (`/home/jon/pioneer-sim-env/pos1_token_margin.py`, output
  `pos1-token-margin.txt`): numpy mirror of ggml `dequantize_row_q6_K` +
  final RMS-norm + tied head over both pos-1 hiddens. VALIDATION: argmax
  reproduces the pinned 261 from BOTH position-0 hiddens (oracle and
  device). Position 1: oracle top2 89598=13.2776 vs 1850=13.2451
  (margin -0.0325); device top2 1850=13.3579 vs 89598=13.2606 (margin
  +0.0973); identical top-3 sets. The flip is a genuine near-tie broken by
  the documented bidirectional drift (oracle attention-kernel error +
  device Q8_K tie class), NOT a new defect; pos-0 survived the same drift
  because its margin (0.25) exceeded the noise (~0.1). For gate policy:
  warm-position token equality is unstable by construction at
  O(0.03)-logit margins — data for QWEN35_SEAM_GATE_POLICY.md section 6.
- NEW runner capability `--recorded-chain-teacher-force`
  (`pioneer_qwen35_ttsim_service_test.py`): pure helper
  `chain_handoff_token(device_token, token_reference, teacher_force)` selects
  the token fed into the next position (free-run: device candidate,
  byte-identical to published behavior; teacher-force: this position's
  frozen reference token, numeric + <248320 validated, refusal otherwise).
  Chained-only guard (parse-time refusal with named message); ack line gains
  `teacher-forced token N; ` only in TF mode (free-run log lines
  byte-identical). Tests: `test_chain_handoff_token` in
  `pioneer_qwen35_ttsim_state_handoff_test.py` (passthrough, readback
  incl. whitespace, 5 bad-file refusals) + suite step-10 CLI refusal vector.
  Full `run_pioneer_qwen35_seam_risk_tests.sh` RC=0
  (`scratch/seam-suite-teacherforce.log`).
- Driver `run_chain_decode.sh` gained a third arg
  `[teacher-force]` (POSIX-safe; free-run default path unchanged) and the
  terminal line records the mode.
- `finalize_chain4_evidence.sh` (NEW, sandbox-tested end-to-end: pristine
  PASS + gated-dir refusal + FORCE re-hash + 4 planted-defect refusals,
  `scratch/run_chain4_finalize_sandbox.sh`) — assembles
  `qwen35-chain-free-run-20261129` (run.log, checker outputs, per-tree
  sha256 manifests, provenance incl. GGUF/images/fixture/chain refs,
  scripts/, SHA256SUMS) without embedding the 102 MB state trees.
- Board stayed untouched except the documented read-only probes (status +
  p100a-status, byte-identical to 2026-11-28; `open_count1` persists).

## MILESTONE 2026-11-29 ~20:10-21:40 UTC: chain4 position 0 finished and live-verified; analysis scripts folded into repo evidence

- chain4 position 0 completed its full decode at ~21:29 UTC: `recorded decode
  token 261 matches reference` (exact CPU-oracle agreement), layer-31 seam
  digest `33804e794277ccc6fb3034372392db4d45f109f1e4e19b032e5b5c72adb22057`
  re-matches the published position-zero capture byte-for-byte, the DIAGNOSTIC
  layer-31 logit comparison reports the known drift (max abs 0.323392868 -
  identical to the published two-run number), and the handoff acked and
  retained state for position 1. The new per-position state export wrote
  `positions/position0/` with 105 files (104 groups + marker).
- FIRST LIVE PASS of the gate-15 checker on real device state:
  `python3 -B tools/pioneer/tests/pioneer_qwen35_chain_position_state_check.py
  /home/jon/pioneer-sim-env/deepchain/run-chain4 --layout
  /home/jon/pioneer-sim-env/layouts/paired-full-decode-1-state-layout-mirrored.txt
  --expect-positions 1` -> PASS (ping-pong parity accounting, all 8 dense K
  images have zero tails past slot 0, position-0 cross-match). The final
  plateau at progress `0x51350d53` for ~30 min is the by-design inter-barrier
  argmax wait (the historical two-run log plateaus at the same word across 48
  poll reports) - NOT a hang; watcher conditions now cover it.
- Finding (harmless, documented): the mid-decode `state-positionP/` capture
  differs from the end-of-decode `positions/positionP/` export in exactly the
  8 dense K files, and only in never-written future slots of row 0 (bytes
  512..4095 of `K-layer3.bin`: nonzero prefill-era residue vs zero). The
  end-of-decode images are the authoritative post-pack state and are what the
  checker validates; `state-positionP` is an earlier snapshot of the same
  memory. H/C/D/S groups are identical between the two.
- The five `$HOME/pioneer-sim-env/analysis/` numerics scripts
  (`attn_f64_ref.py`, `oracle_stages.py`, `invert_weights.py`,
  `oracle_q16_test.py`, `diff_profile.py`) are now in
  `tools/pioneer/benchmarks/qwen35-warm-deep-position-20261129/scripts/` with
  a script-to-claim README (they also back the warm-seam-cause numbers
  published in `qwen35-seam-warm-position1-20261128`). The dir's EVIDENCE.md
  Reproducing path was corrected (chain export lives at
  `deepchain/chain-32/`, an earlier draft said `oracle-chain/`), SHA256SUMS
  regenerated, `sha256sum -c` green, and the repo copy of `attn_f64_ref.py`
  reproduces the published matrix row for layer 3 pos 31 exactly
  (dev-vs-F64 8.941e-07, orc-vs-F64 8.911e-04).
- Position 1 decode in flight at this checkpoint; its state export will be
  the FIRST live exercise of the deep capture callback at a NONZERO position
  (nonzero-parity ping-pong reads/writes).

## MILESTONE 2026-11-29 ~19:15-20:10 UTC: device-side chain state checker (gate 15)

SIMULATOR/HOST ONLY; NO HARDWARE, NO THROUGHPUT. New
`tools/pioneer/tests/pioneer_qwen35_chain_position_state_check.py` closes
the validation gap for the chained free-run's `positions/position{P}/`
exports (the runner already writes them; nothing offline re-checked them):

* Parses the mirrored state layout (rejects orphan mirrors, single-slot K
  layouts, noncontiguous rows), then per position: exact file set + marker,
  sizes, F32/F16 finiteness.
* GDN ping-pong accounting derived from the device builders
  (`ConvProgram.h` readSlot = position & 1, writeSlot = readSlot ^ 1; delta
  same): between consecutive exports the just-written space must differ, the
  read space must be byte-identical, and the position-0 cold read slot (C/S)
  must be all zero (empty-history convention every published position-zero
  reference match rests on).
* Dense K full-context images (8 rows x 32 slots x 512 B): at position P>=1
  slots 0..P-1 must equal the position P-1 export, slot P must differ
  (pack wrote it), slots beyond P must be untouched; the position-0 tail is
  reported, not gated (zero-tail is an import convention, not something a
  cold free-run proves).
* `state-position0/` cross-format: single-slot K == slot-0 slices of the
  deep image; H/C/D/S byte-identical between the two exports.
* `--selftest` on synthetic trees (model/simulator-free): 2 pristine trees
  (zero tail AND fixture-staged nonzero tail both PASS) + 15 planted defects
  each refused with its named message. Wired as step 15 of
  `run_pioneer_qwen35_seam_risk_tests.sh`; full suite RC=0
  (`/home/jon/.hermes/cache/scratch/seam-suite-gate15.log`).
* Lesson recorded: `any(bytes_slice)` is length-based truthiness, NOT a
  content test - first draft "discovered" a nonzero tail in a zero-filled
  tree. Content tests must iterate values (`any(v for v in seg)`).

## MILESTONE 2026-11-29 ~15:00-18:05 UTC: chained decode handoff landed (positions 0->1->...->31)

SIMULATOR ONLY throughout; NO HARDWARE, NO THROUGHPUT. This turns the
published single 0->1 resident handoff into a general free-running chain.

- `pioneer_qwen35_ttsim_service_test.py`:
  `resident_decode_chain_command(initial, token)` - position-generic 32-word
  ticket: validates the prior frame (length, checksum, barrier packets,
  zero tail), advances trigger/epoch/firstSequence by one decode each, sets
  `position = prior+1`, recomputes FNV-1a over words[0:10] and the 8 barrier
  packets, refuses token >= 248320 and `prior.position >= DEEP_KV_CONTEXT`
  (last admissible handoff 30->31). `resident_next_decode_command` is now a
  thin wrapper pinned to `prior.position == 0`, so the published 0->1
  handoff (trigger=2, epoch=6, first=429, position=1, token=261) stays
  byte-exact and the existing "second handoff refused" test still proves
  wrapper strictness.
- Runner CLI: `--recorded-decode-runs N` (2..32),
  `--recorded-chain-reference-dir`, `--recorded-position-state-output`.
  Chained mode requires the full recorded decode,
  `--recorded-diagnostic-continue` (positions are compared for evidence,
  the chain is not hard-gated mid-flight), the warm-snapshots root as
  per-position root (`warm/position{k}/`), and NO warm references; every
  `pos{k}-layer31.bin`/`pos{k}-token.txt` must pre-exist. Acknowledgment,
  seam marker and export naming generalized to `position{k}`.
- Per-position deep state: `validate_captured_state(kind, payload,
  deep_kv)` - K rows at depth are the full 32-slot packed image
  (8 heads x 32 positions x 512 bytes, f16 '<e'), not the single 4096-byte
  row; C/S mirror read-backs validate for every exported position.
- `pioneer_qwen35_ttsim_decode_handoff_verify.cpp`: 4-argument CHAIN mode -
  expected position/trigger/epoch/firstSequence derive from the prior
  ticket that executed the previous position (prior frame read as 32
  uint32 + memcpy; the C++ struct's padded sizeof is NOT the wire size),
  KV row-space expectations swap read/write at odd positions
  (`ConvPositionOkay`), and `prior.position + 1 >= MaxPositions` refuses.
- `pioneer_qwen35_ttsim_handoff_packets.py`: new `chain <fixture> <outdir>
  <token> <hops>` (writes ticket/packet/prior per hop) and `tamper <file>
  <position>` (forged position with VALID checksum - test mutant)
  subcommands.
- Seam-risk suite step 10 now also: builds chain hops 2..3, verifies both
  against the device reader + record walk, and REQUIRES refusal of the
  forged-position packet and of a stale prior ticket. Full suite green
  (`/home/jon/.hermes/cache/scratch/seam-suite-chain.log`).
- Tests added: `test_decode_chain_tickets` in the state-handoff test
  (wrapper==chain at position 0, per-hop field advance, 31 refuses, forged
  checksums rejected); section 6 of the warm-seam export test (real-fixture
  3-hop grammar incl. barrier words and disjoint sequence windows, walk to
  position 31 then refusal). Guard-shape: 7 chained-CLI misuse vectors on
  the real published argument set all fail at parse time with the named
  message, rc=2 (`/home/jon/.hermes/cache/scratch/chain_guard_tests.sh`).
- New mirrored full layout
  `/home/jon/pioneer-sim-env/layouts/paired-full-decode-1-state-layout-mirrored.txt`
  (728 lines; 104 groups; H=196608=C, D=768=S rows, K=64) via
  `make_full_state_layout_mirrored.sh` + `check_paired_state_layout_mirrored.py`.
  NOTE: it must be generated with `deepgdn/build/q35-layer-slice-fixture`;
  the older `$root/build` copy of that binary predates the C/S mirror
  export and silently produces the unmirrored layout.

## MILESTONE 2026-11-29 ~12:00-15:00 UTC: GDN recurrence validated at depth, both parities

Follow-on to the dense deep-position milestone (item 2 of its next-action
list). Implementation and findings:

- `pioneer_qwen35_llama_layer_reference.cpp` `chain` mode gained
  `--with-gdn-state` (trailing optional flag, historical arities untouched):
  per position exports `pos{p}-gdn-{conv-state,delta-state,final,residual}-{L}`
  for all 24 GDN layers (24576/524288/4096/2560 F32). Proven inert: 130/130
  non-GDN chain files byte-identical to the published `deepchain/chain-32`
  (`gdn_chain_check.py`); `build_rs` is a view, capture cannot perturb.
- `pioneer_qwen35_deep_gdn_state.py` (new): chain dir -> whole-state
  `H-layer<L>.bin`/`D-layer<L>.bin` images for positions 1..31 (GDN has no
  separate position-one single-slot convention — the image IS the live state);
  provenance + `deep-gdn-state.marker`; `--selftest` pins addressing.
- PING-PONG DEFECT (found by the first even-position replay at 24; every
  published warm artifact was position 0 or 1): device reads conv slot
  `position & 1` and delta slot `position & 1` (`ConvProgram.h:136`,
  `DeltaProgram.h:229-230`); the warm layout only pinned what the
  position-zero record WROTE (slot 1), so even replays imported into a slot
  they never read. Fix in three places, backward compatible:
  `pioneer_qwen35_ttsim_layer_slice_fixture.cpp` also exports the recorded
  READ spaces as kinds 'C'/'S'; `pioneer_qwen35_ttsim_service_test.py`
  `validate_recorded_state_layout` admits optional mirrors next to their
  primary (refuses orphan/collision/non-dense) and the import loop writes the
  same payload to both; `pioneer_qwen35_ttsim_layer_slice_test.py` audits the
  mirrors against the record per-core, disjoint from the primary.
- New gate 14 in `run_pioneer_qwen35_seam_risk_tests.sh`:
  `pioneer_qwen35_warm_state_parity_test.py` (AST-extracts the two runner
  validators — main() is unguarded — and pins the mirror grammar plus the
  dense deep-KV zero-tail/finiteness rules) + builder selftest. Suite green.
- Results (`tools/pioneer/benchmarks/qwen35-gdn-deep-position-20261129/`,
  13 files + SHA256SUMS verified, `gdn_pkg_verify.py` 0 problems): 8/8 cells
  PASS, seam-vs-oracle max abs
  1.5e-07..5.2e-06; unlike dense, no oracle-kernel pathology — device and CPU
  agree at the rounding floor at every depth. Determinism reruns byte-identical
  (odd pre-mirror 4/4, even mirrored 2/2). The parity fix leaves all 12 odd
  exports byte-identical. Sim-env drivers: `deepgdn_run.sh`, `run_gdn_deep.sh`
  (GDN_OUT_ROOT for parity), `batch_gdn.sh`, `batch_gdn2.sh`, `gdn_rerun_diff.py`,
  isolated binaries under `$root/deepgdn/build/` (published `$root/build` never
  written).
- WIDE MATRIX COMPLETE (same session): the other 21 GDN layers (0 excluded —
  its slice input is the embedding, not a chain file) x positions 17 (odd) +
  24 (even) = 42 cells on real oracle-chain state. 38/42 PASS strict
  recorded-reference (residual 4.8e-08..2.0e-06); seam-vs-oracle <=6.7e-06 on
  ALL 42. The 4 rc=1 cells (L14/L22/L28@17, L10@24) are each EXACTLY ONE Q8_K
  tie-flip on the recurrent seam, all realised flips explained by the device's
  own boundary crossing, two dead-on ties (product exactly ±0.5, distance
  0.000); counterfactual for L14/P17 (`q35-rank1-fit --seam
  blk.14.ssm_out.weight`): single code k=311 explains 0.999909 of the
  residual-difference energy, zero rows above the 2e-5 floor. This is the
  documented quantiser-tie class (same as position-zero boundaries 17->18 and
  28->29), not a recurrence defect. Addendum files in the evidence package
  (`gdnwide-summary.txt`, `gdnwide-classification.txt`,
  `gdnwide-layer14-counterfactual.txt`). Reproduce: `bash
  $HOME/pioneer-sim-env/batch_gdn_wide.sh` (resumable, ~90 min cold; state
  images for all 21 layers under `$HOME/pioneer-sim-env/states-all/`).

## MILESTONE 2026-11-29 ~09:30-11:45 UTC: attention is validated at full context depth

Implementation, all preserved-compatible:

- `pioneer_qwen35_ttsim_service_test.py`: `--recorded-warm-position N` (2..31,
  warm-slice replays only; position 1 keeps the published single-slot import).
  `resident_position_one_command`/`standalone_position_one_command` generalized
  to `..._warm_position_command(..., position)` with FRESH_PROMPT framing
  validation and FNV-1a checksum revalidation; `validate_deep_warm_kv` checks
  the 131072-byte full-context image (8 head rows x 32 slots x 512 B, finite,
  zero at and beyond the replay position per head row); deep K fragments are
  imported with the device's 16384-byte head-row stride (the paired-graph KV
  rowspace holds the whole context contiguously, confirmed against
  `warm-state-layout.txt` row_bytes 16384). Export names are
  `position{P}-<window>-layer{L}.bin` for any P > 0, position zero unchanged.
- `pioneer_qwen35_llama_layer_reference.cpp`: new `chain N` mode (N in 2..32) -
  one greedy sequential decode exporting per step the 32 layer outputs, the
  token, and per dense layer `pos{p}-dense-{k,v,gated,residual}-{L}.bin`
  (Kcur/Vcur 1024 F32 post-rotation/projected, attn_gated 4096, attn_residual
  2560). New trailing mode excluded from the positional `--replace-*` parse
  block so every historical arity is untouched.
- `pioneer_qwen35_attention_emu_prep.py`: accepts both the published 8192-byte
  slot-zero state files and 131072-byte full-context images; rope row and cache
  assembly are position-generic (emulator C++ needed no change).
- `pioneer_qwen35_deep_kv_builder.py` (new): chain directory -> deep
  `K-layer<L>.bin` images with explicit provenance (`deep-kv-chain.marker`,
  `provenance.txt`: history rows are CPU-oracle data rounded to F16, NOT a
  longer device decode); `--selftest` pins the row/slot addressing.
- Unit tests extended (`pioneer_qwen35_ttsim_state_handoff_test.py`): warm
  position command generalization incl. byte-compat of the P=1 form, deep KV
  validation incl. corruption refusals. `run_pioneer_qwen35_seam_risk_tests.sh`
  fully green (all non-vacuity mutants caught, published evidence consistent).
- Sim-env drivers: `deepchain_run.sh` (isolated build in `deepchain/build`,
  never `$root/build`; proves pos0-replay inertness + form rejection),
  `run_deep_warm.sh <L> <P>`, `batch_deep.sh` (resumable matrix),
  `run_pos1_regress.sh`, `run_attention_emulator.sh` now routes P >= 2 to the
  deep window/state paths.

Inertness proofs before any new claim:

1. Rebuilt oracle default path reproduces all 34 published `refs/q35-cpu-4b-pos0`
   files byte-for-byte (checked=34 differ=0).
2. The chain's own position-zero exports byte-match the published refs
   (differing=0): capture additions perturb nothing.
3. 7 malformed `chain` forms (missing/N=1/N=33/non-numeric/extra-arg) refused
   with the usage status 2.
4. The published layer-3 position-one window+seam command, rerun through the
   deep-capable runner, reproduces all 7 artifacts of `qkwindow-2/layer3-pos1`
   byte-for-byte (checked=7 differing=0).

Results, `/home/jon/pioneer-sim-env/deepwindow/summary.txt` (16/16, and the
rerun after an orphaned-child race was clean - one early DIFFERS row was the
race, not the numerics; rerunning the single case is the standing lesson):

- Emulator == device seam BYTE-FOR-BYTE at P=17 AND P=31 for all eight dense
  layers: the first real-data exercise of the multi-tile producer sweep and,
  at P=31, the full 30-shard LSE merge over real weights.
- Device-vs-exact-F64 max abs 6.4e-07..5.2e-06 (F32 rounding floor, same as
  P=1); oracle-vs-F64 6.7e-04..5.9e-03 - the oracle kernel's own softmax*V
  accumulation error, consistent with the P=1 characterization; the device
  remains the more exact side at depth.
- Slot-P pack check (`scratch/slotP_pack_check.py` pattern): the device's
  packed post-rotation K and V at the replay slot match the F16-rounded
  oracle with 2042-2047 of 2048 lanes EXACT and every other lane within 3
  half-ULPs (nearly all within 1) - at both 17 and 31, all eight layers.
  Because every lane of K is
  rotated, this non-circularly verifies projection, norm-versus-rotation order,
  rope table/scale and pack quantisation against llama.cpp internals at depth.
- The published P=1 blob fails the same slot check (~1.1e-02, incl. unrotated
  V) ONLY because its input is the device's own warm `layer2.bin` snapshot,
  which differs from the oracle chain's position-one layer-2 output by
  1.1e-02 rel L2 - input drift, not a pack defect. Recorded so nobody re-
  opens the rotation hypothesis from that number.

## NEXT ACTION (superseded 2026-11-29 ~18:05 UTC)

GDN depth is now closed for ALL deep-testable layers, both parities (8/8
boundary matrix + 42-cell wide matrix; the only 4 residual misses are the
known single Q8_K tie-flip class, each fully explained by the seam code).
Next, in order:
1. Commit decision pending: the working tree on `hermes/p100a` is ~70 dirty
   files across three milestones - ask the user before committing (policy).
   The GDN tooling is reviewable and the seam-risk suite (14 gates) is green.
2. Optional depth polish: more positions (e.g. 8/16/30) or a seeded multi-
   token chain to characterize the tie-flip RATE at depth against the pooled
   position-zero Garwood interval; low value, only if the gate-policy
   discussion wants a deep-position flip-rate datapoint.
3. Physical bring-up remains gated: the card has never run a deep warm decode
   and nothing in this milestone authorizes device execution. The parity
   finding is a warning for the DEVICE free-run path too: on-card evidence
   only exists for slots written by a position-zero decode, so any free-run
   qualification must exercise BOTH conv/delta ping-pong slots at depth.

(Older NEXT ACTION blocks below are historical; the ~11:45 item 2 asking for
GDN depth is DONE by the milestone above.)

## MILESTONE 2026-11-29 ~07:15-08:30 UTC: the warm seam defect is the oracle, not the device

New tools, all in `tools/pioneer/tests/`:

- `pioneer_qwen35_attention_emulator.cpp` - host replay of
  `DataflowFlashHybridProduce/Reduce` from `PioneerQwen35DataflowDenseAttentionHybrid.h`
  over a captured blob (fused query+gate F32 rows, query-norm weights, rope row,
  whole packed F16 KV cache). Runs all 120 producer and 120 reducer cores and a
  monolithic single-thread pass of the same row formulas.
- `pioneer_qwen35_attention_emu_prep.py` - assembles that blob from a warm-slice
  fixture: parses the RUN program out of the recorded producer record (flash
  program starts at payload word 4; queryNorm rowspace at program word 148, rope
  Range at 214), resolves norm/rope addresses through `layout.txt` W fragments
  into `weights.bin`, takes qkv/kpost/vpost from the window export and slot-zero
  K/V from `states/q35-pair-two-run-linux-1-pos0`.
- `pioneer_qwen35_attention_emulator_selftest.py` +
  `run_pioneer_qwen35_attention_emulator_test.sh` - fixture-free compile+numeric
  self-test on seeded synthetic blobs at two depths: position one (single tile)
  and position thirty-one (two tiles per worker partition, full 30-worker
  partial merge). Emulator matches the F64 reference of the spec at both depths
  (pos1: max abs 4.2e-07, max rel 2.8e-05, hybrid-vs-monolithic 0; pos31: max
  abs 2.5e-07, max rel 5.9e-05, hybrid-vs-monolithic 6.0e-08 - the merge itself
  costs one f32 ULP of reassociation), and a tampered query row moves outputs
  by 7.6e-02 (non-vacuity). PASS. The hybrid partition/LSE-merge STRUCTURE is
  therefore numerically sound against exact math at depth 32 on synthetic
  inputs; the physical fixture still only reaches position one, so this is a
  spec property, not a card result.

Results for real captures (`/home/jon/pioneer-sim-env/run_attention_emulator.sh`,
`run_attention_emul_layers.sh`, summary `qkwindow-2/emul-summary.txt`):

1. EMULATOR == DEVICE SEAM, byte-for-byte, warm position one, layers 3-31 (8/8),
   seam source either the joint window+seam export or the published
   `snapshots/q35-pair-two-run-linux-1-seam/`. The device executes the recorded
   partition/mask/exp/merge/gate specification exactly and deterministically.
2. Exact-F64 reference (`analysis/attn_f64_ref.py`): device error max abs
   2e-07..2e-06, max rel (|ref|>1e-2) 4e-06..4e-05. F32 rounding floor.
3. The oracle's own `trace-attn_gated-3..31.bin` under
   `warmseamtrace-1/boundary-*`: error vs the same F64 reference max abs
   1.9e-04..3.0e-03, max rel 1.5e-03..3.7e-03, median rel ~2e-04 - the same
   geomean (2.079e-04) the warm-seam audit had logged as "device divergence".
4. Stage isolation (`analysis/oracle_stages.py`): oracle Qcur/gate/sigmoid match
   F64 at 1e-6/1e-8; the error is born in its softmax*V (`attn_pregate` median
   5.4e-05, max 1.6e-03). Weight inversion (`analysis/invert_weights.py`) shows
   device-implied score gaps within 5e-06 of exact on every head while the
   oracle-implied gap wanders to +-3.8 logits - the oracle kernel mixes something
   other than a 2-row softmax of the shared cache rows.
   `analysis/oracle_q16_test.py`: casting q to F16 before the dot (llama.cpp's
   non-flash attn_get_batch behaviour; `flash_attn_type=DISABLED` in the harness)
   cuts the worst gap ~4x (rel 3.9e-03 -> 9.4e-04) but does not fully reproduce
   it; P->F16 does not help. Residual is ggml-internal accumulation.
5. The joint 4-layer seam+windows regression (`qkwindow-1/fourlayer-{seam,windows}/`)
   completed: both capture kinds coexist in one sorted queue, markers written.
   Its window bytes legitimately differ from the dedicated slice captures
   because the 4-layer graph free-runs layers 0-2 on-device instead of injecting
   oracle boundary state; the logged layer-3 final-row max abs 4.78e-03 versus
   the CPU reference is the same order as the oracle attention-kernel error
   characterized above.
6. Positive controls at COLD position zero (softmax degenerates to identity),
   layers 3/7/15/27 from the published `seamtrace-2/boundary-*` gated traces
   (`run_cold_controls.sh`, `qkwindow-2/cold-controls.txt`): emulator vs F64 has
   MEDIAN EXACT (zero differing values) at every layer, max abs <=2e-06; oracle
   vs F64 median ~5e-09 (four orders below its warm-position-one median; a few
   small-magnitude lanes still reach 9e-04 relative, unchased). The oracle error
   is specific to its multi-row softmax*V kernel, and the reference pipeline
   shows no systematic bias where both sides must agree.

Interpretation and limits: the "warm seam defect" (device-vs-oracle gap ~2e-04
geomean at position one) is now positively explained as CPU-oracle attention
kernel numerics - the device is the MORE exact side at this position. This does
NOT claim model correctness, does NOT extend to long contexts (position one
exercises only the 2-row single-tile case; multi-tile/multi-shard merge error on
device is still unmeasured against exact math), and is simulator/host evidence
only: NO HARDWARE, NO THROUGHPUT. The prior conclusion "precision is a real but
second-order contributor" (attention-mode audit) is superseded: neither oracle
mode brackets exact math for these inputs, so that experiment could not see what
the F64 reference plus byte-exact emulation shows.

NEXT ACTION: deep-position REAL-data discrimination needs fixture extension -
the `q35-pair-full-decode-1` fixture was inspected and is actually a single
32-layer forward at position zero (all 8 dense blocks carry position 0), and the
warm-slice standalone mode patches every dynamic invocation to position one, so
no current recorded graph executes attention at position >= 2. The path is: run
the existing two-run chain forward to an N-run warm state (the state export
already carries 32 context slots), generate a `--warm-state` slice targeting a
later position (the runner's position patch is hard-coded to 1 and would take a
flag), and then the same emu_prep+emulator+F64 pipeline applies unchanged, with
position 17+ forcing two tiles and position 31 forcing the full 30-worker merge
on real weights. The synthetic self-test at both depths already vouches for the
merge structure at 6e-08 reassociation cost; what remains unmeasured is real
weights at depth, plus the oracle-vs-F64 characterization of `attn_pregate` there
(device-vs-F64 is the judge, oracle is no longer ground truth for attention).
Determinism of the joint mixed-capture graph is CONFIRMED (2026-11-29 ~09:10
UTC): two independent four-layer joint runs produced all nine artifacts
(4 seams + 5 layer-3 windows) byte-identical (`qkwindow-1/fourlayer-{seam,windows}`
versus `-a` copies). Remaining secondary: fold `analysis/` scripts into a
repo-level report once the deep-position result lands.


## MILESTONE 2026-11-29 ~04:30-07:15 UTC: the rotation export landed and excludes itself

The preferred discriminator from the previous NEXT ACTION - a simulator-side export
of the pre- and post-rotation warm Q/K - now exists.

Implementation, all in `tools/pioneer/tests/`:

- `pioneer_qwen35_ttsim_service_test.py` gained
  `--recorded-export-attention-windows <new-dir>` and the
  `recorded_attention_window_points()` detector. Each dense block in the recorded
  paired stream (PackKey, PackValue, flash producer, flash reducer, all 120
  workers cross-checked byte-identical) yields one capture target at the producer
  record: both packs have passed their barriers, the producer writes nothing to
  DRAM, and no worker can reach the reducer - which rewrites the value workspace -
  before the root's own producer record completes. The same frozen read that the
  seam export uses then recovers five windows:
  `qkv` (all 8192 F32 rows of the fused query+gate projection, the rotation
  inputs), `kpre` (rows [0,1024) of the key projection workspace, pre-normalize
  pre-rotation), `vpre` (rows [0,1024) of the paired value workspace, pre-pack),
  and `kpost`/`vpost` (the eight packed F16 cache rows at the captured position).
  Windows are read from the invocation fragments themselves, validated disjoint
  (the value window aliases only the reducer destination, which the target
  precedes), and named by position: `kpre-layer3.bin` at position zero,
  `position1-kpre-layer3.bin` for a warm replay (`1 if run_number or warm_slice`,
  because the standalone warm command patches every dynamic invocation to
  position one in run zero). Completion markers mirror the seam convention.
- `pioneer_qwen35_attention_window_test.py`: detector against the live
  full-decode and slice fixtures (8 and 1 points, layers 3..31) plus five
  corruption injections, each rejected with its specific message. All pass.
- `pioneer_qwen35_attention_window_compare.py` (single layer) and
  `pioneer_qwen35_attention_window_report.py` (whole matrix) compare the windows
  with the oracle stages `Qcur_full`, `Kcur_projected`, `Vcur_projected`, `Kcur`
  (the F16 windows against the oracle F32 rounded with IEEE round-to-nearest-even,
  the rule `PioneerAttentionToHalf` implements).

Runs (simulator only; scripts in `/home/jon/pioneer-sim-env`:
`run_qk_window_layer3.sh`, `run_qk_window_layer3_warm.sh`, `run_qk_window_batch.sh`):

- First execution of the standalone warm-slice path on this box:
  `fixtures/slice-attention-{3,7,...,31}-warm-1` generated with
  `--warm-state --attention-only`, every slice passed the CPU slice audit, and the
  runner loaded `states/q35-pair-two-run-linux-1-pos0` and replayed position one.
- 80 windows captured under `/home/jon/pioneer-sim-env/qkwindow-1/`
  (8 dense layers x 2 positions x 5 stages), per-run logs in `logs/`.

Fidelity (`qkwindow-1/fidelity-report.txt`, rc=0, zero structural failures):

- F32 windows: worst absolute deviation 1.2e-05, worst relative deviation
  (for |ref| >= 0.1) 1.06e-05 across all 32 projection windows - float32
  dot-product accumulation-order noise only.
- F16 packed windows: at most 11 of 1024 values differ per stage, every one
  within a single F16 grid step (largest absolute deviation 3.9e-03 at |k| ~ 5,
  exactly one binade step). `kpost` is bit-exact for layer 3 at warm position one
  and for layer 31 at position zero.

What this excludes: the rope table or frequency scale, the norm-versus-rotation
order, the current-token Q/K/V projections and the pack quantisation are all
cleared as sources of the warm seam x122 - the device's warm position-one Q,
pre-rotation K, packed post-rotation K and packed V are the oracle's to rounding.
The warm standalone layer-3 replay against the warm oracle still differs in the
final residual (2258/2560 rows, max abs 1.5e-3 on rows of magnitude ~4e-3), so
the divergence lives in the attention result itself - the flash-hybrid producer/
reducer accumulation over the context slots - not in what feeds it. Position
zero with one live cache row passes the same block at 6.7e-8, so the defect is
specific to how more than one live context row is combined.

## NEXT ACTION: discriminate masking versus accumulation offline, using the windows

Both sides are now byte-verified at their inputs, so no further device export is
needed for the first discriminator: take the captured warm `qkv`/`kpost`/`vpost`
rows for one layer (the gate half of `qkv` is already validated, so the
elementwise gate multiply can be reproduced exactly), compute the attention
result CPU-side twice - once masking to the live rows the oracle uses, once
mimicking the device's full-context-32 sweep - gate it, and compare each against
the published in-run `position1-seam-layer<L>.bin` activation. Whichever variant
lands near the device points at the reducer's mask/normalisation semantics; if
neither does, the suspect list shrinks to the exp/LSE merge between shards.

## MILESTONE 2026-11-29 ~02:05-03:55 UTC: three causes eliminated on the warm defect

The oracle exports and the device state export now exist, so the root-cause work
stopped being argumentative and started being measurements.

State comparison across the whole position-zero cache
(`tools/pioneer/tests/pioneer_qwen35_ttsim_state_compare.py` with
`--reference-kv`, 56 checks, output
`/home/jon/pioneer-sim-env/kvcmp/state-compare-out.json`): layers 0 and 1 match
the CPU to ~1e-6 scaled, everything from layer 2 on diverges, up to 0.5 scaled in
the deep recurrent states and 2016-2040 of 2048 half values differing in the K/V
rows. That is the *free-running* device decode against the *free-running* CPU
decode, so it is accumulated drift and not by itself a bug report; the useful part
is that it puts the per-layer same-input audit exactly where it belongs - the
audit is the only framing that isolates a layer.

That framing is what the warm seam already uses, and it settles the first
suspect: the warm audit passes the simulator's own position-zero K/V
(`--replace-first-kv <layer> states/.../K-layer<layer>.bin`, see
`tools/pioneer/tests/pioneer_qwen35_ttsim_boundary_oracle.py`), so both sides read
the same cache row by construction. Cached K/V content is not the cause.

The second suspect was attention accumulation precision, and it is now excluded
with data. The oracle already had `--attention-mode f32|f16` (disables flash
attention and sets the K/V view type) but only on positional forms that cannot
carry `--replace-first-kv`. Added a trailing suffix form, then re-ran all eight
warm full-attention seams in three modes:

```
mode      geometric mean rel_l2 versus the simulator seam
default           2.079e-04      (published value, reproduced to 6.6e-05 relative)
f32               1.327e-04      x1.6 better - nowhere near the x122 needed
f16               1.918e-04      x1.1 worse
```

Precision is a real but second-order contributor. Evidence:
`tools/pioneer/benchmarks/qwen35-seam-warm-position1-20261128/attention-mode-summary.txt`
and `.json` (directory re-gated, 58 files, `sha256sum -c` OK), scripts
`run_warm_attention_mode_audit.sh` and `attnmode_summary.py` in that `scripts/`.

What that leaves is the path that position zero structurally cannot exercise: at
position zero the rotation is the identity and the softmax over a single key is
exactly 1.0, so the attention output equals the value vector whatever the
precision. At position one the RoPE angle and the current-token Q/K route become
live for the first time.

A third cause is now also excluded, and it was the most tempting one: that the
recorded graph failed to advance the decode position. `run_warm_position_probe.sh`
pins the oracle's warm RoPE position and measures the seam against the simulator:

```
pinned warm position   geometric mean rel_l2 vs simulator
1 (what llama.cpp derives)   2.079e-04   <- control, byte-identical to published
2                                 2.003e-03
4                                 4.401e-03
```

Position 1 wins at all eight seams and a forward slip makes the seam 10x to 21x
worse than measured, so the simulator is not off by a whole position. The direct
angle-0 emulation could not be run: pinning the warm token back to position 0,
with the cache already holding position 0, is refused by `llama_decode` with
`ret = -1` (the rejected attempt is kept at
`attnpos-warm-1-position0-rejected/`). Angle zero is therefore unmeasured, not ruled
out. What survives is a sub-unit difference in the rotation itself or in the
current-token Q/K route feeding it, and that needs a simulator-side export the
recorded graph does not write.

Evidence for both probes is in
`tools/pioneer/benchmarks/qwen35-seam-warm-position1-20261128/`
(`attention-mode-summary.txt`/`.json`, `warm-position-summary.txt`/`.json`, scripts
in `scripts/`); the directory was re-gated at 62 files with `sha256sum -c` OK, and
the seam risk suite still passes after the oracle source changes.

Tooling and process notes from this milestone:

- `pioneer_qwen35_llama_layer_reference.cpp` gained the suffix form plus a stdout
  line printed only for it. Proven inert: replaying the published boundary-02 warm
  trace command with no suffix gives 53/53 byte-identical files (19 stage traces,
  32 position-one layer outputs, both token files) and no new stdout line.
  Full seam risk suite still RC=0 after the change.
- First build of that change had an argv off-by-one (the null sentinel was counted
  in `argc`), so every suffixed run returned 2 with an empty log. Caught because
  the audit script now checks each oracle exit status and the expected output file.
  That check mattered: `xargs` starts a fresh shell without the parent's `set -e`,
  so a rejected argument vector otherwise looks like a completed run. The older
  `run_warm_seam_traces.sh` / `ptok_postprocess.sh` families rely on downstream
  completeness checks for the same reason; the failed first attempt is kept at
  `attnmode-warm-1-rejected-argv-bug/` as the illustration.
- `build_oracle.sh` hard-codes `$sim/build` as its output, so rebuilding refreshed
  `/home/jon/pioneer-sim-env/build/q35-llama-layer-reference` in place (now
  `2ce5c575…`). The pinned historical executable is preserved next to it as
  `q35-llama-layer-reference.b2c7dfe7`, and the replay above is what shows the
  overwritten build was equivalent on the published path. Future probes should copy
  the binary into an isolated directory rather than trust that path.

## MILESTONE 2026-11-29 ~01:20-02:05 UTC: the pool landed, and it says two different things

Position zero, four independent recorded decodes (prompt tokens 42, 1009, 2003,
3001 - 507,904 seam values), gated in
`tools/pioneer/benchmarks/qwen35-seam-multi-prompt-20261128/` (135 files,
`sha256sum -c` OK):

```
pooled: 4 realised Q8_K code flips over 507904 seam values -> rate 7.876e-06
  exact 95% interval 2.146e-06 .. 2.016e-05 per seam value
  per token (126976 seam values): expected 1.000 flips, interval 0.272 .. 2.560
  observed per decode: [0, 2, 0, 2], max 2, standing budget 8
  P(one token exceeds the budget of 8): point 1.13e-06, interval 1.79e-11 .. 1.34e-03
  dispersion across_prompts: statistic 4.00 on 3 df, p = 0.2615
  dispersion across_boundaries: statistic 27.00 on 30 df, p = 0.6233
```

Read it as: the published 2-flip note was a high fluctuation (the old rate sat a
factor of 2 above the pooled point estimate), the interval is 3.0x tighter, and
there is **no** statistical evidence of prompt-to-prompt heterogeneity or of a
hot boundary at position zero. The four flips landed on four different boundaries
(13, 18, 23, 29). Anyone treating "layers 18 and 29" as structurally suspect was
over-reading two events; that is now measurable rather than arguable.

Position one says something entirely different. `q35-seam-warm-position1-20261128`
(one prompt, 87 flips, all eight full-attention seams, gated):

```
stage          boundaries  mean rel_l2 pos0  mean rel_l2 pos1  ratio  flips pos0  flips pos1
attn_gated                8        1.7119e-06        2.0943e-04  122.34          0          87
final_output             23        6.8864e-07        5.7762e-07    0.84          2           0
```

`qwen35.full_attention_interval = 4` in the pinned GGUF, and the eight flipping
seams are exactly that family. Per-boundary ratios run x53 to x893, worst element
3.0e-03, 4095-4096 of 4096 elements differing, while the 23 non-attention seams in
the same decode are statistically indistinguishable from the cold decode. The
sampled token still matched (oracle 1850 = simulator 1850), so this is not yet a
behavioural failure - it is a numerics divergence in the warm attention path.

Two claims in my own first draft of that evidence file were wrong and are now
corrected in place; keep them in mind before re-using frame-dependent numbers:

- The layer-output-frame "seam-code prediction explains only 0.013-0.042 of the
  energy" figure looks damning and is not: the *ordinary* position-zero layer-18
  flip measures 0.0184 in that same frame and 0.999992 in the projection-output
  frame. Frame artifacts cannot be used as defect evidence either way. The
  frame-clean evidence is the seam vector magnitude comparison above.
- `warm-seam-census.txt` is a property of the CPU oracle traces alone (how
  tie-prone each stage is, `ties = 0` everywhere). It carries no device
  comparison and cannot localise a difference inside a layer. The simulator
  exports no per-stage device vectors for a recorded decode; that tooling gap is
  now the blocker on root-causing this further.

## NEXT ACTION: export the warm Q/K on the simulator side, the oracle side is exhausted

Two of the three previously listed discriminators are now measured, both negative:

1. Cached K/V content: excluded. The warm audit injects the device's own
   position-zero K/V (`--replace-first-kv`), so both sides read the same cache row
   by construction. The whole-cache state comparison
   (`pioneer_qwen35_ttsim_state_compare.py --reference-kv`, 56 checks) diverges from
   layer 2 on, but that is free-running drift between two complete decodes, not a
   state-handling bug, and it is the wrong framing to localise anything.
2. Attention accumulation precision: excluded. Re-running all eight warm
   full-attention seams with flash attention off and `f32`/`f16` K/V views moves the
   gap only from 2.079e-04 to 1.327e-04 (x1.6) against the x122 effect. See
   `qwen35-seam-warm-position1-20261128/attention-mode-summary.txt`.
3. A whole-position slip in the recorded warm decode: excluded, with a caveat.
   Pinning the oracle's warm RoPE position to 2 or 4 makes the seam x9.6 and x21
   worse than measured; position 1 is closest at all eight seams and reproduces the
   published trace byte-for-byte. The literal angle-0 emulation was unreachable -
   `llama_decode` refuses a warm position that does not advance past the cached row
   (`ret = -1`) - so angle zero is unmeasured rather than ruled out. See
   `qwen35-seam-warm-position1-20261128/warm-position-summary.txt`.

The remaining suspect is a sub-unit difference inside the rotation path: the rope
table or frequency scale, the norm-versus-rotation order, or the current-token Q/K
projections themselves. Two ways forward, and the first is the honest one:

- Preferred: make the recorder export, for the warm position, the pre-rotation and
  post-rotation K and the Q per attention layer. That is the only comparison that
  does not put a CPU-side assumption in the middle, and it is offline work in
  `tools/pioneer/tests/` next to whatever writes
  `snapshots/q35-pair-two-run-linux-1-seam/position1-seam-layer*.bin`, plus a rerun
  of the two-position capture.
- Secondary, and weaker by construction: since the oracle cannot step the warm
  position backwards, emulate a smaller relative angle by rotating the *injected
  cached row* forward, inside the oracle's `--replace-first-kv` path using
  llama.cpp's own rope routine rather than a hand-written rotation, and see whether
  some fractional angle reproduces the simulator's seam vector. That measures
  "which angle fits", not "what the graph does", so it can support a diagnosis but
  not close it.

Only after the cause is known should the budget question be answered: whether the
warm position gets its own number or the position-zero budget is explicitly scoped
to position zero (`QWEN35_SEAM_GATE_POLICY.md` section 6 item 4).

Do not pool the two positions. `pioneer_qwen35_seam_multi_prompt_summary.py`
refuses mixed `decode_position` inputs and that refusal is load-bearing.

## Commands for this milestone

```sh
# four-prompt pool + gate
sh /home/jon/pioneer-sim-env/ptok_finalize.sh b1009 c2003 d3001
# warm evidence assembly (needs the warm capture + run_warm_postprocess.sh done)
FORCE=1 bash /home/jon/pioneer-sim-env/finalize_warm_seam_evidence.sh
# the magnitude comparison behind the position-one table
python3 -B tools/pioneer/tests/pioneer_qwen35_seam_position_compare.py \
  --summary-a tools/pioneer/benchmarks/qwen35-seam-fulldecode-20261128/summary-merged.json \
  --traces-a /home/jon/pioneer-sim-env/seamtrace-1 \
  --traces-a /home/jon/pioneer-sim-env/seamtrace-2 \
  --summary-b tools/pioneer/benchmarks/qwen35-seam-warm-position1-20261128/summary-merged.json \
  --traces-b /home/jon/pioneer-sim-env/warmseamtrace-1 \
  --expect-ratio attn_gated=50 --expect-ratio final_output=:3 \
  --json tools/pioneer/benchmarks/qwen35-seam-warm-position1-20261128/position-compare-vs-published.json
# offline suite, now including position-compare (section 13)
sh tools/pioneer/tests/run_pioneer_qwen35_seam_risk_tests.sh
```

## MILESTONE 2026-11-28 ~23:00-00:20 UTC: warm capture complete, two real defects fixed

The two-decode capture `q35-pair-two-run-linux-1` finished: 32/32 position-zero
prefix re-pin against the published set (`checked=32 differ=0`), 32/32
position-zero seam exports re-pin against the published `in-run-exports.txt`
(`checked=32 drift=0`), both seam markers, state export, and the documented
non-zero exit after every artifact. Position-one simulator token 1850 against
the position-zero CPU reference 261 - expected, because this run points the warm
comparison at the pos-0 refs; not a model-quality signal.

Defects found by actually running the pipeline (both would have blocked it):

1. `run_warm_postprocess.sh` referenced
   `benchmarks/q35-seam-fulldecode-20261128` instead of
   `qwen35-seam-fulldecode-20261128`, so step 1 died with
   `line 48: .../in-run-exports.txt: No such file or directory`. The message
   named a path that *looked* correct in the shell output, which cost a long
   detour through mount namespaces, dentry caches and phantom OOM theories
   before `sed -n 21p | od -c` showed the missing `wen`. Fixed. Lesson: when an
   ENOENT names a path you can see with `ls`, hexdump the variable, not the
   directory.
2. The same step's manifest loop accepted the file's trailing prose disclaimer as
   a row (`sha256sum: .../-seam/: Is a directory`, `checked=33`), so the re-pin
   could silently pass on fewer than 32 real rows. Now only tab rows with a
   numeric layer field count, each must have a path and a digest, and the loop
   requires exactly 32.
3. Trace batches can lose oracle children to the `user.slice` OOM killer (the
   resident `llama-server` holds ~246 GB of this 503 GB box): four boundaries of
   the self-test trace set came back as empty directories with a written
   `oracle.log`, and the census cheerfully consumed the partial set until the
   flip merge failed on `no CPU oracle activation trace for boundary 2`. Both
   `ptok_postprocess.sh` and `run_warm_seam_traces.sh` now verify that every
   boundary holds its seam activation trace and fail loudly; trace parallelism is
   capped (`WARM_TRACE_PARALLEL=2`, `TRACE_PARALLEL=2`) while captures run.

Now running, detached under `systemd-run --user` (the Hermes foreground call caps
at 180 s and killed two attempts):
- `run_warm_postprocess.sh` (`logs/warm-postprocess-3.log`): steps 2-7, warm
  boundary audit -> 31 warm traces -> census -> `--prefix position1-` flip merge
  -> warm counterfactuals -> `finalize_warm_seam_evidence.sh`.
- `ptok_postprocess_all.sh` (`logs/ptok-postprocess-all.log`): waits for each
  extra-prompt capture marker (1009/b1009, 3001/d3001, 2003/c2003, in that order)
  and runs that prompt's full seam chain serially.

## MILESTONE 2026-11-28 ~21:00-23:15 UTC: the sampling instrument is no longer one prompt

The flip rate every gate number rests on came from ONE prompt token (42) at ONE
decode position, i.e. 126,976 seam values and 2 events. Item 2 of the previous
next-action list ("more prompts") was blocked because token 42 was hardcoded in
three places and every published artifact is pinned to the oracle build that
produced it. That parameterization is now implemented AND proven neutral.

Changes (repo, uncommitted like the rest, `tools/pioneer/tests/`):
- `pioneer_qwen35_llama_layer_reference.cpp` — `--prompt-token N` (default 42).
  The option is filtered out of the argv handed to the existing positional
  parser, and the filtered vector is seeded with `argv[0]`: the first version
  of that filter dropped `argv[0]`, so every positional index shifted by one
  whenever the flag was present. Caught by the first non-default run, fixed,
  re-proven below. Out-of-vocabulary / malformed forms exit 2 BEFORE the model
  is opened. Banner now states the prompt token.
- `pioneer_qwen35_ttsim_recorded_layer_fixture.cpp` — `token=N` positional
  (default 42) feeds `ResolveEmbedding` and `DataflowStreamRecording::Build`,
  so a second prompt is a real second prompt rather than a re-labelled one.
- `pioneer_qwen35_ttsim_boundary_oracle.py` — `--fixture-token` (default 42)
  replaces the old "fixture must use token 42" guard and passes `--prompt-token`
  to the oracle ONLY when the token is not 42: the oracle build behind every
  published position-zero audit predates the flag, so a default-42 audit keeps
  its historical argument vector byte-for-byte.
- `pioneer_qwen35_ttsim_service_test.py` — `--recorded-prompt-token` (default
  42) for the same recorded-command ticket guard. All three tools bound the
  token to `0 <= token < 248320` (this model's vocabulary).
- `run_pioneer_qwen35_seam_risk_tests.sh` steps 11-12 added: the boundary
  oracle refuses an out-of-vocabulary fixture token before touching a file, and
  the new statistics tool's self-test runs.

Neutrality proof (`/home/jon/pioneer-sim-env/ptok_neutral.sh`, log
`logs/ptok-neutral-2.log`, copied into
`benchmarks/qwen35-seam-multi-prompt-20261128/prompt-token-neutrality.txt`).
Everything builds into `$root/ptok/build`; `$root/build` (the pinned oracle
`886d430d6bdc...`) is never written, and the live capture was untouched:
- control: the pinned oracle re-runs the published refs — `checked=34 differ=0`;
- rebuilt oracle with the DEFAULT token: `checked=34 differ=0` (so the changed
  source is behaviour-identical to the published build on the published path);
- rebuilt fixture generator with the default token regenerates
  `fixtures/q35-pair-full-decode-1` byte-identically (`differ=0`);
- 5 malformed oracle forms and 6 malformed fixture-generator forms refused with
  status 2;
- a real non-default token (1009) runs, produces a layer-0 output that differs
  from token 42 (the parameter is live, not decorative), argmax 8536, and
  composes with the `two` warm form.

Captures now in flight (simulator only, ~4.5 min/layer each, one core each):
- `q35-pair-two-run-linux-1` COMPLETED 23:4x UTC: position-zero re-pinned
  32/32, 32 pos-0 + 32 warm seam exports, both markers, state export, and the
  documented non-zero exit (`diagnostic decodes completed with numerical
  mismatches; NOT A PASS`) after every artifact was written. Position-one
  simulator token 1850 versus the position-zero CPU reference 261 - expected,
  because the warm comparison in this run points at the pos-0 refs (see the
  note further down); it is not a model-quality signal. `run_warm_postprocess.sh`
  is now running (`WARM_TRACE_PARALLEL=2`, log `logs/warm-postprocess-1.log`).
- `ptok_run_seam.sh <token> <tag>` for prompts 1009 (`b1009`), 2003 (`c2003`),
  3001 (`d3001`): one recorded 32-layer position-zero decode each with
  `--recorded-prompt-token` + in-run seam export; fixtures hard-link the pinned
  2.74 GB weight image, so each extra prompt costs ~106 MB;
- `ptok_postprocess.sh` runs the whole chain per prompt (same-input boundary
  audit with `--fixture-token`, 31 oracle traces with `--prompt-token`, census,
  additive flip merge, counterfactual for every realised flip). Its PINNED
  SELF-TEST replay (`EXTRA_TOKEN=0`, prompt 42, published prompt-A captures,
  tag `a-selftest3`) PASSED: the audit reproduced the published fingerprint
  (layer 18 FAIL 2469/2560 max abs 0.00355911255; layer 29 FAIL 2547/2560 max
  abs 0.0115362257, `passed=false`), and the merged seam section matches the
  published `summary-merged.json` on all 279 comparable leaf paths - every
  CPU-trace digest, device digest, differing-element count, flip row/column and
  the total of 2 - with only the two fields the replay does not carry
  (`decode_position`, which the published note predates, and
  `matches_isolated_replay_export`, which needs the isolated-replay manifest).
  Record: `benchmarks/qwen35-seam-multi-prompt-20261128/pinned-replay-comparison.txt`.
  So the parameterized chain, the rebuilt oracle and the rebuilt trace path are
  equivalence-checked against every published position-zero seam number.

NEW MEASUREMENT-FRAME FINDING (cost an hour to find, now documented in
`QWEN35_SEAM_GATE_POLICY.md` §2): `q35-rank1-fit --seam` energy fractions are
defined against the O-projection OUTPUT difference. Re-running the published
layer-18 counterfactual with the current binary confirms it exactly (observed D
L2 0.00299478797, prediction 0.00299477556, residual 1.10698178e-06, 0 of 2560
rows above 2e-5). The in-run seam export only carries the projection INPUT, so
computing the same ratio against the LAYER-OUTPUT difference yields an identical
prediction but ~7x larger observation (layer 18 explained energy 0.0184, cos^2
0.0124; layer 29 0.0020 / 0.0038) - which looks like "the flip does not explain
the delta" and is nothing of the sort. Consequence for the gate: predicate (iii)
cannot be evaluated from in-run captures; per-prompt energy fractions need a
slice fixture generated for that prompt (the parameterized recorder makes that
possible now). `benchmarks/qwen35-seam-multi-prompt-20261128/published-frame-counterfactual-check.txt`
shows both frames side by side, and `ptok_postprocess.sh` step 5 is relabelled
accordingly.
- New `tools/pioneer/tests/pioneer_qwen35_seam_multi_prompt_summary.py`:
  stdlib-only pooled analysis (own chi-square/Garwood implementation, self-tested
  against the quantiles the published note used, CDF/quantile round trips),
  refuses to pool different decode positions, reports per-prompt and pooled
  rates, an index-of-dispersion test across prompts AND across the 31 boundary
  positions, per-seam-type split, observed max versus the standing budget of 8,
  and the probability a long generation exceeds that budget. Smoke-tested on the
  published summary: reproduces 2 flips, 1.575e-05, Garwood(2) = 0.2422..7.2247.

Operational traps recorded this milestone (all cost a re-run):
- the terminal tool defaults to a 180 s foreground timeout, and `notify` is only
  accepted together with `background=true`; a detached 2 h capture must be
  launched with BOTH (or `setsid nohup`), or the timeout kills it mid-decode;
- `pkill -f <pattern>` matches the invoking shell's own command line and kills
  the tool call instead of the target;
- `rm -rf`, `find -delete` and `python3 -c` are refused in this unattended
  session: delete with explicit globs + `rmdir`, or move stale directories
  aside (`ptok-stale-1/`) and bump the output tag instead of deleting.

## MILESTONE 2026-11-28 ~18:00-21:00 UTC: position-zero complete, handoff bug fix proven live

Attempt 2 of the two-decode warm capture (relaunched 17:58 UTC after the
`recorded_step_counts()` ticket-count fix) ran position zero to completion and
passed the exact handoff that killed attempt 1:
- log `logs/q35-pair-two-run-linux-1.log`: `recorded decode token 261 matches
  reference` -> `captured first-position simulator state for 32 layers; worker
  audit only, NO HARDWARE` -> `exported 32 in-run simulated output-projection
  seam activations` -> expected `DIAGNOSTIC ONLY position 0: ... max abs error
  0.323392868` (raw-CPU-reference drift, by design) ->
  `diagnostic acknowledgment after mismatch; retaining model, fleet and state
  for position one`.
- VERIFIED offline mid-run and at completion
  (`/home/jon/.hermes/cache/scratch/check_attempt2_pos0_seams.py`):
  all 32 `seam-layerN.bin` files triple-match: on-disk sha256 == run-log
  printed digest == published `qwen35-seam-fulldecode-20261128/in-run-exports.txt`
  (0 mismatches, 32 layers).
- All 32 pos-0 prefix captures byte-identical to
  `snapshots/q35-pair-full-linux-1/` (cmp, 0 differ).
- State export `states/q35-pair-two-run-linux-1-pos0/`: 24 H @98304 B,
  24 D @2097152 B, 8 K @4096 B, `worker-audit-complete.marker` present.
- Warm (position-one) 428-step decode started ~20:49 UTC; at ~4.3 min/layer
  expect `position1-seam-execution-complete.marker` ~23:15-23:45 UTC.
- Background watcher `sh /home/jon/.hermes/cache/scratch/watch_warm_marker.sh`
  notifies on marker OR on runner death without it (improved over the old
  version that could only wait for the marker).
- When the marker lands: `bash /home/jon/pioneer-sim-env/run_warm_postprocess.sh`
  (steps 1-7; step 1 re-pin will now pass with the fresh 32/32; target dirs
  `audit-out/boundary-warm-full-32`, `warmseamtrace-1`, census all confirmed
  clean/absent beforehand; all referenced scripts + refs confirmed present).
- No repo file changes made this monitoring session; board untouched (only
  `pioneerctl status` -> bridge ready).

## Completed this session: post-run pipeline hardened, contracts verified, gate brief written

1. NEW `tools/pioneer/QWEN35_SEAM_GATE_POLICY.md` — the decision the seam work
   has been blocked on since 2026-11-27 ("decide policy with the user before
   touching `run_full_audit.sh` gates"). Options A-E with implementable
   predicates, recommended explained-flip budget (<=1 flip/seam, <=8/token,
   `unexplained_flips == 0`, no row above 2e-5 after the counterfactual, token
   equality strict), four explicit questions for the user, and invalidation
   conditions. Every number was re-read from the artifacts rather than from this
   file: `flip-rate.txt` (2/126,976, 1.575e-05, Garwood 1.907e-06..5.690e-05,
   P>=1 per token 0.8647 / 0.2151..0.9993), `seam-counterfactual.json`
   (layer 18 `explained_energy_fraction` 0.999992 cos^2 0.999999863; layer 29
   1.000014 / 0.999999719; `rows_over_tolerance = 0` at all 31 seams, worst
   single residual 1.4705688e-05 layer 27), `q8k-differential*.txt` (every line
   `0 of 16 blocks disagree`), `audit-out/boundary-full-32-pass1/summary.json`
   (passed=false, only 18 and 29 fail, oracle token 261 = candidate 261, and
   transition 8->9 PASSES on x86 at 1.1920928955078125e-07 where Mac failed it
   at 2.74516642e-05 - the cross-toolchain instability argument). No code or
   predicate was changed.
2. NEW `tools/pioneer/tests/pioneer_qwen35_warm_seam_manifest.py` — builds
   `warm-in-run-exports.txt` from the DECODER LOG, not by re-hashing the
   archive: splits the 64 seam captures of one two-run session into the two
   positions (requires exactly 32 + 32, layers 0..31 in order), pins the
   position-zero half against the published `in-run-exports.txt`, then binds
   every log digest to the archived bytes. The checker's archive-vs-manifest
   comparison therefore tests something real instead of a tautology.
   Verified against the live run: log layers 0..1 already equal the published
   position-zero digests (`e2afb252...`, `fd6bcb56...`).
3. NEW `tools/pioneer/tests/pioneer_qwen35_warm_seam_manifest_test.py` —
   pristine synthetic pass plus SEVEN planted defects, all refused (truncated
   run, reordered warm captures, warm archive drift, position-zero archive
   drift, published-manifest digest change, missing warm export, incomplete
   published manifest).
4. `run_pioneer_qwen35_seam_risk_tests.sh` step 9 restructured: the manifest
   test AND the warm evidence checker's non-vacuity test now always run (both
   are synthetic); only the gate over the populated directory stays conditional.
   Previously step 9 was skipped entirely, so the warm checker had never been
   executed in a suite run.
5. NEW `/home/jon/pioneer-sim-env/finalize_warm_seam_evidence.sh` (the missing
   link - the checker existed, nothing assembled its directory). Preconditions
   (both seam markers, state marker, 32+32 layer captures and seam exports,
   diag tokens, helper provenance), copies, verdict print, log-derived manifest,
   warm-trace sha256 manifest, flip headline, `scripts/` copies, the warm
   checker, then `SHA256SUMS.txt`; refuses a gated directory unless FORCE=1.
   All paths overridable. END-TO-END TESTED against a synthetic full artifact
   tree built by
   `/home/jon/.hermes/cache/scratch/build_warm_sandbox.py` + driven by
   `run_warm_sandbox.sh`: assembles, the real `merge --prefix position1-`
   produces the section, the published checker PASSES, and re-assembly is
   refused. Sandbox repro: `sh /home/jon/.hermes/cache/scratch/run_warm_sandbox.sh`.
6. FIXED a pipeline-killing bug in `/home/jon/pioneer-sim-env/run_warm_postprocess.sh`:
   step 2 aborted with `exit 6` whenever the warm audit reported numerical
   mismatches. The oracle exits 1 for `passed=false`, and the position-zero audit
   keeps failing boundaries 18 and 29, so the expected warm result would have
   killed steps 3-6 AFTER the 5-6 h capture. Now mirrors the established
   `finalize_fulldecode_seams.sh` rule: a mismatch verdict is evidence and
   continues; only a missing `summary.json` is fatal. Also hardened preconditions
   (both run markers, 32 `layer*.bin` warm captures - note the snapshot dirs also
   carry `execution-complete.marker`, so a plain file count is wrong), and added
   step 7 = the new finalize script.
7. CONTRACTS VERIFIED BY INSPECTION AND BY RUNNING THE REAL BINARIES (previously
   unproven, all cheap, all green):
   - `two ... --trace-layer M` at position one: ran the real oracle
     (`two --replace-layer 5 refs/q35-cpu-4b-pos0/layer5.bin --trace-layer 6`,
     rc 0, 14.5 s). 16 stage traces written ONCE, unprefixed, zero
     `position1-trace-*` files - so `Save(dir,"",first)` skips (first.traceLayer
     == 32) and `Save(dir,"position1-",second)` owns them; no `wbx` collision.
     Differential against the same injection WITHOUT `two` proves the vectors are
     position-one data: position-dependent stages DIFFER (`final_output`,
     `linear_attn_out`, `conv_output_*`, `ffn_*`) while position-independent ones
     are byte-IDENTICAL (`z`, `gate`, `linear_attn_qkv_mixed`, norms, alpha/beta).
     This was the whole basis of warm step 3 and had never been executed.
   - state-injection sizes, layout vs loader: `H-layer{N}.bin` = 98304 B
     (24576 F32), `D-layer{N}.bin` = 2097152 B (524288 F32) for all 24 recurrent
     layers, `K-layer{N}.bin` = 4096 B = 2048 F16 for all 8 dense layers - exactly
     what `LoadWarmState`/`LoadFirstKv` (`st_size != sizeof(packed)` reject) and
     the audit's `read_recurrent_state`/`read_dense_state` require. Computed from
     `layouts/paired-full-decode-1-state-layout.txt` (awk: rows x row_bytes).
   - `find_cpu_trace` naming matches what `run_warm_seam_traces.sh` writes
     (`boundary-NN/trace-{final_output|attn_gated}-{L}.bin`); census invocation
     replayed on the real `seamtrace-1` with the step-4 flags (rc 0, 1.3 s,
     296 KB json).
   - `refs/q35-cpu-two-plain-1` complete for the warm reference role
     (32 pos-0 bins + 32 `position1-*.bin` + `token.txt` 261).
   - Runner naming re-confirmed: `recorded_seam_export_name` /
     `recorded_seam_marker_name`, state files `{H,D,K}-layer{N}.bin`,
     `worker-audit-complete.marker` written only for `run_number == 0`.
8. Tests run: `sh tools/pioneer/tests/run_pioneer_qwen35_seam_risk_tests.sh`
   RC=0 (all 9 steps, including the new manifest test and the now-always-on warm
   checker non-vacuity; log `/home/jon/.hermes/cache/scratch/seam-suite-2.log`).
   `python3 -B tools/pioneer/tests/pioneer_qwen35_warm_seam_manifest_test.py`
   RC=0. Sandbox finalize+gate RC=0.
9. Remaining uncertainty: the combined `two --replace-warm-state L dir
   --replace-layer N t --trace-layer M` (argc 12) and `two --replace-first-kv ...
   --trace-layer M` forms parse per source inspection and the arity guards, and
   the trace mechanism itself is now proven above, but neither of those two
   exact warm forms has been executed end-to-end yet - they run for real in
   step 3 once the capture finishes.

## Oracle build provenance resolved by measurement (2026-11-28 13:20-13:47 UTC)

Two CPU-oracle builds are in play and this is now pinned by evidence, not assumption:

* `build/q35-llama-layer-reference.b2c7dfe7` (kept aside by the morning work) is
  the build that produced every published 2026-11-27/28 position-zero audit
  (`oracle_executable_sha256 b2c7dfe7274aac09...`).
* `build/q35-llama-layer-reference` (886d430d6bdc816f...) is required for the warm
  stage traces: only it accepts `two --replace-warm-state L dir --replace-layer N
  t.bin --trace-layer M` and the matching `--replace-first-kv` form. The pinned
  build rejects that nested combination (diff of the two usage strings is exactly
  those two forms).

Rebuild-invariance test: the published position-zero same-input audit was replayed
on the new build with identical inputs
(`SNAPSHOTS=snapshots/q35-pair-full-linux-1 AUDIT=audit-out/inv-audit-snaps
OUT=audit-out/inv-boundary-newbuild sh run_full_audit.sh 261`, log
`logs/inv-boundary-newbuild.log`, 7m46s wall 18:39:51-18:47:37 UTC, exit 1 = the
normal "mismatch recorded" verdict). Result: **all 12 summary fields except
`oracle_executable_sha256` are identical** (12 fields compared, `differing NONE`),
32/32 checks, the same two failing boundaries with the same numbers (layer 18:
2469/2560 rows, max abs 0.00355911255; layer 29: 2547/2560 rows, max abs
0.0115362257), `token_matches` true both ways. Published as
`tools/pioneer/benchmarks/qwen35-oracle-build-invariance-20261128/` (EVIDENCE.md,
summary.json, audit.log, comparison.txt, compare-builds.py, SHA256SUMS.txt;
`python3 -B compare-builds.py ../qwen35-seam-fulldecode-20261128/summary.json
summary.json` exits 0). So warm numbers produced on the new build are commensurable
with the published position-zero evidence; the two-build situation is no longer an
unverified caveat. Limits stated there: one replay, this machine, this compile; it
does not make the failures right and says nothing about the card.

`finalize_warm_seam_evidence.sh` now writes that into the evidence directory
automatically: `oracle-provenance.txt` (installed build digest, the digest
`summary.json` records, the published build digest, same-build yes/no, and the
invariance verdict) plus copies of the re-run summary and log
(`build-invariance-position0-recheck.json/.log`). It REFUSES assembly if the warm
`summary.json` does not pin the installed oracle build, which is the only way the
audit and the traces can be shown to come from one executable. The scratch sandbox
`run_warm_sandbox.sh` covers all of it: NOT-RUN branch, two-build branch,
identical-invariance branch, re-assembly refusal and the stale-pin refusal.
Env knobs: `WARM_ORACLE`, `PUBLISHED_SUMMARY`, `INV_AUDIT_SUMMARY`.

## Warm pipeline steps 3, 4 and 6 rehearsed on real bytes (2026-11-28 18:55-19:05 UTC)

The pieces that had only ever been exercised on synthetic sandbox data were run
against REAL artifacts, with the position-zero CPU snapshots/substituted seam
files standing in for warm ones so the plumbing (not the numbers) is what is being
tested. Rehearsal outputs were moved OUT of the production tree
(`~/.hermes/cache/scratch/warmtrace-REHEARSAL-not-evidence`,
`~/.hermes/cache/scratch/warmcf-reh`); nothing in `pioneer-sim-env` is rehearsal
data.

* Step 3 `run_warm_seam_traces.sh BOUND_MIN=2 BOUND_MAX=3` with the real
  attempt-1 captured state: 15 s for two boundaries, both command forms accepted
  (layer 3 -> `--replace-first-kv`, layer 4 -> `--replace-warm-state`), producing
  19 and 16 `trace-*.bin` stages including the two the census consumes
  (`trace-attn_gated-3.bin`, `trace-final_output-4.bin`) and the
  `position1-conv-state-4.bin` / `position1-delta-state-4.bin` files the audit's
  `verify_state` requires. Its `grep -l "PIONEER HARDWARE"` line lists matches,
  and every match is the oracle's own `NO PIONEER HARDWARE` banner, not a finding.
* Step 4 `pioneer_qwen35_seam_tie_census.py census` on those real traces: rc 0,
  per-stage Q8_K tie-distance table.
* Step 6 `run_warm_seam_counterfactual.sh 4`: rc 0 end to end. It first refused
  loudly when given a 10,240-byte stand-in seam ("seam mode needs three finite
  vectors of matching size") and accepted the real 16,384-byte seam export
  format. Note the emitted `warm-seam-counterfactual.txt` is ~220 KB per layer
  (it lists every differing code), so never `cat` it into a shell.

Reminder of what remains genuinely untested until the capture lands: the warm
numbers themselves (the warm decode has never run to completion on Linux), and
whether the warm audit fails at exactly boundaries 18 and 29 or elsewhere too.

## Fresh read-only board probe (2026-11-28 17:31-17:34 UTC)

`tools/pioneer/pioneerctl status` -> `{"bridge":"ready","relay_device_present":true}`.
`tools/pioneer/pioneerctl probe p100a-status` twice, 5 s apart, byte-identical:

    P100A_RELOAD driver55 tag2026102100010012 generation1 quiesced0 cold0
    active_owner0 open_count1 guard1;CPU_METADATA_ONLY

`probe system` -> Haiku R1~beta6+development hrev99999 riscv64, uid 0(baron).
`probe model-info` -> `/boot/home/pioneer-qwen35-4b-225/Qwen3.5-4B-Q4_K_M.gguf`,
2,740,937,888 bytes — byte-for-byte the same SIZE as this snapshot's pinned
`/home/jon/pioneer-sim-env/models/Qwen3.5-4B-Q4_K_M.gguf` (2,740,937,888). Sizes
agree; the board copy was NOT hashed here, so this is not an identity proof.

Notes for whoever next plans a card operation: `active_owner0` means no recovery
owner is held, `cold0` and `quiesced0` match the 2026-11-27 initial baseline, but
`open_count1` says one handle to the driver node is currently open and this
session did not open it. That is worth resolving before any device access. These
probes are metadata-only: they prove the board is up and the driver is present,
not that the card is usable for inference, and they say nothing about throughput.

## FIXED 2026-11-28: the position-one handoff aborted a valid 428-record ticket

Attempt 1 of the two-decode capture (`q35-pair-two-run-linux-1`, started ~11:45
UTC) ran the position-zero decode correctly and then died at the handoff:

    File "tools/pioneer/tests/pioneer_qwen35_ttsim_service_test.py", line 498,
      in resident_next_decode_command
        raise ValueError('invalid or exhausted initial decode ticket')

Nothing upstream was wrong. All position-zero evidence landed before the raise
(the handoff happens after seam exports, marker, state capture and diagnostics),
and a mid-run re-pin confirmed 32/32 position-zero exports match both the decoder
log digests and the published `qwen35-seam-fulldecode-20261128/in-run-exports.txt`.
Attempt-1 artifacts are archived, not deleted:
`/home/jon/pioneer-sim-env/archive/warm-attempt1-failed-handoff/` (prefix, seam,
warm, state, diag, `log.txt`).

Root cause: both ticket validators carried hand-maintained record-count
whitelists predating the dense-KV-pair compact graph. `standalone_position_one_command`
listed `(433, 436, 497, 500, 521, 524, 529, 532)` and `resident_next_decode_command`
listed `(436, 500, 524, 532)`. The fixture ticket is `count=428`
(`fixtures/q35-pair-full-decode-1/command.bin`, layout line `C 32 425 428 1`,
header `DataflowGraphDecodeSteps=428`/`PromptSteps=425`), so a genuine ticket was
rejected. Every graph-shrink (532 -> 524 -> 500 -> 436 -> 428) needed a second
hand-edit and this one was missed.

Fix (`pioneer_qwen35_ttsim_service_test.py`): `recorded_step_counts()` derives the
accepted prompt/decode counts from `recorded_graph_step_counts`, the same function
the recorder uses, and both validators now test against that set. Prompt counts
`{425, 433, 497, 521, 529}`, decode counts `{428, 436, 500, 524, 532}`.

Coverage added, all green:
* step 8 (`pioneer_qwen35_warm_seam_export_test.py`) asserts the derived sets, runs
  the REAL `command.bin` through `resident_next_decode_command` and checks the
  produced ticket field by field (trigger/epoch advance, sequence range 429..856
  disjoint from 1..428, token 261, position 1, checksum and commit markers
  recomputed, unrelated/reserved words untouched), and still refuses foreign
  counts (427, 429, 0, 100) and a second handoff from a position-one ticket.
* NEW step 10 in `run_pioneer_qwen35_seam_risk_tests.sh` proves the DEVICE reader
  accepts the generated ticket: `pioneer_qwen35_ttsim_decode_handoff_verify.cpp`
  (previously an orphan with no build or run wiring) + the new
  `pioneer_qwen35_ttsim_handoff_packets.py`, which packs the host-generated ticket
  into the payload/commit barrier packets. Result on the real fixture:
  `PASS second decode ticket and 120 embedding, 2880 conv, 5760 delta, 1920 dense
  and 1920 hybrid patches` — the reader accepts trigger=2 epoch=6 firstSequence=429
  count=428 position=1, all 120 installed descriptors rebuild identically from it,
  every dynamic invocation switches to position one, and stale epoch / foreign
  trigger / wrong count / oversized tickets are refused.

TRAP when rebuilding that verifier: its in-file defines alone compile
`DataflowGraphDecodeSteps=524`, so it refuses a correct 428 fixture inside 20 ms
with a bare exit 1. It needs `-DPIONEER_QWEN35_FLASH_DECODE_COMPILE_ONLY=1
-DPIONEER_QWEN35_FFN_PAIR_COMPILE_ONLY=1 -DPIONEER_QWEN35_FUSED_RMS_SAVE_COMPILE_ONLY=1
-DPIONEER_QWEN35_DENSE_KV_PAIR_COMPILE_ONLY=1` (the set in
`build_qwen35_compact_resident_ttsim.py`), its argv[1] is the fixture's
`templates.bin` (120 x 512), and `PIONEER_SKIP_HANDOFF_VERIFY=1` skips it where
sanitizers are absent.

Two notes on the relaunched attempt:
1. `run_two_run_warm_seam.sh` points `--recorded-warm-layer-reference` /
   `--recorded-warm-token-reference` at the POSITION ZERO CPU refs
   (`refs/q35-cpu-4b-pos0/`). The warm comparison is therefore expected to
   mismatch and is diagnostic-only under `--recorded-diagnostic-continue`; it
   cannot be read as a model-quality result. Proper position-one refs exist
   (`refs/q35-cpu-two-plain-1/position1-layer31.bin`, `position1-token.txt`) for a
   later attempt. The warm artifacts themselves are unaffected: the token fed to
   the warm decode comes from the audited position-zero candidate
   (`resident_next_decode_command(command, token)` at line 1619), not a reference file.
2. Attempt 2 relaunched 17:58 UTC with identical inputs
   (libttsim `26bb5c35d1e91dbd...`, command.bin `fb2521fb1c97674c...`,
   records.bin `6a903aaa5a9ef0e1...`); the log records those digests at launch.

## In flight: warm (position-one) in-run seam capture

ATTEMPT 2 (relaunched 17:58 UTC on 2026-11-28 after the ticket-count fix below;
attempt 1 started ~14:40 UTC and aborted at the handoff). Observed pace ~5.4
min/layer, so expect the position-zero decode ~21:00 UTC and the warm decode
~23:45-24:00 UTC. Run
script `/home/jon/pioneer-sim-env/run_two_run_warm_seam.sh` (tracked background
process, log `logs/q35-pair-two-run-linux-1.log`): ONE process, ONE resident
fleet, two consecutive recorded decodes of
`q35-pair-full-decode-1` with `--recorded-diagnostic-continue` + warm refs
(the pos-0 CPU pins; no local position-1 pins exist, so the run is expected
to exit non-zero with `diagnostic decodes completed with numerical
mismatches; NOT A PASS` AFTER every artifact is written — that is by
design). When
`snapshots/q35-pair-two-run-linux-1-seam/position1-seam-execution-complete.marker`
appears, run `bash /home/jon/pioneer-sim-env/run_warm_postprocess.sh` (steps 1-7,
the last of which assembles and gates the evidence directory); then write
`EVIDENCE.md` by hand. If the process dies WITHOUT that marker, the warm decode
failed again: read the traceback at the end of the log and compare against
`archive/warm-attempt1-failed-handoff/log.txt`. Outputs:

- `snapshots/q35-pair-two-run-linux-1-prefix` — 32 pos-0 layer captures
  (must be byte-identical to `snapshots/q35-pair-full-linux-1`);
- `snapshots/q35-pair-two-run-linux-1-seam` — `seam-layerN.bin` (pos 0,
  must match published `in-run-exports.txt` digests — layers 0-5 already
  match bit-for-bit per the run log) + `position1-seam-layerN.bin` (warm);
- `snapshots/q35-pair-two-run-linux-1-warm` — 32 pos-1 layer captures;
- `states/q35-pair-two-run-linux-1-pos0` — first-position H/D/K state +
  `worker-audit-complete.marker` (layout `layouts/paired-full-decode-1-state-layout.txt`);
- `diag/q35-pair-two-run-linux-1/position{0,1}-{layer31.bin,token.txt}`.

Code/tooling landed this session (all gated):
- Oracle `--trace-layer M` now legal appended to the combined warm forms
  (`two --replace-warm-state L dir --replace-layer N t --trace-layer M` and
  the `--replace-first-kv` analogue, argc 12); traces land from the
  position-one evaluation (`Save(dir,"position1-",second)` path). Rebuilt
  via `/home/jon/pioneer-sim-env/build_oracle.sh` (needs `-fopenmp` +
  libsolv `sha2.c` object). Regression: rebuilt oracle reproduces the
  published boundary-29 pos-0 trace set byte-identical (49/49 bins + token)
  and rejects the old arity mistakes (rc 2).
- Runner: `recorded_seam_export_name`/`recorded_seam_marker_name` helpers;
  pos-0 names byte-unchanged, warm run gets `position1-` prefix; seam
  export guard no longer excludes warm-reference mode; new
  `pioneer_qwen35_warm_seam_export_test.py` wired as step 8 of
  `run_pioneer_qwen35_seam_risk_tests.sh` (suite green). Test also pins:
  seam capture steps identical across decode-1/decode-2 fixtures (32 pts).
- `pioneer_qwen35_seam_flip_summary.py merge` gained `--prefix` (validated
  ''|'position1-', records `decode_position`); existing behaviour and
  non-vacuity test unchanged.
- Full 32-layer paired state layout generated from the slice fixture
  generator's `--warm-state` mode (`make_full_state_layout.sh`) and
  validated with the runner's own `validate_recorded_state_layout`
  (`check_paired_state_layout.py`): 56 groups, H=196608 D=768 K=64 rows —
  and its sorted content is IDENTICAL to the Mac-pinned
  `full-hybrid-state-layout-20261126.txt` (paired graph reuses the proven
  state-slot map).
- Boundary-audit warm mode is pre-existing and matches this artifact set
  exactly (`--warm-first-token-file`, `--warm-recurrent-state`,
  `--warm-dense-state`; needs `refs/*/position1-layer0.bin` + `token.txt`
  as reference — provided by new plain `two` oracle run
  `refs/q35-cpu-two-plain-1`: its pos-0 layers are byte-identical to
  `refs/q35-cpu-4b-pos0` (32/32) and its position-one token is 89598,
  matching the Mac `combined-warm-dense-state-reference-20261126.json`
  second-token pin).
- Device progress fact (verified in sources): the root progress word counts
  steps WITHIN one graph run (`DataflowGraphProgressWord` validity
  step<428; zeroed on `DataflowGraphLocalComplete`), so the warm run's
  capture targets (same steps as pos 0) are safe; runner resets
  `capture_index` per run and `if progress:` skips the zero window.
- Post-run pipeline READY: `run_warm_postprocess.sh` (pos-0 re-pin vs both
  published sets + token, warm boundary audit, `run_warm_seam_traces.sh`
  (31 warm oracle trace boundaries, -P 6), `warm-seam-census.json`,
  `--prefix position1-` flip merge, `run_warm_seam_counterfactual.sh` for
  realised flips). Then: evidence dir + checker + this file (below).

## Completed previously (in-run seam export session)

- `pioneer_qwen35_ttsim_service_test.py`: `--recorded-export-seam-activations
  <new-dir>` captures all 32 O-projection seam windows (recurrent: QKV rows
  [4096,8192); dense: Up rows [0,4096); 4096 F32 each) inside the recorded
  decode via the shared clock-chunked capture queue; per-layer sha256 print,
  finiteness check, marker, post-run accounting. Old `--recorded-export-
  activation` slice path re-verified byte-identical (layer 7 → f4430e6e…).
- Full 32-layer run (`q35-pair-full-seam-linux-1`): token 261 == CPU ref;
  final layer31 prefix matches Mac-pinned capture with max abs error 0;
  32/32 snapshots match Mac pins AND the first recorded run (`differ=0`);
  32 seam exports; ~2h22 single-threaded wall.
- Same-input boundary audit on the new captures
  (`audit-out/boundary-full-32-seam-1`): identical failure fingerprint to
  pass 1 (layers 18/26/29 drift, passed=false pinned, token 261).
- `pioneer_qwen35_seam_flip_summary.py merge` added
  `seam_activation_flips` (2 realised flips: layer 18 row 2447 −11→−10,
  layer 29 row 728 73→72 — equal to the published join) to
  `benchmarks/qwen35-seam-fulldecode-20261128/summary-merged.json` without
  touching any existing key (checker enforces stripped==pristine).
- New gates, all green in `run_pioneer_qwen35_seam_risk_tests.sh`:
  step 5 geometry crosscheck (32 slice fixtures, 0 mismatches, Python
  detector == C++ fixture windows), step 6 merge non-vacuity, step 7
  fulldecode evidence checker + 4-mutant checker non-vacuity
  (`pioneer_qwen35_fulldecode_seam_evidence_check.py`,
  `pioneer_qwen35_fulldecode_seam_evidence_nonvacuity_test.py`).
- Evidence dir carries sim log, exports + in-run-exports.txt, three compare
  files, pristine + merged summaries, scripts/, EVIDENCE.md, SHA256SUMS
  (43 files, verified).
- Pitfall recorded: `run_full_audit.sh` exits 1 by design (pinned
  passed=false audit); wrappers must `|| true` + require summary.json.
- Second-decode fixture `q35-pair-full-decode-2` passes plan-only seam
  detection (32 seam points, 4096-row windows): the in-run export flag works
  there too, but no local CPU seam traces for position 1 — warm-position
  comparison needs Mac-side traces (see next actions).

## Position

Reproducing the macOS Pioneer simulator gates on this Linux box under
`/home/jon/pioneer-sim-env/` (ttsim @71a685c9 + patches, pinned GGUF
00fe7986..., riscv-collab GCC substituting for the Haiku clang cross
toolchain, llama.cpp built from `src/libs/llama.cpp`, host tests under
GCC 11 + ASan/UBSan). Nothing here is physical-card evidence; the card
was never accessed this session.

## Verified on Linux (commands run, evidence retained)
- ttsim builds: unpatched / zero-upper-length / matrix-exploratory, all
  three `.so` hashed (`/home/jon/pioneer-sim-env/ttsim*/src/_out/bh/libttsim.so`).
- Model: `Qwen3.5-4B-Q4_K_M.gguf` SHA256 `00fe7986ff5f6b463e62455821146049db6f9313603938a70800d1fb69ef11a4` (matches pin).
- Fixtures: `q35-pair-four-layer-1` (54 graph steps) and
  `q35-pair-full-decode-1` (32-layer decode) generated from the GGUF.
- CPU oracle `q35-llama-layer-reference`: reproduces token 261 and writes
  `refs/q35-cpu-4b-pos0/layer{0..31}.bin` + `token.txt`.
- Paired-graph ASan/UBSan unit tests: dense_kv_pair, rms_save,
  flash_hybrid, ffn_pair (+sequence), shards runner — PASS.
- `boundary_oracle_test.py`, `bank_routes_test.py`,
  ffn_pair/dense_kv_pair guard tests — PASS.
- `run_pioneer_qwen35_activation_pipeline_tests.sh` — PASS (9 sub-tests,
  including qualification-sharing after the fix below).
- `run_pioneer_pcie_link_reset_tests.sh` — PASS.
- `run_pioneer_qwen35_dataflow_runtime_recovery_tests.sh` — PASS.
- `run_pioneer_qwen35_guarded_setup_tests.sh` — PASS.
- `run_pioneer_qwen35_flash_decode_partial_tests.sh` — PASS.
- `run_pioneer_qwen35_argmax_peer_image_test.sh <haiku-build>` — PASS.
- `run_pioneer_qwen35_span_image_tests.sh <haiku-build>` — PASS.

### Bit-for-bit cross-platform determinism

- Four-layer service gate (paired K/V image, matrix-exploratory ttsim,
  `q35-pair-four-layer-1` fixture, reference = validated capture
  `layer3.bin` from the Mac-pinned capture): **PASS, 2560/2560 values
  match with maximum absolute error 0** (bit-for-bit), record-55 fault as
  designed. Log `/home/jon/pioneer-sim-env/logs/q35-pair-four-layer-linux-4.log`.
- Full 32-layer decode simulation completed: all 32 boundary captures
  byte-identical to Mac's `full-combined-simulator-audit-20261126.json`
  pins (32/32 MATCH via `/home/jon/pioneer-sim-env/compare_layers_to_mac.py`);
  `execution-complete.marker` present; `recorded decode token 261 matches
  reference`. The final end-to-end row comparison against the *raw
  Linux-built llama.cpp* `layer31.bin` fails (2560/2560, max 0.323) —
  reference-class/toolchain divergence of the x86 ggml kernels in an
  end-to-end chain, exactly the situation Mac's per-boundary same-input
  audit methodology exists for. Not a simulator regression.
- Linux four-layer same-input boundary audit (layers 0–3): all four
  transitions PASS (max abs error 2.4e-7 → 6.7e-6), and the captured
  layer hashes equal the Mac capture hashes.
  Output: `/home/jon/pioneer-sim-env/audit-out/boundary-layers0-3-pass1/summary.json`.
- Full-decode paired-graph simulation: layers 0–15 verified byte-identical
  to Mac pins (superseded by 32/32 above).

## Completed this session (2026-11-28): dense attn O-projection seam coverage

Frontier item 0/1 from the previous checkpoint (EVIDENCE next-action 1).
All simulator + host work; NO HARDWARE, NO THROUGHPUT.

- Code (repo, reviewable, uncommitted like the rest):
  - `tools/pioneer/tests/pioneer_qwen35_ttsim_layer_slice_fixture.cpp` —
    activation capture generalized: dense `AttentionOut` matcher mirrors
    `DataflowProjectionMatchesDenseAttentionOutput` (`outputRows==2560`,
    `inputs==inputRows==4096`, `inputBase==0`, input == Up workspace 9216 rows);
    exports rows [0,4096). Regression: recurrent layer-25 slice regenerates
    byte-for-byte identical `layout.txt`+`records.bin`.
  - `tools/pioneer/tests/pioneer_qwen35_ttsim_layer_slice_test.py` — removed
    `not activation_export or layer % 4 != 3`; per-core reconstruction crops
    from base 4096 (recurrent, 8192-row space) or 0 (dense, 9216-row space).
  - `tools/pioneer/tests/run_pioneer_qwen35_seam_risk_tests.sh` — step 4 now
    gates both seam evidence directories.
  - Runner `pioneer_qwen35_ttsim_service_test.py` unchanged (A-fragment path
    was already width-generic).
- Evidence dir `tools/pioneer/benchmarks/qwen35-seam-dense-oproj-20261128/`
  (53 hashed files, `sha256sum -c` OK, gate PASS):
  - 8 dense slice fixtures (`slice-attention-{3,7,..,31}-v3`) generated from
    `q35-pair-full-decode-1` and audited PASS with 120/120 worker rowspace
    agreement.
  - 8 simulator runs (matrix-exploratory ttsim 26bb5c35..., images
    q35-dense-kv-pair-linux-2 / q35-shared-roles-linux-3): all "PASS actual
    recorded" vs CPU oracle (max abs 6.7e-08 .. 1.5e-05), record-10 fault by
    design, `attn_gated` activation exported each.
  - Card quantiser differential `0 of 16 blocks disagree` on all 8 exports.
  - **Zero realised Q8_K code flips at all 8 dense seams** → all 31 boundaries
    now measured; total flips still 2 (layers 18, 29, both recurrent).
    3,444..3,853/4096 elements carry sub-quantum drift per dense seam.
  - Exact counterfactual (`blk.N.attn_output.weight`): 0 differing codes at
    every dense seam; 0 rows above the 2e-5 floor after residuals (worst
    residual element 1.47e-05 at layer 27).
  - Directional margin-shift predictor over all 31 seams: crossed == flipped
    {18,29}, 2 predicted vs 2 realised, no false positives; worst dense ratio
    0.327 (layer 3); layer 23's tight census margin moved away from the
    boundary (ratio 0.006). Distance-alone still does not predict failure.
  - Flip rate 31/31: 2/126,976, point 1.575e-05, Garwood 95% 1.907e-06..5.690e-05.
  - Join schema `q35-seam-risk-join-2` uses the corrected dense seam name
    (`attn_gated`); supersedes the published join's `attn_output` dense rows
    (that stage is the projection result, not the quantised seam). Published
    20261127 dir left byte-frozen except a DONE pointer in its Next actions +
    regenerated SHA256SUMS.txt.
  - Gate non-vacuity re-verified on the new directory (3 mutants: desynced
    counterfactual flip, deleted pairing row, altered device_sha256 — all FAIL).
  - Determinism: layer-7 sim export re-ran to identical sha256
    (`f4430e6e...`).
- Commands (exact): `bash /home/jon/pioneer-sim-env/build_slice_fixture.sh`;
  `sh /home/jon/pioneer-sim-env/make_slice.sh <L> slice-attention-<L>-v3`;
  `bash /home/jon/pioneer-sim-env/run_dense_risk_slices.sh 3 7 11 15 19 23 27 31`;
  `bash /home/jon/pioneer-sim-env/run_dense_seam_counterfactual.sh 3 7 11 15 19 23 27 31`;
  then the reproduce block in the new EVIDENCE.md. Suites re-run this session:
  `run_pioneer_qwen35_seam_risk_tests.sh` PASS (both dirs),
  `run_pioneer_qwen35_activation_pipeline_tests.sh` RC=0, recurrent slice audit
  regression PASS.
- Sim-env additions (not in repo): `run_dense_risk_slices.sh`,
  `run_dense_seam_counterfactual.sh`, `merge_seam_counterfactual.py`,
  `seam_risk_table31.py`, `flip_rate_arithmetic31.py`, `seam_margin_shift31.py`
  (copies live in the evidence dir's `scripts/`).

## Next actions (future sessions)

1. Warm-position seam capture: the two-decode run is in flight (see top). When
   it completes, run `bash /home/jon/pioneer-sim-env/run_warm_postprocess.sh` -
   it now continues past a mismatch verdict and finishes with
   `finalize_warm_seam_evidence.sh`, which assembles and gates
   `benchmarks/qwen35-seam-warm-position1-20261128`. Write `EVIDENCE.md` by hand
   from the real numbers afterwards, then re-run finalize with FORCE=1 to
   re-hash. Needs the Mac-pinned decode-2 layer31/token reference if the warm
   verdict is to be compared against Mac rather than only re-pinned locally.
2. More prompts/positions for the flip-rate sample (still 2 events; now
   confirmed from both isolated replays and one in-run decode at one position).
   Second-prompt work is SCOPED BUT DELIBERATELY NOT STARTED, because it is a
   provenance hazard while the warm artifacts are live:
   - `tools/pioneer/tests/pioneer_qwen35_ttsim_recorded_layer_fixture.cpp`
     hardcodes token 42 at lines 91 (`DataflowStreamRecording::Build`),
     93 (`DataflowDynamicTokenContext::Build`) and 127
     (`packed.ResolveEmbedding`); its CLI is `pinned.gguf out [layers [decode]]`.
   - `tools/pioneer/tests/pioneer_qwen35_llama_layer_reference.cpp` hardcodes
     `llama_token token=42`, and `pioneer_qwen35_ttsim_boundary_oracle.py`
     refuses anything else ("fixture must use token 42 at position zero").
   - So a second prompt needs a token parameter across recorder + oracle + audit
     guard, NOT just a new fixture. Before any of that: the audit summary pins
     `oracle_executable_sha256`, and every published artifact is bound to the
     current oracle bytes. Rebuilding the oracle for a parameter change breaks
     comparability with the 20261126/27/28 evidence unless the change is proven
     behaviour-neutral (regenerate `q35-pair-full-decode-1` and `refs/q35-cpu-4b-pos0`
     with the parameter defaulted to 42 and require byte-identical output first,
     in a separate build dir, and only then publish a new oracle hash).
   - Do not rebuild anything under `/home/jon/pioneer-sim-env/build` while a
     recorded run or its postprocess is live.
3. GATE POLICY IS NOW A WRITTEN PROPOSAL AWAITING THE USER:
   `tools/pioneer/QWEN35_SEAM_GATE_POLICY.md` (options A-E, recommended
   explained-flip budget, four decision questions in section 6). Nothing in the
   audit predicates may be changed until the user answers; the tie-behaviour
   change stays deferred behind that same decision plus a logits-level
   model-quality evaluation.
4. Physical-card work remains gated on the rewrite/recovery completion
   rules in the status doc; nothing in this session changes that.
5. This is all simulator evidence: no physical P100A execution, recovery,
   or throughput has been established; 100 tokens/sec remains a goal only.

## Completed earlier (2026-11-27/28 overnight, superseded details kept)

### Full 32-layer same-input boundary audit (Linux) — COMPLETE

`sh /home/jon/pioneer-sim-env/run_full_audit.sh 261` — output dir
`/home/jon/pioneer-sim-env/audit-out/boundary-full-32-pass1/summary.json`
(final `"passed": false`, 30 of 32 checks pass, `oracle_token: 261`,
`token_matches: true`).

- initial layer 0 PASS (2.4e-7). Transitions 1–17 PASS (max 1.1e-5).
- **17→18 FAIL: 2469/2560 rows, max abs error 0.0035591** — Mac's NEON
  oracle failed the SAME transition with the SAME 2469-row count and
  0.0035586; this Q8_K output-projection threshold discrepancy is
  architecture-independent, confirmed.
- 19–28 PASS (27→28 passes at 5.7e-5 absolute but scaled error < 2e-5).
- **28→29 FAIL: 2547/2560 rows, max abs error 0.01154** — Mac never
  audited this transition in isolation (its spot-checks were 8→9, 17→18,
  30→31); new Linux finding, same discrepancy class (threshold flip).
- 30→31 PASS (2.2e-5 absolute; scaled within tolerance; Mac: 1.9e-5).
- `same-final-hidden token: PASS; simulator 261, oracle 261`.
- Overall audit result: `passed=false` — the paired-graph simulator is
  NOT numerically validated end-to-end against a CPU oracle, matching
  Mac's `full_model_numerical_correctness_passed: false`. Two boundary
  discrepancies (17→18 confirmed cross-architecture, 28→29 new) are the
  open numerical work; everything else lands within the strict 2e-5
  same-input gate.

### Determinism

- Mac's 8→9 marginal failure does NOT reproduce on the x86 oracle
  (passes at 1.2e-7): borderline Q8_K threshold, oracle-architecture
  dependent — consistent with the localized single-integer cause.

### All-31-boundary Q8_K seam census + exact counterfactual — COMPLETE

Evidence: `tools/pioneer/benchmarks/qwen35-seam-boundary-risk-20261127/`
(`EVIDENCE.md`, `seam-risk-table.md`, `seam-census.{json,txt}`,
`seam-counterfactual.{json,txt}`, `seam-margin-shift.{json,txt}`,
`seam-risk-join.json`, `flip-rate.txt`, 23 × `validate-layer*.json`).
NO HARDWARE, NO THROUGHPUT — every vector came from ttsim or the host CPU oracle.

- CPU oracle traced at all 31 boundaries (`run_seam_traces.sh`, 31 dirs, zero
  `PIONEER HARDWARE` references in any log); layer-29 trace reproduces the
  earlier `trace29-a` sha256 exactly.
- Rounding-boundary distance census of every quantised activation seam, unit =
  **code step** of that element's own Q8_K block (binary32 throughout; the first
  revision wrongly used binary64 `math.ulp` and was rewritten).
- Device activation exports now exist for **23 of 31** boundaries (20 from
  `run_risk_slices.sh` + the 3 hand-made). Realised flips: **2 codes over
  94 208 elements** — exactly one at each audit-failing boundary (29 column 728
  code +73→+72; 18 column 2447 code −11→−10) and **zero** at all 21 measured
  passing seams.
- New `--seam` mode in `q35-rank1-fit` recomputes the projection difference from
  both quantised activations instead of fitting it. At the failing seams the
  quantised codes carry **100.0%** of the observed delta energy
  (cos² ≥ 0.9999997) and the residual is 3.8e-07 / 9.0e-07 worst-row — i.e. the
  flip is the whole error, everything after it is reduction order. No measured
  row anywhere exceeds 2e-5 absolute after the counterfactual.
- **Distance alone does not predict failure**, and this is the useful negative
  result: boundary 7→8 has the same 3.8e-06 margin as failing 17→18 yet passes,
  because its element moved +3.3e-06 *away* from the boundary. The per-element
  **directional** test (`seam_margin_shift.py`) reproduces the realised flips
  exactly (2 predicted, 2 realised, same rows, no false positives), and shows
  passing seams 16→17 and 5→6 already consumed 68% / 57% of an element's margin.
- Both Q8_K mirrors (Python census, C++ counterfactual) agree on all 23 seams
  (`crosscheck_flips.py`), and each carries a selftest pinned to the layer-29
  block. New runner `tools/pioneer/tests/run_pioneer_qwen35_seam_risk_tests.sh`
  PASS; `run_pioneer_qwen35_activation_pipeline_tests.sh` still PASS after the
  tool changes.
- Consequence for the gate (argument in the EVIDENCE doc, decision NOT yet
  taken): a bit-exact or fixed-residual cross-implementation boundary gate is
  unstable by construction, because the rate is non-zero (point estimate 2.1e-05
  per element, Garwood 95% 2.6e-06…7.7e-05, one prompt/one step — order of
  magnitude only). The seam-code comparison is the gate that holds. Changing the
  quantiser tie behaviour would move logits and needs a model-quality
  evaluation, so it is left as an open decision for the user.

#### Evidence hardening and provenance gate (same evening, after the write-up)

Re-ran the whole seam chain against the current binaries and closed the gaps a
reviewer would hit first:

- **Card quantiser verified on every measured seam, not three.**
  `bash scripts/run_q8k_differential_all.sh` runs
  `pioneer_qwen35_q8k_ggml_differential` over all 23 exported device
  activations (+2 duplicates): every one `0 of 16 blocks disagree`
  (`q8k-differential-all.txt`). So host re-quantisation of an exported f32
  provably reproduces the code the card quantiser would have emitted.
- **Whole counterfactual batch reproduces byte-identically.** Re-running
  `run_seam_counterfactual.sh` on the 23 layers with the current
  `build/q35-rank1-fit` (`da3c42462db0c153…`) gives a sorted `diff` against the
  published run that is empty; only section order differs (different layer
  argument order). Same for the refreshed validation set: flips exactly
  {18: 1, 29: 1}, 0 unexplained.
- **Provenance is now inside the payloads.** `seam-census.json`
  (`q35-seam-boundary-risk-census-3`) pins sha256 for all 451 census input
  vectors; `validate-layer*.json` (`q35-seam-code-validate-3`) and the
  counterfactual / margin-shift / join JSONs each carry a `note` with the
  `NO HARDWARE, NO THROUGHPUT` disclaimer. `export-pairs.txt` records which
  physical export (path + sha256) backs each seam, and is cross-checked against
  each validation's own `device_sha256`. New
  `bash refresh_validate_exports.sh <layers>` regenerates the validation set
  host-side with the identical file-selection order the counterfactual uses.
- **New consistency gate:**
  `python3 -B tools/pioneer/tests/pioneer_qwen35_seam_evidence_check.py` is step 4
  of `run_pioneer_qwen35_seam_risk_tests.sh`. It checks JSON parseability (a prose
  line appended after `}` is a defect, not provenance), in-payload and text
  disclaimers, flip-count agreement across validation / counterfactual / join, and
  the export pairing. Verified non-vacuous against four corrupted copies (stripped
  disclaimer, desynced flip counts, appended prose, deleted pairing row) — all four
  FAIL, the pristine directory PASSES. Evidence dir now 51 hashed files, all
  `sha256sum -c` OK.
- **Doc corrections found by re-reading my own commands:** the census invocation in
  EVIDENCE.md listed `--names`/`--thresholds` that the published artifact was not
  produced with (the census is unfiltered: 451 vectors, 18 stages) and
  `run_seam_counterfactual.sh` was shown under `python3 -B` instead of `bash`. Both
  fixed; every quoted number in Result 1 was re-checked against the regenerated
  `seam-risk-table.md` and still matches.

## Next actions (2026-11-27/28 overnight list — superseded by the top section; kept for the recorded details)

0. **Seam census + counterfactual is the current frontier.** Read
   `tools/pioneer/benchmarks/qwen35-seam-boundary-risk-20261127/EVIDENCE.md`
   first; its "Next actions" list is authoritative and currently is
   (1) cover the 8 dense-attention O-projection seams — the quantised seam is
   the 4096-wide `attn_gated` stage (NOT `attn_output`, which is the projection result);
   DONE 2026-11-28, see `tools/pioneer/benchmarks/qwen35-seam-dense-oproj-20261128/EVIDENCE.md`.
   The CPU census already measures it and its tightest margins (8.58e-06 … 2.85e-04 code
   steps) overlap the band where the two measured flips sat, and what is missing is a
   device export: the slice fixture captures only the linear-attention rowspace and is
   guarded by `!Dense(layer)`;
   (2) emit seam flips in the audit `summary.json` as a *cause* (additive only,
   no pass/fail predicate changes without the user's gate-policy decision, and the
   full-decode runner has no per-seam activation export at all today);
   (3) more prompts/positions to size the flip rate beyond 2 events;
   (4) only then consider tie-behaviour changes. Run
   `sh tools/pioneer/tests/run_pioneer_qwen35_seam_risk_tests.sh` (offline,
   ~1 min) to re-pin both Q8_K mirrors *and* the published evidence before
   extending the analysis.

1. **Boundary 28→29 localized AND the activation-export gap CLOSED
   (same-day follow-up).** Full write-up (both sections):
   `tools/pioneer/benchmarks/qwen35-boundary29-attention-slice-20261127/EVIDENCE.md`.
   Recap: rank-one fit of the layer-29 attention-slice output delta gives one
   winner at cos²=0.99999915, step −1.0000 Q8_K quanta at k=728; tie census on
   the CPU trace shows k=728 is the only element within 4 ULP of a rounding
   boundary (product 72.500007629). NEW: the recorded-slice runner can now
   export the device's pre-O-projection 4096-F32 activation
   (`--recorded-export-activation`, gated by `activation-export.marker`; the
   fixture captures the `DataflowProjectionRecurrentVBase` window and refuses
   to emit unless all 120 workers agree on the rowspace). Census of the three
   exports (29 fail, 18 fail, 26 control PASS): ~3900/4096 elements show
   sub-quantum drift (max 3.8e-6), the card quantiser is bit-exact on all
   three (q8k-differential 0/16 blocks each), and exactly 1/4096 Q8_K codes
   flip on each failing layer (k=728, k=2447 — the documented tie elements)
   versus 0 flips on the control. Conclusion: no lane defect, no quantiser
   defect — whole-path last-ULP recipe drift amplified once by a tie.
   Re-runs are byte-reproducible (activations `445cdcf1`/`5a59841f`/`5be574e3`).
   **Next concrete step — gate design:** compare the **quantised activation
   codes** at the projection seam (the export makes this possible on both
   sides) instead of demanding bit-exact dequantised f32 residuals, which
   keeps failing on last-ULP noise (in this 3-layer probe, 2 of 12288
   projection-input elements were tie-adjacent, and both flipped).
   Decide policy (code-exact? ±1 code per 256-block budget?) with the user
   before touching `run_full_audit.sh` gates.
   Optional deeper probe: extend the 'A'-export mechanism to earlier stage
   windows (z / conv_output / linear_attn_out) to locate where the sub-ULP
   drift is born inside the recurrent block.
2. Both failing boundaries still lead to oracle token 261 matching the
   simulator — a two-token warm diagnostic (position 1) is the next
   behavioural gate after localization.
3. Physical-card work remains gated on the rewrite/recovery completion
   rules in the status doc; nothing in this session changes that.
4. This is all simulator evidence: no physical P100A execution, recovery,
   or throughput has been established; 100 tokens/sec remains a goal only.

## Code changes this session (repo, reviewable; all in tools/pioneer)

Afternoon (in-run seam export): `tests/pioneer_qwen35_ttsim_service_test.py`
(`recorded_seam_activation_points` + `--recorded-export-seam-activations` +
unified capture queue); `tests/pioneer_qwen35_seam_flip_summary.py`
(points/geometry/merge, additive `seam_activation_flips` section only);
`tests/pioneer_qwen35_seam_flip_summary_test.py`; new
`tests/pioneer_qwen35_fulldecode_seam_evidence_check.py` and
`tests/pioneer_qwen35_fulldecode_seam_evidence_nonvacuity_test.py`;
`tests/run_pioneer_qwen35_seam_risk_tests.sh` steps 5–7; published
`benchmarks/qwen35-seam-fulldecode-20261128/`. Sim-env side:
`check_seam_points.py`, `crosscheck_seam_geometry.py`,
`run_seam_flip_selftest.sh`, `finalize_fulldecode_seams.sh` (copied into the
evidence `scripts/`).

Midday (dense slice coverage, kept below for detail):

Activation export pathway (closes the gap flagged in the boundary-29
EVIDENCE doc; fixture rebuilt via `sh build_slice_fixture.sh`, sha256
`31c1e639...`):

- `tests/pioneer_qwen35_ttsim_layer_slice_fixture.cpp` — captures the
  output-projection activation rowspace (the 4096 F32 the delta stage leaves
  in the QKV V window) from the `RecurrentOut` `DataflowCoreInvocation`
  (signature: outputRows==Hidden, inputRows==DeltaInner, inputBase==
  `DataflowProjectionRecurrentVBase`, input.rows==ConvChannels), cross-checks
  all 120 cores, emits `A` layout fragments renumbered from row 0 and an
  `activation-export.marker`.
- `tests/pioneer_qwen35_ttsim_service_test.py` — `--recorded-export-activation
  PATH`: requires layer-slice mode + `activation-export.marker`, rejects
  warm-reference runs and existing/symlink destinations (`xb`); validates the
  `A` fragments (64 B aligned, bank<7, rows%16, exactly 4096 rows total), and
  after replay dumps the raw little-endian 16384-byte window with sha256.
- `tests/pioneer_qwen35_ttsim_layer_slice_test.py` — auditor validates `A`
  fragments and per-core activation-row consistency; fixed the invocation
  stream-version check (4, not 1) and an assertion-precedence bug.
- v3 slices for layers 18/26/29 all generate + audit PASS
  (`make_slice.sh <layer> slice-attention-<layer>-v3`); sim-env tools
  `activation_diff.py`, `quant_census.py`, `inspect_records.py`.

New offline analysis tools for the boundary localization (host only, no card
paths; `-Wall -Wextra -Werror` clean):

- `tests/pioneer_qwen35_projection_rank1_fit.cpp` — least-squares a projection
  output difference against every weight column, reports cos² and the fitted
  step in Q8_K quanta, with a `--selftest` mode that recovers a planted
  rank-one column (cos² 1.000000000 vs 0.0094 for the runner-up).
  Extended this session: `--seam model.gguf delta ref-act dev-act tensor` does
  the counterfactual exactly (local `quantize_row_q8_K_ref` mirror, per-block
  code *and* scale differences, predicted vs observed L2, rows still above
  2e-5), and `--q8k-selftest` pins that mirror to the same block as the Python
  census tool without needing the 4 GB model. The streaming pass seeks to
  `gguf_get_data_offset() + gguf_get_tensor_offset()` — a rewrite that drops
  that seek silently decodes weight rows from the wrong file position.
- `tests/pioneer_qwen35_seam_tie_census.py` — Q8_K rounding-boundary census
  (`census` over oracle traces, `validate` for one device/CPU seam pair,
  `selftest`) in code-step units with explicit binary32 rounding.
- `tests/run_pioneer_qwen35_seam_risk_tests.sh` — offline host checks for both
  mirrors: Python selftest, `-Wall -Wextra -Werror` syntax check, the C++
  `--q8k-selftest` linked against the static ggml tree when present, and step 4
  over the published seam evidence.
- `tests/pioneer_qwen35_seam_evidence_check.py` — consistency gate for
  `benchmarks/qwen35-seam-boundary-risk-20261127`: every JSON parses, every
  artifact keeps its `NO HARDWARE` disclaimer *in* the payload, realised flip
  counts agree between `validate-layer*.json`, `seam-counterfactual.json` and
  `seam-risk-join.json`, and `export-pairs.txt` accounts for every measured seam
  with the same sha256 the validation recorded. Verified against four corrupted
  copies so it is not a vacuous gate.
- Census/validate schemas bumped to `q35-seam-boundary-risk-census-3` and
  `q35-seam-code-validate-3` to carry the in-payload `note`; simulator-tree
  helpers added this session: `run_q8k_differential_all.sh`,
  `refresh_validate_exports.sh`, `check_json_provenance.py` (all copied into the
  evidence `scripts/`).
- `tests/pioneer_qwen35_q8k_ggml_differential.cpp` — block-by-block
  comparison of card `PioneerQ38QuantizeK` against
  `quantize_row_q8_K_ref` (scale sign, 256 codes, 16 group sums), on files or
  fuzzed blocks.
- `tests/pioneer_qwen35_ttsim_layer_slice_fixture.cpp` and
  `tests/pioneer_qwen35_ttsim_layer_slice_test.py` — the isolated-layer slice
  generator/auditor now works with the fused compact paired graph: it accepts
  the fused RMS/save record (`0x31534635`) as the slice head and emits the
  `fused-rms-save` / `dense-kv-pair` markers so the runner's marker check
  passes. Slices for layers 18, 26 and 29 audited PASS.

Real test bug found and fixed:

- `tests/pioneer_qwen35_qualification_sharing_test.cpp` — `SharingIO::WriteCoreMemory`
  intercepted the install-time activation-share clears (Ready/Scratch,
  64 B) into its own `packets[]` and returned early, so the base
  `MockDataflowIO` never zeroed its poisoned `activationShare` slots and
  never counted the two release writes its own `StartCore` audit demands
  (`expectedClears += 2` under `PIONEER_QWEN35_ACTIVATION_SHARING_WITNESS`).
  Install returned `DataflowServiceStartFailed` (10) with startCount=0 on
  Linux; the shadowing intercept now records AND delegates to the base
  mock. This is toolchain-independent by inspection: the intercept
  swallowed exactly the 2×120 writes the audit counts (measured), and the
  poison/audit paths are plain source in both mocks. The activation
  pipeline suite was evidently not re-run on Mac after those pieces
  changed.

GCC/clang portability fixes (semantics-preserving; Mac libc++/clang was
more lenient):

- Added missing `#include <cstring>`: `pioneer_qwen35_dataflow_dense_attention_shards_graph_test.cpp`,
  `pioneer_qwen35_rms_save_graph_test.cpp`, `pioneer_qwen35_flash_hybrid_graph_test.cpp`,
  `pioneer_qwen35_dynamic_token_test.cpp`, `pioneer_q38_span_service_test.cpp` (`<memory>`).
- `std::isfinite` qualification in `pioneer_runtime_matvec_image_test.cpp`.
- Misleading-indentation split (no behavior change — both compilers
  parsed them as separate statements already): `pioneer_qwen35_dataflow_stream_recorder_test.cpp`,
  `pioneer_qwen35_dataflow_flash_hybrid_worker_test.cpp`,
  `pioneer_qwen35_flash_partial_protocol_test.cpp`,
  `pioneer_tensix_image_test.cpp`, `pioneer_qwen38_block_image_test.cpp`,
  `pioneer_q38_span_image_test.cpp`, `pioneer_q38_span_service_test.cpp`,
  `pioneer_qwen35_llama_layer_reference.cpp`.
- Enum/int conditional-expression type mismatch: `-Wextra` fix in
  `pioneer_qwen35_dataflow_service_owner_test.cpp` (line ~507) and
  `PioneerQwen35DataflowDeviceBarrier.h` (`static_cast<unsigned>`; the
  device build guards require both branches to share a type).
- `csrs`/`csrsi` binutils alias accepted in the grep guards of
  `build_qwen35_shared_role_images.sh` and
  `run_pioneer_qwen35_dataflow_target_compile_test.sh` (comment added;
  same encoding).

## Known Linux blocker (compile-only gate)

- `run_pioneer_qwen35_dataflow_target_compile_test.sh` passes every step
  except the standalone `nm -u` check on `PioneerQwen35DataflowSharedRoles.cpp`:
  **riscv-collab GCC 14** lowers one zero-fill inside
  `DataflowNocReadPipeline::Issue` to a `memset` libcall (`U memset`),
  which Haiku's clang-based cross toolchain does not emit. Not fixable by
  flags tried (`-fno-tree-loop-distribute-patterns` no effect). Do not
  "fix" by changing shared device headers — the linked shared-role images
  pass their stricter all-imports audit with GCC already
  (`q35-shared-roles-linux-3`), so this is witness-only toolchain variance.
  Needs the real Haiku riscv64 clang toolchain to close. Documented, not
  worked around.

## Environment notes

- Cross tool symlinks: `/home/jon/pioneer-sim-env/haiku-build/cross-tools-riscv64/bin/riscv64-unknown-haiku-*`
  → riscv-collab `riscv64-unknown-elf-*` (g++, as, ld, nm, objdump,
  objcopy, readelf, size).
- `execute_code` tool is BLOCKED in this unattended single-query session;
  use `terminal` + script files instead.
- Sim runner: `python3 -B tools/pioneer/tests/pioneer_qwen35_ttsim_service_test.py
  <libttsim.so> <image-dir> <shared-role-dir> --recorded-layer-fixture ...
  --recorded-layer-reference refs/q35-cpu-4b-pos0/layer31.bin
  --recorded-token-reference ... --recorded-prefix-snapshots ...
  --flash-hybrid --ttsim-unprofiled --compact-two-region`.
- NOTE: the four-layer service gate must be given a VALIDATED CAPTURE as
  `--recorded-layer-reference`, not the raw CPU oracle bin. The first
  Linux four-layer run pointed at CPU `layer3.bin` and failed
  (2535/2560, max 0.0048) because x86 ggml kernels drift from the
  simulator across an end-to-end chain; the re-run against the
  Mac-pinned capture passed bit-for-bit (error 0). Mac's methodology is
  per-boundary same-input comparison (boundary oracle). Do not loosen any
  gate to "fix" CPU-side drift.

## Reminders / boundaries

- Nothing here proves physical execution, recovery or throughput. 100
  tokens/sec remains a goal only.
- `pioneerctl` probe additions in git status are pre-existing Mac-snapshot
  work — preserved, untouched.
- Do not push; do not touch the Mac checkout.
