# Part of the Krolmeister Project (2019-2026).

"""PNG files of 8-bit pixels, written and read.

Written files are RGB or RGBA, not interlaced, every row unfiltered, the
pixel data compressed at zlib level 6. Read files may be gray, gray with
alpha, RGB or RGBA (8 bits per channel, not interlaced), with any of the
five standard row filters.
"""

import struct
import zlib

from .util import FormatError

MAGIC = b"\x89PNG\r\n\x1a\n"
# Color types by channel count: gray, gray with alpha, RGB, RGBA.
_COLOR_OF = {1: 0, 2: 4, 3: 2, 4: 6}
_CHANNELS_OF = {0: 1, 4: 2, 2: 3, 6: 4}


def _chunk(kind, body):
    return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))


def encode_rows(width, height, rows, channels=3):
    """PNG bytes of `height` rows of pixel bytes (each width * channels long; 3 channels RGB, 4 RGBA)."""
    raw = b"".join(b"\x00" + bytes(row) for row in rows)
    header = struct.pack(">IIBBBBB", width, height, 8, _COLOR_OF[channels], 0, 0, 0)
    return MAGIC + _chunk(b"IHDR", header) + _chunk(b"IDAT", zlib.compress(raw, 6)) + _chunk(b"IEND", b"")


def encode(pixels, width, height, channels=3):
    """PNG bytes of pixel bytes laid out row after row from the top."""
    stride = width * channels
    return encode_rows(width, height, (pixels[y * stride:(y + 1) * stride] for y in range(height)), channels)


def decode(data, colors=(0, 2, 4, 6)):
    """(width, height, channels, rows) of a PNG: each row the bytes of its pixels, channels per pixel.

    `colors` lists the PNG color types accepted (0 gray, 2 RGB, 4 gray with alpha, 6 RGBA); any other raises
    FormatError, as does a depth other than 8 bits or an interlaced file."""
    if data[:8] != MAGIC:
        raise FormatError("not a PNG file")
    pos = 8
    header = None
    packed = bytearray()
    while pos + 8 <= len(data):
        size, kind = struct.unpack_from(">I4s", data, pos)
        body = data[pos + 8:pos + 8 + size]
        pos += 12 + size
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            packed += body
        elif kind == b"IEND":
            break
    if header is None:
        raise FormatError("PNG has no header")
    width, height, bits, color, _, _, interlace = header
    if bits != 8 or color not in colors or interlace:
        raise FormatError("unsupported PNG (depth %d, color %d, interlace %d)" % (bits, color, interlace))
    channels = _CHANNELS_OF[color]
    stride = width * channels
    raw = zlib.decompress(bytes(packed))
    if len(raw) != (stride + 1) * height:
        raise FormatError("PNG pixel data has the wrong size")
    rows = []
    previous = bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        row = bytearray(raw[start + 1:start + 1 + stride])
        _unfilter(raw[start], row, previous, channels)
        rows.append(bytes(row))
        previous = row
    return width, height, channels, rows


def rgb_rows(width, channels, rows):
    """Rows of decoded pixels as RGB rows: alpha dropped, gray repeated in all three channels."""
    if channels == 3:
        return list(rows)
    out = []
    for line in rows:
        rgb = bytearray(width * 3)
        if channels == 4:
            rgb[0::3], rgb[1::3], rgb[2::3] = line[0::4], line[1::4], line[2::4]
        else:
            rgb[0::3] = rgb[1::3] = rgb[2::3] = line[0::channels]
        out.append(bytes(rgb))
    return out


def _unfilter(kind, row, previous, bpp):
    if kind == 0:
        return
    if kind == 2:
        for i in range(len(row)):
            row[i] = (row[i] + previous[i]) & 0xFF
        return
    for i in range(len(row)):
        left = row[i - bpp] if i >= bpp else 0
        up = previous[i]
        if kind == 1:
            predicted = left
        elif kind == 3:
            predicted = (left + up) >> 1
        elif kind == 4:
            corner = previous[i - bpp] if i >= bpp else 0
            p = left + up - corner
            pa, pb, pc = abs(p - left), abs(p - up), abs(p - corner)
            predicted = left if pa <= pb and pa <= pc else (up if pb <= pc else corner)
        else:
            raise FormatError("unknown PNG filter %d" % kind)
        row[i] = (row[i] + predicted) & 0xFF
