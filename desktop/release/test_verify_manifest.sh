#!/bin/bash
# Tests verify_manifest.sh and the channel checks (check_channel.py, check_channel.sh) with throwaway minisign keys and a stand-in
# for gh that serves a list of releases from files, in a container, from the repository root (Git Bash):
#   MSYS_NO_PATHCONV=1 docker run --rm -v "$PWD:/r:ro" ubuntu:24.04 bash /r/desktop/release/test_verify_manifest.sh
set -u
# VERBOSE=1: also the last line of each refusal
apt-get update -qq >/dev/null && apt-get install -y -qq minisign python3 >/dev/null 2>&1
cd "$(mktemp -d)" || exit 1
for f in verify_manifest.sh make_manifest.py check_channel.py check_channel.sh; do tr -d '\r' < "/r/desktop/release/$f" > "$f"; done
cp verify_manifest.sh verify.sh
fail=0
expect() { # name want(0|1) command...
  local name=$1 want=$2; shift 2
  "$@" > out.txt 2>&1; local got=$?; [ $got -ne 0 ] && got=1
  if [ "$got" = "$want" ]; then echo "PASS $name"; [ -n "${VERBOSE:-}" ] && [ "$want" = 1 ] && sed "s/^/    /" out.txt | tail -1; else echo "FAIL $name (exit $got)"; cat out.txt; fail=1; fi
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
expect "signed by a retired key" 1 env UPDATE_KEYS_FILE="$PWD/keys2.txt" bash verify.sh test.json
: > keys3.txt
expect "empty key list" 1 env UPDATE_KEYS_FILE="$PWD/keys3.txt" bash verify.sh test.json

# what the workflow does after: renew keeps the packages and the release, and the result verifies again once signed
python3 make_manifest.py renew --file stable.json && sign stable.json b.key
expect "renewed and signed again" 0 bash verify.sh stable.json

# --- the channel checks: what a manifest says, against the repository's releases ---
mkdir -p rel bin
# a manifest of release N as make_manifest.py new writes it (dates from now), with one package whose hash is H
mkrel() { # out channel N H
  printf '{"format": 1, "product": "retrocycles-desktop", "release": "desktop.%s", "channel": "%s", "issued": "x", "expires": "x", "packages": {"linux-x64": {"url": "https://example.invalid/desktop.%s/p.zip", "size": 1, "sha256": "%s", "prefix": "Retrocycles/", "files": []}}}\n' "$3" "$2" "$3" "$4" > "$1"
  python3 make_manifest.py renew --file "$1"
}
expired() { # file: issued 40 days ago, expired 10 days ago
  python3 -c 'import json,sys,datetime as d; p=sys.argv[1]; m=json.load(open(p)); n=d.datetime.now(d.timezone.utc); f="%Y-%m-%dT%H:%M:%SZ"; m["issued"]=(n-d.timedelta(days=40)).strftime(f); m["expires"]=(n-d.timedelta(days=10)).strftime(f); json.dump(m, open(p,"w"), indent=1, sort_keys=True)' "$1"
}
# the release list as check_channel.sh releases writes it; each release's manifest files under rel/<tag>/
release() { # tag prerelease assets...
  local tag=$1 pre=$2; shift 2
  local names; names=$(printf '"%s",' "$@"); names=${names%,}
  printf '{"assets":[%s],"draft":false,"prerelease":%s,"tag":"%s"}\n' "$names" "$pre" "$tag" >> releases.jsonl
}
cat > bin/gh <<'EOF'
#!/bin/bash
# stands in for gh: the release list and release downloads come from files
case "$1 $2" in
  "api --paginate") cat "$FAKE/releases.jsonl" ;;
  "release download")
    tag=$3; shift 3; dir=.; pat=()
    while [ $# -gt 0 ]; do case $1 in --dir) dir=$2; shift 2 ;; --pattern) pat+=("$2"); shift 2 ;; *) shift ;; esac; done
    for p in "${pat[@]}"; do [ -f "$FAKE/rel/$tag/$p" ] || exit 1; cp "$FAKE/rel/$tag/$p" "$dir/"; done ;;
  *) echo "gh stand-in: $*" >&2; exit 2 ;;
esac
EOF
chmod +x bin/gh
export PATH=$PWD/bin:$PATH FAKE=$PWD GITHUB_REPOSITORY=test/repo GH_TOKEN=x
cc() { bash check_channel.sh check "$@"; }

# the repository: desktop.90000 (promoted to stable), desktop.90100 (on test), a draft desktop.90200, a server release
for n in 90000 90100; do mkdir -p rel/desktop.$n; mkrel rel/desktop.$n/manifest-test.json test $n "h$n"; done
python3 make_manifest.py promote --from rel/desktop.90000/manifest-test.json --out rel/desktop.90000/manifest-stable.json
release desktop.90100 true manifest-test.json p.zip
release desktop.90000 false manifest-test.json manifest-stable.json p.zip
printf '{"assets":[],"draft":true,"prerelease":true,"tag":"desktop.90200"}\n' >> releases.jsonl
release v0.2.9-sty+ct+ap+io.4 false server.tar.gz
release desktop-channels true test.json test.json.minisig

expect "list of releases through gh" 0 bash check_channel.sh releases list.jsonl
expect "the list is what gh gave" 0 cmp list.jsonl releases.jsonl
expect "newest on test is desktop.90100 (a draft does not count)" 0 test "$(python3 check_channel.py newest --channel test --releases releases.jsonl)" = 90100
expect "newest on stable is desktop.90000" 0 test "$(python3 check_channel.py newest --channel stable --releases releases.jsonl)" = 90000

# the channel files as the weekly renewal sees them: the release's manifest with newer dates
cp rel/desktop.90100/manifest-test.json ch-test.json; python3 make_manifest.py renew --file ch-test.json
cp rel/desktop.90000/manifest-stable.json ch-stable.json; python3 make_manifest.py renew --file ch-stable.json
expect "test.json of the newest test release" 0 cc test ch-test.json releases.jsonl
expect "stable.json of the newest stable release" 0 cc stable ch-stable.json releases.jsonl
expect "test.json checked as stable" 1 cc stable ch-test.json releases.jsonl

# an older signed manifest put back in place of the current one
cp rel/desktop.90000/manifest-test.json old-test.json
expect "test.json names an older release" 1 cc test old-test.json releases.jsonl
expect "an older release, admitted by hand" 0 cc test old-test.json releases.jsonl --allow-older
cp ch-test.json exp-test.json; expired exp-test.json
expect "expired test.json" 1 cc test exp-test.json releases.jsonl
expect "expired test.json, admitted by hand" 0 cc test exp-test.json releases.jsonl --allow-expired

# the right release, but not its manifest
mkrel swap-test.json test 90100 "other"
expect "other packages than the release's own manifest" 1 cc test swap-test.json releases.jsonl
mkrel ghost-test.json test 90200 "h90200"
expect "a draft release" 1 cc test ghost-test.json releases.jsonl
mkrel ghost-test.json test 90300 "h90300"
expect "a release that does not exist" 1 cc test ghost-test.json releases.jsonl
mkrel draft-test.json test 90200 "h90200"
expect "a draft release, by the list alone" 1 python3 check_channel.py check --channel test --manifest draft-test.json --releases releases.jsonl --reference draft-test.json
python3 -c 'import json; m=json.load(open("ch-test.json")); m["product"]="other"; json.dump(m, open("prod.json","w"))'
expect "another product" 1 cc test prod.json releases.jsonl
expect "the reference of another release" 1 python3 check_channel.py check --channel test --manifest ch-test.json --releases releases.jsonl --reference rel/desktop.90000/manifest-test.json
rm rel/desktop.90100/manifest-test.json
expect "the release has no manifest-test.json" 1 cc test ch-test.json releases.jsonl
mkrel rel/desktop.90100/manifest-test.json test 90100 "h90100"

# stable: promote makes a full release, or the release has manifest-stable.json. Without that file the check compares with the test
# manifest that promote started from.
: > releases.jsonl
release desktop.90100 true manifest-test.json
release desktop.90000 false manifest-test.json
rm rel/desktop.90000/manifest-stable.json
expect "stable.json of a release without manifest-stable.json" 0 cc stable ch-stable.json releases.jsonl
python3 make_manifest.py promote --from ch-test.json --out ch-stable2.json
expect "a promotion of the newest test release, before the release is full" 0 cc stable ch-stable2.json releases.jsonl
: > releases.jsonl
release desktop.90100 false manifest-test.json
release desktop.90000 false manifest-test.json
expect "stable.json names a release below a full release" 1 cc stable ch-stable.json releases.jsonl
: > releases.jsonl
release desktop.90100 true manifest-test.json manifest-stable.json
release desktop.90000 false manifest-test.json
expect "stable.json names a release below one with manifest-stable.json" 1 cc stable ch-stable.json releases.jsonl
: > releases.jsonl
release desktop.90100 true manifest-test.json
expect "newest on stable with only pre-releases is 0" 0 test "$(python3 check_channel.py newest --channel stable --releases releases.jsonl)" = 0

# the whole renewal of one file: signature, channel check, new dates, signature again
: > releases.jsonl
release desktop.90100 true manifest-test.json
cp ch-test.json renew.json; minisign -S -s a.key -m renew.json -t "retrocycles-desktop desktop.90100" >/dev/null
expect "renewal: signature" 0 bash verify.sh renew.json
expect "renewal: channel check" 0 cc test renew.json releases.jsonl
python3 make_manifest.py renew --file renew.json && minisign -S -s a.key -m renew.json -t "retrocycles-desktop desktop.90100" >/dev/null
expect "renewal: the result passes both checks again" 0 bash -c "bash verify.sh renew.json && bash check_channel.sh check test renew.json releases.jsonl"
echo; [ $fail = 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit $fail
