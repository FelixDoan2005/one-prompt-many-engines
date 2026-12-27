"""depths.py EXE NODES COUNT : depth reached at fixed nodes on game positions, by piece count, with the worst outliers"""
import sys, subprocess, numpy as np, os, re, threading, collections
exe, nodes, count = os.path.abspath(sys.argv[1]), sys.argv[2], int(sys.argv[3])
rec = np.fromfile("work/data/vdeep/all.bin", dtype=np.uint8).reshape(-1, 32)
rng = np.random.default_rng(12); rec = rec[rng.permutation(len(rec))]
def fen(r):
    occ = int.from_bytes(r[:8].tobytes(), "little"); codes = []
    for b in r[8:24]: codes += [b & 15, b >> 4]
    board = {}; i = 0
    for sq in range(64):
        if occ >> sq & 1: board[sq] = "PpNnBbRrQqKk"[codes[i]]; i += 1
    rows = []
    for rank in range(7, -1, -1):
        s = ""; e = 0
        for f in range(8):
            c = board.get(rank * 8 + f)
            if c is None: e += 1
            else:
                if e: s += str(e); e = 0
                s += c
        rows.append(s + (str(e) if e else ""))
    return "/".join(rows) + " w - - 0 1", i
by = collections.defaultdict(list)
for r in rec:
    f, n = fen(r); k = min(n // 4, 7)
    if len(by[k]) < count // 8: by[k].append((f, n))
jobs = [x for k in sorted(by) for x in by[k]]
res = []; lock = threading.Lock(); it = iter(jobs)
def work():
    p = subprocess.Popen([exe], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
    while True:
        with lock: j = next(it, None)
        if j is None: break
        p.stdin.write(f"ucinewgame\nposition fen {j[0]}\ngo nodes {nodes}\n"); p.stdin.flush()
        d = s = 0
        for line in p.stdout:
            m = re.match(r"info depth (\d+) seldepth (\d+) score (\S+ \S+)", line)
            if m: d, sd, s = int(m[1]), int(m[2]), m[3]
            if line.startswith("bestmove"): break
        with lock: res.append((j[1], d, sd, s, j[0]))
    p.stdin.write("quit\n"); p.stdin.flush(); p.wait()
ts = [threading.Thread(target=work) for _ in range(8)]
[t.start() for t in ts]; [t.join() for t in ts]
g = collections.defaultdict(list)
for x in res: g[min(x[0] // 4, 7)].append(x)
for k in sorted(g):
    d = sorted(x[1] for x in g[k]); print(f"pieces {4*k:2d}-{4*k+3:2d}: n {len(d)} depth min {d[0]} p10 {d[len(d)//10]} median {d[len(d)//2]}")
    for x in sorted(g[k], key=lambda x: x[1])[:3]: print("    ", x)
