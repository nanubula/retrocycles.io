#!/bin/bash
# Checks channel manifests with the public keys the client holds (update-keys.txt), before desktop-channels.yml re-dates and signs them: the
# workflow signs only what this release's key signed before. A manifest without its .minisig, or with a signature that no key of the list
# verifies, stops the job. A retired key is one that update-keys.txt no longer lists, so its manifests stop here too (README.md, "Keys").
#
#   verify_manifest.sh <manifest.json>...      needs minisign on the path
# UPDATE_KEYS_FILE: another key list, for tests (default update-keys.txt beside this script)
set -e
keys=${UPDATE_KEYS_FILE:-$(dirname "$0")/update-keys.txt}
[ $# -gt 0 ] || { echo "usage: $0 <manifest.json>..." >&2; exit 2; }
for file in "$@"; do
  [ -f "$file" ] || { echo "::error::$file is missing"; exit 1; }
  [ -f "$file.minisig" ] || { echo "::error::$file has no signature ($file.minisig)"; exit 1; }
  good=0
  while read -r public; do
    case "$public" in ''|'#'*|untrusted*) continue ;; esac
    if minisign -V -P "$public" -m "$file" -x "$file.minisig" -q >/dev/null 2>&1; then good=1; fi
  done < <(tr -d '\r' < "$keys")
  [ "$good" = 1 ] || { echo "::error::$file: no key of update-keys.txt verifies its signature"; exit 1; }
  echo "verified $file"
done
