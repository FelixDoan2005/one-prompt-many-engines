import numpy as np,glob,sys
r=np.concatenate([np.fromfile(f,dtype=np.uint8).reshape(-1,32) for f in glob.glob(sys.argv[1]+'/*.bin')])
a=r[:,31]==1; sc=r[:,24:26].copy().view('<i2')[:,0].astype(int)
print(len(r),'aside share',a.mean(),'mean |score| game',np.abs(sc[~a]).mean(),'aside',np.abs(sc[a]).mean(),'mean score game',sc[~a].mean(),'aside',sc[a].mean(), 'median aside', np.median(sc[a]))
