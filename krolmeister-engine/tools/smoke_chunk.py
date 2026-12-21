# Part of the Krolmeister Project (2019-2026).
"""The smoke floor's chunk engines (krolrun); see smoke_floor.py."""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from smoke_common import *  # noqa: E402,F401,F403  (the shared part: constants, build, pictures, results)


# ── chunk engines (krolrun) ───────────────────────────────────────────────────

def krolrun(tools, package, folder, name, lines, timeout=1500):
    """Runs a script; gives a list of (command line, its output lines), in the script's order."""
    script = os.path.join(folder, name + ".txt")
    with open(script, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    env = dict(os.environ, KROL_FONTS=os.path.join(EMU, "core", "third_party", "fonts"))
    env.pop("KROL_SOUND_OFF", None)
    log = os.path.join(folder, name + "-output.txt")
    with open(log, "w", encoding="utf-8", errors="replace") as f:
        subprocess.run([os.path.join(tools, "krolrun.exe"), package, folder, script], cwd=folder, env=env,
                       stdout=f, stderr=subprocess.STDOUT, timeout=timeout)
    blocks = []
    for line in open(log, encoding="utf-8", errors="replace").read().split("\n"):
        if line.startswith("> "):
            blocks.append((line[2:], []))
        elif blocks:
            blocks[-1][1].append(line[2:] if line.startswith("  ") else line)
    return blocks


def facts_of(lines):
    for l in lines:
        if l.startswith("{"):
            try:
                return json.loads(l)
            except ValueError:
                return None
    return None


def smoke_line(lines, word):
    for l in lines:
        if l.startswith("smoke " + word):
            return l
    return ""


def pointer_verdict(line):
    """(ok, why) from a "smoke pointer" line."""
    if not line:
        return False, "no answer from the tool"
    if "unavailable" in line:
        return False, "the tools were built without KROL_TEST_TOOLS"
    nums = dict(re.findall(r"(\w+) (-?\d+)", line.split('"')[-1]))
    if nums.get("drawn") != "1":
        if int(nums.get("changed", 0)) > 0:
            return True, "the engine's own arrow drawn (no shape of the game's here)"
        return False, "no pointer drawn"
    bad = []
    if int(nums.get("opaque", 0)) == 0:
        bad.append("the shape has no opaque pixel")
    for k, what in (("mismatched", "opaque pixels not shown as the shape has them"),
                    ("through", "see-through pixels that changed the picture"),
                    ("keyed", "key-colored pixels shown"), ("outside", "pixels changed outside the shape's part"),
                    ("edges", "edges that are a full line of one color (a grid line)")):
        if int(nums.get(k, 0)) > 0:
            bad.append("%s %s" % (nums[k], what))
    at = re.search(r" at (-?\d+ -?\d+ \d+ \d+)", line)
    return not bad, "; ".join(bad) or "drawn as its shape (at %s)" % (at.group(1) if at else "?")


def hotspot_list(lines):
    """Clickable places from a "hotspots" answer: (x, y) of each one's middle, the scene first."""
    scene, out = None, []
    for l in lines:
        m = re.match(r"scene (\d+) frame", l)
        if m:
            scene = int(m.group(1))
        m = re.match(r"(-?\d+),(-?\d+) to (-?\d+),(-?\d+)\s+type (\d+)", l.strip())
        if m:
            x0, y0, x1, y1 = (int(m.group(i)) for i in range(1, 5))
            if (x1 - x0) * (y1 - y0) >= 64:
                out.append(((x0 + x1) // 2, (y0 + y1) // 2))
    return scene, out


# ── the check ─────────────────────────────────────────────────────────────────

def check_chunk(title, package, tools, work, res):
    steps, before = start_check.CHUNK[title]
    # (The title's menu stands just before the way in clicks its New Game; in a title whose way in clicks no New Game,
    # once the start-up screens' waits are over.)
    first_act = steps.index("tap @menu:new") if "tap @menu:new" in steps else \
        next((i for i, s in enumerate(steps) if not s.startswith("wait")), len(steps))
    pre, rest = steps[:first_act], steps[first_act:]
    lines = ["seed %d" % SEED, "settings 100 100 100 on off", "startmenu new", "pointer on", "smoke glyphs reset",
             "smoke heard"] + pre
    lines += ["marks", "smoke glyphs reset", "move 320 240", "wait 300", "smoke pointer", "shot m-menu",
              "point menu:setup", "tap @menu:setup", "wait 1500", "marks", "smoke glyphs reset", "shot m-options",
              "tap @setup:done", "wait 1500"]
    for n, s in enumerate(rest):
        lines += [s, "marks", "smoke glyphs reset", "shot c-%02d" % n]
    # (The frames of what plays as the way in ends: an opening film, where the title has one.)
    lines += ["film o wait 24"]
    # (Then the game run on, nothing clicked, past its openings (a film the way in leaves running) to the first scene
    # that waits for the player: the words said and the sound mixed meanwhile watched, round by round.)
    for k in range(PLAY_ROUNDS):
        lines += ["wait 10000", "settle", "smoke heard", "marks", "smoke glyphs reset"] + (["shot c-later%d" % k] if k < 3 else [])
    lines += ["hotspots", "save first.sav", "shot f-first", "move clear", "wait 100", "smoke pointer", "shot f-clear",
              "move hotspot", "wait 100", "smoke pointer", "smoke heard", "wait 5000", "smoke heard", "film a wait 24"]
    lines += ["bar 0", "wait 1000", "marks", "menudo save smoke1", "wait 1000", "marks", "menudo load smoke1", "wait 2000",
              "marks", "hotspots", "shot s-after1", "wait 1000", "shot s-after2", "move clear", "wait 100", "smoke pointer",
              "move hotspot", "wait 100", "smoke pointer", "restore first.sav"]
    lines += ["bar 0", "wait 1000", "point menu:load", "tap @menu:load", "wait 1500", "marks", "point loadsave:name",
              "tap @loadsave:name", "wait 300", "smoke keys Abc", "expect text savename Abc", "shot t-typed",
              "tap @loadsave:cancel", "wait 500", "smoke kinds", "facts"]
    blocks = krolrun(tools, package, work, "a", lines)
    shot = lambda name: os.path.join(work, name + ".png")
    idx = {}
    for i, (cmd, out) in enumerate(blocks):
        idx.setdefault(cmd, []).append(i)

    # 1 boot: as start_check judges it (its own run, its own folder).
    ok, said = start_check.check_chunk(title, package, tools, os.path.join(work, "start-" + RUN))
    res.set("boot", "pass" if ok else "fail", "; ".join(said),
            [os.path.join(work, "start-" + RUN, title, "4-later.png")] if not ok else [])

    def after(cmd, nth=0, offset=1):
        at = idx.get(cmd, [])
        return blocks[at[nth] + offset][1] if len(at) > nth and at[nth] + offset < len(blocks) else []

    def block_of(cmd, nth=0):
        at = idx.get(cmd, [])
        return blocks[at[nth]][1] if len(at) > nth else []

    # 2 pointer: on the menu, in the first scene, and over a hotspot.
    pointers = [smoke_line(block_of("smoke pointer", i), "pointer") for i in range(5)]
    menu_ok, menu_why = pointer_verdict(pointers[0])
    first_ok, first_why = pointer_verdict(pointers[1])
    name_of = lambda l: (re.search(r'name "([^"]*)"', l) or [None, ""])[1]
    hot_lines = block_of("move hotspot", 0)
    has_hot = not any("no such place" in l for l in hot_lines)
    changes = name_of(pointers[1]) != name_of(pointers[2]) if has_hot else None
    hot_note = ""
    if changes is False:
        # (The first live hotspot shows the pointer the "clear" point shows: the point over nothing taken afresh, inside
        # the scene's view and outside every hotspot (none: the comparison cannot be made), and each of the first
        # scene's hotspots tried against it.)
        _, spots = hotspot_list(block_of("hotspots", 0))
        rects = [tuple(int(v) for v in m.groups()) for m in
                 (re.match(r"(-?\d+),(-?\d+) to (-?\d+),(-?\d+)\s+type", l.strip()) for l in block_of("hotspots", 0)) if m]
        first_marks = [i for i in idx.get("marks", []) if i < idx.get("hotspots", [len(blocks)])[0]]
        vw = ((facts_of(blocks[first_marks[-1]][1]) or {}).get("view") if first_marks else None) or [0, 0, 640, 480]
        free = next(((x, y) for y in range(vw[1] + 4, vw[3] - 4, 8) for x in range(vw[0] + 4, vw[2] - 4, 8)
                     if not any(r[0] <= x < r[2] and r[1] <= y < r[3] for r in rects)), None)
        if free is None:
            changes = None
            hot_note = " (the first scene's hotspots cover its whole view: no point over nothing to compare with)"
        else:
            hb = krolrun(tools, package, work, "h", ["seed %d" % SEED, "pointer on", "restore first.sav", "wait 300",
                                                     "move %d %d" % free, "wait 100", "smoke pointer"] +
                         sum([["move %d %d" % xy, "wait 100", "smoke pointer"] for xy in spots[:24]], []))
            names = [name_of(smoke_line(out, "pointer")) for cmd, out in hb if cmd == "smoke pointer"]
            clear, names = (names[0], names[1:]) if names else ("", [])
            other = [n for n in names if n and n != clear]
            if other:
                changes = True
                hot_note = " (over nothing at %d,%d: %s; %d of the %d hotspots show another)" % (free + (clear, len(other), len(names)))
            else:
                hot_note = " (over nothing at %d,%d: %s; none of the %d hotspots shows another)" % (free + (clear, len(names)))
    why = "menu: %s; first scene: %s; over a hotspot: %s" % (
        menu_why, first_why, ("n/a" + hot_note if hot_note else "n/a (no hotspot in the first scene)") if changes is None else
        ("%s -> %s" % (name_of(pointers[1]), name_of(pointers[2]))) + ("" if changes else " (no change)") + hot_note)
    ok = menu_ok and first_ok and changes is not False
    res.set("pointer", "pass" if ok else "fail", why, [shot("m-menu"), shot("f-clear")] if not ok else [])

    # 3 menu text: the menu and the options screen.
    menu_glyphs = int((re.findall(r"\d+", smoke_line(block_of("smoke glyphs reset", 1), "glyphs")) or ["-1"])[0])
    opt_point = " ".join(block_of("point menu:setup"))
    opt_facts = facts_of(after("wait 1500", 0, 1)) or {}
    opt_glyphs = int((re.findall(r"\d+", smoke_line(block_of("smoke glyphs reset", 2), "glyphs")) or ["-1"])[0])
    menu_facts = facts_of(block_of("marks", 0)) or {}
    notes, said = [], []
    status = "pass"
    # (Where the first screen is no menu of the engine's own and the menu offers no setup place (16 to 18: the game's
    # menu and options are dialogs of its interface), the menu and the options the first scene's interface offers, as
    # the modern facts' "ui" roles give them, pressed as the bar's buttons from the first scene's saved state.)
    st, why = screen_text("menu", menu_glyphs, menu_facts.get("screen"), shot("m-menu"), picture_screens=("menu",))
    game_ui = {}
    if "is at" not in opt_point or (st != "pass" and menu_facts.get("screen") != "menu"):
        game_ui = ui_dialogs_chunk(tools, package, work, blocks, idx, menu=st != "pass")
    if "menu" in game_ui:
        st, why = game_ui["menu"]
    said.append(why)
    if st != "pass":
        status = st
    if "is at" not in opt_point and "options" in game_ui:
        st, why = game_ui["options"]
        said.append(why)
        if st != "pass":
            status = st
    elif "is at" not in opt_point:
        status = "todo" if status == "pass" else status
        said.append("options: the menu offers no setup place this tool knows (%s)" % opt_point.strip()[:80])
    elif opt_facts.get("screen") != "setup":
        status = "fail"
        said.append("options: the screen is %s after its button" % opt_facts.get("screen"))
    else:
        st, why = screen_text("options", opt_glyphs, "setup", shot("m-options"), picture_screens=("setup",))
        said.append(why)
        if st != "pass":
            status = st
    res.set("menu-text", status, "; ".join(said), [shot("m-menu"), shot("m-options"), shot("g-menu"), shot("g-options")]
            if status == "fail" else [])

    # 4 captions: the first words said, from New Game on.
    first_cap = None
    for i, (cmd, out) in enumerate(blocks):
        if cmd != "marks" or i < (idx.get("tap @setup:done", [0])[0]):
            continue
        f = facts_of(out) or {}
        caps = [c for c in f.get("captions", []) if c.get("kind") in ("spoken", "conversation", "phone", "sound") and c.get("text")]
        if caps:
            glyph = smoke_line(blocks[i + 1][1], "glyphs") if i + 1 < len(blocks) else ""
            pic = blocks[i + 2][0].split()[-1] if i + 2 < len(blocks) and blocks[i + 2][0].startswith("shot") else ""
            first_cap = (caps[0], int((re.findall(r"\d+", glyph) or ["0"])[0]), pic)
            break
    cap_status, cap_why, cap_pics = "fail", NO_WORDS + " on the way into the first scene", []
    if first_cap:
        cap, glyphs, pic = first_cap
        cap_status = "pass" if glyphs > 0 else "fail"
        cap_why = "first words: \"%s\" (%s), %d letters drawn meanwhile" % (cap["text"][:60], cap["kind"], glyphs)
        cap_pics = [shot(pic)] if pic else []
    kinds = kind_instances(block_of("smoke kinds"))
    kind_notes, kind_fail = caption_kinds(tools, package, work, kinds)
    if kind_fail:
        cap_status = "fail"
    res.set("captions", cap_status, cap_why + ("; " + "; ".join(kind_fail) if kind_fail else ""),
            cap_pics if cap_status == "fail" else [], kind_notes)

    # 7 sound: the first scene's mix from its arrival: the round of play it was entered in and the round after (the
    # rounds before it, if it was entered on the way in).
    first_scene, places = hotspot_list(block_of("hotspots", 0))
    rounds = idx.get("wait 10000", [])[:PLAY_ROUNDS]
    heard_at = idx.get("smoke heard", [])[1:1 + PLAY_ROUNDS]
    arrival = 0
    for k, at in enumerate(rounds):
        text = "\n".join(blocks[at][1] + (blocks[at + 1][1] if at + 1 < len(blocks) else []))
        if re.search(r'^scene %s "' % first_scene, text, re.M):
            arrival = k
    h = m = 0
    for k in (arrival, arrival + 1):
        if k < len(heard_at):
            got = re.findall(r"heard (\d+) of (\d+)", smoke_line(blocks[heard_at[k]][1], "heard"))
            if got:
                h, m = h + int(got[0][0]), m + int(got[0][1])
    if m:
        res.set("sound", "pass" if h * 20 >= m else "fail", "scene %s, from its arrival (round %d): %d of %d frames not silent"
                % (first_scene, arrival, h, m))
    else:
        res.set("sound", "fail", "no measure of the mix")

    # 8 save and load.
    loaded = facts_of(after("menudo load smoke1", 0, 2)) or {}
    scene_now, _ = hotspot_list(block_of("hotspots", 1))
    scene_was, _ = hotspot_list(block_of("hotspots", 0))
    p_clear = pointers[3]
    p_hot = pointers[4]
    notes = []
    if loaded.get("screen") != "game":
        notes.append("the screen after loading is %s" % loaded.get("screen"))
    if scene_now != scene_was:
        notes.append("loaded at scene %s, saved at %s" % (scene_now, scene_was))
    if os.path.exists(shot("s-after2")) and colors_in(Picture(shot("s-after2"))) < 2:
        notes.append("the picture after loading is one color")
    # (Judged where the first live hotspot showed another pointer before saving.)
    if has_hot and name_of(pointers[1]) != name_of(pointers[2]) and name_of(p_clear) == name_of(p_hot):
        notes.append("the pointer no longer answers a hotspot")
    res.set("save-load", "fail" if notes else "pass", "; ".join(notes) or "back in scene %s, the pointer answering" % scene_now,
            [shot("s-after1"), shot("s-after2")] if notes else [])

    # 9 typing: the Load & Save screen's name row.
    name_point = " ".join(block_of("point loadsave:name"))
    typed = " ".join(block_of("expect text savename Abc"))
    menu_point = " ".join(block_of("point menu:load"))
    refused = "cannot be opened now" in " ".join(block_of("bar 0", 1))
    if refused and "is at" not in menu_point:
        # (The game's menu cannot open in the first scene's state (a conversation runs, as the game begins in one): the
        # talk is left by its last reply, a step at a time, until the menu opens.)
        # (A talk that offers no reply and waits on a click, as on a lone hotspot of a close-up, has its first live
        # hotspot clicked at each step; the finding run's lines are the replay's, so that its timing is the same.)
        step = ["tap hotspot", "wait 1000"] + LEAVE_TALK + ["wait 4000", "bar 0", "wait 800", "point menu:load"]
        steps = 0
        for k, (cmd, out) in enumerate(krolrun(tools, package, work, "x", ["seed %d" % SEED, "restore first.sav"] +
                                               step * 40)):
            if cmd == "point menu:load":
                steps += 1
                if "is at" in " ".join(out):
                    break
        else:
            steps = 0
        if steps:
            yb = krolrun(tools, package, work, "x2", ["seed %d" % SEED, "restore first.sav"] + step * steps + [
                "tap @menu:load", "wait 1500", "point loadsave:name",
                "tap @loadsave:name", "wait 300", "smoke keys Abc", "expect text savename Abc", "shot t-typed"])
            got = dict(yb)
            menu_point = " ".join(got.get("point menu:load", []))
            name_point = " ".join(got.get("point loadsave:name", []))
            typed = " ".join(got.get("expect text savename Abc", []))
    if "is at" not in menu_point:
        st, why, pics = typing_panels(tools, package, work, blocks, idx)
        res.set("typing", st, why, pics)
    elif "is at" not in name_point:
        res.set("typing", "n/a", "no name row on the Load & Save screen (%s)" % name_point.strip()[:80])
    else:
        res.set("typing", "pass" if typed.strip().startswith("ok") else "fail", typed.strip()[:120],
                [shot("t-typed")] if not typed.strip().startswith("ok") else [])

    # 5 and 6: the first conversation, and the animation in it.
    before_hot = [i for i in idx.get("marks", []) if i < idx.get("hotspots", [len(blocks)])[0]]
    view = ((facts_of(blocks[before_hot[-1]][1]) or {}).get("view") if before_hot else None) or [0, 0]
    conversation_chunk(title, package, tools, work, res, first_scene, view, kinds.get("conversations", []))


# ── the check's steps ─────────────────────────────────────────────────────────

def screen_text(what, glyphs, screen, picture, picture_screens=()):
    """Whether a screen shows words: letters drawn by the engine, and a picture of more than a few colors. The chunk
    engines' own menu and set-up screens (screen "menu", "setup") are their pictures from the boot file, words and all,
    with nothing written over them: there no letters drawn is expected, and the picture alone is judged."""
    colors = colors_in(Picture(picture)) if os.path.exists(picture) else 0
    if colors < 16:
        return "fail", "%s: the picture has %d colors (blank)" % (what, colors)
    if glyphs > 0:
        return "pass", "%s: %d letters drawn" % (what, glyphs)
    if screen in picture_screens:
        return "pass", "%s: words in the screen's own picture (%d colors), no letters written over it" % (what, colors)
    return "fail", "%s: no letters drawn (%d)" % (what, glyphs)


def ui_dialogs_chunk(tools, package, work, blocks, idx, menu=False):
    """The game's options (and, with menu, its menu) as its interface offers them in the first scene (the modern facts'
    "ui" buttons of role "options", "menu"), each pressed as the bar's button (krolrun's "bar N") from the first scene's
    saved state, captions off so that the letters counted are the dialog's: {want: (status, why)}, for each the
    interface has."""
    first_marks = [i for i in idx.get("marks", []) if i < idx.get("hotspots", [len(blocks)])[0]]
    facts = (facts_of(blocks[first_marks[-1]][1]) or {}) if first_marks else {}
    wanted = []
    for want in ("options", "menu") if menu else ("options",):
        b = [e for e in facts.get("ui", []) if e.get("role") == want and e.get("kind") == "button" and e.get("shown")
             and e.get("enabled")]
        if b:
            wanted.append((want, b[0].get("action", -1)))
    if not wanted:
        return {}
    lines = ["seed %d" % SEED, "settings 100 100 100 off off"]
    for want, action in wanted:
        lines += ["restore first.sav", "wait 500", "smoke glyphs reset", "bar %d" % action, "wait 1500",
                  "smoke glyphs reset", "marks", "shot g-%s" % want]
    out = krolrun(tools, package, work, "g", lines)
    got, n = {}, -1
    for k, (cmd, lines_) in enumerate(out):
        if cmd.startswith("bar "):
            n += 1
        if cmd != "marks" or n < 0 or n >= len(wanted):
            continue
        want, action = wanted[n]
        glyphs = int((re.findall(r"\d+", smoke_line(out[k - 1][1], "glyphs")) or ["-1"])[0]) if k else -1
        f = facts_of(lines_) or {}
        opened = [e for e in f.get("ui", []) if e.get("role") == want and e.get("kind") == "dialog" and e.get("open")]
        label = "%s (the first scene's interface, bar %d)" % (want, action)
        if not opened:
            got[want] = ("fail", "%s: no %s dialog open after its button" % (label, want))
        else:
            got[want] = screen_text(label, glyphs, None, os.path.join(work, "g-%s.png" % want))
    return got


def typing_panels(tools, package, work, blocks, idx):
    """Typing where the game's save is a dialog of its interface (16 to 18): the "ui" button of role "save" pressed as
    the bar's from the first scene's saved state, Shift + A, b, c typed through the keyboard layer, and the text of the
    shown dialog's text box (a control of kind 7, EditBox, as krolrun's "panel" lists it) read back. Gives (status, why,
    pictures)."""
    first_marks = [i for i in idx.get("marks", []) if i < idx.get("hotspots", [len(blocks)])[0]]
    facts = (facts_of(blocks[first_marks[-1]][1]) or {}) if first_marks else {}
    b = [e for e in facts.get("ui", []) if e.get("role") == "save" and e.get("kind") == "button" and e.get("shown")
         and e.get("enabled")]
    if not b:
        return "todo", "neither the game's menu with a Load & Save screen nor a save control of its interface in the first scene", []
    action = b[0].get("action", -1)
    head = ["seed %d" % SEED, "settings 100 100 100 off off", "restore first.sav", "wait 500", "bar %d" % action, "wait 1500"]
    names = set()
    for cmd, out in krolrun(tools, package, work, "y", head + ["panel *"]):
        for l in out:
            m = re.match(r"(\S+) / ", l.strip())
            if m:
                names.add(m.group(1))
    def typed(first):
        out = krolrun(tools, package, work, "z", head + first + ["smoke keys Abc", "wait 500", "shot t-typed"] +
                      ["panel %s" % n for n in sorted(names)])
        boxes = []
        for cmd, lines in out:
            if not cmd.startswith("panel ") or not any(l.strip().startswith("panel ") and " shown 1 " in l for l in lines):
                continue
            for l in lines:
                m = re.match(r'7 (\S+) "(.*)" at (-?\d+),(-?\d+),(-?\d+),(-?\d+)$', l.strip())
                if m:
                    x, y = (int(m.group(3)) + int(m.group(5))) // 2, (int(m.group(4)) + int(m.group(6))) // 2
                    boxes.append((cmd[6:], m.group(1), m.group(2), x, y))
        return boxes
    boxes = typed([])
    # (A box that took nothing typed while the dialog opened is clicked first, as a player would.)
    if boxes and not any(b[2].endswith("Abc") for b in boxes):
        boxes = typed(["tap %d %d" % (boxes[0][3], boxes[0][4]), "wait 300"]) or boxes
    pic = os.path.join(work, "t-typed.png")
    if not boxes:
        return "todo", "the save control (bar %d) showed no dialog with a text box" % action, []
    ok = any(b[2].endswith("Abc") for b in boxes)
    return ("pass" if ok else "fail", "the save control (bar %d), its dialog's text box %s shows %s after Shift+A, B, C"
            % (action, ", ".join("%s/%s" % b[:2] for b in boxes), [b[2] for b in boxes]), [] if ok else [pic])


def kind_instances(lines):
    """The caption-making record kinds the data uses, each with the scenes holding one, in order."""
    groups = {"sounds": [], "joined sounds": [], "timer alarms": [], "conversations": [], "films": []}
    for l in lines:
        m = re.match(r"smoke kind (\d+) (\d+) (\d+) (\S+)", l)
        if not m:
            continue
        scene, mech = int(m.group(1)), m.group(4)
        kind = ("joined sounds" if "joined" in mech else "sounds" if "sound" in mech else
                "timer alarms" if mech == "timer" or mech.startswith("timer:start") else
                "conversations" if mech.startswith("conversation") else
                "films" if mech.startswith("movie") or mech == "secondary-video" else None)
        if kind and scene not in groups[kind]:
            groups[kind].append(scene)
    return {k: v for k, v in groups.items() if v}


def caption_kinds(tools, package, work, kinds, tries=4):
    """For each kind: its first scenes entered from the first scene's state; a sound with words played there must be
    followed by a caption. Gives (notes, failures)."""
    if not kinds:
        return ["no caption-making record kinds read from the data (an early engine's records are not listed)"], []
    plan, lines = [], ["seed %d" % SEED, "settings 100 100 100 on off"]
    for kind, scenes in kinds.items():
        for scene in scenes[:tries]:
            plan.append((kind, scene))
            lines += ["restore first.sav", "smoke began", "scene %d" % scene, "wait 10000", "marks", "smoke began"]
    blocks = krolrun(tools, package, work, "k", lines)
    seen = {}
    for kind, scene in plan:
        seen[(kind, scene)] = {"sounds": [], "captions": 0, "began": {}}
    at = -1
    for cmd, out in blocks:
        if cmd.startswith("scene "):
            at += 1
        if at < 0 or at >= len(plan):
            continue
        for l in out:
            m = re.match(r"sound (\S+) on channel", l)
            if m:
                seen[plan[at]]["sounds"].append(m.group(1))
            if l.startswith("caption:") and len(l) > 9:
                seen[plan[at]]["captions"] += 1
            m = re.match(r"smoke began (\S+) ([01])", l)
            if m:
                seen[plan[at]]["began"][m.group(1)] = m.group(2) == "1"
    names = sorted({s for v in seen.values() for s in v["sounds"]})
    worded = set()
    if names:
        wb = krolrun(tools, package, work, "w", ["smoke words %s" % n for n in names])
        for cmd, out in wb:
            m = re.match(r"smoke words (\S+) 1", smoke_line(out, "words"))
            if m:
                worded.add(m.group(1))
    notes, failures = [], []
    for kind in kinds:
        verdict = None
        for k, scene in plan:
            if k != kind:
                continue
            v = seen[(k, scene)]
            # (A sound a sound record began has that record's own words, or none; any other, its name's in the
            # text tables.)
            said = [s for s in v["sounds"] if v["began"].get(s.lower(), s in worded)]
            if not said:
                continue
            verdict = (v["captions"] > 0, scene, said[0])
            break
        if verdict is None:
            notes.append("%s: unproven (no sound with words played in scenes %s)" % (kind, kinds[kind][:tries]))
        elif verdict[0]:
            notes.append("%s: S%d, %s captioned" % (kind, verdict[1], verdict[2]))
        else:
            failures.append("%s: S%d played %s, which has words, and no caption followed" % (kind, verdict[1], verdict[2]))
    return notes, failures


def talk_paths(facts_path, first, talk_scenes, left, top):
    """The ways from the first scene to each scene holding a conversation record, nearest first: (target, path), a path
    a list of steps, each a point to click (the hotspot's middle on the screen) or None (a change made by itself, as
    the scene runs). Ways whose records have no conditions are searched first, then all clickable ones; then every
    scene change, whatever starts it, for the scenes only a jump reaches here (their path None)."""
    if not os.path.exists(facts_path) or first is None:
        return []
    rects, edges = {}, {}
    for line in open(facts_path, encoding="utf-8", errors="replace"):
        p = line.split()
        if len(p) >= 8 and p[0] == "hotspot" and p[1].isdigit():
            rects[(int(p[1]), int(p[2]))] = tuple(int(v) for v in p[4:8])
            continue
        m = re.match(r"(\d+) (\d+) (\d+) \|([^|]*)\|(.*)", line)
        if not m:
            continue
        scene, index, conditioned = int(m.group(1)), int(m.group(2)), bool(m.group(4).strip())
        for t in re.findall(r"\bs(\d+)=1\b", m.group(5)):
            edges.setdefault(scene, []).append((int(t), index, conditioned))
    out, seen_targets = [], set()
    for plain, anyway in ((True, False), (False, False), (False, True)):
        came = {first: None}
        queue = [first]
        while queue:
            scene = queue.pop(0)
            if scene in talk_scenes and scene != first and scene not in seen_targets:
                steps, at = [], scene
                while came[at] is not None:
                    before, index = came[at]
                    r = rects.get((before, index))
                    steps.append(((r[0] + r[2]) // 2 + left, (r[1] + r[3]) // 2 + top) if r else None)
                    at = before
                out.append((scene, None if anyway else steps[::-1]))
                seen_targets.add(scene)
            # (A change with no hotspot is followed only out of a scene that has no clickable one: one with clickable
            # ways also holds changes made by its records' conditions (a call, a timer), which a click does not make.)
            clickable = any((scene, i) in rects for _, i, _ in edges.get(scene, []))
            for target, index, conditioned in edges.get(scene, []):
                if target in came or (not anyway and ((plain and conditioned) or (clickable and (scene, index) not in rects))):
                    continue
                came[target] = (scene, index)
                queue.append(target)
    if first in talk_scenes:
        out.insert(0, (first, []))
    return out


def scene_arts(blocks):
    """The picture of each scene entered in a run, by the "scene N "..." art NAME" lines."""
    arts = {}
    for _, lines in blocks:
        for l in lines:
            m = re.match(r'scene (\d+) ".*" art (\S+)', l)
            if m:
                arts[int(m.group(1))] = m.group(2)
    return arts


def talks_shown(blocks):
    """For each try of a run (each begun by "restore first.sav"): whether it ends in a talk with a person in the
    picture: a conversation's replies on offer in the facts, the last scene entered having a picture of its own (a
    scene with no art is a call on the phone)."""
    out, talk, pictured, began = [], False, True, False
    for cmd, lines in blocks:
        if cmd.startswith("restore"):
            if began:
                out.append(talk and pictured)
            talk, pictured, began = False, True, True
        for l in lines:
            m = re.match(r'scene \d+ ".*" art (\S+)', l)
            if m:
                pictured = m.group(1) != "NO_ART_SCENE"
        f = facts_of(lines) if cmd == "marks" else None
        # (Replies on offer: a talk the player answers, not a scripted exchange of lines, as a call's that only tells.)
        if f and ([c for c in f.get("captions", []) if c.get("kind") == "reply"] or f.get("replies")):
            talk = True
    if began:
        out.append(talk and pictured)
    return out


def path_lines(path):
    lines = []
    for step in path:
        if step and isinstance(step[0], str):
            lines += ["scene %d" % step[1]]
        elif step:
            lines += ["tap %d %d" % step]
        lines += ["wait 2500"]
    return lines


def conversation_chunk(title, package, tools, work, res, first_scene, view, talk_scenes):
    """The first talk reachable from the first scene, from the data: the scenes holding a conversation record (krolrun's
    "smoke kinds") and the ways between scenes (its "facts": each record that changes the scene, and the hotspot that
    starts it), searched from the first scene, ways without conditions first; the nearest few gone to by their clicks
    from the first scene's saved state, the first that shows a conversation taken. Then the animation item."""
    paths = talk_paths(os.path.join(work, "facts.txt"), first_scene, set(talk_scenes), view[0], view[1])
    reachable = len(paths)
    if not paths:
        # (No scene change of the data leads from the first scene to one (an early engine's changes are not all read
        # into the facts): the scenes holding a conversation record, in their order, entered by a jump.)
        paths = [(scene, None) for scene in talk_scenes]
    found, tried, arts = [], 0, {}
    if any(p[1] is not None for p in paths):
        lines, plan = ["seed %d" % SEED], []
        for target, path in [p for p in paths if p[1] is not None][:TALK_TRIES]:
            plan.append((target, path))
            lines += ["restore first.sav"] + path_lines(path) + TALK_WATCH
        got = krolrun(tools, package, work, "b", lines)
        arts.update(scene_arts(got))
        shown = talks_shown(got)
        for n, (target, path) in enumerate(plan):
            tried += 1
            if n < len(shown) and shown[n]:
                found.append((target, path))
    if len(found) < TALK_MEASURED and paths:
        # (Too few ways by clicks showed a talk (a turning view's places move with its frame, a way's condition is
        # not met): the nearest scenes holding a conversation record are entered by a jump from the first scene's
        # state.)
        # (Each scene's picture read first by a jump to each in turn: the nearest of each picture are tried, a few a
        # picture, so that many talks on one picture (a telephone's) do not fill the tries.)
        probe = krolrun(tools, package, work, "p", ["seed %d" % SEED, "restore first.sav"] +
                        sum([["scene %d" % target, "wait 100"] for target, _ in paths[:400]], []))
        arts.update(scene_arts(probe))
        per_art, picked = {}, []
        for target, path in paths:
            art = arts.get(target)
            if per_art.get(art, 0) >= 3:
                continue
            per_art[art] = per_art.get(art, 0) + 1
            picked.append((target, path))
        lines, plan = ["seed %d" % SEED], []
        for target, _ in picked[:JUMP_TRIES]:
            if any(target == f[0] for f in found):
                continue
            plan.append((target, [("jump", target)]))
            lines += ["restore first.sav", "scene %d" % target] + TALK_WATCH
        got = krolrun(tools, package, work, "j", lines)
        arts.update(scene_arts(got))
        shown = talks_shown(got)
        for n, (target, path) in enumerate(plan):
            if n < len(shown) and shown[n]:
                found.append((target, path))
    if not found:
        res.set("conversation", "todo", "no talk reached: %d scenes hold a conversation record, %d reachable by the data's "
                "scene changes, %d tried from the first scene" % (len(talk_scenes), reachable, tried))
        animation_item(res, work, [("o", "the opening as the way in ends"), ("a", "the first scene")])
        return
    # (The nearest talks measured in turn, up to TALK_MEASURED: the first where a line is spoken, the picture moves and
    # replies are offered is the first character conversation (a call shows a still picture); where none is, the
    # nearest one's shortcomings are the item's.)
    # (A picture many talks share and none moves in, as a telephone's, is passed over for the next talk with
    # another picture.)
    chosen, still, measured = None, set(), 0
    for target, path in found:
        if measured >= TALK_MEASURED:
            break
        if arts.get(target) in still:
            continue
        got = measure_talk_chunk(tools, package, work, target, path, "c%d" % measured)
        measured += 1
        got["count"] = measured
        if chosen is None or (chosen["notes"] and not got["notes"]):
            chosen = got
        if not got["notes"]:
            break
        if got["moving"] == 0 and arts.get(target):
            still.add(arts[target])
    chosen["count"] = measured
    for i in range(30):
        src = os.path.join(work, "%s-t-%02d.png" % (chosen["run"], i))
        if os.path.exists(src):
            shutil.copyfile(src, os.path.join(work, "t-%02d.png" % i))
    frames = [os.path.join(work, "t-%02d.png" % i) for i in range(30)]
    spoken, voice_only, notes = chosen["spoken"], chosen["voice_only"], chosen["notes"]
    # (Where nothing was said on the way into the first scene, the first words said are the first talk's.)
    old = res.items.get("captions", {})
    if voice_only and old.get("why", "").startswith(NO_WORDS) and not any("captioned" in n for n in old.get("notes") or []) \
            and len(old["why"].split("; ")) == 1:
        res.set("captions", "n/a", "no words said in the way in or the first talk, and no sound played there or in the "
                "scenes entered for each record kind has words in the game's text tables (the first talk's %s)"
                % spoken, [], old.get("notes"))
    elif spoken and not voice_only and old.get("why", "").startswith(NO_WORDS):
        glyphs = chosen["glyphs"]
        old = res.items["captions"]
        kind_fail = [w for w in old["why"].split("; ")[1:]]
        res.set("captions", "pass" if glyphs > 0 and not kind_fail else "fail", "first words (the first talk's): \"%s\", "
                "%d letters drawn meanwhile" % (spoken[:60], glyphs) + "".join("; " + k for k in kind_fail),
                [] if glyphs > 0 else frames[:1], old.get("notes"))
    target, path = chosen["target"], chosen["path"]
    where = "S%s by %s" % (target, " then ".join(("a jump (no way by clicks found)" if isinstance(p[0], str) else "%d,%d" % p)
                                                  if p else "itself" for p in path) or "the first scene itself")
    tried_note = " (%d talks measured)" % chosen["count"] if notes else ""
    res.set("conversation", "fail" if notes else "pass",
            ("; ".join(notes) + " at " + where + tried_note) if notes else
            "%s: \"%s\", %d of 29 frames moved, %d replies" % (where, spoken, chosen["moving"], chosen["replies"]),
            frames[:2] if notes else [])
    animation_item(res, work, [("t", "the first conversation"), ("o", "the opening as the way in ends"),
                               ("a", "the first scene")])


def measure_talk_chunk(tools, package, work, target, path, run):
    """One talk gone to from the first scene's saved state (its path's clicks, or a jump): its frames as it begins
    (RUN-t-NN.png), the first words said, the voices heard, the replies offered within 40 seconds."""
    lines = ["seed %d" % SEED, "restore first.sav"] + path_lines(path[:-1])
    last = path[-1] if path else None
    lines += ["smoke glyphs reset"] + path_lines([last])[:-1] + ["wait 300", "film %s-t wait 30" % run, "smoke glyphs",
                                                                "marks"]
    for k in range(40):
        lines += ["wait 1000", "marks"]
    blocks = krolrun(tools, package, work, run, lines)
    spoken, replies = None, None
    # (What was said from the last click on: the way there may speak too.)
    start = max([i for i, (cmd, _) in enumerate(blocks) if cmd == "wait 300"] or [0]) - (1 if last else 0)
    voices = []
    for cmd, out in blocks[max(start, 0):]:
        for l in out:
            if spoken is None and l.startswith("caption:") and len(l) > 9:
                spoken = l[9:80]
            m = re.match(r"sound (\S+) on channel", l)
            if m and m.group(1) not in voices:
                voices.append(m.group(1))
        f = facts_of(out) if cmd == "marks" else None
        if f and replies is None and (f.get("replies") or any(c.get("kind") == "reply" for c in f.get("captions", []))):
            replies = len(f.get("replies") or [c for c in f["captions"] if c.get("kind") == "reply"])
        # (A line said before the state gone from (a talk the first scene begins in) is still the conversation's
        # line on screen.)
        if f and spoken is None and f.get("kind") == "conversation" and f.get("text"):
            spoken = f["text"][:70]
        if spoken and replies:
            break
    frames = [os.path.join(work, "%s-t-%02d.png" % (run, i)) for i in range(30)]
    moving = sum(1 for i in range(1, 30) if os.path.exists(frames[i]) and
                 differ_share(Picture(frames[i - 1]), Picture(frames[i]), every=4) > 0.0005) if os.path.exists(frames[0]) else 0
    notes = []
    voice_only = False
    if not spoken and voices:
        # (No caption: a line is still spoken when a sound played, and it is captionless by the data when the game's
        # text tables give none of those sounds words.)
        worded = [smoke_line(out, "words") for _, out in krolrun(tools, package, work, "v", ["smoke words %s" % v for v in voices])]
        if any(w.endswith(" 1") for w in worded):
            notes.append("no caption, though the game's text tables give words to %s" %
                         [w.split()[2] for w in worded if w.endswith(" 1")][:3])
        else:
            spoken, voice_only = "voices %s (no words for them in the game's text tables)" % voices[:3], True
    if not spoken and not notes:
        notes.append("no line spoken (no caption, no sound)")
    if moving == 0:
        notes.append("the picture did not move while the talk began")
    if not replies:
        notes.append("no reply offered within 40 seconds")
    glyphs = int((re.findall(r"\d+", smoke_line(dict(blocks).get("smoke glyphs", []), "glyphs")) or ["0"])[0])
    return {"target": target, "path": path, "run": run, "spoken": spoken, "voice_only": voice_only, "notes": notes,
            "moving": moving, "replies": replies, "glyphs": glyphs, "count": int(run[1:]) + 1}


def frame_steps(work, prefix, count=30):
    """The kept frames of a run of frames: (files, the share of points changed at each step, frames dropped)."""
    frames = [os.path.join(work, "%s-%02d.png" % (prefix, i)) for i in range(count)]
    frames = [f for f in frames if os.path.exists(f)]
    if len(frames) < 3:
        return frames, [], []
    pics = [Picture(f) for f in frames]
    d = [differ_share(pics[i - 1], pics[i], every=4) for i in range(1, len(pics))]
    drops = []
    for i in range(1, len(pics) - 1):
        # (A frame unlike both its neighbors, which are alike each other: something left out of it, or put in it,
        # for that one frame.)
        around = differ_share(pics[i - 1], pics[i + 1], every=4)
        if around < 0.002 and d[i - 1] > 0.02 and d[i] > 0.02:
            drops.append(i)
    return frames, d, drops


def animation_item(res, work, runs):
    """The animation item from the runs of frames kept, in order of preference (prefix, what they are of): the first
    that moves is judged; a frame dropped in any run fails the item."""
    judged, notes, pictures = None, [], []
    for prefix, where in runs:
        frames, d, drops = frame_steps(work, prefix)
        if drops:
            notes.append("%s: frames %s differ from both neighbors that are alike (something dropped for a frame)"
                         % (where, drops[:5]))
            pictures += [frames[i] for i in drops[:3]]
        moved = sum(1 for x in d if x > 0.0005)
        if judged is None and moved:
            judged = "%d of %d frame steps of %s moved" % (moved, len(d), where)
    if judged is None:
        notes.append("no frame changed in %s" % ", ".join(w for _, w in runs))
    res.set("animation", "fail" if notes else "pass", "; ".join(notes) or judged + ", none dropped", pictures)
