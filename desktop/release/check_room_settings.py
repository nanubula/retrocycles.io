#!/usr/bin/env python3
"""The settings a room sends to its clients (nSettingItem, nSettingItemWatched) that this client does not register.

    python3 desktop/release/check_room_settings.py <room source folder> [client source folder]

A client that does not know a setting the room sends prints "Got conf message for unknown setting ... YOU PROBABLY
SHOULD UPGRADE ARMAGETRON ADVANCED!!!" when it joins. Run it against the room build the release plays on before a
release: it lists each such setting with the room's file, and exits 1 if there is one. The client folder is
this source tree when left out. Lines in comments do not count.
"""
import os
import re
import sys

ITEM = re.compile(r'\bnSettingItem(?:Watched)?\s*<[^;>]*>\s*\w+\s*\(\s*"([A-Z0-9_]+)"')


def strip_comments(text):
    """the source without its comments; strings and characters stay as they are (a "/*" in a string is no comment)"""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c in "\"'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("\n" * text.count("\n", i, j))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def synced(root):
    names = {}
    for folder, _, files in os.walk(os.path.join(root, "src")):
        for name in files:
            if not name.endswith((".cpp", ".h")):
                continue
            path = os.path.join(folder, name)
            with open(path, encoding="utf-8", errors="replace") as f:
                text = strip_comments(f.read())
            for m in ITEM.finditer(text):
                names.setdefault(m.group(1), []).append(os.path.relpath(path, root))
    return names


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    here = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
    room = synced(sys.argv[1])
    client = synced(sys.argv[2] if len(sys.argv) > 2 else here)
    missing = sorted(set(room) - set(client))
    print("the room sends %d settings, the client registers %d" % (len(room), len(client)))
    for name in missing:
        print("not in the client: %s (%s)" % (name, ", ".join(room[name])))
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
