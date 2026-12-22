# The NEO editor

This guide is for makers of NEO games: how to use the NEO editor, from starting a project to exporting a release,
and how its tests are run.

The NEO editor makes NEO games: first-person mystery games over flat pictures, played by Krolmeister's NEO engine.
It runs in the browser from these files alone. There is nothing to install, and nothing is uploaded anywhere.

It edits scenes, click places, items, characters, conversations, puzzles, flags, the journal, tasks, hints, knowledge
(facts and deductions), documents, a clue board for planning the mystery, the script in several languages with
recorded voices, and Lua. It checks the game and writes a package that you share by hand. The package format and the
Lua API it writes against are in [neo-package-format.md](../../docs/spec/neo-package-format.md) (API 1).

## Starting

Open `index.html` in a browser.

- **Chrome or Edge** can work straight in a project folder. **Open folder** reads one, and **Save** (Ctrl+S) writes
  it back.
- **Other browsers** read a project from a ZIP file (**Open ZIP**, or drop the ZIP on the page). They save it as a
  ZIP download (**Download ZIP**).

**New** starts an empty game with one sketch scene. A sample project, *Three Rooms*, is in `samples/three-rooms`:
open that folder, or a ZIP of it. *The Case File* (`samples/case-file`) shows knowledge, a document and a clue board
(and its clerk, Mr. Hale, speaks in a custom timbre). *The Manor Clock* (`samples/manor-clock`) shows a cutscene and
schedules; *The Lighthouse* (`samples/lighthouse`) ends with a cutscene that turns a panorama's view.

## A project

A project is a folder:

| Path | What |
|---|---|
| `neo-project.json` | Everything the editor edits: the game's settings, scenes, items, characters, conversations, puzzles, flags, journal, tasks, hints and handlers |
| `scripts/*.lua` | Your own Lua, run after everything the editor defines |
| `clue-board.json` | The clue board (Knowledge, documents and the clue board, below); never put in packages |
| `pictures/`, `sounds/`, `fonts/` ... | Your assets: PNG pictures, Ogg Vorbis or WAVE sounds, TrueType or OpenType fonts |
| `manifest.json`, `game.lua` | Written by the editor on every save. Don't edit them; they are written again each time |
| `build/` | Packages the editor writes |
| `authoring/` | The inspector's start points (`starts.json`) and snapshots (`snapshots/*.json`); the package leaves it out |

Because of the generated files, a saved project folder is a NEO game folder too. The `krolneo` test tool plays it
as it is.

**Assets → Import files** (or dropping files on the page) adds pictures, sounds, fonts and scripts. Any other file is
refused, game packages included.

## Sketch first, then art

A scene with no picture is a **sketch**. The engine draws it from the scene's description, with each click place
shown as a flat shape of its kind (door, desk, person...) and its label. A sketch is a full scene: you can play it,
and a game may be made of sketches alone. The usual way to work:

1. Make the scenes as sketches. Give each one a description, and draw and label its click places.
2. Connect them, and play the game through.
3. Put a picture on each scene as its art is made. The click places stay where they are. The **Picture** box in the
   scene editor switches between the picture and the sketch, and the game's **Graybox** setting (the manifest's
   `graybox`) draws the places over the pictures while you work.

## Difficulty and accessibility

The game's page declares both
([neo-package-format.md](../../docs/spec/neo-package-format.md#difficulty-and-accessibility), "Difficulty and
accessibility"):

- **Difficulty levels**: one a line, easiest first, as `id | Name | what it changes`. With more than one, the player
  chooses at each new game. **Default level** names the one chosen first, and **in the menu** says whether the
  menu's Options show the level, let the player change it (freely, or only to an easier one), or leave it out. Scripts
  read it with `neo.difficulty()`.
- **Accessibility**: the stock options the game offers (no timers, countdown shown as a number, easier puzzles,
  captions that wait for a click, caption speed), and under **Own options** the game's own, one a line, as
  `id | Name | on` (`on`: on until the player turns it off). Scripts read them with `neo.option(id)`.

## Scenes

Pick a scene in the tree, or double-click it on the **Map**.

- **Rectangle**: drag to draw a click place.
- **Polygon**: click its corners, then click the first corner again (or double-click, or press Enter) to close it.
  Escape drops it and Backspace takes back a corner.
- **Select**: pick a place to edit it. Drag it to move it, and drag its corners to resize it. The arrow keys nudge it
  (Shift moves 10), and Delete removes it.

Each place has an id, a label, a sketch **shape** and color, an optional picture drawn at it, a pointer, a **Look**
line (said on a right click), and these parts:

- **When it is live**: conditions on flags, variables, items carried, scenes visited, tasks, journal entries, the
  clock, or a Lua expression. A place that is not live is not there at all. Two places in the same spot with
  opposite conditions make one thing that changes, such as a locked door and an open one.
- **A click**: a list of steps.
- **Items used on it**: steps for each item the player may use on it.

**Layers.** Each view (the scene, or a facing) is a stack of layers, as in a paint program. With none of its own it
has two: the picture underneath and the places over it. The **Layers** panel (beside the scene, with no place
picked) shows them top first:

- the box shows or hides a layer (in the game too); **lock** keeps what is on it from being picked or moved in the
  editor;
- the arrows reorder a layer, and **+ group** makes a group: its layers are blended together, then onto the rest as
  one;
- a layer picked has its opacity, blend (normal, multiply, screen, add, overlay, darken, lighten), offset, a warp of
  the whole layer, a picture or fill color of its own (night over a scene is a dark layer, not a second scene), clicks
  passing through it or stopped by it, and a condition for when it shows;
- **use** makes a layer the one new places go on. A place's **Layer** field moves it to another.

The **Change layer** step shows or hides a layer, fades it to an opacity, or moves it to an offset, at once or over a
time, while the game runs.

A place's **picture** may be a picture or a sprite sheet (with its **frame**, picked from the strip of frames). The
**Size**, **Warp** and **Corners** buttons choose the handles of the place picked: Size resizes the place; Warp
stretches or squashes its picture on either axis (the side handles), turns it (the handle above) and skews it (the
violet handles); Corners drags its four corners freely. The same settings are typed under **Warp its picture**.

**Facings** are turning views of one place. Add them with **+ facing**; the side edges then turn between them. Places
drawn on **All facings** are in every facing and show dashed inside one. A scene's **Back edge** is empty for a
close-up (it goes back to the scene beneath), a scene id to go there, or `none`.

## Steps and conditions

What something does is a list of steps:

- say a line
- go to a scene, open a close-up, or leave the close-up
- give an item, or take it away
- start a conversation, or open a puzzle
- set a flag or a variable
- write a journal entry, add a task, or mark a task done
- play a sound or music
- start a timer, or advance the clock
- a checkpoint, a win, or a loss
- run Lua
- **If**: a condition, with steps inside it

Steps are found in these places:

- a place's click and the items used on it
- a scene's entry and leaving
- conversation parts and replies
- puzzles (solved, left, wrong)
- item combinations
- handlers
- the game's start

Fields that name something offer the project's names as you type. The checks catch a name that does not exist.

## Conversations

The tree on the left shows the conversation from its start: each part, its replies, and where each reply leads. A
part met again shows as a link back. Parts that no path reaches are listed at the end.

- **A part** has its lines (with a speaker and a filter), its steps, and where it goes when it has no replies.
- **A reply** has its text and these settings:
  - *once only*, *not said aloud*, and *ends the conversation*
  - where it leads (**New part** makes the part it leads to)
  - when it is offered
  - the lines that answer it, and its steps

  A reply that neither leads anywhere nor ends the conversation returns to the same replies.

**Characters** have a name, a caption color, a filter (intercom, phone, radio, muffled) and a babble voice: pitch,
speed, timbre, variation and volume. The engine makes the voice from each caption's own text, unless the line has a
recording (Script and languages, below). The player's voice is on the game's page.

## Voices: custom timbres and Play

The six timbres (soft, reed, buzz, bright, breathy, hollow) are starting presets. **Custom timbre**, under a voice,
gives that voice a timbre of its own, starting from the preset's settings:

- **Harmonic mix and breath**: each harmonic's loudness (the voice's pitch first, then twice it, three times...), the
  tone's loudness, and the breath (noise in every letter);
- **Each letter's attack and fade**, in milliseconds;
- **Vowels and consonants**: a vowel's and a consonant's length, a consonant's loudness beside a vowel's, and the
  burst of noise that starts a hard consonant (k, t, p, s, c, x, z, q): its length, its loudness and how much of the
  tone stays under it.

Choosing another preset while the custom timbre is on offers to start it again from that one; **Reset to** puts back
the preset's settings. A value outside a setting's range is marked and listed in the checks (the engine keeps it
within). A voice with no custom timbre is written as before.

**Play** (with a line of your own, or a sample) plays the line as the game will say it: the engine's own babble,
asked through the authoring link while the game plays in the authoring player, else from the authoring player's page
held unseen in the editor (no window opens; its address is the Package page's **Player page**). Below the button it
says where the sound came from. Only when no player page answers does it make a rough preview in the browser, and it
says so.

## Progression

**Progression**, under the Map in the tree, is a read-only chart of how the story unlocks, drawn from the project's
own steps and conditions. It is laid out in layers from the start (left) to the win (right).

- **Boxes**:
  - the start and the win
  - scenes, items and puzzles
  - conversations, and their replies that are gated or do something
  - click places that do something and have a condition, and each item used on a place
  - handlers
  - **If** steps that do something
  - **Lua**, for conditions and steps written in Lua, and one box for your scripts
- **Arrows**: a dashed gray arrow where one box leads to another (a click goes to a scene, a step starts a
  conversation, opens a puzzle, gives an item or wins). A gold arrow where one box unlocks another: it sets a flag,
  gives an item, solves a puzzle (`solved.ID`), reaches a scene, writes a journal entry or finishes a task, and the
  other's condition reads it. The gold arrow is labeled with what it carries.
- **Red**: a box nothing reaches, a flag set but never read, a flag read but never set, and boxes in a cycle that
  only unlock each other. The marks are listed under the chart.

Lua is opaque. A Lua condition is taken to hold, and the names a script mentions in strings count as led to, as in
the checks. Drag to pan, use the wheel to zoom (**Fit** shows it all), and click a box to open it in the editor.

## Puzzle types

**Puzzle types**, under Puzzles in the tree (and **Puzzle types…** beside a puzzle's Kind), is a browser of every
type the kit offers: the stock kinds, every preset in the kit's schema, and the base kind `make`, grouped by family
(locks and codes, order and sequence, arranging, and so on).

- **Search** by name, by what the player does (*turn*, *drag*, *code*, *maze*...) or by family; the family list
  narrows it too.
- **A type** shows:
  - what it is and what the player does, a picture of its starting example, and the kinds of puzzle it makes;
  - its **inbuilt modifications**: each option in its group, with its id, what it takes, its default, whether it is
    offered by level, and what it does;
  - its part ids;
  - what a difficulty level and Easier change;
  - what **Detach to base** gives (a one-way change into the base kind that plays the same).
- **What every puzzle shares** is written once and linked from every type: parts, layout and moving parts; states and
  their looks; press behavior; outcomes on solve and on wrong; layers, warp and sprites; decor and spots; hints, Skip,
  levels and Easier; the second chance, replay, scores, rewards and the arcade; Graybox and Sketch only.
- **Use this type** makes a new puzzle of that type from its starting example and opens it. **Try it** plays the
  starting example alone through the same hand-over as a puzzle's Try it, without adding it to the project. Reached from
  a puzzle's Kind, **Make ... this type** gives that puzzle the type.

The words come from the kit's schema: a preset's `about`, `player`, `examples` and `start`, and an option's `help`
([neo-kit.md](../../docs/spec/neo-kit.md#options-schema), "Options schema"). Until a preset has its own, the editor's
`js/kit-docs.js` gives them. The part ids and pictures are those `krolneo` shows for each starting example
(`js/kit-types.js` and `types/`, written by `tests/kit-types.js --write`).

## The base view

A puzzle of the kind **make** is the kit's base itself ([neo-kit.md](../../docs/spec/neo-kit.md#a-make-definition), "A
`make` definition"). Its page shows the base as lists, under **The base**:

- **Structures**, **Takes (interactions)**, **Effects**, **Goals**, **More answers**, **Runners** and **Parts**: an
  entry a row, with its kind picked from the kit's kinds; **Edit** opens it in the same inspector as a preset's
  options, built from that kind's schema, and its other fields as JSON. Entries are added, moved up and down, and
  removed.
- **Services**, by name.
- **Rules**: check, lose, progress, reset, wrong on, try, each by the rules' schema.
- **More of the base**: every other key it holds, as JSON. Among them `layout` (the parts as a preset laid them out;
  the puzzle's own layout is joined over it, part by part) and `behavior_of` (the preset whose own drawing and timing
  it keeps).
- **By difficulty, and Easier**: the keys of the base that a level (`LEVEL|`), Easier at a level (`LEVEL|easier`) or
  Easier with no level (`|easier`) replace.

The puzzle's title, layout, decor, spots, layers, hints and steps are its own, as for every puzzle, and are joined
over the base as the kit joins a maker's keys over a preset's. In the project the base is the puzzle's `base` (as the
engine reads it; a key `#N` is the number N, for a Lua table that mixes a list with named keys) and `base_by`.

**Detach to base**, under a preset puzzle's options, turns it into a make puzzle that plays the same. It asks first,
since it is one way: the options panel is gone and the puzzle cannot be turned back. The engine itself makes the base:
the editor hands a small package to the player (as Try it does), which opens the preset for the puzzle's options, and
for each level and Easier that change them, and sends back what it opened as. A preset whose base holds Lua functions
cannot be detached in the editor; the puzzle is then left as it was. The player must be one that passes that back (the
browser client does). The stock kinds with pages of their own (code, order, match, sequence) are not detached in the
editor. **Use this type** on the base kind in Puzzle types makes a make puzzle of two lamps to light, to start from.

## The rest of the tree

- **Items**: name, picture or icon kind, look line, and what combining it with another item does.
- **Puzzles**: the kit's kinds.
  - *code*: dials and Try
  - *order*: pieces swapped into order
  - *match*: left and right joined in pairs
  - *sequence*: buttons pressed in a shown order against time
  - *custom*: Lua that draws and moves the puzzle
  - after these, every **preset** of the puzzle kit ([neo-kit.md](../../docs/spec/neo-kit.md))

  A preset's page has its **options panel**, built from the kit's schema alone (`js/kit-schema.js`, written by
  `tests/kit-schema.js --write` from `krolneo --kit-schema`):

  - a table for each group of options, with a field for each option by its type;
  - numbers checked against their range, and yes/no and choices picked ("the kit's" is the default);
  - lists as words separated by commas or as JSON, and grids and graphs as JSON or one row a line;
  - a part offering the puzzle's parts, a picture with **Pick** (the game's pictures and sprite sheets as
    thumbnails), and a sound with a button to hear it.

  A blank field keeps the default, and a value that does not fit is marked and not kept. An option the kit offers by
  level has a column for each difficulty level and for **Easier**. Options left from another preset are listed, to
  clear.

  Solving a puzzle sets the flag `solved.ID`.

  **Hints** on a puzzle's page are given by the Hint button while it is open, one at a time; *First hint at once*
  (below) says the first as it opens.

  **Layout** shows the puzzle at the game's scene size, every part where the kit puts it:

  - Drag a part to move it and its corners to resize it (the arrow keys nudge the part picked). **Reset** puts it
    back.
  - A part picked has a picture or sprite frame, a sketch shape, a color, a label (or none), its text's size and
    color, **Hidden**, **No state marks**, a layer, its own press behavior and sounds.
  - **State** previews every part in a state (hover, pressed, lit, selected, correct, solved, disabled). With a state
    chosen, the part picked gets a look for it: a picture or frame, color, shape, label, a shift (a key sunk 2 points
    when pressed) and a warp. Fields left blank keep the normal look.
  - **+ decor** adds a picture or shape that is drawn but never clicked (under the kit's parts, or over them), with a
    condition for when it is drawn; **+ spot** adds a place to click with steps of its own and a condition for when it
    is there (a Lua step there can call `p.solve()`).
  - **Warp** and **Corners** give the picked part's or decor's picture handles, as in the scene editor.
  - **Layers** (the tab beside **Parts**): the puzzle's own layers, as for scenes; its defaults are the backdrop and
    the parts over it.
  - **Outlines**, **Hidden parts** and **Sketch only** change only the view.

  The part ids are the kit's ([neo-package-format.md](../../docs/spec/neo-package-format.md#parts), "Parts"): `dial:N`,
  `up:N`, `down:N` and `try` (dials); `display`, `key:N` (in the order of the keys), `clear` and `enter` (a keypad);
  `slot:N`, `piece:ID` (a piece's look, wherever it lies) and `try` (order); `left:N` and `right:N` (match); `button:ID`
  and `timebar` (sequence); and `title`, `prompt`, `leave` and `skip` for every kind.

  **Options of a ... puzzle** are the kind's own: a code puzzle's input (dials, or a keypad: its keys, extra keys
  among them, as many to a row and of what size, a display that may hide what is typed, Clear and Enter keys), dials
  that wrap or stop, turn by their arrows, a click on their face or dragging, turn back, and are checked by Try or at
  once; order puzzles' swapping or sliding, pieces that stay once right or show as correct, and a Try button; match
  puzzles where one takes several, a wrong pair undoing the pairs, and the line's color and width; sequence puzzles
  with the order shown or hidden (clued elsewhere, as for stepping stones) and what a wrong press does.

  **Behavior**, for every kind: how parts take a press (momentary, released after a delay, sticky, latched), what
  becomes of the parts when it is solved (kept, released, locked, lit; shown solved for a time) and on a wrong try
  (kept, released, flashed for a time), a reset after a wrong try, and sounds on press, release, wrong and solved.

  **By difficulty, and easier** is a grid on each puzzle's page: a row for each setting and a column for each of
  the game's difficulty levels, then **Easier** (used while the player's Easier puzzles option is on, on top of the
  level). A blank cell keeps the puzzle's own setting. The rows are the kit's stock settings for the kind:

  - every kind: the first hint at once (from the puzzle's hints), and a Skip button after a number of wrong tries
    (0: none)
  - *code*: dials given, and a tolerance for each dial
  - *order*: places given, and whether it is shuffled
  - *match*: pairs given
  - *sequence*: steps used, wrong presses allowed, and the times (a time of 0: no limit)

  A number row takes only a number and a yes/no row only yes or no (or 1 and 0); a cell that does not read so is
  marked and not kept. An own setting keeps what is typed as words, unless it is a plain number (`0042` stays
  `0042`). A setting the kind no longer has (after the kind was changed) shows as its own row, to clear.

  **Own settings** adds rows by name; a custom puzzle reads them in `p.def`.

  **Try**, at the top of each puzzle's page, plays that puzzle alone in the browser client (the same hand-over
  as **Play**). Beside it are the difficulty level to try it at (when the game declares levels) and **Easier** (when
  the game offers the Easier puzzles option). The editor writes a trial package from the project, so the puzzle has
  the same pictures, sounds and settings:

  - The puzzle opens at once, at that level and with Easier on or off.
  - Solved or left, the player says so ("Solved", "Solved (skipped)", "Left") and opens the puzzle again fresh.
  - A wrong try is said ("Wrong: " and the text), and the puzzle stays open as in the game, so the wrong tries count
    toward a Skip button.

  **Graybox** and **Sketch only** beside **Try** show the puzzle with its parts and spots outlined with their ids, or
  drawn as if no picture existed.

  The puzzle's own steps (when solved, left or wrong) do not run in a trial, since they could move the story. Nor
  do the game's start steps, or what its scripts would do at the start (`neo.on_start`); flags and variables take
  their starting values. The trial is a game of its own (`ID-try`), so the game's saves and options are left alone.

- **Sprite sheets** (on the game's page): a picture of frames of one size, with the frame size, the number of
  frames, the time each shows and whether it loops. Its name goes wherever a picture does.
- **Flags and variables**: listing them lets the checks catch misspellings. The page shows where each one is read
  and set.
- **Journal and tasks**: the entries and tasks that steps write.
- **Hints**: the first hint whose condition holds is given.
- **Handlers**: named steps that a timer, an alarm or a countdown calls.
- **Scripts**: your Lua files. A script runs at start once it is on the scripts list.
- **Package → See the generated script** shows the Lua the editor writes.

## The Lua editor

Its features:

- highlighting and line numbers
- a quick check as you type: unclosed strings, comments, brackets and blocks are marked in the margin
- completion of the NEO API (Ctrl+Space, or as you type `neo.`). Inside a string it completes the project's
  names: scenes, items, flags, files...
- find and replace (Ctrl+F, Ctrl+H)
- Tab and Shift+Tab to indent and outdent, and Enter keeps the indentation

## Checks

The list under the page is kept up to date as you work. Click a line to go to its place. It reports:

- **errors**:
  - missing scenes, items, conversations, puzzles, characters, entries or handlers
  - a missing start scene
  - parts and facings that do not exist
  - missing sounds
  - Lua slips
  - puzzle answers that cannot be given
  - duplicate ids
  - parts, places, decor and spots on layers that do not exist; two layers with one id; sprite sheets with no
    picture; free corners without eight numbers
  - a keypad answer its keys cannot type
  - puzzle settings of the wrong type, and "steps used" of 0
- **warnings**:
  - scenes the start cannot reach
  - conversations never started, puzzles never opened, items never given
  - conversation parts never reached
  - flags read but never set
  - names missing from the flags list
  - places that do nothing
  - missing pictures (the sketch is drawn instead)
  - a puzzle layout for a part the puzzle does not have, a spot that does nothing, a setting left from another kind,
    a first hint at once with no hints, a Change layer step naming a layer nothing has
- **notes**: for example, when nothing wins the game yet.

A name that your Lua mentions in a string counts as used and reached. Scripts can lead anywhere, so the checks give
them the benefit of the doubt.

## Package

**Package** writes `ID.krolpkg`: one uncompressed ZIP holding the manifest, the generated script, your scripts and
your assets. The editor's own file and `tests/`, `build/` and hidden files are left out. With a folder open, the
package is written to `build/`; otherwise it is downloaded. Every Krolmeister client with NEO opens it, and you share
it by hand.

## Play in the editor

**Play** writes the package and hands it to the browser client in a window of its own. **Graybox** and
**Sketch only** beside it (pressed or not) play it with every place, part and spot outlined with its id, or with
every scene and puzzle drawn as if no picture existed; they go to the player as the manifest's `graybox` and
`sketch_only`. A puzzle's **Try it** button hands over a trial package the same way. Set the player's address on the
**Package** page. By default it is `http://127.0.0.1:8765/`: the authoring player, the browser client's build made
for the editor (`python krolmeister-emu/tools/build_clients.py web-authoring`), served on this computer by
`python krolmeister-emu/platforms/web/serve.py --authoring`. With it the inspector works while the game plays (see
[Debugging while playing](#debugging-while-playing)). The browser client for players (served by `serve.py` alone; on
the project's web site, the site's own player, which the page names in `<meta name="krol-player">`) plays the game
the same way, without the inspector. If the player does not answer, the package is downloaded so you can open it in
the player by hand.

### The hand-over

The editor and the player talk by window messages:

1. The editor opens the player page in a window named `krol-neo-play`.
2. When the player can open a game, it tells the window that opened it:
   `{ type: "krol-player-ready", protocol: 1 }`.
3. The editor answers with the package:
   `{ type: "krol-play-package", protocol: 1, name: "ID.krolpkg", bytes: ArrayBuffer }`. It sends this again on each
   later Play while the window is open.
4. The player opens the bytes the same way it opens a chosen package. It takes a package only from the window that
   opened it. With a game already open, the page starts afresh, which closes that game, and reports ready again, so
   the editor sends the package again.

The browser client's shell (`krolmeister-emu/platforms/web/shell/page.js`) does both sides of this; the page must be
a NEO or MONO build.

The authoring player also carries the inspector's link (only that build has it,
[clients.md](../../docs/spec/clients.md)): when a game has opened it tells the editor
`{ type: "krol-author-opened", protocol: 1 }`; the editor's commands come as `{ type: "krol-author", cmd }` and go to
the engine; its answers and each frame's reports go back as `{ type: "krol-author-reply", reply }`, and the engine's log
as `{ type: "krol-author-log", text }`. The commands, the reports and their fields are in
[neo-package-format.md](../../docs/spec/neo-package-format.md#the-authoring-link), "The authoring link".

## Debugging while playing

Play opens the **inspector** beside the project (**Inspect** in the top bar shows and hides it). While the game plays
in the authoring player it shows the game as it is now, and changes it:

- **State**: where the game is (the scene, with **Go** to any other; the day and time, with **Set the clock**), the
  conversation or puzzle open, the countdown and the time played; every flag (a box to set it on or off; **+ Set
  flag**), value (typed in place; **+ Set value**), item carried (**Remove**; **+ Give**), journal entry and task (a
  box for done), timer (**Now** runs it out, **Remove** stops it) and clock alarm. **Watch** (+) beside one adds it to
  the watch list.
- **Watch**: the flags, values and items you watch, and Lua expressions (`neo.clock.time()`,
  `neo.var.clues >= 3`), each worked out in the game as it plays.
- **History**: every change as it happens, newest first: a flag, a value, an item, the journal, a task, a timer, the
  clock, a scene entered, a conversation begun or ended, a reply chosen, a puzzle opened, closed or solved, the ending.
  Each says what caused it (a click on a place, with the item in hand; an item used with another; a reply; a
  conversation's part; a scene entered; a handler, for a timer or an alarm; a puzzle's own steps; the game's start;
  the inspector itself) and the step that made it (the scene, place and step, the conversation's reply, the puzzle's
  On solve...; a click on it opens it in the editor), or the script's file and line. A filter narrows the list.
- **Breakpoints**: the game pauses when a flag changes (or becomes a value), a value changes (or passes one: `=`,
  `~=`, `<`, `<=`, `>`, `>=`), an item is given or taken, a scene is entered, a conversation begins, a puzzle opens or
  is solved, a script error happens, a step runs (chosen from every step of the project, by where it is), or a line of
  Lua runs (in `game.lua` or a script of yours). It finishes the frame it is in and pauses there: no time passes and no
  click reaches the game, and the game shows that it is paused and why. For a step or a line, the inspector shows the
  running steps' own values at that line. **Step a frame** plays one frame and pauses again, **Step to the next
  change** plays on to the next change, scene, conversation or puzzle, **Resume** plays on. **Pause** pauses at once.
  Each breakpoint has a box to turn it off.
- **Jump**: a new game at any scene, with the state a natural route there gives: the steps on the way (from the
  progression chart: the boxes that lead there, and for each condition on the way the box that makes it hold, in the
  order the story reaches them) set their flags, values and items, the journal and tasks, and the scenes visited. The
  route is shown first, and what cannot be known (Lua on the way) is said. Lines of your own go over it: `flag NAME =
  true`, `value NAME = 3`, `item ID`, `without ID`, `clock 2 14:30`, `level ID`. **Save as a start point…** keeps it
  under a name ("day 3, after the radio") in the project's `authoring/starts.json`; each start point has **Jump**,
  **Edit** and **Remove**. A start point is worked out again from the game as it is now, so it follows your edits.
- **Snapshots**: **Take a snapshot…** keeps the game exactly as it is, under a name, as a file of the project's
  `authoring/snapshots/` (saved with the project); **Restore** puts the game back to it. When the game has changed
  since, each snapshot says what no longer fits (its scene or facing gone, an item it carries gone, a flag no step
  uses any more); a snapshot whose scene is gone is not put back.
- **Log**: the game's log, and each script error with its line, the step it is in (a link to it) and what was running.

**Hot reload.** With **Live reload** on, each edit is sent to the game as it plays, a moment after you stop typing:
the text, places, steps, conversations, puzzles, pictures and sounds as they now are, without a restart. The game goes
on where it is; a conversation going on goes on with its part as now written, and a puzzle open is closed, to be opened
again. A change it cannot take (the scene the game is in removed, the screen size, the difficulty levels, a script
that stops) is said, and **Restart here** plays the project as it is now from where the game was (a snapshot taken,
the new package played, the snapshot put back). **Reload now** sends the whole game again.

The `authoring/` folder is the project's own: the package leaves it out. The same jump and snapshot work from the
command line, for tests: `krolneo GAME --author FILE` runs the link's commands in FILE (one JSON command a line, `hello`
first) before its script, and `node tests/author-start.js PROJECT --scene ID [--over "flag NAME; clock 2 14:30"]`,
`--start "NAME"` or `--snapshot "NAME"` writes those commands for a scene's route, a start point or a snapshot of the
project. The sample (`samples/three-rooms`) has two start points and a snapshot in its `authoring/` folder.

## The look

The editor, the browser client and NEO's own in-game interface share one design language
([docs/spec/neo-design.md](../../docs/spec/neo-design.md)): the same color roles, type, spacing, corners, focus
ring, icons and words. In the editor:

- **Colors** (the switch in the top bar) shows the editor light, dark, or as the system has it, remembered in this
  browser.
- `editor.css` begins with the tokens (CSS custom properties) and the shared components (button, field, tabs, panel,
  notice); every page's style uses only the tokens. `js/theme.js` holds the icon set (the same strokes as the
  in-game icons), the tokens' colors for drawing on canvases, and the switch. A button labeled with a lone glyph
  (✕ + − ↑ ↓ ← → ▶) is drawn with its icon and named for screen readers.
- **Look** in the tree sets the game's own interface: a dark or light scheme and any color, size or typeface over it,
  with a preview of a caption, the replies, the menu and the bar drawn as the player draws them. It becomes the
  manifest's `theme` (only what differs from the scheme); the checks report a color not written as `#rrggbb` or
  `#rrggbbaa` and a size below 1.

## Knowledge, documents and the clue board

The package format is in [neo-package-format.md](../../docs/spec/neo-package-format.md#knowledge-and-documents),
"Knowledge and documents".

**Knowledge** (in the tree) holds what the player can learn, kept apart from flags:

- **The notebook**: a tab of the journal, laid out as people (each one's facts under their name, with where each was
  learned) or as a board of cards (a column for each category, a thread from each fact of a deduction to its
  conclusion). Its title, the note shown as a fact is learned, the player's words for a wrong link, the categories
  (one a line, `id | Name`) and where the documents kept are listed (the journal, the menu, both, or neither).
- **Facts**: an id, the text the notebook shows, a category (people, places, clues, motives, alibis, or the game's
  own), whom or what it is about, and words for where it was learned (else the notebook names the document, person,
  place or puzzle). *Not shown* keeps a fact out of the notebook; conditions still read it.
- **Deductions**: the facts that make it (two or more), its conclusion (words, or a fact it teaches), what the player
  says when it is made, the reply to a near miss (some of its facts, not all) and to a wrong link that shares one of
  its facts, a hint (given by Hint once its facts are all known), *made by itself* (no link needed), and steps when it
  is made.
- **Wrong links** with words of their own, and **where each fact is learned and read**.

Steps: **Learn a fact**, **Forget a fact**, **Make a deduction**, **Read a document** (at a page), **Keep a document**
(without opening it) and **Close the document**. Conditions: **Fact known**, **Deduction made** and **Document kept**,
in places, replies, hints and every other condition. An item's **Reads** names a document a click on it in the bar
opens.

**Documents** (in the tree; **+** adds one): letters, newspapers, files, books, notes, photos and tickets. A document
has a title, a kind (its icon in the list), a typeface (`arial`, or a kind the manifest's `fonts` names, such as a
handwriting), paper and text colors, a page size, whether it is kept once read, listed, and opened again at the page
last read, and steps when it opens and closes. Its **pages** are tabs (**+ page**, earlier, Remove page); each page
has a picture, a heading, its text, its own typeface, size and colors, and a **transcript** (what the reader's Read
button shows: for a picture, or a hand hard to read). The page's preview shows it as the reader will: **drag** on it
to draw a **spot**, drag a spot to move it and its corner to size it. A spot has an id, a label, the facts it
teaches, a line the player says, a condition and steps.

**The clue board** (in the tree) plans the mystery on cards: the truth (the solution), suspects, motives, means,
opportunities, clues, red herrings, alibis and notes. **+ card** adds one; drag cards about; **Link…** joins the card
picked to the next one clicked (with a label). A card the player finds is linked to where it is found: a scene, a
click place (`scene/place`), a conversation, a reply (`conversation/part/number`), a document, a puzzle, an item, a
fact or a deduction. The truth says where the solution is needed (the win, a puzzle, a conversation, a reply, a
scene or a deduction); a clue may name its own. The meaning of a link comes from the cards it joins: the truth and a
suspect (the culprit), the truth and a clue (the solution needs it), a suspect and a motive, means, opportunity or
alibi (theirs), a suspect and a clue or red herring (pointing at them).

The board is kept in the project's `clue-board.json` (never put in packages), so a game written by hand has one too.
Its checks, beside it and among the project's: every clue the solution needs is found somewhere the game has and the
player reaches; no clue is only found after it is needed (by the progression chart's order); each suspect has a red
herring or an alibi; the culprit has a motive, means and an opportunity; red herrings and alibis are met somewhere.
For a game whose story is in Lua, `tests/clue-board.js` checks the board against a real play-through instead.
**Progression** shows each clue, red herring and alibi found as a box led to from where it is found, and each clue the
solution needs pointing on to where it is needed; documents and deductions are boxes of their own. **Writer's view**
opens the mystery as a page to print: the truth, each suspect with motive, means, opportunity, alibis and red
herrings, every clue with where it is found, the facts and deductions, every document's words, and the board's
checks.

## Check solvable

**Check solvable**, on the Progression page, proves the game can be finished with no route written by hand. The
authoring player (Play opens it, if it is not open) plays a new game of its own the way a player does: it clicks every
place that is live, uses each item on the places that take it and on the items it goes with, chooses every reply,
turns and goes between scenes, reads documents, waits for timers and the clock, and solves each puzzle (the answer a
stock kind knows, else a search of the puzzle's own state). The game you were playing there is left as it was.

The report sits beside the chart:

- **Winnable or not**, and the shortest route found (made shorter after it is found), step by step: **Open** shows
  the scene of a step, **Replay to here** plays the route in the player up to that step (at the replay speed set in
  Settings), and then you play on from there. **Replay** plays it all. **Save as a test** keeps the route in the
  project as `tests/solved-route.txt`, a script `krolneo --script` plays back.
- **Problems**, each with Open (what is at fault) and, where there is one, Replay to here: a **dead end** (after this
  step no ending can be reached: the player is stuck), **doomed** (only a loss can follow; Try again recovers, so it
  is a warning), a **puzzle not solved** (with why: every state its parts reach tried, so proven unsolvable, or the
  search's budget ran out), and **script errors** met on the way.
- **Content no route reaches**: scenes, facings, places that never become clickable, items never given,
  conversations never started, conversation parts and replies never shown.
- The **endings** reached (each win and loss, with its length) and every **puzzle** met, solved or not, and how.

When the game cannot be won, the report says how far the search got. **Settings** sets the budgets: the states to
find a win in, to explore, to try for dead ends, and the moves a puzzle's search may try. Budgets are counts, so the
same project always gives the same report; raise them for a large game when the report says a budget ran out.

Beside each puzzle's **Try it**, **Check solvable** tries that puzzle alone (at the level and with Easier as set
there) and says whether it can be solved, how, and in how many actions.

A puzzle in your Lua can give its answer to the solver as `solution = { "click puzzle:a", ... }` (the test tool's
commands) or `solve = function(p) return { ... } end`; without one it is searched. The solver is described in
[neo-package-format.md](../../docs/spec/neo-package-format.md#solvability-the-solver), "Solvability: the solver"; from
the command line it is `krolneo GAME --solve FOLDER`.

## Releasing: credits, achievements, versions and export

**Credits**, in the tree, are shown when the game is won (before its ending box, which then has a Credits button)
and from the menu's Credits:

- a heading, and whether they scroll up the screen (at a speed) or show a page for each section (with Next, or
  turning by themselves after a time);
- their own music, a background color or picture, and a last line;
- sections, each a heading (and a picture above it, if wanted) and its rows: a role and the names under it, one a
  line. **+ music credits** and **+ art credits** make sections whose rows are a piece, who made it and its license
  or source; **+ thanks** a section of plain lines.

**Achievements** are the player's: kept across saved games and new games, listed from the menu's Achievements (how
many are earned, each with its name and what it is for, a counted one with how far the player has got), and
announced in a notice at the top of the screen when earned. Each has an id, a name, a description, an icon (a
medal is drawn without one), whether it is hidden until earned, and how it is earned:

- by an **Award achievement** step, put wherever it is earned;
- when a condition holds (checked as the game plays);
- when a variable reaches a number;
- when the game is won.

**Export**, at the end of the tree, is where a version leaves the editor:

- **Release checklist**: the version raised since the last release, the game found winnable (the last report of
  **Check solvable** this session; its button opens the Progression page, where it is), every check clean, the icon
  present (square, 512 points or more; 1024 suits every store), the credits, and an app id of the game's own.
- **The app**: the name under its icon, the file name of its program and package, its app id (`com.maker.game`), a
  version code (from the version if empty), its own icon (the game's if empty) and the color behind it. They become
  the manifest's `app`.
- **For the stores**: a summary, a description, the genre, content rating, languages, keywords, website and contact
  (the manifest's `store`), written into the metadata text.
- **Versions and old saves**: **Mark VERSION as released** once a version is out. From then on every rename and
  removal of a flag, variable, item, scene, puzzle, journal entry or task is tracked (each record keeps a key of its
  own in the project, so a rename is known as one), and once the version is raised the editor writes the upgrade
  that carries a save of the last release over: those renames and removals, the values to carry over to new ones,
  the values an older save does not have yet, where a save goes whose scene was removed, or why older saves cannot
  carry over. The steps of earlier releases stay in the manifest's `upgrades`. For anything else a script calls
  `neo.upgrade(function(from, state) ... end)`. A save of a newer version, or one that cannot be carried over, is
  refused with a notice that says why.
- **Web site**: a ZIP of the browser client (NEO alone) and the game, opening straight into it, for any static host or
  for itch.io as an HTML game. The player's files come from the player page when it lists them
  (`player-files.json`, written by the web-site build), or from its folder. The web site's player plays the original
  games' packages too; its list names the NEO player beside it (`neo/`), which is the one taken.
- **Windows**: a ZIP of a folder holding the Windows client (a NEO build, `Krolmeister-X.Y.Z-windows-neo.exe`,
  chosen here) named for the game, with its icon and version put in, and the package beside it of the same name.
  Started, it goes straight into the game, under its title; its settings and saves are its own
  (`%APPDATA%\NAME`).
- **Android**: the exact command for `krolmeister-engine/tools/neo_export.py android`, which makes an APK of the game
  alone with its own app id, name, icon and version through the Android build. It is signed with the developer's own
  keystore, named by a signing file, or with the debug key; never with Krolmeister's own.
- **Store material**: a ZIP of the icon at every store's size (Google Play, the App Store, the Microsoft Store,
  Steam, itch.io, a web site, Android's launcher, Windows), the metadata text, and the achievements as a table (JSON
  and CSV, with empty columns for each store's own ids). Screenshots come from the game itself: a `krolneo` script
  that plays to each point wanted and says `shot NAME.png` there, run by `neo_export.py store ... --shots SCRIPT`.

`neo_export.py` makes the same web site and Windows program as this page (it runs the editor's own export code,
`tools/export.js`, under Node).

## Cutscenes

The package format is in [neo-package-format.md](../../docs/spec/neo-package-format.md#cutscenes), "Cutscenes".

**Cutscenes** (in the tree; **+** adds one, with a fade from black and a caption track to start from) open as a
timeline under a stage:

- **The stage** shows the cutscene at the playhead the way the player draws it: the scene it plays over (chosen
  beside the zoom; its picture, or its sketch with its click places), or a color or a backdrop picture, then the
  pictures, shapes, text and films, the camera, fades, the letterbox bars, and the caption on the veil in the game's
  look. Over a panorama scene the stage shows its panorama turned as the view track turns it (yaw, pitch and zoom or
  field of view, held within the panorama's limits, its direction written in the corner). **The whole stage** view
  shows a stage larger than the screen with the camera's frame on it.
- **The timeline**: a lane for each track (a picture, shape, text, film, click place, the camera, a panorama's view, a
  fade, captions, a sound, music, a layer, flags, steps, a wait for a click), its keys as diamonds (values that move) or
  dots (moments), and bars for what lasts (a caption's reading time, a layer's fade). Double-click a lane to add a key
  (holding the values the track has there, so nothing jumps); drag keys along it (Shift picks more; they move together);
  **Snap** to 50 ms up to seconds, or to other keys and the playhead; **Zoom** (or Ctrl and the wheel); drag the ruler
  to scrub. Space plays from the playhead, K keys the picked track at the playhead, Delete removes keys, the arrows step
  a frame (with Shift, from key to key).
- **Keys** are edited beside the stage: their time, the values they set (an empty field takes the value from the
  keys around it, shown grayed), and the **easing** as a curve (linear, in, out, in and out, smooth, overshoot,
  bounce, cut, or a curve of your own). **Paths**: with a key picked that moves something, its path is drawn on the
  stage with ticks at even times (so the easing shows); drag the key's point or the path's points, double-click the
  path to add a point, Alt-click one to remove it. Dragging a picture on the stage moves it at the playhead (a key
  is made there if there is none).
- **The cutscene's settings** (**Settings**): what it is shown over, the stage's size, its length, whether the
  player may skip it (always, once seen to its end, never), what a save made during it resumes to (its start, or
  after it as if skipped), the letterbox, the bar, the music after it, the scene it plays on entering (once or each
  time, with a condition), and the steps after it.
- **Play in the player** plays it from the playhead in the authoring player (Play opens it if it is not open), by
  the authoring link, with the project as it is now.
- **Checks**, beside it and among the project's: pictures, sprites, sounds and music missing; a caption with neither
  words nor a line, a line id that does not exist, an unknown speaker; a click place, layer or scene that does not
  exist; keys at the same time setting the same values, a caption or fade lasting past the next key, captions on
  two tracks overlapping, keys after its end; a cutscene never played.

Steps: **Play cutscene** and **Skip the cutscene**; condition: **Cutscene seen**. Its steps keys and the steps after
it are compiled to handlers in game.lua (`cutscene.ID....`), which the manifest's cutscene names. In the progression
chart a cutscene is a box: what plays it leads to it, entering its scene leads to it, and the flags and steps it sets
come from it.

## Schedules

The package format is in [neo-package-format.md](../../docs/spec/neo-package-format.md#schedules), "Schedules".

**Schedules** (in the tree) is a grid of the day's hours, a day at a time (the tabs, named by the clock's day names),
against people (**by person**) or against places (**by place**). Each slot is a bar: drag it to move it, drag its
ends to change its times (by quarter hours); by place, drag it to another place's row to move it there. Double-click
an empty hour to make a slot for that day. Slots of the same person that both hold are **clashes** (the earlier
listed wins), and so are two people in one click place at once: marked on the grid and listed. A slot with a
condition is drawn dashed: **conditions** are left out (the clock alone) or taken as holding.

A slot (picked on the grid) has its days (none: every day; a slot for some days wins over one for every day), its
times or a part of the day, **rounds** (every so many minutes, for so long, from so far into each: a watchman's
rounds), the scene, a facing, the click place they are at, what they are doing, a pose (the place's picture then), a
frame, the conversation a click starts then, a look, and a condition. A person has where they are when no slot holds.
In the scene editor, a click place's **Who** makes it theirs: it is there only when their schedule says.

**Where is everyone** answers for the time picked on the grid (click the ruler or type it): each person's scene and
place, what they are doing and until when, with buttons to open the scene, to show it in the **Progression** chart,
and to **Jump here** in the authoring player at that day and time; **Set the playing game's clock** sets the time in
the game playing (the authoring link).

**Waiting and the day's parts** (the button above the grid): the day's parts (a name and its start, a line each),
the day names, whether the player may wait (a menu entry, where, not while some flags are set, during a countdown,
the words when refused and as time passes), the panel's choices (minutes, or until a time, a part of the day, the
next change, or sleep), and sleeping (where, from when to when, the time it wakes at, the words, the steps on
waking). A click place may open the waiting panel or sleep (the place's form). Steps: **Wait**, **Sleep**, **Open the
waiting panel**; condition: **Someone is in a scene**. A NEO game written by hand keeps its schedules, cutscenes and
waiting rules in its manifest, and the editor reads them in when it opens the game.

## Script and languages

**Script and languages**, in the tree, is the game's script: every line it says or shows, with its id, speaker, scene
and where it is (a click on that opens it). The format is in
[neo-package-format.md](../../docs/spec/neo-package-format.md#languages-and-voices), "Languages and voices".

- **Line ids.** The editor gives every line an id of its own (`l12`) the first time it sees it, and keeps it through
  edits of its text and renames of its scene, item or character; a copied record's lines get new ones. Lines are:
  places' labels and Look lines, Say steps, Win and Lose texts, conversation lines and replies, scenes' titles and
  descriptions, items' and characters' names, journal entries, tasks, hints (the game's and each puzzle's), puzzle
  titles, prompts and part labels, facts and deductions, documents' headings, text and spots, the credits and the
  achievements. Translations and recordings are found by these ids, so a line keeps both when its text is corrected;
  its translation then shows **out of date** until it is looked at again.
- **Languages.** The first in the list is the one the game is written in; **+ language** adds one by its tag (`de`,
  `pt-BR`) and makes its table, `languages/ID.json`, a file of the project (and of the package). Each language has a
  name in its own words, a typeface (a kind such as `courier`, or a font file in the project; characters it lacks are
  taken from the interface's own), whose recordings it is heard with (its own, another language's for subtitles over
  them, or none), and **Pictures…**: pictures shown in its place (a sign with words on it). **At the first start**,
  a game with more than one language asks the player, the system's language chosen first.
- **Translating.** Choose the language under **Translation**: each line has a field for its translation, its state
  (*translated*, *missing*, *out of date*, with the text it was made from) and a note for translators. **Show**
  narrows the list to lines not translated, out of date, without a recording or with one of the wrong length, or
  shows **the interface's words** (the menu, options, saves, journal), each with the engine's own beside it.
  **Speaker** and **Find…** narrow it further. **Play in this language** plays the game in it, whatever the player's
  choice in the player.
- **For translators.** **Export CSV** and **Export XLIFF** write a file a language with every line and the interface's
  words, each with its id, kind, speaker, scene, context, note, source and translation; **Import translation…** reads
  either back. A row made for another source than the line's text now is taken but kept out of date; rows that name
  no line of the game are listed.
- **Recorded voices.** With **Recordings** on, each spoken line shows its recording in the language chosen under
  **Recordings**: *missing*, *present* with its length, or *wrong length* (far longer or shorter than its words take
  to say), with **Play**. **Record** records it from the microphone in the browser (a WAVE file, at
  `voices/LANGUAGE/ID.wav`); **Import recordings…** takes files named by line id (`l12.ogg`, `l12.wav`). A line with
  cue marks (`|`) has a field for its recording's cue times. A line with no recording is heard as babble (or silence,
  as **A line with none** says), and the music is lowered under a voice as **Music** says.
- **Voice-actor scripts…** opens a printable script a character (or everyone), in story order, in a language, each
  line with its id (the recording's name), where it is said and the translators' note.
- **Checks**: lines not translated and translations out of date, a language at a time; spoken lines without a
  recording and recordings of the wrong length, a language at a time; a table that is not JSON, a language listed
  twice, a typeface or a swapped picture not in the project.

A game written by hand in Lua gets the same from `krolmeister-engine/tools/neo_lines.py` (catalog, update, sheet,
fill, check). *The Escape Room at Larkmoor* is in English and German that way, with a few synthetic test recordings
(`make_voices.py`) to show timing, cue marks and filters.

## Panoramas and 3D models

The package format is in [neo-package-format.md](../../docs/spec/neo-package-format.md#panoramas-and-models), "Panoramas
and models". The sample `samples/lighthouse` has both: a keeper's room that is a cube turned between four facings, a
storeroom that is a sketch room, a lantern gallery that is a sphere with a gull and a glow laid on it, a music box
looked at closely and turned over to find its keyhole, and a lens to turn until its arrow faces the player.

**A panorama scene.** On a scene's settings, **Make it a panorama** turns it into a view that goes all round (**Make
it flat** turns it back). Import the panorama's picture under Assets and name it as its **Picture**: the editor tells
its kind by its shape and shows it beside the picture (a **cube**: six square faces side by side, front, right, back,
left, up, down; a **sphere**: twice as wide as high; a **cylinder**: any other strip that goes round), with what is
wrong with it. **Six faces of a cube** takes a picture a face instead. **Kind** says it outright. The rest: the
**View** (the field of view across, in degrees), the **Zoom** (narrowest and widest, for the wheel), how far the view
may look down and up (**Pitch**), the **Yaws** of a part view (a picture that covers less than all round), the
**Heading** (the picture's middle), where it **Starts** (**Set to the view now** takes the editor's view), the edges'
**step**, the **turn time**, and whether it is dragged, turned by the keys or by the edges, pans as the pointer rests
on an edge, and keeps its view between visits. With no picture it is a **sketch room** built from the scene's color
and description.

The scene editor then shows the panorama as the game does: **View** draws it turned (drag anywhere that is not a place
to turn it, the wheel zooms, the arrow keys turn it with nothing picked; in the game the arrows and Home turn it too),
**Strip** lays the whole sphere flat (yaw across, pitch down) with the view now outlined on it, and **Preview turning**
turns it all the way round. The badge on the toolbar names the kind and size (red when something is wrong with the
picture).

- **Box** drags a click place as a box of directions (yaw, pitch, width and height in degrees); **Polygon** clicks
  its corners as directions. Both draw on the View and on the Strip.
- **Select** picks a place, drags it about the sphere, and drags a box's corners or a polygon's corners. A place's
  **Area** is its direction: the box's yaw, pitch and size typed, **To polygon** or **To box**; **On the screen**
  keeps a place where it is on the screen as the view turns (a frame, a button).
- **Facings** are directions here: a facing's tab turns the view to it, and its **Direction** (yaw and pitch) is
  typed, or **Set to the view now**. A facing's rectangles from a flat scene stand where that facing looks; **Stand
  by direction** gives one a box of directions of its own.
- A **layer** of a panorama scene may stand in the world: **On the sphere** gives it a box of directions, where its
  picture is laid (and warped); other layers are over the screen.

Steps: **Turn the view** (to a yaw and pitch, over a time; in a scene's entry it turns from the start view),
**Turn the view to a place**, **Look at an item closely** and **Show or hide a model's part**.

**3D models.** Import OBJ files (with their MTL and PNG textures), glTF files (with their .bin) or GLB files under
Assets; the tree's **Models** lists them. A model's page shows it as the game draws it: drag to turn it, the wheel
zooms, a click picks a point (its part and where it is). Beside it: its triangles (against the game's limit), parts,
materials, size and any texture or buffer missing.

- A scene's **Model** (on its settings) shows a model in it: a close-up with something to turn over. An item's
  **Looked at closely** names the model the player sees on a right click on the item in the bar (or the step Look at
  an item closely).
- **Regions and parts…** opens the model's page for that scene or item: its **Start** (yaw, pitch and zoom; **Set to
  the view now**), its zoom range, the axes it turns about and how fast. **Regions** are click places on the model:
  **+ region**, then click the model where it is: the region takes the part clicked, the point and the side it
  faces (a region is there only while that side is turned toward the player: a keyhole underneath). **The whole
  part** drops the point; **From every side** drops the side. Each has a label, a pointer, a look, a condition and
  steps, as a click place has. **Parts** can be hidden until a condition holds (a key that slides out), and shown or
  hidden by the step.
- A **model puzzle** is the puzzle type **Turn a model** (`turn_model`, in the family Objects in 3D of Puzzle types): the
  model, the side that must face the player (`face`, a direction such as `1, 0, 0`), how far off it may be, how it
  is turned and when it is judged.

The checks report a panorama picture that is missing, not a PNG or not of its kind's shape (a sphere not twice as wide
as high, a cube not six squares, a cube's face not square, a cylinder too thin to tilt or taller than wide), an odd
field of view, a place by direction with no size or past the pole, places by direction on a flat scene, a model that
is missing or cannot be read, a texture or buffer it needs that is missing, more triangles than the game's limit
(**Most triangles a model** on the Game page, 20000 when empty: the engine draws models in software), and a region or a
hidden part on a part the model does not have.

## Renames and your Lua

Renaming changes every reference in the project's data, and its exact names in your own Lua: the files in `scripts/`
(and the project's other `.lua` files, not the generated `game.lua`), **Run Lua** steps and **Lua** conditions.

- **Ids** (scenes, items, characters, conversations, puzzles) are renamed in their **Id** field; **flags and
  variables** under **Rename** on the Flags and variables page; **files** by **Rename…** on the Assets page (a file
  keeps its kind; in a folder the old file stays on disk, since the editor never deletes files).
- When your Lua names it, a preview lists each line that changes, by file (or step, or condition) and line, before and
  after. **Rename everywhere** makes them; **Rename, leave the Lua** renames the data alone; **Cancel** renames nothing.
- Only exact name references change: strings in the API's own forms (`neo.go("hall")`, `neo.push`, `neo.visited`,
  `neo.scene`, `neo.scene_now() == "hall"`; `neo.give`, `neo.take`, `neo.has`, `neo.hand`, `neo.item`; `neo.character`,
  `neo.say("clerk", text)`; `neo.talk`, `neo.conversation`, `neo.talking() == ...`; `PUZZLES["safe"]`,
  `neo.puzzle.open_now() == ...` and the flag `solved.safe`; `neo.flag.name` and `neo.flag["name"]`; `neo.var.name`
  and `neo.var["name"]`), with brackets or without, compared either way round; and for a file, any string that is its
  path exactly. Comments, other strings and words that only look alike are left, and so are names held in a variable
  or built from parts.

## Scripts changed outside the editor

In a project folder (Chrome or Edge), the editor looks at your scripts every second and a half, and whenever its page
comes back into view. A script changed on disk by another editor is read in again (and a game playing in the
authoring player picks it up, as it does an edit made here). When the editor's copy has edits not yet saved, it asks
which to keep: the file on disk, or the editor's copy (which saving then writes over the file). Nothing is written
over without asking.

## Limits

- Files are never deleted from a project folder. To drop an asset, delete it from the folder yourself.
- The editor writes packages uncompressed. ZIP files read in are stored or deflated (deflated ones need a browser with
  `DecompressionStream`).

## Tests

- `node tests/space.js [KROLNEO FONTS OUT [--runtime DIR]]` checks panoramas and 3D models without a browser: the
  sample `samples/lighthouse` compiled (a cube panorama with facings as directions, places by box and by polygon, a
  sketch room, a sphere with layers on the sphere and on the screen, a Turn the view step, an item looked at closely
  with regions and a hidden part, a Turn a model puzzle) and checked clean; a panorama's kind told by its picture's
  shape; models read alike from OBJ, glTF and GLB (the engine test game's box, written all three ways); the view's
  math; a model drawn and picked (turned over, the keyhole underneath); and each check caught on a broken copy. With
  `KROLNEO`, the sample is written out as a game folder and played to its win by
  `samples/lighthouse/tests/walkthrough.txt`.
- `node tests/release.js [KROLNEO FONTS OUT [--runtime DIR] [--exe WINDOWS_PLAYER]]` checks the release side without a
  browser: credits, achievements and the Award achievement step as the manifest and the Lua have them, their checks,
  a version marked released with a flag and an item renamed and a journal entry removed since (the upgrade table),
  and the exports (a game's own web site, the metadata text, the achievements table, the Android command, the store
  icons the same as `neo_export.py`'s). With `KROLNEO`, the sample is played across versions: 1.0.0 saves partway
  (an achievement earned), 1.1.0 loads that save with its renamed flag and item and goes on to the win (the credits
  paged, and again from the ending box; the step's and the win's achievements earned, the first not again), and
  1.0.0 refuses the save of 1.1.0. With `--exe`, the Windows program is made from that player and its resources read
  back.
- `node tests/solvable.js KROLNEO FONTS OUT [--runtime DIR] [--only NAME]` compiles every sample project and has the
  solver play it through (`krolneo --solve`): each is winnable with nothing wrong and its route plays back to the win,
  unless the sample's `tests/solve-expect.json` says what the report must hold instead. `samples/broken-ends` is made
  broken on purpose (a dead end: the only key thrown in the fire; a puzzle that cannot be solved; a scene no route
  reaches), and the check must find each.
- `node tests/languages.js [KROLNEO FONTS OUT [--runtime DIR] [--write]]` checks lines, languages and voices without a
  browser, over the sample with a second language added: every line given an id, kept through a rename and an edit,
  a copied record given its own; the ids compiled into the Lua and the languages and recordings into the manifest; a
  translation's state (translated, missing, out of date once its source changes); each check (not translated, out of
  date, no recording, wrong length, a bad table, a missing swapped picture, a language twice); CSV and XLIFF written
  and read back (an older source taken out of date, an unknown id told apart); recordings imported by name; WAVE and
  Ogg lengths; the voice actors' script. With `KROLNEO`, the interface's words are compared with the runtime's
  (`--write` keeps them as `js/interface-texts.js`), and the sample is played in German: a line translated and timed by
  its recording, a conversation line and a reply translated, the interface's words.
- `node tests/cutscenes.js [KROLNEO FONTS [--runtime DIR]]` checks cutscenes and schedules over every game that has
  them (the samples, the demos read in from their manifests, the engine's `tests/neo-cutscenes`): each compiled and
  checked, a hand-written game's cutscenes read in and written out unchanged, each check caught on a broken copy, the
  easings, paths and rounds. With `KROLNEO`, what every cutscene shows at moments across it and where everyone with a
  schedule is, every seven minutes of every day, are asked of the runtime (`test cutscene_state`, `test where`) and
  compared with the editor's preview and grid. `samples/manor-clock/tests/walkthrough.txt` plays that sample to its
  win; the smoke test opens the timeline and the schedules view, drags a key and a slot.
- `node tests/knowledge.js [KROLNEO FONTS OUT [--runtime DIR]]` checks knowledge, documents and the clue board
  without a browser: the sample `samples/case-file` compiled (facts, a deduction, the notebook, a document with a
  spot, Read and Learn steps, Fact known conditions, an item that reads a document) and checked clean; each of their
  checks caught on a broken copy; the progression chart's boxes for documents, deductions and the board's clues; the
  writer's view; the board left out of packages; a play-through's order. With `KROLNEO`, the sample is written out as
  a game folder, played to its win, and its board checked against that play-through.
- `node tests/clue-board.js KROLNEO FONTS GAME [--script FILE] [--runtime DIR] [--out DIR]` checks a game's
  `clue-board.json` against a play-through of its walkthrough (`GAME/tests/walkthrough.txt` unless given): every place
  a card names is one the game has, every clue the solution needs is found, and found before it is needed. It writes
  the writer's view to `OUT/writers-view.html`. The three NEO demos each have a board.
- `node tests/voices-lua.js [KROLNEO FONTS OUT [--runtime DIR]]` checks voices, renames and outside edits without a
  browser (`check.js` runs it too): every preset's settings, custom timbres compiled into the script and the manifest
  (and none where there is none), their checks; a rename of every kind changing each known form in scripts, Run Lua
  steps and Lua conditions by file and line, and leaving comments, other strings and lookalikes; the data's rename of
  a flag, a variable and a file; a script changed on disk read in again, the maker asked where the editor's copy has
  unsaved edits (both answers kept). With `KROLNEO`, the sample plays in `krolneo --serve`: each stock timbre heard
  through the authoring link's `voice` is the engine's own babble to the last sample, each editor preset spelled out
  over another preset sounds exactly the same, and a character's voice is as the game holds it.
- `node tests/check.js [PROJECT] [OUT]` checks the format code without a browser. It checks the sample project,
  compiles it, writes the package and reads it back, and confirms that a broken copy is caught. It checks a trial
  package (well formed, at the level and option asked for, opening the right puzzle) and the progression chart of
  the sample (its boxes, arrows and layers) and of a broken copy (each red mark), and the options panel's model over
  a schema of every type. It checks the Puzzle types page: every type listed once and in a family, every option
  shown, search by name, deed and family, a puzzle of every type made by Use that compiles and passes the checks, and
  Try it's trial package. With `OUT`, it also writes the package, the game folder and the safe's trial package there.
- `node tests/look.js` checks the design language: the editor's icons and in-game tokens are the runtime's, a
  game's look compiles to the manifest's theme and is checked, and the style sheet colors everything through the
  tokens.
- `node tests/kit-layout.js KROLNEO FONTS OUT [keys] [--runtime DIR]` checks the editor's copy of the kit's default
  layout against the engine: it writes a game with a puzzle of each kind, and `krolneo` says where the middle of each
  clickable part is. With `keys`, keypads, dials turned by their face and an order puzzle with Try are checked too.
- `node tests/kit-run.js KROLNEO FONTS OUT [--runtime DIR]` plays what the editor writes for a changed puzzle and a
  layered scene in `krolneo`: a keypad with an extra key, moved and restyled keys with looks, a hidden Clear, decor, a
  spot with steps and puzzle layers, a night layer holding a place, and the Change layer step.
- `node tests/kit-schema.js KROLNEO FONTS OUT --runtime DIR [--write]` checks the options panel against the kit's
  schema as `krolneo` writes it: every preset's options grouped, and every default read back as itself. A probe
  preset with an option of every type (added to a copy of the runtime's last part in `OUT`) is opened in `krolneo`
  with the values, level values and Easier values the editor writes. With `--write`, the schema is kept as
  `js/kit-schema.js`.
- `node tests/kit-base.js KROLNEO FONTS OUT --runtime DIR [--all] [--family NAME]` checks the base view: a make
  puzzle written and played, a code puzzle made in the editor detached and played (solved, a wrong try, a level), and
  for one preset of each family the family's own test game played with its own scripts, every preset puzzle it opens
  detached by the editor and opened as a make puzzle in its place (a wrapper in a copy of the runtime's last part in
  `OUT`). `--all` plays every script of each family.
- `node tests/kit-types.js KROLNEO FONTS OUT [--runtime DIR] [--write] [--only a,b]` opens in `krolneo` the puzzle
  that Use this type makes of every type (after `tests/kit-schema.js --write`): each compiles, checks clean, opens
  without being solved at once and has parts of its own. With `--write`, each type's part ids are kept in
  `js/kit-types.js` and a picture of it in `types/`.
- `samples/three-rooms/tests/walkthrough.txt` plays the compiled sample to its win in `krolneo`:
  `krolneo OUT/three-rooms.krolpkg --script samples/three-rooms/tests/walkthrough.txt --fonts FONTS`.
- `samples/three-rooms/tests/try-safe.txt` plays the trial package of the sample's safe (also written to `OUT`):
  a wrong try, leaving and solving, each said, and the puzzle opened again:
  `krolneo OUT/three-rooms-try-safe.krolpkg --script samples/three-rooms/tests/try-safe.txt --fonts FONTS`.
- `tests/smoke.html` runs the page itself through every page, drawing, typing, undo and packaging, a puzzle's Try,
  the progression chart (drawn, and a click on a box opens it), the puzzle layout view (a part dragged and resized,
  a look for a state, decor and a spot, a picture turned, stretched and given a free corner), puzzle and scene layers
  (added, locked, hidden, chosen for new places), the options panel of each preset (typed, picked, by level), and
  Play's Graybox and Sketch only, and the Puzzle types page (searched, narrowed by family, a type opened with every
  option, Try it, Use this type, and a type chosen from a puzzle's Kind), a voice's custom timbre (started from its
  preset, changed, compiled; Play asking the link) and a rename's Lua preview, confirmed. In headless Chrome:
  `chrome --headless=new --allow-file-access-from-files --virtual-time-budget=10000 --dump-dom tests/smoke.html`.
  The page ends with `SMOKE PASS` or `SMOKE FAIL`.
- `node tests/author-link.js KROLNEO FONTS OUT [--runtime DIR] [--project FOLDER] [--demo PACKAGE]...` drives the
  authoring link headless: the editor's own session code (`js/authoring.js`) talks the protocol to the game `krolneo
  --serve` plays (a build for tests has the authoring aids). Over the sample (or another project) it checks the
  map from compiled lines to steps; the browser client's shell for players (no link) and for the authoring build (the
  worker passing commands and reports on); the inspector's edits (a flag, a value, an item, the clock) and a Lua
  watch; a jump to every scene the progression reaches with its route's state, a start point, and the same jump from
  the command line (`krolneo --author FILE`); the walkthrough played with breakpoints on a flag, a step, a scene and
  the puzzle (paused: no time and no click; a frame stepped; on to the next change), every change in the history with
  its cause and step; snapshots kept, put back, and what no longer fits after an edit; hot reload (a new place picked
  up, a removed scene asking for a restart, a restart from the current state); and a script error's line, step and
  cause. Each `--demo` package (any NEO game) gets hello, a jump, a snapshot round trip and pausing and stepping.
- `tests/author-smoke.html` runs the inspector on the page itself, with a stand-in player in a frame: Play opening
  it, each tab, a flag set, an item given, the clock, a Lua watch, breakpoints (a step's sent as its line), a jump
  and a start point, a snapshot taken and restored, a hot reload after an edit, a pause and Resume, an error with its
  step. In headless Chrome:
  `chrome --headless=new --allow-file-access-from-files --virtual-time-budget=20000 --dump-dom tests/author-smoke.html`.
  The page ends with `AUTHOR SMOKE PASS` or `AUTHOR SMOKE FAIL`.
