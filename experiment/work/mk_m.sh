#!/bin/bash
# links equal amounts of 300-node and 100-node data into work/data/m_300 and m_100
cd "<REPO>"
python - <<'PY'
import os,glob
def put(files,folder,want):
    os.makedirs(folder,exist_ok=True); n=0
    for f in files:
        k=os.path.getsize(f)//32
        if n+k>want*1.005 or k<20000: continue
        t=folder+'/'+os.path.basename(f)
        if not os.path.exists(t): os.link(f,t)
        n+=k
    print(folder,n)
a=[f for s in (1022,1025,1026,1027,1028,3021,3022,3023) for f in sorted(glob.glob(f'work/data/g5/s{s}_*.bin'))]
b=[f for s in (1023,1024,1029,5002,5003) for f in sorted(glob.glob(f'work/data/g5f/s{s}_*.bin'))]
want=min(sum(os.path.getsize(f)//32 for f in a),sum(os.path.getsize(f)//32 for f in b),46_000_000)
put(a,'work/data/m_300',want); put(b,'work/data/m_100',want)
PY
