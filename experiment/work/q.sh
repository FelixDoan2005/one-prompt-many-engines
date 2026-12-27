#!/bin/bash
# q.sh PRIORITY NAME BASE|none TRAIN_ARGS... : queues a training on the current set with the deep-label validation set, then a build and a match against BASE
cd "<REPO>"
P=$1; N=$2; B=$3; shift 3
f=work/qg/${P}_$(date +%s%N)
echo "timeout 3000 ./work/venv/Scripts/python.exe ${TRAINER:-tools/train.py} --out work/nets/$N --data ${DATA:-work/data/u work/data/g4} --valid work/data/vdeep --arch deep --wdl 0.12 --lr 0.002 --l1 768 --extras 2 $* > work/nets/$N.log 2>&1
bash work/after.sh $N $B &" > $f.tmp; mv $f.tmp $f.job
