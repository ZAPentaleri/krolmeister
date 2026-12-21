# Part of the Krolmeister Project (2019-2026).

"""Tests on a synthetic installation. Run with: python -m unittest discover -s tests"""

import os
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "src"))

from krolmeister_package import games, locate, package  # noqa: E402


def make_install(root, cid_title="The Curse of Blackmoor Manor"):
    files = {
        "Nancy.cid": "1\r\n%s\r\nNancy Drew\r\n" % cid_title,
        "Game.ini": "[Nancy Data]\r\n",
        "Game.exe": "MZ",
        "Ciftree/CIFTREE.DAT": "tree",
        "Ciftree/boot.CIF": "cif",
        "CDSound/A.his": "cd version",
        "HDSound/A.his": "hd version",
        "HDSound/B.his": "same",
        "CDSound/B.his": "same",
        "CDVideo/intro.bik": "BIKi",
        "CDVideo/cdtest.bin": "junk",
    }
    for rel, text in files.items():
        path = os.path.join(root, *rel.split("/"))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", newline="") as f:
            f.write(text)
    return root


class ExeExtractTest(unittest.TestCase):
    def test_rejects_what_it_cannot_read(self):
        from krolmeister_package import exe_extract
        with self.assertRaises(exe_extract.NoExtract):
            exe_extract.analyze(b"MZ")
        with self.assertRaises(exe_extract.NoExtract):
            exe_extract.analyze(b"not a program at all" * 10)

    def test_real_executable_if_present(self):
        # Uses a real disc executable when KROL_TEST_EXE names one; skipped otherwise.
        from krolmeister_package import exe_extract
        path = os.environ.get("KROL_TEST_EXE")
        if not path:
            self.skipTest("KROL_TEST_EXE is not set")
        with open(path, "rb") as f:
            data = f.read()
        section, members = exe_extract.extract(data, "GAME.EXE")
        # the program is packaged whole and unchanged
        self.assertEqual(members, [("exe/GAME.EXE", data)])
        self.assertEqual(section["file"], "exe/GAME.EXE")
        self.assertEqual(section["source"]["size"], len(data))
        for row in section["sections"]:
            self.assertLessEqual(row["file_offset"] + row["size"], len(data))
        self.assertTrue(section["replies"]["routines"])
        self.assertEqual({s["kind"] for s in section["storage"]}, {"flags", "items", "difficulty"})
        self.assertEqual(section["notes"], [])


class EngineTest(unittest.TestCase):
    def test_unknown_data_names_no_engine(self):
        from krolmeister_package import engines
        with self.assertRaises(engines.UnknownEngine):
            engines.identify(lambda path: None)
        with self.assertRaises(engines.UnknownEngine):
            engines.identify(lambda path: b"CIF FILE HerInteractive" + bytes(64) if path == "ciftree/ciftree.dat" else None)

    def test_tables_are_not_keyed_by_title(self):
        from krolmeister_package import engines, games
        folder = os.path.dirname(engines.__file__)
        text = "".join(open(os.path.join(folder, name), encoding="utf-8").read().lower()
                       for name in sorted(os.listdir(folder)) if name.endswith(".py"))
        for game in games.GAMES:
            if game.title:  # a game known only by fingerprint has no title here to look for
                self.assertNotIn(game.title.lower(), text, game.title)
        for engine in engines.ENGINES:
            self.assertTrue(all(isinstance(k, int) and isinstance(v, str) for k, v in engine["records"].items()))

    def test_canonical_numbers(self):
        from krolmeister_package import games
        seen = {}
        for game in games.GAMES:
            self.assertIsNotNone(game.canonical, game.id)
            self.assertRegex(game.canonical, r"^([0-9][0-9]R?|[DV][0-9][0-9])$", game.id)
            self.assertNotIn(game.canonical, seen, game.id)
            seen[game.canonical] = game.id
            if game.number is not None:
                self.assertEqual(game.canonical, "%02d" % game.number)
        self.assertEqual(games.canonical_of("nd11-curse-of-blackmoor-manor"), "11")
        self.assertEqual(games.canonical_of("dossier1-lights-camera-curses"), "D01")
        self.assertIsNone(games.canonical_of("no-such-game"))

    def test_real_installation_if_present(self):
        # KROL_TEST_INSTALL names an installation whose data is of the form KROL_TEST_FORM.
        folder, want = os.environ.get("KROL_TEST_INSTALL"), os.environ.get("KROL_TEST_FORM")
        if not folder or not want:
            self.skipTest("KROL_TEST_INSTALL and KROL_TEST_FORM are not set")
        form, records, note, puzzles = package.engine_of(package.make_plan(folder))
        self.assertTrue(set(puzzles) <= set(records.values()))
        self.assertEqual((form, note), (want, ""))
        if records:  # (a form whose games are Lua scripts has no record numbers)
            self.assertIn("scene-change", records.values())


class PackageTest(unittest.TestCase):
    def test_identify(self):
        with tempfile.TemporaryDirectory() as tmp:
            game, evidence = games.identify(make_install(tmp))
            self.assertEqual(game.id, "nd11-curse-of-blackmoor-manor")
            self.assertTrue(locate.looks_like_install(tmp))
            self.assertEqual([f for f, _ in locate.find_installs([os.path.dirname(tmp)], 2) if f == tmp], [tmp])

    def test_every_game_matches_its_own_title(self):
        for game in games.GAMES:
            if game.title:
                self.assertIn(games.normalize(game.title), game.titles)
            else:  # known by fingerprint alone: it must have one, and no title to match by
                self.assertTrue(game.fingerprints)
                self.assertFalse(game.titles)
        self.assertEqual(len({g.id for g in games.GAMES}), len(games.GAMES))

    def test_release_dates(self):
        import datetime
        for game in games.GAMES:
            if game.released is None:
                continue
            date = datetime.date.fromisoformat(game.released)
            self.assertEqual(date.year, game.year, game.id)
        # Series numbers follow release order.
        numbered = sorted((g for g in games.GAMES if g.number), key=lambda g: g.number)
        self.assertEqual([g.number for g in numbered], list(range(1, 33)))
        self.assertEqual([g.released for g in numbered], sorted(g.released for g in numbered))

    def test_pack_and_verify(self):
        with tempfile.TemporaryDirectory() as tmp:
            install = make_install(os.path.join(tmp, "install"))
            plan = package.Plan(install)
            paths = sorted(p for p, _, _ in plan.files)
            self.assertEqual(paths, ["alt/cdsound/sound/A.his", "ciftree/CIFTREE.DAT", "ciftree/boot.CIF",
                                     "config/Game.ini", "config/Nancy.cid", "sound/A.his", "sound/B.his",
                                     "video/intro.bik"])
            self.assertEqual(plan.excluded, ["Game.exe"])
            out = os.path.join(tmp, package.default_name(plan))
            manifest = package.write_package(plan, out)
            self.assertEqual(manifest["game"]["id"], "nd11-curse-of-blackmoor-manor")
            self.assertEqual(package.verify_package(out), [])
            with zipfile.ZipFile(out) as zf:
                self.assertTrue(all(i.compress_type == zipfile.ZIP_STORED for i in zf.infolist()))
                self.assertEqual(zf.read("sound/A.his"), b"hd version")  # the hard-disk copy wins
                self.assertEqual(zf.read("alt/cdsound/sound/A.his"), b"cd version")

    def test_unknown_game_is_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            plan = package.Plan(make_install(tmp, cid_title="Some Other Game"))
            self.assertIsNone(plan.game)
            with self.assertRaises(package.PackageError):
                package.write_package(plan, os.path.join(tmp, "x.krolpkg"))


if __name__ == "__main__":
    unittest.main()
