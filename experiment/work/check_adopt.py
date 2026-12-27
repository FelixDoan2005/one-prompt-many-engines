import sys, torch
sys.path.insert(0,"tools")
import train as T
b=torch.zeros(64,dtype=torch.long,device="cuda")
v=T.Dataset(["work/data/vdeep"],holdout=1.0).validation(4000)
o,p,k1,k2,c,s,r,a=T.decode(v,b,1,2)
st=torch.load("work/nets/b_res.pt")
def make(l1,l3):
    n=T.Deep(l1,1,8,16,l3,1,2).cuda(); T.adopt(n,st); n.ft.dtype=torch.float32
    with torch.no_grad(): return n(o,p,k1,k2,c)
x=make(768,32)
for l1,l3 in ((768,64),(1024,32),(1024,64)):
    y=make(l1,l3); print(l1,l3,"largest difference",(x-y).abs().max().item(),"mean |out|",x.abs().mean().item())
