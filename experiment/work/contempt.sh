#!/bin/bash
cd "<REPO>"
A=work/bin/ft10s_cand.exe; W=work/saved/v2a/larkspur.exe
./work/match.sh contempt15_vs_0 $A $A --opt-a "Contempt=15" --nodes 10000 --pairs 500 --concurrency 12 --cpus 16-27 --report 10000 --no-adjudication --seed 71
./work/match.sh contempt15_vs_v2a $A $W --opt-a "Contempt=15" --nodes 10000 --pairs 400 --concurrency 12 --cpus 16-27 --report 10000 --no-adjudication --seed 72
./work/match.sh contempt0_vs_v2a $A $W --nodes 10000 --pairs 400 --concurrency 12 --cpus 16-27 --report 10000 --no-adjudication --seed 72
