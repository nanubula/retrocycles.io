#!/bin/bash
# The version of a desktop release and its number N are one number, written two ways (desktop/release/README.md, "Versions"):
#   N = major * 1000000 + minor * 10000 + fix * 100 + rebuild
# 0.9.0 is desktop.90000, 0.9.1 is desktop.90100, 0.10.0 is desktop.100000, 1.0.0 is desktop.1000000. The rebuild is a data-only rebuild of
# the same source (data_rebuild.sh): 0.9.0.1 is desktop.90001. So a higher version always has a higher number. Same rule in the game
# (gUpdReleaseName) and in the page (web/page/src/desktopVersion.ts).
#
#   version.sh name <N>              0.9.0, or 0.9.0.1
#   version.sh label <N>             the same, with " beta" below 1.0.0
#   version.sh number <version>      N. Two or three numbers (0.9 is 0.9.0), or four for a rebuild.
#   version.sh tag <version> [ref]   makes the local tag desktop.N on ref (default HEAD), above every desktop.* tag here. Push it to release.
set -e

fail() { echo "$1" >&2; exit 1; }

name() {
  [[ "$1" =~ ^(0|[1-9][0-9]{0,8})$ ]] || fail "not a release number: $1"
  local n=$1 rebuild=$(( $1 % 100 ))
  local text="$(( n / 1000000 )).$(( n / 10000 % 100 )).$(( n / 100 % 100 ))"
  if [ "$rebuild" != 0 ]; then text="$text.$rebuild"; fi
  echo "$text"
}

number() {
  [[ "$1" =~ ^(0|[1-9][0-9]{0,2})\.(0|[1-9][0-9]?)(\.(0|[1-9][0-9]?))?(\.([1-9][0-9]?))?$ ]] ||
    fail "not a version: $1 (0.9.0, 1.2.3: at most 999.99.99)"
  local n=$(( BASH_REMATCH[1] * 1000000 + BASH_REMATCH[2] * 10000 + ${BASH_REMATCH[4]:-0} * 100 + ${BASH_REMATCH[6]:-0} ))
  [ "$n" -gt 0 ] || fail "not a version: $1"
  echo "$n"
}

case "$1" in
name) name "$2" ;;
label)
  text=$(name "$2")
  if [ "$2" -lt 1000000 ]; then text="$text beta"; fi
  echo "$text"
  ;;
number) number "$2" ;;
tag)
  n=$(number "$2")
  [ $(( n % 100 )) = 0 ] || fail "$2 is a data-only rebuild: use data_rebuild.sh tag"
  highest=$(git tag -l 'desktop.*' | sed -n 's/^desktop\.\([0-9][0-9]*\)$/\1/p' | sort -n | tail -1)
  if [ -n "$highest" ] && [ "$n" -le "$highest" ]; then fail "$2 (desktop.$n) is not above $(name "$highest") (desktop.$highest)"; fi
  git tag -a "desktop.$n" "${3:-HEAD}" -m "Retrocycles $(bash "$0" label "$n")"
  echo "Tag desktop.$n made: Retrocycles $(bash "$0" label "$n"). Push it to build and publish it: git push origin desktop.$n"
  ;;
*)
  sed -n '2,12p' "$0" >&2
  exit 2
  ;;
esac
