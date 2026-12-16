#!/bin/sh
# Deep-chain oracle: build the chain-mode CPU reference in an ISOLATED
# directory, prove the published position-zero path is byte-identical on the
# new build, refuse malformed chain forms, then run one greedy 32-position
# chain exporting per-position layer outputs and dense Kcur/Vcur/attn_gated/
# attn_residual captures. $root/build (the pinned oracle) is never written.
# Host CPU only: NO HARDWARE, NO THROUGHPUT, NO MODEL-QUALITY CLAIM.
set -eu
root=/home/jon/pioneer-sim-env
repo=/home/jon/haiku-p100a-hermes
out=$root/deepchain
model=$root/models/Qwen3.5-4B-Q4_K_M.gguf
refs=$root/refs/q35-cpu-4b-pos0
[ -d "$refs" ] || { echo "missing published refs"; exit 2; }
[ -e "$out/build" ] && { echo "REFUSE existing $out/build"; exit 2; }
mkdir -p "$out/build"

echo '== build (isolated; $root/build is never written) =='
gcc -std=gnu11 -O2 -c "$repo/src/libs/libsolv/solv/sha2.c" -o "$out/build/solv-sha2.o"
g++ -std=c++17 -O2 -Wall -Wextra -Werror \
  -I"$repo/src/libs/llama.cpp/include" \
  -I"$repo/src/libs/llama.cpp/ggml/include" \
  -fopenmp \
  "$repo/tools/pioneer/tests/pioneer_qwen35_llama_layer_reference.cpp" \
  "$repo/tools/pioneer/PioneerModelWeightCache.cpp" \
  "$out/build/solv-sha2.o" \
  -o "$out/build/q35-llama-layer-reference" \
  "$root/llama-build/src/libllama.a" "$root/llama-build/ggml/src/libggml.a" \
  "$root/llama-build/ggml/src/libggml-cpu.a" "$root/llama-build/ggml/src/libggml-base.a" \
  "$root/llama-build/vendor/hash/libvendor-hash.a" \
  -lm -lpthread -ldl
sha256sum "$out/build/q35-llama-layer-reference" | tee "$out/oracle-build-sha256.txt"
echo "pinned oracle: $(sha256sum "$root/build/q35-llama-layer-reference" | cut -d' ' -f1)"

echo '== 1. rebuilt oracle, default path, reproduces the published refs =='
dest=$out/refs-rebuild-default
[ -e "$dest" ] && { echo "REFUSE existing $dest"; exit 2; }
mkdir -p "$dest"
"$out/build/q35-llama-layer-reference" "$model" "$dest" > "$dest.log" 2>&1
n=0; d=0
for f in $(cd "$refs" && ls | sort); do
  n=$((n + 1))
  cmp -s "$refs/$f" "$dest/$f" || { d=$((d + 1)); echo "  differs: $f"; }
done
echo "rebuild-default: checked=$n differ=$d"
[ "$n" = 34 ] && [ "$d" = 0 ] || exit 3

echo '== 2. malformed chain forms are refused with the usage status =='
refused=0
for bad in 'chain' 'chain 1' 'chain 33' 'chain abc' 'chain 0' 'chain 32 extra' 'chain -1'; do
  rc=0
  # shellcheck disable=SC2086
  "$out/build/q35-llama-layer-reference" "$model" "$out/reject-dir" $bad \
    >/dev/null 2>&1 || rc=$?
  [ "$rc" = 2 ] || { echo "  status $rc for '$bad' (expected 2)"; exit 5; }
  refused=$((refused + 1))
done
echo "chain form rejected $refused malformed invocations with status 2"

echo '== 3. greedy chain of 32 positions =='
chain=$out/chain-32
[ -e "$chain" ] && { echo "REFUSE existing $chain"; exit 2; }
mkdir -p "$chain"
start=$(date -u +%H:%M:%S)
"$out/build/q35-llama-layer-reference" "$model" "$chain" chain 32 > "$out/chain-32.log" 2>&1
echo "chain ran $start..$(date -u +%H:%M:%S) rc=0"

# Self-consistency: position-zero layer outputs must equal the published refs;
# the position-zero chain token must be the published 261.
d=0
for layer in $(seq 0 31); do
  cmp -s "$refs/layer$layer.bin" "$chain/pos0-layer$layer.bin" \
    || { d=$((d + 1)); echo "  pos0 differs from published: layer$layer.bin"; }
done
cmp -s "$refs/token.txt" "$chain/pos0-token.txt" || { echo "  pos0 token differs"; d=$((d + 1)); }
echo "chain pos0 vs published refs: differing=$d"
[ "$d" = 0 ] || exit 6

expected=$((32 + 8 * 4 + 1))
n=$(cd "$chain" && ls | wc -l)
echo "chain files per step=$expected steps=32; total present=$((n))"
[ "$n" = "$((expected * 32))" ] || exit 7
grep -c 'NO PIONEER HARDWARE' "$out/chain-32.log" | sed 's/^/NO-PIONEER-HARDWARE banners: /'
echo "== done $(date -u +%H:%M:%S); NO HARDWARE =="
