# The NEO package format and Lua API (API 1)

This page is for makers of NEO games and for anyone working on the NEO engine: the package format and the Lua API a
game is written against. The engine and its runtime are in `krolmeister-engine/core/src/neo/` (`runtime/*.lua`).

A NEO game is a new game made for Krolmeister's NEO engine: its own pictures, sounds, text and Lua. It is played by
every client built with NEO (the MONO and NEO flavors), from the same `.krolpkg` packages the supported games use,
and listed in the same launcher.

## The package

A **folder** (a maker's working copy) or a **package**: the same files in one uncompressed ZIP (every member stored,
method 0), named `NAME.krolpkg`. `krolmeister-engine/tools/neo_pack.py FOLDER` checks the manifest and makes the
package, leaving out the game's own tools and tests (Python scripts, a `tests/` folder, hidden files) and its clue board
(`clue-board.json`). Clients open packages; the test tool `krolneo` opens both.

| Path | What |
|---|---|
| `manifest.json` | The manifest (below), UTF-8 JSON |
| `main.lua` | The game's main script (or the one the manifest names); it may run others with `neo.include` |
| any `*.lua` | Further scripts, Lua 5.1 |
| any `*.png` | Pictures: scenes (drawn fitted to the scene's part), items, close-ups, puzzle backdrops |
| any `*.ogg`, `*.wav` | Sounds and music: Ogg Vorbis, or WAVE with 8- or 16-bit PCM, mono or stereo |
| any `*.ttf`, `*.otf` | The game's own typefaces, if it names them in the manifest (or a language does): plain TrueType or OpenType (a collection gives its first font; WOFF and WOFF2 are not read). Each is checked by OTS, the OpenType Sanitizer, before use, and drawn from the copy OTS writes; a font OTS refuses is not used (its text takes the default typeface) and the log says why |
| any `*.obj` (with `*.mtl`), `*.gltf` (with `*.bin`), `*.glb` | 3D models for items looked at closely, close-ups and model puzzles ("Panoramas and models") |

Paths are the game's own, with `/` between folders; a package ignores their case.

## The manifest

| Key | | What |
|---|---|---|
| `format` | required | `"krolmeister-neo"` |
| `api` | | The NEO API the game was made for (1). A later engine plays every earlier API |
| `engine` | | `"neo"` |
| `id`, `title`, `version` | required | The game's id (lower case, `-` between words), its title, its version (`"1.0.0"`) |
| `year`, `maker` | | Shown in the launcher |
| `icon` | | A PNG for the launcher |
| `start` | required | The first scene: `"id"` or `["id", "facing"]` |
| `main` | | The main script (`"main.lua"` if not said) |
| `screen` | | `[width, height]` of the screen, `[1280, 800]` if not said. Clients fit it to the window or display, its shape kept |
| `scene` | | `[width, height]` of the scene's part, at the top of the screen; `[screen width, screen height - 80]` if not said. The bar (inventory and buttons) takes the rest; with less than 48 rows left, the bar lies over the scene's bottom. The bar shows the items carried in slots of 56 points (64 apart), as many as fit left of its buttons (Hint, Journal, Menu: 84 points each), 14 at 1280 wide with all three buttons (16 with two); arrows (`bar:previous`, `bar:next`) and the wheel over the bar bring on the rest |
| `seed` | | The seed of the game's chance (`math.random`), 1 if not said: the same seed plays the same on every platform |
| `player` | | `{ "name", "color", "voice" }` of the one playing (character id `"player"`) |
| `characters` | | `{ id: { "name", "color", "voice", "filter" } }`, as `neo.character` gives them |
| `voices` | | `{ id: { "pitch", "speed", "timbre", "variation", "volume" } }`: each character's babble voice (below) |
| `clock` | | Turns the game clock on and shows it on the bar: `{ "start_day": 1, "start": "08:00", "minutes_per_second": 0, "periods": [["morning", "06:00"], ...], "day_names": ["Monday", ...], "hours": 12 }`. `minutes_per_second` above 0 moves the clock as time passes (not while talking or paused) |
| `fonts` | | `{ kind: "fonts/file.ttf" }`: the game's own typefaces by kind (`"arial"`, `"arial-bold"` are the interface's) |
| `texts` | | The interface's own words, reworded or translated: `play`, `relaxed`, `on`, `off`, `menu`, `journal`, `tasks`, `hint`, `resume`, `save`, `load`, `new_game`, `quit`, `back`, `try_again`, `play_again`, `leave`, `try`, `empty_slot`, `slot`, `saved`, `loaded`, `no_hint`, `the_end`, `lost`, `day`, `no_entries`, `wrong`, `cannot_use`, `nothing_happens`, `time_up`, `options`, `difficulty`, `choose_difficulty`, `skip`, `clear`, `enter`, the stock options' names (`no_timers`, `countdown_number`, `easier_puzzles`, `caption_hold`, `caption_speed`) the caption speeds (`speed_normal`, `speed_slower`, `speed_slowest`), and the waiting panel's (`wait`, `wait_next`, `wait_for` (a format: hours, minutes), `wait_until`, `sleep`) |
| `take_sound` | | A sound played when an item is given |
| `hints` | | `true`: the Hint button shows whenever there are hints, not only while a countdown runs |
| `hint_cost_ms` | | Time a hint takes off the countdown |
| `hint_voice` | | The character who gives hints (`"narrator"` if not said: no name, no voice) |
| `babble` | | `false`: no babble voice at all |
| `captions_wait_for_click` | | `true`: captions stay until clicked |
| `checkpoint_at_start` | | `false`: no checkpoint at the start of a new game |
| `arcade` | | Arcade in the menu: `true` opens an arcade menu of every repeatable puzzle; a defined puzzle's id opens that one ([neo-kit.md](neo-kit.md), The arcade menu) |
| `difficulty` | | The game's difficulty levels (below): `{ "levels": [{ "id", "name", "about" }, ...], "default": "id", "menu": "show" \| "change" \| "lower" \| false }` |
| `accessibility` | | The player's options the game offers (below): `["no_timers", { "id", "name", "default", "values" }, ...]` |
| `relaxed_option` | | `true`: offers the stock option `no_timers`, named by the text `relaxed` ("Relaxed: no countdowns"); the same as declaring it in `accessibility` |
| `relaxed_default` | | `true`: `no_timers` is on until the player turns it off |
| `graybox` | | `true`: every click place is drawn as its sketch over picture scenes too, and every puzzle part and spot is outlined with its id (for working on a game) |
| `theme` | | The look of NEO's own interface (Theme, below): `{ "scheme": "dark" \| "light", role: color, token: number, "font", "font_bold" }` |
| `sketch_only` | | `true`: every scene, item and puzzle is drawn as if no picture existed (its sketch instead); clients and `krolneo --sketch-only` may also turn it on |
| `sprites` | | Sprite sheets by name (Pictures, below): `{ name: { "picture", "frame_w", "frame_h", "frames", "ms", "loop" } }` |
| `knowledge` | | Facts, deductions and the notebook (Knowledge and documents, below) |
| `documents` | | Readable documents, and where those kept are listed (Knowledge and documents, below) |
| `cutscenes` | | Cutscenes by id (Cutscenes, below) |
| `schedules`, `waiting` | | Where people are by the clock, and when the player may wait or sleep (Schedules, below) |
| `languages`, `language` | | The game's languages, the first its own, each with a table of translations; `language` names the one language of a game with no others (Languages and voices, below) |
| `recordings` | | Recorded voices by line id, and the music lowered under them (Languages and voices, below) |
| `credits`, `achievements`, `upgrades` | | The credits, the achievements, and the steps that carry a save of an earlier version over (Releases, below) |
| `app`, `store` | | The game as an app of its own and its store's words, for the exports (Releases, below) |

## Theme

NEO's default interface (the bar, the menu and its panels, captions, replies, the journal, the level choice,
endings, the countdown, labels, puzzle buttons, the graybox) is drawn from one table of tokens, the design language
of [neo-design.md](neo-design.md). The manifest's `theme` changes it for one game; every key is optional, and a game
without `theme` has the dark scheme.

| Key | What |
|---|---|
| `scheme` | `"dark"` (the default) or `"light"`: the set of colors the rest change |
| a color role | `ground`, `surface`, `raised`, `line`, `text`, `muted`, `accent`, `accent_text`, `selected`, `mark`, `danger`, `warning`, `success`, `note`, `control`, `control_hover`, `control_line`, `control_text`, `disabled`, `disabled_text`, `veil`, `veil_text`, `scrim`, `page`, `page_text`, `page_muted`, `page_line`, `page_tab`, `scene_text`, `scene_title`, `graybox`: `"#rrggbb"`, `"#rrggbbaa"`, a palette name or `[r, g, b, a]` ([neo-design.md](neo-design.md) says what each colors) |
| `radius_control`, `radius_panel` | Corner radius of buttons, tabs and labels; of panels, captions and the countdown (points; 0 for square) |
| `line_thin`, `line_thick`, `focus_width` | Line weights: edges, a panel's edge and a held item's, the keyboard's focus ring |
| `text_small`, `text_body`, `text_reply`, `text_title`, `text_display` | Text sizes in points: labels and the clock; captions and buttons; replies and a puzzle's prompt; titles; endings and the countdown |
| `font`, `font_bold` | The typeface kinds for text and bold text (`"arial"`, `"arial-bold"`; a game's own from `fonts`) |

A theme changes looks only: every button, reply, slot and tab stays where it is and keeps its size, so a game's tests
hold whatever its theme. `neo.theme()` gives the table in use (colors as `{r, g, b, a}`), for a game's own drawing
in its interface's colors. The keyboard works every panel: Tab or an arrow key moves a focus ring through its
buttons (and through a conversation's replies), Enter or Space presses the one in focus.

## Difficulty and accessibility

**Difficulty levels** are the game's own: the manifest's `difficulty` lists them in order (`id`, `name`, and `about`,
a line under the name), names the `default` (else the first), and says how the menu's Options show the level:
`"show"` (the default: shown, not changed), `"change"` (a click moves to the next level), `"lower"` (a click moves
to the level before, down to the first) or `false`. With more than
one level, a new game (also New game and Play again) begins with the player's choice of level; the start scene is
entered once it is chosen. The level is part of the game's state: kept in saves, and trying again keeps it. Scripts
read it with `neo.difficulty()` and decide what each level changes (dialogue, hints, timers, anything);
`neo.by_difficulty{...}` picks a value by level. Puzzles map their settings per level (Puzzles, below).

**Accessibility options** are the player's, set in the menu's Options at any time and kept with the player's options
(`neo-options.sav`), not with saved games. A game offers only the options its manifest's `accessibility` declares,
each with its own default. Stock options, which the engine itself honors:

| Option | What |
|---|---|
| `no_timers` | No countdown runs or shows, and no puzzle is timed (the old Relaxed; `neo.relaxed()`) |
| `countdown_number` | A countdown shown as a bar, or not shown, is shown as minutes and seconds |
| `easier_puzzles` | Puzzles open with their `easier` settings (Puzzles, below); what else it eases is the game's choice |
| `caption_hold` | Captions stay until clicked |
| `caption_speed` | Captions stay longer: `1`, `1.5`, `2` (normal, slower, slowest) |

A declared option is a stock id, or `{ "id", "name", "default", "values" }`: a stock one renamed or with another
default, or the game's own, on or off (default off), or with `values` (`[value, ...]` or `[[value, "name"], ...]`) a
choice the menu steps through. Scripts read every option with `neo.option(id)`; an option not declared is off.

## Scenes, facings and sketches

A scene is drawn from its **picture** where it has one, and as a **sketch** where it has none (or the picture is
missing): a plain backdrop in a palette color, its **description** as a caption-styled block at the top, and each
click place as a flat shape of its kind with its label. Sketch scenes are first-class: a game may be made of them
alone, or mix them with pictures scene by scene, and a maker uses them as a graybox until the pictures are drawn.
An item without a picture is likewise a flat icon of its kind with its name.

- **Coordinates** of click places are the scene's own points (`[1280, 720]` by default), from its top left.
- **Facings** are turning views of one place: `facings = { {id = "north", ...}, {id = "east", ...} }`. Each facing
  has its own `picture`, `description`, `color` and `places`; the scene's own `places` are in every facing. With
  more than one facing, the left and right edges turn (pointers `turn-left`, `turn-right`), unless `turn = false`.
- **Close-ups**: a place's `zoom = "scene"` (or `neo.push`) opens a scene over the one now; its bottom edge goes
  back (`back` pointer). `back = "scene"` on a scene makes the bottom edge go there instead; `back = false` hides it.
- **Close-ups** are left by going: `neo.go` (or a place's `go`) from a close-up clears the stack of close-ups, so
  the scene gone to has no way back.
- **Variants**: `picture`, `description`, `color` and a place's `look` and `when` may be functions, asked each time.
- **Decorations**: a place with `decor = true` is drawn (its `picture`, and its sketch where it has a `shape` or
  `draw = true`; its `text`, in `size` and `text_color`) in its turn among the places, but is never clicked, labeled
  or listed; `when` works as for others.
- **Layers**: a scene (and each facing) may have `layers` (Layers, below); its picture and places are its two own
  layers, `backdrop` and `places`.

**Palette colors** (`color = "..."`, or `"#rrggbb"`, or `{r, g, b[, a]}`): slate, sand, sage, rose, night, cream,
brick, sea, plum, moss, wood, stone, gold, silver, ink, paper, sky, red, green, blue, yellow, white, black, gray,
teal, orange, brass, steel.

**Shape kinds** (a place's `shape`): door, exit, window, desk, table, counter, person, shelf, bookcase, cabinet,
chair, box, chest, crate, luggage, mailbag, safe, machine, panel, keypad, picture, painting, lamp, plant, phone,
computer, bed, sign, note, stairs, clock, item, water; any other name is a plain labeled outline. A place given as
`poly` is drawn as its own polygon.

**Icon kinds** (an item's `icon`): key, note, letter, paper, ticket, book, coin, ring, card, photo, phone, bottle,
tool, box; any other is a round token with the name's first letter.

### Click places

A place is `{ id, label, rect = {x, y, w, h} | poly = {x1, y1, x2, y2, ...}, ... }` with:

| Field | What |
|---|---|
| `shape`, `color` | Its sketch (drawn in a sketch scene, or over a picture with `draw = true`) |
| `picture` | A picture drawn at the place (an object over the scene) |
| `pointer` | The pointer over it (else chosen by what it does): `arrow`, `look`, `zoom`, `go`, `back`, `turn-left`, `turn-right`, `talk`, `take`, `use` |
| `when` | A function: the place is live only while it gives true |
| `go` | A scene (or `{scene, facing}`) a click goes to |
| `zoom` | A close-up scene a click opens |
| `look` | A line the player says (also on a right click) |
| `take` | An item a click gives; the place is gone once it was given |
| `talk` | A conversation a click begins |
| `on_click(place)` | What a click does (before all of the above) |
| `puzzle(place)` | A function opening a puzzle (as `on_click`; the pointer shows `use`) |
| `use = { item = function(place, item) }` | What an item in hand does on it; the item goes back to the inventory |
| `on_item(item, place)` | Any item in hand used on it (returning false: "That doesn't work here.") |
| `sound` | A sound each click plays |
| `decor` | `true`: a decoration, drawn only (above). Its `picture` is drawn at the rectangle's top left at its own size, or fitted to the rectangle with `fit = true`; `opacity` 0-255 |
| `warp`, `frame` | The picture's options (Pictures, below; a `quad` in the scene's points) and, for a sprite, its frame (else it is animated) |
| `read` | A document a click opens in the reader (Knowledge and documents, below) |
| `learn` | A fact (or a list) a click teaches, after what the click does |
| `who` | Whose place it is: live only while their schedule puts them here, with their slot's pose, conversation and look (Schedules, below) |
| `wait`, `sleep` | `true`: a click (with nothing else to do) opens the waiting panel, or sleeps, by the game's `waiting` rules |

What a click does, in order: an item in hand is used (`use`, then `on_item`); else `on_click`, `puzzle`, `talk`,
`take` (with `look` said), `zoom`, `go`, `look`.

## Pictures: parts, warps and sprite sheets

Wherever a picture is placed (`neo.draw.picture`, a puzzle part's look, a decoration, a click place's `warp`, an
item's `warp`), these options may go with it:

| Option | What |
|---|---|
| `src = {x, y, w, h}` | Only that part of the picture |
| `sx`, `sy` | Squashed or stretched along each axis (1 as it is) |
| `rotate` | Turned by so many degrees, clockwise |
| `origin = {x, y}` | What `sx`, `sy`, `rotate` and `skew` turn about, in points from the box's top left (its middle if not said) |
| `skew = {x, y}` | Slanted by so many degrees along each axis |
| `flip` | `"x"`, `"y"` or `"xy"`: turned over within its place |
| `quad = {x1, y1, x2, y2, x3, y3, x4, y4}` | Its four corners (top left, top right, bottom right, bottom left) placed anywhere, in perspective: lines stay straight, as on a flat thing seen at an angle |
| `alpha` | 0 to 1 |
| `blend` | A blend mode (Layers, below) |
| `frame` | A sprite's frame (below) |

Each point of a warped picture is weighed from its four nearest, so it is smooth at any size. **Sprite sheets** are
named in the manifest's `sprites` (or by `neo.sprite(name, def)`): `picture`, `frame_w`, `frame_h` (frames in rows,
left to right, as many to a row as fit), `frames`, `ms` (each frame's time, 100 if not said) and `loop` (`false`:
it stops on the last). A sprite's name serves wherever a picture is named: it is drawn at its `frame` (from 1),
else animated by the time played. `neo.draw.sprite(name, frame, x, y, w, h, opts)` draws one frame (`frame` nil:
the frame its animation shows now; `{ms = t}`: the frame at that time).

## Layers

A scene (with its facings and close-ups) and a puzzle are each drawn as a stack of layers, bottom to top, as in a
picture editor. A stack is a list of layers:

```lua
layers = {
    { id = "night", name = "Night", color = { 20, 30, 80 }, blend = "multiply", opacity = 0.7, clickthrough = true },
    { id = "door", opacity = 0, places = { { id = "door", label = "A door", rect = { 590, 118, 100, 170 }, go = "hall" } } },
    { id = "vines", layers = { { picture = "vine1.png" }, { picture = "vine2.png", offset = { 40, 0 } } }, opacity = 0.8 },
}
```

| Field | What |
|---|---|
| `id`, `name` | Its id (for `neo.layer`, parts' `layer`, and the two of its own below) and a name for editors |
| `picture` | A picture (or a sprite) over the scene's part, or at `rect = {x, y, w, h}`; `frame`, `src` as for pictures |
| `color` | A fill over the scene's part (`{r, g, b, a}` for a see-through one) |
| `places` | A scene's click places and decorations on this layer (as a scene's `places`) |
| `draw(d, layer)` | The maker's own drawing on it, with `neo.draw` |
| `layers` | Layers it holds: a group, drawn together and then laid down as one |
| `visible` | `false`: not drawn, and its places take no clicks (a value or a function) |
| `when` | A function: drawn while it gives true |
| `opacity` | 0 to 1 (1 if not said); at 0 it is not drawn and takes no clicks |
| `blend` | `normal`, `multiply`, `screen`, `add`, `overlay`, `darken`, `lighten` |
| `offset = {x, y}` | Moved by so many points, its places with it |
| `warp` | A picture's warp (above), over the whole layer (the scene's part); its places are warped with it |
| `clickthrough` | `true`: drawn, but its places and parts take no clicks |
| `blocks` | `true`: it takes every click over the scene's part, so nothing under it is hit |

A layer with an opacity below 1, a blend mode, an offset or a warp is drawn on a surface of its own and then laid
onto what is under it; a group so is drawn whole first, then blended (as a picture editor does). Clicks go to the
topmost place or part under the pointer.

Every stack has two layers of its own, put at its bottom unless the list places them: a scene's **`backdrop`** (its
picture, or its sketch) and **`places`** (its click places, the scene's and the facing's); a puzzle's **`backdrop`**
(its `picture` or `color`) and **`parts`** (its parts, below). Naming one in the list places it there and gives it
the settings listed (`{ id = "places", opacity = 0.8 }`). A scene's `layers` and its facing's (above them) are one
stack. A scene or puzzle without `layers` is drawn as before: its picture, and everything over it.

**Changing layers as the game goes**: `neo.layer(id[, owner])` gives a handle (`owner` a scene's id, or `"puzzle:"`
and a puzzle's id; without one, the open puzzle if it has that layer, else the scene now). What it changes is kept
in saves.

| Call | What |
|---|---|
| `neo.layer(id):show()`, `:hide()` | Shown or hidden |
| `neo.layer(id):fade(opacity, ms)` | Its opacity moved to that over a time (at once without one); a fade above 0 shows it |
| `neo.layer(id):move(x, y[, ms])` | Its offset moved to that, over a time |
| `neo.layer(id):set{visible, opacity, x, y}` | Any of them at once |
| `neo.layer(id):visible()`, `:opacity()` | As they are now |

## The Lua API (`neo`, API 1)

Scripts are Lua 5.1 with no file, system or module access; `math.random` is the game's own seeded chance. Names in
`neo.on(...)` are kept in saves by name: a timer, alarm or countdown calls its handler by that name.

| Call | What |
|---|---|
| **Defining** | |
| `neo.scene(id, def)` | A scene: `title`, `picture`, `description`, `color`, `places`, `layers`, `facings`, `start_facing`, `turn`, `back`, `music`, `on_enter(def)`, `on_leave()` (also `neo.scene "id" { ... }`) |
| `neo.item(id, def)` | An item: `name`, `picture` (with `warp`, and a sprite's `frame`), `icon`, `color`, `look`, `use = { other_item = function(item, held) }` (combining), `activate(item)` (a click on it in the bar with nothing in hand runs this instead of taking it in hand; returning false takes it in hand after all; its pointer is `use`), `read` (a document a click on it in the bar opens) |
| `neo.character(id, def)` | A character: `name`, `color`, `voice = {pitch, speed, timbre, variation, volume, custom}` (or `false`; `custom`: a timbre of its own, The babble voice below), `filter`, `shape`, `picture` |
| `neo.conversation(id, def)` | A conversation (below) |
| `neo.on(name, fn)` | A named handler, for timers, alarms and the countdown |
| `neo.on_start(fn)` | Run as a new game starts, after the start scene is entered |
| `neo.include(path)` | Runs another of the game's scripts |
| `neo.hints(list)` | Hints: `{ {id = "safe", when = fn, steps = {"a nudge", "more", "the answer"}}, {when = fn, text = "..."}, ... }`; the first whose `when` holds is given, a stepped one a step further at each press (the last again once all are given). A puzzle's own `hints` (a list of steps) come first while it is open |
| **Moving** | |
| `neo.go(scene[, facing])` | Goes to a scene (at the end of the frame) |
| `neo.push(scene[, facing])`, `neo.pop()` | Opens a close-up over the scene now; returns from it |
| `neo.turn(1 \| -1 \| facing)` | Turns to the next or previous facing, or one by id |
| `neo.scene_now()` | The scene and facing now |
| `neo.visited(scene)` | How many times a scene was entered |
| **State** | |
| `neo.flag.name`, `neo.var.name` | Flags and variables: read and set as fields; kept in saves |
| `neo.keep.name` | Values that trying again from a checkpoint leaves as they are (tries counted, hints given); kept in saves, cleared by a new game |
| `neo.random(m, n)` | A whole number from m to n (the game's seeded chance) |
| **Items** | |
| `neo.give(item)`, `neo.take(item)`, `neo.has(item)` | The inventory |
| `neo.hand()`, `neo.hand(item)`, `neo.hand(false)` | The item in hand; put one in hand; none |
| `neo.items()` | The items carried, in order |
| **Saying** | |
| `neo.say(who, text[, {filter = "intercom", id, cues}])`, `neo.say(text)` | A caption, heard from its recording or in the speaker's babble voice; lines queue. `who` is a character id, `"player"` or `"narrator"`; `id` (or `line`) the line's own id (with no text, the line of that id is said), `cues` its cue times (Languages and voices) |
| `neo.lines{ id = text, ... }`, `neo.line_id(text)` | The game's lines by id; a text's id |
| `neo.text(text[, values])` | A text in the language now, each `{name}` filled from values |
| `neo.language([id])`, `neo.languages()` | The language now (with an id, sets it); the languages, `{ {id, name}, ... }` |
| `neo.talk(id[, node])`, `neo.talking()` | Begins a conversation; the one going on |
| `neo.busy()` | Whether a caption, conversation or puzzle is going on |
| **Journal and tasks** | |
| `neo.journal.add([id,] text[, {photo, recording, alt}])`, `neo.journal.has(id)` | The journal (each id once). An entry may have a photo (shown beside it), a recording (a Play button) and its text alternative `alt` (shown under the entry, and said as a caption when the recording plays) |
| `neo.tasks.add(id, text)`, `.done(id)`, `.is_done(id)`, `.has(id)` | The task list |
| **Time** | |
| `neo.timer.start(name, ms[, every[, {play = true}]])`, `.stop(name)`, `.left(name)` | A timer calling `neo.on(name)` when it runs out (again each `every` ms). Every timer stops while a menu or panel is open; a play-time timer (`play = true`) also stops during conversations |
| `neo.playtime()` | The time played, in milliseconds, without menus, panels and conversations |
| `neo.clock.now()`, `.day()`, `.time()`, `.text()`, `.period()` | The game clock: day and minute, "HH:MM", as the bar shows it, the part of the day |
| `neo.clock.set(day, "HH:MM")`, `.advance(minutes)` | Sets or moves the clock |
| `neo.clock.between("09:00", "17:00"[, day])` | Whether the clock is within those times |
| `neo.clock.at(handler, "HH:MM"[, day])` | An alarm: the handler named, once the clock reaches the time |
| `neo.clock.rate([minutes_per_second])` | The clock's pace as time passes: with a number, sets it (0 stops it; kept in saves); gives it. The manifest's `minutes_per_second` until set |
| **Countdown and endings** | |
| `neo.countdown.start{ms = ..., on_end = "handler", play = true, show = ...}`, `.stop()`, `.left()`, `.add(ms)` | A visible countdown (with no `on_end`, the game is lost when it runs out; with `play`, it stops during conversations); the Hint button shows while it runs. `show`: `true` (minutes and seconds, the default), `"bar"` (a bar that empties, no number), `false` (not shown). It is drawn at the top middle of the scene's part (110 by 34 points, 6 from the top), and while a puzzle is open at the scene's top right corner (10 from the right), where a puzzle's title never reaches. With the player's option `no_timers` on, it neither runs nor shows; with `countdown_number` on, it shows as minutes and seconds whatever its `show` |
| `neo.hint()`, `neo.hints_used([id])` | Gives the hint now (as the button does); hints given (or steps given of one hint) |
| `neo.hints_reset([id])` | Starts a stepped hint over at its first step (every hint with no id); the count of hints given stays |
| `neo.relaxed()` | The option `no_timers` (`neo.option("no_timers")`), under another name: no countdown runs and no puzzle is timed |
| **Difficulty and accessibility** | |
| `neo.difficulty()`, `neo.difficulty(id)` | The level now, by id (nil when the game declares none); with an id, sets it |
| `neo.difficulty_levels()` | The levels declared, in order: `{ {id, name, about}, ... }` |
| `neo.by_difficulty(t)` | `t[level]` for the level now, else `t.default` (`neo.by_difficulty{ easy = 120, hard = 60 }`) |
| `neo.option(id)`, `neo.option(id, value)` | A player's option: its value (an option not declared is off); with a value, sets it as the menu does |
| `neo.options()` | The options declared, in order: `{ {id, name, default, values}, ... }` |
| `neo.checkpoint([name])` | Keeps the game as it is now, for "Try again" |
| `neo.lose(text)`, `neo.win(text)` | The game lost (Try again from the last checkpoint, Load, Quit) or won (Play again, Load, Quit) |
| `neo.save(slot)`, `neo.load(slot)` | Saves and loads (slots 1 to 3, as the menu's) |
| **Sound** | |
| `neo.sound(name[, {loop, loops, volume, channel, kind}])` | A sound; gives its channel |
| `neo.music(name[, {volume}])`, `neo.music(nil)` | The music (one at a time, looped; a scene's `music` starts it) |
| `neo.stop_sound(channel)`, `neo.playing(channel)` | |
| **Puzzles** | |
| `neo.puzzle.code{...}`, `.order{...}`, `.match{...}`, `.sequence{...}`, `.custom{...}` | Opens a puzzle (below) |
| `neo.puzzle.close()`, `neo.puzzle.open_now()` | Closes the puzzle open; its id |
| `neo.draw.*` | Drawing for a custom puzzle (and a layer's `draw`), in scene points: `fill`, `frame`, `line`, `circle`, `poly(points, color[, filled[, thickness]])` (points `{x1, y1, x2, y2, ...}`, filled unless `false`), `text`, `picture(name, x, y[, w, h[, opts]])` (opts: Pictures, above), `sprite(name, frame, x, y[, w, h[, opts]])`, `shape`, `icon`, `button(key, x, y, w, h, label, act)`, `spot(key, x, y, w, h, act[, pointer])` |
| **Layers and sprites** | |
| `neo.layer(id[, owner])` | A layer's handle (Layers, above) |
| `neo.sprite(name, def)` | A sprite sheet, as the manifest's `sprites` |

### Conversations

```lua
neo.conversation("clerk", {
    with = "clerk",            -- the one talked to (said lines without a speaker are theirs)
    start = "hello",
    picture = "people/clerk.png",   -- else, over a sketch scene, they are sketched
    on_end = function() end,
    nodes = {
        hello = {
            say = { "Welcome.", { "player", "Hello." }, { "clerk", "Room 12?", filter = "phone" } },
            set = { met_clerk = true }, run = function() end,
            replies = {
                { "Any messages?", once = true, when = function() return not neo.flag.got_message end,
                  say = { "Just one." }, set = { got_message = true }, run = function() end },  -- back to the replies
                { "About the key...", go = "key" },                                              -- to another part
                { "Goodbye.", done = true, say = { "Good day." } },                              -- the end
            },
        },
        key = { say = { "Which key?" }, go = "hello" },   -- `go` where there are no replies
    },
})
```

The player says a reply as it is chosen (unless `quiet = true`). A reply with neither `go` nor `done` returns to the
replies of the part it was chosen in.

### The babble voice

A caption with no recording (Languages and voices, below) is heard as babble made from its own text, a short sung blip
for each letter (pitch set by the letter around the voice's own), short gaps at spaces, longer ones at stops, a rise at
the end of a question. A voice is
`{ pitch = hertz (200), speed = 1 (about eighteen letters a second), timbre = "soft" | "reed" | "buzz" | "bright" | "breathy" | "hollow", variation = octaves (0.3), volume = 0-100 }`.
A line or a character may be heard through a **filter**: `"intercom"`, `"phone"`, `"radio"` or `"muffled"`. The same
text in the same voice always sounds the same.

#### Custom timbres

The six timbres are presets. A voice may keep a timbre of its own: `custom = { ... }` in the voice (from
`neo.character`, or the manifest's `characters`, `voices` and `player`) starts from the preset its `timbre` names
and changes the settings given; a setting left out keeps the preset's. Every field is optional, and a voice with no
`custom` sounds exactly as before. Each setting is kept within its range.

| Setting | Range | What | soft | reed | buzz | bright | breathy | hollow |
|---|---|---|---|---|---|---|---|---|
| `harmonics` | up to 16, each 0-4 | the harmonic mix: each harmonic's loudness, the voice's pitch first | 1, 0.25 | 1, 0, 1/3, 0, 1/5, 0, 1/7 | 1, 1/2, 1/3, 1/4, 1/5, 1/6 | 1, 0.5, 0.33, 0.25 | 1 | 1, 0, 0.4 |
| `tone` | 0-4 | the harmonics' sum is scaled by this | 0.85 | 0.8 | 0.6 | 0.6 | 0.7 | 0.8 |
| `breath` | 0-1 | breathiness: noise mixed into every letter | 0 | 0 | 0 | 0 | 0.3 | 0 |
| `attack_ms` | 0-200 | each letter's rise | 6 | | | | | |
| `fade_ms` | 0-200 | each letter's fall at its end | 25 | | | | | |
| `vowel_ms` | 10-400 | a vowel's length at speed 1 | 66 | | | | | |
| `consonant_ms` | 10-400 | a consonant's (or digit's) length at speed 1 | 46 | | | | | |
| `consonant_level` | 0-2 | a consonant's loudness beside a vowel's | 1 | | | | | |
| `burst_ms` | 0-100 | noise at the start of a hard consonant (k t p s c x z q) | 12 | | | | | |
| `burst_noise` | 0-1 | that noise's loudness | 0.35 | | | | | |
| `burst_tone` | 0-1 | how much of the letter's tone is kept under it | 0.5 | | | | | |

(An empty cell is the same as soft's.) A custom timbre that spells out a preset's every setting sounds exactly as
that preset, whichever preset it starts from:

```lua
neo.character("singer", { name = "The singer", voice = { pitch = 260, timbre = "bright",
    custom = { vowel_ms = 132, consonant_ms = 40, attack_ms = 30, fade_ms = 60, consonant_level = 0.4, burst_ms = 0 } } })
```

### Puzzles

Every kind takes `id` (solving sets the flag `solved.<id>`), `hints` (a list of steps, given by the Hint button while
the puzzle is open), `title`, `prompt`, `picture` (a backdrop) or `color`,
`on_solve(p)`, `on_leave(p)`, `on_wrong(p)`, `wrong_text`, `solved_text`, `leave = false` (no Leave button) and
`enter(p)` (run as it opens), and `layers` (Layers, above).

**Settings by level, and easier**: `levels = { level_id = { setting = value, ... } }` replaces the puzzle's own
settings for that difficulty level as it opens, and `easier = { ... }` replaces them (after the level's) while the
player's `easier_puzzles` option is on; a custom puzzle reads the result in `p.def`, with `p.level` and `p.easier`.
Any setting may be given so; a `layout` given so is joined with the puzzle's own, part by part and field by field.
The kit's stock ones:

| Kind | Stock settings for levels and easier |
|---|---|
| every kind | `hint_at_once = true` (its first hint step is said as it opens; the Hint button goes on from the second); `skip_after = n` (after n wrong tries, a Skip button solves it, with `p.skipped` true in `on_solve`); `layout` |
| `code` | `given = n` (dials: the first n set right and fixed; keys: the first n typed and kept); `tolerance = n` (a dial within n symbols of the right one counts) |
| `order` | `given = n` (the first n places hold their right pieces, fixed); `shuffle`, `start`, `lock_right`, `show_correct` |
| `match` | `given = n` (the first n on the left joined to theirs) |
| `sequence` | `length = n` (only the first n steps); `tolerance = n` (n wrong presses let pass before it starts over); `show_ms`, `time_ms` (a longer time), `show` |
| `custom` | the maker's own, read from `p.def`; `p.skip()` solves it as skipped |

#### Parts

Everything a puzzle draws is a **part**: an id, a box in the scene's points (`x`, `y`, `w`, `h`), the layer it is
on, a look, and, if it takes clicks, what a click does. A part's click target is `puzzle:` and its id (an order
slot's is `puzzle:piece:N`), at its box, or at `poly = {x1, y1, ...}` if it has one, or where its picture's warp puts
it: hit tests follow what is drawn.

| Kind | Parts (ids) |
|---|---|
| every kind | `title`, `prompt`, `leave`, `skip` (while shown); the maker's `decor`, `spots` and `parts` (below) |
| `code`, dials | `dial:N` (the dial's face), `up:N`, `down:N` (its arrows), `try` |
| `code`, keys | `display`, `key:N` (N in the order of `keys`), `clear`, `enter` |
| `order` | `slot:N` (the place of slot N, drawn with the piece it holds; clicked as `puzzle:piece:N`); `piece:ID` (not a place: the look of piece ID, wherever it lies); `try` (with `check = "try"`) |
| `match` | `left:N`, `right:N` (the line joining a pair runs between the middles of their boxes, under them) |
| `sequence` | `button:ID`, `timebar` |
| `custom` | its own `parts` and `spots` |

**`layout = { [id] = { ... } }`** changes any field of any part; parts not named keep the kit's. `layout["key:*"]`
changes every part whose id begins `key:` (before each part's own entry). The fields:

| Field | What |
|---|---|
| `x`, `y`, `w`, `h` | Its box (its place and its click target) |
| `poly` | Its click target as a polygon instead, in the scene's points |
| `layer` | The layer it is drawn on (`parts` if not said) |
| `hidden` | `true`: not drawn and not clicked |
| `picture`, `frame`, `warp` | Its look as a picture (a sprite's frame), with a picture's options (a `quad` in the scene's points). With sketch only (or the picture missing) it is sketched where the picture would be |
| `shape`, `color` | Its look as a sketch shape, or the color the kit draws it in |
| `label`, `size`, `text_color` | Its words (`label = false`: none); a picture or shape look has its label drawn over it |
| `offset = {x, y}` | Its look moved, its click target not (a key sunk 2 points while pressed) |
| `looks = { state = {...} }` | A look of its own for each state (below) |
| `pressed_look` | The same as `looks.pressed`, and `looks.lit` unless that is given |
| `press`, `release_ms` | How a click holds it down (below) |
| `sounds = { press, release, wrong, solved }` | Sounds as it changes (below) |
| `marks` | `false`: none of the kit's marks of its states (a frame round a piece picked) |
| `on_press(p, part, down)` | Run after the kit's own action for a click on it |

A part's look with a `picture` (or `shape`) replaces the kit's drawing of it; with neither, the kit draws it,
in its `color` and with its `label` if given.

**States**: a part is `disabled`, `solved` (the puzzle solved, while `solved_ms` shows it), `wrong` (flashing after a
wrong try), `pressed`, `lit`, `selected`, `correct`, `hover`, or none of these (normal); each state may have a look
in `looks` (any of the look fields above), the first that holds in that order and has a look being used. A state
with no look falls back to the normal look, then to the kit's own drawing of that state.

**Press behavior** (`press`, for a part or for all the kind's parts as a puzzle setting): `"momentary"` (the
default: down only while the pointer holds it), `"release_ms"` (down for `release_ms` after a click, 300 if not
said), `"sticky"` (each click puts it down or up), `"latch"` (down until the puzzle releases or resets it; a click
on it while down does nothing).

**On solving and wrong tries** (puzzle settings): `on_solve_parts` (`"keep"` the default, `"release"`, `"lock"` (no
part takes clicks any more), `"light"` (all lit)); `solved_ms` (the solved puzzle stays shown so long before it
closes, its `on_solve` then); `on_wrong_parts` (`"keep"` the default, `"release"` (all up), `"flash"` (all show their
`wrong` look for `flash_ms`, 600 if not said)); `reset_after_ms` (after a wrong try, a reset after so long: every part
not locked released and unlit, and the kind's input begun again: a keypad's typing, a sequence's steps).

**Sounds**: `sounds = { press = ..., release = ..., wrong = ..., solved = ... }` for the puzzle (all its parts) or a
part (its own): `press` and `release` as a part goes down or up, `wrong` and `solved` as the puzzle is tried wrong
or solved (the last part clicked's own, else the puzzle's).

**The maker's own parts**, for every kind: `decor = { { picture or shape or color, x, y, w, h, warp, frame, when =
function(p), over = true, layer } }` (drawn, never clicked; under the kit's parts unless `over`), `spots = { { id,
x, y, w, h, pointer, act = function(p, part, down), when } }` and `parts = { ... }` (the same: parts that take
clicks, with any part fields: looks, press, sounds). A custom puzzle reads its layout in `p.def.layout`, and its parts
in `p.part(id)` (as drawn last).

**A part by the maker's hand**, from any function given the puzzle: `p.press(id)`, `p.release(id)`, `p.light(id[,
ms])`, `p.unlight(id)`, `p.lock(id[, false])`, `p.disable(id[, false])`, `p.is_down(id)`, `p.reset()`.

#### Kinds

| Kind | Settings |
|---|---|
| `code` | `answer` (`"1947"`, a list of symbols, or `function(text, list) -> bool`), `symbols` (`"0123456789"` or a list), `length`, `try_label`, `input` (`"dials"`, the default, or `"keys"`) |
| `code`, dials | Dials turned up and down, then Try. `wrap` (`false`: a dial stops at its first and last symbols), `turn` (`"arrows"` the default; `"face"`: a click on the dial turns it on; `"drag"`: dragged up or down, a symbol each `drag_step` points, 24 if not said), `reverse` (`true`: up turns back), `check` (`"try"` the default; `"auto"`: solved as soon as every dial is right, no Try) |
| `code`, keys | A keypad: `keys` (symbols, or `{symbol, label, ...}` with any part fields; laid in a grid of `columns`, 3 if not said, keys `key_w` by `key_h`, 64, `gap` 12 apart; more keys are more entries), `display = false` (none), `mask` (`true` or a character: what is typed shown as `*` or that), `clear = false`, `enter = false` (no such key; without Enter the code is tried as soon as `length`, or the answer's length, is typed). A key types its symbol; a sticky key types it as it goes down and takes it back as it comes up; Clear takes back what was typed (but the `given`) and releases the keys. A wrong code is said wrong and what was typed is cleared (after `reset_after_ms`, if given). Typing on the keyboard presses the keys of those symbols; Enter tries, Backspace takes back the last |
| `order` | `pieces` (labels, or `{id, label, picture, shape, color}`), `answer` (ids or labels in order), `start` (the first order, by piece numbers) or `shuffle = false`, `piece_height`: a click picks a piece, a second moves it. `move` (`"swap"` the default; `"slide"`: the piece goes to the slot clicked, those between moving along; a slide that would move a fixed piece is not made), `lock_right` (a piece put in its right slot stays), `check` (`"auto"` the default: solved once in order; `"try"`: a Try button), `show_correct` (pieces in their right slots show as `correct`) |
| `match` | `left`, `right` (labels or pieces), `pairs = { left_id = right_id }`: a click on the left, then on the right, joins them if they belong together. `many` (a right one may take several from the left), `on_wrong` (`"keep"` the default; `"clear"`: a wrong pair undoes every pair joined but the `given`), `line_color`, `line_width` |
| `sequence` | `buttons` (colors, or pieces with any part fields), `steps` (button ids in order; a button may come more than once, but not with `press = "latch"`), `show_ms`, `time_ms`, `late_text`: the order is shown, then pressed against the time (untimed with the player's `no_timers` on). `show = false` (not shown: the order is clued elsewhere; the time, if any, runs from the start), `on_wrong_press` (`"restart"` the default: said wrong, shown again or begun again; `"flash"`: no words, the parts flash and it begins again; `"fail"`: said wrong, and the puzzle is left) |
| `custom` | `draw(p, neo.draw)` (on the `parts` layer, under the parts), `tick(p, ms)`, `tick_during_captions = true` (its tick runs while a caption shows; else it waits); `p.solve()`, `p.leave()`, `p.wrong([text])`, `p.state` (the puzzle's own table), `p.pointer` (below) |

A puzzle's `p.pointer` is the pointer in the scene's points, each frame: `x`, `y`, `inside` (over the scene's part),
`down` (the button held), `pressed` and `released` (in this frame), and while it is held or just released, `from_x`
and `from_y` (where it was pressed), for dragging.

A puzzle's `title` is drawn centered at the top; while the countdown shows, it keeps 130 points clear of each side.

A hidden-sequence puzzle with stones laid in perspective, latched as they are stepped on:

```lua
neo.puzzle.sequence({
    id = "paving", picture = "courtyard.png", buttons = { "A", "B", "C", "D" }, steps = { "C", "A", "D" },
    show = false, press = "latch", pressed_look = { picture = "stone_down.png" }, on_wrong_parts = "release",
    layout = {
        ["button:*"] = { picture = "stone.png", label = false },
        ["button:A"] = { x = 300, y = 300, w = 200, h = 90, warp = { quad = { 320, 300, 480, 300, 500, 390, 300, 390 } } },
        -- ... the other stones
    },
})
```

## Knowledge and documents

### Knowledge: facts and deductions

**Facts** are what the player has learned, kept apart from flags: a fact has an id, a short `text`, a `category`
(`person`, `place`, `clue` (the default), `motive`, `alibi`, or the game's own), whom or what it is `about` (a
character's id, a scene's id, or words) and its `source` (words for where it was learned; without them the notebook
names the document, person, place or puzzle it was learned at). `notebook = false` keeps a fact out of the notebook
(it still counts for conditions); `on_learn(fact)` runs as it is learned.

**Learned** by steps: `neo.learn(id)` (or a list of ids), and the `learn` field of a click place (learned on a click,
after what the click does), a conversation reply or part (as it is chosen or entered), and a document's spot. Each
fact is learned once, with when (the clock) and where: `"place:SCENE/ID"`, `"reply:CONV/NODE/N"`,
`"conversation:CONV/NODE"`, `"document:ID/PAGE"`, `"item:ID"`, `"puzzle:ID"`, `"deduction:ID"` or `"scene:ID"`.

**Read** by conditions: `neo.knows(id)` (a list: all of them) in a place's `when`, a reply's `when`, a hint's `when`
and anywhere else.

**Deductions** combine facts into a conclusion. The game names which facts make which: `from` (two or more facts)
and either `learn` (a fact the deduction teaches) or `text` (its conclusion, which is then a fact of its own,
`deduction.ID`, so that it can be linked again). The player links facts in the notebook: a link of exactly a
deduction's facts makes it (its `say`, else its conclusion, is said once the journal closes); any other link gives a
reply, shown under the facts, the first that fits of: a wrong link of the game's own (`neo.wrong_link(facts, text)`,
the manifest's `wrong_links`), the deduction's `partial` (the facts are some of its own, not all), the deduction's
`wrong` (they share one with it), the notebook's `wrong`, else the text `link_wrong`. A deduction also takes `set`
(flags), `on_deduce(d)`, `on_wrong(d, facts)`, `when` (offered only while it holds), `auto = true` (made by itself as
soon as its facts are known, with no link), and `hint` (words, or a list of steps: given by the Hint button once its
facts are all known and it is not yet made, after the game's own hints).

**The notebook** (optional) is a tab of the journal. `neo.notebook{ layout = "people" | "board", title, announce,
categories, wrong }` turns it on (the manifest's `knowledge.notebook`: `true`, or the same settings). `"people"` lays
out each one a fact is `about` with their facts under their name (each with where it was learned), then the other
facts by category; `"board"` lays the facts as cards, a column for each category, with a thread from each fact of a
deduction made to its conclusion. `categories` orders the categories and names them (`{ { "person", "People" }, ...
}`; the stock names are the texts `fact_person`, `fact_place`, `fact_clue`, `fact_motive`, `fact_alibi`,
`fact_conclusion`). With deductions, a click on a fact picks it (again: drops it), **Link** links the facts picked
and **Clear** drops them all. `announce = false` leaves out the note shown for a moment as a fact is learned.

| Call | What |
|---|---|
| `neo.fact(id, def)` | A fact: `text`, `category`, `about`, `source`, `notebook`, `on_learn` (also `neo.fact "id" { ... }`) |
| `neo.learn(id[, source])` | Learns a fact (or a list); true if it was new |
| `neo.knows(id)`, `neo.forget(id)` | Whether it is known (a list: all of them); forgets it |
| `neo.known([category])` | The facts known, in the order learned |
| `neo.fact_info(id)` | The fact as defined, with `known`, `order`, `source`, `from` (as words), `day`, `minute` |
| `neo.deduction(id, def)` | A deduction: `from`, `learn` or `text`, `say`, `partial`, `wrong`, `hint`, `set`, `when`, `auto`, `on_deduce`, `on_wrong` |
| `neo.wrong_link(facts, text)` | The words of one wrong link |
| `neo.link(facts)` | Links facts as the notebook does: gives made (true or false), the words, and the deduction's id |
| `neo.deduce(id)`, `neo.deduced(id)` | Makes a deduction; whether it is made |
| `neo.link_tries()` | Wrong links tried |
| `neo.notebook(settings)` | Turns the notebook on, with its settings |

### Documents

A **document** is a readable thing: `title`, `kind` (`letter`, `newspaper`, `file`, `book`, `note`, `photo`,
`ticket`: its icon in the list) and `pages`, each a picture or text:

| Page field | What |
|---|---|
| `picture` | The page as a picture (its size is the page's), else paper |
| `heading`, `text` | Words on the page, over the paper or the picture, in the page's typeface. `text` may be a function, or a list of paragraphs: words, or `{ text, id, learn, set, say, on_click, read, when, label, color, font }`, where a paragraph with an id is a spot of its own (the box it is laid in) |
| `font`, `heading_font` | The typeface's kind: `arial`, `arial-bold`, or one the manifest's `fonts` names (a handwriting, a typewriter) |
| `text_size`, `heading_size` | In the page's own points; without one, the text is fitted to the page |
| `text_rect` | `{x, y, w, h}`: where the text goes (else within the margins, under the heading) |
| `color`, `paper`, `margin`, `align` | The text's color, the paper's, the margin (56), the text's alignment (-1, 0, 1) |
| `size` | `{ w, h }`: the page's own points (else the picture's size, else 850 by 1100) |
| `read` | The transcript the Read button shows (else the page's heading and text): for accessibility, for a picture or a hand hard to read |
| `spots` | Places to click on the page: `{ id, rect = {x, y, w, h} (in the page's points), label, learn, set, say, when, on_click(doc, spot), read, pointer, show }` |
| `draw(d, page, doc)` | The maker's own drawing on the page, `d` drawing in the page's points as `neo.draw` does: `fill`, `frame`, `line`, `circle`, `poly`, `text`, `picture`, `icon` |
| `when` | The page is there only while it holds |

A document's own `font`, `heading_font`, `paper`, `text_color`, `text_size`, `text_rect`, `margin` and `size` are its
pages' unless a page says otherwise. `keep = false`: reading it does not keep it; `list = false`: kept but not
listed; `remember_page = true`: it opens again at the page last read; `show_spots`: `"hover"` (the default: a spot
is marked faintly under the pointer), `"always"` or `"never"`; `on_open(doc)`, `on_close(doc)` and `on_page(doc, n)`
run as it opens, closes and turns. A document given a `text` (or `picture`) and no `pages` is one page.

**The reader** opens over the scene's part (the bar stays): the title, the page fitted and centered, and along the
bottom **-** and **+** (zoom, 1 to 3 times, from the top of the page; the wheel too; a zoomed page is dragged to move
it), **Read** (the transcript, over the page), **<**, the page's number, **>** and **Back**. The arrow keys turn
pages, + and - zoom, and Escape and a right click close it. Reading counts as busy (`neo.busy()`); time goes on as
it does in a close-up. A spot teaches its facts (learned at `"document:ID/PAGE"`), sets its flags, says its line
(`say`: the player's words, or `{ who, text }`), runs `on_click`, and with `read` opens another document. Graybox
outlines the spots with their ids.

**Kept** documents are listed, in the order found, in the journal's **Documents** tab (and with
`neo.documents.options{ list = "menu" | "both" }` in the menu; `false`: not listed); a click opens one, and Back
returns to the list. **Opened** from a click place's `read = "ID"` (its pointer `zoom`), an item's `read = "ID"` (a
click on it in the bar reads it), and any step: `neo.read(id[, page])`.

| Call | What |
|---|---|
| `neo.document(id, def)` | A document (also `neo.document "id" { ... }`) |
| `neo.read(id[, page])` | Opens it in the reader (and keeps it) |
| `neo.reading()` | The document open and its page, or nil |
| `neo.turn_page(by)`, `neo.close_document()` | Turns pages; closes the reader |
| `neo.documents.give(id)`, `.take(id)`, `.has(id)`, `.list()` | Keeps one without opening it; drops it; whether it is kept; those kept, in order |
| `neo.documents.read(id[, page])` | Whether it (or that page) was read |
| `neo.documents.options{ list }` | Where the kept list shows: `"journal"` (the default), `"menu"`, `"both"` or `false` |

### In the manifest

Both may be given in the manifest instead of (or as well as) Lua, without functions:

```json
"knowledge": {
  "notebook": { "layout": "board" }, "announce": true, "wrong": "Those don't connect.",
  "categories": [["person", "People"], ["clue", "Clues"]],
  "facts": [{ "id": "key_missing", "text": "The key is gone.", "category": "clue", "about": "clerk" }],
  "deductions": [{ "id": "lied", "from": ["met_at_nine", "says_ten"], "text": "He lied about the time.", "hint": "..." }],
  "wrong_links": [{ "facts": ["key_missing", "says_ten"], "say": "Nothing to do with it." }]
},
"documents": {
  "list": "journal",
  "docs": [{ "id": "diary", "title": "The diary", "kind": "book",
             "pages": [{ "heading": "Monday", "text": "...", "spots": [{ "id": "money", "rect": [56, 140, 700, 120], "learn": ["motive"] }] }] }]
}
```

Facts, deductions and documents may also be maps by id. The interface's words for them are texts the manifest may
reword: `notebook`, `documents`, `link`, `clear`, `deduced`, `link_wrong`, `link_partial`, `link_known`,
`link_pick`, `new_fact`, `no_facts`, `no_documents`, `page`, `read_text`, `from`, `zoom_in`, `zoom_out` and the
category names above.

**Saves** keep the facts known (with where and when), the deductions made, the documents kept and the pages read.

**Tests** (`krolneo`): `expect knows ID`, `expect noknows ID`, `expect deduced ID`, `expect nodeduced ID`, `expect
document ID` (kept), `expect nodocument ID`, `expect reading ID [PAGE]` (or `reading none`), and `expect knowledge`
(from the state now: every deduction made by linking its facts, a wrong link refused, every page of every document
opened with its spots there to click; the state put back after). Targets: `journal:notebook`, `journal:documents`,
`fact:ID`, `notebook:link`, `notebook:clear`, `notebook:previous`, `notebook:next`, `document:ID`,
`documents:previous`, `documents:next`, `doc:previous`, `doc:next`, `doc:zoom_in`, `doc:zoom_out`, `doc:read`,
`doc:close`, `doc:spot:ID`. The log says `learned: ID (SOURCE)`, `deduced: ID`, `link: A+B -> ID` (or `-> wrong`),
`document: ID`, `reading: ID page N`, `spot: ID/SPOT` and `closed: ID`; `test names` lists what the game defines
that a clue board may name.

## Cutscenes

A cutscene is a timeline played over the scene (or over a stage of its own) while the game waits: pictures, shapes
and text moving along paths, the scene's layers and click places changed, captions and voice lines, sounds and music
with fades, a camera over a stage larger than the screen, fades to a color, flags and steps fired at a time, and
waits for a click. The manifest's `cutscenes` holds them by id (the editor writes them there); `neo.cutscene(id,
def)` defines one in Lua, the same table with functions allowed where a handler's name is. Times are milliseconds
from the cutscene's start. The runtime is `54_cutscenes_and_schedules.lua`.

| Key | What |
|---|---|
| `title` | For the maker (and the log) |
| `tracks` | The tracks, drawn in order (later over earlier); each `{ id, kind, ..., keys: [{ at, ... }] }` (below) |
| `under` | `"scene"` (the default: the scene it plays in, drawn as the player sees it, the camera over it) or `"color"` (a fill of `color`, and `backdrop` over it) |
| `color`, `backdrop` | The fill (a palette name or `#rrggbb`), and a picture (or sprite) laid over the stage |
| `stage` | `[w, h]` of the stage in points: the scene's part if not said, else the backdrop's size. A stage larger than the screen is what the camera moves over |
| `length` | Its length; else where its last key ends (a caption's reading time and a fade's own time counted) |
| `skip` | `true` (the default): the player may skip it; `false`: never; `"seen"`: only once they have seen it to its end, in any game (kept with the player's options) |
| `resume` | A game saved during it keeps the state as the cutscene began: loaded, it plays from its start (`"start"`, the default), or, with `"after"`, is applied at once as a skip applies it |
| `bars` | Letterbox bars this many points high, easing in and out over 400 ms |
| `bar` | `true`: the bar (inventory and buttons) is drawn while it plays, taking no clicks; else its place is the ground color |
| `music_after` | `"keep"` (the default: what the cutscene left playing) or `"scene"` (the scene's own music again) |
| `enter`, `once` | Plays as the player enters that scene (a scene's id, or a list), once (the default) or each time (`once = false`) |
| `when`, `flag`, `not_flag` | With `enter`: plays only while these hold (`when`: a handler's name answering true or false, or a function) |
| `then` | A handler (or a function) run as it ends, played out or skipped |

**Tracks.** Keys of a moving track set some of its values at their time; a number moves from the key before that set
it to this key by the key's `ease`; words (a picture, a text, a color, `flip`, `visible`) change at the key. A key with
`path = { x1, y1, ... }` moves x and y from the key before through those points (a smooth curve; `smooth = false`
for straight lines), at even speed along it, eased. Easings: `linear` (the default), `in`, `out`, `in_out` (cubic),
`smooth`, `back` (overshoot), `bounce`, `cut` (the value jumps at the key), or a curve of one's own `{ x1, y1, x2, y2 }`
(a cubic Bezier from (0, 0) to (1, 1)). An element is shown from its first key.

| `kind` | Its own values | Its keys |
|---|---|---|
| `picture` | `picture` (a PNG or a sprite: a sprite plays from the track's first key unless a key fixes `frame`), `x`, `y`, `w`, `h` | `x`, `y`, `w`, `h`, `scale` (about the middle), `rotate` (degrees), `opacity`, `frame`, `picture`, `flip`, `visible` |
| `shape` | `shape` (a sketch shape), `color`, `label`, `x`, `y`, `w`, `h` | as a picture's, and `shape`, `color` |
| `text` | `text`, `size`, `color`, `align` (-1, 0, 1), `bold` (false), `x`, `y`, `w`, `h` | `x`, `y`, `w`, `h`, `scale`, `opacity`, `text`, `color`, `size` |
| `film` | `film` (a sprite sheet: the engine's films are frames), `sound` (started at its first key), `x`, `y`, `w`, `h` (the stage if not said) | as a picture's |
| `place` | `place` (a click place of the scene now, or `"scene/place"`), `keep` (the place stays as the cutscene leaves it: `neo.place_look`) | `x`, `y` (moved by, from where it is), `opacity`, `frame`, `picture`, `hidden` |
| `camera` | (one a cutscene) | `x`, `y` (the stage point in the middle), `zoom` (1: the stage fills the scene's part; 2: twice as near) |
| `fade` | `color` | `opacity` (0 to 1), `color`: a fill over the scene's part (a cut to black is a key with `ease = "cut"`) |
| `view` | | `yaw`, `pitch` (degrees), `zoom` (the panorama's own field of view divided by it) or `fov` (degrees): the panorama of the scene it plays over turned there (Panoramas, `neo.look`), held within its limits; before its first key the view is as it was, and played out or skipped it is left at the last key |
| `caption` | `who` | `who`, `text`, `line` (a line's id: its voice and translations), `filter`, `ms` (else its reading time, 900 + 45 a letter), `wait` (false: the cutscene goes on as it shows) |
| `sound` | `sound`, `sound_kind` | `sound`, `volume`, `loop` (stops with the cutscene), `fade` (ms in; with `stop`, ms out), `stop` |
| `music` | | `music`, `volume` (70), `fade`, `stop` |
| `layer` | `layer`, `owner` (a scene's id) | `does` (`show`, `hide`, `fade`, `move`, `set`), `opacity`, `x`, `y`, `ms`, `visible`, `warp` (04_layers; changes kept in the game's state) |
| `flags` | | `set = { name = value }`, `vars = { name = value }` |
| `steps` | | `handler` (a handler's name), or in Lua `run` (a function) |
| `wait` | | `text` (shown while it waits), `ms` (it goes on by itself after so long) |

**Playing.** `neo.cutscene.play(id[, { at = ms, after = handler or function }])` plays one (`at`: from that far in, what
comes before applied as a skip applies it), from any step (the editor's **Play cutscene**) and on entering a scene
(`enter`). While it plays no other time passes (timers, the countdown, the clock stand still), the bar takes no clicks,
and `neo.busy()` is true. A click (or Space or Enter) passes the caption shown or lets a wait go; Escape opens the menu
(save, load, options); the **Skip** button (`cutscene:skip`) ends it. A caption that waits holds the time where its
key's time ends until it has been read, so the player's **Captions wait for a click** and **Caption speed** stretch the
cutscene rather than cut its lines; a wait's `ms` is no limit while the player has **No timers** or held captions.
**Skipping** applies every event not yet fired, in order: flags, variables and steps run, layers take their last change
at once, the music its last, places their kept look; sounds and captions are dropped. `neo.cutscene.skip()`,
`neo.cutscene.stop()` (ends it, applying nothing more), `neo.cutscene.playing()` (its id and time),
`neo.cutscene.seen(id)` (how often it has ended in this game; the editor's **Cutscene seen** condition) and
`neo.cutscene.state(id, t)` (what it shows at t, as data: the camera, the elements, the places' looks, the fades, the
views, for tools). `neo.place_look(scene, id[, look | false])` reads or sets a place's kept look.

**Video.** NEO plays films as sprite sheets (frames in a picture, `sprites`), as the puzzle kit's media parts do; a
`film` track plays one with its sound. Bink and other video files are not played by NEO.

The log has `cutscene: ID` as one begins, `cutscene ended: ID` or `cutscene skipped: ID` as it ends (krolneo's
`expect said`), and the test aids `test cutscene` (the one playing and its time), `test cutscene seen ID` and
`test cutscene_state ID T`; `skip` passes a whole cutscene. The test game `krolmeister-engine/tests/neo-cutscenes`
plays all of it.

## Schedules

A schedule says where someone (a character, or anything with an id) is by the game clock. The manifest's
`schedules` holds them by who; `neo.schedule(who, def)` sets one from Lua.

```json
"schedules": {
  "cook": { "slots": [
      { "days": [2], "from": "09:00", "to": "12:00", "scene": "garden", "spot": "cook_herbs", "doing": "picking herbs" },
      { "from": "06:00", "to": "14:00", "scene": "kitchen", "talk": "cook_talk", "doing": "cooking" },
      { "period": "evening", "scene": "hall", "pose": "pictures/cook-table.png", "look": "She lays the table." } ],
    "away": { "scene": "village", "doing": "in the village" } }
}
```

| Slot key | What |
|---|---|
| `days` | A day or a list (the clock's day numbers); none: every day. A slot for some days wins over one for every day; among the same, the first listed |
| `from`, `to` | `"HH:MM"`; `to` may be past midnight (the slot's small hours are then the next day's) or `"24:00"`; none: all day |
| `period` | A part of the day by its name (the clock's `periods`) instead of times |
| `every`, `lasts`, `offset` | Rounds: within its times, the slot holds only `lasts` minutes of every `every`, from `offset` minutes into each (a watchman's rounds, a ship's bells) |
| `scene`, `facing`, `spot` | Where: a scene, only in a facing, at one of their click places there (by id) |
| `pose`, `frame` | The place's picture (or sprite and frame) then |
| `talk` | The conversation a click on them starts then |
| `look` | What a right click says then |
| `doing` | What they are doing (`neo.doing`, and the editor's view) |
| `when`, `flag`, `not_flag` | Holds only while these hold (`when`: a handler's name answering true or false, or a function) |

`away` is where they are when no slot holds; without it, nowhere. A click place with `who` is live only while its one
is in its scene (and facing, and at that place if the slot names a `spot`), with the slot's pose, conversation and
look; its own `when` still applies. A place with `who` for someone without a schedule is always there.
`neo.where(who[, day, time])` gives their scene, facing and slot (now, or at a day and time), `neo.here(who[,
scene])` whether they are in the scene now, `neo.doing(who)`, `neo.present([scene])` everyone there (in order). The
editor's condition **Someone is in a scene** is `neo.here`.

**Waiting and sleeping.** The manifest's `waiting` lets the player move the clock on:

| Key | What |
|---|---|
| `menu` | `true`: a Wait entry in the menu opens the waiting panel |
| `choices` | The panel's buttons: `{ label, minutes }`, `{ label, until }` (`"HH:MM"`, a period's name, `"next"`: someone's place changes, `"next_here"`: someone comes or goes in this scene) or `{ label, sleep = true }`; without them, an hour, the next change here, and sleep where there is one |
| `scenes` | Where waiting is allowed (none: anywhere) |
| `not_when` | Flags that forbid it while set |
| `countdown` | `true`: allowed while a countdown runs (else not) |
| `refuse`, `say` | The player's words when it is not allowed; the narrator's as time passes |
| `sleep` | `{ scenes, from, to (when sleep is allowed), wake ("07:00"), too_early, say, on_wake (a handler) }` |

Never during a cutscene, conversation or puzzle. A click place with `wait = true` opens the panel, one with `sleep =
true` sleeps; `neo.wait(minutes | "HH:MM" | period | "next" | "next_here"[, { force = true }])`, `neo.sleep([{ force =
true }])` and `neo.open_waiting()` do the same from scripts (`force`: whatever the rules say). The clock's alarms
fire as it passes them. The log has `waited: N minutes, HH:MM` and `slept: to day D, HH:MM`; the test aid `test where
WHO [DAY HH:MM]` gives where someone is.

## Languages and voices

All optional: a game with neither `languages` nor `recordings` plays as before, in its own words with the babble
voice. The runtime's part is `runtime/53_languages_and_voices.lua`; `krolmeister-engine/tools/neo_lines.py` makes and
checks a Lua game's tables, and the NEO editor's Script and languages page does it for a project.

### Lines and their ids

Every line a game says or shows (a caption, a reply, a Look line, a place's label, a scene's title and description,
an item's name, a journal entry, a task, a hint, a document's text, a puzzle's words, the credits) has an id:

- the one the game gives it: `id` on a line (`{ "clerk", "Room 12?", id = "l12" }`, a reply's `id`), in `neo.say`'s
  options, or in `neo.lines{ l12 = "Room 12?", ... }`, which names the game's lines by id (the editor writes every
  line of a project so, each with an id it keeps through edits and renames); a text given an id is known by it
  wherever it is said or shown;
- else one made from its text: `x` and eight hexadecimal digits of the FNV-1a hash of its UTF-8 bytes
  (`neo.line_id(text)` gives it). Editing the text changes such an id.

### Languages

The manifest's `languages`: `{ "list": ["en", { "id": "de", "name": "Deutsch", "file", "font", "font_bold", "voices" },
...], "ask": true, "default": "en" }` (or the list alone). The first is the language the game is written in (`language`
names it for a game of one language: `"en"` if not said). Each other has a table, `languages/ID.json` unless `file`
names another (`start`, a language the game always begins in whatever the player chose, is for trying a game in one
language: the editor's Play in this language writes it):

| Key | What |
|---|---|
| `lines` | `{ ID: "text" }` or `{ ID: { "text", "source", "note", "cues", "who", "where" } }`: the translation of each line by id. `source` is the text it was translated from (a tool sees it out of date once the line's text is other); `cues` the cue times of its recording (below); the rest are for translators |
| `texts` | The interface's own words, as the manifest's `texts` names them (the menu, options, saves, the journal...) |
| `manifest` | Changes to the manifest while the language is chosen, laid over it key by key (lists by place): `{ "clock": { "hours": 24 } }` |
| `font`, `font_bold` | A typeface for the interface's text: a font file of the game's, or a kind already known (`"arial"`, `"courier"`, one of the manifest's `fonts`). A character the face in use cannot draw is taken from the first face that can: the language's, its `fallback_fonts` (a list of files), the interface's own, the manifest's `fonts` |
| `pictures` | `{ "pictures/sign.png": "pictures/sign-de.png" }`: pictures read in place of others (a sign with words on it). Without one there, `languages/ID/PATH` is read in place of `PATH` where the game has it |
| `voices` | Whose recordings the language is heard with: its own (the default), another language's id (subtitles over another language's voices), or `false` (none: babble) |
| `name` | The language's own name, for the choice (else the engine's for common languages, else its id) |

A line is translated as it is said (its caption, voice and time are the translation's) and as it is drawn (every
text the interface draws, through `R.text`); a line its table lacks stays as it is. `neo.text(text[, values])` gives a
text in the language now with each `{name}` filled from values, for a line a script makes from parts:
`neo.say(neo.text("{n} letters left.", { n = left }))`. Such a text is in the language of the moment it is made (a
journal entry made so stays in it).

**Choosing.** The player chooses the language in the options (an entry `Language`, shown when there are several), and
at the first start of a game with more than one (unless `ask` is `false`): a panel lists each in its own name, with
the system's language in focus where the client knows it (Windows, Android and the browser give it), else `default`,
else the first. The choice is kept with the player's options, apart from saved games. `neo.language()` gives the
language now, `neo.language(id)` sets it as the options do, and `neo.languages()` lists them (`{ {id, name}, ... }`).

**Right to left.** The text engine sets letters left to right without shaping, so a language written right to left
(Hebrew, Arabic) is not drawn properly.

### Recorded voices

The manifest's `recordings`: `{ "folder": "voices", "fallback": "babble" | "silence", "duck": { "to": 40, "ms": 250,
"under": "recordings" | "voices" } | false }`. A line's recording is `FOLDER/LANGUAGE/SPEAKER/ID.ogg` or `.wav`, else
`FOLDER/LANGUAGE/ID.ogg` or `.wav` (LANGUAGE: the language the one chosen is heard with). A line with one is heard
from it instead of its babble, through its speaker's (or its own) filter (`intercom`, `phone`, `radio`, `muffled`,
as the babble is), at its speaker's voice `volume` (100 if not said); a line with none has its babble, or silence
with `fallback = "silence"` (a speaker whose voice is `false` has no babble either way). The music is lowered under a
voice to `to` percent of its own loudness over `ms` milliseconds, and brought back after: under recorded lines, or
with `under = "voices"` under every voice, babble too; `duck = false` leaves it. The options then offer the voices'
loudness (`voice_volume`: 100, 75, 50, 25 or 0 percent). Clicking a caption, Space or Enter skips the line, its
recording with it.

### Caption timing

A caption with a recording lasts as long as the recording and 300 ms more; with the player's caption speed slower
than normal, at least its reading time at that speed. Without a recording, it lasts its reading time (900 ms and 45 a
letter, times the caption speed), or its babble's length if longer, as before. Captions that wait for a click
(`caption_hold`, or the manifest's `captions_wait_for_click`) wait in both cases.

**Cue marks.** A `|` in a line splits its caption into parts shown in turn (the log has the whole line, the parts
joined by spaces). Each part after the first begins at its cue time, the `cues` of the line's entry (`[1500, 3200]`,
milliseconds from the recording's start; for the language the game is written in, from its own table,
`languages/en.json`, or `neo.say`'s `cues` option); without cue times, the parts share the recording's length, or the
reading time, by their letters.

### The log and the test tool

A caption's log line is in the language chosen; a translated one adds `caption source: NAME: TEXT` (the text it was
made from, so a walkthrough's `expect said` holds in any language), and a recorded one `caption voice: ID MS ms`.
`krolneo --language ID` plays in that language (without it, in the first, with no choice asked; `--language ask`
asks as a first start, the system's language being `--system-language TAG`). `expect notsaid TEXT` holds when no
line said holds the text; `expect test WORDS is VALUE` compares a test aid's answer. The test aid `test language`
answers: the language now (`language`), `language shown` (every text drawn), `language untranslated` (texts drawn as
they were, the table having no entry), `language glyphs ID` (characters no typeface can draw), `language caption
[recorded|part|line]`, `language music` (the music's loudness now), `language drawn TEXT`, `language picture NAME`
(its size as read now), `language filtered NAME FILTER` (whether the filter changes the recording), `language id
TEXT`, `language font`, `language first_start TAG` (a first start as a client with that system language makes it),
`language texts` (the interface's words, as JSON) and `language lines` (the lines given ids). The test game is
`krolmeister-engine/tests/neo-languages`.

`tools/neo_lines.py` (Python, no browser): `catalog GAME` lists a Lua game's lines (its manifest's words and its
scripts' texts, with their ids and, where plain, their speakers), `update GAME LANGUAGE [--prune]` brings a table up to
date with it, `sheet` and `fill` hand the lines still to translate to a translator and take them back, and `check GAME
--krolneo EXE --fonts FOLDER` plays each of the game's tests in each language (in the first, then in each other with
its `expect said` checks left out) and fails on a line not translated, a translation out of date, a text the first
language shows left as it was, or a character no typeface can draw.

## Saves

A save is the game's state written out as Lua data (flags, variables, items, the scene and facing, the stack of
close-ups, the journal and tasks, the clock, timers, alarms, the countdown, replies already chosen), with a line about
it for the menu. Clients keep saves in the game's folder of saves (`neo-slot1.sav` ... and `neo-checkpoint.sav`; the
player's options in `neo-options.sav`), which the Windows and browser clients pack into the game's `.krolsave` file as
for every game. A conversation or puzzle open when a game is saved is not kept: the game loads in its scene. Each save
holds the game's version; a save of an earlier version is carried over as it loads, and one of a newer version refused
(Releases, below). The achievements earned are kept in `neo-achievements.sav`.

## Releases: versions, upgrades, credits and achievements

All optional: a game that declares none of these plays as before. The runtime's part is
`runtime/52_versions_and_credits.lua`.

### Versions in saves, and upgrades

Every save holds the version of the game that made it (the manifest's `version`, also in the save's state). When a
save is loaded:

- made by the same version, it loads as always;
- made by a **newer** version, it is refused, and a notice says so ("This game was saved with version 1.2.0, which is
  newer than this one (1.1.0). Update the game to load it.");
- made by an **earlier** version (or before saves held one), the manifest's `upgrades` carry it over, then the
  game's own `neo.upgrade` functions; one that cannot be carried over is refused with a notice that says why. The
  log says `save upgraded: FROM -> TO`, or `could not load: slot N: WHY`.

The load panel names the version a slot was saved in when it is another (`saved in 1.0.0`).

`upgrades` is a list of steps; each is for the saves made before its version `to` (and not after the version now),
applied in the order of their versions:

| Key | What |
|---|---|
| `to` | The version the step carries a save over to |
| `rename` | `{ "flags": { "old": "new" }, "vars": {...}, "keep": {...}, "items": {...}, "scenes": {...}, "journal": {...}, "tasks": {...} }`. An item renamed is renamed where it is carried, in hand and among the items once given; a scene, where the game is, in the stack of close-ups and among the scenes visited; a journal entry or task, by its id. A puzzle renamed is its flag `solved.ID` renamed |
| `remove` | `{ "flags": ["gone"], ... }`, the same kinds: what a save no longer keeps |
| `map` | `{ "vars": { "mood": { "1": "calm", "2": "angry" } }, "flags": {...}, "keep": {...} }`: old values (as text) and the new value of each |
| `set` | `{ "flags": { "added": true }, "vars": { "count": 0 } }`: values a save does not have yet (one it has is left) |
| `scene` | Where a save goes whose scene was removed (the start if not said) |
| `refuse` | Saves before `to` cannot be carried over: the words tell the player why |

The NEO editor writes the steps itself: it keeps the names of each released version and tracks every rename and
removal since (Export page). For anything else:

| Call | What |
|---|---|
| `neo.upgrade(function(from, state) ... end)` | Called for a save of an earlier version after the manifest's steps: `from` is the version it was made with (`"0"` for a save older than versions in saves), `state` its state (`flags`, `vars`, `keep`, `items`, `hand`, `got`, `scene`, `facing`, `stack`, `visited`, `journal`, `tasks`, `clock` and the rest), to change in place. Returning `false`, or words, refuses the save (the words added to the notice) |
| `neo.version()` | The game's version |
| `neo.version_compare(a, b)` | -1, 0 or 1 as version `a` is before, the same as or after `b` (by number, part by part) |

### Credits

The manifest's `credits` (or `neo.credits.set{...}` from a script) are shown when the game is won, before its ending
box (which then has a Credits button, `ending:credits`), and from the menu's **Credits** (`menu:credits`):

| Key | What |
|---|---|
| `sections` | `[{ "title", "kind", "picture", "lines": [...] }]`: a heading, a picture above it, and its lines, each a line of words or `{ "role", "names": [...], "note" }` (a role and the names under it; for music and art, a piece, who made it and its license or source). `kind` (`"music"`, `"art"`, `"thanks"`) says what the section credits |
| `title` | The heading over them all (the text `credits` if not said) |
| `style` | `"scroll"` (the default: up the screen, then closed) or `"pages"` (a page for each section, with Previous and Next, `credits:previous`, `credits:next`, and Close, `credits:close`, on the last) |
| `speed` | Points a second as they scroll (40) |
| `page_ms` | A page's time before the next turns by itself (0: Next) |
| `music` | Their own music, played while they show (the music before comes back after) |
| `background` | A color, or a picture filling the screen (the theme's ground if not said) |
| `closing` | The last line |
| `after_ending` | `false`: not shown when the game is won |
| `in_menu` | `false`: not in the menu |

Escape or Close (`credits:close`) ends them. `neo.credits.show([fn])` shows them from a script (calling `fn` once they
end), `neo.credits.showing()` says whether they show, `neo.credits.get()` gives them.

### Achievements

Achievements are the player's: kept apart from saved games (in `neo-achievements.sav` beside the options), so a new
game, a load or a version upgrade leaves them as they are. The menu's **Achievements** (`menu:achievements`) lists
them: how many are earned, each with its icon (a medal without one), name and description (a hidden one, not yet
earned, as "Hidden achievement"), "Achievement earned" or, for a counted one, how far (`achievement:ID` for each row,
`achievements:close`). As one is earned a notice shows at the top right for four seconds, and the log says
`achievement: ID`.

The manifest's `achievements` lists them in order:

| Key | What |
|---|---|
| `id`, `name`, `description` | Its id (as a store integration maps it), its name and what it is for |
| `icon` | A square picture (optional) |
| `hidden` | `true`: named only once earned |
| `flag` | Earned once this flag is set |
| `count` | `{ "var": "photos", "goal": 5 }`: earned once the variable reaches the goal; the list shows how far |
| `win` | `true`: earned as the game is won |

| Call | What |
|---|---|
| `neo.achievement(id, def)` | Defines one, or adds to one the manifest names (the same keys, and `when = function() ... end`: earned once it gives true, checked as the game runs) |
| `neo.award(id)` | Earns one (the NEO editor's Award achievement step); gives whether it was newly earned |
| `neo.achieved(id)` | Whether one is earned |
| `neo.achievements()` | Every one, in order: `{ {id, name, description, hidden, earned}, ... }` |

### The app and the stores

Read by the exports (the NEO editor's Export page, `krolmeister-engine/tools/neo_export.py`), not by the engine:

| Key | What |
|---|---|
| `app` | `{ "id": "com.maker.game", "name", "file", "version_code", "icon", "icon_background" }`: the app's own id (Android's application id), the name under its icon (the title if not said), the file name of its program and package, a version code that rises with each version (from `version` if not said: 1.2.3 is 1002003), its icon (`icon` if not said) and the color behind it where a picture is not square |
| `store` | `{ "summary", "description", "genre", "rating", "languages", "keywords", "website", "contact" }`: the store's words, written into the metadata text |

### Tools

`krolmeister-engine/tools/neo_export.py` exports a package as its own app (`web`, `windows`, `android`) and makes its
store material (`store`); see [clients.md](clients.md#a-games-own-app-neo), "A game's own app".
`krolmeister-engine/tools/neo_upgrade_check.py GAME OUT --krolneo EXE` checks, for any game with a walkthrough, that its
saves carry over to its next version: the game saves partway, a copy of it becomes the next version with a flag renamed
in every script and the upgrade step that renames it, loads the save and plays the rest of the walkthrough to the end,
and the first version refuses the save of the next.

### Texts

The interface's words for these, which `texts` may change: `credits`, `achievements`, `achievement_earned`,
`achievement_hidden`, `achievement_hidden_about`, `achievements_count` (`%d of %d earned`), `close`, `next`,
`previous`, `ok`, `saved_in` (`saved in %s`), `save_newer` and `save_not_upgraded` (each with `%s` for the
versions).

## Panoramas and models

A scene may be a **panorama**, a view that turns all round, and an item, a close-up or a puzzle part may be a **3D
model** the player turns over in their hands. Both are drawn by the engine (`src/neo/panoramas.cpp`,
`src/neo/models.cpp`), in software, so every client has them; the runtime's part is
`runtime/56_panoramas_and_models.lua`. Everything here is optional: a game without them plays as before.

### Panorama scenes

`neo.scene(id, { panorama = {...}, ... })`. Directions are a **yaw** (degrees; 0 is the picture's middle, more to
the right) and a **pitch** (degrees; 0 the horizon, more upward). The view is a camera at the sphere's middle that
looks along a yaw and pitch with a field of view across the scene's part (`fov`).

| Key | What |
|---|---|
| `picture` | The panorama (a text, or a function giving one). Its kind is told by its shape: six squares side by side (`w = 6h`) is a **cube** (faces front, right, back, left, up, down), twice as wide as high a **sphere** (equirectangular: across, the yaw from -180 to 180; down, the pitch from 90 to -90), anything else a **cylinder** (its width goes all round; its rows are the pitch's tangent at the scale its width sets, the middle row the horizon) |
| `faces` | A cube from six pictures instead: `{ front, right, back, left, up, down }`, each square |
| `kind` | `"sphere"`, `"cylinder"` or `"cube"`, to say rather than tell by the shape |
| `range` | A part view: `{ yaw_min, yaw_max }` (the yaws the picture's width covers; the view stays within them) and, for a sphere, `{ pitch_min, pitch_max }` |
| `heading` | The yaw of the picture's middle (default 0) |
| `fov` | The field of view across, in degrees (default 75) |
| `zoom` | `{ min = 40, max = 75 }`: the wheel and the + and - keys narrow and widen the view between them; `true` for 40% to the `fov`; none: no zoom |
| `pitch` | `{ min, max }`: how far the view looks down and up (default -85 to 85; a cylinder's own height else, the view kept on the picture) |
| `yaw` | `{ min, max }`: the yaws the view keeps within (a part view) |
| `start` | `{ yaw, pitch[, fov] }`: where the view looks as the scene is entered (when it has facings: the facing's direction) |
| `keep_view` | `true`: the view is kept between visits instead of starting again |
| `drag`, `keys`, `edges` | `false` turns each way of turning off: a drag (the picture follows the pointer; `drag_speed` scales it), the arrow keys (a press turns `key_step` degrees, 15; held, `key_speed` degrees a second, 90; up and down look up and down; Home turns back to the start view), the side edges (`edge:left`, `edge:right`: a turn of `step` degrees, 45, or to the next facing) |
| `edge_pan` | `true`: the pointer resting on a side edge turns the view on, `edge_speed` degrees a second (60) |
| `turn_ms` | How long a turn to a direction takes (300) |

**Facings** are directions in a panorama scene: each facing's `yaw` and `pitch` (else spread evenly round). An edge
turns to the next facing; `neo.turn` and `neo.go(scene, facing)` turn to one; and the facing now (`neo.scene_now`,
the conditions, `on_enter`) is the one nearest the view once a turn ends, so a drag comes to a facing too. A flat
scene with facings plays as before; given a `panorama`, its facings' rectangles and polygons stand where each facing
looks (taken from its view at the panorama's `fov`), so a flat scene's facings carry over.

**Click places** stand in the world by direction, drawn and clicked as the view projects them (a box's edges follow
the yaw and pitch lines; behind the eye they are cut away), and their key is `place:ID` as ever:

- `at = { yaw, pitch, w, h }`: a box of directions about its middle, `w` and `h` in degrees;
- `dirs = { yaw1, pitch1, yaw2, pitch2, ... }`: a polygon of directions;
- a facing's `rect` or `poly`: where that facing looks; the scene's own `rect` or `poly`, or any place with
  `screen = true`: on the screen, where it is (a facing's screen place shows while that facing is the one now).

A place's `picture` is laid on the sphere over its box (its `warp` given in degrees: yaw across, pitch up), and its
sketch shape is drawn over its box in a sketch or graybox.

**Layers** (`layers`, as a flat scene's) with `at` (or `dirs`) are laid on the sphere: their picture stands still in
the world as the view turns, warped there by their `warp`; their color fills their box. Layers without are over the
screen as on a flat scene (a tint, a frame, a mask), with their opacity, blend, offset and warp; `neo.layer` changes
both alike. The scene's own `backdrop` layer is the panorama.

**A sketch room**: with no picture (or in sketch-only play) the panorama is drawn as a room from the scene's color:
a wall all round, a darker floor below the horizon, the room's corners every 90 degrees, each facing's name where it
looks, and the description over it as a flat sketch has.

**Scripts:** `neo.look(yaw, pitch[, { ms, ease, fov }])` turns the view to a direction (`ms = 0` at once; `ease`
as a cutscene's easing; a turn asked for in `on_enter` starts from the start view); `neo.look_at(place[, opts])`
turns it to a click place's middle; `neo.view()` gives the yaw, pitch and field of view now (nothing on a flat
scene). The view is kept in saves (`S.pano`). A cutscene turns it with a `steps` track that runs `neo.look`.

### Models

A model is a file of the game: **OBJ** (positions, texture points and normals; faces of any number of corners; its
parts are its objects and groups, `o` and `g`; its materials from the MTL files it names: `Kd`, `d` or `Tr`,
`map_Kd` a PNG beside it) or **glTF 2.0** (`.gltf` with its `.bin`, buffers in `data:` addresses too, or one
`.glb`; the scene's nodes with their matrix or translation, rotation and scale; triangles; positions, normals, the
first texture points; a material's base color and base color texture, a PNG in a file, a `data:` address or the
GLB itself; a part is a node with a mesh, by the node's name, else the mesh's). It is drawn fitted to its box,
centered on its bounds, turned (yaw about its own up, then pitch toward the player, then roll), seen in perspective
(`fov` 30), each point nearest the eye kept, textured with the perspective kept, lit by one light from the upper left
and an `ambient` share (0.38) on both sides of each face; points under half cover are cut out. Its `+z` side faces
the player at yaw 0.

A model definition: `{ file, start = { yaw, pitch, roll, zoom }, zoom = { min, max }` (default 0.6 to 3; `false`: none),
`axes` (`"both"`, `"yaw"`, `"pitch"`), `drag` (`false`: no dragging), `drag_speed` (degrees a point, 0.5), `keys`
(`false`: no keys; the arrows turn it, Home turns it back as it starts), `key_step` (degrees, 15),
`pitch = { min, max }` (else it turns right over), `fov`, `ambient`, `light = { x, y, z }`, `rect = { x, y, w, h }` (on
a scene: its box in the scene's part), `parts`, `regions }`.

- `parts = { NAME = { visible = false | function, tint = color } }`: a part hidden (a function: shown while it gives
  true), or tinted. `neo.model(KEY):show(part)`, `:hide(part)`, `:turn(yaw, pitch[, roll])`, `:zoom(z)` and
  `:view()` change it from a script (kept in saves), KEY being the scene's id or `item:ID` for an item.
- `regions = { { id, label, part, at = { x, y, z }, radius, face = { x, y, z }, face_within, look, when, pointer,
  on_click, go, take, use, ... } }`: click places on the model (target `region:ID`), clicked as a place is: a
  **part** of the mesh, or a **point** of the model (its own units) within a `radius` (and on `part`, when given).
  With `face`, a direction of the model, it is there only while that side is turned within `face_within` degrees
  (80) of the player (a keyhole underneath). The part under the pointer is lit a little (`highlight = false` turns
  that off).

**A close-up with a model:** a scene's `model` is drawn over its backdrop (its picture or color), between its
backdrop and its places, turned by a drag, the arrow keys and the wheel. **An item looked at closely:** an item's
`inspect` (a model definition, or its file) is opened by a right click on it in the bar (its look said too) and by
`neo.inspect(item)`, as a close-up of its own (`inspect:ID`) with a back edge.

**A model puzzle:** the kit's preset `turn_model`: a model part the player turns until a side faces them. Options:
`model`, `parts`, `start_yaw`, `start_pitch`, `zoom`, `rect`, `axes`, `speed`, `key_step`, `snap` (degrees the turn
is rounded to as a drag is let go), `zoom_min`, `zoom_max`; the answer `face` (a direction of the model that must
point at the player) and `up` (one that must point up), or with no side `yaw` and `pitch`; `tolerance` (degrees, 12);
judged as a drag is let go or a key turns it (`check = "release"`), on Try (`"try"`) or as soon as it is right
(`"auto"`). It is made of kit pieces a puzzle of one's own may use too: the look kind `model_view` (a part's `model`
drawn by its values yaw, pitch, roll and zoom), the take `model_turn` (axes, speed, key_step, snap, zoom_min,
zoom_max; raises `model_turned`) and the goal `model_facing` (part, face, up, yaw, pitch, tolerance).

### The host's side

The runtime draws with `host.pano_draw(spec)`, `host.pano_patch(picture, view, corners[, opacity[, src]])` (a
picture laid on the sphere over four directions), `host.pano_project(view, yaw, pitch)` and `host.pano_dir(view, x,
y)`; and `host.model_info(path)`, `host.model_draw(path, x, y, w, h, opts)`, `host.model_pick(slot, x, y)` (the part,
the point and the face's normal under a point of the screen), `host.model_project(slot, x, y, z)` (where a point of
the model is drawn, and whether it is seen) and `host.model_seen(slot)` (each part's box and a point of it on the
screen). A panorama's view and a model's picture are kept and laid again while nothing about them changes. For a
sphere and a cylinder the directions are found exactly on a grid of 8 points a side and read along straight lines
between (cells near a pole found point by point); a cube's points are exact. The test tool's `test pano` gives the
view as `yaw pitch fov` and `test model KEY` a model's `yaw pitch zoom`; `expect answer WORD [ARGS] = TEXT` checks
any such answer.

**The solver** (an authoring part) is offered, where nothing goes on, each panorama place out of view turned to with
the keys from the start view (Home) and clicked where no facing's view shows it, each model region seen from one side
turned to from its start (Home) until that side faces the player and clicked, and each item with
`inspect` looked at closely; it keeps the view (`S.pano`, `S.models`) out of the game's state, so turning alone is no
progress.

## Testing a game: `krolneo`

`krolneo` (a build for tests, `KROL_TEST_TOOLS`) runs a game folder or package unseen with a script of clicks and checks
and prints what the game says; its commands are in `krolmeister-engine/core/tools/krolneo.cpp`. One `skip` goes through
every caption to come, and through the later parts of the conversation going on as it begins; `expect var NAME VALUE`
checks a variable; `test go SCENE` closes a puzzle open; `shot` draws the screen again first. `expect difficulty ID`,
`expect option ID VALUE` and `expect countdown shown|hidden|none` check the level, an option and the countdown.
`krolneo --sketch-only` plays the game as if no picture existed; the test aids `test sketch_only 1`, `test graybox 1`
and `test layer ID [OWNER]` (its visibility and opacity) do the same from a script. Targets are named by key:
`place:ID`, `item:ID`, `reply:N`, `button:menu`, `button:journal`, `button:hint`, `edge:left`, `edge:right`,
`edge:back`, `caption`, `puzzle:try`, `puzzle:up:N`, `puzzle:piece:N`, `puzzle:left:N`, `puzzle:button:ID`,
`puzzle:dial:N`, `puzzle:key:N`, `puzzle:clear`, `puzzle:enter`, any part's `puzzle:ID`, `puzzle:leave`, `puzzle:skip`,
`menu:save`, `menu:options`, `option:ID` (`option:difficulty`), `menu:back`, `difficulty:ID` (the choice at a new game),
`slot:N`, `ending:try_again`, `bar:previous`, `bar:next`, `region:ID` (a model's region).
`expect answer WORD [ARGS] = TEXT` checks what a test word answers (`test pano`, `test model KEY`). The sample game
(`krolmeister-engine/tests/neo-sample`) and the puzzle kit's test (`tests/neo-kit`: `kit.txt`, `more.txt` and
`parts.txt`, the last for parts, their states and layers) each have scripts in their `tests/` folder. `krolneo` also
drives the authoring link (below): `author JSON` in a script runs one of its commands and prints the answer,
`--author FILE` runs a file of them (one a line) before the script, for a test that begins at a story point (a `start`
as the editor's Jump writes it) or from a snapshot (`restore`), and `--serve` reads the script from the standard input a
line at a time, printing `<<ready>>` before each, for a program that plays the game (the editor's
`tests/author-link.js`). The babble's test aids: `test babble TIMBRE PITCH SPEED VARIATION FILTER TEXT` (a stock voice;
`-` for no filter) and `test voice WHO FILTER TEXT` (the speaker's voice as the game holds it, custom timbre included;
`=` for the speaker's own filter) answer the sound's digest and its length in milliseconds;
`voice FILE.wav PITCH SPEED TIMBRE FILTER TEXT` writes a stock voice's line out to listen to. The test game
`krolmeister-engine/tests/neo-voices` pins every stock timbre, through every filter and at other pitches and speeds, to
the engine's babble as it was before custom timbres, and checks custom timbres against them.

## The authoring link

The NEO editor's link to a game while it plays, for debugging (the editor's inspector, `krolmeister-neo/editor`,
"Debugging while playing"). It is only in an **authoring build** (`KROL_AUTHORING`: the web-authoring build the editor
opens, and every build for tests, whose `krolneo` drives it); a build for players has none of it
(`krolmeister-emu/tools/check_no_authoring.py` proves that of each, [clients.md](clients.md)). A game needs nothing for
it: the link works on any NEO game, made in the editor or by hand, and until the editor says `hello` the game plays
exactly as without it.

Commands are JSON objects `{cmd, id, ...}`; each answer is one JSON object `{ok, re: id, error?, events: [...], ...}`,
the events the runtime has kept since the last answer among it. The editor sends `poll` (with `state: true` for the
state too) as often as it likes; the browser client polls each frame and passes the reports on by itself.

| Command | Fields | Answer |
|---|---|---|
| `hello` | | `protocol` (1), `api`, `game`, `title`, `version`, `state`; the reports begin |
| `bye` | | the reports end, breakpoints cleared |
| `poll`, `state` | `state` (poll) | `state` |
| `set` | `what` (`flag`, `var`, `keep`), `name`, `value` (null clears) | `value` |
| `give`, `take`, `hand` | `item` (`hand`: none puts the item in hand down) | |
| `clock` | `day`, `time` ("HH:MM"), or `advance` (minutes); `rate` | `clock` |
| `timer` | `name`, `ms`, `every`, or `stop: true` | |
| `journal` | `id`, `text`, or `remove: true` | |
| `task` | `id`, `text`, `done` | |
| `go` | `scene`, `facing` (a conversation or puzzle open is closed) | `scene`, `facing` |
| `start` | `scene`, `facing`, `set` (below) | `state`: a new game at the scene |
| `breaks` | `list` of breakpoints (below), replacing those set | `count` |
| `pause`, `resume` | | |
| `step` | `frames` (1 if not said), or `to: "change"` | |
| `snapshot` | | `state` (the runtime's own, as Lua data, the form of a save), `about` (`scene`, `facing`, `title`, `clock`, `playtime`, `items`) |
| `restore` | `state` (a snapshot's) | `restored`, `misfits` |
| `misfits` | `state` | `misfits` |
| `reload` | `files` (path to text, or `{b64}` for other bytes), `manifest` | `picked_up`, `restart` (reasons), `notes` |
| `eval` | `code` (a Lua expression, or statements) | `value` (a table as Lua data) |
| `voice` | `text` (a sample line if empty), `who` (`player` if not said), `voice` (a voice table, custom timbre included; else the speaker's as the game holds it), `filter` (else the speaker's) | `wav` (the line's babble, a WAVE file in base64, made by the engine and not played in the game), `ms`, `volume`; an error for a voice that is off |

The editor's Play beside a voice asks `voice` while a game plays in the authoring player; with none playing, it asks
the authoring player's page held unseen in a frame of the editor, with no game open: `{ type: "krol-voice", id, ask:
{ text, pitch, speed, timbre, variation, filter, custom } }`, answered `{ type: "krol-voice-reply", id, reply: { ok,
wav, ms } }` (the page says `{ type: "krol-voice-ready" }` once it can; the engine's `krolweb_babble`, only in the
authoring build). Both are the engine's own babble, so the line sounds exactly as the game says it.

**The state** (`state`): `scene`, `facing`, `stack` (`{scene, facing}` each), `flags`, `vars`, `keep`, `items`,
`hand`, `got`, `journal` (`{id, text, day, minute}`), `tasks` (`{id, text, done}`), `visited`, `clock` (`day`,
`minute`, `time`, `text`, `rate`), `timers` (by name: `left`, `every`, `play`), `alarms` (`handler`, `time`, `day`),
`countdown` (`left`), `talk` (`conversation`, `node`, `phase`), `puzzle` (`puzzle`, `kind`), `playtime`,
`difficulty`, `hints_used`, `ending` (`kind`, `text`), `paused` (the reason, below), `frame`, `choosing` (a new game's
level choice is up).

**Events** (each with `t`, the play time in ms, and `f`, the frame):

| `ev` | Fields |
|---|---|
| `change` | `key` (`flag:NAME`, `var:NAME`, `keep:NAME`, `item:ID`, `hand`, `journal:ID`, `task:ID` (`open` or `done`), `timer:NAME` (`running`), `countdown`, `day`, `clock`), `what`, `name`, `old`, `new`, `cause`, `fn`, `at` |
| `scene` | `scene`, `facing`, `from`, `cause` |
| `talk`, `talk_node`, `talk_end` | `conversation`, `node`, `cause` |
| `reply` | `conversation`, `node`, `reply` (its place among the part's replies, from 0), `text` |
| `puzzle_open`, `puzzle_close`, `puzzle_solved` | `puzzle`, `kind` (open), `solved` (close) |
| `ending` | `kind` (`win`, `lose`), `text` |
| `log` | `text` (every line the runtime logs) |
| `error` | `text`, `source`, `line` (where the script stopped), `cause`, `fn` |
| `hit` | `source`, `line`, `locals` (the running function's own values), `cause`, `fn` |
| `paused` | `reason`, `state` |
| `resumed` | `step` (when stepping) |

**Causes.** `cause` is what ran: `{kind: "place", scene, facing, place, item}` (a click, with an item in hand),
`{kind: "item", item, held}` (an item clicked, or used with another), `{kind: "reply", conversation, node, reply}`,
`{kind: "node", conversation, node}` (a conversation's part), `{kind: "conversation_end"}`, `{kind: "enter", scene}`,
`{kind: "handler", name}` (a timer, an alarm, the countdown), `{kind: "start"}` (a new game), `{kind: "puzzle",
puzzle, part}` (its `on_solve`, `on_leave`, `on_wrong` or `enter`), `{kind: "editor"}` (the link's own commands) or
`{kind: "runtime"}`. `fn` is the game's function that ran (`source`, `line`: where it begins) and `at` the line of the
game's Lua that made the change (`source` as Lua names a chunk: `@game.lua`, `@scripts/x.lua`). The editor turns a
line of `game.lua` into the step it is compiled from.

**Breakpoints** (`breaks`): `{kind, on}` with `kind` one of `flag`, `var`, `keep`, `item` (with `name` or `item`, none
for any; `value`, and for a value `op` `=`, `~=`, `<`, `<=`, `>`, `>=`), `scene` (`scene`, `facing`), `talk`
(`conversation`), `puzzle_open`, `puzzle_solved` (`puzzle`), `line` (`source`, `line`: a Lua line breakpoint) and
`error` (a script error). None is set off by the link's own commands. When one holds the game finishes the frame it
is in and then pauses: no time passes and no input reaches it, and it is drawn with a notice saying why. A line
breakpoint is noted as the line runs (its `hit` event holds the running function's values at that moment) and the
game pauses at the end of that frame: a Lua function is never stopped part way. `paused`'s `reason` is `{kind, text,
event}` and, for others that held in the same frame, `also`. `step` runs one frame (or so many) and pauses again, or
runs on to the next change, scene, conversation or puzzle.

**A jump** (`start`): a new game (the game's `on_start` run), with `set` put over its state, at the scene given,
entered as a player enters it (its `on_enter` runs), and a checkpoint there. `set` may hold `flags`, `vars`, `keep`
(by name), `items` (carried), `got` (taken once, so that a place that gives one is gone), `hand`, `journal` (`{id,
text}`), `tasks` (`{id, text, done}`), `visited` (scene to times), `clock` (`day`, `time`) and `difficulty`. The
editor works out a route's `set` from the project's progression; `krolneo --author FILE` takes the same command.

**Snapshots** are the runtime's state as a save keeps it. `restore` says what in a snapshot no longer fits the game as
it is defined now (`misfits`: `{kind, id, text}` for a scene, facing, item or handler gone) and puts it back unless its
scene is gone.

**Hot reload** (`reload`): the files given take the place of the package's (pictures and sounds read again), the
game's definitions are made again from its main script, and the game goes on from where it is: the scene drawn anew,
a conversation going on given its part as now written (or ended, if that part is gone), a puzzle open closed (to be
opened again). Values the game's own scripts keep in Lua locals begin anew. `restart` lists what a reload cannot take
(the scene or facing the game is in gone, the screen or scene size, the main script's name or the difficulty levels
changed, a script that cannot be read or stops); the editor then offers a restart from the current state (a
snapshot, the new package, the snapshot put back).

## Solvability: the solver

The solver (`core/src/neo/runtime/51_authoring_solver.lua`, an authoring part: `KROL_AUTHORING` and every build for
tests) proves that a game can be finished and each puzzle solved, with no route written by hand. It plays a new game
the way a player does, through the game's own frames and the test tool's input: it clicks the places that are live,
uses each carried item on the places that take items (`use`, `on_item`) and on the items that name it, activates
items, chooses replies, turns and goes between scenes and close-ups, reads what an overlay offers (a document, a
notice), and waits for the next timer or clock alarm. A game needs nothing for it; budgets are counts of states and
commands, never times, and the game's chance (`seed`, and the kit's own) is kept with every snapshot, so a game gives
the same report on every computer and a route found plays back as it was found.

**How it searches.** A state where nothing goes on (no caption, conversation, puzzle or overlay) is a snapshot of S
and the few values beside it; states are told apart by S less what only passes (time played, a scene seen more than
twice, the clock to 15 minutes, timers to 5 seconds, a countdown's time left). From a state, the map is a network: the
clicks that only move are its edges, and every place reachable by them is searched for interactions. What a click
read (flags, values, items asked about, tasks, the journal, the clock, timers) is noted with it: a click that changed
nothing, or only moved, is not played again while all it read holds; one that changed the game is not searched again
while all it read holds either: each outcome it came to is played again from the new state. An interaction that
opens a conversation or a puzzle is searched there and then: every way through the replies (each reply tried from
the conversation as it waits, kept as a snapshot; the outcomes another holds within are left out, as a player asks
everything), and each puzzle solved (below). A win is looked for best first: a state that sets
something no state before it did comes first (a place reached earlier by the clock than ever before, where the
clock runs, counts as new too), then the states a few steps on from
such a state, then the state with the most set; values that only count time (learned from waits) and timers that
run again and again are not told apart; the route found is then made
shorter, each step left out in turn while the rest still wins. From the winning route it plans back: a state off the
route goes back to where the route stood and plays its later steps, else searches on its own; one that cannot win is
a **dead end** (no ending can follow) or **doomed** (only a loss can follow, which Try again recovers). Exploring,
breadth first, keeps a state only while it sets something new, for the endings and the content any route reaches.

**Puzzles.** Each puzzle opened is solved, in this order: the solution found for it before; the answer its kind
knows; a search of its own state. A puzzle's definition may give `solution = { COMMAND, ... }` (the test tool's
commands, `click puzzle:up:1` ...) or `solve = function(p) return { ... } end`; a kit preset may give the same in its
spec as `solve(p)`, with `solve_moves(p, targets)` (the command lists to search with) and `solve_state(p)` (what tells
its states apart). The stock kinds' answers are the solver's own (`R.solver.solvers`: code, dials or keys; order,
swapped or slid; match; sequence). The search tries each part's click (and, where a puzzle takes them, keys, the
answer's words typed, drags and a wait), nearest the kit's goals first, then fewest commands, its state told apart by
the puzzle's own state less what only counts time. In a custom puzzle drawn by its own code (no `parts` or `spots`),
items are used on its parts only once its code has been seen asking for the item in hand (`neo.hand()`), and drags
are tried only where its code reads the pointer. What a puzzle leads to besides its solution is followed too: another
puzzle opened from it (a casebook's page), the puzzle closed by a part of its own with the game changed, and, left
by Leave, a state where it set something new outside its own values (a flag, a fact, an item; not the vars its parts
are kept in). A puzzle searched before from the same values of its own, where all that search read is as it was, is
not searched again: what it found is played again. A puzzle searched to its end with no solution is **proven
unsolvable** (unless it opens other puzzles, a casebook's pages: then it is a way to them); one whose budget ran
out is reported as not solved within it, and one cut off because the solver's
commands in all ran out (`max_commands`) as such, never as proven.

**For makers.** A value in S that counts time (seconds of a race kept in a var by a timer, say) makes every moment
a state of its own, and the search spreads over time instead of the story: read the time from the countdown or timer
(`neo.countdown.left()`, `neo.timer.left(name)`) instead, which the solver tells apart only in steps. A custom
puzzle too deep to search (many parts, a long answer) is given its own answer, `solve = function(p)`, worked out
from where it stands (the demos' locks, dumbwaiter, timeline, flags and chart do so); play is unchanged by it.

**`krolneo --solve FOLDER`** (a build for tests) runs it once the game has started and writes
`FOLDER/solve-report.json` and `FOLDER/solve-route.txt` (the route: a script for `--script`, ending `expect said
won:`). `--solve-option NAME=VALUE` sets a setting: `find_states` (3000), `explore_states` (1500), `dead_end_states`
(200), `dead_end_search` (300), `puzzle_states` (moves, 1500), `talk_states` (600), `talk_outcomes` (24), `frame`
(33), `level` (the difficulty chosen; the game's default), `option.NAME` (a player's option, `option.no_timers=true`),
`max_commands` (800000: commands in all), `audit` (`true`: every answer reused from another state, a click's
result, a place's choices, an interaction's outcomes and a puzzle's search, is also found afresh and a difference
kept in the report's `audit`), `clock_step` (15: the clock told apart to so many minutes; fewer where things happen
minutes apart, as on a night watched by the minute), `timer_step` (5000 ms), `follow_steps` (4: steps on from a state
that set something new, searched before the rest), `from=FILE` with `from_lines=N` (the player's commands of a script
among the game's files, its first N lines, played before solving: solving from a point in the story), `goal=puzzles` (a
game of puzzles with no win: each puzzle reached solved), `mode=puzzle` with `puzzle=ID` (one puzzle
alone: the one open at the start, as a trial package opens it, else the first one an interaction there opens).
`--compare SCRIPT` counts the route's actions against a walkthrough's. The exit code is 0 when the game can be won (or
the puzzles solved) and nothing is wrong, 1 when a problem was found. `krolmeister-engine/tests/run_solve.py` checks
the demos, the sample game and every kit test game this way.

**The report** (JSON): `game`, `title`, `level`, `mode` (`game`, `puzzles`, `puzzle`), `winnable`, `route` (`actions`,
`commands`, `found_actions` (before it was made shorter), `ending`, `lines`, `steps`: `{at, step, upto, actions}`,
`at` a place as `scene/facing`, a close-up `scene/facing<scene/facing` over where it was opened), `furthest` (when not
winnable: the state with the most set, `at`, `atoms`, its last `steps` and its `route`), `endings` (`{kind, text,
actions}`), `puzzles` (`{id, kind, scene, solved, how, steps, why, proven}`), `problems` (`{kind, at, step, why,
route, puzzle}`; `kind` one of `not winnable`, `dead end`, `doomed`, `unsolved puzzle`, `script error`), `errors`,
`unreached` (`scenes`, `facings`, `places` (`scene/place`), `items`, `conversations`, `nodes` (`conversation/part`),
`replies` (`conversation/part/N`)) and `stats`.

**Over the authoring link**: the command `solve` with `action`: `begin` (`options`: the settings above as a table),
`step` (`steps`: how many; answers `status`, `done`, `phase`, `states`), `report` (`report`: the report as JSON
text), `route` (`route`: the script; `lines`: its commands as JSON text), `watch` (`lines`, `upto`, `fast`,
`options`: a new game with the commands given as the player's input, frame by frame as the game runs, `fast` of the
route's frames a frame of the game's; after `upto` lines the player plays on), `watch_stop` and `watch_state`. The
solver plays a new game of its own: between its steps the game going on in the player is put back as it was, and
the link's own reports are held while it runs.
