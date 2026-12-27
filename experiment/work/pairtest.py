import torch, importlib.util
spec=importlib.util.spec_from_file_location("t","tools/train.py"); t=importlib.util.module_from_spec(spec); spec.loader.exec_module(t)
torch.manual_seed(0); y=(torch.randn(64,32,device="cuda")*0.6+0.4).requires_grad_(True); g=torch.randn(64,16,device="cuda")
a=t.PairProduct.apply(y); a.backward(g); ga=y.grad.clone(); y.grad=None
c=y.clamp(0,1); p=c[:,:16]*c[:,16:]; u=255*255/512; q=p+(torch.floor(p*u+1e-3)/u-p).detach(); q.backward(g)
print("forward diff",(a-q).abs().max().item(),"grad diff",(ga-y.grad).abs().max().item())
