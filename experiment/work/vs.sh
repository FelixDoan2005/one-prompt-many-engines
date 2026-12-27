#!/bin/bash
# vs.sh A B GAMEPAIRS SEED [NODES] : match of two builds in work/bin at fixed nodes on CPUs 14-27
cd "<REPO>"
timeout 1500 ./work/match.sh $1_vs_$2${6} work/bin/$1.exe work/bin/$2.exe --nodes ${5:-10000} --pairs $3 --concurrency 14 --cpus 14-27 --report 400 --seed $4 > /dev/null 2>&1
