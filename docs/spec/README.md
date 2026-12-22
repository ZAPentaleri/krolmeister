# Krolmeister implementation specification

This folder describes Krolmeister as it is built, for developers who want to understand the project or build it
again from nothing: every file format it reads, every data layout, and the behavior it emulates. The guide in
[docs](../README.md) says how to use each part; this says how each part works.

Krolmeister is written from scratch. It emulates the behavior of the original Nancy Drew engines; where that behavior
is not settled against an original game, the engine follows the games' own data and scripts, or a reference reading,
and the point is listed in [OPEN_QUESTIONS.md](../../OPEN_QUESTIONS.md). A reimplementation that follows this
specification inherits those open points.

## Reading order

| Chapter | What it covers |
|---|---|
| [architecture.md](architecture.md) | The parts of the project, how data flows from a player's copy of a game to a picture on screen, the build, versions, and the rules that keep every platform alike |
| [package-format.md](package-format.md) | The package file (`.krolpkg`): its layout, its manifest, and how the packager recognizes a game and its engine |
| [data-formats.md](data-formats.md) | The games' own file formats: archives, compression, chunk files, pictures, sound, video, fonts, text tables |
| [chunk-engine.md](chunk-engine.md) | The engine for the games whose scenes are lists of action records: boot data, scenes, conditions, flags, values, timers, the clock, sound, drawing, input, the game's own screens, saved games |
| [chunk-records.md](chunk-records.md) | The kinds of action record those games use, named by mechanic, and what each does |
| [chunk-record-layouts.md](chunk-record-layouts.md) | The type number each form of the data gives each mechanic, and the byte layout of every action record and puzzle record (generated from the engine's code) |
| [scripted-engine.md](scripted-engine.md) | The engine for the games whose logic is compiled Lua: the scripts' world, streams, records, the interface, saving, physics |
| [scripted-engine-reference.md](scripted-engine-reference.md) | The scripted engine's interface item by item (generated from the engine's code) |
| [media-and-output.md](media-and-output.md) | Pictures and drawing, text and its markup, the sound mixer, video playback |
| [input-and-presentation.md](input-and-presentation.md) | The pointer and keys, touch turned into a mouse, the classic view and the modern view |
| [clients.md](clients.md) | The Android app, the Windows client and the browser client: how each drives the core and keeps saved games |
| [neo-package-format.md](neo-package-format.md) | NEO, the engine for new games: its package format, manifest, sketch scenes, Lua API, babble voice, puzzle kit, saves and test tool |
| [neo-kit.md](neo-kit.md) | The NEO puzzle kit: every stock puzzle as a preset of options over the base kind, and the kit's runtime files |
| [neo-design.md](neo-design.md) | The NEO design language: the tokens, components, icons and words shared by the NEO editor, NEO's in-game interface, the web player and the site, and how a game themes its interface |
| [tools-and-tests.md](tools-and-tests.md) | The command-line tools, the facts report, and the self-play aids |

The puzzles of game 11 are described mechanic by mechanic in
[puzzles.md](../../krolmeister-engine/docs/puzzles.md); [chunk-records.md](chunk-records.md) summarizes the puzzles and
points there where it says more.

## Two generated chapters

[chunk-record-layouts.md](chunk-record-layouts.md) and [scripted-engine-reference.md](scripted-engine-reference.md) are
written by scripts from the engine's source, so that they cannot drift from it:

```sh
cd krolmeister-engine
python tools/spec_layouts.py
python tools/spec_scripted.py
```

Each takes `--check`, which exits with 1 when the file it writes is out of date.

## Conventions

- **Numbers in data** are little-endian unless stated (chunk files' sizes and tags are big-endian).
- **`u8`, `u16`, `u32`** are unsigned integers of 8, 16 and 32 bits; **`s16`, `s32`** signed.
- **`name[n]`** is a text field of n bytes read up to its first NUL byte; n is 33 unless stated.
- **`rect`** is four 32-bit integers, left, top, right, bottom. In the data the right and bottom edges are
  inclusive; the engine adds one to each, so that a rectangle's width is right minus left. An all-zero rectangle is
  empty.
- **Scene numbers** are 16-bit; 9999 means "no scene". **Flags** are named by labels from 1000 up; -1 means "no
  flag". (A label is stored as the label itself; the engine takes 1000 off to index its table, and takes a number
  below 1000 as an index already.)
- **"The reference"** is the ScummVM project's Nancy engine, consulted for layouts and behavior and never copied.
  Where the engine departs from the reference because the games' data or the original's behavior requires it, the
  chapter says so.
- **The engines** are two: the chunk engine (named `sikes` in a package), for the games of chunk scripts, and the
  scripted engine (`christensen`), for the games of Lua scripts. What differs between the games of one engine is a
  named feature or layout, given for each title by the game feature table every client carries. The forms of the games' data, which the packager tells apart, are
  named for what sets each apart (`title_strings`, `index_table`, `raycast_maze`, `area_manager_script` and so on).
  See [engine-families.md](../engine-families.md).
