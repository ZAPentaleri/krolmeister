# Part of the Krolmeister Project (2019-2026).
"""The load check of a title (part of counting a title nominal; it plays nothing).

    python tools/load_check.py OUT_FOLDER TITLE [TITLE ...] [--tools DIST] [--ends] [--setup FILE] [--survey]

For each title (canonical id as in certify.py: 1 to 32, 01R, D01, D02, V01) the package in the packages folder
(tools/workspace.py) is checked
with the command-line test tools (core/src/testaids/loadcheck.h):
  - chunk engines: krolrun's script line "loadcheck": every picture, film, sound and chunk file decoded, every record
    of every scene read with the engine's readers (a record that fails or leaves bytes is listed), each scene entered
    for three frames, and every name a scene's chunks hold that looks like a file's looked for in the package;
  - Lua engines: krollua's "loadcheck": every picture, film, sound and sheet decoded, every script read by the
    interpreter, then every numbered scene gone to (its script, records and data loaded as the prelude does them)
    for 0.3 seconds, with what the log says of each.
The tools' own output is kept in OUT_FOLDER/<title>/ and a short summary per title printed. --tools names the folder
of the built tools (default build-dirs/windows/dist-tests at the top of the workspace, the build for tests); --ends decodes each film's first and
last frame only; --setup FILE (Lua engines) gives scenes the state normal play brings before them: lines
"SCENE<tab>LUA", the Lua run in the game's own state just before that scene is gone to (krollua's KROL_SCENE_SETUP).
Without --setup, a Lua title whose set-up file is in the set-ups folder, if one is configured (tools/workspace.py:
KROL_LOAD_SETUPS or "load_setups", a folder of setup-TITLE.txt files), is checked with that file, so the scenes that
stop only for want of play's state are not reported again; the summary line names the set-up used. --survey (chunk
engines) runs the load check with the content survey (KROL_SURVEY, its survey-*.txt kept beside loadcheck.txt) and
fails the title on any start-up chunk the package holds that the engine never looks for, apart from those settled as
unread (BOOT_UNREAD_SETTLED below).
The tools are test tools, built for Windows only and never into a client; this tool too.
"""

import json
import os
import subprocess
import sys
import zipfile

import workspace

EMU = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))  # (the engine's folder)
ROOT = os.path.dirname(os.path.dirname(EMU))
CLIENTS = os.path.join(os.path.dirname(EMU), "krolmeister-emu")
PACKAGES = workspace.PACKAGES
LUA_ENGINES = {"christensen"}  # (the engines that run Lua games, by the name a package gives)
# (The configured set-ups, one per title: setup-TITLE.txt; None when no folder is configured.)
SETUPS = workspace.LOAD_SETUPS


def default_setup(title):
    if not SETUPS:
        return None
    path = os.path.join(SETUPS, "setup-%s.txt" % title)
    return path if os.path.isfile(path) else None


def packages_by_title():
    out = {}
    for name in sorted(os.listdir(PACKAGES)):
        if not name.endswith(".krolpkg"):
            continue
        path = os.path.join(PACKAGES, name)
        with zipfile.ZipFile(path) as z:
            manifest = json.loads(z.read("manifest.json"))
        canonical = str(manifest["game"].get("canonical", "")).lstrip("0") or "0"
        if canonical[0].isalpha() or canonical.endswith("R"):
            canonical = str(manifest["game"]["canonical"])
        out[canonical] = (path, str((manifest.get("engine") or {}).get("name", "")))
    return out


# (--survey: the start-up chunks a package holds that the engine is settled to leave unread, by tag, each with why.
# Any other start-up chunk the engine never looks for fails the title.)
BOOT_UNREAD_SETTLED = {
    "CD": "the insert-the-disc screen: the packages run from the player's own copy, never a disc",
    "INTR": "read nowhere in the original",
    "SLID": "copied by the original, never read",
    "CANT": "copied by the original, never read",
    "TH1": "copied by the original, never read",
    "TH2": "copied by the original, never read",
    "TMOD": "the makers' test mode, left out by the owner's choice",
    "DSND": "copied by the original, never read",
    "SHUI": "the shared-art switch: no record of these games names it",
    "EVNT": "empty in every game that holds it",
    "SPUZ": "read where the puzzles' pieces are made, by going through the chunks, not by asking for its tag",
}


def boot_unread(folder):
    """The start-up chunks of the content survey in FOLDER (survey-chunks.txt, survey-tags.txt) the engine never
    looked for and that are not settled as unread: a list of (tag, size)."""
    chunks = os.path.join(folder, "survey-chunks.txt")
    tags = os.path.join(folder, "survey-tags.txt")
    if not (os.path.exists(chunks) and os.path.exists(tags)):
        return None
    asked = {line.split("\t")[0] for line in open(tags, encoding="latin-1").read().splitlines() if line}
    out = []
    for line in open(chunks, encoding="latin-1").read().splitlines():
        p = line.split("\t")
        if len(p) >= 4 and p[0] == "CHUNK" and p[1].upper() == "BOOT" and p[2] not in asked:
            if p[2] not in BOOT_UNREAD_SETTLED:
                out.append((p[2], int(p[3]) if p[3].isdigit() else 0))
    return out


def run(title, package, engine, out, tools, ends, setup=None, survey=False):
    folder = os.path.join(out, title)
    os.makedirs(folder, exist_ok=True)
    log = os.path.join(folder, "tool-output.txt")
    env = dict(os.environ)
    if survey:
        env["KROL_SURVEY"] = "1"
    else:
        env.pop("KROL_SURVEY", None)
    used = ""
    if engine in LUA_ENGINES:
        setup = setup or default_setup(title)
        if setup:
            env["KROL_SCENE_SETUP"] = setup
            used = "; set-up %s" % os.path.basename(setup)
        if ends:
            env["KROL_FILM_ENDS"] = "1"
        command = [os.path.join(tools, "krollua.exe"), package, "loadcheck"]
        cwd = os.path.join(EMU, "core", "third_party")  # (its fonts folder holds the stand-in typefaces)
    else:
        script = os.path.join(folder, "loadcheck-script.txt")
        with open(script, "w", encoding="utf-8") as f:
            f.write("loadcheck%s\n" % (" ends" if ends else ""))
        env["KROL_FONTS"] = os.path.join(EMU, "core", "third_party", "fonts")
        command = [os.path.join(tools, "krolrun.exe"), package, folder, script]
        cwd = folder
    with open(log, "w", encoding="utf-8", errors="replace") as f:
        code = subprocess.run(command, cwd=cwd, env=env, stdout=f, stderr=subprocess.STDOUT).returncode
    lines = open(log, encoding="utf-8", errors="replace").read().splitlines()
    if engine not in LUA_ENGINES and os.path.exists(os.path.join(folder, "loadcheck.txt")):
        lines += open(os.path.join(folder, "loadcheck.txt"), encoding="utf-8", errors="replace").read().splitlines()
    tried = [l[6:] for l in lines if l.startswith("tried ")]
    failed = [l for l in lines if l.startswith("FAILED ")]
    print("%s (engine %s): exit %d; tried %s; %d failures%s" % (title, engine, code, ", ".join(tried), len(failed),
                                                               used))
    if survey and engine not in LUA_ENGINES:
        unread = boot_unread(folder)
        if unread is None:
            print("%s: no content survey was written" % title)
            return max(code, 1)
        for tag, size in unread:
            print("%s: start-up chunk %s (%d bytes) is never looked for" % (title, tag, size))
        if unread:
            return max(code, 1)
    return code


def main(argv):
    ends = "--ends" in argv
    survey = "--survey" in argv
    argv = [a for a in argv if a not in ("--ends", "--survey")]
    tools = workspace.WINDOWS_TEST_TOOLS
    if "--tools" in argv:
        at = argv.index("--tools")
        tools = argv[at + 1]
        del argv[at:at + 2]
    setup = None
    if "--setup" in argv:
        at = argv.index("--setup")
        setup = os.path.abspath(argv[at + 1])
        del argv[at:at + 2]
    os.environ.pop("KROL_SCENE_SETUP", None)  # (only the set-up chosen here reaches the tools)
    if len(argv) < 2:
        print(__doc__)
        return 2
    out, titles = os.path.abspath(argv[0]), argv[1:]
    known = packages_by_title()
    worst = 0
    for title in titles:
        key = title.lstrip("0") if title.isdigit() else title
        if key not in known:
            print("%s: no package" % title)
            worst = 1
            continue
        package, engine = known[key]
        worst = max(worst, run(key, package, engine, out, tools, ends, setup, survey))
    return worst


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
