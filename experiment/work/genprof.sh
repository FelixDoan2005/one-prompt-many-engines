#!/bin/bash
# prof.sh NET [depth]
cd "<REPO>"
g++ -std=c++20 -O3 -g -march=native -mtune=skylake -DLARK_PEXT -DNDEBUG -static -Wl,--disable-dynamicbase -DLARK_NET_CONFIG="\"../work/nets/$1.h\"" -DLARK_NET_FILE="\"work/nets/$1.nnue\"" work/gensampler.cpp src/net_data.cpp -lwinmm -o work/bin/gensampler.exe 2>&1 | grep error
./work/bin/gensampler.exe ${2:-300}
sort work/rips.txt | uniq -c | sort -rn | awk '{print $1, $2}' > work/hist.txt
awk '{print $2}' work/hist.txt | addr2line -f -C -e work/bin/gensampler.exe > work/lines.txt
python - <<'PY'
import collections
h=[l.split() for l in open("work/hist.txt")]
L=[l.rstrip("\n") for l in open("work/lines.txt")]
fn=collections.Counter(); ln=collections.Counter(); tot=0
for i,(n,a) in enumerate(h):
    n=int(n); f=L[2*i]; s=L[2*i+1].replace("\\","/").split("/")[-1].split(" ")[0]
    fn[f.split("(")[0][-60:]]+=n; ln[s]+=n; tot+=n
print("by innermost function"); 
for k,v in fn.most_common(28): print(f"{100*v/tot:5.1f}% {k}")
print("by line")
for k,v in ln.most_common(45): print(f"{100*v/tot:5.1f}% {k}", end="  |  ")
print()
PY
