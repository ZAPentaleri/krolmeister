# Part of the Krolmeister Project (2019-2026).

"""Raw pixel payloads to PNG and back.

Images in hashed CIF trees before version 2.3 are bare pixel rows, top to
bottom, with the size and depth held in the tree's info record:

* 16 bits: little-endian words, 5 bits each of red, green, blue from the
  high end, top bit unused.
* 24 bits: blue, green, red.
* 32 bits: blue, green, red, alpha.

`pixels_to_png` only returns a PNG when converting it back gives the
original bytes, so a caller can fall back to keeping the raw payload.
"""

from . import png
from .util import FormatError

_EXPAND5 = bytes(((v & 31) << 3) | ((v & 31) >> 2) for v in range(256))
_REDUCE5 = bytes(v >> 3 for v in range(256))


def pixels_to_png(data, width, height, depth):
    """Return PNG bytes for a raw pixel payload, or None if it cannot be exact."""
    count = width * height
    if count == 0 or depth not in (16, 24, 32) or len(data) != count * depth // 8:
        return None
    if depth == 16:
        rgb = _rgb555_to_rgb(data, count)
        channels = 3
    elif depth == 24:
        rgb = bytearray(data)
        rgb[0::3], rgb[2::3] = data[2::3], data[0::3]
        channels = 3
    else:
        rgb = bytearray(data)
        rgb[0::4], rgb[2::4] = data[2::4], data[0::4]
        channels = 4
    if _from_rgb(bytes(rgb), count, depth) != data:
        return None
    return png.encode(bytes(rgb), width, height, channels)


def png_to_pixels(data, depth):
    """Return (pixel payload, width, height) for a PNG, in the given raw depth."""
    width, height, channels, rows = png.decode(data, colors=(2, 6))
    rgb = b"".join(rows)
    want = 4 if depth == 32 else 3
    if channels != want:
        raise FormatError("PNG has %d channels; a %d-bit image needs %d" % (channels, depth, want))
    return _from_rgb(rgb, width * height, depth), width, height


def _rgb555_to_rgb(data, count):
    words = int.from_bytes(data, "little")
    lane_mask = int.from_bytes(b"\x1f\x00" * count, "little")
    rgb = bytearray(count * 3)
    for channel, shift in ((0, 10), (1, 5), (2, 0)):
        lane = ((words >> shift) & lane_mask).to_bytes(count * 2, "little")[0::2]
        rgb[channel::3] = lane.translate(_EXPAND5)
    return rgb


def _from_rgb(rgb, count, depth):
    if depth == 16:
        words = 0
        for channel, shift in ((0, 10), (1, 5), (2, 0)):
            lane = bytearray(count * 2)
            lane[0::2] = rgb[channel::3].translate(_REDUCE5)
            words |= int.from_bytes(lane, "little") << shift
        return words.to_bytes(count * 2, "little")
    step = depth // 8
    out = bytearray(rgb)
    out[0::step], out[2::step] = rgb[2::step], rgb[0::step]
    return bytes(out)
