#!/bin/bash
# match.sh LABEL A B ARGS... : plays a match and appends its result to work/matches.log
cd "<REPO>"
L=$1; A=$2; B=$3; shift 3
timeout 3600 ./work/bin/arena.exe match --a $A --b $B --book ${BOOK:-work/book_nat.epd} "$@" > work/m/$L.log 2>&1
echo "$(date -u +%H:%M:%S) $L: $(grep FINAL work/m/$L.log | sed 's/FINAL games//') $(grep -c FAULT work/m/$L.log) $(grep lowest work/m/$L.log)" >> work/matches.log
