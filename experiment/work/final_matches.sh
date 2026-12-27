#!/bin/bash
# final_matches.sh : preselected final matches of release/larkspur.exe on 20 physical cores, fresh natural openings, real clocks
cd "<REPO>"
CP=0,2,4,6,8,10,12,14,16-27; mkdir -p matches
M="./work/bin/arena.exe match --a release/larkspur.exe --book matches/openings.epd --hash 32 --concurrency 20 --cpus $CP --report 40 --no-adjudication"
run() { n=$1; shift; rm -f matches/$n.pgn; echo "$(date -u +%H:%M:%S) $M $* --pgn matches/$n.pgn" > matches/$n.txt; timeout 900 $M "$@" --pgn matches/$n.pgn >> matches/$n.txt 2>&1; echo "$(date -u +%H:%M:%S) end" >> matches/$n.txt; echo "$n: $(grep FINAL matches/$n.txt) $(grep lowest matches/$n.txt)"; }
for j in "$@"; do case $j in
  base) run final_vs_baseline_5s --b work/baseline/baseline.exe --tc 5000+50 --pairs 100 --seed 9201;;
  prev) run final_vs_avg2_5s --b work/saved/avg2/larkspur.exe --tc 5000+50 --pairs 200 --seed 9202;;
  long) run final_vs_avg2_30s --b work/saved/avg2/larkspur.exe --tc 30000+300 --pairs 20 --seed 9203;;
esac; done
