#!/usr/bin/env python3
"""Publishes a release to the platform's release list: public key, image hashes, the grace period for older releases, and the image files.

    publish_integrity.py <N> <public.txt> <folder with *.image.txt and *.image> [<shuffle seed file>]

The platform keeps a copy of each *.image file that lies beside its *.image.txt. Without it nothing can check the code of that release.

The seed file (desktop/release/shuffle.py seed) goes on the list as shuffleSeed: rooms compute the release's answers from it. A release built
without a seed has none, and rooms use the identity.

In: DESKTOP_INTEGRITY_URL (the platform's address) and DESKTOP_INTEGRITY_ADMIN_KEY (an admin key). Without them, or without a release key,
this logs a line and does nothing. Then attested rooms do not know the release, and refuse it.
"""
import glob
import json
import os
import sys
import urllib.error
import urllib.request


def put(url, key, path, body, kind):
    request = urllib.request.Request(url.rstrip("/") + "/v1/admin/integrity/releases/" + path, data=body, method="PUT",
                                     headers={"Content-Type": kind, "Authorization": "Bearer " + key})
    with urllib.request.urlopen(request, timeout=120) as answer:
        return answer.status


def main():
    number, public_path, folder = sys.argv[1], sys.argv[2], sys.argv[3]
    seed_path = sys.argv[4] if len(sys.argv) > 4 else ""
    url = os.environ.get("DESKTOP_INTEGRITY_URL", "")
    key = os.environ.get("DESKTOP_INTEGRITY_ADMIN_KEY", "")
    if not url or not key:
        print("INTEGRITY PUBLISH SKIPPED: no DESKTOP_INTEGRITY_URL or DESKTOP_INTEGRITY_ADMIN_KEY secret. Attested rooms will not know this release.")
        return 0
    if not os.path.exists(public_path):
        print("INTEGRITY PUBLISH SKIPPED: this release has no release key (L2 was skipped).")
        return 0
    with open(public_path, encoding="ascii") as f:
        public = f.read().strip()
    images = []
    files = []
    for path in sorted(glob.glob(os.path.join(folder, "*.image.txt"))):
        with open(path, encoding="ascii") as f:
            system, size, digest = f.read().split()
        images.append({"os": system, "size": int(size), "hash": digest})
        files.append((system, path[:-len(".txt")]))
    if not images:
        sys.exit("no image files in " + folder)
    release = "desktop." + number
    document = {"publicKey": public, "images": images}
    if seed_path and os.path.exists(seed_path):
        with open(seed_path, encoding="ascii") as f:
            document["shuffleSeed"] = f.read().strip()
    body = json.dumps(document).encode("utf-8")
    try:
        status = put(url, key, release, body, "application/json")
        print("published %s: HTTP %d, %d images, %s" % (release, status, len(images), "shuffle seed" if "shuffleSeed" in document else "no shuffle seed"))
        for system, path in files:
            if not os.path.exists(path):
                print("IMAGE NOT UPLOADED: %s has no file %s" % (system, os.path.basename(path)))
                continue
            with open(path, "rb") as f:
                print("image of %s: HTTP %d" % (system, put(url, key, release + "/images/" + system, f.read(), "application/octet-stream")))
    except urllib.error.HTTPError as error:
        sys.exit("the platform refused %s: HTTP %d" % (release, error.code))
    return 0


if __name__ == "__main__":
    sys.exit(main())
