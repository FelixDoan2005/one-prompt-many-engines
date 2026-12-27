import numpy as np, glob, os
def keys(path):
    r=np.fromfile(path,dtype=np.uint8).reshape(-1,32)
    v=r[:,:24].copy().view('<u8').astype(np.uint64)
    return v[:,0]*np.uint64(0x9E3779B97F4A7C15) ^ (v[:,1]*np.uint64(0xBF58476D1CE4E5B9)) ^ (v[:,2]*np.uint64(0x94D049BB133111EB))
def cmp(a,b):
    if not(os.path.exists(a) and os.path.exists(b)): print("missing",a,b); return
    x,y=keys(a),keys(b)
    print(os.path.basename(a),os.path.basename(b),"shared",round(np.isin(y,x).mean(),3),"own repeats",round(1-len(np.unique(y))/len(y),3))
d="work/data/"
cmp(d+"g3s/s1011_t0.bin",d+"g3s/s1012_t0.bin"); cmp(d+"g3s/s1007_t0.bin",d+"g3s/s1012_t0.bin"); cmp(d+"g3s/s1011_t0.bin",d+"g3s/s1011_t1.bin")
cmp(d+"g3s/s3012_t3.bin",d+"g3s/s3013_t3.bin"); cmp(d+"g3/s3004_t0.bin",d+"val3/s3005_t0.bin"); cmp(d+"g3a/s1013_t2.bin",d+"g3a/s1014_t2.bin")
