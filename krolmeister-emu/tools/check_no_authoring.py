"""Part of the Krolmeister Project (2019-2026).

Proves that a build for players holds nothing of NEO's authoring aids (KROL_AUTHORING: the NEO editor's link to a
game playing, docs/spec/clients.md). Every file of each build named is read whole (an Android package's files read
from inside it, its native libraries among them), and searched for the names only the authoring aids have: the
runtime's part and its entry points (the runtime's Lua is in the engine as text), the engine's function the browser
worker calls, the shell's authoring parts and the messages of the editor's link. A build for players with none of
them passes; the authoring build (--authoring) must have them all, which shows that the search finds what it looks
for.

    python tools/check_no_authoring.py                  (the latest build of every client for players)
    python tools/check_no_authoring.py PATH...          (those builds: files, folders or .apk packages)
    python tools/check_no_authoring.py --authoring PATH (an authoring build: every name must be found)

The exit code is 0 when the builds are as they should be, 1 when not, 2 when there is nothing to check.
"""
import os
import sys
import zipfile

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(TOP), "krolmeister-engine", "tools"))
import workspace  # noqa: E402

# What only the authoring aids hold (each found in an authoring build: the runtime's Lua, the engine, the shell).
MARKS = (
    b"neo_author",          # the runtime's entry points (runtime/50_authoring_debug.lua)
    b"neo_author_hit",      # the engine's line breakpoints calling the runtime
    b"krolweb_author",      # the browser engine's function for the link (shell/krolweb.cpp)
    b"krol-author",         # the messages between the editor and the player (shell/page.js)
    b"authorFrame",         # the worker's reports each frame (shell/worker.js)
    b"author_breaks",       # the engine's host functions for the link (neogame.cpp)
    b"krolweb_babble",      # the browser engine's babble for the editor's Play beside a voice (shell/krolweb.cpp)
    b"krol-voice",          # the messages asking the player for a voice (shell/page.js)
)
# Of those, what each kind of authoring build must show (the browser build has all; a native one the engine's).
MARKS_ENGINE = (b"neo_author", b"neo_author_hit", b"author_breaks")
PLAYER_CLIENTS = ("android", "android-neo", "web", "web-site", "windows", "windows-neo", "linux")


def files_of(path):
    """(name, bytes) for each file of a build: a file, every file of a folder, every member of a package."""
    if os.path.isdir(path):
        for here, _, names in os.walk(path):
            for n in sorted(names):
                full = os.path.join(here, n)
                yield from files_of(full)
        return
    if path.lower().endswith((".apk", ".aab", ".zip")):
        with zipfile.ZipFile(path) as z:
            for info in z.infolist():
                if not info.is_dir():
                    yield path + "!" + info.filename, z.read(info)
        return
    with open(path, "rb") as f:
        yield path, f.read()


def found_in(path):
    """{mark: [file, ...]} of the marks found in a build."""
    out = {}
    for name, data in files_of(path):
        for m in MARKS:
            if m in data:
                out.setdefault(m, []).append(name)
    return out


def latest_players():
    sys.path.insert(0, os.path.join(TOP, "tools"))
    import build_clients  # noqa: E402
    out = []
    for client in PLAYER_CLIENTS:
        path = build_clients.latest(client)
        if path:
            out.append(path)
            if client == "web":
                served = path[:-len(".html")]
                if os.path.isdir(served):
                    out.append(served)
    return out


def main(argv):
    authoring = "--authoring" in argv
    paths = [a for a in argv if not a.startswith("--")] or ([] if authoring else latest_players())
    if not paths:
        print("nothing to check")
        return 2
    bad = 0
    for path in paths:
        hits = found_in(path)
        shown = os.path.relpath(path, workspace.WORKSPACE) if path.startswith(workspace.WORKSPACE) else path
        if authoring:
            wanted = MARKS if any(n.endswith((".js", ".html")) for n, _ in files_of(path)) else MARKS_ENGINE
            missing = [m.decode() for m in wanted if m not in hits]
            if missing:
                bad += 1
                print("NOT AN AUTHORING BUILD: %s lacks %s" % (shown, ", ".join(missing)))
            else:
                print("authoring build: %s holds the authoring aids (%d names found)" % (shown, len(hits)))
            continue
        if hits:
            bad += 1
            print("AUTHORING AIDS IN A PLAYER BUILD: %s" % shown)
            for m, where in sorted(hits.items()):
                print("  %s in %s" % (m.decode(), ", ".join(os.path.basename(w) for w in where[:4])))
        else:
            print("no authoring aids: %s" % shown)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
