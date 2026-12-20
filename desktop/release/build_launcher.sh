#!/bin/bash
# Builds the launcher (desktop/launcher/launcher.c). Run from the repository root.
#   build_launcher.sh win   <out.exe>   in aa-win: no console window, the game's icon, nothing but the C runtime
#   build_launcher.sh linux <out>       in aa-sdl3
#   build_launcher.sh macos <out>       on a Mac (macOS 11 and newer; arm64, or Intel with ARCH=x86_64); desktop/mac/sign_mac.sh signs it
set -e
kind=$1; out=$2
src=desktop/launcher/launcher.c
state="src/tron/gDesktopUpdateState.c src/tron/gDesktopUpdateDisk.c src/tron/gDesktopLink.c"
flags="-Os -std=gnu11 -Wall -Wextra -Isrc/tron"
case "$kind" in
win)
  tmp=$(mktemp -d)
  # windres reads the icon relative to the rc file
  sed 's/\r$//' desktop/launcher/launcher.rc > "$tmp/launcher.rc"
  cp tron.ico "$tmp/tron.ico"
  x86_64-w64-mingw32-windres "$tmp/launcher.rc" -O coff -o "$tmp/launcher.res"
  # hardening as for the game (desktop/win/build_client_win.sh): libssp static, so the launcher still needs no DLL of ours
  x86_64-w64-mingw32-gcc $flags -fstack-protector-strong -D_FORTIFY_SOURCE=2 -municode -mwindows -s \
    -Wl,--dynamicbase,--nxcompat,--high-entropy-va -o "$out" "$src" $state "$tmp/launcher.res" \
    "$(x86_64-w64-mingw32-gcc -print-file-name=libssp.a)"
  rm -rf "$tmp"
  ;;
linux)
  gcc $flags -s -o "$out" "$src" $state
  ;;
macos)
  clang $flags -arch "${ARCH:-arm64}" -mmacosx-version-min=11.0 -framework CoreFoundation -framework Security -o "$out" "$src" $state
  strip -x "$out"
  ;;
*)
  echo "usage: $0 win|linux|macos <out>" >&2; exit 2 ;;
esac
ls -la "$out"
