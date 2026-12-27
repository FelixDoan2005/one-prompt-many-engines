#!/bin/bash
# cand.sh NET : clean CMake build of the current source with NET in work/cand/build, then every check on that exact file
cd "<REPO>"
N=$1; C=${C:-work/cand}; rm -rf $C; mkdir -p $C/nets $C/log
cp -r src tools tests CMakeLists.txt $C/; rm -rf $C/tools/__pycache__
cp work/nets/$N.nnue $C/nets/larkspur.nnue; cp work/nets/$N.h $C/nets/config.h
cmake -S $C -B $C/build -G Ninja -DCMAKE_BUILD_TYPE=Release > $C/log/cmake.log 2>&1 && cmake --build $C/build --target larkspur tests tests_plain test_net -j 12 > $C/log/build.log 2>&1 || { echo "BUILD FAILED"; tail -5 $C/log/build.log; exit 1; }
grep -c warning $C/log/build.log
E=$C/build/larkspur.exe; sha256sum $E $C/nets/larkspur.nnue
for i in 0 1; do echo "copy LARK_CPU=${i/1/auto}: $( [ $i = 0 ] && LARK_CPU=0 ./$E bench 12 | tail -1 || ./$E bench 12 | tail -1)"; done
