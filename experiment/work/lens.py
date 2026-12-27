import numpy as np, glob, sys
for d in sys.argv[1:]:
    fs=sorted(glob.glob(d+"/*.bin"))[:6]
    a=np.concatenate([np.fromfile(f,dtype=np.uint8)[:32*400000].reshape(-1,32) for f in fs])
    ply=a[:,28].astype(int)|a[:,29].astype(int)<<8
    score=(a[:,24].astype(int)|a[:,25].astype(int)<<8).astype(np.int16).astype(int)
    res=a[:,26]; r50=a[:,27]
    start=np.flatnonzero(np.r_[True,ply[1:]<ply[:-1]])
    end=np.r_[start[1:],len(ply)]
    last=ply[end-1]; n=end-start
    drawn=res[start]==1
    print(d,"games",len(start),"pos/game %.1f"%n.mean(),"last ply mean %.0f"%last.mean(),"pct",np.percentile(last,[10,50,90,99]))
    print("  drawn: share %.2f last ply %.0f pos %.0f | decisive last ply %.0f pos %.0f"%(drawn.mean(),last[drawn].mean(),n[drawn].mean(),last[~drawn].mean(),n[~drawn].mean()))
    print("  positions by ply <40 %.2f 40-80 %.2f 80-120 %.2f 120-160 %.2f 160+ %.2f"%tuple(((ply>=lo)&(ply<hi)).mean() for lo,hi in ((0,40),(40,80),(80,120),(120,160),(160,999))))
    print("  rule50>=20 share %.2f  |score|<=10 & ply>60 share %.2f"%((r50>=20).mean(),((abs(score)<=10)&(ply>60)).mean()))
    cnt=np.unpackbits(a[:,:8],axis=1).sum(1)
    print("  piece count hist",np.round(np.histogram(cnt,bins=[2,6,10,14,18,22,26,30,33])[0]/len(cnt),3))
    dd=(res==1)&(ply>60)
    print("  in drawn games after ply 60: share of all %.2f, |score|<=20 %.2f"%(dd.mean(),(abs(score[dd])<=20).mean()))
