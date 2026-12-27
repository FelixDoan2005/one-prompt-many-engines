import numpy as np, glob, sys
for folder in sys.argv[1:]:
    parts=[]
    for p in sorted(glob.glob(folder+"/*.bin")):
        n=__import__("os").path.getsize(p)//32
        if n<1000: continue
        m=np.memmap(p,dtype=np.uint8,mode="r",shape=(n,32)); parts.append(np.array(m[:min(n,150000)]))
    d=np.concatenate(parts); sc=(d[:,24].astype(np.int32)|(d[:,25].astype(np.int32)<<8)).astype(np.uint16).astype(np.int16).astype(np.float64); r=d[:,26]/2.0
    cnt=np.unpackbits(d[:,:8],axis=1).sum(1)
    best=min((np.mean((1/(1+np.exp(-sc/S))-r)**2),S) for S in range(120,700,10))
    print(folder,len(d),"best S",best[1],"mse",round(best[0],5),"draw rate",round(np.mean(r==0.5),3),"mean|score|",round(np.abs(sc).mean(),1), "score<=100:",round(np.mean(np.abs(sc)<=100),3))
    for lo,hi in ((2,8),(8,14),(14,20),(20,26),(26,33)):
        k=(cnt>=lo)&(cnt<hi); b=min((np.mean((1/(1+np.exp(-sc[k]/S))-r[k])**2),S) for S in range(80,900,20)); print("  pieces",lo,hi,"share",round(k.mean(),3),"S",b[1],"draws",round(np.mean(r[k]==0.5),3))
    for s0 in (0,50,100,200,400,800): 
        k=np.abs(sc-s0)<=15; print("   score",s0,"win prob",round(r[k].mean(),3),"n",k.sum())
