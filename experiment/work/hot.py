"""hot.py [N] [SRC] : hottest source lines of the last profile, attributed to the innermost frame in our own files"""
import subprocess, collections, sys
N=int(sys.argv[1]) if len(sys.argv)>1 else 60; SRC=sys.argv[2] if len(sys.argv)>2 else "work/cand/src"
own=("nnue.h","movepick.h","position.h","search.h","tt.h","history.h","movegen.h","attacks.h","bitboard.h","common.h","simd.h","endings.h")
h=[l.split() for l in open("work/hist.txt")]; addr=[a for _,a in h]; n=[int(x) for x,_ in h]
p=subprocess.run(["addr2line","-i","-a","-e","work/bin/sampler.exe"],input="\n".join(addr),capture_output=True,text=True).stdout.splitlines()
blocks=[]; cur=None
for l in p:
    if l.startswith("0x"): cur=[]; blocks.append(cur)
    else: cur.append(l.replace("\\","/").split("/")[-1].split(" ")[0])
tot=sum(n); c=collections.Counter(); caller=collections.defaultdict(collections.Counter)
for k,b in zip(n,blocks):
    f=[x for x in b if x.split(":")[0] in own]
    if not f: c["?"]+=k; continue
    c[f[0]]+=k
    if len(f)>1: caller[f[0]][f[1]]+=k
src={}
def text(ref):
    f,l=ref.split(":")
    if f not in src:
        try: src[f]=open(f"{SRC}/{f}",encoding="utf-8").read().split("\n")
        except OSError: src[f]=[]
    return src[f][int(l)-1].strip()[:105] if l.isdigit() and int(l)<=len(src[f]) else ""
for r,k in c.most_common(N): print(f"{100*k/tot:5.2f}% {r:18s} {text(r) if ':' in r else ''}   <- {', '.join(x+' '+format(100*v/tot,'.1f') for x,v in caller[r].most_common(2))}")
