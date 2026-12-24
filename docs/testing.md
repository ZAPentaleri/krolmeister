# The testing tools

The checks and tests in this repository, for contributors and for anyone checking their own copy. They run on your own
copy of a game and need nothing written for that game by hand: every test is worked out from the game's own data (its
scenes, records, puzzles and scripts) or from the engine's reports on it. Per-game routes, hand-written click scripts
and other per-game test data are not part of the repository.

They run on the build for tests: the command-line tools (`krolrun`, `krollua`, `krolassets`, `kroltouch`,
`krolreplies`) with the engine's test aids, made by

```sh
python krolmeister-engine/tools/build_test_tools.py        # Windows (build-dirs/windows/dist-tests)
python krolmeister-engine/tools/build_test_tools.py web    # Node, through the Emscripten container
```

A client for players never has the test aids. Every test runs with a fixed random seed, so it plays the same way each
time.

## Where things are

By default the tools find their places beside the repository folder, at the top of the folder that holds it:
`packages/` (your packages, as the packager writes them), `build-dirs/` (the builds) and `krolmeister-data/` (results
kept, in `keep/`, and work folders, in `temp/`). Any of them can be named in the environment (`KROL_PACKAGES`,
`KROL_DATA`, ...) or in an optional local file, `krolmeister-local.json` beside the repository folder, which is never
committed. `krolmeister-engine/tools/workspace.py` lists every key. A package can also be given by its path wherever
a tool asks for one.

## The checks of a title

Each takes a title by its canonical id (1 to 32, 01R, D01, D02) and finds its package in the packages folder.

| Tool | What it checks |
|---|---|
| `tools/load_check.py OUT TITLE...` | Every picture, film, sound and data file decoded, every record of every scene read, every scene entered; nothing played |
| `tools/start_check.py OUT TITLE...` | The game started as a player starts it: start-up screens, the game's menu, New Game, to the first playable scene, still running five seconds later and drawn |
| `tools/smoke_floor.py TITLE...` | Quick checks of what every game has: start, the pointer drawn as its picture has it, menu text, captions, a conversation, animation, sound, saving and loading, typing. `--build` makes its own build for tests first |
| `tools/certify.py TITLE...` | Whether a title is nominally supported: prints nothing for it when it is. In its public mode (the mode when no register is configured) it lists every comment in the engine code the title runs on that still calls something a guess, and the smoke floor's result (missing, failed, or made on other engine code than the current tree) |

`certify.py --all` gives a count for every title. Its full mode also reads a register of open questions, a Markdown
file of one row per question, given by `--register FILE` (or configured); without one it runs in the public mode.
The engine code's comments describe settled behavior plainly, so the two modes list the same code marks; the
full mode adds only the register's open rows and the work lists.

## Tests worked out from the game

| Tool | What it does |
|---|---|
| `tests/make_puzzle_scripts.py PACKAGE OUT` | Reads every puzzle record of the mechanics it knows and writes krolrun scripts that solve it, leave it, and answer it wrongly where the record says what follows. The scripts hold the games' solutions: write them where you need them, never into the repository |
| `tools/puzzle_check.py OUT TITLE...\|all` | The scripted games' puzzles (19 to 32, 01R, D01, D02): finds each puzzle in the package's scripts, opens it in a game started afresh with the state its scripts read, and solves it with the game's own script as the judge: first by the solver of its kind where the puzzle's tables show one (one solver per kind, shared by every game: number chains, painted grids, regions of values, sliding blocks, wires, board games against the computer played by the script's own best move, card pairs, on-screen keyboards, tape players the game counts together, jigsaws, keypads, falling boards, toggled pegs, clocks set in their own scenes and judged together, pushed-piece boards, beams and mirrors, seating charts and others; a phone app or player with no goal of its own is NOT COVERED), else by search (the game's state kept and put back, each click, key, item use or drag tried, the script's own answers first, then the puzzle's parts set to those answers by their own controls, then the states nearest its lists), confirming the game reports it solved. `--jobs N` plays N puzzles of a title at once. Each puzzle played is then left as a player leaves it (the places and controls it offers clicked one at a time, ways to another scene first, then points of the screen in a grid); one that cannot be left is FAILED. One line per puzzle: SOLVED, FAILED (why) or NOT COVERED (why), then "left" or "NOT LEFT"; the test aid is `core/src/lua/prelude/91_test_aids_puzzles*.lua` (core, kinds, boards, search, play, groups, codes, games), in the build for tests only. The chunk titles (1 to 18) go through krolrun's `puzzles` line: every scene entered (the conditions its waiting records want given where no puzzle runs at once), each puzzle there played by the points it names for its own tests, then left from where it ended and, entered afresh, before it is played (its way out, its places, then points of the view in a grid) |
| `tools/long_session.py OUT TITLE...\|all` | A long session: from a new game, a few hundred changes of scene by a seeded walk (krolrun's `walk` for 1 to 18: the automatic player's steps, never going back; krollua's serve for the rest: places and interface controls clicked by the seed), with jumps where the walk stands still. Every 25 changes the game goes back to its first scene and is measured there: the program's memory, the scripts' heap and records (Lua titles), the heap made and dropped per second of play, and processor time per second of play. A title fails when any of these grows steadily over the session |
| `tests/run_puzzles.py --wasm PACKAGE FOLDER...` | Runs krolrun scripts (those above, or any) and reports which pass; `--native` for the Windows tools, or on a connected Android device |
| `tests/run_links.py PACKAGE OUT` | Link tests from the engine's facts report (`tests/make_link_tests.py`): every record that brings something about, tested with its conditions met and not met; a review page in OUT. `tests/compare_runs.py OLD NEW` says whether a later run got worse |
| `tests/check_script_fingerprints.py OUT` | A Lua game's package (nd01r's unless `--package`) opens with nothing unrecognized; a copy of it with one compiled script changed is flagged, refused without the player's go-ahead and run with it (krollua's `contentcheck`) |
| `tests/run_sweep.py PACKAGE` | Opens every numbered scene of a scripted game for a moment and reports any that complains; scenes known to complain for the game's own reasons can be allowed (`--allow`, `--allow-file`) |
| `tests/run_chunk_sweep.py PACKAGE OUT [SCENES]` | The same for a chunk-engine game with krolrun: every scene the engine's facts report holds a record of (or the scenes listed in SCENES) opened in turn for a moment (`--wait MS`), going on past a scene that stops the run; prints what the engine said of each that looks like a fault, and a count |
| `tests/check_save_fidelity.py PACKAGE...` | The planner drives a chunk-engine game; a save taken on the way and restored must play on to the same states as the run that never stopped |
| `tests/supervise_route.py PACKAGE OUT KROLRUN` | The planner's goal drive to the credits in stretches, the route so far relived after each stretch kept, and the whole route replayed at the end with `--replay` |
| `tests/check_sound.py FILE.wav [OTHER.wav]` | Measures a sound the tools wrote (length, loudness by the second, clipping, silence), or how alike two are |
| `tests/snap.py TOOL ARGS...` | Runs a tool from a snapshot of the build and of the package (`tests/local_tools.py`), so a long run keeps the build it began with |

## Replaying a route faster

A route (a play-through kept as a list of what was done: krolrun's `relive` lines for the chunk titles, krollua's
`replay` for the scripted ones) is replayed to confirm that a change leaves the game's way as it was. A scripted game's
route is replayed with `KROL_SAVES` naming an empty folder of its own, as it was recorded: without a save folder no
player is kept, and a game whose title menu makes one (the second Dossier game) goes another way at once. Two options of the
build for tests make that quicker; neither changes what the game does, and neither is in a client.

**No waste.** `KROL_NO_WASTE=1` (krolrun: also the script line `nowaste on|off`, before `relive`) replays with nothing
made that nobody looks at: no film frame decoded, no sound mixed, nothing drawn, composed or enlarged, and (chunk
titles) no fade's picture made. Everything the game can learn stays as in a drawn, heard replay: films' lengths, frame
rates and frame counts, each sound's place, its loops, its end and whether it plays (moved on exactly as mixing would),
timers, the clock, the chances drawn, the pointer, text measures, missing pictures told, and every picture's own
points (pictures are still decoded, as scripts and puzzles read them). A frame whose screen is kept (krollua's OUT and
EVERY) is drawn whole (one in which games 26 to 32 hold the last frame shown, drawing nothing, then shows black). In
the scripted titles a picture taken of the screen while it was not drawn (a screenshot) is
marked; if the game then reads its points (`krol.image_pixel`, `krol.image_combine`, or bytes put back as a picture),
the replay ends with `FAILED: no-waste: ...` and must be made without the option. Not with `KROL_SOUND` (krollua) or
`KROL_RELIVE_DRAWN` (krolrun). A chunk route then replays two to eight times as fast (most in games with many fades),
a scripted one two to ten times.

**Checkpoints.** While a route is replayed, the whole state of the game can be kept every so many route lines in a
folder, and a later replay can go on from the nearest checkpoint before a line instead of from the start. A
checkpoint names the program that made it, the package and the route (by their bytes); one made by another build,
from another package or along another route is refused. A replay gone on from a checkpoint keeps none itself.

- krolrun: the script line `checkpoints FOLDER [EVERY] [scenes]` before `relive` keeps one in FOLDER every EVERY lines
  (1000 if not said; with `scenes`, only where the scene is another than at the last one), and `relive FILE from LINE`
  goes on from the nearest one at or before LINE (`checkpoints FOLDER` naming the folder first). A checkpoint holds the
  game's saved state, its sounds as they play, the numbers its mechanics keep outside the saved game and the automatic
  player's settings, and is taken only right after a
  line where the route itself puts the game back from its saved state (`ahead`, `fresh`, `again`, `reload`), where
  nothing else is under way.
- krollua: `KROL_CHECKPOINTS=FOLDER[,EVERY[,scenes]]` keeps one between two frames every EVERY lines of the run (with
  `scenes`, at the first frame after that in which a scene was entered), and `KROL_RESUME=LINE` goes on from the
  nearest one at or before LINE. A checkpoint holds the whole interpreter (every value, function and table as it lies,
  so going through a table's keys keeps its order), the scripts' chances, the mixer, the films open, the pictures taken
  and the input as told. None is kept while a physics world exists (pachinko, the bento box: its library's state is
  not kept) or while a coroutine is under way; the tool says how many times none could be kept, and the first reason.

**Comparing two replays.** krolrun writes `relive-lineage.txt` (each `# at` line with the scene, the flags, the items
and a mark of the whole saved state) and `relive-moves.txt` (every change of scene). krollua prints each scene entered
with the chances (`KROL_REPLAY_SCENES`) and, with `KROL_REPLAY_STATE`, at every mark the time, a digest of everything
the scripts hold, the chances and the running mark; `KROL_REPLAY_STATE_LIST=MS,FILE` writes what the digest went over
at the first mark from that time on, a line a value, to find where two states part.

## Other tests

- The NEO kit's tests (`krolmeister-engine/tests/neo-kit-*`) and the sample game (`neo-sample`) test the NEO
  scripting interface on its own samples.
- The NEO editor's self-tests are in `krolmeister-neo/editor/tests`; `author-link.js` there drives the authoring link
  (the editor's debugging while playing) against `krolneo --serve`, and `author-smoke.html` the inspector on the page.
  `solvable.js` has the solver play every sample project through (`krolneo --solve`), and catches each fault of the
  sample made broken on purpose (`samples/broken-ends`).
- `krolmeister-engine/tests/run_solve.py KROLNEO OUT` proves, with no route written by hand, that the three NEO
  demos and the sample game can be won (each route found compared with its walkthrough) and that every kit test
  game's puzzles can be solved (`krolneo --solve`, the solver in `core/src/neo/runtime/51_authoring_solver.lua`).
- `krolmeister-emu/tools/check_no_authoring.py` proves a build for players holds nothing of the authoring aids
  (`build_clients.py` runs it after every build).
- The client harness (`krolmeister-emu/tests/client_harness`) drives a built client (Windows, browser or Android)
  through a step script you give it; see its README. The smoke floor's client layer needs no script written by hand:
  `python -m client_harness.make_smoke_scripts DIR` writes one for each engine family, with the way in from
  `tools/start_check.py` and every place to click where the engine reports it, and
  `python -m client_harness.smoke_clients PLATFORM --scripts DIR` runs them (pointer, typing, and the game moving
  after the app is paused).
