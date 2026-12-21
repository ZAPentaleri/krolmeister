# Part of the Krolmeister Project (2019-2026).

"""HIS sound files.

Layout of the `HIS\\0` form (all little-endian):

    0   4  magic "HIS\\0"
    4   4  version
    8  16  WAVEFORMAT: format tag, channels, sample rate, byte rate,
           block align, bits per sample
    24  4  size of the sound as PCM, in bytes
    28  2  codec: 1 = raw PCM, 2 = Ogg Vorbis
    30  ?  optional padding, then the sound data

Earlier builds start the sound data at offset 30. Later builds insert two
bytes first. The padding is recorded so either rebuilds exactly.

The older `Her Interactive Sound\\x1a` form (Secrets Can Kill) is a WAV file
whose first 22 bytes, up to and including the format tag, were overwritten
with that text. What follows is the rest of the WAV format block with one
difference, then the data chunk:

    22  u16  channels
    24  u32  sample rate
    28  u32  the file's length minus 8 (where a WAV has its byte rate)
    32  u16  block align
    34  u16  bits per sample (8-bit samples are unsigned)
    36  "data", u32 size, then the samples

Some files carry more bytes after the samples (leftover WAV chunks, or one
padding byte). They are kept as a trailer.
"""

import os
import struct

from .util import FormatError, read_file, write_file

_FMT = struct.Struct("<HHIIHH")
STAMPED_WAV_MAGIC = b"Her Interactive Sound\x1a"
_STAMPED_FMT = struct.Struct("<HIIHH")
_STAMPED_DATA = 44  # where the samples start

CODEC_PCM = 1
CODEC_OGG = 2


class HisFile:
    def __init__(self, meta, audio):
        self.meta = meta
        self.audio = audio

    @classmethod
    def parse(cls, buf):
        buf = bytes(buf)
        if buf[:4] == b"HIS\0":
            version = struct.unpack_from("<I", buf, 4)[0]
            fmt = _FMT.unpack_from(buf, 8)
            pcm_size, codec = struct.unpack_from("<IH", buf, 24)
            start = 30
            if codec == CODEC_OGG:
                found = buf.find(b"OggS", 30, 64)
                if found < 0:
                    raise FormatError("HIS file is marked Ogg but has no Ogg stream")
                start = found
            elif codec == CODEC_PCM:
                if len(buf) - 30 != pcm_size and len(buf) - 32 == pcm_size:
                    start = 32
            else:
                raise FormatError("unknown HIS codec %d" % codec)
            meta = {"format": "his", "version": version, "codec": "ogg" if codec == CODEC_OGG else "pcm"}
            meta.update(_fmt_to_meta(fmt))
            if start != 30:
                meta["pad"] = buf[30:start].hex()
            audio = buf[start:]
            if codec == CODEC_OGG or pcm_size != len(audio):
                meta["pcm_size"] = pcm_size
            return cls(meta, audio)
        if buf[:len(STAMPED_WAV_MAGIC)] == STAMPED_WAV_MAGIC:
            if len(buf) < _STAMPED_DATA or buf[36:40] != b"data":
                raise FormatError("early HIS file has no data chunk where expected")
            channels, rate, length_field, block_align, bits = _STAMPED_FMT.unpack_from(buf, 22)
            pcm_size = struct.unpack_from("<I", buf, 40)[0]
            if _STAMPED_DATA + pcm_size > len(buf):
                raise FormatError("early HIS file is shorter than its data size says")
            meta = {"format": "her-interactive-sound", "codec": "pcm", "format_tag": 1, "channels": channels,
                    "sample_rate": rate, "byte_rate": rate * block_align, "block_align": block_align,
                    "bits_per_sample": bits}
            audio = buf[_STAMPED_DATA:_STAMPED_DATA + pcm_size]
            trailer = buf[_STAMPED_DATA + pcm_size:]
            if trailer:
                meta["trailer"] = trailer.hex()
            if length_field != len(buf) - 8:
                meta["length_field"] = length_field
            return cls(meta, audio)
        raise FormatError("not a HIS file: %r" % buf[:24])

    def build(self):
        m = self.meta
        fmt = _FMT.pack(m["format_tag"], m["channels"], m["sample_rate"], m["byte_rate"], m["block_align"],
                        m["bits_per_sample"])
        pcm_size = m.get("pcm_size", len(self.audio))
        if m["format"] == "her-interactive-sound":
            trailer = bytes.fromhex(m.get("trailer", ""))
            length = _STAMPED_DATA + len(self.audio) + len(trailer)
            return (STAMPED_WAV_MAGIC + _STAMPED_FMT.pack(m["channels"], m["sample_rate"], m.get("length_field", length - 8),
                                              m["block_align"], m["bits_per_sample"])
                    + b"data" + struct.pack("<I", len(self.audio)) + self.audio + trailer)
        codec = CODEC_OGG if m["codec"] == "ogg" else CODEC_PCM
        return (b"HIS\0" + struct.pack("<I", m["version"]) + fmt + struct.pack("<IH", pcm_size, codec)
                + bytes.fromhex(m.get("pad", "")) + self.audio)

    # ── directory form ───────────────────────────────────────────────────

    def unpack(self, directory, stem):
        """Write the sound as a playable `.ogg` or `.wav` and return its manifest."""
        os.makedirs(directory, exist_ok=True)
        m = self.meta
        if m["codec"] == "ogg":
            file_name = stem + ".ogg"
            payload = self.audio
        else:
            file_name = stem + ".wav"
            fmt = _FMT.pack(m["format_tag"], m["channels"], m["sample_rate"], m["byte_rate"], m["block_align"],
                            m["bits_per_sample"])
            payload = (b"RIFF" + struct.pack("<I", 36 + len(self.audio)) + b"WAVEfmt " + struct.pack("<I", 16) + fmt
                       + b"data" + struct.pack("<I", len(self.audio)) + self.audio)
        write_file(os.path.join(directory, file_name), payload)
        manifest = dict(m)
        manifest["file"] = file_name
        return manifest

    @classmethod
    def pack(cls, directory, manifest):
        meta = {k: v for k, v in manifest.items() if k != "file"}
        payload = read_file(os.path.join(directory, manifest["file"]))
        if meta["codec"] == "pcm":
            payload, fmt = _read_wav(payload)
            meta.update(_fmt_to_meta(fmt))
        return cls(meta, payload)


def _fmt_to_meta(fmt):
    keys = ("format_tag", "channels", "sample_rate", "byte_rate", "block_align", "bits_per_sample")
    return dict(zip(keys, fmt))


def _read_wav(buf):
    """Return (sample data, WAVEFORMAT fields) from a RIFF WAVE file."""
    if buf[:4] != b"RIFF" or buf[8:12] != b"WAVE":
        raise FormatError("not a WAV file")
    pos = 12
    fmt = None
    while pos + 8 <= len(buf):
        chunk_id = buf[pos:pos + 4]
        size = struct.unpack_from("<I", buf, pos + 4)[0]
        body = buf[pos + 8:pos + 8 + size]
        if chunk_id == b"fmt ":
            fmt = _FMT.unpack_from(body, 0)
        elif chunk_id == b"data":
            if fmt is None:
                raise FormatError("WAV data chunk comes before its format chunk")
            return body, fmt
        pos += 8 + size + (size & 1)
    raise FormatError("WAV file has no data chunk")
