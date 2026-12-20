#!/bin/bash
# Cross-builds the interactive native client (SDL2 or SDL3 + rGLES2, OpenGL ES 3) for 64-bit Windows with mingw-w64
# (posix threads) in the aa-win image. SDL=3 in the environment builds --enable-sdl3 (default SDL2).
#
# In:  /src.tar (git archive of the source) or /src (a source folder, read only)
# Out: /dist/armagetronad  (exe, DLLs, game data: a portable folder)
# UPDATE_KEYS_FILE: the update key list to embed, default desktop/release/update-keys.txt
# CHALLENGE_KEYS_FILE: the challenge key list to embed, default desktop/release/challenge-keys.txt
# BUILD_L2_INC: the release key file, from desktop/release/l2_release_key.sh; none: this build has no release key
# BUILD_SHUFFLE_SEED: the shuffle seed file of the release (desktop/release/shuffle.py seed); none: the identity, as a build from source
# SHUFFLE_LINK=1 (with BUILD_SHUFFLE_SEED): the members of the game's own libraries are linked in the order of the seed (off by default; the release workflow sets it)
# TEST_BUILD=1: a test build (AA_DESKTOP_TEST_BUILD): it reads WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS, for test runs. Never for a
#   release: a release build ignores the variable (it can open a debug port).
# Cache: /out/deps (zlib, libpng, libcurl, libxml2, FreeType static; SDL2/SDL3 + _image + _mixer mingw devel releases), so mount a volume at /out
set -e
export DEBIAN_FRONTEND=noninteractive
H=x86_64-w64-mingw32; D=/out/deps; J=${JOBS:-8}
SDL2_VER=2.32.10; SDL2_IMAGE_VER=2.8.12; SDL2_MIXER_VER=2.8.2
SDL3_VER=3.4.18; SDL3_IMAGE_VER=3.4.8; SDL3_MIXER_VER=3.2.4
ZLIB_VER=1.4; PNG_VER=1.6.59
# the sha256 of every download. A new version needs its new sum: take it from the project's own published sums where it has
# them (desktop/release/README.md, "Downloads"). libcurl and libxml2: desktop/release/deps.sh, shared with the Linux build.
ZLIB_SUM=02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584
PNG_SUM=d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389
WV2_SUM=90778deb1b77e36292828b4b5833c9255c27533f40e0ddd55891ae718944edc4
sdl_sum() {
  case $1 in
  SDL2-2.32.10) echo 83a5d74012311edc3c0d40ea6faecbe57ad692aa033fa5dc273cc937e3938ff2 ;;
  SDL2_image-2.8.12) echo 85a03645d05c59aa3e76a05347fb94887e4e34d23bae6dd22aa3571a2dde9012 ;;
  SDL2_mixer-2.8.2) echo 6872029bcca09b12985750d38de8865c66fbef5567715f0e4d89533ccaf3a0f2 ;;
  SDL3-3.4.18) echo 049b9dd711e3fb3f8d84feb998dfec54a75e17cf539c4a80ff4d058d839771cf ;;
  SDL3_image-3.4.8) echo e3cdd9e36e5e11ad4bfd9f6099ef2076cbc79916204cc9ad4f623e12c8c54012 ;;
  SDL3_mixer-3.2.4) echo 2ff5f59be4683e0afb4339c4fa73c6228651e52d37b040ecf80da08edb3cecd6 ;;
  *) echo none ;;
  esac
}
# fetch <url> <file> <sha256>: the file, or the build stops. Three tries: a SourceForge mirror can refuse the connection.
# fetch URL FILE SHA256 [SECOND_URL]: the second URL is tried when the first fails or sends other bytes
fetch() {
  local url
  for url in "$1" ${4:+"$4"}; do
    rm -f "$2"
    for _ in 1 2 3; do wget -q -O "$2" "$url" && break; rm -f "$2"; sleep 5; done
    [ -s "$2" ] || { echo "download failed: $url"; continue; }
    echo "$3  $2" | sha256sum -c --quiet - && return 0
    echo "wrong sha256: $url"
  done
  exit 1
}
SDL=${SDL:-2}
TEST_BUILD=${TEST_BUILD:-0}
TEST_FLAGS=''; [ "$TEST_BUILD" = 1 ] && TEST_FLAGS=' -DAA_DESKTOP_TEST_BUILD'
update-alternatives --set $H-g++ /usr/bin/$H-g++-posix >/dev/null
update-alternatives --set $H-gcc /usr/bin/$H-gcc-posix >/dev/null

# --- source ---
rm -rf /tmp/s && mkdir -p /tmp/s
if [ -f /src.tar ]; then tar -C /tmp/s -xf /src.tar; else (cd /src && tar --exclude=./.git --exclude=./web --exclude=./out -cf - .) | tar -C /tmp/s -xf -; mkdir -p /tmp/s/web/wasm; cp /src/web/wasm/browser_keys.cfg /tmp/s/web/wasm/; fi
cd /tmp/s
grep -rIlZ $'\r' . | xargs -0 -r sed -i 's/\r$//'
. /tmp/s/desktop/release/deps.sh

# hardening: stack canaries, checked string functions, and ASLR (64 bit) and DEP said explicitly, not left to the linker's
# defaults. Both checks need libssp: linked static, so no DLL goes beside the exe, and its guard is the exe's own data, so
# there is no pseudo relocation (the check after make). libcurl and libxml2 get the stack canaries too.
HARDEN="-fstack-protector-strong"
HARDEN_LD="-Wl,--dynamicbase,--nxcompat,--high-entropy-va"
# the crash reports name the build: ld writes a CodeView GUID (a .buildid section that strip keeps), src/tron/gCrashCapture.cpp reads
# it, and desktop/release/symbolize.sh checks it against the kept armagetronad.exe. -g1: lines and functions for symbolize.sh, only
# in that exe (the package's is stripped). Neither changes the code.
BUILD_ID_LD="-Wl,--build-id"
SSP=$($H-gcc -print-file-name=libssp.a)

# --- dependencies (once per volume) ---
mkdir -p $D/include $D/lib/pkgconfig $D/bin /tmp/deps
cd /tmp/deps
# each library once per version: a file .<name>-<version> in $D says which one the volume holds
if [ ! -f $D/.zlib-$ZLIB_VER ]; then
  fetch https://zlib.net/fossils/zlib-$ZLIB_VER.tar.gz zlib-$ZLIB_VER.tar.gz $ZLIB_SUM https://github.com/madler/zlib/releases/download/v$ZLIB_VER/zlib-$ZLIB_VER.tar.gz; tar xzf zlib-$ZLIB_VER.tar.gz; cd zlib-$ZLIB_VER
  make -f win32/Makefile.gcc PREFIX=$H- BINARY_PATH=$D/bin INCLUDE_PATH=$D/include LIBRARY_PATH=$D/lib install > /tmp/zlib.log 2>&1 || { tail -20 /tmp/zlib.log; exit 1; }
  rm -f $D/lib/libz.dll.a $D/.libpng-* $D/.libcurl-* $D/.libxml2-* $D/.freetype-*
  touch $D/.zlib-$ZLIB_VER
  cd /tmp/deps
fi
if [ ! -f $D/.libpng-$PNG_VER ]; then
  fetch https://download.sourceforge.net/libpng/libpng-$PNG_VER.tar.xz libpng-$PNG_VER.tar.xz $PNG_SUM; tar xJf libpng-$PNG_VER.tar.xz; cd libpng-$PNG_VER
  ./configure --host=$H --prefix=$D --enable-static --disable-shared CPPFLAGS="-I$D/include" LDFLAGS="-L$D/lib" > /tmp/png.log 2>&1 || { tail -30 /tmp/png.log; exit 1; }
  make -j$J > /tmp/pngmake.log 2>&1 && make install > /tmp/pngi.log 2>&1 || { tail -30 /tmp/pngmake.log; exit 1; }
  touch $D/.libpng-$PNG_VER
  cd /tmp/deps
fi
# libcurl: the resource downloads (tResourceManager.cpp). HTTP and HTTPS only, TLS by Schannel (Windows' own, no DLL), zlib
# from above, no other library. Windows 7 and newer, like the game (win_fix.h).
if [ ! -f $D/.libcurl-$CURL_VER ]; then
  fetch https://curl.se/download/curl-$CURL_VER.tar.xz curl-$CURL_VER.tar.xz $CURL_SUM; tar xJf curl-$CURL_VER.tar.xz; cd curl-$CURL_VER
  rm -f $D/lib/libcurl.* $D/bin/curl-config
  PKG_CONFIG_LIBDIR=$D/lib/pkgconfig ./configure --host=$H --prefix=$D $CURL_CONFIGURE --with-schannel --with-zlib=$D \
    CPPFLAGS="-D_WIN32_WINNT=0x0601" CFLAGS="-O2 $HARDEN" > /tmp/curl.log 2>&1 || { tail -30 /tmp/curl.log; exit 1; }
  make -j$J > /tmp/curlmake.log 2>&1 && make install > /tmp/curli.log 2>&1 || { tail -30 /tmp/curlmake.log; exit 1; }
  [ "$($D/bin/curl-config --protocols | tr '\n' ' ')" = "HTTP HTTPS " ] || { echo "libcurl has other protocols: $($D/bin/curl-config --protocols)"; exit 1; }
  touch $D/.libcurl-$CURL_VER
  cd /tmp/deps
fi
if [ ! -f $D/.libxml2-$XML_STAMP ]; then
  fetch https://download.gnome.org/sources/libxml2/${XML_VER%.*}/libxml2-$XML_VER.tar.xz libxml2-$XML_VER.tar.xz $XML_SUM; tar xJf libxml2-$XML_VER.tar.xz; cd libxml2-$XML_VER
  rm -rf $D/lib/libxml2.* $D/include/libxml2 $D/.libxml2-*
  ./configure --host=$H --prefix=$D $XML_CONFIGURE --with-zlib=$D \
    CFLAGS="-O2 $HARDEN" > /tmp/xml.log 2>&1 || { tail -30 /tmp/xml.log; exit 1; }
  make -j$J > /tmp/xmlmake.log 2>&1 && make install > /tmp/xmli.log 2>&1 || { tail -30 /tmp/xmlmake.log; exit 1; }
  touch $D/.libxml2-$XML_STAMP
  cd /tmp/deps
fi
if [ ! -f $D/.freetype-$FT_STAMP ]; then
  fetch https://download.savannah.gnu.org/releases/freetype/freetype-$FT_VER.tar.xz freetype-$FT_VER.tar.xz $FT_SUM; tar xJf freetype-$FT_VER.tar.xz; cd freetype-$FT_VER
  rm -rf $D/lib/libfreetype.* $D/lib/pkgconfig/freetype2.pc $D/include/freetype2 $D/.freetype-*
  ft_modules
  ./configure --host=$H --prefix=$D $FT_CONFIGURE CFLAGS="-O2 $HARDEN" > /tmp/ft.log 2>&1 || { tail -30 /tmp/ft.log; exit 1; }
  make -j$J > /tmp/ftmake.log 2>&1 && make install > /tmp/fti.log 2>&1 || { tail -30 /tmp/ftmake.log; exit 1; }
  touch $D/.freetype-$FT_STAMP
  cd /tmp/deps
fi
# the WebView2 SDK (NuGet), for its headers only. The loader is compiled in: desktop/win/webview2_loader
WV2_VER=1.0.4314.35
if [ ! -f $D/webview2/build/native/include/WebView2.h ]; then
  fetch https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/$WV2_VER wv2.zip $WV2_SUM
  mkdir -p $D/webview2 && (cd $D/webview2 && python3 -m zipfile -e /tmp/deps/wv2.zip . )
fi
# SDL2, SDL2_image and SDL2_mixer (eSound.cpp always uses it on WIN32): the official mingw devel releases (DLLs
# beside the exe)
# (SDL=3: the SDL3 releases, same layout; both sets can sit side by side in $D)
if [ "$SDL" = 3 ]; then SDLS="SDL3:SDL:$SDL3_VER SDL3_image:SDL_image:$SDL3_IMAGE_VER SDL3_mixer:SDL_mixer:$SDL3_MIXER_VER"
else SDLS="SDL2:SDL:$SDL2_VER SDL2_image:SDL_image:$SDL2_IMAGE_VER SDL2_mixer:SDL_mixer:$SDL2_MIXER_VER"; fi
for p in $SDLS; do
  n=${p%%:*}; r=${p#*:}; r=${r%%:*}; v=${p##*:}
  if [ ! -f $D/bin/$n.dll ]; then
    fetch https://github.com/libsdl-org/$r/releases/download/release-$v/$n-devel-$v-mingw.tar.gz $n-devel-$v-mingw.tar.gz "$(sdl_sum $n-$v)"
    tar xzf $n-devel-$v-mingw.tar.gz; cp -a $n-$v/$H/. $D/
  fi
done
sed -i "s|^prefix=.*|prefix=$D|" $D/lib/pkgconfig/*.pc
# no SDL2main: its main=SDL_main define breaks configure's C++ link tests, and SDL2 on Windows needs no SDL_main
# (SDL_MAIN_HANDLED keeps SDL_main.h from renaming the game's main). SDL3's SDL.h does not include SDL_main.h.
[ -f $D/lib/pkgconfig/sdl2.pc ] && sed -i -e 's/ *-Dmain=SDL_main//' -e 's/ *-lmingw32 -lSDL2main//' -e '/^Cflags:/{/SDL_MAIN_HANDLED/!s/$/ -DSDL_MAIN_HANDLED/}' \
  $D/lib/pkgconfig/sdl2.pc
# GLES 3 headers (Khronos, from the image's Mesa headers): rGLES2Native.h loads every entry point from the
# context (SDL_GL_GetProcAddress), so nothing links against a GLES library; KHRONOS_STATIC: no dllimport on the
# gl* declarations (rGLES2.cpp defines the gl* names the game calls)
cp -a /usr/include/GLES2 /usr/include/GLES3 /usr/include/KHR $D/include/
printf 'prefix=%s\nincludedir=${prefix}/include\n\nName: glesv2\nDescription: GLES 3 headers only (entry points loaded at run time)\nVersion: 3.0\nCflags: -I${includedir} -DKHRONOS_STATIC\nLibs:\n' $D > $D/lib/pkgconfig/glesv2.pc

# --- source: the keys, configure ---
cd /tmp/s
# the update keys of this build: empty in the repository until the maintainer adds them, a throwaway list in a test
python3 desktop/release/embed_keys.py "${UPDATE_KEYS_FILE:-desktop/release/update-keys.txt}" src/tron/gDesktopUpdateKeys.inc
python3 desktop/release/embed_integrity_keys.py "${CHALLENGE_KEYS_FILE:-desktop/release/challenge-keys.txt}" src/tron/gIntegrityKeys.inc
# the release key, as data: l2_release_key.sh wrote it. Without it the build has none.
if [ -n "$BUILD_L2_INC" ] && [ -f "$BUILD_L2_INC" ]; then cp "$BUILD_L2_INC" src/tron/gIntegrityReleaseKey.inc; fi
# the shuffle of client integrity, from the seed that the release publishes (desktop/release/shuffle.py). Without it the build has the identity.
if [ -n "$BUILD_SHUFFLE_SEED" ] && [ -f "$BUILD_SHUFFLE_SEED" ]; then python3 desktop/release/shuffle.py inc "$BUILD_SHUFFLE_SEED" src/tron/gIntegrityShuffle.inc; fi
sh bootstrap.sh > /tmp/bootstrap.log 2>&1 || { tail -30 /tmp/bootstrap.log; exit 1; }

# --- build ---
rm -rf /tmp/b && mkdir -p /tmp/b && cd /tmp/b
PATH=$D/bin:$PATH PKG_CONFIG="pkg-config --static" PKG_CONFIG_LIBDIR=$D/lib/pkgconfig ZTHREAD_CONFIG=no ac_cv_path_ZTHREAD_CONFIG=no ac_cv_file__proc_self_maps=no \
  /tmp/s/configure --host=$H --build=x86_64-pc-linux-gnu --prefix=/ --disable-sysinstall --disable-useradd --disable-master \
  --disable-uninstall --disable-desktop --disable-games --enable-curl --enable-sdl$SDL --enable-gles --enable-music --enable-freetype \
  CPPFLAGS="-I$D/include -I$D/include/libxml2 -DLIBXML_STATIC -DCURL_STATICLIB -I$D/webview2/build/native/include -I/tmp/s/desktop/win/webview2_loader -I/tmp/s/desktop/win/compat -DAA_WEBVIEW2$TEST_FLAGS -D_FORTIFY_SOURCE=2" LDFLAGS="-L$D/lib -static-libgcc -static-libstdc++ $HARDEN_LD $BUILD_ID_LD" LIBS="-lws2_32 -liphlpapi -lwinmm -ldcomp -lwinhttp -lole32 -loleaut32 -luuid -lshell32 -lmfplat -lmfreadwrite -lmfuuid $SSP" \
  CFLAGS="-g -O2 $HARDEN" CXXFLAGS="-O2 -g1 -std=gnu++17 $HARDEN" > /tmp/configure.log 2>&1 || { tail -40 /tmp/configure.log; cp config.log /out/; exit 1; }
cp config.log /out/config.log
# -iquote src/render: tSysTime.cpp includes rSDL.h on WIN32 clients, libtools lacks the include path of src/render
: > /out/make.log
WINFLAGS="-O2 -g1 -std=gnu++17 $HARDEN -include /tmp/s/desktop/win/win_fix.h -iquote /tmp/s/src/render"
if [ "$SHUFFLE_LINK" = 1 ] && [ -n "$BUILD_SHUFFLE_SEED" ] && [ -f "$BUILD_SHUFFLE_SEED" ]; then
  make -j$J -C src CXXFLAGS="$WINFLAGS" libtron.a libengine.a libnetwork.a libui.a librender.a libtools.a > /out/make.log 2>&1 || { grep -n "error" /out/make.log | head -40; tail -15 /out/make.log; exit 1; }
  python3 /tmp/s/desktop/release/shuffle.py link "$BUILD_SHUFFLE_SEED" $H-ar src/libtron.a src/libengine.a src/libnetwork.a src/libui.a src/librender.a src/libtools.a
fi
make -j$J CXXFLAGS="$WINFLAGS" >> /out/make.log 2>&1 || { grep -n "error" /out/make.log | head -40; tail -15 /out/make.log; exit 1; }
# client integrity: a pseudo relocation changes code in memory at every start, so the image check would fail every player. Add dllimport to the declaration that nm cannot name.
if $H-nm src/armagetronad_main.exe 2>/dev/null | grep -q ' A __rt_psrelocs_size' && ! $H-nm src/armagetronad_main.exe | grep -q '^0000000000000000 A __rt_psrelocs_size'; then
  echo "This build has mingw pseudo relocations: find the symbol with objdump, and declare it dllimport."; $H-nm src/armagetronad_main.exe | grep __rt_psrelocs_size; exit 1
fi
# only a test build may read the WebView2 browser arguments: the variable's name (UTF-16) is in its exe and in no other
if python3 -c 'import sys; sys.exit(0 if "WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS".encode("utf-16-le") in open(sys.argv[1], "rb").read() else 1)' src/armagetronad_main.exe; then reads=1; else reads=0; fi
if [ "$reads" != "$([ "$TEST_BUILD" = 1 ] && echo 1 || echo 0)" ]; then
  echo "TEST_BUILD=$TEST_BUILD, but the exe reads WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS: $reads (1 yes, 0 no)"; exit 1
fi
[ "$TEST_BUILD" = 1 ] && echo "TEST BUILD: reads WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS. Do not release it."
rm -rf /tmp/dest && make install DESTDIR=/tmp/dest > /tmp/install.log 2>&1 || { tail -20 /tmp/install.log; exit 1; }

# --- portable folder ---
P=/dist/armagetronad
rm -rf $P && mkdir -p $P
exe=$(find /tmp/dest -type f -path "*bin/armagetronad*" ! -name "*.sh" | head -1)
cp "$exe" $P/armagetronad.exe
$H-strip -o $P/armagetronad-stripped.exe $P/armagetronad.exe
# both have the build id; armagetronad.exe, unstripped, is the release's symbols (a CI artifact), the package takes the stripped one
$H-objdump -p $P/armagetronad-stripped.exe | grep -q "format RSDS signature" || { echo "the client has no build id"; exit 1; }
cp $D/bin/SDL$SDL.dll $D/bin/SDL${SDL}_image.dll $D/bin/SDL${SDL}_mixer.dll $P/
cp "$($H-gcc -print-file-name=libwinpthread-1.dll)" $P/
# the release DLLs carry their debug sections and symbol tables (2.3 MB of the 6.6): strip them, before they are signed and hashed.
# Their exports stay, and a crash report names a DLL frame by module and offset, which strip does not change.
$H-strip $P/SDL$SDL.dll $P/SDL${SDL}_image.dll $P/SDL${SDL}_mixer.dll $P/libwinpthread-1.dll
cp /tmp/s/desktop/win/webview2_loader/LICENSE $P/LICENSE-webview.txt
data=$(dirname "$(find /tmp/dest -type d -name textures | head -1)")
cp -a "$data" $P/data
# the window icon (rScreen.cpp): the desktop icon at 128 px, sharp in the taskbar at any display scale
cp /tmp/s/desktop/icons/128x128/armagetronad.png $P/data/textures/icon.png
# the source tree's notes for its developers (AGENTS.md beside the resources) are no game data, and the Unix install scripts
# (data/scripts: sysinstall, relocate, rcd_*) never run on Windows
find $P/data -name AGENTS.md -delete
rm -rf $P/data/scripts
conf=$(dirname "$(find /tmp/dest -type f -name settings.cfg | head -1)")
cp -a "$conf" $P/config
# the browser's key template: a first start with the page includes it (gBrowserDesktop.cpp), and the page moves old maps to it
cp /tmp/s/web/wasm/browser_keys.cfg $P/config/browser_keys.cfg
# the desktop packages' settings read at every start (no control help)
cp /tmp/s/desktop/desktop.cfg $P/config/desktop.cfg
# the page: a web/page build plus aa_api.js, mounted at /page by desktop/win/build_page.sh's user
if [ -f /page/index.html ]; then rm -rf $P/data/page; cp -a /page $P/data/page; fi
# the Classic package: the same folder and one more file. armagetronad-classic is rebuilt from it.
rm -rf $P-classic && cp -a $P $P-classic
cp /tmp/s/desktop/classic/classic.cfg $P-classic/config/classic.cfg
echo "imports:"; $H-objdump -p $P/armagetronad.exe | grep "DLL Name" | sort -u
# the hardening is there: no libssp DLL, and DllCharacteristics with high entropy ASLR (0x20), ASLR (0x40) and DEP (0x100)
! $H-objdump -p $P/armagetronad.exe | grep -qi "DLL Name: libssp" || { echo "the exe needs libssp-0.dll"; exit 1; }
# libcurl, libxml2 and FreeType are linked static
! $H-objdump -p $P/armagetronad.exe | grep -qiE "DLL Name: lib(curl|xml2|freetype)" || { echo "the exe needs a libcurl, libxml2 or FreeType DLL"; exit 1; }
grep -q "AA_FREETYPE" /tmp/b/src/Makefile || { echo "the client was configured without FreeType"; exit 1; }
grep -q "^#define LIBCURL_PROTOCOL_HTTP 1" /tmp/b/config.h || { echo "the client was configured without libcurl"; exit 1; }
dc=$($H-objdump -p $P/armagetronad.exe | awk '/^DllCharacteristics/ {print $2}')
[ $(( 0x$dc & 0x160 )) = $(( 0x160 )) ] || { echo "DllCharacteristics $dc: ASLR or DEP is off"; exit 1; }
echo "DllCharacteristics $dc"
ls -la $P
