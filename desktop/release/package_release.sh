#!/bin/bash
# Makes the packages of one system for one release, from the built game folders. Run from the repository root. The release workflow and the
# local tests both use this.
#
#   package_release.sh windows <dist> <launcher.exe> <N> <out>     in aa-win: portable zips, installers
#   package_release.sh linux   <dist> <launcher>     <N> <out>     in aa-sdl3: update zips, tarballs, AppImages
#
# <dist> holds armagetronad and armagetronad-classic (build_client_win.sh, build_client_linux.sh).
# Out: retrocycles-<version>-<id>.zip and .json for each package, retrocycles-<version>-<id>-setup.exe, -<id>.tar.gz, -<id>.AppImage.
# <version> is N as version.sh writes it.
# NO_APPIMAGE=1 skips the AppImage; NO_INSTALLER=1 the installer. Authenticode is the caller's: the exes in <dist> and the launcher are signed
# before this runs, because the zips and their hashes are made here, and the installers after it (desktop-release.yml).
set -e
system=$1; dist=$2; launcher=$3; n=$4; out=$5
here=$(dirname "$0")
v=$(bash "$here/version.sh" name "$n")
mkdir -p "$out"
pack() { # package id, game folder, classic 0|1
  local id=$1 game=$2 classic=$3 base="$out/retrocycles-$v-$1"
  rm -rf "$base"
  python3 "$here/make_package.py" stage --game "$game" --launcher "$launcher" --id "$id" --release "$n" --out "$base"
  if [ "$system" = windows ]; then
    python3 "$here/make_package.py" pack --stage "$base"
    if [ -z "$NO_INSTALLER" ]; then
      makensis -V2 -DSOURCE="$(cd "$base/Retrocycles" && pwd)" -DOUTFILE="$(cd "$out" && pwd)/retrocycles-$v-$id-setup.exe" -DCLASSIC="$classic" -DVERSION="$(bash "$here/version.sh" label "$n")" "$here/installer.nsi"
    fi
  else
    python3 "$here/make_package.py" pack --stage "$base" --tar
    if [ -z "$NO_APPIMAGE" ]; then
      tr -d '\r' < "$here/build_appimage.sh" > /tmp/build_appimage.sh
      (
        # the script looks for AppRun beside itself
        cp "$here/AppRun" /tmp/AppRun
        bash /tmp/build_appimage.sh "$base/Retrocycles" "$(cd "$out" && pwd)/retrocycles-$v-$id.AppImage" "$classic"
      )
    fi
  fi
  rm -rf "$base"
}
case "$system" in
windows)
  pack windows-x64 "$dist/armagetronad" 0
  pack windows-x64-classic "$dist/armagetronad-classic" 1
  ;;
linux)
  pack linux-x64 "$dist/armagetronad" 0
  pack linux-x64-classic "$dist/armagetronad-classic" 1
  ;;
*)
  echo "usage: $0 windows|linux <dist> <launcher> <N> <out>" >&2; exit 2 ;;
esac
ls -la "$out"
