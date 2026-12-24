# Part of the Krolmeister Project (2019-2026).

"""Package a game straight from disc images (.iso, .cue with .bin, .mds with .mdf), without installing it.

A game disc holds most resources as loose files and the rest inside the
installer's archive (data1.hdr with data1.cab, data2.cab, ...). Both are read
here. Loose files are copied as they are. Files in the installer archive are
packed with deflate, or stored as they are; packed ones are unpacked, which
gives the same bytes an installation would have, and each is checked against
the MD5 the installer recorded.

Limits: ISO 9660 images, either plain (2048 bytes a sector) or raw dumps
(2352 bytes a sector, in mode 1 or mode 2, with or without 96 bytes of
subchannel data after each); a cue sheet or MDS description whose first track
is the data track; Joliet long names when the disc has them; installer
archives of InstallShield version 6 and later.

A game's discs may also be given inside a .zip or .7z archive, as images or as
the discs' files copied into it (see archive.py), or as plain folders: a copy of
a disc's files, or the disc itself in its drive.
"""

import hashlib
import os
import re
import struct
import zlib

from . import archive, exe_extract, games
from .package import _JUNK_NAMES, _NOT_THE_GAME, _PRIORITY, _RESOURCE_MAP, PackageError

_SECTOR = 2048
_CHUNK = 1 << 20

# Disc folder (lower case) -> package folder, in addition to the installed names.
_DISC_DIRS = dict(_RESOURCE_MAP, datafiles="ciftree", datafile="ciftree")
# Where a file from the installer archive belongs, by its extension.
_BY_EXTENSION = {
    ".his": "sound", ".bik": "video", ".avf": "video",
    ".cif": "ciftree", ".dat": "ciftree", ".cal": "ciftree", ".iv": "ciftree",
}
_CONFIG_SKIP = ("setup.ini", "autorun.inf", "desktop.ini")
_FILE_COMPRESSED = 0x4
_FILE_INVALID = 0x8
_DESCRIPTOR_SIZE = 0x57  # one file's entry in the installer's list, version 6 and later
LAST_GAME_NUMBER = 11     # disc images are supported for games 1 to 11 for now


_IMAGE_ENDINGS = (".iso", ".cue", ".bin", ".mds", ".mdf")
_RAW_SECTOR = 2352
_SUBCHANNEL = 96  # bytes of subchannel data that some images keep after each raw sector
_RAW_SYNC = b"\x00" + b"\xff" * 10 + b"\x00"


class _Layout:
    """How an image file stores the disc's 2048-byte sectors."""

    def __init__(self, sector=_SECTOR, skip=0, base=0):
        self.sector, self.skip = sector, skip  # bytes per stored sector; bytes before the data in each
        self.base = base                       # where the disc's first sector is in the file

    @classmethod
    def detect(cls, f, base=0, sector=None):
        """The layout found at `base`. `sector` is the stored size of a raw sector, if it is known."""
        f.seek(base)
        head = f.read(16)
        if head[:12] == _RAW_SYNC:
            if sector is None:
                # With subchannel data kept, the second sector starts that much later.
                f.seek(base + _RAW_SECTOR + _SUBCHANNEL)
                sector = _RAW_SECTOR + (_SUBCHANNEL if f.read(12) == _RAW_SYNC else 0)
            # A raw dump: each sector has a 16-byte header, and in mode 2 an 8-byte subheader as well.
            return cls(sector, 24 if head[15] == 2 else 16, base)
        return cls(base=base)


_CUE_LINE = re.compile(r'\s*(FILE|TRACK|INDEX)\s+(?:"([^"]*)"|(\S+))(?:\s+(\S+))?', re.I)


def _read_cue(path):
    """(data file, _Layout) for the first track of a cue sheet, which must be the data track."""
    with open(path, "rb") as f:
        raw = f.read(1 << 20)
    try:
        text = raw.decode("utf-8-sig")
    except UnicodeDecodeError:
        text = raw.decode("mbcs" if os.name == "nt" else "latin-1", "replace")
    name = kind = None
    start = 0
    for line in text.splitlines():
        m = _CUE_LINE.match(line)
        if not m:
            continue
        word, value, rest = m.group(1).upper(), m.group(2) if m.group(2) is not None else m.group(3), m.group(4)
        if word == "FILE" and kind is None:
            name = value
        elif word == "TRACK":
            if kind is not None:
                break  # only the first track is read
            kind = (rest or "").upper()
        elif word == "INDEX" and kind is not None and value.isdigit() and int(value) == 1:
            try:
                minutes, seconds, frames = (int(part) for part in (rest or "").split(":"))
            except ValueError:
                raise PackageError("%s: the cue sheet could not be read" % path)
            start = (minutes * 60 + seconds) * 75 + frames
            break
    if not name or not kind:
        raise PackageError("%s is not a cue sheet that names a disc image" % path)
    mode, _, size = kind.partition("/")
    if not mode.startswith(("MODE", "CDI")) or size not in ("2048", "2336", "2352"):
        raise PackageError("%s: the first track is not a data track this tool reads (%s)" % (path, kind))
    # The sheet may carry the path the image had where it was made; the image is looked for beside the sheet.
    folder = os.path.dirname(os.path.abspath(path))
    data = os.path.join(folder, name)
    if not os.path.isfile(data):
        data = os.path.join(folder, re.split(r"[\\/]", name)[-1])
    if not os.path.isfile(data):
        raise PackageError("%s names %s, which is not beside it" % (path, name))
    sector = int(size)
    base = start * sector
    if sector == _RAW_SECTOR:
        with open(data, "rb") as f:
            layout = _Layout.detect(f, base, _RAW_SECTOR)
        if layout.sector != _RAW_SECTOR:  # no sync bytes there; take the sheet's word for it
            layout = _Layout(_RAW_SECTOR, 24 if mode != "MODE1" else 16, base)
        return data, layout
    return data, _Layout(sector, 8 if sector == 2336 else 0, base)


_MDS_TRACK = 80  # one track's entry in an MDS description


def _read_mds(path):
    """(data file, _Layout) for the first track of an MDS description, which must be the data track."""
    with open(path, "rb") as f:
        d = f.read(1 << 20)
    try:
        if d[:16] != b"MEDIA DESCRIPTOR":
            raise ValueError
        session = struct.unpack_from("<I", d, 0x50)[0]
        entries, at = d[session + 0x0A], struct.unpack_from("<I", d, session + 0x14)[0]
        # Entries numbered above 99 describe the disc's lead-in; the first track follows them.
        track = next(p for p in range(at, at + entries * _MDS_TRACK, _MDS_TRACK) if 1 <= d[p + 4] <= 99)
        sector = struct.unpack_from("<H", d, track + 0x10)[0]
        base = struct.unpack_from("<Q", d, track + 0x28)[0]
    except (struct.error, IndexError, ValueError, StopIteration):
        raise PackageError("%s is not a disc description this tool reads" % path)
    # The description names its image as its own name with another ending.
    data = os.path.splitext(os.path.abspath(path))[0] + ".mdf"
    if not os.path.isfile(data):
        raise PackageError("%s needs %s, which is not beside it" % (path, os.path.basename(data)))
    if sector == _SECTOR:
        return data, _Layout(base=base)
    if sector in (_RAW_SECTOR, _RAW_SECTOR + _SUBCHANNEL):
        with open(data, "rb") as f:
            layout = _Layout.detect(f, base, sector)
        if layout.sector == sector:  # a data sector's sync bytes are there
            return data, layout
    raise PackageError("%s: the first track is not a data track this tool reads" % path)


_DESCRIPTIONS = {".cue": _read_cue, ".mds": _read_mds}


def _description(path):
    """The reader for a file that describes a disc image kept in another file, or None."""
    return _DESCRIPTIONS.get(os.path.splitext(path)[1].lower())


def _walk_unpacked(top):
    """os.walk over an unpacked archive, however deep, without the side files a Mac adds to archives."""
    for base, dirs, names in os.walk(top):
        dirs[:] = [d for d in dirs if d != "__MACOSX"]
        yield base, dirs, [n for n in names if not n.startswith("._")]


def _disc_folders(top):
    """Folders at or under `top` that hold a disc's files, in name order.

    A disc's top folder has a game's identification file in it, or one of the
    folders a disc keeps its data in. The outermost such folders are taken.
    """
    found = []
    for base, dirs, names in _walk_unpacked(top):
        if any(n.lower().endswith(".cid") for n in names) or any(d.lower() in _DISC_DIRS for d in dirs):
            found.append(base)
            dirs[:] = []
    return sorted(found, key=str.lower)


def _disc_images(top):
    """Image files under `top`, in whatever folders and however deep, to read as discs, in name order.

    An image with its description beside it is read by the description, and so are
    any further files the description names (a cue sheet may have one for each track).
    """
    files = [os.path.join(base, n) for base, _dirs, names in _walk_unpacked(top) for n in names
             if n.lower().endswith(_IMAGE_ENDINGS)]
    described = {".bin": ".cue", ".mdf": ".mds"}
    present = {(os.path.dirname(p).lower(), os.path.splitext(p)[1].lower()) for p in files}
    return sorted((p for p in files
                   if (os.path.dirname(p).lower(), described.get(os.path.splitext(p)[1].lower())) not in present),
                  key=str.lower)


def _same_file(a, b):
    return os.path.normcase(os.path.realpath(a)) == os.path.normcase(os.path.realpath(b))


class _Reader:
    """Reads an image file by position on the disc, whatever its sector layout."""

    def __init__(self, path, layout):
        self.f = open(path, "rb")
        self.layout = layout
        self.position = 0

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.f.close()

    def seek(self, position):
        self.position = position

    def read(self, size):
        layout = self.layout
        if layout.sector == _SECTOR and layout.skip == 0:
            self.f.seek(layout.base + self.position)
            out = self.f.read(size)
            self.position += len(out)
            return out
        parts = []
        left = size
        while left > 0:
            number, within = divmod(self.position, _SECTOR)
            take = min(left, _SECTOR - within)
            self.f.seek(layout.base + number * layout.sector + layout.skip + within)
            block = self.f.read(take)
            if not block:
                break
            parts.append(block)
            self.position += len(block)
            left -= len(block)
        return b"".join(parts)


class _Slice:
    """Bytes of an image file, used as the source of a package member."""

    def __init__(self, image, offset, size, layout):
        self.image, self.offset, self.size, self.layout = image, offset, size, layout

    def chunks(self):
        with _Reader(self.image, self.layout) as f:
            f.seek(self.offset)
            left = self.size
            while left:
                block = f.read(min(_CHUNK, left))
                if not block:
                    raise PackageError("%s is cut short" % self.image)
                left -= len(block)
                yield block


class _Packed:
    """A file inside the installer archive: a run of [length][deflate data] blocks, or (`compressed` False) the
    file's bytes as they are."""

    def __init__(self, image, offset, packed_size, size, md5, name, layout, compressed=True):
        self.image, self.offset, self.packed_size, self.size, self.md5, self.name = image, offset, packed_size, size, md5, name
        self.layout = layout
        self.compressed = compressed

    def chunks(self):
        digest = hashlib.md5()
        total = 0
        with _Reader(self.image, self.layout) as f:
            f.seek(self.offset)
            left = self.packed_size
            while left > 0 and not self.compressed:
                block = f.read(min(_CHUNK, left))
                if not block:
                    raise PackageError("%s: the installer archive is cut short" % self.name)
                left -= len(block)
                digest.update(block)
                total += len(block)
                yield block
            while left > 0:
                head = f.read(2)
                if len(head) < 2:
                    raise PackageError("%s: the installer archive is cut short" % self.name)
                n = struct.unpack("<H", head)[0]
                raw = f.read(n)
                left -= 2 + n
                try:
                    block = zlib.decompress(raw, -15)
                except zlib.error as ex:
                    raise PackageError("%s: could not be unpacked from the installer archive (%s)" % (self.name, ex))
                digest.update(block)
                total += len(block)
                yield block
        if total != self.size or (any(self.md5) and digest.digest() != self.md5):
            raise PackageError("%s: does not match the installer's record of it" % self.name)


class DiscImage:
    """The files of one ISO 9660 image: lower-case path -> (path as named, offset, size).

    `path` is the image, or the cue sheet or MDS description that goes with it.
    """

    def __init__(self, path):
        self.path = path  # the file that holds the disc's sectors
        self.files = {}
        self.layout = _Layout()
        try:
            if _description(path):
                self.path, self.layout = _description(path)(path)
            else:
                with open(path, "rb") as raw:
                    self.layout = _Layout.detect(raw)
            with _Reader(self.path, self.layout) as f:
                primary = joliet = None
                for n in range(16, 64):
                    f.seek(n * _SECTOR)
                    d = f.read(_SECTOR)
                    if len(d) < _SECTOR or d[1:6] != b"CD001" or d[0] == 255:
                        break
                    if d[0] == 1:
                        primary = d
                    elif d[0] == 2 and d[88:90] == b"%/":
                        joliet = d
                volume = joliet or primary
                if volume is None:
                    raise PackageError("%s is not an ISO 9660 disc image" % path)
                self._walk(f, struct.unpack_from("<I", volume, 158)[0], struct.unpack_from("<I", volume, 166)[0],
                           "", joliet is not None, 0)
        except OSError as ex:
            raise PackageError("cannot read %s: %s" % (path, ex))

    def _walk(self, f, lba, size, prefix, wide, depth):
        if depth > 8:
            return
        f.seek(lba * _SECTOR)
        d = f.read(size)
        p = 0
        folders = []
        while p < len(d):
            n = d[p]
            if n == 0:  # the rest of this sector is unused
                p = (p // _SECTOR + 1) * _SECTOR
                continue
            entry_lba, entry_size = struct.unpack_from("<I", d, p + 2)[0], struct.unpack_from("<I", d, p + 10)[0]
            flags = d[p + 25]
            raw = d[p + 33:p + 33 + d[p + 32]]
            p += n
            if raw in (b"\0", b"\1"):
                continue
            name = (raw.decode("utf-16-be", "replace") if wide else raw.decode("latin-1")).split(";")[0].rstrip(".")
            if flags & 2:
                folders.append((entry_lba, entry_size, prefix + name + "/"))
            else:
                self.files[(prefix + name).lower()] = (prefix + name, entry_lba * _SECTOR, entry_size)
        for entry_lba, entry_size, path in folders:
            self._walk(f, entry_lba, entry_size, path, wide, depth + 1)

    def file_of(self, key):
        """The file on this computer that holds the bytes of the disc's file `key`."""
        return self.path

    def read(self, key):
        _name, offset, size = self.files[key]
        with _Reader(self.file_of(key), self.layout) as f:
            f.seek(offset)
            return f.read(size)

    def installer_files(self):
        """(name, _Packed) for each file kept in the disc's installer archive, compressed or stored as it is, and a
        note if it cannot be read. Files the installer copies from the disc's own folders are not among them."""
        if "data1.hdr" not in self.files:
            return [], ""
        hdr = self.read("data1.hdr")
        if hdr[:4] != b"ISc(" or len(hdr) < 0x20:
            return [], "the disc's installer archive is of a kind this tool does not read"
        version = struct.unpack_from("<I", hdr, 4)[0]
        major = (version >> 12) & 0xF if version >> 24 == 1 else (version & 0xFFFF) // 100
        if major < 6:
            return [], "the disc's installer archive is an older kind (version %d) that this tool does not read" % major
        try:
            descriptor = struct.unpack_from("<I", hdr, 12)[0]
            table = descriptor + struct.unpack_from("<I", hdr, descriptor + 0xC)[0]
            count = struct.unpack_from("<I", hdr, descriptor + 0x28)[0]
            entries = table + struct.unpack_from("<I", hdr, descriptor + 0x2C)[0]
            out = []
            for i in range(count):
                p = entries + i * _DESCRIPTOR_SIZE
                flags = struct.unpack_from("<H", hdr, p)[0]
                size, packed, offset = struct.unpack_from("<QQQ", hdr, p + 2)
                md5 = hdr[p + 0x1A:p + 0x2A]
                name_at = table + struct.unpack_from("<I", hdr, p + 0x3A)[0]
                volume = struct.unpack_from("<H", hdr, p + 0x55)[0]
                name = hdr[name_at:hdr.index(b"\0", name_at)].decode("latin-1")
                compressed = bool(flags & _FILE_COMPRESSED)
                # A file loose on the disc has no place in the archive (offset 0, which the archive's own header holds).
                if flags & _FILE_INVALID or not size or not name or not (compressed or offset):
                    continue
                if not compressed and packed != size:
                    return [], "the disc's installer archive keeps a file in a way this tool does not read"
                cab = self.files.get("data%d.cab" % volume)
                if cab is None or offset + packed > cab[2]:
                    return [], "the disc's installer archive refers to data that is not on this disc"
                out.append((name, _Packed(self.file_of("data%d.cab" % volume), cab[1] + offset, packed, size, md5, name,
                                          self.layout, compressed)))
            return out, ""
        except (struct.error, ValueError):
            return [], "the disc's installer archive could not be read"


class DiscFolder(DiscImage):
    """The files of a disc that were copied into a folder, read the same way as an image's."""

    def __init__(self, folder):
        self.path = folder
        self.files = {}
        self.layout = _Layout()
        self._at = {}
        try:
            for base, _dirs, names in os.walk(folder):
                for name in names:
                    full = os.path.join(base, name)
                    inside = os.path.relpath(full, folder).replace(os.sep, "/")
                    self.files[inside.lower()] = (inside, 0, os.path.getsize(full))
                    self._at[inside.lower()] = full
        except OSError as ex:
            raise PackageError("cannot read %s: %s" % (folder, ex))

    def file_of(self, key):
        return self._at[key]


def _read_all(source):
    return b"".join(source.chunks())


def _same(a, b):
    return a.size == b.size and _read_all(a) == _read_all(b)


class DiscPlan:
    """What would go into a package made from one game's disc images. Matches package.Plan."""

    def __init__(self, images, executable=None):
        given = list(images)
        self.images = []
        self.unpacked = []  # owners of the temporary folders that archives were unpacked to
        folders = set()     # the entries of self.images that are folders of a disc's files
        for path in given:
            if os.path.isdir(path):
                folders.add(path)
                self.images.append(path)
                continue
            if not archive.is_archive(path):
                self.images.append(path)
                continue
            self.unpacked.append(archive.unpack(path))
            top = self.unpacked[-1].name
            # A disc's files may include files that look like images, so files are looked for first.
            found = _disc_folders(top)
            folders.update(found)
            found = found or _disc_images(top)
            if not found:
                raise PackageError("%s has neither a disc image nor a disc's files in it" % path)
            self.images.extend(found)
        # An image given together with the file that describes it is one disc, read by its description.
        try:
            named = [_description(p)(p)[0] for p in self.images if _description(p)]
        except OSError as ex:
            raise PackageError("cannot read the disc image's description: %s" % ex)
        self.images = [p for p in self.images if _description(p) or not any(_same_file(p, n) for n in named)]
        self.folder = given[0] if archive.is_archive(given[0]) else self.images[0]
        self.executable = executable
        self.game, self.evidence = None, {}
        self.files = []        # (package path, source, size); a source has .size and .chunks()
        self.alternates = []
        self.excluded = []
        self.source_dirs = {}
        self.notes = []        # things the player should know about this disc
        self.exe, self.exe_members, self.exe_note = None, [], ""
        # (name, bytes) of a program no extracts are taken from, kept for its text alone (as package.Plan's)
        self.wrapped_exe = None
        taken = {}
        programs = []
        opened = []
        for number, path in enumerate(self.images, 1):
            opened.append(DiscFolder(path) if path in folders else DiscImage(path))
            self._add_image(opened[-1], "disc%d" % number, taken, programs)
        if self.game is not None:
            # Names kept sealed are opened with one of the game's own files, from whichever disc has it.
            def read(path):
                for image in opened:
                    if path in image.files:
                        return image.read(path)
                return None
            self.game = self.game.unsealed(read)
        # Game data is archives under ciftree/, or loose chunk files under iff/ in the earliest form.
        if not any(p.startswith(("ciftree/", "iff/")) for p, _, _ in self.files):
            raise PackageError("%s has no game data on it (no data folder with archives or loose data files)"
                               % (os.path.basename(os.path.normpath(self.folder)) or self.folder))
        self._find_reply_logic(programs)

    @property
    def total_size(self):
        return sum(size for _, _, size in self.files)

    def _add_image(self, image, label, taken, programs):
        # Files the installer would put on the hard disk come first, so that
        # they take the normal place if the disc also has a loose copy.
        packed, note = image.installer_files()
        if note:
            self.notes.append(note)
        for name, source in packed:
            target = _BY_EXTENSION.get(os.path.splitext(name)[1].lower())
            if target and name.lower() not in _JUNK_NAMES:
                self._add(target + "/" + name, source, taken, label)
        # Hard-disk folders before CD folders, as for an installation: where both hold
        # a file of one name, the hard-disk copy takes the normal place.
        def order(key):
            return (_PRIORITY.get(key.partition("/")[0], len(_PRIORITY)), key)

        for key in sorted(image.files, key=order):
            name, offset, size = image.files[key]
            top, _, rest = name.partition("/")
            base = name.rsplit("/", 1)[-1]
            lower = base.lower()
            source = _Slice(image.file_of(key), offset, size, image.layout)
            if rest and top.lower() in _DISC_DIRS:
                if lower not in _JUNK_NAMES:
                    self.source_dirs[top] = _DISC_DIRS[top.lower()]
                    self._add(_DISC_DIRS[top.lower()] + "/" + rest, source, taken, label)
            elif not rest or top.lower() == "game":
                if lower.endswith(".cid"):
                    self._identify(image.read(key))
                    self._add("config/" + base, source, taken, label)
                elif lower.endswith(".ini") and lower not in _CONFIG_SKIP:
                    self._add("config/" + base, source, taken, label)
                elif lower.endswith(".exe") and lower not in _NOT_THE_GAME:
                    programs.append((base, image, key))
                elif rest and _BY_EXTENSION.get(os.path.splitext(lower)[1]) == "ciftree":
                    # The earliest games keep their archive beside the program, not in a data folder.
                    self.source_dirs[top] = "ciftree"
                    self._add("ciftree/" + base, source, taken, label)
                elif not rest and lower.endswith(".avi"):
                    # A clip kept beside the program, not in a video folder (the earliest form's opening).
                    self._add("video/" + base, source, taken, label)
                elif not rest:
                    self.excluded.append(base)

    def _identify(self, cid):
        lines = [line.strip() for line in cid.decode("latin-1").splitlines()]
        self.evidence.setdefault("cid", lines[:4])
        for line in lines[1:4]:
            game = games._by_title(line)
            if game and self.game is None:
                self.game = game

    def _add(self, package_path, source, taken, label):
        key = package_path.lower()
        if key in taken:
            if _same(taken[key], source):
                return
            alt = "alt/%s/%s" % (label, package_path)
            if alt.lower() in taken:
                raise PackageError("three different files map to %s" % package_path)
            self.alternates.append((package_path, alt))
            package_path, key = alt, alt.lower()
        taken[key] = source
        self.files.append((package_path, source, source.size))

    def other_programs(self):
        """(name, bytes) of each program on the discs that is neither the game's nor an installer's."""
        game = (self.exe or {}).get("source", {}).get("name", "").lower()
        for name, image, key in self._programs:
            if name.lower() != game:
                yield name, image.read(key)

    def _find_reply_logic(self, programs):
        self._programs = list(programs)
        notes = []
        candidates = []
        if self.executable:
            try:
                with open(self.executable, "rb") as f:
                    candidates.append((os.path.basename(self.executable), f.read()))
            except OSError as ex:
                notes.append("%s could not be read: %s" % (os.path.basename(self.executable), ex))
        else:
            candidates = [(name, image.read(key)) for name, image, key in programs]
        kept_scrambled = False
        for name, data in candidates:
            try:
                self.exe, self.exe_members = exe_extract.extract(data, name)
                self.exe["source"]["name"] = name
                return
            except exe_extract.NoExtract as ex:
                notes.append("%s: %s" % (name, ex))
                # (As for an installation: a scrambled program is kept first; failing one, the first program that
                # gave no extracts, for its text alone.)
                try:
                    scrambled = exe_extract.is_wrapped(data)
                except exe_extract.NoExtract:
                    scrambled = None
                if scrambled is not None and (self.wrapped_exe is None or (scrambled and not kept_scrambled)):
                    self.wrapped_exe = (name, data)
                    kept_scrambled = scrambled
        self.exe_note = "; ".join(notes) if notes else "the disc has no game program on it"


def is_disc_image(path):
    """Whether `path` is a disc image, or an archive that may hold a game's discs."""
    return isinstance(path, str) and path.lower().endswith(_IMAGE_ENDINGS + archive.ENDINGS) and os.path.isfile(path)


def is_disc_folder(path):
    """Whether `path` is a folder that holds a game disc's files: a copy of them, or the disc in its drive.

    Its top level has the game's identification file (.cid) or the installer's archive (data1.hdr, data1.cab),
    and a folder of the disc's own (Game, DataFiles, CDSound and so on) or the installer's archive. A game
    installation is not one, nor an installation made from the disc (see locate.cd_installation).
    """
    if not isinstance(path, str):
        return False
    try:
        entries = list(os.scandir(path))
    except OSError:
        return False
    files, dirs = set(), set()
    for entry in entries:
        try:
            (dirs if entry.is_dir() else files).add(entry.name.lower())
        except OSError:
            continue
    installer = "data1.hdr" in files or "data1.cab" in files
    if not (installer or any(n.endswith(".cid") for n in files)):
        return False
    if not (installer or "game" in dirs or dirs & set(_DISC_DIRS)):
        return False
    from .locate import cd_installation, looks_like_install
    return not looks_like_install(path) and cd_installation(path) is None


def is_disc_source(path):
    """Whether `path` is read as one of a game's discs: an image, an archive of discs, or a folder of a disc's files."""
    return is_disc_image(path) or is_disc_folder(path)


# A disc's number in a file or folder name: "Disc 2", "disk_2", "CD2", "DISK_2" and the like.
_DISC_NUMBER = re.compile(r"(?i)(disc|disk|cd)[\s_.-]*(\d+)")


def group_discs(sources):
    """Sources as games: a game's several discs given one by one become one source, a tuple of them in the order of
    their discs. Discs (images, or folders of a disc's files) are taken for one game's when they lie in one folder and
    their names are the same but for a disc's number ("... Disc 1.iso", "... Disc 2.iso"; "Disc 1", "Disc 2").
    Installation folders, archives (which may hold every disc themselves), a disc with no such number, and sources
    that are already tuples are left as they are."""
    out, groups = [], {}
    for source in sources:
        if not isinstance(source, str):
            out.append(source)
            continue
        name = os.path.basename(os.path.normpath(source))
        found = None if name.lower().endswith(archive.ENDINGS) else _DISC_NUMBER.search(name)
        if found is None or not is_disc_source(source):
            out.append(source)
            continue
        key = (os.path.dirname(os.path.abspath(os.path.normpath(source))).lower(),
               (name[:found.start()] + "#" + name[found.end():]).lower())
        if key not in groups:
            groups[key] = []
            out.append(key)
        groups[key].append((int(found.group(2)), source))
    result = []
    for item in out:
        if isinstance(item, tuple) and item in groups:
            discs = [path for _, path in sorted(groups[item])]
            result.append(discs[0] if len(discs) == 1 else tuple(discs))
        else:
            result.append(item)
    return result
