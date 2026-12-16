# Qwen 3.5 4B - 8-position teacher-forced chained decode: diagnostic NOT A PASS

Date: run 2026-12-14 23:56 UTC -> 2026-12-15 16:27 UTC, assembled 2026-12-15.
Host: Linux snapshot, exploratory ttsim + host CPU tools only.
NO HARDWARE WAS USED. NO THROUGHPUT WAS MEASURED. NOTHING HERE IS A
PHYSICAL-CARD RESULT OR A MODEL-QUALITY CLAIM.

## What this run exercises

One process, one resident 120-worker simulated fleet, eight chained
recorded decodes of `q35-pair-full-decode-1` in TEACHER-FORCE mode
(`run_chain_decode.sh chain8tf2 8 teacher-force`, runner flag
`--recorded-chain-teacher-force`). At each hop the token fed into the
next position is this position's frozen CPU-oracle reference token
(`deepchain/chain-32/pos<k>-token.txt`), not the device's own argmax, so
positions 2..7 are same-conditioned against the frozen chain (positions
0 and 1 share the chain-32 conditioning too). Every position exported its
full deep state (104 groups + marker), its 32 O-projection seam
activations, its per-position layer snapshots and diag files, and was
compared for evidence (not gated) under `--recorded-diagnostic-continue`.

Terminal verdict (designed): `RuntimeError: diagnostic chained decodes
completed with numerical mismatches; NOT A PASS` after every artifact was
written. This run is a diagnostic NOT A PASS, not a pass.

## Results (from the checker outputs in this directory)

| position | device token | frozen-chain reference | hidden vs reference (max abs / max scaled) | differing rows | gate-15 state |
|---|---|---|---|---|---|
| 0 | 261 | 261 | 0.323392868 / 0.240807623 | 2560/2560 | PASS |
| 1 | 1850 | 89598 | 0.206212282 / 0.204635322 | 2560/2560 | PASS |
| 2 | 220 | 220 | 0.350399017 / 0.175681026 | 2560/2560 | PASS |
| 3 | 97919 | 97919 | 0.255668640 / 0.155798316 | 2559/2560 | PASS |
| 4 | 98300 | 98300 | 0.273718834 / 0.134553254 | 2558/2560 | PASS |
| 5 | 95789 | 95789 | 0.142992854 / 0.142992854 | 2558/2560 | PASS |
| 6 | 3709 | 3709 | 0.218978882 / 0.125157118 | 2558/2560 | PASS |
| 7 | 97919 | 42 | 0.184250832 / 0.159414351 | 2560/2560 | PASS |

Every position has finite hiddens and complete exports (`marker=True`,
state files `{S:24, D:24, H:24, K:8, C:24}`, warm layer31 snapshot and
seam marker True) per `check-chain-run.txt`. Token disagreements at
position 1 (1850 vs 89598, the known near-tie class) and position 7
(97919 vs 42) do not change conditioning of the following positions
because the teacher-force feed uses the reference token. Hidden drift
versus the frozen chain is same-order across positions (0.143..0.350 max
abs), not growing monotonically with depth; `check_chain_run.py`'s
`max_rel` column is dominated by tiny-magnitude words and is flagged
DIVERGED at every position.

Re-pin and inventory:

- Position-zero prefix: 32/32 layer captures byte-identical to the
  published capture set (`compare-position0-prefix.txt`, `checked=32
  differ=0`).
- Position-zero seam exports: 32/32 sha256 match the published
  `qwen35-seam-fulldecode-20261128/in-run-exports.txt`
  (`compare-position0-seam.txt`, `checked=32 drift=0`).
- Position-zero token: 261, matching the pinned CPU reference exactly.
- `chain-position-state.txt` (gate 15): `PASS 8 chained positions:
  ping-pong slots advanced exactly as the device parity rule, dense KV
  history and future slots stayed untouched, position-0 exports
  cross-match; simulator state evidence only, NO HARDWARE, NO
  THROUGHPUT`.

## Checkers' verdicts

- `check_chain_run.py`: AT LEAST ONE POSITION DIVERGED (all 8 positions
  DIVERGED, log_verdict=DIAG flagged; tokens OK at 0,2,3,4,5,6; TOKEN
  mismatch at 1 and 7). Diagnostic evidence, not a pass.
- `pioneer_qwen35_chain_position_state_check.py --expect-positions 8`:
  PASS over all 8 positions.
- `post_chain4.sh chain8tf2 8` exited 0 with results in
  `/home/jon/pioneer-sim-env/chain4-results-chain8tf2`.

## Next analysis step

The TF chain is same-conditioned at positions 2..7, so the per-position
hidden drift (0.14..0.35 max abs) is a numerics judgment rather than a
continuation difference. Next: attribute the drift with the existing
seam/position analysis path - compare position-1 diag byte-identity
against chain4, then use the seam exports and frozen-chain state to
localise whether the drift is the known CPU-oracle attention-kernel /
Q8_K tie class or a depth-growing divergence. No new long simulation is
required for the first offline comparisons.

## Contents

`run.log`, `final-verdict.txt`, four checker outputs, per-tree sha256
digests (`state-digests-*.txt`; the 102 MB state trees stay in the
sim-env run dir), `provenance.txt`, `scripts/`, and self-excluding
`SHA256SUMS.txt`. SIMULATOR/HOST EVIDENCE ONLY: NO HARDWARE, NO
THROUGHPUT.
