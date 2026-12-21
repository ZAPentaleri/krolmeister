# Part of the Krolmeister Project (2019-2026).
"""The general puzzle test: every puzzle of a title played by the test aid's solver, by its own controls, and left.

    python tools/puzzle_check.py OUT_FOLDER TITLE [TITLE ...] [--tools DIST] [--only SCRIPT,SCRIPT] [--jobs N]
    python tools/puzzle_check.py OUT_FOLDER all [--tools DIST] [--jobs N]

The chunk titles (1 to 18): krolrun begun as a player begins the game, then its line "puzzles" (core/tools/krolrun.cpp,
puzzleSweep): every numbered scene entered from that state (the conditions a waiting record wants given, one record's
at a time, where no puzzle runs on entering); each puzzle that runs there (the package's puzzle kinds) played by the
points it names for its own tests (Record::testPoint "next", "unturned", "steer", "turn"; testText "answer"), and
then left from where it stands and, entered afresh, before anything is done in it: its own way out, else each place
that takes a click, one at a time, then the points of the view 16 apart. One line per puzzle, "TITLE SCENE record R: VERDICT (how); left (how) | NOT LEFT
(why)"; a puzzle that cannot be left is FAILED. --only names the scenes (S1234). The rest of this text is the Lua
titles (19 to 32, 01R, D01, D02).

No puzzle, answer or route is written here. For each Lua title, krollua's "serve" runs the package (its fixed start) with
the engine's puzzle test aid (core/src/lua/prelude/91_test_aids_puzzles*.lua, in the build for tests only), which:
  - finds the puzzles in the package's own scripts: a scene that includes another script and calls a maker of it
    ("Make..."), keeping what it makes as its puzzle; the kind is that included script;
  - watches each maker as the scene's scripts call it, so the puzzle's own table (its answers, its order, its state)
    is the one the scene made, values the scripts draw at run time included; a scene whose maker does not run is
    itself the puzzle;
  - holds the game's other streams still while the puzzle is tried, so no clock of theirs moves the scene on;
  - solves it first by the solver of its kind where the puzzle's own tables show which kind it is (the aid's
    registry: one solver per kind, shared by every game and every puzzle of that kind, reading the board and its
    state from the puzzle's tables and playing its moves as the puzzle's own inputs; a board game against the computer
    is played by the game's own scoring), else by search, the puzzle's own script the judge: the game's state is kept, each thing the player can do
    (a click on each place that takes one, an item the puzzle's tables name used on each, a drag where the puzzle
    drags its parts) is tried from a kept state, and each new state is kept in turn, the nearest to the lists the
    script holds first; the script's own answers (its lists as orders of presses, its words keyed or typed) are
    tried before that; once each action of the first state has been tried, what each changes gives the puzzle's
    parts, which are set to an answer of the script's by their own controls (in their order, or placed by the numbers
    in their paths), solved as switches over two values, or put in the answer's order where one press chooses a part
    and a second moves it;
  - judges the puzzle solved as the game reports it: a name set true in the game's stores (Flags, and the brain of
    games 27 to 32) since the answer began whose name says so, a flag or a scene the puzzle's own table names for its
    solve (its solvedFlag, gotFlag, nextScene and the like) set or gone to, or the puzzle's own record of being won,
    solved or done. A puzzle whose scripts have no way to report a solve is NOT COVERED (tried again
    with the wider state, which may bring the parts it judges).
Each puzzle is played in a game started afresh for it, so no puzzle meets a state an earlier one left. Its script is
gone to as the load check does (the test aid's jump), with the title's load-check set-up for it run first where one is
kept (tools/load_check.py), the names its scripts read but never set themselves set (those of things learned on the
way; where the puzzle is not there to be played so, all of them), and the entries of the variable and text tables its
scripts compare with a constant or read as a count given what the game's own scripts set them to; its opening is
waited for until it gives something to do. The frames are
worked but not drawn, and the search's budget is counted in things done, so a run's result does not depend on the
machine. One line per puzzle:
    TITLE SCRIPT KIND: SOLVED (how) | FAILED (why) | NOT COVERED (why)
and a count per title. Each puzzle played is then left as a player leaves it: the streams held still let run, the game
run on, and else the places and controls it offers clicked one at a time (those that name another scene first; none
that quits or begins a new game), then points of the screen 48 apart, until no stream is in its scene; the line ends "left: how" or "NOT LEFT: why", and a
puzzle that cannot be left, solved or not, is FAILED ("to look into"). A FAILED line says whether it is a gap of the test ("test gap": the puzzle not reached in a
state it can be played, or no solve found) or is to be looked into ("to look into": the answer the script checks for
was given and the game did not report the solve, or the game ended at a script's error while it was played; either
an engine fault or the test's misreading). The serve log of each try is kept in OUT_FOLDER/<title>/<script>/serve.log
(the try with the wider state in <script>-wide). --jobs N plays N puzzles of a title at once. The exit code is 1 when any puzzle FAILED. --only limits a title
to the scripts named; --aid FILE runs that Lua file (given its folder) over the built test aid before the scan (for
work on the aid without a new build).
"""

import concurrent.futures
import os
import re
import subprocess
import sys
import threading
import time

import workspace
from load_check import default_setup, packages_by_title
from start_check import CHUNK, ENDED, SEED, Serve

TITLES = ["01R", "19", "20", "21", "22", "23", "24", "25", "26", "27", "28", "29", "30", "31", "32", "D01", "D02"]
SETTLE_MS = 7000  # (the most the scene is run on after the jump for its puzzle to be made)
STEPS = 100000  # (the most actions one puzzle's answer may take)
STARTERS = 6  # (the most places tried for a scene that makes its puzzle on a click)
AFTER_MS = 4000  # (the game run on after the answer, for it to report the solve)
PUZZLE_SECONDS = 900  # (the most time one puzzle may take on this machine)
LEAVE_MS = 2500  # (the game run on after the answer's last move, and after each click of the leaving test)
LEAVE_TRIES = 12  # (the most places and controls clicked to leave a puzzle)
LEAVE_GRID = 48  # (the spacing of the points of the screen clicked when no place or control leads out)
LEAVE_UNSOLVED = True  # (a puzzle not solved by the test that cannot be left is a failure too)
# (Controls the leaving test never presses: those that end the program or begin another game, by their names or words.)
NOT_PRESSED = re.compile(r"quit|exit_?to|exit_?game|new_?game|newgame", re.I)


def value(lines):
    for line in lines:
        if line.startswith("= "):
            return line[2:]
    for line in lines:
        if line.startswith("lua stopped"):
            return line
    return ""


def setups(title):
    """The load check's set-ups for the title, by script (upper case): the Lua lines run before going there."""
    out = {}
    path = default_setup(title)
    if not path:
        return out
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\n")
        if not line or line.startswith("#") or "\t" not in line:
            continue
        scene, code = line.split("\t", 1)
        out.setdefault(scene.upper(), []).append(code)
    return out


def lua_string(text):
    return "[==[" + text + "]==]"


def press(s, x, y):
    s.ask("up %d %d" % (x, y))
    s.ask("tick 66")
    s.ask("down %d %d" % (x, y))
    s.ask("tick 66")
    s.ask("up %d %d" % (x, y))


def play(make, scene, kind, maker, before):
    """One puzzle: (verdict, why), each try in a game started afresh by `make` (so no puzzle is played in a state an
    earlier one left). Played first with the state its scripts ask for that play brings on the way; a puzzle that is
    not solved so is played again with all the state its scripts read (A.learned's wide)."""
    verdict, why = play_fresh(make, scene, kind, maker, before, False)
    if verdict == "NOT COVERED":
        # (A puzzle with nothing to judge in the state play brings may have it once its scripts' state is there.)
        again, how = play_fresh(make, scene, kind, maker, before, True)
        if again == "SOLVED":
            return again, how + "; with the wider state"
        return verdict, why
    if verdict != "FAILED":
        return verdict, why
    # (Played again with the wider state only where the puzzle was not there to be played (not made, gone on from, or
    # with nothing to do in it) or the answer given was not taken.)
    if not ("did not make" in why or "went on" in why or " 0 things to do" in why or " 1 things to do" in why or "to look into" in why
            or "not made" in why or "no answer" in why):
        return verdict, why
    again, how = play_fresh(make, scene, kind, maker, before, True)
    if again == "SOLVED":
        return again, how + "; with the wider state"
    return verdict, why + " | with the wider state: " + how


def play_fresh(make, scene, kind, maker, before, wide):
    s = make(scene + ("-wide" if wide else ""))
    try:
        verdict, why = play_once(s, scene, kind, maker, before, wide)
        if s.ended and verdict != "SOLVED":
            verdict, why = "FAILED", "to look into: the game ended while it was played (%s); %s" % (last_end(s), why)
        elif not s.ended and getattr(s, "made", False):
            left, how = leave(s, scene)
            why += "; " + ("left: " if left else "NOT LEFT: ") + how
            if not left and (verdict == "SOLVED" or LEAVE_UNSOLVED):
                verdict = "FAILED"
                why = "to look into: the puzzle could not be left; " + why
        return verdict, why
    finally:
        s.close()


def streams_now(s):
    """The streams' scenes as krol_debug_streams gives them, upper case: [(name, scene)]."""
    out = []
    for part in value(s.ask("lua return krol_debug_streams()")).split(", "):
        name, _, scene = part.partition(":")
        if name:
            out.append((name, scene.split("(")[0].upper()))
    return out


def leave(s, scene):
    """Whether the puzzle's scene can be left once its answer has been tried (solved or not): the streams the test held
    still let run, then the game run on; else the places and controls it offers clicked one at a time (those that name
    another scene to go to first), until no stream is in the puzzle's scene any more. (True or False, how)."""
    s.ask("lua if krol_puzzle_unfreeze then return krol_puzzle_unfreeze() end")
    s.ask("tick %d" % LEAVE_MS)
    target = scene.upper()
    if s.ended:
        return False, "the game ended"
    if all(sc != target for _, sc in streams_now(s)):
        return True, "gone on by itself to %s" % s.main_scene()
    tried = set()
    for _ in range(LEAVE_TRIES):
        places = [p.split(" ") for p in value(s.ask("lua return krol_debug_places()")).split("\x1f") if p]
        first, rest = [], []
        for p in places:
            if p[0] == "P" and len(p) >= 8:
                at = (int(p[1]), int(p[2]))  # (krol_debug_places gives a place by its middle)
                (first if p[7] not in ("-", "?") and p[7].upper() != target else rest).append((at, p[7]))
            elif p[0] == "B" and len(p) >= 5 and not NOT_PRESSED.search(" ".join(p[5:])):
                rest.append(((int(p[1]), int(p[2])), "control " + p[5] if len(p) > 5 else "control"))
        todo = [c for c in first + rest if c[0] not in tried]
        if not todo:
            break
        at, what = todo[0]
        tried.add(at)
        press(s, at[0], at[1])
        s.ask("tick %d" % LEAVE_MS)
        for _ in range(8):
            if value(s.ask("lua return krol_debug_talking()")) != "true":
                break
            s.ask("tick 750")
        if s.ended:
            return False, "the game ended at a click at %d,%d (%s)" % (at[0], at[1], what)
        if all(sc != target for _, sc in streams_now(s)):
            return True, "by a click at %d,%d (%s) to %s" % (at[0], at[1], what, s.main_scene())
    # (A way out that is no place the aid lists, as a part of the puzzle's own picture: the screen clicked point by point,
    # LEAVE_GRID apart, until no stream is in the puzzle's scene.)
    width = int(float(value(s.ask("lua return krol.screen_width or 1024")) or 1024))
    height = int(float(value(s.ask("lua return krol.screen_height or 768")) or 768))
    grid = 0
    for y in range(LEAVE_GRID // 2, height, LEAVE_GRID):
        for x in range(LEAVE_GRID // 2, width, LEAVE_GRID):
            press(s, x, y)
            s.ask("tick 700")
            grid += 1
            if s.ended:
                return False, "the game ended at a click at %d,%d of the screen" % (x, y)
            if all(sc != target for _, sc in streams_now(s)):
                return True, "by a click at %d,%d of the screen to %s" % (x, y, s.main_scene())
    return False, "%d places and controls and %d points of the screen clicked, none led out (streams %s)" % (
        len(tried), grid, value(s.ask("lua return krol_debug_streams()")))


def play_once(s, scene, kind, maker, before, wide):
    covers = value(s.ask("lua return krol_puzzle_covers(%s)" % lua_string(maker)))
    if covers not in ("yes", "try"):
        return "NOT COVERED", covers
    for code in before:
        s.ask("lua " + code)
    s.ask("lua return krol_puzzle_begin(%s, '', %s, %s, %s)" % (lua_string(scene), lua_string(maker), lua_string(kind),
                                                                 "true" if wide else "false"))
    found = ""
    for _ in range(SETTLE_MS // 500):
        s.ask("tick 500")
        found = value(s.ask("lua return krol_puzzle_found()"))
        if found.startswith("made"):
            break
    # (The scene's opening given a moment more, once its puzzle is there.)
    s.ask("tick 1500")
    # (A scene that makes its puzzle on a click, as a level chosen: its places tried in turn, see krol_puzzle_starter.)
    for _ in range(STARTERS):
        if found.startswith("made"):
            break
        start = value(s.ask("lua return krol_puzzle_starter()"))
        if start.startswith("wait"):
            s.ask("tick %d" % int(start.split()[1]))
            found = value(s.ask("lua return krol_puzzle_found()"))
            start = value(s.ask("lua return krol_puzzle_starter()"))
        if not start.startswith("click"):
            break
        x, y = start.split()[1:3]
        press(s, int(x), int(y))
        s.ask("tick 1500")
        found = value(s.ask("lua return krol_puzzle_found()"))
        if found.startswith("made"):
            s.ask("tick 1500")
    if not found.startswith("made"):
        found = value(s.ask("lua return krol_puzzle_whole_scene()"))
        if found.startswith("made"):
            value(s.ask("lua return krol_puzzle_found()"))
    if not found.startswith("made"):
        at = value(s.ask("lua return krol_debug_streams()"))
        return "FAILED", "test gap: the scene did not make its puzzle (%s; streams %s)" % (found, at)
    s.made = True
    started = time.time()
    for _ in range(STEPS):
        step = value(s.ask("lua return krol_puzzle_step()"))
        if time.time() - started > PUZZLE_SECONDS:
            return "FAILED", "test gap: the answer took longer than %d seconds" % PUZZLE_SECONDS
        word, _, rest = step.partition(" ")
        if word == "click":
            x, y = rest.split()[:2]
            press(s, int(float(x)), int(float(y)))
        elif word == "rclick":
            x, y = rest.split()[:2]
            s.ask("up %d %d" % (int(float(x)), int(float(y))))
            s.ask("tick 66")
            s.ask("rdown %d %d" % (int(float(x)), int(float(y))))
            s.ask("tick 66")
            s.ask("up %d %d" % (int(float(x)), int(float(y))))
        elif word == "path":
            pts = [int(float(v)) for v in rest.split()]
            pts = list(zip(pts[0::2], pts[1::2]))
            s.ask("up %d %d" % pts[0])
            s.ask("tick 100")
            s.ask("down %d %d" % pts[0])
            s.ask("tick 100")
            for pt in pts[1:]:
                s.ask("down %d %d" % pt)
                s.ask("tick 100")
            s.ask("up %d %d" % pts[-1])
        elif word == "drag":
            x, y, x2, y2 = [int(float(v)) for v in rest.split()[:4]]
            s.ask("up %d %d" % (x, y))
            s.ask("tick 100")
            s.ask("down %d %d" % (x, y))
            s.ask("tick 100")
            for i in range(1, 5):
                s.ask("down %d %d" % (x + (x2 - x) * i // 4, y + (y2 - y) * i // 4))
                s.ask("tick 66")
            s.ask("up %d %d" % (x2, y2))
        elif word == "key":
            s.ask("key %s" % rest)
            s.ask("tick 66")
            s.ask("key -%s" % rest)
        elif word == "type":
            s.ask("type " + rest)
        elif word == "wait":
            s.ask("tick %d" % int(float(rest or "300")))
            continue
        elif word == "played":
            break
        elif word == "uncovered":
            return "NOT COVERED", rest
        elif word == "stuck":
            return "FAILED", "test gap: the answer could not be given: " + rest
        else:
            return "FAILED", "test gap: the test aid said: " + step
        s.ask("tick 100")
    else:
        return "FAILED", "test gap: the answer took more than %d actions" % STEPS
    s.ask("tick %d" % AFTER_MS)
    judged = value(s.ask("lua return krol_puzzle_judge()"))
    if judged.startswith("solved"):
        return "SOLVED", judged[7:]
    return "FAILED", "to look into: the answer was given but the game does not report it solved (%s)" % judged


def start(tools, package, folder, aid, title):
    """A krollua serve of the title, run on to its start, with the test aid's run made quick (and the aid FILE over it)."""
    os.makedirs(folder, exist_ok=True)
    s = Serve(os.path.join(tools, "krollua.exe"), package, folder)
    s.ask("tick 3000")
    if aid:
        got = value(s.ask("lua local f, e = loadfile(%s) if not f then return tostring(e) end local ok, e2 = pcall(f, %s) "
                          "return ok and 'loaded' or tostring(e2)"
                          % (lua_string(aid), lua_string(os.path.dirname(aid).replace("\\", "/") + "/"))))
        if got != "loaded":
            print("%s: the test aid did not load (%s)" % (title, got), flush=True)
    s.ask("lua return krol_puzzle_fast()")
    return s


def last_end(s):
    """The lines the game gave just before it ended, from the serve log."""
    s.log.flush()
    with open(s.log.name, encoding="utf-8", errors="replace") as f:
        lines = f.read().split("\n")
    for i in range(len(lines) - 1, -1, -1):
        if ENDED in lines[i]:
            said = [l for l in lines[max(0, i - 4):i] if l and not l.startswith(("> ", "@ ", "= "))]
            return (said[-1] if said else lines[i])[:240]
    return "?"


def check_title(title, package, tools, out, only, aid=None, jobs=1):
    folder = os.path.join(out, title)
    counts = {"SOLVED": 0, "FAILED": 0, "NOT COVERED": 0}
    s = start(tools, package, folder, aid, title)
    try:
        rows = value(s.ask("lua return krol_puzzle_scan()"))
    finally:
        s.close()
    if rows.startswith("lua stopped") or not rows:
        print("%s: the test aid found no puzzles (%s)" % (title, rows or "none"), flush=True)
        counts["FAILED"] += 1
        return counts
    before = setups(title)

    def make(name):
        g = start(tools, package, os.path.join(folder, name), aid, title)
        g.ask("lua return krol_puzzle_scan()")
        return g

    def one(row):
        scene, kind, maker = row.split("\t")
        verdict, why = play(make, scene, kind, maker, before.get(scene.upper(), []))
        print("%s %s %s: %s (%s)" % (title, scene, kind, verdict, why), flush=True)
        return verdict

    todo = [r for r in rows.split("\x1f") if not only or r.split("\t")[0].upper() in only]
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as pool:
        for verdict in pool.map(one, todo):
            counts[verdict] += 1
    print("%s: %d puzzles; %d solved, %d failed, %d not covered" % (title, sum(counts.values()), counts["SOLVED"],
                                                                    counts["FAILED"], counts["NOT COVERED"]),
          flush=True)
    return counts


CHUNK_SECONDS = 5400  # (the most one chunk title's sweep may take on this machine)


def check_chunk_title(title, package, tools, out, only):
    """A chunk title's sweep: krolrun begun as a player begins the game (start_check's way in), then its "puzzles"
    line (every numbered scene, or those of --only, as S1234 or 1234): one line per puzzle it finds."""
    folder = os.path.join(out, title)
    os.makedirs(folder, exist_ok=True)
    scenes = " ".join(n.lstrip("S") for n in sorted(only))
    lines = ["seed %d" % SEED, "startmenu new"] + CHUNK[title][0] + ["wait 3000", "settle", ("puzzles " + scenes).strip()]
    script = os.path.join(folder, "puzzles-script.txt")
    with open(script, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    env = dict(os.environ)
    env["KROL_FONTS"] = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "core", "third_party", "fonts")
    env["KROL_SAVES"] = os.path.join(folder, "saves")
    env["KROL_SOUND_OFF"] = "1"
    os.makedirs(env["KROL_SAVES"], exist_ok=True)
    counts = {"SOLVED": 0, "FAILED": 0, "NOT COVERED": 0}
    unleft = 0
    proc = subprocess.Popen([os.path.join(tools, "krolrun.exe"), package, folder, script], cwd=folder, env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
    killer = threading.Timer(CHUNK_SECONDS, proc.kill)
    killer.start()
    with open(os.path.join(folder, "tool-output.txt"), "w", encoding="utf-8") as log:
        for line in proc.stdout:
            log.write(line)
            log.flush()
            m = re.match(r"  puzzle (\d+) (record -?\d+.*?): (SOLVED|FAILED|NOT COVERED) \((.*)$", line.rstrip("\n"))
            if not m:
                if line.startswith("  puzzle sweep:") or line.startswith("error:"):
                    print("%s: %s" % (title, line.strip()), flush=True)
                continue
            verdict = m.group(3)
            rest = m.group(4)
            if "NOT LEFT" in rest:
                unleft += 1
                if verdict != "FAILED":
                    verdict = "FAILED"
                    rest = "to look into: the puzzle could not be left; " + rest
            counts[verdict] += 1
            print("%s S%s %s: %s (%s" % (title, m.group(1), m.group(2), verdict, rest), flush=True)
    proc.wait()
    killer.cancel()
    print("%s: %d puzzles; %d solved, %d failed (%d not left), %d not covered%s" % (
        title, sum(counts.values()), counts["SOLVED"], counts["FAILED"], unleft, counts["NOT COVERED"],
        "" if proc.returncode == 0 else "; krolrun exit %d" % proc.returncode), flush=True)
    return counts


def main(argv):
    tools = workspace.WINDOWS_TEST_TOOLS
    if "--tools" in argv:
        at = argv.index("--tools")
        tools = argv[at + 1]
        del argv[at:at + 2]
    aid = None
    if "--aid" in argv:
        at = argv.index("--aid")
        aid = os.path.abspath(argv[at + 1])
        del argv[at:at + 2]
    jobs = 1
    if "--jobs" in argv:
        at = argv.index("--jobs")
        jobs = int(argv[at + 1])
        argv[at:at + 2] = []
    only = set()
    if "--only" in argv:
        at = argv.index("--only")
        only = {n.upper() for n in argv[at + 1].split(",")}
        del argv[at:at + 2]
    if len(argv) < 2:
        print(__doc__)
        return 2
    out, titles = os.path.abspath(argv[0]), argv[1:]
    if titles == ["all"]:
        titles = [t for t in CHUNK if t != "V01"] + TITLES
    known = packages_by_title()
    failed = 0
    for title in titles:
        title = title.lstrip("0") if title.isdigit() else title
        if title in CHUNK and title in known:
            counts = check_chunk_title(title, known[title][0], tools, out, only)
            failed = failed or counts["FAILED"] > 0
            continue
        if title not in TITLES or title not in known:
            print("%s: not a title this check knows, or no package" % title)
            failed = 1
            continue
        counts = check_title(title, known[title][0], tools, out, only, aid, jobs)
        failed = failed or counts["FAILED"] > 0
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
