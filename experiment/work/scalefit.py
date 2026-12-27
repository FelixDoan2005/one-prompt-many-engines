"""scalefit.py NAME... : validation loss of nets as trained and after the best rescaling of their output; also rank agreement"""
import sys, json, torch
sys.path.insert(0, "work"); sys.path.insert(0, "tools")
import train as T
import os
v = T.Dataset([os.environ.get("VSET", "work/data/vdeep")], holdout=1.0).validation(200000)
b = torch.zeros(64, dtype=torch.long, device="cuda")
for name in sys.argv[1:]:
    a = json.load(open(f"work/nets/{name}.json"))
    net = T.Deep(a["l1"], a["kb"], a["ob"], a["l2"], a["l3"], a.get("states", 1), int(a.get("extras", 0))).cuda()
    net.load_state_dict(torch.load(f"work/nets/{name}.pt")); net.ft.dtype = torch.float32
    outs, ts, sc = [], [], []
    with torch.no_grad():
        for c in v.split(25000):
            o, p, k1, k2, count, score, res, ah = T.decode(c, b, a.get("states", 1), int(a.get("extras", 0)))
            outs.append(net(o, p, k1, k2, count)); ts.append(0.12 * res + 0.88 * torch.sigmoid(score / 200)); sc.append(score)
    o, t, s = torch.cat(outs), torch.cat(ts), torch.cat(sc)
    loss = lambda x: (torch.sigmoid(x) - t).abs().pow(2.5).mean().item()
    best = min((loss(o * k / 100), k / 100) for k in range(70, 160, 2))
    ro, rs = o.argsort().argsort().float(), s.argsort().argsort().float()
    rank = torch.corrcoef(torch.stack((ro, rs)))[0, 1].item()
    print(f"{name:10s} loss {loss(o):.6f}  best {best[0]:.6f} at scale {best[1]:.2f}  rank corr {rank:.5f}", flush=True)
