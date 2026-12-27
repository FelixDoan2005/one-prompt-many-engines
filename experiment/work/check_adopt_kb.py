import sys, torch
sys.path.insert(0,"tools")
import train as T
v=T.Dataset(["work/data/vdeep"],holdout=1.0).validation(4000)
st=torch.load("work/nets/v4.pt")
print("largest |weight|",st["ft.base"].abs().max().item(), "share over 0.99",(st["ft.base"].abs()>0.99).float().mean().item())
def make(kb):
    b=torch.tensor(T.KING_LAYOUTS[kb],device="cuda")
    o,p,k1,k2,c,s,r,a=T.decode(v,b,1,2)
    n=T.Deep(768,kb,8,16,64,1,2).cuda(); T.adopt(n,st); n.clip(); n.ft.dtype=torch.float32
    if kb>1: print("bucket shares",torch.bincount(k1,minlength=kb).tolist())
    with torch.no_grad(): return n(o,p,k1,k2,c)
x=make(1)
for kb in (4,6,8):
    y=make(kb); print(kb,"largest difference",(x-y).abs().max().item(),"mean |out|",x.abs().mean().item())
