#!/bin/sh
# Chained DECODE handoffs on the PAIRED full-32-layer fused qwen35 4B
# fixture (SIMULATOR ONLY; NO HARDWARE, NO THROUGHPUT CLAIMS).
#
# Run 0 executes the published prompt capture + the position-1 decode
# handoff exactly as run_two_run_warm_seam.sh does.  The NEW behaviour is
# that after every position the runner reads back the real 32-position K
# image and the GDN read/write state from the simulator, commits the next
# ticket with the position-generic resident_decode_chain_command, and
# executes position 2..N on-device (even positions ping the KV row space).
# Each position is compared against the frozen macOSX 4B reference pair
# $root/deepchain/chain-32 (pos*-layer31.bin/token.txt) under
# --recorded-diagnostic-continue, so a finite layer mismatch stops that
# position but the chain continues to the next recorded position.
#
# usage: run_chain_decode.sh <tag> <runs> [teacher-force]
#   teacher-force: feed each position's frozen CPU-chain reference token into
#   the next handoff instead of the device candidate (--recorded-chain-
#   teacher-force). The device's own tokens are still compared and reported.
set -eu
root=/home/jon/pioneer-sim-env
repo=/home/jon/haiku-p100a-hermes
tag=$1
runs=$2
mode=${3:-free-run}
target=$root/deepchain/run-$tag
EXTRA=''
if [ "$mode" = teacher-force ]; then EXTRA='--recorded-chain-teacher-force'; fi
if [ -e "$target" ]; then echo "REFUSE: $target exists"; exit 2; fi
mkdir -p "$target"
cd "$repo"
python3 -B tools/pioneer/tests/pioneer_qwen35_ttsim_service_test.py \
    "$root/ttsim-matrix/src/_out/bh/libttsim.so" \
    "$root/build/q35-dense-kv-pair-linux-2" \
    "$root/build/q35-shared-roles-linux-3" \
    --recorded-layer-fixture "$root/fixtures/q35-pair-full-decode-1" \
    --recorded-layer-reference "$root/refs/q35-cpu-4b-pos0/layer31.bin" \
    --recorded-token-reference "$root/refs/q35-cpu-4b-pos0/token.txt" \
    --recorded-prefix-snapshots "$target/prefix" \
    --recorded-warm-snapshots "$target/warm" \
    --recorded-export-seam-activations "$target/seam" \
    --recorded-state-layout "$root/layouts/paired-full-decode-1-state-layout-mirrored.txt" \
    --recorded-first-state-output "$target/state-position0" \
    --recorded-position-state-output "$target/positions" \
    --recorded-decode-runs "$runs" \
    --recorded-chain-reference-dir "$root/deepchain/chain-32" \
    --recorded-diagnostic-continue \
    --recorded-diagnostic-output-dir "$target/diag" \
    --flash-hybrid --ttsim-unprofiled --compact-two-region \
    ${EXTRA:+"$EXTRA"} \
    > "$target/run.log" 2>&1
echo "chain-$tag: runner exit 0; $runs chained decodes ($mode); NO HARDWARE" >> "$target/run.log"
