#!/usr/bin/env python3
"""Writes src/tron/gIntegrityKeys.inc from a list of the platform's challenge public keys.

    embed_integrity_keys.py <keys.txt> <gIntegrityKeys.inc>

keys.txt holds base64url public keys, oldest first. Blank lines and # comments are skipped. Only public keys are ever in this file.
A build with no key refuses every challenge.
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
            if not line or line.startswith("#"):
                continue
            if not re.fullmatch(r"[A-Za-z0-9_-]{43}", line) or len(base64.urlsafe_b64decode(line + "=")) != 32:
                sys.exit("not a public key: " + line)
            keys.append(line)
    with open(target, "w", encoding="ascii", newline="\n") as f:
        f.write("// written by desktop/release/embed_integrity_keys.py: the platform's challenge keys that this build trusts\n")
        for key in keys:
            f.write('"%s",\n' % key)
    print("challenge keys in this build: %d" % len(keys))


if __name__ == "__main__":
    main()
