"""density.py NAME... : share of active groups of four inputs, as the engine sees them, mean activation, and loss on vbest"""
import sys, json, torch
sys.path.insert(0,"tools"); import train as T
v=T.Dataset(["work/data/vbest"],holdout=1.0).validation(200000); b=torch.zeros(64,dtype=torch.long,device="cuda")
for name in sys.argv[1:]:
    a=json.load(open(f"work/nets/{name}.json")); net=T.Deep(a["l1"],a["kb"],a["ob"],a["l2"],a["l3"],1,a["extras"]).cuda()
    net.load_state_dict(torch.load(f"work/nets/{name}.pt")); net.ft.dtype=torch.float32; net.eval(); half=a["l1"]//2; tot=0
    with torch.no_grad():
        o,p,k1,k2,cnt,score,res,_=T.decode(v[:50000],b,1,a["extras"]); x=net.activations(o,p,k1,k2)
        busy=(x[:,:half]>1/127).float().mean(0)+(x[:,half:]>1/127).float().mean(0); perm=torch.argsort(busy,descending=True)
        y=torch.cat((x[:,:half][:,perm],x[:,half:][:,perm]),1); groups=(y.view(len(y),-1,4)>0).any(2).float().sum(1).mean().item()
        for c in v.split(25000):
            o,p,k1,k2,cnt,score,res,_=T.decode(c,b,1,a["extras"]); q=torch.sigmoid(net(o,p,k1,k2,cnt)); t=0.12*res+0.88*torch.sigmoid(score/200); tot+=(q-t).abs().pow(2.5).sum().item()
    print(f"{name:8s} active groups {groups:.1f} of {a['l1']//4}, active inputs {100*(x>0).float().mean().item():.1f}%, mean activation {x.mean().item():.4f}, vbest loss {tot/len(v):.6f}",flush=True)
