#!/bin/bash
# gen.sh EXE OUTDIR SECONDS NODES SEED : one pinned process per core type
cd "<REPO>"
./work/bin/$1.exe play --out $2 --threads 16 --seconds $3 --nodes $4 --seed $5 --hash 4 --cpus 0-15 > work/gen_$5_P.log 2>&1 &
./work/bin/$1.exe play --out $2 --threads 12 --seconds $3 --nodes $4 --seed $(($5+1)) --hash 4 --cpus 16-27 > work/gen_$5_E.log 2>&1 &
wait
