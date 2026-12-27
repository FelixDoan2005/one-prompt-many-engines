import sys, time, glob, numpy as np, torch
sys.path.insert(0, "work")
import train_new2 as T
torch.backends.cuda.matmul.allow_tf32 = True
rec = torch.from_numpy(np.fromfile(sorted(glob.glob("work/data/g1/*.bin"))[0], dtype=np.uint8, count=32 * 32768).reshape(-1, 32)).cuda()
b = torch.zeros(64, dtype=torch.long, device="cuda")
def tm(f, n=40):
    for _ in range(3): f()
    torch.cuda.synchronize(); t = time.time()
    for _ in range(n): f()
    torch.cuda.synchronize(); return round((time.time() - t) / n * 1000, 2)
for bs in (16384, 32768):
    r = rec[:bs]
    for ex in (0, 1, 2):
        net = T.Deep(768, 1, 8, extras=ex).cuda(); opt = torch.optim.AdamW(net.parameters(), lr=1e-3, fused=True)
        def step():
            own, opp, k1, k2, count, score, res, ah = T.decode(r, b, 1, ex)
            l = (torch.sigmoid(net(own, opp, k1, k2, count)) - torch.sigmoid(score / 200)).abs().pow(2.5).mean()
            opt.zero_grad(set_to_none=True); l.backward(); opt.step(); net.clip()
        a, c = tm(lambda: T.decode(r, b, 1, ex)), tm(step)
        print("batch", bs, "extras", ex, "decode", a, "ms, full step", c, "ms =", round(bs / c / 1000, 2), "M/s")
