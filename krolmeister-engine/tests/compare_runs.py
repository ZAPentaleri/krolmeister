# Part of the Krolmeister Project (2019-2026).

"""Compares two run_links result folders test by test and says in one line whether anything got worse.

    python compare_runs.py OLD_DIR NEW_DIR [--rerun-old-build DIR]

Prints one verdict line, "no regressions (N compared, M better)" or "REGRESSIONS: K", then at most 20 lines that
group the tests which passed in OLD_DIR and do not in NEW_DIR by their result text and kind of record. The exit
code is 0 with no regressions and 1 with some (2 if a folder cannot be read).

A test is "not passing" as run_links.py counts it: anything but "pass", "cannot be set..." and "not a fair test...".
Only tests in both folders are compared.

--rerun-old-build DIR runs just the regressed tests again on an older native build (DIR is a folder of its tools,
such as a frozen copy of build-dirs/windows/dist-tests; it becomes KROL_NATIVE_DIR), with run_links.py --again on a copy
of NEW_DIR without its pictures, made in NEW_DIR/old-build-check. The regressions that fail there too are marked
"already there": the build under test did not cause them. The copy is left in place for inspection.
"""

import csv
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MOST_LINES = 20
CARRIED = ("link-tests.json", "records.json", "facts.txt", "summary.txt", "results.tsv")


def not_passing(verdict):
    return verdict != "pass" and not verdict.startswith("cannot be set") and not verdict.startswith("not a fair test")


def read_results(folder):
    path = os.path.join(folder, "results.tsv")
    if not os.path.isfile(path):
        sys.exit("no results.tsv in " + folder)
    with open(path, encoding="utf-8", newline="") as f:
        return {r["test"]: r for r in csv.DictReader(f, delimiter="\t")}


def package_of(folder):
    """The package name a run_links folder was made for (the first line of its summary)."""
    try:
        with open(os.path.join(folder, "summary.txt"), encoding="utf-8") as f:
            return f.readline().split(":", 1)[1].split(",")[0].strip()
    except (OSError, IndexError):
        return ""


def rerun_on_old_build(new_dir, old_build, new, regressed):
    """Runs the regressed tests on the older build. Returns the set of those that do not pass there."""
    work = os.path.join(new_dir, "old-build-check")
    os.makedirs(work, exist_ok=True)
    for name in CARRIED:
        if os.path.isfile(os.path.join(new_dir, name)):
            shutil.copyfile(os.path.join(new_dir, name), os.path.join(work, name))
    # Every test but the regressed ones is written as passing, so that --again runs only the regressed ones.
    with open(os.path.join(work, "results.tsv"), encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f, delimiter="\t")
        fields, rows = reader.fieldnames, list(reader)
    for r in rows:
        if r["test"] not in regressed:
            r["result"] = "pass"
    with open(os.path.join(work, "results.tsv"), "w", encoding="utf-8", newline="\n") as f:
        out = csv.DictWriter(f, fieldnames=fields, delimiter="\t", lineterminator="\n")
        out.writeheader()
        out.writerows(rows)
    package = package_of(new_dir)
    if not package:
        sys.exit("cannot tell the package of " + new_dir + " (no summary.txt)")
    env = dict(os.environ, KROL_NATIVE_DIR=os.path.abspath(old_build))
    done = subprocess.run([sys.executable, os.path.join(HERE, "run_links.py"), package, work, "--native", "--again"],
                          env=env, capture_output=True, text=True, errors="replace")
    with open(os.path.join(work, "rerun.log"), "w", encoding="utf-8") as f:
        f.write(done.stdout + done.stderr)
    if done.returncode != 0:
        print("the rerun on the old build ended with exit %d (see %s)" % (done.returncode, os.path.join(work, "rerun.log")))
    again = read_results(work)
    return {name for name in regressed if name in again and not_passing(again[name]["result"])}


def main():
    args = sys.argv[1:]
    old_build = None
    if "--rerun-old-build" in args:
        i = args.index("--rerun-old-build")
        old_build = args[i + 1]
        del args[i:i + 2]
    if len(args) != 2:
        sys.exit(__doc__)
    old_dir, new_dir = args
    old, new = read_results(old_dir), read_results(new_dir)
    common = [name for name in new if name in old]
    regressed, better = [], 0
    for name in common:
        before, after = old[name]["result"], new[name]["result"]
        if not not_passing(before) and not_passing(after):
            if before == "pass":
                regressed.append(name)
        elif not_passing(before) and not not_passing(after):
            better += 1
    already = set()
    if regressed and old_build:
        already = rerun_on_old_build(new_dir, old_build, new, set(regressed))
    if not regressed:
        print("no regressions (%d compared, %d better)" % (len(common), better))
        return 0
    print("REGRESSIONS: %d" % len(regressed))
    groups = {}
    for name in regressed:
        groups.setdefault((new[name]["result"], new[name]["kind of record"], name in already), []).append(name)
    lines = []
    for (result, kind, there), names in sorted(groups.items(), key=lambda kv: -len(kv[1])):
        lines.append("%5d  %s; record kind %s%s; e.g. %s" % (len(names), result[:90], kind, "; already there" if there else "",
                                                             " ".join(sorted(names)[:2])))
    for line in lines[:MOST_LINES - 1 if len(lines) > MOST_LINES else MOST_LINES]:
        print(line)
    if len(lines) > MOST_LINES:
        print("... and %d more groups" % (len(lines) - (MOST_LINES - 1)))
    if old_build:
        print("%d of %d also fail on the older build (already there)" % (len(already), len(regressed)))
    return 1


if __name__ == "__main__":
    sys.exit(main())
