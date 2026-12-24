# Krolmeister

> **Under active development.** Krolmeister is new and changing quickly. Known problems are listed in this
> repository's [issues](https://github.com/ZAPentaleri/krolmeister/issues), and fixes for them are coming shortly in
> a new release.

## ⬇️ [Download the latest release](https://github.com/ZAPentaleri/krolmeister/releases/latest)

## ▶️ [Play in your browser](https://zapentaleri.github.io/krolmeister/play/)

The Android app, the Windows program, the Linux program, the browser page and the packager are on the release page,
under **Assets**.
The browser player on the project's web site plays the same packages with nothing to download but the packager: the
package is read from your own computer, never uploaded.

Krolmeister is an engine for HeR Interactive's Nancy Drew point-and-click adventure games (the titles made before the
series moved to Unity), written from scratch so that they can be played on Android, on Windows, on Linux and in a web
browser.

It contains none of the games. You supply your own copy; the packager turns it into a single file, a package
(`.krolpkg`), that every client opens.

**To use it, start with the guide in [docs/README.md](docs/README.md).** In short:

1. Download the packager and a client from this repository's Releases page on GitHub: the Android app (`.apk`), the
   Windows program (`.exe`), the Linux program (`-linux`) or the browser page (`.html`). The packager comes as two
   Windows programs and one Linux program (`krolmeister-package-linux`), with the supplement `reply-logic.krolsup` to
   keep beside them.
2. Run the packager on the computer where your game is installed (or on its disc images) to make a `.krolpkg` file. See
   [docs/packager.md](docs/packager.md).
3. Open that file in the client. Each client's guide is in [docs/](docs/README.md).

The repository also holds NEO, Krolmeister's engine for new games, with the NEO editor (which runs in a browser) and
three demo mysteries made with it; see [docs/README.md](docs/README.md#neo-new-games).

**NEO is in early alpha.** It is released as it stands, for anyone who wants to try it, but it does not support every
feature a game maker would expect, and its package format, editor and engine interface can change between versions.

## State of the project

This is version 0.35.17; the first public release was 0.35.2. Every client carries the same version number. Each game's
state of play is listed in the Games table of [krolmeister-engine/README.md](krolmeister-engine/README.md#games).

The games run on two engines: **Sikes**, the chunk engine, for the games whose logic is in chunk scripts (Secrets Can
Kill to The Phantom of Venice), and **Christensen**, the scripted engine, for the games whose logic is in Lua scripts
(the Dossier games, Secrets Can Kill Remastered, and The Haunting of Castle Malloy to Sea of Darkness). What differs
from one game to another within an engine is listed as named features in a table built into the engine
(`krolmeister-engine/core/data/game-features.json`); see [docs/engine-families.md](docs/engine-families.md).

Every game in the Games table is nominally supported, and every one has been played from a new game to the credits by
the project's self-play tools, every puzzle solved by play. The table says which of those runs were replayed the same
way on this version, and which games a person has played through.

None of this has been compared in full with the original games. What has not been confirmed is listed in
[OPEN_QUESTIONS.md](OPEN_QUESTIONS.md).

The clients:

- **The Android client** (Android 9 and later): a signed app (MONO: the original games' packages and NEO games), a
  library of your packages, touch controls (or a mouse and keyboard), the classic view and an experimental modern view.
- **The Windows client**: one program file, keyboard and mouse, the classic view.
- **The Linux client**: one program file for x86-64 desktops (X11, or Wayland through XWayland), keyboard and mouse,
  the classic view.
- **The browser client**: one web page, opened from the disk or served locally, keyboard and mouse, the classic view.

**On a Mac**, play in the browser: the [browser player](https://zapentaleri.github.io/krolmeister/play/) on the
project's web site, or the browser page from a release. The packager runs on Windows and Linux, so make the package
on one of those. A native Mac client is planned for later review
([issue #94](https://github.com/ZAPentaleri/krolmeister/issues/94)).

The Dossier games are played in the classic view only, in every client.

## What is in this repository

| Folder | What it is |
|---|---|
| `krolmeister-extract/` | A Python library that reads and rewrites the games' data files, byte for byte |
| `krolmeister-package/` | The packager: a Windows and Linux tool that finds an installed game, or reads its disc image, and makes a package from it |
| `krolmeister-engine/` | The engine: a portable C++ core, its command-line test tools, the tests and the engine's own docs |
| `krolmeister-emu/` | The emulators: the clients for each platform (Android, Windows, Linux, the browser) and their build scripts |
| `krolmeister-neo/` | NEO, for new games: the NEO editor and the three demo games |
| `site/` | The project's web site (front page, web player, editor and demos), published to GitHub Pages by `.github/workflows/pages.yml` |
| `docs/` | The guide to using each part: the packager, the extractor, the engine and its tools, and each client (start at `docs/README.md`) |
| `docs/spec/` | The implementation specification: every file format, data layout and behavior the engine emulates, in enough detail to understand the project or build it again |
| `OPEN_QUESTIONS.md` | What has not been confirmed against an original game, and the known differences |

Inside `krolmeister-engine/`:

```text
core/                  the engine and its command-line test tools; no platform's code
tests/                 tests worked out from each game's own data (puzzle scripts, link tests, scene sweeps, save
                       fidelity, the planner's route to the credits) and the NEO test games (neo-sample, neo-kit);
                       see docs/testing.md
tools/                 building the test tools, the checks (certify, smoke floor, load and start checks), the spec generators
docs/                  what each puzzle does
```

Inside `krolmeister-emu/`:

```text
platforms/android/     the Android app
platforms/windows/     the Windows client, and the test tools built for Windows
platforms/linux/       the Linux client
platforms/desktop/     what the Windows and Linux clients share: settings, saved games, a game being played
platforms/web/         the browser client, and the test tools built for Node
tests/                 drivers of the clients themselves (client_harness, the emulator and browser runs)
tools/                 building every client
version.properties     the version shared by every client
```

## Design principles

These are the rules the project is built by.

### What is supported

- Only the games made before the series moved to Unity.
- Android 9 or later, Windows, Linux (x86-64), and current web browsers (on a Mac, the browser player).

### Original code only; nothing proprietary is shipped

- The engine is written from scratch and emulates the original engines' behavior. It contains only original code, plus
  free and open-source libraries it depends on.
- It emulates the engines, not particular games. No game data, text or art is in this repository or in the clients.
- A game reaches the engine as a package the player makes from their own copy.
- Text that an original game keeps inside its program is game content too: it is taken from the player's copy and
  written nowhere here.
- ScummVM is used as a reference for understanding the data formats. No code is copied or translated from it.

### Faithful to the originals

- Where a game's data carries its logic, the engine runs that logic. Where the original engine supplied a behavior
  itself, that behavior is rebuilt to act exactly as the original did.
- Each kind of puzzle or mechanic is built once and shared by every game that uses it. The package tells the engine
  which is which, because the originals numbered them differently from game to game.
- Anything not confirmed against an original game is listed in [OPEN_QUESTIONS.md](OPEN_QUESTIONS.md) until it is
  settled.
- Whatever an original lets a player reach, its hidden menus and its Bonus Edition content included, is reachable in
  Krolmeister too.

### One engine, many platforms

- The core is portable C++ and holds all the game logic. A platform is a thin shell around it, in a folder of its own.
- A game plays the same way on every platform: chance and math are the engine's own, the same everywhere.
- Bink video (both generations) and its sound are decoded by the engine's own decoders, written for this project; no
  library is used for them.
- The scripted games' scripts are run by Lua 5.1 (Lua.org, PUC-Rio), under the MIT license; their physics by Box2D 2.0.1
  (the zlib license); their math by FDLIBM (Sun's notice).
- The scripted games ask Windows for typefaces they do not carry. Open ones stand in for them: DejaVu Sans (for Verdana;
  the DejaVu and Bitstream Vera license), Wine's Tahoma (for Tahoma; the GNU LGPL 2.1), Arimo (for Arial; the SIL Open
  Font License) and TeX Gyre Cursor (for Courier; the GUST Font License). Each license is beside its files in
  `krolmeister-engine/core/third_party/fonts/`.
- The clients have one version number between them.
- The project is written in American English.

### Two ways to play

- The classic view shows each game as it was. The modern view, experimental and in the Android client only, adapts the
  same game to modern control styles and screens, styled to the era the game belongs to.
- The engine sees a pointer with two buttons and a keyboard, and nothing else. Every other way of playing is turned into
  that, so each original action has one equivalent however the game is controlled.
- Sound levels and closed captioning work the same way in every game, and the modern view draws every game's captions in
  one style the player sets.

## Building

See [docs/engine.md](docs/engine.md) for the engine and the clients, and [docs/packager.md](docs/packager.md) for the
packager. In short, from this folder:

```sh
python krolmeister-emu/tools/build_clients.py android web windows linux
```

## Reporting problems

Report a fault, or a difference from the original game, on this repository's Issues page on GitHub. Say which client and
version (shown on each client's first screen), which game and where in it, and what happened against what you expected.
Please do not attach game files or packages: they hold the game's content.

Known differences and quirks are listed in [docs/README.md](docs/README.md#known-differences-and-quirks), and what has
not been confirmed against the original games in [OPEN_QUESTIONS.md](OPEN_QUESTIONS.md).

## License

Krolmeister is under the MIT license ([LICENSE](LICENSE)). The free and open-source parts it includes, each under its
own license, are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Credits

Krolmeister is the work of its copyright holder (see [LICENSE](LICENSE)) and Claude Code.

## Special thanks

- Carolyn Keene
- Wayne Sikes
- Peter Christensen
- The ScummVM Project
- Mike Lucyšyn ([@loinik](https://github.com/loinik))

## Legal

Nancy Drew is a trademark of its owners. This project is not affiliated with or endorsed by HeR Interactive. It contains
no part of any game.
