#!/bin/bash
# The macOS packages of one release, on a Mac. Run from the repository root.
#
#   package_mac.sh <dist> <launcher> <N> <out>
#
# <dist>: build_client_mac.sh's output. <launcher>: desktop/release/build_launcher.sh macos. ARCH: arm64 (default) or x86_64, as the build:
# the packages macos-arm64 and macos-arm64-classic, or macos-x64 and macos-x64-classic (a download of its own for Intel Macs). For each:
#   retrocycles-<version>-<id>.zip and .json   the update package: Retrocycles/app/ as the updater unpacks it (make_package.py)
#   retrocycles-<version>-<id>.dmg             what a player downloads: "Retrocycles.app" and a link to
#                                              /Applications. That app is the launcher, with this release in Contents/Resources/app.
#                                              Both packages have the same app name and bundle id: one replaces the other.
# Signing: sign_mac.sh (ad hoc without MAC_SIGN_IDENTITY). Notarization: notarize_mac.sh, only with its secrets (NOTARY_*), else it logs
# NOTARIZATION SKIPPED. The update package is made from the signed app/ before the outer app exists, so its hashes are the signed bytes.
set -e
dist=$1; launcher=$2; n=$3; out=$4
here=$(cd "$(dirname "$0")" && pwd)
v=$(bash "$here/../release/version.sh" name "$n")
mkdir -p "$out"
out=$(cd "$out" && pwd)
pack() { # package id, game folder, app name, bundle id
  local id=$1 game=$2 name=$3 bid=$4 base="$out/retrocycles-$v-$1"
  rm -rf "$base"
  python3 "$here/../release/make_package.py" stage --game "$game" --launcher "$launcher" --id "$id" --release "$n" --out "$base"
  local app="$base/Retrocycles/app"
  bash "$here/sign_mac.sh" "$app/Retrocycles.app"
  bash "$here/sign_mac.sh" "$app/launcher"
  python3 "$here/../release/make_package.py" pack --stage "$base"

  # the app the player starts
  local disk="$base-disk" outer
  rm -rf "$disk" && mkdir -p "$disk"
  outer="$disk/$name.app/Contents"
  mkdir -p "$outer/MacOS" "$outer/Resources"
  cp "$app/launcher" "$outer/MacOS/$name"
  chmod 755 "$outer/MacOS/$name"
  sed -e "s|@NAME@|$name|g" -e "s|@EXECUTABLE@|$name|g" -e "s|@IDENTIFIER@|$bid|g" -e "s|@VERSION@|$(bash "$here/../release/version.sh" name $(( n / 100 * 100 )))|g" -e "s|@BUILD@|$n|g" "$here/Info.plist.in" > "$outer/Info.plist"
  cp "$app/Retrocycles.app/Contents/Resources/retrocycles.icns" "$outer/Resources/"
  ditto "$app" "$outer/Resources/app"
  bash "$here/sign_mac.sh" "$disk/$name.app"
  bash "$here/notarize_mac.sh" "$disk/$name.app"
  ln -s /Applications "$disk/Applications"
  rm -f "$base.dmg"
  # hdiutil can fail for a moment ("Resource busy") on build machines: try again, and print its error
  local try
  for try in 1 2 3 4 5; do
    if hdiutil create -volname "$name" -srcfolder "$disk" -fs HFS+ -format UDZO -ov "$base.dmg"; then break; fi
    [ "$try" = 5 ] && { echo "hdiutil create failed 5 times" >&2; exit 1; }
    echo "hdiutil create failed (try $try), trying again in 10 s" >&2
    rm -f "$base.dmg"
    sleep 10
  done

  if [ -n "$MAC_SIGN_IDENTITY" ]; then codesign --force --sign "$MAC_SIGN_IDENTITY" --timestamp "$base.dmg"; fi
  rm -rf "$base" "$disk"
}
case "${ARCH:-arm64}" in
  arm64) system=macos-arm64 ;;
  x86_64) system=macos-x64 ;;
  *) echo "ARCH: arm64 or x86_64" >&2; exit 2 ;;
esac
# the executables must be of that ARCH: an Intel package with arm64 inside would install and never start
for exe in "$dist/armagetronad/Retrocycles.app/Contents/MacOS/armagetronad" "$launcher"; do
  [ "$(lipo -archs "$exe")" = "${ARCH:-arm64}" ] || { echo "$exe is $(lipo -archs "$exe"), not ${ARCH:-arm64}" >&2; exit 1; }
done
pack $system "$dist/armagetronad" "Retrocycles" io.retrocycles.desktop
pack $system-classic "$dist/armagetronad-classic" "Retrocycles" io.retrocycles.desktop
ls -la "$out"
