#!/bin/bash
# Builds integrity_tool from the source. It needs only g++ and gcc.
#   build_tool.sh <out>      plain, for this system
#   CXX=x86_64-w64-mingw32-g++-posix CC=x86_64-w64-mingw32-gcc-posix build_tool.sh <out.exe>    for Windows (bench on the PC itself)
set -e
out=$1
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../src
t=$(mktemp -d)
CC=${CC:-gcc}
CXX=${CXX:-g++}
# the GCC run-time libraries static, so the tool runs on another PC. Apple clang has no such option (and no libgcc).
STATIC="-static-libgcc -static-libstdc++"
[ "$(uname -s)" = Darwin ] && STATIC=
$CC -O2 -c "$src/thirdparty/monocypher/monocypher.c" -o "$t/m.o"
$CC -O2 -I"$src/thirdparty/monocypher" -c "$src/thirdparty/monocypher/optional/monocypher-ed25519.c" -o "$t/e.o"
$CXX -O2 -std=c++17 $STATIC -I"$src/tron" -isystem "$src/thirdparty/monocypher" -isystem "$src/thirdparty/monocypher/optional" \
  "$here/integrity_tool.cpp" "$src/tron/gIntegrityImage.cpp" "$src/tron/gIntegrityProtocol.cpp" "$t/m.o" "$t/e.o" -o "$out"
rm -rf "$t"
