#!/bin/bash
# Tests verify_manifest.sh with throwaway minisign keys, in a container, from the repository root (Git Bash):
#   MSYS_NO_PATHCONV=1 docker run --rm -v "$PWD:/r:ro" ubuntu:24.04 bash /r/desktop/release/test_verify_manifest.sh
set -u
apt-get update -qq >/dev/null && apt-get install -y -qq minisign python3 >/dev/null 2>&1
cd "$(mktemp -d)" || exit 1
tr -d '\r' < /r/desktop/release/verify_manifest.sh > verify.sh
tr -d '\r' < /r/desktop/release/make_manifest.py > make_manifest.py
fail=0
expect() { # name want(0|1) command...
  local name=$1 want=$2; shift 2
  "$@" > out.txt 2>&1; local got=$?; [ $got -ne 0 ] && got=1
  if [ "$got" = "$want" ]; then echo "PASS $name"; else echo "FAIL $name (exit $got)"; cat out.txt; fail=1; fi
}
# keys without password: the key file's text, as the workflow's secret
minisign -G -W -p a.pub -s a.key >/dev/null
minisign -G -W -p b.pub -s b.key >/dev/null
minisign -G -W -p c.pub -s c.key >/dev/null
# the list as in update-keys.txt: comments, the .pub files' "untrusted comment" lines, a blank line, CRLF
{ echo "# test list"; cat a.pub; echo; tail -1 b.pub; } | sed 's/$/\r/' > keys.txt
export UPDATE_KEYS_FILE=$PWD/keys.txt
mk() { # name channel
  printf '{"channel": "%s", "expires": "2026-12-15T00:00:00Z", "format": 1, "issued": "2026-11-15T00:00:00Z", "packages": {}, "product": "retrocycles-desktop", "release": "desktop.7"}\n' "$2" > "$1"
}
sign() { minisign -S -s "$2" -m "$1" -t "retrocycles-desktop desktop.7" >/dev/null; }

mk test.json test; sign test.json a.key
expect "good signature, first key" 0 bash verify.sh test.json
mk stable.json stable; sign stable.json b.key
expect "good signature, second key" 0 bash verify.sh stable.json
expect "two good manifests" 0 bash verify.sh test.json stable.json

cp test.json changed.json; cp test.json.minisig changed.json.minisig
sed -i 's/desktop.7/desktop.8/' changed.json
expect "changed manifest" 1 bash verify.sh changed.json
expect "changed manifest after a good one" 1 bash verify.sh test.json changed.json

cp test.json nosig.json
expect "missing .minisig" 1 bash verify.sh nosig.json
expect "missing manifest" 1 bash verify.sh absent.json

mk other.json test; sign other.json c.key
expect "signed by a key not on the list" 1 bash verify.sh other.json

cp test.json comment.json; cp test.json.minisig comment.json.minisig
sed -i '3s/.*/trusted comment: retrocycles-desktop desktop.99/' comment.json.minisig
expect "changed trusted comment" 1 bash verify.sh comment.json

# a retired key: the list without key a
tail -1 b.pub > keys2.txt
expect "signed by a retired key" 1 env UPDATE_KEYS_FILE=$PWD/keys2.txt bash verify.sh test.json
: > keys3.txt
expect "empty key list" 1 env UPDATE_KEYS_FILE=$PWD/keys3.txt bash verify.sh test.json

# what the workflow does after: renew keeps the packages and the release, and the result verifies again once signed
python3 make_manifest.py renew --file stable.json && sign stable.json b.key
expect "renewed and signed again" 0 bash verify.sh stable.json
echo; [ $fail = 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit $fail
