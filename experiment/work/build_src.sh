#!/bin/bash
# build_src.sh NET OUT : development build of the current source
cd "<REPO>"
R="<REPO>"
g++ -std=c++20 -O3 -Wall -Wextra -march=native -mtune=skylake -DLARK_PEXT -DNDEBUG -static "-DLARK_NET_CONFIG=\"$R/work/nets/$1.h\"" "-DLARK_NET_FILE=\"work/nets/$1.nnue\"" work/main_dev.cpp src/net_data.cpp -o work/bin/$2.exe
