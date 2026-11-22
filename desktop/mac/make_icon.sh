#!/bin/bash
# The app icon from desktop/icons: an .icns through iconutil. The largest source is 128x128, so 256 and 512 are scaled up.
#   make_icon.sh <desktop/icons> <out.icns>
set -e
src=$1; out=$2
set_=$(mktemp -d)/retrocycles.iconset
mkdir -p "$set_"
put() { # size, file name
  sips -z "$1" "$1" "$src/128x128/armagetronad.png" --out "$set_/$2" > /dev/null
}
retina() { # size: the name of its double density file
  echo "icon_${1}x${1}@2x.png"
}
cp "$src/16x16/armagetronad.png" "$set_/icon_16x16.png"
cp "$src/32x32/armagetronad.png" "$set_/$(retina 16)"
cp "$src/32x32/armagetronad.png" "$set_/icon_32x32.png"
cp "$src/64x64/armagetronad.png" "$set_/$(retina 32)"
cp "$src/128x128/armagetronad.png" "$set_/icon_128x128.png"
put 256 "$(retina 128)"
put 256 icon_256x256.png
put 512 "$(retina 256)"
put 512 icon_512x512.png
iconutil -c icns -o "$out" "$set_"
rm -rf "$(dirname "$set_")"
