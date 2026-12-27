"""aheadq.py EXE FOLDER COUNT NODES : how close labels blended with later scores of the same game come to a deep search"""
import os, sys, subprocess, numpy as np, glob, chess, concurrent.futures as cf, time
exe, folder, count, deep = os.path.abspath(sys.argv[1]), sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
rng=np.random.default_rng(21); files=sorted(glob.glob(folder+"/*.bin")); H=24
def fen(r):
    occ=int.from_bytes(bytes(r[:8]),"little"); b=chess.Board(None); i=0
    for sq in range(64):
        if occ>>sq&1:
            n=(r[8+i//2]>>(4*(i&1)))&15; i+=1
            b.set_piece_at(sq,chess.Piece(int(n>>1)+1,not (n&1)))
    b.turn=True
    return b.fen()
items=[]
while len(items)<count:
    f=files[rng.integers(len(files))]; n=os.path.getsize(f)//32
    if n<3000: continue
    s=int(rng.integers(0,n-200)); r=np.fromfile(f,dtype=np.uint8,count=200*32,offset=s*32).reshape(-1,32)
    ply=r[:,28].astype(int)|r[:,29].astype(int)<<8; sc=(r[:,24].astype(np.uint16)|r[:,25].astype(np.uint16)<<8).astype(np.int16).astype(float)
    if r[0,31]: continue
    black=r[:,30]==1; w=np.where(black,-sc,sc); seq=[(0,w[0])]; last=ply[0]; ended=False
    for i in range(1,200):
        if r[i,31]: continue
        if ply[i]<=last: ended=True; break
        seq.append((ply[i]-ply[0],w[i])); last=ply[i]
        if ply[i]-ply[0]>H: break
    z=r[0,26]/2; z=1-z if black[0] else z
    items.append((fen(r[0]),bool(black[0]),seq,z,ended))
def run(part):
    p=subprocess.Popen([exe],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True); out=[]
    def say(s): p.stdin.write(s+"\n"); p.stdin.flush()
    say("setoption name Hash value 16")
    for it in part:
        say("ucinewgame"); say("position fen "+it[0]); say(f"go nodes {deep}"); s=0
        while True:
            l=p.stdout.readline()
            if l.startswith("bestmove"): break
            if " score " in l:
                a=l.split(); k=a.index("score"); v=int(a[k+2]); s=v if a[k+1]=="cp" else (3000 if v>0 else -3000)
        out.append(-s if it[1] else s)
    say("quit"); return out
t=time.time(); parts=[items[i::8] for i in range(8)]
with cf.ThreadPoolExecutor(8) as ex: res=list(ex.map(run,parts))
ref=np.zeros(count)
for i in range(8): ref[i::8]=res[i]
sig=lambda x:1/(1+np.exp(-np.asarray(x)/200)); R=sig(ref); own=sig([it[2][0][1] for it in items])
L=lambda q:np.mean(np.abs(q-R)**2.5)
print(f"{time.time()-t:.0f}s, {count} positions; own score: loss {L(own):.6f}")
for keep in (0.5,0.6,0.7,0.8,0.85,0.9,0.95):
    td=[]
    for fenv,b,seq,z,ended in items:
        val=z if ended else sig(seq[-1][1])
        for j in range(len(seq)-1,-1,-1):
            gap=(seq[j+1][0]-seq[j][0]) if j+1<len(seq) else 2
            w=keep**gap; val=(1-w)*sig(seq[j][1])+w*val
        td.append(val)
    td=np.array(td); print(f"keep {keep}: "+"  ".join(f"a={a}: {L(a*td+(1-a)*own):.6f}" for a in (0.25,0.5,0.75,1.0)))
z=np.array([it[3] for it in items]); print("result blended:", "  ".join(f"{a}: {L(a*z+(1-a)*own):.6f}" for a in (0.03,0.06,0.12,0.2)))
