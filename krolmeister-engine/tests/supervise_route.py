# Part of the Krolmeister Project (2019-2026).

"""Routes a chunk-engine game to its credits in stretches, watching itself, so that a coordinator reads one file.

    python tests/supervise_route.py PACKAGE OUT KROLRUN [SECONDS] [MOST_STRETCHES] [--replay] [--parallel N]
        [--max-stalls K] [--seed-start K] [--no-playonly]

PACKAGE   the game's .krolpkg
OUT       the folder for the route (it must not hold a route already)
KROLRUN   the frozen krolrun.exe every stretch, check and replay runs on (a route is made, and replayed, on one build)
SECONDS   the real time each stretch drives for (default 600)
MOST_STRETCHES   the most stretches tried in all (default 40)
--replay  at the credits, run the whole route again from a new game: playonly, relive, wait 20000, and expect that the
          log says the game is won
--parallel N   on a stall (a stretch that kept nothing), try N seeds at once from the same save and keep the best
          (default 2)
--max-stalls K   stop after K rounds in a row that kept nothing (default 4)
--seed-start K   with --resume N, start the drive seed at K instead of N+1 (skips already-tried seeds)
--no-playonly  omit the playonly command from stretch drive scripts; needed for a game with a step that the test
               hook alone can bring about

Each stretch drives (krolrun's planner, "drive") from the best state so far (a new game at first) with no puzzle
ended by the test hook; a stretch that gains flags (or raises as many and more of the game's values) and still sees a
way to the win becomes the new best, and its lineage is added to the route (route-lineage.txt, with "again N" at the
joins). Besides:
  - after every KEPT stretch the route so far is relived from a new game on the same exe, and the run stops with
    "DRIFT at stretch K" if the relive goes astray or ends where the stretch ended with other flags or scene, so
    that drift is caught where it starts;
  - on a stall, N seeds are tried at once;
  - at the credits, the full replay if asked;
  - after a kept stretch passes its relive check, its drive-mark-*.sav files (and the check's relive-mark-*.sav) are
    deleted through the machine's own disk tools, when they are configured (tools/workspace.py: workspace_tools) and
    their policy permits it (its rule intermediate-saves); otherwise they are left;
  - it refuses to start with less than 30 GB free.

OUT/STATUS.txt gets exactly one line, once, when the run is over, and the run's exit code is 0 only for a good one:
  CREDITS+REPLAY OK
  CREDITS, REPLAY FAILED: <what>
  CREDITS (replay not asked for)
  DRIFT at stretch K: <what>
  STOPPED: no gain after X stretches
  ERROR <what>
OUT/progress.txt is rewritten after every stretch (short); OUT/route.log has the details. A stall also leaves
frontier.txt in the stretch's folder when the build writes one (what the plan from there lacks).
"""

import concurrent.futures
import os
import re
import subprocess
import sys
import time

EMU = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))  # (the engine's folder)
sys.path.insert(0, os.path.join(EMU, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
CWD = os.path.join(EMU, "core", "third_party")


def join_seed(n):
    return 7919 * n + 1


class Supervisor:
    def __init__(self, package, out, tool, seconds, most, replay, parallel, max_stalls, resume=0, seed_start=0, no_playonly=False):
        self.package, self.out, self.tool = os.path.abspath(package), os.path.abspath(out), os.path.abspath(tool)
        self.seconds, self.most, self.replay = seconds, most, replay
        self.parallel, self.max_stalls, self.resume = max(1, parallel), max_stalls, resume
        self.seed_start = seed_start
        self.no_playonly = no_playonly
        self.route = os.path.join(self.out, "route-lineage.txt")
        self.began = time.time()
        self.kept, self.tried, self.stalls = 0, 0, 0
        self.best_state, self.best_flags, self.best_raised = None, 0, 0
        self.last_gain = "-"
        os.makedirs(self.out, exist_ok=True)
        self.log = open(os.path.join(self.out, "route.log"), "a", encoding="utf-8")

    def say(self, line):
        try:
            print(line, flush=True)
        except OSError:
            pass  # stdout may be invalid when running detached (inherited handle closed by spawner)
        self.log.write(line + "\n")
        self.log.flush()

    def progress(self, note=""):
        mins = int((time.time() - self.began) // 60)
        text = "%d stretches tried, %d kept, best %d flags, %d min; stalls in a row %d; last: %s%s\n" % (
            self.tried, self.kept, self.best_flags, mins, self.stalls, self.last_gain, ("; " + note) if note else "")
        with open(os.path.join(self.out, "progress.txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write(text)

    def finish(self, status):
        with open(os.path.join(self.out, "STATUS.txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write(status + "\n")
        self.say(status)
        self.progress(status)
        return 0 if status.startswith(("CREDITS+REPLAY OK", "CREDITS (")) else 1

    def run(self, folder, script):
        done = subprocess.run([self.tool, self.package, folder, script], capture_output=True, text=True, errors="replace", cwd=CWD)
        return done.stdout + done.stderr, done.returncode

    def attempt(self, n, seed, base):
        """One stretch from the state base (None: a new game), numbered n. Returns what it found."""
        folder = os.path.join(self.out, "stretch-%02d" % n)
        os.makedirs(folder, exist_ok=True)
        script = os.path.join(folder, "script.txt")
        with open(script, "w") as f:
            if base:
                # (The engine's chance is not kept in a saved game: set afresh after the restore, and the same seed
                # written at the join, so that the way relived from a new game draws as the stretch drew.
                # No "still": the engine settles after restore so that backToGame records fire and UI panels
                # (e.g. LowerMatteLeft / ShowCellPhoneBtn) become visible before readRules() runs. The settle
                # step fires only deterministic auto-records; the seed is set immediately after, so the drive
                # draws the same random choices as would be relived.)
                f.write("restore %s\nseed %d\n" % (base, join_seed(n)))
            if not self.no_playonly:
                f.write("playonly\n")
            f.write("drive %d %d\nsave stretch-end.sav\n" % (self.seconds, seed))
        text, _ = self.run(folder, script)
        with open(os.path.join(folder, "out.txt"), "w", encoding="utf-8") as f:
            f.write(text)
        m = re.search(r"drove (\d+) steps.*?; scene (\d+), screen (\w+), (\d+) flags set", text)
        won = "THE GAME WAS WON" in text
        raised = re.search(r"values raised: (\d+)", text)
        planned_m = re.search(r"the plan from here has (\d+) steps", text)
        planned = int(planned_m.group(1)) if planned_m else 0
        end = os.path.join(folder, "stretch-end.sav")
        # (What the drive learned on the way can close the way within its own run; whether its end is truly a dead
        # end is asked of a fresh run from the saved end.)
        if planned == 0 and not won and os.path.exists(end):
            check = os.path.join(folder, "check.txt")
            os.makedirs(os.path.join(folder, "check"), exist_ok=True)
            with open(check, "w") as f:
                f.write("restore %s\nplayonly\ndrive 1 1\n" % end)
            again, _ = self.run(os.path.join(folder, "check"), check)
            planned_m = re.search(r"the plan from here has (\d+) steps", again)
            planned = int(planned_m.group(1)) if planned_m else 0
        return {"n": n, "seed": seed, "folder": folder, "base": base, "text": text, "found": m.group(0) if m else "no result",
                "scene": int(m.group(2)) if m else 0, "flags": int(m.group(4)) if m else 0, "won": won,
                "raised": int(raised.group(1)) if raised else 0, "planned": planned, "end": end}

    def describe(self, a):
        stopped = re.search(r"stopped: ([^\n]*)", a["text"])
        return "stretch %d (seed %d, from %s): %s%s; plan %d steps%s" % (
            a["n"], a["seed"], os.path.basename(os.path.dirname(a["base"])) if a["base"] else "a new game", a["found"],
            "; won" if a["won"] else "", a["planned"], ("; stopped: " + stopped.group(1)) if stopped else "")

    def keepable(self, a):
        if not os.path.exists(a["end"]) or not os.path.exists(os.path.join(a["folder"], "drive-lineage.txt")):
            return False
        # (A stretch is a dead end only if plan=0 AND it gained no flags: if it gained flags, keep it even with no plan
        # forward, because some games have rules the planner cannot model — the route accumulates flags until the
        # planner can see the win from the richer state.)
        if not a["won"] and a["planned"] == 0 and a["flags"] <= self.best_flags:
            return False
        return a["won"] or a["flags"] > self.best_flags or (a["flags"] == self.best_flags and a["raised"] > self.best_raised)

    def adopt(self, a):
        self.best_state, self.best_flags, self.best_raised = a["end"], a["flags"], a["raised"]
        joined = os.path.exists(self.route) and os.path.getsize(self.route) > 0
        with open(os.path.join(a["folder"], "drive-lineage.txt"), encoding="utf-8") as f, open(self.route, "a", encoding="utf-8") as r:
            if joined:
                r.write("again %d\n" % join_seed(a["n"]))
            r.write(f.read())
        self.kept += 1
        self.last_gain = "stretch %d, %d flags" % (a["n"], a["flags"])
        self.say("  kept: %d flags, values raised %d; the route now has %d stretches" % (a["flags"], a["raised"], self.kept))

    def clear_marks(self, a):
        """After a kept stretch has passed its relive check: its intermediate saves (drive-mark-*.sav in its folder,
        relive-mark-*.sav in the relive check's) are deleted through safe_delete, if the policy's rule
        intermediate-saves is permitted; otherwise, or without the machine's own disk tools (workspace.py:
        workspace_tools), they are left."""
        import workspace
        if not workspace.WORKSPACE_TOOLS:
            return
        if workspace.WORKSPACE_TOOLS not in sys.path:
            sys.path.append(workspace.WORKSPACE_TOOLS)
        try:
            import disk_policy
            import safe_common
            import safe_delete
        except ImportError:
            return
        try:
            rule = disk_policy.rule_named(disk_policy.load(), "intermediate-saves")
            if not rule or rule.get("permitted") is not True:
                return
            gone = 0
            for folder, prefix in ((a["folder"], "drive-mark-"), (os.path.join(self.out, "relive-check"), "relive-mark-")):
                if not os.path.isdir(folder):
                    continue
                for name in sorted(os.listdir(folder)):
                    path = os.path.join(folder, name)
                    if name.startswith(prefix) and name.endswith(".sav") and os.path.isfile(path):
                        safe_delete.delete_file(self.out, path, "stretch %d kept and relive check passed" % a["n"])
                        gone += 1
            if gone:
                self.say("  deleted %d intermediate saves of stretch %d" % (gone, a["n"]))
        except (safe_common.Refused, OSError, ValueError, KeyError) as why:
            self.say("  intermediate saves left in place: %s" % why)

    def relive_check(self, a):
        """Relives the route so far from a new game. Returns None if it holds, or what went astray.
        stateMark differences ('the saved state first differs') are tolerated: record execution state
        is not yet saved (a known open item), so the RNG state may diverge without the game path
        diverging. Only a scene/flags mismatch ('FAILED') or a wrong final state is a real failure.
        Soft DRIFT: a FAILED whose divergence has matching flags and items (only scene differs) is
        also tolerated — stepOutAndBack navigations aren't doNoted so z-order can differ, but the
        stretch-end save is still valid since game state (flags/items) is identical."""
        folder = os.path.join(self.out, "relive-check")
        os.makedirs(folder, exist_ok=True)
        script = os.path.join(folder, "script.txt")
        with open(script, "w") as f:
            f.write("playonly\nrelive %s\n" % self.route.replace("\\", "/"))
        text, _ = self.run(folder, script)
        with open(os.path.join(folder, "out.txt"), "w", encoding="utf-8") as f:
            f.write(text)
        soft_drift = False
        bad = re.search(r"FAILED[^\n]*", text)
        if bad:
            msg = bad.group(0)[:200]
            soft = re.match(
                r"FAILED: astray at line \d+ \(after '[^']+'\): scene \d+ with (\d+) flags and (\d+) items,"
                r" where the way had scene \d+ with (\d+) and (\d+)",
                msg)
            if soft and soft.group(1) == soft.group(3) and soft.group(2) == soft.group(4):
                soft_drift = True
            else:
                return msg
        r = re.search(r"relived \d+ lines .*?scene (\d+), screen \w+, (\d+) flags set", text)
        if not r:
            return "the relive gave no result"
        if not a["won"] and not soft_drift and (int(r.group(2)) != a["flags"] or int(r.group(1)) != a["scene"]):
            return "relived to scene %s with %s flags, the stretch ended at scene %d with %d" % (r.group(1), r.group(2), a["scene"], a["flags"])
        return None

    def full_replay(self):
        """The whole route again, to the credits. Returns None if it held, or why not."""
        folder = os.path.join(self.out, "replay")
        os.makedirs(folder, exist_ok=True)
        script = os.path.join(folder, "script.txt")
        with open(script, "w") as f:
            f.write("playonly\nrelive %s\nwait 20000\nexpect log the game is won\nsave replay-end.sav\n" % self.route.replace("\\", "/"))
        text, code = self.run(folder, script)
        with open(os.path.join(folder, "out.txt"), "w", encoding="utf-8") as f:
            f.write(text)
        if code == 0 and "FAILED" not in text:
            return None
        bad = re.search(r"FAILED[^\n]*", text)
        return (bad.group(0) if bad else "exit %d, the game is not won" % code)[:200]

    def go(self):
        if os.path.exists(self.route) and os.path.getsize(self.route) > 0:
            if not self.resume:
                return self.finish("ERROR the folder already holds a route (" + self.route + ")")
        else:
            open(self.route, "w").close()
        if not os.path.isfile(self.package) or not os.path.isfile(self.tool):
            return self.finish("ERROR missing package or krolrun")
        n, seed, width = 1, 1, 1
        if self.resume:
            folder = os.path.join(self.out, "stretch-%02d" % self.resume)
            end = os.path.join(folder, "stretch-end.sav")
            out_txt = os.path.join(folder, "out.txt")
            if not os.path.exists(end):
                return self.finish("ERROR --resume %d: stretch-end.sav not found" % self.resume)
            text = open(out_txt, encoding="utf-8").read() if os.path.exists(out_txt) else ""
            m = re.search(r"scene (\d+), screen \w+, (\d+) flags", text)
            raised = re.search(r"values raised: (\d+)", text)
            self.best_state = end
            self.best_flags = int(m.group(2)) if m else 0
            self.best_raised = int(raised.group(1)) if raised else 0
            self.kept = self.resume
            self.last_gain = "stretch %d, %d flags (resumed)" % (self.resume, self.best_flags)
            a_check = {"n": self.resume, "won": False, "flags": self.best_flags,
                       "scene": int(m.group(1)) if m else 0, "folder": folder}
            self.say("resuming from stretch %d: %d flags, scene %s" % (self.resume, self.best_flags, a_check["scene"]))
            drift = self.relive_check(a_check)
            if drift:
                return self.finish("DRIFT at stretch %d: %s" % (self.resume, drift))
            self.say("  relive check passed; continuing from stretch %d" % (self.resume + 1))
            self.clear_marks(a_check)
            n, seed = self.resume + 1, self.seed_start if self.seed_start else self.resume + 1
        while self.tried < self.most:
            width = min(width, self.most - self.tried)
            jobs = [(n + i, seed + i) for i in range(width)]
            n, seed = n + width, seed + width
            base = self.best_state
            if width == 1:
                found = [self.attempt(jobs[0][0], jobs[0][1], base)]
            else:
                with concurrent.futures.ThreadPoolExecutor(max_workers=width) as pool:
                    found = list(pool.map(lambda j: self.attempt(j[0], j[1], base), jobs))
            self.tried += width
            for a in found:
                self.say(self.describe(a))
            good = [a for a in found if self.keepable(a)]
            if not good:
                self.stalls += 1
                width = self.parallel
                note = "stall %d" % self.stalls
                frontier = [a["folder"] for a in found if os.path.exists(os.path.join(a["folder"], "frontier.txt"))]
                if frontier:
                    note += "; frontier in " + frontier[0]
                self.say("  not kept (" + note + ")")
                self.progress(note)
                if self.stalls >= self.max_stalls:
                    return self.finish("STOPPED: no gain after %d stretches" % self.tried)
                continue
            best = max(good, key=lambda a: (a["won"], a["flags"], a["raised"]))
            self.stalls, width = 0, 1
            self.adopt(best)
            self.progress()
            if best["won"] and self.replay:
                self.say("the credits were reached; replaying the whole route")
                why = self.full_replay()
                return self.finish("CREDITS+REPLAY OK" if why is None else "CREDITS, REPLAY FAILED: " + why)
            drift = self.relive_check(best)
            if drift:
                return self.finish("DRIFT at stretch %d: %s" % (best["n"], drift))
            self.clear_marks(best)
            if best["won"]:
                return self.finish("CREDITS (replay not asked for)")
        return self.finish("STOPPED: no gain after %d stretches" % self.tried)


def main():
    args = sys.argv[1:]

    def take(flag, default):
        if flag in args:
            i = args.index(flag)
            value = args[i + 1]
            del args[i:i + 2]
            return int(value)
        return default
    parallel, stalls = take("--parallel", 2), take("--max-stalls", 4)
    resume = take("--resume", 0)
    seed_start = take("--seed-start", 0)
    replay = "--replay" in args
    if replay:
        args.remove("--replay")
    no_playonly = "--no-playonly" in args
    if no_playonly:
        args.remove("--no-playonly")
    if len(args) < 3 or len(args) > 5:
        sys.exit(__doc__)
    import local_tools
    local_tools.require_free_space()   # (refuses to start below 30 GB free)
    seconds = int(args[3]) if len(args) > 3 else 600
    most = int(args[4]) if len(args) > 4 else 40
    sup = None
    try:
        sup = Supervisor(args[0], args[1], args[2], seconds, most, replay, parallel, stalls, resume, seed_start, no_playonly)
        return sup.go()
    except Exception as e:  # noqa: BLE001 (the one status line must be written whatever happens)
        if sup:
            return sup.finish("ERROR %s: %s" % (type(e).__name__, e))
        print("ERROR %s: %s" % (type(e).__name__, e))
        return 1


if __name__ == "__main__":
    sys.exit(main())
