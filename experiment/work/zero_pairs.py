import sys, torch, numpy as np
sys.path.insert(0,"tools")
import train as T
v=T.Dataset(["work/data/vdeep"],holdout=1.0).validation(40000)
b=torch.zeros(64,dtype=torch.long,device="cuda")
o,p,k1,k2,count,score,res,ah=T.decode(v[:40000],b,1,2)
z=(count[:,1:]==0).float()
n=z.shape[0]
both=(z.t()@z/n).cpu().numpy()
P=np.diag(both).copy()
print("zero share per feature (own side):"); print(np.round(P[:67],2).tolist())
nat=sum(both[2*j,2*j+1] for j in range(67)); print("natural order: empty pairs %.1f of 67"%nat)
# aligned per side (pad each side to 68)
al=sum(both[2*j,2*j+1]+both[67+2*j,67+2*j+1] for j in range(33))+P[66]+P[133]
print("aligned per side: %.1f of 68"%al)
# optimal by swaps
rng=np.random.default_rng(1); order=np.argsort(P); 
pairs=order.reshape(-1,2).copy()
val=lambda a,c: both[a,c]
cur=sum(val(a,c) for a,c in pairs)
for it in range(400000):
    i,j=rng.integers(67,size=2)
    if i==j: continue
    s,t=rng.integers(2,size=2)
    a,bb=pairs[i][s],pairs[j][t]; a2,b2=pairs[i][1-s],pairs[j][1-t]
    if val(bb,a2)+val(a,b2)>val(a,a2)+val(bb,b2)+1e-9:
        pairs[i][s],pairs[j][t]=bb,a
best=sum(val(a,c) for a,c in pairs); print("best pairing: %.1f of 67"%best, "sum of zeros/2: %.1f"%(P.sum()/2))
