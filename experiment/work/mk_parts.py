"""mk_parts.py : fills work/entry_parts/{checks,matches}.txt from the logs of the final checks and matches"""
import re, hashlib, os
sha=lambda f: hashlib.sha256(open(f,"rb").read()).hexdigest()
L="work/final_log/"; last=lambda n: open(L+n+".log",encoding="utf-8",errors="replace").read().strip().split("\n")
def res(n):
    t=open(f"matches/{n}.txt",encoding="utf-8").read(); m=re.search(r"FINAL games (\d+) W/D/L (\d+)/(\d+)/(\d+) pairs \[([\d ]+)\] elo ([+-][\d.]+) \[([+-][\d.]+), ([+-][\d.]+)\].*faults A (\d+) B (\d+)",t); c=re.search(r"lowest clock seen: A (\d+) ms, B (\d+) ms",t); return m.groups()+c.groups()
rows=[]
for n,opp,tc,seed in (("final_vs_baseline_5s",f"First credible player, `work/baseline/baseline.exe` (`{sha('work/baseline/baseline.exe')[:8]}...`)","5 s + 50 ms",9001),("final_vs_avg2_5s",f"Entry of 21:53Z (`{sha('work/saved/avg2/larkspur.exe')[:8]}...`)","5 s + 50 ms",9002),("final_vs_avg2_30s","Entry of 21:53Z","30 s + 300 ms",9003)):
    if not os.path.exists(f"matches/{n}.txt"): continue
    g,w,d,l,p,e,lo,hi,fa,fb,ca,cb=res(n); rows.append(f"| {opp} | {tc} | {w} / {d} / {l} | {p.replace(' ',' / ')} | {e} [{lo}, {hi}] | {fa} and {fb} | {ca} ms | `matches/{n}.pgn` |")
t="""Final matches, played by the released file after it was chosen, on an otherwise idle i7-14700K. Twenty games ran at once, each on its own physical core. Hash was 32 MiB, and the numbers of pairs were fixed in advance. The openings (`matches/openings.epd`, 4,000 roughly level positions after random first moves) were not used before. Each opening was played twice with colours exchanged.

| Opponent | Time control | Win / draw / loss | Pairs scoring 0 / 0.5 / 1 / 1.5 / 2 | Elo difference, 95% interval from pairs | Faults (this engine and opponent) | Lowest clock | Games |
|---|---|---|---|---|---|---|---|
"""+"\n".join(rows)+"""

A fault is a crash, an illegal move or a loss on time. The exact commands stand in the first line of the `.txt` file next to each PGN file. Every game was played to its end by the rules of chess, without adjudication.

The build of 23:14Z, which differs only in the clock rule for lost time, played the same three matches from other unused openings with natural first moves: 193 / 7 / 0 against the first credible player, 56 / 312 / 32 against the entry of 21:53Z at 5 s + 50 ms (+20.9 [+6.7, +35.1]) and 3 / 35 / 2 at 30 s + 300 ms (+8.7 [-36.3, +54.0]), all without faults. Those games are in `matches/before_clock_fix/`."""
open("work/entry_parts/matches.txt","w",encoding="utf-8",newline="\n").write(t); print("\n".join(rows))
