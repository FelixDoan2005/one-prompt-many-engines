"""gap.py NET... : loss on trained blocks and on held-out tails of the same files"""
import sys, json, os, numpy as np, torch
sys.path.insert(0,"tools")
import train as T
folders=os.environ.get("SETS","work/data/u work/data/g4 work/data/g5 work/data/g6").split()
for folder in folders:
    d=T.Dataset([folder]); rng=np.random.default_rng(3)
    pick=rng.permutation(len(d.blocks))[:150]
    seen=np.concatenate([np.array(d.maps[d.blocks[i][0]][d.blocks[i][1]:d.blocks[i][1]+T.BLOCK]) for i in pick])
    held=np.concatenate([np.array(d.maps[k][a:b]) for k,a,b in d.valid]); held=held[rng.permutation(len(held))[:600000]]
    line=[os.path.basename(folder)]
    for name in sys.argv[1:]:
        a=json.load(open(f"work/nets/{name}.json"))
        net=T.Deep(a["l1"],a["kb"],a["ob"],a["l2"],a["l3"],1,a["extras"]).cuda(); net.load_state_dict(torch.load(f"work/nets/{name}.pt")); net.ft.dtype=torch.float32
        b=torch.tensor(T.KING_LAYOUTS[a["kb"]],device="cuda"); res=[]
        for data in (seen,held):
            tot=[];
            for c in torch.from_numpy(data).split(40000):
                with torch.no_grad():
                    o,p,k1,k2,cnt,score,result,_=T.decode(c.cuda(),b,1,a["extras"])
                    q=torch.sigmoid(net(o,p,k1,k2,cnt)); w=torch.where(result<0,0.0,0.12)
                    t=w*result+(1-w)*torch.sigmoid(score/200)
                    tot.append((q-t).abs().pow(2.5))
            x=torch.cat(tot); res.append((x.mean().item(), x.std().item()/len(x)**.5*3))
        line.append(f"{name}: trained {res[0][0]:.6f} held out {res[1][0]:.6f} (+-{res[1][1]:.6f}) gap {100*(res[1][0]/res[0][0]-1):+.1f}%")
    print("  ".join(line),flush=True)
