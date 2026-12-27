#!/bin/bash
# adv.sh LABEL OPT_A OPT_B PAIRS SEED [NODES] [CPUS] [EXE_A] [EXE_B]: matches from advantageous endings without adjudication
cd "<REPO>"
C=${7:-22-27}; N=$(python -c "a,b=map(int,'$C'.split('-')); print(b-a+1)")
timeout 900 ./work/bin/arena3.exe match --a ${8:-work/bin/r50.exe} --b ${9:-${8:-work/bin/r50.exe}} --opt-a "$2" --opt-b "$3" --book work/book_adv.epd --nodes ${6:-5000} --hash 16 --pairs $4 --seed $5 --concurrency $N --cpus $C --no-adjudication --report 200 > work/m/$1.log 2>&1
echo "$(date -u +%H:%M:%S) $1: $(grep FINAL work/m/$1.log | sed 's/FINAL games//') $(grep endings work/m/$1.log)" >> work/matches.log
