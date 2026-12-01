#!/bin/bash
# Signs a macOS bundle or a single program, inside out: its libraries, then the bundle.
#
#   sign_mac.sh <path.app | program>
#
# MAC_SIGN_IDENTITY unset: ad hoc ("-"), no hardened runtime. A Mac runs an ad hoc arm64 build, but Gatekeeper refuses a download of it
# (right-click, Open, or xattr -d com.apple.quarantine), and library validation would refuse its libraries under the hardened runtime.
# MAC_SIGN_IDENTITY set ("Developer ID Application: <name> (<team>)", in the keychain of this run): hardened runtime, a secure
# timestamp and desktop/mac/entitlements.plist, as notarization needs.
# REQUIRE_DEVELOPER_ID=1: no ad hoc signature; without MAC_SIGN_IDENTITY it stops with an error.
set -e
target=${1:?path}
here=$(cd "$(dirname "$0")" && pwd)
if [ -z "$MAC_SIGN_IDENTITY" ] && [ "${REQUIRE_DEVELOPER_ID:-0}" = 1 ]; then
  echo "::error::a Developer ID signature is required, but MAC_SIGN_IDENTITY is not set: $target"
  exit 1
fi
if [ -n "$MAC_SIGN_IDENTITY" ]; then
  opts=(--force --sign "$MAC_SIGN_IDENTITY" --options runtime --timestamp)
  main=(--entitlements "$here/entitlements.plist")
else
  opts=(--force --sign - --timestamp=none)
  main=()
fi
if [ -d "$target" ]; then
  # one level of nesting only: Frameworks/*.dylib, then the bundle. A bundle that carries another (package_mac.sh) signs that one first.
  find "$target/Contents/Frameworks" -type f -name "*.dylib" 2>/dev/null | while read -r lib; do
    codesign "${opts[@]}" "$lib"
  done
fi
codesign "${opts[@]}" "${main[@]}" "$target"
codesign --verify --strict --verbose=1 "$target"
