#!/bin/bash
# Builds retrocycles-page-host, the Linux client's page helper, against the WebKitGTK 4.1 and GTK 3
# headers of the build image (Ubuntu 22.04, libwebkit2gtk-4.1-dev). Nothing of WebKit ships: each player's distro has its own.
#
#   build.sh <source root> <out file>
set -e
src=${1:?usage: build.sh <source root> <out file>}
out=${2:?usage: build.sh <source root> <out file>}
g++ -std=c++17 -O2 -Wl,--as-needed -Wall -Wno-deprecated-declarations -I"$src/src/tron" \
  -o "$out" "$src/desktop/linux/page-host/page_host.cpp" "$src/src/tron/gPageHostLinuxWire.cpp" \
  $(pkg-config --cflags --libs webkit2gtk-4.1 gtk+-3.0) -lpthread
strip "$out"
