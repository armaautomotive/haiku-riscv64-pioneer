#!/bin/bash
# Post-run verification for a chained free-run decode (SIMULATOR ONLY; NO
# HARDWARE, NO THROUGHPUT). Usage: post_chain4.sh <tag> <positions>
#   1. preconditions: every per-position seam/warm/state marker and export;
#   2. position-zero prefix re-pin against the published capture set;
#   3. position-zero seam re-pin against the published digest manifest;
#   4. position-zero token pin (261);
#   5. frozen CPU-oracle chain comparison (check_chain_run.py): per-position
#      diag verdicts and export inventory; layer31 magnitudes carry the known
#      toolchain/reference drift and are evidence, not a gate;
#   6. device-side per-position state accounting (repo gate 15 checker):
#      ping-pong parity, dense KV untouched/history slots, cross-format.
set -eu
root=/home/jon/pioneer-sim-env
repo=/home/jon/haiku-p100a-hermes
tag=${1:-chain4}
n=${2:-3}
run=$root/deepchain/run-$tag
published=$root/snapshots/q35-pair-full-linux-1
evidence=$repo/tools/pioneer/benchmarks/qwen35-seam-fulldecode-20261128
res=$root/chain4-results-$tag

[ -d "$run" ] || { echo "no run directory $run"; exit 2; }
[ -f "$run/seam/seam-execution-complete.marker" ] || { echo 'position-zero seam marker missing'; exit 2; }
[ -f "$run/state-position0/worker-audit-complete.marker" ] || { echo 'position-0 state marker missing'; exit 2; }
[ -f "$run/positions/position0/position-state-complete.marker" ] || { echo 'position0 deep state missing'; exit 2; }
for k in $(seq 1 $((n - 1))); do
    [ -f "$run/seam/position${k}-seam-execution-complete.marker" ] || { echo "position $k seam marker missing"; exit 2; }
    [ -f "$run/warm/position${k}/execution-complete.marker" ] || { echo "position $k warm snapshots missing"; exit 2; }
    [ -f "$run/positions/position${k}/position-state-complete.marker" ] || { echo "position $k deep state missing"; exit 2; }
done
if [ -e "$res" ]; then echo "REFUSE: $res exists (move it aside first)"; exit 2; fi
mkdir -p "$res"

echo '== 2. position-zero prefix re-pin =='
checked=0; differ=0
for i in $(seq 0 31); do
    cmp -s "$run/prefix/layer$i.bin" "$published/layer$i.bin" || differ=$((differ + 1))
    checked=$((checked + 1))
done
echo "checked=$checked differ=$differ" | tee "$res/compare-position0-prefix.txt"
[ "$differ" = 0 ] || { echo 'PREFIX DRIFT'; exit 3; }

echo '== 3. position-zero seam re-pin =='
rows=0; drift=0
while IFS=$'\t' read -r layer path digest; do
    case "$layer" in ''|*[!0-9]*) continue;; esac
    [ -n "$path" ] && [ -n "$digest" ] || { echo "row for layer $layer is incomplete"; exit 4; }
    got=$(sha256sum "$run/seam/$(basename "$path")" | cut -d' ' -f1)
    [ "$got" = "$digest" ] || drift=$((drift + 1))
    rows=$((rows + 1))
done < "$evidence/in-run-exports.txt"
[ "$rows" = 32 ] || { echo "published seam manifest covers $rows layers, expected 32"; exit 4; }
echo "checked=$rows drift=$drift" | tee "$res/compare-position0-seam.txt"
[ "$drift" = 0 ] || { echo 'SEAM DRIFT'; exit 4; }

echo '== 4. position-zero token pin =='
tok=$(tr -d '[:space:]' < "$run/diag/position0-token.txt")
[ "$tok" = "$(tr -d '[:space:]' < "$root/refs/q35-cpu-4b-pos0/token.txt")" ] || { echo 'token drift'; exit 5; }
echo "position-zero token $tok matches the pinned reference"

echo '== 5. frozen CPU-oracle chain comparison =='
python3 -B "$root/check_chain_run.py" "$run" | tee "$res/check-chain-run.txt"

echo '== 6. device-side per-position state accounting =='
python3 -B "$repo/tools/pioneer/tests/pioneer_qwen35_chain_position_state_check.py" \
    "$run" --layout "$root/layouts/paired-full-decode-1-state-layout-mirrored.txt" \
    --expect-positions "$n" | tee "$res/chain-position-state.txt"
echo "chain-$tag post-run complete: $res; SIMULATOR ONLY, NO HARDWARE, NO THROUGHPUT"
