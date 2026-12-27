"""evalnet.py NAME... : loss of trained nets on the common validation folder"""
import sys, json, torch
sys.path.insert(0, "work")
import train_new3 as T
v = T.Dataset(["work/data/vdeep"], holdout=1.0).validation(200000)
b = torch.zeros(64, dtype=torch.long, device="cuda")
for name in sys.argv[1:]:
    a = json.load(open(f"work/nets/{name}.json"))
    net = T.Deep(a["l1"], a["kb"], a["ob"], a["l2"], a["l3"], a.get("states", 1), int(a.get("extras", 0))).cuda()
    net.load_state_dict(torch.load(f"work/nets/{name}.pt")); net.ft.dtype = torch.float32
    tot = 0
    with torch.no_grad():
        for c in v.split(50000):
            o, p, k1, k2, count, score, res, ah = T.decode(c, b, a.get("states", 1), int(a.get("extras", 0)))
            t = 0.12 * res + 0.88 * torch.sigmoid(score / 200)
            tot += (torch.sigmoid(net(o, p, k1, k2, count)) - t).abs().pow(2.5).mean().item() * len(c)
    print(name, round(tot / len(v), 6), "positions", round(a["positions"] / 1e6, 1), "M", flush=True)
