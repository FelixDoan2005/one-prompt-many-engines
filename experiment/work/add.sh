#!/bin/bash
# add.sh QUEUE PRIORITY COMMAND : queues a command (priority 1 runs before 5)
cd "<REPO>"
mkdir -p work/$1; f=work/$1/$2_$(date +%s%N); echo "$3" > $f.tmp && mv $f.tmp $f.job
