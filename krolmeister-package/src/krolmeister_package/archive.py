# Part of the Krolmeister Project (2019-2026).

"""A game's discs kept inside a compressed archive (.zip, .7z).

The archive may hold disc images, or the discs' files copied into it. Either
way it is unpacked to a temporary folder first and read from there: a disc
image is read at many places out of order, which a compressed archive does not
allow. The folder is removed when its owner lets go of it.

ZIP is read with Python's own library. 7Z needs the py7zr module, which the
built executables carry.
"""

import shutil
import tempfile
import zipfile

from .package import PackageError

ENDINGS = (".zip", ".7z")


def is_archive(path):
    return path.lower().endswith(ENDINGS)


def _room_for(path, size, folder):
    free = shutil.disk_usage(folder).free
    if size > free:
        raise PackageError("%s: unpacking it needs %.1f GB free in %s, which has %.1f GB"
                           % (path, size / 1e9, folder, free / 1e9))


def _unpack_zip(path, folder):
    with zipfile.ZipFile(path) as zf:
        members = [info for info in zf.infolist() if not info.is_dir()]
        if any(info.flag_bits & 1 for info in members):
            raise PackageError("%s is protected by a password" % path)
        _room_for(path, sum(info.file_size for info in members), folder)
        for info in members:
            zf.extract(info, folder)  # keeps every member inside the folder, whatever its name says


def _unpack_7z(path, folder):
    try:
        import py7zr
    except ImportError:
        raise PackageError("%s: reading 7Z archives needs the py7zr module, which is not installed" % path)
    with py7zr.SevenZipFile(path) as archive:
        if archive.needs_password():
            raise PackageError("%s is protected by a password" % path)
        _room_for(path, sum(entry.uncompressed for entry in archive.list() if not entry.is_directory), folder)
        archive.extractall(path=folder)  # refuses a member whose name would put it outside the folder


def unpack(path):
    """Unpacks `path` to a temporary folder and returns the folder's owner.

    The folder is `owner.name`, and lasts as long as the owner is kept.
    """
    owner = tempfile.TemporaryDirectory(prefix="krolmeister-package-")
    try:
        (_unpack_7z if path.lower().endswith(".7z") else _unpack_zip)(path, owner.name)
    except PackageError:
        owner.cleanup()
        raise
    except Exception as ex:  # each library has its own errors for a damaged or unreadable archive
        owner.cleanup()
        raise PackageError("%s could not be unpacked%s" % (path, ": %s" % ex if str(ex) else ""))
    return owner
