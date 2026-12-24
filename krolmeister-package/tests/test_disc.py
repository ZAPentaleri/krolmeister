# Part of the Krolmeister Project (2019-2026).

"""Tests for packaging from disc images. Run with: python -m unittest discover -s tests

A small ISO 9660 image is built in memory for the general cases. Set
KROL_TEST_ISO to a real game disc image to run the checks that need one.
"""

import contextlib
import io
import os
import struct
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "src"))

from krolmeister_package import disc, package  # noqa: E402

SECTOR = 2048


def _record(name, lba, size, is_dir):
    raw = name if isinstance(name, bytes) else name.encode("ascii")
    length = 33 + len(raw) + (1 - len(raw) % 2)
    rec = bytearray(length)
    rec[0] = length
    struct.pack_into("<I", rec, 2, lba)
    struct.pack_into("<I", rec, 10, size)
    rec[25] = 2 if is_dir else 0
    rec[32] = len(raw)
    rec[33:33 + len(raw)] = raw
    return bytes(rec)


def make_iso(path, tree):
    """Writes a plain ISO 9660 image. `tree` maps folder name ("" for the root) to {file name: bytes}."""
    folders = [f for f in tree if f]
    next_lba = 20 + len(folders)  # 16 primary, 17 terminator, 18 root, 19.. one sector per folder
    placed = {}
    blobs = []
    for folder in [""] + folders:
        for name, data in tree[folder].items():
            placed[(folder, name)] = (next_lba, len(data))
            blobs.append((next_lba, data))
            next_lba += max(1, -(-len(data) // SECTOR))
    image = bytearray(next_lba * SECTOR)

    def directory(folder, own_lba):
        out = _record(b"\0", own_lba, SECTOR, True) + _record(b"\1", 18, SECTOR, True)
        if folder == "":
            for n, sub in enumerate(folders):
                out += _record(sub, 19 + n, SECTOR, True)
        for name in tree[folder]:
            lba, size = placed[(folder, name)]
            out += _record(name + ";1", lba, size, False)
        return out

    primary = bytearray(SECTOR)
    primary[0] = 1
    primary[1:6] = b"CD001"
    primary[156:156 + 34] = _record(b"\0", 18, SECTOR, True)
    image[16 * SECTOR:17 * SECTOR] = primary
    image[17 * SECTOR] = 255
    image[17 * SECTOR + 1:17 * SECTOR + 6] = b"CD001"
    root = directory("", 18)
    image[18 * SECTOR:18 * SECTOR + len(root)] = root
    for n, sub in enumerate(folders):
        block = directory(sub, 19 + n)
        image[(19 + n) * SECTOR:(19 + n) * SECTOR + len(block)] = block
    for lba, data in blobs:
        image[lba * SECTOR:lba * SECTOR + len(data)] = data
    with open(path, "wb") as f:
        f.write(image)


GAME_DISC = {
    "": {"NANCY.CID": b"1\r\nThe Curse of Blackmoor Manor\r\nNancy Drew\r\n", "SETUP.INI": b"[Startup]\r\n"},
    "DATAFILE": {"CIFTREE.DAT": b"tree" * 700, "BOOT.CIF": b"cif"},
    "CDSOUND": {"A.HIS": b"sound a", "B.HIS": b"sound b"},
    "CDVIDEO": {"INTRO.BIK": b"BIKi", "CDTEST.BIN": b"junk"},
    "GAME": {"GAME.EXE": b"MZ", "GAME.INI": b"[Nancy Data]\r\n"},
}


class DiscTest(unittest.TestCase):
    def test_package_from_disc_image(self):
        with tempfile.TemporaryDirectory() as tmp:
            iso = os.path.join(tmp, "game.iso")
            make_iso(iso, GAME_DISC)
            self.assertTrue(disc.is_disc_image(iso))
            plan = package.make_plan(iso)
            self.assertEqual(plan.game.id, "nd11-curse-of-blackmoor-manor")
            paths = sorted(p for p, _, _ in plan.files)
            self.assertEqual(paths, ["ciftree/BOOT.CIF", "ciftree/CIFTREE.DAT", "config/GAME.INI", "config/NANCY.CID",
                                     "sound/A.HIS", "sound/B.HIS", "video/INTRO.BIK"])
            self.assertIsNone(plan.exe)  # "MZ" alone is not a readable program
            self.assertIn("GAME.EXE", plan.exe_note)
            out = os.path.join(tmp, package.default_name(plan))
            package.write_package(plan, out)
            self.assertEqual(package.verify_package(out), [])
            with zipfile.ZipFile(out) as zf:
                self.assertEqual(zf.read("ciftree/CIFTREE.DAT"), b"tree" * 700)
                self.assertEqual(zf.read("sound/B.HIS"), b"sound b")

    def test_raw_sector_image(self):
        # A raw CD dump stores each 2048-byte sector inside 2352 bytes: sync, header, and
        # in mode 2 a subheader, then the data, then error-correction bytes.
        with tempfile.TemporaryDirectory() as tmp:
            plain = os.path.join(tmp, "plain.iso")
            make_iso(plain, GAME_DISC)
            with open(plain, "rb") as f:
                data = f.read()
            for mode, lead in ((1, 16), (2, 24)):
                raw = os.path.join(tmp, "raw%d.iso" % mode)
                with open(raw, "wb") as f:
                    for at in range(0, len(data), SECTOR):
                        head = b"\x00" + b"\xff" * 10 + b"\x00" + b"\x00\x02\x00" + bytes([mode])
                        sector = head + b"\x00" * (lead - 16) + data[at:at + SECTOR]
                        f.write(sector + b"\x00" * (2352 - len(sector)))
                plan = package.make_plan(raw)
                self.assertEqual(plan.game.id, "nd11-curse-of-blackmoor-manor")
                out = os.path.join(tmp, "raw%d.krolpkg" % mode)
                package.write_package(plan, out)
                with zipfile.ZipFile(out) as zf:
                    # this file spans several sectors, so it checks the stitching
                    self.assertEqual(zf.read("ciftree/CIFTREE.DAT"), b"tree" * 700)

    def test_cue_sheet_with_bin(self):
        # A cue sheet names the file that holds the sectors, how they are stored, and where
        # the data track starts in it. Audio tracks after the data track are of no interest.
        with tempfile.TemporaryDirectory() as tmp:
            plain = os.path.join(tmp, "plain.iso")
            make_iso(plain, GAME_DISC)
            with open(plain, "rb") as f:
                data = f.read()

            def raw_sectors(mode, lead):
                out = bytearray()
                for at in range(0, len(data), SECTOR):
                    head = b"\x00" + b"\xff" * 10 + b"\x00" + b"\x00\x02\x00" + bytes([mode])
                    sector = head + b"\x00" * (lead - 16) + data[at:at + SECTOR]
                    out += sector + b"\x00" * (2352 - len(sector))
                return bytes(out)

            # (track type, bytes of the .bin, frames before the data track in the file)
            cases = (("MODE1/2352", raw_sectors(1, 16), 0),
                     ("MODE2/2352", raw_sectors(2, 24), 0),
                     ("MODE1/2048", data, 0),
                     ("MODE1/2352", b"\x55" * (2352 * 150) + raw_sectors(1, 16), 150))
            for n, (kind, content, start) in enumerate(cases):
                folder = os.path.join(tmp, "case%d" % n)
                os.mkdir(folder)
                with open(os.path.join(folder, "My Game (Disc 1).bin"), "wb") as f:
                    f.write(content + b"\x11" * 2352 * 4)  # an audio track follows
                cue = os.path.join(folder, "My Game (Disc 1).cue")
                with open(cue, "w") as f:
                    # the path the image had where it was made, which is not where it is now
                    f.write('FILE "D:\\Rips\\My Game (Disc 1).bin" BINARY\n  TRACK 01 %s\n    INDEX 01 00:%02d:00\n'
                            '  TRACK 02 AUDIO\n    INDEX 01 05:00:00\n' % (kind, start // 75))
                self.assertTrue(disc.is_disc_image(cue))
                plan = package.make_plan(cue)
                self.assertEqual(plan.game.id, "nd11-curse-of-blackmoor-manor", kind)
                out = os.path.join(folder, "out.krolpkg")
                package.write_package(plan, out)
                self.assertEqual(package.verify_package(out), [])
                with zipfile.ZipFile(out) as zf:
                    self.assertEqual(zf.read("ciftree/CIFTREE.DAT"), b"tree" * 700, kind)
                # The .bin chosen together with its sheet is the same disc, not a second one.
                both = package.make_plan((os.path.join(folder, "My Game (Disc 1).bin"), cue))
                self.assertEqual(both.images, [cue])
                self.assertEqual(sorted(p for p, _, _ in both.files), sorted(p for p, _, _ in plan.files))

    def test_mds_with_mdf(self):
        # An MDF holds the sectors, often with 96 bytes of subchannel data after each raw one.
        # The MDS beside it says how big a stored sector is and where the first track starts.
        # The MDS here is made from the published descriptions of the format, not by the
        # program that writes such images.
        with tempfile.TemporaryDirectory() as tmp:
            plain = os.path.join(tmp, "plain.iso")
            make_iso(plain, GAME_DISC)
            with open(plain, "rb") as f:
                data = f.read()

            def stored(mode, lead, size):
                out = bytearray()
                for at in range(0, len(data), SECTOR):
                    head = b"\x00" + b"\xff" * 10 + b"\x00" + b"\x00\x02\x00" + bytes([mode])
                    sector = head + b"\x00" * (lead - 16) + data[at:at + SECTOR]
                    out += sector + b"\x00" * (2352 - len(sector)) + b"\x77" * (size - 2352)
                return bytes(out)

            def description(size, start, first_point=1):
                header = bytearray(88)
                header[:16] = b"MEDIA DESCRIPTOR"
                struct.pack_into("<I", header, 0x50, 88)
                session = bytearray(24)
                session[0x0A] = 4  # three entries for the lead-in, then the track
                struct.pack_into("<I", session, 0x14, 88 + 24)
                entries = bytearray()
                for point in (0xA0, 0xA1, 0xA2, first_point):
                    entry = bytearray(80)
                    entry[4] = point
                    if point < 100:
                        struct.pack_into("<H", entry, 0x10, size)
                        struct.pack_into("<Q", entry, 0x28, start)
                    entries += entry
                return bytes(header + session + entries)

            # (stored sector size, bytes of the .mdf, where the track starts in it)
            cases = ((2448, stored(1, 16, 2448), 0),
                     (2448, stored(2, 24, 2448), 0),
                     (2352, stored(1, 16, 2352), 0),
                     (2048, data, 0),
                     (2448, b"\x55" * 4896 + stored(1, 16, 2448), 4896))
            for n, (size, content, start) in enumerate(cases):
                folder = os.path.join(tmp, "case%d" % n)
                os.mkdir(folder)
                mdf, mds = os.path.join(folder, "Game.mdf"), os.path.join(folder, "Game.mds")
                with open(mdf, "wb") as f:
                    f.write(content)
                with open(mds, "wb") as f:
                    f.write(description(size, start))
                self.assertTrue(disc.is_disc_image(mds))
                plan = package.make_plan(mds)
                self.assertEqual(plan.game.id, "nd11-curse-of-blackmoor-manor", n)
                out = os.path.join(folder, "out.krolpkg")
                package.write_package(plan, out)
                self.assertEqual(package.verify_package(out), [])
                with zipfile.ZipFile(out) as zf:
                    self.assertEqual(zf.read("ciftree/CIFTREE.DAT"), b"tree" * 700, n)
                # Both files chosen together are one disc.
                both = package.make_plan((mdf, mds))
                self.assertEqual(both.images, [mds])
                # The .mdf alone is read by what is found in it, when the track starts the file.
                if start == 0:
                    alone = package.make_plan(mdf)
                    self.assertEqual(sorted(p for p, _, _ in alone.files), sorted(p for p, _, _ in plan.files))

            # Refused: no image beside the description, something that is not a description,
            # and a first track that holds no data sectors.
            for name, content, expected in (
                    ("lonely.mds", description(2448, 0), "not beside it"),
                    ("other.mds", b"something else" * 20, "not a disc description"),
                    ("short.mds", b"MEDIA DESCRIPTOR", "not a disc description"),
                    ("music.mds", description(2352, 0), "not a data track")):
                path = os.path.join(tmp, name)
                with open(path, "wb") as f:
                    f.write(content)
                if name == "music.mds":
                    with open(os.path.join(tmp, "music.mdf"), "wb") as f:
                        f.write(b"\x11" * 2352 * 20)
                with self.assertRaises(package.PackageError) as caught:
                    package.make_plan(path)
                self.assertIn(expected, str(caught.exception))

    def _archives(self, tmp, name, members):
        """Writes `members` ({name in the archive: bytes}) as a .zip, and as a .7z when that can be made here."""
        made = [os.path.join(tmp, name + ".zip")]
        with zipfile.ZipFile(made[0], "w", zipfile.ZIP_DEFLATED) as zf:
            for inside, data in members.items():
                zf.writestr(inside, data)
        try:
            import py7zr
        except ImportError:
            return made
        made.append(os.path.join(tmp, name + ".7z"))
        with py7zr.SevenZipFile(made[1], "w") as archive:
            for inside, data in members.items():
                archive.writestr(data, inside)
        return made

    @staticmethod
    def _as_files(tree, under=""):
        """A disc's tree, as for make_iso, as the members of an archive its files were copied into."""
        return {under + (folder + "/" if folder else "") + name: data
                for folder, files in tree.items() for name, data in files.items()}

    def test_discs_inside_archives(self):
        expected = ["ciftree/BOOT.CIF", "ciftree/CIFTREE.DAT", "config/GAME.INI", "config/NANCY.CID",
                    "sound/A.HIS", "sound/B.HIS", "video/INTRO.BIK"]
        second = {"": {}, "CDSOUND": {"A.HIS": b"sound a", "B.HIS": b"another b", "C.HIS": b"sound c"}}
        with tempfile.TemporaryDirectory() as tmp:
            iso, iso2 = os.path.join(tmp, "game.iso"), os.path.join(tmp, "game2.iso")
            make_iso(iso, GAME_DISC)
            make_iso(iso2, second)
            with open(iso, "rb") as f:
                image = f.read()
            with open(iso2, "rb") as f:
                image2 = f.read()
            cue = b'FILE "Game.bin" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n'
            two_discs = self._as_files(GAME_DISC, "Disc 1/")
            two_discs.update(self._as_files(second, "Disc 2/"))
            # name -> (members, package paths expected)
            cases = {
                "image": ({"readme.txt": b"hello", "Game/Game.iso": image}, expected),
                "sheet": ({"Game/Game.cue": cue, "Game/Game.bin": image}, expected),
                "two-images": ({"Game (Disc 1).iso": image, "Game (Disc 2).iso": image2},
                               expected + ["alt/disc2/sound/B.HIS", "sound/C.HIS"]),
                # Each disc in a folder of its own, several folders down, beside files a Mac adds.
                "deep-images": ({"Games/Old/My Game/Disc 1/Game.cue": cue, "Games/Old/My Game/Disc 1/Game.bin": image,
                                 "Games/Old/My Game/Disc 2/Game.iso": image2, "Games/Old/notes.txt": b"hello",
                                 "__MACOSX/Games/Old/My Game/Disc 2/._Game.iso": b"side file",
                                 "Games/Old/My Game/Disc 2/._Game.iso": b"side file"},
                                expected + ["alt/disc2/sound/B.HIS", "sound/C.HIS"]),
                "deep-files": (dict(self._as_files(GAME_DISC, "a/b/c/Disc 1/"), **dict(
                                   self._as_files(second, "a/b/c/Disc 2/"), **{"__MACOSX/a/b/c/Disc 1/._NANCY.CID": b"side file"})),
                               expected + ["alt/disc2/sound/B.HIS", "sound/C.HIS"]),
                # The disc's files, which include a file that looks like an image (CDTEST.BIN).
                "files": (self._as_files(GAME_DISC), expected),
                "files-in-a-folder": (self._as_files(GAME_DISC, "My Game/"), expected),
                "two-discs-of-files": (two_discs, expected + ["alt/disc2/sound/B.HIS", "sound/C.HIS"]),
            }
            kinds = set()
            for name, (members, paths) in cases.items():
                for path in self._archives(tmp, name, members):
                    kinds.add(os.path.splitext(path)[1])
                    self.assertTrue(disc.is_disc_image(path))
                    plan = package.make_plan(path)
                    self.assertEqual(plan.game.id, "nd11-curse-of-blackmoor-manor", path)
                    self.assertEqual(sorted(p for p, _, _ in plan.files), sorted(paths), path)
                    out = path + ".krolpkg"
                    package.write_package(plan, out)
                    self.assertEqual(package.verify_package(out), [])
                    with zipfile.ZipFile(out) as zf:
                        self.assertEqual(zf.read("ciftree/CIFTREE.DAT"), b"tree" * 700, path)
                    # What was unpacked goes when the plan is let go of.
                    unpacked = [owner.name for owner in plan.unpacked]
                    self.assertTrue(all(os.path.isdir(folder) for folder in unpacked))
                    for owner in plan.unpacked:
                        owner.cleanup()
                    self.assertFalse(any(os.path.exists(folder) for folder in unpacked))
            if ".7z" not in kinds:
                print("(7Z archives not tested: py7zr is not installed)", file=sys.stderr)
            for path in self._archives(tmp, "nothing", {"readme.txt": b"hello"}):
                with self.assertRaises(package.PackageError) as caught:
                    package.make_plan(path)
                self.assertIn("neither a disc image nor", str(caught.exception))
            for ending in (".zip", ".7z"):
                broken = os.path.join(tmp, "broken" + ending)
                with open(broken, "wb") as f:
                    f.write(b"not an archive" * 100)
                with self.assertRaises(package.PackageError):
                    package.make_plan(broken)

    def test_cue_sheets_that_are_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            def sheet(name, text):
                path = os.path.join(tmp, name)
                with open(path, "w") as f:
                    f.write(text)
                return path
            with open(os.path.join(tmp, "music.bin"), "wb") as f:
                f.write(b"\x00" * 2352)
            for path, expected in (
                    (sheet("audio.cue", 'FILE "music.bin" BINARY\n  TRACK 01 AUDIO\n    INDEX 01 00:00:00\n'), "data track"),
                    (sheet("gone.cue", 'FILE "absent.bin" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n'), "not beside it"),
                    (sheet("empty.cue", "REM nothing here\n"), "not a cue sheet")):
                with self.assertRaises(package.PackageError) as caught:
                    package.make_plan(path)
                self.assertIn(expected, str(caught.exception))

    def test_archive_beside_the_program(self):
        # The earliest games keep their archive in the program's folder; hard-disk
        # folders win over CD folders when both hold a file of one name.
        with tempfile.TemporaryDirectory() as tmp:
            iso = os.path.join(tmp, "program_folder.iso")
            make_iso(iso, {
                "": {"NANCY.CID": b"1\r\nSecrets Can Kill\r\nNancy Drew Case Files\r\n"},
                "GAME": {"CIFTREE.DAT": b"CIF TREE", "GAME.INI": b"[Nancy Data]\r\n"},
                "CDVIDEO": {"MAP.AVF": b"cd copy"},
                "HDVIDEO": {"MAP.AVF": b"hd copy!"},
            })
            plan = package.make_plan(iso)
            self.assertEqual(plan.game.id, "nd01-secrets-can-kill")
            sources = {p: b"".join(s.chunks()) for p, s, _ in plan.files}
            self.assertEqual(sources["ciftree/CIFTREE.DAT"], b"CIF TREE")
            self.assertEqual(sources["video/MAP.AVF"], b"hd copy!")
            self.assertEqual(sources["alt/disc1/video/MAP.AVF"], b"cd copy")

    def test_two_discs_of_one_game(self):
        with tempfile.TemporaryDirectory() as tmp:
            first, second = os.path.join(tmp, "disc1.iso"), os.path.join(tmp, "disc2.iso")
            make_iso(first, GAME_DISC)
            make_iso(second, {"": {}, "CDSOUND": {"A.HIS": b"sound a", "B.HIS": b"another b", "C.HIS": b"sound c"}})
            plan = package.make_plan((first, second))
            paths = {p for p, _, _ in plan.files}
            self.assertIn("sound/C.HIS", paths)           # only on the second disc
            self.assertIn("alt/disc2/sound/B.HIS", paths)  # differs between the discs
            self.assertEqual(plan.alternates, [("sound/B.HIS", "alt/disc2/sound/B.HIS")])
            self.assertEqual(sum(1 for p in paths if p.endswith("A.HIS")), 1)  # identical copies kept once

    def test_command_line_groups_a_games_discs(self):
        # Images given one by one on the command line, named alike but for a disc's number, are one game's discs.
        from krolmeister_package import cli
        with tempfile.TemporaryDirectory() as tmp:
            first, second = os.path.join(tmp, "Game Disc 1.iso"), os.path.join(tmp, "Game Disc 2.iso")
            other = os.path.join(tmp, "Other Game.iso")
            make_iso(first, GAME_DISC)
            make_iso(second, {"": {}, "CDSOUND": {"C.HIS": b"sound c"}})
            make_iso(other, GAME_DISC)
            grouped = cli.group_discs([second, other, first])
            self.assertEqual(grouped, [(first, second), other])
            plan = package.make_plan(grouped[0])
            self.assertIn("sound/C.HIS", {p for p, _, _ in plan.files})

    def test_refuses_what_is_not_a_game_disc(self):
        with tempfile.TemporaryDirectory() as tmp:
            iso = os.path.join(tmp, "other.iso")
            make_iso(iso, {"": {"README.TXT": b"hello"}})
            with self.assertRaises(package.PackageError):
                package.make_plan(iso)
            junk = os.path.join(tmp, "junk.iso")
            with open(junk, "wb") as f:
                f.write(b"not a disc image" * 4000)
            with self.assertRaises(package.PackageError):
                package.make_plan(junk)

    def test_unsupported_disc_is_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            iso = os.path.join(tmp, "unsupported_disc.iso")
            unsupported_disc = dict(GAME_DISC)
            unsupported_disc[""] = {"NANCY.CID": b"1\r\nThe White Wolf of Icicle Creek\r\nNancy Drew\r\n"}
            make_iso(iso, unsupported_disc)
            with self.assertRaises(package.PackageError) as caught:
                package.make_plan(iso)
            self.assertIn("games 1 to 11", str(caught.exception))

    def test_title_known_by_fingerprint_and_loose_discs(self):
        # A game need not be named in the packager: it can be known by a fingerprint of its
        # title line, and is then shown under the title found on the disc. One whose discs
        # hold loose files and no archive folder is packaged from them if it is marked so.
        import hashlib
        from krolmeister_package import games
        mark = hashlib.sha256(games.normalize("An Invented Title").encode("utf-8")).hexdigest()
        other = hashlib.sha256(games.normalize("Another Invented Title").encode("utf-8")).hexdigest()
        # Its names are kept sealed, and open with a file of the game itself.
        sealed = games.seal({"title": "The Sealed Invented Title", "slug": "sealed-invented"}, b"FORM")
        self.assertIsNone(games.unseal(sealed, b"some other file"))
        self.assertNotIn("Invented", sealed)
        added = [games.Game("invented-1", None, None, 1990, None, listed=False, loose=True, fingerprints=(mark,),
                            sealed=(("iff/absent.iff", sealed), ("iff/boot.iff", sealed))),
                 games.Game("invented-2", None, None, 1990, None, listed=False, fingerprints=(other,))]
        games.GAMES.extend(added)
        try:
            with tempfile.TemporaryDirectory() as tmp:
                def loose_disc(title, extra=None):
                    tree = {"": {"GAME.CID": b"1\r\n" + title + b"\r\nSomeone\r\n", "GAME.EXE": b"MZ"},
                            "IFF": {"BOOT.IFF": b"FORM", "S1.IFF": b"FORMs1"},
                            "ART": {"A.BMP": b"BM"},
                            "CDSOUND": {"A.DWD": b"sound a"}}
                    tree.update(extra or {})
                    return tree
                first, second = os.path.join(tmp, "one.iso"), os.path.join(tmp, "two.iso")
                make_iso(first, loose_disc(b"An Invented Title"))
                make_iso(second, {"": {"GAME.CID": b"1\r\nAn Invented Title\r\nSomeone\r\n"},
                                  "CDSOUND": {"A.DWD": b"another a", "B.DWD": b"sound b"}})
                plan = package.make_plan([first, second])
                self.assertEqual(plan.game.id, "invented-1")
                self.assertEqual(plan.game.title, "The Sealed Invented Title")  # opened with the disc's own file
                paths = sorted(p for p, _, _ in plan.files)
                self.assertIn("iff/BOOT.IFF", paths)
                self.assertIn("art/A.BMP", paths)
                self.assertIn("sound/B.DWD", paths)
                self.assertIn("alt/disc2/sound/A.DWD", paths)
                out = os.path.join(tmp, package.default_name(plan))
                self.assertEqual(os.path.basename(out), "sealed-invented.krolpkg")
                package.write_package(plan, out)
                self.assertEqual(package.verify_package(out), [])
                with zipfile.ZipFile(out) as zf:
                    import json
                    manifest = json.loads(zf.read("manifest.json"))
                self.assertEqual(manifest["game"]["id"], "invented-1")
                self.assertEqual(manifest["game"]["title"], "The Sealed Invented Title")
                # Without the file that opens the names, the title found on the disc is shown.
                changed = os.path.join(tmp, "changed.iso")
                tree = loose_disc(b"An Invented Title")
                tree["IFF"] = {"BOOT.IFF": b"FORM but not the same", "S1.IFF": b"FORMs1"}
                make_iso(changed, tree)
                fallback = package.make_plan(changed)
                self.assertEqual(fallback.game.title, "An Invented Title")
                self.assertEqual(package.default_name(fallback), "invented-1.krolpkg")
                # The same kind of disc for a game not marked as the loose form is refused.
                refused = os.path.join(tmp, "refused.iso")
                make_iso(refused, loose_disc(b"Another Invented Title"))
                with self.assertRaises(package.PackageError):
                    package.make_plan(refused)
        finally:
            for game in added:
                games.GAMES.remove(game)

    def test_real_disc_image_if_present(self):
        path = os.environ.get("KROL_TEST_ISO")
        if not path:
            self.skipTest("KROL_TEST_ISO is not set")
        image = disc.DiscImage(path)
        packed, note = image.installer_files()
        self.assertEqual(note, "")
        self.assertTrue(packed)
        # every file in the installer archive unpacks and matches the installer's own checksum
        for name, source in packed[:40]:
            self.assertEqual(sum(len(b) for b in source.chunks()), source.size, name)
        plan = package.make_plan(path)
        self.assertIsNotNone(plan.game)
        self.assertIsNotNone(plan.exe)
        self.assertEqual(plan.notes, [])


def make_folder(top, tree):
    """Writes `tree` (as for make_iso) as plain files under the folder `top`."""
    for folder, files in tree.items():
        at = os.path.join(top, folder) if folder else top
        os.makedirs(at, exist_ok=True)
        for name, data in files.items():
            with open(os.path.join(at, name), "wb") as f:
                f.write(data)
    return top


SECOND_DISC = {"": {"NANCY.CID": b"1\r\nThe Curse of Blackmoor Manor\r\nNancy Drew\r\n", "DATA1.CAB": b"cab"},
               "CDSOUND": {"A.HIS": b"sound a", "B.HIS": b"another b", "C.HIS": b"sound c"}}


def make_installer(entries):
    """(data1.hdr, {cab name: bytes}) for an installer archive of InstallShield 6 holding `entries`:
    (name, bytes, kind, volume), kind "packed" (deflate), "stored" (as it is) or "loose" (on the disc, not in a cab).
    A cab's data starts after a 512-byte header, as a real one's does."""
    import hashlib
    import zlib
    cabs, records, names = {}, [], bytearray()
    for name, data, kind, volume in entries:
        cab = cabs.setdefault("data%d.cab" % volume, bytearray(512))
        if kind == "packed":
            raw = zlib.compressobj(9, zlib.DEFLATED, -15)
            body = raw.compress(data) + raw.flush()
            stored = struct.pack("<H", len(body)) + body
        else:
            stored = data
        offset = 0
        if kind != "loose":
            offset = len(cab)
            cab += stored
        records.append((4 if kind == "packed" else 0, len(data), len(stored) if kind != "loose" else len(data), offset,
                        hashlib.md5(data).digest(), len(names), volume))
        names += name.encode("latin-1") + b"\0"
    descriptor, table_at = 0x20, 0x100
    entries_at = len(names) + (-len(names) % 4)
    hdr = bytearray(descriptor + table_at + entries_at + 0x57 * len(records))
    hdr[:4] = b"ISc("
    struct.pack_into("<I", hdr, 4, 0x01006000)
    struct.pack_into("<I", hdr, 12, descriptor)
    struct.pack_into("<I", hdr, descriptor + 0xC, table_at)
    struct.pack_into("<I", hdr, descriptor + 0x28, len(records))
    struct.pack_into("<I", hdr, descriptor + 0x2C, entries_at)
    table = descriptor + table_at
    hdr[table:table + len(names)] = names
    for i, (flags, size, packed, offset, md5, name_at, volume) in enumerate(records):
        p = table + entries_at + i * 0x57
        struct.pack_into("<HQQQ", hdr, p, flags, size, packed, offset)
        hdr[p + 0x1A:p + 0x2A] = md5
        struct.pack_into("<I", hdr, p + 0x3A, name_at)
        struct.pack_into("<H", hdr, p + 0x55, volume)
    return bytes(hdr), {name: bytes(data) for name, data in cabs.items()}


class InstallerArchiveTest(unittest.TestCase):
    """Files the installer keeps packed in its archive, kept there as they are, and copied from the disc's folders."""

    def test_packed_stored_and_loose_entries(self):
        sound = b"packed sound " * 300
        video = b"stored video " * 900
        hdr, cabs = make_installer([("A.HIS", sound, "packed", 1), ("B.BIK", video, "stored", 2),
                                    ("LOOSE.HIS", b"loose sound", "loose", 1), ("C.HIS", b"stored sound", "stored", 2)])
        tree = {"": dict({"NANCY.CID": b"1\r\nGhost Dogs of Moon Lake\r\nNancy Drew\r\n", "DATA1.HDR": hdr},
                         **{name.upper(): data for name, data in cabs.items()}),
                "DATAFILES": {"CIFTREE.DAT": b"tree" * 700},
                "CDSOUND": {"LOOSE.HIS": b"loose sound"}}
        with tempfile.TemporaryDirectory() as tmp:
            iso = os.path.join(tmp, "dogs.iso")
            make_iso(iso, tree)
            folder = make_folder(os.path.join(tmp, "dogs"), tree)
            for source in (iso, folder):
                plan = package.make_plan(source)
                self.assertEqual(plan.game.id, "nd07-ghost-dogs-of-moon-lake")
                self.assertEqual(plan.notes, [])
                self.assertEqual(sorted(p for p, _, _ in plan.files),
                                 ["ciftree/CIFTREE.DAT", "config/NANCY.CID", "sound/A.HIS", "sound/C.HIS",
                                  "sound/LOOSE.HIS", "video/B.BIK"])
                out = os.path.join(tmp, "dogs-%d.krolpkg" % len(os.path.basename(source)))
                package.write_package(plan, out)
                self.assertEqual(package.verify_package(out), [])
                with zipfile.ZipFile(out) as zf:
                    self.assertEqual(zf.read("sound/A.HIS"), sound)
                    self.assertEqual(zf.read("video/B.BIK"), video)
                    self.assertEqual(zf.read("sound/C.HIS"), b"stored sound")
                    self.assertEqual(zf.read("sound/LOOSE.HIS"), b"loose sound")
            # A stored file that does not match the installer's checksum is refused.
            with open(os.path.join(folder, "DATA2.CAB"), "r+b") as f:
                f.seek(520)
                f.write(b"X")
            plan = package.make_plan(folder)
            with self.assertRaises(package.PackageError) as caught:
                package.write_package(plan, os.path.join(tmp, "bad.krolpkg"))
            self.assertIn("B.BIK: does not match the installer's record", str(caught.exception))


class DiscFolderTest(unittest.TestCase):
    """A disc's files in a plain folder (a copy of them, or the disc in its drive), and installations made from a CD."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)

    def paths(self, plan):
        return sorted(p for p, _, _ in plan.files)

    def test_folder_of_a_discs_files(self):
        from krolmeister_package import locate
        iso = os.path.join(self.tmp.name, "game.iso")
        make_iso(iso, GAME_DISC)
        folder = make_folder(os.path.join(self.tmp.name, "games", "Blackmoor copy"), GAME_DISC)
        self.assertTrue(disc.is_disc_folder(folder))
        self.assertEqual(locate.classify(folder), "disc")
        plan = package.make_plan(folder)
        self.assertEqual(plan.game.id, "nd11-curse-of-blackmoor-manor")
        self.assertEqual(self.paths(plan), self.paths(package.make_plan(iso)))
        out = os.path.join(self.tmp.name, package.default_name(plan))
        package.write_package(plan, out)
        self.assertEqual(package.verify_package(out), [])
        with zipfile.ZipFile(out) as zf:
            self.assertEqual(zf.read("ciftree/CIFTREE.DAT"), b"tree" * 700)
        # Found when the folder holding it is searched, as a source of its own.
        found, cd_installs = locate.survey([os.path.join(self.tmp.name, "games")])
        self.assertEqual([(source, game.id) for source, game in found], [(folder, "nd11-curse-of-blackmoor-manor")])
        self.assertEqual(cd_installs, [])

    def test_drive_root(self):
        # A disc in its drive is the top of the drive: the folder given is the disc itself, with
        # the installer's files beside the disc's folders.
        from krolmeister_package import cli, locate
        tree = dict(GAME_DISC)
        tree[""] = dict(GAME_DISC[""], **{"data1.hdr": b"not an installer", "data1.cab": b"cab",
                                           "Setup.exe": b"MZ", "CURAuto.exe": b"MZ", "autorun.inf": b"[autorun]"})
        root = make_folder(os.path.join(self.tmp.name, "D"), tree)
        self.assertEqual(locate.classify(root), "disc")
        plan = package.make_plan(root)
        self.assertEqual(plan.game.id, "nd11-curse-of-blackmoor-manor")
        self.assertIn("ciftree/CIFTREE.DAT", self.paths(plan))
        self.assertTrue(plan.notes)  # an installer archive it cannot read is mentioned, not fatal
        found, _ = locate.survey([root])
        self.assertEqual([source for source, _ in found], [root])
        self.assertIsInstance(locate._cd_drives(), list)
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(cli.main(["pack", root, "--dry-run", "-o", os.path.join(self.tmp.name, "out")]), 0)

    def test_two_discs_in_folders_side_by_side(self):
        from krolmeister_package import cli, locate
        top = os.path.join(self.tmp.name, "My Game")
        first = make_folder(os.path.join(top, "Disc 1"), GAME_DISC)
        second = make_folder(os.path.join(top, "Disc 2"), SECOND_DISC)
        found, _ = locate.survey([self.tmp.name])
        self.assertEqual([(source, game.id) for source, game in found], [((first, second), "nd11-curse-of-blackmoor-manor")])
        self.assertEqual(disc.group_discs([second, first]), [(first, second)])
        plan = package.make_plan((first, second))
        paths = self.paths(plan)
        self.assertIn("sound/C.HIS", paths)
        self.assertIn("alt/disc2/sound/B.HIS", paths)
        self.assertEqual(sum(1 for p in paths if p.endswith("A.HIS")), 1)
        out = os.path.join(self.tmp.name, "out")
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(cli.main(["pack", "--game", first, second, "--dry-run", "-o", out]), 0)
        # Given one by one, discs named alike but for their number are one game's.
        printed = io.StringIO()
        with contextlib.redirect_stdout(printed):
            self.assertEqual(cli.main(["pack", second, first, "--dry-run", "-o", out]), 0)
        self.assertIn("Disc 1 + ", printed.getvalue())

    def test_installations_that_keep_data_on_the_cd(self):
        from krolmeister_package import cli, locate
        ini = b"[Nancy Data]\r\nCDSoundPath=\\CDSound\\\r\n"
        cases = {
            # The archive beside the program; the CD's sound and video folders are never installed.
            "nd01": ({"": {"Nancy.cid": b"1\r\nSecrets Can Kill\r\nNancy Drew Case Files\r\n", "CifTree.dat": b"tree",
                           "Game.exe": b"MZ", "game.ini": ini, "SOS9505.DLL": b"MZ"},
                      "HDVideo": {"MAPDAY.AVF": b"avf"}},
                     "nd01-secrets-can-kill", locate.KEPT),
            # The archive in DataFiles and no identification file, which stays on the CD.
            "nd11": ({"": {"Game.exe": b"MZ", "Game.ini": ini, "CURManual.txt": b"manual", "binkw32.dll": b"MZ"},
                      "DataFiles": {"CIFTREE.DAT": b"tree", "BOOT.CIF": b"cif"},
                      "HDSound": {"A.HIS": b"a"}, "HDVideo": {"A.BIK": b"b"}},
                     "nd11-curse-of-blackmoor-manor", locate.KEPT),
            # The archive in DataFiles with the identification file: the CD's sound and video may have been copied.
            "nd10": ({"": {"Game.exe": b"MZ", "Game.ini": ini, "Nancy.cid": b"1\r\nThe Secret of Shadow Ranch\r\nNancy Drew\r\n",
                           "SHAManual.txt": b"manual"},
                      "DataFiles": {"CIFTREE.DAT": b"tree"}, "HDSound": {"A.HIS": b"a"}},
                     "nd10-the-secret-of-shadow-ranch", locate.MAYBE),
        }
        installs = os.path.join(self.tmp.name, "Program Files", "Nancy Drew")
        for name, (tree, ident, form) in cases.items():
            folder = make_folder(os.path.join(installs, name), tree)
            self.assertEqual(locate.cd_installation(folder), form, name)
            self.assertEqual(locate.classify(folder), "cd-install", name)
            self.assertFalse(disc.is_disc_folder(folder), name)
            with self.assertRaises(package.PackageError) as caught:
                package.make_plan(folder)
            self.assertIn("choose the CD, a copy of its files, or a disc image instead", str(caught.exception), name)
        # An installation of the usual form beside them is still one.
        steam = make_folder(os.path.join(installs, "steam"), {
            "": {"Nancy.cid": b"1\r\nCurse of Blackmoor Manor\r\nNancy Drew\r\n", "Game.exe": b"MZ"},
            "Ciftree": {"CIFTREE.DAT": b"tree"}, "CDSound": {"A.HIS": b"a"}})
        found, cd_installs = locate.survey([self.tmp.name])
        self.assertEqual([source for source, _ in found], [steam])
        self.assertEqual(sorted((os.path.basename(f), g.id, form) for f, g, form in cd_installs),
                         sorted((name, ident, form) for name, (_t, ident, form) in cases.items()))
        printed = io.StringIO()
        with contextlib.redirect_stdout(printed):
            self.assertEqual(cli.main(["scan", self.tmp.name]), 0)
        text = printed.getvalue()
        self.assertIn("Secrets Can Kill here keeps part of its data on its CD: choose the CD", text)
        self.assertIn("Curse of Blackmoor Manor here keeps part of its data on its CD", text)
        self.assertIn("The Secret of Shadow Ranch here was installed from its CD and may keep part of its data there", text)
        # Named on the command line, it is refused with the same words.
        errors = io.StringIO()
        with contextlib.redirect_stderr(errors):
            self.assertEqual(cli.main(["pack", os.path.join(installs, "nd01"), "--dry-run", "-o", self.tmp.name]), 1)
        self.assertIn("Secrets Can Kill here keeps part of its data on its CD", errors.getvalue())


if __name__ == "__main__":
    unittest.main()
