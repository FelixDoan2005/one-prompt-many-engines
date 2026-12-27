import chess.pgn, collections
names=open("work/ends.txt").read().split("\n"); fens=open("work/ends.epd").read().strip().split("\n")
kind={" ".join(f.split()[:2]):n for f,n in zip(fens,names)}
c=collections.defaultdict(collections.Counter); plies=collections.defaultdict(list)
with open("work/ends.pgn") as f:
    while True:
        g=chess.pgn.read_game(f)
        if g is None: break
        k=kind.get(" ".join(g.headers.get("FEN","").split()[:2]),"?"); r=g.headers["Result"]; c[k][r]+=1
        plies[k].append(sum(1 for _ in g.mainline_moves()))
for k in c: print(k,dict(c[k]),"mean plies",round(sum(plies[k])/len(plies[k]),1))
