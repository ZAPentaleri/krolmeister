# Part of the Krolmeister Project (2019-2026).
"""The fingerprints of the released games' compiled scripts (core/data/script-fingerprints.txt), made from packages.

The engine checks every compiled script of a package it opens against this list (src/lua/script_check.h); a package
holding a compiled script not on it opens only once the player has said to go ahead. A fingerprint is the first 16
bytes of the SHA-256 of a script's bytes as the engine reads them (an archive entry unpacked, a standalone CIF file's
body, a loose file whole), written in hexadecimal.

    python tools/script_fingerprints.py [PACKAGE ...]          add the packages' fingerprints to the list
    python tools/script_fingerprints.py --fresh [PACKAGE ...]  make the list from the packages alone
    python tools/script_fingerprints.py --check PACKAGE ...    count each package's compiled scripts not on the list

A PACKAGE is a package's path or its file name in the packages folder (tools/workspace.py); none given, every package
there. Adding keeps the fingerprints already listed, so that every release and edition of a game stays recognized
after its packages are gone; --fresh is for a list made again from every supported release's packages.
"""

import hashlib
import json
import os
import sys
import zipfile

import workspace

sys.path.insert(0, os.path.join(workspace.REPO, "krolmeister-extract", "src"))
from krolmeister_extract import cif, ciftree, lzss  # noqa: E402

LIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "core", "data", "script-fingerprints.txt")
SIGNATURE = b"\x1bLua"
DIGEST_BYTES = 16
HEAD = """\
# The fingerprints of the released games' compiled scripts, made by tools/script_fingerprints.py from the games'
# packages: the first 16 bytes of the SHA-256 of each script, in hexadecimal, one to a line, in order. Compiled scripts
# a package holds are checked against these; others need the player's go-ahead before the game opens.
"""


def fingerprint(data):
    return hashlib.sha256(data).hexdigest()[:DIGEST_BYTES * 2]


def _standalone(raw):
    """A standalone CIF file's body, as the engine reads it."""
    try:
        return cif.CifFile.parse(raw).data
    except Exception:  # noqa: BLE001 - a file the engine cannot read gives it no script either
        return b""


def _entry(entry):
    """An archive entry's unpacked body if it is a compiled script, else its first bytes at most."""
    source = entry._source  # noqa: SLF001 - (buffer, offset, stored size, size, compressed)
    if source is not None and source[4]:
        buf, off, stored_size, size, _ = source
        if size < 4:
            return b""
        try:
            head = lzss.decompress(bytes(buf[off:off + min(stored_size, 64)]), 4)
            if len(head) == 4 and head != SIGNATURE:
                return b""
        except (ValueError, IndexError):
            pass
    return entry.data


def lua_package(z):
    """Whether a package's game is one whose scripts the engine runs (all but the Sikes engine's)."""
    try:
        return (json.loads(z.read("manifest.json")).get("engine") or {}).get("name") != "sikes"
    except (KeyError, ValueError):
        return True


def scripts(path):
    """The fingerprint of every compiled script in a package, as a set."""
    out = set()
    with zipfile.ZipFile(path) as z:
        if not lua_package(z):
            return out
        for name in z.namelist():
            folder, _, leaf = name.partition("/")
            ending = leaf.rsplit(".", 1)[-1].lower() if "." in leaf else ""
            if folder == "ciftree" and ending in ("dat", "cal"):
                try:
                    tree = ciftree.CifTree.parse(z.read(name))
                except Exception:  # noqa: BLE001
                    continue
                bodies = (_entry(entry) for entry in tree.entries)
            elif folder == "ciftree" and ending == "cif":
                bodies = (_standalone(z.read(name)),)
            elif folder in ("font", "art", "iff"):
                bodies = (z.read(name),)
            else:
                continue
            for body in bodies:
                if body[:4] == SIGNATURE:
                    out.add(fingerprint(body))
    return out


def listed():
    try:
        with open(LIST, encoding="utf-8") as f:
            return {line.strip() for line in f if line.strip() and not line.startswith("#")}
    except OSError:
        return set()


def package_paths(names):
    folder = workspace.PACKAGES
    if not names:
        return sorted(os.path.join(folder, n) for n in os.listdir(folder) if n.endswith(".krolpkg"))
    return [n if os.path.exists(n) else os.path.join(folder, n) for n in names]


def main(argv):
    fresh = "--fresh" in argv
    check = "--check" in argv
    paths = package_paths([a for a in argv if not a.startswith("--")])
    known = listed()
    if check:
        unknown_total = 0
        for path in paths:
            found = scripts(path)
            unknown = len(found - known)
            unknown_total += unknown
            print("%s: %d compiled scripts, %d not on the list" % (os.path.basename(path), len(found), unknown), flush=True)
        return 1 if unknown_total else 0
    made = set() if fresh else set(known)
    for path in paths:
        found = scripts(path)
        print("%s: %d compiled scripts" % (os.path.basename(path), len(found)), flush=True)
        made |= found
    with open(LIST, "w", encoding="utf-8", newline="\n") as f:
        f.write(HEAD)
        for line in sorted(made):
            f.write(line + "\n")
    print("%d fingerprints in %s" % (len(made), os.path.normpath(LIST)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
