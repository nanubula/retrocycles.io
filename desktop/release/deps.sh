# The libraries the Windows and the Linux client both build from source, with the sha256 of each download
# (desktop/release/README.md, "Downloads"). Sourced by desktop/win/build_client_win.sh and build_client_linux.sh, so both
# clients have the same versions.
CURL_VER=8.23.0; XML_VER=2.15.4
CURL_SUM=8dadd7d2536a314f982ad05a651b713f426bf7d02cc2c76cffb9796f2218e6c5
XML_SUM=98087fd181d9070724f3fbc65c7377db03038eb92bd882374daff44940138821
# libcurl: HTTP and HTTPS only. The configure options that both builds share; each adds its TLS library and CA store.
CURL_CONFIGURE="--enable-static --disable-shared \
  --disable-ftp --disable-file --disable-ldap --disable-ldaps --disable-rtsp --disable-dict --disable-telnet --disable-tftp \
  --disable-pop3 --disable-imap --disable-smtp --disable-gopher --disable-mqtt --disable-ipfs --disable-websockets \
  --disable-ntlm --disable-kerberos-auth --disable-negotiate-auth --disable-aws --disable-netrc --disable-unix-sockets \
  --disable-doh --disable-alt-svc --disable-hsts --disable-cookies --disable-mime --disable-form-api --disable-ca-search \
  --disable-libcurl-option --disable-manual --disable-docs --without-ca-bundle --without-ca-path --without-libpsl \
  --without-brotli --without-zstd --without-nghttp2 --without-ngtcp2 --without-nghttp3 --without-libssh2 --without-libssh \
  --without-libidn2 --without-libgsasl --without-libuv"
# libxml2: no catalogs (the game never uses one, and libxml2 would ask the resource loader, gParser.cpp, for one at every
# map), no iconv (the built-in encodings), no Python. The game reads maps and cockpits with DTD validation (tree, reader,
# valid, regexps) and nothing else: no XPath, schemas, RELAX NG, XInclude, XPointer, C14N, HTML, patterns, writer, debug
# module or dynamic modules (about 0.5 MB less code in the client).
XML_CONFIGURE="--enable-static --disable-shared --without-python --without-iconv --without-catalog \
  --without-xpath --without-xptr --without-schemas --without-relaxng --without-schematron --without-xinclude --without-c14n \
  --without-html --without-pattern --without-writer --without-debug --without-modules"
# FreeType: the TrueType text (FONT_TYPE, src/render/rFontTTF.cpp), static, with no other library (no compressed fonts,
# no PNG glyphs, no HarfBuzz). Also built by desktop/mac/build_deps_mac.sh, the same version.
FT_VER=2.15.0
FT_SUM=93cd47eb719c325107f2d3cf087d06299e944c3b48a40b55537302304dea1dd5
FT_CONFIGURE="--enable-static --disable-shared --without-zlib --without-bzip2 --without-png --without-harfbuzz --without-brotli"
# the font formats: TrueType and OpenType (CFF) only, the stock font and what a player names in FONT_FILE_CUSTOM. No Type 1,
# CID, Type 42, PFR, Windows FNT, PCF, BDF, SVG or SDF, and no LZW or bzip2 streams (gzip stays: sfnt reads WOFF with it). ft_modules runs in
# the FreeType source folder, before configure.
FT_DROP_MODULES="type1 cid hvf pfr type42 winfonts pcf bdf svg sdf lzw bzip2"
ft_modules() {
  for m in $FT_DROP_MODULES; do sed -i -E "s/^([A-Z_]+_MODULES \+= $m)\$/# &/" modules.cfg; done
  for m in $FT_DROP_MODULES; do ! grep -qE "^[A-Z_]+_MODULES \+= $m\$" modules.cfg || { echo "modules.cfg: $m stays in"; return 1; }; done
}
# the cache stamps: a change of version or of options builds the library again on a cached volume
XML_STAMP=$XML_VER-$(printf %s "$XML_CONFIGURE" | cksum | cut -d' ' -f1)
FT_STAMP=$FT_VER-$(printf %s "$FT_CONFIGURE $FT_DROP_MODULES" | cksum | cut -d' ' -f1)
