# The packager

How to get and use the packager, `krolmeister-package`, and how to build it. The packager turns your copy of a Nancy
Drew game into one file, a **package** (`.krolpkg`), that every
Krolmeister client opens. It only gathers and repackages: the game's files are stored byte for byte as found, and
nothing is converted. It runs on Windows and on Linux ([On Linux](#on-linux)).

## Getting it

Two programs, each working on its own, with nothing to install, and the supplement `reply-logic.krolsup`, on this
repository's Releases page on GitHub:

- `krolmeister-package.exe`: double-click it for the window. It also takes the commands below.
- `krolmeister-package-cli.exe`: the same for a command prompt or a script.
- `krolmeister-package-linux`: the packager for Linux, window and commands in one program ([On Linux](#on-linux)).

To build them from source, see [Building](#building) below.

## Using the window

1. Start `krolmeister-package.exe`. It searches the usual places for installed games and lists what it finds.
2. If a game is installed somewhere it did not look, press **Add folder** and choose its folder.
3. To package an older game straight from its disc, press **Add disc image** and choose the image. For a game on
   several discs, choose all of its images together in the one dialog. A disc in the CD drive, or a copy of a disc's
   files, goes in with **Add folder**: choose the drive (`D:\` or whichever letter it has) or the folder.
4. Tick the games to package, choose where the packages go, and start.

## Using the command line

```powershell
krolmeister-package-cli scan [folders...]
krolmeister-package-cli pack <installation folder, disc folder, .iso, .cue, .mds, .zip or .7z>... -o <output folder> [--verify]
krolmeister-package-cli pack --game <disc 1> <disc 2>... -o <output folder>
krolmeister-package-cli pack --all -o <output folder>
krolmeister-package-cli info <package>... [--verify]
krolmeister-package-cli refresh <package>...
```

| Command | What it does |
|---|---|
| `scan` | Lists the installations and discs it finds, with each game's number and release date, and says which installations keep data on their CD. Folders given are searched too |
| `pack` | Writes one package per game given. `--verify` reads the finished package back and checks every file. `--dry-run` shows what would be included and left out. `--check-data` reads every archive first and stops if the installation is damaged. `--executable FILE` takes the reply logic from that game program instead of the installation's (see below). `--supplements FILE-OR-FOLDER` takes reply logic from a supplement file (`.krolsup`) or a folder of them when the game program gives none (see below) |
| `info` | Describes a package: its game, engine, number of files and size. `--verify` checks every file |
| `refresh` | Updates an older package's description (its sorting number, and its engine if that has since become known) without the installation |

## Where it looks

- `Nancy Drew`, `Her Interactive` and `Big Fish Games` under the Program Files folders
- every Steam library
- games registered by GOG Galaxy
- `Games`, `GOG Games` and `Nancy Drew` folders at the top of drives C to H
- every CD drive, for a game disc in it
- on Linux: every Steam library (`~/.steam/steam`, `~/.local/share/Steam`, the Flatpak's
  `~/.var/app/com.valvesoftware.Steam/.local/share/Steam`, and the libraries their `libraryfolders.vdf` lists), the
  `Games`, `GOG Games` and `Nancy Drew` folders in the home folder, and `Nancy Drew`, `Her Interactive` and `Big Fish
  Games` under the Program Files folders of Wine's usual prefix (`~/.wine/drive_c`)

A folder counts as an installation when it has a `Ciftree` folder with game archives in it, and as a disc's files when
it has the game's `.cid` file or the installer's archive (`data1.hdr`, `data1.cab`) at the top, with one of a disc's
folders (`Game`, `DataFiles`, `CDSound` and so on).

### Installations that keep data on the CD

Games 1 to 11 installed from their CDs often keep part of the game on the CD and read it from there while they play.
Such an installation cannot be packaged: the window and `scan` list it with a note, and `pack` refuses it, for example
"Secrets Can Kill here keeps part of its data on its CD: choose the CD, a copy of its files, or a disc image instead."
Package the game from its CD in the drive, a copy of the CD's files, or a disc image. The forms such installations take
are in [the packager's README](../krolmeister-package/README.md#installations-that-keep-data-on-the-cd).

## Packaging from disc images (games 1 to 11)

Games 1 to 11 can be packaged without installing them, from their discs: the disc in its drive, a folder holding a copy
of its files, or an image of it:

- **ISO**, or a raw CD dump (2,352 or 2,448 bytes a sector), whatever its extension.
- **CUE+BIN**: choose the `.cue`; the `.bin` is looked for beside it.
- **MDS+MDF**: choose the `.mds`; the `.mdf` must be beside it under the same name.
- **A `.zip` or `.7z` archive** holding the images, or holding a disc's files copied straight into it. The archive
  is unpacked to a temporary folder first, which needs as much free space as its contents. Archives with a
  password, archives inside archives, and RAR are not read.
- **A folder** holding a disc's files, or the disc in its drive (`D:\`), read just as the disc's image is.

A game on several discs is one package when its discs are given together: after `--game`, or as images or folders in
one folder whose names differ only by the disc's number (`Disc 1`, `Disc 2`). Files kept inside the disc's installer
(`data1.cab` and the like) are unpacked and checked against the installer's own checksums.

Disc images are the simplest way to get a complete package of games 1 to 11, because original discs usually
carry an unprotected game program (see the next section). Games 12 and later must be installed and packaged from the
installation.

## The game program and story-dependent replies (games 1 to 11)

In the games up to Curse of Blackmoor Manor, some of what a conversation offers is decided by code inside the
game's program, not by its data. The packager finds those routines by their structure and puts the program into
the package whole and unchanged; the engine runs them from your copy.

- Steam-era copies have the program wrapped in copy protection. The packager says so, does not try to unwrap it,
  and writes the package without it; those replies are then missing in play.
- To package such a game fully, give a program of the same game without a copy-protection wrapper with `--executable`,
  for example `GAME.EXE` from the original disc, or package from the disc images instead.
- For games 6 to 9 and 11, the packager ships with a supplement, `reply-logic.krolsup`, beside its executables: it
  gives those replies as a table when the program gives none, and the packager finds it there by itself. The
  supplement is not kept in the repository; run from source, name the one from a release:

  ```powershell
  krolmeister-package-cli pack <installation folder>... -o <output folder> --supplements <folder holding reply-logic.krolsup>
  ```

  Without the option, a supplement is found when it is chosen in the window or lies in the packager's own folder, as the
  shipped one does. If none is found, the game is not packaged: the window asks for the file, and `pack` says how to
  name it (see [Supplements](../krolmeister-package/README.md#supplements-krolsup) in the packager's README).

## What a package holds

A package is an ordinary uncompressed ZIP file (ZIP64 when a game needs it), named after the game:

| Folder | Contents |
|---|---|
| `ciftree/` | the game's archives |
| `sound/` | sound files |
| `video/` | video files |
| `config/` | the settings and identification files from the installation's top folder |
| `alt/` | a second file of the same name but different content (from another disc, or the CD copy of a file) |
| `exe/` | the game program, when it holds reply logic the engine can read |
| `manifest.json` | the game's identity, its engine, a list of every file with its size and checksum, and what the engine needs to know about the game |

Left out: programs and libraries (but for the case above), DirectX installers, manuals, license texts, logs, saved
games.

## Engines, features and game numbers

The packager decides the form of a game's data from the installation, not from the game's title, and writes into the
manifest the engine that runs it (Sikes or Christensen) and the names of its kinds of record. If it cannot tell, it
still writes the package and says why; the clients can then show its files but not play it.

The game's features and layouts (the behaviors in which it differs from the other games of its engine) are not
written by the packager: every client carries them in its game feature table, `krolmeister-engine/core/data/game-features.json`,
and finds the game there by its canonical number, so a change to them needs a new build, not a new package. The
packager writes an empty table of the package's own into the manifest (`game_features`); a table put there changes
that game's switches over the built-in ones (see [package-format.md](spec/package-format.md), "Behavior switches").

Every package also carries a **canonical number** for sorting: two figures for the main series (`11`), `D` and two
figures for the Dossier series (`D01`), and `01R` for the remake of the first game. The clients list games in that
order and show it as `#11`, `D.1`.

## Known limits

- Games are recognized from their `.cid` file, their window title, or the name of their program.
- `--executable` is on the command line only.
- The window's buttons have been checked to open and list installations; packaging is tested through the command
  line, which runs the same code.

## Building

```powershell
powershell -ExecutionPolicy Bypass -File krolmeister-package\build.ps1
```

This makes a private Python environment under `..\build-dirs\package\build\` (at the top of the workspace, beside
the repository folder), installs PyInstaller and py7zr into it (nothing is installed system-wide), and writes both
programs to `..\build-dirs\package\dist\`. It needs Python 3.13 and the `krolmeister-extract` folder beside
`krolmeister-package`.

The tools' versions are fixed in `krolmeister-package\build-requirements.txt`. The script installs them only when
one is missing or at another version, so once they are in place a build needs no network and repeats exactly. To
move to newer tools, change the versions in that file on purpose and keep `THIRD_PARTY_NOTICES.md` in step.

## Running from source

```powershell
$env:PYTHONPATH = "src;..\krolmeister-extract\src"
python -m krolmeister_package    # opens the window
python -m krolmeister_package scan
python -m unittest discover -s tests
```

Run these from the `krolmeister-package` folder. The tests make their own small fake installations and need no
game.

## On Linux

`krolmeister-package-linux`, from the Releases page, is the packager as one program for a 64-bit (x86-64) Linux with
the GNU C library 2.29 or later (the systems the [Linux client](client-linux.md) runs on). Nothing needs installing: it
carries its own Python and Tk. Keep `reply-logic.krolsup` beside it, mark it as a program once (in the file manager's
Properties, "Allow executing file as program", or `chmod +x krolmeister-package-linux`), and double-click it for the
window, or give it the commands above in a terminal:

```sh
./krolmeister-package-linux scan
./krolmeister-package-linux pack "<installation folder>" -o <output folder>
```

It finds games installed through Steam (Proton keeps them in the same `steamapps/common` folders) and in Wine's usual
prefix by itself; **Add folder** or a folder on the command line finds one anywhere else, a Windows drive mounted on
Linux included. It reads every kind of disc image the Windows packager reads. A package made on Linux is the same as one made
on Windows, and opens in every client.

It also runs from source with the system's Python 3 (3.8 or later) and its Tk (on Debian and Ubuntu, `python3-tk`),
from the `krolmeister-package` folder of a copy of this repository, where `.7z` archives need the `py7zr` module:

```sh
export PYTHONPATH="src:../krolmeister-extract/src"
python3 -m krolmeister_package
```

To build the program, on the oldest system it should run on (it runs where the C library is that old or newer):
`sh build-linux.sh OUT WORK [PYTHON]` in `krolmeister-package` (`OUT` receives the program and the supplement; `WORK`
holds a private Python environment and the build's work; `PYTHON` is a Python 3.13 built with its shared library,
`python3.13` by default). The tools come from the Python Package Index only, at the versions
and SHA-256 sums fixed in `build-requirements-linux.txt`.
