#!/bin/bash
# robust.sh : the released file against itself in awkward conditions; only faults matter
cd "<REPO>"; R=release/larkspur.exe; B=work/book_final_nat.epd; A=./work/bin/arena.exe
(timeout 600 $A match --a $R --b $R --book $B --hash 32 --tc 5000+50 --pairs 60 --concurrency 24 --cpus 16-27 --no-adjudication --seed 9101 --report 1000 --pgn matches/robust_overload.pgn > work/m/robust_overload.log 2>&1) &
(LARK_CPU=0 timeout 600 $A match --a $R --b $R --book $B --hash 32 --tc 5000+50 --pairs 20 --concurrency 8 --cpus 0,2,4,6,8,10,12,14 --no-adjudication --seed 9102 --report 1000 --pgn matches/robust_portable.pgn > work/m/robust_portable.log 2>&1
 timeout 600 $A match --a $R --b $R --book $B --hash 32 --tc 1000+10 --pairs 100 --concurrency 8 --cpus 0,2,4,6,8,10,12,14 --no-adjudication --seed 9103 --report 1000 --pgn matches/robust_1s.pgn > work/m/robust_1s.log 2>&1) &
wait
for n in overload portable 1s; do echo "$n: $(grep FINAL work/m/robust_$n.log) $(grep lowest work/m/robust_$n.log) faults listed $(grep -c FAULT work/m/robust_$n.log)"; done; echo DONE
