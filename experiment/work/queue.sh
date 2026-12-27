#!/bin/bash
# queue.sh BASE LOG ARENA_ARGS -- names...  : plays each variant against BASE, one after another
cd "<REPO>"
BASE=$1; LOG=$2; ARGS=$3; shift 4
for v in "$@"; do
  r=$(./work/bin/arena.exe match --a work/bin/var_$v.exe --b $BASE --book work/book_dev.epd $ARGS 2>&1 | grep -E "FINAL|FAULT" | sort | uniq -c | sort -rn | head -3)
  echo "$(date -u +%H:%M:%S) $v: $r" >> $LOG
done
echo done >> $LOG
