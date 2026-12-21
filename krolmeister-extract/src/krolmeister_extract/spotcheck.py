# Part of the Krolmeister Project (2019-2026).

"""Sampled round-trip verification for large collections of game files.

A full strict check recompresses every payload and takes hours. This module
checks a stratified random sample instead and reports, for each stratum, how
confident the result lets you be.

Method
------
* A stratum is one game folder and one kind of item.
* Cheap checks are a census: every archive's container structure, every
  standalone CIF file.
* Expensive checks are sampled without replacement, with a fixed seed so a
  run can be repeated: compressed payloads inside hashed trees, sound
  files, and video files (all frames decoded, a few recompressed).
* For a stratum with no failures in `n` of `N` items, the report gives the
  95% upper bound on the share of items that would fail. It is the largest
  failure rate at which drawing `n` clean items from `N` still has a 5%
  chance (the exact hypergeometric bound, so a census reports 0).
"""

import mmap
import os
import random
import time
from collections import defaultdict
from concurrent.futures import ProcessPoolExecutor

from . import formats, lzss
from .avf import AvfFile
from .cif import CifFile
from .ciftree import CifTree
from .iff import IffFile

SEED = 20261008


def upper_bound(population, sample, confidence=0.95):
    """Largest failure share consistent with zero failures in `sample` of `population`."""
    if sample >= population:
        return 0.0
    alpha = 1.0 - confidence
    bad = 0
    while bad < population - sample:
        # P(no bad item in the sample | bad + 1 bad items in the population)
        p = 1.0
        for i in range(sample):
            p *= (population - (bad + 1) - i) / (population - i)
            if p < alpha:
                break
        if p < alpha:
            break
        bad += 1
    return bad / population


# ── workers (module level so they can run in other processes) ────────────

def _check_tree_structure(path):
    with open(path, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as buf:
        tree = CifTree.parse(buf)
        ok = tree.build() == bytes(buf)
        items = []
        if tree.kind == "hashed":
            for n, e in enumerate(tree.entries):
                if e._source is not None and e.info.get("stored") != "raw":
                    _, off, stored_size, size, _ = e._source
                    items.append((n, e.name, e.info["type"], off, stored_size, size))
        result = (tree.kind, len(tree.entries), items)
        del tree
    return path, (None if ok else "rebuilt bytes differ"), result


def _check_payload(task):
    path, name, off, stored_size, size = task
    with open(path, "rb") as f:
        f.seek(off)
        stored = f.read(stored_size)
    data = lzss.decompress(stored, size)
    if lzss.compress(data) != stored:
        return "recompressed bytes differ"
    if data[:4] == b"DATA":
        IffFile.parse(data)  # raises if the chunk file does not rebuild exactly
    return None


def _check_whole(task):
    path, fmt = task
    with open(path, "rb") as f:
        original = f.read()
    obj = formats.parse(fmt, original)
    if formats.build(obj, recompress=True) != original:
        return "rebuilt bytes differ"
    return None


def _check_video(task):
    path, frames_to_recompress, seed = task
    with open(path, "rb") as f:
        original = f.read()
    video = AvfFile.parse(original)  # decodes every frame
    if video.build() != original:
        return "rebuilt bytes differ"
    rng = random.Random(seed)
    candidates = [n for n, raw in enumerate(video._stored) if raw]
    if video.meta["compression"] == 2:
        for n in rng.sample(candidates, min(frames_to_recompress, len(candidates))):
            if lzss.compress(video.frames[n][1]) != video._stored[n]:
                return "frame %d: recompressed bytes differ" % n
    return None


def _guard(fn, task):
    try:
        return fn(task)
    except Exception as ex:  # one bad item must not stop the run
        return "%s: %s" % (type(ex).__name__, ex)


def _run_payload(task):
    return _guard(_check_payload, task)


def _run_whole(task):
    return _guard(_check_whole, task)


def _run_video(task):
    return _guard(_check_video, task)


def _run_structure(path):
    try:
        return _check_tree_structure(path)
    except Exception as ex:
        return path, "%s: %s" % (type(ex).__name__, ex), None


# ── driver ───────────────────────────────────────────────────────────────

def spot_check(root, games=None, per_stratum=150, videos_per_game=40, frames_per_video=4, jobs=1, seed=SEED,
               log=print):
    """Spot-check every game folder under `root`. Returns (rows, failures)."""
    started = time.time()
    rng = random.Random(seed)
    if games is None:
        games = sorted(d for d in os.listdir(root) if os.path.isdir(os.path.join(root, d)))
    by_kind = defaultdict(lambda: defaultdict(list))  # game -> format -> paths
    for game in games:
        for folder, _, names in os.walk(os.path.join(root, game)):
            for name in sorted(names):
                path = os.path.join(folder, name)
                try:
                    with open(path, "rb") as f:
                        fmt = formats.detect(f.read(64))
                except OSError:
                    fmt = None
                if fmt:
                    by_kind[game][fmt].append(path)
        log("scanned %s: %s" % (game, ", ".join("%s=%d" % (k, len(v)) for k, v in sorted(by_kind[game].items())) or "nothing recognized"))

    rows = []
    failures = []

    def run(game, label, fn, tasks, population, describe, pool):
        results = list(pool.map(fn, tasks, chunksize=max(1, len(tasks) // (jobs * 8) or 1))) if tasks else []
        bad = 0
        for task, error in zip(tasks, results):
            if error:
                bad += 1
                failures.append((describe(task), error))
                log("FAIL %s: %s" % (describe(task), error))
        rows.append((game, label, population, len(tasks), bad))

    with ProcessPoolExecutor(max_workers=jobs) as pool:
        for game in games:
            kinds = by_kind[game]
            if not kinds:
                continue
            # Census: container structure of every tree, and the payload list of hashed ones.
            trees = kinds.get("ciftree", [])
            payloads = []
            flat_entries = 0
            bad = 0
            for path, error, result in pool.map(_run_structure, trees):
                if error:
                    bad += 1
                    failures.append((path, error))
                    log("FAIL %s: %s" % (path, error))
                    continue
                kind, count, items = result
                if kind == "flat":
                    flat_entries += count
                payloads += [(path, name, off, stored_size, size) for _, name, _, off, stored_size, size in items]
            if trees:
                rows.append((game, "archives: container structure", len(trees), len(trees), bad))
            if flat_entries:
                rows.append((game, "flat archive entries (stored raw; covered by structure check)", flat_entries,
                             flat_entries, 0))
            if payloads:
                sample = rng.sample(payloads, min(per_stratum, len(payloads)))
                run(game, "hashed archive payloads: decompress, recompress, compare", _run_payload, sample,
                    len(payloads), lambda t: "%s [%s]" % (t[0], t[1]), pool)
            for fmt, label in (("cif", "standalone CIF files: full rebuild"), ("iff", "loose chunk files: full rebuild")):
                files = kinds.get(fmt, [])
                if files:
                    run(game, label, _run_whole, [(p, fmt) for p in files], len(files), lambda t: t[0], pool)
            for fmt, label in (("his", "HIS sound files: full rebuild"), ("dwd", "DiamondWare sound files: full rebuild")):
                files = kinds.get(fmt, [])
                if files:
                    sample = rng.sample(files, min(per_stratum, len(files)))
                    run(game, label, _run_whole, [(p, fmt) for p in sample], len(files), lambda t: t[0], pool)
            videos = kinds.get("avf", [])
            if videos:
                sample = rng.sample(videos, min(videos_per_game, len(videos)))
                tasks = [(p, frames_per_video, rng.randrange(1 << 30)) for p in sample]
                run(game, "AVF videos: decode all frames, rebuild, recompress %d frames" % frames_per_video,
                    _run_video, tasks, len(videos), lambda t: t[0], pool)
            log("checked %s (%.0fs elapsed)" % (game, time.time() - started))

    log("")
    log("%-44s %-66s %8s %7s %5s %9s" % ("game", "check", "items", "sampled", "fail", "95% bound"))
    totals = defaultdict(lambda: [0, 0, 0])
    for game, label, population, sampled, bad in rows:
        bound = "n/a" if bad else "%.2f%%" % (100 * upper_bound(population, sampled))
        log("%-44s %-66s %8d %7d %5d %9s" % (game[:44], label[:66], population, sampled, bad, bound))
        key = label.split(":")[0].split(" (")[0]
        totals[key][0] += population
        totals[key][1] += sampled
        totals[key][2] += bad
    log("")
    for key, (population, sampled, bad) in totals.items():
        bound = "n/a" if bad else "%.2f%%" % (100 * upper_bound(population, sampled))
        log("ALL GAMES  %-44s items=%d sampled=%d failures=%d 95%% bound=%s" % (key, population, sampled, bad, bound))
    log("failures: %d   time: %.0fs   seed: %d" % (len(failures), time.time() - started, seed))
    return rows, failures
