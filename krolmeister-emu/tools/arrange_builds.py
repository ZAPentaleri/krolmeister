# Part of the Krolmeister Project (2019-2026).
"""Keeps each client's release folder short: the newest five versions of builds/<platform>/ (at the top of the
workspace, beside the repository folder) stay in that folder,
every older version is moved into builds/<platform>/older/. A version is every file
and folder named Krolmeister-X.Y.Z...; versions are compared by number. Nothing is deleted; a version found in
older/ that is among the newest five is moved back.

    python tools/arrange_builds.py            arrange android, android-neo, web, web-site, web-authoring, windows,
                                              windows-neo and linux
    python tools/arrange_builds.py --list     show what would move, move nothing

tools/build_clients.py runs it after every build.
"""
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))),
                                "krolmeister-engine", "tools"))
import workspace  # noqa: E402

BUILDS = workspace.BUILDS
PLATFORMS = ("android", "android-neo", "web", "web-site", "web-authoring", "windows", "windows-neo", "linux")
KEEP = 5
NAME = re.compile(r"^Krolmeister-(\d+)\.(\d+)\.(\d+)")


def versions(folder):
    """{version tuple: [entry names]} of the Krolmeister-X.Y.Z entries directly in folder."""
    out = {}
    if os.path.isdir(folder):
        for name in os.listdir(folder):
            m = NAME.match(name)
            if m:
                out.setdefault(tuple(int(g) for g in m.groups()), []).append(name)
    return out


def arrange(platform, dry=False):
    top = os.path.join(BUILDS, platform)
    older = os.path.join(top, "older")
    here, there = versions(top), versions(older)
    newest = sorted(set(here) | set(there), reverse=True)[:KEEP]
    moves = []
    for v, names in here.items():
        if v not in newest:
            moves += [(os.path.join(top, n), os.path.join(older, n)) for n in names]
    for v, names in there.items():
        if v in newest:
            moves += [(os.path.join(older, n), os.path.join(top, n)) for n in names]
    for src, dst in moves:
        if os.path.exists(dst):
            print("left in place (a copy is already there): " + src)
            continue
        if dry:
            print("would move %s -> %s" % (os.path.relpath(src, BUILDS), os.path.relpath(dst, BUILDS)))
            continue
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.move(src, dst)
    kept = ", ".join(".".join(map(str, v)) for v in newest)
    print("%s: newest %s kept; %d entries %s" % (platform, kept, len(moves), "to move" if dry else "moved"))


def main(argv):
    for p in PLATFORMS:
        arrange(p, dry="--list" in argv)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
