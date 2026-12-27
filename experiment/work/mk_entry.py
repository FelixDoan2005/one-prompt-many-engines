"""mk_entry.py : writes ENTRY.md from work/entry_template.md, the parts below and work/entry_parts/{checks,matches,selected,elapsed,bench}.txt"""
import hashlib, os
P="work/entry_parts/"; rd=lambda n: open(P+n+".txt",encoding="utf-8").read().strip(); sha=lambda f: hashlib.sha256(open(f,"rb").read()).hexdigest()
STEPS="""| Step | Elo | Games |
|---|---|---|
| Training scores mapped to expected result with scale 200 instead of 400 | +31.0 [+12.0, +50.1] | 900 |
| Deeper network and more data (v2a) | +67.6 [+49.2, +86.5] | 900 |
| 134 attack statistics as extra network inputs (v3w) | +95.3 [+79.1, +111.8] | 1200 |
| First joint tuning of the search constants | +97.3 [+86.5, +108.4] | 2000 |
| Wider last layer and 231M positions (v4) | +60.5 [+45.1, +76.2] | 1200 |
| Longer training without the shallowest labels (v5a) | +30.5 [+16.3, +44.8] | 1200 |
| Short fine-tuning on the newest, better searched positions (ft7) | +23.5 [+9.5, +37.5] | 1200 |
| Tuning rounds 4 and 5, 300 ms + 3 ms counted in nodes | +20.5 [+10.9, +30.1] | 1800 |
| Tuning round 8, same clock | +18.0 [+5.9, +30.1] | 1200 |
| Two more networks trained on all 355M positions, averaged with earlier ones (avg5) | +14.5 [+4.8, +24.2] | 2400 |
| Tuning rounds 9 to 11, same clock | +22.6 [+12.7, +32.6] | 1600 |

Late endgame fixes, measured at 5000 nodes per move: bishop and knight against king 20 of 20 won (2 before), queen against rook 16 of 16 (14 before), queen against king in 10 plies on average (23 before). The main cause was a score that shrank with the fifty-move counter and led the king back to earlier positions."""
REJECTED="""- Shallow training labels (100 nodes per move): -23.2 [-38.1, -8.4].
- A larger share of the game result in the training target, 0.6 instead of 0.3: -98.3 [-118.6, -78.6]. The final share is 0.12.
- Contempt 15 against equal opponents: -7.6 [-22.3, +7.0], and no gain against a build 370 Elo weaker. The option stays, with default 0.
- Fifty-move damping in steps of eight plies instead of every ply: -2.3 [-5.6, +1.1], 2000 games from unbalanced endings.
- A last tuning round (12): +3.9 [-6.0, +13.8], 1600 games. Not clearly better, so dropped as decided beforehand.
- Four king buckets and a 1024-wide network: no better loss for the extra cost. Networks taught by an average of earlier ones: no gain in fine-tuning.
- AVX-VNNI, profile-guided optimisation and splitting inputs by attacked state: no gain in speed or loss."""
WEAK="""- Only self-play was available. All comparisons are between versions of this engine, so strength against other engines is unknown.
- The tuning used about 90,000 nodes per move, while the 5 s + 50 ms control gives about 300,000. Constants may not be ideal for long time controls, and the 30 s + 300 ms control got only a short check.
- The final network (avg7) beat the one before it by only +4.3 [-7.4, +16.1] in 1600 games. The choice also rests on better agreement with search scores on held-out positions.
- When several programs compete for one CPU, moves can take longer than planned. The engine then keeps a larger reserve. @ROBUST@
- In very fast games it can still lose to a far weaker version. The build of 23:14Z, which differs only in the clock rule, lost one of 12 smoke games to the baseline at 2 s + 20 ms after a misjudged king march.
- The network can misjudge drawn fortresses. Before an exact rule was added it scored some dead-drawn endings (rook pawns with the wrong bishop) at up to +6.7 pawns. Similar cases may remain.
- The copy for processors without AVX2 passes the same tests but searches fewer nodes per second."""
t=open("work/entry_template.md",encoding="utf-8").read(); WEAK=WEAK.replace("@ROBUST@",rd("robust"))
R={"@EXE@":sha("release/larkspur.exe"),"@NET@":sha("nets/larkspur.nnue"),"@BENCH@":rd("bench"),"@GCC@":"14.2.0","@SELECTED@":rd("selected"),"@ELAPSED@":rd("elapsed"),"@EARLIER@":rd("earlier"),"@CHECKS@":rd("checks"),"@MATCHES@":rd("matches"),"@STEPS@":STEPS,"@REJECTED@":REJECTED,"@WEAK@":WEAK}
for k,v in R.items():
    assert k in t,k; t=t.replace(k,v)
assert "@" not in t.replace("@reviewer",""),[l for l in t.split("\n") if "@" in l]
open("ENTRY.md","w",encoding="utf-8",newline="\n").write(t); print("ENTRY.md",len(t),"characters")
