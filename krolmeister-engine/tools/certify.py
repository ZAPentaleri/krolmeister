# Part of the Krolmeister Project (2019-2026).
"""Whether a title is nominally supported, by the record, not by anyone's judgment.

    python tools/certify.py TITLE [TITLE ...]     every open item for each title, listed
    python tools/certify.py --all                 a count for every title
    python tools/certify.py --public ...          the public mode, even where a register is configured
    python tools/certify.py --register FILE ...   the full mode, with FILE as the register
    python tools/certify.py --tag                 tag the register's open rows that have no titles yet (see below)

A title is nominal only when this prints nothing for it (exit code 0). It runs in one of two modes.

The public mode needs nothing but the repository and the tools' own results, so anyone can run it on their own copy
of a game. It is the mode whenever no register is configured (tools/workspace.py: KROL_REGISTER, or "register" in the
local configuration), and with --public. It lists:
  a. every comment in the engine code the title runs on that says a thing is a guess, not read, not confirmed, not
     built or not followed: a comment counts against the games it names, or every game if it names none;
  b. the smoke floor (tools/smoke_floor.py): the title's result in the data folder's keep/smoke/<title>.json is read,
     never run here. Listed as "[smoke] ITEM: why": no result at all, an item that failed or is not yet automated for
     the title ("todo"), and a result made on other engine code than the current tree (its engine source hash,
     smoke_floor.engine_hash, differs: the floor is to be run again). "n/a" items (the title cannot have them, the
     reason from its data) pass.

The full mode is the mode when a register is configured (or given by --register). The register is a Markdown file of
tables, one row per open question, with a "## Settled" heading over the settled ones. It lists:
  1. every open row of the register that touches the title. A row is open when it stands before the
     "## Settled" heading and its last column (how to settle) is not empty or a dash, or is a dash while the row still
     says a guess, not read, not built or not followed; a row under "## Settled" is open too while its last column's
     current statement says "to settle:" or "left:" with something left, or needs the original running (see
     row_is_open). Each open row names the titles
     it touches in its first column as {titles: 11, 12, 18}, {titles: all} or {titles: none} (a row about this
     project's own design or tools); a row with no such tag counts against every title.
  2. item a above, judged against the register: a marked comment stands when a row's words match it. Where the
     comment points to the register ("see assumptions.md", "see the
     register"), the pointer's own sentences (the one holding it and the one before) must match an open row's words,
     and the row must touch the title (or be {titles: none}). A pointer counts only against the games its
     sentences name, or every game if they name none. Listed: a match only with a Settled or closed row ("[Settled row
     N, still called a guess]": the comment calls a read value a guess), one only with open rows of other titles
     ("[open row N is not for this title, ...]"), and a pointer no row matches ("[no matching row]"). A pointer whose
     sentences say nothing of a guess is not checked.
  3. every item not ticked ("- [ ]" or "- [~]") in the title's work list, if the data folder holds one:
     keep/ndNN/nominalNN-worklist.md (or keep/<title>/nominal<title>-worklist.md).
  4. item b above.
In both modes a title is nominal only when this prints nothing for it AND it passes the smoke floor on the current
build: the smoke item makes the second part of the first.
"""

import glob
import json
import math
import os
import re
import sys

EMU = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))  # (the engine's folder)
ROOT = os.path.dirname(os.path.dirname(EMU))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import workspace  # noqa: E402

REGISTER = workspace.REGISTER


def take_register(args):
    """--register FILE and --public taken out of args; whether the full mode runs (a register file is there and
    --public was not given)."""
    global REGISTER
    if "--register" in args:
        at = args.index("--register")
        REGISTER = os.path.abspath(args[at + 1])
        del args[at:at + 2]
    public = "--public" in args
    if public:
        args.remove("--public")
    return not public and bool(REGISTER) and os.path.isfile(REGISTER)

TITLES = [str(n) for n in range(1, 33)] + ["01R", "D01", "D02", "V01"]
# The games each engine number in the register's rows stands for (docs/engine-families.md lists them). "V01" is
# the title packaged as legacy-1996, the earliest form of the engine, known by that id alone (DD-004).
ENGINE_GAMES = {
    "V01": ["V01"],
    "1": ["1"], "2": ["2"], "3": ["3", "4", "5"], "6": ["6", "7", "8", "9"], "11": ["10", "11"],
    "12": ["12"], "13": ["13"], "14": ["14"], "15": ["15"], "16": ["16"], "17": ["17"], "18": ["18"],
    "19": ["19"], "D02": ["20", "D02"], "21": ["21"], "22": ["22", "23", "24", "25", "01R"], "D01": ["D01"],
    "26": ["26", "27", "28", "29"], "31": ["30", "31"], "32": ["32"],
}
GAME_NAMES = {
    "11": ["Blackmoor"], "12": ["Old Clock"], "13": ["Last Train", "Blue Moon"], "14": ["Danger by Design"],
    "15": ["Kapu Cave"], "16": ["White Wolf", "Icicle Creek"], "17": ["Crystal Skull"], "18": ["Phantom of Venice"],
    "22": ["Trail of the Twister", "Twister"], "23": ["Water's Edge", "Shadow"], "24": ["Captive Curse"],
    "25": ["Alibi in Ashes"], "01R": ["Remastered", "01R"], "D01": ["Lights, Camera, Curses", "Dossier game"],
}
LUA_TITLES = set(ENGINE_GAMES["22"] + ENGINE_GAMES["D01"] + ENGINE_GAMES["D02"] + ENGINE_GAMES["19"] +
                 ENGINE_GAMES["21"] + ENGINE_GAMES["26"] + ENGINE_GAMES["31"] + ENGINE_GAMES["32"])
# The games each engine runs, by its name.
ENGINE_NAMES = {"Sikes": sorted(set(TITLES) - LUA_TITLES), "Christensen": sorted(LUA_TITLES)}
TAG = re.compile(r"\{titles:\s*([^}]*)\}")
DONE = {"", "-", "—", "–"}
MARK = re.compile(r"\ba guess\b|\bguess(?:ed|es)\b|\bnot (?:yet )?read\b|\bnot confirmed\b|\bnot (?:yet )?built\b|"
                  r"\bnot followed\b|\bunread\b", re.I)
POINTS = re.compile(r"assumptions\.md|the register", re.I)


def register_rows(with_section=False):
    """(line number, row text, is open) for every table row of the register (and its section, if asked)."""
    out, settled, section = [], False, ""
    for n, line in enumerate(open(REGISTER, encoding="utf-8").read().split("\n"), 1):
        if line.startswith("## "):
            section = line[3:]
        if line.startswith("## Settled"):
            settled = True
        if not line.startswith("| ") or line.startswith("|---") or line.startswith("| Assumed"):
            continue
        # (Two rows joined on one line by concurrent edits, "... | — || Next row ...", are taken as the two rows they
        # are, so that neither goes uncounted.)
        for part in re.split(r"\s\|\|\s", line):
            part = part if part.startswith("|") else "| " + part
            cols = [c.strip() for c in part.strip().strip("|").split(" | ")]
            out.append((n, part, row_is_open(cols, part, settled), section) if with_section else
                       (n, part, row_is_open(cols, part, settled)))
    return out


# What a Settled row's last column says is still to do: "to settle:" with anything but nothing or a pointer to
# another open row, "left:" with anything but nothing, or a value needing the original running. Only the row's current
# statement is read: its history ("Earlier: ...", "history: ...") keeps the to-settle lines of builds since redone.
SETTLED_LEFT = re.compile(r"\bto settle:(?!\s*(?:nothing|none\b|the\b[^;|]*open row))|\bleft:(?!\s*nothing)|"
                          r"\bneeds? the original running\b", re.I)


def row_is_open(cols, line, settled):
    """A row is open when, before "## Settled", its last column says how to settle it (not empty or a dash), or the
    column is a dash but the row still calls a thing a guess, unread, unbuilt or not followed; and, under "## Settled",
    when its current statement still names something to settle."""
    if len(cols) < 2:
        return False
    if not settled:
        return cols[-1] not in DONE or bool(MARK.search(line))
    current = re.split(r"\b(?:Earlier|history)\b", cols[-1])[0]
    current = re.sub(r"\bnothing[^:;|]{0,40}\bleft:", "", current, flags=re.I)
    return bool(SETTLED_LEFT.search(current))


def titles_of(row):
    m = TAG.search(row.split(" | ")[0])
    if not m:
        return None
    words = [w.strip() for w in m.group(1).split(",") if w.strip()]
    if "all" in words:
        return set(TITLES)
    if "none" in words:
        return set()
    got = set()
    for w in words:
        r = re.fullmatch(r"(\d+)-(\d+)", w)
        if r:
            got.update(str(i) for i in range(int(r.group(1)), int(r.group(2)) + 1))
        else:
            got.add(w)
    return got


# Where a row names no game, the section it stands in says which games it is about.
SECTION_GAMES = {
    "Scene changes (engine 17+)": ["17", "18"],
    "Engine 32": ["32"], "Engine 02": ["2"], "Engine 01": ["1"], "Engine 03": ["3", "4", "5"],
    "Engine 06": ["6", "7", "8", "9"], "The Lua games": ["22", "23", "24", "25", "01R", "D01"],
    "The games after Curse of Blackmoor": ["12", "13", "14", "15", "16", "17", "18"],
    "The earliest form of the engine": ["V01"],
}


def guess_titles(row, section=""):
    """A first tagging of a row from what it names (games, engines, ranges); else its section's games; else all."""
    text = row
    got = set()
    for g, names in GAME_NAMES.items():
        if any(n.lower() in text.lower() for n in names):
            got.add(g)
    for m in re.finditer(r"\b(?:game|games|title|Nancy)\s+(\d{1,2}|01R)\b", text, re.I):
        got.add(m.group(1))
    for m in re.finditer(r"\b(?:engine|engines|version|versions)\s+(\d{1,2}|D0[12])\b", text, re.I):
        got.update(ENGINE_GAMES.get(m.group(1), [m.group(1)]))
    for m in re.finditer(r"\b(?:games|engines|versions)\s+(\d{1,2})\s+(?:to|and|-|–)\s+(\d{1,2})\b", text, re.I):
        for i in range(int(m.group(1)), int(m.group(2)) + 1):
            got.update(ENGINE_GAMES.get(str(i), [str(i)]))
    for m in re.finditer(r"\b(?:engine|version)\s+(\d{1,2})\s*(?:\+|on\b|onward)|\bfrom (?:engine|version) (\d{1,2}) on\b", text, re.I):
        start = int(m.group(1) or m.group(2))
        for e, games in ENGINE_GAMES.items():
            if e.isdigit() and int(e) >= start:
                got.update(games)
    for name, games in ENGINE_NAMES.items():
        if re.search(r"\b%s engine\b" % name, text):
            got.update(games)
    if "Lua" in text or "scripted engine" in text or "prelude" in text:
        got.update(ENGINE_GAMES["22"] + ENGINE_GAMES["D01"])
    got = {g for g in got if g in TITLES}
    if not got:
        for key, games in SECTION_GAMES.items():
            if section.startswith(key):
                got = set(games)
    return got or set(TITLES)


def tag_rows():
    lines = open(REGISTER, encoding="utf-8").read().split("\n")
    count = 0
    for n, line, is_open, section in register_rows(True):
        if not is_open or TAG.search(line.split(" | ")[0]):
            continue
        games = guess_titles(line, section)
        tag = "all" if games == set(TITLES) else ", ".join(sorted(games, key=lambda t: (len(t), t)))
        first, rest = line.split(" | ", 1)
        lines[n - 1] = first + " {titles: " + tag + "} | " + rest
        count += 1
    open(REGISTER, "w", encoding="utf-8", newline="\n").write("\n".join(lines))
    print("tagged", count, "open rows (a first tagging from what each names; check them as they are worked)")


STOP = set("""the and for that this with from not are was were but its it's has have had when where which what then than
into onto each only also any all one two its their there here does did done how who whom whose why been being more most
other others some such same very just over under after before while until upon about again still once both either
neither nor so too can could would should will shall may might must see docs assumptions register row rows guess
guessed guesses guessing read unread confirmed built followed taken assumed game games engine engines title titles
program programs original value values code comment number numbers like them they these those our your her his""".split())
WORD = re.compile(r"[A-Za-z_][A-Za-z0-9_]*(?:::[A-Za-z_][A-Za-z0-9_]*)*|\d+")


def words_of(text):
    out = set()
    for w in WORD.findall(text):
        for part in [w] + (w.split("::") if "::" in w else []):
            p = part.lower()
            if p in STOP or (len(p) < 4 and not p.isdigit()):
                continue
            out.add(p[:-1] if len(p) > 4 and p.endswith("s") and not p.endswith("ss") else p)
    return out


_row_index = None


def row_index():
    """(line, row, is open, words) for every register row, and each word's weight (rarer words weigh more)."""
    global _row_index
    if _row_index is None:
        # (A row is known by what it says is assumed, its first column, and by the names it gives in backquotes; its
        # other columns, long readings in the Settled rows, would make every Settled row seem to match.)
        rows = [(n, line, is_open, words_of(line.strip().strip("|").split(" | ")[0] + " " +
                                            " ".join(re.findall(r"`([^`]+)`", line))))
                for n, line, is_open in register_rows()]
        settled_at = next((n for n, l in enumerate(open(REGISTER, encoding="utf-8").read().split("\n"), 1)
                           if l.startswith("## Settled")), 10 ** 9)
        rows = [(n, line, is_open, n > settled_at, w) for n, line, is_open, w in rows]
        df = {}
        for r in rows:
            for w in r[4]:
                df[w] = df.get(w, 0) + 1
        weight = {w: math.log(len(rows) / c) for w, c in df.items()}
        _row_index = (rows, weight)
    return _row_index


# A comment and a row are one item when they share words of at least MATCH_WEIGHT (each word weighing more the fewer
# rows hold it), and an open row stands for the comment when it shares at least MATCH_NEAR of what the best-matching
# row shares (set from a sweep over the C++ comments).
MATCH_WEIGHT = 8.0
MATCH_NEAR = 0.6
SENTENCE = re.compile(r"(?<=[.;!?])\)*\s+(?=[(A-Z`\"'])")


def pointer_contexts(text):
    """For every pointer to the register in a comment: the words it stands for (its sentence and the one before, the
    pointer's own words taken out), and whether those words mark a guess or an unread value."""
    sentences = SENTENCE.split(text)
    out = []
    drop = re.compile(r"\(?\s*see (?:docs/)?assumptions\.md\s*\)?|\(?\s*see the register\s*\)?", re.I)
    for i, s in enumerate(sentences):
        if POINTS.search(s):
            # (The sentence before is taken in only when the pointer's own says too little to name its subject.)
            own = drop.sub(" ", s)
            ctx = own if len(words_of(own)) >= 5 else drop.sub(" ", " ".join(sentences[max(0, i - 1):i + 1]))
            out.append((ctx, bool(MARK.search(ctx))))
    return out


def row_matches(text, filename=""):
    """The register rows a comment's words match, best first: (weight shared, line, is open, in Settled, row)."""
    rows, weight = row_index()
    mine = words_of(text)
    out = []
    for n, line, is_open, is_settled, w in rows:
        score = sum(weight.get(x, 0) for x in mine & w)
        if filename and filename.lower() in line.lower():
            score += 2.0
        out.append((score, n, is_open, is_settled, line))
    out.sort(key=lambda r: -r[0])
    return out


def pointer_problem(ctx, filename, title=None):
    """Why a pointer whose words mark a guess or an unread value does not stand: no row whose words match, or only a
    Settled or closed one (the comment then still calls a read value a guess), or only open rows of other titles; None
    when an open row that touches `title` matches: its {titles: } tag names the title, or it has no tag, or it is
    {titles: none} (a row about this project's own design, which a game's support does not wait on)."""
    hits = row_matches(ctx, filename)
    if not hits or hits[0][0] < MATCH_WEIGHT:
        return "[no matching row]"
    best = hits[0][0]
    near = [h for h in hits if h[2] and h[0] >= MATCH_WEIGHT and h[0] >= MATCH_NEAR * best]
    if any(title is None or titles_of(h[4]) is None or not titles_of(h[4]) or title in titles_of(h[4]) for h in near):
        return None
    if near:
        return "[open row %d is not for this title, still called a guess]" % near[0][1]
    return "[Settled row %d, still called a guess]" % hits[0][1]


def code_files(title):
    # (The shared code serves every title: the src folder's own files and its base, archive, media, input, game and
    # testaids folders. The Lua games run the lua folder's code and the preludes, games 26 to 32 framework.lua
    # besides; the chunk games the chunk folder's, with its engine, records and puzzles folders.)
    def src(*parts):
        return glob.glob(os.path.join(EMU, "core", "src", *parts), recursive=True)
    files = src("*.cpp") + src("*.h") + src("*.c")
    for shared in ("base", "archive", "media", "input", "game", "testaids"):
        files += src(shared, "*.cpp") + src(shared, "*.h") + src(shared, "*.c")
    if title in LUA_TITLES:
        files += src("lua", "*.cpp") + src("lua", "*.h") + src("lua", "*.c") + src("lua", "prelude", "*.lua")
        if title in ENGINE_GAMES["26"] + ENGINE_GAMES["31"] + ENGINE_GAMES["32"]:
            files += src("lua", "framework", "*.lua")
    else:
        files += src("chunk", "**", "*.cpp") + src("chunk", "**", "*.h")
    return files


def cited_name(path):
    """The name the register cites a file by: a part of the prelude by its whole file's name (prelude.lua,
    framework.lua), any other file by its own."""
    folder = os.path.basename(os.path.dirname(path))
    if path.endswith(".lua") and folder in ("prelude", "framework"):
        return folder + ".lua"
    return os.path.basename(path)


def code_marks(title, full=True):
    out = []
    for path in code_files(title):
        for where, text, ctx in file_marks(path):
            if ctx is None:
                out.append(where + text)
                continue
            # (A comment is about the games it names, or every game if it names none; it counts against no other.)
            if title not in guess_titles(ctx):
                continue
            if not full:
                out.append(where + ctx.strip()[:140])
                continue
            problem = pointer_problem(ctx, cited_name(path), title)
            # (A comment with no pointer stands when any row holds it, a Settled one too: before the pointers were
            # taken out of the published code, only a pointer's own sentence was judged.)
            if text == "unpointed" and problem and problem.startswith("[Settled row"):
                problem = None
            if problem:
                out.append(where + problem + " " + ctx.strip()[:140])
    return out


_marks_cache = {}


def file_marks(path):
    """The marked comments of a file, each (where, its text, None) or, for a pointer to the register, (where, None,
    the pointer's words), which code_marks judges for each title. Each file is scanned once a run, however many titles
    are asked."""
    if path in _marks_cache:
        return _marks_cache[path]
    out = []
    lua = path.endswith(".lua")

    def judge(comment):
        # (Each line's comment marker is taken off before the lines are joined, so that words broken over two lines,
        # "a" / "guess", are found.)
        text = " ".join(re.sub(r"^.*?(?:--|//)\s?", "", l, count=1) if (lua and l.strip().startswith("--")) or
                        (not lua and "//" in l) else l for _, l in comment)
        if not MARK.search(text):
            return
        where = "%s:%d: " % (os.path.relpath(path, ROOT), comment[0][0])
        if not POINTS.search(text):
            # (Published comments carry no pointer: each sentence that marks a guess or an unread value stands for
            # the row its words match, judged as a pointer's would be.)
            sentences = SENTENCE.split(text)
            for i, s in enumerate(sentences):
                if MARK.search(s):
                    ctx = s if len(words_of(s)) >= 5 else " ".join(sentences[max(0, i - 1):i + 1])
                    out.append((where, "unpointed", ctx))
            return
        # (A pointer stands only for the row its words match, and only an open row of the title lets the guess stand.)
        for ctx, marked in pointer_contexts(text):
            if marked:
                out.append((where, None, ctx))

    comment = []
    for n, line in enumerate(open(path, encoding="utf-8", errors="replace"), 1):
        stripped = line.strip()
        is_comment = stripped.startswith("--") if lua else (stripped.startswith("//") or "// " in line)
        # (A C++ comment after code on its line is that line's own, not joined to its neighbors'.)
        trailing = not lua and is_comment and not stripped.startswith("//")
        if is_comment and not trailing:
            comment.append((n, line.rstrip()))
            continue
        if comment:
            judge(comment)
            comment = []
        if trailing:
            judge([(n, line.rstrip())])
    if comment:
        judge(comment)
    _marks_cache[path] = out
    return out


def worklist(title):
    out = []
    for path in glob.glob(os.path.join(workspace.DATA, "keep", "*", "nominal*-worklist.md")):
        name = os.path.basename(path)[len("nominal"):-len("-worklist.md")]
        if name.lower() not in (title.lower(), title.lower().lstrip("0")):
            continue
        for n, line in enumerate(open(path, encoding="utf-8"), 1):
            if re.match(r"\s*- \[( |~)\]", line):
                out.append("%s:%d: %s" % (os.path.relpath(path, ROOT), n, line.strip()[:160]))
    return out


_engine_hash = None


def smoke(title):
    """The smoke floor's open items for the title, from its result file (see item 4 of the rule above)."""
    global _engine_hash
    path = os.path.join(workspace.DATA, "keep", "smoke", title + ".json")
    if not os.path.exists(path):
        return ["result: none (run python tools/smoke_floor.py %s)" % title]
    try:
        result = json.load(open(path, encoding="utf-8"))
    except ValueError as ex:
        return ["result: unreadable (%s)" % ex]
    out = []
    if _engine_hash is None:
        import smoke_floor
        _engine_hash = smoke_floor.engine_hash()
    if result.get("engine_hash") != _engine_hash:
        out.append("result: made on other engine code (%s, %s; now %s): run the floor again" % (
            result.get("engine_hash"), result.get("made"), _engine_hash))
    for item, r in result.get("items", {}).items():
        if r.get("status") not in ("pass", "n/a"):
            out.append("%s: %s, %s" % (item, r.get("status"), str(r.get("why", ""))[:160]))
    return out


def open_items(title, full=True):
    if not full:
        return [], code_marks(title, False), [], smoke(title)
    rows = []
    for n, line, is_open in register_rows():
        if not is_open:
            continue
        t = titles_of(line)
        if t is None or title in t:
            rows.append("%s:%d: %s" % (os.path.basename(REGISTER), n, line[:160]))
    return rows, code_marks(title), worklist(title), smoke(title)


def main():
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    except Exception:
        pass
    args = sys.argv[1:]
    full = take_register(args)
    if not args:
        print(__doc__)
        return 2
    if args == ["--tag"]:
        if not full:
            print("--tag needs a register (--register FILE, or one configured)")
            return 2
        tag_rows()
        return 0
    titles = TITLES if args == ["--all"] else args
    failed = False
    if not full:
        print("public mode (no register): code marks and smoke results only")
    for title in titles:
        rows, marks, items, smokes = open_items(title, full)
        total = len(rows) + len(marks) + len(items) + len(smokes)
        failed = failed or total > 0
        if args == ["--all"]:
            if full:
                print("%-4s %4d open rows  %4d code marks  %3d work items  %2d smoke  %s" % (
                    title, len(rows), len(marks), len(items), len(smokes), "NOMINAL" if total == 0 else ""))
            else:
                print("%-4s %4d code marks  %2d smoke  %s" % (title, len(marks), len(smokes),
                                                           "NOMINAL" if total == 0 else ""))
            continue
        print("== %s: %s" % (title, "NOMINAL (nothing open)" if total == 0 else "%d open" % total))
        for group, label in ((rows, "register"), (marks, "code"), (items, "work list"), (smokes, "smoke")):
            for line in group:
                print("  [%s] %s" % (label, line))
    return 1 if failed else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (BrokenPipeError, OSError):
        sys.exit(1)
