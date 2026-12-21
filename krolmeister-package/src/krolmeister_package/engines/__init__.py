# Part of the Krolmeister Project (2019-2026).

"""The form of a game's data, the engine that runs it, and what its record types mean (DD-013).

The original games numbered the kinds of action record differently from
game to game. The Krolmeister engines do not know those numbers: each package
tells its engine, for every record type number, the name of the mechanic that
runs it. This module supplies that table, and the engine's name: "sikes" for
the games of chunk scripts, "christensen" for the games whose logic is in
scripts.

Nothing here is keyed by a game's title. An installation's form is decided
from its data: the archive format, and the shape of its boot file. A form is
named for what sets its data apart ("map_screen", "phone_camera", "flat_archive",
"arx_scripts", ...), and a game of that form found later would be recognized the
same way.

The games whose logic is in Lua scripts keep their archives in a later format
and have no boot file of chunks. Their forms are told apart by which of the
original's own compiled scripts the main archive holds. They have no record
numbers, so their record tables are empty.

Mechanic names: a plain name is a mechanic with a single form. "name:form"
selects one layout or feature set of a mechanic that has several. "name/form"
is a fundamentally different layout, named for the data form of the first games
known to use it (as "telephone/standalone-camera"). Names for
mechanics the engine has not built yet are included so that packages do not
need remaking as they are added.

Each form also lists which mechanics are puzzles and, where known, where in
the record the outcomes sit: the scene and flag for "solved" and for "left
unsolved". The app uses this to let a player skip a puzzle it cannot run yet.
An outcome is the original's 25-byte scene-change-with-flag.
"""

from .chunk_engines import *  # noqa: F401,F403
from .scripted_engines import *  # noqa: F401,F403
from .form_lookups import *  # noqa: F401,F403
from .boot import *  # noqa: F401,F403
