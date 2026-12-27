import sys, time, numpy as np, glob
sys.path.insert(0,"tools"); import train as T
f=sorted(glob.glob("work/data/g7/*.bin"))[3]; n=64
rec=np.fromfile(f,dtype=np.uint8,count=n*4096*32).reshape(n,4096,32); raw=rec.copy(); t=time.time(); T.look_ahead(rec,200.0,0.8); print(f"{time.time()-t:.2f}s for {n} blocks")
got=(rec[:,:,28].astype(int)|rec[:,:,29].astype(int)<<8)/65535
worst=0; sides=0
for b in (0,17,63):
    r=raw[b]; ply=r[:,28].astype(int)|r[:,29].astype(int)<<8; sc=(r[:,24].astype(np.uint16)|r[:,25].astype(np.uint16)<<8).astype(np.int16).astype(float)
    p=1/(1+np.exp(-sc/200)); p=np.where(r[:,30]==1,1-p,p); z=r[:,26]/2; z=np.where(r[:,30]==1,1-z,z)
    game=[i for i in range(4096) if not r[i,31]]; nxt={i:j for i,j in zip(game,game[1:])}; want=np.array(p); v={}
    for i in reversed(game):
        j=nxt.get(i)
        if j is None: v[i]=p[i] if i==4095 else None
        if j is not None and v.get(j) is not None:
            v[i]=(1-0.64)*p[i]+0.64*z[i] if ply[j]<=ply[i] else (1-0.8**(ply[j]-ply[i]))*p[i]+0.8**(ply[j]-ply[i])*v[j]
        elif j is not None: v[i]=None if ply[j]>ply[i] else (1-0.64)*p[i]+0.64*z[i]
    for i in range(4096):
        if r[i,31]: w=p[i]; sides+=1
        elif v.get(i) is None: continue
        else: w=v[i]
        w=1-w if r[i,30]==1 else w
        worst=max(worst,abs(w-got[b,i]))
print("largest difference",worst,"siblings checked",sides)
