#!/bin/bash
# checks.sh EXE BUILD_DIR LOG_DIR : public and own checks on one executable, on CPUs 8-15
cd "<REPO>"
E=$1; B=$2; L=$3; mkdir -p $L; run() { timeout 540 python work/pin.py ${MASK:-FF00} "${@:2}" > $L/$1.log 2>&1; echo "exit $?" >> $L/$1.log; }
B=$(cygpath -w $B); run tests "$B\tests.exe" & run plain "$B\tests_plain.exe" & run net "$B\test_net.exe" & run lab1 python engine_lab.py check $E --deep --positions 500 &
run lab2 python engine_lab.py check $E --deep --positions 500 --seed 17011 & run search python search_checks.py $E & wait
run uci python tests/uci_checks.py $E
for t in tests plain net lab1 lab2 search uci; do echo "$t: $(tail -2 $L/$t.log | tr '\n' ' ' | cut -c1-230)"; done
