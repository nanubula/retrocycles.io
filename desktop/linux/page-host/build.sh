#!/bin/bash
# Builds retrocycles-page-host, the Linux client's page helper, against the WebKitGTK and GTK 3 headers of the build image:
# 4.1 (libsoup 3; aa-sdl3 on Ubuntu 22.04, libwebkit2gtk-4.1-dev) or 4.0 (libsoup 2; aa-sdl3-focal on Ubuntu 20.04,
# libwebkit2gtk-4.0-dev), from the same source. Nothing of WebKit ships: each player's distro has its own.
#
#   build.sh <source root> <out file> [4.1|4.0]
set -e
src=${1:?usage: build.sh <source root> <out file> [4.1|4.0]}
out=${2:?usage: build.sh <source root> <out file> [4.1|4.0]}
api=${3:-4.1}
case "$api" in 4.1|4.0) ;; *) echo "build.sh: WebKitGTK $api? 4.1 or 4.0" >&2; exit 2 ;; esac
g++ -std=c++17 -O2 -Wl,--as-needed -Wall -Wno-deprecated-declarations -I"$src/src/tron" \
  -o "$out" "$src/desktop/linux/page-host/page_host.cpp" "$src/src/tron/gPageHostLinuxWire.cpp" \
  $(pkg-config --cflags --libs webkit2gtk-$api gtk+-3.0) -lpthread
strip "$out"
