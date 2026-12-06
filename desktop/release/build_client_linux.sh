#!/bin/bash
# Builds the Linux client for packages, in the aa-sdl3-focal image (Ubuntu 20.04: the client runs on glibc 2.31 and newer).
# The page helper it builds is the one the image's WebKitGTK allows: retrocycles-page-host-4.0 there, retrocycles-page-host
# in aa-sdl3 (Ubuntu 22.04, WebKitGTK 4.1). The release puts the other one in beside it (desktop-release.yml).
#
# In:  /src.tar (git archive of the source)
#      /page, if mounted: the page folder (desktop/win/build_page.sh), as data/page
# Out: /dist/armagetronad and /dist/armagetronad-classic: the game folder that make_package.py turns into app/
#      /dist/symbols/armagetronad: the game before strip, for desktop/release/symbolize.sh (a CI artifact, never in a package)
# UPDATE_KEYS_FILE: the key list to embed, default desktop/release/update-keys.txt of the source
# CHALLENGE_KEYS_FILE, BUILD_L2_INC, BUILD_SHUFFLE_SEED, SHUFFLE_LINK: see desktop/win/build_client_win.sh
# Cache: /out/deps (libcurl, libxml2, FreeType static), if a volume is mounted at /out
set -e
J=${JOBS:-8}; D=/out/deps
rm -rf /tmp/s && mkdir -p /tmp/s
tar -C /tmp/s -xf /src.tar
cd /tmp/s
grep -rIlZ $'\r' . | xargs -0 -r sed -i 's/\r$//'
# libcurl, libxml2 and FreeType: the same versions as the Windows client
. /tmp/s/desktop/release/deps.sh
# fetch <url> <file> <sha256>: the file, or the build stops
fetch() {
  for _ in 1 2 3; do wget -q -O "$2" "$1" && break; rm -f "$2"; sleep 5; done
  [ -s "$2" ] || { echo "download failed: $1"; exit 1; }
  echo "$3  $2" | sha256sum -c --quiet - || { echo "wrong sha256: $1"; exit 1; }
}
# hardening of libcurl and libxml2: stack canaries, checked string functions, code for the client's PIE
HARDEN="-fstack-protector-strong -D_FORTIFY_SOURCE=2 -fPIE"

# --- libcurl and libxml2, static (once per volume) ---
mkdir -p $D /tmp/deps
cd /tmp/deps
# libcurl: the resource downloads (tResourceManager.cpp). HTTP and HTTPS only. TLS by the system's GnuTLS (libgnutls.so.30,
# which every distribution with WebKitGTK has, and which the distribution updates), with the system's trust store
# (gnutls_certificate_set_x509_system_trust: Debian's ca-certificates.crt, Fedora's p11-kit trust, ...) and no compiled-in
# bundle path. curl's GnuTLS code hashes with nettle: that is linked static, because the distributions' libnettle differ
# (libnettle.so.8 with nettle 3, libnettle.so.9 with nettle 4).
if [ ! -f $D/.libcurl-$CURL_VER ]; then
  fetch https://curl.se/download/curl-$CURL_VER.tar.xz curl-$CURL_VER.tar.xz $CURL_SUM; tar xJf curl-$CURL_VER.tar.xz; cd curl-$CURL_VER
  rm -rf $D/lib/libcurl.* $D/lib/libnettle.a $D/lib/pkgconfig/libcurl.pc $D/include/curl $D/bin/curl-config
  ./configure --prefix=$D $CURL_CONFIGURE --with-gnutls --enable-ca-native --with-zlib \
    CFLAGS="-O2 $HARDEN" > /tmp/curl.log 2>&1 || { tail -30 /tmp/curl.log; exit 1; }
  make -j$J > /tmp/curlmake.log 2>&1 && make install > /tmp/curli.log 2>&1 || { tail -30 /tmp/curlmake.log; exit 1; }
  [ "$($D/bin/curl-config --protocols | tr '\n' ' ')" = "HTTP HTTPS " ] || { echo "libcurl has other protocols: $($D/bin/curl-config --protocols)"; exit 1; }
  cp "$(pkg-config --variable=libdir nettle)/libnettle.a" $D/lib/
  touch $D/.libcurl-$CURL_VER
  cd /tmp/deps
fi
if [ ! -f $D/.libxml2-$XML_STAMP ]; then
  fetch https://download.gnome.org/sources/libxml2/${XML_VER%.*}/libxml2-$XML_VER.tar.xz libxml2-$XML_VER.tar.xz $XML_SUM; tar xJf libxml2-$XML_VER.tar.xz; cd libxml2-$XML_VER
  rm -rf $D/lib/libxml2.* $D/lib/pkgconfig/libxml-2.0.pc $D/include/libxml2 $D/.libxml2-*
  ./configure --prefix=$D $XML_CONFIGURE --with-zlib \
    CFLAGS="-O2 $HARDEN" > /tmp/xml.log 2>&1 || { tail -30 /tmp/xml.log; exit 1; }
  make -j$J > /tmp/xmlmake.log 2>&1 && make install > /tmp/xmli.log 2>&1 || { tail -30 /tmp/xmlmake.log; exit 1; }
  touch $D/.libxml2-$XML_STAMP
  cd /tmp/deps
fi

if [ ! -f $D/.freetype-$FT_STAMP ]; then
  fetch https://download.savannah.gnu.org/releases/freetype/freetype-$FT_VER.tar.xz freetype-$FT_VER.tar.xz $FT_SUM; tar xJf freetype-$FT_VER.tar.xz; cd freetype-$FT_VER
  rm -rf $D/lib/libfreetype.* $D/lib/pkgconfig/freetype2.pc $D/include/freetype2 $D/.freetype-*
  ft_modules
  ./configure --prefix=$D $FT_CONFIGURE CFLAGS="-O2 $HARDEN" > /tmp/ft.log 2>&1 || { tail -30 /tmp/ft.log; exit 1; }
  make -j$J > /tmp/ftmake.log 2>&1 && make install > /tmp/fti.log 2>&1 || { tail -30 /tmp/ftmake.log; exit 1; }
  touch $D/.freetype-$FT_STAMP
  cd /tmp/deps
fi

cd /tmp/s
python3 desktop/release/embed_keys.py "${UPDATE_KEYS_FILE:-desktop/release/update-keys.txt}" src/tron/gDesktopUpdateKeys.inc
python3 desktop/release/embed_integrity_keys.py "${CHALLENGE_KEYS_FILE:-desktop/release/challenge-keys.txt}" src/tron/gIntegrityKeys.inc
# the release key, as data: l2_release_key.sh wrote it. Without it the build has none.
if [ -n "$BUILD_L2_INC" ] && [ -f "$BUILD_L2_INC" ]; then cp "$BUILD_L2_INC" src/tron/gIntegrityReleaseKey.inc; fi
# the shuffle of client integrity, from the seed that the release publishes (desktop/release/shuffle.py). Without it the build has the identity.
if [ -n "$BUILD_SHUFFLE_SEED" ] && [ -f "$BUILD_SHUFFLE_SEED" ]; then python3 desktop/release/shuffle.py inc "$BUILD_SHUFFLE_SEED" src/tron/gIntegrityShuffle.inc; fi
sh bootstrap.sh > /tmp/bootstrap.log 2>&1 || { tail -30 /tmp/bootstrap.log; exit 1; }

# libcurl, libxml2 and nettle linked static, named here and not by pkg-config (whose --static list holds every library of
# GnuTLS): only GnuTLS and zlib from the system. Their symbols stay inside the exe (--exclude-libs): the updater loads the
# system's libcurl (gDesktopUpdateFetch.cpp), and that one must not bind to this copy, nor the system's GnuTLS to this nettle.
rm -rf /tmp/b && mkdir -p /tmp/b && cd /tmp/b
/tmp/s/configure --prefix=/ --disable-sysinstall --disable-useradd \
  --disable-etc --disable-desktop --disable-uninstall --disable-games --disable-master --enable-sdl3 --enable-gles --enable-music --enable-curl --enable-freetype \
  XML2_CFLAGS="-I$D/include/libxml2" XML2_LIBS="$D/lib/libxml2.a -lz -lm" \
  LIBCURL_CFLAGS="-I$D/include -DCURL_STATICLIB" LIBCURL_LIBS="$D/lib/libcurl.a $D/lib/libnettle.a -lgnutls -lz" \
  FREETYPE_CFLAGS="-I$D/include/freetype2" FREETYPE_LIBS="$D/lib/libfreetype.a" \
  LDFLAGS="-Wl,--exclude-libs,libcurl.a:libxml2.a:libnettle.a:libfreetype.a -Wl,--build-id" CXXFLAGS="-O2 -g1" > /tmp/configure.log 2>&1 || { tail -40 /tmp/configure.log; exit 1; }
grep -q "^#define LIBCURL_PROTOCOL_HTTP 1" config.h || { echo "the client was configured without libcurl"; exit 1; }
: > /tmp/make.log
# SHUFFLE_LINK=1: the libraries first, their members in the seed's order, then the program
if [ "$SHUFFLE_LINK" = 1 ] && [ -n "$BUILD_SHUFFLE_SEED" ] && [ -f "$BUILD_SHUFFLE_SEED" ]; then
  make -j$J -C src libtron.a libengine.a libnetwork.a libui.a librender.a libtools.a > /tmp/make.log 2>&1 || { grep -n "error" /tmp/make.log | head -40; tail -15 /tmp/make.log; exit 1; }
  python3 /tmp/s/desktop/release/shuffle.py link "$BUILD_SHUFFLE_SEED" ar src/libtron.a src/libengine.a src/libnetwork.a src/libui.a src/librender.a src/libtools.a
fi
make -j$J >> /tmp/make.log 2>&1 || { grep -n "error" /tmp/make.log | head -40; tail -15 /tmp/make.log; exit 1; }
rm -rf /tmp/dest && make install DESTDIR=/tmp/dest > /tmp/install.log 2>&1 || { tail -20 /tmp/install.log; exit 1; }

P=/dist/armagetronad
rm -rf $P && mkdir -p $P/lib
exe=$(find /tmp/dest -type f -path "*bin/armagetronad*" ! -name "*.sh" | head -1)
strip -o $P/armagetronad "$exe"
# the crash reports name the GNU build id (src/tron/gCrashCapture.cpp): the stripped game and the kept one have the same
readelf -n $P/armagetronad | grep -q "Build ID" || { echo "the client has no GNU build id"; exit 1; }
rm -rf /dist/symbols && mkdir -p /dist/symbols && cp "$exe" /dist/symbols/armagetronad
# libcurl, libxml2, nettle and FreeType are inside, and none of their symbols is exported
! objdump -p $P/armagetronad | grep -qE "NEEDED +lib(curl|xml2|nettle|icu|freetype)" || { echo "the client needs a shared libcurl, libxml2, nettle, ICU or FreeType"; exit 1; }
! nm -D --defined-only $P/armagetronad | grep -qE " (curl_|Curl_|xml|html|nettle_|FT_)" || { echo "the client exports libcurl, libxml2, nettle or FreeType symbols"; exit 1; }
data=$(dirname "$(find /tmp/dest -type d -name textures | head -1)")
cp -a "$data" $P/data
# the window icon (rScreen.cpp): the desktop icon at 128 px, sharp in the taskbar at any display scale
cp /tmp/s/desktop/icons/128x128/armagetronad.png $P/data/textures/icon.png
# the source tree's notes for its developers (AGENTS.md beside the resources) are no game data
find $P/data -name AGENTS.md -delete
conf=$(dirname "$(find /tmp/dest -type f -name settings.cfg | head -1)")
cp -a "$conf" $P/config
# the browser's key template: a first start with the page includes it (gBrowserDesktop.cpp), and the page moves old maps to it
cp /tmp/s/web/wasm/browser_keys.cfg $P/config/browser_keys.cfg
# the desktop packages' settings read at every start (no control help)
cp /tmp/s/desktop/desktop.cfg $P/config/desktop.cfg
# the page and its helper (the system's WebKitGTK in a process of its own, desktop/linux/page-host)
if [ -f /page/index.html ]; then rm -rf $P/data/page; cp -r /page $P/data/page; chmod -R u=rwX,go=rX $P/data/page; fi
helpers=""
if pkg-config --exists webkit2gtk-4.1; then bash /tmp/s/desktop/linux/page-host/build.sh /tmp/s $P/retrocycles-page-host 4.1; helpers="$helpers retrocycles-page-host"; fi
if pkg-config --exists webkit2gtk-4.0; then bash /tmp/s/desktop/linux/page-host/build.sh /tmp/s $P/retrocycles-page-host-4.0 4.0; helpers="$helpers retrocycles-page-host-4.0"; fi
[ -n "$helpers" ] || { echo "the image has no WebKitGTK headers: no page helper"; exit 1; }

# the libraries a player may not have. What the system must have stays out: the C library, GL, X, sound servers, GnuTLS.
cp -L /usr/local/lib/libSDL3.so.0 /usr/local/lib/libSDL3_image.so.0 /usr/local/lib/libSDL3_mixer.so.0 $P/lib/
for lib in libpng16.so.16 libxmp.so.4 libzthread-2.3.so.2; do
  path=$(ldconfig -p | sed -n "s/^[[:space:]]*$lib .*=> //p" | head -1)
  [ -n "$path" ] && cp -L "$path" $P/lib/ || true
done
strip $P/lib/* 2>/dev/null || true

rm -rf $P-classic && cp -a $P $P-classic
cp /tmp/s/desktop/classic/classic.cfg $P-classic/config/classic.cfg
echo "needs:"; LD_LIBRARY_PATH=$P/lib ldd $P/armagetronad | grep -E "not found|=> /(usr/)?lib" | awk '{print $1}' | sort | tr '\n' ' '; echo
for h in $helpers; do echo "$h needs:"; objdump -p $P/$h | awk '/NEEDED/ {print $2}' | tr '\n' ' '; echo; done
du -sh $P
