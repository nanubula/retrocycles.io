#!/bin/bash
# Builds the macOS client on a Mac: the same configure path as Linux and Windows (--enable-sdl3 --enable-gles),
# then the game's own bundle for both packages. Run from the repository root of a clean checkout (it builds what git archive gives).
#
#   build_client_mac.sh <deps> <dist> [page folder]
#
# <deps>: build_deps_mac.sh's prefix. Out: <dist>/armagetronad/Retrocycles.app and <dist>/armagetronad-classic/Retrocycles.app (the
# game folders that make_package.py stage turns into app/), <dist>/build (the build folder: src/unit_tests). Signed ad hoc, so that
# they run; sign_mac.sh signs them again for a release.
# RELEASE: the release number for Info.plist (default 0). UPDATE_KEYS_FILE, CHALLENGE_KEYS_FILE, BUILD_L2_INC, BUILD_SHUFFLE_SEED: see
# desktop/release/build_client_linux.sh. TEST_BUILD=1: AA_DESKTOP_TEST_BUILD (the page is inspectable and prints its errors on stdout).
# DEDICATED=<folder>: also builds the dedicated server into <folder> (for the tests). CC and CXX may name ccache.
# ARCH: arm64 (default) or x86_64 for Intel Macs, with <deps> built for the same ARCH.
set -e
D=$(cd "${1:?deps}" && pwd)
mkdir -p "${2:?dist}"
OUT=$(cd "$2" && pwd)
PAGE=${3:-}
[ -n "$PAGE" ] && PAGE=$(cd "$PAGE" && pwd)
J=${JOBS:-4}
RELEASE=${RELEASE:-0}
TEST_BUILD=${TEST_BUILD:-0}
ARCH=${ARCH:-arm64}
export MACOSX_DEPLOYMENT_TARGET=11.0
W=$OUT/work
rm -rf "$W" && mkdir -p "$W/s"
git -c core.autocrlf=false archive --format=tar HEAD | tar -C "$W/s" -xf -
cd "$W/s"
python3 desktop/release/embed_keys.py "${UPDATE_KEYS_FILE:-desktop/release/update-keys.txt}" src/tron/gDesktopUpdateKeys.inc
python3 desktop/release/embed_integrity_keys.py "${CHALLENGE_KEYS_FILE:-desktop/release/challenge-keys.txt}" src/tron/gIntegrityKeys.inc
if [ -n "$BUILD_L2_INC" ] && [ -f "$BUILD_L2_INC" ]; then cp "$BUILD_L2_INC" src/tron/gIntegrityReleaseKey.inc; fi
# the shuffle of client integrity (desktop/release/shuffle.py), as in the Windows and Linux builds
if [ -n "$BUILD_SHUFFLE_SEED" ] && [ -f "$BUILD_SHUFFLE_SEED" ]; then python3 desktop/release/shuffle.py inc "$BUILD_SHUFFLE_SEED" src/tron/gIntegrityShuffle.inc; fi
sh bootstrap.sh > "$W/bootstrap.log" 2>&1 || { tail -30 "$W/bootstrap.log"; exit 1; }

# -ffp-contract=off: on arm64 clang fuses the grid's a*b-c*d area and orientation tests into one fused multiply-add,
# which can flip the sign of a result near zero; the faces come out flipped and a cycle jumps across the grid. Found and
# fixed by Tom11w in his fork of Armagetron Advanced (https://gitlab.com/Tom11w/armagetronad, branch macos0.2.9.3.0, GPL-2.0)
FLAGS="-O2 -g1 -arch $ARCH -ffp-contract=off -mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET"
TEST_FLAGS=''; [ "$TEST_BUILD" = 1 ] && TEST_FLAGS='-DAA_DESKTOP_TEST_BUILD'
configure() { # folder, options...
  local b=$1; shift
  rm -rf "$b" && mkdir -p "$b" && cd "$b"
  PKG_CONFIG_PATH="$D/lib/pkgconfig" "$W/s/configure" --prefix=/ --disable-sysinstall --disable-useradd --disable-etc --disable-desktop \
    --disable-uninstall --disable-games --disable-master "$@" CPPFLAGS="$TEST_FLAGS" CFLAGS="$FLAGS" CXXFLAGS="$FLAGS" OBJCFLAGS="$FLAGS" \
    LDFLAGS="-arch $ARCH -Wl,-rpath,@executable_path/../Frameworks -Wl,-rpath,$D/lib" LIBS="-lz" > configure.log 2>&1 || { tail -40 configure.log; grep -n "error" config.log | tail -20; exit 1; }
}

# --- the client ---
configure "$OUT/build" --enable-sdl3 --enable-gles --enable-music --enable-freetype
# -k: every error of a build in one go (a run on a Mac runner is dear), the server's too
errors() { grep -E "error:|Error [0-9]|undefined|ld: " make.log | sort -u | head -80; tail -5 make.log; }
broken=0
make -k -j$J > make.log 2>&1 || { errors; broken=1; }
if [ "$broken" = 0 ]; then
  rm -rf "$W/dest" && make install DESTDIR="$W/dest" > install.log 2>&1 || { tail -20 install.log; exit 1; }
fi
if [ "$TEST_BUILD" = 1 ]; then echo "TEST BUILD: the page is inspectable. Do not release it."; fi

if [ -n "$DEDICATED" ]; then
  configure "$OUT/build-server" --enable-dedicated --disable-tests
  make -k -j$J > make.log 2>&1 || { echo "the dedicated server:"; errors; exit 1; }
  rm -rf "$DEDICATED" && make install DESTDIR="$DEDICATED" > install.log 2>&1 || { tail -20 install.log; exit 1; }
fi
[ "$broken" = 0 ] || exit 1

# --- the bundles ---
exe=$(find "$W/dest" -type f -path "*bin/armagetronad*" ! -name "*.sh" | head -1)
data=$(dirname "$(find "$W/dest" -type d -name textures | head -1)")
conf=$(dirname "$(find "$W/dest" -type f -name settings.cfg | head -1)")
bundle() { # folder, name, classic 0|1
  local A="$1/Retrocycles.app/Contents"
  rm -rf "$1" && mkdir -p "$A/MacOS" "$A/Frameworks" "$A/Resources"
  cp "$exe" "$A/MacOS/armagetronad"
  strip -x "$A/MacOS/armagetronad"
  # no build folder in a player's search path
  install_name_tool -delete_rpath "$D/lib" "$A/MacOS/armagetronad" 2>/dev/null || true
  # every @rpath library the game names, from the dependency prefix
  for lib in $(otool -L "$A/MacOS/armagetronad" | awk '/@rpath\//{print $1}' | sed 's|@rpath/||'); do
    cp -L "$D/lib/$lib" "$A/Frameworks/$lib"
  done
  cp "$D/angle/libEGL.dylib" "$D/angle/libGLESv2.dylib" "$A/Frameworks/"
  cp "$D/angle/LICENSE-ANGLE.txt" "$A/Resources/"
  cp -R "$data" "$A/Resources/data"
  # the source tree's notes for its developers (AGENTS.md beside the resources) are no game data
  find "$A/Resources/data" -name AGENTS.md -delete
  cp -R "$conf" "$A/Resources/config"
  # the browser's key template: a first start with the page includes it (gBrowserDesktop.cpp)
  cp "$W/s/web/wasm/browser_keys.cfg" "$A/Resources/config/browser_keys.cfg"
  cp "$W/s/desktop/desktop.cfg" "$A/Resources/config/desktop.cfg"
  if [ -n "$PAGE" ] && [ -f "$PAGE/index.html" ]; then rm -rf "$A/Resources/data/page"; cp -R "$PAGE" "$A/Resources/data/page"; fi
  [ "$3" = 1 ] && cp "$W/s/desktop/classic/classic.cfg" "$A/Resources/config/classic.cfg"
  sed -e "s|@NAME@|$2|g" -e "s|@EXECUTABLE@|armagetronad|g" -e "s|@IDENTIFIER@|io.retrocycles.desktop.game|g" -e "s|@VERSION@|$(bash "$W/s/desktop/release/version.sh" name $(( RELEASE / 100 * 100 )))|g" -e "s|@BUILD@|$RELEASE|g" \
    "$W/s/desktop/mac/Info.plist.in" > "$A/Info.plist"
  cp "$W/retrocycles.icns" "$A/Resources/retrocycles.icns"
  # the updater keeps no links (make_package.py): the bundle has plain files only
  if [ -n "$(find "$1" -type l)" ]; then echo "links in the bundle:"; find "$1" -type l; exit 1; fi
  bash "$W/s/desktop/mac/sign_mac.sh" "$1/Retrocycles.app"
}
bash "$W/s/desktop/mac/make_icon.sh" "$W/s/desktop/icons" "$W/retrocycles.icns"
bundle "$OUT/armagetronad" "Retrocycles" 0
bundle "$OUT/armagetronad-classic" "Retrocycles" 1
# the game before strip -x, for desktop/release/symbolize.sh: a CI artifact of the release, never in a package. Its LC_UUID is the
# build id of the crash reports (src/tron/gCrashCapture.cpp).
rm -rf "$OUT/symbols" && mkdir -p "$OUT/symbols" && cp "$exe" "$OUT/symbols/armagetronad"
echo "the game needs:"; otool -L "$OUT/armagetronad/Retrocycles.app/Contents/MacOS/armagetronad" | tail -n +2 | awk '{print $1}' | tr '\n' ' '; echo
du -sh "$OUT/armagetronad/Retrocycles.app"
