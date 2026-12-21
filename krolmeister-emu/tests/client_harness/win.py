# Part of the Krolmeister Project (2019-2026).
"""The Windows client, driven as a player drives it: the real pointer and keys through SendInput, its window made
topmost and given the focus while driven. Everything the client keeps goes into the run's own folder (--home)."""
import ctypes
import ctypes.wintypes as wt
import os
import subprocess
import time

from . import common
from .common import StepFailed

user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32")
kernel32 = ctypes.WinDLL("kernel32")

# (The client is per-monitor aware; so is the harness, so that both measure the screen in the same points.)
try:
    user32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
except (AttributeError, OSError):
    pass

INPUT_MOUSE, INPUT_KEYBOARD = 0, 1
MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP = 0x0002, 0x0004
MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_RIGHTUP = 0x0008, 0x0010
MOUSEEVENTF_WHEEL = 0x0800
KEYEVENTF_EXTENDEDKEY, KEYEVENTF_KEYUP = 0x0001, 0x0002
EXTENDED = {33, 34, 35, 36, 37, 38, 39, 40, 45, 46}
HWND_TOPMOST, HWND_NOTOPMOST = wt.HWND(-1), wt.HWND(-2)
SWP_NOSIZE, SWP_NOMOVE, SWP_SHOWWINDOW = 0x0001, 0x0002, 0x0040
WM_CLOSE = 0x0010


class MOUSEINPUT(ctypes.Structure):
    _fields_ = [("dx", wt.LONG), ("dy", wt.LONG), ("mouseData", wt.DWORD), ("dwFlags", wt.DWORD),
                ("time", wt.DWORD), ("dwExtraInfo", ctypes.c_size_t)]


class KEYBDINPUT(ctypes.Structure):
    _fields_ = [("wVk", wt.WORD), ("wScan", wt.WORD), ("dwFlags", wt.DWORD), ("time", wt.DWORD),
                ("dwExtraInfo", ctypes.c_size_t)]


class HARDWAREINPUT(ctypes.Structure):
    _fields_ = [("uMsg", wt.DWORD), ("wParamL", wt.WORD), ("wParamH", wt.WORD)]


class _U(ctypes.Union):
    _fields_ = [("mi", MOUSEINPUT), ("ki", KEYBDINPUT), ("hi", HARDWAREINPUT)]


class INPUT(ctypes.Structure):
    _fields_ = [("type", wt.DWORD), ("u", _U)]


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [("biSize", wt.DWORD), ("biWidth", wt.LONG), ("biHeight", wt.LONG), ("biPlanes", wt.WORD),
                ("biBitCount", wt.WORD), ("biCompression", wt.DWORD), ("biSizeImage", wt.DWORD),
                ("biXPelsPerMeter", wt.LONG), ("biYPelsPerMeter", wt.LONG), ("biClrUsed", wt.DWORD),
                ("biClrImportant", wt.DWORD)]


user32.SendInput.argtypes = [wt.UINT, ctypes.POINTER(INPUT), ctypes.c_int]
user32.GetForegroundWindow.restype = wt.HWND
user32.WindowFromPoint.argtypes = [wt.POINT]
user32.WindowFromPoint.restype = wt.HWND
user32.GetAncestor.restype = wt.HWND
user32.FindWindowW.restype = wt.HWND
user32.GetWindow.argtypes = [wt.HWND, wt.UINT]
user32.GetWindow.restype = wt.HWND
user32.SetWindowPos.argtypes = [wt.HWND, wt.HWND, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, wt.UINT]
user32.VkKeyScanW.restype = ctypes.c_short
user32.GetDC.restype = wt.HDC
user32.GetDC.argtypes = [wt.HWND]
user32.ReleaseDC.argtypes = [wt.HWND, wt.HDC]
user32.PrintWindow.argtypes = [wt.HWND, wt.HDC, wt.UINT]
gdi32.CreateCompatibleDC.restype = wt.HDC
gdi32.CreateCompatibleDC.argtypes = [wt.HDC]
gdi32.CreateCompatibleBitmap.restype = wt.HBITMAP
gdi32.CreateCompatibleBitmap.argtypes = [wt.HDC, ctypes.c_int, ctypes.c_int]
gdi32.SelectObject.restype = wt.HGDIOBJ
gdi32.SelectObject.argtypes = [wt.HDC, wt.HGDIOBJ]
gdi32.GetDIBits.argtypes = [wt.HDC, wt.HBITMAP, wt.UINT, wt.UINT, ctypes.c_void_p, ctypes.c_void_p, wt.UINT]
gdi32.DeleteObject.argtypes = [wt.HGDIOBJ]
gdi32.DeleteDC.argtypes = [wt.HDC]
gdi32.BitBlt.argtypes = [wt.HDC, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, wt.HDC, ctypes.c_int, ctypes.c_int, wt.DWORD]
for _f in ("SetForegroundWindow", "BringWindowToTop", "IsWindowVisible"):
    getattr(user32, _f).argtypes = [wt.HWND]
user32.GetWindowThreadProcessId.argtypes = [wt.HWND, ctypes.c_void_p]
user32.GetClientRect.argtypes = [wt.HWND, ctypes.c_void_p]
user32.GetWindowRect.argtypes = [wt.HWND, ctypes.c_void_p]
user32.ClientToScreen.argtypes = [wt.HWND, ctypes.c_void_p]
user32.GetClassNameW.argtypes = [wt.HWND, ctypes.c_wchar_p, ctypes.c_int]
user32.GetAncestor.argtypes = [wt.HWND, wt.UINT]
EnumProc = ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)


def _send(*inputs):
    array = (INPUT * len(inputs))(*inputs)
    if user32.SendInput(len(inputs), array, ctypes.sizeof(INPUT)) != len(inputs):
        raise StepFailed("SendInput was refused (error %d)" % ctypes.get_last_error())


def _mouse(flags, data=0):
    i = INPUT(type=INPUT_MOUSE)
    i.u.mi = MOUSEINPUT(0, 0, data & 0xFFFFFFFF, flags, 0, 0)
    return i


def _keyboard(vk, up):
    i = INPUT(type=INPUT_KEYBOARD)
    flags = (KEYEVENTF_KEYUP if up else 0) | (KEYEVENTF_EXTENDEDKEY if vk in EXTENDED else 0)
    i.u.ki = KEYBDINPUT(vk, user32.MapVirtualKeyW(vk, 0), flags, 0, 0)
    return i


class WindowsDriver(common.Driver):
    name = "windows"

    def start(self, build, package):
        self.home = os.path.join(self.out, "home")
        os.makedirs(self.home, exist_ok=True)
        # (The client's own settings file: a window at the game's own size, the settings given with --set added.)
        settings = {"fullscreen": "0", "size": "1", "smooth": "1", "sound": "0" if self.options.quiet else "1",
                    "pointer": "game", "saves": "beside", "bonus": "1", "background": "all"}
        for pair in self.options.set or []:
            k, _, v = pair.partition("=")
            settings[k.strip()] = v.strip()
        with open(os.path.join(self.home, "krolmeister.ini"), "w", encoding="utf-8", newline="\n") as f:
            f.write("".join("%s=%s\n" % kv for kv in settings.items()))
        if getattr(self.options, "progress", None):
            # (--progress FILE: the game's kept progress, in the client's file of saved games beside the package's
            # name in the home folder, so the game opens at its menu with Continue.)
            import base64
            import json
            with open(self.options.progress, "rb") as f:
                kept = base64.b64encode(f.read()).decode()
            stem = os.path.splitext(os.path.basename(package))[0]
            with open(os.path.join(self.home, stem + ".krolsave"), "w", encoding="utf-8", newline="\n") as f:
                json.dump({"krolmeister": "saves", "files": {"progress.kept": kept}}, f)
        self.log_path = os.path.join(self.home, "krolmeister.log")
        self.log_at = 0
        self.partial = ""
        self.process = subprocess.Popen([build, "--home", self.home, package])
        self.window = None
        end = time.monotonic() + 120
        while time.monotonic() < end and not self.window:
            if self.process.poll() is not None:
                raise StepFailed("the client ended at once (exit %s)" % self.process.returncode)
            self.window = self._find_window()
            time.sleep(0.2)
        if not self.window:
            raise StepFailed("no game window in 120 s")
        user32.SetWindowPos(self.window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW)
        self._foreground()
        cw, ch = self._client_size()
        self.game_size = self.options.size or (cw, ch)
        self.shot_size = self._picture()[2:]
        self.last_point = (self.game_size[0] // 2, self.game_size[1] // 2)

    def _find_window(self):
        found = []

        def each(hwnd, _):
            pid = wt.DWORD()
            user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
            name = ctypes.create_unicode_buffer(64)
            user32.GetClassNameW(hwnd, name, 64)
            if pid.value == self.process.pid and name.value == "KrolmeisterGame" and user32.IsWindowVisible(hwnd):
                found.append(hwnd)
            return True

        user32.EnumWindows(EnumProc(each), 0)
        return found[0] if found else None

    def _client_size(self):
        r = wt.RECT()
        user32.GetClientRect(self.window, ctypes.byref(r))
        return r.right, r.bottom

    def _picture(self):
        """Where the client draws the game in its window: fitted and centered, as its placePicture does."""
        cw, ch = self._client_size()
        gw, gh = self.game_size
        scale = min(cw / gw, ch / gh)
        w, h = int(gw * scale), int(gh * scale)
        return ((cw - w) // 2, (ch - h) // 2, w, h)

    def _screen_point(self, x, y):
        left, top, w, h = self._picture()
        gw, gh = self.game_size
        p = wt.POINT(left + (x * 2 + 1) * w // (gw * 2), top + (y * 2 + 1) * h // (gh * 2))
        user32.ClientToScreen(self.window, ctypes.byref(p))
        return p

    def _foreground(self):
        if user32.GetForegroundWindow() == self.window:
            return True
        # (A program may hand the focus on only while it shares the input of the one that has it.)
        fore = user32.GetForegroundWindow()
        mine = kernel32.GetCurrentThreadId()
        theirs = user32.GetWindowThreadProcessId(fore, None) if fore else 0
        if theirs and theirs != mine:
            user32.AttachThreadInput(mine, theirs, True)
        user32.BringWindowToTop(self.window)
        user32.SetForegroundWindow(self.window)
        if theirs and theirs != mine:
            user32.AttachThreadInput(mine, theirs, False)
        time.sleep(0.1)
        return user32.GetForegroundWindow() == self.window

    def _need_focus(self):
        if self.process.poll() is not None:
            raise StepFailed("the client has ended")
        fore = user32.GetForegroundWindow()
        # (The client's own box over the game, owned by its window, takes the keys as the player's would go to it.)
        if fore and fore != self.window and user32.GetWindow(fore, 4) == self.window:   # (GW_OWNER)
            return
        if fore != self.window:
            if getattr(self, "inactive", False):
                raise StepFailed("the window was deactivated: activate it first")
            if not self._foreground():
                raise StepFailed("the game window could not be given the focus (nothing sent)")

    def read_log(self):
        try:
            with open(self.log_path, "rb") as f:
                f.seek(self.log_at)
                data = f.read()
        except OSError:
            return []
        self.log_at += len(data)
        text = self.partial + data.decode("utf-8", "replace")
        lines = text.split("\n")
        self.partial = lines.pop()
        return [ln.rstrip("\r") for ln in lines]

    def move(self, x, y):
        p = self._screen_point(x, y)
        user32.SetCursorPos(p.x, p.y)
        self.last_point = (x, y)

    def button(self, x, y, right, down):
        self._need_focus()
        p = self._screen_point(x, y)
        under = user32.GetAncestor(user32.WindowFromPoint(p), 2)
        if under != self.window:
            raise StepFailed("another window lies over the game at %d, %d (nothing sent)" % (x, y))
        user32.SetCursorPos(p.x, p.y)
        flag = (MOUSEEVENTF_RIGHTDOWN if down else MOUSEEVENTF_RIGHTUP) if right else (MOUSEEVENTF_LEFTDOWN if down else MOUSEEVENTF_LEFTUP)
        _send(_mouse(flag))

    def leave(self):
        r = wt.RECT()
        user32.GetWindowRect(self.window, ctypes.byref(r))
        user32.SetCursorPos(r.left - 40 if r.left >= 40 else r.right + 40, (r.top + r.bottom) // 2)

    def wheel(self, notches):
        self._need_focus()
        self.move(*self.last_point)
        _send(_mouse(MOUSEEVENTF_WHEEL, 120 * notches))

    def key(self, key, down, hold_ms=0):
        self._need_focus()
        _send(_keyboard(key.vk, not down))
        # (Kept, so that a key a failed script left down is let go as the run closes: the keys are the system's own.)
        self.held_keys = getattr(self, "held_keys", set())
        (self.held_keys.add if down else self.held_keys.discard)(key.vk)

    def repeat(self, key):
        # (A key going down again while held: the system tells the window it is a repeat.)
        self._need_focus()
        _send(_keyboard(key.vk, False))

    def text(self, text):
        self._need_focus()
        for c in text:
            scan = user32.VkKeyScanW(ord(c))
            if scan == -1:
                raise StepFailed("no key types %r" % c)
            vk, shift = scan & 0xFF, bool(scan & 0x100)
            seq = ([_keyboard(16, False)] if shift else []) + [_keyboard(vk, False), _keyboard(vk, True)] + \
                ([_keyboard(16, True)] if shift else [])
            _send(*seq)
            time.sleep(0.04)

    @staticmethod
    def _copy(x, y, cw, ch):
        """The screen's points in that rectangle, four bytes each (BGRA)."""
        window_dc = user32.GetDC(None)
        dc = gdi32.CreateCompatibleDC(window_dc)
        bitmap = gdi32.CreateCompatibleBitmap(window_dc, cw, ch)
        old = gdi32.SelectObject(dc, bitmap)
        gdi32.BitBlt(dc, 0, 0, cw, ch, window_dc, x, y, 0x00CC0020)  # (SRCCOPY)
        info = BITMAPINFOHEADER(ctypes.sizeof(BITMAPINFOHEADER), cw, -ch, 1, 32, 0, 0, 0, 0, 0, 0)
        buffer = ctypes.create_string_buffer(cw * ch * 4)
        gdi32.GetDIBits(dc, bitmap, 0, ch, buffer, ctypes.byref(info), 0)
        gdi32.SelectObject(dc, old)
        gdi32.DeleteObject(bitmap)
        gdi32.DeleteDC(dc)
        user32.ReleaseDC(None, window_dc)
        return buffer.raw

    def shot(self, path):
        # (The window's client area as it is on the screen: the window is topmost while driven, and the client draws
        # outside the system's paint cycle, so a copy of the screen is what the player sees.)
        cw, ch = self._client_size()
        origin = wt.POINT(0, 0)
        user32.ClientToScreen(self.window, ctypes.byref(origin))
        raw = self._copy(origin.x, origin.y, cw, ch)
        left, top, w, h = self._picture()
        with open(path, "wb") as f:
            f.write(common.png_from_pixels(cw, ch, raw, "BGRA", (left, top, left + w, top + h)))
        self.shot_size = (w, h)

    def screen(self, path):
        # (The whole window as on the screen, with whatever lies over it: the client's own message boxes.)
        r = wt.RECT()
        user32.GetWindowRect(self.window, ctypes.byref(r))
        w, h = r.right - r.left, r.bottom - r.top
        with open(path, "wb") as f:
            f.write(common.png_from_pixels(w, h, self._copy(r.left, r.top, w, h), "BGRA"))

    def activate(self, on):
        if on:
            self.inactive = False
            if not self._foreground():
                raise StepFailed("the game window could not be given the focus")
            return
        # (The focus to the taskbar: the game's window loses it as when the player clicks elsewhere.)
        tray = user32.FindWindowW("Shell_TrayWnd", None)
        user32.SetForegroundWindow(tray)
        time.sleep(0.1)
        if user32.GetForegroundWindow() == self.window:
            raise StepFailed("the focus could not be taken from the game window")
        self.inactive = True

    def close(self):
        for vk in getattr(self, "held_keys", set()):
            _send(_keyboard(vk, True))
        if getattr(self, "process", None) is None:
            return
        if self.window:
            user32.SetWindowPos(self.window, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE)
        if self.process.poll() is None:
            self.process.kill()
            self.process.wait(10)
