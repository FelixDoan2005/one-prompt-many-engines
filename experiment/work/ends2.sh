#!/bin/bash
# ends.sh EXE [NODES] : converts basic won endings against itself at fixed nodes, counts failures
cd "<REPO>"
T=$(basename $1 .exe)_${2:-20000}; export T
rm -f work/ends_$T.pgn
timeout 280 ./work/bin/arena.exe match --a $1 --b $1 --book work/ends.epd --nodes ${2:-20000} --hash 32 --pairs 48 --concurrency 6 --cpus ${CPUS:-22-27} --no-adjudication --pgn work/ends_$T.pgn --report 200 > work/ends_$T.log 2>&1
grep -E "FINAL|FAULT" work/ends_$T.log
python - <<'PY'
import chess.pgn, collections
names=open("work/ends.txt").read().split("\n"); fens=open("work/ends.epd").read().strip().split("\n")
kind={" ".join(f.split()[:2]):n for f,n in zip(fens,names)}
c=collections.defaultdict(collections.Counter); plies=collections.defaultdict(list); drawn=[]
with open("work/ends_"+__import__("os").environ["T"]+".pgn") as f:
    while True:
        g=chess.pgn.read_game(f)
        if g is None: break
        k=kind.get(" ".join(g.headers.get("FEN","").split()[:2]),"?"); r=g.headers["Result"]; c[k][r]+=1
        n=sum(1 for _ in g.mainline_moves()); plies[k].append(n)
        if r!="1-0": drawn.append((k,r,n,g.headers.get("FEN")))
for k in c: print(k,dict(c[k]),"mean plies",round(sum(plies[k])/len(plies[k]),1))
for d in drawn[:12]: print(d)
PY
