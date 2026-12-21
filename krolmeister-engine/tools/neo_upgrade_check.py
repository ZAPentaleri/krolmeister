"""Part of the Krolmeister Project (2019-2026).

Checks that a NEO game's saves carry over to its next version: a general test for any game with a walkthrough.

1. The game as it is (version V) plays its walkthrough partway and saves (slot 1). The place is a flag the walkthrough
   expects to be set, about halfway through.
2. A copy becomes version V+1 (its minor number raised) with that flag renamed in every script, and an upgrade step
   in its manifest that renames it for saves before V+1, as the NEO editor writes one; both are packed.
3. Version V+1 loads the save of V, finds the flag under its new name (and not its old), and plays the rest of the
   walkthrough (the flag's name changed in it too) to the end; then saves in slot 2.
4. Version V refuses the save of V+1, and says why.

Where the rest cannot go on from a save made at that place (a conversation open, a line expected that was said
before), the next earlier flag is tried, up to five.

    python tools/neo_upgrade_check.py GAME_FOLDER OUT --krolneo EXE [--fonts FOLDER] [--runtime FOLDERS]
                                      [--script WALKTHROUGH] [--flag NAME]

GAME_FOLDER's tests/walkthrough.txt unless --script names another. OUT gets the packages, the scripts and the logs.
"""
import json
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import neo_pack  # noqa: E402

FONTS = os.path.join(os.path.dirname(HERE), "core", "third_party", "fonts")


def raised(version):
    parts = [int(x) if x.isdigit() else 0 for x in str(version).split(".")] + [0, 0, 0]
    return "%d.%d.0" % (parts[0], parts[1] + 1)


def word(name):
    return re.compile(r"(?<![A-Za-z0-9_])" + re.escape(name) + r"(?![A-Za-z0-9_])")


def play(opts, package, lines, saves, out, name):
    script = os.path.join(out, name + ".txt")
    with open(script, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    args = [opts["--krolneo"], package, "--script", script, "--fonts", opts.get("--fonts") or FONTS, "--saves", saves,
            "--shots", out]
    if opts.get("--runtime"):
        args += ["--runtime", opts["--runtime"]]
    result = subprocess.run(args, capture_output=True, text=True, errors="replace")
    log = result.stdout + result.stderr
    with open(os.path.join(out, name + ".log"), "w", encoding="utf-8", newline="\n") as f:
        f.write(log)
    return result.returncode, log


def attempt(opts, game, out, lines, at, flag):
    """One try with the save made at line `at` (the line expecting `flag`). Gives (passed, report)."""
    new = flag + "_renamed"
    out = os.path.join(out, flag)
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(game, "manifest.json"), encoding="utf-8") as f:
        manifest = json.load(f)
    v1, v2 = manifest["version"], raised(manifest["version"])
    pkg1 = os.path.join(out, "v1.krolpkg")
    if neo_pack.pack(game, pkg1) != 0:
        return False, "version %s could not be packed" % v1
    # (The next version: the flag renamed in every script, the upgrade step that carries it over.)
    copy = os.path.join(out, "v2")
    shutil.copytree(game, copy, ignore=shutil.ignore_patterns("tests", "__pycache__", "*.py", "*.pyc", "build"), dirs_exist_ok=True)
    pattern = word(flag)
    changed = 0
    for here, _, names in os.walk(copy):
        for n in names:
            if n.endswith(".lua"):
                path = os.path.join(here, n)
                with open(path, encoding="utf-8") as f:
                    text = f.read()
                text2, count = pattern.subn(new, text)
                if count:
                    changed += count
                    with open(path, "w", encoding="utf-8", newline="\n") as f:
                        f.write(text2)
    if not changed:
        return False, "the flag %s is in none of the scripts" % flag
    manifest2 = dict(manifest, version=v2)
    manifest2["upgrades"] = list(manifest.get("upgrades") or []) + [{"to": v2, "rename": {"flags": {flag: new}}}]
    with open(os.path.join(copy, "manifest.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(manifest2, f, indent=2, ensure_ascii=False)
        f.write("\n")
    pkg2 = os.path.join(out, "v2.krolpkg")
    if neo_pack.pack(copy, pkg2) != 0:
        return False, "version %s could not be packed" % v2
    saves = os.path.join(out, "saves")
    code, log = play(opts, pkg1, lines[:at + 1] + ["test save 1"], saves, out, "1-save-%s" % v1)
    if code != 0 or "saved: slot 1" not in log:
        return False, "version %s did not play to the save (see 1-save-%s.log)" % (v1, v1)
    rest = [pattern.sub(new, l) for l in lines[at + 1:] if l.strip() != "state"]
    code, log = play(opts, pkg2, ["wait 300", "test load 1", "expect flag %s true" % new, "expect flag %s nil" % flag] + rest +
                     ["test save 2"], saves, out, "2-load-%s" % v2)
    if "save upgraded: %s -> %s" % (v1, v2) not in log:
        return False, "version %s did not upgrade the save of %s (see 2-load-%s.log)" % (v2, v1, v2)
    if code != 0:
        failed = re.search(r"FAILED line \d+: .*", log)
        return False, "version %s loaded the save but the rest stopped: %s" % (v2, failed.group(0) if failed else "code %d" % code)
    code, log = play(opts, pkg1, ["wait 300", "test load 2"], saves, out, "3-refuse-%s" % v1)
    if "could not load: slot 2: " not in log or ("newer than this one" not in log):
        return False, "version %s did not refuse the save of %s (see 3-refuse-%s.log)" % (v1, v2, v1)
    return True, "flag %s: saved in %s at line %d, carried over to %s as %s, played to the end; %s refused the save of %s" % (
        flag, v1, at + 1, v2, new, v1, v2)


def main(argv):
    if len(argv) < 2 or argv[0].startswith("-"):
        print(__doc__)
        return 2
    game, out = os.path.abspath(argv[0]), os.path.abspath(argv[1])
    opts = dict(zip(argv[2::2], argv[3::2]))
    if not opts.get("--krolneo"):
        print("--krolneo names the test tool")
        return 2
    script = opts.get("--script") or os.path.join(game, "tests", "walkthrough.txt")
    with open(script, encoding="utf-8") as f:
        lines = [l.rstrip("\r\n") for l in f]
    marks = [(i, m.group(1)) for i, l in enumerate(lines) for m in [re.match(r"\s*expect flag (\S+) true\s*$", l)] if m]
    if opts.get("--flag"):
        marks = [x for x in marks if x[1] == opts["--flag"]]
    half = len(lines) // 2
    tries = [x for x in marks if x[0] <= half][::-1][:5] or marks[:1]
    os.makedirs(out, exist_ok=True)
    for at, flag in tries:
        passed, report = attempt(opts, game, out, lines, at, flag)
        print(("PASS " if passed else "try  ") + report)
        if passed:
            return 0
    print("FAIL: no save place carried over")
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
