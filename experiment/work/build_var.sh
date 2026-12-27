#!/bin/bash
# build_var.sh NET OUT FILE SED : development build of the current source with one edit
cd "<REPO>"
R="<REPO>"
V=work/var/$2; rm -rf $V; mkdir -p $V/work; cp -r src $V/; cp work/main_dev.cpp $V/work/; sed -i "$4" $V/src/$3; diff -rq src $V/src
g++ -std=c++20 -O3 -march=native -mtune=skylake -DLARK_PEXT -DNDEBUG $EXTRA -static "-DLARK_NET_CONFIG=\"$R/work/nets/$1.h\"" "-DLARK_NET_FILE=\"work/nets/$1.nnue\"" $V/work/main_dev.cpp $V/src/net_data.cpp -o work/bin/$2.exe 2>&1 | grep error
