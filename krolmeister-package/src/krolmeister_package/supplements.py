# Part of the Krolmeister Project (2019-2026).

"""Supplement files (.krolsup): data the packager may add to a package when the installation cannot give it.

The one kind so far is reply logic. In games 1 to 11 part of each conversation (story-dependent replies and the
goodbye) is decided by the game program. When the installed program yields no reply logic (its code is scrambled by a
copy-protection wrapper), a supplement entry may hold the same decisions as a table: for each character, each line's
sound name, scene and tests, in order. The packager places that table in the manifest ("reply_table") and says that it
came from a supplement. See docs/spec/package-format.md.

A supplement file is JSON:

    {"format": "krolmeister-supplement", "version": 1, "entries": [ENTRY, ...]}

and an entry is

    {"kind": "reply-logic", "game": GAME ID, "match": {"program": NAME, "size": N, "sha256": HEX},
     "made_from": WORDS, "reply_logic": TABLE}

An entry is taken for a package only when its game is the installation's game and its program's size and SHA-256 are
those of the installation's game program, byte for byte.

Where supplements are looked for, in this order:
1. a file or folder chosen by the player (the --supplements option; the "Supplement file" choice of the window);
   when it has no entry for the game, that is said, and
2. every *.krolsup file in the packager's own folder (the folder its program is in; run from source, the
   krolmeister-package folder) and the folders below it.
"""

import hashlib
import json
import os
import sys

EXTENSION = ".krolsup"
FORMAT = "krolmeister-supplement"
FORMAT_VERSION = 1
_SEARCH_DEPTH = 3       # folder levels below the packager's own folder looked in
_LARGEST_FILE = 64 << 20


def own_folder():
    """The packager's own folder: the one its program is in, or, run from source, the krolmeister-package folder."""
    if getattr(sys, "frozen", False):
        return os.path.dirname(os.path.abspath(sys.executable))
    return os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def files_in(folder, depth=_SEARCH_DEPTH):
    """Every supplement file in `folder` and the folders below it (to `depth` levels), in a fixed order."""
    out = []
    try:
        names = sorted(os.listdir(folder), key=str.lower)
    except OSError:
        return out
    for name in names:
        path = os.path.join(folder, name)
        if os.path.isfile(path) and name.lower().endswith(EXTENSION):
            out.append(path)
    if depth > 0:
        for name in names:
            path = os.path.join(folder, name)
            if os.path.isdir(path) and not name.startswith("."):
                out.extend(files_in(path, depth - 1))
    return out


def read(path):
    """The entries of a supplement file. Raises ValueError if it is not one."""
    if os.path.getsize(path) > _LARGEST_FILE:
        raise ValueError("%s is too large to be a supplement file" % path)
    with open(path, "r", encoding="utf-8") as f:
        doc = json.load(f)
    if not isinstance(doc, dict) or doc.get("format") != FORMAT:
        raise ValueError("%s is not a supplement file" % path)
    if doc.get("version", 0) > FORMAT_VERSION:
        raise ValueError("%s is of a newer form than this packager reads" % path)
    return [e for e in doc.get("entries", []) if isinstance(e, dict)]


def fingerprint(name, data):
    return {"program": name, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()}


def _matches(entry, game_id, mark):
    match = entry.get("match") or {}
    return (entry.get("kind") == "reply-logic" and entry.get("game") == game_id
            and match.get("size") == mark["size"] and str(match.get("sha256", "")).lower() == mark["sha256"])


def _search(paths, game_id, mark, notes):
    for path in paths:
        try:
            entries = read(path)
        except (OSError, ValueError) as ex:
            notes.append("supplement %s could not be read: %s" % (path, ex))
            continue
        for entry in entries:
            if _matches(entry, game_id, mark):
                return path, entry
    return None


MISSING = ("this game's program gives no reply logic, and no supplement file has it: without one, the replies that "
           "depend on the story and the goodbyes will not work. Keep reply-logic.krolsup beside the packager, or "
           "choose it as the supplement file")


def replies_from_program(game):
    """Whether the game's replies and goodbyes are partly decided by its program: the earliest form (V01) and the main
    series up to game 11. The later games keep all of their reply logic in their data or scripts."""
    return game is not None and (game.canonical == "V01" or (game.number is not None and 1 <= game.number <= 11))


def needs_supplement(plan):
    """Whether the plan's game needs reply logic from a supplement and none was found."""
    return (replies_from_program(plan.game) and plan.exe is None and getattr(plan, "wrapped_exe", None) is not None
            and getattr(plan, "reply_table", None) is None)


def reply_table_for(plan, chosen=None):
    """The manifest's "reply_table" for a plan whose program yields no reply logic, or None; and notes in words.

    `chosen` is a supplement file or a folder of them that the player named, looked in first."""
    notes = []
    program = getattr(plan, "wrapped_exe", None)
    if plan.exe is not None or not replies_from_program(plan.game) or program is None:
        if chosen:
            notes.append("the supplement was not needed: %s" % (
                "the game program gives the reply logic itself" if plan.exe is not None else
                "the game was not recognized" if plan.game is None else
                "this game keeps its reply logic in its data" if not replies_from_program(plan.game) else
                "the installation has no game program"))
        return None, notes
    name, data = program
    mark = fingerprint(name, data)
    found = None
    if chosen:
        paths = files_in(chosen) if os.path.isdir(chosen) else [chosen]
        found = _search(paths, plan.game.id, mark, notes)
        if found is None:
            notes.append("%s has no supplement entry for this game's program (%s, SHA-256 %s); looking in the "
                         "packager's folder instead" % (chosen, name, mark["sha256"]))
    if found is None:
        found = _search(files_in(own_folder()), plan.game.id, mark, notes)
    if found is None:
        notes.append(MISSING)
        return None, notes
    path, entry = found
    table = {"from": "supplement",
             "supplement": {"file": os.path.basename(path), "made_from": entry.get("made_from", "")},
             "match": entry["match"]}
    table.update(entry["reply_logic"])
    notes.append("reply logic from the supplement %s" % path)
    return table, notes
