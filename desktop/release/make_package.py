#!/usr/bin/env python3
"""Turns a built game folder into one package of a release (desktop/release/README.md).

    make_package.py stage  --game <folder> --launcher <file> --id <package id> --release N --out <dir>
    make_package.py pack   --stage <dir> [--tar]

stage writes <out>/Retrocycles/{<launcher>,app/...}: the layout of an install and of the portable zip, with app/release.txt. Signing of the
exes happens between stage and pack: desktop/release/sign_windows.sh, desktop/mac/sign_mac.sh. On macOS the game folder holds Retrocycles.app,
and the root gets no launcher: the player starts the outer Retrocycles.app (desktop/mac/package_mac.sh). pack writes <dir>.zip (the portable zip, and also the update package:
the client takes only what is under app/) and the sidecar <dir>.json with sizes and hashes, for make_manifest.py. Zip dates are fixed, so
the same files give the same zip. No zip64: the client refuses it.
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import stat
import sys
import tarfile
import zipfile

ROOT = "Retrocycles"
# the Linux client's page helpers, beside the game (src/tron/gPageHostLinux.cpp): WebKitGTK 4.1, and 4.0 for older systems
PAGE_HOSTS = ("retrocycles-page-host", "retrocycles-page-host-4.0")
FIXED = (2020, 1, 1, 0, 0, 0)
ID = re.compile(r"(windows-x64|linux-x64|macos-arm64|macos-x64)(-classic)?\Z")
# the game's bundle in app/ on macOS (desktop/launcher/launcher.c GAME_EXE)
MAC_APP = "Retrocycles.app"


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def stage(a):
    match = ID.match(a.id)
    if not match:
        sys.exit("bad package id: " + a.id)
    windows = match.group(1) == "windows-x64"
    macos = match.group(1).startswith("macos-")
    classic = bool(match.group(2))
    root = os.path.join(a.out, ROOT)
    if os.path.exists(a.out):
        shutil.rmtree(a.out)
    app = os.path.join(root, "app")
    shutil.copytree(a.game, app, symlinks=False)
    # what a player runs is the stripped exe, under the game's own name
    stripped = os.path.join(app, "armagetronad-stripped.exe")
    if os.path.exists(stripped):
        os.replace(stripped, os.path.join(app, "armagetronad.exe"))
    # the package is Classic because of this one file, and must say the same as its id
    config = os.path.join(app, MAC_APP, "Contents", "Resources", "config") if macos else os.path.join(app, "config")
    if classic != os.path.exists(os.path.join(config, "classic.cfg")):
        sys.exit("%s: config/classic.cfg does not fit the package id" % a.id)
    with open(os.path.join(app, "release.txt"), "w", encoding="ascii", newline="\n") as f:
        f.write("desktop.%d\n%s\n" % (a.release, a.id))
    # the launcher of this release, twice: where the player starts it, and in app/ where the update path gets it from
    # one name for both packages, so that one replaces the other (installer.nsi)
    name = "Retrocycles" if windows else "retrocycles"
    if windows:
        name += ".exe"
    if not macos:
        shutil.copy2(a.launcher, os.path.join(root, name))
    shutil.copy2(a.launcher, os.path.join(app, "launcher.exe" if windows else "launcher"))
    if macos:
        os.chmod(os.path.join(app, "launcher"), 0o755)
    elif not windows:
        for path in (os.path.join(root, name), os.path.join(app, "launcher"), os.path.join(app, "armagetronad")):
            os.chmod(path, 0o755)
        # the page helpers (desktop/linux/page-host) the build has
        for helper in PAGE_HOSTS:
            if os.path.exists(os.path.join(app, helper)):
                os.chmod(os.path.join(app, helper), 0o755)
    print("staged", a.id, "desktop.%d" % a.release)


def walk(top):
    out = []
    for folder, dirs, files in os.walk(top):
        dirs.sort()
        for name in sorted(files):
            full = os.path.join(folder, name)
            out.append(os.path.relpath(full, top).replace(os.sep, "/"))
    return out


def is_exec(full, rel):
    if rel.startswith(MAC_APP + "/"):
        return rel.startswith(MAC_APP + "/Contents/MacOS/") or rel.endswith(".dylib")
    return rel in ("armagetronad", "launcher") + PAGE_HOSTS or rel.endswith(".exe") or rel.endswith(".dll") or rel.startswith("lib/")


def pack(a):
    top = os.path.join(a.stage, ROOT)
    zip_path = a.stage.rstrip("/\\") + ".zip"
    entries = walk(top)
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED, allowZip64=False, compresslevel=9) as z:
        for rel in entries:
            full = os.path.join(top, rel.replace("/", os.sep))
            info = zipfile.ZipInfo(ROOT + "/" + rel, FIXED)
            info.compress_type = zipfile.ZIP_DEFLATED
            executable = is_exec(full, rel.split("app/", 1)[-1]) or rel.startswith("retrocycles") or rel.endswith(".exe")
            info.external_attr = ((stat.S_IFREG | (0o755 if executable else 0o644)) & 0xFFFF) << 16
            with open(full, "rb") as f:
                z.writestr(info, f.read())
    files = []
    app = os.path.join(top, "app")
    for rel in walk(app):
        full = os.path.join(app, rel.replace("/", os.sep))
        entry = {"path": rel, "size": os.path.getsize(full), "sha256": sha256(full)}
        if is_exec(full, rel):
            entry["exec"] = True
        files.append(entry)
    with open(os.path.join(app, "release.txt"), encoding="ascii") as f:
        release, package = f.read().split()
    side = {"id": package, "release": release, "file": os.path.basename(zip_path), "size": os.path.getsize(zip_path), "sha256": sha256(zip_path), "prefix": ROOT + "/app/", "files": files}
    with open(a.stage.rstrip("/\\") + ".json", "w", encoding="ascii", newline="\n") as f:
        json.dump(side, f, indent=0, sort_keys=True)
    if a.tar:
        tar_path = a.stage.rstrip("/\\") + ".tar.gz"

        def reset(info):
            info.mtime = 1577836800
            info.uid = info.gid = 0
            info.uname = info.gname = ""
            return info

        with tarfile.open(tar_path, "w:gz", format=tarfile.GNU_FORMAT) as t:
            t.add(top, arcname=ROOT, filter=reset)
    print("packed", zip_path, side["size"], "bytes,", len(files), "files")


def main():
    p = argparse.ArgumentParser()
    s = p.add_subparsers(dest="cmd", required=True)
    st = s.add_parser("stage")
    st.add_argument("--game", required=True)
    st.add_argument("--launcher", required=True)
    st.add_argument("--id", required=True)
    st.add_argument("--release", required=True, type=int)
    st.add_argument("--out", required=True)
    pk = s.add_parser("pack")
    pk.add_argument("--stage", required=True)
    pk.add_argument("--tar", action="store_true")
    a = p.parse_args()
    if a.cmd == "stage":
        stage(a)
    else:
        pack(a)


if __name__ == "__main__":
    main()
