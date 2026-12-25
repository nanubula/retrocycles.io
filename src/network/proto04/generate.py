#!/usr/bin/env python3
"""Writes ../nProtoSchema.inc from the message definitions of Armagetron Advanced 0.4 in this folder.

The .proto files are the 0.4 branch's own (src/protobuf, GPL). The game does not link the protobuf library: nProtoWire.cpp
reads the messages with the tables written here. Run it after a change of a .proto file, or of MESSAGES below:

    python3 generate.py          writes the file
    python3 generate.py --check  fails if the file is not up to date
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "nProtoSchema.inc")

# what a server sends to its clients: descriptor id, message, how nProtoBridge.cpp hands it on
MESSAGES = [
    (1, "Network.Ack", "Plain"),
    (3, "Network.LoginDenied", "Plain"),
    (4, "Network.LoginIgnored", "Plain"),
    (5, "Network.LoginAccepted", "Plain"),
    (7, "Network.Logout", "Plain"),
    (8, "Network.ConsoleMessage", "Plain"),
    (9, "Network.CenterMessage", "Plain"),
    (10, "Network.VersionControl", "Plain"),
    (20, "Network.GrantIDs", "Plain"),
    (22, "Network.DestroyObjects", "Plain"),
    (25, "Network.ReadyObjects", "Plain"),
    (26, "Network.ClearObjects", "Plain"),
    (27, "Network.SyncAck", "Plain"),
    (28, "Network.Sync", "Plain"),
    (40, "Network.PasswordRequest", "Plain"),
    (50, "Network.SmallServerInfo", "Plain"),
    (51, "Network.BigServerInfo", "Plain"),
    (60, "Network.Config", "Config"),
    (200, "Engine.Chat", "Plain"),
    (201, "Engine.PlayerNetIDSync", "Object"),
    (202, "Engine.PlayerRemoved", "Plain"),
    (203, "Engine.Chat", "Plain"),
    (210, "Engine.TimerSync", "Object"),
    (220, "Engine.TeamSync", "Object"),
    (231, "Engine.VoteItemHarm", "Plain"),
    (232, "Engine.VoteItemServerControlled", "Plain"),
    (233, "Engine.VoteChanges", "Plain"),
    (240, "Engine.LagNotification", "Plain"),
    (300, "Game.PlayerWallSync", "Object"),
    (310, "Game.GameSync", "Object"),
    (312, "Game.FullscreenMessage", "Plain"),
    (320, "Game.CycleSync", "Object"),
    (330, "Game.AIPlayerSync", "Object"),
    (331, "Game.AITeamSync", "Object"),
    (340, "Game.ZoneV1Sync", "Object"),
    (350, "Zone.ShapeCircleSync", "Shape"),
    (360, "Zone.ShapePolygonSync", "Shape"),
]
# 199 (EventNotification: the console lines again, for a desktop's notifications) and 341 (ZoneSync: a zone's rules, the
# server's business; its shape is 350 or 360) are not in the list on purpose: the game does nothing with them.

SCALARS = {"int32": "Int32", "sint32": "SInt32", "uint32": "UInt32", "sfixed32": "SFixed32",
           "bool": "Bool", "float": "Float", "double": "Double", "string": "String"}


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def read_messages():
    messages = {}
    for name in sorted(os.listdir(HERE)):
        if not name.endswith(".proto"):
            continue
        with open(os.path.join(HERE, name), encoding="utf-8") as f:
            text = strip_comments(f.read())
        package = re.search(r"^\s*package\s+(\w+)\s*;", text, re.M).group(1)
        for m in re.finditer(r"^\s*(message|extend)\s+([\w.]+)\s*\{(.*?)\}", text, re.S | re.M):
            if m.group(1) == "extend":
                continue
            fields = []
            for line in m.group(3).split(";"):
                line = line.strip()
                if not line or line.startswith("extensions"):
                    continue
                f = re.fullmatch(r"(optional|repeated)\s+([\w.]+)\s+(\w+)\s*=\s*(\d+)\s*(?:\[(.*)\])?", line, re.S)
                if not f:
                    sys.exit("%s: %s: cannot read '%s'" % (name, m.group(2), line))
                label, kind, field, number, options = f.groups()
                default = re.search(r"default\s*=\s*(\"[^\"]*\"|[^\s,\]]+)", options or "")
                fields.append((field, int(number), kind, label == "repeated", default.group(1) if default else None))
            messages[package + "." + m.group(2)] = (package, fields)
    return messages


def generate():
    messages = read_messages()
    order = []

    def resolve(package, kind):
        full = kind if "." in kind else package + "." + kind
        if full not in messages:
            sys.exit("unknown message " + full)
        return full

    def add(full):
        if full in order:
            return
        package, fields = messages[full]
        for _, _, kind, _, _ in fields:
            if kind not in SCALARS:
                add(resolve(package, kind))
        order.append(full)

    for _, full, _ in MESSAGES:
        add(resolve("", full))

    out = ["// written by proto04/generate.py from the message definitions of Armagetron Advanced 0.4; do not edit", ""]
    for full in order:
        package, fields = messages[full]
        out.append("static nProtoField const s_%s[] = {" % full.replace(".", "_"))
        for field, number, kind, repeated, default in fields:
            text, value = '""', "0"
            if default is not None:
                if default.startswith('"'):
                    text = default
                else:
                    value = {"true": "1", "false": "0"}.get(default, default)
            if number >= 20000:     # legacy_..._end: not data, the end of a section of the old format
                kind_c, message = "Marker", -1
            elif kind in SCALARS:
                kind_c, message = SCALARS[kind], -1
            else:
                kind_c, message = "Message", order.index(resolve(package, kind))
            out.append('    { "%s", %d, nProtoField::%s, %s, %d, %s, %s },' %
                       (field, number, kind_c, "true" if repeated else "false", message, value, text))
        if not fields:
            sys.exit(full + " has no fields")
        out.append("};")
    out += ["", "static nProtoType const s_types[] = {"]
    for full in order:
        c = "s_" + full.replace(".", "_")
        out.append('    { "%s", %s, int( sizeof( %s ) / sizeof( %s[0] ) ) },' % (full, c, c, c))
    out += ["};", "", "static nProtoDescriptor const s_descriptors[] = {"]
    for number, full, kind in MESSAGES:
        out.append("    { %d, %d, nProtoDescriptor::%s },   // %s" % (number, order.index(full), kind, full))
    out += ["};", ""]
    return "\n".join(out)


if __name__ == "__main__":
    text = generate()
    if "--check" in sys.argv[1:]:
        with open(OUT, encoding="utf-8", newline="") as f:
            if f.read().replace("\r\n", "\n") != text:
                sys.exit("nProtoSchema.inc is not up to date: run src/network/proto04/generate.py")
    else:
        with open(OUT, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
