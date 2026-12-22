"""Part of the Krolmeister Project (2019-2026).

Makes the browser client as one file, dist/krolmeister.html, that opens by itself in a browser, from a disk or
anywhere else, with no server: the page, its worker, the engine (built with its WebAssembly inside, as
krolweb_single.js) and the stand-in typefaces with their licenses, all inside. The player still chooses their
own game package on the page; nothing of any game is in the file.

    python make_single.py [DIST]     (after the build; the build script runs it with its output folder; DIST is
                                      build-dirs/web/dist at the top of the workspace if not given)
"""
import base64
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DIST = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "..", "..", "build-dirs", "web", "dist")
SHELL = os.path.join(HERE, "shell")
sys.path.insert(0, HERE)
from shell_files import shell_text  # noqa: E402  (the shell's files for players: the authoring parts left out)
FONTS = os.path.normpath(os.path.join(HERE, "..", "..", "..", "krolmeister-engine", "core", "third_party", "fonts"))
FONTS_TABLE = os.path.normpath(os.path.join(HERE, "..", "..", "..", "krolmeister-engine", "core", "src", "game",
                                            "fonts.h"))
LICENSES = [("DejaVu fonts", "dejavu/LICENSE"), ("Arimo", "arimo/OFL.txt"), ("TeX Gyre Cursor", "tex-gyre-cursor/GUST-FONT-LICENSE.txt"),
            ("Wine's Tahoma", "wine-tahoma/PROVENANCE.txt"), ("Wine's Tahoma: GNU LGPL 2.1", "wine-tahoma/COPYING.LIB")]


def read(path, mode="r"):
    with open(path, mode, **({} if "b" in mode else {"encoding": "utf-8"})) as f:
        return f.read()


def safe_inside_script(text, what):
    # Text put inside a <script> element must not hold the element's own closing tag.
    if re.search(r"</script", text, re.I):
        raise SystemExit("%s holds a closing script tag and cannot be put inside the page" % what)
    return text


def main():
    engine = read(os.path.join(DIST, "krolweb_single.js"))
    worker = shell_text("worker.js")
    page = shell_text("page.js")
    saves = shell_text("saves.js")
    html = shell_text("index.html").replace("@KROL_VERSION@", os.environ.get("KROL_VERSION", "(not numbered)"))
    # The typefaces the engine asks for, by the table it uses.
    files = re.findall(r'\{"[a-z\-]+", "([^"]+)", [0-9.]+\}', read(FONTS_TABLE))
    if not files:
        raise SystemExit("no typefaces found in " + FONTS_TABLE)
    fonts = ",\n".join('"%s": "%s"' % (f, base64.b64encode(read(os.path.join(FONTS, f), "rb")).decode("ascii")) for f in files)
    # The worker as it is, with the engine where it would have been fetched and the typefaces before it.
    marker = 'importScripts("krolweb.js");'
    if marker not in worker:
        raise SystemExit("worker.js does not fetch the engine as expected")
    worker_source = "var KROL_FONTS = {\n" + fonts + "\n};\n" + worker.replace(marker, engine)
    licenses = "\n\n".join("==== %s ====\n%s" % (name, read(os.path.join(FONTS, path))) for name, path in LICENSES)
    licenses = licenses.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
    inside = (
        '<script type="text/plain" id="krol-worker">' + safe_inside_script(worker_source, "the worker") + "</script>\n"
        "<script>\n"
        "window.KROL_WORKER_URL = URL.createObjectURL(new Blob([document.getElementById('krol-worker').textContent], "
        "{ type: 'text/javascript' }));\n"
        "</script>\n"
        "<script>\n" + safe_inside_script(saves, "saves.js") + "\n</script>\n"
        "<script>\n" + safe_inside_script(page, "page.js") + "\n</script>\n"
    )
    loads = '<script src="saves.js"></script>\n<script src="page.js"></script>'
    if loads not in html:
        raise SystemExit("index.html does not load saves.js and page.js as expected")
    html = html.replace(loads, inside)
    notice = ('<details id="licenses" style="margin-top:2em;color:var(--muted)"><summary>Typefaces and their licenses</summary>'
              "<p>The open typefaces DejaVu Sans, Arimo, TeX Gyre Cursor and Wine's Tahoma are inside this page, standing in for the "
              "Windows typefaces the games name. Their licenses:</p><pre style=\"white-space:pre-wrap\">" + licenses +
              "</pre></details>\n")
    if '<p id="why"></p>' not in html:
        raise SystemExit("index.html has no place for the licenses")
    html = html.replace('<p id="why"></p>', '<p id="why"></p>\n  ' + notice)
    out = os.path.join(DIST, "krolmeister.html")
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write(html)
    print("made %s (%.1f MB)" % (out, os.path.getsize(out) / 1e6))


if __name__ == "__main__":
    sys.exit(main())
