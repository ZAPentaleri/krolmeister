"""Part of the Krolmeister Project (2019-2026).

Packs a NEO game's folder into a package for manual distribution: one uncompressed ZIP (docs/spec/
neo-package-format.md) named NAME.krolpkg, which every Krolmeister client with NEO opens as it opens the supported
games' packages. The folder's manifest is checked first; the game's own tools and tests are left out (Python
scripts, a "tests" folder, hidden files).

    python tools/neo_pack.py FOLDER [OUT.krolpkg]     OUT defaults to FOLDER's name beside it
"""
import json
import os
import sys
import zipfile

LEFT_OUT_FOLDERS = {"tests", "__pycache__", "build"}
LEFT_OUT_ENDINGS = (".py", ".pyc")
# (The NEO editor's own project file, whose game is already in the folder beside it, and the clue board, a plan for
# writers.)
LEFT_OUT_FILES = {"neo-project.json", "clue-board.json"}


def check(folder):
    """The manifest read and checked; a list of troubles (empty when it is fit to pack)."""
    troubles = []
    path = os.path.join(folder, "manifest.json")
    try:
        with open(path, encoding="utf-8") as f:
            manifest = json.load(f)
    except (OSError, ValueError) as e:
        return None, ["manifest.json cannot be read: %s" % e]
    if manifest.get("format") != "krolmeister-neo":
        troubles.append('manifest: "format" must be "krolmeister-neo"')
    for key in ("id", "title", "version", "start"):
        if not manifest.get(key):
            troubles.append('manifest: "%s" is missing' % key)
    if manifest.get("engine", "neo") != "neo":
        troubles.append('manifest: "engine" must be "neo"')
    main = manifest.get("main", "main.lua")
    if not os.path.isfile(os.path.join(folder, main)):
        troubles.append("the main script %s is missing" % main)
    for key in ("icon",):
        if manifest.get(key) and not os.path.isfile(os.path.join(folder, manifest[key])):
            troubles.append("the %s %s is missing" % (key, manifest[key]))
    return manifest, troubles


def members(folder):
    out = []
    for root, dirs, files in os.walk(folder):
        dirs[:] = sorted(d for d in dirs if d not in LEFT_OUT_FOLDERS and not d.startswith("."))
        for name in sorted(files):
            if name.startswith(".") or name.endswith(LEFT_OUT_ENDINGS) or (root == folder and name in LEFT_OUT_FILES):
                continue
            full = os.path.join(root, name)
            out.append((full, os.path.relpath(full, folder).replace(os.sep, "/")))
    return out


def pack(folder, out):
    manifest, troubles = check(folder)
    if troubles:
        for t in troubles:
            print("not packed: " + t)
        return 1
    # (manifest.json first, then the rest in order; stored, not compressed: the engine reads members in place.)
    files = members(folder)
    files.sort(key=lambda m: (m[1] != "manifest.json", m[1]))
    with zipfile.ZipFile(out, "w", compression=zipfile.ZIP_STORED) as z:
        for full, name in files:
            info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_STORED
            with open(full, "rb") as f:
                z.writestr(info, f.read())
    print("packed %s %s (%d files): %s" % (manifest["title"], manifest["version"], len(files), out))
    return 0


def main(argv):
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__)
        return 2
    folder = os.path.abspath(argv[0])
    out = argv[1] if len(argv) > 1 else folder.rstrip("\\/") + ".krolpkg"
    return pack(folder, out)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
