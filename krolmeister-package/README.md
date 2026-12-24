# krolmeister-package

The packager, for contributors: how it finds games, what a package holds, and how it is built; the guide for users is
[docs/packager.md](../docs/packager.md). It is a Windows utility that finds installed Nancy Drew games and turns each
one into a single package (`.krolpkg`) for the Krolmeister engine. It has a graphical interface and a command line, and
runs as one portable `.exe` with nothing to install.

It only gathers and repackages. Game resources are stored byte for byte as found; nothing is converted.

## Using it

Double-click `krolmeister-package.exe`. It searches the usual places for installed games, lists what it finds, and
writes a package for each game you select. Use **Add folder** if a game is installed somewhere it did not look; it
also takes a copy of a game disc's files, or the disc itself in its drive (`D:\` and the like). Use **Add disc image**
to package a game straight from its disc image (`.iso`, `.cue` with its `.bin`, `.mds` with its `.mdf`, or a `.zip` or
`.7z` archive of the disc) without installing it (games 1 to 11; see [Packaging from a disc
image](#packaging-from-a-disc-image)).

Two executables are built, and each works on its own:

- `krolmeister-package.exe` is a windowed program. Double-clicking it opens the GUI with no terminal window. It also
  accepts the commands below, printing to the terminal it was started from.
- `krolmeister-package-cli.exe` is a console program. Use it in scripts and for interactive terminal work, where it
  behaves like any other command-line tool.

From a command prompt:

```powershell
krolmeister-package scan [folders...]
krolmeister-package pack <installation folder, disc folder, .iso, .cue, .mds, .zip or .7z>... -o <output folder> [--verify]
krolmeister-package pack --game <disc 1> <disc 2>... -o <output folder>
krolmeister-package pack --all -o <output folder>
krolmeister-package info <package>... [--verify]
```

- `scan` lists the installations and discs found, and the installations that keep data on their CD (see
  [Installations that keep data on the CD](#installations-that-keep-data-on-the-cd)).
- `pack` writes one package per installation. `--executable FILE` takes reply logic from that game program instead of
  the installation's own (see [Reply logic from the game program](#reply-logic-from-the-game-program)). `--supplements
  FILE-OR-FOLDER` names a supplement file (`.krolsup`) or a folder of them to take reply logic from when the game
  program gives none (see [Supplements](#supplements-krolsup)). `--dry-run` shows what would be included and left out.
  `--check-data` reads every archive first and stops if the installation is damaged. `--verify` re-reads the finished
  package and checks every file.
- `info` describes a package.

Games 6 to 9 and 11 (whose installed programs give no reply logic) need the reply-logic supplement,
`reply-logic.krolsup`, which ships beside the built packager and is found there by itself. The supplement is
not kept in the repository; run from source, name the one from a release:

```powershell
krolmeister-package pack <installation folder>... -o <output folder> --supplements <folder holding reply-logic.krolsup>
```

See [Supplements](#supplements-krolsup).

Open the resulting `.krolpkg` file in a Krolmeister client: copy it to an Android device and add it in the app, or open
it in the Windows client or the browser client where it lies. The guide in [docs/packager.md](../docs/packager.md) goes
through this step by step.

## Where it looks

- `Nancy Drew`, `Her Interactive` and `Big Fish Games` under the Program Files folders
- every Steam library
- games registered by GOG Galaxy
- `Games`, `GOG Games` and `Nancy Drew` folders at the top of drives C to H
- every CD drive, for a game disc in it
- on Linux (`krolmeister-package-linux`, or run from source; see [docs/packager.md](../docs/packager.md#on-linux)): every Steam library, the same
  folders in the home folder, and the Program Files folders of Wine's usual prefix

A folder counts as an installation when it contains a `Ciftree` folder with game archives in it. A folder counts as a
disc's files when it has the game's `.cid` file or the installer's archive (`data1.hdr`, `data1.cab`) at the top, with
one of a disc's folders (`Game`, `DataFiles`, `CDSound` and so on) or that installer archive; see [A disc's files in a
folder](#a-discs-files-in-a-folder).

## The package format

A package is an ordinary ZIP file with no compression (ZIP64 when a game needs it), named after the game, with the
extension `.krolpkg`.

| Folder | Contents | Taken from |
|---|---|---|
| `ciftree/` | archives and standalone CIF files | `Ciftree` |
| `sound/` | sound files | `Sound`, `HDSound`, `CDSound` |
| `video/` | video files | `Video`, `HDVideo`, `CDVideo` |
| `config/` | settings and identification files | `*.ini`, `*.cid`, `*.cif` and `Ndtl.lua` in the installation root |
| `alt/<source>/…` | a second file with the same name but different content | see below |
| `exe/` | the game program, whole and unchanged, when it holds reply logic the engine can read | the game's executable; see below |
| `manifest.json` | the game's identity and a list of every file with its size and CRC-32 | — |

Folder names are lower case. File names keep their original case.

Left out: executables (except as described under "Reply logic from the game program") and DLLs, DirectX installers,
manuals, license texts, logs, save files, and `cdtest.bin`.

When two source folders hold a file with the same name, an identical copy is dropped. If the contents differ, the
hard-disk copy (`HDSound`, `HDVideo`) takes the normal place and the other goes under `alt/`, and the manifest lists the
pair.

The manifest's `version` is 3. The engine refuses a package with a version it does not know, and cannot run a game from
a package older than version 3.

## Engine, features and record names

The app has two engines: `sikes`, for the games whose logic is in chunk scripts, and `christensen`, for the games whose
logic is in Lua scripts. The manifest names the game's engine as `engine.name`. The behaviors the game has and the
forms of what it reads (its features and layouts) are not the package's: the engine carries them for every title in
its game feature table, `krolmeister-engine/core/data/game-features.json`. The manifest holds only the package's own
table laid over it, `game_features`, empty as the packager writes it (see
[package-format.md](../docs/spec/package-format.md), "Behavior switches").

- The packager decides the game's engine from the installation's data: the archive format and the shape of the boot
  file, which together are the form of the data. The game's title plays no part, so a game of the same form found later
  would be recognized the same way. A form is named for what sets its data apart (`map_screen`, `phone_camera`,
  `arx_scripts`, ...).
- The original engines numbered their kinds of action record differently from game to game. The app's engines do not
  know those numbers. Each package's manifest tells the engine, in `records`, the name of the mechanic behind every
  record type number of the game's form, for example `"209": "turning"`. The packager holds one table per form, not per
  game. A mechanic whose record is laid out differently from an earlier form's carries the game after a stroke
  (`turning/raycast-maze`).
- The scripted forms keep their archives in a later format and have no boot file, so they are recognized by which of the
  original's own compiled scripts the main archive holds; they have no record numbers, and their `records` is empty.
- For any other game the packager says the engine was not identified, still writes the package (its files can be browsed
  in the app), and records why in `engine_note`. The app cannot run such a game.
- The manifest's `sound_channels` section says which sound channels carry voices, music and effects (`voice`, `music`,
  `effects`, each a list of channel numbers), from a table per form. The original engines fix this themselves; the
  engine needs it for the game's own volume sliders.
- The manifest's `controls` section says which controls beyond the mouse the game uses at all (`keyboard`, `arrows`),
  from a table per form. The Android app uses it to decide which on-screen controls to offer, so that it holds no
  knowledge of particular games.
- Some mechanics show text that the original keeps in its program and not in the game data (for example the words a
  puzzle shows when a round ends). That text is game content: it is written nowhere in the packager or the engine. For
  the forms that need it, the packager finds where each piece sits in the packaged program, by the shape of the code
  that uses it and never by its wording, and records the addresses under `exe.texts` in the manifest. If a piece cannot
  be placed the manifest's notes say so and the engine shows nothing in its place.
- The manifest's `puzzles` lists which mechanics are puzzles and, where known, where in the record the outcome for
  solving and for leaving sits. The app uses this to let a player skip a puzzle it cannot run.

### Canonical numbers

Every game has a canonical number, written to the manifest as `game.canonical`. It is text, made to sort correctly as
text, and is what the app orders its list of games by. The app shows it before each title in its own way: `#` before a
main-series number, a period after any other number's letter, and no zeros at the start (`#1`, `#11`, `D.1`).

| Kind of title | Form | Example |
|---|---|---|
| The main series | two figures | `11` |
| The Dossier series | `D` and two figures | `D01` |

The remake of the first game has `01R`, so that it is listed straight after the game it remakes. `game.number` is still
written (the place in the main series, or nothing), and nothing reads the two as one.

A package made before packages had this field has none. The app shows such a game with no number, among the others like
it at the top of its list in the order of the alphabet. `krolmeister-package refresh` adds the field to an existing
package without the installation; it also names the engine of a package made before it was, deciding the form again
from the package's own files, and puts an empty `game_features` in place of the features and layouts lists a package
made before kept.

## Packaging from a disc image

A game can be packaged directly from an image of its disc: an ISO file, a cue sheet with its BIN file, or an MDS file
with its MDF file. In the window, press **Add disc image** and choose the image; for a game on several discs, select all
of its images together in the one dialog. On the command line, give the `.iso`, `.cue` or `.mds` path to `pack` in place
of a folder. A game on several discs is packaged as one game when its images are given together: either after `--game`
(`--game "Disc 1.iso" "Disc 2.iso"`; the option may be given again for another game), or simply among the other sources,
where images lying in one folder whose names are the same but for a disc's number (`Disc 1`, `disk_2`, `CD3`, `DISK_1`
and the like) are taken as one game's discs, in the order of their numbers.

- The image may be a plain ISO or a raw CD dump (2,352 bytes a sector, or 2,448 where subchannel data follows each one),
  whatever its file extension says.
- For a CUE+BIN image, choose the `.cue`. The sheet says which file holds the disc, how its sectors are stored (2,048,
  2,336 or 2,352 bytes each) and where the data track starts. The `.bin` is looked for beside the sheet, whatever folder
  the sheet names. Choosing the `.bin` together with its `.cue` counts as one disc. A `.bin` given alone is read as a
  raw dump.
- For an MDF/MDS image, choose the `.mds`. It says how big a stored sector is and where the first track starts. The
  `.mdf` must be beside it under the same name. Choosing both counts as one disc. An `.mdf` given alone is read by what
  is found in it, which is enough when the data track starts the file.
- The data track must be the first track of a cue sheet or MDS file, as it is on these games' discs; audio tracks after
  it are ignored. An image whose first track is audio is refused.
- A `.zip` or `.7z` archive is accepted in place of an image. It may hold the disc images, or the discs' files copied
  straight into it; see "Discs inside an archive".
- Loose files on the disc are copied as they are. Long file names are read from the disc's Joliet names when it has
  them.
- The earliest games keep their archive in the program's folder on the disc; it is packaged under `ciftree/` like any
  other.
- Files that the disc keeps inside its installer archive (`data1.hdr` with `data1.cab`, `data2.cab`, ...) are unpacked,
  or read as they are where the archive stores them uncompressed (as Ghost Dogs of Moon Lake's 2007 disc does with its
  sound and video), which gives the same bytes an installation would have. Each one is checked against the checksum the
  installer recorded.
- An image of a copy-protected disc may hold a protection-wrapped game program; the package is then written without
  reply logic, as for a wrapped installation.
- The game program on the disc is used for reply logic (next section). Original discs are usually not
  protection-wrapped, so this is the simplest way to get a complete package of games 1 to 11.
- Discs (images, or folders of a disc's files) are accepted for games 1 to 11 only. Games 12 and later must be installed and packaged from the
  installation.
- Checked against real discs. Secrets Can Kill (two discs, raw dumps): the package builds and verifies, with nothing to
  compare it against. Its game program is included for its reply logic. Curse of Blackmoor Manor: here the package from
  the disc matched the package from an installation in 3,522 of 3,524 files. The two that differ (`boot.CIF` and
  `Game.ini`) are files the later re-release changed. Ghost Dogs of Moon Lake (2007 disc, MDS+MDF): 3,106 files, built
  and verified; its sound and video match the Steam release's but for one sound file the disc does not have. Stay Tuned
  for Danger (CUE+BIN), Danger on Deception Island and The Secret of Shadow Ranch (MDS+MDF) plan without complaint.
  The MDS layout is taken from published descriptions of the format, which has no specification from its maker. Other
  games' discs, and installer archives older than InstallShield 6, are untested or not read; the tool
  says so when it cannot read one.
- When a game's discs hold different files under one name, the first disc's copy takes the normal place and the other
  goes under `alt/disc2/`.

### A disc's files in a folder

A folder holding a disc's files is read just as the disc is: a copy of the disc's files on the hard disk, or the disc
itself in its drive (choose `D:\` or whichever letter the drive has). In the window, choose it with **Add folder**; on
the command line, give it to `pack` in place of an image. **Add folder** and `scan` also find such folders below the
folder they are given, and a disc in a CD drive is found by the first search.

- A folder counts as a disc's files when it has the game's `.cid` file or the installer's archive (`data1.hdr`,
  `data1.cab`) at its top, together with one of a disc's folders (`Game`, `DataFiles`, `CDSound` and so on) or that
  installer archive. An installation is never taken for one.
- A game on several discs is one package when its discs' folders are given together (after `--game`, or among the other
  sources), or lie side by side named alike but for the disc's number (`Disc 1`, `Disc 2`; `CD1`, `CD2`), as images are.
  **Add folder** on the folder holding them lists them as one game.
- The same files are packaged as from the disc's image: checked against Secrets Can Kill (two discs), Stay Tuned for
  Danger and Curse of Blackmoor Manor, each disc's files copied out of its image into a folder, where every packaged file
  matched the package planned from the image byte for byte.

### Installations that keep data on the CD

The CD installers of the older games put only part of the game on the hard disk, at least in the smaller of the two
kinds of installation they offered; the game reads the rest from the CD while it plays. Such a folder is not packaged. **Add folder** and `scan` say so for each one
they meet, and `pack` refuses it with the same words, for example: "Secrets Can Kill here keeps part of its data on its
CD: choose the CD, a copy of its files, or a disc image instead."

What those installations hold, as their installers (on the discs that could be checked) set out:

| Game | At the top of the installation | Left on the CD |
|---|---|---|
| 1 Secrets Can Kill, 2 Stay Tuned for Danger | the program, `game.ini`, `Nancy.cid` and the game's archive `CifTree.dat` beside them (game 2: with its other archive files), `HDVideo`, `HDSound` | `CDSound` and `CDVideo`, in either kind of installation |
| 9 Danger on Deception Island, 10 The Secret of Shadow Ranch | the program, `Game.ini`, `Nancy.cid`, the manual, a `DataFiles` folder with the game's archives, `HDSound`, `HDVideo` | the smaller kind: most of the sound and video; the larger copies them into `HDSound` and `HDVideo` |
| 11 Curse of Blackmoor Manor | as for 9 and 10, but without `Nancy.cid` | `Nancy.cid` always; the smaller kind: most of the sound and video |

The packager knows such a folder by its form: the game's program at the top and the archive `CifTree.dat` beside it, or
in a `DataFiles` folder, with no `Ciftree` or `Game` folder. For 9 and 10 it cannot tell the two kinds apart, so it says
the installation *may* keep part of its data on the CD. A game is named by its `.cid` file, or by its manual
(`CURManual.txt` and the like) where there is none. Game 7's 2007 disc installs everything into a `Ciftree`, `CDSound`
and `CDVideo` folder, an ordinary installation. The installers of games 3 to 6 and 8 could not be checked; an
installation of one of them in the forms above is reported the same way, but one of another form is not recognized.

### Discs inside an archive

Give the `.zip` or `.7z` file as you would an image, in the window or to `pack`.

- The archive is unpacked whole to a temporary folder first, because a disc image is read at many places out of order
  and a compressed archive does not allow that. The folder is in the system's temporary files, needs as much free space
  as the archive's contents, and is removed when the package is done. The tool says so and stops if there is not enough
  room.
- If the archive holds a disc's files, they are read as that disc. A disc's top folder is known by the game's `.cid`
  file or one of a disc's data folders (`CDSound`, `DataFiles` and so on) in it; it may be the top of the archive or a
  folder inside it. Several such folders side by side are the game's discs, in the order of their names.
- Otherwise every image in the archive is read as one of the game's discs, so a game on several discs can be one
  archive. The images may be in any folders, however deep; they are taken in the order of their paths, so `Disc 1` comes
  before `Disc 2`. A `.bin` or `.mdf` with its `.cue` or `.mds` in the same folder is read through it.
- The side files a Mac adds to archives (`__MACOSX`, names starting `._`) are passed over.
- Files are looked for before images, because a disc's own files can include ones named like an image.
- One archive is one game. For a game whose discs are in separate archives, give the archives together.
- In the window the archive is unpacked twice: once when it is added, to see which game it is, and again when it is
  packaged.
- Not read: archives protected by a password, archives inside archives, and other formats, RAR among them (reading RAR
  needs its maker's own program).
- Tested with made-up archives only.

## Reply logic from the game program

In the games up to Curse of Blackmoor Manor, which story-dependent replies and which goodbye line a conversation offers
is decided by code inside the game's executable, not by the data files. The packager finds those routines by their
structure and puts the executable into `exe/` whole and unchanged (1.5 to 2.5 MB). The manifest's `exe` section records
the file's size and CRC-32, where each of its sections loads, where each routine begins, and where the routines look for
flags, inventory items and the difficulty setting. The engine runs those routines from the player's packaged copy; none
of that code is in the engine or the packager.

- If the executable's code is scrambled by a copy-protection wrapper, as in the Steam-era copies, nothing can be read.
  The packager says so, makes no attempt to unwrap it, and writes the package without `exe/`. The game then runs with
  those replies missing, unless a supplement gives them (see "Supplements").
- The difficulty setting's place in the program's memory is recorded only when two independent checks agree: it is the
  one single value the reply routines read, and it is what the program stores to when it handles the set-difficulty
  record. If they disagree, the manifest's `exe.notes` says so and the address is left out.
- To package such a game fully, pass an executable of the same game without a copy-protection wrapper with
  `--executable`, for example `GAME.EXE` from the original disc.
- The routines are found by structure, with no per-game knowledge: the program fills tables with routine addresses; a
  reply routine stores a record's fields and then calls one routine to add it; the table that adds most is the replies
  and the table right after it is the goodbyes. The manifest also records how each of those routines is called, so the
  engine can stand in for them.
- Checked against two executables: the original discs of Secrets Can Kill (1999 program) and Curse of Blackmoor Manor
  (2004 program), which are compiled quite differently. Also checked: the installed programs of Stay Tuned for Danger,
  Message in a Haunted Mansion, Treasure in the Royal Tower, The Final Scene and The Secret of Shadow Ranch (not
  wrapped). The installed copies of games 6 to 9 and 11 are wrapped, so their packages carry no reply logic from the
  program; a program without the wrapper given with `--executable`, or a supplement, gives it.
- The reply and goodbye tables are taken as one size, since both are indexed by the conversation's character; a
  character with nothing to offer has a routine that only returns, or a slot the program never fills, which the manifest
  gives as 0. The inventory is taken even when the routines test a single item of it.
- Games from Secret of the Old Clock on keep this logic in their data and need no extract.

## Supplements (.krolsup)

A supplement file (extension `.krolsup`) holds data the packager adds to a package when the installation cannot give it.
Its one kind of data is reply logic: for a game whose program gives none (its code scrambled by a copy-protection
wrapper), an entry holds the same decisions as a table, not as program code: for each character, each line's sound name,
the scene it leads to, and the tests that decide whether it is offered (flag numbers and values, item numbers and
values, the difficulty, and for a goodbye the random choice), in the program's order and combination. The packager
places the table in the manifest as `reply_table`, which says it came from a supplement and which file, and the engine
offers those lines as it does from a program. An entry is taken only when the program gives no reply logic, and only for
the game it names and the program it was made for: the game's id and the size and SHA-256 of the installed game program,
byte for byte. One file may hold entries for several games; the packager picks the matching one.

The packager looks for supplements in three ways:

1. A file or folder named with `--supplements FILE-OR-FOLDER` (a `.krolsup` file, or a folder whose `.krolsup` files are
   read, with those in the folders up to three levels below it).
2. A file chosen in the window with **Supplement file** (Browse lists `.krolsup` files; Clear forgets the choice).
3. Every `.krolsup` file in the packager's own folder (the folder `krolmeister-package.exe` is in; run from source, the
   `krolmeister-package` folder) and the folders up to three levels below it.

A choice made with the option or in the window comes first. If it has no entry for the game's program, the packager says
so plainly (in the terminal, or in the window's closing message) and goes on to its own folder. When a game needs reply
logic from a supplement and none is found, the game is not packaged: the window asks for the supplement file at once
(and packages the game when one with its entry is chosen, or skips it if the choice is canceled), and `pack` says how to
name one and ends with status 1. The packager ships with
one supplement, `reply-logic.krolsup` (reply logic for the installed programs of games 6 to 9 and 11), beside its
executables; the build (`build.ps1`) copies it there.

## Building

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

This creates a private virtual environment under `..\..\build-dirs\package\build\` (at the top of the workspace, beside
the repository folder), installs PyInstaller and py7zr (which reads 7Z archives; LGPL) into it, and writes
`..\..\build-dirs\package\dist\krolmeister-package.exe`. It needs Python 3.9 or later and the `krolmeister-extract`
folder beside this one.

## Running from source

```powershell
$env:PYTHONPATH = "src;..\krolmeister-extract\src"
python -m krolmeister_package    # opens the GUI
python -m krolmeister_package scan
python -m unittest discover -s tests
```

7Z archives need the `py7zr` module (`pip install py7zr`); without it everything else works, and the tests say that 7Z
was not tested.

## Layout

| Module | Contents |
|---|---|
| `games.py` | The supported games and how each installation is recognized |
| `locate.py` | Finding installations, folders of a disc's files and installations that keep data on their CD |
| `package.py` | Planning, writing and verifying packages |
| `disc.py` | Reading disc images (ISO, CUE+BIN, MDF/MDS), a disc's files in a folder, and the installer archive on them |
| `archive.py` | Unpacking a `.zip` or `.7z` that holds a game's discs |
| `engines/` | Telling the forms of the games' data apart, the engine that runs each, and the record names for each: `chunk_engines.py` (the forms of the games of chunk scripts), `scripted_engines.py` (the forms of the games whose logic is in scripts), `form_lookups.py` (what a form gives a package, by its name) and `boot.py` (telling a game's form from its data) |
| `exe_extract.py` | Finding the reply routines in a game program, for the manifest |
| `program_texts.py` | Finding the texts some mechanics show in a game program, through the code that uses them or by their place in its data, for the manifest |
| `supplements.py` | Supplement files (`.krolsup`): finding the entry for an installation and placing its reply table |
| `cli.py` | Command line |
| `gui.py` | Graphical interface |

## Known limits

- Games are recognized from their `.cid` file, their `Ndtl.lua` window title, the name of their executable, or (games 3
  to 11) their manual.
- A game on several discs is packaged from its discs, given together: images, archives of discs, or folders of each
  disc's files. A folder put together by hand from several discs is not a source.
- An installation made from a game's CD is reported, not packaged, even where it may hold the whole game (see
  [Installations that keep data on the CD](#installations-that-keep-data-on-the-cd)).
- `--executable` is a command-line option only; the graphical interface cannot name a substitute executable. Packaging
  from the disc image avoids the need for it.
- Run from an interactive terminal, the windowed exe prints after the shell has already shown its next prompt, because
  Windows does not make a shell wait for a windowed program. Output redirected to a file or pipe is unaffected. Use the
  `-cli` exe to avoid this.
- The GUI is sharp at the display scale it starts on. Dragged to a monitor with a different scale, Windows stretches it.
- The graphical interface has been checked to open and list installations. Packaging through its buttons has not been
  exercised; the same code is tested through the command line.
