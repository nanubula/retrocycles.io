#!/bin/bash
# Signs a channel manifest with minisign, then checks it with the public keys the client holds (update-keys.txt), so a release signed with the
# wrong key stops here and not on every player's computer. DESKTOP_MINISIGN_KEY: the secret key file's text, a key without password.
#
#   sign_manifest.sh <manifest.json>      needs minisign on the path
set -e
file=$1
here=$(dirname "$0")
[ -n "$DESKTOP_MINISIGN_KEY" ] || { echo "::error::no DESKTOP_MINISIGN_KEY secret"; exit 1; }
key=$(mktemp)
trap 'rm -f "$key"' EXIT
(umask 077 && printf '%s\n' "$DESKTOP_MINISIGN_KEY" > "$key")
release=$(sed -n 's/^ *"release": "\(desktop\.[0-9]*\)".*/\1/p' "$file")
minisign -S -s "$key" -m "$file" -t "retrocycles-desktop $release"
rm -f "$key"
good=0
while read -r public; do
  case "$public" in ''|'#'*|untrusted*) continue ;; esac
  if minisign -V -P "$public" -m "$file" -q >/dev/null 2>&1; then good=1; fi
done < <(tr -d '\r' < "$here/update-keys.txt")
[ "$good" = 1 ] || { echo "::error::$file does not verify with any key of update-keys.txt"; exit 1; }
echo "signed $file ($release)"
