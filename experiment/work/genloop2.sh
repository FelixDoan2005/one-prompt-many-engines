#!/bin/bash
# genloop.sh P|E : endless self-play in short segments. Each segment rereads work/gen_P.cfg or gen_E.cfg: "EXE OUTDIR NODES SECONDS SEED THREADS HASH"
cd "<REPO>"
K=$1; [ $K = P ] && CPUS=8-15 || CPUS=16-27
while [ ! -e work/gen_$K.stop ] && [ $(date +%s) -lt 1798329600 ]; do
  if [ ! -s work/gen_$K.cfg ]; then sleep 1; continue; fi
  read EXE OUT NODES SECS SEED THREADS HASH MORE < work/gen_$K.cfg
  sed -i "s/^\([^ ]* [^ ]* [^ ]* [^ ]*\) $SEED /\1 $((SEED+1)) /" work/gen_$K.cfg
  timeout $((SECS+120)) ./work/bin/$EXE.exe play --out $OUT --threads $THREADS --seconds $SECS --nodes $NODES --seed $SEED --hash $HASH --cpus $CPUS $MORE > work/gen_${SEED}_$K.log 2>&1
  echo "$(date -u +%H:%M:%S) $K seed $SEED $EXE $NODES: $(tail -1 work/gen_${SEED}_$K.log)" >> work/gen.log
done
