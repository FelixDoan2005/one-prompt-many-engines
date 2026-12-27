import chess, chess.pgn, sys
f=open(sys.argv[1])
while True:
    g=chess.pgn.read_game(f)
    if g is None: break
    b=g.end().board()
    if b.board_fen().startswith(sys.argv[2]):
        print(g.headers["White"],g.headers["Black"],g.headers["Result"],g.headers["Termination"]); b=g.board(); fens=[]
        for m in g.mainline_moves(): fens.append((b.fen(),b.san(m))); b.push(m)
        for x in fens[int(sys.argv[3]):]: print(x[0].split(' ')[0],x[0].split(' ')[1],x[0].split(' ')[4],x[1])
        break
