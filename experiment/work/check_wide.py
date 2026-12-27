import sys, numpy as np, torch, glob
sys.path.insert(0, "work"); sys.path.append(r"<HOME>/AppData/Local/Programs/Python/Python311/Lib/site-packages")
import chess, train_new2 as T
rec = np.concatenate([np.fromfile(sorted(glob.glob(f"work/data/{d}/*.bin"))[1], dtype=np.uint8, count=32 * 700).reshape(-1, 32) for d in ("g1", "g3")])
r = torch.from_numpy(rec).cuda()
bits = ((r[:, :8].unsqueeze(2) >> T.SHIFTS) & 1).view(len(r), 64).long()
order = (bits.cumsum(1) - 1).clamp_(min=0)
nib = torch.stack((r[:, 8:24] & 15, r[:, 8:24] >> 4), 2).view(len(r), 32).long()
code = torch.where(bits.bool(), nib.gather(1, order), 12)
got = T.summary_wide(code).cpu().numpy()
c = code.cpu().numpy(); F = (1 << 64) - 1
wrong = np.zeros(134, int)
pc = lambda x: bin(x & F).count("1")
for i in range(len(c)):
    b = chess.Board(None)
    for sq in range(64):
        if c[i, sq] < 12: b.set_piece_at(sq, chess.Piece(int(c[i, sq] >> 1) + 1, bool(c[i, sq] % 2 == 0)))
    col = (True, False)
    pcs = {(t, s): int(b.pieces(t, col[s])) for t in range(1, 7) for s in (0, 1)}
    att = {k: 0 for k in pcs}; cnt = [[0] * 64, [0] * 64]
    for (t, s), m in pcs.items():
        for q in chess.SquareSet(m):
            a = int(b.attacks(q)); att[t, s] |= a
            for z in chess.SquareSet(a): cnt[s][z] += 1
    ks = [b.king(True), b.king(False)]
    occ = [int(b.occupied_co[True]), int(b.occupied_co[False])]
    ev = [sum(1 << z for z in range(64) if cnt[s][z] >= 1) for s in (0, 1)]
    tw = [sum(1 << z for z in range(64) if cnt[s][z] >= 2) for s in (0, 1)]
    nk = [att[1, x] | att[2, x] | att[3, x] | att[4, x] | att[5, x] for x in (0, 1)]
    want = []
    for s in (0, 1):
        o = 1 - s
        free = ~occ[s] & ~att[1, o]; loose = ev[s] & ~ev[o]; ring = att[6, o]; safe = ~ev[o] & ~occ[s]; over = tw[s] & ~tw[o] & ev[o]
        kn = int(chess.BB_KNIGHT_ATTACKS[ks[o]])
        def ray(k, occu):
            return (int(chess.BB_DIAG_ATTACKS[k][chess.BB_DIAG_MASKS[k] & occu]), int(chess.BB_RANK_ATTACKS[k][chess.BB_RANK_MASKS[k] & occu] | chess.BB_FILE_ATTACKS[k][chess.BB_FILE_MASKS[k] & occu]))
        kd, kr = ray(ks[o], b.occupied)
        A = {t: att[t, s] for t in range(1, 7)}
        minor = [pcs[2, x] | pcs[3, x] for x in (0, 1)]; heavy = [pcs[4, x] | pcs[5, x] for x in (0, 1)]
        w = [pc(A[t] & free) / 16 for t in (2, 3, 4, 5)]
        for t in range(1, 7): w += [pc(A[t] & pcs[1, o]) / 4, pc(A[t] & minor[o]) / 2, pc(A[t] & pcs[4, o]) / 2, pc(A[t] & pcs[5, o])]
        for a in (A[1], A[2] | A[3], A[4] | A[5], A[6]): w += [pc(a & pcs[1, s]) / 8, pc(a & minor[s]) / 4, pc(a & heavy[s]) / 4]
        w += [pc(loose & pcs[1, o]) / 4, pc(loose & minor[o]) / 2, pc(loose & heavy[o]) / 2, pc(over & pcs[1, o]) / 4, pc(over & (minor[o] | heavy[o])) / 2]
        w += [pc(A[t] & ring) / 8 for t in range(1, 6)] + [pc(ring & ev[s] & ~nk[o]) / 8, pc(ring & tw[s]) / 8, pc(A[6] & pcs[1, s]) / 8, pc(A[6] & ~occ[s] & ~ev[o]) / 8]
        w += [pc(A[2] & kn & safe) / 2, pc(A[3] & kd & safe) / 2, pc(A[4] & kr & safe) / 2, pc(A[5] & (kd | kr) & safe) / 2]
        md, mr = ray(ks[s], b.occupied)
        for bl in (occ[s], occ[o]):
            nd, nr = ray(ks[s], b.occupied & ~((md | mr) & bl))
            w += [pc((nd & ~md & (pcs[3, o] | pcs[5, o])) | (nr & ~mr & heavy[o])) / 2]
        P0, P1 = chess.SquareSet(pcs[1, s]), chess.SquareSet(pcs[1, o]); fwd = 1 if s == 0 else -1
        fl, rk = chess.square_file, chess.square_rank
        passed = [q for q in P0 if not any(abs(fl(e) - fl(q)) <= 1 and (rk(e) - rk(q)) * fwd > 0 for e in P1)]
        rel = lambda q: rk(q) if s == 0 else 7 - rk(q)
        w += [sum(rel(q) in (4, 5) for q in passed) / 2, sum(rel(q) == 6 for q in passed) / 2, len(passed) / 4,
              sum(not any(abs(fl(e) - fl(q)) == 1 for e in P0) for q in P0) / 4, sum(any(fl(e) == fl(q) and (rk(q) - rk(e)) * fwd > 0 for e in P0) for q in P0) / 4,
              pc(ev[s] & ~ev[o]) / 32, sum((rk(z) >= 4) == (s == 0) for z in chess.SquareSet(A[1])) / 8]
        want += w
    wrong += np.abs(np.array(want) - got[i]) > 1e-5
print("positions", len(c), "wrong by feature", {int(k): int(wrong[k]) for k in np.nonzero(wrong)[0]})
