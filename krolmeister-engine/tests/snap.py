# Part of the Krolmeister Project (2019-2026).

"""Runs one of the command-line tools from a snapshot: the run's own copies of the build's tools and of the game
package it is given (see local_tools), so that a long run (a self-played drive, an explore, a replay) goes on with
the build it began with while the tools are rebuilt and packages refreshed meanwhile. The copies are removed when
the run ends, each by its full name.

    python tests/snap.py [--native] TOOL ARGUMENT...

TOOL is krolrun, krollua, krolassets, kroltouch or krolreplies; its arguments are given as they are, except that an argument naming a game
package (a file ending .krolpkg) is replaced by the run's copy of it. The tool runs in the folder snap.py is run in
(the tools look there for what they need, as core/third_party). Its exit code is snap.py's.
"""
import os
import subprocess
import sys

import local_tools


def main():
    local_tools.take_native_flag(sys.argv)
    if len(sys.argv) < 2 or sys.argv[1] not in local_tools.TOOLS:
        sys.exit(__doc__)
    tool, rest = sys.argv[1], sys.argv[2:]
    rest = [local_tools.package(a) if a.lower().endswith(".krolpkg") and os.path.isfile(a) else a for a in rest]
    command = local_tools.command(tool)
    print("snap: %s" % local_tools.describe(), file=sys.stderr, flush=True)
    try:
        code = subprocess.call(command + rest)
    except KeyboardInterrupt:
        code = 130
    sys.exit(code)


if __name__ == "__main__":
    main()
