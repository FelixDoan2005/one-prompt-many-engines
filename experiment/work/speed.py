"""speed.py DEPTH CPU EXE... : interleaved bench runs, best and median speed of each executable."""
import sys, subprocess, os, statistics, re, ctypes
depth, cpu, exes = sys.argv[1], int(sys.argv[2]), [os.path.abspath(e) for e in sys.argv[3:]]
k = ctypes.WinDLL("kernel32"); k.SetProcessAffinityMask.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
t = {e: [] for e in exes}; sig = {}
for r in range(int(os.environ.get("REPS", "7"))):
    for e in exes:
        p = subprocess.Popen([e, "bench", depth], stdout=subprocess.PIPE, text=True, creationflags=0x80)
        k.SetProcessAffinityMask(int(p._handle), 1 << cpu)
        o = p.communicate()[0]
        m = re.search(r"(\d+) nodes (\d+) nps ([\d.]+) s", o); sig[e] = m[1]; t[e].append(float(m[2]) / 1e6)
base = statistics.median(t[exes[0]])
for e in exes:
    print(f"{os.path.basename(e):22s} nodes {sig[e]} best {max(t[e]):.3f} median {statistics.median(t[e]):.3f} Mnps  {100 * (statistics.median(t[e]) / base - 1):+.1f}%  best {100 * (max(t[e]) / max(t[exes[0]]) - 1):+.1f}%")
