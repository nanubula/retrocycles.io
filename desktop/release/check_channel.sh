#!/bin/bash
# The repository's releases, and the channel check of check_channel.py against them (README.md, "Channel checks"). Needs gh with
# GH_TOKEN, GITHUB_REPOSITORY and python3.
#
#   check_channel.sh releases <out.jsonl>                                the releases, one JSON object per line
#   check_channel.sh check <test|stable> <manifest.json> <releases.jsonl> [--allow-expired] [--allow-older]
#       downloads the manifest-<channel>.json file of the release that the manifest names (for stable without one: manifest-test.json,
#       the file that promote started from), then check_channel.py check
set -e
here=$(dirname "$0")
repo=${GITHUB_REPOSITORY:?GITHUB_REPOSITORY}
case "$1" in
releases)
  out=${2:?out}
  gh api --paginate "repos/$repo/releases?per_page=100" \
    --jq '.[] | {tag: .tag_name, draft: .draft, prerelease: .prerelease, assets: [.assets[].name]} | tojson' > "$out"
  echo "$(wc -l < "$out") releases"
  ;;
check)
  channel=${2:?channel}; manifest=${3:?manifest}; list=${4:?releases}
  shift 4
  tag=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1], encoding="ascii")).get("release", ""))' "$manifest")
  [[ "$tag" =~ ^desktop\.[1-9][0-9]{0,8}$ ]] || { echo "::error::$manifest names no release desktop.N"; exit 1; }
  ref=$(mktemp -d)
  trap 'rm -rf "$ref"' EXIT
  name=manifest-$channel.json
  if [ "$channel" = stable ] && ! grep -F "\"tag\":\"$tag\"" "$list" | grep -qF '"manifest-stable.json"'; then name="manifest-test.json"; fi
  gh release download "$tag" --repo "$repo" --pattern "$name" --dir "$ref" ||
    { echo "::error::the release $tag has no $name"; exit 1; }
  python3 "$here/check_channel.py" check --channel "$channel" --manifest "$manifest" --releases "$list" --reference "$ref/$name" "$@"
  ;;
*)
  echo "usage: $0 releases <out> | check <channel> <manifest> <releases> [flags]" >&2
  exit 2
  ;;
esac
