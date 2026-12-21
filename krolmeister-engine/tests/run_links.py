# Part of the Krolmeister Project (2019-2026).

"""Runs the link tests of a game and writes the results, the pictures and a page to review them on.

    python run_links.py <package name> <output folder> [--wasm] [--jobs N] [--seed N] [--render PERCENT] [--pictures]
                        [--first N] [--only-scene N] [--batch N] [--most-reruns N]
    python run_links.py <package name> <output folder> --again [--wasm] [--jobs N]

Every record of every scene that brings something about (a change of scene, a flag, an item,
the game won) is tested by itself: a new game, the record's conditions set one way and
another, its action done, and what follows compared with what should (see
make_link_tests.py). The tests run in a shuffled order; the share given by --render (default
0: none, to keep the disk free; --pictures makes it 1 per cent) runs with the screen drawn and
keeps three pictures, equally spaced from the start of the test to its end. Every test that
fails is run again that way, so that it has pictures too (--most-reruns, default 200, or 1500
with --pictures, bounds how many). The run refuses to start with less than 30 GB free.

--again takes the folder of an earlier run. The list is made afresh with the same seed (so
with whatever has been corrected in the tests since), and every test that did not pass is
run a second time. Those that still do not pass have their old pictures removed (the files
are listed in deleted-pictures.txt first) and are run a third time with six pictures each.
The results then show all three outcomes side by side, and the review page puts what still
fails first, framed in red.

By default the tests run on a connected Android device or emulator, in the headless test
tool there (as run_puzzles.py does); with --wasm, on this computer with the WebAssembly build.

In the output folder afterward:
  results.tsv     one line for each test
  summary.txt     the counts, and the failures by kind
  pictures/       <test name>-t<milliseconds>.png: the name says the scene, the record, how each
                  condition was set, and the game time since the scene was entered
  index.html      the review page: open it in a browser
  progress.txt    how far the run has got, rewritten as it goes

The folder is not for committing: the pictures are the game's own art.
"""

import argparse
import csv
import json
import os
import queue
import shutil
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), "krolmeister-extract", "src"))
import make_link_tests  # noqa: E402
import local_tools  # noqa: E402
from run_puzzles import DEVICE_DIR, adb, latest_krolrun  # noqa: E402
from krolmeister_extract import png  # noqa: E402

WASM = os.path.join(local_tools.WEB, "krolrun.js")
STILL_PICTURES = 6


def write_png(path, width, height, rgb):
    """A compressed picture file from pixels of three bytes each."""
    with open(path, "wb") as f:
        f.write(png.encode(rgb, width, height))


def take_pictures(path, folder):
    """Splits the runner's file of pictures into picture files. Returns their names."""
    names = []
    if not os.path.isfile(path):
        return names
    with open(path, "rb") as f:
        while True:
            head = f.readline()
            if not head:
                break
            name, width, height = head.decode("ascii").split()
            width, height = int(width), int(height)
            rgb = f.read(width * height * 3)
            if len(rgb) < width * height * 3:
                break
            write_png(os.path.join(folder, name + ".png"), width, height, rgb)
            names.append(name + ".png")
    return names


class Runner:
    def __init__(self, args):
        self.args = args
        self.wasm = args.wasm
        if self.wasm:
            self.package = local_tools.workspace.package_path(args.package)
            if not os.path.isfile(self.package):
                sys.exit("no package at " + self.package)
            if not os.path.isfile(local_tools.tool_path("krolrun")):
                sys.exit("krolrun has not been built (%s)" % local_tools.describe())
            self.package = local_tools.package(self.package)  # (the run's own copy: see local_tools)
        else:
            self.package = "/sdcard/Download/%s.krolpkg" % args.package
            adb("push", latest_krolrun(), DEVICE_DIR + "/krolrun")
            adb("shell", "chmod 755 %s/krolrun" % DEVICE_DIR)
        self.work = os.path.join(args.out, "work")
        os.makedirs(self.work, exist_ok=True)

    def run(self, index, lines, script_lines=None):
        """Runs a script (by default: the link tests in lines) as worker number index. Returns the folder its
        files are in."""
        folder = os.path.join(self.work, "w%d" % index)
        os.makedirs(folder, exist_ok=True)
        for old in ("link-results.txt", "link-pictures.bin"):
            # Emptied, not removed: what an earlier batch left must not be read as this one's.
            open(os.path.join(folder, old), "wb").close()
        with open(os.path.join(folder, "links.txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(lines) + "\n")
        with open(os.path.join(folder, "script.txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(script_lines or (["presentation modern"] if self.args.modern else []) + ["links links.txt"]) + "\n")
        if self.wasm:
            subprocess.run(local_tools.command("krolrun") + [self.package, folder, os.path.join(folder, "script.txt")], capture_output=True, text=True, errors="replace")
            return folder
        remote = "%s/links%d" % (DEVICE_DIR, index)
        adb("shell", "mkdir -p " + remote)
        adb("push", os.path.join(folder, "links.txt"), remote + "/links.txt")
        adb("push", os.path.join(folder, "script.txt"), remote + "/script.txt")
        adb("shell", "cd %s && : > links%d/link-results.txt && : > links%d/link-pictures.bin && LD_LIBRARY_PATH=%s ./krolrun %s links%d links%d/script.txt > links%d/log.txt 2>&1"
            % (DEVICE_DIR, index, index, DEVICE_DIR, self.package, index, index, index), check=False)
        for name in ("link-results.txt", "link-pictures.bin", "facts.txt"):
            adb("pull", remote + "/" + name, os.path.join(folder, name), check=False)
        return folder


# ── judging ─────────────────────────────────────────────────────────────

def noted(note, key):
    """The value of a note the runner wrote as key=value; "" if it wrote none."""
    for part in note.split():
        if part.startswith(key + "="):
            return part[len(key) + 1:]
    return ""


def by_others(note, key, own):
    """Of the settings the game changed (see the runner's notes), those changed by a record other than the
    one tested."""
    out = []
    for one in noted(note, key).split(","):
        thing, _, by = one.partition("@")
        if thing and by not in ("", "none", own):
            out.append("%s by record %s" % (thing, by))
    return out


def judge(test, seen):
    """What a test's result is called: pass, or what went wrong. The record tested is judged: whether it ran when
    it should, and whether its outcome followed. Three results are not failures of the record: "cannot be set",
    and "not a fair test" where a record of the scene can be named as having spoilt the test."""
    if seen is None:
        return "no result"
    if seen.get("error"):
        return "error"
    if test["expect_active"] is None:
        return "cannot be set"
    note = seen.get("note", "")
    own = "%d.%d" % (test["scene"], test["record"])
    elsewhere = "at-scene=%d" % test["scene"] not in note.split()
    if "game-changed-flags=" in note:   # a note naming no record: who changed them is not known
        if seen["active"] and not test["expect_active"]:
            return "not a fair test: the scene itself changed a flag the test had set"
    if seen["active"] and not test["expect_active"]:
        others = by_others(note, "changed-before-run", own)
        if others:
            return "not a fair test: a record of the scene changed what the test had set"
        # (Another record on the same place took the click, as it should, and what it did (the item in hand used)
        # then met this record's conditions; this record's own outcome never followed.)
        taker = noted(note, "click-went-to")
        if taker and taker != own and not seen["outcome"]:
            return "not a fair test: another record on the same place took the click"
        if noted(note, "touched"):
            return "not a fair test: a record of the scene changed what the test had set"
        if noted(note, "entered"):
            return "not a fair test: the scene was entered again, which undid what the test had set"
        # (A record of the scene changing to the scene itself, which clears the scene's own flags as it is entered
        # again: the record tested may run from that entry before the runner counts it. Seen by a scene flag the test
        # set cleared by no record.)
        changer = noted(note, "scene-changed-by")
        cleared = [one for one in noted(note, "changed-before-run").split(",")
                   if one.endswith("@none") and one[:1] == "f" and one[1:].partition("@")[0].isdigit()
                   and 1010 <= int(one[1:].partition("@")[0]) <= 1060]
        if cleared and changer.startswith("%d." % test["scene"]):
            return "not a fair test: the scene was entered again, which undid what the test had set"
        return "ran when its conditions were not met"
    if not seen["active"] and test["expect_active"]:
        if elsewhere or noted(note, "left-for"):
            return "not a fair test: the scene moved on before the record's turn"
        if test.get("waits_for_sound"):
            return "cannot be set: it waits for a sound that did not end in the test's time"
        if by_others(note, "changed-by-end", own):
            return "not a fair test: a record of the scene changed what the test had set"
        return "did not run though its conditions were met"
    if test["expect_outcome"] is True and not seen["outcome"]:
        taker = noted(note, "click-went-to")
        if taker and taker != own:
            return "not a fair test: another record on the same place took the click"
        if noted(note, "floor-held-by"):
            return "not a fair test: another conversation of the scene had the floor"
        changer = noted(note, "scene-changed-by")
        if changer and changer != own:
            return "not a fair test: another record of the scene changed the scene first"
        # (A record of the scene that changes a flag the test set, as a conversation's first record that marks
        # which greeting is given: what the outcome hung on was not what the test set.)
        if by_others(note, "changed-before-run", own) or by_others(note, "touched", own):
            return "not a fair test: a record of the scene changed what the test had set"
        return "ran, but its outcome did not follow"
    if test["expect_outcome"] is False and seen["outcome"] and seen["active"]:
        if test.get("shared_scene"):
            return "not a fair test: another link of the same record leads to the same scene"
        if by_others(note, "changed-before-run", own) or by_others(note, "touched", own):
            return "not a fair test: a record of the scene changed what the test had set"
        if test.get("partly_known"):
            return "cannot be set: the reply's conditions are only partly known"
        # (Another record's change of scene that led on, through other scenes, to the scene this link leads to.)
        changer = noted(note, "scene-changed-by")
        if changer and changer != own and any(o[:1] == "s" for o in test.get("outcomes", [])):
            return "not a fair test: another record of the scene changed the scene first"
        return "its outcome came about anyway"
    # (An outcome that came about while the record, rightly, did not run came by another record: not this one's doing.)
    return "pass"


def not_passing(verdict):
    """Whether a result is a failure to look into (and not a pass, or a test that could not be a fair one)."""
    return verdict != "pass" and not verdict.startswith("cannot be set") and not verdict.startswith("not a fair test")


def read_results(path):
    out = {}
    if not os.path.isfile(path):
        return out
    for line in open(path, encoding="utf-8", errors="replace"):
        parts = line.split()
        if len(parts) < 2:
            continue
        if parts[1] == "error":
            out[parts[0]] = {"error": " ".join(parts[2:]), "active": False, "outcome": False, "ms": 0, "note": ""}
            continue
        seen = {"note": ""}
        for part in parts[1:]:
            key, _, value = part.partition("=")
            if key in ("active", "outcome"):
                seen[key] = value == "1"
            elif key == "ms":
                seen["ms"] = int(value)
            else:
                seen["note"] += (" " if seen["note"] else "") + part
        seen.setdefault("active", False)
        seen.setdefault("outcome", False)
        out[parts[0]] = seen
    return out


def list_line(test, pictures):
    return " ".join([test["name"], str(test["scene"]), str(test["record"]),
                     ",".join(make_link_tests.outcome_for_runner(o) for o in test["outcomes"]),
                     str(test["limit"]), str(pictures)] + test["settings"])


# ── running ─────────────────────────────────────────────────────────────

class Run:
    """Runs batches of tests on several workers, gathering what was seen and the pictures made."""

    def __init__(self, args, runner):
        self.args, self.runner = args, runner
        self.lock = threading.Lock()
        self.began = time.time()

    def go(self, stage, tests_and_pictures, batch, failing=lambda: 0):
        """tests_and_pictures: [(test, number of pictures)]. Returns ({name: seen}, {name: [picture files]})."""
        seen, pictures = {}, {}
        total, done = len(tests_and_pictures), [0]
        started = time.time()
        todo = queue.Queue()
        for i in range(0, total, batch):
            todo.put(tests_and_pictures[i:i + batch])

        def progress(final=False):
            with self.lock:
                spent, whole = time.time() - started, time.time() - self.began
                rate = done[0] / spent if spent > 0 else 0
                left = (total - done[0]) / rate if rate > 0 else 0
                bad = sum(1 for t, _ in tests_and_pictures if t["name"] in seen and not_passing(judge(t, seen[t["name"]])))
                line = "%s%s: %d of %d done (%d%%), %d not passing, %d pictures, %d:%02d into this stage, about %d:%02d to go (%d:%02d since the start)" % (
                    "finished " if final else "", stage, done[0], total, 100 * done[0] // max(total, 1), bad,
                    sum(len(v) for v in pictures.values()), spent // 60, spent % 60, left // 60, left % 60, whole // 60, whole % 60)
            with open(os.path.join(self.args.out, "progress.txt"), "w", encoding="utf-8") as f:
                f.write(line + "\n")
            print(line, flush=True)

        def worker(index):
            while True:
                try:
                    part = todo.get_nowait()
                except queue.Empty:
                    return
                where = self.runner.run(index, [list_line(t, n) for t, n in part])
                got = read_results(os.path.join(where, "link-results.txt"))
                made = take_pictures(os.path.join(where, "link-pictures.bin"), os.path.join(self.args.out, "pictures"))
                with self.lock:
                    for t, _ in part:
                        seen[t["name"]] = got.get(t["name"])
                    for name in made:
                        pictures.setdefault(name.rsplit("-t", 1)[0], []).append(name)
                    done[0] += len(part)

        threads = [threading.Thread(target=worker, args=(i + 1,)) for i in range(max(1, self.args.jobs))]
        for t in threads:
            t.start()
        last = time.time()
        while any(t.is_alive() for t in threads):
            time.sleep(1)
            if time.time() - last >= 30:
                last = time.time()
                progress()
        for t in threads:
            t.join()
        progress(final=True)
        return seen, pictures


def all_pictures(folder):
    """Every picture in the folder, by the test it belongs to."""
    out = {}
    for name in sorted(os.listdir(folder)):
        if name.endswith(".png") and "-t" in name:
            out.setdefault(name.rsplit("-t", 1)[0], []).append(name)
    return out


def make_list(args, seed, render):
    command = [sys.executable, os.path.join(HERE, "make_link_tests.py"), os.path.join(args.out, "facts.txt"), args.out,
               "--seed", str(seed), "--render", str(render)]
    if args.only_scene is not None:
        command += ["--only-scene", str(args.only_scene)]
    # (The package's own map of record kinds to mechanics, by which the list tells the kinds apart.)
    package = local_tools.workspace.package_path(args.package)
    if os.path.exists(package):
        import zipfile
        with zipfile.ZipFile(package) as z:
            manifest = json.loads(z.read("manifest.json"))
        records = manifest.get("records") or {}
        version = (manifest.get("engine") or {}).get("version")
        if isinstance(version, int):
            command += ["--engine", str(version)]
        if records:
            with open(os.path.join(args.out, "records.json"), "w", encoding="utf-8") as f:
                json.dump(records, f)
            command += ["--records", os.path.join(args.out, "records.json")]
    made = subprocess.run(command, capture_output=True, text=True)
    if made.returncode != 0:
        sys.exit("the list of tests could not be made: " + made.stderr)
    print(made.stdout.strip(), flush=True)
    return json.load(open(os.path.join(args.out, "link-tests.json"), encoding="utf-8"))["tests"]


def write_out(args, seed, tests, rows, pictures, spent, extra_summary=""):
    """rows: {name: {"result", "first", "second", "third", "seen", "still", "unsteady", "before"}}."""
    counts, by_kind = {}, {}
    for t in tests:
        r = rows[t["name"]]
        counts[r["result"]] = counts.get(r["result"], 0) + 1
        if r["result"] != "pass":
            by_kind.setdefault((r["result"], t["kind"]), []).append(t["name"])
    with open(os.path.join(args.out, "results.tsv"), "w", encoding="utf-8", newline="\n") as f:
        f.write("test\tresult\tscene\trecord\tkind of record\toutcome\tsettings\tconditions should let it run\toutcome expected\tran\toutcome seen\tgame ms\tnote"
                "\tfirst result\tsecond result\tthird result\n")
        for t in tests:
            r = rows[t["name"]]
            s = r["seen"] or {"active": "", "outcome": "", "ms": "", "note": ""}
            f.write("\t".join(str(x) for x in [t["name"], r["result"], t["scene"], t["record"], t["kind"], ",".join(t["outcomes"]), " ".join(t["settings"]),
                                               t["expect_active"], t["expect_outcome"], s.get("active"), s.get("outcome"), s.get("ms"),
                                               s.get("error") or s.get("note", ""), r.get("first", ""), r.get("second", ""), r.get("third", "")]) + "\n")
    with open(os.path.join(args.out, "summary.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("link tests: %s, seed %d, %s\n" % (args.package, seed, "WebAssembly build" if args.wasm else "Android build"))
        f.write("%d tests; this run took %d:%02d; %d pictures\n\n" % (len(tests), spent // 60, spent % 60, sum(len(v) for v in pictures.values())))
        for verdict, n in sorted(counts.items(), key=lambda kv: -kv[1]):
            f.write("%7d  %s\n" % (n, verdict))
        f.write(extra_summary)
        f.write("\nnot passing, by what went wrong and kind of record (most first):\n")
        for (verdict, kind), names in sorted(by_kind.items(), key=lambda kv: -len(kv[1])):
            f.write("%7d  %s; record kind %s; for example %s\n" % (len(names), verdict, kind, " ".join(sorted(names)[:3])))
    data = []
    for t in tests:
        if t["name"] not in pictures:
            continue
        r = rows[t["name"]]
        s = r["seen"] or {}
        data.append({"name": t["name"], "result": r["result"], "scene": t["scene"], "record": t["record"], "kind": t["kind"],
                     "outcomes": t["outcomes"], "conditions": t["conditions"], "settings": t["settings"], "expect_active": t["expect_active"],
                     "expect_outcome": t["expect_outcome"], "active": s.get("active"), "outcome": s.get("outcome"), "ms": s.get("ms"),
                     "note": s.get("error") or s.get("note", ""), "again": not t["render"], "pictures": sorted(pictures[t["name"]]),
                     "first": r.get("first", ""), "second": r.get("second", ""), "third": r.get("third", ""),
                     "still": bool(r.get("still")), "unsteady": bool(r.get("unsteady")), "before": bool(r.get("before"))})
    with open(os.path.join(args.out, "review-data.js"), "w", encoding="utf-8", newline="\n") as f:
        f.write("window.LINK_TESTS = " + json.dumps({"package": args.package, "seed": seed, "tests": data}) + ";\n")
    shutil.copyfile(os.path.join(HERE, "link_review.html"), os.path.join(args.out, "index.html"))
    print(open(os.path.join(args.out, "summary.txt"), encoding="utf-8").read())


def first_run(args, runner):
    began = time.time()
    folder = runner.run(0, [], ["wait 200", "facts"])   # the facts, from the same build that is tested
    facts = os.path.join(folder, "facts.txt")
    if not os.path.isfile(facts) or os.path.getsize(facts) == 0:
        sys.exit("the tool wrote no facts")
    shutil.copyfile(facts, os.path.join(args.out, "facts.txt"))
    seed = args.seed if args.seed is not None else int(time.time()) % 1000000
    tests = make_list(args, seed, args.render)
    if args.first:
        tests = tests[:args.first]
    run = Run(args, runner)
    seen, pictures = run.go("tests", [(t, 3 if t["render"] else 0) for t in tests], args.batch)
    again = [t for t in tests if not_passing(judge(t, seen.get(t["name"]))) and t["name"] not in pictures][:args.most_reruns]
    if again:
        _, more = run.go("failed tests again, with pictures", [(t, 3) for t in again], 50)
        pictures.update(more)
    rows = {t["name"]: {"result": judge(t, seen.get(t["name"])), "first": judge(t, seen.get(t["name"])), "seen": seen.get(t["name"])} for t in tests}
    write_out(args, seed, tests, rows, pictures, time.time() - began)
    return 0


def second_and_third_run(args, runner):
    began = time.time()
    old = os.path.join(args.out, "results.tsv")
    kept = os.path.join(args.out, "results-first-run.tsv")
    if not os.path.isfile(kept):
        shutil.copyfile(old, kept)   # the first run's results, kept as they were
    first = {r["test"]: r for r in csv.DictReader(open(kept, encoding="utf-8"), delimiter="\t")}
    saved = json.load(open(os.path.join(args.out, "link-tests.json"), encoding="utf-8"))
    seed = saved["seed"]
    rendered = sum(1 for t in saved["tests"] if t.get("render"))
    fresh = os.path.join(runner.run(0, [], ["wait 200", "facts"]), "facts.txt")   # the facts, from the build under test
    if os.path.isfile(fresh) and os.path.getsize(fresh) > 0:
        shutil.copyfile(fresh, os.path.join(args.out, "facts.txt"))
    tests = make_list(args, seed, 100.0 * rendered / max(len(saved["tests"]), 1))
    tests = [t for t in tests if t["name"] in first]
    missing = len(first) - len(tests)
    pictures_folder = os.path.join(args.out, "pictures")
    run = Run(args, runner)

    # Second run: every test that did not pass the first time, with the tests as they are now.
    todo = [t for t in tests if first[t["name"]]["result"] not in ("pass", "cannot be set")]
    if args.everything:
        todo = list(tests)   # the engine has changed: every test is run again
    print("second run: %d tests that did not pass the first time (%d of them had been set aside as not fair tests)" % (
        len(todo), sum(1 for t in todo if first[t["name"]]["result"].startswith("not a fair test"))), flush=True)
    second, _ = run.go("second run", [(t, 0) for t in todo], args.batch)
    still = [t for t in todo if not_passing(judge(t, second.get(t["name"])))]

    # The old pictures of what still fails are removed: listed first, then removed one by one, then counted.
    have = all_pictures(pictures_folder)
    doomed = [name for t in still for name in have.get(t["name"], [])]
    with open(os.path.join(args.out, "deleted-pictures.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("# old pictures of the %d tests that still did not pass after the second run; removed before their third run\n" % len(still))
        f.write("\n".join(doomed) + ("\n" if doomed else ""))
    print("removing %d old pictures of %d tests that still do not pass (listed in deleted-pictures.txt)" % (len(doomed), len(still)), flush=True)
    removed = 0
    for name in doomed:
        path = os.path.join(pictures_folder, name)
        if os.path.isfile(path) and os.path.dirname(os.path.abspath(path)) == os.path.abspath(pictures_folder):
            os.remove(path)
            removed += 1
    print("removed %d of %d" % (removed, len(doomed)), flush=True)

    # Third run: what still fails, drawn, with six pictures each.
    third = {}
    if still:
        third, _ = run.go("third run, six pictures each", [(t, STILL_PICTURES) for t in still], 40)
    pictures = all_pictures(pictures_folder)

    still_names = {t["name"] for t in still}
    rows = {}
    for t in tests:
        name = t["name"]
        was = first[name]
        row = {"first": was["result"], "second": "", "third": "", "result": was["result"],
               "seen": {"active": was["ran"] == "True", "outcome": was["outcome seen"] == "True", "ms": int(was["game ms"] or 0), "note": was["note"]}}
        if name in second:
            row["second"] = judge(t, second[name])
            row["result"] = row["second"]
            row["seen"] = second[name]
            row["before"] = name not in still_names   # any pictures it has show the test as it was before
        if name in still_names:
            row["third"] = judge(t, third.get(name))
            row["seen"] = third.get(name) or second[name]
            row["still"] = True
            if not not_passing(row["third"]):
                row["unsteady"] = True
                row["result"] = "unsteady: failed the second run, then " + row["third"]
            else:
                row["result"] = row["third"]
        rows[name] = row
    moved = {}
    for t in todo:
        key = (rows[t["name"]]["first"], rows[t["name"]]["second"])
        moved[key] = moved.get(key, 0) + 1
    extra = "\nof the %d tests run a second time (first result -> second result):\n" % len(todo)
    for (a, b), n in sorted(moved.items(), key=lambda kv: -kv[1]):
        extra += "%7d  %s  ->  %s\n" % (n, a, b)
    extra += "\n%d still did not pass and were run a third time with %d pictures each; %d of those passed the third time (unsteady)\n" % (
        len(still), STILL_PICTURES, sum(1 for r in rows.values() if r.get("unsteady")))
    if missing:
        extra += "%d tests of the first run are not in the list as it is made now\n" % missing
    write_out(args, seed, tests, rows, pictures, time.time() - began, extra)
    return 0


def main():
    # (--native: on this computer with the Windows build of the tool; it implies --wasm's way of running.)
    native = local_tools.take_native_flag(sys.argv)
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("package", help="package name, without the extension")
    parser.add_argument("out", help="folder for the results")
    parser.add_argument("--wasm", action="store_true", help="run on this computer with the WebAssembly build under Node")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--seed", type=int, default=None, help="the shuffle's seed (default: a new one, which is printed)")
    parser.add_argument("--render", type=float, default=None, help="per cent of the tests to run with the screen drawn (default 0; with --pictures 1)")
    parser.add_argument("--first", type=int, default=0, help="run only the first N tests of the shuffled list")
    parser.add_argument("--only-scene", type=int, default=None)
    parser.add_argument("--batch", type=int, default=250, help="tests given to the tool at a time (default 250)")
    parser.add_argument("--most-reruns", type=int, default=None, help="failed tests to run again with pictures, at most (default 200; with --pictures 1500)")
    parser.add_argument("--pictures", action="store_true", help="1 per cent drawn and up to 1500 failed tests run again with pictures")
    parser.add_argument("--modern", action="store_true", help="run the tests in the modern presentation (it must make no difference)")
    parser.add_argument("--everything", action="store_true", help="with --again: run every test again, not only those that did not pass")
    parser.add_argument("--again", action="store_true", help="run again what did not pass in the earlier run in this folder (see above)")
    args = parser.parse_args()
    args.wasm = args.wasm or native
    if args.render is None:
        args.render = 1.0 if args.pictures else 0.0
    if args.most_reruns is None:
        args.most_reruns = 1500 if args.pictures else 200
    local_tools.require_free_space()   # (a run that fills the disk is refused at the start)
    os.makedirs(os.path.join(args.out, "pictures"), exist_ok=True)
    runner = Runner(args)
    return second_and_third_run(args, runner) if args.again else first_run(args, runner)


if __name__ == "__main__":
    sys.exit(main())
