# Part of the Krolmeister Project (2019-2026).

"""Checks NEO games solvable with krolneo --solve (the solver, core/src/neo/runtime/51_authoring_solver.lua): a general
test, with no route written by hand.

    python run_solve.py KROLNEO OUT [--runtime DIR] [--fonts DIR] [--only TEXT] [--jobs N] [GAME ...]

KROLNEO is a krolneo of a build for tests. With no GAME, the set is: the three demos (krolmeister-neo/demos), each
proven winnable and its route compared with its walkthrough; the NEO sample game; and every kit test game
(tests/neo-kit-*), whose puzzles must each be solved (they have no win: solved with goal=puzzles). A game folder may
hold tests/solve-expect.json to say otherwise:

    { "goal": "puzzles" | "win", "winnable": true | false, "problems": ["dead end", "unsolved puzzle", ...],
      "unsolvable": { "PUZZLE": "why", ... }, "options": { "find_states": 500, "option.no_timers": true, ... } }

"problems" lists the kinds of problem the report must hold (a game made broken on purpose); without it, none may be
reported but the "doomed" kind (and the puzzles of "unsolvable", { "PUZZLE": "why", ... }: puzzles made to be lost or
left, which must be reported unsolved, and are a failure if they are solved) (a state from which only a loss follows, which Try again recovers). Each game's
report and route are written to OUT/NAME/. Every run uses fixed seeds (the game's own), so it gives the same
report each time. A game passes or fails; the exit code is the count of failures (at most 100).
"""

import glob
import json
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
# (Kinds of problem that are not failures: a loss that Try again recovers from.)
ALLOWED = {"doomed"}


def args_of(argv):
    out = {"runtime": None, "fonts": os.path.join(REPO, "krolmeister-engine", "core", "third_party", "fonts"), "only": None,
           "jobs": 2, "games": []}
    pos = []
    i = 0
    while i < len(argv):
        a = argv[i]
        if a in ("--runtime", "--fonts", "--only", "--jobs") and i + 1 < len(argv):
            out[a[2:]] = argv[i + 1]
            i += 2
            continue
        pos.append(a)
        i += 1
    if len(pos) < 2:
        print(__doc__)
        sys.exit(100)
    out["krolneo"], out["out"] = pos[0], pos[1]
    out["games"] = pos[2:]
    out["jobs"] = int(out["jobs"])
    return out


def default_games():
    games = [os.path.join(REPO, "krolmeister-neo", "demos", d) for d in ("larkmoor", "edelgrat", "northbound")]
    games.append(os.path.join(HERE, "neo-sample"))
    games += sorted(g for g in glob.glob(os.path.join(HERE, "neo-kit*")) if os.path.isfile(os.path.join(g, "manifest.json")))
    return games


def expect_of(game):
    path = os.path.join(game, "tests", "solve-expect.json")
    if os.path.isfile(path):
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    if os.path.basename(game).startswith("neo-kit"):
        return {"goal": "puzzles"}
    return {"goal": "win", "winnable": True}


def run_one(a, game):
    name = os.path.basename(os.path.normpath(game))
    out = os.path.join(a["out"], name)
    os.makedirs(out, exist_ok=True)
    exp = expect_of(game)
    cmd = [a["krolneo"], game, "--fonts", a["fonts"], "--solve", out]
    if a["runtime"]:
        cmd += ["--runtime", a["runtime"]]
    if exp.get("goal") == "puzzles":
        # (A game of puzzles: explored only as far as it takes to open each one.)
        cmd += ["--solve-option", "goal=puzzles", "--solve-option", "explore_states=%d" % exp.get("explore_states", 300)]
    for k, v in (exp.get("options") or {}).items():
        cmd += ["--solve-option", "%s=%s" % (k, str(v).lower() if isinstance(v, bool) else v)]
    walk = os.path.join(game, "tests", "walkthrough.txt")
    if os.path.isfile(walk) and exp.get("goal") != "puzzles":
        cmd += ["--compare", walk]
    with open(os.path.join(out, "krolneo.log"), "w", encoding="utf-8", errors="replace") as log:
        code = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT).returncode
    report_path = os.path.join(out, "solve-report.json")
    if not os.path.isfile(report_path):
        return name, False, "no report (krolneo exit %d; see %s)" % (code, os.path.join(out, "krolneo.log"))
    with open(report_path, encoding="utf-8") as f:
        report = json.load(f)
    kinds = [p.get("kind") for p in report.get("problems", [])]
    why = []
    if exp.get("goal", "win") == "win" and "winnable" in exp and bool(report.get("winnable")) != bool(exp["winnable"]):
        why.append("winnable is %s" % report.get("winnable"))
    if exp.get("goal") == "puzzles" and not report.get("puzzles"):
        why.append("no puzzle was opened")
    disagreed = (report.get("rechecks") or {}).get("disagreed", 0)
    if disagreed:
        why.append("%d dead end(s) searched again disagreed (something reused was wrong)" % disagreed)
    audited = len(report.get("audit") or [])
    if audited:
        why.append("%d reused answer(s) disagreed with a fresh look (audit)" % audited)
    wanted = exp.get("problems")
    if wanted is not None:
        for k in wanted:
            if k not in kinds:
                why.append("no %s found" % k)
    else:
        left = exp.get("unsolvable") or {}
        bad = [p for p in report.get("problems", []) if p.get("kind") not in ALLOWED and
               not (p.get("kind") == "unsolved puzzle" and p.get("puzzle") in left)]
        for z in report.get("puzzles", []):
            if z.get("id") in left and z.get("solved"):
                why.append("%s solved, though it is listed unsolvable (%s)" % (z.get("id"), left[z.get("id")]))
        for p in bad[:5]:
            why.append("%s: %s%s" % (p.get("kind"), p.get("puzzle") or p.get("at") or "", (" (" + p["why"] + ")") if p.get("why") else ""))
    line = ""
    if report.get("route"):
        line = "route %d actions" % report["route"].get("actions", 0)
        with open(os.path.join(out, "krolneo.log"), encoding="utf-8", errors="replace") as f:
            for l in f:
                if l.startswith("actions: "):
                    line = l.strip()
    solved = sum(1 for z in report.get("puzzles", []) if z.get("solved"))
    line += ("; " if line else "") + "%d/%d puzzles solved, %d endings" % (solved, len(report.get("puzzles", [])), len(report.get("endings", [])))
    return name, not why, line + ("" if not why else " -- " + "; ".join(why))


def main():
    a = args_of(sys.argv[1:])
    games = a["games"] or default_games()
    if a["only"]:
        games = [g for g in games if a["only"] in os.path.basename(g)]
    os.makedirs(a["out"], exist_ok=True)
    fails = 0
    with ThreadPoolExecutor(max_workers=max(1, a["jobs"])) as pool:
        for name, ok, text in pool.map(lambda g: run_one(a, g), games):
            print("%s %s: %s" % ("PASS" if ok else "FAIL", name, text), flush=True)
            fails += 0 if ok else 1
    print("failures: %d" % fails)
    sys.exit(min(fails, 100))


if __name__ == "__main__":
    main()
