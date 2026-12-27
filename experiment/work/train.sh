#!/bin/bash
# train.sh NAME BASE_EXE|none -- TRAIN_ARGS... : trains NAME, builds and checks it, then queues a match against BASE_EXE
cd "<REPO>"
N=$1; B=$2; shift 3
timeout 10800 ./work/venv/Scripts/python.exe tools/train.py --out work/nets/$N "$@" > work/nets/$N.log 2>&1
./work/build_net.sh $N $N > work/nets/$N.build 2>&1
./work/bin/$N.nettest.exe work/nets/$N.sample.bin work/nets/$N.sample.f32 2>&1 | tail -2 > work/nets/$N.nettest
echo "$(date -u +%H:%M:%S) $N: $(tail -1 work/nets/$N.log) | $(cat work/nets/$N.nettest | tr '\n' ' ')" >> work/nets.log
[ "$B" != none ] && ./work/add.sh qp 2 "./work/match.sh $N work/bin/$N.exe $B ${MATCH:---nodes 10000 --pairs 450} --concurrency 8 --cpus 0-7 --report 10000"
