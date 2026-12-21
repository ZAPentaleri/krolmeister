# Part of the Krolmeister Project (2019-2026).
"""What a form gives a package: the engine that runs it, its record tables and the rest, looked up by the form's
name; see __init__.py."""

from .chunk_engines import *  # noqa: F401,F403  (its names, private ones too: see its __all__)
from .scripted_engines import *  # noqa: F401,F403  (its names, private ones too: see its __all__)

__all__ = ['engine_name', 'sound_channels', 'pointers', 'controls', 'program_texts_by_place', 'library_texts_by_place',
           'launcher', 'program_texts', 'record_units', 'record_pointers', 'has_variants', '_matches', '_resolve',
           'tables']


def engine_name(form):
    """The engine that runs a form's games: "christensen" for the games whose logic is in scripts, "sikes" for the
    games of chunk scripts (their records numbered)."""
    for engine in ENGINES:
        if engine["form"] == form:
            sig = engine["signature"]
            return "christensen" if "scripts" in sig or "loose_scripts" in sig else "sikes"
    return None


def sound_channels(form, found=None):
    """Which channels are voices, music and effects in a form: kind -> [channel]. For an engine with
    variants, `found` (the game's facts, see `facts`) picks the game's own lists where a variant gives them."""
    for engine in ENGINES:
        if engine["form"] == form:
            lists = dict(engine.get("sound_channels", {}))
            for variant in engine.get("variants", ()):
                if found is not None and "sound_channels" in variant and _matches(variant["when"], found):
                    lists = dict(variant["sound_channels"])
            return lists
    return {}


def pointers(form):
    """What a form's pointer shapes mean: "move" -> {shape number as text: direction}."""
    for engine in ENGINES:
        if engine["form"] == form:
            return dict(engine.get("pointers", {}))
    return {}


def controls(form):
    """Controls beyond the mouse that a form's games use: name -> True or False."""
    for engine in ENGINES:
        if engine["form"] == form:
            return dict(engine.get("controls", {}))
    return {}


def program_texts_by_place(form):
    """The rules for program text found by its place in a program's data: group -> list of rules."""
    for engine in ENGINES:
        if engine["form"] == form:
            return engine.get("program_texts_by_place", {})
    return {}


def library_texts_by_place(form):
    """The rules for text found by its place in the game's own libraries: library file name -> group -> list of
    rules (as "program_texts_by_place")."""
    for engine in ENGINES:
        if engine["form"] == form:
            return engine.get("library_texts_by_place", {})
    return {}


def launcher(form):
    """A form's launcher, a program of its own the player starts first ({"program_texts_by_place": rules,
    which find it among the installation's programs}), or None."""
    for engine in ENGINES:
        if engine["form"] == form:
            return engine.get("launcher")
    return None


def program_texts(form):
    """The program-text rules of a form: mechanic -> [(name, shape)]."""
    for engine in ENGINES:
        if engine["form"] == form:
            return engine.get("program_texts", {})
    return {}


def record_units(form):
    """The sizes a form's records are read in, where they are not the later ones: unit -> bytes."""
    for engine in ENGINES:
        if engine["form"] == form:
            return dict(engine.get("record_units", {}))
    return {}


def record_pointers(form):
    """Which pointer a form's scene-change record types show over their hotspots: type -> pointer."""
    for engine in ENGINES:
        if engine["form"] == form:
            return dict(engine.get("record_pointers", {}))
    return {}


def has_variants(form):
    """Whether a form's record table depends on which of its games it is (see "variants")."""
    return any(engine["form"] == form and engine.get("variants") for engine in ENGINES)


def _matches(when, found):
    """Whether facts about a game (see `facts`) meet a variant's condition."""
    for key, value in when.items():
        if key == "boot_summary_size":
            size = found.get("boot_summary_size")
            if not (size in value if isinstance(value, tuple) else size == value):
                return False
        elif key == "boot_has":
            if not all(t in found.get("boot_chunks", ()) for t in value):
                return False
        elif key == "boot_lacks":
            if any(t in found.get("boot_chunks", ()) for t in value):
                return False
        elif key == "boot_chunk_sizes":
            sizes = found.get("boot_chunk_sizes", {})
            if not all(sizes.get(t) == s for t, s in value.items()):
                return False
        else:
            return False
    return True


def _resolve(engine, found):
    """(records, puzzles) of an engine for the game `found` describes (None: the engine's own, without variants)."""
    records = dict(engine["records"])
    puzzles = dict(engine.get("puzzles", {}))
    for variant in engine.get("variants", ()):
        if found is not None and _matches(variant["when"], found):
            records.update(variant.get("records", {}))
            puzzles.update(variant.get("puzzles", {}))
    catalog = engine.get("puzzle_catalog")
    if catalog:
        named = set(records.values())
        puzzles = dict({name: dict(where) for name, where in catalog.items() if name in named}, **puzzles)
    return {str(k): v for k, v in sorted(records.items())}, puzzles


def tables(form, found=None):
    """(records, puzzles) as a package of form `form` carries them, or None for an engine whose records are not
    numbered (the games whose logic is in scripts) or that is not described here. For an engine with variants,
    `found` (the game's facts, see `facts`) picks the game's own."""
    for engine in ENGINES:
        if engine["form"] == form and engine.get("records"):
            return _resolve(engine, found)
    return None
