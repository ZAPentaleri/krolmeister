# Part of the Krolmeister Project (2019-2026).

"""Standalone CIF files (`*.cif`), which override or add to a tree's contents.

Version 2 files (`CIF FILE WayneSikes` / `CIF FILE HerInteractive` 2.x)
carry the same info record as a hashed tree entry, followed by one
LZSS-compressed payload. Version 3 files are a 48-byte header and a raw body,
identical to the entries of a flat tree.
"""

import os
import struct

from . import lzss
from .ciftree import CIF_HEADER_SIZE, FLAT_MAGIC, guess_extension
from .util import FormatError, join_name, read_file, split_name, write_file

_V2_INFO = struct.Struct("<4i4iHHHBBIIIB")
_V2_DATA = 0x1C + _V2_INFO.size


class CifFile:
    def __init__(self, meta, data, stored=None):
        self.meta = meta
        self.data = data
        self._stored = stored

    @classmethod
    def parse(cls, buf):
        buf = bytes(buf)
        if buf[:len(FLAT_MAGIC)] == FLAT_MAGIC:
            cif_type, a, b, c, size = struct.unpack_from("<5I", buf, len(FLAT_MAGIC))
            end = CIF_HEADER_SIZE + size
            if end > len(buf):
                raise FormatError("CIF body is shorter than its header says")
            meta = {"format": "cif-v3", "type": cif_type, "header": [a, b, c]}
            if end != len(buf):
                meta["slack"] = buf[end:].hex()
            return cls(meta, buf[CIF_HEADER_SIZE:end])
        if buf[:8] != b"CIF FILE":
            raise FormatError("not a CIF file: %r" % buf[:24])
        magic, magic_tail = split_name(buf[:0x18])
        major, minor = struct.unpack_from("<HH", buf, 0x18)
        f = _V2_INFO.unpack_from(buf, 0x1C)
        size, size2, stored_size = f[13], f[14], f[15]
        meta = {
            "format": "cif-v2",
            "magic": magic,
            "version": [major, minor],
            "type": f[16],
            "src": list(f[0:4]),
            "dest": list(f[4:8]),
            "width": f[8],
            "pitch": f[9],
            "height": f[10],
            "depth": f[11],
            "comp": f[12],
        }
        if magic_tail is not None:
            meta["magic_tail"] = magic_tail
        if size2:
            meta["size2"] = size2
        stored = buf[_V2_DATA:_V2_DATA + stored_size]
        if len(stored) != stored_size:
            raise FormatError("CIF payload is shorter than its header says")
        if _V2_DATA + stored_size != len(buf):
            meta["slack"] = buf[_V2_DATA + stored_size:].hex()
        compressed = True
        if stored_size == size:
            try:
                compressed = lzss.consumed(stored, size) == stored_size
            except (ValueError, IndexError):
                compressed = False
        if not compressed:
            meta["stored"] = "raw"
        return cls(meta, lzss.decompress(stored, size) if compressed else stored, stored)

    def build(self, recompress=False):
        m = self.meta
        slack = bytes.fromhex(m.get("slack", ""))
        if m["format"] == "cif-v3":
            return FLAT_MAGIC + struct.pack("<5I", m["type"], *m["header"], len(self.data)) + self.data + slack
        if m.get("stored") == "raw":
            stored = self.data
        elif self._stored is not None and not recompress:
            stored = self._stored
        else:
            stored = lzss.compress(self.data)
        out = join_name(m["magic"], m.get("magic_tail"), 0x18)
        out += struct.pack("<HH", *m["version"])
        out += _V2_INFO.pack(*m["src"], *m["dest"], m["width"], m["pitch"], m["height"], m["depth"], m["comp"],
                             len(self.data), m.get("size2", 0), len(stored), m["type"])
        return out + stored + slack

    def unpack(self, directory, stem):
        os.makedirs(directory, exist_ok=True)
        file_name = stem + guess_extension(self.data, self.meta["type"])
        write_file(os.path.join(directory, file_name), self.data)
        manifest = dict(self.meta)
        manifest["file"] = file_name
        return manifest

    @classmethod
    def pack(cls, directory, manifest):
        meta = {k: v for k, v in manifest.items() if k != "file"}
        return cls(meta, read_file(os.path.join(directory, manifest["file"])))
