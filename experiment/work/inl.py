"""inl.py : attributes the last profile to source lines of nnue.h, movepick.h, search.h through the inline stack"""
import subprocess, collections, re
h=[l.split() for l in open("work/hist.txt")]
addr=[a for _,a in h]; n=[int(x) for x,_ in h]
p=subprocess.run(["addr2line","-i","-a","-e","work/bin/sampler.exe"],input="\n".join(addr),capture_output=True,text=True).stdout.splitlines()
blocks=[]; cur=None
for l in p:
    if l.startswith("0x"): cur=[]; blocks.append(cur)
    else: cur.append(l.replace("\\","/").split("/")[-1].split(" ")[0])
tot=sum(n); c=collections.Counter(); byfile=collections.Counter()
for k,b in zip(n,blocks):
    seen=set()
    for f in b:
        if f.split(":")[0] in ("nnue.h","movepick.h","position.h","search.h","tt.h","history.h","movegen.h","attacks.h","bitboard.h"):
            c[f]+=0; 
    first=next((f for f in b if f.startswith("nnue.h:")),None)
    if first: c[first]+=k
    for name in set(f.split(":")[0] for f in b): byfile[name]+=k
def rng(a,b): return 100*sum(v for f,v in c.items() if f.startswith("nnue.h") and f.split(":")[1].isdigit() and a<=int(f.split(":")[1])<=b)/tot
src=open("work/snap/src/nnue.h",encoding="utf-8").read().split("\n")
def line(t,start=0): return next(i+1 for i,l in enumerate(src) if i>=start and t in l)
marks=[("count_attacks",line("inline void count_attacks(const Position& p"),line("struct CountLayer")),("apply",line("static void apply"),line("void refresh(")),("refresh",line("void refresh("),line("void update(")),("update",line("void update("),line("static int output(")),
("pack",line("const __m256i lo = _mm256_setzero_si256()"),line("static_assert(L2 % 8 == 0")),("first dense",line("static_assert(L2 % 8 == 0"),line("const __m256 zero = _mm256_setzero_ps()")),("activation",line("const __m256 zero = _mm256_setzero_ps()"),line("constexpr int S = L3 / 8")),
("second dense",line("constexpr int S = L3 / 8"),line("if constexpr (EXTRAS > 0) {",line("constexpr int S = L3 / 8"))),("extras",line("if constexpr (EXTRAS > 0) {",line("constexpr int S = L3 / 8")),line("__m256 total = zero")),("last",line("__m256 total = zero"),line("const float out = w.b3[bucket] + ((g")),("evaluate",line("int evaluate(const Position* stack, int ply)"),len(src))]
for m,a,b in marks: print(f"{m:14s} lines {a}-{b}: {rng(a,b-1):5.1f}%")
print("inclusive by file:", ", ".join(f"{k} {100*v/tot:.1f}%" for k,v in byfile.most_common(16)))
