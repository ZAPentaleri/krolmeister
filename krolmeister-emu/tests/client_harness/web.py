# Part of the Krolmeister Project (2019-2026).
"""The browser client: the built page served from this computer to this computer only, opened in Edge or Chrome
without a window (headless) and driven over the browser's remote debugging port. The pointer and keys are the
browser's own input events, so the page's handlers see them as a player's; its console is the client's log."""
import base64
import functools
import http.server
import json
import os
import subprocess
import threading
import time
import urllib.parse
import urllib.request

from . import cdp, common
from .common import StepFailed

BROWSERS = [
    r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
    r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
    r"C:\Program Files\Google\Chrome\Application\chrome.exe",
    os.path.expandvars(r"%LOCALAPPDATA%\Google\Chrome\Application\chrome.exe"),
]
VIEW = (1400, 900)   # the browser's page: the game fitted to it, room beside it for the pointer to leave to
# (Run in the page before its own script: the game's web links are written to the console and opened nowhere.)
LINK_CATCHER = """
window.open = function (url) { console.log("harness: link " + url); return null; };
"""
SHOT_SCRIPT = """
(() => {
  const c = document.getElementById("screen");
  const d = c.getContext("2d").getImageData(0, 0, c.width, c.height).data;
  let s = "";
  for (let i = 0; i < d.length; i += 0x8000) s += String.fromCharCode.apply(null, d.subarray(i, i + 0x8000));
  return [c.width, c.height, btoa(s)];
})()
"""


class _Server(http.server.ThreadingHTTPServer):
    daemon_threads = True


class _Handler(http.server.SimpleHTTPRequestHandler):
    package = None

    def translate_path(self, path):
        clean = urllib.parse.unquote(path.split("?", 1)[0].split("#", 1)[0])
        if clean.startswith("/packages/"):
            return self.package
        return super().translate_path(path)

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, *args):
        pass


_Handler.extensions_map = dict(_Handler.extensions_map, **{".wasm": "application/wasm", ".js": "text/javascript"})


class WebDriver(common.Driver):
    name = "web"

    def start(self, build, package):
        handler = type("Handler", (_Handler,), {"package": package})
        self.server = _Server(("127.0.0.1", 0), functools.partial(handler, directory=build))
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        port = self.server.server_address[1]
        browser = self.options.browser or next((b for b in BROWSERS if os.path.isfile(b)), None)
        if not browser:
            raise StepFailed("no Edge or Chrome found; give --browser")
        # (One profile kept for the harness, apart from the user's own; each run's page has a new port, so a new
        # origin: nothing the page stored before is seen again.)
        self.profile = os.path.join(common.HARNESS_TEMP, "browser-profile")
        os.makedirs(self.profile, exist_ok=True)
        port_file = os.path.join(self.profile, "DevToolsActivePort")
        launched = time.time()
        args = [browser, "--remote-debugging-port=0", "--user-data-dir=" + self.profile, "--no-first-run",
                "--no-default-browser-check", "--disable-extensions", "--disable-sync", "--mute-audio" if self.options.quiet else "",
                "--autoplay-policy=no-user-gesture-required", "--window-size=%d,%d" % VIEW, "about:blank"]
        if not self.options.show:
            args.insert(1, "--headless=new")
        self.process = subprocess.Popen([a for a in args if a], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        debug_port = None
        end = time.monotonic() + 30
        while time.monotonic() < end and not debug_port:
            try:
                if os.path.getmtime(port_file) >= launched - 1:
                    debug_port = int(open(port_file).read().split()[0])
            except (OSError, ValueError, IndexError):
                pass
            time.sleep(0.2)
        if not debug_port:
            raise StepFailed("the browser opened no debugging port in 30 s (another harness browser running?)")
        targets = json.load(urllib.request.urlopen("http://127.0.0.1:%d/json/list" % debug_port, timeout=10))
        page = next(t for t in targets if t.get("type") == "page")
        self.cdp = cdp.Connection(page["webSocketDebuggerUrl"])
        self.log_lines = []
        self.lock = threading.Lock()
        self.cdp.listeners.append(self._event)
        for method in ("Runtime.enable", "Page.enable", "Log.enable"):
            self.cdp.send(method)
        self.cdp.send("Page.addScriptToEvaluateOnNewDocument", {"source": LINK_CATCHER})
        self.cdp.send("Target.setAutoAttach", {"autoAttach": True, "waitForDebuggerOnStart": False, "flatten": True})
        # (--set KEY=VALUE: the page's hidden setting "krol.hidden.KEY", kept in its storage before its own script.)
        for pair in self.options.set or []:
            k, _, v = pair.partition("=")
            self.cdp.send("Page.addScriptToEvaluateOnNewDocument",
                          {"source": "try { localStorage.setItem(%s, %s); } catch (e) {}" % (json.dumps("krol.hidden." + k.strip()), json.dumps(v.strip()))})
        self.cdp.send("Emulation.setFocusEmulationEnabled", {"enabled": True})
        self.cdp.send("Emulation.setDeviceMetricsOverride", {"width": VIEW[0], "height": VIEW[1], "deviceScaleFactor": 1, "mobile": False})
        url = "http://127.0.0.1:%d/index.html?package=/packages/%s" % (port, urllib.parse.quote(os.path.basename(package)))
        self.cdp.send("Page.navigate", {"url": url})
        end = time.monotonic() + 300   # (the package is fetched whole into the page first)
        while time.monotonic() < end:
            state = self.cdp.evaluate("[typeof playing !== 'undefined' && playing, document.getElementById('why').textContent]")
            if state and state[0]:
                break
            if state and state[1] and not state[1].startswith("Fetching"):
                raise StepFailed("the page did not open the game: " + state[1])
            time.sleep(0.25)
        else:
            raise StepFailed("the game was not open in 300 s")
        self.cdp.evaluate("document.body.focus()")
        self.modifiers = 0
        self.down = {"left": False, "right": False}
        time.sleep(0.3)
        self._measure()
        if self.options.size and tuple(self.options.size) != self.game_size:
            print("  note: the script's size %s, the game's canvas %s" % (self.options.size, self.game_size))
        self.shot_size = self.game_size
        self.last = (self.game_size[0] // 2, self.game_size[1] // 2)

    def _measure(self):
        r = self.cdp.evaluate("(() => { const c = document.getElementById('screen'); const b = c.getBoundingClientRect();"
                              " return [c.width, c.height, b.left, b.top, b.width, b.height]; })()")
        self.game_size = (r[0], r[1])
        self.box = r[2:]

    def _event(self, m):
        method, p = m.get("method"), m.get("params", {})
        line = None
        if method == "Target.attachedToTarget":
            # (The page's worker, where the game runs: its console and its errors with their places are the log's too.)
            session = p.get("sessionId")

            def enable():
                try:
                    self.cdp.send("Runtime.enable", session=session)
                    self.cdp.send("Runtime.runIfWaitingForDebugger", session=session)
                except cdp.CdpError as e:
                    with self.lock:
                        self.log_lines.append("harness: the worker's errors not followed: %s" % e)
            threading.Thread(target=enable, daemon=True).start()
        elif method == "Runtime.consoleAPICalled":
            line = " ".join(str(a.get("value", a.get("description", ""))) for a in p.get("args", []))
        elif method == "Runtime.exceptionThrown":
            d = p.get("exceptionDetails", {})
            line = "%s error: %s %s" % ("worker" if m.get("sessionId") else "page", d.get("text", ""),
                                        d.get("exception", {}).get("description", ""))
        elif method == "Log.entryAdded":
            e = p.get("entry", {})
            line = "browser %s: %s" % (e.get("level"), e.get("text"))
            if e.get("level") == "error" and e.get("url"):
                line += " (%s:%s)" % (e.get("url").rsplit("/", 1)[-1], e.get("lineNumber"))
                for f in (e.get("stackTrace") or {}).get("callFrames", [])[:6]:
                    line += " <- %s %s:%s" % (f.get("functionName") or "?", f.get("url", "").rsplit("/", 1)[-1], f.get("lineNumber"))
        if line is not None:
            with self.lock:
                self.log_lines.extend(line.split("\n"))

    def read_log(self):
        with self.lock:
            lines, self.log_lines = self.log_lines, []
        return lines

    def _at(self, x, y):
        self._measure()
        left, top, w, h = self.box
        gw, gh = self.game_size
        return left + (x + 0.5) * w / gw, top + (y + 0.5) * h / gh

    def _buttons(self):
        return (1 if self.down["left"] else 0) | (2 if self.down["right"] else 0)

    def _mouse(self, kind, px, py, **extra):
        params = dict(type=kind, x=px, y=py, modifiers=self.modifiers, buttons=self._buttons(), **extra)
        self.cdp.send("Input.dispatchMouseEvent", params)

    def move(self, x, y):
        self.last = (x, y)
        self._mouse("mouseMoved", *self._at(x, y))

    def button(self, x, y, right, down):
        which = "right" if right else "left"
        self.last = (x, y)
        px, py = self._at(x, y)
        self.down[which] = down
        self._mouse("mousePressed" if down else "mouseReleased", px, py, button=which, clickCount=1)

    def leave(self):
        self._measure()
        left, top, w, h = self.box
        # (A point of the page beside the canvas: the pointer leaves the game's picture.)
        if left + w + 20 < VIEW[0]:
            px, py = left + w + 20, top + h / 2
        elif top + h + 20 < VIEW[1]:
            px, py = left + w / 2, top + h + 20
        else:
            raise StepFailed("the canvas fills the page: no place beside it to leave to")
        self._mouse("mouseMoved", px, py)

    def wheel(self, notches):
        px, py = self._at(*self.last)
        # (The page takes 100 of the browser's pixels as a notch.)
        self._mouse("mouseWheel", px, py, deltaX=0, deltaY=-100 * notches)

    def _key_event(self, key, kind, repeat=False, text=None):
        name = key.key.upper() if self.modifiers & 8 and len(key.key) == 1 and key.key.isalpha() else key.key
        # (Tab with Ctrl held is the browser's own tab switching and never reaches the page: it is sent with no
        # modifier marked. The page tells the game only the key's number, and the game knows Ctrl and Shift held from
        # their own keys going down, so the game sees what a player's keys give it.)
        modifiers = 0 if key.name == "tab" else self.modifiers
        params = {"type": kind, "windowsVirtualKeyCode": key.vk, "nativeVirtualKeyCode": key.vk, "key": name,
                  "code": key.code, "modifiers": modifiers, "autoRepeat": repeat}
        if text:
            params["text"] = params["unmodifiedText"] = text
        self.cdp.send("Input.dispatchKeyEvent", params)

    _MOD_BITS = {"alt": 1, "ctrl": 2, "shift": 8}

    def key(self, key, down, hold_ms=0):
        if key.name in self._MOD_BITS:
            if down:
                self.modifiers |= self._MOD_BITS[key.name]
            else:
                self.modifiers &= ~self._MOD_BITS[key.name]
        typed = key.character if (down and not self.modifiers & 3) else ""
        if typed and self.modifiers & 8 and key.key.isalpha():
            typed = typed.upper()
        self._key_event(key, ("keyDown" if typed else "rawKeyDown") if down else "keyUp", text=typed or None)

    def repeat(self, key):
        typed = key.character if not self.modifiers & 3 else ""
        self._key_event(key, "keyDown" if typed else "rawKeyDown", repeat=True, text=typed or None)

    def text(self, text):
        for c in text:
            found = common.key_for_character(c)
            if not found:
                raise StepFailed("no key types %r" % c)
            k, shifted = found
            shift = common.Key("shift")
            if shifted:
                self.key(shift, True)
            self.key(k, True)
            self.key(k, False)
            if shifted:
                self.key(shift, False)
            time.sleep(0.04)

    def shot(self, path):
        w, h, data = self.cdp.evaluate(SHOT_SCRIPT)
        with open(path, "wb") as f:
            f.write(common.png_from_pixels(w, h, base64.b64decode(data), "RGBA"))
        self.shot_size = (w, h)

    def screen(self, path):
        data = self.cdp.send("Page.captureScreenshot", {"format": "png"})["data"]
        with open(path, "wb") as f:
            f.write(base64.b64decode(data))

    def activate(self, on):
        # (Headless, the page has the focus only as the browser pretends it: the pretense is taken away, and the
        # window told of the loss, as the page hears of a player's going to another window.)
        self.cdp.send("Emulation.setFocusEmulationEnabled", {"enabled": bool(on)})
        self.cdp.evaluate("window.dispatchEvent(new FocusEvent('%s'))" % ("focus" if on else "blur"))

    def link_seen(self, text, lines):
        return any("harness: link" in ln and text in ln for ln in lines)

    def close(self):
        conn = getattr(self, "cdp", None)
        if conn:
            try:
                conn.send("Browser.close", timeout=10)
            except cdp.CdpError:
                pass
            conn.close()
        process = getattr(self, "process", None)
        if process:
            try:
                process.wait(15)
            except Exception:  # noqa: BLE001
                process.kill()
        server = getattr(self, "server", None)
        if server:
            server.shutdown()
            server.server_close()
