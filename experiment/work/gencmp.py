"""gencmp.py CPU SECONDS EXE... : generators sharing one core at the same time, so load is equal"""
import subprocess, sys, os, re, shutil
cpu, sec, exes = sys.argv[1], sys.argv[2], sys.argv[3:]
ps=[]
for i,e in enumerate(exes):
    ps.append(subprocess.Popen([os.path.abspath(e),"play","--out",f"work/data/tmpc{i}","--threads","1","--seconds",sec,"--nodes","300","--seed",str(4000+i),"--hash","1","--cpus",f"{cpu}-{cpu}"],stdout=subprocess.PIPE,text=True))
for i,p in enumerate(ps):
    o=p.communicate()[0]; n=int(re.findall(r"positions (\d+)",o)[-1]); print(os.path.basename(exes[i]),n,"positions",o.strip().splitlines()[-1][-30:])
    shutil.rmtree(f"work/data/tmpc{i}",ignore_errors=True)
