# The Linux client

How to use the Linux client: one program file, `Krolmeister-0.35.17-linux`, from this repository's Releases page on
GitHub (built from source, it is in `builds/linux/`; see [engine.md](engine.md)). It plays games in the classic view
with a keyboard and mouse, as the Windows client does, with the same settings and the same file of saves.

## What it needs

- A 64-bit (x86-64) Linux desktop with the GNU C library 2.29 or later (Ubuntu 20.04, Debian 11, Fedora 30 and later
  releases of each, and most distributions from 2019 on).
- The X Window System's libraries, `libX11` and `libXext`, which every desktop has. On a Wayland desktop (GNOME and KDE
  today) the client runs through XWayland, which those desktops start by themselves.
- For sound, PulseAudio or PipeWire (whose PulseAudio service it uses), else ALSA. The client finds them as it starts;
  with none, the games play silent and the log says so.
- For choosing files in the system's own dialog, `zenity` (GNOME and most others) or `kdialog` (KDE). Without either,
  the client shows its own list of folders and files instead.

Nothing else is installed. Its C++ library and the stand-in typefaces are inside the program.

## Starting

A file downloaded from a browser is not yet marked as a program. Mark it once, in the file manager's Properties
("Allow executing file as program") or in a terminal:

```sh
chmod +x Krolmeister-0.35.17-linux
./Krolmeister-0.35.17-linux
```

It opens on a window with:

- **Games:** the games you have played or added, with each one's package path.
- **Open game package...:** adds a `.krolpkg` file to the list: a supported game's package, or a NEO game's
  ([neo-package-format.md](spec/neo-package-format.md)). A NEO game keeps only the games saved in it, in its file of
  saves as any game's.
- **Remove from list:** takes the chosen game off the list. The package and its saved games stay where they are.
- **Saved games of the chosen game:** where its saves go, with **Beside the package** and **Elsewhere...**, and **Clear
  saved state...**, for a game stuck where it opens (as in the Windows client: see
  [client-windows.md](client-windows.md#starting)).
- **Settings of the chosen game:** its Bonus Edition Content, award pictures and text, and for Secrets Can Kill, Stay
  Tuned for Danger and the earliest form of the engine its volume drift and audio quality.
- **Settings...**, **Play** and **Close**, and the version in small type.

Double-click a game, or choose it and press **Play** (or Enter). `Krolmeister-0.35.17-linux PACKAGE` in a terminal
goes straight into a game; a file manager that opens `.krolpkg` files with the program does the same.

## While playing

- **Alt+Enter** or **F11** changes between full screen and a window.
- The game's own menu leaves the game, as in the original; closing the window does too. In Shadow at the Water's Edge,
  leaving either way first asks whether to save, as the original does, if anything has happened since the last save.
- A game's own option of full screen or a window switches the window as Alt+Enter does.
- Text a scripted game's text box copies goes to the desktop's clipboard, and Ctrl+V or Shift+Insert pastes from it.
- Your saves are written whenever something new is in them and when the game is left.

## Settings

The same as the Windows client's ([client-windows.md](client-windows.md#settings)): full screen, window size, smoothing,
sound, the pointer, where saved games go, Bonus Edition Content, text, and what happens when Krolmeister is in the
background (by default the game pauses while its window is without the keyboard's focus or made small).

Settings are kept in `~/.config/Krolmeister/krolmeister.ini` (`$XDG_CONFIG_HOME/Krolmeister` when that is set). The file
is written the same way as the Windows client's, so the hidden switches it describes work here too.

## Saved games

By default a game's saves go into one file beside its package, `NAME.krolsave`. You can choose another place and name
for one game (in the main window) or for all (in Settings). It is the same format as the Windows and browser clients',
so a game saved in one goes on in the others.

While a game is played its saves are worked on in `~/.local/share/Krolmeister/work/` (`$XDG_DATA_HOME/Krolmeister` when
that is set), and packed into the file as they change and when the game is left. The log of each game played,
`krolmeister.log`, is beside that folder.

`--home FOLDER` before anything else keeps the settings, the working folder, the log and the saved games all in that
folder, touching nothing else on the computer (for a copy on a stick):

```sh
./Krolmeister-0.35.17-linux --home ~/krolmeister-portable
```

## Packages

Make packages with the packager, `krolmeister-package-linux` from the Releases page (see
[packager.md](packager.md#on-linux)); it finds games in Steam's Linux libraries and in Wine's usual prefix. A package
made on Windows opens on Linux as it is.

## Building

From the repository, on Linux with GCC, CMake and the X11 headers (on Debian and Ubuntu: `g++ cmake libx11-dev
libxext-dev`):

```sh
sh krolmeister-emu/platforms/linux/build.sh [VERSION]
```

It leaves `Krolmeister` in `build-dirs/linux/dist/`, beside the repository folder. On Windows, `python
krolmeister-emu/tools/build_clients.py linux` builds it in WSL (Ubuntu) with the shared version, as
`builds/linux/Krolmeister-X.Y.Z-linux`; see [engine.md](engine.md#building).

## Known limits

- The Linux client takes the classic view, keyboard and mouse only.
- It is built for x86-64 only.
- The build for tests (`--play`) is not made for Linux.
- It has been run under WSL's desktop (WSLg) on Windows; play by hand on other desktops has been limited.
