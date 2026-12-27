"""pawnless.py EXE NODES N : engine scores for random quiet pawnless endings, by material"""
import chess, chess.engine, random, sys, statistics as st, concurrent.futures as cf
T=["KRvKB","KRvKN","KRBvKR","KRNvKR","KQBvKQ","KQNvKQ","KBBvKB","KBNvKB","KBNvKN","KBBvKN","KQvKRB","KQvKRN","KRRvKRB","KRRvKRN","KQvKRR","KQvKBB","KQvKNN","KRBvKRN","KRRvKBN","KRvKBN","KRPvKR","KQvKR"]
def run(t):
    rnd=random.Random(t); e=chess.engine.SimpleEngine.popen_uci(sys.argv[1]); a,b=t.split("v"); L=[]; S=[]
    while len(L)<int(sys.argv[3]):
        B=chess.Board(None); pcs=[(c,True) for c in a]+[(c,False) for c in b]
        for (c,w),s in zip(pcs,rnd.sample(range(64),len(pcs))): B.set_piece_at(s,chess.Piece(chess.PIECE_SYMBOLS.index(c.lower()),w))
        if any(chess.square_rank(s) in (0,7) for s in B.pieces(chess.PAWN,True)): continue
        bi=list(B.pieces(chess.BISHOP,True))
        if len(bi)==2 and (chess.BB_SQUARES[bi[0]]&chess.BB_LIGHT_SQUARES!=0)==(chess.BB_SQUARES[bi[1]]&chess.BB_LIGHT_SQUARES!=0): continue
        B.turn=rnd.random()<.5
        if not B.is_valid() or B.is_check() or any(B.is_capture(m) for m in B.legal_moves): continue
        C=B.copy(); C.push(chess.Move.null())
        if not C.is_valid() or any(C.is_capture(m) for m in C.legal_moves): continue
        s=e.analyse(B,chess.engine.Limit(nodes=int(sys.argv[2])),game=object())["score"].white().score(mate_score=30000); L.append(s)
    e.quit(); L.sort(); n=len(L); return f"{t:9s} median {st.median(L):7.0f}  quartiles {L[n//4]:6d} {L[3*n//4]:6d}  >=150 {sum(x>=150 for x in L)*100//n}%  >=600 {sum(x>=600 for x in L)*100//n}%"
with cf.ThreadPoolExecutor(6) as ex:
    for l in ex.map(run,T): print(l,flush=True)
