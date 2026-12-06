#!/bin/bash
# Builds the Linux client's WebKitGTK 4.1 page helper, retrocycles-page-host, into the game folders build_client_linux.sh made
# in aa-sdl3-focal (Ubuntu 20.04, whose WebKitGTK is 4.0: that build has only retrocycles-page-host-4.0). Runs in the aa-sdl3
# image (Ubuntu 22.04, WebKitGTK 4.1). desktop-release.yml runs it after build_client_linux.sh.
#
# In:  /src.tar (git archive of the source)
# Out: retrocycles-page-host in /dist/armagetronad and /dist/armagetronad-classic
set -e
pkg-config --exists webkit2gtk-4.1 || { echo "this image has no WebKitGTK 4.1 headers"; exit 1; }
rm -rf /tmp/ph && mkdir -p /tmp/ph
tar -C /tmp/ph -xf /src.tar src/tron desktop/linux/page-host
find /tmp/ph -type f -exec sed -i 's/\r$//' {} +
bash /tmp/ph/desktop/linux/page-host/build.sh /tmp/ph /tmp/ph/retrocycles-page-host 4.1
for game in /dist/armagetronad /dist/armagetronad-classic; do
  [ -d "$game" ] || { echo "no game folder $game"; exit 1; }
  cp /tmp/ph/retrocycles-page-host "$game/retrocycles-page-host"
done
echo "retrocycles-page-host needs:"; objdump -p /tmp/ph/retrocycles-page-host | awk '/NEEDED/ {print $2}' | tr '\n' ' '; echo
