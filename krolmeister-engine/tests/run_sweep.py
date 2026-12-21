# Part of the Krolmeister Project (2019-2026).

"""Open every numbered scene of a Lua-engine game for a moment and report any that complains unexpectedly.

    python run_sweep.py <package name or path> [--seconds N] [--allow SCENE,SCENE,... | --allow-file FILE]

Runs krollua's sweep (the WebAssembly build under Node, build-dirs/web/dist-tests/krollua.js): each numbered scene is
gone to in turn by the test aid and run for N seconds (1.5 if not said), and whatever the log says of it is
printed under its name. Opening a scene is not playing it; this only catches a scene that no longer loads, a
script that stops with an error, or a thing asked for that the engine does not have.

Some scenes complain for reasons that are the game's own (a picture it was shipped without, a helper script that
is not a scene, a hidden test screen, a scene that needs what play sets up before it). Such scenes may be allowed:
--allow SCENE,SCENE,... names them, or an allow-list file does (--allow-file FILE, or the one configured in
tools/workspace.py: KROL_SWEEP_ALLOWED or "sweep_allowed"). The file has one line per package, its name, a tab and
its scenes (S1090,S4300,...); text after a "#" is a note. The test passes if no other scene complains.
It takes about three minutes.
"""

import os
import subprocess

import local_tools
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def read_allowed(path, package):
    """The scenes the allow-list file allows for the package (by its name), as one text "S1,S2,..."; "" if none."""
    if not path or not os.path.isfile(path):
        return ""
    name = os.path.splitext(os.path.basename(package))[0]
    for line in open(path, encoding="utf-8"):
        line = line.split("#", 1)[0].strip()
        if "\t" in line or " " in line:
            key, _, scenes = line.replace("\t", " ").partition(" ")
            if key.strip() == name:
                return scenes.strip()
    return ""


def main():
    local_tools.take_native_flag(sys.argv)  # (--native: the Windows build of the tool, not the WebAssembly one)
    args = sys.argv[1:]
    seconds, allowed, allow_file = "1.5", None, local_tools.workspace.SWEEP_ALLOWED
    if "--seconds" in args:
        i = args.index("--seconds")
        seconds = args[i + 1]
        del args[i:i + 2]
    if "--allow" in args:
        i = args.index("--allow")
        allowed = args[i + 1]
        del args[i:i + 2]
    if "--allow-file" in args:
        i = args.index("--allow-file")
        allow_file = os.path.abspath(args[i + 1])
        del args[i:i + 2]
    if len(args) != 1:
        sys.exit(__doc__)
    if allowed is None:
        allowed = read_allowed(allow_file, args[0])
    package = local_tools.workspace.package_path(args[0]).replace("\\", "/")
    if not os.path.isfile(package):
        sys.exit("no package at " + package)
    package = local_tools.package(package).replace("\\", "/")  # (the run's own copy: see local_tools)
    allow = {name.strip().upper() for name in allowed.split(",") if name.strip()}
    result = subprocess.run(local_tools.command("krollua") + [package, "sweep", seconds], capture_output=True, text=True,
                            cwd=os.path.join(os.path.dirname(HERE), "core", "third_party"))
    lines = [line.strip() for line in result.stdout.splitlines() if line.strip()]
    if not lines or not lines[0].endswith("scenes"):
        sys.exit("FAIL: the sweep did not run: " + (result.stderr.strip() or "no output")[-300:])
    print(lines[0])
    unexpected, quiet = [], set(allow)
    for line in lines[1:]:
        scene = line.split(":", 1)[0].strip().upper()
        quiet.discard(scene)
        if scene not in allow:
            unexpected.append(line)
    for line in unexpected:
        print("FAIL  " + line[:300])
    for scene in sorted(quiet):
        print("note: %s is allowed to complain and did not" % scene)
    print("pass" if not unexpected else "%d unexpected complaints" % len(unexpected))
    sys.exit(0 if not unexpected else 1)


if __name__ == "__main__":
    main()
