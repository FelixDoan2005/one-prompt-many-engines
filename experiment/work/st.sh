#!/bin/bash
# st.sh : compact status of every running job
cd "<REPO>"
n=$(date +%s); echo "== $(date -u +%H:%M:%S) elapsed $(( (n-1798294929)/3600 )):$(printf %02d $(( (n-1798294929)%3600/60 ))) remaining $(( (1798330929-n)/60 )) min"
for K in P E; do f=$(ls -t work/gen_*_$K.log 2>/dev/null | head -1); [ -n "$f" ] && echo "gen $K $(basename $f): $(tail -n 1 $f | cut -c1-110)"; done
for d in work/data/g*; do echo -n "$(basename $d) $(du -sb $d | awk '{printf "%.1fM", $1/32e6}')  "; done; echo
for q in qg qp; do for j in work/$q/*.running; do [ -e "$j" ] && echo "$q: $(cut -c1-130 $j)"; done; echo "$q waiting: $(ls work/$q/*.job 2>/dev/null | wc -l)"; done
f=$(ls -t work/nets/*.log | head -1); echo "train $(basename $f .log): $(tail -n 1 $f)"
echo "nets:"; tail -n ${1:-3} work/nets.log | cut -c1-100
echo "matches:"; tail -n ${1:-3} work/matches.log
for f in $(ls -t work/spsa*.log 2>/dev/null | head -1); do echo "$(basename $f): $(tail -n 1 $f | cut -c1-24)"; done
