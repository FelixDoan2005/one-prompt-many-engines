"""slip.py PGN EXE NODES WORKERS : draws and losses of player A in which A's own engine had seen a large advantage"""
import chess, chess.pgn, chess.engine, sys, concurrent.futures as cf
games=[]; f=open(sys.argv[1])
while True:
    g=chess.pgn.read_game(f)
    if g is None: break
    a_white=g.headers["White"].startswith("A "); r=g.headers["Result"]; won=(r=="1-0")==a_white and r!="1/2-1/2"
    if won: continue
    games.append((str(g.headers["Round"]),a_white,r,g.headers.get("Termination",""),g.headers["FEN"],[m.uci() for m in g.mainline_moves()]))
def work(chunk):
    e=chess.engine.SimpleEngine.popen_uci(sys.argv[2]); e.configure({"Hash":16}); out=[]
    for rnd,aw,r,term,fen,mv in chunk:
        b=chess.Board(fen); best=(-9999,None,0); n=len(mv); tr=[]
        for i,m in enumerate(mv):
            if b.turn==aw and i%4<2 and i>0:
                s=e.analyse(b,chess.engine.Limit(nodes=int(sys.argv[3])))["score"].pov(aw).score(mate_score=3000); tr.append(s)
                if s>best[0]: best=(s,b.fen(),i)
            b.push(chess.Move.from_uci(m))
        out.append((best[0],best[2],n,rnd,r,term,best[1],b.fen(),tr))
    e.quit(); return out
w=int(sys.argv[4]); res=[]
with cf.ThreadPoolExecutor(w) as ex:
    for o in ex.map(work,[games[i::w] for i in range(w)]): res+=o
res.sort(key=lambda t:-t[0]); print(len(games),"games not won; advantage reached >=150:",sum(x[0]>=150 for x in res),">=250:",sum(x[0]>=250 for x in res))
for s,i,n,rnd,r,term,fen,end,tr in res[:int(sys.argv[5]) if len(sys.argv)>5 else 25]: print(f"{s:5d} at ply {i:3d} of {n:3d} {r:7s} {term[:24]:24s} {fen}  END {end}")
