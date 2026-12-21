# Part of the Krolmeister Project (2019-2026).

"""Format detection and a uniform unpack/pack interface over every format."""

import os

from .avf import AvfFile
from .bink import BinkFile, is_bink
from .cif import CifFile
from .ciftree import FLAT_MAGIC, CifTree
from .dwd import MAGIC as DWD_MAGIC
from .dwd import DwdFile
from .his import STAMPED_WAV_MAGIC, HisFile
from .iff import IffFile
from .util import FormatError, read_manifest, write_manifest

# Formats that compress with LZSS, and so are slow to rebuild from scratch.
COMPRESSED = ("ciftree", "cif", "avf")


def detect(head, size=None, bink=False):
    """Return the format name for a file starting with `head`, or None.

    Bink video is a third-party format and is left alone unless `bink` is set.
    """
    if head[:8] == b"CIF TREE":
        return "ciftree"
    if head[:len(FLAT_MAGIC)] == FLAT_MAGIC:
        # A flat tree and a version 3 CIF file share a magic. A tree's first
        # entry starts right after it with the same magic again.
        return "ciftree" if head[len(FLAT_MAGIC):2 * len(FLAT_MAGIC)] == FLAT_MAGIC else "cif"
    if head[:8] == b"CIF FILE":
        return "cif"
    if head[:4] == b"HIS\0" or head[:len(STAMPED_WAV_MAGIC)] == STAMPED_WAV_MAGIC:
        return "his"
    if head[:len(DWD_MAGIC)] == DWD_MAGIC:
        return "dwd"
    if head[:4] in (b"AVF ", b"ALG\0"):
        return "avf"
    if head[:4] in (b"DATA", b"FORM"):
        return "iff"
    if bink and is_bink(head):
        return "bink"
    return None


def parse(fmt, buf):
    cls = {"ciftree": CifTree, "cif": CifFile, "his": HisFile, "avf": AvfFile, "iff": IffFile, "dwd": DwdFile,
           "bink": BinkFile}[fmt]
    return cls.parse(buf)


def build(obj, recompress=False, jobs=1):
    """Serialize a parsed object, recompressing its payloads if asked."""
    if isinstance(obj, (CifTree, AvfFile)):
        return obj.build(recompress=recompress, jobs=jobs)
    if isinstance(obj, CifFile):
        return obj.build(recompress=recompress)
    return obj.build()


def unpack(obj, directory, stem="data"):
    """Write a parsed object to `directory` in its broken-down form."""
    if isinstance(obj, (CifFile, HisFile, DwdFile)):
        write_manifest(directory, obj.unpack(directory, stem))
    else:
        obj.unpack(directory)


def pack(directory):
    """Load the object described by the manifest in `directory`."""
    manifest = read_manifest(directory)
    fmt = manifest.get("format", "")
    if fmt.startswith("ciftree"):
        return CifTree.pack(directory)
    if fmt.startswith("cif"):
        return CifFile.pack(directory, manifest)
    if fmt in ("his", "her-interactive-sound"):
        return HisFile.pack(directory, manifest)
    if fmt == "dwd":
        return DwdFile.pack(directory, manifest)
    if fmt == "avf":
        return AvfFile.pack(directory)
    if fmt == "iff":
        return IffFile.pack(directory)
    if fmt == "bink":
        return BinkFile.pack(directory)
    raise FormatError("%s: unknown manifest format %r" % (os.path.abspath(directory), fmt))
