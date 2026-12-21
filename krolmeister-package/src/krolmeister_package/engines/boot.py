# Part of the Krolmeister Project (2019-2026).
"""Telling a game's form from its data: its archive, its boot file's chunks, or the scripts it holds; see
__init__.py."""

import struct

from krolmeister_extract import lzss
from krolmeister_extract.ciftree import CifTree

from .chunk_engines import *  # noqa: F401,F403  (its names, private ones too: see its __all__)
from .scripted_engines import *  # noqa: F401,F403  (its names, private ones too: see its __all__)
from .form_lookups import _resolve

__all__ = ['_chunk_sizes', '_boot_from_archive', '_boot_from_file', '_LOOSE_PROBE_NAMES', '_is_lua_cif_file', 'facts',
           'identify']


def _chunk_sizes(data):
    """Tag -> size of each chunk in a chunk file, nested forms included."""
    out = {}
    pos = 0
    while pos + 8 <= len(data):
        tag = data[pos:pos + 4]
        size = struct.unpack(">I", data[pos + 4:pos + 8])[0]
        if tag in (b"DATA", b"FORM"):
            pos += 12
            continue
        out.setdefault(tag.rstrip(b"\0 ").decode("latin-1"), size)
        pos += 8 + size + (size & 1)
    return out


def _boot_from_archive(data):
    """The unpacked boot file from a hashed archive, or None.

    Read with the extractor's archive reader, which knows every entry layout (the early order of games 2 to 5, the
    second game's 9-byte names); the direct read below stays for an archive that reader refuses.
    """
    try:
        tree = CifTree.parse(data)
    except Exception:
        tree = None
    if tree is not None:
        return next((entry.data for entry in tree.entries if entry.name.lower() == "boot"), None)
    minor = struct.unpack_from("<H", data, 0x1A)[0]
    count = struct.unpack_from("<H", data, 0x1C)[0]
    if minor == 0:
        base, size_of, name_size, fields = 0x1E + 2048, 38, 9, (19, 23, 31)
    else:
        base, size_of, name_size, fields = 0x20 + 2048, 94, 33, (35, 81, 89)
    dir_end = base + count * size_of
    for n in range(count):
        rec = data[base + n * size_of:base + (n + 1) * size_of]
        if rec[:name_size].split(b"\0")[0].lower() == b"boot":
            offset, size, stored = (struct.unpack_from("<I", rec, f)[0] for f in fields)
            if minor != 0 and not (dir_end <= offset < len(data)):
                # nd03-05 archive variant: field positions differ from nd06-09
                # (offset@75, size@79, stored@87 instead of 35, 81, 89)
                offset, size, stored = (struct.unpack_from("<I", rec, f)[0] for f in (75, 79, 87))
            return lzss.decompress(bytes(data[offset:offset + stored]), size)
    return None


def _boot_from_file(data):
    """The unpacked boot file from a standalone CIF file of the hashed era, or None."""
    if data[:8] != b"CIF FILE" or len(data) < 0x1C + 53:
        return None
    size = struct.unpack_from("<I", data, 0x1C + 40)[0]
    stored = struct.unpack_from("<I", data, 0x1C + 48)[0]
    return lzss.decompress(bytes(data[0x1C + 53:0x1C + 53 + stored]), size)


_LOOSE_PROBE_NAMES = (
    "AUTOTEXTBOOT_SC", "MANAGER_MAIN_SC", "REBOOT_SC",
    "BRAIN_SC", "CONVOSYSTEM_SC", "DICT_SC", "BOOT_SC", "MANAGERMAIN_SC",
)


def _is_lua_cif_file(data):
    """True if data is a CIF FILE HerInteractive entry holding compiled Lua bytecode."""
    return (data and len(data) >= 52 and data[:8] == b"CIF FILE"
            and struct.unpack_from("<I", data, 44)[0] >= 4
            and data[48:52] == b"\x1bLua")


def facts(read):
    """Structural facts about a game. `read(package_path)` returns that file's bytes, or None."""
    archive = read("ciftree/ciftree.dat")
    if archive is None:
        # No main archive: check for a loose-scripts game (game 32 on), where each script is an
        # individual CIF FILE entry.  Probe a fixed set of well-known script names.
        loose_scripts = set()
        for name in _LOOSE_PROBE_NAMES:
            data = read("ciftree/" + name.lower() + ".cif")
            if _is_lua_cif_file(data):
                loose_scripts.add(name.lower())
        if loose_scripts:
            return {"loose_scripts": loose_scripts}
        # (The earliest form of the engine: no archive, its chunk files loose in an iff folder, the boot file among
        # them in a FORM whose id is BOOT. Told as the archived games are, by the boot file's chunks.)
        boot = read("iff/boot.iff")
        if boot is not None and boot[:4] == b"FORM" and boot[8:12] == b"BOOT":
            sizes = _chunk_sizes(boot)
            return {"archive": "loose chunk files", "archive_minor": 0, "boot_summary_size": sizes.get("BSUM"),
                    "boot_chunks": sorted(sizes), "boot_chunk_sizes": sizes}
        raise UnknownEngine("the game has no main archive")
    if archive[:8] != b"CIF TREE":
        # The later format: what matters is which compiled scripts the archive holds.
        try:
            tree = CifTree.parse(archive)
        except Exception as ex:
            raise UnknownEngine("the game's main archive could not be read (%s)" % ex)
        scripts = {entry.name.lower() for entry in tree.entries if entry.data[:4] == b"\x1bLua"}
        name = archive[:0x18].split(b"\0")[0].decode("latin-1")
        boot = next((entry.data for entry in tree.entries if entry.name.lower() == "boot"), None)
        if scripts or boot is None:
            return {"archive": name, "scripts": scripts}
        # (A game of records, not scripts, in the later format, as game 18: its boot is an entry of the archive,
        # and it is told by that as the earlier games are. The format's version stands where theirs does.)
        sizes = _chunk_sizes(boot)
        return {"archive": name, "archive_minor": struct.unpack_from("<H", archive, 0x18)[0],
                "boot_summary_size": sizes.get("BSUM"), "boot_chunks": sorted(sizes), "boot_chunk_sizes": sizes}
    out = {"archive": archive[:0x18].split(b"\0")[0].decode("latin-1"),
           "archive_minor": struct.unpack_from("<H", archive, 0x1A)[0]}
    boot = None
    loose = read("ciftree/boot.cif")
    if loose is not None:
        boot = _boot_from_file(loose)  # a standalone file takes the place of the archive's entry
    if boot is None:
        boot = _boot_from_archive(archive)
    if boot is None:
        raise UnknownEngine("the game has no boot file")
    sizes = _chunk_sizes(boot)
    out["boot_summary_size"] = sizes.get("BSUM")
    out["boot_chunks"] = sorted(sizes)
    out["boot_chunk_sizes"] = sizes
    return out


def identify(read):
    """Returns (form, records, puzzles) for a game. Raises UnknownEngine if no single form matches."""
    found = facts(read)
    matches = []
    if "loose_scripts" in found:
        for engine in ENGINES:
            sig = engine["signature"]
            wanted = sig.get("loose_scripts")
            if (wanted
                    and all(name.lower() in found["loose_scripts"] for name in wanted)
                    and not any(name.lower() in found["loose_scripts"] for name in sig.get("loose_scripts_lacking", ()))):
                matches.append(engine)
        if len(matches) != 1:
            raise UnknownEngine("the game uses standalone CIF scripts and they match %s of the engines described so far"
                                % ("none" if not matches else "more than one"))
        return (matches[0]["form"], {}, {})
    if "scripts" in found:
        for engine in ENGINES:
            sig = engine["signature"]
            wanted = sig.get("scripts")
            if (wanted and found["archive"] == sig["archive"] and all(name.lower() in found["scripts"] for name in wanted)
                    and not any(name.lower() in found["scripts"] for name in sig.get("scripts_lacking", ()))):
                matches.append(engine)
        if len(matches) != 1:
            raise UnknownEngine("the game uses the later archive format, and its scripts match %s of the engines described so far"
                                % ("none" if not matches else "more than one"))
        return (matches[0]["form"], {}, {})
    for engine in ENGINES:
        sig = engine["signature"]
        if "scripts" in sig or "loose_scripts" in sig:
            continue
        if (found["archive"] == sig["archive"] and found["archive_minor"] == sig["archive_minor"]
                and (found["boot_summary_size"] in sig["boot_summary_size"] if isinstance(sig["boot_summary_size"], tuple)
                     else found["boot_summary_size"] == sig["boot_summary_size"])
                and all(t in found["boot_chunks"] for t in sig["boot_has"])
                and not any(t in found["boot_chunks"] for t in sig["boot_lacks"])):
            matches.append(engine)
    if len(matches) != 1:
        raise UnknownEngine("its data matches %s of the forms described so far (archive %s 2.%d, boot summary of %s bytes)"
                            % ("none" if not matches else "more than one", found["archive"], found["archive_minor"],
                               found["boot_summary_size"]))
    return (matches[0]["form"],) + _resolve(matches[0], found)
