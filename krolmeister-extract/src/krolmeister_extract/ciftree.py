# Part of the Krolmeister Project (2019-2026).

"""CIF tree archives (`CIFTREE.DAT`, `PROMOTREE.DAT`, `PUI_*.DAT`, `*.CAL`).

Two unrelated layouts share the name:

* **Hashed trees** (`CIF TREE WayneSikes` / `CIF TREE HerInteractive`, file
  versions 2.0 to 2.3). A header, a 1024-bucket hash table, a block of info
  records, then the LZSS-compressed payloads in record order. Version 2.0
  (the first game) has 38-byte records with 9-byte names and no header
  flags word; later versions have 94-byte records with 33-byte names, but
  for the second game's 2.1 tree, 70-byte records with 9-byte names. In the
  2.1 trees of games 2 to 5 the record's fields may be in a rects-first
  order (the rectangles first, the offset after the picture fields, the hash
  chain's next entry last); an entry is read so when its standard offset is not
  where its payload should be, and is written back the same way.
* **Flat trees** (`CIF FILE HerInteractive`, version 3). Whole CIF files
  concatenated after a 28-byte magic, followed by a name/offset table and
  its size.

`CifTree.parse` reads either; `build` writes the same bytes back.
"""

import os
import struct

from . import image, lzss
from .util import (FileNamer, FormatError, compress_many, join_name, read_file, read_manifest, split_name,
                   write_file, write_manifest)

HASH_BUCKETS = 1024
NO_ENTRY = 0xFFFF
INFO_SIZE = 94
NAME_SIZE = 33
TABLE_OFFSET = 0x20
INFO_OFFSET = TABLE_OFFSET + HASH_BUCKETS * 2

FLAT_MAGIC = b"CIF FILE HerInteractive\0\x03\0\0\0"
CIF_HEADER_SIZE = 48

TYPE_IMAGE = 2
TYPE_SCRIPT = 3

_INFO_TAIL = struct.Struct("<HIH4i4iHHHBBIIIB")
_INFO_TAIL_20 = struct.Struct("<HHHHBBIIIIBH")
# The rects-first order of the same 61 bytes (version 2.1 trees of the first games): the rectangles after the index,
# the offset after the picture fields, the next entry of the hash chain last, as version 2.0 has them.
_INFO_TAIL_RECTS_FIRST = struct.Struct("<H4i4iHHHBBIIIIBH")
SHORT_NAME_SIZE = 9


class _Layout:
    """Where things sit in a hashed tree of a given minor version.

    Version 2.1 trees come in two entry sizes: 94 bytes (33-byte names) and, in the second game, 70 (9-byte names,
    told by where the first payload starts). Their entries are laid out in the standard order or the rects-first one; the
    games 3 to 5 mix the two within one tree (see `CifTree._parse_hashed`).
    """

    def __init__(self, minor, name_size=None):
        self.version_20 = minor == 0  # (a version 2.0 tree: 38-byte entries, 9-byte names, no header flags word)
        self.name_size = 9 if self.version_20 else (name_size or NAME_SIZE)
        self.header = struct.Struct("<HHH" if self.version_20 else "<HHHH")  # major, minor, count[, flags]
        self.table_offset = 0x18 + self.header.size
        self.info_size = self.name_size + (_INFO_TAIL_20 if self.version_20 else _INFO_TAIL).size
        self.info_offset = self.table_offset + HASH_BUCKETS * 2

    def unpack(self, rec, rects_first=False):
        """Returns index, offset, next, src, dest, width, pitch, height, depth, comp, size, size2, stored, type."""
        if self.version_20:
            index, width, pitch, height, depth, comp, offset, size, size2, stored, kind, nxt = \
                _INFO_TAIL_20.unpack_from(rec, self.name_size)
            return index, offset, nxt, None, None, width, pitch, height, depth, comp, size, size2, stored, kind
        if rects_first:
            f = _INFO_TAIL_RECTS_FIRST.unpack_from(rec, self.name_size)
            return (f[0], f[14], f[19], list(f[1:5]), list(f[5:9])) + f[9:14] + f[15:19]
        f = _INFO_TAIL.unpack_from(rec, self.name_size)
        return (f[0], f[1], f[2], list(f[3:7]), list(f[7:11])) + f[11:20]

    def pack(self, index, offset, nxt, info, size, stored, rects_first=False):
        if self.version_20:
            return _INFO_TAIL_20.pack(index, info["width"], info["pitch"], info["height"], info["depth"], info["comp"],
                                      offset, size, info.get("size2", 0), stored, info["type"], nxt)
        if rects_first:
            return _INFO_TAIL_RECTS_FIRST.pack(index, *info["src"], *info["dest"], info["width"],
                                               info["pitch"], info["height"], info["depth"], info["comp"], offset,
                                               size, info.get("size2", 0), stored, info["type"], nxt)
        return _INFO_TAIL.pack(index, offset, nxt, *info["src"], *info["dest"], info["width"], info["pitch"],
                               info["height"], info["depth"], info["comp"], size, info.get("size2", 0), stored,
                               info["type"])

    def is_rects_first(self, rec, cursor):
        """Whether an entry of a version 2.1 tree is in the rects-first order: its standard offset is not where the
        payload should be (`cursor`), and it is not an empty standard entry."""
        if self.version_20:
            return False
        f = _INFO_TAIL.unpack_from(rec, self.name_size)
        return not (f[1] == cursor or (f[16] == 0 and f[18] == 0))


def _name_size_of(buf, minor, count):
    """The name size of a hashed tree's entries: 33, or 9 when the first payload starts where 70-byte entries
    (version 2.1 of the second game) would put it and not where 94-byte ones would."""
    if minor == 0:
        return 9
    info = _Layout(minor).info_offset
    if count == 0 or len(buf) < info + 94:
        return NAME_SIZE
    wide = bytes(buf[info:info + 94])
    narrow = bytes(buf[info:info + 70])
    if (_INFO_TAIL.unpack_from(wide, NAME_SIZE)[1] == info + count * 94
            or _INFO_TAIL_RECTS_FIRST.unpack_from(wide, NAME_SIZE)[14] == info + count * 94):
        return NAME_SIZE
    if _INFO_TAIL_RECTS_FIRST.unpack_from(narrow, SHORT_NAME_SIZE)[14] == info + count * 70:
        return SHORT_NAME_SIZE
    return NAME_SIZE


def guess_extension(data, cif_type):
    """Pick a file extension for an unpacked payload from its content."""
    if data[:8] == b"\x89PNG\r\n\x1a\n":
        return ".png"
    if data[:4] == b"\x1bLua":
        return ".luac"
    if data[:6] == b"XSHEET":
        return ".xsheet"
    if data[:4] == b"DATA":
        return ".iff"
    if cif_type == TYPE_IMAGE:
        # Version 2.3 trees store images as uncompressed true-color TGA.
        if len(data) >= 18 and data[:3] == b"\0\0\x02" and data[16] in (16, 24, 32):
            width, height = struct.unpack_from("<HH", data, 12)
            if len(data) == 18 + width * height * data[16] // 8:
                return ".tga"
        return ".pixels"
    return ".bin"


class Entry:
    """One file inside a tree.

    `info` holds every stored field that is not derived from the payload.
    `data` is the decoded payload; it is read lazily from the source buffer
    and can be replaced by assigning to it.
    """

    def __init__(self, name, info, source=None, data=None):
        self.name = name
        self.info = info
        self._source = source  # (buffer, offset, stored_size, unpacked_size, compressed)
        self._data = data

    @property
    def stored(self):
        """The payload exactly as stored in the source archive, or None."""
        if self._source is None:
            return None
        buf, off, stored_size, _, _ = self._source
        return bytes(buf[off:off + stored_size])

    @property
    def data(self):
        if self._data is None:
            buf, off, stored_size, size, compressed = self._source
            raw = bytes(buf[off:off + stored_size])
            self._data = lzss.decompress(raw, size) if compressed else raw
        return self._data

    @data.setter
    def data(self, value):
        self._data = bytes(value)
        self._source = None


class CifTree:
    def __init__(self, kind, meta, entries):
        self.kind = kind  # "hashed" or "flat"
        self.meta = meta
        self.entries = entries

    # ── parsing ──────────────────────────────────────────────────────────

    @classmethod
    def parse(cls, buf):
        if buf[:8] == b"CIF TREE":
            return cls._parse_hashed(buf)
        if buf[:len(FLAT_MAGIC)] == FLAT_MAGIC:
            return cls._parse_flat(buf)
        raise FormatError("not a CIF tree: %r" % bytes(buf[:24]))

    @classmethod
    def _parse_hashed(cls, buf):
        magic, magic_tail = split_name(bytes(buf[:0x18]))
        minor = struct.unpack_from("<H", buf, 0x1A)[0]
        count = struct.unpack_from("<H", buf, 0x1C)[0]
        layout = _Layout(minor, _name_size_of(buf, minor, count))
        head = layout.header.unpack_from(buf, 0x18)
        major = head[0]
        flags = head[3] if len(head) > 3 else None
        INFO_OFFSET, INFO_SIZE = layout.info_offset, layout.info_size
        table = struct.unpack_from("<%dH" % HASH_BUCKETS, buf, layout.table_offset)
        entries = []
        nexts = []
        cursor = INFO_OFFSET + count * INFO_SIZE
        for n in range(count):
            rec = bytes(buf[INFO_OFFSET + n * INFO_SIZE:INFO_OFFSET + (n + 1) * INFO_SIZE])
            name, tail = split_name(rec[:layout.name_size])
            # (Games 3 to 5: per entry, the standard order when its offset is where the payload should be or the entry
            # is empty, otherwise the rects-first order; the second game's entries are all rects-first.)
            rects_first = layout.is_rects_first(rec, cursor)
            (index, offset, nxt, src, dest, width, pitch, height, depth, comp, size, size2, stored_size,
             kind) = layout.unpack(rec, rects_first)
            info = {"type": kind, "width": width, "pitch": pitch, "height": height, "depth": depth, "comp": comp}
            if rects_first:
                info["layout"] = "rects-first"
            if src is not None:
                info["src"], info["dest"] = src, dest
            if tail is not None:
                info["name_tail"] = tail
            if index != n:
                info["index"] = index
            if size2:
                info["size2"] = size2
            if stored_size == 0 and size == 0:
                if offset != cursor:
                    info["offset"] = offset
                entry = Entry(name, info, data=b"")
            else:
                if offset != cursor:
                    raise FormatError("entry %r at %#x, expected %#x" % (name, offset, cursor))
                compressed = True
                if stored_size == size:
                    # Could be stored raw. Trust the stream: a raw copy only
                    # decodes to the right length by coincidence.
                    try:
                        compressed = lzss.consumed(bytes(buf[offset:offset + stored_size]), size) == stored_size
                    except (ValueError, IndexError):
                        compressed = False
                if not compressed:
                    info["stored"] = "raw"
                entry = Entry(name, info, source=(buf, offset, stored_size, size, compressed))
                cursor = offset + stored_size
            entries.append(entry)
            nexts.append(nxt)
        if cursor != len(buf):
            raise FormatError("%d bytes after the last payload" % (len(buf) - cursor))

        meta = {
            "format": "ciftree-hashed",
            "magic": magic,
            "version": [major, minor],
        }
        if flags is not None:
            meta["flags"] = flags
        if not layout.version_20 and layout.name_size != NAME_SIZE:
            meta["name_size"] = layout.name_size
        if magic_tail is not None:
            meta["magic_tail"] = magic_tail
        chains = _read_chains(table, nexts)
        if chains == _sum_hash_chains([e.name for e in entries]):
            meta["hash"] = "sum"
        elif all(chain == sorted(chain) for chain in chains.values()):
            # Chains run in entry order, so a bucket number per entry is enough.
            meta["hash"] = "bucket"
            for bucket, chain in chains.items():
                for n in chain:
                    entries[n].info["bucket"] = bucket
        else:
            meta["hash"] = "explicit"
            meta["chains"] = {str(b): c for b, c in sorted(chains.items())}
        tree = cls("hashed", meta, entries)
        if tree._build_index([e._source[2] if e._source else 0 for e in entries]) != bytes(buf[:INFO_OFFSET + count * INFO_SIZE]):
            raise FormatError("index block does not rebuild exactly")
        return tree

    @classmethod
    def _parse_flat(cls, buf):
        total = len(buf)
        index_size = struct.unpack_from("<I", buf, total - 4)[0]
        table_size = index_size - 4
        count_offset = total - 4 - table_size - 4
        if count_offset < len(FLAT_MAGIC):
            raise FormatError("flat tree index is larger than the file")
        count = struct.unpack_from("<I", buf, count_offset)[0]
        if count == 0 or table_size % count:
            raise FormatError("flat tree table of %d bytes does not divide into %d entries" % (table_size, count))
        entry_size = table_size // count
        name_size = entry_size - 4
        table_offset = count_offset + 4
        rows = []
        for n in range(count):
            row = bytes(buf[table_offset + n * entry_size:table_offset + (n + 1) * entry_size])
            name, tail = split_name(row[:name_size])
            rows.append((name, tail, struct.unpack_from("<I", row, name_size)[0]))
        entries = []
        cursor = len(FLAT_MAGIC)
        for n, (name, tail, offset) in enumerate(rows):
            if offset != cursor:
                raise FormatError("entry %r at %#x, expected %#x" % (name, offset, cursor))
            end = rows[n + 1][2] if n + 1 < count else count_offset
            if bytes(buf[offset:offset + len(FLAT_MAGIC)]) != FLAT_MAGIC:
                raise FormatError("entry %r does not start with a CIF header" % name)
            cif_type, a, b, c, size = struct.unpack_from("<5I", buf, offset + len(FLAT_MAGIC))
            body = offset + CIF_HEADER_SIZE
            if body + size > end:
                raise FormatError("entry %r overruns the next entry" % name)
            info = {"type": cif_type, "header": [a, b, c]}
            if tail is not None:
                info["name_tail"] = tail
            if body + size != end:
                info["slack"] = bytes(buf[body + size:end]).hex()
            entries.append(Entry(name, info, source=(buf, body, size, size, False)))
            cursor = end
        meta = {"format": "ciftree-flat", "name_size": name_size}
        return cls("flat", meta, entries)

    # ── building ─────────────────────────────────────────────────────────

    def build(self, recompress=False, jobs=1):
        """Serialize the tree.

        Payloads read from an archive are copied as stored unless
        `recompress` is set, which runs every payload through the compressor
        again. Payloads that were assigned are always compressed.
        """
        if self.kind == "flat":
            return self._build_flat()
        return self._build_hashed(recompress, jobs)

    def _build_hashed(self, recompress, jobs):
        stored = [None] * len(self.entries)
        todo = []
        for n, e in enumerate(self.entries):
            if e.info.get("stored") == "raw":
                stored[n] = e.data
            elif not recompress and e.stored is not None:
                stored[n] = e.stored
            elif not e.data:
                stored[n] = b""
            else:
                todo.append(n)
        for n, packed in zip(todo, compress_many((self.entries[n].data for n in todo), jobs)):
            stored[n] = packed
        return self._build_index([len(s) for s in stored]) + b"".join(stored)

    def _build_index(self, stored_sizes):
        meta = self.meta
        count = len(self.entries)
        layout = _Layout(meta["version"][1], meta.get("name_size"))
        INFO_OFFSET, INFO_SIZE = layout.info_offset, layout.info_size
        out = bytearray(join_name(meta["magic"], meta.get("magic_tail"), 0x18))
        if layout.version_20:
            out += layout.header.pack(meta["version"][0], meta["version"][1], count)
        else:
            out += layout.header.pack(meta["version"][0], meta["version"][1], count, meta["flags"])
        if meta["hash"] == "sum":
            chains = _sum_hash_chains([e.name for e in self.entries])
        elif meta["hash"] == "bucket":
            chains = {}
            for n, e in enumerate(self.entries):
                chains.setdefault(e.info["bucket"], []).append(n)
        else:
            chains = {int(b): c for b, c in meta["chains"].items()}
        table = [NO_ENTRY] * HASH_BUCKETS
        nexts = [NO_ENTRY] * count
        for bucket, chain in chains.items():
            table[bucket] = chain[0]
            for a, b in zip(chain, chain[1:]):
                nexts[a] = b
        out += struct.pack("<%dH" % HASH_BUCKETS, *table)
        cursor = INFO_OFFSET + count * INFO_SIZE
        for n, e in enumerate(self.entries):
            i = e.info
            offset = i.get("offset", cursor)
            out += join_name(e.name, i.get("name_tail"), layout.name_size)
            out += layout.pack(i.get("index", n), offset, nexts[n], i, len(e.data), stored_sizes[n],
                               i.get("layout") == "rects-first")
            cursor += stored_sizes[n]
        return bytes(out)

    def _build_flat(self):
        name_size = self.meta["name_size"]
        out = bytearray(FLAT_MAGIC)
        table = bytearray()
        for e in self.entries:
            table += join_name(e.name, e.info.get("name_tail"), name_size)
            table += struct.pack("<I", len(out))
            out += FLAT_MAGIC
            out += struct.pack("<5I", e.info["type"], *e.info["header"], len(e.data))
            out += e.data
            out += bytes.fromhex(e.info.get("slack", ""))
        out += struct.pack("<I", len(self.entries))
        out += table
        out += struct.pack("<I", len(table) + 4)
        return bytes(out)

    # ── directory form ───────────────────────────────────────────────────

    def unpack(self, directory):
        """Write every payload to `directory` with a manifest describing the rest."""
        files = os.path.join(directory, "files")
        os.makedirs(files, exist_ok=True)
        namer = FileNamer()
        listing = []
        for n, e in enumerate(self.entries):
            data = e.data
            ext = guess_extension(data, e.info["type"])
            row = {"name": e.name}
            if ext == ".pixels":
                # Bare pixel rows: write a PNG when that loses nothing.
                i = e.info
                png = None
                if i["pitch"] * 8 == i["width"] * i["depth"]:
                    png = image.pixels_to_png(data, i["width"], i["height"], i["depth"])
                if png is not None:
                    data, ext = png, ".png"
                    row["image"] = "png"
            file_name = namer.name(e.name, ext, n)
            write_file(os.path.join(files, file_name), data)
            row["file"] = file_name
            row.update(e.info)
            listing.append(row)
        manifest = dict(self.meta)
        manifest["entries"] = listing
        write_manifest(directory, manifest)

    @classmethod
    def pack(cls, directory):
        """Load a tree from a directory written by `unpack`."""
        manifest = read_manifest(directory)
        kinds = {"ciftree-hashed": "hashed", "ciftree-flat": "flat"}
        if manifest.get("format") not in kinds:
            raise FormatError("%s is not an unpacked CIF tree" % directory)
        entries = []
        for row in manifest.pop("entries"):
            info = {k: v for k, v in row.items() if k not in ("name", "file", "image")}
            data = read_file(os.path.join(directory, "files", row["file"]))
            if row.get("image") == "png":
                data, width, height = image.png_to_pixels(data, info["depth"])
                if (width, height) != (info["width"], info["height"]):
                    raise FormatError("%s is %dx%d but the manifest says %dx%d"
                                      % (row["file"], width, height, info["width"], info["height"]))
            entries.append(Entry(row["name"], info, data=data))
        return cls(kinds[manifest["format"]], manifest, entries)


def _read_chains(table, nexts):
    chains = {}
    for bucket, head in enumerate(table):
        chain = []
        n = head
        while n != NO_ENTRY:
            if n >= len(nexts) or len(chain) > len(nexts):
                raise FormatError("hash chain for bucket %d is broken" % bucket)
            chain.append(n)
            n = nexts[n]
        if chain:
            chains[bucket] = chain
    if sum(len(c) for c in chains.values()) != len(nexts):
        raise FormatError("some entries are not reachable from the hash table")
    return chains


def _sum_hash_chains(names):
    """Bucket = sum of the name's bytes mod 1024; chains run in entry order."""
    chains = {}
    for n, name in enumerate(names):
        chains.setdefault(sum(name.encode("latin-1")) % HASH_BUCKETS, []).append(n)
    return chains
