#!/bin/bash
# train_match.sh NAME BASE_EXE ARENA_ARGS -- TRAIN_ARGS... : train NAME, build it, play it against BASE_EXE (or none)
cd "<REPO>"
N=$1; B=$2; ARGS=$3; shift 4
timeout 7200 ./work/venv/Scripts/python.exe tools/train.py --out work/nets/$N "$@" > work/nets/$N.log 2>&1
./work/build_net.sh $N $N > work/nets/$N.build 2>&1
./work/bin/$N.nettest.exe work/nets/$N.sample.bin work/nets/$N.sample.f32 2>&1 | tail -2 > work/nets/$N.nettest
[ "$B" != none ] && timeout 900 ./work/bin/arena.exe match --a work/bin/$N.exe --b $B --book work/book_dev.epd $ARGS > work/m_$N.log 2>&1
echo "$(date -u +%H:%M:%S) $N: $(tail -1 work/nets/$N.log) | $(cat work/nets/$N.nettest | tr '\n' ' ') | $(grep FINAL work/m_$N.log 2>/dev/null)" >> work/nets.log
