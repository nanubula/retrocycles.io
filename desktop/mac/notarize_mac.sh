#!/bin/bash
# Notarizes and staples a signed app. Needs a Developer ID signature (sign_mac.sh with MAC_SIGN_IDENTITY) and an
# App Store Connect API key: NOTARY_KEY_ID, NOTARY_ISSUER_ID and NOTARY_KEY (the .p8 file's text). Without them it logs
# NOTARIZATION SKIPPED and changes nothing. REQUIRE_DEVELOPER_ID=1: without them it stops with an error.
#
#   notarize_mac.sh <path.app>
set -e
app=${1:?app}
if [ -z "$MAC_SIGN_IDENTITY" ] || [ -z "$NOTARY_KEY_ID" ] || [ -z "$NOTARY_ISSUER_ID" ] || [ -z "$NOTARY_KEY" ]; then
  if [ "${REQUIRE_DEVELOPER_ID:-0}" = 1 ]; then
    echo "::error::notarization is required, but the Developer ID identity or the notary key is missing"
    exit 1
  fi
  echo "NOTARIZATION SKIPPED: no Developer ID identity or no notary key. Gatekeeper will refuse this download."
  exit 0
fi
work=$(mktemp -d)
printf '%s\n' "$NOTARY_KEY" > "$work/key.p8"
ditto -c -k --keepParent "$app" "$work/app.zip"
xcrun notarytool submit "$work/app.zip" --key "$work/key.p8" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER_ID" --wait --timeout 30m \
  --output-format json > "$work/result.json"
cat "$work/result.json"
if ! grep -q '"status" *: *"Accepted"' "$work/result.json"; then
  id=$(sed -n 's/.*"id" *: *"\([^"]*\)".*/\1/p' "$work/result.json" | head -1)
  [ -n "$id" ] && xcrun notarytool log "$id" --key "$work/key.p8" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER_ID" || true
  rm -rf "$work"
  echo "notarization refused"
  exit 1
fi
rm -rf "$work"
xcrun stapler staple "$app"
xcrun stapler validate "$app"
spctl --assess --type execute --verbose=2 "$app"
