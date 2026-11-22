#!/bin/bash
# The release key of client integrity (L2). It runs in the release workflow before the source is built.
#
#   l2_release_key.sh <N> <folder>
#
# In:  DESKTOP_L2_RELEASE_KEY, the secret: 32 bytes in base64url. Each release gets its own key, derived from the secret, so that the Windows and the
#      Linux job agree without sharing a file, and a release can be built again.
# Out: <folder>/gIntegrityReleaseKey.inc for the build (BUILD_L2_INC of the client build scripts), and <folder>/public.txt with the public key.
#
# No secret: this logs a line and writes nothing. The build is then the same as a build from source, and cannot join an attested room.
# It is a key and not code. There are no secret build settings: everything else about a release comes from the public source.
# The script never prints the seed.
set -e
n=$1
folder=$2
here=$(cd "$(dirname "$0")" && pwd)
if [ -z "$DESKTOP_L2_RELEASE_KEY" ]; then
  echo "L2 RELEASE KEY SKIPPED: no DESKTOP_L2_RELEASE_KEY secret. This build has no release key, and attested rooms refuse it."
  exit 0
fi
case "$n" in
  ''|*[!0-9]*) echo "usage: $0 <N> <folder>" >&2; exit 2 ;;
esac
mkdir -p "$folder"
tool=$(mktemp)
tr -d '\r' < "$here/../integrity/build_tool.sh" > "$tool.sh"
# the script finds the source from its own place, so give it that place
( cd "$here/../integrity" && sed "s#^here=.*#here=$here/../integrity#" "$tool.sh" > "$tool.2.sh" && bash "$tool.2.sh" "$tool" )
seed=$(mktemp)
chmod 600 "$seed"
"$tool" derive "desktop.$n" > "$seed"
"$tool" inc "desktop.$n" "$seed" "$folder/gIntegrityReleaseKey.inc"
"$tool" public "$seed" > "$folder/public.txt"
rm -f "$seed" "$tool" "$tool.sh" "$tool.2.sh"
echo "L2 release key of desktop.$n ready. Public key: $(cat "$folder/public.txt")"
