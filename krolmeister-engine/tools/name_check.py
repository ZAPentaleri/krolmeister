# Part of the Krolmeister Project (2019-2026).
"""The name cross-reference check of a title: every name its data refers to that nothing declares or holds. It plays
nothing and runs no engine code but the chunk engines' record readers.

    python tools/name_check.py OUT_FOLDER TITLE [TITLE ...] [--tools DIST]
    python tools/name_check.py OUT_FOLDER --all [--tools DIST]

For each title (canonical id as in certify.py: 1 to 32, 01R, D01, D02, V01) the package in the packages folder
(tools/workspace.py) is read, and OUT_FOLDER/<title>.txt written (a summary per title is printed):

  - Lua engines: every compiled script of the package is read (Lua 5.1 bytecode, no code run; the documentation
    scripts, whose names end "_DOC", left out), and listed are
      * names read or set by a constant in a table of declared names (`Flags`, `VarTable`, `StrTable`, the brain's
        `Brain`, the texts by name `Autotext`) that its "<table>Init:Create" lists do not declare, matched as the
        title's features have the engine match them (prelude/12_flags_numbers_texts.lua): exactly, or without
        regard to capitals. A name that matches a declared one only when capitals are ignored is listed apart
        ("CASE") where the title matches exactly; with no names declared, names read that no script sets;
      * names a script passes where a game's pictures, films, sounds and scripts are named (a call's argument, or a
        field's value, that names one of the package's entries most of the time, and is shaped as those do) that
        the package does not hold;
      * global names read, methods called and fields read from the engine's own globals that no script of the game
        defines or names, and no part of the engine's Lua (core/src/lua: the prelude, and the framework where the
        title has it, each definition only where the title has the features its block asks for) or Lua library
        defines: what the engine may lack;
  - chunk engines: every scene a record changes to (krolrun's "facts", through the engine's own readers) that the
    package holds no scene file for, and every name in a scene's chunks that looks like a file's and that names none
    of the package's entries (as krolrun's load check does).

Each listing gives where the name is used (script and function line, or scene and record). Whether a name listed is
reachable in play, or dead in the original as well, is for whoever reads the list: this check only finds them.
--tools names the folder of the built test tools (default build-dirs/windows/dist-tests at the top of the workspace),
used for the chunk engines' facts only.
"""

import bisect
import collections
import json
import mmap
import os
import re
import struct
import subprocess
import sys
import zipfile

import game_features

import workspace

EMU = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))  # (the engine's folder)
TOP = os.path.dirname(EMU)
LUA_SRC = os.path.join(EMU, "core", "src", "lua")
sys.path.insert(0, os.path.join(TOP, "krolmeister-extract", "src"))
from krolmeister_extract.cif import CifFile  # noqa: E402
from krolmeister_extract.ciftree import CifTree  # noqa: E402
from krolmeister_extract.iff import Form  # noqa: E402

LUA_ENGINES = {"christensen"}


# ── the package ───────────────────────────────────────────────────────────────

class Package:
    """A package's members read in place, and its archives' entries by name."""

    def __init__(self, path):
        self.file = open(path, "rb")
        self.map = mmap.mmap(self.file.fileno(), 0, access=mmap.ACCESS_READ)
        self.zip = zipfile.ZipFile(self.file)
        self.manifest = json.loads(self.zip.read("manifest.json"))
        self.members = {i.filename: i for i in self.zip.infolist()}

    def member(self, name):
        info = self.members[name]
        nl, el = struct.unpack_from("<HH", self.map, info.header_offset + 26)
        start = info.header_offset + 30 + nl + el
        return memoryview(self.map)[start:start + info.file_size]

    def entries(self):
        """(entry name, data) for every entry of the archives under ciftree/ and every loose CIF file there."""
        for name in sorted(self.members):
            low = name.lower()
            if not low.startswith("ciftree/"):
                continue
            ext = low.rsplit(".", 1)[-1]
            if ext in ("dat", "cal"):
                try:
                    tree = CifTree.parse(self.member(name))
                except ValueError:
                    continue
                for e in tree.entries:
                    yield e.name, e.data
            elif ext == "cif":
                try:
                    yield os.path.splitext(os.path.basename(name))[0], CifFile.parse(self.member(name)).data
                except ValueError:
                    continue

    def stems(self):
        """Every name the package's files go by, in lower case and without endings (sounds, films and the rest)."""
        out = set()
        for name in self.members:
            if name.endswith("/") or name == "manifest.json":
                continue
            out.add(os.path.splitext(os.path.basename(name))[0].lower())
        return out


def packages_by_title():
    out = {}
    for name in sorted(os.listdir(workspace.PACKAGES)):
        if not name.endswith(".krolpkg"):
            continue
        path = os.path.join(workspace.PACKAGES, name)
        with zipfile.ZipFile(path) as z:
            manifest = json.loads(z.read("manifest.json"))
        canonical = str(manifest["game"].get("canonical", "")).lstrip("0") or "0"
        if canonical[0].isalpha() or canonical.endswith("R"):
            canonical = str(manifest["game"]["canonical"])
        out[canonical] = (path, str((manifest.get("engine") or {}).get("name", "")))
    return out


# ── Lua 5.1 bytecode ──────────────────────────────────────────────────────────

class Proto:
    def __init__(self):
        self.line = 0
        self.code = []
        self.consts = []
        self.protos = []
        self.upvalues = []
        self.nups = 0


class Reader:
    def __init__(self, data):
        self.d = bytes(data)
        if self.d[:4] != b"\x1bLua" or self.d[4] != 0x51:
            raise ValueError("not Lua 5.1 bytecode")
        self.little = self.d[6] == 1
        self.int_size, self.size_t, self.ins_size, self.num_size, self.integral = self.d[7:12]
        self.p = 12
        e = "<" if self.little else ">"
        self.fmt_int = e + {4: "i", 8: "q"}[self.int_size]
        self.fmt_size = e + {4: "I", 8: "Q"}[self.size_t]
        self.fmt_ins = e + "I"
        self.fmt_num = e + ({8: "d", 4: "f"}[self.num_size] if not self.integral else {4: "i", 8: "q"}[self.num_size])

    def take(self, fmt, size):
        v = struct.unpack_from(fmt, self.d, self.p)[0]
        self.p += size
        return v

    def integer(self):
        return self.take(self.fmt_int, self.int_size)

    def string(self):
        n = self.take(self.fmt_size, self.size_t)
        if n == 0:
            return None
        s = self.d[self.p:self.p + n - 1]
        self.p += n
        return s.decode("latin-1")

    def function(self):
        f = Proto()
        self.string()
        f.line = self.integer()
        self.integer()
        f.nups = self.d[self.p]
        self.p += 4  # (upvalues, parameters, vararg, stack size)
        n = self.integer()
        f.code = list(struct.unpack_from(self.fmt_ins[0] + "%dI" % n, self.d, self.p))
        self.p += 4 * n
        for _ in range(self.integer()):
            t = self.d[self.p]
            self.p += 1
            if t == 0:
                f.consts.append(None)
            elif t == 1:
                f.consts.append(bool(self.d[self.p]))
                self.p += 1
            elif t == 3:
                f.consts.append(self.take(self.fmt_num, self.num_size))
            elif t == 4:
                f.consts.append(self.string())
            else:
                raise ValueError("constant of type %d" % t)
        f.protos = [self.function() for _ in range(self.integer())]
        lines = self.integer()
        self.p += self.int_size * lines  # (line numbers)
        for _ in range(self.integer()):  # (locals)
            self.string()
            self.p += 2 * self.int_size
        f.upvalues = [self.string() for _ in range(self.integer())]
        return f


def read_chunk(data):
    return Reader(data).function()


(MOVE, LOADK, LOADBOOL, LOADNIL, GETUPVAL, GETGLOBAL, GETTABLE, SETGLOBAL, SETUPVAL, SETTABLE, NEWTABLE, SELF, ADD, SUB,
 MUL, DIV, MOD, POW, UNM, NOT, LEN, CONCAT, JMP, EQ, LT, LE, TEST, TESTSET, CALL, TAILCALL, RETURN, FORLOOP, FORPREP,
 TFORLOOP, SETLIST, CLOSE, CLOSURE, VARARG) = range(38)

NAME_TABLES = ("Flags", "VarTable", "StrTable")
# (The tables whose names a "<table>Init:Create" declares and whose fields a script reads by those names: the flags,
# numbers and texts, the brain's conditions, the texts by name. Another "...Init:Create" lists the names it is given
# among those defined.)
DECLARING = NAME_TABLES + ("Brain", "Autotext")


class Uses:
    """What one title's scripts refer to and define."""

    def __init__(self):
        self.global_reads = collections.defaultdict(set)    # name -> {where}
        self.global_writes = set()
        self.field_defs = set()                              # every constant key a table is given
        self.methods = collections.defaultdict(set)          # method name -> {where}
        self.texts = set()                                   # every text a script holds as a value
        self.prefixes = set()                                # every text a script joins another to
        # (Each global's fields read and set by a constant name, and the names a "<global>Init:Create" lists for it.)
        self.reads = collections.defaultdict(lambda: collections.defaultdict(set))
        self.writes = collections.defaultdict(lambda: collections.defaultdict(set))
        self.declared = collections.defaultdict(dict)        # table -> {name: where}
        self.args = collections.defaultdict(lambda: collections.defaultdict(set))  # place -> value -> {where}


def scan(script, f, uses):
    """Every name one function (and those inside it) refers to and defines, into uses."""
    where = "%s:%d" % (script, f.line)
    k = f.consts

    def rk(x):
        return ("k", k[x - 256]) if x >= 256 else regs.get(x)

    def const_str(x):
        """A constant text given as a constant or loaded into a register (as keys past the 256th constant are)."""
        if x >= 256:
            return k[x - 256] if isinstance(k[x - 256], str) else None
        tag = regs.get(x)
        return tag[1] if tag and tag[0] == "k" and isinstance(tag[1], str) else None

    def base_name(tag):
        if tag and tag[0] in ("g", "u", "f"):
            return tag[1]
        return None

    regs = {}
    skip = 0
    for ins in f.code:
        if skip:
            skip -= 1
            continue
        op = ins & 0x3F
        a = (ins >> 6) & 0xFF
        c = (ins >> 14) & 0x1FF
        b = (ins >> 23) & 0x1FF
        bx = ins >> 14
        if op == MOVE:
            regs[a] = regs.get(b)
        elif op == LOADK:
            regs[a] = ("k", k[bx])
            if isinstance(k[bx], str):
                uses.texts.add(k[bx])
        elif op == LOADNIL:
            for r in range(a, b + 1):
                regs.pop(r, None)
        elif op == GETUPVAL:
            name = f.upvalues[b] if b < len(f.upvalues) else None
            regs[a] = ("u", name) if name else None
        elif op == GETGLOBAL:
            name = k[bx]
            uses.global_reads[name].add(where)
            regs[a] = ("g", name)
        elif op == SETGLOBAL:
            uses.global_writes.add(k[bx])
        elif op == GETTABLE:
            key = const_str(c)
            tag = regs.get(b)
            base = base_name(tag)
            if key is not None and tag and tag[0] in ("g", "u"):
                uses.reads[tag[1]][key].add(where)
            regs[a] = ("f", (base + "." + key) if base and key else None) if key else None
        elif op == SETTABLE:
            key = const_str(b)
            tag = regs.get(a)
            value = rk(c)
            if key is not None:
                uses.field_defs.add(key)
                if tag and tag[0] in ("g", "u"):
                    uses.writes[tag[1]][key].add(where)
                if value and value[0] == "k" and isinstance(value[1], str):
                    uses.args["field " + key][value[1]].add(where)
                    uses.texts.add(value[1])
            if tag and tag[0] == "t" and key is not None:
                tag[1].append(key)
            if tag and tag[0] == "t" and value:
                if value[0] == "k" and isinstance(value[1], str):
                    tag[1].append(value[1])
                elif value[0] == "t":
                    tag[1].extend(value[1])
        elif op == NEWTABLE:
            regs[a] = ("t", [])
        elif op == SELF:
            key = const_str(c)
            recv = regs.get(b)
            if key is not None:
                uses.methods[key].add(where)
            regs[a + 1] = recv
            regs[a] = ("m", base_name(recv), key)
        elif op == SETLIST:
            tag = regs.get(a)
            if tag and tag[0] == "t":
                for r in range(a + 1, a + 1 + (b if b else 0)):
                    item = regs.get(r)
                    if item and item[0] == "k" and isinstance(item[1], str):
                        tag[1].append(item[1])
                    elif item and item[0] == "t":
                        tag[1].extend(item[1])
        elif op in (CALL, TAILCALL):
            fn = regs.get(a)
            nargs = (b - 1) if b else 8
            args = [regs.get(a + 1 + i) for i in range(max(nargs, 0))]
            if fn:
                if fn[0] == "m":
                    place = "method %s" % fn[2]
                    args = args[1:]
                    if (fn[1] and fn[1].endswith("Init") and fn[2] == "Create" and args and args[0]
                            and args[0][0] == "t"):
                        for name in args[0][1]:
                            uses.declared[fn[1][:-4]].setdefault(name, where)
                elif fn[0] in ("g", "u"):
                    place = "call %s" % fn[1]
                elif fn[0] == "f" and fn[1]:
                    place = "call %s" % fn[1]
                else:
                    place = None
                if place:
                    for i, arg in enumerate(args):
                        if arg and arg[0] == "k" and isinstance(arg[1], str):
                            uses.args["%s #%d" % (place, i + 1)][arg[1]].add(where)
            for r in [r for r in regs if r >= a]:
                del regs[r]
        elif op == CLOSURE:
            regs[a] = None
            # (The instructions after a closure name its upvalues; their count is the inner function's.)
            skip = f.protos[bx].nups if bx < len(f.protos) else 0
        elif op == VARARG:
            for r in [r for r in regs if r >= a]:
                del regs[r]
        elif op == TFORLOOP:
            for r in [r for r in regs if r >= a]:
                del regs[r]
        elif op == CONCAT:
            first = regs.get(b)
            if first and first[0] == "k" and isinstance(first[1], str):
                uses.prefixes.add(first[1])
            regs.pop(a, None)
        elif op in (ADD, SUB, MUL, DIV, MOD, POW, UNM, NOT, LEN, LOADBOOL, TESTSET, FORLOOP, FORPREP):
            regs.pop(a, None)
            if op in (FORLOOP, FORPREP):
                for r in range(a, a + 4):
                    regs.pop(r, None)
        elif op == JMP:
            pass
    for p in f.protos:
        scan(script, p, uses)


# ── what the engine defines ───────────────────────────────────────────────────

LUA_LIBRARY = {
    "_G": [], "_VERSION": [], "assert": [], "collectgarbage": [], "dofile": [], "error": [], "gcinfo": [],
    "getfenv": [], "getmetatable": [], "ipairs": [], "load": [], "loadfile": [], "loadstring": [], "module": [],
    "newproxy": [], "next": [], "pairs": [], "pcall": [], "print": [], "rawequal": [], "rawget": [], "rawset": [],
    "require": [], "select": [], "setfenv": [], "setmetatable": [], "tonumber": [], "tostring": [], "type": [],
    "unpack": [], "xpcall": [],
    "coroutine": ["create", "resume", "running", "status", "wrap", "yield"],
    "debug": ["debug", "getfenv", "gethook", "getinfo", "getlocal", "getmetatable", "getregistry", "getupvalue",
              "setfenv", "sethook", "setlocal", "setmetatable", "setupvalue", "traceback"],
    "io": ["close", "flush", "input", "lines", "open", "output", "popen", "read", "stderr", "stdin", "stdout",
           "tmpfile", "type", "write", "seek", "setvbuf"],
    "math": ["abs", "acos", "asin", "atan", "atan2", "ceil", "cos", "cosh", "deg", "exp", "floor", "fmod", "frexp",
             "huge", "ldexp", "log", "log10", "max", "min", "mod", "modf", "pi", "pow", "rad", "random", "randomseed",
             "sin", "sinh", "sqrt", "tan", "tanh"],
    "os": ["clock", "date", "difftime", "execute", "exit", "getenv", "remove", "rename", "setlocale", "time",
           "tmpname"],
    "package": ["cpath", "loaded", "loaders", "loadlib", "path", "preload", "seeall"],
    "string": ["byte", "char", "dump", "find", "format", "gfind", "gmatch", "gsub", "len", "lower", "match", "rep",
               "reverse", "sub", "upper"],
    "table": ["concat", "foreach", "foreachi", "getn", "insert", "maxn", "remove", "setn", "sort"],
}


BLOCK_WORDS = re.compile(r"\b(function|if|then|elseif|else|for|while|do|repeat|until|end)\b")
FEATURE_TEST = re.compile(r"\s*(not\s+)?krol\.feature\.(\w+)\s*")


def gates(text):
    """For a part of the engine's Lua (comments left out): [(offset, gates)] at each place its blocks open or close,
    gates being the (feature, wanted) pairs the code from there on runs under (a block "if krol.feature.X then" runs
    where the title has X, its "else" where it has not; any other condition is not followed)."""
    masked = re.sub(r'"(?:\.|[^"\\n])*"|\'(?:\.|[^\'\\n])*\'', lambda m: " " * len(m.group(0)), text)
    stack, out, loop_do = [], [(0, ())], False
    matches = list(BLOCK_WORDS.finditer(masked))
    for i, m in enumerate(matches):
        word = m.group(1)
        if word == "if":
            nxt = next((n for n in matches[i + 1:] if n.group(1) == "then"), None)
            cond = FEATURE_TEST.fullmatch(masked[m.end():nxt.start()]) if nxt else None
            stack.append((cond.group(2), not cond.group(1)) if cond else None)
        elif word == "elseif":
            if stack:
                stack[-1] = None
        elif word == "else":
            if stack and stack[-1]:
                stack[-1] = (stack[-1][0], not stack[-1][1])
        elif word in ("function", "repeat"):
            stack.append(None)
        elif word in ("for", "while"):
            stack.append(None)
            loop_do = True
        elif word == "do":
            if loop_do:
                loop_do = False
            else:
                stack.append(None)
        elif word in ("end", "until"):
            if stack:
                stack.pop()
        else:
            continue
        out.append((m.end(), tuple(g for g in stack if g)))
    return out


def engine_names(features=None, prefixes=None):
    """Every name the engine's own Lua (core/src/lua: the prelude, and the framework where the title has it) may define
    for the scripts of a title with these features: the names a function is given, the names assigned or given as a
    table's keys, and every text that is a name (name lists the prelude defines from), comments left out, each taken
    only where the title has the features its block asks for (see gates; features None: every name); into prefixes, if
    given, every text the engine joins another to (names it makes by joining, "numpad" .. i). Generous otherwise."""
    have = None if features is None else set(features)
    out = set()
    folders = ("prelude", "framework") if have is None or "managerFramework" in have else ("prelude",)
    for folder in folders:
        path = os.path.join(LUA_SRC, folder)
        for name in sorted(os.listdir(path)):
            if not name.endswith(".lua"):
                continue
            with open(os.path.join(path, name), encoding="utf-8") as f:
                text = f.read()
            text = re.sub(r"--\[(=*)\[.*?\]\1\]", lambda m: " " * len(m.group(0)), text, flags=re.S)
            text = re.sub(r"--[^\n]*", lambda m: " " * len(m.group(0)), text)
            marks = gates(text)
            offsets = [o for o, _ in marks]

            def runs(at):
                if have is None:
                    return True
                g = marks[bisect.bisect_right(offsets, at) - 1][1]
                return all((f in have) == wanted for f, wanted in g)

            for m in re.finditer(r"\bfunction\s+([\w.:]+)\s*\(", text):
                if runs(m.start()):
                    out.update(re.split(r"[.:]", m.group(1)))
            for m in re.finditer(r"([A-Za-z_]\w*)\s*=(?!=)", text):
                if runs(m.start()):
                    out.add(m.group(1))
            for m in re.finditer(r"([\"'])([A-Za-z_]\w*)\1(\s*\.\.)?", text):
                if runs(m.start()):
                    out.add(m.group(2))
                    if m.group(3) and prefixes is not None:
                        prefixes.add(m.group(2))
    for lib, members in LUA_LIBRARY.items():
        out.add(lib)
        out.update(members)
    return out


def open_tables():
    """The engine's tables that give a value for any name a script asks (the prelude's `X = named(...)`: sound
    channels, pointers, items)."""
    out = set()
    path = os.path.join(LUA_SRC, "prelude")
    for name in sorted(os.listdir(path)):
        if name.endswith(".lua"):
            with open(os.path.join(path, name), encoding="utf-8") as f:
                out.update(re.findall(r"^(\w+) = named\(", f.read(), flags=re.M))
    return out


# ── the Lua check ─────────────────────────────────────────────────────────────

def match_rules(features):
    """For each table of names the title declares: whether its engine finds a name whatever its capitals
    (prelude/12_flags_numbers_texts.lua; the brain, framework/13_brain.lua, and the texts by name,
    prelude/15_text_typefaces_colors.lua, always do). None: not known here."""
    f = set(features)
    return {
        "Flags": "declaredNamesCaseless" in f or "flagNamesUpper" in f,
        "VarTable": "varNamesExact" not in f and ("declaredNamesCaseless" in f or "varTableCaseless" in f
                                                  or "varNamesCaseless" in f or "varNamesUpper" in f),
        "StrTable": "declaredNamesCaseless" in f or "varTableCaseless" in f,
        "Brain": True,
        "Autotext": True,
    }


def short(places, n=4):
    places = sorted(places)
    return ", ".join(places[:n]) + (" and %d more" % (len(places) - n) if len(places) > n else "")


def live(places):
    """The places that are not in a documentation script (one whose name ends "_DOC": the originals' notes on their
    own interface, which no script loads)."""
    return {p for p in places if not p.split(":")[0].upper().endswith("_DOC")}


def shape(name):
    """What a name of an entry looks like, for telling names of one kind: its last part after "_", or with "_" none,
    the name with its digits as "#"."""
    if "_" in name.strip("_"):
        return name.rsplit("_", 1)[1].upper()
    return re.sub(r"\d+", "#", name.lower())


def check_lua(pkg):
    uses = Uses()
    scripts = 0
    entries = set()
    failed = []
    for name, data in pkg.entries():
        entries.add(name.lower())
        if bytes(data[:4]) != b"Lua":
            continue
        try:
            main = read_chunk(data)
        except (ValueError, struct.error, KeyError) as ex:
            failed.append("%s: %s" % (name, ex))
            continue
        scripts += 1
        scan(name, main, uses)
    known = entries | pkg.stems()
    caseless = match_rules(game_features.of_manifest(pkg.manifest)[0])
    out = ["scripts read: %d" % scripts] + ["script not read: " + f for f in failed]

    # Tables of declared names, and the three tables of names if none are declared.
    for table in sorted(set(uses.declared) & set(DECLARING) | set(NAME_TABLES)):
        declared = uses.declared.get(table, {})
        reads = {n: live(w) for n, w in uses.reads[table].items() if live(w)}
        writes = {n: live(w) for n, w in uses.writes[table].items() if live(w)}
        if not declared:
            if not reads and not writes:
                continue
            out.append("")
            out.append("== %s: no names declared; names read that no script sets by name:" % table)
            up = {n.upper(): n for n in writes}
            for name, where in sorted(reads.items()):
                if name in writes:
                    continue
                if name.upper() in up:
                    out.append("  CASE read %s, set only as %s (%s capitals): %s" % (
                        name, up[name.upper()], "ignoring" if caseless.get(table) else "matching", short(where)))
                else:
                    out.append("  UNSET read %s: %s" % (name, short(where)))
            continue
        up = {}
        for n in declared:
            up.setdefault(n.upper(), n)
        rule = caseless.get(table)
        out.append("")
        out.append("== %s: %d names declared (%s)" % (
            table, len(declared), "capitals ignored" if rule else "capitals matched" if rule is False
            else "how capitals are matched not known here"))
        for kind, refs in (("read", reads), ("set", writes)):
            for name, where in sorted(refs.items()):
                if name in declared:
                    continue
                if name.upper() in up:
                    if not rule:
                        out.append("  CASE %s %s, declared as %s: %s" % (kind, name, up[name.upper()], short(where)))
                    continue
                out.append("  UNDECLARED %s %s: %s" % (kind, name, short(where)))

    # Names of the package's entries.
    out.append("")
    out.append("== names passed where the package's entries are named, that it does not hold:")
    for place, values in sorted(uses.args.items()):
        values = {v: live(w) for v, w in values.items() if live(w) and re.fullmatch(r"[\w\-. ]{2,64}", v)}
        if len(values) < 4:
            continue
        held = [v for v in values if v.lower() in known or os.path.splitext(v)[0].lower() in known]
        if len(held) < 0.6 * len(values):
            continue
        shapes = collections.Counter(shape(v) for v in held)
        for v in sorted(set(values) - set(held)):
            # (A name begun with "_" is a part a script joins to another: not a whole name.)
            if shapes[shape(v)] >= 3 and not v.startswith("_"):
                out.append("  %s: %r (%d of %d held): %s" % (place, v, len(held), len(values), short(values[v])))

    # Names the engine may lack. (Besides what the scripts define by name: every name in a text of Lua the scripts
    # hold to run, and every name a text the scripts join others to begins.)
    engine_prefixes = set()
    defined = engine_names(game_features.of_manifest(pkg.manifest)[0], engine_prefixes) | uses.global_writes | uses.field_defs
    for table, names in uses.declared.items():
        if table not in DECLARING:
            defined.update(names)
    in_code = set()
    for text in uses.texts:
        if "(" in text or "=" in text:
            in_code.update(re.findall(r"[A-Za-z_]\w*", text))
    prefixes = [p for p in uses.prefixes if len(p) >= 4 and re.fullmatch(r"[A-Za-z_]\w*", p)]

    def made(name):
        return (name in in_code or name in uses.texts
                or any(name.startswith(p) and len(name) > len(p) for p in prefixes))
    out.append("")
    out.append("== globals read that nothing defines and no script names:")
    for name, where in sorted(uses.global_reads.items()):
        if name not in defined and live(where) and name not in uses.texts and not made(name):
            out.append("  %s: %s" % (name, short(live(where))))
    out.append("")
    out.append("== methods called that nothing defines:")
    for name, where in sorted(uses.methods.items()):
        engine_made = any(name.startswith(p) and len(name) > len(p) for p in engine_prefixes if len(p) >= 3)
        if name not in defined and live(where) and not made(name) and not engine_made:
            out.append("  %s: %s" % (name, short(live(where))))
    out.append("")
    out.append("== fields read from the engine's globals that nothing defines:")
    opened = open_tables()
    for base, keys in sorted(uses.reads.items()):
        if base in uses.global_writes or base in DECLARING or base not in defined or base in opened:
            continue
        for key, where in sorted(keys.items()):
            engine_made = any(key.lower().startswith(p.lower()) for p in engine_prefixes)
            if key not in defined and live(where) and not made(key) and not engine_made:
                out.append("  %s.%s: %s" % (base, key, short(live(where))))
    return out


# ── the chunk check ───────────────────────────────────────────────────────────

FILE_NAME = re.compile(rb"(?:(?<=\x00)|^)([A-Za-z0-9_.\-]{2,32})(?=\x00)")


def chunk_names(data, start):
    """The names in a chunk's bytes that look like a file's (loadcheck.h, fileLikeNames)."""
    for m in FILE_NAME.finditer(bytes(data), start):
        token = m.group(1)
        if m.start(1) > start and data[m.start(1) - 1] != 0:
            continue
        if any(chr(ch).isalpha() for ch in token):
            yield token.decode("latin-1")


def forms_of(data):
    pos = 0
    data = bytes(data)
    while pos + 12 <= len(data) and data[pos:pos + 4] in (b"DATA", b"FORM"):
        size = struct.unpack_from(">I", data, pos + 4)[0]
        try:
            yield Form.parse_body(data[pos + 8:pos + 8 + size])
        except ValueError:
            return
        pos += 8 + size + (size & 1)


def chunks_of(form):
    for chunk in form.chunks:
        if chunk.form is not None:
            yield from chunks_of(chunk.form)
        else:
            yield chunk.ident.rstrip("\0 "), chunk.data


def check_chunk(pkg, title, tools, folder):
    known = pkg.stems()
    scenes = set()
    files = []
    for name, data in pkg.entries():
        known.add(name.lower())
        if re.fullmatch(r"[sS]\d+", name):
            scenes.add(int(name[1:]))
            files.append((name, data))
    # (The earliest form's scenes are loose chunk files.)
    for member in sorted(pkg.members):
        stem = os.path.splitext(os.path.basename(member))[0]
        if member.lower().startswith("iff/") and re.fullmatch(r"[sS]\d+", stem):
            scenes.add(int(stem[1:]))
            files.append((stem, pkg.member(member)))
    out = ["scenes: %d" % len(scenes)]
    out.append("")
    out.append("== names in scene chunks that look like a file's, that the package does not hold (each name once, with"
               " how many chunks hold it):")
    unknown = collections.defaultdict(list)
    for name, data in sorted(files, key=lambda x: int(x[0][1:])):
        index = 0
        for form in forms_of(data):
            for tag, body in chunks_of(form):
                record = tag == "ACT"
                first = tag in ("SSUM", "TSUM")
                for token in chunk_names(body, 0x30 if record else 0):
                    if first:
                        first = False
                        continue
                    stem = os.path.splitext(token)[0].lower() if "." in token else token.lower()
                    if stem not in known and token.lower() not in known:
                        unknown[token].append("%s %s%s" % (name, tag, " %d" % index if record else ""))
                if record:
                    index += 1
    for token, where in sorted(unknown.items(), key=lambda x: x[0].lower()):
        out.append("  %s (%d): %s" % (token, len(where), short(where, 3)))
    out.append("")
    out.append("== scenes a record changes to that the package has no scene file for:")
    krolrun = os.path.join(tools, "krolrun.exe")
    if not os.path.isfile(krolrun):
        out.append("  (not checked: no krolrun in %s)" % tools)
        return out
    work = os.path.join(folder, title + "-facts")
    os.makedirs(work, exist_ok=True)
    script = os.path.join(work, "facts-script.txt")
    with open(script, "w", encoding="utf-8") as f:
        f.write("facts\n")
    env = dict(os.environ, KROL_FONTS=os.path.join(EMU, "core", "third_party", "fonts"))
    with open(os.path.join(work, "tool-output.txt"), "w", encoding="utf-8", errors="replace") as f:
        subprocess.run([krolrun, pkg.file.name, work, script], cwd=work, env=env, stdout=f, stderr=subprocess.STDOUT)
    facts = os.path.join(work, "facts.txt")
    if not os.path.isfile(facts):
        out.append("  (not checked: krolrun wrote no facts)")
        return out
    missing = collections.defaultdict(set)
    for line in open(facts, encoding="utf-8", errors="replace"):
        parts = line.rstrip("\n").split(" | ")
        head = parts[0].split(" ")
        if len(parts) < 3 or not head[0].isdigit():
            continue
        for fact in parts[2].split(" "):
            m = re.match(r"s(\d+)=", fact)
            if m and int(m.group(1)) not in scenes:
                missing[int(m.group(1))].add("s%s %s" % (head[0], head[1]))
    for scene, where in sorted(missing.items()):
        out.append("  S%d: %s" % (scene, short(where)))
    return out


# ── running it ────────────────────────────────────────────────────────────────

def main(argv):
    tools = workspace.WINDOWS_TEST_TOOLS
    if "--tools" in argv:
        at = argv.index("--tools")
        tools = argv[at + 1]
        del argv[at:at + 2]
    if len(argv) < 2:
        print(__doc__)
        return 2
    folder, titles = os.path.abspath(argv[0]), argv[1:]
    known = packages_by_title()
    if titles == ["--all"]:
        titles = sorted(known, key=lambda t: (not t.isdigit(), int(t) if t.isdigit() else 0, t))
    os.makedirs(folder, exist_ok=True)
    worst = 0
    for title in titles:
        key = title.lstrip("0") if title.isdigit() else title
        if key not in known:
            print("%s: no package" % title)
            worst = 1
            continue
        path, engine = known[key]
        pkg = Package(path)
        lines = check_lua(pkg) if engine in LUA_ENGINES else check_chunk(pkg, key, tools, folder)
        with open(os.path.join(folder, key + ".txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write("%s (%s, engine %s)\n" % (key, os.path.basename(path), engine))
            f.write("\n".join(lines) + "\n")
        listed = sum(1 for l in lines if l.startswith("  "))
        print("%s (engine %s): %d names listed" % (key, engine, listed))
    return worst


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
