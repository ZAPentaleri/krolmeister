"""Part of the Krolmeister Project (2019-2026).

A NEO game's lines and its languages (docs/spec/neo-package-format.md, "Languages and voices").

    python tools/neo_lines.py catalog GAME [--out FILE]
        every line the game's scripts and manifest hold (a text with letters that is not an id, a path or a color),
        each with its id (the one the engine makes from its text), where it is and who says it where that is plain,
        as JSON
    python tools/neo_lines.py update GAME LANGUAGE [--file PATH] [--prune]
        the language's table (languages/LANGUAGE.json unless said) brought up to date with the catalog: an entry for
        each line it lacks (its source, an empty text), its entries told apart as missing, out of date (the source
        changed since) or no longer used (with --prune, those are dropped); the table's own words are kept
    python tools/neo_lines.py fill GAME LANGUAGE ANSWERS [--file PATH]
        translations taken into the table from ANSWERS: lines "N|text", N a line's number in the sheet that
        "sheet" writes
    python tools/neo_lines.py sheet GAME LANGUAGE [--out FILE]
        the lines still to translate, numbered, one a line, as "N|id|who|source", for a translator
    python tools/neo_lines.py check GAME --krolneo EXE --fonts FOLDER [--runtime FOLDERS] [--out DIR]
        for each language of the game after the first: its table against the catalog (nothing missing, nothing out
        of date), each of the game's tests/*.txt played in it (as in the first language, and no text the first
        language's play shows left untranslated), and no character its typefaces cannot draw. Exit code 0 when all
        hold, 1 when one does not, 2 for a fault.

A line's id, when the game gives it none, is "x" and eight hexadecimal digits of the FNV-1a hash of its text's bytes
(UTF-8), as the engine's host.text_id makes it.
"""
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def text_id(text):
    h = 2166136261
    for b in text.encode("utf-8"):
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return "x%08x" % h


LUA_ESCAPES = {"n": "\n", "t": "\t", "r": "\r", "a": "\a", "b": "\b", "f": "\f", "v": "\v", "\\": "\\", '"': '"', "'": "'", "\n": "\n"}


def lua_strings(src):
    """Every string literal of a Lua source: (offset, end, value), escapes read as Lua 5.1 reads them."""
    i, n, out = 0, len(src), []
    while i < n:
        c = src[i]
        if src.startswith("--", i):
            m = re.match(r"--\[(=*)\[", src[i:])
            if m:
                close = "]" + m.group(1) + "]"
                j = src.find(close, i)
                i = n if j < 0 else j + len(close)
            else:
                j = src.find("\n", i)
                i = n if j < 0 else j
            continue
        if c in "\"'":
            j, buf = i + 1, []
            while j < n and src[j] != c:
                if src[j] == "\\" and j + 1 < n:
                    e = src[j + 1]
                    if e.isdigit():
                        k = j + 1
                        while k < n and k < j + 4 and src[k].isdigit():
                            k += 1
                        buf.append(chr(int(src[j + 1:k])))
                        j = k
                        continue
                    buf.append(LUA_ESCAPES.get(e, e))
                    j += 2
                else:
                    buf.append(src[j])
                    j += 1
            value = "".join(buf)
            # (Bytes written as \ddd make a UTF-8 text of their own.)
            try:
                value = value.encode("latin-1").decode("utf-8") if any(ord(ch) < 256 and ord(ch) > 127 for ch in value) and all(ord(ch) < 256 for ch in value) else value
            except UnicodeError:
                pass
            out.append((i, j + 1, value))
            i = j + 1
            continue
        m = re.match(r"\[(=*)\[", src[i:])
        if m:
            close = "]" + m.group(1) + "]"
            j = src.find(close, i)
            body = src[i + len(m.group(0)):j if j >= 0 else n]
            if body.startswith("\n"):
                body = body[1:]
            out.append((i, n if j < 0 else j + len(close), body))
            i = n if j < 0 else j + len(close)
            continue
        i += 1
    return out


ID_LIKE = re.compile(r"^[a-z0-9_.:/\-#@%*+=<>]+$")
PATH_LIKE = re.compile(r"\.(png|wav|ogg|lua|json|ttf|otf|txt)$", re.I)
COLOR_LIKE = re.compile(r"^#[0-9a-fA-F]{3,8}$")


def is_line(s):
    """Whether a text reads as words shown to the player, not an id, a path, a color or a pattern."""
    t = s.strip()
    if not re.search(r"[^\W\d_]", t):
        return False
    if COLOR_LIKE.match(t) or PATH_LIKE.search(t) or ID_LIKE.match(t):
        return False
    if " " not in t and re.match(r"^[A-Za-z0-9_]+$", t) and not t[0].isupper():
        return False
    if re.match(r"^[A-Za-z_][A-Za-z0-9_]*(\.[A-Za-z_][A-Za-z0-9_]*)+$", t):
        return False
    if " " not in t and re.search(r"%[-0-9.]*[A-Za-z]", t):
        return False
    return True


SPEAKER = re.compile(r"""(?:\{\s*|neo\.say\(\s*)["']([a-z_][a-z0-9_]*)["']\s*,\s*$""")
MANIFEST_SKIP = {"id", "format", "engine", "start", "main", "icon", "picture", "pictures", "music", "sound", "take_sound", "color",
                 "timbre", "hint_voice", "default", "menu", "kind", "file", "scheme", "font", "font_bold", "fonts", "voices", "filter",
                 "photo", "graybox", "version", "store", "app", "languages", "recordings", "theme", "sprites", "upgrades",
                 "periods", "maker", "year", "seed", "screen", "scene", "clock_format"}


def manifest_lines(manifest):
    out = []

    def walk(v, path, key):
        if isinstance(v, dict):
            for k, x in v.items():
                if k in MANIFEST_SKIP:
                    continue
                walk(x, path + "." + k, k)
        elif isinstance(v, list):
            for i, x in enumerate(v):
                walk(x, path + "[%d]" % i, key)
        elif isinstance(v, str) and is_line(v):
            out.append((path.lstrip("."), v))

    walk(manifest, "", "")
    periods = (manifest.get("clock") or {}).get("periods") if isinstance(manifest.get("clock"), dict) else None
    return out


def game_files(game):
    for root, dirs, files in os.walk(game):
        dirs[:] = [d for d in dirs if d not in ("tests", "build", "__pycache__", "authoring", "languages", "voices") and not d.startswith(".")]
        for f in sorted(files):
            if f.endswith(".lua"):
                yield os.path.join(root, f)


def catalog(game):
    """[{id, text, where, who}] in the order met: the manifest's, then each script's."""
    lines, seen = [], {}

    by_text = {}

    def add(text, where, who=None, lid=None):
        lid = lid or by_text.get(text) or text_id(text)
        if lid in seen:
            seen[lid]["also"] = seen[lid].get("also", 0) + 1
            if who and not seen[lid].get("who"):
                seen[lid]["who"] = who
            return
        e = {"id": lid, "text": text, "where": where}
        if who:
            e["who"] = who
        seen[lid] = e
        lines.append(e)

    with open(os.path.join(game, "manifest.json"), encoding="utf-8") as f:
        manifest = json.load(f)
    speakers = {"player", "narrator"} | set((manifest.get("voices") or {}).keys()) | set((manifest.get("characters") or {}).keys())
    for path in game_files(game):
        speakers |= set(re.findall(r"""neo\.character\(?\s*["']([A-Za-z0-9_]+)["']""", open(path, encoding="utf-8").read()))
    # (The lines neo.lines gives ids: each "id = text" in its table; such a text is known by that id wherever it is
    # said.)
    def given_ids(src):
        given = {}
        for m in re.finditer(r"neo\.lines\s*\(?\s*\{", src):
            depth, k = 1, m.end()
            while k < len(src) and depth:
                depth += {"{": 1, "}": -1}.get(src[k], 0)
                k += 1
            for at, end, text in lua_strings(src[m.end():k]):
                key = re.search(r"([A-Za-z_][A-Za-z0-9_]*)\s*=\s*$", src[m.end():m.end() + at])
                if key:
                    given[m.end() + at] = key.group(1)
                    by_text.setdefault(text, key.group(1))
        return given

    for path in game_files(game):
        given_ids(open(path, encoding="utf-8").read())
    for path, text in manifest_lines(manifest):
        add(text, "manifest.json " + path)
    for path in game_files(game):
        src = open(path, encoding="utf-8").read()
        rel = os.path.relpath(path, game).replace("\\", "/")
        given = given_ids(src)
        for at, end, text in lua_strings(src):
            asked = re.search(r"neo\.text\(\s*$", src[max(0, at - 40):at]) is not None
            # (A line's own id: neo.lines's key, or "id = ..." just after it, in its table or its options.)
            own = given.get(at)
            if not own:
                m = re.match(r"""\s*,\s*(?:\{\s*)?id\s*=\s*["']([^"']+)["']""", src[end:end + 80])
                own = m.group(1) if m else None
            if not asked and not own and not is_line(text):
                continue
            line_no = src.count("\n", 0, at) + 1
            start = src.rfind("\n", 0, at) + 1
            m = SPEAKER.search(src[start:at])
            add(text, "%s:%d" % (rel, line_no), m.group(1) if m and m.group(1) in speakers else None, own)
    return manifest, lines


def table_path(game, manifest, lang, given=None):
    if given:
        return given
    spec = manifest.get("languages")
    lst = spec.get("list") if isinstance(spec, dict) else spec
    for e in lst or []:
        if isinstance(e, dict) and e.get("id") == lang and e.get("file"):
            return os.path.join(game, e["file"])
    return os.path.join(game, "languages", lang + ".json")


def read_table(path):
    if not os.path.isfile(path):
        return {}
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def write_table(path, t):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(t, f, ensure_ascii=False, indent=1)
        f.write("\n")


def entry_text(e):
    if isinstance(e, str):
        return e
    if isinstance(e, dict):
        return e.get("text") or ""
    return ""


def status(lines, table):
    """{id: "missing" | "stale" | "done"} for the catalog, and the table's ids no longer used."""
    have = table.get("lines") or {}
    out = {}
    for e in lines:
        x = have.get(e["id"])
        if not entry_text(x):
            out[e["id"]] = "missing"
        elif isinstance(x, dict) and x.get("source") not in (None, e["text"]):
            out[e["id"]] = "stale"
        else:
            out[e["id"]] = "done"
    used = {e["id"] for e in lines}
    # (Words a script passes to neo.text by a name, not as they are, are kept: "by_script".)
    return out, sorted(k for k in have if k not in used and not (isinstance(have[k], dict) and have[k].get("by_script")))


def cmd_update(game, lang, given, prune=False):
    manifest, lines = catalog(game)
    path = table_path(game, manifest, lang, given)
    t = read_table(path)
    t.setdefault("language", lang)
    have = t.setdefault("lines", {})
    for e in lines:
        x = have.get(e["id"])
        if x is None:
            x = {"source": e["text"], "text": ""}
            if e.get("who"):
                x["who"] = e["who"]
            x["where"] = e["where"]
            have[e["id"]] = x
        elif isinstance(x, dict):
            x.setdefault("source", e["text"])
            x["where"] = e["where"]
            if e.get("who"):
                x["who"] = e["who"]
            else:
                x.pop("who", None)
    t["lines"] = {e["id"]: have[e["id"]] for e in lines}
    if not prune:
        t["lines"].update({k: v for k, v in have.items() if k not in t["lines"]})
    else:
        t["lines"].update({k: v for k, v in have.items() if k not in t["lines"] and isinstance(v, dict) and v.get("by_script")})
    write_table(path, t)
    st, unused = status(lines, t)
    counts = {k: list(st.values()).count(k) for k in ("done", "missing", "stale")}
    print("%s: %d lines, %d translated, %d missing, %d out of date, %d no longer used" %
          (os.path.relpath(path), len(lines), counts["done"], counts["missing"], counts["stale"], len(unused)))
    return 0


def sheet_rows(game, lang, given):
    manifest, lines = catalog(game)
    path = table_path(game, manifest, lang, given)
    st, _ = status(lines, read_table(path))
    return path, [e for e in lines if st[e["id"]] != "done"]


def cmd_sheet(game, lang, given, out):
    path, rows = sheet_rows(game, lang, given)
    text = "".join("%d|%s|%s|%s\n" % (i + 1, e["id"], e.get("who", ""), e["text"].replace("\n", "\\n")) for i, e in enumerate(rows))
    if out:
        open(out, "w", encoding="utf-8", newline="\n").write(text)
        print("%d lines to translate written to %s" % (len(rows), out))
    else:
        sys.stdout.write(text)
    return 0


def cmd_fill(game, lang, answers, given):
    path, rows = sheet_rows(game, lang, given)
    t = read_table(path)
    have = t.setdefault("lines", {})
    n = 0
    for raw in open(answers, encoding="utf-8").read().splitlines():
        if not raw.strip() or "|" not in raw:
            continue
        num, text = raw.split("|", 1)
        num = num.strip()
        if num.startswith("="):
            source = num[1:].replace("\\n", "\n")
            have[text_id(source)] = {"source": source, "text": text.replace("\\n", "\n"), "by_script": True}
            n += 1
            continue
        if not num.isdigit() or not (1 <= int(num) <= len(rows)):
            print("no line %s in the sheet" % num)
            return 1
        e = rows[int(num) - 1]
        x = have.get(e["id"])
        if not isinstance(x, dict):
            x = {"source": e["text"]}
        x["text"] = text.replace("\\n", "\n")
        x["source"] = e["text"]
        have[e["id"]] = x
        n += 1
    write_table(path, t)
    print("%d translations taken into %s" % (n, os.path.relpath(path)))
    return 0


def run_game(exe, game, script, fonts, runtime, language, out, name, extra_lines, drop_said=False):
    os.makedirs(out, exist_ok=True)
    body = open(script, encoding="utf-8").read().rstrip("\n").split("\n")
    if drop_said:
        # (Checks of what was said are in the first language's words.)
        body = ["# " + l if re.match(r"\s*expect\s+said\s", l) else l for l in body]
    body = "\n".join(body) + "\n" + "".join(l + "\n" for l in extra_lines)
    tmp = os.path.join(out, name + ".txt")
    open(tmp, "w", encoding="utf-8", newline="\n").write(body)
    cmd = [exe, game, "--script", tmp, "--fonts", fonts, "--saves", os.path.join(out, "saves-" + name), "--shots", out, "--language", language]
    if runtime:
        cmd += ["--runtime", runtime]
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    log = p.stdout.decode("utf-8", "replace")
    open(os.path.join(out, name + ".log"), "w", encoding="utf-8", newline="\n").write(log)
    return p.returncode, log


def answer_block(log, word):
    """The lines krolneo printed for "test language WORD"."""
    marker = "test language " + word
    at = log.rfind(marker)
    if at < 0:
        return []
    rest = log[at:].split("\n")[1:]
    out = []
    for l in rest:
        if l.startswith("  test: ") or l.startswith("test: "):
            l = l.split("test: ", 1)[1]
        elif l.startswith("> ") or l.startswith("all checks") or l.startswith("FAIL") or l.startswith("  | "):
            break
        out.append(l)
    return out


def cmd_check(game, exe, fonts, runtime, out):
    manifest, lines = catalog(game)
    spec = manifest.get("languages")
    lst = spec.get("list") if isinstance(spec, dict) else spec
    ids = [e if isinstance(e, str) else e.get("id") for e in (lst or [])]
    if len(ids) < 2:
        print("%s has one language: nothing to check" % game)
        return 0
    out = out or os.path.join(game, "build", "languages")
    tests = sorted(f for f in os.listdir(os.path.join(game, "tests")) if f.endswith(".txt")) if os.path.isdir(os.path.join(game, "tests")) else []
    troubles = []
    shown_first = {}
    for t in tests:
        code, log = run_game(exe, game, os.path.join(game, "tests", t), fonts, runtime, ids[0], out, ids[0] + "-" + t[:-4], ["test language shown"])
        if code != 0:
            troubles.append("%s fails in %s (exit %d)" % (t, ids[0], code))
        shown_first[t] = set(answer_block(log, "shown"))
    for lang in ids[1:]:
        path = table_path(game, manifest, lang)
        st, unused = status(lines, read_table(path))
        missing = [e for e in lines if st[e["id"]] == "missing"]
        stale = [e for e in lines if st[e["id"]] == "stale"]
        for e in missing[:20]:
            troubles.append("%s: no translation for %s (%s): %s" % (lang, e["id"], e["where"], e["text"][:60]))
        if len(missing) > 20:
            troubles.append("%s: %d more lines not translated" % (lang, len(missing) - 20))
        for e in stale[:20]:
            troubles.append("%s: out of date since its source changed: %s (%s)" % (lang, e["id"], e["where"]))
        for t in tests:
            code, log = run_game(exe, game, os.path.join(game, "tests", t), fonts, runtime, lang, out, lang + "-" + t[:-4],
                                 ["test language untranslated", "test language glyphs"], drop_said=True)
            if code != 0:
                troubles.append("%s fails in %s (exit %d): %s" % (t, lang, code, os.path.join(out, lang + "-" + t[:-4] + ".log")))
                continue
            left = [s for s in answer_block(log, "untranslated") if s in shown_first[t] and re.search(r"[^\W\d_]{2,}", s)]
            for s in left[:20]:
                troubles.append("%s, %s: shown untranslated: %s" % (lang, t, s[:80]))
            glyphs = answer_block(log, "glyphs")
            if glyphs and glyphs[0].strip() not in ("", "0"):
                troubles.append("%s: %s characters no typeface can draw" % (lang, glyphs[0].strip()))
        print("%s: %d lines, %d missing, %d out of date, %d no longer used; %d tests played" %
              (lang, len(lines), len(missing), len(stale), len(unused), len(tests)))
    for t in troubles:
        print("TROUBLE " + t)
    print("languages: %s" % ("PASS" if not troubles else "FAIL"))
    return 0 if not troubles else 1


def main(argv):
    args = argv[1:]

    def opt(name, default=None):
        if name in args:
            i = args.index(name)
            v = args[i + 1]
            del args[i:i + 2]
            return v
        return default

    prune = "--prune" in args
    if prune:
        args.remove("--prune")
    out = opt("--out")
    given = opt("--file")
    exe = opt("--krolneo")
    fonts = opt("--fonts")
    runtime = opt("--runtime")
    if not args:
        print(__doc__)
        return 2
    cmd = args[0]
    try:
        if cmd == "catalog" and len(args) == 2:
            _, lines = catalog(args[1])
            text = json.dumps(lines, ensure_ascii=False, indent=1) + "\n"
            if out:
                open(out, "w", encoding="utf-8", newline="\n").write(text)
                print("%d lines written to %s" % (len(lines), out))
            else:
                sys.stdout.write(text)
            return 0
        if cmd == "update" and len(args) == 3:
            return cmd_update(args[1], args[2], given, prune)
        if cmd == "sheet" and len(args) == 3:
            return cmd_sheet(args[1], args[2], given, out)
        if cmd == "fill" and len(args) == 4:
            return cmd_fill(args[1], args[2], args[3], given)
        if cmd == "check" and len(args) == 2 and exe and fonts:
            return cmd_check(args[1], exe, fonts, runtime, out)
    except (OSError, ValueError) as e:
        print("fault: %s" % e)
        return 2
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
