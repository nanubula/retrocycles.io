#!/bin/bash
# Records the code image of a built package for the servers. The server hashes each challenge's ranges of this file.
#
#   record_image.sh <executable> <N> <system> <out folder>     system: windows-x64 or linux-x64
#
# Out: desktop.N-<system>.image, and desktop.N-<system>.image.txt with the hash and the size for the platform's release list.
# The image holds code and read-only data, which are public anyway, and no key. Run this after Authenticode: signing does not change the image, and
# the file then is the same one that players get.
# The Classic package has the same executable, so one image serves both.
set -e
exe=$1; n=$2; system=$3; out=$4
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out"
tool=$(mktemp)
tr -d '\r' < "$here/../integrity/build_tool.sh" | sed "s#^here=.*#here=$here/../integrity#" > "$tool.sh"
bash "$tool.sh" "$tool"
line=$("$tool" image "$exe" "$out/desktop.$n-$system.image")
rm -f "$tool" "$tool.sh"
set -- $line
if [ "$1" != "$system" ]; then
  echo "the executable is $1, not $system" >&2
  exit 1
fi
echo "$system $2 $3" > "$out/desktop.$n-$system.image.txt"
echo "image of desktop.$n $system: $2 bytes, hash $3"
