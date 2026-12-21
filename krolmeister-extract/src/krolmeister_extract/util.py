# Part of the Krolmeister Project (2019-2026).

"""Shared helpers: manifests, safe file names and parallel LZSS."""

import json
import os
import re
from concurrent.futures import ProcessPoolExecutor

from . import lzss

MANIFEST = "manifest.json"

_UNSAFE = re.compile(r'[<>:"/\\|?*\x00-\x1f]')
_RESERVED = {"CON", "PRN", "AUX", "NUL"} | {"COM%d" % i for i in range(1, 10)} | {"LPT%d" % i for i in range(1, 10)}


class FormatError(ValueError):
    """Raised when a file does not match the format it claims to be."""


def cstr(field):
    """Return the bytes of a fixed-size field up to its first NUL."""
    end = field.find(b"\0")
    return field if end < 0 else field[:end]


def split_name(field):
    """Split a fixed-size name field into (name, tail_hex).

    The tail is whatever follows the terminating NUL. It is normally all
    zeros, but some archives carry leftover memory there, and it has to be
    kept to rebuild the file exactly. `tail_hex` is None when it is all zeros.
    """
    name = cstr(field)
    tail = field[len(name) + 1:]
    return name.decode("latin-1"), (tail.hex() if any(tail) else None)


def join_name(name, tail_hex, size):
    raw = name.encode("latin-1")
    if len(raw) > size - 1 and not (len(raw) == size and tail_hex is None):
        raise FormatError("name %r does not fit in %d bytes" % (name, size))
    if tail_hex is None:
        return raw.ljust(size, b"\0")
    out = raw + b"\0" + bytes.fromhex(tail_hex)
    if len(out) != size:
        raise FormatError("name field for %r is %d bytes, expected %d" % (name, len(out), size))
    return out


class FileNamer:
    """Hands out file names that are safe and unique on a case-insensitive file system."""

    def __init__(self):
        self._used = set()

    def name(self, stem, ext, index):
        safe = _UNSAFE.sub("_", stem).rstrip(" .")
        if not safe or safe.upper() in _RESERVED:
            safe = "_entry%04d" % index
        candidate = safe + ext
        if candidate.lower() in self._used:
            candidate = "%s~%04d%s" % (safe, index, ext)
        self._used.add(candidate.lower())
        return candidate


def _dump(value, depth):
    """JSON with one line per top-level key and per row of a list of objects."""
    pad = " " * depth
    if isinstance(value, list) and value and all(isinstance(v, dict) for v in value):
        rows = ",\n".join(pad + " " + _dump_row(v, depth + 1) for v in value)
        return "[\n" + rows + "\n" + pad + "]"
    return json.dumps(value)


def _dump_row(row, depth):
    nested = [k for k, v in row.items() if isinstance(v, list) and v and all(isinstance(x, dict) for x in v)]
    if not nested:
        return json.dumps(row)
    parts = ["%s: %s" % (json.dumps(k), _dump(v, depth) if k in nested else json.dumps(v)) for k, v in row.items()]
    return "{" + ", ".join(parts) + "}"


def write_manifest(directory, manifest):
    lines = ["%s: %s" % (json.dumps(k), _dump(v, 0)) for k, v in manifest.items()]
    with open(os.path.join(directory, MANIFEST), "w", encoding="utf-8", newline="\n") as f:
        f.write("{\n" + ",\n".join(lines) + "\n}\n")


def read_manifest(directory):
    with open(os.path.join(directory, MANIFEST), "r", encoding="utf-8") as f:
        return json.load(f)


def read_file(path):
    with open(path, "rb") as f:
        return f.read()


def write_file(path, data):
    with open(path, "wb") as f:
        f.write(data)


def write_frames(directory, meta, frames, file_name):
    """Write a video's frames into `directory`: each frame's data to its own file, named by file_name(n, info), and
    the manifest, the video's meta with a "frames" list (each row the file's name and the frame's info)."""
    os.makedirs(directory, exist_ok=True)
    listing = []
    for n, (info, data) in enumerate(frames):
        name = file_name(n, info)
        write_file(os.path.join(directory, name), data)
        row = {"file": name}
        row.update(info)
        listing.append(row)
    manifest = dict(meta)
    manifest["frames"] = listing
    write_manifest(directory, manifest)


def read_frames(directory, fmt, what):
    """Read a directory that write_frames wrote: (the manifest without its "frames" list, the frames as (info, data)).
    FormatError when the manifest's format is not `fmt` (`what` names the format in the message)."""
    manifest = read_manifest(directory)
    if manifest.get("format") != fmt:
        raise FormatError("%s is not an unpacked %s" % (directory, what))
    frames = []
    for row in manifest.pop("frames"):
        info = {k: v for k, v in row.items() if k != "file"}
        frames.append((info, read_file(os.path.join(directory, row["file"]))))
    return manifest, frames


def compress_many(payloads, jobs=1):
    """LZSS-compress a list of byte strings, optionally across processes."""
    payloads = list(payloads)
    if jobs <= 1 or len(payloads) < 2:
        return [lzss.compress(p) for p in payloads]
    with ProcessPoolExecutor(max_workers=jobs) as pool:
        chunk = max(1, min(64, len(payloads) // (jobs * 8) or 1))
        return list(pool.map(lzss.compress, payloads, chunksize=chunk))
