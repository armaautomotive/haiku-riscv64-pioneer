#!/usr/bin/env python3
"""Cross-check live chain seam digests against the published manifest and
across the two concurrently running chained decodes (determinism under the
new teacher-force flag). Simulator evidence only; NO HARDWARE."""
import re

MAN = ('/home/jon/haiku-p100a-hermes/tools/pioneer/benchmarks/'
       'qwen35-seam-fulldecode-20261128/in-run-exports.txt')
PAT = re.compile(
    r'captured simulated output-projection seam activation for layer (\d+) '
    r'at progress 0x[0-9a-f]+; sha256=([0-9a-f]{64})')


def by_position(path):
    positions = {}
    for line in open(path, errors='replace'):
        m = PAT.search(line)
        if not m:
            continue
        # positions are emitted in order: 32 layers per position; boundary
        # detection: layer number wrapping back to 0 starts the next position
        layer, digest = int(m.group(1)), m.group(2)
        pos = positions.get('_next', 0)
        if layer == 0 and positions.get(pos):
            pos += 1
            positions['_next'] = pos
        positions.setdefault(pos, {})[layer] = digest
    positions.pop('_next', None)
    return positions


manifest = {}
for line in open(MAN):
    parts = line.split('\t')
    if len(parts) >= 3 and parts[0].isdigit():
        manifest[int(parts[0])] = parts[2].strip()

base = '/home/jon/pioneer-sim-env/deepchain'
free = by_position(f'{base}/run-chain4/run.log')
tf = by_position(f'{base}/run-chain8tf/run.log')

print(f'manifest layers: {len(manifest)}')
for name, p in (('chain4 free-run', free), ('chain8tf teacher-forced', tf)):
    for pos, layers in sorted(p.items()):
        matched = sum(1 for l, d in layers.items()
                      if pos == 0 and manifest.get(l) == d)
        bad = [l for l, d in layers.items()
               if pos == 0 and l in manifest and manifest[l] != d]
        if pos == 0:
            print(f'{name} pos{pos}: layers={len(layers)} '
                  f'match_published={matched} mismatches={bad}')
        else:
            # positions >0 must match chain4's own warm-position exports? No:
            # only report count; cross-run equality handled below.
            print(f'{name} pos{pos}: layers={len(layers)}')

# live determinism: both processes execute the identical recorded graph; at
# equal (position, layer) the captured seam must be byte-identical as long as
# both runs are conditioned on the same token history. chain8tf teacher-forces
# from hop 1 onward, so compare position 0 (same conditioning by construction)
common = set(free.get(0, {})) & set(tf.get(0, {}))
diff = [l for l in sorted(common) if free[0][l] != tf[0][l]]
print(f'pos0 chain4-vs-chain8tf: layers_compared={len(common)} differ={diff}')
# position 1 too: chain4 feeds device token 261 at pos0 (device==ref 261),
# chain8tf feeds the reference 261 - identical conditioning, so pos1 layers
# must also match wherever both have captured them.
common1 = set(free.get(1, {})) & set(tf.get(1, {}))
diff1 = [l for l in sorted(common1) if free[1][l] != tf[1][l]]
print(f'pos1 chain4-vs-chain8tf: layers_compared={len(common1)} differ={diff1}')

# Determinism cross-check on the completed-position diagnostics: positions 0
# and 1 have the same token conditioning in both runs (device pos-0 token 261
# equals the reference pos-0 token, and teacher forcing only diverges from
# hop 1->2), so identical per-position diag exports are required.
import filecmp
for k in (0, 1):
    a = f'{base}/run-chain4/diag/position{k}-layer31.bin'
    b = f'{base}/run-chain8tf/diag/position{k}-layer31.bin'
    import os
    if os.path.isfile(a) and os.path.isfile(b):
        print(f'diag position{k} layer31 byte-identical across runs: '
              f'{filecmp.cmp(a, b, shallow=False)}')
    else:
        print(f'diag position{k}: not present in both runs yet')
