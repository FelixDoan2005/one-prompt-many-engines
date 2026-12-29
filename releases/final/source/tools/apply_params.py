#!/usr/bin/env python3
"""Write tuned values ("name value" lines) into the defaults in src/params.inc.

usage: python tools/apply_params.py THETA_FILE [--only A,B] [--skip A,B]
Ranges are widened when a value falls outside them.
"""
import argparse
import re
from pathlib import Path


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("theta")
    ap.add_argument("--only", default="")
    ap.add_argument("--skip", default="")
    ap.add_argument("--params", default=str(Path(__file__).resolve().parent.parent / "src" / "params.inc"))
    args = ap.parse_args()
    values = {}
    for line in Path(args.theta).read_text().split("\n"):
        parts = line.split()
        if len(parts) >= 2:
            values[parts[0]] = int(round(float(parts[1])))
    only = set(filter(None, args.only.split(",")))
    skip = set(filter(None, args.skip.split(",")))
    pattern = re.compile(r"^PARAM\((\w+), (-?\d+), (-?\d+), (-?\d+), ([\d.]+)\)$")
    out = []
    changed = []
    for line in Path(args.params).read_text().split("\n"):
        m = pattern.match(line)
        if m:
            name, default, lo, hi, step = m.groups()
            if name in values and name not in skip and (not only or name in only):
                v = values[name]
                if v != int(default):
                    changed.append(f"{name} {default}->{v}")
                    line = f"PARAM({name}, {v}, {min(int(lo), v)}, {max(int(hi), v)}, {step})"
        out.append(line)
    Path(args.params).write_text("\n".join(out), newline="\n")
    print(f"{len(changed)} changed: " + ", ".join(changed))


if __name__ == "__main__":
    main()
