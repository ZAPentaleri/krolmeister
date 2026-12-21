# Part of the Krolmeister Project (2019-2026).
"""The smoke floor's client layer (see tools/smoke_floor.py for the engine layer): for one platform, one script per
engine family (smoke-FAMILY.txt in the scripts folder, the family's underscores written as hyphens: --scripts DIR, or
the folder configured in tools/workspace.py, harness_scripts; make_smoke_scripts.py writes them from the engine's own
places), each checking in the client as
built: the pointer is visible, typing with the app's keys works (Shift + letters), and the game keeps moving after the
app is paused and resumed.

    cd krolmeister-emu/tests
    python -m client_harness.smoke_clients PLATFORM [--build VERSION] [--only FAMILY,...] [--scripts DIR]

PLATFORM is windows, web or android. Each script is run with the harness (python -m client_harness PLATFORM SCRIPT
--run smoke-PLATFORM-FAMILY), one after another. A script's lines "note smoke: CHECK" open the part of it that is that
check's (pointer, typing, pause); a failed step counts against the check whose part it stands in, and a step that
stopped the script leaves the checks after it "not reached". A part opened by "note smoke: CHECK n/a WHY" is that
check's "n/a" with its reason; "note smoke: CHECK todo WHY", a check the script does not drive yet.

The results go to the data folder's keep/smoke/clients-PLATFORM.json: per family, its script, the run's folder, the build, and each
check's status (pass, fail, n/a, not reached) with the failed steps. Runs on the screen are announced by the harness
itself (krolmeister-emu/tests/announce.py).
"""

import datetime
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TESTS = os.path.dirname(HERE)
EMU = os.path.dirname(TESTS)
sys.path.insert(0, os.path.join(os.path.dirname(EMU), "krolmeister-engine", "tools"))
import workspace  # noqa: E402

DATA = workspace.DATA
FAMILIES = {
    # family: (script, the titles it stands for)
    # slot_saves: games that keep saved games in slots on a screen of their own; scripted_interface: Lua games whose
    # interface their scripts build, without the panel library, behind a title menu of their own.
    "slot_saves": ("smoke-slot-saves", ["V01", "1", "2"]),
    "chunk": ("smoke-chunk", [str(n) for n in range(3, 16)]),
    "panels": ("smoke-panels", ["16", "17", "18"]),
    "lua": ("smoke-lua", ["19", "20", "21", "22", "23", "24", "25", "01R"]),
    "dossier": ("smoke-dossier", ["D01", "D02"]),
    "scripted_interface": ("smoke-scripted-interface", ["26", "27", "28", "29", "30", "31", "32"]),
}
CHECKS = ["pointer", "typing", "pause"]


def parts(script_path):
    """For each check, the script's line numbers that are its part, and its n/a reason if the part says so."""
    owner, out, na = None, {c: set() for c in CHECKS}, {}
    for n, line in enumerate(open(script_path, encoding="utf-8"), 1):
        m = re.match(r"\s*note smoke: (\w+)(?: (n/a|todo) (.*))?", line)
        if m and m.group(1) in CHECKS:
            owner = m.group(1)
            if m.group(2):
                na[owner] = (m.group(2), m.group(3).strip())
            continue
        if owner:
            out[owner].add(n)
    return out, na


def run_family(platform, family, build, scripts):
    script = os.path.join(scripts, FAMILIES[family][0] + ".txt")
    name = "smoke-%s-%s" % (platform, family)
    command = [sys.executable, "-m", "client_harness", platform, script, "--run", name]
    if build:
        command += ["--build", build]
    code = subprocess.run(command, cwd=TESTS).returncode
    folder = os.path.join(DATA, "temp", "harness", name)
    try:
        summary = json.load(open(os.path.join(folder, "summary.json"), encoding="utf-8"))
    except (OSError, ValueError):
        summary = {"failed": ["the harness wrote no summary (exit %d)" % code]}
    lines, na = parts(script)
    failed = summary.get("failed", [])
    stopped_at = None
    checks = {}
    for f in failed:
        m = re.match(r"line (\d+): (\w+)", f)
        if m and m.group(2) not in ("same", "differ", "reject"):
            stopped_at = int(m.group(1))
    for c in CHECKS:
        if c in na:
            checks[c] = {"status": na[c][0], "why": na[c][1]}
            continue
        mine = [f for f in failed if re.match(r"line (\d+):", f) and int(re.match(r"line (\d+):", f).group(1)) in lines[c]]
        if mine:
            checks[c] = {"status": "fail", "why": "; ".join(mine)[:400]}
        elif stopped_at is not None and lines[c] and min(lines[c]) > stopped_at:
            checks[c] = {"status": "not reached", "why": "the script stopped at line %d" % stopped_at}
        elif not lines[c]:
            checks[c] = {"status": "not reached", "why": "the script has no part for it"}
        else:
            checks[c] = {"status": "pass", "why": ""}
    return {"script": os.path.basename(script),"run": os.path.relpath(folder, DATA).replace("\\", "/"),
            "titles": FAMILIES[family][1], "checks": checks, "failed_steps": failed}


def main(argv):
    if not argv or argv[0] not in ("windows", "web", "android"):
        print(__doc__)
        return 2
    platform, rest = argv[0], argv[1:]
    build = None
    only = list(FAMILIES)
    if "--build" in rest:
        build = rest[rest.index("--build") + 1]
    if "--only" in rest:
        only = [f for f in rest[rest.index("--only") + 1].split(",") if f in FAMILIES]
    scripts = os.path.abspath(rest[rest.index("--scripts") + 1]) if "--scripts" in rest else workspace.HARNESS_SCRIPTS
    if not scripts or not os.path.isdir(scripts):
        print("no scripts folder: give --scripts DIR, or configure harness_scripts (tools/workspace.py)")
        return 2
    path =os.path.join(DATA, "keep", "smoke", "clients-%s.json" % platform)
    try:
        result = json.load(open(path, encoding="utf-8"))
    except (OSError, ValueError):
        result = {"platform": platform, "families": {}}
    worst = 0
    for family in only:
        got = run_family(platform, family, build, scripts)
        got["made"] = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
        got["build"] = build or "newest"
        result["families"][family] = got
        bad = [c for c, v in got["checks"].items() if v["status"] not in ("pass", "n/a")]
        print("%s %s: %s" % (platform, family, "pass" if not bad else "short: " + ", ".join(bad)), flush=True)
        worst = worst or (1 if bad else 0)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            json.dump(result, f, indent=1)
            f.write("\n")
    return worst


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
