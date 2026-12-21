# Part of the Krolmeister Project (2019-2026).
"""What the three drivers share: where things are, the builds and packages, keys by name, PNG pictures."""
import glob
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
EMU = os.path.dirname(os.path.dirname(HERE))          # krolmeister-emu
ENGINE = os.path.join(os.path.dirname(EMU), "krolmeister-engine")
PROJECT = os.path.dirname(os.path.dirname(EMU))
sys.path.insert(0, os.path.join(ENGINE, "tools"))
sys.path.insert(0, os.path.join(os.path.dirname(EMU), "krolmeister-extract", "src"))
import workspace  # noqa: E402  (DATA: the data folder; BUILDS: the clients' builds)
from krolmeister_extract import png  # noqa: E402

DATA = workspace.DATA
HARNESS_TEMP = os.path.join(DATA, "temp", "harness")
PACKAGES = workspace.PACKAGES
# (A folder of step scripts found by name, when one is configured: workspace.py, harness_scripts.)
SCRIPTS = workspace.HARNESS_SCRIPTS
BUILDS = workspace.BUILDS
ANNOUNCE = os.path.join(EMU, "tests", "announce.py")


class StepFailed(Exception):
    """A step that could not be carried out, or an expect that did not hold."""


# ── builds ──
_PATTERNS = {
    "windows": ("windows", "Krolmeister-*-windows.exe"),
    "web": ("web", "Krolmeister-*-web"),
    "android": ("android", "Krolmeister-*-android-debug.apk"),
}


def _version_key(path):
    m = re.search(r"Krolmeister-(\d+)\.(\d+)\.(\d+)-", os.path.basename(path))
    return tuple(int(x) for x in m.groups()) if m else (-1,)


def find_build(client, given=None):
    """The build to run: a path given, a version given ("0.11.65"), or the newest in builds/ at the top of the workspace."""
    if given and os.path.exists(given):
        return os.path.abspath(given)
    folder, pattern = _PATTERNS[client]
    found = [p for p in glob.glob(os.path.join(BUILDS, folder, pattern)) if " (" not in os.path.basename(p)]
    if client == "web":
        found = [p for p in found if os.path.isdir(p)]
    if given:
        found = [p for p in found if "-%s-" % given in os.path.basename(p)]
    if not found:
        raise SystemExit("no %s build%s in %s" % (client, " " + given if given else "", os.path.join(BUILDS, folder)))
    return max(found, key=_version_key)


def build_version(path):
    m = re.search(r"Krolmeister-(\d+\.\d+\.\d+)-", os.path.basename(path))
    return m.group(1) if m else "?"


def find_package(given):
    """A package by path, or by its leading name ("nd18" is the newest packages/nd18-*.krolpkg, copies like
    "name (1)" left out)."""
    if os.path.isfile(given):
        return os.path.abspath(given)
    found = [p for p in glob.glob(os.path.join(PACKAGES, given + "*.krolpkg")) if " (" not in os.path.basename(p)]
    if not found:
        raise SystemExit("no package %s in %s" % (given, PACKAGES))
    return max(found, key=os.path.getmtime)


def announce(kind, text):
    """krolmeister-emu/tests/announce.py, for a run on the screen."""
    try:
        subprocess.run([sys.executable, ANNOUNCE, kind, text], capture_output=True, timeout=90)
    except (OSError, subprocess.TimeoutExpired):
        print("(announce.py could not be run)")


# ── keys by name ──
# name: (Windows virtual-key code, browser key, browser code, Android key code name)
_KEYS = {
    "left": (37, "ArrowLeft", "ArrowLeft", "KEYCODE_DPAD_LEFT"),
    "up": (38, "ArrowUp", "ArrowUp", "KEYCODE_DPAD_UP"),
    "right": (39, "ArrowRight", "ArrowRight", "KEYCODE_DPAD_RIGHT"),
    "down": (40, "ArrowDown", "ArrowDown", "KEYCODE_DPAD_DOWN"),
    "enter": (13, "Enter", "Enter", "KEYCODE_ENTER"),
    "escape": (27, "Escape", "Escape", "KEYCODE_ESCAPE"),
    "tab": (9, "Tab", "Tab", "KEYCODE_TAB"),
    "space": (32, " ", "Space", "KEYCODE_SPACE"),
    "backspace": (8, "Backspace", "Backspace", "KEYCODE_DEL"),
    "delete": (46, "Delete", "Delete", "KEYCODE_FORWARD_DEL"),
    "shift": (16, "Shift", "ShiftLeft", "KEYCODE_SHIFT_LEFT"),
    "ctrl": (17, "Control", "ControlLeft", "KEYCODE_CTRL_LEFT"),
    "alt": (18, "Alt", "AltLeft", "KEYCODE_ALT_LEFT"),
    "pageup": (33, "PageUp", "PageUp", "KEYCODE_PAGE_UP"),
    "pagedown": (34, "PageDown", "PageDown", "KEYCODE_PAGE_DOWN"),
    "end": (35, "End", "End", "KEYCODE_MOVE_END"),
    "home": (36, "Home", "Home", "KEYCODE_MOVE_HOME"),
    "period": (190, ".", "Period", "KEYCODE_PERIOD"),
    "comma": (188, ",", "Comma", "KEYCODE_COMMA"),
    "minus": (189, "-", "Minus", "KEYCODE_MINUS"),
}
for _n in range(1, 13):
    _KEYS["f%d" % _n] = (111 + _n, "F%d" % _n, "F%d" % _n, "KEYCODE_F%d" % _n)
for _c in "ABCDEFGHIJKLMNOPQRSTUVWXYZ":
    _KEYS[_c.lower()] = (ord(_c), _c.lower(), "Key" + _c, "KEYCODE_" + _c)
for _c in "0123456789":
    _KEYS[_c] = (ord(_c), _c, "Digit" + _c, "KEYCODE_" + _c)
MODIFIERS = {"shift", "ctrl", "alt"}


class Key:
    def __init__(self, name):
        name = name.lower()
        if name not in _KEYS:
            raise ValueError("unknown key %r (names: %s)" % (name, ", ".join(sorted(_KEYS))))
        self.name = name
        self.vk, self.key, self.code, self.android = _KEYS[name]

    @property
    def character(self):
        """The character the key types with no modifier held, or "" for none."""
        return self.key if len(self.key) == 1 else ("\r" if self.name == "enter" else "")


def key_for_character(c):
    """(Key, shifted) for a typed character, or None where no key of the table types it."""
    if c.isalpha() and c.isascii():
        return Key(c.lower()), c.isupper()
    if c.isdigit():
        return Key(c), False
    if c == " ":
        return Key("space"), False
    for name in ("period", "comma", "minus"):
        if c == _KEYS[name][1]:
            return Key(name), False
    return None


# ── PNG pictures ──
def png_from_pixels(width, height, data, order="RGBA", box=None):
    """A PNG of raw 8-bit points, four bytes each in the order given ("RGBA" or "BGRA", rows from the top), cut to
    box (left, top, right, bottom) if given."""
    left, top, right, bottom = box or (0, 0, width, height)
    left, top, right, bottom = max(0, left), max(0, top), min(width, right), min(height, bottom)
    r, b = (0, 2) if order == "RGBA" else (2, 0)
    rows = []
    for y in range(top, bottom):
        line = data[(y * width + left) * 4:(y * width + right) * 4]
        rgb = bytearray((right - left) * 3)
        rgb[0::3], rgb[1::3], rgb[2::3] = line[r::4], line[1::4], line[b::4]
        rows.append(rgb)
    return png.encode_rows(right - left, bottom - top, rows)


def png_decode(data):
    """(width, height, rows of RGB bytes) from an 8-bit gray, RGB, gray+alpha or RGBA PNG without interlace."""
    width, height, channels, rows = png.decode(data)
    return width, height, png.rgb_rows(width, channels, rows)


def png_crop(data, left, top, right, bottom):
    width, height, rows = png_decode(data)
    left, top = max(0, left), max(0, top)
    right, bottom = min(width, right), min(height, bottom)
    return png.encode_rows(right - left, bottom - top, [r[left * 3:right * 3] for r in rows[top:bottom]])


def compare_pictures(path_a, path_b, box=None):
    """The share of points (0.0 to 1.0) that differ between two pictures, within box (left, top, right, bottom in
    the first picture's points) if given. Pictures of different sizes differ wholly."""
    with open(path_a, "rb") as f:
        wa, ha, ra = png_decode(f.read())
    with open(path_b, "rb") as f:
        wb, hb, rb = png_decode(f.read())
    if (wa, ha) != (wb, hb):
        return 1.0
    left, top, right, bottom = box or (0, 0, wa, ha)
    left, top, right, bottom = max(0, left), max(0, top), min(wa, right), min(ha, bottom)
    differ = total = 0
    for y in range(top, bottom):
        a, b = ra[y][left * 3:right * 3], rb[y][left * 3:right * 3]
        total += right - left
        if a != b:
            differ += sum(1 for i in range(0, len(a), 3) if a[i:i + 3] != b[i:i + 3])
    return differ / total if total else 0.0


class Driver:
    """What a client's driver does; each client's module fills it in. Positions are the game's own points."""
    name = "?"

    def __init__(self, out, options):
        self.out = out
        self.options = options
        self.game_size = None    # (width, height) of the game's screen
        self.shot_size = None    # (width, height) of the pictures "shot" keeps
        self.note = print        # (what the driver did beyond the step, into the run's record)
        self.shot_ms = 300       # (what the last shot took)

    def start(self, build, package):
        raise NotImplementedError

    def read_log(self):
        """The client's log lines that came since the last call."""
        return []

    def move(self, x, y):
        raise StepFailed("%s: move is not available" % self.name)

    def tap(self, x, y):
        raise StepFailed("%s: tap (a device screen's pixel) is the Android client's only" % self.name)

    def app_key(self, name):
        raise StepFailed("%s: appkey (the app's own keyboard) is the Android client's only" % self.name)

    def button(self, x, y, right, down):
        raise StepFailed("%s: press and release are not available" % self.name)

    def click(self, x, y, right):
        # (The pointer there for a few frames first, as a player's hand comes to rest before it presses; held for
        # a few frames, as a player's click lasts.)
        self.move(x, y)
        time.sleep(0.12)
        self.button(x, y, right, True)
        time.sleep(0.1)
        self.button(x, y, right, False)

    def leave(self):
        raise StepFailed("%s: leave is not available" % self.name)

    def wheel(self, notches):
        raise StepFailed("%s: wheel is not available" % self.name)

    def key(self, key, down, hold_ms=0):
        raise StepFailed("%s: keys are not available" % self.name)

    def repeat(self, key):
        self.key(key, True)

    def combo(self, keys):
        for k in keys[:-1]:
            self.key(k, True)
        self.key(keys[-1], True)
        self.key(keys[-1], False)
        for k in reversed(keys[:-1]):
            self.key(k, False)

    def text(self, text):
        raise StepFailed("%s: text is not available" % self.name)

    def shot(self, path):
        raise StepFailed("%s: shot is not available" % self.name)

    def screen(self, path):
        raise StepFailed("%s: screen is not available" % self.name)

    def activate(self, on):
        raise StepFailed("%s: activate and deactivate are not available" % self.name)

    def away(self, ms):
        raise StepFailed("%s: away is not available" % self.name)

    def reopen(self):
        raise StepFailed("%s: reopen is not available" % self.name)

    def link_seen(self, text, lines):
        """Whether the client handed on the game's link holding text, beyond the engine's own log line."""
        return True

    def picture_box(self, left, top, right, bottom):
        """A part of the game's screen, in the points of the pictures "shot" keeps."""
        gw, gh = self.game_size or self.shot_size
        sw, sh = self.shot_size or self.game_size
        return (left * sw // gw, top * sh // gh, right * sw // gw, bottom * sh // gh)

    def close(self):
        pass
