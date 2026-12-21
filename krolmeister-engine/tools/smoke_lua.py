# Part of the Krolmeister Project (2019-2026).
"""The smoke floor's Lua engines (krollua serve); see smoke_floor.py."""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from smoke_common import *  # noqa: E402,F401,F403  (the shared part: constants, build, pictures, results)
from smoke_chunk import animation_item, pointer_verdict, screen_text  # noqa: E402


# ── Lua engines (krollua serve) ───────────────────────────────────────────────

def lua_facts(s):
    for line in s.ask("facts"):
        if line.startswith("= {"):
            try:
                return json.loads(line[2:])
            except ValueError:
                return {}
    return {}


def lua_value(lines):
    for l in lines:
        if l.startswith("= "):
            return l[2:]
    return ""


def lua_places(s, kind):
    """The places that take a click now (krol_debug_places), of one kind: "P" (the scene's: left, top, width, height,
    record kind, pointer, scene, name) or "B" (the interface's: middle x, y, width, height, name, kind, words)."""
    got = lua_value(s.ask("lua return krol_debug_places()"))
    return [l.split(" ") for l in got.split("\x1f") if l.startswith(kind + " ")]


def lua_words(f):
    return [c for c in f.get("captions", []) if c.get("text") and c.get("kind") != "reply"]


# ── the check ─────────────────────────────────────────────────────────────────

def check_lua(title, package, tools, work, res):
    steps, before = start_check.LUA[title]
    ok, said = start_check.check_lua(title, package, tools, os.path.join(work, "start-" + RUN))
    res.set("boot", "pass" if ok else "fail", "; ".join(said),
            [os.path.join(work, "start-" + RUN, title, "9-first.png")] if not ok else [])
    os.environ["KROL_SOUND"] = "1"
    os.environ["KROL_POINTER"] = "1"
    # (A folder of its own for each run's saved games: a game finds none kept by an earlier run.)
    fresh = os.path.join(work, "run-" + RUN)
    os.makedirs(fresh, exist_ok=True)
    s = start_check.Serve(os.path.join(tools, "krollua.exe"), package, fresh)
    shot = lambda name: os.path.join(work, name + ".png")
    try:
        s.ask("glyphs reset")
        # (The title's first screen after its opening: the menu where the game has one, else the title.)
        s.ask("tick %d" % steps[0][1])
        s.ask("up 400 300")
        s.ask("tick 100")
        menu_glyphs = int(lua_value(s.ask("glyphs reset")) or -1)
        menu_pointer = lua_value(s.ask("pointercheck"))
        s.ask("shot " + shot("m-menu"))
        menu_facts = lua_facts(s)
        # 6 frames of the title's first screen (an opening film or the title's own animation).
        for i in range(24):
            s.ask("tick 33")
            s.ask("shot " + shot("o-%02d" % i))
        opts = [e for e in menu_facts.get("ui", []) if e.get("role") in ("options", "settings", "setup") and e.get("shown")]
        opt_glyphs, opt_note = -1, "no options control among the menu's interface elements"
        if opts:
            s.ask("act %d 0" % opts[0].get("action", -1))
            s.ask("tick 1500")
            s.ask("shot " + shot("m-options"))
            opt_glyphs = int(lua_value(s.ask("glyphs reset")) or -1)
            opt_note = ""
        # The way in, with the words said watched (and the captions seen, by the records that made them).
        first_cap, seen_caps, way_in_typed = None, {}, None
        for step in steps[1:]:
            if step[0] == "tick":
                s.ask("tick %d" % step[1])
            elif step[0] == "type":
                # (A name the way in types (the Dossier games' first player profile): typed through the keyboard layer
                # as the save dialog's is, and its text box read back for the typing item.)
                for c in step[1]:
                    code = ord(c.upper())
                    if c.isupper():
                        s.ask("key 16")
                    s.ask("key %d" % code)
                    s.ask("type " + c)
                    s.ask("tick 66")
                    s.ask("key -%d" % code)
                    if c.isupper():
                        s.ask("key -16")
                    s.ask("tick 66")
                s.ask("tick 500")
                s.ask("shot " + shot("t-typed"))
                way_in_typed = (step[1], [b for b in lua_places(s, "B") if len(b) > 6 and b[6] == "EditBox"])
            else:
                _, x, y, scene, seconds = step
                s.click(x, y)
                if scene:
                    s.wait(lambda sc: sc == scene, seconds)
                # (A title whose first screen draws no letters and whose way in passes a menu scene of its own (26
                # to 32: the title leads to TITLEMENU_SC): the menu is judged there.)
                if scene and "MENU" in scene and menu_glyphs <= 0:
                    s.ask("glyphs reset")
                    s.ask("tick 1500")
                    menu_glyphs = int(lua_value(s.ask("glyphs reset")) or -1)
                    s.ask("shot " + shot("m-menu"))
                # (The menu's pointer is judged on the menu scene too, and on the scene the title's click leads to where
                # the title showed no pointer: the title may ask for none, as 26 to 32's S0 over its whole-screen skip
                # place and D01's opening montage do.)
                if scene and ("MENU" in scene or not pointer_verdict(lua_pointer_line(menu_pointer))[0]):
                    s.ask("up 400 300")
                    s.ask("tick 100")
                    menu_pointer = lua_value(s.ask("pointercheck"))
            for _ in range(4):
                if first_cap:
                    break
                f = lua_facts(s)
                note_caps(seen_caps, f)
                w = lua_words(f)
                if w:
                    s.ask("tick 500")
                    g = int(lua_value(s.ask("glyphs reset")) or 0)
                    s.ask("shot " + shot("c-first"))
                    first_cap = (w[0], g)
                s.ask("tick 500")
        s.ask("heard")
        s.wait(lambda sc: sc not in before and sc != "", 30)
        for _ in range(start_check.SETTLE // 5):
            if not first_cap:
                f = lua_facts(s)
                note_caps(seen_caps, f)
                w = lua_words(f)
                if w:
                    s.ask("tick 500")
                    g = int(lua_value(s.ask("glyphs reset")) or 0)
                    s.ask("shot " + shot("c-first"))
                    first_cap = (w[0], g)
            if s.has_place():
                break
            s.ask("tick 5000")
        s.ask("tick 3000")
        # (A call the game puts the player in on arrival (game 26's forced call) is let run to its end first, answered
        # where it waits on a reply: a state saved during it begins the call again on loading, and while it is on no
        # other talk begins and its whole-screen place names no pointer.)
        for _ in range(150):
            if not any("cellphone" in p.split(":")[0].lower() and "(ended)" not in p
                       for p in lua_value(s.ask("lua return krol_debug_streams()")).split(", ")):
                break
            # (A call waiting on the player's reply is answered as a player would: the place lying on the text of
            # the last reply offered (the goodbye, as a rule) clicked.)
            offered = [c.get("text", "") for c in lua_facts(s).get("captions", []) if c.get("kind") == "reply"]
            if offered:
                at = lua_value(s.ask("lua " + LUA_REPLY_PLACE.replace("@TEXT@", repr(offered[-1][:40])))).split()
                if len(at) == 2:
                    s.click(int(at[0]), int(at[1]))
            s.ask("tick 2000")
        # 7 sound: the mix from leaving the menus to the first scene settled, and three seconds on.
        heard = lua_value(s.ask("heard"))
        first_scene = s.main_scene()
        s.ask("shot " + shot("f-first"))
        # 2 pointer in the first scene, and over a place.
        places = lua_places(s, "P")
        s.ask("up 2 2")
        s.ask("tick 100")
        p_clear = lua_value(s.ask("pointercheck"))
        p_hot = ""
        if places:
            x, y = (int(float(v)) for v in places[0][1:3])
            s.ask("up %d %d" % (x, y))
            s.ask("tick 100")
            p_hot = lua_value(s.ask("pointercheck"))
        # 6 frames of the first scene.
        for i in range(30):
            s.ask("tick 33")
            s.ask("shot " + shot("a-%02d" % i))
        # 8 save and load.
        saved = lua_value(s.ask("lua return krol_debug_save('smoke1')"))
        s.ask("tick 1000")
        loaded = lua_value(s.ask("lua return krol_debug_load('smoke1')"))
        s.ask("tick 2000")
        scene_after = s.main_scene()
        s.ask("shot " + shot("s-after1"))
        s.ask("tick 1000")
        s.ask("shot " + shot("s-after2"))
        after_places = lua_value(s.ask("lua return krol_debug_places()"))
        ended_by_load = s.ended
        # 9 typing: the interface's text boxes, of every panel (shown or not); then the save dialog's, from the first
        # scene's saved state.
        boxes = lua_value(s.ask(EDITBOXES))
        typed, typed_way = lua_typing(s, shot)
        # 5 the first talk, found from the scripts; from the first scene's saved state, a box the typing opened closed
        # by its Escape first.
        if typed_way:
            s.ask("key 27")
            s.ask("tick 100")
            s.ask("key -27")
            s.ask("tick 500")
        s.ask("lua return krol_debug_load('smoke1')")
        s.ask("tick 2000")
        scan = lua_scan(s, first_scene)
        talk = lua_conversation(s, shot, first_scene, scan, seen_caps.get("conversations"))
        # 4 captions by the records that make them: sound records' (a scene whose script names a sound with words
        # entered where none showed yet), conversations' (the first talk's line).
        s.ask("lua return krol_debug_load('smoke1')")
        s.ask("tick 2000")
        sound_kind = lua_sound_captions(s, scan, seen_caps)
        # 3 again, where the title's first screen had no menu of its own (games 19 to 25, 01R: the title film leads to
        # the desk), and last, as the panels it opens stay open: the game's menu and options as buttons of the first
        # scene's interface offer them (krol_debug_places' buttons by name), clicked.
        game_menu = None
        if menu_glyphs <= 0 or opt_note:
            game_menu = {}
            for want, names in (("menu", ("menu", "save")), ("options", ("options", "settings", "setup"))):
                s.ask("lua return krol_debug_load('smoke1')")
                s.ask("tick 1000")
                pick = [b for b in lua_places(s, "B") if len(b) > 6 and b[6] == "Button" and
                        any(n in b[5].lower() for n in names)]
                s.ask("shot " + shot("g-%s-before" % want))
                s.ask("glyphs reset")
                if pick:
                    s.click(int(float(pick[0][1])), int(float(pick[0][2])))
                else:
                    # (Else the game's own menu as the classic view opens it, by Escape (games 26 to 32 build their
                    # interface by scripts, with no panels of the prelude's); the options are the record of that
                    # menu whose picture or name says so, clicked.)
                    streams_before = {p.split(":")[0] for p in lua_value(s.ask("lua return krol_debug_streams()")).split(", ")}
                    s.ask("key 27")
                    s.ask("tick 100")
                    s.ask("key -27")
                    s.ask("tick 1500")
                    pick = [[None] * 5 + ["the game's menu (Escape)"]]
                    if want == "options":
                        at = []
                        for part in lua_value(s.ask("lua return krol_debug_streams()")).split(", "):
                            name = part.split(":")[0]
                            if at or not name or name in streams_before:
                                continue
                            s.ask("lua krol_debug_use('%s') return 1" % name)
                            at = lua_value(s.ask("lua " + LUA_FIND_OPTIONS)).split()
                            s.ask("lua krol_debug_use(nil) return 1")
                        if len(at) != 2:
                            # (No global names it: the menu's buttons tried in turn, each from the first scene's
                            # state, until one opens a panel with sliders (the options' volumes).)
                            tried = [(int(float(b[1])), int(float(b[2]))) for b in lua_places(s, "B")
                                     if len(b) > 6 and b[6] == "Button"][:12]
                            for xy in tried:
                                s.ask("lua return krol_debug_load('smoke1')")
                                s.ask("tick 1000")
                                s.ask("key 27")
                                s.ask("tick 100")
                                s.ask("key -27")
                                s.ask("tick 1500")
                                s.click(*xy)
                                s.ask("tick 1500")
                                if any(len(b) > 6 and b[6] == "Slider" for b in lua_places(s, "B")):
                                    at = [str(xy[0]), str(xy[1])]
                                    break
                            if len(at) != 2:
                                continue
                            s.ask("lua return krol_debug_load('smoke1')")
                            s.ask("tick 1000")
                            s.ask("key 27")
                            s.ask("tick 100")
                            s.ask("key -27")
                            s.ask("tick 1500")
                        s.ask("glyphs reset")
                        s.click(int(at[0]), int(at[1]))
                        pick = [[None] * 5 + ["the game's menu's options (Escape, then its place at %s,%s)" % tuple(at)]]
                s.ask("tick 1500")
                s.ask("shot " + shot("g-" + want))
                game_menu[want] = (pick[0][5], int(lua_value(s.ask("glyphs reset")) or -1))
        ended = s.ended
    finally:
        s.close()
        os.environ.pop("KROL_SOUND", None)
        os.environ.pop("KROL_POINTER", None)

    # (Options found neither in the title's first screen nor in the game's menu: the menu the way in passes before the
    # first scene (the Dossier games' own menu, after the player's profile) has its buttons tried, each in a way in of
    # its own up to its last step, until one opens a panel with sliders.)
    if game_menu is not None and "options" not in game_menu and opt_note and len(steps) > 2:
        found = options_on_way_in(package, tools, work, steps, shot)
        if found:
            game_menu["options"] = found
    # Verdicts.
    m_ok, m_why = pointer_verdict(lua_pointer_line(menu_pointer))
    f_ok, f_why = pointer_verdict(lua_pointer_line(p_clear))
    pic_of = lambda v: (re.search(r"picture (\S+) source (\S+)", v) or [None, ""])[0]
    changes = None if not places else pic_of(p_clear) != pic_of(p_hot)
    ok = m_ok and f_ok and changes is not False
    res.set("pointer", "pass" if ok else "fail", "menu: %s; first scene: %s; over a place: %s" % (
        m_why, f_why, "n/a (no place in the first scene)" if changes is None else "changes" if changes else "no change"),
        [shot("m-menu"), shot("f-first")] if not ok else [])
    # (The title's own menu where its first screen has letters; else the game's menu from the first scene's interface.)
    status, notes, pics = "pass", [], []
    for want, glyphs, pic, own in (("menu", menu_glyphs, shot("m-menu"), menu_glyphs > 0),
                                   ("options", opt_glyphs, shot("m-options"), not opt_note)):
        if not own and game_menu and want in game_menu:
            role, glyphs = game_menu[want]
            pic = shot("g-" + want)
            before = shot("g-%s-before" % want)
            if glyphs <= 0 and os.path.exists(pic) and os.path.exists(before) and \
                    differ_share(Picture(before), Picture(pic), every=4) > 0.05 and colors_in(Picture(pic)) >= 16:
                # (A menu made of pictures with the words in them (games 26 to 32's buttons): no letters are written,
                # and the screen is judged as the chunk engines' own menus are, by its picture, changed as it opened.)
                notes.append("%s (the first scene's button %s): words in its own pictures (%d colors, %d%% of the "
                             "screen changed as it opened), no letters written" % (
                                 want, role, colors_in(Picture(pic)), 100 * differ_share(Picture(before), Picture(pic), every=4)))
                continue
            want += " (the first scene's button %s)" % role
        elif not own:
            status = "todo" if status == "pass" else status
            notes.append("%s: neither the title's first screen nor the first scene's interface offers one this tool finds"
                         % want)
            continue
        st, why = screen_text(want, glyphs, None, pic)
        notes.append(why)
        if st != "pass":
            status, pics = st, pics + [pic]
    if ended and not ended_by_load:
        status = "fail"
        notes.append("the program ended after the save and load, in the later steps (the talk, the typing or the game's menu: see serve.log)")
    res.set("menu-text", status, "; ".join(notes), pics)
    # (Captions by the records that make them, as the Lua engines have them: sound records (a caption owned by a sound
    # record), conversations (the conversation's line). Films make none of their own in these engines: a script puts a
    # film's words up as its own caption, judged with the first words.)
    if talk and talk.get("line_kind"):
        seen_caps.setdefault("conversations", talk["where"])
    kind_notes, kind_fail = [], []
    for kind in ("sounds", "conversations"):
        if kind in seen_caps:
            kind_notes.append("%s: captioned (%s)" % (kind, seen_caps[kind]))
    if "sounds" not in seen_caps:
        if sound_kind[0] is None:
            kind_notes.append("sounds: unproven (%s)" % sound_kind[1])
        elif sound_kind[0]:
            kind_notes.append("sounds: captioned (%s)" % sound_kind[1])
        else:
            kind_fail.append("sounds: %s" % sound_kind[1])
    if "conversations" not in seen_caps:
        kind_notes.append("conversations: unproven (no conversation's line seen)")
    if "scripts" in seen_caps:
        kind_notes.append("scripts' own captions: seen (%s)" % seen_caps["scripts"])
    if first_cap:
        cap, g = first_cap
        status = "pass" if g > 0 and not kind_fail else "fail"
        res.set("captions", status, "first words: \"%s\" (%s), %d letters drawn meanwhile" % (cap["text"][:60], cap.get("kind"), g)
                + "".join("; " + k for k in kind_fail), [shot("c-first")] if g <= 0 else [], kind_notes)
    elif talk and talk.get("spoken") and talk.get("line_kind"):
        status = "pass" if talk.get("glyphs", 0) > 0 and not kind_fail else "fail"
        res.set("captions", status, "first words (the first talk's): \"%s\", %d letters drawn meanwhile"
                % (talk["spoken"][:60], talk.get("glyphs", 0)) + "".join("; " + k for k in kind_fail), [], kind_notes)
    elif sound_kind[0] and not kind_fail:
        # (A way in where nothing is said (a desk and a letter, as 29's and 32's): the captions shown working where a
        # sound with words plays.)
        res.set("captions", "pass", "no words said on the way into the first scene; a sound's caption shown (%s)"
                % sound_kind[1], [], kind_notes)
    else:
        res.set("captions", "fail", "no words reported on the way into the first scene" + "".join("; " + k for k in kind_fail),
                [], kind_notes)
    hm = re.findall(r"(\d+) of (\d+)", heard)
    if hm:
        h, m = int(hm[0][0]), int(hm[0][1])
        res.set("sound", "pass" if m and h * 20 >= m else "fail", "%d of %d frames not silent" % (h, m))
    else:
        res.set("sound", "fail", "no measure of the mix")
    notes = []
    if scene_after != first_scene:
        notes.append("loaded at %s, saved at %s (save said %s, load said %s)" % (scene_after, first_scene, saved, loaded))
    if os.path.exists(shot("s-after2")) and colors_in(Picture(shot("s-after2"))) < 2:
        notes.append("the picture after loading is one color")
    if places and "P " not in after_places:
        notes.append("no place takes a click after loading")
    if ended_by_load:
        notes.append("the program ended")
    res.set("save-load", "fail" if notes else "pass", "; ".join(notes) or "back in %s, its places live" % scene_after,
            [shot("s-after1"), shot("s-after2")] if notes else [])
    if talk is None or "failed" in talk:
        why = talk["failed"] if talk else "no scene whose script makes a conversation found from the first scene's"
        res.set("conversation", "todo", why)
        animation_item(res, work, [("a", "the first scene"), ("o", "the title's first screen")])
    else:
        notes, still = [], ""
        animation_item(res, work, [("t", "the first conversation"), ("a", "the first scene"), ("o", "the title's first screen")])
        if not talk["spoken"]:
            notes.append("no line spoken (no words reported)")
        if talk["moved"] == 0 and not talk.get("waiting"):
            # (A talk voiced over a still picture (game 20's note read aloud, a sound conversation) moves nothing by
            # design: its line and replies stand for it where the animation item is proven on other frames.)
            if talk["spoken"] and res.items.get("animation", {}).get("status") == "pass":
                still = "; its picture still (a talk voiced over a picture), the animation proven: " + \
                    res.items["animation"]["why"][:80]
            else:
                notes.append("the picture did not move while the talk began")
        if not talk["replies"] and talk.get("advanced", 0) < 2:
            notes.append("no reply offered within 90 seconds, and the lines did not go on")
        res.set("conversation", "fail" if notes else "pass", "; ".join(notes) or "%s: \"%s\", %d of 29 frames moved, %s%s"
                % (talk["where"], talk["spoken"][:60], talk["moved"], "%d replies" % talk["replies"] if talk["replies"] else
                   "%d lines in turn, no reply asked" % talk.get("advanced", 0), still), [shot("t-00"), shot("t-01")] if notes else [])
    wanted = "Abc"
    if typed is None and way_in_typed and way_in_typed[1]:
        typed, typed_way, wanted = way_in_typed[1], "the name the way in types", way_in_typed[0]
    if typed is not None:
        words = [b[7] if len(b) > 7 else "" for b in typed]
        ok = any(w.endswith(wanted) for w in words)
        res.set("typing", "pass" if ok else "fail", "%s, its text box shows %s after typing %s (Shift with each capital)"
                % (typed_way, words or "no text box", wanted), [shot("t-typed")] if not ok else [])
    elif boxes.startswith("none"):
        res.set("typing", "n/a", "no text box (EditBox) among the interface's panels (%s)%s"
                % (boxes, "; %s showed none" % typed_way if typed_way else ""))
    else:
        res.set("typing", "todo", "text boxes among the interface's panels: %s; %s" % (
            boxes[:120], "%s showed none" % typed_way if typed_way else "no save control found in the first scene"))


# ── the Lua the check sends ───────────────────────────────────────────────────

# A line of Lua listing every text box (EditBox) of the interface's panels, shown or not, by panel; "none" when there
# is none. (The panels are the prelude's own list, reached through krol_debug_panels' upvalue, read only.)
EDITBOXES = ("lua local f = krol_debug_panels local list for i = 1, 60 do local n, v = debug.getupvalue(f, i) "
             "if n == nil then break end if n == 'panels' then list = v end end "
             "if not list then return 'unknown (the panels are not reachable)' end local out = {} "
             "for _, p in ipairs(list) do for _, w in ipairs(p.list or {}) do if w.kind == 'EditBox' then "
             "out[#out + 1] = tostring(p.list[1] and p.list[1].c and p.list[1].c.name) .. ':' .. tostring(w.c and w.c.name) "
             "end end end return #out == 0 and ('none in ' .. #list .. ' panels') or table.concat(out, ' ')")


# A line of Lua reading the game's scripts from the first scene on (each scene's compiled script, and the scripts of its
# view's frames, "SCENE_..."; their string constants): the scenes they name whose names are formed as the first scene's
# is (its letters and digits, any digits, as S1002 for S1002A_SC; a name without digits, any name with its ending, as
# "..._SC"), gone through nearest first; when fewer than 20 are found, the walk is made again through every script named
# (the scene changes of games 19 to 25 are often made by scripts the scenes include); after the conversations so found,
# every scene script named as the first scene is (its letters, then each number of its digits' width) is read, and those
# that make one are given in order of their numbers, to be entered by a jump (a word naming a conversation that 30 in a
# hundred of those scripts or more name, a shared table's, does not count). Answers, parted by the unit separator: the
# count of scenes read; "T PATH WORD" for each script that makes a conversation (a constant naming one, "...Convo...",
# "...Conversation...", but for a flag's "..._FL", a place's "...NAV" and a picture's "..._OVL"), a scene (named as the
# first scene is) or a script a place sends the stream to (the constant after "scene"), but for a library script only
# ever included (named after "Include") and never changed to (after "scene", "streamName" or "Change"); and
# "W PATH NAME" for each scene whose script names a sound the game's text table gives words (Autotext). PATH is the
# scenes from the first, joined by ">".
LUA_SCAN = " ".join("""
local first = @FIRST@
local base = first:match('^%a+%d+') or first
local shape = '^' .. (base:gsub('%a', function(c) return '[' .. c:upper() .. c:lower() .. ']' end):gsub('%d+', '%%d+')) .. '$'
if not first:find('%d') and first:find('_[%a]+$') then shape = '^[%w_]+' .. first:match('_[%a]+$'):gsub('%a', function(c) return '[' .. c:upper() .. c:lower() .. ']' end) .. '$' end
local cache = {}
local function consts(name)
  if cache[name] ~= nil then return cache[name] end
  local d = krol.data(name) local t = false
  if d and d:sub(1, 4) == '\\27Lua' then t = {} for s in d:gmatch('[%w_]+') do t[#t + 1] = s end end
  cache[name] = t return t
end
local function worded(n) local ok, v = pcall(function() return Autotext[n] end) return ok and type(v) == 'string' and v ~= '' end
local function marked(s) local u = s:upper()
  return (u:find('CONVO', 1, true) or u:find('CONVERSATION', 1, true)) and not u:find('_FL$') and not u:find('NAV$')
    and not u:find('_OVL$') end
local function all(sc) local t = consts(sc) if not t then return nil end local out = {}
  for k = 1, #t do out[#out + 1] = t[k] end
  for k = 1, #t do local u = t[k]:upper() if u:sub(1, #sc + 1) == sc .. '_' then
    for _, s in ipairs(consts(u) or {}) do out[#out + 1] = s end end end
  return out end
local function path(sc, came) local p, at = {}, sc while at ~= '' do table.insert(p, 1, at) at = came[at] end return table.concat(p, '>') end
local came, q, talks, words, wide
local included, changed, leaf = {}, {}, {}
local function walk()
came, q, talks, words = { [first] = '' }, { first }, {}, {}
local i = 1
while i <= #q and i <= 900 do
  local sc = q[i] i = i + 1
  local t = all(sc)
  if t then
    local mark, said, inc
    for k, s in ipairs(t) do
      local u = s:upper()
      if s == 'Include' then inc = true elseif inc and not consts(u) then inc = false elseif inc then included[u] = true end
      if k > 1 and (t[k - 1] == 'scene' or t[k - 1] == 'streamName' or t[k - 1] == 'Change') then changed[u] = true end
      if marked(s) then mark = mark or s end
      if not said and #words < 12 and worded(s) then said = s end
      if u ~= sc and came[u] == nil then
        if u:match(shape) or (wide and not u:find('^' .. sc .. '_')) then
          if consts(u) then came[u] = sc q[#q + 1] = u end
        elseif k > 1 and t[k - 1]:lower() == 'scene' and #talks < 60 and consts(u) then
          local m for _, v in ipairs(consts(u)) do if marked(v) then m = v break end end
          if m then came[u] = sc leaf[u] = true talks[#talks + 1] = 'T ' .. path(u, came) .. ' ' .. m end
        end
      end
    end
    if mark and sc ~= first and #talks < 60 then talks[#talks + 1] = 'T ' .. path(sc, came) .. ' ' .. mark end
    if said then words[#words + 1] = 'W ' .. path(sc, came) .. ' ' .. said end
  end
end
end
walk()
if #q < 20 then wide = true walk() end
local kept = {}
for _, e in ipairs(talks) do
  local last = e:match('([%w_]+) [%w_]+$')
  if last and (last:match(shape) or leaf[last]) and not (included[last] and not changed[last]) then kept[#kept + 1] = e end
end
talks = kept
if first:match('^%a+%d+') then
  local head, digits = first:match('^(%a+)(%d+)')
  local found, count, total = {}, {}, 0
  for n = 0, 10 ^ #digits - 1 do
    local u = head .. string.format('%0' .. #digits .. 'd', n)
    if u ~= first and came[u] == nil and consts(u) then
      total = total + 1
      local ms = {}
      for _, v in ipairs(consts(u)) do if marked(v) and not ms[v] then ms[v] = true count[v] = (count[v] or 0) + 1 end end
      found[#found + 1] = { u = u, ms = ms }
    end
  end
  for _, e in ipairs(found) do
    if #talks >= 60 then break end
    local m for v in pairs(e.ms) do if count[v] * 10 < total * 3 then m = v break end end
    if m then talks[#talks + 1] = 'T ' .. first .. '>' .. e.u .. ' ' .. m end
  end
end
local sep = string.char(31)
return #q .. ' scenes' .. sep .. table.concat(talks, sep) .. sep .. table.concat(words, sep)
""".split())

# A line of Lua, run among one stream's scene globals (krol_debug_use), giving the middle of the record a global whose
# name says "option" holds, or of its hotspot ("X Y"), or "": the options button of a menu made by a script, as games
# 26 to 32's UI_Menu_SC's mmOptions_Button.
LUA_FIND_OPTIONS = " ".join("""
local best
local ok = pcall(function()
  for k, v in pairs(getfenv(1)) do
    if type(k) == 'string' and k:lower():find('option', 1, true) and (type(v) == 'table' or type(v) == 'userdata') then
      local o = v.onScreen
      if not o and v.hs then o = v.hs.onScreen end
      if o and o.right and o.right > o.left then
        best = string.format('%d %d', math.floor((o.left + o.right) / 2), math.floor((o.top + o.bottom) / 2))
      end
    end
  end
end)
return best or ''
""".split())


# A line of Lua giving the middles ("X,Y ...") of the main stream's records that are on the screen and answer a click
# (a place, NavLogic, or a handler for a button's coming up or a click, or a hotspot's): the places of a scene whose
# hotspots the prelude does not list (games 26 to 32's buttons with their own hotspots).
LUA_HANDLED_PLACES = " ".join("""
local out = {}
local main = krol_debug_streams():match('^([^:]+)')
for _, r in ipairs(krol_debug_records(nil, main)) do
  local o = r.onScreen
  if not o and r.hs then o = r.hs.onScreen end
  if r.krolActive ~= false and (r.kind == 'NavLogic' or r.OnUp or r.OnLeftUp or r.OnLeftClick or r.hs) and o and o.right and o.right > o.left then
    out[#out + 1] = string.format('%d,%d', math.floor((o.left + o.right) / 2), math.floor((o.top + o.bottom) / 2))
  end
end
return table.concat(out, ' ')
""".split())


# A line of Lua giving the middle ("X Y") of the smallest place (NavLogic) lying on a text record, in any stream,
# whose words hold @TEXT@ (a reply on offer), or "".
LUA_REPLY_PLACE = " ".join("""
local want = @TEXT@
local texts, places = {}, {}
for part in krol_debug_streams():gmatch('[^,]+') do
  local name = part:match('^%s*([^:(]+)')
  for _, r in ipairs(krol_debug_records(nil, name)) do
    local o = r.onScreen
    if o and o.right and r.krolActive ~= false then
      local words = rawget(r, 'text')
      if type(words) == 'string' and words:gsub('<[^>]*>', ''):find(want, 1, true) then texts[#texts + 1] = o end
      if r.kind == 'NavLogic' and o.right > o.left then places[#places + 1] = o end
    end
  end
end
local best, area
for _, w in ipairs(texts) do
  for _, o in ipairs(places) do
    local a = (o.right - o.left) * (o.bottom - o.top)
    if o.left <= w.right and w.left <= o.right and o.top <= w.bottom + 4 and w.top <= o.bottom and (not area or a < area) then
      best, area = string.format('%d %d', math.floor((o.left + o.right) / 2), math.floor((o.top + o.bottom) / 2)), a
    end
  end
end
return best or ''
""".split())


# A line of Lua naming the sounds with words in the text table that sound records of any stream are playing now
# (begun, not done, captions not refused), joined by spaces.
LUA_WORDED_PLAYING = " ".join("""
local out = {}
for part in krol_debug_streams():gmatch('[^,]+') do
  local name = part:match('^%s*([^:]+)')
  for _, r in ipairs(krol_debug_records('Sound', name)) do
    local n = r.krolSoundName
    local ok, v = pcall(function() return Autotext[n] end)
    if r.krolActive and r.kindBegun and not r.done and r.useCC ~= false and type(n) == 'string' and ok and type(v) == 'string' and v ~= '' then
      out[#out + 1] = n end
  end
end
return table.concat(out, ' ')
""".split())


# ── the check's steps ─────────────────────────────────────────────────────────

def note_caps(seen, f):
    """The captions in the facts f noted by the records that made them: "sounds" (a caption a sound record owns, up
    while it plays), "conversations" (a conversation's line, not a call's), "scripts" (a script's own); the first text
    of each kept."""
    for c in f.get("captions", []):
        text = (c.get("text") or "")[:50]
        if not text or c.get("kind") == "reply":
            continue
        if c.get("kind") == "conversation":
            seen.setdefault("conversations", "\"%s\"" % text)
        elif c.get("until") == "sound":
            seen.setdefault("sounds", "\"%s\"" % text)
        elif c.get("kind") in ("spoken", "sound", "note"):
            seen.setdefault("scripts", "\"%s\"" % text)


def lua_scan(s, first):
    """The game's scripts read from the first scene (LUA_SCAN): (scenes read, talks, worded) with talks a list of
    (path, word) nearest first and worded a list of (path, sound name)."""
    got = lua_value(s.ask("lua " + LUA_SCAN.replace("@FIRST@", "'%s'" % first.upper().replace("'", ""))))
    parts = got.split("\x1f")
    talks, worded = [], []
    for p in parts[1:]:
        bits = p.split(" ")
        if len(bits) == 3 and bits[0] in ("T", "W"):
            (talks if bits[0] == "T" else worded).append((bits[1].split(">"), bits[2]))
    talks.sort(key=lambda t: len(t[0]))
    worded.sort(key=lambda t: len(t[0]))
    return parts[0] if parts else "", talks, worded


def lua_typing(s, shot):
    """Typing in a Lua title: from the first scene's saved state, its save dialog opened (the interface's button whose
    name says save, else the save control the modern facts give, pressed as that view does), its text box clicked and
    Shift + A, b, c typed through the keyboard layer. Gives (the text boxes after, as krol_debug_places' lines, and
    how the dialog was opened), (None, how) when no text box showed, (None, "") when no save control was found."""
    s.ask("lua return krol_debug_load('smoke1')")
    s.ask("tick 2000")
    way = ""
    saves = [b for b in lua_places(s, "B") if len(b) > 6 and b[6] == "Button" and "save" in b[5].lower()]
    if saves:
        s.click(int(float(saves[0][1])), int(float(saves[0][2])))
        way = "the save dialog (the interface's button %s)" % saves[0][5]
    else:
        ui = [e for e in lua_facts(s).get("ui", []) if e.get("role") == "save" and e.get("kind") == "button"
              and e.get("shown") and e.get("enabled")]
        if ui:
            s.ask("act %d 0" % ui[0].get("action", -1))
            way = "the save dialog (the save control, act %d)" % ui[0].get("action", -1)
    if not way:
        return None, ""
    s.ask("tick 1500")
    boxes = [b for b in lua_places(s, "B") if len(b) > 6 and b[6] == "EditBox"]
    if not boxes:
        return None, way
    s.click(int(float(boxes[0][1])), int(float(boxes[0][2])))
    s.ask("tick 300")
    for c in "Abc":
        code = ord(c.upper())
        if c.isupper():
            s.ask("key 16")
        s.ask("key %d" % code)
        s.ask("type " + c)
        s.ask("tick 66")
        s.ask("key -%d" % code)
        if c.isupper():
            s.ask("key -16")
        s.ask("tick 66")
    s.ask("tick 500")
    s.ask("shot " + shot("t-typed"))
    return [b for b in lua_places(s, "B") if len(b) > 6 and b[6] == "EditBox"], way


def lua_talk_now(f, replies=False):
    """Whether the facts show a conversation going on, not a call's: its line or replies on offer; with replies, replies
    on offer (a talk the player answers, not a scripted exchange of lines, as an ending's)."""
    caps = f.get("captions", [])
    if any(c.get("kind") == "phone" for c in caps):
        return False
    offered = any(c.get("kind") == "reply" for c in caps) or bool(f.get("replies"))
    return offered or (not replies and any(c.get("kind") == "conversation" and c.get("text") for c in caps))


def lua_conversation(s, shot, first, scan, way_in_line=None):
    """The first talk from the first scene, found from the scripts (lua_scan): the nearest scripts that make a
    conversation, gone to from the first scene's saved state by clicking, scene by scene, the place that sends the
    stream to the next scene on the way, else (no such place takes a click, or no talk showed) entered by a jump, as
    the chunk engines' nearest talks are. Then its first words, frames kept as it begins, the replies offered within 40
    seconds. None when the scripts name no conversation; {"failed": why} when none showed."""
    _, talks, _ = scan
    s.ask("lua return krol_debug_save('smoke-talk')")

    def start():
        s.ask("lua return krol_debug_load('smoke-talk')")
        s.ask("tick 1000")

    def clicks(path):
        """The path's steps clicked but the last (a place's middle, as krol_debug_places gives it); the last step's
        place, "self" when the stream goes on by itself to the last step or into a talk, or None when a step has no
        place to click and the stream does not go on by itself (for some 90 seconds) to a later step."""
        k = 1
        while k < len(path):
            target = path[k]
            place = [p for p in lua_places(s, "P") if len(p) > 7 and p[7].upper() == target]
            if place:
                x, y = (int(float(v)) for v in place[0][1:3])
                if k == len(path) - 1:
                    return x, y
                s.click(x, y)
                if s.wait(lambda sc: sc == target, 6) != target:
                    return None
                s.ask("tick 1000")
                k += 1
                continue
            # (No place names the next step: the scene's own places that name no scene (a letter picked up, a page
            # turned) are clicked in turn while one leads on along the path; then a scene that goes on by itself, as
            # a film or a letter read, is waited for.)
            spots = [(int(float(p[1])), int(float(p[2]))) for p in lua_places(s, "P") if len(p) > 7 and p[7] in ("?", "-")]
            if not spots:
                spots = [tuple(int(v) for v in xy.split(",")) for xy in
                         lua_value(s.ask("lua " + LUA_HANDLED_PLACES)).split()]
            for xy in spots[:4]:
                s.click(*xy)
                s.ask("tick 3000")
                sc = s.main_scene()
                if sc in path[k:]:
                    break
            sc = s.main_scene()
            if sc in path[k:] and sc != path[-1]:
                k = path.index(sc, k) + 1
                s.ask("tick 1000")
                continue
            for _ in range(45):
                s.ask("tick 2000")
                sc = s.main_scene()
                f = lua_facts(s)
                if sc == path[-1] or lua_talk_now(f, replies=True) or any(
                        c.get("kind") == "conversation" and c.get("text") for c in f.get("captions", [])):
                    return "self"
                if sc in path[k + 1:]:
                    k = path.index(sc, k + 1) + 1
                    break
                if place := [p for p in lua_places(s, "P") if len(p) > 7 and p[7].upper() == target]:
                    break
            else:
                return None
        return None

    def shows():
        # (A frame first, so that the scene asked for is entered before the facts are read; and the talk counts only
        # once the stream has left the first scene, which may itself hold a talk, as game 21's does.)
        said = set()
        # (Watched LUA_TALK_POLL seconds, and up to 90 once a conversation's line is up: replies may follow a long
        # scripted opening, as 32's first meeting's some 76 seconds on.)
        for n in range(90):
            if n >= LUA_TALK_POLL and not said:
                break
            s.ask("tick 1000")
            if s.main_scene() == first.upper():
                continue
            f = lua_facts(s)
            if lua_talk_now(f, replies=True):
                return True
            # (Or a talk whose lines show and go on with no reply asked, as a scripted first meeting's.)
            said.update(c.get("text") for c in f.get("captions", []) if c.get("kind") == "conversation" and c.get("text"))
            if len(said) >= 2:
                return True
        return False

    found = []
    # (The first scene itself a talk (games 21 and 31 begin in one): its replies on offer in the first scene's state;
    # it is measured by entering the first scene again, which begins it anew.)
    start()
    if lua_talk_now(lua_facts(s), replies=True):
        found.append(([first.upper()], "the first scene's own talk", None))
    if not talks and not found:
        return None
    for path, word in ([] if found else talks[:TALK_TRIES]):
        if path[-1] == s.main_scene():
            continue
        start()
        last = clicks(path)
        if last is None:
            continue
        if last != "self":
            s.click(*last)
        if shows():
            found.append((path, word, last))
    # (A scene is named as the first scene is; a script a place sends the stream to that is named otherwise (a
    # conversation's own script) is entered by a jump to the scene before it and a click on that place, or a jump to
    # the script where that place takes no click.)
    base = (re.match(r"[A-Za-z]+\d+", first) or re.match(r".*", first)).group(0)
    shaped = re.compile("^" + re.sub(r"\d+", r"\\d+", re.escape(base.upper())) + "$", re.I)
    if not re.search(r"\d", first) and re.search(r"_[A-Za-z]+$", first):
        shaped = re.compile(r"^[\w]+" + re.search(r"_[A-Za-z]+$", first).group(0) + "$", re.I)

    def jump(path):
        if shaped.match(path[-1]):
            s.ask("lua krol_debug_scene('%s') return 1" % path[-1])
            return True
        if len(path) > 2:
            s.ask("lua krol_debug_scene('%s') return 1" % path[-2])
            s.wait(lambda sc: sc == path[-2], 6)
            s.ask("tick 1000")
        place = [p for p in lua_places(s, "P") if len(p) > 7 and p[7].upper() == path[-1]]
        if place:
            s.click(int(float(place[0][1])), int(float(place[0][2])))
        else:
            # (The place does not take a click in the state jumped to (its condition unmet): the stream is sent to
            # the script as the place would send it.)
            s.ask("lua krol_debug_scene('%s') return 1" % path[-1])
        return True

    if len(found) < TALK_MEASURED and not (found and found[0][1] == "the first scene's own talk"):
        tries = 0
        for path, word in talks:
            if tries >= JUMP_TRIES or len(found) >= TALK_MEASURED:
                break
            if any(path[-1] == f[0][-1] for f in found) or path[-1] == first.upper():
                continue
            start()
            if not jump(path):
                continue
            tries += 1
            if shows():
                found.append((path, word, None))
    if not found:
        return {"failed": "no talk showed: %d scripts that make a conversation found from %s's, the nearest %d gone to "
                          "by clicks where a place leads on, %d by a jump" % (len(talks), first, min(len(talks), TALK_TRIES),
                                                                             min(len(talks), JUMP_TRIES))}
    # (The talks that showed measured in turn, up to TALK_MEASURED: the first where a line is said, the picture moves
    # and replies are offered is taken; where none is, the nearest one's.)
    chosen = None
    for k, (path, word, last) in enumerate(found[:TALK_MEASURED]):
        got = measure_talk_lua(s, shot, start, clicks, jump, path, word, last, "c%d" % k)
        if chosen is None or (not chosen["full"] and got["full"]):
            chosen = got
        if got["full"]:
            break
    if not chosen["full"] and found[0][1] == "the first scene's own talk":
        # (The first scene's own talk, not begun anew by entering it again: judged where it stands, waiting at its
        # replies in the first scene's state; its picture may rest while it waits.)
        start()
        for i in range(30):
            s.ask("tick 33")
            s.ask("shot " + shot("cw-t-%02d" % i))
        f = lua_facts(s)
        line = [c["text"] for c in lua_words(f) if c.get("kind") == "conversation"]
        offered = len([c for c in f.get("captions", []) if c.get("kind") == "reply"])
        # (Its line said on the way in where the waiting talk shows only its replies.)
        line = line or ([way_in_line.strip('"')] if way_in_line else [])
        if line and offered:
            frames = [shot("cw-t-%02d" % i) for i in range(30)]
            chosen = {"where": "%s, the first scene's own talk, waiting at its replies" % first.upper(), "spoken": line[0],
                      "replies": offered, "glyphs": int(lua_value(s.ask("glyphs reset")) or 0), "line_kind": True,
                      "run": "cw", "advanced": 1, "full": True, "waiting": True,
                      "moved": sum(1 for i in range(1, 30) if os.path.exists(frames[i]) and os.path.exists(frames[i - 1]) and
                                   differ_share(Picture(frames[i - 1]), Picture(frames[i]), every=4) > 0.0005)}
    for i in range(30):
        src = shot("%s-t-%02d" % (chosen["run"], i))
        if os.path.exists(src):
            shutil.copyfile(src, shot("t-%02d" % i))
    return chosen


def measure_talk_lua(s, shot, start, clicks, jump, path, word, last, run):
    """One talk gone to again from the first scene's saved state: its frames as it begins (RUN-t-NN.png), the first
    words said, the replies offered within 90 seconds, the letters drawn meanwhile."""
    start()
    s.ask("glyphs reset")
    if last is not None:
        if clicks(path) != "self":
            s.click(*last)
    else:
        jump(path)
    for i in range(30):
        s.ask("tick 33")
        s.ask("shot " + shot("%s-t-%02d" % (run, i)))
    spoken, replies, line_kind, lines = "", 0, "", set()
    for _ in range(90):
        f = lua_facts(s)
        w = [c for c in lua_words(f) if c.get("kind") != "phone"]
        lines.update(c["text"] for c in w if c.get("kind") == "conversation")
        if w and not spoken:
            spoken = w[0]["text"]
        if any(c.get("kind") == "conversation" for c in w):
            line_kind = "conversation"
        replies = replies or len([c for c in f.get("captions", []) if c.get("kind") == "reply"])
        if spoken and line_kind and (replies or len(lines) >= 2):
            break
        s.ask("tick 1000")
    glyphs = int(lua_value(s.ask("glyphs reset")) or 0)
    frames = [shot("%s-t-%02d" % (run, i)) for i in range(30)]
    moved = sum(1 for i in range(1, 30) if os.path.exists(frames[i]) and os.path.exists(frames[i - 1]) and
                differ_share(Picture(frames[i - 1]), Picture(frames[i]), every=4) > 0.0005)
    how = ("by clicks (%s)" % " > ".join(path)) if last is not None else "by a jump (no way by clicks showed a talk)"
    return {"where": "%s %s, its script naming %s" % (path[-1], how, word), "spoken": spoken, "replies": replies,
            "moved": moved, "glyphs": glyphs, "line_kind": line_kind == "conversation", "run": run,
            "advanced": len(lines), "full": bool(spoken and moved and (replies or len(lines) >= 2))}


def lua_sound_captions(s, scan, seen):
    """Sound records' captions where none showed on the way in: the nearest scenes whose script names a sound with words
    in the text table entered by a jump from the first scene's saved state and watched for ten seconds; while a sound
    record plays a sound with words, a caption it owns must be up. Gives (True, where) captioned, (False, why) not, or
    (None, why) unproven (no such sound played)."""
    if "sounds" in seen:
        return True, seen["sounds"]
    # (An engine whose sound records put up no words of their own (the first Dossier game: its scripts write the
    # words themselves) has nothing to prove here.)
    if lua_value(s.ask("lua return tostring(KrolBoot.soundCaption ~= nil)")) == "false":
        return None, "the sound records put up no words of their own in this engine (the scripts write them)"
    _, _, worded = scan
    tried = []
    for path, name in worded[:4]:
        s.ask("lua return krol_debug_load('smoke1')")
        s.ask("tick 1000")
        if len(path) > 1:
            s.ask("lua krol_debug_scene('%s') return 1" % path[-1])
        tried.append(path[-1])
        missed = 0
        for _ in range(20):
            s.ask("tick 500")
            playing = lua_value(s.ask("lua " + LUA_WORDED_PLAYING)).strip()
            if not playing:
                continue
            f = lua_facts(s)
            if any(c.get("until") == "sound" and c.get("text") for c in f.get("captions", [])):
                return True, "%s: %s" % (path[-1], playing.split()[0])
            missed += 1
            if missed >= 3:
                return False, "%s played %s, which has words, and no caption followed" % (path[-1], playing.split()[0])
    return None, "no sound with words played in %s" % (", ".join(tried) or "any scene the scripts name")


def options_on_way_in(package, tools, work, steps, shot):
    """The options on the menu the way in stands at before its last step: its interface buttons and places tried in turn
    (a way in of its own for each, 8 at most) until one opens a panel with sliders. Gives (label, letters drawn) or
    None."""
    def way_in(s):
        for step in steps[:-1]:
            if step[0] == "tick":
                s.ask("tick %d" % step[1])
            elif step[0] == "type":
                s.ask("type " + step[1])
                s.ask("tick 500")
            else:
                _, x, y, scene, seconds = step
                s.click(x, y)
                if scene:
                    s.wait(lambda sc: sc == scene, seconds)
        s.ask("tick 2000")

    folder = os.path.join(work, "options-" + RUN)
    os.makedirs(folder, exist_ok=True)
    s = start_check.Serve(os.path.join(tools, "krollua.exe"), package, folder)
    try:
        way_in(s)
        # (Its buttons and its places, as the Dossier games' menu scene S0100 has them.)
        buttons = [(int(float(b[1])), int(float(b[2]))) for b in lua_places(s, "B") if len(b) > 6 and b[6] == "Button"] + \
                  [(int(float(p[1])), int(float(p[2]))) for p in lua_places(s, "P") if len(p) > 4]
    finally:
        s.close()
    for xy in buttons[:8]:
        s = start_check.Serve(os.path.join(tools, "krollua.exe"), package, folder)
        try:
            way_in(s)
            s.ask("glyphs reset")
            s.click(*xy)
            s.ask("tick 1500")
            if any(len(b) > 6 and b[6] == "Slider" for b in lua_places(s, "B")):
                s.ask("shot " + shot("g-options"))
                return ("the menu of the way in's place at %d,%d, which opens a panel with sliders" % xy,
                        int(lua_value(s.ask("glyphs reset")) or -1))
        finally:
            s.close()
    return None


def lua_pointer_line(v):
    """krollua's pointercheck answer in krolrun's "smoke pointer" form."""
    return "smoke pointer name \"\" " + v.replace("picture ", "pic ") if v else ""
