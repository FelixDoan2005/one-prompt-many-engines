import sys, time, torch, importlib.util, numpy as np, glob
spec=importlib.util.spec_from_file_location("t","tools/train.py"); t=importlib.util.module_from_spec(spec); spec.loader.exec_module(t)
torch.set_float32_matmul_precision("high"); torch.backends.cuda.matmul.allow_tf32=True
dev=t.device
rec=torch.from_numpy(np.fromfile(sorted(glob.glob("work/data/g1/*.bin"))[0],dtype=np.uint8)[:32*16384].reshape(-1,32).copy()).to(dev)
buckets=torch.tensor(t.KING_LAYOUTS[1],device=dev)
def tm(name,f,n=30):
    f(); torch.cuda.synchronize(); a=time.time()
    for _ in range(n): f()
    torch.cuda.synchronize(); print(f"{name:34s} {1000*(time.time()-a)/n:6.2f} ms")
tm("decode",lambda:t.decode(rec,buckets))
own,opp,k1,k2,count,score,res,ah=t.decode(rec,buckets)
f=torch.cat((own,opp)); n=f.shape[0]
def dense():
    x=torch.zeros(n,832,device=dev); x.scatter_(1,f,1.0); return x[:,:768]
tm("scatter dense",dense)
def dense16():
    x=torch.zeros(n,832,device=dev,dtype=torch.bfloat16); x.scatter_(1,f,1.0); return x[:,:768]
tm("scatter dense bf16",dense16)
x=dense(); x16=dense16()
for L in (512,1024):
    w=torch.randn(768,L,device=dev)*0.05; w16=w.bfloat16()
    tm(f"matmul tf32 {L}",lambda:x@w); tm(f"matmul bf16 {L}",lambda:x16@w16)
    y=x@w; y16=x16@w16
    tm(f"backward matmul tf32 {L}",lambda:x.t()@y); tm(f"backward matmul bf16 {L}",lambda:x16.t()@y16)
    tm(f"activation {L}",lambda:y.clamp(0,1).square())
import itertools
for (arch,L),dt in itertools.product((("single",512),("single",1024),("deep",768),("deep",1024)),(torch.float32,torch.bfloat16)):
    net=(t.Single(L,1,8) if arch=="single" else t.Deep(L,1,8,16,32)).to(dev); net.ft.dtype=dt
    opt=torch.optim.AdamW(net.parameters(),lr=1e-3,fused=True)
    def step():
        own,opp,k1,k2,count,score,res,ah=t.decode(rec,buckets)
        o=net(own,opp,k1,k2,count); l=(torch.sigmoid(o)-torch.sigmoid(score/200)).abs().pow(2.5).mean()
        opt.zero_grad(set_to_none=True); l.backward(); opt.step(); net.clip()
    tm(f"full step {arch} {L} {str(dt)[6:]}",step)
