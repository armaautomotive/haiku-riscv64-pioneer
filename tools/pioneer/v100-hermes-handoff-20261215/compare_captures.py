#!/usr/bin/env python3
"""Compare archived simulator captures with the frozen CPU chain.

Extract chain-analysis-inputs.tar.gz first, then pass its deepchain directory.
This reads existing host artifacts only; it does not run a model or device.
"""

import argparse
import csv
import math
import struct
from pathlib import Path


def difference(actual, reference):
    a, r = actual.read_bytes(), reference.read_bytes()
    if len(a) != len(r) or len(a) % 4:
        raise ValueError(f"incompatible float32 files: {actual}, {reference}")
    count = len(a) // 4
    av = struct.unpack(f"<{count}f", a)
    rv = struct.unpack(f"<{count}f", r)
    if not all(math.isfinite(x) and math.isfinite(y) for x, y in zip(av, rv)):
        raise ValueError(f"nonfinite value: {actual}, {reference}")
    return (sum(x != y for x, y in zip(av, rv)),
            max(abs(x - y) for x, y in zip(av, rv)),
            max(abs(x - y) / max(1.0, abs(y)) for x, y in zip(av, rv)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("deepchain", type=Path)
    parser.add_argument("--csv", type=Path, required=True)
    args = parser.parse_args()
    run = args.deepchain / "run-chain8tf2"
    prior = args.deepchain / "run-chain4"
    ref = args.deepchain / "chain-32"

    for pos in (0, 1):
        diag = f"position{pos}-layer31.bin"
        same = (run / "diag" / diag).read_bytes() == (prior / "diag" / diag).read_bytes()
        seam = lambda layer: (f"seam-layer{layer}.bin" if pos == 0
                              else f"position{pos}-seam-layer{layer}.bin")
        equal = sum((run / "seam" / seam(layer)).read_bytes()
                    == (prior / "seam" / seam(layer)).read_bytes()
                    for layer in range(32))
        print(f"position {pos}: chain4 vs chain8tf2 final hidden identical={same}; "
              f"seams identical={equal}/32")

    with args.csv.open("w", newline="") as output:
        writer = csv.writer(output)
        writer.writerow(("position", "layer", "capture", "different_values",
                         "max_abs", "max_scaled"))
        for pos in range(8):
            snapshot = run / "prefix" if pos == 0 else run / "warm" / f"position{pos}"
            rows = []
            for layer in range(32):
                d = difference(snapshot / f"layer{layer}.bin",
                               ref / f"pos{pos}-layer{layer}.bin")
                writer.writerow((pos, layer, "hidden", d[0], f"{d[1]:.9g}", f"{d[2]:.9g}"))
                rows.append(d)
                if layer % 4 == 3:
                    name = (f"seam-layer{layer}.bin" if pos == 0
                            else f"position{pos}-seam-layer{layer}.bin")
                    d = difference(run / "seam" / name,
                                   ref / f"pos{pos}-dense-gated-{layer}.bin")
                    writer.writerow((pos, layer, "dense_gated", d[0],
                                     f"{d[1]:.9g}", f"{d[2]:.9g}"))
            peak = max(range(32), key=lambda layer: rows[layer][1])
            print(f"position {pos}: hidden max_abs layer {peak}={rows[peak][1]:.9g}; "
                  f"layer 31={rows[31][1]:.9g}")
    print("Simulator/CPU artifacts only; NO HARDWARE, NO THROUGHPUT")


if __name__ == "__main__":
    main()
