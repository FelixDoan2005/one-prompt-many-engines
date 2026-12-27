import subprocess,sys,re
import os; exe,nodes=os.path.abspath(sys.argv[1]),sys.argv[2]
F={"KBP wrong corner":"k7/8/8/8/P7/8/1K1B4/8 w - - 0 1","KBP wrong near":"8/1k6/8/P7/8/2K5/3B4/8 w - - 0 1","KBPP wrong":"1k6/8/8/P7/P7/2K5/3B4/8 w - - 0 1","KP rook pawn":"k7/8/8/8/P7/1K6/8/8 w - - 0 1","KPP rook pawns":"k7/8/P7/8/P7/1K6/8/8 w - - 0 1","KBP right (won)":"k7/8/8/8/P7/8/1K2B3/8 w - - 0 1","KBP wrong, king out (won)":"8/8/8/P7/8/1K6/3B4/6k1 w - - 0 1","KP won":"4k3/8/4K3/4P3/8/8/8/8 w - - 0 1","KNP rook pawn a7 draw":"k7/8/P7/8/1K6/3N4/8/8 w - - 0 1"}
p=subprocess.Popen([exe],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
def go(f):
    p.stdin.write(f"ucinewgame\nposition fen {f}\ngo nodes {nodes}\n"); p.stdin.flush(); s=None
    while True:
        l=p.stdout.readline()
        if " score " in l: s=re.search(r"score (\w+ -?\d+)",l)[1]; d=re.search(r"depth (\d+)",l)[1]
        if l.startswith("bestmove"): return s,d,l.split()[1]
for n,f in F.items(): print(f"{n:28s}",*go(f))
p.stdin.write("quit\n"); p.stdin.flush()
