# Part of the Krolmeister Project (2019-2026).
"""The start check of a title: from the program's start through its start-up screens and its own start menu into a new
game's first playable scene, as a player gets there, with the clicks a player gives (it plays nothing past that scene).

    python tools/start_check.py OUT_FOLDER TITLE [TITLE ...] [--tools DIST]
    python tools/start_check.py OUT_FOLDER all [--tools DIST]

TITLE is a canonical id as in certify.py (1 to 32, 01R, D01, D02, V01); "all" is every title in TITLES below. Each
runs the package under packages/ with a fixed seed (krolrun's seed 1; krollua's fixed start, never seeded from the
clock), from the entry the clients use:
  - chunk engines (1 to 18, V01): krolrun, its script begun with "startmenu new" as a client opens a game with no game
    kept (the start-up screens, then the game's own menu where it has one); then the title's steps below (New Game,
    the difficulty choice, and the like), then "settle" (the game run on until something takes a click or an
    answer), and five seconds more. The title starts when the scene then reached is past the title's menu scenes,
    still the game's screen and still past them five seconds later, every "expect" held and no line of the engine
    says the original program ends;
  - Lua engines (19 to 32, 01R, D01, D02): krollua's "serve": the title's steps below (a click, then the scene the
    main stream must reach within so long), then a scene of the main stream that is none of the title's menu scenes
    within 30 seconds of play, the game run on (nothing clicked) until its main stream has a place to click and its
    picture is not dark (at most SETTLE seconds), still running five seconds later with no line saying the program
    ends.
In both, the title also stops short when the picture of that scene shows nothing of it: (almost) all dark where only
the scene draws (see DARK_MAX below), as a scene drawn black, or black with only the interface over it.
Each title's output (the script and what the tool said, or the serve log) and a picture of each step are kept in
OUT_FOLDER/<title>/; one line per title is printed, and the exit code is 1 when any title stops short.
The load check (tools/load_check.py) goes to every scene directly and certify reads the recorded results: neither plays the
way in from the title, so a title that cannot be left passes both. This check is that way in, one of the routine
checks: run it with the load checks. The places clicked
are the games' own, as their data lay them out; a title that needs other clicks is a change here, never in the engine.
A test tool, never built into a client; --tools names the folder of the built tools (default
build-dirs/windows/dist-tests at the top of the workspace, the build for tests).
"""

import os
import re
import subprocess
import sys

import workspace
from load_check import CLIENTS, EMU, packages_by_title

sys.path.insert(0, os.path.join(os.path.dirname(EMU), "krolmeister-extract", "src"))
from krolmeister_extract import png  # noqa: E402

# (A line the engines write when the game stops, as an error line ends the original program: krollua's "the program
# ends", krolrun's "the original program ends here".)
ENDED = "program ends"
SEED = 1

# ── the first scene's picture ─────────────────────────────────────────────────
# A title whose first scene is reached but draws nothing of the scene (black, or only the interface over black) stops
# short too. The picture taken five seconds into that scene is measured in the part of the screen that is the scene's
# alone in every title: from 5 to 65 percent of its width and 5 to 60 percent of its height (the interfaces lie at the
# bottom, games 26 to 32's notes and tasks panel at the right from 72 percent). A pixel is dark when none of its three
# colors is above DARK_LEVEL (of 255); the scene is taken as not drawn when more than DARK_MAX of that part is dark.
# In the 36 titles the first scenes drawn have 0 to 26 percent of that part dark, game 24's S5300 57 and game 17's
# night door 62; game 32's desk drawn black has all of it dark, the openings' caption cards and films 97 to 100. So a
# scene with anything drawn passes; the Lua titles are measured past their openings (see SETTLE).
DARK_LEVEL = 12
DARK_MAX = 0.98
PART = (0.05, 0.05, 0.65, 0.60)
SETTLE = 300  # (seconds of play allowed for a Lua title's opening films before the measured scene)
# (A place of play is at least 100 by 100 pixels in area: game 26's opening caption cards keep a 75 by 75 place in a
# corner while they run.)
PLACE_AREA = 10000


def png_pixels(path):
    """Width, height and rows of (r, g, b) bytes of an 8-bit RGB or RGBA PNG (as the tools write them)."""
    with open(path, "rb") as f:
        return png.decode(f.read(), colors=(2, 6))


def dark_share(path):
    """The share of dark pixels in the scene's part of the picture (see DARK_MAX), or None with no picture."""
    if not os.path.exists(path):
        return None
    width, height, step, rows = png_pixels(path)
    x0, y0, x1, y1 = (int(PART[0] * width), int(PART[1] * height), int(PART[2] * width), int(PART[3] * height))
    dark = total = 0
    for y in range(y0, y1, 2):
        row = rows[y]
        for x in range(x0, x1, 2):
            i = x * step
            total += 1
            if row[i] <= DARK_LEVEL and row[i + 1] <= DARK_LEVEL and row[i + 2] <= DARK_LEVEL:
                dark += 1
    return dark / total if total else None


def drawn(path, said):
    """Whether the first scene's picture shows the scene; its dark share told in `said`."""
    share = dark_share(path)
    if share is None:
        said.append("no picture of the first scene")
        return False
    said.append("dark %d%%" % round(share * 100))
    if share > DARK_MAX:
        said.append("the scene draws nothing")
        return False
    return True

# ── chunk engines ──────────────────────────────────────────────────────────
# Per title: (the steps after "startmenu new", the scenes that are still the way in). Places are the pointer's, on
# the client's screen (640 by 480 for 1 to 15, 800 by 600 for 16 to 18, the game's 640 by 480 picture scaled to it).
# Games 1 to 15: the menu's New Game, then the Player Challenge Screen's difficulty choice (the first from the top).
# Games 14 to 18: the opening's desk (scene 6401) and its ticket, then the Difficulty Level box's Junior (6455).
CHUNK = {
    "1": (["wait 30000", "tap @menu:new", "wait 3000", "tap 427 125"], {5}),
    "2": (["wait 30000", "tap @menu:new", "wait 3000", "tap 428 124"], {0}),
    "3": (["wait 30000", "tap @menu:new", "wait 3000", "tap 429 102"], {0}),
    "4": (["wait 30000", "tap @menu:new", "wait 3000", "tap 429 102"], {0}),
    "5": (["wait 30000", "tap @menu:new", "wait 3000", "tap 431 98"], {0}),
    "6": (["wait 30000", "tap @menu:new", "wait 3000", "tap 431 98"], {0}),
    "7": (["wait 30000", "tap @menu:new", "wait 3000", "tap 431 98"], {0}),
    "8": (["wait 30000", "tap @menu:new", "wait 3000", "tap 431 98"], {0}),
    "9": (["wait 30000", "tap @menu:new", "wait 3000", "tap 429 149"], {0}),
    "10": (["wait 30000", "tap @menu:new", "wait 3000", "tap 453 191"], {0}),
    "11": (["wait 30000", "tap @menu:new", "wait 3000", "tap 453 191"], {0}),
    "12": (["wait 30000", "tap @menu:new", "wait 3000", "tap 453 191"], {0}),
    "13": (["wait 30000", "tap @menu:new", "wait 3000", "tap 453 191"], {0}),
    "14": (["wait 30000", "tap @menu:new", "wait 3000", "settle", "tap 470 259", "wait 3000", "settle", "tap 270 214",
            "wait 3000", "settle", "tap 248 228"], {0, 6401, 6455}),
    "15": (["wait 30000", "tap @menu:new", "wait 3000", "settle", "tap 470 259", "wait 3000", "settle", "tap 470 259",
            "wait 3000", "settle", "tap 270 214", "wait 3000", "settle", "tap 248 228"], {0, 6401, 6455}),
    "16": (["wait 30000", "settle", "tap 588 379", "wait 3000", "settle", "tap 305 371"], {0, 6401, 6455}),
    "17": (["wait 30000", "settle", "tap 588 379", "wait 3000", "settle", "tap 305 371"], {0, 6401, 6455}),
    "18": (["wait 30000", "settle", "tap 588 379", "wait 3000", "settle", "tap 305 371", "wait 3000", "settle", "tap 588 379",
            "wait 3000", "settle", "tap 305 371"], {0, 1, 6401, 6455}),
    "V01": (["wait 1000", "tap 315 190", "wait 5000", "tap 320 240", "wait 3000", "tap @menu:new", "wait 3000", "hotspots"],
            set()),
}
TAIL = ["wait 3000", "settle", "hotspots", "shot 3-first", "wait 5000", "hotspots", "expect screen game", "shot 4-later"]


def check_chunk(title, package, tools, out):
    folder = os.path.join(out, title)
    os.makedirs(folder, exist_ok=True)
    steps, before = CHUNK[title]
    lines = ["seed %d" % SEED, "startmenu new", "shot 1-start"] + steps + ["shot 2-chosen"] + TAIL
    script = os.path.join(folder, "start-script.txt")
    with open(script, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    env = dict(os.environ)
    env["KROL_FONTS"] = os.path.join(EMU, "core", "third_party", "fonts")
    env["KROL_SAVES"] = os.path.join(folder, "saves")
    os.makedirs(env["KROL_SAVES"], exist_ok=True)
    log = os.path.join(folder, "tool-output.txt")
    with open(log, "w", encoding="utf-8", errors="replace") as f:
        code = subprocess.run([os.path.join(tools, "krolrun.exe"), package, folder, script], cwd=folder, env=env,
                              stdout=f, stderr=subprocess.STDOUT, timeout=900).returncode
    text = open(log, encoding="utf-8", errors="replace").read()
    # (The scene each "hotspots" found: its first line is "scene N frame F of C ...".)
    seen = [int(m) for m in re.findall(r"^> hotspots\n  scene (\d+) frame", text, re.M)]
    ended = ENDED in text
    first, now = (seen + [None, None])[:2] if len(seen) >= 2 else (None, None)
    said = ["first %s" % first + ("" if now == first else " then %s" % now)]
    if code != 0:
        said.append("an expect failed (exit %d)" % code)
    if ended:
        said.append("the program ended")
    ok = code == 0 and not ended and first is not None and first not in before and now not in before
    ok = drawn(os.path.join(folder, "4-later.png"), said) and ok
    return ok, said


# ── Lua engines ────────────────────────────────────────────────────────────
# Per title: (steps, the scenes that are still the way in). A step is ("tick", MS), ("type", TEXT) or ("click", X,
# Y, SCENE, SECONDS): a click at X, Y on the 1024 by 768 or 800 by 600 screen, then SCENE (upper case) awaited on the
# main stream for SECONDS and three seconds more given, or nothing awaited when SCENE is None.
# 26 to 32: S0's skip hotspot is the whole screen, TitleMenu_SC's New Game the left of the strip at the
# bottom, Badges_SC's first choice the left picture.
LATE = ([("tick", 20000), ("click", 512, 384, "TITLEMENU_SC", 10), ("click", 106, 745, "BADGES_SC", 10),
         ("click", 300, 300, None, 0)], {"S0", "TITLEMENU_SC", "BADGES_SC"})
LUA = {t: LATE for t in ("26", "27", "28", "29", "30", "31", "32")}
# 19 to 25 and 01R (no menu of their own: the title film's click leads to the desk): the desk's ticket (21: under the
# case file, its close-up first), then the difficulty choice's left picture. 25: the ticket's close-up takes a click
# once Nancy's line about it is over.
TITLE = ("click", 400, 300)
LUA.update({
    "19": ([("tick", 20000), TITLE + ("S6461", 10), ("click", 598, 382, "S6430", 10), ("click", 205, 305, None, 0)],
           {"S0", "S6461", "S6430"}),
    "20": ([("tick", 20000), TITLE + ("S6461", 10), ("click", 598, 382, "S6496", 10), ("click", 205, 305, None, 0)],
           {"S0", "S6461", "S6496"}),
    "21": ([("tick", 20000), TITLE + ("S6461", 10), ("click", 403, 393, "S6479", 10), ("click", 402, 256, "S6480", 10),
            ("click", 626, 477, "S6499", 10), ("click", 205, 305, None, 0)], {"S0", "S6461", "S6479", "S6480", "S6499"}),
    "22": ([("tick", 20000), TITLE + ("S6461", 10), ("click", 598, 382, "S6499", 10), ("click", 205, 305, None, 0)],
           {"S0", "S6461", "S6499"}),
    "23": ([("tick", 20000), TITLE + ("S6400", 10), ("click", 588, 386, "S6401", 10), ("click", 205, 305, None, 0)],
           {"S0", "S6400", "S6401"}),
    "24": ([("tick", 20000), TITLE + ("DESK_SC", 10), ("click", 590, 384, "BADGES_SC", 10), ("click", 244, 303, None, 0)],
           {"S0", "INITIALIZE_SC", "DESK_SC", "BADGES_SC"}),
    "25": ([("tick", 20000), TITLE + ("DESK_SC", 10), ("click", 724, 422, "CLUE_SC", 10), ("tick", 15000),
            ("click", 395, 265, "BADGES_SC", 10), ("click", 244, 303, None, 0)],
           {"S0", "INITIALIZE_SC", "DESK_SC", "CLUE_SC", "BADGES_SC"}),
    "01R": ([("tick", 20000), TITLE + ("S6461", 10), ("click", 598, 382, "S6499", 10), ("click", 205, 305, None, 0)],
            {"S0", "S6461", "S6499"}),
    # (The Dossier games: the first run's player profile (D01: a name typed, then OK; D02: a name typed after the one
    # it gives, OK, which begins the new game), then D01's own menu's Play.)
    "D01": ([("tick", 20000), TITLE + ("S0100", 10), ("click", 400, 207, None, 0), ("type", "Tester"),
             ("click", 399, 290, None, 0), ("tick", 3000), ("click", 126, 349, None, 0)], {"S8000", "S0100"}),
    "D02": ([("tick", 20000), TITLE + ("S0010", 10), ("click", 397, 209, None, 0), ("type", "Tester"), ("click", 399, 290, None, 0)],
            {"S0010"}),
})


class ServeEnded(RuntimeError):
    """The serving tool's process ended while commands were still to be given it: its exit code, the command it was
    given last and the serve log are told."""


def exit_told(code):
    """An exit code as a sentence part: 128 + N on a POSIX-style wrapper is signal N (143: SIGTERM, as `timeout`
    sends; 137: SIGKILL); a code from 0xC0000000 to 0xCFFFFFFF is a Windows fault code."""
    if code is None:
        return "an unknown exit code"
    if code in (130, 137, 143):
        return "exit code %d (128 + signal %d: stopped from outside, as a `timeout` wrapper stops a command)" % (code, code - 128)
    if 0xC0000000 <= code & 0xFFFFFFFF < 0xD0000000:
        return "exit code 0x%08X (a crash)" % (code & 0xFFFFFFFF)
    return "exit code %d" % code


class Serve:
    def __init__(self, tool, package, out):
        self.ended = False
        self.exit_code = None
        self.gone = False
        self.last = ""
        self.log_path = os.path.join(out, "serve.log")
        env = dict(os.environ)
        env["KROL_SAVES"] = os.path.join(out, "saves")
        os.makedirs(env["KROL_SAVES"], exist_ok=True)
        self.log = open(os.path.join(out, "serve.log"), "w", encoding="utf-8")
        self.proc = subprocess.Popen([tool, package, "serve"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace",
                                     cwd=os.path.join(EMU, "core", "third_party"), env=env, bufsize=1)
        self.answer()

    def answer(self):
        got = []
        for line in self.proc.stdout:
            line = line.rstrip("\n")
            if line == ".":
                break
            got.append(line)
            self.ended = self.ended or ENDED in line
            self.log.write(line + "\n")
        else:
            self.lost()
        self.log.flush()
        return got

    def lost(self):
        """The process gone (its output ended without the answer's last line, or a command could not be written): its
        exit code taken and noted in the serve log."""
        if self.gone:
            return
        self.gone = True
        try:
            self.exit_code = self.proc.wait(timeout=30)
        except subprocess.TimeoutExpired:
            self.exit_code = None
        self.log.write("(the tool ended with %s)\n" % exit_told(self.exit_code))
        self.log.flush()

    def ask(self, command):
        """The command given and the tool's answer; ServeEnded when the tool has ended."""
        if not self.gone:
            self.log.write("> " + command + "\n")
            try:
                self.proc.stdin.write(command + "\n")
                self.proc.stdin.flush()
            except OSError:
                self.lost()
            else:
                self.last = command
                return self.answer()
        raise ServeEnded("krollua serve ended after the command %r, with %s, before the command %r (see %s)" % (
            self.last, exit_told(self.exit_code), command, self.log_path))

    def main_scene(self):
        for line in self.ask("lua return krol_debug_streams()"):
            if line.startswith("= "):
                for part in line[2:].split(", "):
                    name, _, scene = part.partition(":")
                    if name.upper() in ("MAIN", "MAINSTREAM"):
                        return scene.split("(")[0].upper()
        return ""

    def has_place(self):
        """Whether the main stream holds a place to click: an active hotspot, not done, of at least PLACE_AREA."""
        got = self.ask('lua for _, r in ipairs(krol_debug_records("NavLogic")) do local o = r.onScreen '
                       'if r.krolActive and not r.done and o and (o.right - o.left) * (o.bottom - o.top) >= %d then return "yes" end '
                       'end return "no"' % PLACE_AREA)
        return "= yes" in got

    def click(self, x, y):
        self.ask("up %d %d" % (x, y))
        self.ask("tick 200")
        self.ask("down %d %d" % (x, y))
        self.ask("tick 100")
        self.ask("up %d %d" % (x, y))

    def wait(self, test, seconds):
        for _ in range(int(seconds * 2)):
            scene = self.main_scene()
            if test(scene):
                return scene
            self.ask("tick 500")
        return self.main_scene()

    def close(self):
        try:
            if not self.gone:
                self.proc.stdin.write("quit\n")
                self.proc.stdin.flush()
        except OSError:
            pass
        try:
            self.proc.stdin.close()
        except OSError:
            pass
        try:
            self.proc.wait(timeout=30)
        except subprocess.TimeoutExpired:
            self.proc.kill()
        self.log.close()


def lua_way_in(s, title, said, folder=None):
    """The title's steps (LUA) on a serve begun afresh, each step's scene told in `said` (and a picture of it kept in
    `folder` when one is given); False when a step's scene is not reached."""
    for n, step in enumerate(LUA[title][0], 1):
        if step[0] == "tick":
            s.ask("tick %d" % step[1])
            said.append("at " + s.main_scene())
            if folder:
                s.ask("shot " + os.path.join(folder, "%d-step.png" % n))
            continue
        if step[0] == "type":
            s.ask("type " + step[1])
            s.ask("tick 500")
            continue
        _, x, y, scene, seconds = step
        s.click(x, y)
        if scene is None:
            continue
        got = s.wait(lambda sc: sc == scene, seconds)
        said.append(got)
        s.ask("tick 3000")
        if folder:
            s.ask("shot " + os.path.join(folder, "%d-step.png" % n))
        if got != scene:
            return False
    return True


def check_lua(title, package, tools, out):
    folder = os.path.join(out, title)
    os.makedirs(folder, exist_ok=True)
    before = LUA[title][1]
    s = Serve(os.path.join(tools, "krollua.exe"), package, folder)
    said = []
    try:
        if not lua_way_in(s, title, said, folder):
            return False, said
        first = s.wait(lambda sc: sc not in before and sc != "", 30)
        # (The first scene may be an opening film or caption card, dark, some with a place to skip them: the game is
        # run on, nothing clicked, until its main stream has a place to click and its picture is not dark, for up to
        # SETTLE seconds, looked at every five; the scene then is the one whose picture is measured below.)
        probe = os.path.join(folder, "8-settle.png")
        for _ in range(SETTLE // 5):
            if s.has_place():
                s.ask("shot " + probe)
                share = dark_share(probe)
                if share is not None and share <= DARK_MAX:
                    break
            s.ask("tick 5000")
        # (Then five seconds more of it: the game must still be running, its main stream at a scene past the menus.)
        s.ask("tick 5000")
        now = s.main_scene()
        said.append("first " + first + (" then " + now if now != first else ""))
        s.ask("shot " + os.path.join(folder, "9-first.png"))
        if s.ended:
            said.append("the program ended")
        ok = first not in before and first != "" and now not in before and now != "" and not s.ended
        # (The picture is written by the tool as the command is answered: measured once it is there.)
        return drawn(os.path.join(folder, "9-first.png"), said) and ok, said
    finally:
        s.close()


TITLES = list(CHUNK) + [t for t in LUA if t not in CHUNK]


def main(argv):
    tools = workspace.WINDOWS_TEST_TOOLS
    if "--tools" in argv:
        at = argv.index("--tools")
        tools = argv[at + 1]
        del argv[at:at + 2]
    if len(argv) < 2:
        print(__doc__)
        return 2
    out, titles = os.path.abspath(argv[0]), argv[1:]
    if titles == ["all"]:
        titles = TITLES
    known = packages_by_title()
    worst = 0
    for title in titles:
        title = title.lstrip("0") if title.isdigit() else title
        if title not in TITLES or title not in known:
            print("%s: not a title this check knows, or no package" % title)
            worst = 1
            continue
        try:
            if title in CHUNK:
                ok, said = check_chunk(title, known[title][0], tools, out)
            else:
                ok, said = check_lua(title, known[title][0], tools, out)
        except subprocess.TimeoutExpired:
            ok, said = False, ["the tool did not finish"]
        print("%s: %s (%s)" % (title, "reaches its first scene" if ok else "STOPS SHORT", "; ".join(said)), flush=True)
        if not ok:
            worst = 1
    return worst


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
