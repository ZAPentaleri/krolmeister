# Part of the Krolmeister Project (2019-2026).
"""The smoke floor of a title: quick automated checks of simple, obvious things every game has, run on the engine with a
fixed seed, so that a first human play does not meet major obvious defects. A title is nominal only when
tools/certify.py prints nothing for it AND it passes this floor on the current build.

    python tools/smoke_floor.py TITLE [TITLE ...] [--tools DIST] [--build]
    python tools/smoke_floor.py --hash            the engine source hash certify compares results against
    python tools/smoke_floor.py --fallbacks TITLE [TITLE ...] [--tools DIST]
                                                  the same checks, and the title fails on any fallback the engine hit

TITLE is a canonical id as in certify.py. One title at a time, from the clients' own entry (tools/start_check.py's way
in): krolrun for the chunk engines (1 to 18, V01), krollua's "serve" for the Lua games. Each title's result goes to
the data folder's keep/smoke/<title>.json (tools/workspace.py): per item "pass", "fail", "n/a" (the title cannot have it; the reason found in its data)
or "todo" (the title has it, but this tool cannot reach it yet; certify lists it as a failure), the build version
(krolmeister-emu/version.properties), the engine source hash the tools were built from (core/src, see engine_hash; kept beside the
tools by --build; "unknown" for tools built otherwise, which certify takes as other code), the tools used, and
pictures of failures
(copied beside it, keep/smoke/<title>/). The work folder is the data folder's temp/smoke/<title>/.

The items, and how each passes:
  boot        start_check's way in: title, New Game, a first scene past the menus, still running five seconds on, lit.
  pointer     the game's pointer is drawn on the main menu and in the first scene: the engine reports the pointer it
              drew (its picture, part and place) and the screen under it (where the engine draws its own arrow
              instead, anything drawn passes); the drawn part must show every opaque
              pixel of the shape as the picture has it, change nothing where the shape is see-through, show no key
              color (pure green or magenta), change nothing outside its part, and have no edge that is a full line
              of one opaque color (a grid line of the shapes' picture). Over a hotspot of the first scene the shape
              (or its lit look) must differ from the one over nothing (n/a when the scene has no hotspot).
  menu-text   the title or main menu and the options screen draw text: letters drawn, as the engine counts them
              (testhooks::glyphsDrawn), and a picture of each screen of at least 16 colors. The chunk engines' own
              menu and set-up screens are pictures with the words in them: there the picture alone is judged. A Lua
              title whose first screen is no menu (19 to 25, 01R) is judged on the menu and options its first
              scene's interface offers (the modern facts' "ui" roles, pressed with "act"); a chunk title whose menu
              offers no setup place (16 to 18) on the menu and options dialogs its first scene's interface offers
              (the "ui" buttons pressed as the bar's, captions off, the dialog open in the facts).
  captions    with captions on, the first words said (on the way into the first scene, else in the first talk) are
              reported by the engine while letters are drawn; and, chunk engines, for each caption-making record kind
              the title's data uses (sounds, joined sounds, timer alarms, conversations, films; krolrun's "smoke
              kinds"), a scene holding one is entered from the first scene's state, and when a sound with words in
              the game's text tables plays there a caption must follow (an instance where none such plays is tried
              for the next; a kind none of whose first instances plays one is "unproven" in the item's notes and
              does not fail it). n/a when nothing said in all of that has words in the game's text tables. Lua
              engines, by the records that make captions there (films make none of their own): sound records (a
              caption a sound record owns seen on the way in; else the nearest scenes whose scripts name a sound with
              words in the text table entered, and while such a sound plays its caption must be up) and conversations
              (the first talk's line); a kind not seen is "unproven" in the notes.
  conversation  the first talk reachable from the first scene. Chunk engines, from the data: the scenes holding a
              conversation record and the scene changes between scenes (krolrun's "facts"), searched from the first
              scene by clickable ways (without conditions first); the nearest are gone to by those clicks, else
              entered by a jump (a turning view's places move with its frame); a talk in a scene with no picture (a
              call) does not count. Lua engines, from the scripts (LUA_SCAN): the scenes the first scene's script
              names, and theirs, nearest first; a script that makes a conversation is a talk; the nearest are gone to
              by clicking the places that send the stream on, else entered by a jump; a call does not count. A talk
              reached only by a jump passes as one reached by clicks. Then: a line spoken (a caption, or a voice
              whose sound has no words in the text tables), the picture moving as it begins, a reply offered.
  animation   frames of the first talk, else of what plays as the way in ends (an opening film; Lua titles: the
              first scene, then the title's first screen): consecutive frames change, and no frame drops what the
              frames around it show (a frame unlike its two neighbors that are alike each other).
  sound       the first scene's mix from its arrival is not silent (frames mixed by the tool, with the game's own
              clock): chunk engines the two rounds of play from the round it was entered in; Lua engines from leaving
              the menus to the first scene settled.
  save-load   in the first scene: saved and loaded (chunk: the game's menu, menuDo; Lua: the game's own saveGame and
              loadGame); the game is back in play at the same scene, its picture drawn and its places still answering.
  typing      where the title has text entry: chunk engines the Load & Save screen's name row (16 to 18: the save
              dialog of the interface, its text box read back from the panel), Lua titles the save
              dialog's text box (the interface's button named for saving, else the facts' save control; its EditBox
              clicked): Shift + letters through the shared keyboard layer (input::Keyboard; krollua's key and type,
              as the Windows client gives them), the text read back as typed. Lua titles whose save dialog shows no
              text box: n/a when no EditBox is among the interface's panels, else todo.

When a Lua title's serving tool ends before the checks are done, one more item fails:
  tool        the tool's exit code and the command it was given last (tools/start_check.py, ServeEnded); 143 is a
              stop from outside, as a `timeout` wrapper's. A Lua title's run takes some 15 to 20 minutes on a busy
              machine: a time limit around the run must allow for that.

With --fallbacks, every tool run is given KROL_FALLBACKS, a file the engine adds a line to for each fallback it hits
(base/fallback.h: a form it does not handle, a lookup that missed, a stand-in, a script stopped; testhooks::fallback),
and one more item is judged:
  fallbacks   no fallback hit in any of the runs above; the lines hit are the item's notes ("name, detail, scene").
The results then go to the data folder's keep/smoke-fallbacks/<title>.json (and its lines to <title>.txt; the work
folder is temp/smoke-fallbacks/<title>/), which certify does not read; the floor's own results in keep/smoke are left
as they were.

The glyph count and the pointer measure need a build of the tools with KROL_TEST_TOOLS (never a client): --build makes
one in the data folder's temp/smoke-build (output temp/smoke-tools, the default --tools), through the run wrapper
if one is configured. A test tool, never built into a client.
"""

import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
# (The smoke floor's parts; every name they define is this module's too.)
from smoke_common import *  # noqa: E402,F401,F403
from smoke_chunk import *  # noqa: E402,F401,F403
from smoke_lua import *  # noqa: E402,F401,F403


# ── fallbacks ────────────────────────────────────────────────────────────

def judge_fallbacks(res, hits_file):
    """The fallbacks item: fails on any line the engine wrote to hits_file (see testhooks::fallback)."""
    lines = []
    if os.path.exists(hits_file):
        with open(hits_file, encoding="utf-8", errors="replace") as f:
            lines = [l.rstrip("\r\n").split("\t") for l in f if l.strip()]
    os.makedirs(smoke_common_keep(), exist_ok=True)
    if lines:
        shutil.copyfile(hits_file, os.path.join(smoke_common_keep(), res.title + ".txt"))
    notes = ["%s, %s, %s" % (l[0], l[1] if len(l) > 1 else "", l[2] if len(l) > 2 else "") for l in lines]
    names = sorted(set(l[0] for l in lines))
    if lines:
        res.set("fallbacks", "fail", "%d fallback hits (%s)" % (len(lines), ", ".join(names)), notes=notes)
    else:
        res.set("fallbacks", "pass", "no fallback hit")


def smoke_common_keep():
    import smoke_common
    return smoke_common.KEEP


# ── main ─────────────────────────────────────────────────────────────────

def main(argv):
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    except Exception:
        pass
    if argv == ["--hash"]:
        print(engine_hash())
        return 0
    tools = DEFAULT_TOOLS
    if "--tools" in argv:
        at = argv.index("--tools")
        tools = argv[at + 1]
        argv = argv[:at] + argv[at + 2:]
    fallbacks = "--fallbacks" in argv
    if fallbacks:
        argv = [a for a in argv if a != "--fallbacks"]
        import smoke_common
        smoke_common.KEEP = os.path.join(DATA, "keep", "smoke-fallbacks")
    if "--build" in argv:
        argv = [a for a in argv if a != "--build"]
        if build_tools() != 0:
            print("the smoke tools did not build")
            return 1
    if not argv:
        print(__doc__)
        return 2
    known = packages_by_title()
    worst = 0
    for title in argv:
        title = title.lstrip("0") if title.isdigit() else title
        if title not in known or title not in start_check.TITLES:
            print("%s: no package, or not a title start_check knows" % title)
            worst = 1
            continue
        work = os.path.join(os.path.join(DATA, "temp", "smoke-fallbacks") if fallbacks else WORK, title)
        os.makedirs(work, exist_ok=True)
        res = Result(title, work, os.path.relpath(tools, DATA).replace("\\", "/") if tools.startswith(DATA) else tools)
        res.tools_path = tools
        hits_file = os.path.join(work, "fallbacks.txt")
        if fallbacks:
            if os.path.exists(hits_file):
                os.replace(hits_file, hits_file + ".before")
            os.environ["KROL_FALLBACKS"] = hits_file
        try:
            if title in start_check.CHUNK:
                check_chunk(title, known[title][0], tools, work, res)
            else:
                check_lua(title, known[title][0], tools, work, res)
        except subprocess.TimeoutExpired:
            res.set("boot", res.items.get("boot", {}).get("status", "fail"), "a tool did not finish in time")
        except start_check.ServeEnded as ex:
            res.set("tool", "fail", str(ex))
        if fallbacks:
            os.environ.pop("KROL_FALLBACKS", None)
            judge_fallbacks(res, hits_file)
        out = res.write()
        bad = [k for k, v in out["items"].items() if v["status"] in ("fail", "todo")]
        print("%s: %s" % (title, "PASSES the smoke floor" if not bad else "short: " + ", ".join(
            "%s %s" % (k, out["items"][k]["status"]) for k in bad)), flush=True)
        if bad:
            worst = 1
    return worst


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
