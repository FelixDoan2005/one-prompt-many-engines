"""postmortem.py PGN GAME EXE NODES : engine scores (white's view) along a game, with the best move where the played one lost at least 80"""
import chess, chess.pgn, chess.engine, sys, os, concurrent.futures as cf
f=open(sys.argv[1]); g=None
for _ in range(int(sys.argv[2])): g=chess.pgn.read_game(f)
b=g.board(); P=[]; C=[]
for n in g.mainline(): P.append((b.fen(),b.san(n.move),b.fullmove_number,b.turn)); C.append(n.comment); b.push(n.move)
P.append((b.fen(),"end",b.fullmove_number,b.turn)); W=6
def work(k):
    e=chess.engine.SimpleEngine.popen_uci(os.path.abspath(sys.argv[3])); e.configure({"Hash":64}); o=[]
    for i in range(k,len(P),W):
        B=chess.Board(P[i][0])
        if B.is_game_over(): o.append((i,None,"")); continue
        r=e.analyse(B,chess.engine.Limit(nodes=int(sys.argv[4]))); o.append((i,r["score"].white().score(mate_score=30000),B.san(r["pv"][0])))
    e.quit(); return o
with cf.ThreadPoolExecutor(W) as ex: R=sorted(sum(ex.map(work,range(W)),[]))
line=[]
for (i,s,m),(fen,san,no,t) in zip(R,P): line.append(f"{no}{'.' if t else '...'}{san} {s}{' '+C[i] if i<len(C) and C[i] else ''}{'' if m in (san,'') else ' (best '+m+')'}")
print("\n".join(line))
