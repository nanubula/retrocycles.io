#!/bin/bash
# The page folder for the desktop client: the same web/page build as the browser's, plus aa_api.js
# (no wasm: the native game is behind it) and servers.json. Run on the host, from anywhere; mount the result at
# /page for build_client_win.sh, or point DESKTOP_PAGE_FOLDER at it.
#   build_page.sh <output folder>
# Without platform.json in the folder the page runs in community mode (servers.json). A test puts its own beside it.
# No CJK font slices (17 of a zip's 24 MB): faces.css stays, with each slice's address on the site. The page links it as in the browser, the
# webview fetches a slice when a character in it is drawn, and with no answer the next family in chat.css draws it (a system font).
set -e
OUT="${1:?usage: build_page.sh <output folder>}"
TOP="$(cd "$(dirname "$0")/../.." && pwd)"
SITE="$(sed -n 's/.*"siteUrl": *"\([^"]*\)".*/\1/p' "$TOP/desktop/win/platform.production.json")"
[ -n "$SITE" ] || { echo "no siteUrl in platform.production.json" >&2; exit 1; }
API="$(sed -n 's/.*"apiUrl": *"\([^"]*\)".*/\1/p' "$TOP/desktop/win/platform.production.json")"
[ -n "$API" ] || { echo "no apiUrl in platform.production.json" >&2; exit 1; }
# The page's Content-Security-Policy: the site's page policy (web/deploy/remote/caddyfile.sh) without the browser game's
# wasm. Scripts and styles only from the page's own files; images also from the platform and the site (an event's key art,
# root-relative on the platform: platformAsset) and data: URLs; the CJK font slices from the site; the platform, the site and
# the rooms' ping URLs (any https host the platform names) and signalling over wss. base-uri 'self': a deep link sets a
# <base> of the page's own origin (web/page/src/desktopRoute.ts). The page has it as a <meta>; the macOS and Linux hosts
# also send content-security-policy.txt as a header with the page's HTML.
CSP="default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self' $API $SITE data:; font-src 'self' $SITE; media-src 'self'; worker-src 'self' blob:; connect-src 'self' $API $SITE https: wss:; object-src 'none'; base-uri 'self'; form-action 'self'; frame-src 'none'"
cd "$TOP/web/page"
[ -d node_modules ] || npm ci --silent
npm run build --silent
mkdir -p "$OUT"
rm -rf "$OUT"/*
cp -a dist/. "$OUT"/
cp "$TOP/web/wasm/aa_api.js" "$OUT"/
# an empty servers.json: the list comes from the platform (platform.json); web/wasm/servers.json is the developers'
# local list (a test server on 127.0.0.1, "this host") and showed on the board whenever the platform did not answer
echo "[]" > "$OUT/servers.json"
# the browser's game (client_opt.*) is not in the package: the native game is behind the page. Its preloads only failed
# and filled the webview's console with "preloaded but not used" warnings
# -i.bak: GNU and BSD (macOS) sed both take it
sed -i.bak '/<link rel="preload" href="\.\/client_opt\./d' "$OUT/index.html" && rm -f "$OUT/index.html.bak"
if grep -q 'rel="preload" href="./client_opt' "$OUT/index.html"; then
  echo "index.html: a client_opt preload stayed in the package" >&2; exit 1
fi
# the policy first in the head of every page, before any script
find "$OUT" -name '*.html' | while read -r page; do
  sed -i.bak "s#<head>#<head><meta http-equiv=\"Content-Security-Policy\" content=\"$CSP\">#" "$page" && rm -f "$page.bak"
  [ "$(grep -c 'http-equiv="Content-Security-Policy"' "$page")" = 1 ] || { echo "$page: no Content-Security-Policy" >&2; exit 1; }
done
printf '%s' "$CSP" > "$OUT/content-security-policy.txt"
# the site's download pages are for browsers: the desktop game never shows them
rm -rf "$OUT"/download
# nor the files for search engines and link previews: the pages name the share images by their address on the site
rm -rf "$OUT"/share "$OUT"/robots.txt "$OUT"/sitemap*.xml "$OUT"/BingSiteAuth.xml
for f in "$OUT"/*.txt; do
  case "$(basename "$f" .txt)" in *[!0-9a-f]*) ;; ????????????????????????????????) rm -f "$f" ;; esac  # the IndexNow key
done
# every desktop webview (WebView2, WebKitGTK 4.1, WKWebView) reads WOFF2: the TrueType copy of the page's Armagetron font is for
# older browsers only, and faces.css names it after the WOFF2 one
[ -f "$OUT"/fonts/armagetron.woff2 ] || { echo "fonts/armagetron.woff2 is missing" >&2; exit 1; }
rm -f "$OUT"/fonts/armagetron.ttf
if grep -rqE '(src|href)="(\./|/)?share/' "$OUT" --include=*.html --include=*.js --include=*.css; then
  echo "the page uses share/ itself" >&2; exit 1
fi
rm -rf "$OUT"/fonts/cjk/kr "$OUT"/fonts/cjk/jp "$OUT"/fonts/cjk/sc "$OUT"/fonts/cjk/tc
sed -i.bak -E "s#url\(\"(kr|jp|sc|tc)/#url(\"$SITE/fonts/cjk/\1/#g" "$OUT/fonts/cjk/faces.css" && rm -f "$OUT/fonts/cjk/faces.css.bak"
if grep -q 'url("[^h]' "$OUT/fonts/cjk/faces.css" || [ -n "$(find "$OUT/fonts/cjk" -name '*.woff2')" ]; then
  echo "fonts/cjk: a slice stayed in the package" >&2; exit 1
fi
# the licence notice says where these fonts are now
awk -v site="$SITE" '
  index($0, "cjk/<kr") {
    skip = 1
    print "                not in this package: cjk/faces.css lists the unicode-range slices served by"
    print "                Google Fonts for `Noto Sans KR:wght@400;600` (and JP, SC, TC), unmodified;"
    print "                the page loads them from " site "/fonts/cjk/ for what players write in"
    print "                Korean, Japanese and Chinese in the chat overlay; with no network a system font draws them"
  }
  skip { if (index($0, "in the chat overlay")) skip = 0; next }
  { print }' "$OUT/fonts/NOTICE.txt" > "$OUT/fonts/NOTICE.tmp"
mv "$OUT/fonts/NOTICE.tmp" "$OUT/fonts/NOTICE.txt"
grep -q "not in this package" "$OUT/fonts/NOTICE.txt" || { echo "fonts/NOTICE.txt: the Noto text did not change" >&2; exit 1; }
