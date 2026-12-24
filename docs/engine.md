# The engine

What the engine runs, how to build it and the clients, and its command-line tools for checking and testing, for
contributors. The engine is a portable C++ core in `krolmeister-engine/core/` that runs the games; each client (Android,
Windows, browser) is a thin shell around it. For playing, see the client guides.

## Two kinds of game

| Kind | Games | How the engine runs them |
|---|---|---|
| Sikes, the chunk engine (chunk scripts) | Secrets Can Kill to The Phantom of Venice (games 1 to 18), and the earliest form of the engine | The game's scenes are lists of action records. The engine recognizes each kind of record by the name the package gives it, and runs it as the original engine did. Story-dependent replies in games 1 to 11 come from the game's own program, which the package carries |
| Christensen, the scripted engine (Lua scripts) | The two Dossier games, Secrets Can Kill Remastered, and The Haunting of Castle Malloy to Sea of Darkness (games 19 to 32) | The game's logic is compiled Lua 5.1. The engine runs those scripts, and supplies in Lua and C++ what the original program supplied: the interface, records, sound, video, physics and so on |

Where the games of one engine differ, the engine is told by named **behavior switches** (features and layouts), never
by the game's title. They are in the game feature table, `core/data/game-features.json`, built into every client and
test tool when the build is configured; the engine finds the game there by its canonical number when the package is
opened (`src/base/game_features.h`). A change to a title's switches is a change to that file and a new build: packages
need not be made again. A package may lay a table of its own over the built-in one, in its manifest's `game_features`
(the same form; the packager writes it empty), to change its game's switches; see
[package-format.md](spec/package-format.md), "Behavior switches". `python tools/game_features.py TITLE` (or `PACKAGE.krolpkg`) prints
a title's switches as the engine resolves them, and `krolassets <package> --switches` prints the engine's own.

Both kinds show the game as the original did (the classic view). The Android client also has a modern view for the
main-series games, which adapts the same game to a phone.

## How faithful it is

The engine is written from scratch and emulates the original engines' behavior. Where the original's behavior is
known from its data, its scripts or by watching it run, the engine follows it. What is open is listed in
[OPEN_QUESTIONS.md](../OPEN_QUESTIONS.md).

Some things the engine does for its own reasons affect play:

- **Chance and math are the same on every platform.** The scripts' `math.random`, sine, cosine, powers and the
  like, and the physics, give the same answers on Android, Windows and in the browser. A game played on
  one therefore goes the same way on another, which is what lets a recorded run be checked everywhere.
- **Bonus Edition Content** is shown by default and can be switched off by the player.
- **Text** has three choices, for all games or a game of its own: **Original** (the default), the games draw their
  text as the originals did, hard-edged at most sizes; **Smoothed**, every letter is drawn with soft edges; **Native
  resolution**, the same words in the same places, sizes and colors, laid out exactly as at the game's own resolution,
  drawn again at the resolution of the screen the game is shown on, so that they stay sharp when the picture is
  enlarged. The engine draws the frame as in the original look and keeps each letter with the picture it is drawn into
  (carried along when that picture is laid on another); the client asks for the frame at its own size
  (`game/native_text.h`), and where a letter still shows, its points are given back as they lay under it and the letter
  is drawn over the enlarged frame from its outline, grid-fitted at the larger size. A point the game has covered since
  keeps what covers it, so pictures drawn over text still cover it. A letter in a picture that is enlarged or blended
  by the game itself (a scene drawn at its own size and laid on the screen enlarged) stays as the game drew it. The
  setting changes only the games whose text is set in typefaces (16 to 27, 01R, D01, D02 and the earliest form of the
  engine); the others' letters are pictures (the games' own bitmap fonts), which stay in the frame as the game draws
  them. NEO games draw their text smoothed unless the original look is chosen.

### The sound-library games' settings

Games 1, 2 and the earliest form of the engine mix their sound through a library their programs ship. Each of these
games has two settings of its own, offered only for them in every client:

- **Volume drift on the set-up page** (off by default). The originals cut each volume to a whole number as their set-up
  page is left, so a volume can come back one lower at each visit. On, the engine emulates that; off, it keeps each
  volume where the player set it.
- **Audio quality** ("As the original" by default). As the original: the library's own output, 8 bits at 22,050
  samples a second, each sample held over the device's frames, with the library's clipping and roughness.
  Cleaner: the same sounds and volumes, mixed at the device's own rate.

On Android they are under "This game" in the settings opened from the game; on Windows under "Settings of the
chosen game" (kept in krolmeister.ini with the game); in the browser beside the game's other settings, once the
game has been opened there. A change takes effect when the game is next begun (on Android, also on returning to
the game).

## Layout

```text
krolmeister-engine/
  core/                 the engine: no platform's code
    data/               the game feature table (game-features.json): each title's behavior switches
                        and the fingerprints of the released games' compiled scripts (script-fingerprints.txt,
                        made by tools/script_fingerprints.py; src/lua/script_check.h)
    src/base/, src/archive/, src/media/
                        bytes and files, archives and packages, pictures, sound and video decoding
    src/game/           what both engines use: sound mixing, awards, the record reader, drawing, resources, typefaces
    src/chunk/          the Sikes engine: records, puzzles, text, the phone
    src/lua/            the Christensen engine: luagame.cpp and the engine's own Lua (prelude/, framework/)
    src/neo/            NEO, the engine for new games, and its runtime's Lua (runtime/)
    src/client/         opening a game, the same in every client
    src/input/          touch translated into a mouse and keys
    src/testaids/       the test aids, only in the build for tests
    tools/              command-line tools (below)
    third_party/        Lua 5.1.5, Box2D 2.0.1, FDLIBM, stb readers, the stand-in typefaces
  tests/                tests worked out from each game's own data (testing.md), and the NEO test games
  tools/                the build for tests, the checks of a title, NEO's tools, the spec generators
  docs/                 every puzzle mechanic described
krolmeister-emu/
  platforms/android/    the Android app
  platforms/windows/    the Windows client, and the command-line tools built for Windows
  platforms/linux/      the Linux client
  platforms/desktop/    what the Windows and Linux clients share (settings, saved games, a game being played)
  platforms/web/        the browser client, and the command-line tools built for Node
  tests/                drivers of the clients themselves (client_harness, emulator and browser runs)
  tools/                building the clients
  version.properties    the version shared by every client
```

## Building

**Every client at once** (the usual way): from `krolmeister-emu`,

```sh
python tools/build_clients.py android web windows linux
```

It raises the shared version once, builds each client named, and writes them to `builds/`, beside the repository
folder, as `Krolmeister-X.Y.Z-android.apk` (the signed release; see [client-android.md](client-android.md)),
`Krolmeister-X.Y.Z-web.html`, `Krolmeister-X.Y.Z-windows.exe` and `Krolmeister-X.Y.Z-linux`. The other builds are named the same way:
`android-neo`, `web-site`, `web-authoring` and `windows-neo`. Name only the clients a change touches; a change to the
core touches them all. `python tools/build_clients.py --links` prints where the latest of
each is.

What each needs:

| Client | Needs |
|---|---|
| Android | Java 17 or later, Android SDK platform 37, NDK r30, CMake 4.1.2 |
| Browser | Docker, with the `emscripten/emsdk:6.0.12` image |
| Windows | Visual Studio Build Tools 2022 (its compiler, CMake and Ninja) |
| Linux | GCC 9 or later, CMake 3.16 or later, and the X11 headers (`libx11-dev`, `libxext-dev`); on Windows, in WSL (Ubuntu, or the distribution `KROL_WSL_DISTRO` names). See [client-linux.md](client-linux.md#building) |

**The build for tests.** The command-line tools (`krolassets`, `kroltouch`, `krolreplies`, `krolrun`, `krollua`) exist
only in a build with the CMake option `KROL_TEST_TOOLS` on, which also builds the engine's test aids (the named points
and texts, the solving and the facts that krolrun's `tap @NAME`, `solve` and `facts` use; `core/src/testaids/`, switch
`KROL_ENGINE_QUERY`, see `core/src/testaids/query.h`; the chunk engine's pointer sheet and outline album; the Lua
engine's scene jumps and self-play, `LuaGame::debugScene` and `debugAuto`, and the prelude's test-aid parts 81 and 87,
which a client's joined prelude leaves out; the Android app's `debug_scene`) into the core and everything on it. A
client for players (`krolmeister-emu/tools/build_clients.py`, `build.cmd` without `--test-tools`, the container build
without `KROL_TEST_TOOLS=1`, Gradle without `-PkrolTestTools=true`) is built with it off and has neither. A build for
tests also has NEO's authoring aids (`KROL_AUTHORING`, [clients.md](spec/clients.md): the NEO editor's link to a game
playing), which `krolneo --author` and `--serve` use; a client for players has none of them either. The one entry point,
from `krolmeister-engine`:

```sh
python tools/build_test_tools.py [windows] [web]
```

| For | Leaves |
|---|---|
| Windows (default; `krolmeister-emu\platforms\windows\build.cmd --test-tools`) | `build-dirs/windows/dist-tests/` (beside the repository folder): `krollua.exe`, `krolrun.exe`, `krolassets.exe`, `kroltouch.exe`, `krolreplies.exe`, `krolneo.exe` (NEO games; [neo-package-format.md](spec/neo-package-format.md)), and `Krolmeister.exe` with the test aids |
| Node (`web`; the container build with `KROL_TEST_TOOLS=1`) | `build-dirs/web/dist-tests/`: each tool's `.js` and `.wasm` |
| Android (Gradle, `gradlew buildCMakeDebug -PkrolTestTools=true` in `krolmeister-emu/platforms/android`) | the tools for each phone ABI |

The flavor is set by the core's CMake options `KROL_EMULATION` (the chunk engine and the scripted engine) and `KROL_NEO`
(NEO), both on (MONO) unless a build says otherwise: `build.cmd` takes `KROL_FLAVOR=EMU` or `NEO` from the environment
and builds such a flavor in folders of its own (`build-emu`, `dist-neo`, ...); the Android app is MONO unless Gradle's
`-PkrolFlavor=EMU` or `NEO` says otherwise ([Flavors](client-android.md#flavors)). A flavor builds only its own engines
and tools; NEO's code is never in an EMU build.

`tools/load_check.py` and `tools/start_check.py` take their tools from `dist-tests`. `build.cmd` stops with a message if
one of the tools it replaces is still running (a test or a replay holding it).

## Command-line tools

### krolassets

Checks the asset side of a package: decodes a spread of everything in it and reports failures.

```sh
krolassets <package> [--all] [--sample N]
krolassets <package> --switches
```

With `--switches` it prints only the game's behavior switches as the engine resolves them (`feature NAME`, `layout NAME VALUE`).

### kroltouch

Runs scripts of touches through the touch-to-pointer translation and checks the pointer and buttons that come out.

```sh
kroltouch <script>...
```

### krolreplies

Checks the reply logic of games 1 to 11: runs a game program's reply routines on test cases, or compares a reply
table (a supplement's) with the routines it stands for, over many seeded states.

```sh
krolreplies <package> --program <scenarios>
krolreplies --reply-compare GAME TABLE PROGRAM [--states N] [--seed S] [--entry ID]
```

### krolrun (chunk games)

Runs a game without a screen, from a script, and saves pictures. Exits with 0 if every `expect` held.

```sh
krolrun <package> <output folder> <script file>
```

A script is a list of lines such as `wait MS`, `tap X Y`, `tap @NAME` (a place the running puzzle names),
`move X Y`, `take N` (an item in hand), `scene N`, `flag N V`, `shot NAME`, `expect screen menu`, `settle`,
`solve`, `explore SECONDS [SEED]` (the automatic player) and `facts` (what every record waits for and brings
about). The full list is at the top of `core/tools/krolrun.cpp`.

### krollua (scripted games)

```sh
krollua <package> play SECONDS OUT [EVERY_MS [click X Y AT | move X Y AT | type TEXT - AT | key CODE - AT | goto SCENE FLAGS AT | auto - - AT]...]
krollua <package> sweep [SECONDS]
krollua <package> serve
krollua <package> replay ROUTE [OUT [EVERY]]
```

| Mode | What it does |
|---|---|
| `play` | Runs the game unheard for so long, doing those things at those times, and saves its screen every so often. `auto` lets the tool play Lights, Camera, Curses by itself |
| `sweep` | Goes to every numbered scene in turn and prints what the log says of each |
| `serve` | The game driven by another program, one command a line on standard input (`tick MS`, `click X Y`, `up X Y`, `down X Y`, `key CODE`, `type TEXT`, `lua CODE`, `shot FILE`, `quit`) |
| `replay` | Plays a recorded route again and checks that the game says exactly what it said when recorded |

Settings by environment:

| Variable | Effect |
|---|---|
| `KROL_SAVES=FOLDER` | where players and saved games are kept |
| `KROL_ROUTE=FILE` | with `serve`: record everything done, as a route for `replay` |
| `KROL_REPLAY_SCENES=1` | with `replay`: print each scene as it is entered |
| `KROL_BONUS=0` | play with Bonus Edition Content off |
| `KROL_TEXT_LOOK=original\|smoothed\|native` | play with that text setting (also krolrun; `KROL_SMOOTH_TEXT=1` is smoothed); the original look unless set |
| `KROL_SHOT_SCALE=N` | save every picture N times larger (2 and up), enlarged smoothly as a client shows it, with native-resolution text drawn at that size (also krolrun) |
| `KROL_PROFILE=1` | with `play`: print where the time went |

The tool looks for the stand-in typefaces in a folder `fonts` where it is run (a copy of `core/third_party/fonts`).

## Watching the app on the emulator

`python krolmeister-emu/tests/announce.py start "..."` and `end "..."` say aloud when a test is about to drive the app
on the emulator, so someone can watch.

## Saved games

Each client keeps saved games in its own place (see the client guides). The Windows and browser clients share one
file format, `NAME.krolsave`, so a game saved in one goes on in the other. Krolmeister's saves are its own format;
the original games' `.SAV` files are not read or written, and Krolmeister's save format can change between versions.
