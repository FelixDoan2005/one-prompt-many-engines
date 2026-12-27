"""copies.py EXE N : static evaluation of N positions by the AVX2 and the portable copy"""
import subprocess, os, sys, re, collections
exe=os.path.abspath(sys.argv[1]); n=int(sys.argv[2]); F=[l.split(";")[0].strip() for f in ("work/book_nat.epd","work/book_adv.epd","work/book_final.epd") for l in open(f)][:]
step=max(1,len(F)//n); F=F[::step][:n]; F=[f if len(f.split())>=6 else " ".join(f.split()[:4])+" 0 1" for f in F]
def run(env):
    s="".join(f"position fen {f}\neval\n" for f in F)+"quit\n"; o=subprocess.run([exe],input=s,capture_output=True,text=True,env={**os.environ,**env}).stdout
    return [int(x) for x in re.findall(r"static evaluation (-?\d+)",o)]
a=run({}); b=run({"LARK_CPU":"0"}); d=collections.Counter(x-y for x,y in zip(a,b)); print(len(a),len(b),"positions, difference counts",dict(d))
