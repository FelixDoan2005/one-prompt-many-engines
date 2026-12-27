#!/bin/bash
# clockmatch.sh LABEL A B PAIRS SEED [CPUS] : match of two tuning builds with time counted in nodes, as in the tuner
cd "<REPO>"
C=${6:-8-15}; N=$(python -c "a,b=map(int,'$C'.split('-')); print(b-a+1)")
timeout 3600 ./work/bin/arena3.exe match --a $2 --b $3 --book work/book_nat.epd --tc ${TC:-300+3} --node-clock 3300 --opt-a "Move Overhead=0" --opt-b "Move Overhead=0" --hash 8 --pairs $4 --seed $5 --concurrency $N --cpus $C --report 200 > work/m/$1.log 2>&1
echo "$(date -u +%H:%M:%S) $1: $(grep FINAL work/m/$1.log | sed 's/FINAL games//') $(grep -c FAULT work/m/$1.log) $(grep lowest work/m/$1.log)" >> work/matches.log
