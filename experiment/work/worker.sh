#!/bin/bash
# worker.sh QUEUE : runs queued jobs one at a time, lowest name first, until QUEUE/stop exists or the deadline is near
cd "<REPO>"
Q=work/$1; mkdir -p $Q/done; rm -f $Q/stop
while [ ! -e $Q/stop ] && [ $(date +%s) -lt 1798329600 ]; do
  j=$(ls $Q/*.job 2>/dev/null | head -1)
  if [ -z "$j" ]; then sleep 1; continue; fi
  b=$(basename "$j"); mv "$j" $Q/$b.running
  bash $Q/$b.running > $Q/done/$b.log 2>&1
  mv $Q/$b.running $Q/done/$b
done
