#!/bin/bash
# A data-only rebuild: the next rebuild of a version (0.9.0 -> 0.9.0.1, desktop.90000 -> desktop.90001; version.sh) from the source of a release that is already out and tested. Only data changes: the release key
# (l2_release_key.sh derives it from the secret and desktop.N) and the shuffle seed (shuffle.py seed, from the same secret and desktop.N). For a tournament day: publish it a few
# hours before check-in, and set it as the event's minimum release on the organizer site. Every shared modified build of the older release
# then needs its author to build again. Players restart once.
#
#   data_rebuild.sh tag <desktop.K> [N]
#       Makes the local tag desktop.N (default: the next rebuild of K's version, refused when a newer version is tagged) on the commit of desktop.K, and nothing else.
#       Push the tag to run desktop-release.yml, which builds, tests and publishes it as for every release.
#   data_rebuild.sh local <desktop.K|commit> <N> <out folder>
#       Builds the Linux packages of desktop.N from that source here, in Docker (image AA_SDL3_IMAGE, default aa-sdl3-focal, the release's: web/docker/sdl3.Dockerfile; without the
#       WebKitGTK 4.1 page helper, which the release builds in aa-sdl3 (build_page_host_linux.sh). A source from before the Ubuntu 20.04 build
#       (no desktop/release/build_page_host_linux.sh) builds only in aa-sdl3: AA_SDL3_IMAGE=aa-sdl3. The signature checks in
#       ubuntu:24.04), runs the release tests
#       (the unit tests, test_verify_manifest.sh, a signed manifest checked with the key list), and leaves the packages, the image, the public
#       key and the manifest in <out folder>. Use throwaway keys only (desktop/release/README.md, "Tests"):
#       DESKTOP_L2_RELEASE_KEY, DESKTOP_MINISIGN_KEY (a key file's text), UPDATE_KEYS_FILE (the key list to build in), CHALLENGE_KEYS_FILE.
#       DATA_REBUILD_VOLUME: the Docker volume for the library cache (default rc-data-rebuild-deps).
#
# Run from the repository root (Git Bash on Windows is fine for "tag" and "local").
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)

released_commit() { # desktop.K or a commit -> the commit; desktop.K must be a tag
  local ref=$1
  if [[ "$ref" =~ ^desktop\.[1-9][0-9]{0,8}$ ]]; then
    git -C "$root" rev-parse -q --verify "refs/tags/$ref^{commit}" || { echo "no tag $ref here: fetch the tags first (git fetch --tags)" >&2; exit 1; }
  else
    git -C "$root" rev-parse -q --verify "$ref^{commit}" || { echo "no commit $ref" >&2; exit 1; }
  fi
}

case "$1" in
tag)
  from=$2
  [[ "$from" =~ ^desktop\.[1-9][0-9]{0,8}$ ]] || { echo "usage: $0 tag <desktop.K> [N]" >&2; exit 2; }
  commit=$(released_commit "$from")
  # the rebuilds of one version: desktop.90000 to desktop.90099 for 0.9.0
  base=$(( ${from#desktop.} / 100 * 100 ))
  numbers=$(git -C "$root" tag -l 'desktop.*' | sed -n 's/^desktop\.\([0-9][0-9]*\)$/\1/p' | sort -n)
  highest=$(echo "$numbers" | awk -v b="$base" '$1 >= b && $1 < b + 100' | tail -1)
  newest=$(echo "$numbers" | tail -1)
  n=${3:-$(( ${highest:-$base} + 1 ))}
  [[ "$n" =~ ^[1-9][0-9]{0,8}$ ]] || { echo "N must be a number" >&2; exit 2; }
  if [ -n "$highest" ] && [ "$n" -le "$highest" ]; then
    echo "desktop.$n is not above desktop.$highest: a client never installs a lower release, so the next release must have a higher number" >&2
    exit 1
  fi
  if [ $(( n / 100 * 100 )) != "$base" ]; then
    echo "desktop.$n is another version ($(bash "$here/version.sh" name "$n")): a rebuild of $from is in desktop.$(( base + 1 )) to desktop.$(( base + 99 ))" >&2
    exit 1
  fi
  # a newer version is out or tagged: players who have it keep it, so rooms that admit the rebuild admit it too. Only when N is given.
  if [ -n "$newest" ] && [ "$newest" -gt "$n" ]; then
    echo "desktop.$newest ($(bash "$here/version.sh" name "$newest")) is above desktop.$n: the rooms would admit it too, and it is not rebuilt." >&2
    [ -n "$3" ] || { echo "Rebuild the newest one, or give the number to go on: $0 tag $from $n" >&2; exit 1; }
  fi
  # the release scripts of that source must know the seed step, or the rebuild would differ in the key only
  if ! git -C "$root" cat-file -e "$commit:desktop/release/shuffle.py" 2>/dev/null; then
    echo "the source of $from has no desktop/release/shuffle.py: it cannot make a data-only rebuild. Release a newer source first." >&2
    exit 1
  fi
  git -C "$root" tag -a "desktop.$n" "$commit" -m "Retrocycles $(bash "$here/version.sh" label "$n"): data-only rebuild of $from (new release key and shuffle seed)"
  echo "Tag desktop.$n made on $commit, the source of $from. Push it to build and publish it: git push origin desktop.$n"
  ;;
local)
  from=$2; n=$3; out=$4
  [[ "$n" =~ ^[1-9][0-9]{0,8}$ ]] && [ -n "$out" ] || { echo "usage: $0 local <desktop.K|commit> <N> <out folder>" >&2; exit 2; }
  commit=$(released_commit "$from")
  mkdir -p "$out"
  out=$(cd "$out" && pwd)
  git -C "$root" -c core.autocrlf=false archive --format=tar "$commit" > "$out/src.tar"
  keys=""
  if [ -n "$UPDATE_KEYS_FILE" ]; then cp "$UPDATE_KEYS_FILE" "$out/update-keys.txt"; keys="-e UPDATE_KEYS_FILE=/o/update-keys.txt"; fi
  challenge=""
  if [ -n "$CHALLENGE_KEYS_FILE" ]; then cp "$CHALLENGE_KEYS_FILE" "$out/challenge-keys.txt"; challenge="-e CHALLENGE_KEYS_FILE=/o/challenge-keys.txt"; fi
  w=$out
  command -v cygpath > /dev/null && w=$(cygpath -w "$out")
  echo "desktop.$n: data-only rebuild of $from ($commit)"
  # shellcheck disable=SC2086
  MSYS_NO_PATHCONV=1 docker run --rm -e N="$n" -e DESKTOP_L2_RELEASE_KEY -e DESKTOP_MINISIGN_KEY -e DESKTOP_SHUFFLE_SEED -e SHUFFLE_LINK \
    $keys $challenge -v "${DATA_REBUILD_VOLUME:-rc-data-rebuild-deps}:/out" -v "$w:/o" "${AA_SDL3_IMAGE:-aa-sdl3-focal}" bash -c \
    "mkdir -p /tmp/r && tar -C /tmp/r -xf /o/src.tar desktop/release/data_rebuild.sh && tr -d '\r' < /tmp/r/desktop/release/data_rebuild.sh > /tmp/dr.sh && bash /tmp/dr.sh inside"
  MSYS_NO_PATHCONV=1 docker run --rm -e DESKTOP_MINISIGN_KEY -v "$w:/o" ubuntu:24.04 bash -c     "mkdir -p /tmp/r && tar -C /tmp/r -xf /o/src.tar desktop/release/data_rebuild.sh && tr -d '\r' < /tmp/r/desktop/release/data_rebuild.sh > /tmp/dr.sh && bash /tmp/dr.sh inside-sign"
  ;;
inside)
  # in the container: /o/src.tar, N, the keys in the environment. Out: /o/packages, /o/release-tests.txt
  set -o pipefail
  mkdir -p /tmp/w/src && tar -C /tmp/w/src -xf /o/src.tar
  find /tmp/w/src/desktop -name '*.sh' -o -name '*.py' | xargs sed -i 's/\r$//'
  R=/tmp/w/src/desktop/release
  rm -rf /o/packages && mkdir -p /o/packages
  bash $R/l2_release_key.sh "$N" /tmp/w/l2
  python3 $R/shuffle.py seed "desktop.$N" /tmp/w/l2/shuffle-seed.txt
  cp /o/src.tar /src.tar
  inc=""
  [ -f /tmp/w/l2/gIntegrityReleaseKey.inc ] && inc=/tmp/w/l2/gIntegrityReleaseKey.inc
  mkdir -p /dist
  seed=""
  [ -f /tmp/w/l2/shuffle-seed.txt ] && seed=/tmp/w/l2/shuffle-seed.txt && cp "$seed" "/o/desktop.$N-shuffle-seed.txt"
  BUILD_L2_INC=$inc BUILD_SHUFFLE_SEED=$seed SHUFFLE_LINK=${SHUFFLE_LINK:-1} bash $R/build_client_linux.sh
  tests=/o/release-tests.txt
  : > $tests
  # the release tests: the unit tests of this build
  ( cd /tmp/b && make -j"${JOBS:-8}" check > /o/check.log 2>&1 ) || true
  summary=$(grep -E '^\[doctest\] (test cases|assertions)' /o/check.log | tr -s ' ' | tr '
' ' ')
  if grep -q 'Status: SUCCESS' /o/check.log && ! grep -q 'Status: FAILURE' /o/check.log; then
    echo "PASS unit tests: $summary" >> $tests
  elif [ -n "$UPDATE_KEYS_FILE" ] && [ "$(grep -c ': ERROR: ' /o/check.log)" = 1 ] && grep -q 'ERROR: CHECK( BuiltInKeys().empty() )' /o/check.log; then
    # gDesktopUpdate_test.cpp checks that a build from source has no update keys; this build has the keys of UPDATE_KEYS_FILE
    echo "PASS unit tests, all but the check that a build from source has no update keys (this build has keys): $summary" >> $tests
  else
    echo "FAIL unit tests (check.log): $summary" >> $tests
  fi
  cd /tmp/w/src
  bash desktop/release/build_launcher.sh linux /tmp/w/launcher
  NO_APPIMAGE=${NO_APPIMAGE:-1} bash desktop/release/package_release.sh linux /dist /tmp/w/launcher "$N" /o/packages
  bash desktop/release/record_image.sh /dist/armagetronad/armagetronad "$N" linux-x64 /o/packages
  [ -f /tmp/w/l2/public.txt ] && cp /tmp/w/l2/public.txt "/o/packages/desktop.$N-l2-public.txt"
  # the manifest as the release job makes it, signed and checked with the key list the build holds
  python3 desktop/release/make_manifest.py new --channel test --release "$N" --base-url "http://127.0.0.1:8799/desktop.$N" \
    --out /o/packages/test.json /o/packages/*.json
  for f in /o/packages/*.zip; do python3 -m zipfile -t "$f" > /dev/null && echo "PASS package $(basename "$f")" >> $tests || echo "FAIL package $(basename "$f")" >> $tests; done
  sha256sum /dist/armagetronad/armagetronad | sed "s#/dist/armagetronad/##; s#^#desktop.$N exe sha256 #" >> $tests
  ;;
inside-sign)
  # in ubuntu:24.04 (it has minisign): the manifest signed and checked with the key list the build holds, and test_verify_manifest.sh
  set -o pipefail
  tests=/o/release-tests.txt
  mkdir -p /tmp/w/src && tar -C /tmp/w/src -xf /o/src.tar desktop
  find /tmp/w/src/desktop -name '*.sh' -o -name '*.py' | xargs sed -i 's/\r$//'
  cd /tmp/w/src
  apt-get update -qq > /dev/null 2>&1; apt-get install -y -qq minisign python3 > /dev/null 2>&1
  if [ -n "$DESKTOP_MINISIGN_KEY" ]; then
    [ -f /o/update-keys.txt ] && cp /o/update-keys.txt desktop/release/update-keys.txt
    if bash desktop/release/sign_manifest.sh /o/packages/test.json > /tmp/sign.log 2>&1; then echo "PASS manifest signed and checked with the key list" >> $tests
    else echo "FAIL manifest: $(tail -2 /tmp/sign.log | tr '
' ' ')" >> $tests; fi
  else
    echo "SKIP manifest signature: no DESKTOP_MINISIGN_KEY" >> $tests
  fi
  mkdir -p /r && cp -r /tmp/w/src/desktop /r/
  if bash /r/desktop/release/test_verify_manifest.sh > /tmp/tvm.log 2>&1; then echo "PASS test_verify_manifest.sh: $(grep -c '^PASS' /tmp/tvm.log) checks" >> $tests
  else echo "FAIL test_verify_manifest.sh: $(grep '^FAIL' /tmp/tvm.log | head -3 | tr '
' ' ')" >> $tests; fi
  cat $tests
  ! grep -q '^FAIL' $tests
  ;;
*)
  sed -n '2,17p' "$0"
  exit 2
  ;;
esac
