# Part of the Krolmeister Project (2019-2026).

"""Turns the emulator on its side (so that its window shows a game the right way up) or upright again.

    python emulator_turn.py side|upright

For runs on the emulator's screen that someone watches. It always goes to the same side.
"""

import sys

from watch_run import turn

if __name__ == "__main__":
    if len(sys.argv) != 2 or sys.argv[1] not in ("side", "upright"):
        sys.exit(__doc__)
    sys.exit(0 if turn(sys.argv[1] == "side") else 1)
