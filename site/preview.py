"""Part of the Krolmeister Project (2019-2026).

Assembles the web site (site/assemble.py) into the working data's temp folder and serves it from this computer to
this computer only, to look at before it is published.

    python site/preview.py [PORT]        (8770 if not said)

The player is the site's own build (build-dirs/web/dist-site, made by krolmeister-emu/tools/build_clients.py
web-site); KROL_SITE_PLAYER names another folder. The site goes to KrolmeisterData/temp/site-preview (KROL_DATA,
when set, names another data folder). Then open http://127.0.0.1:8770/. Nothing is reachable from another computer.
"""
import functools
import http.server
import os
import subprocess
import sys

SITE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(SITE), "krolmeister-engine", "tools"))
import workspace  # noqa: E402


class Handler(http.server.SimpleHTTPRequestHandler):
    # (Served as GitHub Pages serves them: the gzip copies as files of their own, not unpacked by the browser.)
    extensions_map = dict(http.server.SimpleHTTPRequestHandler.extensions_map,
                          **{".wasm": "application/wasm", ".js": "text/javascript", ".gz": "application/gzip",
                             ".krolpkg": "application/octet-stream", ".ttf": "font/ttf"})

    def guess_type(self, path):
        for ending, kind in self.extensions_map.items():
            if ending and path.lower().endswith(ending):
                return kind
        return super().guess_type(path)

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, *args):
        pass


def main(argv):
    port = int(argv[0]) if argv else 8770
    player = os.environ.get("KROL_SITE_PLAYER") or os.path.join(workspace.BUILD_DIRS, "web", "dist-site")
    if not os.path.isdir(player):
        print("The site's player is not built (%s): build it with krolmeister-emu/tools/build_clients.py web-site, "
              "or name a player's folder in KROL_SITE_PLAYER." % player)
        return 2
    out = os.path.join(workspace.DATA, "temp", "site-preview")
    done = subprocess.run([sys.executable, os.path.join(SITE, "assemble.py"), "--player", player, "--out", out])
    if done.returncode not in (0, 1):
        return done.returncode
    server = http.server.ThreadingHTTPServer(("127.0.0.1", port), functools.partial(Handler, directory=out))
    print("The site is at http://127.0.0.1:%d/ (this computer only). Ctrl+C stops it." % port, flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
