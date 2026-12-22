# Part of the Krolmeister Project (2019-2026).

"""Find game installations on this computer."""

import os
import re

try:
    import winreg
except ImportError:  # not on Windows
    winreg = None

from .games import identify

_DATA_DIRS = ("ciftree", "iff")
_SKIP_DIRS = {"windows", "$recycle.bin", "system volume information", "programdata", "appdata", "node_modules"}


def looks_like_install(folder):
    """True if `folder` directly contains a game's data folder."""
    try:
        names = os.listdir(folder)
    except OSError:
        return False
    lower = {n.lower() for n in names}
    if "ciftree" in lower:
        tree = os.path.join(folder, next(n for n in names if n.lower() == "ciftree"))
        try:
            return any(n.lower().endswith((".dat", ".cif")) for n in os.listdir(tree))
        except OSError:
            return False
    # An installation of the earliest form keeps loose files and has no archive folder.
    return "iff" in lower and any(n.endswith(".cid") for n in lower)


def search(root, max_depth=4):
    """Yield installation folders at or below `root`."""
    stack = [(root, 0)]
    while stack:
        folder, depth = stack.pop()
        if looks_like_install(folder):
            yield folder
            continue
        if depth >= max_depth:
            continue
        try:
            entries = list(os.scandir(folder))
        except OSError:
            continue
        for entry in entries:
            try:
                if entry.is_dir(follow_symlinks=False) and entry.name.lower() not in _SKIP_DIRS:
                    stack.append((entry.path, depth + 1))
            except OSError:
                continue


def _registry_value(root, key, name):
    if winreg is None:
        return None
    for view in (winreg.KEY_WOW64_64KEY, winreg.KEY_WOW64_32KEY):
        try:
            with winreg.OpenKey(root, key, 0, winreg.KEY_READ | view) as handle:
                return winreg.QueryValueEx(handle, name)[0]
        except OSError:
            continue
    return None


# Where Steam keeps itself on Linux: its usual folders, and the Flatpak's.
_LINUX_STEAM = ("~/.steam/steam", "~/.local/share/Steam", "~/.var/app/com.valvesoftware.Steam/.local/share/Steam",
                "~/.steam/root")


def _steam_libraries():
    paths = []
    if winreg is not None:
        paths.append(_registry_value(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam", "SteamPath")
                     or _registry_value(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\Valve\Steam", "InstallPath"))
    else:
        paths += [os.path.expanduser(p) for p in _LINUX_STEAM]
    libraries = []
    for path in paths:
        if not path or not os.path.isdir(path):
            continue
        libraries.append(path)
        try:
            with open(os.path.join(path, "steamapps", "libraryfolders.vdf"), "r", encoding="utf-8", errors="replace") as f:
                libraries += [m.replace("\\\\", "\\") for m in re.findall(r'"path"\s+"([^"]+)"', f.read())]
        except OSError:
            pass
    # (Linux's Steam folders are often links to one another: each library once.)
    seen, out = set(), []
    for lib in libraries:
        key = os.path.normcase(os.path.realpath(lib))
        if key not in seen:
            seen.add(key)
            out.append(os.path.join(lib, "steamapps", "common"))
    return out


def _gog_games():
    if winreg is None:
        return []
    found = []
    for view in (winreg.KEY_WOW64_32KEY, winreg.KEY_WOW64_64KEY):
        try:
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\GOG.com\Games", 0, winreg.KEY_READ | view) as games:
                for n in range(winreg.QueryInfoKey(games)[0]):
                    try:
                        with winreg.OpenKey(games, winreg.EnumKey(games, n)) as game:
                            found.append(winreg.QueryValueEx(game, "path")[0])
                    except OSError:
                        continue
        except OSError:
            continue
    return found


def default_roots():
    """Places where games are commonly installed, most specific first."""
    roots = []
    for var in ("ProgramFiles(x86)", "ProgramFiles", "ProgramW6432"):
        base = os.environ.get(var)
        if base:
            roots += [os.path.join(base, "Nancy Drew"), os.path.join(base, "Her Interactive"),
                      os.path.join(base, "HerInteractive"), os.path.join(base, "Big Fish Games")]
    roots += _steam_libraries()
    roots += _gog_games()
    if os.name == "nt":
        for drive in "CDEFGH":
            roots += ["%s:\\Games" % drive, "%s:\\GOG Games" % drive, "%s:\\Nancy Drew" % drive]
    else:
        # (On Linux: games folders in the home folder, and the Program Files folders of Wine's usual prefix.)
        home = os.path.expanduser("~")
        roots += [os.path.join(home, "Games"), os.path.join(home, "GOG Games"), os.path.join(home, "Nancy Drew")]
        for programs in ("Program Files (x86)", "Program Files"):
            base = os.path.join(home, ".wine", "drive_c", programs)
            roots += [os.path.join(base, "Nancy Drew"), os.path.join(base, "Her Interactive"),
                      os.path.join(base, "HerInteractive"), os.path.join(base, "Big Fish Games")]
    seen = set()
    out = []
    for root in roots:
        key = os.path.normcase(os.path.normpath(root))
        if key not in seen and os.path.isdir(root):
            seen.add(key)
            out.append(root)
    return out


def find_installs(roots=None, max_depth=4):
    """Return [(folder, Game or None)] for every installation found, without duplicates."""
    found = {}
    for root in (default_roots() if roots is None else roots):
        for folder in search(root, max_depth):
            key = os.path.normcase(os.path.normpath(folder))
            if key not in found:
                found[key] = (folder, identify(folder)[0])
    return sorted(found.values(), key=lambda item: ((item[1].year, item[1].title) if item[1] else (9999, item[0])))
