#!/usr/bin/env python3
"""Summarise a chained decode free-run against the frozen CPU-oracle chain.

Reads <run-dir>/diag/position{k}-layer31.bin + position{k}-token.txt (what the
simulator actually produced at each decode position) and compares them to
<chain-ref-dir>/pos{k}-* byte-wise and by float32 maximum relative error.
Also inventories the per-position warm/state exports and reports any traceback
in run.log.  Simulator evidence only; NO HARDWARE, NO THROUGHPUT.

usage: check_chain_run.py <run-dir> [chain-ref-dir]
"""
import math
import struct
import sys
from pathlib import Path

run = Path(sys.argv[1])
chain = Path(sys.argv[2]) if len(sys.argv) > 2 else Path('/home/jon/pioneer-sim-env/deepchain/chain-32')
diag, log = run / 'diag', (run / 'run.log').read_text(errors='replace')

if 'Traceback' in log:
    start = log.index('Traceback')
    print('!! run.log traceback (first 1200 chars):')
    print(log[start:start + 1200])
    print('!!')

positions = sorted(int(p.name[len('position'):-len('-layer31.bin')])
                   for p in diag.glob('position*-layer31.bin'))
if not positions:
    print('no completed positions yet; log tail:'); print('\n'.join(log.splitlines()[-4:]))
    sys.exit(0)

overall = True
for k in positions:
    actual = (diag / f'position{k}-layer31.bin').read_bytes()
    reference = (chain / f'pos{k}-layer31.bin').read_bytes()
    token_actual = (diag / f'position{k}-token.txt').read_text().strip()
    token_reference = (chain / f'pos{k}-token.txt').read_text().strip()
    if len(actual) != len(reference):
        print(f'position {k}: SIZE {len(actual)} vs {len(reference)}'); overall = False; continue
    words = min(len(actual), len(reference)) // 4
    a = struct.unpack(f'<{words}f', actual[:words * 4])
    r = struct.unpack(f'<{words}f', reference[:words * 4])
    worst, worst_at, finite = 0.0, -1, True
    for i in range(words):
        if not (math.isfinite(a[i]) and math.isfinite(r[i])):
            finite = False
            continue
        denominator = max(abs(r[i]), 1e-30)
        rel = abs(a[i] - r[i]) / denominator
        if rel > worst:
            worst, worst_at = rel, i
    bitwise = actual == reference
    verdict = 'MATCH' if bitwise else ('CLOSE' if worst <= 2e-6 and finite else 'DIVERGED')
    if verdict == 'DIVERGED':
        overall = False
    tok = 'token OK' if token_actual == token_reference else f'TOKEN {token_actual} vs {token_reference}'
    print(f'position {k}: {verdict} bitwise={bitwise} max_rel={worst:.3e}'
          f'{f" at word {worst_at}" if worst_at >= 0 and not bitwise else ""} '
          f'finite={finite} {tok}; '
          f'log_verdict={"DIAG flagged" if f"DIAGNOSTIC ONLY position {k}:" in log else "clean"}')
    warm = run / 'prefix' if k == 0 else run / 'warm' / f'position{k}'
    state = run / 'positions' / f'position{k}'
    marker = (state / 'position-state-complete.marker').is_file()
    kinds = {}
    if state.is_dir():
        for f in state.glob('*.bin'):
            base = f.name.split('-layer')[0]
            kinds[base] = kinds.get(base, 0) + 1
    warm_layer = (warm / 'layer31.bin').is_file()
    seam_name = ('seam-execution-complete.marker' if k == 0
                 else f'position{k}-seam-execution-complete.marker')
    seam_ok = (run / 'seam' / seam_name).is_file()
    print(f'    state exports: marker={marker} files={kinds or "-"} '
          f'warm_layer31_snapshot={warm_layer} seam_marker={seam_ok}')
missing = [k for k in range(1, max(positions) + 1) if k not in positions]
if missing:
    print(f'gaps (no diag for positions): {missing}')
print('ALL POSITIONS SO FAR CONSISTENT' if overall else 'AT LEAST ONE POSITION DIVERGED')
tail = [line for line in log.splitlines() if 'DIAGNOSTIC ONLY' in line or 'recorded' in line.lower()][-3:]
print('log tail:', *tail, sep='\n  ')
