"""Part of the Krolmeister Project (2019-2026).

Makes a player for the project's web site from its build (build-in-container.sh with KROL_WEB_SITE=1), lighter to
load than the browser client, in one of two flavors:

- mono: the site's player (play/), the same engines as the browser client (the original games' packages and NEO
  games), every typeface the engine draws in fetched as the first game opens.
- neo: NEO alone, the page marked as the NEO player (the emulators' settings left out), only the typefaces NEO's
  interface draws in (Arimo, regular and bold) fetched. The NEO editor's Export page makes a game's own site from it.

In both:

- The page, its worker and the engine as in the browser client.
- No data file: the worker fetches the typefaces as the first game opens, with their licenses beside them.
- The engine's WebAssembly and the typefaces each beside a gzip copy (NAME.gz), which the worker fetches and unpacks
  where the browser can; the plain file otherwise.
- player-files.json, the list of its files, from which the NEO editor's Export page makes a game's own site. A mono
  player's list names the NEO player in its folder neo/ ("neo": "neo/"), made first, which the Export page takes
  instead; its own files are listed without it.

    python make_site_player.py BUILD OUT [--neo]    (BUILD: the CMake build folder holding krolweb.js and krolweb.wasm;
                                                     mono unless --neo)
"""
import gzip
import json
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SHELL = os.path.join(HERE, "shell")
sys.path.insert(0, HERE)
from shell_files import shell_text  # noqa: E402  (the shell's files for players: the authoring parts left out)
FONTS = os.path.normpath(os.path.join(HERE, "..", "..", "..", "krolmeister-engine", "core", "third_party", "fonts"))
FONTS_TABLE = os.path.normpath(os.path.join(HERE, "..", "..", "..", "krolmeister-engine", "core", "src", "game",
                                            "fonts.h"))
# The kinds of typeface NEO's interface draws its text in (the NEO runtime's R.text: regular or bold).
NEO_KINDS = ("arial", "arial-bold")
# The folder of a mono player that holds the NEO player.
NEO_FOLDER = "neo"
LICENSE_NAMES = ("OFL.txt", "LICENSE", "GUST-FONT-LICENSE.txt")


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def write(path, text):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def packed_copy(path):
    """A gzip copy of the file beside it (NAME.gz), the same bytes each time for the same file."""
    with open(path, "rb") as f:
        data = f.read()
    with open(path + ".gz", "wb") as f:
        f.write(gzip.compress(data, compresslevel=9, mtime=0))


def main(argv):
    neo = "--neo" in argv
    argv = [a for a in argv if a != "--neo"]
    if len(argv) != 2:
        print(__doc__)
        return 2
    build, out = argv
    os.makedirs(out, exist_ok=True)
    for name in ("krolweb.js", "krolweb.wasm"):
        shutil.copyfile(os.path.join(build, name), os.path.join(out, name))
    packed_copy(os.path.join(out, "krolweb.wasm"))

    # The typefaces (NEO: the kinds it draws in; mono: every one), by the table the engine uses, each with its
    # folder's license.
    table = dict(re.findall(r'\{"([a-z\-]+)", "([^"]+)", [0-9.]+\}', read(FONTS_TABLE)))
    faces = [table[kind] for kind in NEO_KINDS] if neo else sorted(set(table.values()))
    if not faces:
        raise SystemExit("no typefaces read from " + FONTS_TABLE)
    for face in faces:
        into = os.path.join(out, "fonts", os.path.dirname(face))
        os.makedirs(into, exist_ok=True)
        shutil.copyfile(os.path.join(FONTS, face), os.path.join(out, "fonts", face))
        packed_copy(os.path.join(out, "fonts", face))
        for license_name in LICENSE_NAMES:
            source = os.path.join(FONTS, os.path.dirname(face), license_name)
            if os.path.isfile(source):
                shutil.copyfile(source, os.path.join(into, license_name))

    # The page, with the version the build was given; a NEO player's marked as such.
    html = shell_text("index.html").replace("@KROL_VERSION@", os.environ.get("KROL_VERSION", "(not numbered)"))
    if '<html lang="en">' not in html:
        raise SystemExit("index.html has no <html lang=\"en\"> to mark")
    if neo:
        html = html.replace('<html lang="en">', '<html lang="en" class="neo">', 1)
    write(os.path.join(out, "index.html"), html)
    for name in ("page.js", "saves.js"):
        write(os.path.join(out, name), shell_text(name))
    fetch = {"wasm": "krolweb.wasm", "fonts": faces}
    worker = shell_text("worker.js")
    strict = '"use strict";\n'
    if strict not in worker:
        raise SystemExit("worker.js has no \"use strict\" line to put the list after")
    worker = worker.replace(strict, strict + "var KROL_FETCH = " + json.dumps(fetch) + ";\n", 1)
    write(os.path.join(out, "worker.js"), worker)

    # (The list of the player's files, for the NEO editor's Export page, which fetches them to make a game's own site.)
    # (A mono player's list leaves out its NEO player's folder, and names it when it is there.)
    listed = []
    for here, dirs, names in os.walk(out):
        if not neo and here == out:
            dirs[:] = [d for d in dirs if d != NEO_FOLDER]
        listed += [os.path.relpath(os.path.join(here, n), out).replace(os.sep, "/") for n in names
                   if n != "player-files.json"]
    files = {"krolmeister": "player-files", "flavor": "neo" if neo else "mono",
             "version": os.environ.get("KROL_VERSION", "")}
    if not neo and os.path.isfile(os.path.join(out, NEO_FOLDER, "player-files.json")):
        files["neo"] = NEO_FOLDER + "/"
    files["files"] = sorted(listed)
    write(os.path.join(out, "player-files.json"), json.dumps(files, indent=1) + "\n")
    total = sum(os.path.getsize(os.path.join(here, n)) for here, _, names in os.walk(out) for n in names)
    print("made the site's %s player in %s (%.1f MB with the gzip copies, any player within it included)"
          % ("NEO" if neo else "mono", out, total / 1e6))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
