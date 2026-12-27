#!/bin/bash
# final_build.sh : clean build of the tree itself in build/, as documented in README.md, then installs the result as the release file
cd "<REPO>"
rm -rf build
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release > work/final_cmake.log 2>&1 && cmake --build build --target larkspur tests tests_plain test_net > work/final_buildlog.log 2>&1 || { echo FAILED; tail -5 work/final_buildlog.log; exit 1; }
echo "warnings: $(grep -c warning work/final_buildlog.log)"
sha256sum build/larkspur.exe release/larkspur.exe nets/larkspur.nnue
for i in 0 auto; do echo "copy $i: $(if [ $i = 0 ]; then LARK_CPU=0 ./build/larkspur.exe bench 12 | tail -1; else ./build/larkspur.exe bench 12 | tail -1; fi)"; done
