# Part of the Krolmeister Project (2019-2026).

"""Writes docs/spec/chunk-record-layouts.md: the layout of every action record and puzzle record the engine reads.

    python tools/spec_layouts.py            (from krolmeister-engine; writes the file at the top of the repository)
    python tools/spec_layouts.py --check    (exits with 1 if the file is not what this would write)

The layouts are taken from the engine's own reading code, so that the specification cannot drift from it: for each
mechanic the package can name, the class that runs it, the comment that describes it, and the body of every function
of that class that reads the record. The record type numbers each form of the originals' data gives the mechanic come
from the packager's table of forms.
"""

import os
import re
import sys

from spec_common import write_page

HERE = os.path.dirname(os.path.abspath(__file__))
EMU = os.path.dirname(HERE)
TOP = os.path.dirname(EMU)
SRC = os.path.join(EMU, "core", "src")
OUT = os.path.join(TOP, "docs", "spec", "chunk-record-layouts.md")

sys.path[:0] = [os.path.join(TOP, "krolmeister-package", "src"), os.path.join(TOP, "krolmeister-extract", "src")]
from krolmeister_package import engines  # noqa: E402

# The files whose registries name mechanics (paths under core/src): the records' factory first, then every records
# file, then the file of each kind of puzzle.
SOURCES = (["chunk/records/records.cpp"]
           + ["chunk/records/" + f for f in sorted(os.listdir(os.path.join(SRC, "chunk", "records")))
              if f.startswith("records_") and f.endswith(".cpp")]
           + ["chunk/puzzles/" + f for f in sorted(os.listdir(os.path.join(SRC, "chunk", "puzzles")))
              if f.endswith(".cpp")])
# Files that hold classes the registries' classes are built from (helpers, bases).
HELPERS = ["chunk/records/records_internal.h", "chunk/puzzles/puzzle.h", "chunk/puzzles/zones.h"]
READ = re.compile(r"\b(?:void|static \w+(?:<[^>]*>)?|\w+) (read\w*)\((?:In& in|const Bytes&[^)]*|In& in, [^)]*)\)")


def lines_of(name):
    with open(os.path.join(SRC, name), encoding="utf-8") as f:
        return f.read().split("\n")


def block(src, i):
    """The lines of the brace block that opens on line i, and the index of its last line."""
    depth, out, opened = 0, [], False
    for j in range(i, len(src)):
        out.append(src[j])
        depth += src[j].count("{") - src[j].count("}")
        opened = opened or "{" in src[j]
        if opened and depth <= 0:
            return out, j
    return out, len(src) - 1


def classes_of(name):
    """class name -> (comment, base, [reading functions as lists of lines])."""
    src = lines_of(name)
    out = {}
    i = 0
    while i < len(src):
        m = re.match(r"^(?:class|struct) (\w+)(?: final)?(?: : public ([\w:]+))?.*\{\s*$", src[i])
        if not m:
            i += 1
            continue
        k, comment = i - 1, []
        while k >= 0 and src[k].lstrip().startswith("//"):
            comment.insert(0, src[k].strip()[2:].strip())
            k -= 1
        body, end = block(src, i)
        readers = []
        n = 0
        while n < len(body):
            if READ.search(body[n]) and "throw Error" not in body[n]:
                sub, last = block(body, n)
                readers.append(sub)
                n = last + 1
                continue
            n += 1
        out[m.group(1)] = (" ".join(comment), m.group(2), readers)
        i = end + 1
    return out


def registry(name):
    """mechanic -> (class, arguments) from a file's registry of makers."""
    out = {}
    text = "\n".join(lines_of(name))
    for m in re.finditer(r'\{"([a-z0-9:/-]+)", \[\] \{ return std::unique_ptr<Record>\(new (\w+)\(([^)]*)\)\); \}\}', text):
        out[m.group(1)] = (m.group(2), m.group(3))
    return out


def dedent(lines):
    lines = [l.rstrip() for l in lines if l.strip()]
    pad = min(len(l) - len(l.lstrip()) for l in lines) if lines else 0
    return [l[pad:] for l in lines]


def type_numbers():
    """mechanic -> [(form, [type numbers])]."""
    out = {}
    for engine in engines.ENGINES:
        by = {}
        for number, mechanic in engine.get("records", {}).items():
            by.setdefault(mechanic, []).append(number)
        for mechanic, numbers in by.items():
            out.setdefault(mechanic, []).append((engine["form"], sorted(numbers)))
    return out


def write():
    classes = {}
    for name in SOURCES + HELPERS:
        for cls, info in classes_of(name).items():
            classes.setdefault(cls, (name,) + info)
    makers = {}
    for name in SOURCES:
        for mechanic, maker in registry(name).items():
            makers.setdefault(mechanic, maker + (name,))
    numbers = type_numbers()
    named = set(makers) | set(numbers)

    out = ["# Record layouts", "",
           "The type number each form of the chunk engine's data gives each mechanic, and the byte layout of every action",
           "record and puzzle record as the engine reads it; for developers.", "",
           "Generated by `krolmeister-engine/tools/spec_layouts.py` from the engine's reading code; do not edit by hand.",
           "Run it again whenever a record's reading changes. The conventions the listings use are in",
           "[README.md](README.md), \"Conventions\": `in.u8()`, `in.u16()`, `in.s16()`, `in.u32()`, `in.s32()` are little-endian",
           "integers; `in.name(n)` is a text field of n bytes (33 when not given) read up to its first NUL; `in.rect()` is four",
           "32-bit integers, left, top, right, bottom, with the right and bottom edges inclusive in the data (the engine adds",
           "one to each; an all-zero rectangle is empty); `in.pieces(n)` is a field of n bytes holding text in NUL-separated",
           "pieces, joined; `in.skip(n)` passes over bytes the engine does not use. After a record's own data come its",
           "conditions, 16 bytes each (see [chunk-engine.md](chunk-engine.md)).", "",
           "A mechanic's name is what the package's manifest gives for a record type number. A name of the form",
           "`name:form` is one layout of a mechanic with several; `name/form` is a layout first met in the games of that data form.", ""]

    # Every record type number of every form of the chunk games' data, side by side.
    chunk = [e for e in engines.ENGINES if e.get("records")]
    out += ["## Type numbers by form", "",
            "The games' data come in forms, each named for what sets it apart (see",
            "[engine-families.md](../engine-families.md)): `title_strings` is the form of games 3 to 5, `index_table` of",
            "games 6 to 9, `inventory_controls` of games 10 and 11, and `loose_files` the earliest form of the engine; every",
            "other form is its one game's. An empty cell (—) is a type number the form does not use.", "",
            "| Type | " + " | ".join("Form %s" % e["form"] for e in chunk) + " |",
            "|---|" + "---|" * len(chunk)]
    for number in sorted({n for e in chunk for n in e["records"]}):
        out.append("| %d | " % number + " | ".join("`%s`" % e["records"][number] if number in e["records"] else "—"
                                                for e in chunk) + " |")
    out.append("")

    out += ["## Structures shared by several records", ""]
    for cls in ("SpokenSoundBlock", "Hotspot", "SoundRef", "Outcome", "Conditions", "SoundBlock", "SoundEntry"):
        if cls in classes:
            source, comment, base, readers = classes[cls]
            out += ["### %s" % cls, "", ("In `core/src/%s`. %s" % (source, comment)).rstrip(), ""]
            for r in readers:
                out += ["```cpp"] + dedent(r) + ["```", ""]
    # Every reading function at the top level of a file (not inside a class), and every other structure that reads
    # itself and runs no mechanic of its own: the pieces the mechanics' records are built of.
    for name in HELPERS + SOURCES:
        src = lines_of(name)
        for i, line in enumerate(src):
            m = re.match(r"^(?:inline |static )?[\w:<>]+ (read\w*)\(", line)
            if m and line.rstrip().endswith("{"):
                body, _ = block(src, i)
                out += ["### %s (`core/src/%s`)" % (m.group(1), name), "", "```cpp"] + dedent(body) + ["```", ""]
    running = set()
    for cls, _args, _source in makers.values():
        c = cls
        while c and c in classes and c not in running:
            running.add(c)
            base = classes[c][2]
            c = base.split("::")[-1] if base else None
    shown = {"SpokenSoundBlock", "Hotspot", "SoundRef", "Outcome", "Conditions", "SoundBlock", "SoundEntry"}
    for cls in sorted(classes):
        source, comment, base, readers = classes[cls]
        if cls in running or cls in shown or not readers:
            continue
        out += ["### %s" % cls, "", ("In `core/src/%s`. %s" % (source, comment)).rstrip(), ""]
        for r in readers:
            out += ["```cpp"] + dedent(r) + ["```", ""]

    out += ["## Mechanics", ""]
    for mechanic in sorted(named):
        out += ["### `%s`" % mechanic, ""]
        rows = numbers.get(mechanic, [])
        if rows:
            out.append("Type numbers: " + "; ".join("form %s: %s" % (v, ", ".join(str(n) for n in ns)) for v, ns in rows) + ".")
        else:
            out.append("Type numbers: none in the supported games' forms.")
        maker = makers.get(mechanic)
        if maker is None:
            puzzle = any(mechanic in engine.get("puzzles", {}) for engine in engines.ENGINES)
            out += ["", "Not run: the engine offers to skip a puzzle of this kind (see [chunk-records.md](chunk-records.md))." if puzzle else
                    "Not run: a record of this kind is logged and left out of its scene.", ""]
            continue
        cls, args, source = maker
        out.append("Run by `%s(%s)` in `core/src/%s`." % (cls, args, source))
        seen = set()
        chain = []
        c = cls
        while c and c in classes and c not in seen:
            seen.add(c)
            chain.append(c)
            base = classes[c][2]
            c = base.split("::")[-1] if base and base.split("::")[-1] != "Record" else None
        for c in chain:
            source, comment, base, readers = classes[c]
            if comment:
                out += ["", ("" if c == cls else "Its base, `%s`: " % c) + comment]
            for r in readers:
                out += ["", "```cpp"] + dedent(r) + ["```"]
        out.append("")
    text = "\n".join(out).rstrip("\n") + "\n"
    return text


def main():
    write_page(OUT, write(), "tools/spec_layouts.py")


if __name__ == "__main__":
    main()
