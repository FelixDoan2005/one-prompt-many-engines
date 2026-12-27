import sys, numpy as np, torch, glob
sys.path.append(r'<HOME>/AppData/Local/Programs/Python/Python311/Lib/site-packages')
import chess
sys.path.insert(0, "work")
import train_new as T
path = sorted(glob.glob("work/data/g3/*.bin"))[0]
rec = np.fromfile(path, dtype=np.uint8, count=32 * 3000).reshape(-1, 32)
r = torch.from_numpy(rec).cuda()
bits = ((r[:, :8].unsqueeze(2) >> T.SHIFTS) & 1).view(len(r), 64).long()
order = (bits.cumsum(1) - 1).clamp_(min=0)
nib = torch.stack((r[:, 8:24] & 15, r[:, 8:24] >> 4), 2).view(len(r), 32).long()
code = torch.where(bits.bool(), nib.gather(1, order), 12)
own, opp = [m.cpu().numpy().astype(np.uint64) for m in T.attack_maps(code)]
c = code.cpu().numpy()
bad = 0
for i in range(len(c)):
    b = chess.Board(None)
    for sq in range(64):
        if c[i, sq] < 12:
            b.set_piece_at(sq, chess.Piece(int(c[i, sq] >> 1) + 1, bool(c[i, sq] % 2 == 0)))
    for colour, m in ((chess.WHITE, own[i]), (chess.BLACK, opp[i])):
        want = 0
        for sq in range(64):
            if b.is_attacked_by(colour, sq): want |= 1 << sq
        bad += want != int(m)
print("positions", len(c), "wrong maps", bad)
f = T.decode(r, torch.zeros(64, dtype=torch.long, device="cuda"), 4)
print("max feature", int(f[0].max()), "share of states", [round(float(((f[0] >= 768 * s) & (f[0] < 768 * (s + 1))).float().sum() / (f[0] < 3072).float().sum()), 3) for s in range(4)])
