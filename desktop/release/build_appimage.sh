#!/bin/bash
# Makes an AppImage from a staged Linux package, in the aa-sdl3 image. appimagetool itself comes from its release page.
#
#   build_appimage.sh <stage>/Retrocycles <out.AppImage> <classic 0|1>
#
# An AppImage is read only, so it does not run the game in place. Its AppRun copies app/ to a folder of its own the first time, and from then on
# that folder is an install like any other: the same launcher, updates and rollback. A newer AppImage replaces an older copy; an older
# one uses the newer copy that already updated itself.
set -e
stage=$1; out=$2; classic=$3
tool=${APPIMAGETOOL:-/tmp/appimagetool}
# the tool and the runtime it puts in front of every AppImage, each one release with its sha256 (the release page shows it)
runtime=/tmp/appimage-runtime-20251108
if [ ! -x "$tool" ]; then
  wget -q -O "$tool" https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage
  echo "ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0  $tool" | sha256sum -c --quiet - || { rm -f "$tool"; exit 1; }
  chmod +x "$tool"
fi
if [ ! -f "$runtime" ]; then
  wget -q -O "$runtime" https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
  echo "2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d  $runtime" | sha256sum -c --quiet - || { rm -f "$runtime"; exit 1; }
fi
dir=$(mktemp -d)/Retrocycles.AppDir
mkdir -p "$dir/usr/share/retrocycles"
cp -a "$stage/app" "$dir/usr/share/retrocycles/app"
cp "$(dirname "$0")/AppRun" "$dir/AppRun"
sed -i 's/\r$//' "$dir/AppRun"
chmod +x "$dir/AppRun"
if [ "$classic" = 1 ]; then name="Retrocycles Classic"; id=retrocycles-classic; else name="Retrocycles"; id=retrocycles; fi
sed -i "s/@ID@/$id/" "$dir/AppRun"
cp desktop/icons/128x128/armagetronad.png "$dir/$id.png"
# MimeType: retrocycles:// links (src/tron/gDesktopLink.h), for a desktop that integrates the AppImage's entry; %u is the link
printf '[Desktop Entry]\nType=Application\nName=%s\nExec=AppRun %%u\nIcon=%s\nCategories=Game;ArcadeGame;\nMimeType=x-scheme-handler/retrocycles;\n' "$name" "$id" > "$dir/$id.desktop"
ARCH=x86_64 "$tool" --appimage-extract-and-run --no-appstream --runtime-file "$runtime" "$dir" "$out"
ls -la "$out"
