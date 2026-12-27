import sys, numpy as np, importlib.util, time
spec=importlib.util.spec_from_file_location("t","tools/train.py"); t=importlib.util.module_from_spec(spec); spec.loader.exec_module(t)
import glob
f=sorted(glob.glob("work/data/g1/*.bin"))[0]
raw=np.fromfile(f,dtype=np.uint8)[:32*4096*64].reshape(64,4096,32).copy(); a=raw.copy()
b=time.time(); t.look_ahead(a,200,0.95); print("seconds for 64 blocks",time.time()-b)
# slow reference on block 0
r=raw[0]; ply=r[:,28].astype(int)|r[:,29].astype(int)<<8; sc=(r[:,24].astype(int)|r[:,25].astype(int)<<8).astype(np.int16).astype(float); blk=r[:,30]==1; res=r[:,26]/2
white=lambda x,b: 1-x if b else x
ref=np.zeros(4096)
for i in range(4096):
    acc=0; w=1; j=i
    while True:
        p=white(1/(1+np.exp(-sc[j]/200)),blk[j])
        if j==4095: acc+=w*p; break
        d=ply[j+1]-ply[j]
        k=0.95**(d if d>0 else 2)
        acc+=w*(1-k)*p; w*=k
        if d<=0: acc+=w*white(res[j],blk[j]); break
        j+=1
    ref[i]=white(acc,blk[i])
got=(a[0][:,28].astype(int)|a[0][:,29].astype(int)<<8)/65535
print("max difference to the slow reference",np.abs(got-ref).max())
p=1/(1+np.exp(-sc/200)); print("corr with result: score %.3f ahead %.3f"%(np.corrcoef(p,res)[0,1],np.corrcoef(got,res)[0,1]))
print("other bytes unchanged",np.array_equal(np.delete(a,[28,29],2),np.delete(raw,[28,29],2)))
