# The package format (`.krolpkg`)

A package is one file holding one game: every file of the player's copy that the engine can use, unchanged, with a
manifest that says what the game is and how to run it. It is made by the packager (see
[packager.md](../packager.md) for its use) and read by the core's `GamePackage` (`core/src/archive/package.h`).

## The container

An uncompressed ZIP archive (every member stored, method 0), with ZIP64 records where a member or the archive is
4 GB or larger. Members are dated 1980-01-01 00:00 and carry Unix mode 0644. The core reads only the central
directory and the local headers; it looks members up by path with ASCII case ignored, and reads each member in
place through a window on the file (nothing is unpacked or copied).

| Path | What |
|---|---|
| `ciftree/` | Archives (`*.dat`, `*.cal`) and standalone CIF files (`*.cif`) from the installation's `Ciftree` folder |
| `sound/` | Sound files, from `HDSound`, `Sound` or `CDSound` (earlier names win a clash) |
| `video/` | Video files, from `HDVideo`, `Video` or `CDVideo` |
| `config/` | Settings and identification files from the installation's top folder: `*.cid`, `*.cif`, `*.ini` (but `setup.ini`, `desktop.ini`), `ndtl.lua` |
| `exe/` | The game's program, whole and unchanged, when the engine has a use for it (reply logic, or text it keeps) |
| `alt/<source>/<path>` | A second file that would have the same package path as another but differs from it |
| `manifest.json` | The manifest, UTF-8 JSON, last in the archive |

Folder names are lower case; file names keep their case. Junk files (`thumbs.db`, `desktop.ini`, `cdtest.bin`,
`.ds_store`) are never packaged. A package must have game data under `ciftree/`.

## The manifest

Format version 3. The core reads versions 1 to 3 and refuses others with a message for the player.

| Key | Type | Meaning |
|---|---|---|
| `format` | text | Always `krolmeister-package` |
| `version` | number | The manifest's format version: 1; 2 added `exe`; 3 added `records` |
| `created_by`, `created` | text | The packager's version; the UTC time of packaging |
| `game` | object or null | What the packager recognized: `id` (for example `nd11-curse-of-blackmoor-manor`), `title`, `number` (place in the main series, or null), `canonical` (the number used for ordering: `11`, `D01`), `year`. The engine never depends on it |
| `evidence` | text | How the game was recognized |
| `source_folders` | object | Installation folder → package folder |
| `alternates` | list | `{path, alt}` for each file kept under `alt/` |
| `engine` | object or null | `{name}`: the engine that runs the game, `"sikes"` (games 1 to 18 and the earliest form of the engine, whose logic is in chunk scripts) or `"christensen"` (D01, D02, 01R and games 19 to 32, whose logic is in Lua scripts). Null if the game's data matched no form the packager knows. A package whose `engine` names only a `version` was made before the engines were named; the engines refuse it and ask for it to be made again |
| `engine_note` | text | Why no engine matched, in words for the player |
| `records` | object | Record type number (as text) → mechanic name. Empty for scripted games |
| `puzzles` | object | Mechanic name → `{solved_at, exit_at}`: where a puzzle record keeps its outcomes, as offsets into the record's own data (after its name and type bytes). Used to let a player skip a puzzle the engine cannot run |
| `record_units` | object | Games 1 and 2 only: the sizes their records are read in, `{"name": 10, "scene_change": 8, "condition": 12, "sound": 34, "outcome": 13}` (every later game: 33, 20, 16, 49, 25). Absent for the others |
| `record_pointers` | object | Games 1 to 9 only: record type number (as text) → the pointer its hotspot shows (`hotspot`, `exit`, `forward`, `back`, `up`, `down`, `left`, `right`), by the type's original name; absent for the others |
| `controls` | object | Controls beyond the mouse the games of the data's form use: `{"keyboard": bool, "arrows": bool}` |
| `sound_channels` | object | `{"voice": [...], "music": [...], "effects": [...]}`: which channel numbers carry which kind, which the volume sliders act on |
| `pointers` | object | `{"move": {shape number: direction}}`: which pointer shapes are arrows (`left`, `right`, `forward`, `back`, `up`, `down`, `around`, `turn-left`, `turn-right`). The scripted games (D01, D02, 01R, 19 to 32) give `{"classes": {pointer name: class}}` instead: the class the modern view is told for each pointer name of the game's cursor script, `look`, `zoom`, `touch`, `take`, `apply`, `grab`, `talk`, `item`, `carry`, `pay`, `hide`, `arrow` or `none`, or with a way `go:<way>`, `rotate:turn-left`/`turn-right`, `nudge:<up, down, left, right, up-left, up-right, down-left, down-right>`; a name ending `*` covers the names it begins. The chunk-script games (1 to 18, and the earliest form of the engine) give both: `move` as above, and `classes` keyed by pointer kind, or `kind.look` where a kind's lit look differs, in the same names, with `nudge` also without a way, `go:any`, `go:turn-up`, `go:turn-down`, `go:turn-up-left`, `go:turn-up-right`, `go:turn-down-left`, `go:turn-down-right`, and three classes of their own: `cant` (a hand that may not), `camera` (a viewfinder) and `busy` (a waiting picture) |
| `devices` | object | `{"art": [...]}`: scene picture names that are the face of a device (a computer screen, a telephone), where the modern view marks nothing |
| `game_features` | object | The package's own game feature table, laid over the one the engine carries (see "Behavior switches"): `{"titles": [...]}`, in the same form. `{"titles": []}` as the packager writes it. Absent: none |
| `exe` | object or null | The program's reply logic: its file under `exe/`, how its parts load, where the reply and goodbye routine tables and the storage of flags, items and difficulty are, as the packager found them by structure; and `texts`, where text some mechanics show lies in it |
| `exe_note` | text | Why there is no `exe`, in words for the player |
| `reply_table` | object, optional | Present only when `exe` is null and a supplement gave the reply logic: `from` (`"supplement"`), `supplement` (`{file, made_from}`: the supplement file's name and its entry's account of how it was made), `match` (`{program, size, sha256}`: the installed program the entry is for), `storage`, `texts`, `replies` and `goodbyes`; see "Supplement files" |
| `program_texts` | object or null | Text the engine reads out of the packaged program, placed by its place in the program's data: `{file, pieces: {group: {name: [offset, length]}}}`; a piece taken from the program's string table (its resources' strings) has a third element `"utf-16"`, its bytes being UTF-16. `file` is the program kept only for its text (its code scrambled by a copy-protection wrapper, or no reply logic found in it), or the program under `exe/` when reply logic was taken from it. An optional `group_files: {group: path}` names another packaged program a group's pieces are in: the earliest form's launcher, the program the player starts first, packaged whole under `exe/` (found as the installation's program in which every one of its engine's launcher rules places its text), or a library of the game's own whose words the engine reads (the scripted games' interface library, `Ndui.dll`), found by its name at the installation's root and packaged whole under `exe/` |
| `notes` | list | Anything the packager could not do |
| `files` | list | `{path, size, crc32}` for every member but the manifest; `crc32` is eight lower-case hex digits |

`refresh_tables` brings an existing package's `engine`, the tables that depend on the form of its data (`records`,
`puzzles`, `record_units`, `record_pointers`, `controls`, `sound_channels`, `pointers`; the form decided again from the
package's own files), those that depend on which game it is (`devices`) and the game's `canonical` up to what the
current packager would write, copying every game file unchanged. It adds an empty `game_features` where there is none
(one the package has is kept) and takes out the `features` and `layouts` lists a package made before kept.

## Behavior switches

A game's behavior switches are its **features** (the behaviors it has, each one the engine asks for by name, for
example `"lowFlagsApart"`, `"cheatMenu"`, `"screenWide"`) and **layouts** (a number for something the game reads by
size or place, such as where a field of a boot chunk is; or, for a layout that selects a form, the form's name: which
form of the program, of the phone, of the sound law). The engines name and describe every feature and layout they
support in their features tables (`core/src/chunk/features.def` for the chunk engine, `core/src/lua/features.def` for
the scripted engine); a name an engine does not know is an error, a feature not given is off and a layout not given is
0 (a form layout none).

The switches are not the package's: they are in the **game feature table** built into every client and test tool,
`krolmeister-engine/core/data/game-features.json` (put into the program as text when the build is configured). The
engine finds the game in it by the manifest's `game.canonical`, so a change to a title's switches reaches existing
packages with a new build, without packaging again.

The table is JSON: `{"format": "krolmeister-game-features", "version": 1, "about": [...], "titles": [...]}`. `titles`
lists steps in order, each engine's titles in the order they came out. A step is `{"title", "from", "add", "drop",
"layouts"}`, all but `title` optional: with `from` it starts from the switches of that title (listed before it);
without one, from what its own title already has (nothing for a title not yet listed). It then adds the features in
`add`, drops those in `drop` and sets the layouts in `layouts` (0, `""` or null drops one). The first title of each
engine is its base; every other title gives only how it differs from the one it is from.

A package may change its game's switches with a table of its own, the manifest's `game_features`, in the same form:
its steps are applied after the built-in table's. A step for the game without `from` changes the game's built-in
switches (`{"title": "11", "add": ["cheatMenu"], "layouts": {"sheetPages": 3}}`); one with `from` replaces them. The
packager writes an empty table. A package made before the table kept the title's whole lists in its manifest as
`features` and `layouts`; the engine no longer reads them, and takes the built-in table's switches instead.

## Recognizing the game

From the installation (or disc), in order:

1. the title line of its `*.cid` file (games up to Legend of the Crystal Skull);
2. the window title in `Ndtl.lua` (most of the scripted games);
3. the name of its main program or settings file.

Titles are compared after lower-casing, dropping a leading "the", and removing everything but letters and digits.
The game's identity only names the package and orders the library; nothing in the engine depends on it.

## Recognizing the engine

The form of the game's data, and so the engine that runs it, is decided from the data alone, never from the title. A
form is named for what sets its data apart. The packager reads the main archive (`ciftree/ciftree.dat`) and:

**Chunk-script games, the chunk engine** (`sikes`; an archive whose magic begins `CIF TREE`, the flat archive `CIF FILE
HerInteractive` holding a boot chunk file, or loose chunk files). It takes the archive's magic and minor version, and
from the boot file (a standalone `ciftree/boot.cif` if there is one, else the archive's `BOOT` entry) the size of its
`BSUM` chunk and the set of its chunk tags. Exactly one form must match:

| Form | Games | Archive | Minor | `BSUM` size | Boot has | Boot lacks |
|---|---|---|---|---|---|---|
| `map_screen` | 1 | `CIF TREE WayneSikes` | 0 | 520 | — | — |
| `loose_files` | the earliest form of the engine | loose chunk files | 0 | 509 | `CLOK` | `HINT` |
| `clicking_clock` | 2 | `CIF TREE WayneSikes` (70-byte entries) | 1 | 578 | `FONT` | `TASK` |
| `title_strings` | 3 to 5 | `CIF TREE WayneSikes` | 1 | 404 | `FONT` | `TASK` |
| `index_table` | 6 to 9 | `CIF TREE WayneSikes` | 1 | 474, 476, 480 or 496 | `FONT` | `TASK` |
| `inventory_controls` | 10, 11 | `CIF TREE WayneSikes` | 1 | 398 or 402 | `TASK`, `UIIV` | `EVNT` |
| `raycast_maze` | 12 | `CIF TREE HerInteractive` | 2 | 468 | `TASK`, `UIIV`, `UIRC`, `RCPR`, `RCLB` | `MMIX` |
| `phone_camera` | 13 | `CIF TREE HerInteractive` | 2 | 468 | `TASK`, `UIIV`, `UIRC`, `MMIX` | `RCPR`, `RCLB` |
| `standalone_camera` | 14 | `CIF TREE HerInteractive` | 2 | 491 | `TASK`, `UIIV`, `UIRC`, `MMIX` | `RCPR`, `RCLB` |
| `two_characters` | 15 | `CIF TREE HerInteractive` | 2 | 701 | `PCUI`, `MMIX` | `TASK` |
| `interface_panels` | 16 | `CIF TREE HerInteractive` | 3 | 665 | `PCUI`, `LVLN` | `TASK`, `INV` |
| `character_boot_files` | 17 | `CIF TREE HerInteractive` | 3 | 686 | `PCUI`, `EVNT` | `TASK`, `INV`, `LVLN` |
| `flat_archive` | 18 | `CIF FILE HerInteractive` | 3 | 575 | `PCUI`, `EVNT` | `TASK`, `INV`, `LVLN` |

**Scripted games, the scripted engine** (`christensen`; archive magic `CIF FILE HerInteractive`, or the scripts as
standalone CIF files). It lists the archive's entries that are compiled Lua (their data begins `\x1bLua`) and matches
sets of the original's own scripts:

| Form | Games | Must hold | Must not hold |
|---|---|---|---|
| `arx_scripts` | D01 | `Boot`, `ARx`, `BadgeMatch`, `Parallax` | — |
| `sequencer_script` | 19 | `Boot`, `SEQUENCER` | `ARx` |
| `filter_ar_script` | D02, 20 | `BOOT_SC`, `FILTERAR_SC` | `CONVOSYSTEM_SC` |
| `phase_engine_script` | 21 | `BOOT_SC`, `PHASEENGINE_SC` | `CONVOSYSTEM_SC` |
| `area_manager_script` | 22 to 25, 01R | `BOOT_SC`, `CONVOSYSTEM_SC`, `AREAMANAGER_SC` | `AUTOTEXTBOOT_SC` |
| `autotext_boot_script` | 26 to 29 | `AUTOTEXTBOOT_SC`, `CONVOSYSTEM_SC` | `DICT_SC` |
| `dict_script` | 30, 31 | `BRAIN_SC`, `CLASS_SC`, `DICT_SC`, `CONVOSYSTEM_SC` | — |
| `loose_scripts` | 32 | `AUTOTEXTBOOT_SC`, `MANAGER_MAIN_SC`, `REBOOT_SC` as standalone files | `MANAGERMAIN_SC` |

The table of forms, with every record type number of every chunk-script form, is
`krolmeister-package/src/krolmeister_package/engines/`; the mechanics are listed in [chunk-records.md](chunk-records.md)
and the type numbers of each form in [chunk-record-layouts.md](chunk-record-layouts.md). Where the games of one form
differ in some record types (`title_strings`: games 3 to 5; `index_table`: games 6 to 9), the table has variants told
apart by the same boot facts (the `BSUM` size, a chunk the boot has or lacks, a chunk's size), and the package carries
the game's own table.

## The program

Some games keep part of their logic or text in their program:

- **Reply logic** (games up to Curse of Blackmoor Manor): which story-dependent replies and goodbye lines a
  conversation offers is compiled into the program (or, for a wrapped program, given by a supplement as a table; see
  "Supplement files"). The program is packaged whole and unchanged, and the packager
  finds the routines by their structure (tables of routines, each routine filling in a record with a 16-bit scene
  number and calling one "add" routine). The engine then runs those
  routines from the player's own copy by interpreting their machine code (`core/src/chunk/exelogic.cpp`): reads of
  flag, item and difficulty storage are answered from the running game, and calls to "add a reply" are collected. It
  understands only the instructions those routines use and stops, with a line in the log, on anything else. The reply
  and goodbye routine lists are indexed by the conversation's character and are of one size; a 0 in either is a slot
  the program never fills (a character with nothing there).
- **Text** some mechanics show that the original keeps in its program (for example the words a puzzle shows when a
  round ends): the packager finds where each piece lies, by the shape of the text (a format pattern with so many
  number places, a word without spaces) or by its place beside a name the game's scripts also use, never by its
  wording, and the engine reads it from the packaged program at run time.

A program whose code is scrambled by a copy-protection wrapper cannot be read for reply logic; it is then kept only if
the engine reads text from it, and no attempt is made to undo the wrapper (a supplement may give its reply logic as a
table; next section). A plain program with no reply logic in it
(game 12's) is kept the same way. Such text is placed in the program's data only, which the wrappers leave plain; a
rule marked "wide" counts bytes above 127 as letters (game 14's money sign is the euro of its code page).

## Supplement files

A supplement file (`.krolsup`) is JSON: `{"format": "krolmeister-supplement", "version": 1, "entries": [...]}`. Each
entry is `{kind, game, match, made_from, reply_logic}`: `kind` is `"reply-logic"`, `game` a game id, `match`
`{program, size, sha256}` the installed game program it is for (its file name, size and SHA-256 in lower-case hex), and
`reply_logic` the table. One file may hold several games' entries. The packager takes an entry only when the
installation's program gives no reply logic and the entry's game and program size and SHA-256 are the installation's;
it then writes the table into the manifest as `reply_table`, with `from`, `supplement` and `match` added.

Where the packager looks: first a file or folder the player chose (the `--supplements FILE-OR-FOLDER` option, or the
window's **Supplement file**); if that has no matching entry it says so and goes on to every `.krolsup` file in its own
folder (the one its program is in; run from source, the `krolmeister-package` folder) and the folders up to three
levels below. A game that needs reply logic from a supplement, with none found, is not packaged.

The table, `{storage, texts, replies, goodbyes}`:

- `storage`: `{"flags": {count}, "items": {count, held, not_held}, "difficulty": {bytes}}`, each present when the
  routines test it. `held` and `not_held` are the values an item's slot holds (1 and 0; game 2: 2 and 1).
- `texts`: `"by-sound"` (the engine looks each line's text up by its sound name, games 6 to 11) or `"own"` (each line
  carries its `text`, games 1 to 5).
- `replies` and `goodbyes`: one routine per character slot, in the order of the program's tables; `null` for a slot
  the program never fills. A routine is `{random, lines}`. With `random` true it draws one random number (0 to 32767)
  before its tests. A reply routine offers every line that holds, in order; a goodbye routine offers the last line
  that holds, or none.
- A line: `{sound, scene, tests}` or `{sound, scene, any}` (and `text` with `"own"`). `tests` is a list that must all
  hold; `any` a list of such lists of which one must hold; neither means always.
- A test: `{"flag": N}`, `{"item": N}` or `{"difficulty": true}`, with `op` (`==`, `!=`, `<`, `<=`, `>`, `>=` comparing
  as signed numbers, `<u`, `<=u`, `>u`, `>=u` as unsigned) and `value`; or with `and` (a mask) and `op` `==0` or `!=0`.
  The value compared is the stored value's low `bytes` bytes (default 4), sign-extended when `extend` is `"sign"`, then
  its low `size` bytes (default 4). A random test is `{"random_mod": N, "in": [...]}`: the number drawn, modulo N, is
  one of those.

## Disc images

The packager also reads a game straight from its discs: ISO 9660 images (2048-byte sectors, or raw 2352-byte sectors
in mode 1 or 2, with or without 96 bytes of subchannel), a cue sheet or MDS description whose first track is data,
Joliet names, and InstallShield archives (version 6 on), each file checked against the MD5 the installer recorded.
Discs may be given inside a `.zip` or `.7z`. Only true disc images and true installation folders are sources.

## Checking a package

`verify_package` re-reads every member and checks it against the manifest (present, stored, same size and CRC-32, and
nothing unlisted). The core does not check CRCs when it opens a package.
