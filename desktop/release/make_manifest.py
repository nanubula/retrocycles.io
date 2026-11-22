#!/usr/bin/env python3
"""Writes and changes the channel manifests (desktop/release/README.md). The signature is minisign's job, afterwards.

    make_manifest.py new     --channel test --release N --base-url <url> --out test.json <package>.json...
    make_manifest.py promote --from test.json --out stable.json     a test release goes to stable, with the same files and addresses
    make_manifest.py renew   --file stable.json                     the same release with a new date: nothing else may change

Every manifest expires DAYS days after it is written. A client refuses an expired one, so a stale mirror cannot hide newer releases.
"""
import argparse
import datetime
import json
import sys

DAYS = 30


def dates():
    now = datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0)
    fmt = "%Y-%m-%dT%H:%M:%SZ"
    return now.strftime(fmt), (now + datetime.timedelta(days=DAYS)).strftime(fmt)


def write(path, manifest):
    # the client verifies these bytes: they are written once, in one encoding, and never rewritten by another tool
    with open(path, "w", encoding="ascii", newline="\n") as f:
        json.dump(manifest, f, indent=1, sort_keys=True)
        f.write("\n")


def new(a):
    release = "desktop.%d" % a.release
    packages = {}
    for path in a.sides:
        with open(path, encoding="ascii") as f:
            side = json.load(f)
        if side["release"] != release:
            sys.exit("%s is %s, not %s" % (path, side["release"], release))
        packages[side["id"]] = {
            "url": a.base_url.rstrip("/") + "/" + side["file"],
            "size": side["size"],
            "sha256": side["sha256"],
            "prefix": side["prefix"],
            "files": side["files"],
        }
    if not packages:
        sys.exit("no packages")
    issued, expires = dates()
    write(a.out, {"format": 1, "product": "retrocycles-desktop", "release": release, "channel": a.channel, "issued": issued, "expires": expires, "packages": packages})


def promote(a):
    with open(a.source, encoding="ascii") as f:
        manifest = json.load(f)
    if manifest["channel"] != "test":
        sys.exit("only a test manifest goes to stable")
    manifest["channel"] = "stable"
    manifest["issued"], manifest["expires"] = dates()
    write(a.out, manifest)


def renew(a):
    with open(a.file, encoding="ascii") as f:
        manifest = json.load(f)
    manifest["issued"], manifest["expires"] = dates()
    write(a.file, manifest)


def main():
    p = argparse.ArgumentParser()
    s = p.add_subparsers(dest="cmd", required=True)
    n = s.add_parser("new")
    n.add_argument("--channel", required=True, choices=["stable", "test"])
    n.add_argument("--release", required=True, type=int)
    n.add_argument("--base-url", required=True)
    n.add_argument("--out", required=True)
    n.add_argument("sides", nargs="*")
    r = s.add_parser("promote")
    r.add_argument("--from", dest="source", required=True)
    r.add_argument("--out", required=True)
    w = s.add_parser("renew")
    w.add_argument("--file", required=True)
    a = p.parse_args()
    {"new": new, "promote": promote, "renew": renew}[a.cmd](a)


if __name__ == "__main__":
    main()
