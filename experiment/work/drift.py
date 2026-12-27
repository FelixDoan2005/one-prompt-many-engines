"""drift.py LOG... : mean of the last half of the reports against the values in src/params.h, in tuning steps"""
import re,sys
info={m[0]:list(map(int,m[1:])) for m in re.findall(r"X\((\w+), (-?\d+), (-?\d+), (-?\d+), (\d+)\)",open("src/params.h").read())}
S=[]
for f in sys.argv[1:]:
    rows=[{k:float(v) for k,v in re.findall(r"(\w+)=(-?[\d.]+)",l)} for l in open(f) if l.startswith("pair ")]
    h=rows[-max(1,len(rows)//2):]; S.append({k:sum(r[k] for r in h)/len(h) for k in rows[-1]}); print(f,len(rows),"reports, mean of last",len(h))
new=["gain_mult","gain_base","gain_max","lmr_worse","lmr_window","bonus_parent_cap","corr_cont4","quiet_fade","lmr_victim","lmr_extend","pv_keep","pv_inherit","qs_moves"]
print("new terms:"); [print(f"  {k}: default {info[k][0]} ->",[round(s[k],1) for s in S if k in s]) for k in new]
st=lambda k:max(0.6,(info[k][2]-info[k][1])/10)
d=sorted(((abs(sum((s[k]-info[k][0])/st(k) for s in S)/len(S)),k) for k in S[0]),reverse=True)
print("largest moves:", "  ".join(f"{k}:{info[k][0]}->{'/'.join(str(round(s[k],1)) for s in S)}" for a,k in d[:30] if k not in new))
if len(S)==2:
    import statistics as t
    a=[(S[0][k]-info[k][0])/st(k) for k in S[0]]; b=[(S[1][k]-info[k][0])/st(k) for k in S[0]]
    print("rms move",round(t.pstdev(a),3),round(t.pstdev(b),3),"rms difference",round(t.pstdev([x-y for x,y in zip(a,b)]),3))
