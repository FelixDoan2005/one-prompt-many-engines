#!/bin/bash
# after.sh NAME BASE|none : builds the engine for a trained net, checks inference, queues a match
cd "<REPO>"
N=$1; B=$2
[ "$B" = none ] && exit
./work/build_net.sh $N $N > work/nets/$N.build 2>&1
./work/bin/$N.nettest.exe work/nets/$N.sample.bin work/nets/$N.sample.f32 2>&1 | tail -2 > work/nets/$N.nettest
echo "$(date -u +%H:%M:%S) $N: $(tail -1 work/nets/$N.log) | $(cat work/nets/$N.nettest | tr '\n' ' ')" >> work/nets.log
f=work/qp/2_$(date +%s%N); echo "./work/match.sh ${N}_vs_$(basename $B .exe) work/bin/$N.exe $B --nodes 10000 --pairs ${PAIRS:-600} --concurrency 8 --cpus 8-15 --report 10000" > $f.tmp; mv $f.tmp $f.job
