# The client harness

How to drive Krolmeister's own clients (Windows, browser, Android) through one script format, for contributors, so that
a check in a client takes minutes. Python's standard library only.

```sh
cd krolmeister-emu/tests
python -m client_harness CLIENT SCRIPT [--build 0.35.17] [--package nd18] [--run NAME]
python -m client_harness android prepare [--build ...] --package nd18 --package nd32
python -m client_harness android stop
```

- `CLIENT` is `windows`, `web` or `android`.
- `SCRIPT` is a script file, the name of one in the configured scripts folder (see [Scripts](#scripts) below), or steps
  apart by `;` (`"package nd12; size 640 480; wait 3000; shot menu"`).
- `--build` is a build's path or version; the newest in `builds/` at the top of the workspace if not given. Nothing is
  built.
- `--progress FILE` (Android, Windows): a saved state (krolrun's `save FILE`) given to the client as its kept progress
  for the run before the game opens, so the game's menu offers Continue Game and play goes on from that state (a
  scene deep in a game reached in seconds).
- `--package` is a package's path or leading name (`nd18` is the newest `packages/nd18-*.krolpkg`); else the script's
  `package` step.
- Output: the data folder's `temp/harness/RUN/` (tools/workspace.py) (RUN is the time and client unless `--run` names
  it): `run.txt` (each step with its time), `client.log` (the client's log), `summary.json` (failures, times) and a PNG
  for each `shot`.
- Exit code 0 when every step and expect held, 1 otherwise. A step that cannot be done or an `expect` that fails stops
  the script (what follows would act on the wrong state); `same`, `differ` and `reject` are counted and the script goes
  on. Everything is closed in every case.
- A run on the screen (Windows, Android, the browser with `--show`) is announced with `../announce.py`
  (`krolmeister-emu/tests/announce.py`) at its start and end; `--no-announce` only for a run nobody can see.
- Fixed seeds: none of the three clients takes a seed (the scripted games seed chance from the clock as the original
  does, in every client), so a script must not count on chance.

## Script steps

Positions are the game's own points, whatever the client's scale. One step a line; `#` starts a comment line.

| Step | What it does |
|---|---|
| `package NAME` | the package to open, unless `--package` is given |
| `size W H` | the game's screen in its own points (Android needs it to place points; the others measure it) |
| `wait MS` | let the game run |
| `click X Y [right]`, `press X Y [right]`, `release X Y [right]` | a click; a press held; a press let go |
| `move X Y` | the pointer there, no button down |
| `tap X Y` | (Android) a finger's tap at the device screen's own pixel, as a `screen` picture shows it: the app's own controls |
| `appkey NAME...` | (Android) a tap on each key named of the app's own keyboard (`Keyboard.kt`), in turn: a letter or mark as typed at its plain level, `shift`, `symbols`, `hide`, `space`, `backspace`, `enter`; `keyboard` is the button that calls it up (pad on the left). The keys are placed as the app places them, from the controls' view and the game's picture on the screen |
| `leave` | the pointer off the window (in the browser, off the canvas) |
| `wheel N` | N notches, more than zero turned away from the player |
| `key NAME`, `keydown NAME`, `keyup NAME` | names: `left`, `enter`, `escape`, `tab`, `space`, `shift`, `ctrl`, `alt`, `f1`..`f12`, `a`..`z`, `0`..`9` and others in `common.py` |
| `repeat NAME N [MS]` | N repeats of a key held down, MS apart (33) |
| `combo ctrl+shift+tab` | the keys before the last held, the last tapped, all let go |
| `text TEXT` | a key for each character (letters, digits, space, `.`, `,`, `-`) |
| `shot NAME` | the game's picture as `NAME.png` |
| `screen NAME` | the client as the player sees it, its own boxes and dialogs over the game too (the window, the page, the device's screen), as `NAME.png`; never compared |
| `expect TEXT [within MS]` | a log line holding TEXT since the last `mark`, waited for up to MS (5000) |
| `reject TEXT` | no log line since the last `mark` holds TEXT |
| `mark` | later expects look only at what is logged from here on |
| `same A B [in L T R B] [below SHARE]`, `differ A B [in L T R B] [above SHARE]` | two shots compared, whole or a part of the game's screen; SHARE lets that share of the points differ (snow, a flicker) |
| `activate`, `deactivate` | the client's window given the focus, or the focus taken from it |
| `away MS` | the app off the screen for MS and back (Android: Home, then the task brought back by the intent that began it, as Recents brings it back) |
| `reopen` | the app closed with no word to it, as the system closes one it needs the room of, and the same game opened again at the same address (Android) |
| `link TEXT [within MS]` | the game asked for a web link holding TEXT (the engine's "a link" line, and the client's handing it on) |
| `note TEXT` | written into the run's record |

## The clients

**Windows.** The client runs with `--home` in the run's folder, so its settings file (a window at the game's own size,
sound on; `--set key=value` adds a line (the browser: the page's hidden setting `krol.hidden.KEY` in its storage;
Android: the app's hidden setting `hidden.KEY`, a number, written while the app is stopped and put back as the run
closes), `--quiet` turns the sound setting off), log, working folder and saved games stay there and nothing else on the
computer is touched. Its window is made topmost and given the focus while driven; the pointer, buttons, wheel and keys
are the system's own (SendInput), so the client gets what a player's mouse and keyboard give it. A click is refused when
another window lies over the game at that point, and keys when the window does not have the focus. `deactivate` gives
the focus to the taskbar; after it, `activate` comes before any input. A shot is the window's client area as on the
screen, cut to the game's picture. A `link` opens the system's browser for real (the client hands the address to
Windows).

**Browser.** The build's folder is served from this computer to this computer only (`http.server` on a free port, the
package under `/packages/`), and the page opened with `?package=` in Edge (Chrome if there is no Edge; `--browser` names
another) without a window, over its remote debugging port: a websocket written with the standard library (`cdp.py`). The
pointer and keys are the browser's own input events, so the page's handlers see them as a player's; the page's console
is the client's log, with the game's worker's errors and their places. The browser keeps a profile of its own in the
data folder's `temp/harness/browser-profile`; each run's page has a new port, so a new origin, and finds nothing stored
by an earlier run. One browser run at a time. Details: Tab with Ctrl held is the browser's own tab switching and never
reaches a page, so Tab is sent with no modifier marked (the page tells the game only the key's number, and the game
knows Ctrl and Shift from their own keys); `deactivate` takes the pretended focus away and tells the window of the loss
(headless, the page has only that focus); `window.open` is replaced in the page so a link is written to the console and
opened nowhere. `--quiet` mutes the browser; `--show` gives the browser a window on the screen.

**Android.** The SDK's emulator (`%LOCALAPPDATA%\Android\Sdk`, device `--avd`, Medium_Phone_API_37.0 by default).
`prepare` starts it (from its quick-boot snapshot), installs the APK (again only when the build file changed: `-r` keeps
the app's data) and pushes packages once to `/sdcard/Android/data/net.zoetrophy.krolmeister/files/harness`, the app's
own storage, opened to the app's reading. A package is pushed only when the device has no file of its size and SHA-256
there; the hashes are kept in the data folder's `temp/harness/android-state.json`. A run does the same steps as needed,
so `prepare` is only to have everything ready beforehand. The emulator stays up between runs; `--stop` or `android stop`
shuts it down. The harness never removes a pushed package (they are removed by hand). Each run opens the package under
an address of its own (`file://...?harness=RUN`): the app keeps a game's progress by its address, so a run starts as a
new player does; the app's word before a game it does not fully support is answered with its first button (Play). The
log is logcat's lines of the engine (`krolmeister`) and of the system's activity manager. Input is `adb shell input`: a
click is a finger's tap (the app clicks where a finger taps), press and release a finger's down and up, the wheel a
mouse's scroll; keys go in as a keyboard's, and as `input` sends a key's down and up together, a modifier held goes with
the next key as a combination, and a key held is sent once, held as long as the script holds it (the system repeats it
as it repeats a player's; `repeat` sends nothing more). A shot is the screen cut to the game's view. Limits and
settings:

- `--pref KEY=VALUE` sets the app's own setting KEY (a number, as its settings store keeps it: `keyboard=1` the app's
  own keyboard), written while the app is stopped and put back as the run closes, as `--set` does for hidden ones.
- A push that fails says why: refused (Permission denied: the app's files folder missing or closed to adb's user) or
  the device full (its free room shown; pushed packages are removed only by hand). `--device-copy` uses a package of
  the same name already on the device as it is, not pushed again when its hash differs (a full device).
- No hover: `move` only marks the place for the wheel and the next touch, and `leave` fails (adb has no hover exit).
  The wheel is a mouse's scroll there (`input mouse scroll`, one event of N notches).
- A link: the system's log cuts an intent's address after its host, so `link` matches the host in the app's VIEW
  intent (the engine's own line holds the whole address).
- No right button.
- The system keyboard (Gboard). Where it sees a keyboard's keys before the app, it takes Ctrl with Shift itself (its
  language switch), and its on-screen keyboard can come up over the game when the game asks for typing, with a
  hardware keyboard present, so a click meant for the game's picture could land on it (its gear opens Gboard's
  settings). So each run sets it aside (`ime disable`) and puts it back as it closes (kept in the state file meanwhile,
  so a run cut short has it put back by the next run or `prepare`). `--keep-ime` leaves it in use. The harness
  places points by where the game's view was laid out at the start: a picture moved up for an on-screen keyboard is
  not followed.
- Where the game's view gets the focus only when the system takes the first Tab or arrow key to give it, the game
  never sees that key. Before the script's first such key the harness sends a Tab for the system to take, and says so
  in `run.txt`; nothing is sent when the view already has the focus.
  `--no-focus-tab` sends none in any case and only notes whether the view has the focus.
- `activate` and `deactivate` close and pull down the notification shade, which takes the window's focus.
- `away` pauses and stops the app and takes its surface away (Home), and brings it back; `reopen` is a
  force-stop and the run's own address opened again, so the app starts from the progress it kept. The log also
  carries the system's `ActivityManager` errors, so an `ANR in` line shows in `client.log` (`reject ANR` checks it).

## Scripts

The harness keeps no scripts of its own: a script names a game and the places to click in it, so it is written for
that game and kept with the tests of the person who wrote it. A script is given by its path, or by its name in the
scripts folder configured in tools/workspace.py (`KROL_HARNESS_SCRIPTS`, or `harness_scripts` in the local
configuration). The smoke floor's client layer, `python -m client_harness.smoke_clients PLATFORM [--scripts DIR]`,
runs one script per engine family from that folder, `smoke-FAMILY.txt` (`slot-saves`, `chunk`, `panels`, `lua`,
`dossier`, `scripted-interface`): a script's `note smoke: CHECK` lines mark each check's part (`pointer`, `typing`,
`pause`), `note smoke: CHECK n/a WHY` or `todo WHY` one it does not drive. Its results go to the data folder's
`keep/smoke/clients-PLATFORM.json`. See `tools/smoke_floor.py` for the engine layer.

Those six scripts are not written by hand: `python -m client_harness.make_smoke_scripts DIR` plays a title of each
family with the test tools exactly as its script will play it, and writes the scripts into DIR with every place to
click where the engine reports it (krolrun's `point` places, the Lua interface's places), the way in from
`tools/start_check.py`, and each check put where the engine shows it can be made (the pause check where the picture
keeps moving, the typing where a text box takes text). Then `smoke_clients PLATFORM --scripts DIR`. Its docstring
gives the rules.
