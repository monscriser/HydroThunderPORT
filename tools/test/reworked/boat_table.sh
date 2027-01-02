#!/usr/bin/env bash
# boat_table.sh <Base.apf> <Pack01.apf or -> <SDK source tree> <clang++> <new work folder>: builds the reader and prints the table.
set -eu
base=$1 dlc=$2 sdk=$3 clang=$4 work=$5
t=$(cd "$(dirname "$0")" && pwd); mkdir "$work"; cd "$work"
I="-I$t/../../../app/src -I$sdk/include -I$sdk/thirdparty/stb -I$sdk/thirdparty/imgui -I$sdk/thirdparty/spdlog/include -I$sdk/thirdparty/fmt/include -I$sdk/thirdparty/tomlplusplus/include -I$sdk/thirdparty/libmspack/libmspack/mspack"
cxx="$clang --target=x86_64-linux-gnu -O1 -DSPDLOG_HEADER_ONLY -DFMT_HEADER_ONLY $I"
$cxx -x c -c "$sdk/thirdparty/libmspack/libmspack/mspack/lzxd.c" -o lzxd.o
$cxx -std=c++23 -c "$t/lzx_decompress.cpp" -o lzx.o &
$cxx -std=c++23 -c "$t/boat_table.cpp" -o table.o & wait
$cxx table.o lzx.o lzxd.o -o boat_table -ldl -lpthread
./boat_table "$base" "$dlc"
