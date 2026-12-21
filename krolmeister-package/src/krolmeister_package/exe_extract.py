# Part of the Krolmeister Project (2019-2026).

"""Reply logic in a game's executable (DD-009, DD-011).

In the games up to Curse of Blackmoor Manor, the rules for which
story-dependent replies and goodbye lines a conversation offers are compiled
into the program. The program is packaged whole and unchanged; this module
finds where that code is, so the manifest can tell the engine. The engine
interprets the original machine code.

Nothing here is specific to one game. The routines are found by structure:

1. the program keeps tables of routine addresses, filled in by instructions
   of the form "store this routine's address in that slot";
2. a reply or goodbye routine fills in a record, including a 16-bit scene
   number, and then calls one routine to add it; the routine called right
   after such stores, most often, is the "add" routine;
3. neighboring slots whose routines add in the same way form a table. The
   table that adds most is the replies; the table whose slots follow it
   directly is the goodbyes. Both are indexed by the conversation's
   character, so they are of one size: a character with nothing to offer has
   a routine that only returns, or a slot never filled, anywhere in either.
4. the conditions test arrays indexed from a fixed base: the flags (indexed
   by the flag's number, so from a base 1000 elements before the table in
   the games that number flags from 1000) and the inventory. The program's
   variables are packed, so the base of an element tested is the nearest one
   below of which it is a whole element.

This holds for these programs: the 1999 program of Secrets Can Kill,
the 2004 program of Curse of Blackmoor Manor, and the 2000 program of Stay
Tuned for Danger, whose compiler fills the slots through a register, stores
the record's 16-bit values from registers and pads after a return with
"lea esi, [esi+0]" or "mov esi, esi"; and the programs of games 3 to 11.

An executable whose code is scrambled by a copy-protection wrapper cannot be
read this way. That is reported, and no attempt is made to unwrap it.
"""

import collections
import math
import struct
import zlib

_PROLOGUE = b"\x55\x8b\xec"  # push ebp; mov ebp, esp
# What follows a routine's last return: padding (int3, nop; "lea esi, [esi+0]" and "mov esi, esi" from Stay Tuned
# for Danger's compiler), or the next routine
_AFTER_RETURN = (b"\xcc", b"\x90", b"\x8d\x76\x00", b"\x8b\xf6", _PROLOGUE)
# A routine that only returns: "ret", or "push ebp; mov ebp, esp; pop ebp; ret"
_BARE_ROUTINES = (b"\xc3", b"\x55\x8b\xec\x5d\xc3")
_STORE_REACH = 48             # how far before a call a record's 16-bit stores are looked for
_LOAD_REACH = 32              # how far before a slot's store the register's load of the routine is looked for
_ROUTINE_REACH = 0x4000       # the longest a reply routine is taken to be
_TAIL_SLACK = 0x40            # bytes looked at after the last routine
_LARGEST_ARRAY = 8192         # no game has this many flags or items
_DIFFICULTY_RECORD = 113      # the action record type that sets the difficulty, in every chunk-script game
_CASE_REACH = 0x90            # bytes of a record's handling code looked at


class NoExtract(Exception):
    """The executable holds nothing to extract, or cannot be read. The message says why."""


# ---------------------------------------------------------------- the program's layout

class _Pe:
    def __init__(self, data):
        self.data = data
        if data[:2] != b"MZ" or len(data) < 0x40:
            raise NoExtract("it is not a Windows program")
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        if data[pe:pe + 4] != b"PE\0\0":
            raise NoExtract("it is not a Windows program")
        count = struct.unpack_from("<H", data, pe + 6)[0]
        optional = struct.unpack_from("<H", data, pe + 20)[0]
        if struct.unpack_from("<H", data, pe + 24)[0] != 0x10B:
            raise NoExtract("it is not a 32-bit program")
        self.base = struct.unpack_from("<I", data, pe + 24 + 28)[0]
        self.sections = []  # (name, address, raw offset, raw size, is code)
        self.spans = []     # (address, size in memory, is code)
        for i in range(count):
            o = pe + 24 + optional + i * 40
            name = data[o:o + 8].rstrip(b"\0").decode("latin-1")
            _vsize, rva, rsize, raw = struct.unpack_from("<4I", data, o + 8)
            flags = struct.unpack_from("<I", data, o + 36)[0]
            self.sections.append((name, self.base + rva, raw, rsize, bool(flags & 0x20)))
            self.spans.append((self.base + rva, max(_vsize, rsize), bool(flags & 0x20)))

    def offset(self, address):
        for _name, start, raw, size, _code in self.sections:
            if start <= address < start + size:
                return raw + address - start
        return None

    def address(self, offset):
        for _name, start, raw, size, _code in self.sections:
            if raw <= offset < raw + size:
                return start + offset - raw
        return None

    def is_code(self, address):
        return any(code and start <= address < start + size for _n, start, _r, size, code in self.sections)

    def is_variable(self, address):
        """True if `address` lies in the program's data, initialized or not."""
        return any(not code and start <= address < start + size for start, size, code in self.spans)

    def cstring_end(self, address):
        """End address (after the NUL) of a short printable string at `address`, or None."""
        o = self.offset(address)
        if o is None:
            return None
        end = self.data.find(b"\0", o, o + 96)
        if end <= o or any(c < 32 or c > 126 for c in self.data[o:end]):
            return None
        return address + (end - o) + 1


def _entropy(block):
    if not block:
        return 0.0
    counts = collections.Counter(block)
    total = len(block)
    return -sum(n / total * math.log2(n / total) for n in counts.values())


def is_wrapped(data):
    """True if the program's code is scrambled by a protection wrapper."""
    pe = _Pe(data)
    code = [s for s in pe.sections if s[4] and s[3]]
    if not code:
        return True
    _name, _start, raw, size, _c = code[0]
    return _entropy(data[raw:raw + size]) > 7.5


# ---------------------------------------------------------------- reply logic

def _call_sites(pe, start, end):
    """(site address, target address) of every direct call in [start, end), by byte scan."""
    o0 = pe.offset(start)
    data = pe.data
    out = []
    for i in range(o0, o0 + (end - start) - 4):
        if data[i] == 0xE8:
            out.append((start + (i - o0), (start + (i - o0) + 5 + struct.unpack_from("<i", data, i + 1)[0]) & 0xFFFFFFFF))
    return out


def _single_values_read(pe, o0, o1, arrays):
    """Addresses of single values (not array elements) that the code in [o0, o1) reads, with their sizes.

    Found by byte pattern, so a chance match is possible; callers must treat
    more than one result as "cannot tell".
    """
    data = pe.data
    found = {}

    def note(address, size):
        if not pe.is_variable(address):
            return
        if any(base <= address < base + stride * count for base, stride, count in arrays):
            return
        found[address] = size

    for i in range(o0, o1 - 8):
        b0, b1, b2 = data[i], data[i + 1], data[i + 2]
        if b0 == 0x0F and b1 in (0xB6, 0xB7, 0xBE, 0xBF) and (b2 & 0xC7) == 0x05:
            note(struct.unpack_from("<I", data, i + 3)[0], 2 if b1 & 1 else 1)  # movsx/movzx reg, [address]
        elif b0 == 0x66 and b1 == 0x83 and b2 == 0x3D:
            note(struct.unpack_from("<I", data, i + 3)[0], 2)                   # cmp word ptr [address], value
        elif b0 == 0x80 and b1 == 0x3D:
            note(struct.unpack_from("<I", data, i + 2)[0], 1)                   # cmp byte ptr [address], value
    return found


def _record_handlers(pe, record_type):
    """Start addresses of the code each two-level switch in the program runs for `record_type`.

    The compiler turns a large "switch (type)" into: subtract the lowest type,
    look the result up in a table of bytes, and jump through a table of
    addresses. The record loader and the record runner are both such switches.
    """
    data = pe.data
    code = [sec for sec in pe.sections if sec[4]][0]
    _name, code_start, code_raw, code_size, _c = code
    out = []
    i = code_raw
    end = code_raw + code_size - 13
    while True:
        i = data.find(b"\xff\x24", i, end)
        if i < 0:
            break
        i += 1
        jump = i - 1
        if (data[jump + 2] & 0xC7) != 0x85 or data[jump - 6] != 0x8A or (data[jump - 5] & 0xC0) != 0x80:
            continue  # not "mov reg8, [reg + bytes]; jmp [reg*4 + addresses]"
        byte_table = struct.unpack_from("<I", data, jump - 4)[0]
        address_table = struct.unpack_from("<I", data, jump + 3)[0]
        lowest = None
        for back in range(jump - 7, jump - 64, -1):
            if data[back] == 0x83 and data[back + 1] in (0xE8, 0xE9, 0xEA):  # sub eax/ecx/edx, value
                lowest = data[back + 2]
                break
        if lowest is None or record_type < lowest:
            continue
        bo = pe.offset(byte_table + record_type - lowest)
        if bo is None:
            continue
        ao = pe.offset(address_table + 4 * data[bo])
        if ao is None:
            continue
        target = struct.unpack_from("<I", data, ao)[0]
        if code_start <= target < code_start + code_size:
            out.append(target)
    return out


def _difficulty_from_record(pe):
    """The addresses the program stores a 16-bit value to when it handles the set-difficulty record."""
    data = pe.data
    found = set()
    for handler in _record_handlers(pe, _DIFFICULTY_RECORD):
        o = pe.offset(handler)
        for i in range(o, o + _CASE_REACH):
            if data[i] == 0x66 and data[i + 1] == 0x89 and (data[i + 2] & 0xC7) == 0x05:  # mov word ptr [address], reg
                address = struct.unpack_from("<I", data, i + 3)[0]
            elif data[i] == 0x66 and data[i + 1] == 0xA3:  # mov word ptr [address], ax
                address = struct.unpack_from("<I", data, i + 2)[0]
            else:
                continue
            if pe.is_variable(address):
                found.add(address)
                break  # the first store in the handler is the record's first field
    return found


def _resolve(pe, target):
    """Follow jump stubs ("jmp routine") to the routine itself."""
    data = pe.data
    for _ in range(3):
        o = pe.offset(target)
        if o is None or not pe.is_code(target) or data[o] != 0xE9:
            break
        target = (target + 5 + struct.unpack_from("<i", data, o + 1)[0]) & 0xFFFFFFFF
    return target


def _routine_end(pe, start, limit):
    """Where the routine at `start` stops: after its return, or at `limit` if that comes first."""
    data = pe.data
    o = pe.offset(start)
    best = None
    for follower in _AFTER_RETURN:
        at = data.find(b"\xc3" + follower, o, o + _ROUTINE_REACH)
        if at >= 0 and (best is None or at < best):
            best = at
    return min(pe.address(best) + 1 if best is not None else start + _ROUTINE_REACH, limit)


def _callee_pops(pe, target, sites):
    """How many bytes of arguments the routine at `target` removes from the stack itself."""
    data = pe.data
    cleaned_by_caller = sum(1 for site in sites if data[pe.offset(site) + 5:pe.offset(site) + 7] == b"\x83\xc4")
    if cleaned_by_caller * 2 >= len(sites):
        return 0
    o = pe.offset(target)
    best = None
    for follower in _AFTER_RETURN:
        i = o
        while True:  # "ret N" and then padding or the next routine
            i = data.find(b"\xc2", i, o + 0x2000)
            if i < 0:
                break
            if data[i + 2] == 0 and data[i + 3:i + 3 + len(follower)] == follower:
                if best is None or i < best[0]:
                    best = (i, data[i + 1])
                break
            i += 1
    if best is None:
        raise NoExtract("its reply routines are called in a way this tool does not recognize")
    return best[1]


def _addresses_tested(pe, o0, o1):
    """Fixed addresses that the code in [o0, o1) compares or loads, found by byte pattern."""
    data = pe.data
    plain = (0x05, 0x0D, 0x15, 0x1D, 0x25, 0x2D, 0x35, 0x3D)  # "[address]" with each register
    out = []
    for i in range(o0, o1 - 7):
        b0, b1 = data[i], data[i + 1]
        if b0 == 0x83 and b1 == 0x3D:                       # cmp dword ptr [address], value
            out.append(struct.unpack_from("<I", data, i + 2)[0])
        elif b0 in (0x39, 0x3B, 0x8B) and b1 in plain:      # cmp [address], reg; cmp/mov reg, [address]
            out.append(struct.unpack_from("<I", data, i + 2)[0])
        elif b0 == 0xA1:                                    # mov eax, [address]
            out.append(struct.unpack_from("<I", data, i + 1)[0])
    return [a for a in out if pe.is_variable(a)]


def _bare(pe, routine):
    """True if the routine at `routine` does nothing but return (a character with nothing to offer): one of the plain
    forms, or a routine that calls nothing before its return (one form clears its locals and returns)."""
    o = pe.offset(routine)
    if o is None:
        return False
    if any(pe.data[o:o + len(form)] == form for form in _BARE_ROUTINES):
        return True
    if pe.data[o:o + len(_PROLOGUE)] != _PROLOGUE:
        return False
    ret = min((at for at in (pe.data.find(b"\xc3" + f, o, o + 0x100) for f in _AFTER_RETURN) if at >= 0), default=-1)
    return ret >= 0 and not any(pe.is_code(target) for _site, target in _call_sites(pe, routine, routine + (ret - o)))


def _tables_of_one_size(pe, slots, adds, replies):
    """The goodbye table, when the reply and goodbye tables are found to be of one size, or None.

    Both tables are indexed by the conversation's character, so they hold as many slots each. A character with nothing
    to offer has a routine that only returns, or a slot the program never fills (Ghost Dogs of Moon Lake), given as 0;
    either may stand anywhere in either table, but two unfilled slots in a row end the tables. The neighboring slots
    around the replies' own, each a routine that adds or does nothing, or unfilled, are split in half: in the first,
    every routine that adds adds as the replies do; in the second, all in one other way, the goodbyes'. The replies are
    then the first half. When the slots do not split so, None (the caller then looks for the goodbyes after the
    reply table).
    """
    def member(slot):
        return slot in slots and (slots[slot] in adds or _bare(pe, slots[slot]))

    def unfilled(slot):
        o = pe.offset(slot)
        return slot not in slots and pe.is_variable(slot) and (o is None or pe.data[o:o + 4] == b"\0\0\0\0")

    first = replies["slot"]
    while member(first - 4) or (unfilled(first - 4) and member(first - 8)):
        first -= 4
    run = []
    slot = first
    while member(slot) or (unfilled(slot) and member(slot + 4)):
        run.append(slots[slot] if slot in slots else 0)
        slot += 4
    half = len(run) // 2
    if len(run) % 2 or first + 4 * half < replies["slot"] + 4 * len(replies["routines"]):
        return None
    if any(adds[r] != replies["add"] for r in run[:half] if r in adds):
        return None
    ways = {adds[r] for r in run[half:] if r in adds}
    if len(ways) != 1 or replies["add"] in ways:
        return None
    replies["slot"], replies["routines"] = first, run[:half]
    return {"slot": first + 4 * half, "routines": run[half:], "add": ways.pop()}


def analyze(data):
    """Work out where the reply logic is. Returns the "exe" section of the manifest, without the file path.

    Raises NoExtract when there is none or the program cannot be read.
    """
    pe = _Pe(data)
    if is_wrapped(data):
        raise NoExtract("its code is scrambled by a copy-protection wrapper; an executable from an original disc is needed")
    code = [sec for sec in pe.sections if sec[4]][0]
    _name, code_start, code_raw, code_size, _c = code
    code_end = code_start + code_size

    # 1. Slots that are given a routine's address: "mov dword ptr [slot], routine".
    slots = {}
    i = code_raw
    while True:
        i = data.find(b"\xc7\x05", i, code_raw + code_size - 10)
        if i < 0:
            break
        slot, value = struct.unpack_from("<II", data, i + 2)
        if pe.is_code(value) and pe.is_variable(slot):
            slots[slot] = _resolve(pe, value)
        i += 1
    # The same through a register (Stay Tuned for Danger's compiler): "mov reg, routine", then
    # "mov dword ptr [slot], reg".
    for i in range(code_raw, code_raw + code_size - 6):
        if data[i] == 0xA3:                                   # mov [slot], eax
            reg, slot = 0, struct.unpack_from("<I", data, i + 1)[0]
        elif data[i] == 0x89 and (data[i + 1] & 0xC7) == 0x05:  # mov [slot], reg
            reg, slot = (data[i + 1] >> 3) & 7, struct.unpack_from("<I", data, i + 2)[0]
        else:
            continue
        if slot in slots or not pe.is_variable(slot):
            continue
        # the nearest load of that register with a routine's address (a byte scan: a matching byte inside another
        # instruction gives no routine's address and is passed over)
        for back in range(i - 5, max(i - _LOAD_REACH, code_raw) - 1, -1):
            if data[back] == 0xB8 + reg:
                value = struct.unpack_from("<I", data, back + 1)[0]
                if pe.is_code(value):
                    slots[slot] = _resolve(pe, value)
                    break
    starts = sorted(set(slots.values()))

    # 2. For each such routine, the routine it calls after filling in a record.
    callers = {}  # routine -> [(call site, target)]
    ends = {}
    adds = {}
    for n, start in enumerate(starts):
        end = _routine_end(pe, start, starts[n + 1] if n + 1 < len(starts) else code_end)
        inside = [(site, _resolve(pe, target)) for site, target in _call_sites(pe, start, end)
                  if code_start <= target < code_end]
        inside = [(site, target) for site, target in inside if code_start <= target < code_end]
        first = pe.offset(start)
        # a 16-bit value was stored just before, within this routine: an immediate; failing any, a register's
        # (Stay Tuned for Danger's compiler)
        for stores in ((b"\x66\xc7",), (b"\x66\xc7", b"\x66\x89")):
            tally = collections.Counter()
            for site, target in inside:
                o = pe.offset(site)
                near = max(o - _STORE_REACH, first)
                if any(data.find(store, near, o) >= 0 for store in stores):
                    tally[target] += 1
            if tally:
                break
        if tally:
            adds[start] = tally.most_common(1)[0][0]
            callers[start] = inside
            ends[start] = end

    # 3. Tables: neighboring slots whose routines add in the same way.
    tables = []
    for slot in sorted(s for s, r in slots.items() if r in adds):
        routine = slots[slot]
        last = tables[-1] if tables else None
        if last and slot == last["slot"] + 4 * len(last["routines"]) and adds[routine] == last["add"]:
            last["routines"].append(routine)
        else:
            tables.append({"slot": slot, "routines": [routine], "add": adds[routine]})
    for table in tables:
        table["sites"] = [s for r in table["routines"] for s, t in callers[r] if t == table["add"]]
    tables = [t for t in tables if len(t["routines"]) >= 2 and len(t["sites"]) >= 2 * len(t["routines"])]
    if not tables:
        raise NoExtract("it does not contain reply logic in a form this tool recognizes")
    replies = max(tables, key=lambda t: len(t["sites"]))
    goodbyes = _tables_of_one_size(pe, slots, adds, replies)
    if goodbyes is not None:
        replies["sites"] = [s for r in replies["routines"] for s, t in callers.get(r, []) if t == replies["add"]]
    else:
        after = replies["slot"] + 4 * len(replies["routines"])
        # (A character with no goodbye has a routine that only returns; the table goes on past it: Stay Tuned for
        # Danger's last two slots are one that returns and Mattie's.)
        bare = []
        for slot in sorted(s for s, r in slots.items() if (r in adds or _bare(pe, r)) and s >= after):
            if slot != after + 4 * ((len(goodbyes["routines"]) if goodbyes else 0) + len(bare)):
                break
            routine = slots[slot]
            if routine not in adds:
                if goodbyes is None:
                    break
                bare.append(routine)
                continue
            if goodbyes is not None and adds[routine] != goodbyes["add"]:
                break
            if goodbyes is None:
                goodbyes = {"slot": slot, "routines": [], "add": adds[routine]}
            goodbyes["routines"] += bare + [routine]
            bare = []
    if goodbyes:
        goodbyes["sites"] = [s for r in goodbyes["routines"] for s, t in callers.get(r, []) if t == goodbyes["add"]]
        # A goodbye routine begins by asking for a random number, to vary where it leads.
        firsts = collections.Counter(callers[r][0][1] for r in goodbyes["routines"]
                                     if callers.get(r) and callers[r][0][0] - r < 0x20 and callers[r][0][1] != goodbyes["add"])
        goodbyes["random"] = firsts.most_common(1)[0][0] if firsts else None

    # 4. The helper that fetches a reply's text: the other routine the reply routines call throughout.
    others = collections.Counter(t for r in replies["routines"] for _s, t in callers.get(r, []) if t != replies["add"])
    lookup = None
    if others and others.most_common(1)[0][1] * 2 >= len(replies["sites"]):
        lookup = others.most_common(1)[0][0]
    lookup_sites = [s for r in replies["routines"] for s, t in callers.get(r, []) if t == lookup]

    kept = [r for r in replies["routines"] + (goodbyes["routines"] if goodbyes else []) if r in ends]
    o0 = pe.offset(min(kept))
    o1 = pe.offset(max(kept)) + (ends[max(kept)] - max(kept))

    # 5. Where the conditions look: arrays of 4-byte values indexed from a fixed base.
    bases = collections.Counter()
    for i in range(code_raw + 1, code_raw + code_size - 6):
        if (data[i] & 0xC7) == 0x04 and (data[i + 1] & 0xC7) == 0x85:
            base = struct.unpack_from("<I", data, i + 2)[0]
            if pe.is_variable(base):
                bases[base] += 1
    bases = sorted(b for b, n in bases.items() if n >= 2)
    used = collections.defaultdict(set)
    for address in _addresses_tested(pe, o0, o1):
        # the nearest base below of which the address is a whole element (the program's structures are packed, so
        # an array of another alignment may lie between a table's base and the elements tested)
        below = [b for b in bases if b <= address and (address - b) % 4 == 0]
        if below:
            used[below[-1]].add((address - below[-1]) // 4)
    used = {base: indices for base, indices in used.items() if max(indices) < _LARGEST_ARRAY}
    arrays = {base: indices for base, indices in used.items() if len(indices) >= 3}
    if not arrays:
        raise NoExtract("its reply routines test nothing this tool can place")
    # The flags are the array the conditions look at most; a second array is the inventory, which the routines may
    # look at in one element only (Message in a Haunted Mansion, The Final Scene).
    ranked = sorted(arrays, key=lambda b: -len(arrays[b]))
    if len(ranked) == 1 and len(used) > 1:
        rest = sorted((b for b in used if b != ranked[0]), key=lambda b: -len(used[b]))
        ranked.append(rest[0])
        arrays[rest[0]] = used[rest[0]]
    storage = [{"kind": "flags", "address": ranked[0], "stride": 4, "count": max(arrays[ranked[0]]) + 1}]
    if len(ranked) > 1:
        storage.append({"kind": "items", "address": ranked[1], "stride": 4, "count": max(arrays[ranked[1]]) + 1})
    storage.sort(key=lambda row: row["address"])

    # 6. The difficulty setting: one value, found two independent ways. It is
    #    recorded only when both ways agree on a single address.
    spans = [(row["address"], row["stride"], row["count"]) for row in storage]
    read_alone = _single_values_read(pe, o0, o1, spans)
    written = _difficulty_from_record(pe)
    notes = []
    if len(read_alone) == 1 and written == set(read_alone):
        (address, size), = read_alone.items()
        storage.append({"kind": "difficulty", "address": address, "stride": size, "count": 1})
    elif read_alone:
        notes.append("the difficulty setting could not be placed: the reply routines read %d single value(s) (%s) and "
                     "the set-difficulty record stores to %d (%s)" % (
                         len(read_alone), ", ".join("%#x" % a for a in sorted(read_alone)) or "none",
                         len(written), ", ".join("%#x" % a for a in sorted(written)) or "none"))

    return {
        "source": {"size": len(data), "crc32": "%08x" % zlib.crc32(data)},
        "notes": notes,
        "sections": [{"name": name, "address": start, "file_offset": raw, "size": size}
                     for name, start, raw, size, _code in pe.sections if size],
        "lookup": lookup,
        "lookup_pops": _callee_pops(pe, lookup, lookup_sites) if lookup is not None else 0,
        "replies": {"routines": replies["routines"], "add": replies["add"],
                    "add_pops": _callee_pops(pe, replies["add"], replies["sites"])},
        "goodbyes": ({"routines": goodbyes["routines"], "add": goodbyes["add"],
                      "add_pops": _callee_pops(pe, goodbyes["add"], goodbyes["sites"]), "random": goodbyes["random"]}
                     if goodbyes else None),
        "storage": storage,
    }


# ---------------------------------------------------------------- the manifest section

def extract(data, name):
    """Returns (manifest section, [(package path, bytes)]) for the program file called `name`.

    The program is packaged whole and unchanged. The section says where its
    parts load in memory and where the routines of interest begin.
    """
    section = analyze(data)
    section["file"] = "exe/" + name
    return section, [(section["file"], data)]
