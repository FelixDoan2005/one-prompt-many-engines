import sys, json, torch, numpy as np
sys.path.insert(0,"tools"); import train as T
name=sys.argv[1]; v=T.Dataset(["work/data/vbest"],holdout=1.0).validation(200000); b=torch.zeros(64,dtype=torch.long,device="cuda")
a=json.load(open(f"work/nets/{name}.json")); net=T.Deep(a["l1"],1,8,16,a["l3"],1,2).cuda(); net.load_state_dict(torch.load(f"work/nets/{name}.pt")); net.ft.dtype=torch.float32
outs=[];sc=[];cn=[];st=[]
with torch.no_grad():
    for c in v.split(25000):
        o,p,k1,k2,cnt,score,res,_=T.decode(c,b,1,2); outs.append(net(o,p,k1,k2,cnt)*200); sc.append(score); cn.append(cnt[:,0]); st.append(cnt[:,1:])
o=torch.cat(outs).cpu().numpy(); s=torch.cat(sc).cpu().numpy(); n=torch.cat(cn).cpu().numpy(); S=torch.cat(st)
sig=lambda x:1/(1+np.exp(-x/200)); d=sig(o)-sig(s); L=np.abs(d)**2.5
print("loss by pieces:"); 
for lo,hi in ((3,6),(7,10),(11,14),(15,18),(19,22),(23,26),(27,32)):
    m=(n>=lo)&(n<=hi); print(f"  {lo}-{hi}: {100*m.mean():.1f}% of positions, loss {L[m].mean():.6f}, share of loss {100*L[m].sum()/L.sum():.1f}%, bias {100*d[m].mean():+.2f}%")
q=np.sort(L)[::-1]; print("share of the loss in the worst 1%, 5%, 10%:", [f"{100*q[:int(len(q)*f)].sum()/q.sum():.0f}%" for f in (0.01,0.05,0.1)])
for lo,hi in ((0,30),(30,80),(80,150),(150,300),(300,600)):
    m=(np.abs(o)>=lo)&(np.abs(o)<hi); print(f"  |static| {lo}-{hi}: {100*m.mean():.1f}% loss {L[m].mean():.6f} mean |deep|/|static| slope {np.polyfit(o[m],s[m],1)[0]:.3f}")
# which existing statistics explain the remaining error (linear fit on the residual)
X=S.double(); y=torch.from_numpy(d).cuda().double(); X=torch.cat((X,torch.ones(len(X),1,device="cuda",dtype=torch.double)),1)
w=torch.linalg.lstsq(X,y).solution; print("residual variance explained by a linear fit of the statistics: %.2f%%"%(100*(1-((y-X@w)**2).mean()/y.var()).item()))
idx=np.argsort(-L)[:int(sys.argv[2])]
rec=v.cpu().numpy()
def board(r):
    occ=int.from_bytes(bytes(r[:8]),"little"); g=["."]*64; i=0
    for sq in range(64):
        if occ>>sq&1:
            x=(r[8+i//2]>>(4*(i&1)))&15; i+=1; c="pnbrqk"[x>>1]; g[sq]=c if x&1 else c.upper()
    rows=[]
    for y in range(7,-1,-1):
        t="";e=0
        for x in range(8):
            c=g[y*8+x]
            if c==".": e+=1
            else: t+=(str(e) if e else "")+c; e=0
        rows.append(t+(str(e) if e else ""))
    return "/".join(rows)+" w - - 0 1"
for i in idx: print(f"static {o[i]:+.0f} deep {s[i]:+.0f}  {board(rec[i])}")
