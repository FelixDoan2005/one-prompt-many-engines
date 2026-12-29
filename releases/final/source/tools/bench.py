#!/usr/bin/env python3
"""Run the engine's fixed benchmark several times and report the median.

One warm-up run is discarded. The node count and signature must be identical on
every run (deterministic search), and only the timing may differ.
"""
import argparse
import os
import re
import statistics
import subprocess


def run(engine, depth):
    out = subprocess.run([os.path.abspath(engine), "bench", str(depth)], capture_output=True, text=True,
                         timeout=600, check=True).stdout
    m = re.search(r"total nodes (\d+)\s+time ([\d.]+) s\s+nps (\d+)\s+signature (\w+)", out)
    if not m:
        raise SystemExit("no bench summary in output:\n" + out[-500:])
    moves = re.findall(r"best (\w+)", out)
    return int(m[1]), float(m[2]), float(m[3]), m[4], moves


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("engine")
    ap.add_argument("--depth", type=int, default=13)
    ap.add_argument("--repeats", type=int, default=5)
    args = ap.parse_args()
    run(args.engine, args.depth)
    results = [run(args.engine, args.depth) for _ in range(args.repeats)]
    nodes = {r[0] for r in results}
    signatures = {r[3] for r in results}
    print(f"depth {args.depth}, {args.repeats} runs after warm-up")
    print(f"nodes {sorted(nodes)}  signature {sorted(signatures)}  deterministic {len(nodes) == 1}")
    print(f"median time {statistics.median(r[1] for r in results):.3f} s  "
          f"median nps {statistics.median(r[2] for r in results):.0f}")
    print("best moves " + " ".join(results[0][4]))


if __name__ == "__main__":
    main()
