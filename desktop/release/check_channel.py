#!/usr/bin/env python3
"""Checks a channel manifest against the repository's own releases, before a workflow signs it again or publishes it
(desktop/release/README.md, "Channel checks"). verify_manifest.sh checks its signature first: this script checks what it says.

    check_channel.py newest --channel C --releases releases.jsonl
        prints N of the newest release on channel C, 0 if there is none
    check_channel.py check  --channel C --manifest C.json --releases releases.jsonl --reference manifest-C.json
                            [--allow-expired] [--allow-older]
        refuses (exit 1) a manifest that is not this product's manifest for channel C, that has expired, that names a release lower
        than the newest release on C or a release that is not in the list, or that is not the manifest of its own release: apart
        from "issued", "expires" and "channel" it must be the same as --reference, the manifest-<channel>.json file of that release.
        --allow-expired and --allow-older are for a manual run that the reviewer of the desktop-release environment admits.

releases.jsonl: one JSON object per line, {"tag": "desktop.N", "draft": false, "prerelease": true, "assets": ["<name>", ...]}
(check_channel.sh releases makes it with gh). Drafts and tags that are not desktop.N are ignored.

The newest release on a channel:
    test     every desktop.N release: each release goes to test first
    stable   a full release (promote makes it one) or a release with the file manifest-stable.json
"""
import argparse
import datetime
import json
import re
import sys

TAG = re.compile(r"^desktop\.([1-9][0-9]{0,8})$")
DATE = "%Y-%m-%dT%H:%M:%SZ"
DATES = ("issued", "expires", "channel")


def releases(path):
    found = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            r = json.loads(line)
            m = TAG.match(r.get("tag", ""))
            if m and not r.get("draft", False):
                found[int(m.group(1))] = r
    return found


def on_channel(release, channel):
    if channel == "test":
        return True
    return not release.get("prerelease", True) or "manifest-stable.json" in release.get("assets", [])


def newest(found, channel):
    return max([n for n, r in found.items() if on_channel(r, channel)], default=0)


def refuse(text):
    print("::error::" + text)
    sys.exit(1)


def load(path):
    with open(path, encoding="ascii") as f:
        return json.load(f)


def check(a):
    found = releases(a.releases)
    m = load(a.manifest)
    if m.get("format") != 1 or m.get("product") != "retrocycles-desktop":
        refuse("%s is not a manifest of retrocycles-desktop, format 1" % a.manifest)
    if m.get("channel") != a.channel:
        refuse("%s is for the channel %r, not %s" % (a.manifest, m.get("channel"), a.channel))
    tag = TAG.match(str(m.get("release")))
    if not tag:
        refuse("%s names no release desktop.N" % a.manifest)
    n = int(tag.group(1))
    try:
        expires = datetime.datetime.strptime(m.get("expires", ""), DATE).replace(tzinfo=datetime.timezone.utc)
    except ValueError:
        refuse("%s has no expiry date" % a.manifest)
    now = datetime.datetime.now(datetime.timezone.utc)
    if expires <= now and not a.allow_expired:
        refuse("%s expired at %s: only a manual run with allow_expired signs it again" % (a.manifest, m["expires"]))
    if n not in found:
        refuse("%s names desktop.%d, which is not a release of this repository" % (a.manifest, n))
    top = newest(found, a.channel)
    if n < top and not a.allow_older:
        refuse("%s names desktop.%d, but desktop.%d is the newest release on %s" % (a.manifest, n, top, a.channel))
    ref = load(a.reference)
    if ref.get("release") != m["release"]:
        refuse("%s is the manifest of %s, not of %s" % (a.reference, ref.get("release"), m["release"]))
    if {k: v for k, v in m.items() if k not in DATES} != {k: v for k, v in ref.items() if k not in DATES}:
        refuse("%s is not the manifest that the release %s carries (%s)" % (a.manifest, m["release"], a.reference))
    print("%s: desktop.%d on %s, expires %s; newest release on %s: desktop.%d" % (a.manifest, n, a.channel, m["expires"], a.channel, top))


def main():
    p = argparse.ArgumentParser()
    s = p.add_subparsers(dest="cmd", required=True)
    w = s.add_parser("newest")
    w.add_argument("--channel", required=True, choices=["stable", "test"])
    w.add_argument("--releases", required=True)
    c = s.add_parser("check")
    c.add_argument("--channel", required=True, choices=["stable", "test"])
    c.add_argument("--manifest", required=True)
    c.add_argument("--releases", required=True)
    c.add_argument("--reference", required=True)
    c.add_argument("--allow-expired", action="store_true")
    c.add_argument("--allow-older", action="store_true")
    a = p.parse_args()
    if a.cmd == "newest":
        print(newest(releases(a.releases), a.channel))
    else:
        check(a)


if __name__ == "__main__":
    main()
