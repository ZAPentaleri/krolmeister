# Part of the Krolmeister Project (2019-2026).

"""Round-trip verification: rebuild every recognized file and compare bytes."""

import mmap
import os
import shutil
import tempfile
import time
from collections import Counter
from concurrent.futures import ProcessPoolExecutor, as_completed

from . import formats
from .ciftree import CifTree
from .iff import IffFile


def find_files(paths):
    """Yield every file under the given files and directories."""
    for path in paths:
        if os.path.isfile(path):
            yield path
        else:
            for root, _, names in os.walk(path):
                for name in sorted(names):
                    yield os.path.join(root, name)


def detect_file(path, bink=False):
    try:
        with open(path, "rb") as f:
            return formats.detect(f.read(64), bink=bink)
    except OSError:
        return None


def check_file(path, fmt, recompress=True, via_disk=False, jobs=1, inner=True):
    """Round-trip one file. Returns (path, fmt, error or None, stats)."""
    stats = Counter()
    try:
        with open(path, "rb") as f:
            if os.path.getsize(path) == 0:
                return path, fmt, "empty file", stats
            with mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as buf:
                original = bytes(buf)
        obj = formats.parse(fmt, original)
        if formats.build(obj, recompress=recompress, jobs=jobs) != original:
            return path, fmt, "rebuilt bytes differ", stats
        if via_disk:
            tmp = tempfile.mkdtemp(prefix="krolx-")
            try:
                formats.unpack(obj, tmp)
                if formats.build(formats.pack(tmp), jobs=jobs) != original:
                    return path, fmt, "bytes differ after unpacking to disk and packing", stats
            finally:
                shutil.rmtree(tmp, ignore_errors=True)
        if inner and isinstance(obj, CifTree):
            for e in obj.entries:
                data = e.data
                stats["entries"] += 1
                if data[:4] == b"DATA":
                    stats["chunk files"] += 1
                    try:
                        IffFile.parse(data)
                    except ValueError as ex:
                        return path, fmt, "entry %r: %s" % (e.name, ex), stats
        return path, fmt, None, stats
    except Exception as ex:  # report and keep going; one bad file must not stop the run
        return path, fmt, "%s: %s" % (type(ex).__name__, ex), stats


def verify(paths, recompress=True, via_disk=False, jobs=1, only=None, log=print):
    """Verify every recognized file under `paths`. Returns the list of failures."""
    started = time.time()
    counts = Counter()
    skipped = Counter()
    failures = []
    stats = Counter()
    big = []
    small = []
    for path in find_files(paths):
        # (Bink video is checked only when asked for by name.)
        fmt = detect_file(path, bink=bool(only and "bink" in only))
        if fmt is None or (only and fmt not in only):
            skipped[os.path.splitext(path)[1].lower()] += 1
            continue
        (big if fmt == "ciftree" else small).append((path, fmt))

    def record(result):
        path, fmt, error, st = result
        counts[fmt] += 1
        stats.update(st)
        if error:
            failures.append((path, error))
            log("FAIL %s: %s" % (path, error))

    # Trees parallelise internally, one at a time, to keep memory bounded.
    for path, fmt in big:
        t = time.time()
        record(check_file(path, fmt, recompress, via_disk, jobs))
        log("tree %s (%.0fs)" % (path, time.time() - t))
    if jobs > 1 and len(small) > 1:
        with ProcessPoolExecutor(max_workers=jobs) as pool:
            futures = [pool.submit(check_file, p, f, recompress, via_disk, 1) for p, f in small]
            for n, future in enumerate(as_completed(futures), 1):
                record(future.result())
                if n % 5000 == 0:
                    log("... %d of %d files" % (n, len(small)))
    else:
        for path, fmt in small:
            record(check_file(path, fmt, recompress, via_disk, 1))

    log("verified: %s" % (", ".join("%s=%d" % kv for kv in sorted(counts.items())) or "nothing"))
    if stats:
        log("inside trees: %s" % ", ".join("%s=%d" % kv for kv in sorted(stats.items())))
    log("not a known format (left alone): %s" % (", ".join("%s=%d" % kv for kv in skipped.most_common()) or "none"))
    log("failures: %d   time: %.0fs" % (len(failures), time.time() - started))
    return failures
