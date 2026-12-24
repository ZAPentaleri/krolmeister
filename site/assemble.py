"""Part of the Krolmeister Project (2019-2026).

Assembles the project's web site into a folder, ready for GitHub Pages:

    /                 the front page (site/index.html, site/site.css), the repository's addresses filled in
    play/             the browser client for the site, which plays the original games' packages chosen from the
                      visitor's own computer and NEO games, with the NEO player for the editor's Export in play/neo/
                      (krolmeister-emu/tools/build_clients.py web-site, or build-in-container.sh with KROL_WEB_SITE=1)
    editor/           the NEO editor (krolmeister-neo/editor, its tests left out), its Play pointed at play/
    demos/            the NEO demos (krolmeister-neo/demos), each packed from its folder, and their icons
    LICENSE.txt, THIRD_PARTY_NOTICES.txt, licenses/   the license and the third-party parts' license texts

Then it checks what GitHub Pages allows (no file of 100 MB or more, the site under 1 GB) and that nothing of an
original game is in it: every package must be a NEO game, and no file may have the kind of a game's own data.
Nothing is deleted: files already in OUT are written over.

    python site/assemble.py --player FOLDER --out FOLDER [--repo OWNER/NAME]

The repository is the one named in site/site.json, unless --repo or the environment's GITHUB_REPOSITORY (set in
GitHub Actions) names it.
"""
import argparse
import html
import json
import os
import shutil
import sys
import zipfile

SITE = os.path.dirname(os.path.abspath(__file__))
REPO_FOLDER = os.path.dirname(SITE)
EDITOR = os.path.join(REPO_FOLDER, "krolmeister-neo", "editor")
DEMOS = os.path.join(REPO_FOLDER, "krolmeister-neo", "demos")
THIRD_PARTY = os.path.join(REPO_FOLDER, "krolmeister-engine", "core", "third_party")
sys.path.insert(0, os.path.join(REPO_FOLDER, "krolmeister-engine", "tools"))
import neo_pack  # noqa: E402

# The demos in the order the front page shows them.
DEMO_ORDER = ("larkmoor", "edelgrat", "northbound")
# The editor's parts the site leaves out.
EDITOR_LEFT_OUT = {"tests"}
# The third-party parts' license texts, as THIRD_PARTY_NOTICES.md lists them.
LICENSE_FILES = [
    ("Lua", "lua/COPYRIGHT"),
    ("Box2D", "box2d/License.txt"),
    ("FDLIBM", "fdlibm/README.txt"),
    ("stb", "stb/LICENSE"),
    ("OTS", "ots/LICENSE"),
    ("Arimo", "fonts/arimo/OFL.txt"),
    ("DejaVu", "fonts/dejavu/LICENSE"),
    ("TeX Gyre Cursor", "fonts/tex-gyre-cursor/GUST-FONT-LICENSE.txt"),
    ("Wine's Tahoma", "fonts/wine-tahoma/PROVENANCE.txt"),
    ("Wine's Tahoma: GNU LGPL 2.1", "fonts/wine-tahoma/COPYING.LIB"),
]
# GitHub Pages' limits: a file under 100 MB, the published site at most 1 GB.
FILE_LIMIT = 100 * 1000 * 1000
SITE_LIMIT = 1000 * 1000 * 1000
# Kinds of file that hold a game's own data or program, never published.
GAME_DATA_ENDINGS = (".cif", ".his", ".avf", ".bik", ".bk2", ".dat", ".exe", ".dll", ".krolsup", ".iso", ".cue", ".bin",
                     ".mdf", ".nrg")
PLAYER_FILES = ("index.html", "page.js", "saves.js", "worker.js", "krolweb.js", "krolweb.wasm")


def repository(given):
    if given:
        return given
    if os.environ.get("GITHUB_REPOSITORY"):
        return os.environ["GITHUB_REPOSITORY"]
    with open(os.path.join(SITE, "site.json"), encoding="utf-8") as f:
        return json.load(f)["repository"]


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def copy_tree(source, into, left_out=()):
    for here, dirs, names in os.walk(source):
        dirs[:] = sorted(d for d in dirs if d not in left_out and d != "__pycache__" and not d.startswith("."))
        for name in names:
            if name.startswith("."):
                continue
            full = os.path.join(here, name)
            target = os.path.join(into, os.path.relpath(full, source))
            os.makedirs(os.path.dirname(target), exist_ok=True)
            shutil.copyfile(full, target)


def front_page(out, repo):
    url = "https://github.com/" + repo
    page = read(os.path.join(SITE, "index.html"))
    page = page.replace("@RELEASES_URL@", url + "/releases/latest").replace("@REPO_URL@", url)
    write(os.path.join(out, "index.html"), page)
    shutil.copyfile(os.path.join(SITE, "site.css"), os.path.join(out, "site.css"))


def player(out, folder):
    missing = [n for n in PLAYER_FILES if not os.path.isfile(os.path.join(folder, n))]
    if missing:
        raise SystemExit("the player in %s lacks %s" % (folder, ", ".join(missing)))
    listed = os.path.join(folder, "player-files.json")
    if "var KROL_FETCH" not in read(os.path.join(folder, "worker.js")) or not os.path.isfile(listed) or \
            json.loads(read(listed)).get("neo") != "neo/":
        print("note: %s is not the site's player (with its NEO player in neo/): build it with build_clients.py "
              "web-site" % folder)
    copy_tree(folder, os.path.join(out, "play"))


def editor(out):
    into = os.path.join(out, "editor")
    copy_tree(EDITOR, into, EDITOR_LEFT_OUT)
    page = read(os.path.join(into, "index.html"))
    viewport = '<meta name="viewport" content="width=device-width, initial-scale=1">'
    if viewport not in page:
        raise SystemExit("the editor's index.html has no viewport line to put the player's address after")
    write(os.path.join(into, "index.html"),
          page.replace(viewport, viewport + '\n<meta name="krol-player" content="../play/">', 1))


def demos(out):
    into = os.path.join(out, "demos")
    os.makedirs(into, exist_ok=True)
    names = sorted(n for n in os.listdir(DEMOS) if os.path.isfile(os.path.join(DEMOS, n, "manifest.json")))
    for name in sorted(names, key=lambda n: (DEMO_ORDER.index(n) if n in DEMO_ORDER else len(DEMO_ORDER), n)):
        folder = os.path.join(DEMOS, name)
        if neo_pack.pack(folder, os.path.join(into, name + ".krolpkg")) != 0:
            raise SystemExit("the demo %s could not be packed" % name)
        icon = os.path.join(folder, "icon.png")
        if os.path.isfile(icon):
            shutil.copyfile(icon, os.path.join(into, name + ".png"))


def licenses(out):
    shutil.copyfile(os.path.join(REPO_FOLDER, "LICENSE"), os.path.join(out, "LICENSE.txt"))
    shutil.copyfile(os.path.join(REPO_FOLDER, "THIRD_PARTY_NOTICES.md"), os.path.join(out, "THIRD_PARTY_NOTICES.txt"))
    rows = []
    for name, path in LICENSE_FILES:
        target = os.path.join(out, "licenses", path)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        shutil.copyfile(os.path.join(THIRD_PARTY, path), target)
        rows.append('<li><a href="%s">%s</a></li>' % (html.escape(path), html.escape(name)))
    write(os.path.join(out, "licenses", "index.html"),
          "<!doctype html>\n<!-- Part of the Krolmeister Project (2019-2026). -->\n<html lang=\"en\">\n<head>\n"
          "<meta charset=\"utf-8\">\n<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
          "<title>Krolmeister: licenses</title>\n<link rel=\"stylesheet\" href=\"../site.css\">\n</head>\n<body>\n<main>\n"
          "<h1>Licenses</h1>\n<p>Krolmeister is under the <a href=\"../LICENSE.txt\">MIT license</a>. The parts made by "
          "others that it includes, each under its own terms (see the <a href=\"../THIRD_PARTY_NOTICES.txt\">third-party "
          "notices</a>):</p>\n<ul>\n" + "\n".join(rows) + "\n</ul>\n<p><a href=\"../\">Back to the front page</a></p>\n"
          "</main>\n</body>\n</html>\n")


def check(out):
    """The troubles that keep the site from being published (empty when there are none), and its size."""
    troubles = []
    total = 0
    for here, _, names in os.walk(out):
        for name in names:
            full = os.path.join(here, name)
            rel = os.path.relpath(full, out).replace(os.sep, "/")
            size = os.path.getsize(full)
            total += size
            if size >= FILE_LIMIT:
                troubles.append("%s is %.1f MB: GitHub Pages takes no file of 100 MB or more" % (rel, size / 1e6))
            if name.lower().endswith(GAME_DATA_ENDINGS):
                troubles.append("%s has the kind of a game's own data or program" % rel)
            if name.lower().endswith(".krolpkg"):
                try:
                    with zipfile.ZipFile(full) as z:
                        manifest = json.loads(z.read("manifest.json"))
                    if manifest.get("format") != "krolmeister-neo":
                        troubles.append("%s is not a NEO game's package" % rel)
                except (KeyError, ValueError, zipfile.BadZipFile):
                    troubles.append("%s is not a NEO game's package" % rel)
    if total > SITE_LIMIT:
        troubles.append("the site is %.1f MB: GitHub Pages publishes at most 1 GB" % (total / 1e6))
    return troubles, total


def size_of(folder):
    return sum(os.path.getsize(os.path.join(h, n)) for h, _, names in os.walk(folder) for n in names)


def main(argv):
    parser = argparse.ArgumentParser(description="Assembles the project's web site.")
    parser.add_argument("--player", required=True, help="the site's browser client (build-dirs/web/dist-site)")
    parser.add_argument("--out", required=True, help="the folder to assemble the site in")
    parser.add_argument("--repo", help="the repository, OWNER/NAME (else GITHUB_REPOSITORY, else site/site.json)")
    args = parser.parse_args(argv)
    out = os.path.abspath(args.out)
    os.makedirs(out, exist_ok=True)
    repo = repository(args.repo)
    front_page(out, repo)
    player(out, os.path.abspath(args.player))
    editor(out)
    demos(out)
    licenses(out)
    # (No Jekyll on GitHub Pages: the files are published as they are.)
    write(os.path.join(out, ".nojekyll"), "")
    troubles, total = check(out)
    for part in ("play", "editor", "demos", "licenses"):
        print("  %-9s %6.2f MB" % (part + "/", size_of(os.path.join(out, part)) / 1e6))
    print("assembled the site for %s in %s: %.2f MB" % (repo, out, total / 1e6))
    for trouble in troubles:
        print("NOT PUBLISHABLE: " + trouble)
    return 1 if troubles else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
