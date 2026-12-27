"""labelq.py EXE SET COUNT : error of labels made with different node counts, measured against a deep search"""
import os, sys, subprocess, numpy as np, glob, chess, concurrent.futures as cf, time
exe, folder, count = os.path.abspath(sys.argv[1]), sys.argv[2], int(sys.argv[3])
NODES=[545,981,1900,3600,7000,14000,200000]
rec=np.concatenate([np.fromfile(f,dtype=np.uint8).reshape(-1,32) for f in sorted(glob.glob(folder+"/*.bin"))])
rng=np.random.default_rng(11); rec=rec[rng.permutation(len(rec))[:count]]
def fen(r):
    occ=int.from_bytes(bytes(r[:8]),"little"); b=chess.Board(None); i=0
    for sq in range(64):
        if occ>>sq&1:
            n=(r[8+i//2]>>(4*(i&1)))&15; i+=1
            b.set_piece_at(sq,chess.Piece(int(n>>1)+1,not (n&1)))
    b.turn=True
    return b.fen()
fens=[fen(r) for r in rec]
def run(part):
    p=subprocess.Popen([exe],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
    def say(s): p.stdin.write(s+"\n"); p.stdin.flush()
    out=[]
    say("setoption name Hash value 16")
    for f in part[1]:
        row=[]
        say("position fen "+f); say("eval"); say("isready"); st=None
        while True:
            l=p.stdout.readline()
            if "readyok" in l: break
            w=l.replace("="," ").split()
            for k,x in enumerate(w):
                if x in ("cp",) and k: pass
            if l.strip(): st=l
        for n in NODES:
            say("ucinewgame"); say("position fen "+f); say(f"go nodes {n}"); s=None
            while True:
                l=p.stdout.readline()
                if l.startswith("bestmove"): break
                if " score " in l:
                    a=l.split(); k=a.index("score"); v=int(a[k+2]); s=v if a[k+1]=="cp" else (3000 if v>0 else -3000)
            row.append(s if s is not None else 0)
        out.append((st,row))
    say("quit"); return out
parts=[(8+i,fens[i::8]) for i in range(8)]
t=time.time()
with cf.ThreadPoolExecutor(8) as ex: res=[y for x in ex.map(run,parts) for y in x]
print(f"{time.time()-t:.0f}s", "example eval line:", res[0][0])
S=np.array([r for _,r in res],float); sig=lambda x:1/(1+np.exp(-x/200)); ref=sig(S[:,-1])
import re
for j,n in enumerate(NODES[:-1]):
    d=np.abs(sig(S[:,j])-ref); print(f"{n:6d} nodes: loss {np.mean(d**2.5):.6f}  mean error {100*d.mean():.2f}%  corr {np.corrcoef(sig(S[:,j]),ref)[0,1]:.4f}")
np.save("work/labelq.npy",S)
