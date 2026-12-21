# Part of the Krolmeister Project (2019-2026).

"""Bink video, first and second generation (`.bik`, `.bk2`).

Both generations share one container (all little-endian):

    0    3  "BIK" (Bink 1) or "KB2" (Bink 2)
    3    1  revision letter
    4    4  the file's length minus 8
    8    4  frame count
    12   4  size of the largest frame
    16   4  frame count again
    20   4  width
    24   4  height
    28   8  frames per second, as two numbers: dividend, divisor
    36   4  video flags
    40   4  number of sound tracks
    44   4  one more field, in the latest revisions only (not interpreted)
    ...     for the sound tracks: 4 bytes each (largest decoded size), then
            4 bytes each (u16 sample rate, u16 flags), then 4 bytes each (id)
    ...     frame table: one u32 for each frame and one more for the end of
            the last. Each is an offset from the start of the file; its
            lowest bit is not part of the offset, and marks a key frame.
    ...     the frames, in order

The file's extension does not say which generation it is: many Bink 2 files
are named `.bik`. The signature does.

This module takes the container apart and puts it back. It does not decode
pictures or sound: a frame is kept as stored, with any sound packets still
at its start.
"""

import struct

from .util import FormatError, read_frames, write_frames

_HEAD = struct.Struct("<4s10I")
SIGNATURES = (b"BIK", b"KB2")
# Revisions whose header has one more field after the count of sound tracks.
_EXTRA = {b"BIK": b"k", b"KB2": b"ijk"}


def is_bink(head):
    return head[:3] in SIGNATURES and head[3:4].isalpha()


class BinkFile:
    def __init__(self, meta, frames):
        self.meta = meta
        self.frames = frames  # (info, bytes) pairs

    @classmethod
    def parse(cls, buf):
        buf = bytes(buf)
        if len(buf) < _HEAD.size or not is_bink(buf):
            raise FormatError("not a Bink file: %r" % buf[:8])
        (signature, size_field, count, largest, count_again, width, height, fps_num, fps_den, flags,
         tracks) = _HEAD.unpack_from(buf, 0)
        pos = _HEAD.size
        meta = {"format": "bink", "signature": signature.decode("latin-1"), "generation": 1 if signature[:3] == b"BIK" else 2,
                "width": width, "height": height, "fps": [fps_num, fps_den], "video_flags": flags}
        if signature[3:4] in _EXTRA[signature[:3]]:
            meta["extra_field"] = struct.unpack_from("<I", buf, pos)[0]
            pos += 4
        if tracks > 256 or pos + 12 * tracks + 4 * (count + 1) > len(buf):
            raise FormatError("Bink header describes more than the file holds")
        sizes = struct.unpack_from("<%dI" % tracks, buf, pos)
        rates = struct.unpack_from("<%dH" % (2 * tracks), buf, pos + 4 * tracks)
        ids = struct.unpack_from("<%dI" % tracks, buf, pos + 8 * tracks)
        meta["sound_tracks"] = [{"largest_decoded": sizes[t], "sample_rate": rates[2 * t], "flags": rates[2 * t + 1],
                                 "id": ids[t]} for t in range(tracks)]
        pos += 12 * tracks
        table = struct.unpack_from("<%dI" % (count + 1), buf, pos)
        pos += 4 * (count + 1)
        offsets = [entry & ~1 for entry in table]
        if count and offsets[0] < pos:
            raise FormatError("Bink frame table starts inside the header (an unknown revision %r?)" % signature)
        end = offsets[-1] if count else pos
        if end > len(buf):
            raise FormatError("Bink frame table runs past the end of the file")
        frames = []
        for n in range(count):
            if offsets[n + 1] < offsets[n]:
                raise FormatError("Bink frame %d ends before it starts" % n)
            frames.append(({"key": bool(table[n] & 1)}, buf[offsets[n]:offsets[n + 1]]))
        # What a rebuild would work out for itself is recorded only where the file says otherwise.
        if count and offsets[0] != pos:
            meta["gap"] = buf[pos:offsets[0]].hex()
        if table[-1] & 1:
            meta["end_marked"] = True
        if buf[end:]:
            meta["trailer"] = buf[end:].hex()
        if size_field != len(buf) - 8:
            meta["size_field"] = size_field
        if largest != max([len(data) for _, data in frames] or [0]):
            meta["largest_frame"] = largest
        if count_again != count:
            meta["frame_count_again"] = count_again
        return cls(meta, frames)

    def build(self):
        m = self.meta
        signature = m["signature"].encode("latin-1")
        tracks = m.get("sound_tracks", [])
        count = len(self.frames)
        gap = bytes.fromhex(m.get("gap", ""))
        trailer = bytes.fromhex(m.get("trailer", ""))
        extra = struct.pack("<I", m["extra_field"]) if "extra_field" in m else b""
        start = _HEAD.size + len(extra) + 12 * len(tracks) + 4 * (count + 1) + len(gap)
        length = start + sum(len(data) for _, data in self.frames) + len(trailer)
        largest = max([len(data) for _, data in self.frames] or [0])
        out = bytearray(_HEAD.pack(signature, m.get("size_field", length - 8), count, m.get("largest_frame", largest),
                                   m.get("frame_count_again", count), m["width"], m["height"], m["fps"][0],
                                   m["fps"][1], m["video_flags"], len(tracks)))
        out += extra
        for t in tracks:
            out += struct.pack("<I", t["largest_decoded"])
        for t in tracks:
            out += struct.pack("<HH", t["sample_rate"], t["flags"])
        for t in tracks:
            out += struct.pack("<I", t["id"])
        cursor = start
        for info, data in self.frames:
            if cursor & 1:
                raise FormatError("a Bink frame cannot start at an odd offset")
            out += struct.pack("<I", cursor | (1 if info.get("key") else 0))
            cursor += len(data)
        out += struct.pack("<I", cursor | (1 if m.get("end_marked") else 0))
        out += gap
        for _, data in self.frames:
            out += data
        out += trailer
        return bytes(out)

    # ── directory form ───────────────────────────────────────────────────

    def unpack(self, directory):
        write_frames(directory, self.meta, self.frames, lambda n, info: "%05d.frame" % n)

    @classmethod
    def pack(cls, directory):
        return cls(*read_frames(directory, "bink", "Bink video"))
