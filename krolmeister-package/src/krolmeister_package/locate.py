# Part of the Krolmeister Project (2019-2026).

"""Find game installations, and folders of a game disc's files, on this computer."""

import os
import re

try:
    import winreg
except ImportError:  # not on Windows
    winreg = None

from .games import identify
from .package import _NOT_THE_GAME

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


# What an installation made from a game's CD keeps there. KEPT: part of the game stays on the CD whatever was chosen
# when installing. MAYBE: the installation may hold all of the game, or only part (the installer offered both).
KEPT, MAYBE = "kept", "maybe"


def _top(folder):
    """(file names, folder names) at the top of `folder`, in lower case; None if it cannot be read."""
    try:
        entries = list(os.scandir(folder))
    except OSError:
        return None
    files, dirs = set(), set()
    for entry in entries:
        try:
            (dirs if entry.is_dir() else files).add(entry.name.lower())
        except OSError:
            continue
    return files, dirs


def cd_installation(folder):
    """KEPT or MAYBE if `folder` is a game installed from its CD in the form whose data stays partly on the CD;
    None otherwise.

    The CD installers of the older games put the game's program at the top of the installation and its archive
    either beside it (Secrets Can Kill, Stay Tuned for Danger; their CD sound and video folders are never
    installed) or in a DataFiles folder (Danger on Deception Island, The Secret of Shadow Ranch, Curse of
    Blackmoor Manor; the CD sound and video are copied only by the larger of the two kinds of installation, and
    Curse of Blackmoor Manor's identification file is never installed). A disc keeps its program in a Game folder,
    and other installations keep their archive in a Ciftree folder.
    """
    top = _top(folder)
    if top is None:
        return None
    files, dirs = top
    if "ciftree" in dirs or "iff" in dirs or "game" in dirs:
        return None
    if not any(n.endswith(".exe") and n not in _NOT_THE_GAME for n in files):
        return None
    if "ciftree.dat" in files:
        return KEPT
    if "datafiles" in dirs:
        held = _top(os.path.join(folder, "DataFiles"))
        if held is None:  # (on a file system where case matters)
            held = _top(os.path.join(folder, next(n for n in os.listdir(folder) if n.lower() == "datafiles")))
        if held and "ciftree.dat" in held[0]:
            return MAYBE if any(n.endswith(".cid") for n in files) else KEPT
    return None


def cd_install_message(game, form):
    """What to tell the player about an installation found by cd_installation()."""
    from .disc import LAST_GAME_NUMBER
    name = game.title if game else "A game"
    if game and not game.loose and not (game.number and game.number <= LAST_GAME_NUMBER):
        return ("%s here was installed from its CD and may keep part of its data there; packaging from a disc is "
                "supported for games 1 to %d for now." % (name, LAST_GAME_NUMBER))
    if form == KEPT:
        return "%s here keeps part of its data on its CD: choose the CD, a copy of its files, or a disc image instead." % name
    return ("%s here was installed from its CD and may keep part of its data there: choose the CD, a copy of its "
            "files, or a disc image instead." % name)


def classify(folder):
    """What `folder` is: "install" (a game installation), "disc" (a game disc's files, or the disc in its drive),
    "cd-install" (an installation that keeps data on its CD, see cd_installation) or None."""
    if looks_like_install(folder):
        return "install"
    if cd_installation(folder):
        return "cd-install"
    from .disc import is_disc_folder
    if is_disc_folder(folder):
        return "disc"
    return None


def _walk(root, max_depth):
    """Yield (folder, kind) for every folder at or below `root` that classify() names."""
    stack = [(root, 0)]
    while stack:
        folder, depth = stack.pop()
        kind = classify(folder)
        if kind:
            yield folder, kind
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


def search(root, max_depth=4):
    """Yield installation folders and folders of a disc's files at or below `root`."""
    for folder, kind in _walk(root, max_depth):
        if kind in ("install", "disc"):
            yield folder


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
        roots += _cd_drives()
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


def _cd_drives():
    """The root of every CD drive on Windows (a disc in one is read like a folder of its files)."""
    try:
        import ctypes
        kernel = ctypes.windll.kernel32
    except (ImportError, AttributeError):
        return []
    drives = []
    for letter in "DEFGHIJKLMNOPQRSTUVWXYZ":
        root = "%s:\\" % letter
        if kernel.GetDriveTypeW(ctypes.c_wchar_p(root)) == 5:  # a CD or DVD drive
            drives.append(root)
    return drives


def _first(source):
    return source if isinstance(source, str) else source[0]


def survey(roots=None, max_depth=4):
    """(sources, cd_installs) found at or below `roots` (the usual places if None), without duplicates.

    sources: [(source, Game or None)] for every installation and every folder of a disc's files; a game's discs
    found side by side, named alike but for a disc's number, are one source, a tuple of their folders.
    cd_installs: [(folder, Game or None, form)] for every installation that keeps data on its CD
    (form as cd_installation gives it)."""
    from .disc import group_discs
    found, discs, cd = {}, [], {}
    for root in (default_roots() if roots is None else roots):
        for folder, kind in _walk(root, max_depth):
            key = os.path.normcase(os.path.normpath(folder))
            if key in found or key in cd:
                continue
            if kind == "cd-install":
                cd[key] = (folder, identify(folder)[0], cd_installation(folder))
            else:
                found[key] = None
                if kind == "disc":
                    discs.append(folder)
                else:
                    found[key] = (folder, identify(folder)[0])
    sources = [item for item in found.values() if item is not None]
    sources += [(source, identify(_first(source))[0]) for source in group_discs(discs)]

    def order(item):
        return (item[1].year, item[1].title) if item[1] else (9999, _first(item[0]))
    return sorted(sources, key=order), sorted(cd.values(), key=order)


def find_installs(roots=None, max_depth=4):
    """Return [(source, Game or None)] for every installation and disc found, without duplicates (see survey)."""
    return survey(roots, max_depth)[0]
