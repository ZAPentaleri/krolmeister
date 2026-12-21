# Part of the Krolmeister Project (2019-2026).

"""Lists the action records in a game's scene files, for comparing games with each other.

A scene is a chunk file whose `ACT` chunks each hold one action record:

    <48-byte description> <u8 type> <u8 execution kind> <the record's own data> <16-byte dependencies>*

The type number says what the record does, and the same number does not mean
the same thing in every game. This module reads records without interpreting
them: it reports types, sizes and bytes, so that a kind of record can be
looked at across every game that has it.
"""

import os
import struct
from collections import defaultdict

from .cif import CifFile
from .ciftree import CifTree
from .iff import Form
from .util import FormatError, read_file

DESCRIPTION_SIZE = 0x30


class Record:
    def __init__(self, source, scene, index, chunk):
        self.source = source  # the archive or file the scene came from
        self.scene = scene  # the scene file's name
        self.index = index  # position among the scene's records
        self.description = chunk[:DESCRIPTION_SIZE].split(b"\0")[0].decode("latin-1")
        self.type = chunk[DESCRIPTION_SIZE]
        self.exec_type = chunk[DESCRIPTION_SIZE + 1]
        self.body = chunk[DESCRIPTION_SIZE + 2:]  # the record's data and its dependencies


def _acts(form):
    for chunk in form.chunks:
        if chunk.form is not None:
            yield from _acts(chunk.form)
        elif chunk.ident == "ACT\0" or chunk.ident.rstrip("\0 ") == "ACT":
            yield chunk.data


def _scene_records(source, name, data):
    # Later games put two forms one after the other in a scene file: the flags
    # the scene depends on, then the scene itself.
    index = 0
    pos = 0
    while pos + 12 <= len(data) and data[pos:pos + 4] in (b"DATA", b"FORM"):
        size = struct.unpack_from(">I", data, pos + 4)[0]
        try:
            form = Form.parse_body(data[pos + 8:pos + 8 + size])
        except FormatError:
            return
        for chunk in _acts(form):
            if len(chunk) >= DESCRIPTION_SIZE + 2:
                yield Record(source, name, index, chunk)
                index += 1
        pos += 8 + size + (size & 1)


def game_records(folder):
    """Every action record in the game installed under `folder`, from its archives and loose files.

    A scene present both loose and in an archive is read from the loose file,
    as the games themselves do.
    """
    scenes = {}  # lower-case name -> (source, name, data); loose files win
    archives, loose = [], []
    for root, _dirs, files in os.walk(folder):
        for f in sorted(files):
            ext = os.path.splitext(f)[1].lower()
            if ext == ".dat":
                archives.append(os.path.join(root, f))
            elif ext in (".cif", ".iff"):
                loose.append(os.path.join(root, f))
    for path in archives:
        try:
            tree = CifTree.parse(read_file(path))
        except (FormatError, OSError):
            continue
        for entry in tree.entries:
            # Archives that say what each entry is mark scripts with type 3; unpacking
            # only those saves reading every picture.
            kind = entry.info.get("type") if isinstance(entry.info, dict) else None
            if kind is not None and kind != 3:
                continue
            try:
                data = entry.data
            except Exception:  # a damaged entry is not this tool's business
                continue
            if data[:4] in (b"DATA", b"FORM"):
                scenes.setdefault(entry.name.lower(), (os.path.relpath(path, folder), entry.name, data))
    for path in loose:
        try:
            data = read_file(path)
            if data[:8] == b"CIF FILE" or data[:4] == b"CIF " or os.path.splitext(path)[1].lower() == ".cif":
                data = CifFile.parse(data).data
        except (FormatError, OSError):
            continue
        if data[:4] in (b"DATA", b"FORM"):
            name = os.path.splitext(os.path.basename(path))[0]
            scenes[name.lower()] = (os.path.relpath(path, folder), name, data)
    for key in sorted(scenes):
        yield from _scene_records(*scenes[key])


def games_under(path):
    """`path` itself if it holds game data directly, otherwise each folder inside it."""
    def has_data(folder):
        for _root, _dirs, files in os.walk(folder):
            if any(os.path.splitext(f)[1].lower() in (".dat", ".cif", ".iff") for f in files):
                return True
        return False

    direct = any(os.path.isfile(os.path.join(path, f)) for f in os.listdir(path))
    if direct and has_data(path):
        return [path]
    return [os.path.join(path, d) for d in sorted(os.listdir(path))
            if os.path.isdir(os.path.join(path, d)) and has_data(os.path.join(path, d))]


def _hexdump(data, width=32):
    lines = []
    for at in range(0, len(data), width):
        row = data[at:at + width]
        text = "".join(chr(b) if 32 <= b < 127 else "." for b in row)
        lines.append("      %5d  %-*s  %s" % (at, width * 2 + width // 4, " ".join(row[i:i + 4].hex() for i in range(0, len(row), 4)), text))
    return "\n".join(lines)


def report(paths, record_type=None, contains=None, dump=False, out=print):
    """Prints, per game, either a count of every record type or the records of one type."""
    for path in paths:
        for game in games_under(path):
            records = list(game_records(game))
            out("%s: %d records" % (os.path.basename(os.path.normpath(game)), len(records)))
            if record_type is None and contains is None:
                by_type = defaultdict(list)
                for r in records:
                    by_type[r.type].append(r)
                for number in sorted(by_type):
                    group = by_type[number]
                    sizes = sorted({len(r.body) for r in group})
                    shown = ", ".join(str(s) for s in sizes[:6]) + (", ..." if len(sizes) > 6 else "")
                    out("  type %3d: %5d records, sizes %s; e.g. %s" % (number, len(group), shown, group[0].description))
                continue
            for r in records:
                if record_type is not None and r.type != record_type:
                    continue
                if contains is not None and contains.lower() not in r.description.lower():
                    continue
                out("  %s #%d  type %d  %d bytes  %s" % (r.scene, r.index, r.type, len(r.body), r.description))
                if dump:
                    out(_hexdump(r.body))
