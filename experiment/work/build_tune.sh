#!/bin/bash
# build_tune.sh NET OUT : freezes the current source in work/tune_OUT and builds it with every parameter exposed
cd "<REPO>"
R="<REPO>"
D=work/tune_$2; rm -rf $D; mkdir -p $D/work; cp -r src $D/; cp work/main_dev.cpp $D/work/
g++ -std=c++20 -O3 -march=native -mtune=skylake -DLARK_PEXT -DNDEBUG -DLARK_TUNE -static "-DLARK_NET_CONFIG=\"$R/work/nets/$1.h\"" "-DLARK_NET_FILE=\"work/nets/$1.nnue\"" $D/work/main_dev.cpp $D/src/net_data.cpp -o work/bin/$2.exe
