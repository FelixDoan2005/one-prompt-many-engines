"""mkadv.py OUT COUNT MAXPIECES LOW HIGH FOLDER... : positions with a clear but not decisive advantage, from self-play records"""
import numpy as np, glob, sys, random, chess
out,count,maxp,lo,hi=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]),int(sys.argv[4]),int(sys.argv[5]); rng=np.random.default_rng(5); L=[]; seen=set()
files=[f for d in sys.argv[6:] for f in glob.glob(d+"/*.bin")]; P="PpNnBbRrQqKk"
while len(L)<count:
    f=files[rng.integers(len(files))]; m=np.memmap(f,dtype=np.uint8,mode="r").reshape(-1,32); idx=rng.integers(0,len(m),4000); r=np.array(m[idx]); occ=r[:,:8].copy().view("<u8")[:,0]; sc=r[:,24:26].copy().view("<i2")[:,0]
    for k in range(len(r)):
        o=int(occ[k]); n=bin(o).count("1")
        if n>maxp or n<5 or not lo<=abs(int(sc[k]))<=hi: continue
        b=chess.Board(None); i=0
        while o:
            s=(o&-o).bit_length()-1; o&=o-1; pc=(int(r[k,8+i//2])>>(4*(i&1)))&15; b.set_piece_at(s,chess.Piece.from_symbol(P[pc])); i+=1
        b.turn=True
        if not b.is_valid() or b.board_fen() in seen: continue
        seen.add(b.board_fen()); L.append(b.fen())
        if len(L)>=count or len(L)%40==0: break
open(out,"w",newline="\n").write("\n".join(L)+"\n"); print(len(L),L[:3])
