# Part of the Krolmeister Project (2019-2026).
"""The smoke floor's client scripts, made from the engine: no place to click is written by hand.

    cd krolmeister-emu/tests
    python -m client_harness.make_smoke_scripts OUT_DIR [--only FAMILY,...] [--title FAMILY=TITLE] [--tools DIST]

For each engine family of smoke_clients.FAMILIES, a title of the family is played by the test tools (krolrun for the
chunk engines, krollua's "serve" for the Lua engines; --tools names the built tools' folder, tools/workspace.py's
WINDOWS_TEST_TOOLS by default) exactly as the client script will play it, and the script is written as
OUT_DIR/smoke-FAMILY.txt (underscores as hyphens), ready for smoke_clients.py --scripts OUT_DIR. The title is
REPRESENTATIVE's (or --title's); where the three checks cannot all be placed in it, the family's other titles are
tried in turn, up to the first in which they can, and the title whose script drives the most is taken (the first of
equals). The tools' own work
goes to the data folder's temp/client-smoke/FAMILY/TITLE/.

What a script does, and where its places come from:
  - the way in: tools/start_check.py's steps for the title, a step that names a place by krolrun's "point" (as
    "tap @menu:new") clicked where the engine puts that place; a krolrun "settle" (the game run on until something
    takes a click) is the seconds it took in the engine; a Lua step that awaits a scene, the client's "expect scene"
    for that scene's name as the engine spells it;
  - pointer: on the first screen that takes a click (a chunk title's menu, where the way in clicks New Game, else
    before its first click; a Lua title's first scene awaited), the pointer moved from near the top right corner
    to the middle of the screen, and the part of the picture by the middle compared;
  - pause: where the engine's picture keeps moving for MOVING_SECONDS on end with nothing clicked: first sought in
    the first PROBE_SECONDS after the way in, then in the way in's own waits; there the app is put away and brought
    back, and two pictures taken two seconds apart must differ (the chunk engines' scene view, the Lua engines' whole
    screen). Nowhere: the check "todo";
  - typing: where the way in types (the Dossier games' profile), the text box it clicks, its rectangle as the
    engine reports it (krol_debug_places); else, after the pause check, the game's own save box: the chunk engines'
    bar menu button, the menu's Load & Save and its name row (krolrun's "bar:menu", "menu:load",
    "loadsave:name"), in the first scene after the way in where the engine takes text there; the Lua engines'
    interface button whose name says save and the text box it shows (krol_debug_places). Shift with the first
    letter; the engine is checked to show what was typed. None found: the chunk engines' check "todo" (their saves
    have a name, not reached here), the Lua engines' "n/a".
Every run has a fixed seed (krolrun's seed 1; krollua's fixed start). The output is the same for the same packages
and tools.
"""

import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from smoke_clients import EMU, FAMILIES  # noqa: E402

TOOLS_DIR = os.path.join(os.path.dirname(EMU), "krolmeister-engine", "tools")
sys.path.insert(0, TOOLS_DIR)
import workspace  # noqa: E402
import start_check  # noqa: E402
from load_check import packages_by_title  # noqa: E402
from smoke_chunk import krolrun  # noqa: E402
from smoke_common import Picture, differ_share  # noqa: E402

# The title each family's script plays first.
REPRESENTATIVE = {"slot_saves": "V01", "chunk": "12", "panels": "16", "lua": "01R", "dossier": "D01",
                  "scripted_interface": "28"}
SEED = start_check.SEED
POINTER_CORNER = 20  # (the pointer's first place: so far in from the right edge and down from the top)
POINTER_BOX = (-20, -20, 40, 40)  # (the part compared, about the middle: room for the pointer's shape)
NAME_ROW = (90, 12)  # (half the width and height of the part compared about the name row's middle)
PROBE_SECONDS = 60  # (seconds after the way in watched for a picture that moves)
MOVING_SECONDS = 8  # (seconds on end the picture must move, each second's picture unlike the one before)
MOVING = 0.001  # (the share of the compared part that must differ from one second to the next; twice the script's)
PAUSE_SECONDS = 4  # (the seconds of play the pause check's own waits take)
TYPING_SCAN = 240  # (seconds after the pause check searched for a scene where the save box takes text)
RECT = re.compile(r"-?\d+,-?\d+ to -?\d+,-?\d+\s+type")
NEXT = "note smoke: NEXT"
RUN = time.strftime("%Y%m%d-%H%M%S")
VIEW = re.compile(r'"view":\[(-?\d+),(-?\d+),(-?\d+),(-?\d+)\]')


class Script:
    """The client script's lines, its checks' parts opened in turn, and the waits a pause check may be put in."""

    def __init__(self, title, package):
        self.lines = []
        self.part = None
        self.title, self.package = title, package
        self.waits = []  # (index of the wait's line, its milliseconds)
        self.done = {}  # check: "drives" or the reason it does not

    def add(self, *lines):
        self.lines += list(lines)

    def wait(self, ms):
        self.waits.append((len(self.lines), ms))
        self.add("wait %d" % ms)

    def open(self, check, why=None):
        if why:
            self.add("note smoke: %s %s" % (check, why))
            self.part = None
            self.done[check] = why
        elif self.part != check:
            self.add("note smoke: " + check)
            self.part = check
            self.done.setdefault(check, "drives")

    def keys(self, text):
        """Typed a key a letter, Shift held for a capital."""
        for c in text:
            if c.isupper():
                self.add("keydown shift", "key " + c.lower(), "keyup shift")
            else:
                self.add("key " + c)

    def pause_in_wait(self, n, offset_s, box):
        """The pause check put into the way in's wait n, offset_s seconds into it: the wait's play is unchanged."""
        at, ms = self.waits[n]
        before = self.part_at(at)
        block = ["wait %d" % (offset_s * 1000)] + pause_lines(box)
        rest = ms - offset_s * 1000 - PAUSE_SECONDS * 1000
        if rest > 0:
            block.append("wait %d" % rest)
        if before:
            block.append("note smoke: " + before)
        self.lines[at:at + 1] = block
        self.done["pause"] = "drives"

    def part_at(self, index):
        part = None
        for line in self.lines[:index]:
            m = re.match(r"note smoke: (\w+)(?: (n/a|todo) )?", line)
            if m:
                part = None if m.group(2) else m.group(1)
        return part

    def next_part(self):
        """The lines that follow go with the next check the script drives (resolved as the script is written)."""
        self.add(NEXT)
        self.part = None

    def resolved(self):
        lines = []
        for i, line in enumerate(self.lines):
            if line != NEXT:
                lines.append(line)
                continue
            later = next((l for l in self.lines[i + 1:] if re.match(r"note smoke: (pointer|typing|pause)$", l)), None)
            if later:
                lines.append(later)
        return lines

    def text(self, family, head):
        return "\n".join(["# Smoke floor, client layer (client_harness/smoke_clients.py), family %s, with title %s." %
                          (family, self.title),
                          "# Made by client_harness/make_smoke_scripts.py from the engine's own places: %s." % head,
                          "package " + self.package] + self.resolved()) + "\n"


def pointer_part(script, width, height):
    """The pointer check's lines; gives the engine's moves as (x, y, ms) for the mirror."""
    ax, ay = width - POINTER_CORNER, POINTER_CORNER
    hx, hy = width // 2, height // 2
    l, t, r, b = (hx + POINTER_BOX[0], hy + POINTER_BOX[1], hx + POINTER_BOX[2], hy + POINTER_BOX[3])
    script.open("pointer")
    script.add("move %d %d" % (ax, ay), "wait 800", "shot p-away", "move %d %d" % (hx, hy), "wait 800", "shot p-here",
               "differ p-away p-here in %d %d %d %d above 0.01" % (l, t, r, b))
    return [(ax, ay, 800), (hx, hy, 800)]


def pause_lines(box):
    where = " in %d %d %d %d" % tuple(box) if box else ""
    return ["note smoke: pause", "mark", "away 3000", "wait 2000", "shot r-1", "wait 2000", "shot r-2",
            "differ r-1 r-2%s above 0.0005" % where, "reject engine error"]


def moving_from(pictures, box, first=1, room=None):
    """The first second (from `first`) from which each second's picture differs from the one before for
    MOVING_SECONDS on end, with PAUSE_SECONDS of room after it within `room` seconds; None if none."""
    pics = [Picture(p) if os.path.exists(p) else None for p in pictures]
    moves = [bool(pics[k] and pics[k + 1] and differ_share(pics[k], pics[k + 1], tuple(box) if box else None) > MOVING)
             for k in range(len(pics) - 1)]
    for k in range(first, len(moves) - MOVING_SECONDS + 1):
        if room is not None and k + PAUSE_SECONDS > room:
            break
        if all(moves[k:k + MOVING_SECONDS]):
            return k
    return None


def place_pause(script, after, waits, box):
    """The pause check after the way in (`after`: the pictures of each second after it), else in the first of the way
    in's waits where the picture moves (`waits`: for each of script.waits, its pictures, or None); gives the seconds
    to wait after the way in, or None when it went into the way in or nowhere."""
    k = moving_from(after, box)
    if k is not None:
        script.add("wait %d" % (k * 1000))
        script.add(*pause_lines(box))
        script.part = "pause"
        script.done["pause"] = "drives"
        return k
    for n, pics in enumerate(waits):
        if not pics:
            continue
        # (Three seconds into a wait at the least: the first is the program's start, which a client takes time over.)
        k = moving_from(pics, box, first=3, room=script.waits[n][1] // 1000)
        if k is not None:
            script.pause_in_wait(n, k, box)
            return None
    script.open("pause", "todo the engine's picture does not keep moving for %d seconds in the way in's waits or in "
                "the %d seconds after it" % (MOVING_SECONDS, PROBE_SECONDS))
    return None


# ── the chunk engines (krolrun) ───────────────────────────────────────────────

class Chunk:
    def __init__(self, tools, package, work):
        self.tools, self.package, self.work = tools, package, work
        self.lines = ["seed %d" % SEED, "startmenu new"]
        self.waits = []  # (index in lines, milliseconds), one for each of the script's waits
        self.runs = 0

    def run(self, extra, name, lines=None):
        self.runs += 1
        return krolrun(self.tools, self.package, self.work, "%s%02d" % (name, self.runs),
                       (self.lines if lines is None else lines) + extra)

    def point(self, name):
        blocks = self.run(["point " + name], "point")
        m = re.search(r"is at (-?\d+),(-?\d+)", " ".join(blocks[-1][1])) if blocks else None
        return (int(m.group(1)), int(m.group(2))) if m else None

    def settle_seconds(self):
        """The seconds krolrun's "settle" runs from here: until the screen is not the game's, a reply is offered or a
        place takes a click."""
        blocks = self.run(sum([["marks", "hotspots", "wait 1000"] for _ in range(120)], []), "settle")
        marks = [b for b in blocks if b[0] == "marks"]
        spots = [b for b in blocks if b[0] == "hotspots"]
        for k, (m, h) in enumerate(zip(marks, spots)):
            facts = next((l for l in m[1] if l.startswith("{")), "")
            if '"screen":"game"' not in facts or '"replies":[]' not in facts or any(RECT.search(l) for l in h[1]):
                return k
        return 120

    def wait(self, script, ms):
        script.wait(ms)
        self.waits.append((len(self.lines), ms))
        self.lines.append("wait %d" % ms)

    def probe(self):
        """The way in again with a picture each second of its waits, and PROBE_SECONDS after it: (pictures after,
        pictures of each wait, the scene view's rectangle after the way in)."""
        lines, waits = [], []
        starts = {i: ms for i, ms in self.waits}
        for i, line in enumerate(self.lines):
            if i not in starts:
                lines.append(line)
                continue
            n, ms = len(waits), starts[i]
            names = ["w%02d-%03d" % (n, 0)]
            lines.append("shot " + names[0])
            for s in range(1, ms // 1000 + 1):
                names.append("w%02d-%03d" % (n, s))
                lines += ["wait 1000", "shot " + names[-1]]
            if ms % 1000:
                lines.append("wait %d" % (ms % 1000))
            waits.append([os.path.join(self.work, x + ".png") for x in names])
        after = ["a%03d" % k for k in range(PROBE_SECONDS + 1)]
        lines += ["marks", "shot " + after[0]] + sum([["wait 1000", "shot " + a] for a in after[1:]], [])
        blocks = self.run([], "probe", lines)
        marks = next((b[1] for b in blocks if b[0] == "marks"), [])
        m = VIEW.search(next((l for l in marks if l.startswith("{")), ""))
        return [os.path.join(self.work, a + ".png") for a in after], waits, [int(v) for v in m.groups()] if m else None


def chunk_script(title, package, tools, work, script):
    steps, _ = start_check.CHUNK[title]
    eng = Chunk(tools, package, work)
    eng.run(["shot size"], "size")
    size = Picture(os.path.join(work, "size.png"))
    script.add("size %d %d" % (size.width, size.height))
    # (The pointer's part where the menu is about to be left: before New Game, else before the first click.)
    first_act = steps.index("tap @menu:new") if "tap @menu:new" in steps else \
        next((i for i, s in enumerate(steps) if not s.startswith("wait")), len(steps))

    def pointer():
        for x, y, ms in pointer_part(script, size.width, size.height):
            eng.lines.extend(["move %d %d" % (x, y), "wait %d" % ms])
        script.next_part()

    for i, step in enumerate(steps):
        if i == first_act:
            pointer()
        word = step.split()
        if word[0] == "wait":
            eng.wait(script, int(word[1]))
        elif word[0] == "settle":
            k = eng.settle_seconds()
            if k:
                eng.wait(script, k * 1000)
        elif word[0] == "tap":
            at = eng.point(word[1][1:]) if word[1].startswith("@") else (int(word[1]), int(word[2]))
            if at is None:
                raise SystemExit("%s: the engine puts no %s on the way in" % (title, word[1]))
            script.add("click %d %d" % at)
            eng.lines.append("tap %d %d" % at)
        # ("hotspots" and the like only report.)
    if first_act >= len(steps):
        pointer()
    after, waits, view = eng.probe()
    k = place_pause(script, after, waits, view or [0, 0, size.width, size.height])
    if k is not None:
        eng.lines.append("wait %d" % ((k + PAUSE_SECONDS) * 1000))
    if not chunk_typing(title, eng, script):
        script.open("typing", "todo no Load & Save name row reached through the bar's menu button (bar:menu, menu:load, "
                    "loadsave:name) in the first %d seconds after the way in" % TYPING_SCAN)
    return "tools/start_check.py's way in; krolrun's point, settle, hotspots and marks"


def chunk_typing(title, eng, script):
    # (The scenes the game comes to by itself, each with the second it began in; each tried in turn by a run of its
    # own from the start, as a saved game goes back to its scene's beginning.)
    # (Only scenes where the bar's menu button is there three seconds in are tried.)
    marker = "marks"
    blocks = eng.run([marker] + ["wait 1000", "point bar:menu"] * TYPING_SCAN, "scan")
    at = next((i for i, b in enumerate(blocks) if b[0] == marker), len(blocks))
    arrivals, seen, menu_at = [(0, None)], set(), set()
    second = 0
    for cmd, out in blocks[at + 1:]:
        if cmd.startswith("point "):
            if "is at" in " ".join(out):
                menu_at.add(second)
            continue
        second += 1
        for line in out:
            m = re.match(r'scene (\d+) "', line)
            if m and m.group(1) not in seen:
                seen.add(m.group(1))
                arrivals.append((second, m.group(1)))
    arrivals = [(s, n) for s, n in arrivals if s + 3 in menu_at]
    names = ("bar:menu", "menu:load", "loadsave:name")
    for second, scene in arrivals:
        tries = ["wait %d" % (second * 1000 + 3000)]
        for name in names:
            tries += ["point " + name, "tap @" + name, "wait %d" % (500 if name == "loadsave:name" else 1500)]
        tries += ["smoke keys Abc", "expect text savename Abc"]
        g = {}
        for cmd, out in eng.run(tries, "typing"):
            if cmd.startswith("point "):
                m = re.search(r"is at (-?\d+),(-?\d+)", " ".join(out))
                g[cmd[6:]] = (int(m.group(1)), int(m.group(2))) if m else None
            elif cmd.startswith("expect text"):
                g["typed"] = " ".join(out).strip().startswith("ok")
        if all(g.get(n) for n in names) and g.get("typed"):
            script.open("typing")
            if scene:
                script.add("expect scene %s within %d" % (scene, TYPING_SCAN * 1000))
            script.add("wait 3000")
            for name in names:
                script.add("click %d %d" % g[name], "wait %d" % (500 if name == "loadsave:name" else 1500))
            x, y = g["loadsave:name"]
            script.add("shot t-empty")
            script.keys("Abc")
            script.add("wait 800", "shot t-keys", "differ t-empty t-keys in %d %d %d %d above 0.01" %
                       (x - NAME_ROW[0], y - NAME_ROW[1], x + NAME_ROW[0], y + NAME_ROW[1]))
            return True
    return False


# ── the Lua engines (krollua serve) ───────────────────────────────────────────

class Lua(start_check.Serve):
    def scene(self):
        """The main stream's scene, spelled as the game spells it."""
        for line in self.ask("lua return krol_debug_streams()"):
            if line.startswith("= "):
                for part in line[2:].split(", "):
                    name, _, scene = part.partition(":")
                    if name.upper() in ("MAIN", "MAINSTREAM"):
                        return scene.split("(")[0]
        return ""

    def places(self):
        """The interface's places (krol_debug_places' "B" lines): [x, y, width, height, name, kind, words]."""
        for line in self.ask("lua return krol_debug_places()"):
            if line.startswith("= "):
                return [p.split(" ")[1:] for p in line[2:].split("\x1f") if p.startswith("B ")]
        return []

    def box(self):
        boxes = [b for b in self.places() if len(b) > 5 and b[5] == "EditBox"]
        return boxes[0] if boxes else None

    def keys(self, text):
        for c in text:
            code = ord(c.upper())
            if c.isupper():
                self.ask("key 16")
            self.ask("key %d" % code)
            self.ask("type " + c)
            self.ask("tick 66")
            self.ask("key -%d" % code)
            if c.isupper():
                self.ask("key -16")
            self.ask("tick 66")

    def backspace(self):
        self.ask("key 8")
        self.ask("type ~")
        self.ask("tick 33")
        self.ask("key -8")
        self.ask("tick 33")


def rect_of(box):
    x, y, w, h = (float(v) for v in box[:4])
    return int(x - w / 2), int(y - h / 2), int(x + w / 2 + 0.5), int(y + h / 2 + 0.5)


def lua_script(title, package, tools, work, script):
    # (Played twice: once with a picture each second, to find where the picture moves, then as the script plays it.)
    probe = Script(title, script.package)
    after, waits = lua_play(title, package, tools, work, probe, None)
    lua_play(title, package, tools, work, script, (after, waits))
    return "tools/start_check.py's way in; krollua's streams and places (krol_debug_places)"


def lua_play(title, package, tools, work, script, found):
    """The way in played as the script plays it. found None: a picture each second of the way in's waits and after it,
    given as (pictures after, pictures of each wait); else those, the pause check placed by them and the typing after."""
    steps, _ = start_check.LUA[title]
    # (A folder of its own for each run: the game keeps its saves and player profiles there, and a run must start as
    # a new player does.)
    folder = os.path.join(work, "%s-%s" % (RUN, "probe" if found is None else "play"))
    os.makedirs(folder, exist_ok=True)
    s = Lua(os.path.join(tools, "krollua.exe"), package, folder)
    waits = []

    def wait(ms):
        script.wait(ms)
        if found is not None:
            s.ask("tick %d" % ms)
            return
        names = [os.path.join(folder, "w%02d-%03d.png" % (len(waits), k)) for k in range(ms // 1000 + 1)]
        s.ask("shot " + names[0])
        for name in names[1:]:
            s.ask("tick 1000")
            s.ask("shot " + name)
        if ms % 1000:
            s.ask("tick %d" % (ms % 1000))
        waits.append(names)

    try:
        s.ask("shot " + os.path.join(folder, "size.png"))
        size = Picture(os.path.join(folder, "size.png"))
        script.add("size %d %d" % (size.width, size.height))
        pointer_done = typed = False
        kinds = [st[0] for st in steps]
        for n, step in enumerate(steps):
            if step[0] == "tick":
                wait(step[1])
            elif step[0] == "type":
                box = s.box()
                if box is None:
                    raise SystemExit("%s: no text box shows where the way in types" % title)
                script.open("typing")
                script.add("wait 1500", "shot t-empty")
                s.ask("tick 1500")
                script.keys(step[1])
                s.keys(step[1])
                script.add("wait 1000", "shot t-keys", "differ t-empty t-keys in %d %d %d %d above 0.01" % rect_of(box))
                s.ask("tick 1000")
                after = s.box()
                if found is not None and (not after or after[6:7] != [step[1]]):
                    print("  %s: the engine's text box shows %s after %s is typed" % (title, after[6:] if after else None,
                                                                                    step[1]))
                typed = True
                script.next_part()
            else:
                _, x, y, scene, seconds = step
                script.add("click %d %d" % (x, y))
                s.click(x, y)
                if scene is None:
                    continue
                got = s.wait(lambda sc: sc == scene, seconds)
                spelled = s.scene()
                if got != scene:
                    raise SystemExit("%s: the way in reached %s, not %s" % (title, got, scene))
                script.add("expect scene %s within %d" % (spelled, seconds * 1000))
                wait(3000)
                if not pointer_done:
                    # (The pointer's part on the first scene awaited; then the typing's, where the way in types.)
                    pointer_done = True
                    for px, py, ms in pointer_part(script, size.width, size.height):
                        s.ask("up %d %d" % (px, py))
                        s.ask("tick %d" % ms)
                    if "type" in kinds[n + 1:]:
                        script.part = None
                        script.open("typing")
                    else:
                        script.next_part()
        if found is None:
            after = [os.path.join(folder, "a%03d.png" % k) for k in range(PROBE_SECONDS + 1)]
            for name in after:
                s.ask("shot " + name)
                s.ask("tick 1000")
            return after, waits
        k = place_pause(script, found[0], found[1], None)
        if k is not None:
            s.ask("tick %d" % ((k + PAUSE_SECONDS) * 1000))
        if not typed and not lua_typing(title, s, script):
            script.open("typing", "n/a no text box on the way in, and none shown by a save button of the interface "
                        "(the engine layer, tools/smoke_floor.py, lists the interface's text boxes)")
        return None
    finally:
        s.close()


def lua_typing(title, s, script):
    saves = [b for b in s.places() if len(b) > 5 and b[5] == "Button" and "save" in b[4].lower()]
    if not saves:
        return False
    sx, sy = int(float(saves[0][0])), int(float(saves[0][1]))
    s.click(sx, sy)
    s.ask("tick 3000")
    box = s.box()
    if box is None:
        return False
    bx, by = int(float(box[0])), int(float(box[1]))
    s.click(bx, by)
    s.ask("tick 1000")
    s.keys("Abc")
    s.ask("tick 1000")
    first = s.box()
    for _ in range(4):
        s.backspace()
    s.ask("tick 500")
    s.ask("type Abc")
    s.ask("tick 1000")
    second = s.box()
    if not first or first[6:7] != ["Abc"] or not second or second[6:7] != ["Abc"]:
        print("  %s: the engine's save box shows %s, then %s" % (title, first and first[6:], second and second[6:]))
        return False
    r = rect_of(box)
    script.open("typing")
    script.add("click %d %d" % (sx, sy), "wait 3000", "click %d %d" % (bx, by), "wait 1000", "shot t-empty")
    script.keys("Abc")
    script.add("wait 1000", "shot t-keys", "key backspace", "key backspace", "key backspace", "key backspace",
               "wait 500", "text Abc", "wait 1000", "shot t-text",
               "differ t-empty t-keys in %d %d %d %d above 0.01" % r,
               "same t-keys t-text in %d %d %d %d below 0.02" % r)
    return True


# ── the scripts ───────────────────────────────────────────────────────────────

def driven(script, lua):
    """How many of the three checks the script drives (a Lua title's typing "n/a" counting as driven)."""
    return sum(1 for c in ("pointer", "pause", "typing") if script.done.get(c, "").startswith("drives") or
               (lua and c == "typing" and script.done.get(c, "").startswith("n/a")))


def make_one(family, title, tools):
    known = packages_by_title()
    if title not in known:
        return None
    package = known[title][0]
    work = os.path.join(workspace.DATA, "temp", "client-smoke", family, title)
    os.makedirs(work, exist_ok=True)
    script = Script(title, os.path.splitext(os.path.basename(package))[0])
    if title in start_check.CHUNK:
        head = chunk_script(title, package, tools, work, script)
    else:
        head = lua_script(title, package, tools, work, script)
    return script, head


def make(family, first, tools, out):
    titles = [first] + [t for t in FAMILIES[family][1] if t != first]
    kept, best = None, -1
    for title in titles:
        got = make_one(family, title, tools)
        if got is None:
            continue
        count = driven(got[0], title not in start_check.CHUNK)
        if count > best:
            kept, best = got, count
        if count == 3:
            break
        print("  %s: %s; the family's next title tried" % (title, "; ".join(
            "%s %s" % (c, w) for c, w in sorted(got[0].done.items()) if not w.startswith("drives"))))
    if kept is None:
        raise SystemExit("%s: no package for any of its titles" % family)
    script, head = kept
    path = os.path.join(out, FAMILIES[family][0] + ".txt")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(script.text(family, head))
    return script.title, path


def main(argv):
    if not argv or argv[0].startswith("--"):
        print(__doc__)
        return 2
    out = os.path.abspath(argv[0])
    rest = argv[1:]
    tools = rest[rest.index("--tools") + 1] if "--tools" in rest else workspace.WINDOWS_TEST_TOOLS
    only = rest[rest.index("--only") + 1].split(",") if "--only" in rest else list(FAMILIES)
    titles = dict(REPRESENTATIVE)
    for i, a in enumerate(rest):
        if a == "--title":
            family, _, title = rest[i + 1].partition("=")
            titles[family] = title
    os.makedirs(out, exist_ok=True)
    for family in only:
        if family not in FAMILIES:
            print("%s: not a family (%s)" % (family, ", ".join(FAMILIES)))
            return 2
        title, path = make(family, titles[family], tools, out)
        print("%s (%s): %s" % (family, title, path), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
