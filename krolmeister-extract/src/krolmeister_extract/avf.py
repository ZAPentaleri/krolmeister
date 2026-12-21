# Part of the Krolmeister Project (2019-2026).

"""AVF video.

Format 2.0 (`AVF WayneSikes` / `AVF HerInter`):

    0   16  id string, NUL-terminated; bytes after the NUL are leftovers
    16   4  format: u16 major (2), u16 minor (0)
    20   1  unknown
    21   2  frame count
    23   2  width
    25   2  height
    27   1  bits per pixel
    28   4  frame time in milliseconds
    32   1  compression: 1 = none, 2 = LZSS
    33  19n frame table: u16 index, u32 offset, u32 stored size,
            u32 unpacked size, u8 type, u32 unknown
    ...     frame data, in table order

Format 1.0 (`ALG`, the earliest form of the engine's files):

    0   10  id string "ALG", NUL-padded
    10   4  format: u16 major (1), u16 minor (0)
    14   2  frame count
    16   2  width
    18   2  height
    20   1  bits per pixel
    21   4  frame time in milliseconds
    25   1  compression
    26   1  unknown
    27  25n frame table: 9-byte name, u32 index, u32 unknown, u32 offset,
            u32 stored size
    ...     frame data, in table order

Format 1.0 does not store unpacked sizes, so frames are decoded to the end
of their stream.

A type-0 frame unpacks to a full image. Other types unpack to a list of
drawing commands that patch the previous frame; this module keeps those as
they are.
"""

import struct

from . import lzss
from .util import FormatError, compress_many, join_name, read_frames, split_name, write_frames

_HEAD2 = struct.Struct("<HHBHHHBIB")
_FRAME2 = struct.Struct("<HIIIBI")
_TABLE2 = 16 + _HEAD2.size

_HEAD1 = struct.Struct("<HHHHHBIBB")
_FRAME1 = struct.Struct("<9sIIII")
_TABLE1 = 10 + _HEAD1.size

COMP_NONE = 1
COMP_LZSS = 2


class AvfFile:
    def __init__(self, meta, frames, stored=None):
        self.meta = meta
        self.frames = frames  # list of (info dict, unpacked bytes)
        self._stored = stored

    @classmethod
    def parse(cls, buf):
        buf = bytes(buf)
        if buf[:4] == b"AVF ":
            return cls._parse2(buf)
        if buf[:4] == b"ALG\0":
            return cls._parse1(buf)
        raise FormatError("not an AVF file: %r" % buf[:16])

    @classmethod
    def _parse2(cls, buf):
        ident, ident_tail = split_name(buf[:16])
        major, minor, unknown, count, width, height, depth, frame_time, comp = _HEAD2.unpack_from(buf, 16)
        if major != 2:
            raise FormatError("unsupported AVF format %d.%d" % (major, minor))
        meta = _meta(ident, ident_tail, major, minor, unknown, width, height, depth, frame_time, comp)
        frames = []
        stored = []
        cursor = _TABLE2 + count * _FRAME2.size
        for n in range(count):
            index, offset, stored_size, size, frame_type, extra = _FRAME2.unpack_from(buf, _TABLE2 + n * _FRAME2.size)
            info = {"type": frame_type}
            if index != n:
                info["index"] = index
            if extra:
                info["extra"] = extra
            raw, cursor = _slice(buf, n, offset, stored_size, cursor, info)
            if comp == COMP_LZSS and stored_size:
                data = lzss.decompress(raw, size)
            else:
                data = raw
                if size != len(raw):
                    info["size"] = size
            frames.append((info, data))
            stored.append(raw)
        if cursor != len(buf):
            meta["slack"] = buf[cursor:].hex()
        return cls(meta, frames, stored)

    @classmethod
    def _parse1(cls, buf):
        ident, ident_tail = split_name(buf[:10])
        major, minor, count, width, height, depth, frame_time, comp, unknown = _HEAD1.unpack_from(buf, 10)
        if major != 1:
            raise FormatError("unsupported ALG video format %d.%d" % (major, minor))
        meta = _meta(ident, ident_tail, major, minor, unknown, width, height, depth, frame_time, comp)
        frames = []
        stored = []
        cursor = _TABLE1 + count * _FRAME1.size
        for n in range(count):
            name_field, index, extra, offset, stored_size = _FRAME1.unpack_from(buf, _TABLE1 + n * _FRAME1.size)
            info = {"type": 0}
            if any(name_field):
                info["name_field"] = name_field.hex()
            if index != n:
                info["index"] = index
            if extra:
                info["extra"] = extra
            raw, cursor = _slice(buf, n, offset, stored_size, cursor, info)
            data = lzss.decompress_all(raw) if comp == COMP_LZSS else raw
            frames.append((info, data))
            stored.append(raw)
        if cursor != len(buf):
            meta["slack"] = buf[cursor:].hex()
        return cls(meta, frames, stored)

    def build(self, recompress=False, jobs=1):
        m = self.meta
        if m["compression"] != COMP_LZSS:
            stored = [data for _, data in self.frames]
        elif self._stored is not None and not recompress:
            stored = self._stored
        else:
            stored = compress_many((data for _, data in self.frames), jobs)
        count = len(self.frames)
        if m["version"][0] == 1:
            out = bytearray(join_name(m["id"], m.get("id_tail"), 10))
            out += _HEAD1.pack(m["version"][0], m["version"][1], count, m["width"], m["height"], m["depth"],
                               m["frame_time_ms"], m["compression"], m["unknown"])
            cursor = _TABLE1 + count * _FRAME1.size
            for n, ((info, data), raw) in enumerate(zip(self.frames, stored)):
                out += _FRAME1.pack(bytes.fromhex(info.get("name_field", "")), info.get("index", n),
                                    info.get("extra", 0), info.get("offset", cursor), len(raw))
                cursor += len(raw)
        else:
            out = bytearray(join_name(m["id"], m.get("id_tail"), 16))
            out += _HEAD2.pack(m["version"][0], m["version"][1], m["unknown"], count, m["width"], m["height"],
                               m["depth"], m["frame_time_ms"], m["compression"])
            cursor = _TABLE2 + count * _FRAME2.size
            for n, ((info, data), raw) in enumerate(zip(self.frames, stored)):
                out += _FRAME2.pack(info.get("index", n), info.get("offset", cursor), len(raw),
                                    info.get("size", len(data)), info["type"], info.get("extra", 0))
                cursor += len(raw)
        for raw in stored:
            out += raw
        out += bytes.fromhex(m.get("slack", ""))
        return bytes(out)

    # ── directory form ───────────────────────────────────────────────────

    def unpack(self, directory):
        write_frames(directory, self.meta, self.frames,
                     lambda n, info: "%05d.%s" % (n, "pixels" if info["type"] == 0 else "delta"))

    @classmethod
    def pack(cls, directory):
        return cls(*read_frames(directory, "avf", "AVF video"))


def _meta(ident, ident_tail, major, minor, unknown, width, height, depth, frame_time, comp):
    if comp not in (COMP_NONE, COMP_LZSS):
        raise FormatError("unknown AVF compression %d" % comp)
    meta = {
        "format": "avf",
        "id": ident,
        "version": [major, minor],
        "unknown": unknown,
        "width": width,
        "height": height,
        "depth": depth,
        "frame_time_ms": frame_time,
        "compression": comp,
    }
    if ident_tail is not None:
        meta["id_tail"] = ident_tail
    return meta


def _slice(buf, n, offset, stored_size, cursor, info):
    """Return (stored bytes, new cursor) for a frame, checking it follows the last one."""
    if stored_size == 0:
        if offset != cursor:
            info["offset"] = offset
        return b"", cursor
    if offset != cursor:
        raise FormatError("frame %d at %#x, expected %#x" % (n, offset, cursor))
    if offset + stored_size > len(buf):
        raise FormatError("frame %d runs past the end of the file" % n)
    return buf[offset:offset + stored_size], offset + stored_size
