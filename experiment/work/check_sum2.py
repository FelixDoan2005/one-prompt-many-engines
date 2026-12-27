import sys, numpy as np, torch, glob
sys.path.insert(0, "work"); sys.path.append(r"<HOME>/AppData/Local/Programs/Python/Python311/Lib/site-packages")
import chess, train_new2 as T
rec = np.concatenate([np.fromfile(sorted(glob.glob(f"work/data/{d}/*.bin"))[1], dtype=np.uint8, count=32 * 1000).reshape(-1, 32) for d in ("g1", "g3")])
r = torch.from_numpy(rec).cuda()
bits = ((r[:, :8].unsqueeze(2) >> T.SHIFTS) & 1).view(len(r), 64).long()
order = (bits.cumsum(1) - 1).clamp_(min=0)
nib = torch.stack((r[:, 8:24] & 15, r[:, 8:24] >> 4), 2).view(len(r), 32).long()
code = torch.where(bits.bool(), nib.gather(1, order), 12)
got = (T.summary(code) / T.SUMMARY_UNIT).round().long().cpu().numpy()
c = code.cpu().numpy(); bad = 0
F = (1 << 64) - 1
for i in range(len(c)):
    b = chess.Board(None)
    for sq in range(64):
        if c[i, sq] < 12: b.set_piece_at(sq, chess.Piece(int(c[i, sq] >> 1) + 1, bool(c[i, sq] % 2 == 0)))
    pcs = {(t, s): int(b.pieces(t, s == 0)) for t in range(1, 7) for s in (0, 1)}
    att = {k: 0 for k in pcs}
    for (t, s), m in pcs.items():
        for q in chess.SquareSet(m): att[t, s] |= int(b.attacks(q))
    ks = [b.king(True), b.king(False)]
    want = []
    for s in (0, 1):
        o = 1 - s
        occ = [int(b.occupied_co[True]), int(b.occupied_co[False])]
        nk = [att[1, x] | att[2, x] | att[3, x] | att[4, x] | att[5, x] for x in (0, 1)]
        ev = [nk[x] | att[6, x] for x in (0, 1)]
        free = ~occ[s] & ~att[1, o] & F; loose = ev[s] & ~ev[o] & F; ring = att[6, o]; safe = ~ev[o] & ~occ[s] & F
        kn = int(chess.BB_KNIGHT_ATTACKS[ks[o]])
        kd = int(chess.BB_DIAG_ATTACKS[ks[o]][chess.BB_DIAG_MASKS[ks[o]] & b.occupied])
        kr = int(chess.BB_RANK_ATTACKS[ks[o]][chess.BB_RANK_MASKS[ks[o]] & b.occupied] | chess.BB_FILE_ATTACKS[ks[o]][chess.BB_FILE_MASKS[ks[o]] & b.occupied])
        N, B, R, Q = att[2, s], att[3, s], att[4, s], att[5, s]
        minor, heavy = pcs[2, o] | pcs[3, o], pcs[4, o] | pcs[5, o]
        want += [N & free, B & free, R & free, Q & free, att[1, s] & (minor | heavy), (N | B) & heavy, R & pcs[5, o], loose & pcs[1, o], loose & minor, loose & heavy,
                 N & ring, B & ring, R & ring, Q & ring, ring & ev[s] & ~nk[o] & F, N & kn & safe, B & kd & safe, R & kr & safe, Q & (kd | kr) & safe]
    bad += [bin(x).count("1") for x in want] != got[i].tolist()
print("positions", len(c), "wrong", bad, "mean", np.round((got * T.SUMMARY_UNIT.cpu().numpy()).mean(0), 2)[:19])

import time
rec = torch.from_numpy(np.fromfile(sorted(glob.glob("work/data/g1/*.bin"))[0], dtype=np.uint8, count=32 * 16384).reshape(-1, 32)).cuda()
b = torch.zeros(64, dtype=torch.long, device="cuda")
for ex in (False, True):
    for _ in range(3): T.decode(rec, b, 1, ex)
    torch.cuda.synchronize(); t = time.time()
    for _ in range(40): T.decode(rec, b, 1, ex)
    torch.cuda.synchronize(); print("decode extras", ex, round((time.time() - t) / 40 * 1000, 2), "ms (GPU shared)")
