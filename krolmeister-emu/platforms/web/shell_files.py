"""Part of the Krolmeister Project (2019-2026).

The browser shell's own files (shell/: index.html, page.js, saves.js, worker.js) as a build puts them beside the
engine. The parts for the authoring build the NEO editor opens (KROL_AUTHORING) are marked in them, each between a
line holding "authoring:begin" and one holding "authoring:end"; a build for players leaves those lines out, the
authoring build keeps them (the marking lines left out of both).

    python shell_files.py OUT               (the files for players, into OUT)
    python shell_files.py --authoring OUT   (the files of the authoring build, into OUT)
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SHELL = os.path.join(HERE, "shell")
NAMES = ("index.html", "page.js", "saves.js", "worker.js")


def shell_text(name, authoring=False):
    """A shell file's text for players (the authoring parts left out) or for the authoring build."""
    with open(os.path.join(SHELL, name), encoding="utf-8") as f:
        lines = f.read().split("\n")
    out, inside = [], False
    for line in lines:
        if "authoring:begin" in line:
            if inside:
                raise SystemExit(name + ": an authoring part begun inside another")
            inside = True
            continue
        if "authoring:end" in line:
            if not inside:
                raise SystemExit(name + ": an authoring part ended that was not begun")
            inside = False
            continue
        if inside and not authoring:
            continue
        out.append(line)
    if inside:
        raise SystemExit(name + ": an authoring part not ended")
    return "\n".join(out)


def write_shell(out, authoring=False):
    os.makedirs(out, exist_ok=True)
    for name in NAMES:
        with open(os.path.join(out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(shell_text(name, authoring))


def main(argv):
    authoring = "--authoring" in argv
    rest = [a for a in argv if a != "--authoring"]
    if len(rest) != 1:
        print(__doc__)
        return 2
    write_shell(rest[0], authoring)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
