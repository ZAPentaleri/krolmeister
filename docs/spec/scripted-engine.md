# The scripted engine

The engine for the games whose logic is compiled Lua 5.1, for developers: the two Dossier games (Dossier: Lights,
Camera, Curses! and Dossier: Resorting to Danger!), Secrets Can Kill Remastered, and games 19 (The Haunting of Castle
Malloy) to 32 (Sea of Darkness). One `krol::lua::LuaGame` (`core/src/lua/luagame.h`) runs one game. The screen is 800
by 600; games 26 to 32 have 1024 by 768, their view 1024 by 690, as the originals size their window and viewport.

These games are sets of scripts, one or more for each scene, that describe the scene as records (a film, a sound, a
picture laid over, a place that leads somewhere) and give each record functions the engine calls. The original
program supplied everything the scripts reach for: the records' behavior, the interface, video, sound, physics. The
engine supplies it in two parts:

- **C++** (`luagame.cpp`, `physics.cpp`): what touches pictures, films, sound, text and storage, given to the engine's
  own Lua as the table `krol` (see [scripted-engine-reference.md](scripted-engine-reference.md)).
- **The prelude** (`lua/prelude/`, about 28,600 lines in numbered files, and for games 26 to 32 the framework,
  `lua/framework/`, about 5,600 more; both compiled into the program and run before any of the game's scripts): the
  scripts' whole world, written in Lua: the value types, scenes and streams, the records and their work
  each frame, the interface, the journal and tasks, timers, physics records, saving and loading, the music of places,
  and the makers' hidden cheat dialog. Its items are listed in the reference.

Whatever a script reaches for that the engine does not provide is answered with a stand-in that can be read, called,
indexed and counted with, and is noted once in the log; a global the engine does not have reads as nil, as in the
original.

The open points are in [OPEN_QUESTIONS.md](../../OPEN_QUESTIONS.md).

## Lua

Lua 5.1.5 (`core/third_party/lua/`), with marked changes so that it loads the games' compiled chunks as they were built
and uses the shared math (see [architecture.md](architecture.md), "Determinism"). The scripts are given the base
library, table, string, math, debug and the clock and calendar of os (`src/lua/lua_libraries.cpp`, shared with NEO);
`loadstring` and `load` take source text only (the engine reads the games' compiled scripts itself). The
scripts' `math.random` and `math.randomseed` are the engine's generator; `sin`, `cos`, `tan`, `asin`, `acos`, `atan`,
`atan2`, `exp`, `log`, `log10`, `pow`, `sinh`, `cosh` and `tanh` are FDLIBM. The scripts' `table.sort` is replaced in
the later games by a stable sort (equal elements keep their order), as the original's is.

The games ship Lua 5.1.2, built for 32 bits, and three of its ways differ from the engine's 5.1.5 where the scripts
meet them; each is a feature every scripted title has, the vendored source left as published:

- `tableRemoveAnywhere`: `table.remove` takes any position of a table that is not empty (5.1.5 does nothing outside
  1 to the length): position 0 moves the first value down to 0, a position past the length drops the last value.
- `numberKeysHashShifted`: a number key is placed in a table's hash part by the hash of the number plus one (0 too),
  so `next` and `pairs` go over such keys in the games' order. `ltable.c` is built through
  `src/lua/ltable_numbers.c`, which includes it unchanged with that hash chosen for the game's interpreter.
- `wholeArgsRounded`: a library function's whole-number argument is rounded to the nearest, halves to the even one
  (past the 32-bit range, the least 32-bit number), as the games' 32-bit build makes it whole, not cut toward 0:
  `math.random(0.85, 1)` always draws 1.

A frame that runs without end (a script in a loop) is stopped after some hundreds of millions of steps, with a line
in the log saying where; the next frame goes on as usual.

## Start-up

The game's features and layouts (the game feature table's, see [package-format.md](package-format.md)) are given to the prelude as `krol.feature` and `krol.layout` (each by its
name), and the game's canonical number as `krol.game`. `krol_start` is called with the start-up scripts, run in this
order:

- The first Dossier game and game 19: `FLAGS`, `INVENTORY`, `CURSORS`, `AUTOTEXT`, `CONVO`, `BOOT`, then the
  interface's `PUI_DEFAULT_BOOT` and `UI_TEXT`, then `FONT` and the interface's `UI_MAIN`.
- The second Dossier game and games 20 and 21: `FLAGS_SC`, `INVENTORY_SC`, `CURSORS_SC`, `BOOT_SC`, `FONT_SC`; the
  prelude runs the boot's text files, the starting player's part and the interface where the typefaces' script stands.
- Games 22 to 25 and 01R: `FLAGS_SC`, `VARS_SC`, `STRS_SC`, `INVENTORY_SC`, `CURSORS_SC`, `BOOT_SC`, `FONT_SC`,
  `MANAGERMAIN_SC`; the prelude runs the starting player's part (its boot script, its text, the typefaces and the
  interface's main scene) where the managers' entry stands, then the managers' stream.
- Games 26 to 32: `FLAGS_SC`, `VARS_SC`, `STRS_SC`, `BRAIN_SC` (from game 27), `FONTS_SC`, `INVENTORYINIT_SC`,
  `CURSORS_SC`, `ENVS_SC`, `AUTOTEXTBOOT_SC`, `BUILDNUMBER_SC`, then the system streams' scenes (`MANAGER_MAIN_SC`,
  `CHEAT_MAIN_SC`, `S0`, `UI_MAIN_SC`) and the four scripts every scene's state runs first (`MATH_SC`, `FADER_SC`,
  `STRING_SC`, `SCRIPTINGSHORTCUTS_SC`), as the framework names them.

A script is found by name in the game's archives (the interface's own scripts are in its own archive, `PUI_*.dat`,
which is looked in first while they run). The start-up scripts describe the game through tables the prelude
provides (`BootInit`, `FontsInit`, `CursorInit`, `ViewportInit`, `InventoryInit`, `ColorsInit`, `AutotextInit` and
others), which keep what they are given: the window, the viewport, the cursors, the items, the places and their
music, the interface's scripts.

## Scenes and streams

A **scene** is a script (`Scene.name`) whose running makes the scene's records. Each scene has globals of its own:
what a scene's scripts set is gone when the scene is left, and one stream's scene does not see another's; what the
engine and the start-up scripts set is seen by all. A scene's `_G` is its own globals. Helper scripts the boot data
names (`includeFiles`) are run into every scene before its own.

**Streams** are scenes that run side by side: the game itself (the main stream, `MainStream`), and beside it the
background music, an item's close-up, the journal, a map, a cutscene's film, the interface's own streams, each a scene
of its own with its own records and clock. A stream is begun with a scene (`Scene:BeginStream`, given a stream, a scene,
how it ends, whether it holds the main stream still, and in the later form a facing); it may end with the main stream's
change of scene (`withScene`), with its own (`withStream`) or only when ended by name (`Scene:EndStream`).
`Scene:ChangeScene(stream, name)` asks a stream to change scene; the change is made at the end of that stream's frame. A
change naming a stream that is not running (none of that name, or one ended) is the program's fatal error in games 19 to
25, 01R and both Dossier games, and only a line in the log, with no change, in games 26 to 32. `Streams:GetScene(name)`
gives the scene a stream is in, or the empty name. A stream is found by its name exactly in games 19 to 25, 01R and the
Dossier games, and without case in games 26 to 32.

### One frame

`krol_tick(ms)` is called once a frame (`LuaGame::tick` clears the screen first):

1. The game's clock counts the frame. A load or new game asked for in the last frame is carried out.
2. The pointer is read, in the scene's figures and the interface's. A click, press or right click goes to the nearest
   place that takes it (`NavLogic` records), looking from the nearest stream back; in games 22 to 25 and 01R the nearest
   stream begun with `captureInput` takes the clicks and those behind it are told of none.
3. The interface is told of typed text and keys and the pointer; the cheat dialog's keys are watched; keys go to
   the records' `OnKeyDown`, `OnKey` (an answer of true takes the key) and `OnKeyUp`. Letters and digits are given
   as their capital characters, other keys by their Windows numbers.
4. Games 22 to 25 and 01R's node (a background film whose frames are its facings) turns at the side margins and turns
   about at the bottom strip, as the interface's start-up names those areas.
5. Every stream is worked in turn, the main one first (`workStream`). For each record in the order made: its test is
   asked (its `active` field: a function called with the record, or a plain value), and `OnActivation` or
   `OnDeactivation` is called when the answer changes; an active record is told of the pointer (`OnMouseMove`,
   `OnLeftDown`; `OnLeftUp` after every stream has had the click; `OnLeftClick`, offered from the nearest back, the
   first to take it ending the matter; `OnRightClick`); in games 22 to 25 and 01R its `RunOnce` (once) and `Run` (each
   frame) are called; then its kind's work is done (`work.Movie`, `work.Sound`, ...).
6. Changes of scene asked for are made; streams that ended are removed.
7. What shows is drawn from the farthest to the nearest: each active record that draws, by its depth (`z`), the
   streams in order so that a later stream lies over an earlier one; the summary's background first.

A record's script that fails is noted once and the frame goes on.

## Records

A script makes a record with `AR:Kind{fields}` (the later games) or the equivalent constructors of the first Dossier
game. A record is a userdata whose fields are kept in a table of its own; the scripts read and write its fields
directly. It starts active; each frame its `active` test is asked if it has one. A record is done when its work is
over (a film played out, a place clicked once); a done record is not worked again.

| Kind | What it is |
|---|---|
| `Summary` | The scene's description: its background (a picture or a film whose frames are facings), its place (whose music plays), and in games 22 to 25 and 01R the node's turning (`wrap`, `enableUturn`, `enableRotate`) |
| `Movie` | A film, played into a rectangle, with its sound; frames, rate, loops, a scene or script when done (`OnDone`) |
| `Sound` | A sound on a channel, with its words shown as a caption in its speaker's color |
| `NavLogic` | A place to click (a rectangle, or a picture's shape), with a pointer shape and scripts for the click; places that take only a right click |
| `Overlay`, `AnimOverlay` | A picture, or a strip of pictures shown in turn (15 a second unless given), laid over the scene |
| `Text` | Text drawn in a typeface (the games name Windows typefaces; the engine uses open stand-ins, see [media-and-output.md](media-and-output.md)) |
| `Override` | A record that only runs its scripts (`RunOnce`, `Run`) |
| `Particle` | Specks emitted and moved by stages (velocity, force, scale, color, turbulence, position, perspective, ...), with a time step and fast-forwarding |
| `Flashlight` | A beam that shows a round hole (or a picture's shape) through a dark room |
| `Xsheet` | A sheet of pictures in layers, timed frame by frame |
| `Transformer` | A transform built from named steps (translation, rotation, scale, ...) that blend to new values over time, applied to other records |
| `Physics` | A physics world on Box2D 2.0.1: bodies with circle and polygon shapes, restitution, friction, density, velocity, filters, joints by name; `OnStep` and contact callbacks. Bodies are never destroyed during contact reporting |
| `Timer` | (games 22 to 25 and 01R from The Captive Curse) A timer that runs a script at its time |

The value types the scripts use are the prelude's: `Point`, `Vector`, `Rect`, `Color`, `Matrix` (a 2D affine
transform with `a, b, c, d, tx, ty`), `Path`, `Z` (named depths), `Ref` (sampling of a picture's pixels: areas,
differences, additions). Their fields are read and written by the C++ side for speed.

## The interface (games 22 to 25 and 01R)

The interface is described by panel files and scripts in the interface's own archive, as in the first Dossier game:
dialogs and panels made of buttons, radio buttons, check boxes, sliders, edit boxes, list boxes and scroll bars, laid
out by the panel dialogs' rules (a scrolling panel lays its items in rows, left to right). Parts talk through messages
(`Message:Send(what, to)`). The inventory, the journal and the task list, the phone, the options, and the load and save
dialogs are interface streams of their own. Captions are drawn in each speaker's color, part by part where a line asks
for several, and replies fade to their highlight.

The scene is drawn at its own size into a picture and laid on the 800×600 frame enlarged smoothly
(`krol.scene_begin` / `krol.scene_end`), with the interface at its own size around it.

## Saving

A saved game is a player's flags, numbers, kept values, items and streams, written as text that Lua itself can read back
(`KrolPlayers`, the loader). Games 22 to 25 and 01R keep named saved games per player, with the scenes of its streams
(the main stream goes back to its scene, the rest begun again at theirs), the interface's state, and the screenshots
taken for the phone's camera and the save list (`krol.capture_bytes` / `krol.capture_put`). The interface's own streams
(the managers', the area's, the journal's, the task list's) are not carried; they are begun afresh and read the loaded
game's kept values. The text is kept by the platform under a name (`krol.save_write` / `krol.save_read`); see
[clients.md](clients.md).

## The clock and chance

The first Dossier game's clock runs while a player is playing; games 22 to 25 and 01R's runs at the boot data's rate
(Water's Edge: 5 seconds a minute) while someone other than the desk's tutor is played, and stands still in the cheat
dialog. `math.random` is the engine's generator, seeded by the engine; nothing that decides play reads the device's
clock.

## Bonus Edition content

From Trail of the Twister to Sea of Darkness, copies sold to those who preordered were Special or Bonus Editions; every
copy holds the extras behind a flag the scripts read. `krol.bonus_edition()` gives the player's choice (on by default),
and the prelude sets the scripts' bonus flag from it when a game begins.

## The makers' hidden cheat dialog

Reachable as in the original. Its labels are text the original keeps in its program; the engine reads them from the
player's packaged program at the places the manifest gives, and writes plain figures where they are not found.
