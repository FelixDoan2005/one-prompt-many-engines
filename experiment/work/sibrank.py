"""sibrank.py NET[:WEIGHT]... , NET ... : how well the static score orders the quiet replies of one position (work/data/sibq), against a small search"""
import sys, json, torch, numpy as np
sys.path.insert(0,"tools"); import train as T
raw=np.fromfile("work/data/sibq/all.bin",dtype=np.uint8).reshape(-1,32); parent=torch.from_numpy(raw[:,28:30].copy().view("<u2")[:,0].astype(np.int64)).cuda(); v=torch.from_numpy(raw).cuda()
order=torch.argsort(parent,stable=True); v=v[order]; parent=parent[order]; uniq,inv,cnt_=torch.unique_consecutive(parent,return_inverse=True,return_counts=True); keep=(cnt_>=6)
groups=[[]]
for x in sys.argv[1:]:
    if x==",": groups.append([])
    else: groups[-1].append(x)
b=torch.zeros(64,dtype=torch.long,device="cuda"); base=None
for g in groups:
    parts=[(x.split(":")[0],float(x.split(":")[1]) if ":" in x else 1.0) for x in g]; tw=sum(w for _,w in parts); a=json.load(open(f"work/nets/{parts[0][0]}.json")); sd=None
    for n,w in parts:
        d=torch.load(f"work/nets/{n}.pt"); sd={k:t*w/tw for k,t in d.items()} if sd is None else {k:sd[k]+d[k]*w/tw for k in sd}
    net=T.Deep(a["l1"],a["kb"],a["ob"],a["l2"],a["l3"],1,a["extras"]).cuda(); net.load_state_dict(sd); net.ft.dtype=torch.float32; net.eval(); O=[]; S=[]
    with torch.no_grad():
        for c in v.split(25000):
            o,p,k1,k2,cnt,score,res,_=T.decode(c,b,1,a["extras"]); O.append(net(o,p,k1,k2,cnt)); S.append(score.float())
    O=torch.cat(O)*a["scale"]; S=torch.cat(S); O=O.double().cpu().numpy(); S=S.double().cpu().numpy(); I=inv.cpu().numpy(); C=cnt_.cpu().numpy(); start=np.concatenate(([0],np.cumsum(C)[:-1])); rho=[]; reg=[]; dev=[]
    for s,n in zip(start,C):
        if n<6: continue
        o=O[s:s+n]; t=S[s:s+n]; ro=o.argsort().argsort(); rt=t.argsort().argsort(); rho.append(np.corrcoef(ro,rt)[0,1]); q=1/(1+np.exp(t/200)); reg.append(q.max()-q[o.argmin()]); d=(o-o.mean())-(t-t.mean()); dev.append(np.abs(np.clip(d,-300,300)).mean())
    rho=np.array(rho); reg=np.array(reg); dev=np.array(dev)
    if base is None: base=(rho,reg,dev)
    print(f"{' + '.join(g):40s} positions {len(rho)} order {rho.mean():.5f} ({(rho-base[0]).mean():+.5f} +- {(rho-base[0]).std()/len(rho)**.5:.5f})  regret {reg.mean()*100:.3f}% ({(reg-base[1]).mean()*100:+.3f} +- {(reg-base[1]).std()/len(reg)**.5*100:.3f})  deviation {dev.mean():.2f} ({(dev-base[2]).mean():+.3f} +- {(dev-base[2]).std()/len(dev)**.5:.3f})",flush=True)
