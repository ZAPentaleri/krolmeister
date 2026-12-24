# The Krolmeister guide

How to use each part of Krolmeister, for players and contributors: turning your own copy of a game into a package,
playing it on Android, Windows, Linux or in a browser, making new games with NEO, and the tools for building and
testing the engine.

Krolmeister contains none of the games. Everything here starts from a copy you own.

## The parts

| Part | What it does | Guide |
|---|---|---|
| The packager (`krolmeister-package`) | Finds an installed game, or reads its disc images, and writes one package file (`.krolpkg`) the engine can open | [packager.md](packager.md) |
| The extractor (`krolmeister-extract`) | A Python library and command line that take the games' data files apart and put them back together byte for byte | [extractor.md](extractor.md) |
| The engine (`krolmeister-engine/core`) | The portable C++ engine that runs the games, with command-line tools for checking and testing | [engine.md](engine.md) |
| The Android client | The app: a library of your packages, the games in the classic or the modern view, touch controls | [client-android.md](client-android.md) |
| The modern view's interface | The roles every game's buttons, dialogs and counters are reported by, for the modern view | [modern-ui-interface.md](modern-ui-interface.md) |
| The Windows client | One program file: a list of your packages, the games in a window or full screen, keyboard and mouse | [client-windows.md](client-windows.md) |
| The Linux client | One program file, as the Windows client: a list of your packages, the games in a window or full screen, keyboard and mouse | [client-linux.md](client-linux.md) |
| The browser client | A web page that plays a package from your computer, keyboard and mouse; also on the project's web site, ready to use (its **Play in your browser** link is at the top of the [README](../README.md)) | [client-browser.md](client-browser.md) |
| NEO and the NEO editor (`krolmeister-neo`) | The engine for new games, the browser editor that makes them, and three demo mysteries | [NEO: new games](#neo-new-games) |
| Testing tools | The checks and tests anyone can run on their own copy of a game, all worked out from the game's own data | [testing.md](testing.md) |

## How it works

The implementation specification, in [spec/](spec/README.md), describes every file format, data layout and
behavior the engine emulates, in enough detail to understand the project or build it again.

## Getting a game running

1. **Get the programs.** The packager (two Windows programs, one Linux program and the supplement
   `reply-logic.krolsup`) and the clients (the Android app, the browser page, the Windows program and the Linux
   program) are on this repository's Releases page on GitHub, or can be built from source (see [engine.md](engine.md) and [packager.md](packager.md)). The browser client
   can also be used straight from the project's web site, with nothing to download but the packager (see
   [The web site's player](client-browser.md#the-web-sites-player)).
2. **Make a package** from your copy with the packager: from an installation (a Steam copy, for example) or from
   the disc images of an older game. See [packager.md](packager.md).
3. **Open the package in a client.** Each client reads the package where it lies; nothing is uploaded or copied
   unless you copy it yourself (to a phone, for example).
4. **Play.** Your saved games are kept by the client (see each client's guide for where).

## Which games run

Krolmeister supports every Nancy Drew game made before the series moved to Unity: games 1 to 32 (Secrets Can Kill to
Sea of Darkness), Secrets Can Kill Remastered, and the two Dossier games. The Games table in the engine's own README
([krolmeister-engine/README.md](../krolmeister-engine/README.md#games)) gives the state of each, and the rest of that
README the state of every part. [OPEN_QUESTIONS.md](../OPEN_QUESTIONS.md) lists what has not been confirmed against
the original games. Which original engine each game runs on, and how sure that is, is in
[engine-families.md](engine-families.md).

A copy the packager cannot identify is still packaged; a client then lets you browse its files but not play it.

## Known differences and quirks

Some behaviors a player may notice. Each is either a known difference from the original or the original's own
behavior, kept as it was.

- **The pointer outside the view (a difference).** In games 20 to 25, Secrets Can Kill Remastered and the two Dossier
  games, the original tells the game's scripts that the pointer is nowhere when it leaves the game's view; Krolmeister
  reports the last point inside the view. No game has been seen to need it. See
  [Pointer and input](../OPEN_QUESTIONS.md#pointer-and-input) in OPEN_QUESTIONS.md.
- **Dossier: Resorting to Danger! (as in the original).** The band across the top of the picture where captions
  are written, 38 pixels of the game's height, takes presses from the start of the game, so a click there does not
  reach the scene behind it. Turn the view with the arrow keys, or click lower down.
- **Curse of Blackmoor Manor (as in the original).** Leaving a column's view while its stone is still sliding, before
  the sound ends, loses the column key just placed: it has left the inventory and the column has not taken it. The
  place where the key was found offers it again, so it can be fetched once more.
- **Volume drift in Secrets Can Kill and Stay Tuned for Danger (as in the original, off by default).** See
  [The sound-library games' settings](engine.md#the-sound-library-games-settings).
- **Views.** The Windows, Linux and browser clients show every game in the classic view, with a keyboard and a
  mouse. The Android client's modern view is experimental. The Dossier games have the classic view only.

## Settings that are the same in every client

- **Bonus Edition Content.** From Trail of the Twister (game 22) to Sea of Darkness (game 32), copies sold to those
  who preordered were Special or Bonus Editions: the same game with extras (games on Nancy's phone, an extra award,
  outtakes and more). Every copy holds the extras; Krolmeister shows them by default. Each client has a switch for
  all games and a choice for each game ("As for all games", "On", "Off"). The choice takes effect when a game is
  begun, in the games whose scripts ask for the Bonus Edition.
- **Captions, sound levels, text size** are the games' own options, set from each game's own menu, and kept by the
  client.
- **Text**: the original look (the default), smoothed, or native resolution (see [engine.md](engine.md)); and for the
  games that mix their sound through a library of their own, **volume drift** and **audio quality**: see
  [The sound-library games' settings](engine.md#the-sound-library-games-settings).
- **When Krolmeister is in the background**: pause the game (the default), pause the sound only, or keep playing.

## NEO: new games

NEO is Krolmeister's engine for new first-person mystery games over flat pictures, written for this project. Its
games are packages too (`.krolpkg`), and the Android, Windows, Linux and browser clients open them as they open the
original games' packages.

NEO is in early alpha: it does not support every feature a game maker would expect, and its package format, editor
and engine interface can change between versions.

- **The NEO editor** (`krolmeister-neo/editor/`) makes NEO games. It runs in a browser from its files alone: open
  `krolmeister-neo/editor/index.html`. Its guide is
  [krolmeister-neo/editor/README.md](../krolmeister-neo/editor/README.md).
- **The demos** (`krolmeister-neo/demos/`) are three short mysteries made with NEO: *The Escape Room at Larkmoor*
  (`larkmoor`), *The Sealed Floor* (`edelgrat`) and *The Northbound Mail* (`northbound`). To play one, pack its folder,
  `python krolmeister-engine/tools/neo_pack.py krolmeister-neo/demos/larkmoor`, and open the package in a client.
  The project's web site carries them too, with a player and the editor (`site/`; see
  [The web site's player](client-browser.md#the-web-sites-player)).
- **The format and the scripting interface** are in [spec/neo-package-format.md](spec/neo-package-format.md), the
  stock puzzles and their parts in [spec/neo-kit.md](spec/neo-kit.md), and the design language shared by the editor,
  NEO's interface and the site in [spec/neo-design.md](spec/neo-design.md).

## Versions

Every client carries the same version number, `X.Y.Z`, shown on its first screen; this release is 0.35.16. Builds are
named with it, for example `Krolmeister-0.35.16-windows.exe`.
