"""soup.py [--save NAME] NET[:WEIGHT]... ; NET... , ... : vbest loss of weight averages (groups separated by a comma argument)"""
import sys, json, torch, shutil
sys.path.insert(0,"tools"); import train as T
args=sys.argv[1:]; save=None
if args[0]=="--save": save=args[1]; args=args[2:]
sets={k:T.Dataset([f"work/data/{k}"],holdout=1.0).validation(200000) for k in ("vbest","vnat")}; b=torch.zeros(64,dtype=torch.long,device="cuda")
groups=[[]]
for x in args:
    if x==",": groups.append([])
    else: groups[-1].append(x)
for g in groups:
    parts=[(x.split(":")[0],float(x.split(":")[1]) if ":" in x else 1.0) for x in g]; tw=sum(w for _,w in parts)
    a=json.load(open(f"work/nets/{parts[0][0]}.json")); sd=None
    for n,w in parts:
        d=torch.load(f"work/nets/{n}.pt")
        sd={k:v*w/tw for k,v in d.items()} if sd is None else {k:sd[k]+d[k]*w/tw for k in sd}
    net=T.Deep(a["l1"],a["kb"],a["ob"],a["l2"],a["l3"],1,a["extras"]).cuda(); net.load_state_dict(sd); net.ft.dtype=torch.float32; net.eval(); out=[]
    for k,v in sets.items():
        tot=0; O=[]; S=[]
        with torch.no_grad():
            for c in v.split(25000):
                o,p,k1,k2,cnt,score,res,_=T.decode(c,b,1,a["extras"]); y=net(o,p,k1,k2,cnt); q=torch.sigmoid(y); t=0.12*res+0.88*torch.sigmoid(score/200); tot+=(q-t).abs().pow(2.5).sum().item(); O.append(y); S.append(score.float())
            O=torch.cat(O); S=torch.cat(S); r=lambda x:x.argsort().argsort().float(); rc=torch.corrcoef(torch.stack((r(O),r(S))))[0,1].item(); m=S.abs()<250; rm=torch.corrcoef(torch.stack((r(O[m]),r(S[m]))))[0,1].item()
        out.append(f"{k} {tot/len(v):.6f} rank {rc:.5f} near {rm:.5f}")
    print(" + ".join(g),":","  ".join(out),flush=True)
    if save:
        torch.save(net.state_dict(),f"work/nets/{save}.pt")
        with torch.no_grad(): net.export(f"work/nets/{save}.nnue",T.decode(sets["vbest"][:50000],b,1,a["extras"])[:4])
        shutil.copy(f"work/nets/{parts[0][0]}.h",f"work/nets/{save}.h"); json.dump({**a,"out":f"work/nets/{save}","soup":g},open(f"work/nets/{save}.json","w"),indent=1)
        s=sets["vbest"][:4096]
        with torch.no_grad(): o,p,k1,k2,cnt=T.decode(s,b,1,a["extras"])[:5]; y=net(o,p,k1,k2,cnt)*a["scale"]
        s.cpu().numpy().tofile(f"work/nets/{save}.sample.bin"); y.float().cpu().numpy().astype("<f4").tofile(f"work/nets/{save}.sample.f32"); print("saved",save)
