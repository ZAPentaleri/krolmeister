"""Part of the Krolmeister Project (2019-2026).

Proves that a build holds the engines of its flavor (DD-049) and no others: a NEO build nothing of the emulation
engines, an EMU build nothing of NEO. Every file of each build named is read whole (an Android package's files read
from inside it, its native libraries and its app code among them), and searched for names only one side has: the
emulation engines' own Lua (the Lua engine's prelude and framework are in the engine as text) and their messages, and
NEO's runtime (in the engine as text) and its messages; in an Android native library, the engines' classes by name too. In a shrunk Android release the app's own code for the original
games (the modern view, the package browser) is searched for too; a debug build is not shrunk and keeps that code
unreached, so only its engines are searched.

    python tools/check_flavors.py                    (the latest NEO builds: android-neo, windows-neo, and the NEO
                                                      player in web-site's neo/)
    python tools/check_flavors.py --neo PATH...      (NEO builds: no emulation, all of NEO found)
    python tools/check_flavors.py --emu PATH...      (EMU builds: no NEO, all of the emulation engines found)
    python tools/check_flavors.py --mono PATH...     (MONO builds: both found, which shows that the search finds what
                                                      it looks for)

A NEO build must show every NEO name and an EMU build every emulation name, so that a build the search cannot read
(a compressed one, say) fails rather than passes. The exit code is 0 when the builds are as they should be, 1 when not,
2 when there is nothing to check.
"""
import os
import sys

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(TOP), "krolmeister-engine", "tools"))
import workspace  # noqa: E402
from check_no_authoring import files_of  # noqa: E402

# What only the emulation engines hold (each found in a MONO build).
EMULATION = (
    b"function krol_start",                              # the Lua engine's own Lua (lua/prelude, lua/framework)
    b"The game's boot data is missing its summary.",     # the chunk engine (chunk/engine/engine_boot.cpp)
)
# What only NEO holds.
NEO = (
    b"function R.unserialize",                           # NEO's runtime (neo/runtime/01_preface.lua)
    b"NEO's runtime could not be started",               # NEO's engine (neo/neogame.cpp)
)
# The Android app's own code for the original games, in a shrunk release (classes*.dex): the package browser, kept by
# name in a manifest that has it, and the modern view's reading of what the engine reports.
EMULATION_APP = (
    b"Lnet/zoetrophy/krolmeister/BrowserActivity;",
    b"replyInks",
)
# The engines' classes by their names in an Android native library's table of names (lib/*/*.so).
EMULATION_LIBRARY = (b"N4krol3lua7LuaGame", b"N4krol4game6Engine")
NEO_LIBRARY = (b"N4krol3neo7NeoGame",)
NEO_CLIENTS = ("android-neo", "windows-neo", "web-site")


def shrunk_android(path):
    return path.lower().endswith(".apk") and "-debug" not in os.path.basename(path).lower()


def android_part(path, name):
    """What part of an Android package a file is: "dex" (the app's code), "so" (a native library) or ""."""
    if "!" not in name:
        return ""
    inner = name.rsplit("!", 1)[-1]
    return "dex" if inner.startswith("classes") and inner.endswith(".dex") else "so" if inner.endswith(".so") else ""


def found_in(path, marks):
    """{mark: [file, ...]} of the marks found in a build (the app-code marks only in an Android package's code, the
    library marks only in its native libraries)."""
    out = {}
    for name, data in files_of(path):
        part = android_part(path, name)
        for m in marks:
            if (m in EMULATION_APP) != (part == "dex") or (m in EMULATION_LIBRARY + NEO_LIBRARY and part != "so"):
                continue
            if m in data:
                out.setdefault(m, []).append(name)
    return out


def latest_neo():
    sys.path.insert(0, os.path.join(TOP, "tools"))
    import build_clients  # noqa: E402
    paths = [p for p in (build_clients.latest(c) for c in NEO_CLIENTS) if p]
    return [os.path.join(p, "neo") if p.endswith("-web-site") else p for p in paths]


def check(path, kind):
    """Problems with one build of a flavor ("neo", "emu", "mono"), as lines; none when it is as it should be."""
    app = EMULATION_APP if shrunk_android(path) else ()
    android = path.lower().endswith(".apk")
    emulation = EMULATION + (EMULATION_LIBRARY if android else ())
    neo = NEO + (NEO_LIBRARY if android else ())
    hits = found_in(path, emulation + neo + app)
    has = lambda marks: [m for m in marks if m in hits]  # noqa: E731
    lacks = lambda marks: [m for m in marks if m not in hits]  # noqa: E731
    lines = []
    if kind == "neo":
        for m in has(emulation + app):
            lines.append("  emulation: %s in %s" % (m.decode(), ", ".join(os.path.basename(w) for w in hits[m][:4])))
        for m in lacks(neo):
            lines.append("  NEO not found: %s" % m.decode())
    elif kind == "emu":
        for m in has(neo):
            lines.append("  NEO: %s in %s" % (m.decode(), ", ".join(os.path.basename(w) for w in hits[m][:4])))
        for m in lacks(emulation):
            lines.append("  emulation not found: %s" % m.decode())
    else:
        for m in lacks(emulation + neo + app):
            lines.append("  not found: %s" % m.decode())
    return lines


def main(argv):
    kinds = [k for k in ("neo", "emu", "mono") if "--" + k in argv]
    if len(kinds) > 1:
        print("one of --neo, --emu, --mono")
        return 2
    kind = kinds[0] if kinds else "neo"
    paths = [a for a in argv if not a.startswith("--")] or ([] if kinds else latest_neo())
    if not paths:
        print("nothing to check")
        return 2
    bad = 0
    for path in paths:
        shown = os.path.relpath(path, workspace.WORKSPACE) if path.startswith(workspace.WORKSPACE) else path
        lines = check(path, kind)
        if lines:
            bad += 1
            print("NOT A %s BUILD: %s" % (kind.upper(), shown))
            for line in lines:
                print(line)
        else:
            print("%s build: %s%s" % (kind.upper(), shown, " (app code too)" if shrunk_android(path) else ""))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
