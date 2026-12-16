# Qwen 3.5 4B / Pioneer P100A: Codex handoff

Codex now owns the rewrite. The V100 Hermes project run and its follow-up
have exited; no project simulator worker or Hermes scheduled job was found
at capture. The Hermes gateway was left running. No Pioneer hardware was
accessed during this handoff.

## Objective

Run the verified Qwen3.5-4B Q4_K_M on the Pioneer P100A, using all available
Tensix cores for projections and no CPU inference or fallback in Work mode.
Verify two valid warm runs, measure decode tokens/sec separately from load
and prompt processing, unload cleanly, and reach 100 decode tokens/sec.
Preserve the 27B setup. Before any card access, check that the previous
diagnostic has exited and the stable driver is idle using the pinned SSH
profile and the project recovery rules. No physical throughput is known.

## State at transfer

- V100 checkout: `/home/jon/haiku-p100a-hermes`, branch `hermes/p100a`,
  committed `7117349e0a14c1a2317d1592114587909b1d285f` on synthetic snapshot
  `88886e2c933049cbf0c3899dc3e5e2b4116b9cc2`. The latest checkpoint was
  modified and the latest evidence directory was untracked. The checkout
  had no Git remote configured.
- `chain8tf2` completed eight teacher-forced simulated positions. The
  state/parity check passed all eight; the numerical diagnostic returned
  **NOT A PASS**. Tokens matched at positions 0 and 2–6; positions 1 and 7
  differed. The final hidden maximum absolute error ranged from 0.143 to
  0.350. No hardware or tokens/sec measurement is represented here.
- The new offline comparison found byte-identical final hiddens and all
  32 seams at positions 0 and 1 between `chain4` and `chain8tf2`. Layerwise
  maxima are not monotonic: for example, position 0 reached 3.18084 at
  layer 26 and ended at 0.323393. These measurements do not by themselves
  establish the cause of the drift. See `CROSS-RUN-COMPARISON.txt` and
  `layer-comparison.csv`.
- The current checkpoint is `HERMES-CHECKPOINT.md`; the latest evidence is
  [the eight-position evidence](../benchmarks/qwen35-chain-teacher-forced-20261214/EVIDENCE.md).
  Its checksum file covers logs, checker outputs, scripts and state digests.

## Captured material

- `hermes-source-snapshot.tar.gz` contains the original binary-capable Git
  patch, `hermes-commit/` (the exact changed files at that commit), and
  `merge-base/` (the original versions of modified files). Extract it into a
  scratch directory to inspect or merge. `committed-files.sha256` lists the
  changed-file hashes. This is an overlay, not a complete Haiku checkout.
- `sim-env-tools/` contains the V100 versions of the chain runner and
  postprocessing scripts. Their paths are V100 specific. `HERMES-SKILL.md`
  records the former agent's workflow.
- `chain-analysis-inputs.tar.gz` contains the frozen CPU chain, both runs'
  seam and final-hidden captures, and the eight-position layer snapshots.
  Model SHA-256: `00fe7986ff5f6b463e62455821146049db6f9313603938a70800d1fb69ef11a4`.
  The GGUF, simulator binaries and build trees remain on the V100 under
  `/home/jon/pioneer-sim-env`. The 920 MB run state remains under
  `deepchain/run-chain8tf2`; per-tree digests are in the evidence directory.
- `SHA256SUMS.txt` covers the handoff files. To reproduce the offline
  comparison, extract the archive into a scratch directory and run:

  ```sh
  python3 -B compare_captures.py /path/to/scratch/deepchain --csv /path/to/layers.csv
  ```

## Integration and next work

The local checkout has later changes than the V100's snapshot. The source
overlay was **not** applied wholesale. In particular, the barrier header,
rewrite status document, CPU reference, slice fixture, slice validator,
service runner and state handoff test have overlapping changes. Compare
the extracted `merge-base/`, `hermes-commit/` and the local files before merging. Preserve
the local full prompt and projection work. The exact V100 checkout remains
available for simulator analysis while this merge is reviewed.

1. Use `layer-comparison.csv` and the archived seams to identify the first
   meaningful difference at identical inputs. Compare dense gated seams
   against frozen references; use same-input boundary analysis before
   attributing drift to the oracle or Q8_K rounding. Position 7's token
   disagreement has not been classified.
2. Reconcile the runner, reference and slice changes with the local rewrite.
   Keep diagnostic verdicts and state handoff checks intact. Do not loosen
   the numerical gate to make a diagnostic look like a pass.
3. Once correctness is established, follow `QWEN35_TTMETALIUM_REWRITE_STATUS.md`
   and the Pioneer recovery rules for physical qualification. Recheck idle
   state immediately before any load, then measure the requested phases
   separately and unload. The 100 tokens/sec goal is still unverified.
