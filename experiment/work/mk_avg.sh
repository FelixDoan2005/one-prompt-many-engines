#!/bin/bash
# mk_avg.sh LOG LAST NET OUT : tuning build with the mean of the last reports as defaults (source copy in work/var/OUT)
cd "<REPO>"
R="<REPO>"
V=work/var/$4; rm -rf $V; mkdir -p $V/work; cp -r src $V/; cp work/main_dev.cpp $V/work/
python - "$1" "$2" "$V/src/params.h" <<'PY'
import re,sys
log,last,path=sys.argv[1],int(sys.argv[2]),sys.argv[3]
rows=[{k:float(v) for k,v in re.findall(r"(\w+)=(-?[\d.]+)",l)} for l in open(log) if l.startswith("pair ")]
mean={k:sum(r[k] for r in rows[-last:])/min(last,len(rows)) for k in rows[-1]}
s=open(path,encoding="utf-8").read(); n=0
def sub(m):
    global n
    if m.group(1) not in mean: return m.group(0)
    n+=1; return f"X({m.group(1)}, {round(mean[m.group(1)])}, {m.group(3)}, {m.group(4)}, {m.group(5)})"
s=re.sub(r"X\((\w+), (-?\d+), (-?\d+), (-?\d+), (\d+)\)",sub,s); open(path,"w",encoding="utf-8",newline="\n").write(s); print(len(rows),"reports,",n,"values set")
PY
g++ -std=c++20 -O3 -march=native -mtune=skylake -DLARK_PEXT -DNDEBUG -DLARK_TUNE -static "-DLARK_NET_CONFIG=\"$R/work/nets/$3.h\"" "-DLARK_NET_FILE=\"work/nets/$3.nnue\"" $V/work/main_dev.cpp src/net_data.cpp -o work/bin/$4.exe
