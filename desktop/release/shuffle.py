#!/usr/bin/env python3
"""The shuffle seed of a release: a published value that changes how each release's integrity check answers, and its layout.

    shuffle.py seed <release id> <seed file>     the seed of a release, into <seed file> (one line: 64 lowercase hex digits)
    shuffle.py inc <seed file> <out .inc>        src/tron/gIntegrityShuffle.inc for the build (BUILD_SHUFFLE_SEED of the build scripts)
    shuffle.py link <seed file> <ar> <lib.a>...  puts the members of each archive in the order of the seed, before the program is linked
    shuffle.py order <hex>                       the order of the state list that the seed gives (a check against gIntegrityMixFromSeed)

The seed: DESKTOP_SHUFFLE_SEED (64 hex digits) if it is set; else BLAKE2b-256 keyed with the DESKTOP_L2_RELEASE_KEY secret over
"rc-integrity-shuffle-seed-v1", a zero byte and the release id, so that the Windows, Linux and macOS jobs of one release agree and nobody can know
the seed of a release before it is out. Without either, this logs SHUFFLE SEED SKIPPED and writes nothing: the build then has the identity.

The seed is no secret once the release is out: the release publishes it (desktop.N-shuffle-seed.txt, and on the platform's release list), and these
scripts rebuild the same program from it. Nothing else of the build is secret.
"""
import base64
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile

SLOTS = 16
RUN_FIELDS = 10  # the members of gIntegrityCheckRun (gIntegrityProtocol.h, gINTEGRITY_RUN_FIELD_0..9)


def stream(domain, data, blocks):
    out = b""
    for block in range(blocks):
        out += hashlib.blake2b(domain.encode("ascii") + b"\0" + bytes([block]) + data, digest_size=64).digest()
    return out


def permutation(count, randomness):
    """Fisher-Yates from the end, a 16 bit number for each step (as gIntegrityMixFromSeed does)"""
    order = list(range(count))
    at = 0
    for i in range(count - 1, 0, -1):
        j = (randomness[at] | randomness[at + 1] << 8) % (i + 1)
        order[i], order[j] = order[j], order[i]
        at += 2
    return order


def read_seed(path):
    with open(path, encoding="ascii") as f:
        text = f.read().strip()
    bytes.fromhex(text)
    if len(text) != 64 or text != text.lower():
        sys.exit("not a seed file: " + path)
    return text


def cmd_seed(release, out):
    given = os.environ.get("DESKTOP_SHUFFLE_SEED", "").strip().lower()
    secret = os.environ.get("DESKTOP_L2_RELEASE_KEY", "").strip()
    if given:
        if len(given) != 64:
            sys.exit("DESKTOP_SHUFFLE_SEED must be 64 hex digits")
        bytes.fromhex(given)
        seed = given
    elif secret:
        key = base64.urlsafe_b64decode(secret + "=" * (-len(secret) % 4))
        seed = hashlib.blake2b(b"rc-integrity-shuffle-seed-v1\0" + release.encode("ascii"), key=key[:64], digest_size=32).hexdigest()
    else:
        print("SHUFFLE SEED SKIPPED: no DESKTOP_SHUFFLE_SEED and no DESKTOP_L2_RELEASE_KEY. This build has no shuffle (the identity).")
        return 0
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "w", encoding="ascii", newline="\n") as f:
        f.write(seed + "\n")
    print("shuffle seed of %s: %s" % (release, seed))
    return 0


def cmd_inc(seed_path, out):
    seed = read_seed(seed_path)
    fields = permutation(RUN_FIELDS, stream("rc-integrity-fields-v1", bytes.fromhex(seed), 1))
    with open(out, "w", encoding="ascii", newline="\n") as f:
        f.write("// written by desktop/release/shuffle.py from the release's published shuffle seed\n")
        f.write('#define gINTEGRITY_SHUFFLE_SEED_HEX "%s"\n' % seed)
        f.write("#define gINTEGRITY_RUN_FIELDS( F ) %s\n" % " ".join("F( %d )" % n for n in fields))
    print("gIntegrityShuffle.inc: fields %s" % fields)
    return 0


def cmd_link(seed_path, ar, archives):
    seed = bytes.fromhex(read_seed(seed_path))
    for archive in archives:
        members = subprocess.run([ar, "t", archive], check=True, capture_output=True, text=True).stdout.split()
        if len(set(members)) != len(members) or len(members) < 2:
            print("link order: %s left as it is (%d members, names not unique)" % (archive, len(members)))
            continue
        randomness = stream("rc-integrity-link-v1", os.path.basename(archive).encode("ascii") + b"\0" + seed, (2 * len(members)) // 64 + 1)
        order = [members[i] for i in permutation(len(members), randomness)]
        work = tempfile.mkdtemp()
        try:
            full = os.path.abspath(archive)
            subprocess.run([ar, "x", full], check=True, cwd=work)
            fresh = full + ".shuffled"
            if os.path.exists(fresh):
                os.remove(fresh)
            subprocess.run([ar, "rcs", fresh] + order, check=True, cwd=work)
            os.replace(fresh, full)
        finally:
            shutil.rmtree(work)
        print("link order: %s, %d members in the seed's order" % (archive, len(members)))
    return 0


def cmd_order(hex_seed):
    data = stream("rc-integrity-shuffle-v1", bytes.fromhex(hex_seed), 3)
    order = permutation(SLOTS, data[32:])
    print("".join("%02x" % n for n in order))
    return 0


def main():
    args = sys.argv[1:]
    if len(args) == 3 and args[0] == "seed":
        return cmd_seed(args[1], args[2])
    if len(args) == 3 and args[0] == "inc":
        return cmd_inc(args[1], args[2])
    if len(args) >= 4 and args[0] == "link":
        return cmd_link(args[1], args[2], args[3:])
    if len(args) == 2 and args[0] == "order":
        return cmd_order(args[1])
    sys.exit(__doc__)


if __name__ == "__main__":
    sys.exit(main())
