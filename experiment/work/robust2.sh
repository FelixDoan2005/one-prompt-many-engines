#!/bin/bash
# robust2.sh : the final file against itself, full load and very short clocks; only faults matter
cd "<REPO>"; R=release/larkspur.exe; B=matches/openings.epd; A=./work/bin/arena.exe
timeout 300 $A match --a $R --b $R --book $B --hash 32 --tc 5000+50 --pairs 84 --concurrency 28 --no-adjudication --seed 9301 --report 1000 --pgn matches/robust_full.pgn > work/m/robust_full.log 2>&1
(timeout 300 $A match --a $R --b $R --book $B --hash 32 --tc 1000+10 --pairs 100 --concurrency 12 --cpus 16-27 --no-adjudication --seed 9302 --report 1000 --pgn matches/robust_1s.pgn > work/m/robust_1s.log 2>&1) &
(LARK_CPU=0 timeout 300 $A match --a $R --b $R --book $B --hash 32 --tc 5000+50 --pairs 16 --concurrency 8 --cpus 0,2,4,6,8,10,12,14 --no-adjudication --seed 9303 --report 1000 --pgn matches/robust_portable.pgn > work/m/robust_portable.log 2>&1) &
wait
for n in full portable 1s; do echo "$n: $(grep FINAL work/m/robust_$n.log) $(grep lowest work/m/robust_$n.log) faults listed $(grep -c FAULT work/m/robust_$n.log)"; done; echo DONE
