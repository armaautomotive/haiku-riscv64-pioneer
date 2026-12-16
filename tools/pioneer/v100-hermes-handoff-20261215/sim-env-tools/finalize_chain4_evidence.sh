#!/bin/bash
# Assemble the repo evidence directory for a chained free-run decode
# (SIMULATOR ONLY; NO HARDWARE, NO THROUGHPUT). Run AFTER post_chain4.sh.
#
#   finalize_chain4_evidence.sh [tag] [runs]
#
# Env overrides: RUN (run dir), RES (post_chain4 results dir),
# EV (evidence dir), ROOT (sim-env root), REPO (repo root).
# Refuses re-assembly over a gated (SHA256SUMS-present) directory unless
# FORCE=1; FORCE=1 refreshes the data files in place and keeps EVIDENCE.md.
set -eu
ROOT=${ROOT:-/home/jon/pioneer-sim-env}
REPO=${REPO:-/home/jon/haiku-p100a-hermes}
tag=${1:-chain4}
n=${2:-3}
run=${RUN:-$ROOT/deepchain/run-$tag}
res=${RES:-$ROOT/chain4-results-$tag}
ev=${EV:-$REPO/tools/pioneer/benchmarks/qwen35-chain-free-run-20261129}

echo '== 1. preconditions =='
[ -d "$run" ] || { echo "no run directory $run"; exit 2; }
[ -f "$run/seam/seam-execution-complete.marker" ] || { echo 'pos-0 seam marker missing'; exit 2; }
[ -f "$run/state-position0/worker-audit-complete.marker" ] || { echo 'pos-0 state marker missing'; exit 2; }
for k in $(seq 1 $((n - 1))); do
    [ -f "$run/seam/position${k}-seam-execution-complete.marker" ] || { echo "position $k seam marker missing"; exit 2; }
    [ -f "$run/warm/position${k}/execution-complete.marker" ] || { echo "position $k warm marker missing"; exit 2; }
    [ -f "$run/positions/position${k}/position-state-complete.marker" ] || { echo "position $k deep state missing"; exit 2; }
done
[ -f "$run/positions/position0/position-state-complete.marker" ] || { echo 'position 0 deep state missing'; exit 2; }
for f in compare-position0-prefix.txt compare-position0-seam.txt check-chain-run.txt chain-position-state.txt; do
    [ -f "$res/$f" ] || { echo "post_chain4 output $res/$f missing (run post_chain4.sh first)"; exit 2; }
done
terminal_seen=0
if grep -q "chain-$tag: runner exit 0" "$run/run.log"; then
    if grep -q 'Traceback' "$run/run.log"; then
        echo 'run.log carries both a clean terminal and a Traceback; not evidence-ready'; exit 2
    fi
    terminal_seen=1
fi
if grep -q 'NOT A PASS' "$run/run.log"; then
    # The chained diagnostic-continue terminal is the designed RuntimeError
    # printed WITH its traceback. The only accepted shape is exactly one
    # traceback carrying exactly one exception line, that line being the
    # chained terminal message; any other combination is a crash, not a
    # verdict. (Before this rule existed, every real NOT-A-PASS run was
    # refused, because the sandbox log had no traceback.)
    tb=$(grep -c '^Traceback (most recent call last):$' "$run/run.log" || true)
    exc=$(grep -cE '^[A-Za-z_.]+(Error|Exception):' "$run/run.log" || true)
    last=$(grep -E '^[A-Za-z_.]+(Error|Exception):' "$run/run.log" | tail -1)
    if [ "$tb" != 1 ] || [ "$exc" != 1 ] \
       || [ "$last" != 'RuntimeError: diagnostic chained decodes completed with numerical mismatches; NOT A PASS' ]; then
        echo "NOT A PASS not in the exact designed terminal shape (tracebacks=$tb exceptions=$exc); not evidence-ready"; exit 2
    fi
    terminal_seen=1
fi
[ "$terminal_seen" = 1 ] || { echo 'no terminal verdict line in run.log; run still in flight?'; exit 2; }
if [ -f "$ev/SHA256SUMS.txt" ] && [ "${FORCE:-0}" != 1 ]; then
    echo "REFUSE: $ev is gated (SHA256SUMS.txt present); FORCE=1 to re-assemble"; exit 3
fi
mkdir -p "$ev/scripts"

echo '== 2. run log and checker outputs =='
cp -f "$run/run.log" "$ev/run.log"
for f in compare-position0-prefix.txt compare-position0-seam.txt check-chain-run.txt chain-position-state.txt; do
    cp -f "$res/$f" "$ev/$f"
done

echo '== 3. terminal verdict extract =='
{
    echo "run: $run"
    echo "runner tag=$tag decode-runs=$n (SIMULATOR ONLY; NO HARDWARE; NO THROUGHPUT)"
    echo '--- key lines ---'
    grep -E 'recorded decode token|handoff|retaining model|DIAGNOSTIC ONLY|exported .* seam|captured .*state|NOT A PASS|runner exit 0' "$run/run.log" || true
    echo '--- last 6 log lines ---'
    tail -6 "$run/run.log"
} > "$ev/final-verdict.txt"

echo '== 4. per-tree artifact digests =='
digest_dir() { # $1 dir, $2 out name
    (cd "$1" && find . -type f | sort | sed 's|^\./||' | xargs sha256sum) > "$ev/$2"
}
digest_dir "$run/prefix" state-digests-prefix.txt
digest_dir "$run/seam" state-digests-seam.txt
digest_dir "$run/diag" state-digests-diag.txt
digest_dir "$run/state-position0" state-digests-state-position0.txt
for k in $(seq 0 $((n - 1))); do
    digest_dir "$run/positions/position$k" state-digests-position$k.txt
    [ "$k" = 0 ] || digest_dir "$run/warm/position$k" state-digests-warm-position$k.txt
done

echo '== 5. provenance =='
head1() { sha256sum "$1" | cut -d' ' -f1; }
{
    echo "assembled (UTC): $(date -u '+%F %T')"
    echo "host: $(uname -srm)"
    echo "repo HEAD: $(cd "$REPO" && git rev-parse HEAD)"
    echo "repo dirty files at assembly: $(cd "$REPO" && git status --porcelain | wc -l) (this snapshot carries uncommitted Pioneer work; see HERMES-CHECKPOINT.md)"
    echo "runner script: scripts/run_chain_decode.sh, invoked as: run_chain_decode.sh $tag $n"
    echo
    echo "-- executables and inputs (sim-env, absolute paths) --"
    echo "libttsim.so           $(head1 "$ROOT/ttsim-matrix/src/_out/bh/libttsim.so")"
    echo "-- resident images (all files per directory) --"
    for img in q35-dense-kv-pair-linux-2 q35-shared-roles-linux-3; do
        echo "[$img]"
        for f in "$ROOT/build/$img"/*; do
            if [ -f "$f" ]; then echo "$(head1 "$f")  $(basename "$f")"; fi
        done
    done
    echo
    echo "-- fixture --"
    echo "command.bin   $(head1 "$ROOT/fixtures/q35-pair-full-decode-1/command.bin")"
    echo "records.bin   $(head1 "$ROOT/fixtures/q35-pair-full-decode-1/records.bin")"
    echo "templates.bin $(head1 "$ROOT/fixtures/q35-pair-full-decode-1/templates.bin")"
    echo "layout.txt    $(head1 "$ROOT/fixtures/q35-pair-full-decode-1/layout.txt")"
    echo
    echo "-- state layout --"
    echo "mirrored full layout $(head1 "$ROOT/layouts/paired-full-decode-1-state-layout-mirrored.txt")"
    echo
    echo "-- model --"
    gguf="$ROOT/models/Qwen3.5-4B-Q4_K_M.gguf"
    echo "GGUF $gguf size=$(stat -c %s "$gguf") sha256=$(head1 "$gguf")"
    echo
    echo "-- frozen CPU-oracle chain reference --"
    echo "dir: $ROOT/deepchain/chain-32"
    for k in $(seq 0 $((n - 1))); do
        echo "pos${k}-layer31.bin $(head1 "$ROOT/deepchain/chain-32/pos${k}-layer31.bin")"
        echo "pos${k}-token.txt   $(head1 "$ROOT/deepchain/chain-32/pos${k}-token.txt") ($(cat "$ROOT/deepchain/chain-32/pos${k}-token.txt"))"
    done
    echo
    echo "position state trees (102 MB each) stay in the sim-env run dir; this"
    echo "directory pins every file of them by sha256 in state-digests-position*.txt."
} > "$ev/provenance.txt"

echo '== 6. scripts and analysis extras =='
cp -f "$ROOT/run_chain_decode.sh" "$ev/scripts/"
for f in "$ROOT/post_chain4.sh" "$ROOT/check_chain_run.py" "$ROOT/finalize_chain4_evidence.sh" \
         "$ROOT/pos1_token_margin.py" \
         "$HOME/.hermes/cache/scratch/watch_chain4b.sh" "$HOME/.hermes/cache/scratch/watch_pos1_export.sh"; do
    if [ -f "$f" ]; then cp -f "$f" "$ev/scripts/"; fi
done
for extra in "$ROOT/pos1-token-margin.txt"; do
    # Tag-specific analysis artifact: only include when it belongs to THIS run
    # (INCLUDE_MARGIN=0 when finalizing a different tag, e.g. chain8tf).
    if [ "${INCLUDE_MARGIN:-1}" = 1 ] && [ -f "$extra" ]; then cp -f "$extra" "$ev/$(basename "$extra")"; fi
done
if [ "${INCLUDE_MARGIN:-1}" != 1 ]; then rm -f "$ev/pos1-token-margin.txt"; fi

echo '== 7. SHA256SUMS =='
cd "$ev"
rm -f SHA256SUMS.txt
find . -type f ! -name SHA256SUMS.txt | sort | sed 's|^\./||' | xargs sha256sum > SHA256SUMS.txt
sha256sum -c SHA256SUMS.txt > /dev/null
echo "evidence assembled: $ev ($(wc -l < SHA256SUMS.txt) files)"
echo 'REMINDER: write EVIDENCE.md by hand from run.log/state-digests/checker outputs, then re-run with FORCE=1 to re-hash.'
