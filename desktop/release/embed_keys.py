#!/usr/bin/env python3
"""Writes src/tron/gDesktopUpdateKeys.inc from a list of minisign public keys.

    embed_keys.py <keys.txt> <gDesktopUpdateKeys.inc>

keys.txt holds base64 public key lines, oldest first: the current key, then the next one. Blank lines and # comments are skipped, so a
copy of a minisign .pub file works too (its "untrusted comment:" line is skipped). Only public keys are ever in this file.
"""
import base64
import re
import sys


def main():
    source, target = sys.argv[1], sys.argv[2]
    keys = []
    with open(source, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#") or line.startswith("untrusted comment:"):
                continue
            if not re.fullmatch(r"[A-Za-z0-9+/]+={0,2}", line):
                sys.exit("not a key line: " + line)
            raw = base64.b64decode(line)
            if len(raw) != 42 or raw[:2] != b"Ed":
                sys.exit("not a minisign public key: " + line)
            keys.append(line)
    with open(target, "w", encoding="ascii", newline="\n") as f:
        f.write("// written by desktop/release/embed_keys.py: the update keys of this build, oldest first\n")
        for key in keys:
            f.write('"%s",\n' % key)
    print("update keys in this build: %d" % len(keys))


if __name__ == "__main__":
    main()
