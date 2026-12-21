"""Part of the Krolmeister Project (2019-2026).

Serves the browser shell from this computer to this computer only, for trying it (a page opened straight from
a file cannot start a worker or load the engine).

    python platforms/web/serve.py [PORT]                (8765 if not said)
    python platforms/web/serve.py --authoring [PORT]    (the authoring build the NEO editor opens instead:
                                                         build-dirs/web/dist-authoring, from build_clients.py
                                                         web-authoring)

Then open http://127.0.0.1:8765/ and choose a package. For trying without the file chooser, the folder of
packages beside the project is served too, read-only, under /packages/, and the page takes
?package=/packages/NAME.krolpkg. Nothing is reachable from another computer.
"""
import http.server
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DIST = os.path.normpath(os.path.join(HERE, "..", "..", "..", "..", "build-dirs", "web", "dist"))
DIST_AUTHORING = DIST + "-authoring"
PACKAGES = os.path.normpath(os.path.join(HERE, "..", "..", "..", "..", "packages"))


class Handler(http.server.SimpleHTTPRequestHandler):
    def translate_path(self, path):
        clean = path.split("?", 1)[0].split("#", 1)[0]
        if clean.startswith("/packages/"):
            name = os.path.basename(clean)
            return os.path.join(PACKAGES, name)
        return super().translate_path(path)

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, *args):
        pass


def main():
    authoring = "--authoring" in sys.argv
    rest = [a for a in sys.argv[1:] if a != "--authoring"]
    port = int(rest[0]) if rest else 8765
    folder = DIST_AUTHORING if authoring else DIST
    Handler.extensions_map = dict(Handler.extensions_map, **{".wasm": "application/wasm", ".js": "text/javascript"})
    server = http.server.ThreadingHTTPServer(("127.0.0.1", port), lambda *a, **k: Handler(*a, directory=folder, **k))
    print("Krolmeister's page%s is at http://127.0.0.1:%d/ (this computer only). Ctrl+C stops it."
          % (" (the authoring build)" if authoring else "", port))
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
