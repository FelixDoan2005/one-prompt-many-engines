#!/bin/bash
SRC="<REPO>"
rm -rf ~/lark && mkdir -p ~/lark && cd ~/lark && cp -r "$SRC"/src "$SRC"/nets "$SRC"/tests "$SRC"/tools "$SRC"/CMakeLists.txt .
(cmake -S . -B san -DLARK_SANITIZE=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo > san.txt 2>&1; cmake --build san --target larkspur tests test_net -j 12 >> san.txt 2>&1; echo "san build $?") &
(CXX=clang++ cmake -S . -B clang > clang.txt 2>&1; cmake --build clang --target larkspur -j 6 >> clang.txt 2>&1; echo "clang build $?") &
(cmake -S . -B gcc > gcc.txt 2>&1; cmake --build gcc --target larkspur -j 6 >> gcc.txt 2>&1; echo "gcc build $?") &
wait
grep -hE "warning|error" san.txt clang.txt gcc.txt | sort | uniq -c | head -20
(./gcc/larkspur bench 12 | tail -1) & (./clang/larkspur bench 12 | tail -1) &
(timeout 80 ./san/larkspur bench 7 2>&1 | tail -3) & (timeout 80 ./san/tests quick 2>&1 | tail -14) & (timeout 80 ./san/test_net 2>&1 | tail -3) &
wait
