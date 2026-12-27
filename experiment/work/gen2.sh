#!/bin/bash
# gen2.sh EXE SECONDS SEED OUT_P NODES_P OUT_E NODES_E : one pinned process per core type
cd "<REPO>"
[ "$5" != 0 ] && ./work/bin/$1.exe play --out $4 --threads 16 --seconds $2 --nodes $5 --seed $3 --hash 1 --cpus 0-15 > work/gen_$3_P.log 2>&1 &
[ "$7" != 0 ] && ./work/bin/$1.exe play --out $6 --threads 12 --seconds $2 --nodes $7 --seed $(($3+1)) --hash 1 --cpus 16-27 > work/gen_$3_E.log 2>&1 &
wait
