# Part of the Krolmeister Project (2019-2026).

"""Round-trip tests on synthetic data. They need no game files.

Run with: python -m unittest discover -s tests
"""

import os
import random
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "src"))

from krolmeister_extract import formats, lzss  # noqa: E402
from krolmeister_extract.avf import AvfFile  # noqa: E402
from krolmeister_extract.bink import BinkFile  # noqa: E402
from krolmeister_extract.cif import CifFile  # noqa: E402
from krolmeister_extract.ciftree import CifTree, Entry  # noqa: E402
from krolmeister_extract.his import HisFile  # noqa: E402
from krolmeister_extract.iff import IffFile  # noqa: E402


def sample_payloads():
    rng = random.Random(7)
    words = [bytes(rng.randrange(256) for _ in range(rng.randrange(1, 9))) for _ in range(40)]
    return [
        b"",
        b"A",
        b"hello hello hello hello",
        b" " * 5000,
        bytes(rng.randrange(256) for _ in range(3000)),
        b"".join(rng.choice(words) for _ in range(2500)),
    ]


def hashed_entry(name, data, cif_type=3):
    info = {"type": cif_type, "src": [0, 0, 0, 0], "dest": [0, 0, 0, 0], "width": 0, "pitch": 0, "height": 0,
            "depth": 0, "comp": 2}
    return Entry(name, info, data=data)


class LzssTest(unittest.TestCase):
    def test_round_trip(self):
        for data in sample_payloads():
            packed = lzss.compress(data)
            self.assertEqual(lzss.decompress(packed, len(data)), data)
            self.assertEqual(lzss.consumed(packed, len(data)), len(packed))

    def test_known_stream(self):
        # Eight literals: one flag byte 0xFF, then the bytes, each offset by its position.
        self.assertEqual(lzss.compress(b"ABCDEFGH"), bytes([0xFF]) + bytes((b + i + 1) & 0xFF for i, b in enumerate(b"ABCDEFGH")))


class CifTreeTest(unittest.TestCase):
    def build_hashed(self):
        meta = {"format": "ciftree-hashed", "magic": "CIF TREE WayneSikes", "version": [2, 1], "flags": 0,
                "hash": "sum"}
        entries = [hashed_entry("ENTRY%d" % n, data) for n, data in enumerate(sample_payloads())]
        return CifTree("hashed", meta, entries)

    def build_flat(self):
        entries = [Entry("FILE%d_SC" % n, {"type": 3, "header": [0, 0, 0]}, data=data)
                   for n, data in enumerate(sample_payloads())]
        return CifTree("flat", {"format": "ciftree-flat", "name_size": 64}, entries)

    def check(self, tree):
        raw = tree.build()
        parsed = CifTree.parse(raw)
        self.assertEqual([e.data for e in parsed.entries], [e.data for e in tree.entries])
        self.assertEqual(parsed.build(), raw)
        self.assertEqual(parsed.build(recompress=True), raw)
        with tempfile.TemporaryDirectory() as tmp:
            parsed.unpack(tmp)
            self.assertEqual(formats.build(formats.pack(tmp)), raw)

    def test_hashed(self):
        self.check(self.build_hashed())

    def test_flat(self):
        self.check(self.build_flat())

    def test_detect(self):
        self.assertEqual(formats.detect(self.build_hashed().build()[:64]), "ciftree")
        self.assertEqual(formats.detect(self.build_flat().build()[:64]), "ciftree")


class CifFileTest(unittest.TestCase):
    def test_v2(self):
        meta = {"format": "cif-v2", "magic": "CIF FILE WayneSikes", "version": [2, 1], "type": 3,
                "src": [0, 0, 0, 0], "dest": [0, 0, 0, 0], "width": 0, "pitch": 0, "height": 0, "depth": 0, "comp": 2}
        raw = CifFile(meta, sample_payloads()[5]).build()
        parsed = CifFile.parse(raw)
        self.assertEqual(parsed.data, sample_payloads()[5])
        self.assertEqual(parsed.build(recompress=True), raw)
        self.assertEqual(formats.detect(raw[:64]), "cif")

    def test_v3(self):
        raw = CifFile({"format": "cif-v3", "type": 3, "header": [0, 0, 0]}, b"\x1bLua body").build()
        self.assertEqual(CifFile.parse(raw).build(), raw)
        self.assertEqual(formats.detect(raw[:64]), "cif")


class HisTest(unittest.TestCase):
    def meta(self, **extra):
        m = {"format": "his", "version": 2, "codec": "pcm", "format_tag": 1, "channels": 1, "sample_rate": 22050,
             "byte_rate": 22050, "block_align": 1, "bits_per_sample": 8}
        m.update(extra)
        return m

    def check(self, his):
        raw = his.build()
        parsed = HisFile.parse(raw)
        self.assertEqual(parsed.build(), raw)
        with tempfile.TemporaryDirectory() as tmp:
            formats.unpack(parsed, tmp, "sound")
            self.assertEqual(formats.build(formats.pack(tmp)), raw)

    def test_pcm(self):
        self.check(HisFile(self.meta(), bytes(range(200))))

    def test_pcm_padded(self):
        self.check(HisFile(self.meta(pad="0000"), bytes(range(200))))

    def test_ogg(self):
        self.check(HisFile(self.meta(codec="ogg", pcm_size=1234), b"OggS" + bytes(60)))
        self.check(HisFile(self.meta(codec="ogg", pcm_size=1234, pad="0000"), b"OggS" + bytes(60)))


class AvfTest(unittest.TestCase):
    def test_round_trip(self):
        meta = {"format": "avf", "id": "AVF WayneSikes", "version": [2, 0], "unknown": 0, "width": 4, "height": 2,
                "depth": 16, "frame_time_ms": 66, "compression": 2}
        frames = [({"type": 0}, bytes(range(16))), ({"type": 2}, b"\x20" + bytes(30)), ({"type": 0}, bytes(16))]
        raw = AvfFile(meta, frames).build()
        parsed = AvfFile.parse(raw)
        self.assertEqual([d for _, d in parsed.frames], [d for _, d in frames])
        self.assertEqual(parsed.build(recompress=True), raw)
        with tempfile.TemporaryDirectory() as tmp:
            parsed.unpack(tmp)
            self.assertEqual(formats.build(formats.pack(tmp)), raw)


class BinkTest(unittest.TestCase):
    def check(self, meta, frames):
        raw = BinkFile(meta, frames).build()
        # Left alone unless asked for.
        self.assertIsNone(formats.detect(raw[:64]))
        self.assertEqual(formats.detect(raw[:64], bink=True), "bink")
        parsed = BinkFile.parse(raw)
        self.assertEqual(parsed.meta, meta)
        self.assertEqual(parsed.frames, frames)
        self.assertEqual(parsed.build(), raw)
        with tempfile.TemporaryDirectory() as tmp:
            formats.unpack(parsed, tmp)
            self.assertEqual(formats.build(formats.pack(tmp)), raw)
        return raw

    def meta(self, signature, **extra):
        meta = {"format": "bink", "signature": signature, "generation": 1 if signature[:3] == "BIK" else 2, "width": 8,
                "height": 4, "fps": [15, 1], "video_flags": 16, "sound_tracks": []}
        meta.update(extra)
        return meta

    def test_both_generations(self):
        frames = [({"key": True}, bytes(range(16))), ({"key": False}, bytes(8)), ({"key": False}, bytes(range(12)))]
        for signature in ("BIKi", "KB2f", "KB2g"):
            raw = self.check(self.meta(signature), frames)
            self.assertEqual(struct.unpack_from("<I", raw, 4)[0], len(raw) - 8)
            self.assertEqual(struct.unpack_from("<I", raw, 12)[0], 16)

    def test_oddities_are_kept(self):
        frames = [({"key": True}, bytes(range(16))), ({"key": True}, bytes(4))]
        track = {"largest_decoded": 4096, "sample_rate": 22050, "flags": 0x7000, "id": 0}
        # Bytes after the last frame that the header's length leaves out, as some files have.
        self.check(self.meta("KB2g", trailer="00" * 16, size_field=44 + 12 + 20 - 8), frames)
        self.check(self.meta("BIKi", sound_tracks=[track, dict(track, id=1)]), frames)
        self.check(self.meta("KB2j", extra_field=7, largest_frame=99, frame_count_again=3, end_marked=True), frames)
        self.check(self.meta("BIKi"), [])


class EarliestFormatsTest(unittest.TestCase):
    def test_alg_video(self):
        meta = {"format": "avf", "id": "ALG", "version": [1, 0], "unknown": 1, "width": 4, "height": 4, "depth": 8,
                "frame_time_ms": 66, "compression": 2}
        frames = [({"type": 0}, bytes(range(16))), ({"type": 0}, bytes(16))]
        raw = AvfFile(meta, frames).build()
        self.assertEqual(formats.detect(raw[:64]), "avf")
        parsed = AvfFile.parse(raw)
        self.assertEqual([d for _, d in parsed.frames], [d for _, d in frames])
        self.assertEqual(parsed.build(recompress=True), raw)
        with tempfile.TemporaryDirectory() as tmp:
            parsed.unpack(tmp)
            self.assertEqual(formats.build(formats.pack(tmp)), raw)

    def test_diamondware(self):
        from krolmeister_extract.dwd import DwdFile
        meta = {"format": "dwd", "version": [1, 0], "sound_id": 7, "sample_rate": 16384, "channels": 1,
                "bits_per_sample": 8, "peak": 127, "header_tail": "000000000000"}
        raw = DwdFile(meta, bytes(range(256))).build()
        self.assertEqual(formats.detect(raw[:64]), "dwd")
        parsed = DwdFile.parse(raw)
        self.assertEqual(parsed.build(), raw)
        with tempfile.TemporaryDirectory() as tmp:
            formats.unpack(parsed, tmp, "sound")
            self.assertEqual(formats.build(formats.pack(tmp)), raw)

    def test_form_tag(self):
        body = b"SCEN" + b"SSUM" + struct.pack(">I", 4) + b"abcd"
        raw = b"FORM" + struct.pack(">I", len(body)) + body
        self.assertEqual(formats.detect(raw[:64]), "iff")
        with tempfile.TemporaryDirectory() as tmp:
            IffFile.parse(raw).unpack(tmp)
            self.assertEqual(IffFile.pack(tmp).build(), raw)


class ImageTest(unittest.TestCase):
    def test_round_trip(self):
        from krolmeister_extract import image
        rng = random.Random(3)
        for depth in (16, 24, 32):
            raw = bytearray(rng.randrange(256) for _ in range(7 * 5 * depth // 8))
            if depth == 16:
                raw[1::2] = bytes(b & 0x7F for b in raw[1::2])  # top bit is unused
            png = image.pixels_to_png(bytes(raw), 7, 5, depth)
            self.assertIsNotNone(png)
            self.assertEqual(image.png_to_pixels(png, depth), (bytes(raw), 7, 5))

    def test_refuses_inexact(self):
        from krolmeister_extract import image
        self.assertIsNone(image.pixels_to_png(b"\xff\xff" * 4, 2, 2, 16))

    def test_tree_with_image(self):
        info = {"type": 2, "src": [0, 0, 1, 1], "dest": [0, 0, 0, 0], "width": 2, "pitch": 6, "height": 2,
                "depth": 24, "comp": 2}
        meta = {"format": "ciftree-hashed", "magic": "CIF TREE WayneSikes", "version": [2, 1], "flags": 0,
                "hash": "sum"}
        raw = CifTree("hashed", meta, [Entry("PIC_OVL", info, data=bytes(range(12)))]).build()
        with tempfile.TemporaryDirectory() as tmp:
            CifTree.parse(raw).unpack(tmp)
            self.assertTrue(os.path.exists(os.path.join(tmp, "files", "PIC_OVL.png")))
            self.assertEqual(formats.build(formats.pack(tmp)), raw)


class IffTest(unittest.TestCase):
    def test_nested(self):
        def chunk(ident, data):
            return ident + struct.pack(">I", len(data)) + data + (b"\0" if len(data) & 1 else b"")

        inner = b"SCEN" + chunk(b"SSUM", b"summary") + chunk(b"ACT\0", b"record!!")
        body = b"FLAG" + chunk(b"EVNT", b"") + chunk(b"DATA", inner)
        raw = b"DATA" + struct.pack(">I", len(body)) + body
        parsed = IffFile.parse(raw)
        self.assertEqual(parsed.form.ident, "FLAG")
        self.assertEqual(parsed.form.chunks[1].form.ident, "SCEN")
        with tempfile.TemporaryDirectory() as tmp:
            parsed.unpack(tmp)
            self.assertEqual(IffFile.pack(tmp).build(), raw)


if __name__ == "__main__":
    unittest.main()
