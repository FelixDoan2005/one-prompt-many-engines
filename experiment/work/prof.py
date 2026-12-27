import sys, time, torch
sys.path.insert(0, "tools")
import train as T
d = T.Dataset(["work/data/g0"], limit=2_000_000)
torch.backends.cuda.matmul.allow_tf32 = True
rec = torch.from_numpy(__import__("numpy").concatenate([d.maps[0][:16384*8]])).to("cuda")
b = torch.tensor(T.KING_LAYOUTS[1], device="cuda")
def timeit(name, f, n=60):
    for _ in range(5): f()
    torch.cuda.synchronize(); t = time.time()
    for _ in range(n): f()
    torch.cuda.synchronize(); print(f"{name}: {(time.time()-t)/n*1000:.2f} ms")
r = rec[:16384]
timeit("decode", lambda: T.decode(r, b))
own, opp, k1, k2, cnt, sc, res = T.decode(r, b)
for arch in ("single512", "single1024", "deep1024"):
    net = (T.Single(512,1,8) if arch=="single512" else T.Single(1024,1,8) if arch=="single1024" else T.Deep(1024,1,8)).to("cuda")
    opt = torch.optim.AdamW(net.parameters(), lr=1e-3, fused=True)
    f = torch.cat((own, opp)); k = torch.cat((k1, k2))
    timeit(arch + " ft forward", lambda: net.ft(f, k))
    def step(amp=False):
        with torch.autocast("cuda", dtype=torch.bfloat16, enabled=amp):
            out = net(own, opp, k1, k2, cnt)
        loss = (torch.sigmoid(out.float()) - res).abs().pow(2.5).mean()
        opt.zero_grad(set_to_none=True); loss.backward(); opt.step(); net.clip()
    timeit(arch + " full step", step)
    timeit(arch + " full step bf16", lambda: step(True))
def scatter():
    x = torch.zeros(32768, 832, device="cuda"); x.scatter_(1, f, 1.0); return x[:, :768]
timeit("scatter", scatter)
