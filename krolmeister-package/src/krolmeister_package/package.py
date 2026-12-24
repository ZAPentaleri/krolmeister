# Part of the Krolmeister Project (2019-2026).

"""Build a game package: one uncompressed ZIP per game, plus a manifest.

Package layout (all folder names lower case; file names keep their case):

    ciftree/   archives and standalone CIF files
    sound/     sound files
    video/     video files
    iff/ art/ font/   loose resources (the earliest form of the engine only)
    config/    settings and identification files from the installation root
    alt/<n>/…  a second file with the same package path but different content
    exe/       the game's executable, whole and unchanged, when it holds reply logic
               the engine can read (see exe_extract)
    manifest.json

Resources are stored byte for byte as found. Nothing is converted.
"""

import json
import os
import time
import shutil
import zipfile
import zlib

from . import __version__, exe_extract
from .program_texts import find_texts, find_texts_by_place
from . import supplements as supplements_
from .games import identify

FORMAT = "krolmeister-package"
FORMAT_VERSION = 3
EXTENSION = ".krolpkg"
MANIFEST = "manifest.json"

# Installation folder name (lower case) -> package folder. Where two source
# folders map to one package folder, the earlier one here wins a name clash.
RESOURCE_DIRS = (
    ("ciftree", "ciftree"),
    ("hdsound", "sound"), ("sound", "sound"), ("cdsound", "sound"),
    ("hdvideo", "video"), ("video", "video"), ("cdvideo", "video"),
    ("iff", "iff"), ("art", "art"), ("font", "font"),
)
_RESOURCE_MAP = dict(RESOURCE_DIRS)
_PRIORITY = {name: n for n, (name, _) in enumerate(RESOURCE_DIRS)}

# Files from the installation root that the engine can use.
_CONFIG_SUFFIXES = (".cid", ".cif")
_CONFIG_NAMES = ("ndtl.lua",)
_CONFIG_INI_SKIP = ("setup.ini", "desktop.ini")

# Never packaged, wherever they are.
_JUNK_NAMES = ("thumbs.db", "desktop.ini", "cdtest.bin", ".ds_store")

# Programs in an installation that are never the game itself.
_NOT_THE_GAME = ("setup.exe", "uninst.exe", "unins000.exe", "dxsetup.exe", "dxdiag.exe", "ikernel.exe")
_LARGEST_EXECUTABLE = 64 << 20

_ZIP_DATE = (1980, 1, 1, 0, 0, 0)
_CHUNK = 1 << 20


class PackageError(Exception):
    pass


class Plan:
    """What would go into a package for one installation."""

    def __init__(self, folder, executable=None):
        """`executable` names a program to take reply logic from in place of the
        installation's own, for example one from an original disc."""
        self.folder = folder
        self.executable = executable
        self.exe = None       # manifest section for the executable extracts
        self.exe_members = []  # (package path, bytes)
        # (name, bytes) of a program no extracts are taken from (its code scrambled, or no reply logic found in it),
        # kept for its text alone
        self.wrapped_exe = None
        # The program file's last-written time as the original reads it of itself (its file time made a DOS date
        # and time: month, day, year, hour, minutes, seconds in steps of two), or None
        self.exe_date = None
        self.exe_note = ""    # why there are no extracts, in words for the player
        self.game, self.evidence = identify(folder)
        self.files = []  # (package path, source path, size)
        self.alternates = []  # (package path, alt path)
        self.excluded = []  # top-level names left out
        self.source_dirs = {}  # installation folder name -> package folder
        self._build()

    @property
    def total_size(self):
        return sum(size for _, _, size in self.files)

    def _build(self):
        try:
            top = sorted(os.listdir(self.folder), key=str.lower)
        except OSError as ex:
            raise PackageError("cannot read %s: %s" % (self.folder, ex))
        taken = {}  # lower-case package path -> source path
        resource_dirs = [n for n in top if n.lower() in _RESOURCE_MAP and os.path.isdir(os.path.join(self.folder, n))]
        resource_dirs.sort(key=lambda n: _PRIORITY[n.lower()])
        for name in resource_dirs:
            target = _RESOURCE_MAP[name.lower()]
            self.source_dirs[name] = target
            self._add_tree(os.path.join(self.folder, name), target, taken, name.lower())
        for name in top:
            path = os.path.join(self.folder, name)
            lower = name.lower()
            if name in resource_dirs:
                continue
            if os.path.isfile(path) and lower not in _JUNK_NAMES and (
                    lower.endswith(_CONFIG_SUFFIXES) or lower in _CONFIG_NAMES
                    or (lower.endswith(".ini") and lower not in _CONFIG_INI_SKIP)):
                self._add("config/" + name, path, taken, "root")
                continue
            self.excluded.append(name)
        if not any(p.startswith(("ciftree/", "iff/")) for p, _, _ in self.files):
            raise PackageError("%s has no game data (no Ciftree or IFF folder with files)" % self.folder)
        self._find_exe_extracts(top)

    def _find_exe_extracts(self, top):
        if self.executable:
            candidates = [self.executable]
        else:
            candidates = [os.path.join(self.folder, n) for n in top
                          if n.lower().endswith(".exe") and n.lower() not in _NOT_THE_GAME]
        notes = []
        kept_scrambled = False
        for path in candidates:
            try:
                if os.path.getsize(path) > _LARGEST_EXECUTABLE:
                    continue
                with open(path, "rb") as f:
                    data = f.read()
                self.exe, self.exe_members = exe_extract.extract(data, os.path.basename(path))
                self.exe["source"]["name"] = os.path.basename(path)
                self.exe_note = ""
                self.exe_date = _dos_time(path)
                return
            except OSError as ex:
                notes.append("%s could not be read: %s" % (os.path.basename(path), ex))
            except exe_extract.NoExtract as ex:
                notes.append("%s: %s" % (os.path.basename(path), ex))
                # (A scrambled program is taken first; failing one, the first program that gave no extracts.)
                try:
                    scrambled = exe_extract.is_wrapped(data)
                except exe_extract.NoExtract:
                    scrambled = None
                if scrambled is not None and (self.wrapped_exe is None or (scrambled and not kept_scrambled)):
                    self.wrapped_exe = (os.path.basename(path), data)
                    self.exe_date = _dos_time(path)
                    kept_scrambled = scrambled
        self.exe_note = "; ".join(notes) if notes else "the installation has no game program"

    def library(self, wanted):
        """(name, bytes) of the library named `wanted` (any case) at the installation's root, or None."""
        try:
            names = sorted(os.listdir(self.folder), key=str.lower)
        except OSError:
            return None
        for name in names:
            path = os.path.join(self.folder, name)
            if name.lower() == wanted.lower() and os.path.isfile(path) and os.path.getsize(path) <= _LARGEST_EXECUTABLE:
                try:
                    with open(path, "rb") as f:
                        return name, f.read()
                except OSError:
                    return None
        return None

    def other_programs(self):
        """(name, bytes) of each program at the installation's root that is neither the game's nor an installer's."""
        game = (self.exe or {}).get("source", {}).get("name", "").lower()
        for name in sorted(os.listdir(self.folder), key=str.lower):
            path = os.path.join(self.folder, name)
            lower = name.lower()
            if (lower.endswith(".exe") and lower not in _NOT_THE_GAME and lower != game and os.path.isfile(path)
                    and os.path.getsize(path) <= _LARGEST_EXECUTABLE):
                try:
                    with open(path, "rb") as f:
                        yield name, f.read()
                except OSError:
                    continue

    def _add_tree(self, root, target, taken, label):
        for folder, dirs, names in os.walk(root):
            dirs.sort(key=str.lower)
            rel = os.path.relpath(folder, root)
            prefix = target + "/" if rel == "." else target + "/" + rel.replace(os.sep, "/") + "/"
            for name in sorted(names, key=str.lower):
                if name.lower() in _JUNK_NAMES:
                    continue
                self._add(prefix + name, os.path.join(folder, name), taken, label)

    def _add(self, package_path, source, taken, label):
        size = os.path.getsize(source)
        key = package_path.lower()
        if key in taken:
            if _same_content(taken[key], source):
                return
            alt = "alt/%s/%s" % (label, package_path)
            if alt.lower() in taken:
                raise PackageError("three different files map to %s" % package_path)
            self.alternates.append((package_path, alt))
            package_path, key = alt, alt.lower()
        taken[key] = source
        self.files.append((package_path, source, size))


def _dos_time(path):
    """A file's last-written time as a DOS date and time reads it (the file time as kept, in UTC): [month, day, year,
    hour, minutes, seconds], the seconds in steps of two; None if it cannot be read."""
    try:
        t = time.gmtime(os.path.getmtime(path))
    except (OSError, ValueError, OverflowError):
        return None
    return [t.tm_mon, t.tm_mday, t.tm_year, t.tm_hour, t.tm_min, t.tm_sec - t.tm_sec % 2]


def _same_content(a, b):
    if os.path.getsize(a) != os.path.getsize(b):
        return False
    with open(a, "rb") as fa, open(b, "rb") as fb:
        while True:
            x = fa.read(_CHUNK)
            if x != fb.read(_CHUNK):
                return False
            if not x:
                return True


def _chunks(source):
    """The bytes of a plan entry's source: a file path, or an object from a disc image."""
    if not isinstance(source, str):
        yield from source.chunks()
        return
    with open(source, "rb") as f:
        while True:
            block = f.read(_CHUNK)
            if not block:
                return
            yield block


def engine_of(plan):
    """Returns (the form of the game's data or None, record map, note, puzzles) for a plan (DD-013).

    The record map names the mechanic behind each record type number. When the
    form cannot be decided from the data, the map is empty and the note says
    why; the game's title is never used to decide.
    """
    from . import engines
    by_path = {package_path.lower(): source for package_path, source, _size in plan.files}

    def read(package_path):
        source = by_path.get(package_path)
        return None if source is None else b"".join(_chunks(source))

    try:
        form, records, puzzles = engines.identify(read)
        return form, records, "", puzzles
    except engines.UnknownEngine as ex:
        return None, {}, str(ex), {}


def _record_sizes(plan, records, mechanics):
    """Sizes the records of some mechanics may have in the program's memory: {mechanic: set of sizes}.

    A record in a scene is its own data followed by any number of 16-byte conditions, so each record
    gives several candidates. Only the main archive is read.
    """
    from krolmeister_extract import records as scene_records
    from krolmeister_extract.ciftree import CifTree
    by_path = {package_path.lower(): source for package_path, source, _size in plan.files}
    source = by_path.get("ciftree/ciftree.dat")
    types = {int(number): name for number, name in records.items() if name in mechanics}
    out = {}
    if source is None or not types:
        return out
    try:
        tree = CifTree.parse(b"".join(_chunks(source)))
    except Exception:
        return out
    for entry in tree.entries:
        kind = entry.info.get("type") if isinstance(entry.info, dict) else None
        if kind is not None and kind != 3:
            continue
        try:
            data = entry.data
        except Exception:
            continue
        for record in scene_records._scene_records("", entry.name, data):
            if record.type in types:
                sizes = out.setdefault(types[record.type], set())
                sizes.update(len(record.body) - 16 * n for n in range(5) if len(record.body) - 16 * n > 0)
    return out


def _engine(form):
    """The manifest's "engine": the name of the engine that runs the game, or None if the form is not known."""
    from . import engines
    name = engines.engine_name(form) if form is not None else None
    return {"name": name} if name else None


def _game_features(manifest=None):
    """The manifest's "game_features": the package's own game feature table, laid over the one the engine carries
    (krolmeister-engine/core/data/game-features.json). Empty in a new package; one a package already has is kept."""
    kept = (manifest or {}).get("game_features")
    return {"game_features": kept if isinstance(kept, dict) else {"titles": []}}


def _sound_channels(form, found=None):
    from . import engines
    return engines.sound_channels(form, found) if form is not None else {}


def _facts_of(plan, form):
    """The game's facts (see engines.facts), for an engine whose games differ (its "variants"); None otherwise."""
    from . import engines
    if form is None or not engines.has_variants(form):
        return None
    by_path = {package_path.lower(): source for package_path, source, _size in plan.files}

    def read(package_path):
        source = by_path.get(package_path)
        return None if source is None else b"".join(_chunks(source))

    try:
        return engines.facts(read)
    except engines.UnknownEngine:
        return None


def _pointers(form):
    from . import engines
    return engines.pointers(form) if form is not None else {}


def _devices(game_id):
    from . import games
    return games.device_art(game_id)


def _money(game_id):
    from . import games
    return games.money(game_id)


def _icon_variants(game_id):
    from . import games
    return games.icon_variants(game_id)


def _icon_themes(game_id):
    from . import games
    return games.icon_themes(game_id)


def _controls(form):
    from . import engines
    return engines.controls(form) if form is not None else {}


def _record_extras(form):
    """The record tables only the first engines have, for the manifest: `record_units` (the sizes their records are
    read in) and `record_pointers` (the pointer each scene-change type shows). Left out where empty."""
    from . import engines
    if form is None:
        return {}
    extras = {"record_units": engines.record_units(form),
              "record_pointers": engines.record_pointers(form)}
    return {key: table for key, table in extras.items() if table}


def program_texts_of(plan, form, records):
    """Fills in where the program keeps text some mechanics show. Returns notes on anything not found."""
    from . import engines
    rules = engines.program_texts(form) if form is not None else {}
    if not rules or plan.exe is None or not plan.exe_members:
        return []
    texts, notes = find_texts(plan.exe_members[0][1], rules, _record_sizes(plan, records, set(rules)))
    plan.exe["texts"] = texts
    return notes


def make_plan(source, executable=None, supplements=None):
    """A plan for an installation folder, a disc (an image, or a folder of its files), or a list of one game's discs.

    `supplements` is a supplement file (.krolsup) or a folder of them, looked in first for the reply logic of a game
    whose program yields none (see supplements.py); the packager's own folder is looked in after it."""
    from . import disc
    from .locate import cd_install_message, cd_installation
    images = [source] if isinstance(source, str) else list(source)
    if not all(disc.is_disc_source(p) for p in images):
        if len(images) != 1:
            raise PackageError("several sources for one game must all be discs (images, or folders of a disc's files)")
        form = cd_installation(images[0])
        if form:
            raise PackageError(cd_install_message(identify(images[0])[0], form))
        return _with_supplement(Plan(images[0], executable=executable), supplements)
    plan = disc.DiscPlan(images, executable=executable)
    number = plan.game.number if plan.game else None
    # Discs: the main series up to a point, and the earliest form, whose discs hold loose files.
    if plan.game is not None and not plan.game.loose and not (number and number <= disc.LAST_GAME_NUMBER):
        raise PackageError("%s: packaging from a disc is supported for games 1 to %d for now; "
                           "install the game and package the installation" % (plan.game.title, disc.LAST_GAME_NUMBER))
    return _with_supplement(plan, supplements)


def _with_supplement(plan, chosen):
    """The plan, with the reply logic a supplement gives when its program gives none (plan.reply_table, or None) and
    what was found in words (plan.supplement_notes)."""
    plan.reply_table, plan.supplement_notes = supplements_.reply_table_for(plan, chosen)
    return plan


def default_name(plan):
    stem = os.path.splitext(os.path.basename(os.path.normpath(plan.folder)))[0]
    return ((plan.game.slug or plan.game.id) if plan.game else "unknown-" + stem) + EXTENSION


def write_package(plan, output, progress=None, allow_unknown=False):
    """Write the package for `plan` to `output`. Returns the manifest."""
    if plan.game is None and not allow_unknown:
        raise PackageError("%s was not recognized as a supported game" % plan.folder)
    total = plan.total_size or 1
    done = 0
    rows = []
    tmp = output + ".partial"
    try:
        with zipfile.ZipFile(tmp, "w", compression=zipfile.ZIP_STORED, allowZip64=True) as zf:
            for package_path, source, size in plan.files:
                info = zipfile.ZipInfo(package_path, date_time=_ZIP_DATE)
                info.compress_type = zipfile.ZIP_STORED
                info.external_attr = 0o644 << 16
                crc = 0
                with zf.open(info, "w", force_zip64=size >= 1 << 31) as dst:
                    for block in _chunks(source):
                        dst.write(block)
                        crc = zlib.crc32(block, crc)
                        done += len(block)
                        if progress:
                            progress(done, total, package_path)
                rows.append({"path": package_path, "size": size, "crc32": "%08x" % crc})
            for package_path, block in plan.exe_members:
                info = zipfile.ZipInfo(package_path, date_time=_ZIP_DATE)
                info.compress_type = zipfile.ZIP_STORED
                info.external_attr = 0o644 << 16
                zf.writestr(info, block)
                rows.append({"path": package_path, "size": len(block), "crc32": "%08x" % zlib.crc32(block)})
            form, records, engine_note, puzzles = engine_of(plan)
            text_notes = program_texts_of(plan, form, records)
            # A program whose code is scrambled (or that gave no extracts) is still packaged, whole and unchanged, when
            # the engine reads text out of it: where each piece sits is found by its place (see
            # program_texts.find_texts_by_place).
            program_texts = None
            from . import engines as _engines
            place_rules = _engines.program_texts_by_place(form) if form is not None else {}
            if place_rules and plan.exe is None and plan.wrapped_exe is not None:
                wrapped_name, wrapped_data = plan.wrapped_exe
                pieces, place_notes = find_texts_by_place(wrapped_data, place_rules)
                text_notes = text_notes + place_notes
                if pieces:
                    info = zipfile.ZipInfo("exe/" + wrapped_name, date_time=_ZIP_DATE)
                    info.compress_type = zipfile.ZIP_STORED
                    info.external_attr = 0o644 << 16
                    zf.writestr(info, wrapped_data)
                    rows.append({"path": "exe/" + wrapped_name, "size": len(wrapped_data), "crc32": "%08x" % zlib.crc32(wrapped_data)})
                    program_texts = {"file": "exe/" + wrapped_name, "pieces": pieces}
            elif place_rules and plan.exe is not None and plan.exe_members:
                # (A program extracts are taken from is packaged whole already; its text is placed the same way.)
                pieces, place_notes = find_texts_by_place(plan.exe_members[0][1], place_rules)
                text_notes = text_notes + place_notes
                if pieces:
                    program_texts = {"file": plan.exe_members[0][0], "pieces": pieces}
            # (The earliest form's launcher: a program apart from the game's that the player starts first. It is the
            # installation's program in which every one of its rules places its text; it is packaged whole, its words
            # placed as the game program's are, under groups that name it ("group_files").)
            launcher = _engines.launcher(form) if form is not None else None
            if launcher and hasattr(plan, "other_programs"):
                chosen = None
                for name, data in plan.other_programs():
                    try:
                        pieces, place_notes = find_texts_by_place(data, launcher["program_texts_by_place"])
                    except Exception:
                        continue
                    if pieces and not place_notes:
                        chosen = (name, data, pieces)
                        break
                if chosen is None:
                    text_notes = text_notes + ["the launcher program could not be found in the installation"]
                else:
                    name, data, pieces = chosen
                    path = "exe/" + name
                    info = zipfile.ZipInfo(path, date_time=_ZIP_DATE)
                    info.compress_type = zipfile.ZIP_STORED
                    info.external_attr = 0o644 << 16
                    zf.writestr(info, data)
                    rows.append({"path": path, "size": len(data), "crc32": "%08x" % zlib.crc32(data)})
                    if program_texts is None:
                        program_texts = {"file": path, "pieces": {}}
                    program_texts["pieces"].update(pieces)
                    program_texts.setdefault("group_files", {}).update({group: path for group in pieces})
            # (A library of the game's own whose words the engine reads, such as the interface library of the
            # scripted games: found by its name at the installation's root, packaged whole, its words placed as the
            # game program's are, under groups that name it ("group_files").)
            libraries = _engines.library_texts_by_place(form) if form is not None else {}
            for library_name, library_rules in sorted(libraries.items()):
                found_library = plan.library(library_name) if hasattr(plan, "library") else None
                if found_library is None:
                    text_notes = text_notes + ["the library %s could not be found in the installation" % library_name]
                    continue
                name, data = found_library
                pieces, place_notes = find_texts_by_place(data, library_rules)
                text_notes = text_notes + ["%s: %s" % (name, note) for note in place_notes]
                if not pieces:
                    continue
                path = "exe/" + name
                info = zipfile.ZipInfo(path, date_time=_ZIP_DATE)
                info.compress_type = zipfile.ZIP_STORED
                info.external_attr = 0o644 << 16
                zf.writestr(info, data)
                rows.append({"path": path, "size": len(data), "crc32": "%08x" % zlib.crc32(data)})
                if program_texts is None:
                    program_texts = {"file": path, "pieces": {}}
                program_texts["pieces"].update(pieces)
                program_texts.setdefault("group_files", {}).update({group: path for group in pieces})
            if program_texts is not None and getattr(plan, "exe_date", None):
                # (The program file's date, which is not in its bytes: Ctrl+V's build line in games 1 to 15.)
                program_texts["file_date"] = plan.exe_date
            manifest = {
                "format": FORMAT,
                "version": FORMAT_VERSION,
                "created_by": "krolmeister-package %s" % __version__,
                "created": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                "game": ({"id": plan.game.id, "title": plan.game.title, "number": plan.game.number,
                          "canonical": plan.game.canonical, "year": plan.game.year} if plan.game else None),
                "evidence": plan.evidence,
                "source_folders": plan.source_dirs,
                "alternates": [{"path": p, "alt": a} for p, a in plan.alternates],
                "engine": _engine(form),
                "engine_note": engine_note,
                "records": records,
                "puzzles": puzzles,
                **_record_extras(form),
                "controls": _controls(form),
                "sound_channels": _sound_channels(form, _facts_of(plan, form)),
                "pointers": _pointers(form),
                "devices": _devices(plan.game.id if plan.game else None),
                "money": _money(plan.game.id if plan.game else None),
                "icon_variants": _icon_variants(plan.game.id if plan.game else None),
                "icon_themes": _icon_themes(plan.game.id if plan.game else None),
                **_game_features(),
                "exe": plan.exe,
                "exe_note": plan.exe_note,
                **({"reply_table": plan.reply_table} if getattr(plan, "reply_table", None) else {}),
                "program_texts": program_texts,
                "notes": list(getattr(plan, "notes", [])) + text_notes,
                "files": rows,
            }
            info = zipfile.ZipInfo(MANIFEST, date_time=_ZIP_DATE)
            info.external_attr = 0o644 << 16
            zf.writestr(info, json.dumps(manifest, indent=1).encode("utf-8"))
        os.replace(tmp, output)
    finally:
        if os.path.exists(tmp):
            os.remove(tmp)
    return manifest


def refresh_tables(package):
    """Rewrites a package's manifest with what this packager would now write, as far as that needs no installation.

    Brought up to date: the engine that runs the game, and the tables that depend only on the form of the game's data
    (what each record type number means, where puzzles keep their outcomes, controls, sound channels, pointer shapes),
    both decided from the package's own files; those that depend on which game it is (the scenes that are a device's
    face); the game's canonical number; and the package's own game feature table (an empty one where there is none,
    in place of the features and layouts a package made before kept in its manifest).
    The game's files are copied as they are, and nothing else in the manifest changes.
    Returns the names of what changed.
    """
    from . import engines, games
    manifest = read_manifest(package)
    changed = []
    game = manifest.get("game")
    canonical = games.canonical_of(game.get("id")) if game else None
    if game and canonical is not None and game.get("canonical") != canonical:
        # (Kept beside the series number, as a newly made package has it.)
        fresh_game = {}
        for key, value in game.items():
            if key == "canonical":
                continue
            fresh_game[key] = value
            if key == "number":
                fresh_game["canonical"] = canonical
        fresh_game.setdefault("canonical", canonical)
        manifest["game"] = fresh_game
        changed.append("canonical number")
    # (The form of the game's data is decided from the package's own files; the manifest names only the engine.)
    with zipfile.ZipFile(package) as zf:
        by_path = {name.lower(): name for name in zf.namelist()}

        def read(path):
            name = by_path.get(path)
            return None if name is None else zf.read(name)

        try:
            form, records, puzzles = engines.identify(read)
        except engines.UnknownEngine:
            form = None
    engine = _engine(form)
    if engine is not None and manifest.get("engine") != engine:
        if not manifest.get("engine"):
            manifest["records"] = records
            manifest["puzzles"] = puzzles
        manifest["engine"] = engine
        manifest["engine_note"] = ""
        changed.append("engine")
    # What each record type number means, and where puzzles keep their outcomes, depend only on the form too (and,
    # for a form whose games' programs differ, on which of them it is, told by the package's own files).
    found = None
    if form is not None and engines.has_variants(form):
        with zipfile.ZipFile(package) as zf:
            by_path = {name.lower(): name for name in zf.namelist()}
            try:
                found = engines.facts(lambda path: zf.read(by_path[path]) if path in by_path else None)
            except engines.UnknownEngine:
                found = None
    numbered = engines.tables(form, found) if form is not None else None
    if numbered is not None:
        for key, table in zip(("records", "puzzles"), numbered):
            if key in manifest and manifest[key] != table:
                manifest[key] = table
                changed.append(key)
    # (The first engines' record units and scene-change pointers sit after the puzzles, as a new package has them.)
    extras = _record_extras(form)
    if any(manifest.get(key) != extras.get(key) for key in ("record_units", "record_pointers")):
        rebuilt = {}
        for key, value in manifest.items():
            if key in ("record_units", "record_pointers"):
                continue
            rebuilt[key] = value
            if key == "puzzles":
                rebuilt.update(extras)
        if "puzzles" not in manifest:
            rebuilt.update(extras)
        manifest = rebuilt
        changed.append("record units and pointers")
    fresh = {"controls": _controls(form), "sound_channels": _sound_channels(form, found), "pointers": _pointers(form),
             "devices": _devices((manifest.get("game") or {}).get("id")),
             "money": _money((manifest.get("game") or {}).get("id")),
             "icon_variants": _icon_variants((manifest.get("game") or {}).get("id")),
             "icon_themes": _icon_themes((manifest.get("game") or {}).get("id")),
             **_game_features(manifest)}
    changed += [name for name, table in fresh.items() if manifest.get(name) != table]
    old_switches = [name for name in ("features", "layouts") if name in manifest]
    if old_switches:
        changed.append("features and layouts (now the engine's)")
    if not changed:
        return changed
    # (Keys keep the order a newly made package has.)
    updated = {}
    for key, value in manifest.items():
        if key in fresh or key in old_switches:
            continue
        if key == "exe":
            updated.update(fresh)
        updated[key] = value
    if "exe" not in manifest:
        updated.update(fresh)
    tmp = package + ".part"
    try:
        with zipfile.ZipFile(package) as old, zipfile.ZipFile(tmp, "w", compression=zipfile.ZIP_STORED, allowZip64=True) as new:
            for info in old.infolist():
                if info.filename == MANIFEST:
                    continue
                copy = zipfile.ZipInfo(info.filename, date_time=info.date_time)
                copy.compress_type = zipfile.ZIP_STORED
                copy.external_attr = info.external_attr
                with old.open(info) as source, new.open(copy, "w", force_zip64=info.file_size >= 1 << 31) as target:
                    shutil.copyfileobj(source, target, 1 << 20)
            info = zipfile.ZipInfo(MANIFEST, date_time=_ZIP_DATE)
            info.external_attr = 0o644 << 16
            new.writestr(info, json.dumps(updated, indent=1).encode("utf-8"))
        os.replace(tmp, package)
    finally:
        if os.path.exists(tmp):
            os.remove(tmp)
    return changed


def read_manifest(package):
    with zipfile.ZipFile(package) as zf:
        manifest = json.loads(zf.read(MANIFEST).decode("utf-8"))
    if manifest.get("format") != FORMAT:
        raise PackageError("%s is not a Krolmeister package" % package)
    return manifest


def verify_package(package, progress=None):
    """Re-read a package and check every file against its manifest entry. Returns a list of problems."""
    problems = []
    with zipfile.ZipFile(package) as zf:
        manifest = json.loads(zf.read(MANIFEST).decode("utf-8"))
        members = {i.filename: i for i in zf.infolist()}
        total = sum(row["size"] for row in manifest["files"]) or 1
        done = 0
        for row in manifest["files"]:
            info = members.get(row["path"])
            if info is None:
                problems.append("%s: missing from the archive" % row["path"])
                continue
            if info.compress_type != zipfile.ZIP_STORED:
                problems.append("%s: is compressed" % row["path"])
            crc = 0
            size = 0
            with zf.open(info) as f:
                while True:
                    block = f.read(_CHUNK)
                    if not block:
                        break
                    crc = zlib.crc32(block, crc)
                    size += len(block)
                    done += len(block)
                    if progress:
                        progress(done, total, row["path"])
            if size != row["size"] or "%08x" % crc != row["crc32"]:
                problems.append("%s: content does not match the manifest" % row["path"])
        extra = set(members) - {row["path"] for row in manifest["files"]} - {MANIFEST}
        problems += ["%s: not listed in the manifest" % name for name in sorted(extra)]
    return problems


def check_archives(plan):
    """Parse every archive in the plan with krolmeister-extract. Returns a list of problems.

    This catches a damaged or incomplete installation before it is packaged.
    """
    import mmap

    from krolmeister_extract.ciftree import CifTree

    problems = []
    for package_path, source, size in plan.files:
        if not package_path.lower().endswith((".dat", ".cal")) or size == 0:
            continue
        if not isinstance(source, str):
            continue  # inside a disc image; checked when the package is verified
        try:
            with open(source, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as buf:
                if buf[:8] in (b"CIF TREE", b"CIF FILE"):
                    tree = CifTree.parse(buf)
                    del tree
        except Exception as ex:  # any parse failure is a finding, not a crash
            problems.append("%s: %s" % (package_path, ex))
    return problems
