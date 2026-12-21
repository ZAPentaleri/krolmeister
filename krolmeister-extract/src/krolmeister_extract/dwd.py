# Part of the Krolmeister Project (2019-2026).

"""DiamondWare Digitized sound (`*.dwd`), used by the earliest form of the engine.

    0   23  "DiamondWare Digitized\\n\\0"
    23   1  0x1A
    24   2  version major, minor
    26   4  sound id
    30   1  reserved
    31   1  compression (0 = none)
    32   2  sample rate
    34   1  channels
    35   1  bits per sample
    36   2  largest absolute sample value
    38   4  data size in bytes
    42   4  number of samples
    46   4  offset of the sample data
    50   ?  reserved, up to the data offset

Samples are signed, including 8-bit ones. WAV stores 8-bit samples unsigned,
so unpacking flips their top bit and packing flips it back.
"""

import os
import struct

from .his import _read_wav
from .util import FormatError, read_file, write_file

MAGIC = b"DiamondWare Digitized\n\0\x1a"
_HEAD = struct.Struct("<BBIBBHBBHIII")
_HEAD_END = len(MAGIC) + _HEAD.size
_FLIP = bytes(b ^ 0x80 for b in range(256))


class DwdFile:
    def __init__(self, meta, audio):
        self.meta = meta
        self.audio = audio  # sample bytes as stored (signed)

    @classmethod
    def parse(cls, buf):
        buf = bytes(buf)
        if buf[:len(MAGIC)] != MAGIC:
            raise FormatError("not a DiamondWare sound: %r" % buf[:24])
        (major, minor, sound_id, reserved, compression, rate, channels, bits, peak, size, samples,
         offset) = _HEAD.unpack_from(buf, len(MAGIC))
        if compression != 0:
            raise FormatError("compressed DiamondWare sounds are not supported")
        if offset < _HEAD_END or offset + size > len(buf):
            raise FormatError("DiamondWare sound data lies outside the file")
        meta = {
            "format": "dwd",
            "version": [major, minor],
            "sound_id": sound_id,
            "sample_rate": rate,
            "channels": channels,
            "bits_per_sample": bits,
            "peak": peak,
            "header_tail": buf[_HEAD_END:offset].hex(),
        }
        if reserved:
            meta["reserved"] = reserved
        frame = max(1, channels * bits // 8)
        if samples != size // frame:
            meta["samples"] = samples
        if offset + size != len(buf):
            meta["slack"] = buf[offset + size:].hex()
        return cls(meta, buf[offset:offset + size])

    def build(self):
        m = self.meta
        tail = bytes.fromhex(m["header_tail"])
        frame = max(1, m["channels"] * m["bits_per_sample"] // 8)
        head = _HEAD.pack(m["version"][0], m["version"][1], m["sound_id"], m.get("reserved", 0), 0, m["sample_rate"],
                          m["channels"], m["bits_per_sample"], m["peak"], len(self.audio),
                          m.get("samples", len(self.audio) // frame), _HEAD_END + len(tail))
        return MAGIC + head + tail + self.audio + bytes.fromhex(m.get("slack", ""))

    # ── directory form ───────────────────────────────────────────────────

    def unpack(self, directory, stem):
        os.makedirs(directory, exist_ok=True)
        m = self.meta
        samples = self.audio.translate(_FLIP) if m["bits_per_sample"] == 8 else self.audio
        align = m["channels"] * m["bits_per_sample"] // 8
        fmt = struct.pack("<HHIIHH", 1, m["channels"], m["sample_rate"], m["sample_rate"] * align, align,
                          m["bits_per_sample"])
        wav = (b"RIFF" + struct.pack("<I", 36 + len(samples)) + b"WAVEfmt " + struct.pack("<I", 16) + fmt + b"data"
               + struct.pack("<I", len(samples)) + samples)
        file_name = stem + ".wav"
        write_file(os.path.join(directory, file_name), wav)
        manifest = dict(m)
        manifest["file"] = file_name
        return manifest

    @classmethod
    def pack(cls, directory, manifest):
        meta = {k: v for k, v in manifest.items() if k != "file"}
        samples, fmt = _read_wav(read_file(os.path.join(directory, manifest["file"])))
        meta["channels"], meta["sample_rate"], meta["bits_per_sample"] = fmt[1], fmt[2], fmt[5]
        if meta["bits_per_sample"] == 8:
            samples = samples.translate(_FLIP)
        return cls(meta, samples)
