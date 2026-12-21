# Part of the Krolmeister Project (2019-2026).
"""The scene sweep of a chunk-engine game: every scene opened in turn with krolrun, going on past a scene that stops
the run.

    python tests/run_chunk_sweep.py PACKAGE OUT_DIR [SCENES_FILE] [--wait MS] [--tools DIST]

PACKAGE is a package's path, or its name in the packages folder (tools/workspace.py). SCENES_FILE lists the scenes to
open, one number a line; without it, every scene the engine's facts report holds a record of (krolrun's "facts"), in
order. Each scene is given MS of play (800). The tool is krolrun from DIST (tools/workspace.py's WINDOWS_TEST_TOOLS by
default), or the one KROLRUN names in the environment (a frozen copy, so that a whole sweep runs on one build).

Writes OUT_DIR/sweep.log (all of krolrun's output) and prints, for each scene, what the engine said that looks like a
fault, then a count line "N scenes, M with something said". A scene that stops the run is said so and the sweep goes
on from the next.
"""
import os
import re
import subprocess
import sys

TESTS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(TESTS), "tools"))
import workspace  # noqa: E402

# ("ends here": the engine ending the game where the original program ends. "not in the package": a sound the package
# lacks, which in a scene play reaches would be this project's mistake.)
FAULT = re.compile(r"could not|not run yet|error|stopped|no picture|no sound|not built|cannot|unknown|missing|ends here|"
                   r"not in the package", re.I)


def facts_scenes(krolrun, package, out):
    """Every scene the facts report holds a record of, in order."""
    script = os.path.join(out, "facts-script.txt")
    with open(script, "w", encoding="utf-8", newline="\n") as f:
        f.write("facts\n")
    subprocess.run([krolrun, package, out, script], capture_output=True, text=True, errors="replace")
    scenes = set()
    for line in open(os.path.join(out, "facts.txt"), encoding="utf-8", errors="replace"):
        m = re.match(r"(\d+) \d+ \d+ \|", line)
        if m:
            scenes.add(int(m.group(1)))
    return [str(s) for s in sorted(scenes)]


def main(argv):
    wait, tools = "800", workspace.WINDOWS_TEST_TOOLS
    for flag in ("--wait", "--tools"):
        if flag in argv:
            at = argv.index(flag)
            if flag == "--wait":
                wait = argv[at + 1]
            else:
                tools = argv[at + 1]
            del argv[at:at + 2]
    if len(argv) < 2:
        print(__doc__)
        return 2
    package, out = workspace.package_path(argv[0]), os.path.abspath(argv[1])
    krolrun = os.environ.get("KROLRUN") or os.path.join(tools, "krolrun.exe")
    os.makedirs(out, exist_ok=True)
    if len(argv) > 2:
        scenes = [s.strip() for s in open(argv[2]) if s.strip()]
    else:
        scenes = facts_scenes(krolrun, package, out)
    log = open(os.path.join(out, "sweep.log"), "w", encoding="utf-8")
    faults = {}
    at = 0
    while at < len(scenes):
        script = os.path.join(out, "part.txt")
        with open(script, "w") as f:
            for s in scenes[at:]:
                f.write("scene %s\nwait %s\n" % (s, wait))
        run = subprocess.run([krolrun, package, out, script], capture_output=True, text=True, errors="replace")
        text = run.stdout + run.stderr
        log.write(text)
        log.flush()
        current = None
        reached = at
        for line in text.splitlines():
            m = re.match(r"> scene (\d+)", line)
            if m:
                current = m.group(1)
                reached = scenes.index(current, reached)
                continue
            if current and FAULT.search(line) and not line.startswith(">"):
                faults.setdefault(current, []).append(line.strip())
        if run.returncode == 0:
            break
        # (The run stopped at the scene it reached last: that scene is a fault of its own; the sweep goes on after it.)
        at = reached + 1
        print("stopped at scene %s; going on from the next" % scenes[reached], flush=True)
    for scene, lines in faults.items():
        print("S%s:" % scene)
        for line in sorted(set(lines)):
            print("   ", line[:220])
    print("%d scenes, %d with something said" % (len(scenes), len(faults)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
