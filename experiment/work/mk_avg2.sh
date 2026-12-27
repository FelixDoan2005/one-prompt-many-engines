#!/bin/bash
# mk_avg2.sh NET OUT WEIGHT LOG1 LAST1 [WEIGHT LOG2 LAST2] : tuning build with a weighted mean of the last reports of one or two runs as defaults
cd "<REPO>"
R="<REPO>"
N=$1; O=$2; shift 2; V=work/var/$O; rm -rf $V; mkdir -p $V/work; cp -r src $V/; cp work/main_dev.cpp $V/work/
python - "$V/src/params.h" "$@" <<'PY'
import re,sys
path,a=sys.argv[1],sys.argv[2:]; mean={}; tw=sum(float(a[i]) for i in range(0,len(a),3))
for i in range(0,len(a),3):
    w,log,last=float(a[i])/tw,a[i+1],int(a[i+2])
    rows=[{k:float(v) for k,v in re.findall(r"(\w+)=(-?[\d.]+)",l)} for l in open(log) if l.startswith("pair ")][-last:]
    for k in rows[-1]: mean[k]=mean.get(k,0)+w*sum(r[k] for r in rows)/len(rows)
s=open(path,encoding="utf-8").read(); n=0
def sub(m):
    global n
    if m.group(1) not in mean: return m.group(0)
    n+=1; return f"X({m.group(1)}, {round(mean[m.group(1)])}, {m.group(3)}, {m.group(4)}, {m.group(5)})"
s=re.sub(r"X\((\w+), (-?\d+), (-?\d+), (-?\d+), (\d+)\)",sub,s); open(path,"w",encoding="utf-8",newline="\n").write(s); print(n,"values set")
PY
g++ -std=c++20 -O3 -march=native -mtune=skylake -DLARK_PEXT -DNDEBUG -DLARK_TUNE -static "-DLARK_NET_CONFIG=\"$R/work/nets/$N.h\"" "-DLARK_NET_FILE=\"work/nets/$N.nnue\"" $V/work/main_dev.cpp src/net_data.cpp -o work/bin/$O.exe
