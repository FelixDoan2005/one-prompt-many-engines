"""corner.py OLD_EXE N : random positions covered by the corner rule, searched by an engine without it; large scores would contradict the rule"""
import chess, chess.engine, random, sys, collections
random.seed(8); e=chess.engine.SimpleEngine.popen_uci(sys.argv[1]); n=0; hist=collections.Counter(); bad=[]
while n<int(sys.argv[2]):
    f=random.choice((0,7)); corner=56+f; ks=[s for s in chess.SquareSet(chess.BB_KING_ATTACKS[corner])]+[corner]
    b=chess.Board(None); b.set_piece_at(random.choice(ks),chess.Piece.from_symbol("k"))
    for _ in range(random.randint(1,3)):
        s=chess.square(f,random.randint(1,6))
        if b.piece_at(s) is None: b.set_piece_at(s,chess.Piece.from_symbol("P"))
    if random.random()<.7:
        s=random.choice([x for x in range(64) if (chess.BB_SQUARES[x]&chess.BB_LIGHT_SQUARES!=0)!=(chess.BB_SQUARES[corner]&chess.BB_LIGHT_SQUARES!=0)])
        if b.piece_at(s) is None: b.set_piece_at(s,chess.Piece.from_symbol("B"))
    s=random.randrange(64)
    if b.piece_at(s) is None: b.set_piece_at(s,chess.Piece.from_symbol("K"))
    b.turn=random.random()<.5
    if not b.is_valid() or b.is_game_over(): continue
    n+=1; sc=e.analyse(b,chess.engine.Limit(nodes=60000),game=object())["score"].white(); v=sc.score(mate_score=30000); hist[min(v//100*100,3000)]+=1
    if v>600: bad.append((v,b.fen()))
e.quit(); print(n,"positions, score histogram",sorted(hist.items())); print(len(bad),"above 600",bad[:8])
