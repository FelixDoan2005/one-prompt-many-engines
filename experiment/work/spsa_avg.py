"""spsa_avg.py LOG LAST [write] : mean of the last LAST reports; with 'write', puts the rounded values into src/params.h"""
import re, sys
log, last = sys.argv[1], int(sys.argv[2])
rows = []
for line in open(log):
    if line.startswith("pair "):
        rows.append({k: float(v) for k, v in re.findall(r"(\w+)=(-?[\d.]+)", line)})
print(len(rows), "reports")
mean = {k: sum(r[k] for r in rows[-last:]) / min(last, len(rows)) for k in rows[-1]}
src = open("src/params.h", encoding="utf-8").read()
out = []
for m in re.finditer(r"X\((\w+), (-?\d+), (-?\d+), (-?\d+), (\d+)\)", src):
    n, v, lo, hi, st = m.group(1), *map(int, m.groups()[1:])
    if n in mean:
        out.append((abs(mean[n] - v) / st, n, v, round(mean[n]), st))
for d, n, v, w, st in sorted(out, reverse=True):
    print(f"{n:20s} {v:6d} -> {w:6d}  step {st:5d}  moved {d:.2f} steps")
if len(sys.argv) > 3:
    def sub(m):
        n = m.group(1)
        return f"X({n}, {round(mean[n])}, {m.group(3)}, {m.group(4)}, {m.group(5)})" if n in mean else m.group(0)
    src = re.sub(r"X\((\w+), (-?\d+), (-?\d+), (-?\d+), (\d+)\)", sub, src)
    open("src/params.h", "w", encoding="utf-8", newline="\n").write(src)
