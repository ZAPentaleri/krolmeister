# Architecture

How Krolmeister is put together, for developers: its parts, how data flows from a player's copy of a game to a
picture on screen, the build and its versions, and the rules that keep every platform alike.

## The parts

| Part | Language | Where | What it does |
|---|---|---|---|
| Extractor | Python 3 | `krolmeister-extract/` | Reads and writes the games' data formats byte for byte. A library, with a command line for unpacking and repacking |
| Packager | Python 3 (Windows) | `krolmeister-package/` | Finds a game on a computer or reads its disc images, recognizes it and its engine, and writes one package file |
| Core | C++20 | `krolmeister-engine/core/` | The engine: reads a package, runs the game, and gives a picture, sound and the state of play. No platform code |
| Android client | Kotlin, C++ (JNI) | `krolmeister-emu/platforms/android/` | The app: a library of packages, the game in a view, touch and mouse controls, saved games |
| Windows client | C++ (Win32) | `krolmeister-emu/platforms/windows/` | One program: a dialog of packages, the game in a window or full screen |
| Browser client | JavaScript, C++ (WebAssembly) | `krolmeister-emu/platforms/web/` | One web page that runs the core in a worker |
| Tools and tests | C++, Python | `krolmeister-engine/core/tools/`, `krolmeister-engine/tools/` | Command-line runners of the core, the checks and the spec generators |
| The NEO editor and demos | JavaScript, Lua | `krolmeister-neo/` | The editor for new games (NEO) and the three demo games (see [neo-design.md](neo-design.md)) |

Nothing of any game is in the repository. A player's own copy is turned into a package, and every client reads
that package where it lies.

## From a copy of a game to a picture

```text
installation or disc images
        │  krolmeister-package: recognize the game and its engine, copy its files unchanged
        ▼
package (.krolpkg: an uncompressed ZIP with manifest.json)
        │  core: GamePackage (zip, manifest) → Resources (archives, loose files, by name)
        ▼
engine (game::Engine for chunk games, lua::LuaGame for scripted games)
        │  tick(ms): runs the game's logic, composes a 640×480, 800×600 or 1024×768 RGBA picture
        │  mixer().mix(): stereo 16-bit samples, pulled by the platform's audio thread
        ▼
client: shows the picture scaled to its window, plays the sound, passes the pointer and keys back
```

### The core's layers

| Layer | Files | Role |
|---|---|---|
| Byte sources | `base/`: `bytes.h/.cpp`, `platform_posix.cpp`, `platform_windows.cpp` | `Reader`: random-access bytes. The core reads everything through it, so each platform decides where bytes come from (a file descriptor on Android, a mounted file in the browser). Fixed-width little- and big-endian accessors |
| Containers | `archive/zip.h/.cpp`, `base/json.h/.cpp`, `archive/package.h/.cpp` | The package: uncompressed ZIP (with ZIP64), its manifest |
| Archives | `archive/`: `ciftree.h/.cpp`, `lzss.h/.cpp` | The games' archives and their compression (see [data-formats.md](data-formats.md)) |
| Media | `media/`: `media.h/.cpp`, `bink1.cpp`, `bink2.cpp`, `vorbis.c` (stb) | Pictures (PNG, TGA, raw pixel rows), HIS sound (PCM, Ogg Vorbis), AVF video, Bink 1 and Bink 2 video with their sound |
| Shared by the engines | `game/` | Resources by name, the mixer, awards, drawing, the record reader, typefaces |
| The chunk engine | `chunk/` | `Engine` (`chunk/engine/`), records (`chunk/records/`), puzzles (`chunk/puzzles/`), text, the phone, reply logic, saves |
| The scripted engine | `lua/` | `LuaGame`, the bridge to Lua (`luagame.cpp`), the engine's own Lua (`lua/prelude/`, `lua/framework/`, compiled into the program), physics (`physics.cpp`), shared math |
| NEO | `neo/` | `NeoGame`, the engine for new games, and its runtime's Lua (`neo/runtime/`); only in the NEO and MONO flavors |
| Opening a game | `client/` | The engine made for a package's kind of game, the same in every client |
| Input | `input/` | Touch turned into a mouse (`touch.cpp`); the keyboard shared by every platform (`keyboard.cpp`) |
| Third-party | `third_party/` | Lua 5.1.5, Box2D 2.0.1, FDLIBM 5.3, stb readers, open stand-in typefaces. Each keeps its license; local changes are marked in the source |

The two engines share the resources, media, text and mixer layers. A client asks which kind a package is
(`LuaGame::isLuaGame`: the main archive holds a compiled Lua start-up script) and makes one or the other.

### One frame

A client calls, once a frame, with the real time since the last:

1. `pointer(x, y, buttons)` and the keys and text that came in (see
   [input-and-presentation.md](input-and-presentation.md));
2. `tick(ms)`: the game advances by that much time and composes its picture;
3. it shows `screen()` (a `Surface`: 32-bit pixels, bytes in memory order R, G, B, A).

Sound is pulled separately: the platform's audio callback calls `mixer().mix(out, frames, rate)` from its own
thread; the mixer locks its own state. The only other thread the core starts is the one that makes the next scene's
video ready ahead of time (`Resources::prepareVideo`), which the WebAssembly build leaves out.

## Determinism

A game played from the same state with the same moves goes the same way on every platform. This is what lets a
recorded route be checked on Android, Windows and in the browser alike, and it is kept by four rules:

- **Chance** is a `std::mt19937` seeded by the engine (by a random device in play, by a fixed seed in tests). It is
  turned into ranges by `krol::UniformInt` (`core/src/base/random.h`), which deals exactly as LLVM's libc++
  `uniform_int_distribution` does: the range's size in a 32-bit type (or wider if the type is), the fewest bits that
  hold it taken from the low bits of one draw, drawn again while out of range. The standard library's own
  distribution differs between vendors, so it is never used.
- **Math** that can differ between platforms is the engine's own. The scripts' `math.sin`, `cos`, `tan`, `asin`,
  `acos`, `atan`, `atan2`, `exp`, `log`, `log10`, `pow`, `sinh`, `cosh`, `tanh` are FDLIBM 5.3, compiled with
  floating-point contraction off; Lua's own arithmetic and Box2D are compiled the same way (`KROL_SAME_MATH`).
- **The scripts' `math.random`** is the engine's generator, not the C library's.
- **Nothing that decides play reads the clock of the device**: the local time is given to the scripts only to show
  when a game was saved.

## Saved games

Each engine writes its own format, which is not the originals' (see [chunk-engine.md](chunk-engine.md) and
[scripted-engine.md](scripted-engine.md)). A client gives the engine a store of named saves; the clients' store formats
are in [clients.md](clients.md).

## Versions and builds

One version number, `X.Y.Z`, is shared by every client and kept in `krolmeister-emu/version.properties`. Clients are
built only by `krolmeister-emu/tools/build_clients.py`, which raises the number once and builds the clients named:

| Client | Built by | Result |
|---|---|---|
| `android` | Gradle in `krolmeister-emu/platforms/android` (Android SDK 37, NDK r30, CMake 4.1.2; Java 17) | `../builds/android/Krolmeister-X.Y.Z-android.apk` (signed release, arm64-v8a; Android 9 and later); with `--android-debug` also `Krolmeister-X.Y.Z-android-debug.apk` (tests only) |
| `android-neo` | as `android`, in the NEO flavor (`-PkrolFlavor=NEO`) | `../builds/android-neo/Krolmeister-X.Y.Z-android-neo.apk`, the Android app for NEO games alone |
| `web` | the `emscripten/emsdk:6.0.12` container (`krolmeister-emu/platforms/web/build-in-container.sh`) | `../builds/web/Krolmeister-X.Y.Z-web.html`, one file, and the same as separate files |
| `web-site` | the same container | `../builds/web-site/Krolmeister-X.Y.Z-web-site/`, the player of the project's web site (the browser client's engines; the NEO player, NEO alone, in its `neo/`) |
| `web-authoring` | the same container | `../builds/web-authoring/Krolmeister-X.Y.Z-web-authoring/`, the player the NEO editor opens (never a player release) |
| `windows` | Visual Studio Build Tools 2022 (`krolmeister-emu/platforms/windows/build.cmd`) | `../builds/windows/Krolmeister-X.Y.Z-windows.exe`, one program |
| `windows-neo` | the same, in the NEO flavor | `../builds/windows-neo/Krolmeister-X.Y.Z-windows-neo.exe`, the Windows player for NEO games alone |

A change to `krolmeister-engine/core/` touches every client. The patch number rises with every build.

The command-line tools (`krolrun`, `krollua`, `krolassets`, `kroltouch`, `krolreplies`, and `krolneo` with NEO) are
built for Windows by `krolmeister-emu/platforms/windows/build.cmd`, for Node by the container build, and for each
Android ABI by `gradlew buildCMakeDebug`; none of these raise the version.

## Rules the code keeps

- **No game knowledge in the engine.** The engine holds no record type numbers, game titles or scene numbers. The
  package's manifest says which mechanic each record type number means, which channels carry voices, music and
  effects, which pointer shapes are arrows, which scenes are the face of a device, and so on. A game is never
  recognized by its title in the engine.
- **Game content stays in the player's copy.** Text that an original keeps in its program (a puzzle's words, a
  cheat dialog's labels) is read at run time from the program in the player's package, at the place the manifest
  gives; it is written nowhere in the project.
- **Every open point is listed.** Behavior not settled against an original is listed in
  [OPEN_QUESTIONS.md](../../OPEN_QUESTIONS.md).
- **Each source file of the project's own** begins with the line `Part of the Krolmeister Project (2019-2026).` in its
  language's comment form.
