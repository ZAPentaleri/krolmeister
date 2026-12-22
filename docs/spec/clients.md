# The clients

Each client is a thin shell around the same core: it opens a package, makes the engine for it, calls it once a frame,
shows its picture, plays its sound, passes the pointer and keys, and keeps the saved games. How to use each is in
[client-android.md](../client-android.md), [client-windows.md](../client-windows.md) and
[client-browser.md](../client-browser.md).

## What every client does

1. **Open a package** in place (`GamePackage` over a `Reader` the platform gives: a file descriptor on Android, a file
   mounted in the browser's worker, a file on Windows and Linux). A package whose engine is unknown can still be browsed.
2. **Make the engine**: `LuaGame` if the package holds a compiled Lua start-up script, else `Engine`. For a scripted
   game, give it the stand-in typefaces (`setFont`, by kind) and a folder for its saves; give either the player's
   Bonus Edition Content choice before it starts.
3. **Each frame**: pass the pointer and keys, call `tick` with the real time since the last frame, and show the
   picture, scaled with its aspect kept. Every client gives `tick` at least 1 ms and at most 100 ms at a time: after a
   slow frame, or a game come back to after a while, the game's clock does not leap ahead.
4. **Sound**: an audio callback on the platform's audio thread pulls 16-bit stereo from `mixer().mix`.
5. **Saved games**: give the engine a store, and keep the game as it was when the player leaves (offered as Continue
   Game next time).
6. **Settings** the player chooses on a game's own set-up page belong to the player, not to a saved game; the client
   keeps them per game.
7. **The system's language**, for a NEO game of several languages (its first choice at a first start): given as a tag
   in `OpeningSettings.language` (Windows: the user's locale; Linux: `LC_ALL`, `LC_MESSAGES` or `LANG`, `en_US.UTF-8`
   given as `en-US`; Android: `Locale.getDefault()`; the browser: the worker's `navigator.language`, passed to
   `krolweb_open`).

## Android

`krolmeister-emu/platforms/android/`, a Gradle project (Kotlin, with the core built by the NDK's CMake for arm64-v8a,
and for x86_64 too in a build for tests or the emulator; Android 9 and later).

| File | Role |
|---|---|
| `app/src/main/cpp/jni_bridge.cpp` | The package browser's calls (archives, pictures, sounds, videos) |
| `app/src/main/cpp/game_bridge.cpp` | Running a game: the engine, its picture and sound (an output reopened when the system closes an idle one or its device goes away), the touch pointer, the keyboard, settings, saves, the modern view's facts and calls, and a watched run of the automatic player for tests |
| `MainActivity.kt` | The library: packages added by the system's file picker, read in place, listed in canonical order |
| `GameActivity.kt`, `Controls.kt`, `Modern.kt`, `Keyboard.kt`, `Insets.kt` | The game screen, its controls (placed against a description of the screen's free and covered areas, docked where there is room and drawn over the picture otherwise, in a theme), the modern view, the keyboard |
| `SettingsActivity.kt`, `Prefs.kt` | Settings, for all games and for each |
| `Saves.kt` | One file per package in the app's storage (`saves/SHA1-OF-ITS-LOCATION.krolsave`, the game as it was left) and a folder beside it (`.named`) for the games saved by name; written beside the old file first so a failed write loses nothing |
| `BrowserActivity.kt` | Browsing a package's archives, sounds and videos |

A real mouse and keyboard are passed as themselves; while a mouse is in use the steering pad steps aside.

Every client hands its keys to the shared keyboard (`core/src/input/keyboard`), which knows the keys still down: as the
window loses the focus (Android, Windows, Linux, the browser) or the game is paused (Android), the client asks it to let them
all go (`Keyboard::releaseAll`), so a platform that never reports a key's release leaves no key held in any engine.

## Windows

`krolmeister-emu/platforms/windows/krolwin.cpp`: one Win32 program needing nothing beside it, built with Visual Studio
Build Tools. It opens on a dialog (games played before, open a package, where the chosen game's saves go, its Bonus
Edition Content, settings, play). Settings are kept in `%APPDATA%\Krolmeister\krolmeister.ini`. While a game is played
its saves are worked on in `%LOCALAPPDATA%\Krolmeister\work\` and packed into one file, by default beside the package
(`NAME.krolsave`, the browser's format), whenever something new is in them and when the game is left. Alt+Enter or F11
switches between a window and full screen. Keyboard and mouse only; the classic view only.

`Krolmeister.exe PACKAGE` goes straight into a game; `Krolmeister.exe --play PACKAGE SECONDS --shot FILE.png
[--saves FOLDER]` runs a game unseen for a time and keeps its last picture (a test mode, only in a build
with the test tools, KROL_TEST_TOOLS).

What the Windows and Linux clients share apart from their windows, dialogs and sound is in
`krolmeister-emu/platforms/desktop/desktop.cpp`: the settings file and its lines, the games played and each one's own
settings, where a game's saves go, the `.krolsave` file and the working folder it is unpacked into and packed from, Clear
saved state, and a game being played (`Session`). Each client gives a game what is its own through
`Session::Platform`: its typefaces, the system's language, how a web link is opened, and where the DebugOutput boxes
are shown.

## Linux

`krolmeister-emu/platforms/linux/krollinux.cpp`: one program for x86-64 Linux, built with GCC and CMake
(`platforms/linux/build.sh`), needing beside it only the X Window System's libraries (`libX11`, `libXext`; a Wayland
desktop runs it through XWayland). Its C++ library is linked into it and the stand-in typefaces are put into it by the
build (`fonts.S`, a table of the files under `core/third_party/fonts` by name). It opens on a window of its own, drawn
by the client in the system's light colors with Tahoma's stand-in: the same games list, saved-games choices, per-game
settings and Settings page as the Windows dialog, with the same settings file
(`$XDG_CONFIG_HOME/Krolmeister/krolmeister.ini`, by default `~/.config/Krolmeister/`). While a game is played its saves
are worked on in `$XDG_DATA_HOME/Krolmeister/work/` (by default `~/.local/share/Krolmeister/`) and packed into the
`.krolsave` file as on Windows; `--home FOLDER` keeps all of it in one folder. The picture is put on the window through
X's shared memory where the display allows it. Sound goes through PulseAudio's simple interface (which PipeWire also
serves), else ALSA, each library opened as the program runs, at 44,100 frames a second in pieces of 1,024; with
neither, the mixer takes the game's clock. Files are chosen with `zenity` or `kdialog` when one is installed, else in a
list of folders and files the client draws. Keys reach the shared keyboard by their Windows numbers, from each key's
unshifted symbol; typed characters come from the input method (`Xutf8LookupString`); keys held repeat as presses alone,
as on Windows. As on Windows, a key pressed with Alt held reaches no game but F10, and Alt+Enter and F11 switch
between a window and full screen (`_NET_WM_STATE_FULLSCREEN`). A scripted game's copied text is offered as the
`CLIPBOARD` selection, and its paste reads that selection. Keyboard and mouse only; the classic view only.

`Krolmeister PACKAGE` goes straight into a game, and a program named `NAME` with `NAME.krolpkg` beside it plays that
game at once, keeping its settings and saves in `$XDG_DATA_HOME/NAME`, as a game's own Windows program does.

## Browser

`krolmeister-emu/platforms/web/shell/`: `index.html` and `page.js` (the picture on a canvas, sound, the pointer, keys
and typing), `worker.js` (the core runs in a worker of the page), `krolweb.cpp` (the functions the worker calls),
`saves.js`. The build adds `krolweb.js`, `krolweb.wasm` and `krolweb.data` (the stand-in typefaces), and makes
`krolmeister.html`, the same page as one file that opens from a disk with no server. A package chosen on the page is
mounted in the worker and read in place; nothing is uploaded. No second thread makes videos ready. Keyboard and mouse
only; the classic view only.

Saved games are kept in the browser's storage for the page (a folder for each package's name), and can also be kept
in a file of the player's, `NAME.krolsave`: where the browser lets a page write files (Chrome, Edge), beside the
package in a folder the player gives the page, or wherever the player chooses, written as the game goes; elsewhere
(Firefox, Safari) loaded before a game and downloaded after.

### The authoring build (`KROL_AUTHORING`)

The player the NEO editor opens is the **web-authoring** build: NEO alone, built with the core's switch `KROL_AUTHORING`
on (`krolmeister-emu/tools/build_clients.py web-authoring`, into
`builds/web-authoring/Krolmeister-X.Y.Z-web-authoring/`; `platforms/web/serve.py --authoring` serves it). It adds the
editor's link to the game playing ([neo-package-format.md](neo-package-format.md), "The authoring link"): the runtime's
part `src/neo/runtime/50_authoring_debug.lua` and the core's list `KROL_NEO_AUTHORING_PARTS` after it, the engine's side
in `neogame.cpp` (`NeoGame::authorCall`, the files a hot reload gives, Lua line breakpoints, `host.author_babble`),
`krolweb_author` and `krolweb_babble` in `krolweb.cpp`, and the parts of `page.js` and `worker.js` marked
`authoring:begin` ... `authoring:end`, which pass the editor's commands to the engine and its reports back, and answer
the editor's `krol-voice` asks for a line of babble (also with no game open, the page held unseen in a frame of the
editor).

Every client for players is built with `KROL_AUTHORING` off (its default), and the shell's marked parts are left out
of it (`platforms/web/shell_files.py`, which every browser build uses): no player release has any of it. A build for
tests (`KROL_TEST_TOOLS`) turns it on, for `krolneo`'s `--author` and `--serve`. `build_clients.py` proves this after
each build with `tools/check_no_authoring.py`: each build for players (an Android package's libraries read from
inside it) is searched for the names only the authoring aids have, and must hold none; an authoring build must hold
them all.

## The `.krolsave` file

The Windows, Linux and browser clients share one format, so a game saved in one goes on in the others:

```json
{"krolmeister": "saves", "version": 1, "package": "NAME.krolpkg", "files": {"FILE": "BASE64", ...}}
```

`files` holds every file of the game's save folder, by name, each base64-encoded: for a chunk game the engine's
named saves (`FileSaveStore`: each file named by the save's name in hexadecimal, ending `.sav`, holding
`Engine::save()`'s bytes, newest by file time), the second chance among them under a name the player cannot type; for
a scripted game its players and saved games as the prelude writes them (`krol.save_write`).

## The save stores

| Store | Used by | Behavior |
|---|---|---|
| `FileSaveStore` (`core/src/chunk/saves.h`) | every client with a folder | One file per saved game, named by the save's name in hex; names listed newest first by file time; written to `NAME.new` and renamed over the old |
| `MemorySaveStore` (in `engine_save.cpp`) | the engine until a client gives one | Lasts while the program runs |

## A game's own app (NEO)

A NEO game is exported as an app of its own, with its own title, icon, id and version, opening straight into the
game with no library of other games: from the NEO editor's Export page (the web site and the Windows program, made in
the browser) or by `krolmeister-engine/tools/neo_export.py` (all of them; the web site and the Windows program by the
editor's own export code, `krolmeister-neo/editor/tools/export.js`, under Node). The players they are made from are
the NEO flavor, the same clients in a mode of their own:

| Client | Made from | The game's own app |
|---|---|---|
| Browser | the NEO player in the web site's player (`build_clients.py web-site`: its `neo/`, NEO alone), which lists its files in `player-files.json` | A static site: the player's files, the package (`ID.krolpkg`), the icons (`favicon.png`, `apple-touch-icon.png`, `icon-192.png`, `icon-512.png`) and `manifest.webmanifest`; its `index.html` names the package in `<meta name="krol-game" content="ID.krolpkg">` and has the game's title. `page.js` then marks the page `own` (the player's own words left out, the game's title and a Play button shown), fetches the package from beside the page and opens it at once, and opens it again from Play when the game is left. Saves are kept in the browser for the page, as for any game. For any static host, or itch.io as an HTML game (the ZIP holds `index.html` at its top) |
| Windows | the NEO Windows player (`build_clients.py windows-neo`: `Krolmeister-X.Y.Z-windows-neo.exe`) | A folder: `NAME.exe` (the player, with the game's icon group and version resource put in a resource section added at its end; the client's own resources kept) and `NAME.krolpkg` beside it. Started with nothing given, a program with a package of its own name beside it plays that game at once (the window titled with the game's title and showing the program's icon), keeps its settings and saves in `%APPDATA%\NAME` (or the folder `--home` names), and ends when the game is left |
| Android | the Android client's Gradle build, with `-PkrolGame=PACKAGE` and the game's id, name, version and version code (`neo_export.py android` gives them) | An APK under the game's own application id, name, version and launcher icon (the icon in the middle of the adaptive icon's foreground, on its background color), its package among the assets as `neo-game.krolpkg`. `MainActivity` copies the package into the app's storage (again after an update) and opens it at once with no library; leaving the game leaves the app. Built in `build-dirs/android-export/ID/`, apart from the client's build. Signed with the developer's own keystore (`-PkrolGameSigning`, a properties file as the client's own: `storeFile`, `storePassword`, `keyAlias`, `keyPassword`), else with the debug key; Gradle refuses Krolmeister's own release key. It is the NEO flavor (`-PkrolFlavor=NEO`, which `neo_export.py` gives and a game's own app takes unless told otherwise): no emulation engine in its native library, and the app's own code for the original games left out (see [client-android.md](../client-android.md), "Flavors"); `krolmeister-emu/tools/check_flavors.py --neo APK` proves it |

`neo_export.py store` makes the store material: the icon at every store's size (the same list as the editor's
`js/export.js`, `STORE_ICONS`), `metadata.txt`, the achievements table (`achievements.json`, `achievements.csv`, with a
column for each store's own ids, left empty), and with `--shots SCRIPT` screenshots taken by `krolneo` at each
`shot NAME.png` of a script (the game's own size, and 1920 by 1080 fitted on black).
