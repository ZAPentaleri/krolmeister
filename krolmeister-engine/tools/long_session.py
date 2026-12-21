# Part of the Krolmeister Project (2019-2026).
"""The long-session check of a title: from a new game, a few hundred changes of scene made by a seeded walk, with the
game's memory and its work per second measured at the same place every so often. A title fails when any of them grows
steadily with the changes of scene or with the time played.

    python tools/long_session.py OUT_FOLDER TITLE [TITLE ...] [--tools DIST] [--changes N] [--every N] [--seed N]
        [--seconds N]
    python tools/long_session.py OUT_FOLDER all [...]

TITLE is a canonical id as in certify.py; "all" is every title start_check knows. Each title is begun as a player
begins it (tools/start_check.py's way in: its menu's New Game and the like), then walked:
  - chunk engines (1 to 18): krolrun's "walk" (the automatic player's steps one after another, never going back to a
    kept state: a place clicked, a reply chosen, the phone used, an item taken in hand; a numbered scene jumped to
    wherever eight steps change no scene), which stops for a measure every EVERY changes;
  - Lua engines: krollua's "serve": a place that takes a click, or an enabled control of the interface (its menu,
    phone and the like, but none that quits the program or begins a new game), picked by the seed among those the
    game offers (krol_debug_places), clicked, and the game run on (longer while someone speaks); a numbered scene of
    the package jumped to (the test aid's jump) wherever eight steps change no scene of the main stream.
At each measure the game is taken back to the scene it stood in when the walk began, run there two seconds, then:
  - the program's own memory (private bytes);
  - Lua engines: the scripts' heap after a full collection, the records of all streams and the streams, and the heap
    the scripts make and drop in a third of a second of play there (with collection held); past the way in, the Lua
    titles' frames are worked but not drawn (krol_puzzle_fast), so drawing is not measured there;
  - the program's processor time over three seconds of play there (both engines).
The same scene played the same way costs the same at every measure when nothing is kept that should be let go. A
title FAILS when, over the measures after the first, a measure rises at most steps (seven in ten or more) by more than
its allowance from the first to the last (memory: 200 MB or 30 percent; Lua heap: 16 MB or 30 percent; records: 20
or 20 percent; processor time and dropped heap per second of play: twice the first and more than a floor). Each run is
kept short (minutes; at most TITLE_SECONDS, or --seconds) and is stopped when the program passes MEMORY_CAP_MB. The measures go to
OUT_FOLDER/<title>/measures.tsv with the tool's own output beside them; one line per title is printed. A test tool,
never built into a client; --tools names the folder of the built tools (default build-dirs/windows/dist-tests). The
walk uses a fixed seed (1 unless given), so a run goes the same way each time on the same build.
"""

import os
import random
import re
import subprocess
import sys
import threading
import time

import psutil

import workspace
from load_check import EMU, packages_by_title
from start_check import CHUNK, ENDED, LUA, SEED, Serve, lua_way_in

CHANGES = 300  # (scene changes a walk makes)
EVERY = 25  # (scene changes between measures)
STILL = 8  # (steps with no change of scene before a jump)
MEMORY_CAP_MB = 2800  # (a run is stopped when the program's private bytes pass this)
TITLE_SECONDS = 1500  # (the most one title's walk may take on this machine)
# (Controls the Lua walk never presses: those that end the program or begin another game, by their names or words.)
NOT_PRESSED = re.compile(r"quit|exit_?to|exit_?game|new_?game|newgame", re.I)
# (Allowances, see the docstring: (absolute, share of the first) for amounts that may not grow, and (factor, floor) for
# work per second of play.)
GROWTH = {"private_mb": (200, 0.30), "heap_mb": (16, 0.30), "records": (20, 0.20)}
WORK = {"cpu_ms_per_s": (2.0, 150), "dropped_kb_per_s": (2.0, 2048)}


def mb(n):
    return n / 1048576.0


def rising(values):
    """The share of steps from one measure to the next that rise."""
    steps = list(zip(values, values[1:]))
    return sum(1 for a, b in steps if b > a) / len(steps) if steps else 0.0


def judge(samples):
    """What grows over the measures after the first: a list of lines, empty when nothing does."""
    found = []
    later = samples[1:]
    if len(later) < 4:
        return []
    for key, (most, share) in GROWTH.items():
        values = [m[key] for m in later if key in m]
        if len(values) < 4:
            continue
        grew = values[-1] - values[0]
        if grew > max(most, share * abs(values[0])) and rising(values) >= 0.7:
            found.append("%s grows %.1f -> %.1f over %d scene changes" % (key, values[0], values[-1],
                                                                          later[-1]["changes"] - later[0]["changes"]))
    for key, (factor, floor) in WORK.items():
        values = [m[key] for m in later if key in m]
        if len(values) < 4:
            continue
        first = sorted(values[:3])[1]
        last = sorted(values[-3:])[1]
        if last > factor * first and last - first > floor and rising(values) >= 0.6:
            found.append("%s grows %.0f -> %.0f" % (key, first, last))
    return found


class Watch:
    """The program's memory, watched from beside it; `over` is set when it passes the cap."""

    def __init__(self, pid):
        self.proc = psutil.Process(pid)
        self.peak = 0
        self.over = False
        self.done = False
        threading.Thread(target=self.run, daemon=True).start()

    def private(self):
        try:
            return self.proc.memory_info().private
        except psutil.Error:
            return 0

    def cpu(self):
        try:
            t = self.proc.cpu_times()
            return t.user + t.system
        except psutil.Error:
            return 0.0

    def run(self):
        while not self.done:
            now = self.private()
            self.peak = max(self.peak, now)
            if mb(now) > MEMORY_CAP_MB:
                self.over = True
                try:
                    self.proc.kill()
                except psutil.Error:
                    pass
                return
            time.sleep(0.5)


def write(folder, samples):
    keys = []
    for m in samples:
        for k in m:
            if k not in keys:
                keys.append(k)
    with open(os.path.join(folder, "measures.tsv"), "w", encoding="utf-8") as f:
        f.write("\t".join(keys) + "\n")
        for m in samples:
            f.write("\t".join(("%.1f" % m[k]) if isinstance(m.get(k), float) else str(m.get(k, "")) for k in keys) + "\n")


# ── chunk engines ──────────────────────────────────────────────────────────

def chunk_session(title, package, tools, folder, changes, every, seed):
    steps, _ = CHUNK[title]
    lines = ["seed %d" % SEED, "startmenu new"] + steps + ["wait 3000", "settle", "walk %d %d %d" % (changes, seed, every)]
    script = os.path.join(folder, "walk-script.txt")
    with open(script, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    env = dict(os.environ)
    env["KROL_FONTS"] = os.path.join(EMU, "core", "third_party", "fonts")
    env["KROL_SAVES"] = os.path.join(folder, "saves")
    env["KROL_SOUND_OFF"] = "1"
    os.makedirs(env["KROL_SAVES"], exist_ok=True)
    proc = subprocess.Popen([os.path.join(tools, "krolrun.exe"), package, folder, script], cwd=folder, env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8",
                            errors="replace")
    watch = Watch(proc.pid)
    samples, said, began = [], [], None
    started = time.time()
    timer = threading.Timer(TITLE_SECONDS, proc.kill)
    timer.start()
    with open(os.path.join(folder, "tool-output.txt"), "w", encoding="utf-8") as log:
        for line in proc.stdout:
            log.write(line)
            log.flush()
            line = line.rstrip("\n")
            m = re.match(r"  walk measure begin (\d+) (\d+)", line)
            if m:
                began = (int(m.group(1)), int(m.group(2)), watch.cpu(), time.time())
                continue
            m = re.match(r"  walk measure end (\d+) (.*)", line)
            if m and began:
                cpu = watch.cpu() - began[2]
                samples.append({"changes": began[0], "game_s": began[1] // 1000, "wall_s": int(time.time() - started),
                                "private_mb": mb(watch.private()), "cpu_ms_per_s": cpu * 1000 / 3.0, "at": m.group(2).replace(" ", "_")})
                continue
            if line.startswith(("  walk done", "  walk problem", "  walk error", "  walk ended")):
                said.append(line.strip())
            if ENDED in line:
                said.append(line.strip())
    proc.wait()
    timer.cancel()
    watch.done = True
    # (An end the walk saw in play is the title's; one within a jump's first second or the step after it is put down to
    # the jump, a scene entered with none of the way there behind it, and only told.)
    ended = any(l.startswith("walk ended") and "in play" in l for l in said)
    return samples, said, watch, proc.returncode, ended


# ── Lua engines ────────────────────────────────────────────────────────────

def value(lines):
    for line in lines:
        if line.startswith("= "):
            return line[2:]
    return ""


def lua_scenes(s):
    got = value(s.ask("lua local out = {} local ok, t = pcall(krol.archive_names, 'ciftree', 3) "
                      "if ok and type(t) == 'table' then for _, n in ipairs(t) do out[#out + 1] = n end end "
                      "local ok2, l = pcall(krol.archive_names) "
                      "if ok2 and type(l) == 'table' then for _, f in ipairs(l) do local stem = f:match('([^/]*)%.[Cc][Ii][Ff]$') "
                      "if stem then out[#out + 1] = stem end end end return table.concat(out, ' ')"))
    names = {n.upper(): n for n in got.split() if re.fullmatch(r"[Ss]\d+", n)}
    return sorted(names.values())


def lua_measure(s, watch, home, changes, game_ms, started):
    s.ask("lua krol_debug_scene(%r)" % home)
    s.ask("tick 2000")
    m = {"changes": changes, "game_s": game_ms // 1000, "wall_s": int(time.time() - started)}
    heap = value(s.ask("lua collectgarbage('collect') collectgarbage('collect') return collectgarbage('count')"))
    try:
        m["heap_mb"] = float(heap) / 1024.0
    except ValueError:
        pass
    # (The streams and their records, as krol_debug_clickables tells them: "{NAME SCENE ... records=N active=N ...}".)
    streams = re.findall(r"\{\S+ \S+[^}]*? records=(\d+) active=(\d+)", value(s.ask("lua return krol_debug_clickables()")))
    if streams:
        m["records"] = sum(int(n) for n, _ in streams)
        m["streams"] = len(streams)
    s.ask("lua collectgarbage('stop') krol.longSessionHeap = collectgarbage('count')")
    s.ask("tick 330")
    dropped = value(s.ask("lua local d = collectgarbage('count') - krol.longSessionHeap collectgarbage('restart') return d"))
    try:
        m["dropped_kb_per_s"] = float(dropped) * 1000 / 330.0
    except ValueError:
        pass
    cpu = watch.cpu()
    s.ask("tick 3000")
    m["cpu_ms_per_s"] = (watch.cpu() - cpu) * 1000 / 3.0
    m["private_mb"] = mb(watch.private())
    m["at"] = s.main_scene()
    return m


def lua_session(title, package, tools, folder, changes, every, seed):
    s = Serve(os.path.join(tools, "krollua.exe"), package, folder)
    watch = Watch(s.proc.pid)
    samples, said = [], []
    started = time.time()
    try:
        if not lua_way_in(s, title, said):
            return samples, ["the way in stopped: " + "; ".join(said)], watch, 1, s.ended
        before = LUA[title][1]
        s.wait(lambda sc: sc not in before and sc != "", 30)
        for _ in range(60):
            if s.has_place():
                break
            s.ask("tick 5000")
        home = s.main_scene()
        # (From here the frames are worked but not drawn, as the puzzle test runs them: the state of play is the same.)
        s.ask("lua if krol_puzzle_fast then return krol_puzzle_fast() end")
        scenes = lua_scenes(s)
        rng = random.Random(seed)
        game_ms = 0
        samples.append(lua_measure(s, watch, home, 0, game_ms, started))
        at, changed, still, jumps, steps, since_jump = s.main_scene(), 0, 0, 0, 0, 99
        while changed < changes and not s.ended and not watch.over and time.time() - started < TITLE_SECONDS:
            steps += 1
            if still >= STILL and scenes:
                s.ask("lua krol_debug_scene(%r)" % rng.choice(scenes))
                s.ask("tick 1500")
                game_ms += 1500
                jumps += 1
                still = 0
                since_jump = 0
            else:
                places = [p.split(" ") for p in value(s.ask("lua return krol_debug_places()")).split("\x1f") if p]
                options = []
                for p in places:
                    if p[0] == "P" and len(p) >= 5:
                        options.append((int(p[1]), int(p[2])))  # (krol_debug_places gives a place by its middle)
                    elif p[0] == "B" and len(p) >= 5 and not NOT_PRESSED.search(" ".join(p[5:])):
                        options.append((int(p[1]), int(p[2])))
                since_jump += 1
                if options:
                    x, y = rng.choice(options)
                    s.click(x, y)
                s.ask("tick 1500")
                game_ms += 1800
                for _ in range(8):
                    if value(s.ask("lua return krol_debug_talking()")) != "true":
                        break
                    s.ask("tick 750")
                    game_ms += 750
            now = s.main_scene()
            if now != at:
                at = now
                changed += 1
                still = 0
                if changed % every == 0:
                    samples.append(lua_measure(s, watch, home, changed, game_ms, started))
                    game_ms += 5330
                    at = s.main_scene()
                    since_jump = 0
            else:
                still += 1
        said.append("walk done: %d scene changes, %d steps, %d jumps, %d s of play" % (changed, steps, jumps, game_ms // 1000))
        if changed < changes:
            said.append("walk stopped short at %d of %d changes" % (changed, changes))
        # (An end within a jump's first moments or the click after it is put down to the jump and only told.)
        if s.ended:
            said.append("walk ended: the program ended %s: %s" % ("in play" if since_jump > 1 else "within a jump's first second or the click after it", last_said(s)))
        return samples, said, watch, 0, s.ended and since_jump > 1
    finally:
        watch.done = True
        s.close()


def last_said(s):
    s.log.flush()
    with open(s.log.name, encoding="utf-8", errors="replace") as f:
        lines = f.read().split("\n")
    for i in range(len(lines) - 1, -1, -1):
        if ENDED in lines[i]:
            near = [l for l in lines[max(0, i - 6):i + 1] if l and not l.startswith(("> ", "@ ", "= ", "."))]
            return " | ".join(near)[-400:]
    return "?"


def main(argv):
    tools = workspace.WINDOWS_TEST_TOOLS
    global TITLE_SECONDS
    changes, every, seed = CHANGES, EVERY, 1
    for flag in ("--tools", "--changes", "--every", "--seed", "--seconds"):
        if flag in argv:
            at = argv.index(flag)
            v = argv[at + 1]
            del argv[at:at + 2]
            if flag == "--tools":
                tools = v
            elif flag == "--changes":
                changes = int(v)
            elif flag == "--every":
                every = int(v)
            elif flag == "--seconds":
                TITLE_SECONDS = int(v)
            else:
                seed = int(v)
    if len(argv) < 2:
        print(__doc__)
        return 2
    out, titles = os.path.abspath(argv[0]), argv[1:]
    if titles == ["all"]:
        titles = list(CHUNK) + [t for t in LUA if t not in CHUNK]
    known = packages_by_title()
    worst = 0
    for title in titles:
        title = title.lstrip("0") if title.isdigit() else title
        if title not in known or (title not in CHUNK and title not in LUA):
            print("%s: not a title this check knows, or no package" % title)
            worst = 1
            continue
        folder = os.path.join(out, title)
        os.makedirs(folder, exist_ok=True)
        run = chunk_session if title in CHUNK else lua_session
        samples, said, watch, code, ended = run(title, known[title][0], tools, folder, changes, every, seed)
        # (A walk cut short by an end that a jump brought on is walked again with the next seeds, twice at most.)
        for again in (1, 2):
            if ended or len(samples) >= 5 or not any("within a jump" in l for l in said):
                break
            said_before = said[-1]
            samples, said, watch, code, ended = run(title, known[title][0], tools, folder, changes, every, seed + again)
            said.append("walked again with seed %d after: %s" % (seed + again, said_before))
        write(folder, samples)
        found = judge(samples)
        if watch.over:
            found.append("the program passed %d MB and was stopped" % MEMORY_CAP_MB)
        if ended:
            found.append("the program ended during the walk")
        verdict = "FAILS" if found else ("holds" if len(samples) >= 5 else "not judged (%d measures; the walk was cut short)" % len(samples))
        first = samples[0] if samples else {}
        last = samples[-1] if samples else {}
        summary = "private %.0f -> %.0f MB (peak %.0f)" % (first.get("private_mb", 0), last.get("private_mb", 0), mb(watch.peak))
        if "heap_mb" in first:
            summary += ", heap %.1f -> %.1f MB" % (first["heap_mb"], last.get("heap_mb", 0))
        summary += ", cpu %.0f -> %.0f ms/s" % (first.get("cpu_ms_per_s", 0), last.get("cpu_ms_per_s", 0))
        print("%s: %s (%s; %d measures; %s)%s" % (title, verdict, summary, len(samples), "; ".join(said[:5]),
                                                  "" if not found else " -- " + "; ".join(found)), flush=True)
        if found:
            worst = 1
    return worst


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
