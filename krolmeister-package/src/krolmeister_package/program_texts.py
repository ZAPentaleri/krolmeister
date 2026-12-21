# Part of the Krolmeister Project (2019-2026).

"""Texts of a game's program: where the texts some mechanics show sit in the program, found through the code that
uses them or by their place in the program's data (its string table, its resources, its tables of pointers), for
the manifest. The program is read as exe_extract reads it; nothing here is specific to one game.
"""

import bisect
import re
import struct

from .exe_extract import _Pe


# ---------------------------------------------------------------- text found through the code that uses it

def find_texts(data, rules, record_sizes):
    """Where in the program the text of some mechanics sits. Returns ({mechanic: {name: address}}, notes).

    `rules` is {mechanic: [(name, shape)]} and `record_sizes` {mechanic: sizes its records may have}.
    A mechanic's code is found by the one place the program asks for memory of its record's size
    ("push size; call"). From there on, the text the code refers to is taken in order: the first that
    fits the first shape, then the following ones that fit the next shapes. Nothing is searched for by
    its wording.
    """
    pe = _Pe(data)
    code = [sec for sec in pe.sections if sec[4]][0]
    _name, _start, code_raw, code_size, _c = code
    found, notes = {}, []

    def text_at(address):
        end = pe.cstring_end(address)
        o = pe.offset(address)
        if end is None or o is None or not pe.is_variable(address) or (o > 0 and data[o - 1] != 0):
            return None
        return data[o:o + (end - address) - 1].decode("latin-1")

    def fits(text, shape):
        if shape == "format2":
            return text.count("%") == 2 and len(text) <= 16
        if shape == "word":
            return "%" not in text and " " not in text and 2 <= len(text) <= 12
        return False

    for mechanic, pieces in sorted(rules.items()):
        sites = []
        for size in sorted(set(record_sizes.get(mechanic, ()))):
            pattern = b"\x68" + struct.pack("<I", size) + b"\xe8"
            at = data.find(pattern, code_raw, code_raw + code_size)
            while at >= 0:
                sites.append(at)
                at = data.find(pattern, at + 1, code_raw + code_size)
        if len(sites) != 1:
            notes.append("the text of the %s mechanic could not be placed: its code was found %d times" % (mechanic, len(sites)))
            continue
        # Text referred to after that point, in order: "push address" and "mov edi, address".
        seen, order = set(), []
        end = min(sites[0] + 0x4000, code_raw + code_size - 5)
        for i in range(sites[0], end):
            if data[i] in (0x68, 0xBF):
                address = struct.unpack_from("<I", data, i + 1)[0]
                if address not in seen and text_at(address) is not None:
                    seen.add(address)
                    order.append(address)
        placed, want = {}, 0
        for address in order:
            if want == len(pieces):
                break
            if fits(text_at(address), pieces[want][1]):
                placed[pieces[want][0]] = address
                want += 1
            elif want > 0:
                break  # the pieces follow one another; anything else in between means this is not the place
        if want == len(pieces):
            found[mechanic] = placed
        else:
            notes.append("the text of the %s mechanic could not be placed: only %d of %d pieces were found"
                         % (mechanic, want, len(pieces)))
    return found, notes


# ---------------------------------------------------------------- text found by its place in the program's data

def _string_table_entry(data, pe, number):
    """(file offset, length in bytes) of the text numbered `number` in a program's string table (its resources'
    strings, in their first language), as UTF-16; None if the program has none by that number."""
    try:
        at = struct.unpack_from("<I", data, 0x3C)[0]
        optional = at + 24
        rva = struct.unpack_from("<I", data, optional + 96 + 8 * 2)[0]
        if rva == 0:
            return None
        root = pe.offset(pe.base + rva)
        if root is None:
            return None

        def entries(directory):
            named, numbered = struct.unpack_from("<HH", data, directory + 12)
            for k in range(named + numbered):
                yield struct.unpack_from("<II", data, directory + 16 + 8 * k)

        def child(target):
            return root + (target & 0x7FFFFFFF)

        for kind, kind_target in entries(root):
            if kind != 6:  # (the string tables)
                continue
            for block, block_target in entries(child(kind_target)):
                if block != (number >> 4) + 1:
                    continue
                for _language, language_target in entries(child(block_target)):
                    leaf_rva = struct.unpack_from("<I", data, root + language_target)[0]
                    o = pe.offset(pe.base + leaf_rva)
                    if o is None:
                        return None
                    for _i in range(number & 15):
                        o += 2 + 2 * struct.unpack_from("<H", data, o)[0]
                    length = struct.unpack_from("<H", data, o)[0]
                    return (o + 2, 2 * length) if length else None
    except struct.error:
        return None
    return None


def _resource_entry(data, pe, kind, number):
    """(file offset, length in bytes) of the resource of a kind (5: a dialog) numbered `number`, in its first
    language; None if the program has none by that number."""
    try:
        at = struct.unpack_from("<I", data, 0x3C)[0]
        rva = struct.unpack_from("<I", data, at + 24 + 96 + 8 * 2)[0]
        if rva == 0:
            return None
        root = pe.offset(pe.base + rva)
        if root is None:
            return None

        def entries(directory):
            named, numbered = struct.unpack_from("<HH", data, directory + 12)
            for k in range(named + numbered):
                yield struct.unpack_from("<II", data, directory + 16 + 8 * k)

        for kind_id, kind_target in entries(root):
            if kind_id != kind or not kind_target & 0x80000000:
                continue
            for name, name_target in entries(root + (kind_target & 0x7FFFFFFF)):
                if name != number or not name_target & 0x80000000:
                    continue
                for _language, language_target in entries(root + (name_target & 0x7FFFFFFF)):
                    leaf_rva, size = struct.unpack_from("<II", data, root + language_target)
                    o = pe.offset(pe.base + leaf_rva)
                    return (o, size) if o is not None and size else None
    except struct.error:
        return None
    return None


def find_texts_by_place(data, rules):
    """Where in a program's data some text sits, found without reading its code (which may be scrambled).

    A rule with a "string_table" number instead places its one named piece at that entry of the program's string
    table (its resources' strings), as [offset, length, "utf-16"]. A rule with "dialogs", a list of numbers, places
    each of those dialog resources of the program whole (its controls, their places and their words), as
    [offset, length, "dialog"], named "d" and its number; a program without one of them gets a note.

    `rules` is {group: [rule]}; a rule names its pieces ("names") and places them either straight "after" or
    "before" a text that is a name the game's scripts use too, in the order they lie, or by a "shape": a
    pattern of their number places that must fit exactly one text of the program. A shape rule may also name
    the texts lying just before the shaped one ("lead") and just after it ("trail"). A rule marked "wide" takes
    the program's texts with the bytes above 127 counted as letters too (a sign of the code page); one marked
    "breaks" takes them with line breaks (carriage return, line feed) counted as part of a text; one with "utf16" its
    UTF-16 texts (True), or its narrow and UTF-16 texts together ("or_narrow"), a UTF-16 text placed as
    [offset, length in bytes, "utf-16"]. A shape rule
    may instead name texts "near_before" and "near_after" the shaped one, each by a shape of its own, where
    other texts may lie between (see there). A shape rule marked "up_to" with several names may fit fewer texts
    than it names, the first ones in order; one marked "may_lack" may fit none (the engine's other programs lack the
    text), placing nothing without a note. A shape rule of one name marked "alike" may fit several texts when they
    are all the same text (copies the program keeps); the first is taken. A rule with "numbered" [stride, count]
    places a table of the program's data, whole, by its entries' own numbers (see there). A rule with "pointers" (a
    shape) places the texts a table of pointers points at, in the table's order (see there); one with "version" (a
    string's key) the value of that string of the program's version resource, as UTF-16. A shape rule marked "cut"
    drops that many characters from the start of its text; one with "then" (shapes) fits only a text the next texts
    of which fit those shapes in order. Returns
    ({group: {name: [offset in the file, length]}}, notes). Nothing is searched for by its wording.
    """
    pe = _Pe(data)
    texts_of = _ProgramTexts(data, pe)
    found, notes = {}, []
    for group, group_rules in sorted(rules.items()):
        for rule in group_rules:
            if "version" in rule:
                _place_version_string(data, pe, group, rule, found, notes)
                continue
            if "pointers" in rule:
                _place_pointer_table(data, pe, group, rule, found, notes)
                continue
            if "dialogs" in rule:
                _place_dialogs(data, pe, group, rule, found, notes)
                continue
            if "string_table" in rule:
                _place_string_table_entry(data, pe, group, rule, found, notes)
                continue
            if "numbered" in rule:
                _place_numbered_table(data, pe, group, rule, found, notes)
                continue
            texts = texts_of.for_rule(rule)
            names = rule["names"]
            anchor = rule.get("after") or rule.get("before")
            if anchor is not None:
                picked = _pick_beside_anchor(texts, rule, anchor, names, group, notes)
            else:
                names, picked = _pick_by_shape(texts, rule, names, group, notes)
            if picked is None:
                continue
            _record_picked(group, rule, names, picked, texts_of.utf16_lengths, found)
    return found, notes


class _ProgramTexts:
    """The program's texts in the order they lie, each as (file offset, bytes), read once per kind of scan."""

    def __init__(self, data, pe):
        self.data, self.pe = data, pe
        self.utf16_lengths = {}  # file offset -> length in bytes of each UTF-16 text read (see scan16)
        self.narrow = self.scan(rb"[\x20-\x7e]")
        self.wide = None
        self.breaks = None
        self.utf16 = None

    def scan(self, letters):
        out = []  # (file offset, bytes) of every text in the program's data, in the order they lie
        for _name, _start, raw, size, is_code in self.pe.sections:
            if is_code:
                continue
            for m in re.finditer(letters + rb"+\x00", self.data[raw:raw + size]):
                out.append((raw + m.start(), m.group()[:-1]))
        out.sort()
        return out

    def scan16(self):
        # The program's UTF-16 texts of printable ASCII characters, each as (file offset, its characters as single
        # bytes). A text starts at a 4-aligned offset: a narrow text ending just before one would otherwise lend it its
        # last letter (its letter and terminator read as one UTF-16 character).
        data = self.data
        out = []
        for _name, _start, raw, size, is_code in self.pe.sections:
            if is_code:
                continue
            for m in re.finditer(rb"(?:[\x20-\x7e]\x00)+\x00\x00", data[raw:raw + size]):
                start, end = raw + m.start(), raw + m.end() - 2
                if start % 2:
                    continue
                if start % 4:
                    start += 2
                if start >= end:
                    continue
                self.utf16_lengths[start] = end - start
                out.append((start, data[start:end:2]))
        out.sort()
        return out

    def for_rule(self, rule):
        """The texts a rule takes, by its marks ("utf16", "wide", "breaks"; else the narrow texts)."""
        if rule.get("utf16"):
            # (A rule marked "utf16" takes the program's UTF-16 texts; "or_narrow", its narrow and UTF-16 texts
            # together in the order they lie, for an engine some of whose games' programs keep the text the one
            # way and some the other. A UTF-16 text is placed as [offset, length in bytes, "utf-16"].)
            if self.utf16 is None:
                self.utf16 = self.scan16()
            if rule["utf16"] == "or_narrow":
                # (Less the narrow scan's one-letter texts inside the UTF-16 ones: each of their characters.)
                starts = [o for o, _t in self.utf16]
                utf16_lengths = self.utf16_lengths

                def inside(o):
                    k = bisect.bisect_right(starts, o) - 1
                    return k >= 0 and o < starts[k] + utf16_lengths[starts[k]]

                return sorted([e for e in self.narrow if not inside(e[0])] + self.utf16)
            return self.utf16
        if rule.get("wide"):
            if self.wide is None:
                self.wide = self.scan(rb"[\x20-\x7e\x80-\xff]")
            return self.wide
        if rule.get("breaks"):
            if self.breaks is None:
                self.breaks = self.scan(rb"[\x20-\x7e\r\n]")
            return self.breaks
        return self.narrow


def _place_version_string(data, pe, group, rule, found, notes):
    entry = _version_string(data, pe, rule["version"])
    if entry is None:
        notes.append("the program text of %s could not be placed: the program's version resource has no "
                     "such string" % group)
    else:
        found.setdefault(group, {})[rule["names"][0]] = [entry[0], entry[1], "utf-16"]


def _place_pointer_table(data, pe, group, rule, found, notes):
    # A table of the program's data that points at texts, one after another: the one run of at least
    # "least" pointers (exactly "count" when given) each at a text that fits the shape. Each text is placed
    # by its own name, or numbered from 0 under "numbered_names" (a prefix).
    runs = _pointer_runs(data, pe, rule["pointers"], rule.get("count", rule.get("least", 1)))
    if "count" in rule:
        runs = [r for r in runs if len(r) == rule["count"]]
    if len(runs) != 1:
        notes.append("the program table of %s could not be placed: %d runs fit its shape" % (group, len(runs)))
        return
    names = rule.get("names") or ["%s%d" % (rule["numbered_names"], k) for k in range(len(runs[0]))]
    for name, (offset, length) in zip(names, runs[0]):
        if name is not None:
            found.setdefault(group, {})[name] = [offset, length]


def _place_dialogs(data, pe, group, rule, found, notes):
    for number in rule["dialogs"]:
        entry = _resource_entry(data, pe, 5, number)
        if entry is None:
            notes.append("the program's dialog %d (%s) could not be placed: it has none by that number"
                         % (number, group))
        else:
            found.setdefault(group, {})["d%d" % number] = [entry[0], entry[1], "dialog"]
    # (A dialog's init data (the lines its choices are filled with), named "i" and its number.)
    for number in rule.get("inits", []):
        entry = _resource_entry(data, pe, 240, number)
        if entry is None:
            notes.append("the program's dialog %d's init data (%s) could not be placed: it has none"
                         % (number, group))
        else:
            found.setdefault(group, {})["i%d" % number] = [entry[0], entry[1], "dialog"]


def _place_string_table_entry(data, pe, group, rule, found, notes):
    entry = _string_table_entry(data, pe, rule["string_table"])
    if entry is None:
        notes.append("the program text of %s could not be placed: the program's string table has no "
                     "entry %d" % (group, rule["string_table"]))
    else:
        found.setdefault(group, {})[rule["names"][0]] = [entry[0], entry[1], "utf-16"]


def _place_numbered_table(data, pe, group, rule, found, notes):
    # A table of the program's data placed by its shape: [stride, count] entries, each beginning with its
    # own number as a 16-bit word, 0 to count - 1; it must fit exactly one place.
    stride, count = rule["numbered"]
    places = []
    for _name, _start, raw, size, is_code in pe.sections:
        if is_code:
            continue
        end = raw + size - stride * count
        at = data.find(b"\x00\x00", raw, max(end, raw))
        while 0 <= at < end:
            if all(data[at + stride * k:at + stride * k + 2] == k.to_bytes(2, "little") for k in range(count)):
                places.append(at)
            at = data.find(b"\x00\x00", at + 1, end)
    if len(places) != 1:
        notes.append("the program table of %s could not be placed: %d places fit its shape" % (group, len(places)))
    else:
        found.setdefault(group, {})[rule["names"][0]] = [places[0], stride * count]


def _pick_beside_anchor(texts, rule, anchor, names, group, notes):
    """The texts lying straight after or before the anchor text, as many as the rule names; None with a note."""
    at = [i for i, (_o, t) in enumerate(texts) if t == anchor.encode("latin-1")]
    if len(at) != 1:
        notes.append("the program text of %s could not be placed: the name beside it was found %d times"
                     % (group, len(at)))
        return None
    first = at[0] + 1 if "after" in rule else at[0] - len(names)
    if first < 0 or first + len(names) > len(texts):
        notes.append("the program text of %s could not be placed: it would lie outside the program's text" % group)
        return None
    return texts[first:first + len(names)]


def _pick_by_shape(texts, rule, names, group, notes):
    """(names, texts) the rule's shape places, with any texts near or beside the shaped one; picked is None (with a
    note, unless the rule may lack the text) when it cannot place them."""
    shape = re.compile(rule["shape"].encode("latin-1"))
    fits = [i for i, entry in enumerate(texts) if shape.match(entry[1])]
    if rule.get("then"):
        # (Only a text the next ones of which fit these shapes, in order.)
        then = [re.compile(s.encode("latin-1")) for s in rule["then"]]
        fits = [i for i in fits if i + len(then) < len(texts)
                and all(t.match(texts[i + 1 + k][1]) for k, t in enumerate(then))]
    if rule.get("alike") and len(names) == 1 and fits and len({texts[i][1] for i in fits}) == 1:
        # (A rule for a text the program keeps several copies of: when every text that fits is the same
        # text, the first is taken.)
        fits = fits[:1]
    if rule.get("up_to") and 0 < len(fits) < len(names):
        # (A rule for programs of which some hold only the first of its texts: those it fits are
        # named in order, the rest left unplaced.)
        names = names[:len(fits)]
    if not fits and rule.get("may_lack"):
        # (A rule for texts some programs of the engine lack altogether: none placed, and no note.)
        return names, None
    if len(fits) != len(names):
        notes.append("the program text of %s could not be placed: %d texts fit its shape" % (group, len(fits)))
        return names, None
    picked = [texts[i] for i in fits]
    lead, trail = rule.get("lead", []), rule.get("trail", [])
    near_before, near_after = rule.get("near_before", []), rule.get("near_after", [])
    if near_before or near_after:
        if len(fits) != 1:
            notes.append("the program text beside %s could not be placed" % group)
            return names, None
        pairs = _near_texts(texts, fits[0], rule, near_before, near_after, names, picked)
        if pairs is None:
            notes.append("the program text beside %s could not be placed" % group)
            return names, None
        names = [n for n, _t in pairs]
        picked = [t for _n, t in pairs]
    elif lead or trail:
        at = fits[0]
        if len(fits) != 1 or at - len(lead) < 0 or at + 1 + len(trail) > len(texts):
            notes.append("the program text beside %s could not be placed" % group)
            return names, None
        names = list(lead) + list(names) + list(trail)
        picked = texts[at - len(lead):at + 1 + len(trail)]
    return names, picked


def _near_texts(texts, shaped, rule, near_before, near_after, names, picked):
    """(name, text) pairs of the texts near the shaped one and the shaped one itself, in the order they lie; None
    when one is not found.

    Each near text is found by a shape of its own: walking away from the shaped text (backward through
    "near_before", listed in the order they lie, forward through "near_after"), each is the first that fits its
    shape within "gap" texts of the one before. A name of None marks a text that is stepped over and not taken."""
    gap = rule.get("gap", 8)

    def walk(start, entries, step):
        at, out = start, []
        for entry_name, entry_shape in entries:
            entry_re = re.compile(entry_shape.encode("latin-1"))
            for k in range(1, gap + 2):
                i = at + step * k
                if not 0 <= i < len(texts):
                    return None
                if entry_re.match(texts[i][1]):
                    at = i
                    out.append((entry_name, texts[i]))
                    break
            else:
                return None
        return out

    before = walk(shaped, list(reversed(near_before)), -1)
    after = walk(shaped, near_after, 1)
    if before is None or after is None:
        return None
    return list(reversed(before)) + list(zip(names, picked)) + after


def _record_picked(group, rule, names, picked, utf16_lengths, found):
    # (A rule marked "cut" drops that many characters from the start of its shaped text: a text the scan reads
    # run on from the bytes of a number lying just before it.)
    cut = rule.get("cut", 0)
    for name, (offset, text) in zip(names, picked):
        if name is not None:
            trim = cut if name in rule["names"] else 0
            if rule.get("utf16") and offset in utf16_lengths:
                found.setdefault(group, {})[name] = [offset + 2 * trim, utf16_lengths[offset] - 2 * trim,
                                                     "utf-16"]
            else:
                found.setdefault(group, {})[name] = [offset + trim, len(text) - trim]


def _pointer_runs(data, pe, shape, least):
    """Runs of at least `least` 4-byte pointers in the program's data, each at a text (up to 128 characters) that fits
    `shape`; each run a list of (file offset, length) of its texts."""
    fits = re.compile(shape.encode("latin-1"))
    out = []
    for _name, _start, raw, size, is_code in pe.sections:
        if is_code:
            continue
        for phase in range(4):
            run = []
            for k in range(raw + phase, raw + size - 3, 4):
                address = struct.unpack_from("<I", data, k)[0]
                o = pe.offset(address)
                piece = None
                if o is not None and not pe.is_code(address):
                    end = data.find(b"\0", o, o + 128)
                    if end > o and fits.match(data[o:end]):
                        piece = (o, end - o)
                if piece is not None:
                    run.append(piece)
                    continue
                if len(run) >= least:
                    out.append(run)
                run = []
            if len(run) >= least:
                out.append(run)
    return out


def _version_string(data, pe, key):
    """(file offset, length in bytes) of the value of the string named `key` in the program's version resource
    (VS_VERSIONINFO, its StringFileInfo tables), UTF-16 without its ending; None if there is none."""
    entry = _resource_entry(data, pe, 16, 1)
    if entry is None:
        return None
    start, size = entry
    end = start + size

    def text_at(o):
        out = []
        while o + 2 <= end:
            unit = struct.unpack_from("<H", data, o)[0]
            o += 2
            if unit == 0:
                break
            out.append(chr(unit))
        return "".join(out), o

    def walk(o, stop, depth):
        while o + 6 <= stop:
            length, value_length, _kind = struct.unpack_from("<HHH", data, o)
            if length == 0:
                return None
            name, after = text_at(o + 6)
            value = (after + 3) & ~3
            if depth == 3 and name == key and value_length > 0:
                return value, 2 * (value_length - 1)
            if depth < 3:
                children = (value + (value_length if depth == 0 else 0) + 3) & ~3
                found = walk(children, o + length, depth + 1)
                if found:
                    return found
            o = (o + length + 3) & ~3
        return None

    try:
        # (Depth 0 the VS_VERSIONINFO, whose value is the fixed block; 1 StringFileInfo / VarFileInfo; 2 a string table;
        # 3 its strings.)
        return walk(start, end, 0)
    except struct.error:
        return None
