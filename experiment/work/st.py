import glob, os, sys, time
os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
k = int(sys.argv[1]) if len(sys.argv) > 1 else 3
def last(f, n=1):
    try:
        with open(f, "rb") as h:
            h.seek(0, 2); s = h.tell(); h.seek(max(0, s - 60000)); L = h.read().decode("utf-8", "replace").splitlines()
        return L[-n:] if L else ["(empty)"]
    except OSError: return ["(none)"]
now = int(time.time()); e = now - 1798294929
print(time.strftime("== %H:%M:%SZ", time.gmtime(now)), f"elapsed {e//3600}:{e%3600//60:02d} remaining {(1798330929-now)//60} min")
for K in "PE":
    f = sorted(glob.glob(f"work/gen_*_{K}.log"), key=os.path.getmtime)
    if f: print("gen", K, os.path.basename(f[-1]), last(f[-1])[0][:115])
print("data:", "  ".join(f"{os.path.basename(d)} {sum(os.path.getsize(x) for x in glob.glob(d + '/*.bin')) / 32e6:.1f}M" for d in sorted(glob.glob("work/data/g*"))))
for q in ("qg", "qp"):
    for j in glob.glob(f"work/{q}/*.running"): print(q, "running:", open(j).read().strip()[:150])
    print(q, "waiting:", len(glob.glob(f"work/{q}/*.job")))
f = sorted(glob.glob("work/nets/*.log"), key=os.path.getmtime)
print("train", os.path.basename(f[-1]), last(f[-1])[0])
for l in last("work/nets.log", k): print("  net", l[:120])
for l in last("work/matches.log", k): print("  match", l)
f = sorted(glob.glob("work/spsa*.log"), key=os.path.getmtime)
if f: print(os.path.basename(f[-1]), last(f[-1])[0][:20])
