# Part of the Krolmeister Project (2019-2026).
"""The Android client on the SDK's emulator, driven through adb: a mouse's clicks, moves and wheel and a hardware
keyboard's keys, as "adb shell input" gives them, so the app takes them as a player's mouse and keyboard.

"prepare" makes the emulator ready and keeps it so between runs: started from its quick-boot snapshot when it has
one, the app installed (again only when the build changed), and the packages pushed once to a fixed folder of the
app's own storage, where it may read them without a permission. A package is pushed only when the device has no file
of its size and hash there. The harness never removes a pushed package (that is done by hand)."""
import hashlib
import json
import os
import re
import subprocess
import threading
import time

from . import common
from .common import StepFailed

SDK = os.path.expandvars(r"%LOCALAPPDATA%\Android\Sdk")
ADB = os.path.join(SDK, "platform-tools", "adb.exe")
EMULATOR = os.path.join(SDK, "emulator", "emulator.exe")
APP = "net.zoetrophy.krolmeister"
DEVICE_FOLDER = "/sdcard/Android/data/%s/files/harness" % APP
STATE = os.path.join(common.HARNESS_TEMP, "android-state.json")


def adb(*args, check=True, timeout=120, binary=False):
    r = subprocess.run([ADB] + list(args), capture_output=True, timeout=timeout)
    if check and r.returncode != 0:
        raise StepFailed("adb %s: %s" % (" ".join(args[:3]), (r.stderr or r.stdout).decode(errors="replace").strip()))
    return r.stdout if binary else r.stdout.decode(errors="replace")


def shell(command, check=True, timeout=120):
    return adb("shell", command, check=check, timeout=timeout)


PREFS = "shared_prefs/controls.xml"
EMPTY_PREFS = "<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<map>\n</map>\n"


def _write_prefs(text):
    subprocess.run([ADB, "exec-in", "run-as", APP, "sh", "-c", "mkdir -p shared_prefs && cat > " + PREFS],
                   input=text.encode(), capture_output=True, timeout=60)


def _set_hidden(pairs, prefs=()):
    """--set KEY=VALUE: the app's hidden setting "hidden.KEY" (an int) in its controls store; --pref KEY=VALUE: its
    setting KEY itself. Written while the app is stopped (a debug build lets run-as reach its files). Answers the store
    as it was, put back as the run closes."""
    before = shell("run-as %s cat %s" % (APP, PREFS), check=False)
    if "<map" not in before:
        before = EMPTY_PREFS
    text = before
    for pair in [("hidden.", p) for p in pairs] + [("", p) for p in prefs]:
        prefix, (k, _, v) = pair[0], pair[1].partition("=")
        name = prefix + k.strip()
        text = re.sub(r'\s*<int name="%s" value="[^"]*" />' % re.escape(name), "", text)
        text = text.replace("</map>", '    <int name="%s" value="%d" />\n</map>' % (name, int(v.strip())), 1)
    _write_prefs(text)
    return before


def _state():
    try:
        with open(STATE, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def _keep_state(state):
    os.makedirs(os.path.dirname(STATE), exist_ok=True)
    with open(STATE, "w", encoding="utf-8", newline="\n") as f:
        json.dump(state, f, indent=1)


def _host_hash(path, state):
    """A file's SHA-256, kept with its size and time of change so that it is read only once."""
    st = os.stat(path)
    kept = state.setdefault("host", {}).get(path)
    if kept and kept["size"] == st.st_size and kept["mtime"] == st.st_mtime:
        return kept["sha256"]
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 22), b""):
            h.update(block)
    state["host"][path] = {"size": st.st_size, "mtime": st.st_mtime, "sha256": h.hexdigest()}
    _keep_state(state)
    return h.hexdigest()


def running_device():
    """The emulator's serial if one is attached and has finished starting, else None."""
    try:
        out = adb("devices", timeout=20)
    except (StepFailed, subprocess.TimeoutExpired):
        return None
    for line in out.splitlines()[1:]:
        parts = line.split()
        if len(parts) == 2 and parts[0].startswith("emulator-") and parts[1] == "device":
            if shell("getprop sys.boot_completed", check=False, timeout=20).strip() == "1":
                return parts[0]
    return None


def start_emulator(avd):
    if running_device():
        return
    print("starting the emulator %s (from its snapshot if it has one)" % avd, flush=True)
    # (Started apart from the harness, so that it stays ready after this run.)
    flags = subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP
    subprocess.Popen([EMULATOR, "-avd", avd, "-no-boot-anim", "-no-audio"], creationflags=flags,
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL, close_fds=True)
    end = time.monotonic() + 300
    while time.monotonic() < end:
        if running_device():
            print("the emulator is ready", flush=True)
            return
        time.sleep(2)
    raise StepFailed("the emulator was not ready in 300 s")


def stop_emulator():
    if not running_device():
        print("no emulator is running")
        return 0
    adb("emu", "kill", check=False)
    print("the emulator is shutting down")
    return 0


def install(apk):
    """The app installed from apk, unless the one installed came from the same file."""
    state = _state()
    digest = _host_hash(apk, state)
    installed = shell("pm path %s" % APP, check=False).strip()
    if installed and state.get("apk") == digest:
        return
    print("installing %s" % os.path.basename(apk), flush=True)
    # (-r keeps the app's data and the packages pushed into its storage; -d allows an older build.)
    out = adb("install", "-r", "-d", apk, timeout=300)
    if "Success" not in out:
        raise StepFailed("install: " + out.strip())
    state["apk"] = digest
    _keep_state(state)


def _make_folder():
    """The fixed folder, readable by the app: the app's own storage folder, made by adb's user where the app has not
    made it, is opened to the app's reading (the system bars an app from folders of another user's)."""
    app_dir = "/sdcard/Android/data/%s" % APP
    shell("mkdir -p '%s' && chmod 2775 '%s' '%s/files' '%s'" % (DEVICE_FOLDER, app_dir, app_dir, DEVICE_FOLDER), check=False)


def push_package(package, device_copy=False):
    """The package on the device in the fixed folder: pushed only when no file of its size and hash is there.
    With device_copy (--device-copy), a file of the same name already there is used as it is, whatever its hash.
    Returns its path on the device."""
    _make_folder()
    state = _state()
    target = "%s/%s" % (DEVICE_FOLDER, os.path.basename(package))
    if device_copy and shell("stat -c %%s '%s' 2>/dev/null" % target, check=False).strip():
        print("using the device's own %s as it is (--device-copy)" % os.path.basename(package), flush=True)
        return target
    size = os.path.getsize(package)
    digest = _host_hash(package, state)
    there = shell("stat -c %%s '%s' 2>/dev/null" % target, check=False).strip()
    known = state.setdefault("device", {}).get(target)
    if there == str(size):
        if known and known["size"] == size and known["sha256"] == digest:
            return target
        print("checking %s on the device (its hash)" % os.path.basename(package), flush=True)
        device_hash = shell("sha256sum '%s'" % target, timeout=900).split()[0]
        if device_hash == digest:
            state["device"][target] = {"size": size, "sha256": digest}
            _keep_state(state)
            return target
    print("pushing %s (%.2f GB)" % (os.path.basename(package), size / 1e9), flush=True)
    try:
        adb("push", package, target, timeout=3600)
    except StepFailed as e:
        if "Permission denied" in str(e) or "permission denied" in str(e):
            raise StepFailed(
                "adb push of %s was refused (Permission denied) at %s: the app's files folder is missing or not open "
                "to adb's user. Open the app once (it makes its own folder), or check that %s exists and allows "
                "writing (adb shell ls -ld '%s'); a reinstall of the app also makes it afresh. adb said: %s"
                % (os.path.basename(package), target, DEVICE_FOLDER, DEVICE_FOLDER, e)) from None
        if "No space left" in str(e):
            free = shell("df -h /data | tail -1", check=False).strip()
            raise StepFailed(
                "adb push of %s (%.2f GB) failed: the device is full (/data: %s). Packages pushed earlier are kept in "
                "%s and are removed only by hand (adb shell ls -l '%s')."
                % (os.path.basename(package), size / 1e9, free, DEVICE_FOLDER, DEVICE_FOLDER)) from None
        raise
    device_hash = shell("sha256sum '%s'" % target, timeout=900).split()[0]
    if device_hash != digest:
        raise StepFailed("the pushed %s does not match its hash" % os.path.basename(package))
    state["device"][target] = {"size": size, "sha256": digest}
    _keep_state(state)
    return target


def restore_keyboard():
    """The system keyboard a run set aside, put back (also after a run cut short)."""
    state = _state()
    ime = state.pop("keyboard_set_aside", None)
    if ime:
        shell("ime enable %s" % ime, check=False)
        shell("ime set %s" % ime, check=False)
        _keep_state(state)


def prepare(options, apk, packages):
    start_emulator(options.avd)
    restore_keyboard()
    install(apk)
    for p in packages:
        push_package(p)
    print("ready: %s, %s" % (os.path.basename(apk), ", ".join(os.path.basename(p) for p in packages) or "no package pushed"))
    if options.stop:
        stop_emulator()
    return 0


class AndroidDriver(common.Driver):
    name = "android"

    def start(self, build, package):
        if not self.options.size:
            raise StepFailed("android needs the game's screen size (a size step, or --size W H) to place points")
        self.game_size = tuple(self.options.size)
        start_emulator(self.options.avd)
        restore_keyboard()
        self.ime = None
        if not self.options.keep_ime:
            # (The system keyboard set aside for this run, and put back as the run closes: with a hardware keyboard
            # it takes some keys itself (Ctrl with Shift switches its layout), so the game would not get them. Kept
            # in the state file meanwhile, so that a run cut short has it put back by the next.)
            self.ime = shell("settings get secure default_input_method", check=False).strip() or None
            if self.ime and self.ime != "null":
                state = _state()
                state["keyboard_set_aside"] = self.ime
                _keep_state(state)
                shell("ime disable %s" % self.ime, check=False)
                self.note("android: the system keyboard %s set aside for the run" % self.ime)
        install(build)
        target = push_package(package, getattr(self.options, "device_copy", False))
        shell("am force-stop %s" % APP)
        sets, prefs = self.options.set or [], getattr(self.options, "pref", None) or []
        self.prefs_before = _set_hidden(sets, prefs) if sets or prefs else None
        adb("logcat", "-c", check=False)
        self.log_lines, self.lock = [], threading.Lock()
        self.logcat = subprocess.Popen([ADB, "logcat", "-v", "time", "-s", "krolmeister:V", "ActivityTaskManager:I",
                                        "ActivityManager:E", "AndroidRuntime:E", "DEBUG:V"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        threading.Thread(target=self._read_logcat, daemon=True).start()
        # (Each run opens the package under an address of its own, so the app keeps no progress from an earlier run:
        # its progress is kept by the address. The file read is the same.)
        self.uri = "file://%s?harness=%s" % (target, os.path.basename(self.out))
        progress = getattr(self.options, "progress", None)
        if progress:
            # (--progress FILE: the app's kept progress for this run's address, as it keeps it as the game leaves the
            # screen (Saves.kt: files/saves/ and the SHA-1 of the address), so the game opens at its menu with
            # Continue.)
            with open(progress, "rb") as f:
                data = f.read()
            name = hashlib.sha1(self.uri.encode()).hexdigest() + ".krolsave"
            subprocess.run([ADB, "exec-in", "run-as", APP, "sh", "-c", "mkdir -p files/saves && cat > files/saves/" + name],
                           input=data, capture_output=True, timeout=60)
            self.note("android: kept progress %s (%d bytes) given to the run's address" % (os.path.basename(progress), len(data)))
        shell("am start -W -n %s/.MainActivity -d '%s'" % (APP, self.uri))
        self._wait_game()
        self._measure()
        self.held, self.holding, self.mods = set(), {}, []
        self.view_focused = False
        self.last = (self.game_size[0] // 2, self.game_size[1] // 2)

    def _wait_game(self):
        end = time.monotonic() + 120
        while time.monotonic() < end:
            focus = shell("dumpsys window | grep mCurrentFocus", check=False)
            if "GameActivity" in focus:
                break
            if self._other_app_not_responding(focus):
                continue
            # (The app's word before a game it does not fully support, or its refusal of the file: its dialog's
            # first button, Play or OK, is pressed, as a player presses it.)
            if "MainActivity" in focus:
                self._press_dialog_button()
            time.sleep(0.5)
        else:
            raise StepFailed("the game did not open in 120 s")
        time.sleep(1.0)

    def _other_app_not_responding(self, focus):
        """Another app's "not responding" box over everything (on a busy host the emulator's own launcher raises
        them): its Wait pressed, as a player would, and noted; true if one was. The app's own box is never
        pressed: the step fails on it."""
        if "Application Not Responding" not in focus or APP in focus:
            return False
        tree = adb("exec-out", "uiautomator dump /dev/stdout", check=False, timeout=30)
        m = re.search(r'resource-id="android:id/aerr_wait"[^>]*?bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"', tree)
        if not m:
            return False
        l, t, r, b = (int(v) for v in m.groups())
        shell("input tap %d %d" % ((l + r) // 2, (t + b) // 2))
        self.note("android: another app's not-responding box over the game: %s; Wait pressed" % focus.strip())
        time.sleep(1.0)
        return True

    def _press_dialog_button(self):
        tree = adb("exec-out", "uiautomator dump /dev/stdout", check=False, timeout=30)
        m = re.search(r'resource-id="android:id/button1"[^>]*?bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"', tree)
        if not m:
            return
        texts = re.findall(r'text="([^"]*)"[^>]*resource-id="android:id/message"', tree)
        if texts:
            self.note("android: the app says: %s" % texts[0])
            if "could not" in texts[0].lower() or "EACCES" in texts[0]:
                raise StepFailed("the app could not open the package: %s" % texts[0])
        l, t, r, b = (int(v) for v in m.groups())
        shell("input tap %d %d" % ((l + r) // 2, (t + b) // 2))

    def _read_logcat(self):
        for raw in self.logcat.stdout:
            line = raw.decode("utf-8", "replace").rstrip("\r\n")
            with self.lock:
                self.log_lines.append(line)

    def read_log(self):
        with self.lock:
            lines, self.log_lines = self.log_lines, []
        return lines

    def _measure(self):
        """Where the game's picture lies on the screen: the app's game view, as the window's view tree places it."""
        # (Waited for: a big package's game may not be laid out yet as the window first has the focus.)
        m = None
        end = time.monotonic() + 20
        while not m and time.monotonic() < end:
            tree = shell("dumpsys activity top", check=False)
            m = re.search(r"GameActivity\$GameView\{[^}]*?\s(-?\d+),(-?\d+)-(-?\d+),(-?\d+)", tree)
            if m and (int(m.group(3)) - int(m.group(1)) <= 1):
                m = None
            if not m:
                time.sleep(0.5)
        if not m:
            raise StepFailed("the game's view was not found on the screen")
        left, top, right, bottom = (int(v) for v in m.groups())
        self.view = (left, top, right - left, bottom - top)
        self.shot_size = (right - left, bottom - top)

    def _at(self, x, y):
        left, top, w, h = self.view
        gw, gh = self.game_size
        return int(left + (x + 0.5) * w / gw), int(top + (y + 0.5) * h / gh)

    def move(self, x, y):
        # (adb input has no hover: a mouse's move with no button down is not taken as one by the system, and a finger
        # cannot move without touching. The pointer goes to a place with the next touch there.)
        self.last = (x, y)
        if not getattr(self, "told_move", False):
            self.told_move = True
            self.note("android: no hover through adb; a move only marks the place for the wheel and the next touch")

    def leave(self):
        raise StepFailed("android: adb input cannot move a pointer out of the window (no hover, no hover exit)")

    def wheel(self, notches):
        # (A mouse's wheel at the place last marked: one scroll event of N notches, more than zero turned away from the
        # player, as the system's VSCROLL axis counts them.)
        px, py = self._at(*self.last)
        shell("input mouse scroll %d %d --axis VSCROLL,%d" % (px, py, notches))

    def click(self, x, y, right):
        # (A finger's tap on the picture clicks there, as the app takes a tap.)
        if right:
            raise StepFailed("android: a right click is two fingers, which adb input cannot give")
        self.last = (x, y)
        shell("input tap %d %d" % self._at(x, y))

    def tap(self, x, y):
        # (A finger's tap at the device screen's own pixel, outside the game's picture too: the app's own keyboard
        # and buttons.)
        shell("input tap %d %d" % (x, y))

    # The app's own keyboard (Keyboard.kt, KeyboardLayout.ENGLISH): its rows by key, each key's width in letter-key
    # widths. Names: a letter or mark as typed at the plain level, "shift", "symbols", "hide", "space", "backspace",
    # "enter"; and "keyboard", the button that calls the keyboard up.
    APP_KEYS = [
        [(c, 1.0) for c in "qwertyuiop"],
        [(c, 1.0) for c in "asdfghjkl"],
        [("shift", 1.5)] + [(c, 1.0) for c in "zxcvbnm"] + [("backspace", 1.5)],
        [("symbols", 1.5), ("hide", 1.2), (",", 1.0), ("space", 4.0), (".", 1.0), ("enter", 1.8)],
    ]

    def app_key(self, name):
        """A finger's tap on a key of the app's own keyboard, placed as ScreenKeyboard.place places it: across the
        game's picture where it is at least 0.55 of the controls' width, else across the whole width; rows at the
        bottom, no taller than 46 dp, 0.46 of the height over the four, or 1.25 letter widths."""
        tree = shell("dumpsys activity top", check=False)
        m = re.search(r"ControlsView\{[^}]*?\s(-?\d+),(-?\d+)-(-?\d+),(-?\d+)", tree)
        if not m:
            raise StepFailed("android: the app's controls view was not found on the screen")
        c_left, c_top, c_right, c_bottom = (int(v) for v in m.groups())
        width, height = c_right - c_left, c_bottom - c_top
        density = int(re.search(r"(\d+)\s*$", shell("wm density", check=False).strip().splitlines()[-1]).group(1)) / 160.0
        p_left, _, p_width, _ = self.view
        if name.lower() == "keyboard":
            # (The keyboard button: the top outer corner of the column on the side away from the pad, the pad on the
            # left as by default, placed as ControlsView.column places it: docked in the free bar beside the picture
            # when that bar is at least 88 dp wide, else floating at the screen's edge.)
            m = 12 * density
            bar_left = p_left - c_left + p_width
            bar_width = width - bar_left
            if bar_width >= 88 * density:
                size = min(bar_width - 2 * m, 220 * density, height * 0.42)
                x = bar_left + bar_width / 2 - size / 2
            else:
                size = min(height * 0.26, 150 * density)
                x = width - m - size
            small = min(48 * density, (size - m) / 2)
            shell("input tap %d %d" % (round(c_left + x + size - small / 2), round(c_top + m + small / 2)))
            return
        if p_width >= width * 0.55:
            w_left, w_right = p_left - c_left, p_left - c_left + p_width
        else:
            w_left, w_right = 0, width
        gap = 3 * density
        widest = max(sum(k[1] for k in row) for row in self.APP_KEYS)
        unit = (w_right - w_left - gap) / widest
        row_height = min(46 * density, height * 0.46 / len(self.APP_KEYS), unit * 1.25)
        top = height - row_height * len(self.APP_KEYS) - gap
        for r, row in enumerate(self.APP_KEYS):
            row_width = sum(k[1] for k in row) * unit
            x = w_left + (w_right - w_left - row_width) / 2
            y = top + gap + r * row_height
            for key, wide in row:
                if key == name.lower():
                    cx = c_left + x + wide * unit / 2
                    cy = c_top + y + (row_height - gap) / 2
                    shell("input tap %d %d" % (round(cx), round(cy)))
                    return
                x += wide * unit
        raise StepFailed("android: no key %r on the app's own keyboard" % name)

    def button(self, x, y, right, down):
        if right:
            raise StepFailed("android: a right press is two fingers, which adb input cannot give")
        self.last = (x, y)
        px, py = self._at(x, y)
        shell("input touchscreen motionevent %s %d %d" % ("DOWN" if down else "UP", px, py))

    # (Keys go in through "adb shell input", which sends a key's down and up together: a modifier held is sent with
    # the next key as a combination, and a key held for a while is sent once, held that long, the system repeating
    # it as it repeats a player's. The emulator's console cannot send keys to this system image.)
    NAVIGATION = {"tab", "left", "right", "up", "down", "enter", "space", "pageup", "pagedown", "home", "end"}

    def _game_view_focused(self):
        tree = shell("dumpsys activity top", check=False)
        m = re.search(r"GameActivity\$GameView\{\S+ \S+ (\S+)", tree)
        return bool(m) and m.group(1)[1:2] == "F"

    def _game_in_front(self):
        """Keys go to the window with the focus: the game's, or the step fails. The emulator's keyboard (Gboard), as
        the game asks for typing with a hardware keyboard present, may open its own settings over the game: that
        page is closed with Back, as a player would close it, and noted."""
        for _ in range(3):
            focus = shell("dumpsys window | grep mCurrentFocus", check=False)
            if "GameActivity" in focus:
                return
            if self._other_app_not_responding(focus):
                continue
            if "inputmethod" in focus and "Settings" in focus:
                shell("input keyevent KEYCODE_BACK")
                self.note("android: the system keyboard's settings opened over the game; closed with Back")
                time.sleep(0.8)
                continue
            break
        raise StepFailed("android: another window has the focus: %s" % focus.strip())

    def _keys_ready(self, names):
        """Until the game's view has the focus, the system takes the first navigation key (Tab, an arrow) to give it
        the focus, and the game never sees that key: the first such key a player presses after the game opens is
        lost. Before the script's first such key a Tab is sent for the system to take, and the focus waited for."""
        if self.view_focused or not self.NAVIGATION.intersection(names):
            return
        if self.options.no_focus_tab:
            self.note("android: no Tab sent first (--no-focus-tab); the game's view %s the focus" %
                      ("has" if self._game_view_focused() else "has not"))
        elif not self._game_view_focused():
            shell("input keyevent KEYCODE_TAB")
            end = time.monotonic() + 3
            while time.monotonic() < end and not self._game_view_focused():
                time.sleep(0.2)
            self.note("android: a Tab sent first, taken by the system to give the game's view the focus (%s)" %
                      ("it has it" if self._game_view_focused() else "it still has not"))
        self.view_focused = True

    def key(self, key, down, hold_ms=0):
        if key.name in common.MODIFIERS:
            if down:
                self.mods.append(key)
            else:
                self.mods = [m for m in self.mods if m.name != key.name]
            return
        if not down:
            process = self.holding.pop(key.name, None)
            if process is not None:
                process.wait(60)
            self.held.discard(key.name)
            return
        self._game_in_front()
        self._keys_ready([key.name] + [m.name for m in self.mods])
        self.held.add(key.name)
        if self.mods:
            shell("input keycombination %s" % " ".join(k.android for k in self.mods + [key]))
        elif hold_ms > 300:
            self.holding[key.name] = subprocess.Popen([ADB, "shell", "input keyevent --duration %d %s" % (hold_ms, key.android)])
        else:
            shell("input keyevent %s" % key.android)

    def repeat(self, key):
        # (The system repeats a key held down, as for a player's: nothing more is sent.)
        if key.name not in self.held:
            raise StepFailed("android: repeat of a key not held")

    def combo(self, keys):
        self._game_in_front()
        self._keys_ready([k.name for k in keys])
        shell("input keycombination %s" % " ".join(k.android for k in keys))

    def text(self, text):
        self._game_in_front()
        safe = re.sub(r"[^A-Za-z0-9]", lambda m: "\\" + m.group(0), text).replace(" ", "%s")
        shell("input keyboard text %s" % safe)

    def shot(self, path):
        raw = adb("exec-out", "screencap", binary=True, timeout=60)
        width, height = int.from_bytes(raw[0:4], "little"), int.from_bytes(raw[4:8], "little")
        head = len(raw) - width * height * 4
        left, top, w, h = self.view
        with open(path, "wb") as f:
            f.write(common.png_from_pixels(width, height, raw[head:], "RGBA", (left, top, left + w, top + h)))

    def screen(self, path):
        raw = adb("exec-out", "screencap", binary=True, timeout=60)
        width, height = int.from_bytes(raw[0:4], "little"), int.from_bytes(raw[4:8], "little")
        with open(path, "wb") as f:
            f.write(common.png_from_pixels(width, height, raw[len(raw) - width * height * 4:], "RGBA"))

    def activate(self, on):
        # (The notification shade over the game takes the window's focus, as a player pulling it down does.)
        shell("cmd statusbar %s" % ("collapse" if on else "expand-notifications"))
        time.sleep(0.5)

    def away(self, ms):
        # (Home, as a player presses it: the app is paused and stopped and its surface goes. After MS its task is
        # brought back where it was, by the intent that began it, as Recents brings it back.)
        shell("input keyevent KEYCODE_HOME")
        # (MS counts from when the app is no longer the resumed one: a busy device takes seconds to get there.)
        end = time.monotonic() + 30
        while time.monotonic() < end:
            if "GameActivity" not in shell("dumpsys activity activities | grep ResumedActivity", check=False):
                break
            time.sleep(0.5)
        else:
            raise StepFailed("the app was still resumed 30 s after Home")
        time.sleep(ms / 1000)
        shell("am start -n %s/.MainActivity -d '%s'" % (APP, self.uri))
        self._wait_game()

    def reopen(self):
        # (Closed as the system closes an app it needs the room of, with no word to it, then the same game opened at
        # the same address: it starts from what it kept.)
        shell("am force-stop %s" % APP)
        shell("am start -W -n %s/.MainActivity -d '%s'" % (APP, self.uri))
        self._wait_game()
        self.view_focused = False

    def link_seen(self, text, lines):
        # (The system's log cuts an intent's address after its host: "dat=http://www.example.com/...". The engine's own
        # line holds the whole address; here the host part is enough, from this app.)
        host = text.split("/", 1)[0]
        return any("android.intent.action.VIEW" in ln and host in ln and APP in ln for ln in lines)

    def close(self):
        if getattr(self, "logcat", None):
            for process in getattr(self, "holding", {}).values():
                process.wait(60)
            shell("am force-stop %s" % APP, check=False)
            time.sleep(0.5)
            self.logcat.terminate()
        if getattr(self, "prefs_before", None) is not None:
            _write_prefs(self.prefs_before)
        if getattr(self, "ime", None) and self.ime != "null":
            restore_keyboard()
        if self.options.stop:
            stop_emulator()
