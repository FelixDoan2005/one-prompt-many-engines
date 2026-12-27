#!/bin/bash
# final_checks.sh : every check on release/larkspur.exe itself, with the test programs of the clean build in build/
cd "<REPO>"
rm -rf work/final_log; mkdir -p work/final_log matches; H=$(sha256sum release/larkspur.exe | cut -c1-64)
MASK=5555 ./work/checks.sh release/larkspur.exe build work/final_log > work/final_log/summary.txt 2>&1
python work/elsewhere.py release/larkspur.exe > work/final_log/elsewhere.log 2>&1
i=1; while [ -e matches/smoke-0$i.pgn ]; do i=$((i+1)); done
timeout 300 python work/pin.py FF python engine_lab.py match release/larkspur.exe work/baseline/baseline.exe --pairs 6 --base-ms 2000 --inc-ms 20 --out matches/smoke-0$i.pgn > work/final_log/smoke.log 2>&1
[ "$H" = "$(sha256sum release/larkspur.exe | cut -c1-64)" ] && echo "file unchanged $H" >> work/final_log/summary.txt
cat work/final_log/summary.txt work/final_log/elsewhere.log; tail -4 work/final_log/smoke.log; echo DONE
