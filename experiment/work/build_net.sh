#!/bin/bash
# build_net.sh NETNAME OUTEXE [extra flags]  -> builds dev engine, net test and generator from work/snap with that net
set -e
cd "<REPO>"
R="<REPO>"
N=$1; OUT=$2; shift 2
F=(-std=c++20 -O3 -march=native -mtune=skylake -DLARK_PEXT -DNDEBUG -static "-DLARK_NET_CONFIG=\"$R/work/nets/$N.h\"" "-DLARK_NET_FILE=\"work/nets/$N.nnue\"" "$@")
g++ "${F[@]}" -c work/snap/src/net_data.cpp -o work/bin/$OUT.net.o
g++ "${F[@]}" work/snap/work/main_dev.cpp work/bin/$OUT.net.o -o work/bin/$OUT.exe &
g++ "${F[@]}" work/snap/tests/test_net.cpp work/bin/$OUT.net.o -o work/bin/$OUT.nettest.exe &
g++ "${F[@]}" work/snap/tools/datagen.cpp work/bin/$OUT.net.o -o work/bin/$OUT.datagen.exe &
wait
ls -la work/nets/$N.nnue work/bin/$OUT.exe
