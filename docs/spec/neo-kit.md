# The NEO puzzle kit

This page is for makers of NEO games who use or extend the stock puzzles, and for anyone working on the kit in the
NEO runtime. Sections carry short labels (B1 to B7 for the kit's building blocks, E1 and E2 for the editor, G1 to G8
for the larger parts, P1 to P14 for the preset families) that other sections use to refer to them.

Every stock NEO puzzle is a **preset**: options described by a schema, and an expander that turns them into a
definition of the base kind, **`make`**. `neo.puzzle.make(def)` opens a base puzzle; `neo.puzzle.<preset>(def)`
opens a preset's. A preset can be detached into its `make` form and edited further; detaching keeps every setting.

Parts, layouts, looks by state, press behavior, decor, spots and layers are those of every puzzle
([neo-package-format.md](neo-package-format.md), Puzzles). This page describes what the kit adds.

## The runtime's files

The kit lives in `krolmeister-engine/core/src/neo/runtime/`, after the puzzle opening and the stock kinds (`08_*`):

| File | Holds |
|---|---|
| `12_kit_contract.lua` | the registries, the base kind `make`, presets (their joining and extending), events, part values, the schema format, the kit's random numbers, the options every take has, hooks on the runtime's own functions |
| `13_kit_values.lua` | part values, groups and selectors |
| `14_kit_structures.lua` | structures: grids, graphs, slots, stacks, tracks, trays, the hand, pages |
| `15_kit_takes.lua` | interactions (takes) |
| `16_kit_effects.lua` | links and effects |
| `17_kit_rules.lua` | goals, answers, losing, progress |
| `18_kit_runners.lua` | runners: shows, clocks, spawners, movers, schedules |
| `19_kit_services.lua` | services: boards by level, second chance, replay, scores, the arcade menu |
| `20_preset_classic.lua` to `35_preset_hacking.lua` | presets, one family a file |
| `40_kit_arcade.lua` to `47_kit_combine.lua` | the arcade stage, physics, the table engine, media parts, tracing, puzzles across scenes, generators, combination tables |
| `90_test_aids.lua` | the test aids (a build for tests only), the kit's at its end |

Every file is listed in `core/CMakeLists.txt` (`KROL_NEO_PARTS`) and joined into one Lua chunk in that order. So
that files stay apart:

- each file's body is one `do ... end` block (its locals end with it; the joined chunk's limit on locals is never
  reached);
- files share only what is in `R.kit` and `R`;
- a file uses another file's registrations only when it is called (as a puzzle opens or runs), never as it loads,
  so the order the files load in does not matter.

## A `make` definition

Beside every key a puzzle takes, a `make` definition has the base's keys (`R.kit.MAKE_KEYS`):

| Key | Read by | Kinds from |
|---|---|---|
| `parts` | part values (`13`) | |
| `structures` | structures (`14`) | `R.kit.structure_kinds` |
| `takes` | interactions (`15`) | `R.kit.take_kinds` |
| `effects` | effects (`16`) | `R.kit.effect_kinds` |
| `goals`, `answers`, `check`, `try`, `lose`, `progress`, `reset`, `wrong_on` | rules (`17`) | `R.kit.goal_kinds` |
| `runners` | runners (`18`) | `R.kit.runner_kinds` |
| `services` | services (`19`) | `R.kit.service_kinds` |

As a kit puzzle opens, these keys are taken into `p.make`. The definition's `parts` are the kit's parts (the puzzle
kit does not draw them again as a maker's parts: `p.kit.parts_taken`). A maker's part takes the same fields as a
spot (`act(p, part, down)`, `rect`, `when`), and the base part model draws it. `try = false` leaves out the Try part
that `check = "try"` adds.

A kit puzzle opens on the maker's own definition (`R.kit.open(kind, def)`, through the puzzle kit's
`R.open_puzzle(kind, def)`): a change the maker makes to it while the puzzle is open is seen, and its `enter` runs as
every puzzle's does (`enter = false` stays false). What a preset joins into the definition (below) is given back as
the puzzle closes (or as the next kit puzzle opens), so a definition opened again, or copied, is the maker's as
written. A puzzle with no id and no title is known by its kind (`puzzle solved: make`).

Play never writes into the definition: what a puzzle moves or adds as it goes is its own state (`p.kit`, part
values, `p.layout`), so a puzzle opened again, replayed, or opened after a saved game is loaded starts from the
definition as written. For the kit's files:

| Call | What |
|---|---|
| `R.kit.layout(p)` | the layout the parts are drawn by: the puzzle's own once play has moved a part, else the definition's |
| `R.kit.own_layout(p)` | the puzzle's own layout (`p.layout`), made from the definition's the first time (each entry copied); its entries may be changed freely |
| `R.kit.lend(p, key, value)` | a key of the definition set while the puzzle is open (for a stock kind that reads its settings there), given back as the puzzle closes unless the maker changed it meanwhile |

The contract test `neo-kit-reopen` opens, plays, leaves and opens again one puzzle of each family, kept as the
maker's own tables, and checks that every definition is unchanged.

## Registries

`R.kit.register(registry, name, entry)` adds a kind. A name is taken once, and an entry may carry a `schema`. A
name registered twice (a kind, or a preset with `R.kit.preset`) never stops the runtime: the first stays, and the
log says `kit: the goal kind NAME registered twice (FILE:LINE:, FILE:LINE:)` (in a test build run from the runtime's
files; else the lines of the joined runtime). The clashes are listed in `R.kit.clashes`; the contract test
(`neo-kit-contract/tests/open.txt`, `expect var kit.clashes 0`) fails on any. What the
kit calls on an entry, by registry:

| Registry | Entry |
|---|---|
| `structure` | `build(p, spec)` returns raw parts (ids such as `cell:R:C`, `node:N`, `slot:N`, `piece:N`); `tick(p, ms, spec)`, `reset(p, spec)` |
| `take` | `attach(p, part, opts)` as each part is made (each frame); `tick(p, ms)` once a frame while in use |
| `effect` | `bind(p, spec)` as the puzzle opens: it subscribes to events |
| `goal` | `check(p, spec)` returns whether it holds and, optionally, the share done (0 to 1) |
| `runner` | `start(p, spec)` returns its state; `tick(p, ms, spec, state)`, `reset(p, spec, state)` |
| `service` | `enter(p, spec)` as the puzzle opens: it subscribes to events |
| `look` | `draw(p, part, look, on, x, y, w, h)`: a part's own drawing, chosen by the part's `look_kind` |

A preset that needs a drawing of its own registers a `look`, never a private draw loop.

Declared as data, so that a base detaches whole (never a function in it):

- `look_kind = "button_face"`: the stock button face (Try, Leave, Clear), as `R.button_part_face` draws it, with the
  part's `label`;
- `inert = true`: the part takes clicks (it shows hover and pressed) and does nothing of its own.

Default looks follow the game's theme ([neo-design.md](neo-design.md), `R.theme`): a kit file never draws its own fixed
interface colors, sizes or typefaces. A part drawn as a control takes `R.kit.face(look, on)`, which gives its face,
edge, ink and edge width (the face `look.color`, else `control`, `control_hover` under the pointer, darker while
pressed or lit; the edge `look.edge_color`, else `success` when correct, `mark` when picked, selected or lit, `accent`
under the pointer, else `control_line`; the ink `look.text_color`, else `control_text`). `R.kit.role(name)` is the
theme's color of a role. Text on the backdrop is `scene_text` (titles `scene_title`), readouts sit on the `veil`
or `raised`, sizes are the theme's `text_*`. What depicts a thing keeps its own colors: the sketch palette on pieces
and boards, a keypad's display, a clock face, a terminal screen. A part's own `color` or look always wins. Click
areas never depend on the theme.

## Base hooks

`R.kit.base_hook(name, hooks)` adds the part of the base that reads some of the base's keys. The hooks run in the
order they were added, which is file order. Every function is optional:

- `enter(p, m)` as the puzzle opens (`m` is `p.make`);
- `parts(p, m, out)` adds the raw parts it makes to `out`, each frame;
- `dress(p, m, out)` runs once every hook has added its parts, and may change any of them;
- `tick(p, ms, m)` runs each frame of the puzzle's time;
- `reset(p, m)` runs as the puzzle resets.

A raw part is as the stock kinds give them: `id`, `x`, `y`, `w`, `h`, a look, `act`. The kit's layout, looks and
press behavior then apply to it.

### Hooks on the runtime's own functions

`R.kit.around(name, id, order, fn)` puts `fn(next, ...)` around one of the runtime's own functions: `part_look(p,
part)`, `apply_pending()` and `advance_timers(ms)`. `fn` calls `next(...)` for the rest. The hooks on a function run
lowest `order` first (then by `id`), whatever order they are added in; a file never wraps these functions itself.

| Function | Hook | Order |
|---|---|---|
| `part_look` | `values` (looks by value, `13`) | 13 |
| `apply_pending`, `advance_timers` | `scene_puzzles` (`45`) | 45 |

## Presets

```lua
R.kit.preset(name, {
    schema = { ... },                  -- its options (below)
    expand = function(options) ... end, -- returns a make definition
    enter = function(p) end, tick = function(p, ms) end, reset = function(p) end,
    draw_extra = function(p, parts_by_id) end, -- drawn on the parts layer, under the parts
    replaces = true,                   -- only to take over a stock kind of the same name
    solve = function(p) end, solve_moves = function(p, targets) end, solve_state = function(p) end, -- for the solver
})
```

- `expand` makes a new table from its options alone. It reads no game state, changes nothing, and leaves out the
  maker's `parts`, `layout`, `decor`, `spots` and `layers`.
- The kit joins those back in:
  - the maker's `parts` come after the preset's;
  - layouts are joined part by part, with the maker's over the preset's;
  - `decor`, `spots` and `layers` are the preset's, then the maker's;
  - any other puzzle key that the preset gives is kept where the maker gave none.
- The maker's own base keys are joined to the expansion's the same way for every preset. A key that the preset's
  schema takes as an option, or that the expansion passed on as given, is the preset's alone. Otherwise:
  - `structures`, `takes`, `effects`, `answers`, `runners` and `wrong_on` are the expansion's items, then the
    maker's that are not among them;
  - `goals` are both: the expansion's and the maker's must each hold as they would alone;
  - `services` are the expansion's, with the maker's over them by name;
  - `check`, `try`, `lose`, `progress` and `reset` are the expansion's where it gives one, else the maker's.
- `R.kit.extend_preset(name, ext)` widens a preset from another file: `ext` is `{ id, schema, takes_over(options),
  expand(options), enter, tick, reset, draw_extra }`. Its options are added to the preset's schema, and while
  `takes_over` holds the puzzle is the extension's (the puzzle key `kit_extension` names it). It applies whether the
  preset is registered before or after.
- Options are checked against the schema as the puzzle opens. Any that do not fit are logged.
- `R.kit.detach(name, def)` returns the `make` definition that plays the same; `neo.puzzle.detach(kind, def)` is the
  same for a maker or the editor, without opening the puzzle (for `make`, a copy of the definition). If the preset has
  an `enter`, `tick`, `reset` or `draw_extra`, `behavior_of = name` keeps them.
- For the solver (authoring and test builds; see "Solving" below), a preset may give `solve(p)` (the commands that
  solve the puzzle as it stands, from its own state), `solve_moves(p, targets)` (the commands to search with) and
  `solve_state(p)` (what tells its states apart). They run only when the solver asks, and come before the solver's
  own ways. A kit effect may give the same through `R.solver.effect_solvers[kind]`; a take kind or a structure kind
  through `R.kit.solve_by_take[kind](p)` and `R.kit.solve_by_structure[kind](p, spec)` (`19_kit_services.lua`, asked
  after the preset's own; R.kit.solve_stroke draws a stroke through points). A preset whose play turns on
  time, physics or a mixer (where a search of clicks cannot find the answer) gives `solve`.

## Options schema

A schema is a list of options. Each option is:

`{ id, type, default, min, max, choices, by_level = true, group, label, form }`

- `type` is one of `int`, `number`, `bool`, `text`, `choice`, `list`, `part`, `picture`, `sound`, `grid`, `graph`,
  `answer`, `function` or `selector`.
- A `selector` is a selector of parts (a text, such as `"piece:*"` or `"group:red"`) or a list of them; a `part` is one
  part's id.
- A `choice` needs `choices`.
- A `function` needs `form`: the type of the data accepted in its place. An option is never a function alone.
- `by_level` marks an option that the editor offers per difficulty level.
- `group` and `label` place it in the editor's panel.

The editor builds its panels from the schemas alone. `krolneo GAME --kit-schema FILE` writes every schema the kit
knows as JSON. It includes:

- the presets;
- each registry's kinds;
- the events;
- the option types;
- the base's keys.

`R.kit.check_schema(schema)`, `R.kit.with_defaults(schema, def)` and `R.kit.check_options(schema, def)` are shared.

### Descriptions for the editor's puzzle types page

A preset entry and its options may carry words for the editor's **Puzzle types** page. They are pure additions: the
kit never reads them, and a preset without them still works. `--kit-schema` writes them beside each preset's
`schema` and `replaces`.

| Field | On | What it holds |
|---|---|---|
| `about` | the preset | what it is, in a sentence or two for a maker who has never seen the code |
| `player` | the preset | what the player does, in a sentence |
| `examples` | the preset | a list of familiar kinds of puzzle it makes, described generically (never named from a commercial game) |
| `start` | the preset | a small starting definition (its options, and `title` or `prompt`) that opens and can be solved; the page's **Use this type** makes a puzzle from it. Plain data only: no functions, and no table that mixes list items with named keys (write `{ text = "Hello.", points = 1 }`, not `{ "Hello.", points = 1 }`) |
| `help` | an option | a line on what the option does |

Where a preset has no `about`, the editor takes its words from its own fallback (`js/kit-docs.js`); the schema's
words win once they are there. A `start` that the editor cannot keep as plain data is left out. A `start` must
also pass the options panel's checks (a `list` option takes a list even where the preset reads a number, as in
`typing_test`'s `drift_speed = { 40, 40 }`). Each preset's `start` mirrors a sample that a test of its family solves
(the stock kinds' four mirror `neo-kit-classic`'s; `simon`'s and `typing_test`'s have tests of their own,
`simon_start.txt` and `typing_start.txt`). An option with no `label` shows its id on the panel; every option of
the presets in 19 to 22, 27 and 30 to 47 has a label.

## Events

`R.kit.emit(p, event, part_id, data)` calls every handler that `R.kit.on(p, event, fn)` gave for that event, then
those given for `"*"`, in the order they were given. Each is called as `fn(p, event, part_id, data)`.

The events:

- `press`, `release`, `toggle`, `step`;
- `drop`, `pick`, `move`, `rotate`, `connect`, `type`;
- `tick` (`{ ms }`, each frame);
- `changed` (`{ name, from, to }`, when a part's value changes);
- `wrong`, `solved`, `lost`.

`R.kit.add_event(name)` adds an event name. Events raised from handlers nest; past 32 deep, the chain is stopped and
logged.

## Part values

`R.kit.get(p, id, name)` and `R.kit.set(p, id, name, value)` read and set a part's named value (`value` when no name
is given), kept beside its state. Setting a value that changes raises `changed`.

## Ends

- `R.kit.solve(p, data)` raises `solved`, then solves the puzzle.
- `R.kit.wrong(p, text, quiet)` raises `wrong`, then counts a wrong try.
- A maker's own `p.solve()` and `p.wrong(text, quiet)` raise the same events; each end raises its event once.
- `R.kit.lose(p, run)` sets the flag `lost.<id>`, then raises `lost`.
  - A handler that takes the loss over (a second chance) sets `p.kit.loss_taken`.
  - Otherwise `run(p)` is called if given, and if not, the puzzle resets.

## Random numbers

The kit's random numbers are the same for the same seed. The seed is the manifest's `seed`, until `R.kit.seed(n)`
or a puzzle's `seed` sets another.

- `R.kit.random()` is in [0, 1).
- `R.kit.random(n)` is in 1..n.
- `R.kit.random(a, b)` is in a..b.
- `R.kit.shuffle(list)` shuffles the list in place.
- `R.kit.random_state()` gives the generator's state (nil before the first number); `R.kit.random_state(v)` sets it,
  `false` meaning as before the first number (the next starts again from the seed). The solver keeps it in each
  snapshot, so a route found plays back the same.

## Testing kit puzzles: `krolneo`

| Command | What it does |
|---|---|
| `down KEY` or `down X Y` | presses and holds the button there |
| `up` | lets the button go |
| `drag KEY KEY` or `drag KEY X Y` | presses on the first, moves to the second in ten steps a frame apart, lets go |
| `hold KEY MS` | presses, holds for MS, lets go |
| `move` | keeps the button held while it is down |
| `key CODE` | presses a key (its Windows number), let go by the next frame |
| `keydown CODE`, `keyup CODE` | presses a key and holds it until its `keyup`; lets it go |
| `wheel NOTCHES` | turns the wheel so many notches where the pointer is (less than 0: toward the player) |
| `expect drawn ID X Y` | checks where a part is drawn now (its top left with its look's offset; the test aid `test kit drawn ID`) |
| `expect part ID STATE` | holds when STATE is among the part's states (`normal` when none holds) |
| `expect value ID VALUE` or `expect value ID NAME=VALUE` | checks a part's value |
| `expect solved ID`, `expect lost ID` | check the flags `solved.ID` and `lost.ID` |

The test aids:

- `test kit parts` lists every part of the open puzzle with its states and values;
- `test kit part ID` gives a part's states;
- `test kit value ID [NAME]` gives a part's value;
- `test kit seed N` sets the kit's seed;
- `test kit schema` gives the JSON.

`--runtime FOLDERS` (`;` between folders) reads the runtime's Lua from the folders, each part from the first folder
that holds it, instead of the copy built in. So a runtime file is changed and tried without building again.

- Lua's messages then name the part's file and line.
- A `.lua` file in a folder that is not a listed part is reported and not read.

The contract's own test is `krolmeister-engine/tests/neo-kit-contract`.

## Part values, groups and selectors (B1, `13_kit_values.lua`)

### The kit's parts

A `make` definition's `parts` are drawn and clicked as the maker's `spots` are: `id` (else `part:N`), a box (`x`,
`y`, `w`, `h`, or `rect`), `act(p, part, down)`, `when` (the part is there while it holds), and any part field
(looks, press, sounds, layer). Structures (`14`) and presets add parts of their own, with the same fields.

### Values

A part holds named values beside its states. These fields of a part (in `parts`, in a structure's parts, or in a
`layout` entry, which also sets them per level) give the values it starts with:

| Field | Value |
|---|---|
| `value` | its value: a number or a symbol |
| `angle` | its turn, in degrees clockwise |
| `pos` | where it lies: the id of a place part (`"cell:2:3"`, `"slot:4"`, `"node:5"`, `"track:7"`) |
| `kind` | what it is (`"gem"`, `"red"`, `"pipe_corner"`) |
| `count` | a count |
| `values = { name = v, ... }` | any named values, `color` and `label` among them |

A value is a number, a text or `true`/`false`. Further fields that shape values:

| Field | What |
|---|---|
| `allowed` | the values `value` may take, in order (a list); or `{ name = list, ... }`, a list for each value named |
| `wrap = false` | stepping stops at the first and last allowed value (else it goes round) |
| `show = "name"` | the part's label is that value (`show = "count"`: a readout) |
| `spin = true` | the part's picture is turned by its `angle` |

A part's `color` and `label` values, when set, are its look's color and label. A look may be chosen by a value:
`looks = { by_value = { [3] = { frame = 3 } } }`, and `by_angle`, `by_kind`, `by_pos`, `by_count` or `by_` any
value's name the same way. A look by value is the part's own look: a state's look (`pressed`, `lit`...) is still drawn
over it. Numbers and texts that read the same match (`by_value = { ["3"] = ... }` matches 3).

Values start as the part is first made, and a reset puts them back as they started (raising `changed` for each that
changes), unless the puzzle's `reset` is a list without `"values"`.

| Call | What |
|---|---|
| `R.kit.get(p, id, name)`, `R.kit.set(p, id, name, v)` | the contract's (above) |
| `R.kit.values(p, id)` | a copy of every value of the part |
| `R.kit.init(p, id, values)` | values set as the part's starting values (no `changed`); `nil` values ignored |
| `R.kit.allowed(p, id, name)` | the list of allowed values, or `nil` |
| `R.kit.step_value(p, id, n, name)` | steps a value by `n` (1 if not given; -1 back): through its allowed list (wrapping unless `wrap = false`), else by adding `n` (an `angle` kept in 0..359); returns the new value |

### Groups, links and places

| Field | What |
|---|---|
| `groups = { "row1", "red" }` | groups the part is in |
| `links = { selector, ... }` | the parts it is linked to (`linked:` below; ids or selectors, `self` being this part) |
| `row`, `col` | its row and column in a grid, where no structure's place gives them |
| `neighbors = { selector, ... }` | its neighbors where a grid's geometry does not say (hex, rings, graphs) |

`R.kit.grid_place(p, id)` gives a part's row and column (or nothing): those of the place its `pos` names, else its
own; a place's are its structure's (`R.kit.place`), else its `row` and `col`, else from an id `family:R:C` (`cell:2:3`).

### Selectors

A selector names parts. `R.kit.select(p, sel, from)` gives their ids (each once, in natural order: `cell:2:9` before
`cell:2:10`); `from` is the part that `self` means (the part an event came from). `R.kit.matches(p, sel, id, from)`
tells whether a part is among them.

| Selector | Parts |
|---|---|
| `"cell:2:3"` | that part (any id that is not a selector below) |
| `"cell:*"` | every part whose id begins `cell:` |
| `"all"` | every part of the kit's (not the title, prompt, Leave or Skip) |
| `"self"` | the part `from` |
| `"group:NAME"` | parts in that group |
| `"kind:K"` | parts whose `kind` value is K |
| `"value:V"`, `"value:NAME=V"` | parts whose value (or named value) is V |
| `"state:S"` | parts that are in state S now (`pressed`, `lit`, `normal`...) |
| `"row:R"`, `"col:C"` | parts in that row or column |
| `"neighbors4:ID"`, `"neighbors8:ID"` | parts of ID's family (the id before its first colon) beside ID in its grid, by sides or with corners too |
| `"neighbors:ID"` | ID's `neighbors` if it has them, else its structure's neighbors (`R.kit.neighbors`: hex, rings, graphs, tracks), else as `neighbors4` |
| `"linked:ID"` | ID's `links` |
| `"id:ID"` | that part, when its id reads as a selector |

- `ID` may be left out, or be `self`: the part `from`. (`"neighbors4"` alone: the neighbors of the part pressed.)
- `"A & B"`: the parts of both; `"!A"`: every part but A's.
- A list of selectors gives the parts of any of them.

`R.kit.add_selector(name, fn)` adds a selector: `fn(p, arg, from)` returns a list of ids. A selector's name is never
a part family's (`cell`, `slot`, `key`...).

`R.kit.part(p, id)` gives a part as drawn last (its layout joined), and `R.kit.ids(p)` every kit part's id.

### A maker's hands on values

A puzzle given to a maker's function also has `p.value(id[, name])`, `p.set_value(id, value[, name])`,
`p.step(id[, n[, name]])` and `p.select(selector)`.

## Structures (B2, `14_kit_structures.lua`)

A `make` definition's `structures` is a list. Each structure is a table with a `kind` (a `structure` registry kind)
and its options. A structure makes **places**, and every place is a container: **pieces** (parts that move) sit in
places, so a grid of cells is also a grid of slots, and a graph's nodes take pieces too.

### Part ids

| Kind | Places | Other parts |
|---|---|---|
| `grid` | `cell:R:C` (`shape = "free"`: `cell:N`, or `cell:ID` for a cell given an `id`) | |
| `graph` | `node:N` (or `node:ID`) | links `link:A:B` (A and B as the links name the nodes); a link is drawn between its nodes as the layout places them, so it follows a node the layout moves, and is clicked within `link_reach` points of its line (not over its whole box) |
| `slots` | `slot:N` | |
| `stack` | `stack:N` | |
| `track` | `track:N` | |
| `tray` | `tray` | with `scroll`: `tray:back`, `tray:on` |
| `hand` | `hand` | |
| `pages` | | a tab a page: `tab:NAME` |
| pieces | | `piece:N` (numbered in the order the structures list them), or the piece's own `id` |
| sources | | `source:N`, or the source's own `id` |

A structure's `prefix` replaces the first word of its ids: with `prefix = "b"`, a grid's cells are `b:R:C` and a
graph's links `link:b:A:B`. A second structure of the same kind without a prefix takes the kind's word and a number
(`cell2:R:C`), and the log says so.

### Options every structure takes

- `id`: the structure's name (default: its kind).
- `prefix`: as above.
- `page`: the page it shows on (see `pages`); none: every page.
- `x`, `y`: where it begins in the scene's points. Without them it is put in the middle.
- `accepts`: the kinds of piece its places take (a kind or a list; none or `"*"`: any).
- `capacity`: how many pieces a place holds. `0` is any number. The default is 1 for `grid`, `graph` and `slots`,
  any number for `stack`, `track` and `tray`, and the hand's `size` for the hand.
- `pieces`: a list of pieces, each
  `{ id, kind, value, size, color, label, angle, count, looks, picture, frame, w, h, at }` (a string is a piece of that
  kind). `at` names the place it starts in. Without `at`, a grid, graph, slots or track puts one piece in each place in
  order; a stack, tray or hand puts them all in its first place, bottom first.
- `sources`: parts that hand out copies of a piece:
  `{ id, kind, count (a number, or "infinite"), piece = { ... }, x, y, w, h, color, label }`.
  A source shows how many are left.
- `return_to`: where a piece of this structure goes when it is sent back (default: where it began).

### The kinds

| Kind | Options |
|---|---|
| `grid` | `shape` (`square`, `hex`, `ring`, `free`); `rows`, `cols`; `cell_size` or `cell_w` and `cell_h`; `gap`; `walls`; `holes`; `mask`. A ring: `rings`, `sectors` (a number, or one a ring from the middle out), `inner` (the middle's radius; 0 with one sector makes a disc), `ring_w`, `cx`, `cy`, `start_angle` (degrees, -90 is the top). A free grid: `cells` (`{ x, y }` a cell's middle, or `{ x, y, w, h }` its box; `id`, `accepts`, `capacity`, `zone`), `links` (pairs), `near` (cells whose middles are this near are linked) |
| `graph` | `nodes` (`{ x, y }` or `{ x = , y = , id, letter, size, kind }`; a node's `kind` is its value `kind`, as `graph_path`'s runs read it), `links` (`{ A, B }` or `{ a = , b = , kind, length }`, by number or id; length defaults to the distance), `directed`, `letters` (a string, a letter a node, or a list), `node_size`, `link_reach` (8: how near its line a link is clicked) |
| `slots` | `count` or `places` (`{ x, y, w, h, id, accepts, capacity, zone }`), `w`, `h`, `gap`, `dir` (`row`, `column`), `ordered`, `zone` (a recipe every place holds: `{ kind = count }`), `zones` (one a place) |
| `stack` | as `slots`, and `rule` (`any`, `smaller_on_larger` by the pieces' `size` (else `value`), `same_kind`), `take` (`top`, `any`), `piece_h` |
| `track` | `points` (in order), or `ring = { cx, cy, r }` with `count`, or `count` in a row; `loop`; `special` (`{ [N] = { to = M } }` or `{ by = n }`: places that send a piece on or back); `place_size` |
| `tray` | `x`, `y`, `w`, `h`, `piece_w`, `piece_h`, `gap`, `scroll` (with the arrows), `scroll_by` |
| `hand` | `size` (pieces held at once, default 1), `show_at_pointer` (default true: held pieces follow the pointer, just below and right of it, so they never cover what is clicked); with `false` and `x`, `y`, `w`, `h` the hand is a box of its own |
| `pages` | `tabs` (names, or `{ id, label }`), `move_between` (default true: a held piece is carried to the next page; `false`: it goes back), `x`, `y`, `tab_w`, `tab_h`, `gap`; `show` (`tabs`, the default; `turn`: the buttons `PREFIX:back` and `PREFIX:on` turn to the page before and after, round from the last to the first, as a thing is turned to show its sides, with the page's name between them, `PREFIX:name`, unless `turn_label` is false; `both`), `back_label` (`<`), `on_label` (`>`), `turn_x`, `turn_y` (else as the tabs, or under them with both), `turn_w` (44) |

Walls, in a square grid, are a list of sides (`"R:C:n"`, `e`, `s` or `w`) or pairs of cells (`{ "1:1", "1:2" }`),
or a picture in text rows: `2 * rows + 1` lines from a `+` corner, `-` on the even lines for a wall above or below
a cell, and `|` on the odd lines for a wall beside one. Holes are cells left out: a list (`"R:C"`) or `mask`, text
rows where `.` or a space is a hole. Hex grids are pointed at the top, rows 2, 4 and so on shifted half a cell right.
A grid draws its walls (`show_walls`, default true): each a line across the way between its two cells' middles, a
cell's side long (`wall_color`, default white; `wall_width`, 4), as the parts `PREFIX_wall:N`, which take no
clicks. A hex cell or a ring sector moved or resized by the layout keeps its outline: it is drawn, found by
`place_at` and clicked where the layout puts it.

A puzzle that declares no hand has one all the same (`hand`, size 1, at the pointer).

### Places and pieces as parts

- A place is drawn as a faint box (a hex, a ring sector or a circle for nodes and track places), its edge showing its
  states in the theme's roles: `selected` or `lit` `mark`, `correct` `success`, `wrong` `danger`. A look's `color` fills
  it, a look's `label` is written in it, and a graph's letters are its labels.
- A link is a line between its nodes, `mark` while `lit` or `selected`, with an arrowhead when the graph is
  `directed`.
- A piece is drawn in its place: alone, in the middle (as large as the place, less a margin, unless it has `w` and
  `h`); with others, side by side; in a stack, from the bottom up, as wide as its `size` makes it; in a tray, in
  rows. Its `color` (default brass) and `label` come from its values.
- A place's box comes from the layout, so `layout["cell:1:3"] = { x = , y = }` moves the place and the pieces in it.
  Hex and ring cells keep their shape where the structure puts them.
- Pages hide the places, links, sources and pieces of every page not shown.

A structure's `sources` hand out pieces: a piece taken from one keeps the source's id as its field `from_source`
(`found:KIND` for a kind found by `combine`): a piece sent back (`R.kit.send_back`) that has no place to return to is
taken away and given back to that source, whose count left grows by one.

Values: every place holds `index`, and grid cells `row` and `col` (a ring: ring and sector); a graph's node holds
its letter as `label`. A piece holds `pos` (the place it is in), and `kind`, `value`, `size`, `color`, `label`,
`angle` and `count` as given.

### Calls

All take the open puzzle first. The same calls are found on the puzzle for a maker's own Lua (`p.put(piece, place)`),
except `R.kit.step`, which is `p.walk` there.

| Call | Gives |
|---|---|
| `R.kit.structure(p, id)` | the structure (`id`, `kind`, `spec`, `prefix`, `places`, `links`) |
| `R.kit.place(p, id)` | a place's facts: `structure`, `kind`, `index`, `row`, `col`, `x`, `y`, `w`, `h`, `cx`, `cy`, `poly`, `accepts`, `capacity`, `zone`, `special`, `page` |
| `R.kit.places(p[, structure])` | the place ids in order |
| `R.kit.neighbors(p, id[, how])` | the places next to it: `"4"` (the default) across sides, `"8"` corners too, or `{ diagonal, walls (across walls too), free (only empty places), avoid }`. A graph: its linked nodes (a directed graph: forward only); a track, slots or stack: the next and the one before; a ring: both sides, and the sectors in and out that overlap |
| `R.kit.step(p, id, dir[, n, how])` | the place `n` steps on (nil past an edge or at a wall): `up`, `down`, `left`, `right`, `up_left`, `up_right`, `down_left`, `down_right`; hex `e`, `w`, `ne`, `nw`, `se`, `sw`; ring `cw`, `ccw`, `in`, `out`; `next`, `back` |
| `R.kit.open_between(p, a, b)` | whether a piece may go straight from a to b |
| `R.kit.links(p[, structure])` | a graph's links: `{ id, a, b, kind, length, directed }` |
| `R.kit.path(p, from, to[, how])` | the shortest way, both ends included (a graph: by length), or nil; with `free`, every place on the way but the last must be empty |
| `R.kit.place_at(p, x, y)` | the place under a point |
| `R.kit.nearest(p, x, y[, within, piece])` | the place nearest a point, within a distance, that takes the piece if one is named |
| `R.kit.contents(p, place)`, `R.kit.top(p, place)` | its pieces, bottom first; the top one |
| `R.kit.where(p, piece)`, `R.kit.home(p, piece)` | where a piece is; where it began |
| `R.kit.can_put(p, piece, place)` | true, or false and why: `no_place`, `not_accepted`, `full`, `rule` |
| `R.kit.can_take(p, piece)` | false for a piece under the top of a stack taken from the top |
| `R.kit.put(p, piece, place[, { force, quiet }])` | moves a piece (true, or false and why); its `pos` changes and `move` is raised with `{ from, to }` |
| `R.kit.remove(p, piece)` | takes a piece off the board (`move` with no `to`) |
| `R.kit.add_piece(p, piece[, place])` | a new piece; its id |
| `R.kit.hold(p, piece)`, `R.kit.held(p)` | a piece put in the hand (false and `not_top` or why); the piece held last |
| `R.kit.issue(p, source[, place])` | a source's copy, put in the place (else the hand); nil when the source is empty or the place will not take it |
| `R.kit.send_back(p, piece)` | to `return_to`, else where it began; a source's copy goes back into its source |
| `R.kit.page(p, pages)`, `R.kit.show_page(p, pages, name)` | the page shown; another shown (a click on its tab does the same) |
| `R.kit.values_by_place(p, structure[, name])` | in place order, the top piece's value named (its id without a name; `false` for an empty place) |
| `R.kit.zone_holds(p, place)` | whether the place holds its recipe exactly, and the share of the recipe there |

Only `move` (and `changed`, as values change) is raised by structures. Takes raise `pick`, `drop` and the rest.

A take that drags a piece sets its part state's `float = { x, y }`. The piece is then drawn there until it is put
somewhere.

### Resetting

As the puzzle resets, pieces go back where they began. Pieces made since (from sources, or by `add_piece`) are
taken away, sources are full again, the first page is shown, and trays scroll back. With `reset = { ... }` (B5),
the pieces go back only if the list names `parts`; with `hand` and no `parts`, only the held pieces go back.

### A new kind of structure

`R.kit.register("structure", name, { prefix, capacity, fill = "first", places = function(p, spec, st) ... end,
build = ..., tick = ..., reset = ..., schema = { ... } })`. Its `places` makes the places with
`R.kit.add_place(p, st, id, { x, y, w, h, ... })` and the ways between them with
`R.kit.add_link(p, a, b, { dir, back, length, kind }[, one_way])`. Its `build(p, spec)` gives the place parts; the
shared one draws every place as above. Every call above then works on its places.

### Tests

`krolmeister-engine/tests/neo-kit-structures`: `grid.txt` (square with walls and a hole, solved; a cell moved by the
layout; hex; ring; free), `graph.txt` (letters, ways by length, one way, solved), `slots.txt` (order, a refused
kind, a source, pages, a recipe, solved), `stacks.txt` (smaller on larger, only the top, a reset, solved) and
`track.txt` (a loop with a place that sends on), `moved_cells.txt` (a hex cell and a ring sector moved by the layout:
found and clicked where they are put). A diagonal link clicked along its line only: `neo-kit-effects` `cut.txt`
and `cut_wide.txt` (`link_reach = 300`).

## Interactions: takes (B3, `15_kit_takes.lua`)

A take is what the player does to a part. A part takes any number of them.

- On the part: `takes = { "press", { take = "rotate", steps = 8 } }` (a name alone takes the defaults). A `layout`
  entry may give a part its takes too, per part or per family (`layout["key:*"] = { takes = { "press" } }`).
- On the puzzle: `takes = { { take = "drag", parts = "piece:*", snap_to = "places" }, ... }`, where `parts` is a
  selector (B1) or a list of selectors.

Every take has these options beside its own:

| Option | What |
|---|---|
| `only_when` | a state the part must be in for the take to act (`normal`, `lit`, `selected`...; `any`, the default: always) |
| `when` | a condition (below) that must hold |
| `needs` | what must be held: `item:ID` (the inventory item in hand), `tool:KIND` or a part's id or kind (in the puzzle's hand) |

A **condition** is data: `{ flag = "x" }` (or `{ flag = "x", is = false }`), `{ var = "n", is = 3 }`,
`{ var = "n", min = 1, max = 4 }`, `{ item = "key" }` (carried), `{ solved = "id" }`, `{ part = "id", state = "lit" }`,
`{ part = "id", value = 3, name = "value" }` (`part = "self"`: the part acting), and `{ all = {...} }`,
`{ any = {...} }`, `{ none = {...} }` of them. A function of the puzzle is taken in its place. `R.kit.holds(p, cond,
from)` tells whether one holds.

A take's own drawing goes through the part model: a part taking a click has a click area; lines (links, routes) are
parts of the look kind `line`; a panned view is the look kind `pan_view`.

### The takes

| Take | What the player does | Options (defaults) | Values | Events |
|---|---|---|---|---|
| `press` | clicks the part | `press` (momentary, release_ms, sticky, latch), `release_ms`, `long_ms` (0: no long press), `durations` (false), `gap_ms` (0: none), `separator` (a space), `decode` (none; morse, table), `table`, `text_name` (text), `unknown` (?), `max_marks` (0: all), `keep` (0: all), `clear_on_wrong` (false) | with `durations`: `marks` (each press's mark, `.` short or `-` long), `press_ms` (the last press's length); with `decode`: `text_name` (the letters read) | `press` { down, ms, long, mark }; `long_press` { ms }; `release` (as it comes up); `code` { code, char, text } as a letter ends |
| `toggle` | clicks it on and off | `states` ({ false, true }: off, on), `name` (value), `show` (lit; selected, correct, pressed, none), `latch` (false: once on, stays) | `name`: the state's value | `toggle` { on, value } |
| `cycle` | clicks it through values | `values` (else the part's `allowed`), `name`, `step` (1), `wrap` (true), `areas` (whole; halves: top on, bottom back; halves_x: right on, left back; right_click: right click back), `target` (the part stepped: a button for a dial), `drag_to_turn` (false), `drag_step` (30 points) | `name` | `step` { from, to, by } |
| `rotate` | turns it | `steps` (4 to a turn), `free` (false: any angle), `snap` (true: to a step on letting go), `by` (click: left on, right back; right_click; drag: round its middle; knob: clicks and drags on `knob` turn it), `knob`, `turntable` (a part it turns with), `spin` (true: the picture turned) | `angle` (degrees clockwise) | `rotate` { from, to } |
| `drag` | moves it freely | `bounds` ({ x, y, w, h }; else the scene), `snap_to` (none; places: a structure's place; grid), `grid` ({ x, y, w, h }), `within` (60 points), `return` (stay; home; last), `carry_turn` (false: right click turns it while carried), `turn_steps` (4) | `x`, `y` (its top left off its home; none at home) | `move` { from, to, x, y } |
| `drop` | puts a held or dragged piece into it (it is a slot) | `accepts` (kinds, or a selector; none: any), `capacity` (1), `swap` (false: a full slot gives its piece back where the new one came from), `copy` (false: it keeps the piece's kind, the piece goes home), `consume` (false: the piece is used up) | `count`, `holds` (pieces' ids, or kinds for copies, joined by commas); the piece's `pos` | `drop` { piece, slot, kind } |
| `pick` | takes it into the puzzle's hand | `from` (self; source: a copy), `count` (copies a source gives; -1 endless), `one_at_a_time` (true) | a source's `count` (copies left) | `pick` { part, kind } |
| `slide` | moves it along a line | `axis` (xy; x, y, long: along its longer side, track, ring), `distance` (one; until_stopped; drag: as far as dragged), `step` (0: its own size), `bounds`, `blocks` (a selector: more parts that stop it), `pushes` (false), `wrap` (false), `click` (true: a click slides it; false: only a drag) | `x`, `y` in a plane; `pos` on a structure | `move` { from, to, dir } |
| `connect` | joins it to another with a line | `from`, `to` (selectors: "all"), `mode` (one_to_one; many), `line_color`, `line_width`, `cross` (true), `keep_on_wrong` (true) | `joined`: its partners, joined by commas | `connect` { from, to, removed } |
| `step_to` | clicks a place (or a piece on one) of any structure: a grid of any shape, a graph, a track | `piece` (piece:me: the piece moved, or those chosen from), `choose` (false: a click on one of them chooses it first), `reach` (linked: a place next to it, across a side or along a link; path: along free places; any), `steps` (0: any; path: most links), `diagonal` (false), `walls` (false: not through walls), `free` (true: only to an empty place) | the piece's `pos`; a chosen piece is `selected` | `move` { from, to } |
| `draw_path` | draws a route node to node along links | `id` ("path"), `nodes` (a selector: "node:*"), `links` (pairs; else the structures' links, else the nodes' `links`), `undo` (-1: any number of steps back), `retrace` (false), `start` (any), `line_color`, `line_width` | nodes on the route are `selected` | `path` { path, node, undo } |
| `type` | types into it (a field) | `name`, `length` (0: any), `mask` (any; digits, letters, alnum, or a character class such as `[0-9A-F]`), `case` (keep; upper, lower), `keyboard` (physical; onscreen), `keys` (the on-screen keys: A to Z), `per_row` (10), `key_size` (36), `enter` (key; auto: at the length) | `name`: the text | `type` { text, char }; on entering { text, done = true } |
| `hold` | holds it down to fill it | `name`, `rate` (50 a second), `min` (0), `max` (100), `release` (keep; drain), `drain` (50 a second) | `name` (whole numbers) | `hold` { value } as it is let go |
| `hover` | moves the pointer over or near it | `radius` (0: over the part), `show` (lit; selected, correct, none), `sound` (as the pointer comes in) | `near` (0 to 100), `inside` | `hover` { near, inside } coming in and going out |
| `key` | presses keyboard keys | `keys` (a key's name or code to what it does: press, next, prev, left, right, up, down, or an event's name), `repeat_ms` (0), `hold_ms` (0: a key held acts again every so long, the system's repeats then left out) | | `key` { key, does } |
| `pan` | drags a view of a picture larger than the part | `picture`, `size` ({ w, h }; else the picture's), `zoom_min`, `zoom_max` (1; the wheel zooms), `parallax` ({ { layer, factor } }: the puzzle's layers moved with the view) | `x`, `y` (the view's top left in the picture), `zoom` | `move` { x, y, zoom } |
| `aim` | holds to charge a throw, lets go to throw | `charge_ms` (1000), `curve` (linear; ease_in, ease_out, pingpong), `wobble` (0 points), `wobble_ms` (1000) | `power` (0 to 100), `aim_x`, `aim_y` | `aim` { power, x, y } |

`trace` is added by `44_kit_trace.lua` (G5).

Press lengths: with `durations`, a press held `long_ms` or more marks `-`, a shorter one `.`. With `gap_ms`, a pause
that long between letting go and the next press ends a letter: `separator` goes after its marks, and with `decode`
its character (by Morse code, or by the maker's `table` of marks to characters; `unknown` for marks that read as
none) is added to the value `text_name`. `max_marks` and `keep` keep only the last so many marks and letters (a key
read as the last letters sent); `clear_on_wrong` clears both on a wrong try. A `values` goal on `text` or `marks`
judges them.

How the takes meet:

- A drag that a take uses (a drag, a slide or turn by dragging, a link or route drawn by dragging, a pan, a hold, a
  throw) does not also count as a click on the part it ends over, and its release goes nowhere else: if it solved the
  puzzle, the scene under the pointer does not take it. The same holds for any puzzle that closes while the button is
  still held (a hold that fills, a catch while held): the release that follows goes nowhere.
- While a show that keeps the player's hands off plays (B6, `R.kit.input_blocked(p)`), no take acts. An effect may hold
  input off the same way: `R.kit.hold_input(p, fn)` (while `fn(p)` gives true, `input_blocked` does too; `chain_turn`
  uses it while a chain runs).
- A dragged piece is drawn above the others; pieces in slots are drawn above their slots.
- The piece in the hand follows the pointer and takes no clicks, so it goes where it is clicked; a right click puts
  it back. A click on a slot's piece, with another held, offers the held one to that slot.
- Where a piece belongs to a structure (B2), the takes move it through the structure (`put`, `hold`, `issue`,
  `step`, `can_put`): its places, capacities and rules decide.
- Keys are read as they are pressed; a held key acts again as the system repeats it, or, with `hold_ms`, every so
  long while it is held. The host reports the keys let go as well as pressed: the frame's input has `keys` (pressed),
  `keys_up` (let go), `held` (down now) and `repeats` (pressed again by the system's repeat). The runtime keeps
  `R.keys_held` (code to true); `R.key_held(code)`, `R.key_repeat(code)`, `R.key_code(name)` (a key's code from its
  name, code or character) and `R.key_fires(store, tag, code, clock, hold_ms, repeat_ms)` (whether a key acts this
  frame for one user of it) are shared by the key take, G1's key actors and P12's presets.
- A puzzle takes keys and clicks from its first frame: its takes' selectors are read from the parts being drawn
  before any has been drawn, and keys pressed or text typed while a puzzle has opened but not yet been drawn wait for
  the frame it is first drawn in.
- A state's look's `offset` (a pressed look drawn a little lower) adds to the part's own offset, so a part placed
  elsewhere (dragged, slid, placed by a structure) is moved from where it stands.

The maker's `p.wrong()` raises `wrong` as `R.kit.wrong` does (once), so a take's `keep_on_wrong = false` applies to
wrong tries the maker's own code gives.

### Calls for the kit's other files

| Call | What |
|---|---|
| `R.kit.take_click(p, id, opts, fn, button)` | in a take's `attach`: what a click (`button` "left" or "right") on part `id` does, `fn(p, part, down, button)`, after the gates of `opts` |
| `R.kit.take_down(p)`, `R.kit.take_up(p)` | the pointer's press on a part, `{ id, x, y, at, moved }`; once let go (that frame), `up` adds `x2`, `y2`, `ms` |
| `R.kit.take_parts(p, name)` | the parts that took a take last frame: `{ id, o }` (o: its options) |
| `R.kit.take_gate(p, id, opts)` | whether a take's gates let it act on a part now |
| `R.kit.take_common(schema)` | a take kind's schema with the options every take has (`take`, `parts`, `only_when`, `when`, `needs`; `R.kit.TAKE_COMMON`, in `12`) before its own |
| `R.kit.take_swallow(p)` | a gesture taken: the click it ends in does nothing more, and its release goes nowhere else |
| `R.kit.holds(p, cond, from)` | whether a condition holds |
| `R.kit.place_drawn(p, raw, x, y)` | in a hook's `dress`: a part drawn and clicked with its top left at x, y, whatever its layout says |
| `R.kit.toward(x, y, tx, ty, speed, ms, near)` | the step `dx, dy` toward a point at `speed` points a second over `ms` (0: all the way), none when nearer than `near`; shared by the `steer` take and G1's pointer actors |
| `R.kit.line_part(id, a, b, color, width)` | a raw part drawing a line between two parts' middles (`a`, `b` ids) or two points (`{ x, y }`) |
| `R.kit.slide(p, id, dir)` | slides a part with a `slide` take one way (left, right, up, down) |
| `R.kit.slide_fits(p, id, box)`, `R.kit.slide_to(p, id, x, y, w, h)` | whether a box `{ x, y, w, h }` is free for a sliding part (in its bounds, over no other sliding part or blocker); the part put there if so (`move` raised) |
| `R.kit.take_common(schema)`, `R.kit.take_swallow(p)` | a take kind's schema with the options every take has; a gesture taken, so that its click and release go nowhere else |
| `R.kit.links_drawn(p)`, `R.kit.path_drawn(p, name)` | the links joined (`{ a, b }`), and a route's nodes |

A maker's function also has `p.links_drawn()` and `p.path_drawn(name)`.

The tests are `krolmeister-engine/tests/neo-kit-takes`: a script for each take (`press.txt` to `aim.txt`; the route
is `draw_path.txt`) and `structures.txt` (takes over a grid, slots, a tray and a source); `step_to.txt` (along a
graph's links, a node not linked refused) and `step_to_choose.txt` (two pieces on a hex grid, chosen in turn, moved
along free ways at most two long); `press_morse.txt` (Morse read from press lengths, a wrong try clearing it) and
`press_table.txt` (the maker's table, no separator, the last two letters kept); `held.txt` (a key held stepping a
block every 200 ms by `hold_ms`, another once a press), `pressed.txt` (a dragged piece's pressed look offset from
where it was dragged), `zoom.txt` (the wheel zooming a pan's view up to its most and back, and not elsewhere).
`neo-kit-match/tests/fall_first_key.txt` checks a key pressed on a puzzle's first frame.

## Links and effects (B4, `16_kit_effects.lua`)

A `make` definition's `effects` is a list. Each effect is `{ kind = ..., on = ..., from = ..., ... }`:

- `kind` is an effect kind (below);
- `on` is the event it runs on, or a list of events (each kind has its default);
- `from` is a selector: the effect runs only on events raised on those parts (any part when none is given);
- the rest are the kind's own options.

An effect changes other parts: their values, their places, or whether they show lit. Its own changes never run it
again, so a chain of effects ends.

- **Board effects** (beam, flow, formula, the gears' `driven`) are worked out again after any event, before the next
  frame is drawn.
- **Gravity** settles on the frame after a change, so that parts changed together fall together.

In the options:

- `self` in a selector is the part the event came from (`"neighbors4"` alone: its neighbors).
- Directions are `up`, `down`, `left` and `right`. A `dir` value may also be N, E, S or W, or an angle in degrees
  clockwise from up. A push goes along any structure's own ways (below).

### Effects on a board

Gravity, push, beam and flow work on a structure's places:

- `grid` names the structure; without it, every grid's cells.
- A step from place to place is the structure's own, so an edge or a wall stops it.
- What a place holds is its own value, else the value of the piece on top in it. A mirror or a pipe may be a value
  of a cell, or a piece put there.
- All four work on square, hex and ring grids, along the board's own ways: up, right, down, left on a square grid;
  `e`, `w`, `ne`, `nw`, `se`, `sw` on a hex grid (pointed at the top); `in`, `out`, `cw`, `ccw` on a ring. A square
  word (or `n`, `e`, `s`, `w`, or an angle) is read on the board: on hexes `right` and `left` are `e` and `w`, and
  `down` and `up` go straight down or up the column (`se` and `sw`, `ne` and `nw`, in turn by the row); on a ring
  `up`, `right`, `down`, `left` are `out`, `cw`, `in`, `ccw`. Square boards behave as before.

### The kinds

| Kind | What happens | Options (defaults) |
|---|---|---|
| `toggle_targets` | each target's value flips between `off` and `on_value` (lights-out) | `on` (press), `targets` (`linked:self`), `self` (true: the part pressed too), `name` (value), `off` (0), `on_value` (1), `light` (true: a part whose value is `on_value` shows lit) |
| `step_targets` | each target's value steps by `by` times the event's own step | `on` (step), `targets` (`linked:self`), `self` (false), `by` (1; -1 turns partners the other way), `name` (value), `values` (a list in order) or `count` (0 to count-1) or `min` and `max`, `wrap` (true). With none of `values`, `count`, `min` and `max`: the part's own `allowed` and `wrap`. `by_from` (`{ part, name }`; `part = "self"` the event's part): the step is `by` times that part's value instead (pulls counted, then a wheel turned so many places), and `clear_from` (false) sets that value back to 0 after |
| `charge` | the cells `pattern` names gain `amount`; a cell past `max` fires: back to 0, and it charges on | `on` (press), `pattern` (`self`), `amount` (1), `max` (3, by level), `cascade`: `pattern` (its own pattern), `direction` (the next place the way its `dir` value points; `line`: every place that way) or `none`; `name` (count), `limit` (1000 firings a press) |
| `gears` | turning a gear turns the gears meshed with it | `on` (rotate), `gears` (`group:gear`), `drivers`, `turn` (90: degrees a turn when the event gives none), `tolerance` (4 points) |
| `gravity` | what lies in the places falls toward `dir` and keeps its order | `dir` (down, by level), `of` (`values`, or `pieces`), `when` (`after_move`: after a move, drop, press, step or rotate; `after_clear`: after a place is emptied; `on`: the events in `on`), `grid`, `name` (value), `empty`, `fixed` (values or piece kinds that stay and block), `refill` (a list: emptied places at the far end are filled from it by the kit's random numbers) |
| `push` | the mover goes one place the way of the event, pushing what is ahead | `on` (press), `of` (`values`: the place whose value is `piece`; `pieces`: the piece `piece` names), `piece` (`@`), `dir`, `chain` (1, by level: most things pushed at once), `walls` (`#`: values or piece kinds that never move), `grid`, `name` (value), `empty` |
| `beam` | beams leave the sources and cross the places, turned by mirrors | `sources` (`group:source`), `targets` (`group:target`), `dir` (right), `color` (white), `blockers` (`#`), `grid`, `name` (value: what is read for mirrors), `as` (beam), `light` (true), `turns` (mirrors of the maker's own: `{ value, WAY_IN = WAY_OUT }`) |
| `flow` | power or water spreads from the sources along open sides | `sources` (`group:source`), `targets`, `over` (`grid`, or `links`), `grid`, `kind_name` (kind), `as` (powered), `light` (true), `link_gate` (none: over links, a graph's link part `link:A:B` whose value of this name is false or 0 lets nothing through: a string cut) |
| `chain_turn` | a turn passed on: a part of `parts` whose `name` changes is turning for `turn_ms`; as it stops, each grid neighbor it is open toward (open sides as `flow` reads them) that is open back toward it (`mutual`; off: wherever it opens) turns one step on (`back`: one back), and so on until nothing turns; a part turning is not turned again until it stops; while a chain runs, the player's clicks do nothing (`wait_for_chain`) | `parts` (`cell:*`), `name` (`turn`: quarter turns 0 to 3, or `angle`), `kind_name` (kind), `turn_ms` (200), `mutual` (true), `back` (false), `count` (`chain`: the part holding the tally), `charges` (0: none), `wait_for_chain` (true; off: a turn clicked while a chain runs joins it). The tally's values: `spins` (every step since opening or a reset), `last` (the running or last chain's steps), `clicks` (the player's turns), `left` (charges left), `running`, and as a chain ends `ended` (its steps), `ended_total` (spins then), `spent` (true once the last charge's chain ends). Each chain's end raises `chain_done` ({ turns, total }) |
| `counter` | each event adds `step` to a value | `on` (press), `part` (`counter`: any id, a readout part or a name of the puzzle's own), `name` (value), `step` (1) |
| `formula` | a part's value is worked out from others | `op` (`sum`, `count`, `min`, `max`, `product`, `weight`), `of` (`all`), `left` and `right` (weight), `name` (value: the value read), `equals` (count), `to` (`readout`), `as` (value) |
| `move_to` | parts go to a place | `on` (press), `parts` (none: the event's part), `to`, `name` (pos) |
| `set_value` | a value set on parts, or on the one part another part's value names | `on` (press), `to` (`self`: a selector), `at` (`{ part, name, prefix, suffix }`: in place of `to`), `name` (value), `value`, `copy` (`{ part, name }`), `add`, `add_change` (`{ part, name, scale }`), `split` (`{ at, below, above }`), `op` (`set`, `max`, `min`), `min`, `max`, `wrap` (false), `only_if` (a condition) |

#### What each kind does in detail

- **`step_targets`:** an event's step is its `by` (a `cycle` take's step), else 1.
- **`charge`:** the cells fire one after another, so a cascade can run round the board.
- **`gears`:**
  - Two gears mesh when the distance between their middles is the sum of their radii, within `tolerance`.
  - A gear's middle is that of the place or part its `pos` value names (a peg), else its own.
  - Its radius is its `radius` value, else half its width. Its teeth are its `teeth` value, else its radius.
  - A meshed gear turns the other way, by the ratio of the teeth.
  - A loop of gears that disagrees jams: nothing turns, and a gear the player turned goes back.
  - Each gear holds these values:
    - `angle`;
    - `driven`: meshed through any chain with a gear that `drivers` names, and not jammed;
    - `dir`: 1 or -1, the way it turns with the driver (0 when not driven);
    - `jammed`.
- **`gravity`:** an edge, a wall, or a `fixed` value stops a fall. `dir` takes any of the board's ways above (hex:
  `down` keeps each column; `se` or `sw` fall along the slant; ring: `in` falls toward the middle).
- **`push`:**
  - The way is the event's `dir`, else the `dir` value of the part pressed, else the effect's `dir`.
  - A way is one of the structure's own (`up`, `down`, `left`, `right` on a square grid; `e`, `w`, `ne`, `nw`, `se`,
    `sw` on a hex grid; `cw`, `ccw`, `in`, `out` on a ring; `next`, `back` on a track), else up, down, left or right
    from a word or an angle, else a place linked to the mover's. On a graph, the line goes on from each place along
    the link that turns least (less than 45 degrees).
  - A piece whose `locked` value is `true` never moves.
  - Up to `chain` things ahead are pushed along, if an empty place takes the last of them.
  - A `walls` value, an edge or a wall stops the whole move.
  - Each value moved raises `move` (`{ from, to, value, dir }`). A piece moved raises it through the structure.
- **`beam`:**
  - A source's way is its `dir` value (any of the board's ways); its color is its `color` value. The beam goes on
    straight along that way.
  - In each place, the beam reads what the place holds:
    - a mirror turns the beam;
    - `split` and a mirror's name (`split/`) turns a copy and lets the beam go on;
    - `filter:C` turns the beam's color to C;
    - a value in `blockers` stops it;
    - on a square grid an `angle` value of 45 or 225 is `/`, and 135 or 315 is `\`; on a hex grid 60 or 240 is `/`,
      and 120 or 300 is `\`.
  - The stock mirrors are lines: `/` from lower left to upper right, `\` from upper left to lower right. A beam is
    turned as a mirror along that line would turn it, and a beam along the mirror's line goes on.
    - Square grid: `/` turns up to right, right to up, down to left, left to down; `\` turns up to left, left to up,
      down to right, right to down.
    - Hex grid: `/` lies along `ne`-`sw` and turns `e` to `nw`, `nw` to `e`, `w` to `se`, `se` to `w`; `\` lies
      along `nw`-`se` and turns `e` to `sw`, `sw` to `e`, `w` to `ne`, `ne` to `w`; `|` stands upright and turns `e`
      to `w`, `ne` to `nw`, `se` to `sw` and back; `-` lies level and turns `ne` to `se`, `nw` to `sw` and back,
      letting `e` and `w` on.
    - Ring: as on a square grid, with `out`, `cw`, `in`, `ccw` for up, right, down, left.
  - `turns` declares mirrors of the maker's own, or new turns for the stock ones: each `{ value = V, WAY_IN =
    WAY_OUT, ... }` names, for a beam going a way into a place holding V, the way it goes on (a way not named goes on
    straight). This is the general form; the stock tables above are its defaults.
  - Every place passed holds `as`: its colors, sorted and joined by `+` (`false` where no beam passes).
  - Every place passed shows lit.
  - Each target holds `hit`: whether a beam reaches it in its own `color` value (any color, when it has none).
- **`flow`:**
  - A place's open sides come from what it holds. A `mask` value gives them as the letters of `NESW` (on a ring N, E,
    S, W are `out`, `cw`, `in`, `ccw`), or as the board's way names in a list or a text (`"up right"`,
    `"e ne sw"`); on a hex grid a mask is always way names.
  - Else its pipe kind (its `kind_name` value) gives them, unturned (hex in brackets):
    - `straight`: N and S (`e`, `w`);
    - `corner`: N and E (`e`, `se`);
    - `bend`: hex only (`e`, `sw`);
    - `tee`: N, E and S (`e`, `w`, `se`);
    - `wye`: hex only (`e`, `sw`, `nw`);
    - `cross`: every way;
    - `end`: N (`e`);
    - anything else is closed.
  - The pipe is turned by its `turn` value (steps clockwise: quarter turns on a square grid or a ring, sixths on a
    hex grid), else its `angle` value. A mask is never turned.
  - Two places join where each is open toward the other (the way back read from the neighbor's own ways) and no wall
    stands between them.
  - With `over = "links"`, parts join along the structure's links and their own `links`. They pass only through a
    part whose `open` value is neither `false` nor 0.
  - Every part reached from a source holds `as` (`true`, else `false`) and shows lit. So does each target.
- **`formula`:**
  - `count` counts the values equal to `equals`. With no `equals`, it counts every value that is not `false`, 0 or
    missing.
  - `weight` is the sum over `left` less the sum over `right`: a balance's tilt.
  - The part `to` is never read itself.
  - A readout shows the result with `show = "value"` (B1).
- **`move_to`:** a piece is put in the place `to` names, as the structure allows. Any other part takes the place as
  its value `name`.
- **`set_value`:**
  - The part set is named by another part's value with `at`: its id is `prefix`, then the value `name` (default
    `value`) of `part` (`self`: the part the event came from), then `suffix`. So a cut lands where a carriage stands
    (`at = { part = "carriage", prefix = "depth:" }`), or a mark on the cell a counter names (`prefix = "cell:1:"`).
  - The new value is `value`, else the value `copy` names, else the old value moved by `add` (from 0).
  - `op = "max"` or `"min"` keeps the higher or the lower of the old and the new, so a cut only goes deeper.
  - `min` and `max` bound a number; with `wrap`, a number past them comes round from the other end (a ring of
    eight places, `min = 0`, `max = 7`). `only_if` is a condition as a take's `when` (`{ part = "motor", value = "on" }`):
    while it does not hold, nothing is set.
  - `add_change = { part, name, scale }` moves the value by how much that part's value (`self`: the part the event
    came from) changed since the effect last heard it, times `scale` (1): a bar slid three places turns a ring three
    places. A reset starts the count again from the part's value then. With `split = { at, below, above }`, the parts
    set are those `below` names (a selector) while that part's value is under `at`, else those `above` names, in
    place of `to`: a bar left of the middle turns the left ring, from the middle on the right one.

A part that an effect lights shows `lit` until the effect no longer lights it. The effect sets and clears only its
own lights.

### Calls

| Call | What |
|---|---|
| `R.kit.push(p, spec, place, way)` | the thing in `place` pushed one step along a way (`spec` as a `push` effect's options); returns whether it moved |
| `R.kit.way(p, place, v)` | the way `v` names out of a place (a way of the structure's own, a word or angle, a linked place); nil when none |
| `R.kit.trace_beam(p, spec, from, dir, color)` | the beams that leave a place by `beam`'s mirror rules (`spec.name`, `spec.blockers`): a list of `{ color, places, colors }` in the order traced, the places in the order passed (`colors`: the beam's color reaching each). The first is the beam itself, straight through splitters; each split's copy follows as its own |
| `R.kit.move_to(p, id, place, name)` | as `move_to`, for runners and outcomes; raises `move`; returns whether it moved |

### Tests

`krolmeister-engine/tests/neo-kit-effects`, one board per kind and a second form of most that changes the board.

- `lights`, `lights_solve`: lights-out with four neighbors and with eight, and the 3 by 3 board solved by play.
- `dials`: partners turned the other way, and by a list of faces of the effect's own.
- `gears`: a chain at two ratios, a gear moved onto a peg, and a jam.
- `gravity`, `pieces`: values falling down and to the left with a refill, and pieces falling and pushed.
- `charge`: by direction and by pattern.
- `beam`: a turned mirror, and a red filter before a red target.
- `hex_beam`, `hex_beam_wrong`: a beam along a hex row turned down the slant by `\` (`/` sends it off the board,
  `|` back along the row: not hit), and a mirror of the maker's own (`turns`) from a source that says `right`.
- `hex_flow`: a straight pipe on hexes turned by sixths until it joins; on a ring, masks of the ring's ways and a
  letter.
- `hex_gravity`: values falling down hex columns and along `sw`, and inward on a ring with a fixed value.
- `flow`: a pipe turned, and a valve on links; `strings.txt`: strings (a graph's links) cut by presses (`set_value`
  on the link), flow shut by them (`link_gate`).
- `step_targets` by a part's value: `spigots.txt` (pulls counted, a release turning letter wheels by the count, one
  backward).
- `counter`, `counts`: presses counted; a sum, a balance and a count.
- `push`: a push with a wall, and moves counted.
- `lathe`, `lathe_wrong`, `lathe_grid`: `set_value` cutting where a carriage stands, as deep as a lever, only while
  the motor runs and never back (and no cut with the motor off, a shallower cut changing nothing); on a grid's cells
  named by the carriage, each cut one deeper up to a bound.
- `lock`, `lock_wrong`, `lock_both`: `set_value` with `add_change`: a bar's moves turning the left or the right ring
  by `split` round its middle, rings wrapping round; the middle counting as the right ring's; both rings at twice the
  move, bounded.
- `cut`, `cut_wide`: a diagonal link clicked along its line, and with a wide `link_reach`.
- `chain_turn` is tested through `connect`'s `chain` in `neo-kit-networks` (`chain*.txt`).

## Rules: goals, answers, losing, progress (B5, `17_kit_rules.lua`)

A kit puzzle is solved, answered, lost and shown along by data. Its rule keys:

| Key | What |
|---|---|
| `goals` | a list of predicates that must all hold (`join = "any"` in the list: one is enough); solves the puzzle |
| `answers` | more answers, each `{ id, goals, join, outcome, again }` |
| `check` | when goals are judged (below); default `"every_change"` |
| `lose` | `{ tries, moves, errors, time_ms, when, moves_on, outcome }` |
| `progress` | `{ show, of, on }` |
| `reset` | what a reset clears: a list of `"parts"`, `"values"`, `"hand"`, `"counters"` (all four when not given) |
| `wrong_on` | events that count as a wrong try: `"EVENT"`, `"EVENT:PART"` (PART a selector), `{ event, part }`, or a list |
| `try = false` | no Try part of the rules' own (with `check = "try"`, for a maker who draws a Try part elsewhere) |

### Predicates

A predicate is `{ kind = NAME, ... }`. A selector (B1) may stand wherever parts are named.

| Kind | Holds when | Keys |
|---|---|---|
| `all`, `any`, `not` | all, any or none of `of` hold | `of` (a predicate or a list) |
| `states` | parts are in states | `parts = { [ID] = STATE }` (a state, `"normal"`, `"not:STATE"` or a list); or `select` with `state` (default `lit`); or `grid` (text rows over the cells, `chars` mapping a character to a state, default `#` lit and `.` normal; `?` any) with `prefix` |
| `values` | parts hold values | `parts = { [ID] = V }`, or `select` with `value`; `name` (default `value`), `tolerance`, `wrap` (a period: 360, or a dial's faces) |
| `equal` | the values of parts, in order, equal a list | `parts` (ids or a selector), `list`, `name`, `tolerance`, `wrap` |
| `sequence` | the events so far match a list | `list`, `event` (default `press`), `match` (`id`, `label`, `value` of the part, or `data`: the event's `value` or `text`), `among` (parts counted; default the families of the list's ids), `mode`, `on_wrong`, `tolerance` (wrong steps let pass), `clear_on_wrong` (default true) |
| `placed` | parts are at home | `homes = { [ID] = place }` (else each part's value `home`), `select`, `turn` (the angle too: `angles`, else the value `home_angle`, else 0; `tolerance`); or `zones = { [ZONE] = { [KIND] = count } }`; or `zones = true` (every place of the structures that has a `zone` recipe holds it exactly; `structure` narrows) |
| `path` | the route drawn meets rules | the route: the draw_path take's (`name`, default `path`), or the value `route` of `part`, or the parts of `event` events; `every_link_once`, `every_node_once`, `length` (n, or `{ min, max }`), `by` (`steps`, the default: the length is the steps taken; `length`: the links' own lengths added up along the route, a step off the links counting 1), `no_crossing`, `spells` (each node's label, else its letter), `from`, `to`; each step along a link when there are links (`links`, each `{ a, b, length }`, else the structures', whose links keep their `length`) |
| `connected` | sources reach every target | `sources`, `targets`; `via = "lit"` (default: every target lit, as flow and beams light what they reach) or `"links"` (through the links the connect take drew and `links`) |
| `counts` | each group has its count | `of` (`{ state }`, `{ value, name }`, `{ kind }`, `{ filled }`; default `{ state = "lit" }`); `rows`, `cols` (lists of counts over the grid), `groups = { { select, count } }`, `prefix` |
| `sums` | each group's values add to its total | `rows`, `cols` (lists of totals), `groups = { { select, total } }`, `name`, `prefix` |
| `distinct` | no value repeats in a group | `rows`, `cols`, `boxes = { height, width }`, `diagonals`, `groups`; `name`; `filled` (default true: blanks fail; blanks are nil, 0 and "") |
| `adjacent` | each pair of neighbors meets a rule | `rule` (`differ`, `match`, `next`: numbers one apart), `pairs` (`grid4`, `grid8`, `links`, or a list of id pairs), `edges` (match the facing sides of each part's `edges` list: top, right, bottom, left), `filled`, `name`, `prefix` |
| `no_crossing` | no two links cross, drawn between their parts' middles | `links` (pairs of ids), else the structures' |
| `facing` | each pair's parts point at each other: a part's angle is within `tolerance` of the way from its middle to the other's (as the layout places them) | `pairs` (a list of `{ A, B }`; none or `"links"`: the graph's links, or `links`), `name` (`angle`), `zero` (`up` or `right`: where 0 points; angles grow clockwise), `tolerance` (1 degree; by level), `both` (true; false: only the first of each pair) |
| `contains` | the grid holds each pattern | `patterns` (each a list of text rows; `?` or `.` any), `chars` (a character to a test as `counts`' `of`; else a character matches a value written the same), `rotations`, `read` (`self`; `contents`: the piece lying in each cell), `name`, `prefix` |
| `var` | a variable or flag meets a test | `var` or `flag`; `equals`, `at_least`, `at_most`, or none (set and not false) |

The grid kinds read the cells `PREFIX:R:C` (default `cell`). With `read = "contents"` they read the piece on top of each
cell instead of the cell.

**Sequence modes.** `strict`: the next step must fit. `rolling`: the last steps must match, nothing is ever wrong.
`any_order`: each step must be one still wanted. A step that fits no sequence is wrong for the first one it missed:
`on_wrong` is `restart` (said wrong, begun again; the default), `flash` (no words, the parts flash, begun again), `fail`
(said wrong, the puzzle left), `reset` (the puzzle reset) or `keep` (an error counted, nothing more). A step that fits
another sequence of the puzzle begins the others again quietly. With `check = "try"` or `"full"` steps are only kept,
and judged then.

### Answers and outcomes

The answers are judged in order: `goals` first, then `answers` (the first of those solves when there are no
`goals`). The first that holds and was not found before (`again = true`: found each time) has its outcome run, and
an answer other than `goals` sets the flag `answer.PUZZLE.ANSWER`. An answer's outcome defaults to `solve` for the
first and `none` for the rest.

An outcome is `"solve"`, `"none"`, `"wrong"`, `"leave"`, `"reset"`, `"lose"` (the puzzle lost), `"game_over"` (the
game lost), `"flag:NAME"` or a handler's name; or a table of `solve`, `leave`, `reset`, `lose` (true), `flag`,
`flags = { NAME = value }`, `var = { NAME = value }`, `add = { NAME = n }`, `say` (a line, or `{ who, text }`),
`sound`, `parts` (`keep`, `release`, `lock`, `light`, `flash`) and `run` (a handler's name).

### When goals are judged

| `check` | Judged |
|---|---|
| `"every_change"` (or `"auto"`) | as every event ends, and each frame; never a wrong try |
| `"try"` | when the Try part is pressed; none holding is a wrong try. The rules add the part `try` (a button at the bottom; the puzzle's `try_label`) |
| `"full"` | when every predicate of the first answer has enough to be judged (a sequence's length reached, every part placed or holding a value); none holding is a wrong try |
| `"on:EVENT"`, `"on:EVENT:PART"` | when that event happens (on that part); none holding is a wrong try |

A wrong try clears the sequences (unless `clear_on_wrong = false`) when goals are judged on Try, full or an event.

### Losing

`lose` counts since the puzzle opened or was last lost: `tries` (wrong tries), `moves` (events of `moves_on`, one per
player action; default press, toggle, step, drop, pick, move, rotate, connect, type), `errors` (wrong steps of a
sequence and `wrong_on` events), `time_ms` (the puzzle's time; dropped with the player's `no_timers`) and `when` (a
predicate). As one is reached, the puzzle is lost (the contract's ends: the flag `lost.PUZZLE`, a second chance may
take it over); then the `outcome` runs, by default `"reset"`. Loss is judged each frame, after a wrong try's words.

### Progress

`progress = { show, of, on }`: `of` is `goals` (how many of the first answer's predicates hold) or a predicate kind
of the first answer (`placed`, `sequence`, `adjacent`...: its share, or its count where it has one). `show`:

- `"count"` and `"meter"`: the part `on` gets the values `count`, `total` and `share` (0 to 1). Without `on`, the rules
  add the part `progress` (top left), drawn as "count / total" or as a bar;
- `"lights"`: the first `count` of the parts `on` names (a selector) are lit. Without `on`, the rules add `light:1`
  to `light:N` (lit with their `lit` look).

### For other packages

A goal kind: `R.kit.register("goal", NAME, { schema, check(p, spec) -> holds, share, bind(p, spec, st),
reset(p, spec, st), ready(p, spec, st), count(p, spec) -> n, total })`. Only `check` is needed. `bind` subscribes to
events as the puzzle opens. `ready` says when there is enough to judge (for `full`). `st` is the predicate's own
state, `R.kit.goal_state(p, spec)`.

| Call | What |
|---|---|
| `R.kit.goal_holds(p, goals)` | whether a goals value holds, and its share |
| `R.kit.check(p)` | the goals judged now, as a Try: the answer found, else a wrong try |
| `R.kit.run_outcome(p, outcome)` | an outcome run |
| `R.kit.rule_counts(p)` | `{ tries, moves, errors, time_ms }` |
| `R.kit.error(p)` | an error counted |
| `R.kit.resets(p, what)` | whether the puzzle's reset clears `what` |
| `R.kit.rules_schema` | the forms of the rule keys, outcomes and answers, for the editor (also in `--kit-schema` as `rules`) |

The tests are `krolmeister-engine/tests/neo-kit-rules`: states on Try (`lamps.txt`, and `lamps_moved.txt` with
parts moved by a layout), values with a second answer and lights (`dials_extra.txt`), losing by tries
(`fuse_lose.txt`), by time (`timed_lose.txt`), by errors (`keys_lose.txt`) and by moves (`combo.txt`, a rolling
sequence), sequences strict and in any order (`keys.txt`, `keys_any.txt`), a sequence judged when full by labels
(`code.txt`), distinct and sums over a grid with a count (`latin.txt`, `latin_moved.txt`), counts, a pattern, a
judging event and `wrong_on` (`bits.txt`), neighbors and a meter, and a variable's answer (`checker.txt`), placed
with a count (`swap.txt`), a path that spells (`route.txt`), connected (`wires.txt`), no crossing
(`untangle.txt`), and a path through every node judged by its length along the links (`rope.txt`; too short,
`rope_wrong.txt`; the goal's own links, a range and a node moved, `rope_moved.txt`), and beacons turned to point
at each other in linked pairs (`facing.txt`; one moved by the layout, so the pair must face down and up,
`facing_moved.txt`).

## Runners (B6, `18_kit_runners.lua`)

Runners act over the puzzle's time on their own. A `make` definition lists them in `runners`:
`{ kind = "show"|"clock"|"schedule"|"spawner"|"mover", id = ..., <options> }`. A runner's time is the puzzle's, so
it stands still while a caption shows.

### Options every runner takes

| Option | Default | What it does |
|---|---|---|
| `id` | `runner<N>` | its name: the parts it makes and the steps that start or stop it use it |
| `start` | `"open"` | `"open"` (as the puzzle opens), `"event"` (on `start_on`) or `"never"` (only by a step's `start`) |
| `start_on` | | `{ event, part }` or a list of them: starts it again from the beginning when that event happens (on that part, if one is named) |
| `stop_on` | | the same: stops it |
| `after_ms` | 0 | waits so long after starting |
| `then` | | steps run as it finishes |
| `keep_on_reset` | false | a reset leaves it as it is (otherwise it begins again as it began) |

Runners raise `started` and `finished` (data `{ runner }`), and the kinds below raise `spawned`, `removed`,
`arrived`, `caught`, `timeout`, `flipped` and `move`.

### Steps

Steps are what runners do, as data. A step is a table with any of these, done in this order:

| Key | What happens |
|---|---|
| `light = SEL` (`for_ms`, default 500; `false`: until put out), `unlight = SEL` | parts lit, put out |
| `press = SEL` (`for_ms`, default 300) | parts shown pressed; their actions do not run |
| `act = SEL` | the parts' actions run as if the player clicked them |
| `show = SEL`, `hide = SEL` | parts shown or hidden |
| `move = SEL, to = {x, y} or ID, ms` | parts glide there (top left at x, y; or centered on the part ID); `arrived` as they get there |
| `set = { NAME = VALUE }`, `add = { NAME = N }` | the values of the parts that `part` names |
| `emit = EVENT, part = SEL, data` | an event raised, once for each part named (or once) |
| `sound`, `say` | a sound played, a line said |
| `flag`, `unflag`, `var = { NAME = VALUE }` | flags and variables |
| `start`, `stop`, `pause`, `resume` = RUNNER | another runner |
| `flip = RUNNER` | a clock turned over (below) |
| `solve = true`, `wrong = true or TEXT`, `lose = true` | the puzzle's ends |

SEL is a part id, a list, or a selector (part values). In steps run for one part (a spawned target, a mover
arriving), `"$part"` stands for its id, and a step that sets, adds or raises with no `part` names it.
`R.kit.run_steps(p, steps)` and `R.kit.run_step(p, step)` run steps for presets; `R.kit.runner_start`,
`runner_stop`, `runner_running`, `runner_finish` and `runner_flip` (each `(p, id)`) work a runner by its id.

### `show`: a demonstration

| Option | Default | |
|---|---|---|
| `steps` | | in turn: a part id (shown for `lit_ms`) or a step with its own `wait_ms` |
| `step_ms` | 700 | the time from one step to the next (per level) |
| `lit_ms` | 70% of `step_ms` | how long each part is shown |
| `look` | `"lit"` | `"lit"` or `"pressed"` |
| `block` | true | while it plays, no part takes clicks (`R.kit.input_blocked(p)` tells takes so) |
| `times` | 1 | plays through so many times |
| `play` | | the steps read from the board as it starts, so it plays back what the player has set (below) |

A Show part is a part with a press take and `start_on = { event = "press", part = ID }`; the show again after a
wrong try is `start_on = { event = "wrong" }`.

**Played back from the board** (`play`, a music box): as the show starts, its steps are read from the parts.

- `parts` (a selector) in turn. Those that meet `when` (a condition with `part = "self"`; default
  `{ part = "self", state = "lit" }`) are lit and sounded; a step with none of them is a rest.
- `by`: `"order"` (a part a step), `"col"` or `"row"` (the parts of a grid's column, or row, together: ids ending in
  `R:C`; every column from the first to the last is a step).
- A part's sound is `sounds[ID]`, else `sounds[N]` (N its row with `by = "col"`, its column with `by = "row"`, its
  place in turn with `"order"`), else its own value `sound`.
- Or `list = { part, name }`: the part ids that part's value lists (a list, or a text with commas; ids joined by `+`
  sound together), a step each.

### `clock`: the puzzle's own time

| Option | Default | |
|---|---|---|
| `ms` | 30000 | its length (per level); 0 with `dir = "up"`: no end |
| `dir` | `"down"` | `"down"` or `"up"` |
| `display` | `"bar"` | `"bar"`, `"number"` or `"none"`: the part `clock:ID` (a bar at the bottom, a number at the top left; the layout moves and restyles it) |
| `on_end` | `"lose"` | `"lose"`, `"wrong"` (`end_text` said), `"solve"` or `"none"`; `timeout` is raised first |
| `restart` | false | begins again as it ends |
| `timed` | true | with the player's `no_timers` option it neither runs nor shows |

| `flip_on` | | `{ event, part }` or a list: the clock is turned over (an hourglass) |

The part's value is the whole seconds shown: those left (rounded up), or those gone (rounded down).

**Turned over** (`flip_on`, a step's `flip`, or `R.kit.runner_flip`): the time it has run becomes the time it has
left, and it runs on, so a glass turned midway runs out after as long again as it had run. A clock that has run out
(or never started) begins again from the start. `flipped` is raised. A clock needs an `ms` to turn over.

### `schedule`: steps at set times

`events`: each a step with `at_ms` from the start, and optionally `every_ms` and `times` (it comes again so often,
so many times; with no `times`, for as long as the schedule runs). `loop_ms` begins the whole schedule again so
often. It finishes when nothing more is to come.

### `draw`: parts drawn by chance

From the parts `from` names (a selector or a list of ids), one is drawn every `every_ms` (1000; the first at
`first_ms`, default `every_ms`) by the kit's random numbers, until `count` are drawn (none: all of them). With `again`
false (the default) no part is drawn twice. A part drawn has its value `mark` (`drawn`) set to its place in the draw
(1, 2...), raises `drawn` (`{ n }`) and runs `on_draw` (steps; `"$part"` its id). `show` names a part whose value
becomes the label (else the id) of the part last drawn. It finishes when the count is drawn or nothing is left: a
lottery's numbers, a raffle, cards turned up in turn.

### `spawner`: parts that come and go

| Option | Default | |
|---|---|---|
| `part` | `{ w = 60, h = 60, color = "yellow" }` | the part each one is (any part fields: looks, label, kind, groups) |
| `places` | | points `{x, y}` (their top left) or part ids (centered over them) |
| `order` | `"random"` | `"random"` or `"cycle"` |
| `every_ms`, `jitter_ms`, `first_ms` | 1000, 0, `every_ms` | timing (per level) |
| `chance` | 1 | the chance one comes at each time |
| `max_alive`, `one_per_place` | none, true | how many at once; one at a place |
| `total` | | it finishes once so many have come and gone |
| `life_ms`, `on_expire` | | each goes after so long, and its steps run |
| `velocity` | | `{x, y}` points a second; it goes once out of the puzzle |
| `on_click`, `on_click_steps` | `"remove"` | `"remove"`, `"keep"` or `"none"` (no clicks); steps run for the part clicked |

A part made is `ID:N` (N from 1), its value `kind` its part's kind; the layout styles them all as `ID:*`. Each
raises `spawned` as it comes, `press` as it is clicked, and `removed` (`{ why = "clicked"|"expired"|"left" }`).

### `mover`: parts moved by a rule

`parts` (a selector) move in a `space`: `"points"` (freely, at `speed` points a second) or `"steps"` (place to
neighboring place every `step_ms`; a part's place is its value `pos`, a structure's place such as `cell:R:C` or
`node:N`, and it stands centered there; `glide` slides it between places). A structure's walls are kept, and a
structure's piece moves by `R.kit.put`. Without structures, a part's own `links`, or a drawn `cell:R:C`'s
neighbors, are its neighbors.

| Rule | |
|---|---|
| `straight` | on in `dir` (`up`, `down`, `left`, `right`; in points `heading = {x, y}`); at a wall `at_wall`: `"bounce"` (points), `"reverse"`, `"right"`, `"left"`, `"stop"`, `"random"`, `"wrap"` (points). In points a wall is the edge of `bounds` (`{x, y, w, h}`, default the puzzle) |
| `route` | through `route` (points or places) in turn; `loop` `"loop"`, `"pingpong"` or `"once"`; `wait_ms` at each |
| `shortest` | the shortest way to `to` (points: straight there) |
| `wander` | steps: a neighbor by chance, not back unless nothing else; points: a new heading every `turn_ms` |
| `chase` | toward `target` (a part, or `"pointer"`); reaching it (points: within `catch`, default 8) raises `caught` and runs `on_catch` |
| `flee` | away from `target` |
| `script` | along `path` (`{x, y, ms}`: where it is at that time), `loop` |

`from` (a start place) or `from_point` (`{x, y}`); `blocked` (places not entered); `solid` (movers do not share a
place). Reaching `to` or a route's end raises `arrived` and runs `on_arrive`. The mover finishes when every part
has arrived or stopped. A moved part's values `x` and `y` say where it is; a layout's `x` and `y` for it move its
start. A reset puts every moved part back where it began.

### Tests

`krolmeister-engine/tests/neo-kit-runners`: `show.txt`, `show_wrong.txt`, `show_moved.txt`, `clock.txt`,
`schedule.txt`, `spawner.txt`, `spawner_lose.txt`, `spawner_moved.txt`, `movers.txt`; an hourglass turned over midway
and rung as it runs out (`glass.txt`), rung at the wrong time and turned over once run out (`glass_wrong.txt`), and
counting up, turned by a schedule's step (`glass2.txt`); a music box whose pins are played back column by column and
judged as the tune ends (`drum.txt`, a wrong pin `drum_wrong.txt`), and bells pressed down played back row by row
with sounds from their own values (`drum2.txt`); a lottery drawn against the picks by the `draw` runner at the game's
seed, two picked numbers drawn winning (`draw.txt`) and none drawn losing as the draw ends (`draw_lose.txt`).

## Services (B7, `19_kit_services.lua`)

Services are kinds of the `service` registry, named in a puzzle's `services = { name = spec, ... }`. A preset's
services and the maker's own are both read (the maker's over the preset's, key by key), so every preset takes the
services without options of its own. Three may also be given at the top of any kit puzzle: `repeatable` (the
`replay` service), `second_chance` (also inside `lose`) and `reward`. `true` stands for a spec of defaults. Each spec
takes its schema's defaults and is checked against it; what does not fit is logged.

A service entry may also have `parts(p, spec, out)`: the raw parts it adds each frame (the second chance's question,
the arcade's entries). Their ids are below, so `layout` changes them as any part.

### Boards by level

A puzzle's `levels = { level_id = { key = value, ... } }` replaces whole keys as the puzzle opens: a preset's
options, a grid, `parts`, `spots`, `goals`, `answers`, `lose`, `services`. So each level may hold a board of its own
(a 3x3 slider on one level, a 4x4 on another; a second chance on the easy level only). `layout` is joined part by
part instead. The player's `easier_puzzles` option then applies `easier` the same way.

### The second chance

`second_chance = { chances, ask, text }`:

| Option | Default | |
|---|---|---|
| `chances` | 0 | how many times it is offered (0: every time) |
| `ask` | true | the player is asked; with false it is taken at once |
| `text` | "Try again from where this puzzle began?" | the question |

As the puzzle opens, the game's state and the puzzle's are kept. When it is lost, the question shows (parts
`second_chance:panel`, `second_chance:yes`, `second_chance:no`), and every other part but Leave stops taking clicks.

- **Try again:** the game and the puzzle are put back as they were when it opened, `lost.<id>` with them. The wrong
  tries, the hints given and `neo.keep` are carried over, so Skip (`skip_after`) and stepped hints go on where they
  were.
- **Give up:** the loss goes ahead: the `lose` outcome runs (the puzzle resets when there is none).

A puzzle's maker hands gain `p.lose()`, which loses it (as `R.kit.lose`).

### Replay and scores

`repeatable = { score, best, keep, record, say, format, title }` (the `replay` service):

| Option | Default | |
|---|---|---|
| `score` | `"time"` | `"time"` (the puzzle's time in ms), `"mistakes"`, `"var:NAME"`, `"value:PART"` or `"value:PART:NAME"` |
| `best` | low for time and mistakes, else high | `"high"` or `"low"` |
| `keep` | 5 | how many scores the table keeps |
| `record` | `"solved"` | `"end"`: a loss is scored too |
| `say` | false | the score and the best are said ("Score: 5 Best: 7") |
| `format` | `"number"` | `"time"`: shown as minutes and seconds |
| `title` | the puzzle's title | its name in the arcade |

The high-score table is kept with the player's options, apart from saved games, by puzzle id. A skipped puzzle scores
nothing. `neo.puzzle.scores(id)` gives a puzzle's table, best first; `neo.puzzle.clear_scores(id)` forgets it (with
no id, every table).

**Puzzles defined by id.** `neo.puzzle.define(kind, def)` keeps a puzzle (with an `id`) to be opened by
`neo.puzzle.open(id)` from anywhere. `neo.puzzle.replay(id[, back])` opens a defined puzzle again as a replay:

- whatever it changes in the game is put back as it closes (solved, left, or lost and closed), except its rewards;
- its own `on_solve`, `on_leave` and `solved_text` do not run;
- with `back`, the defined puzzle of that id (an arcade) opens again after.

### Rewards

The manifest's `currency = { "var": "NAME", "name": "..." }` names the game's own money: the variable that holds it,
and what it is called. `reward = { amount, per_score, var, name, once, replays, say }`, as the puzzle is solved:

| Option | Default | |
|---|---|---|
| `amount` | 0 | given each time |
| `per_score` | 0 | more for each point of the replay score |
| `var`, `name` | the manifest's currency | another currency |
| `once` | false | the first time only (the flag `rewarded.<id>`) |
| `replays` | true | on replays too |
| `say` | true | "You earn 6 brass tokens." |

A skipped puzzle earns nothing. `R.kit.give_reward(p, spec, score)` gives one from elsewhere (an outcome).

### The arcade menu

The preset `arcade_menu` (also the service `arcade`) lists the defined puzzles that are repeatable and finished
(solved in this game, or ever, by the score table), each with its best score. A click replays it; after, the arcade
opens again when it was itself defined.

| Option | Default | |
|---|---|---|
| `entries` | every repeatable puzzle, in the order defined | the ids listed, in order |
| `unfinished` | `"hide"` | `"show"`: listed, disabled |
| `x`, `y`, `w`, `h`, `gap` | 60, 100, 0 (the width less the margins), 40, 10 | the list's place |

Parts: `arcade:<id>` for each entry; `arcade:empty` when none is listed.

The manifest's `arcade` puts Arcade in the game's menu (before Quit; not while a puzzle is open): `true` opens an
arcade menu of every repeatable puzzle, and the id of a defined puzzle (an `arcade_menu` of the game's own) opens
that. Its label is the text `arcade` (the manifest's `texts` may replace it). The runtime's menu takes such entries
from `R.menu_extras`, a list of functions each returning `{ key, label, act, disabled }` or nil.

### Hints and Skip

A kit puzzle keeps every puzzle's `hints`, `hint_at_once`, `skip_after` and `easier`, and they are carried over a
second chance.

### Words

The manifest's `texts` replace any of: `second_chance`, `second_chance_yes`, `second_chance_no`, `score_said`
("Score: {score}"), `best_said` ("Best: {best}"), `reward_said` ("You earn {amount} {currency}."), `arcade_best`
("best {best}"), `arcade_empty`.

The tests are `krolmeister-engine/tests/neo-kit-services`.

## The editor's options panel (E1, `krolmeister-neo/editor/js/kitpanel.js`)

The NEO editor builds one panel for any preset from the schema alone. It names no preset and no option, so a preset
or option added to the kit shows in the editor once the schema it keeps is written again.

- **Where the schema comes from:** `krolmeister-neo/editor/js/kit-schema.js` holds the JSON that
  `krolneo GAME --kit-schema FILE` writes. `node tests/kit-schema.js KROLNEO FONTS OUT --runtime DIR --write` (in the
  editor's folder) writes it again from the runtime's Lua.
- **Kinds:** a puzzle's **Kind** lists the stock kinds (`code`, `order`, `match`, `sequence`, `custom`, each with a
  page of its own), then every preset in the schema.
- **Groups:** options are shown in a table for each `group`, in the order the schema first names it. Options with no
  group are under **Options**. A row's name is the option's `label`, or else its id.
- **Fields by type:**
  - `int` and `number`: typed, with `min` and `max` checked;
  - `bool` and `choice`: picked, with "the kit's" (the default) first;
  - `text` and `answer`: typed (an `answer` written as JSON, such as `{"from": "var:code"}`, is kept as data);
  - `list`: words or numbers separated by commas, or JSON;
  - `grid` and `graph`: JSON, or the text as it is (one row a line);
  - `part`: typed, offering the puzzle's parts: those the editor lays out, those its layout names, and its spots;
  - `picture`: the game's pictures and sprite sheets, with **Pick** showing them as thumbnails;
  - `sound`: the game's sounds, with a button to hear one;
  - `function`: the field of its `form`;
  - a type the editor does not know: JSON, or else the words.
- **Blank and wrong values:** a blank field keeps the default. A value that does not read as its type, or falls
  outside `min` and `max`, is marked and not kept.
- **Per level:** an option with `by_level` has a column for each of the game's difficulty levels and one for
  **Easier**. A blank cell keeps the value at the left.
- **Strays:** an option the puzzle holds that its preset does not have (left from another preset) is listed, to be
  cleared.

What the editor keeps and writes:

- In `neo-project.json`, a preset puzzle's options are in the puzzle's `kit` (`{ id: value }`, only those set). Its
  values by level and for Easier are in its `levels` and `easier`, as for every puzzle.
- The script opens it as `neo.puzzle.<preset>({ ... })`, with each option set that differs from its default. Values by
  level go into `levels = { <level> = { ... } }` and `easier = { ... }`.
- The checks give errors for values of the wrong type, outside their range or not among the choices. They warn of
  stray options, a preset the schema does not list, and pictures or sounds that are missing.

Tests (in `krolmeister-neo/editor`):

- `node tests/check.js`: the panel's model over a schema of every type, without a browser;
- `node tests/kit-schema.js KROLNEO FONTS OUT --runtime DIR`: the schema of the runtime as it is, every default read
  back as itself, and a probe preset (added to a copy of the runtime's last part) with an option of every type. The
  probe is opened in `krolneo` with values, values by level and Easier values written by the editor;
- `tests/smoke.html`: the page of every preset in the kept schema, and a panel edited by typing and picking.

## The editor's base view (E2, `krolmeister-neo/editor/js/kitbase.js`)

A puzzle of the kind `make` is edited as its base. Like the options panel, the view names no kind: every list's kinds
and every entry's fields come from the schema (`--kit-schema`: the registries' kinds, `rules` and `make_keys`).

- **The lists:** `structures`, `takes`, `effects`, `goals`, `answers`, `runners` and `parts` are lists; `services` is
  by name. An entry's kind is picked from its registry (`kind`, or `take` for a take); **Edit** opens it in the
  options panel built from that kind's schema, and the fields its schema does not name as JSON. A list the engine
  holds as one table (a single goal, or a table that mixes items with named keys) is shown as such.
- **The rules:** `check`, `lose`, `progress`, `reset`, `wrong_on` and `try`, each by the `rules` schema of its name.
- **Everything else** the base holds (a preset's own play settings, the preset's `layout`, `behavior_of`) as JSON.

What the editor keeps and writes:

- In `neo-project.json`, a make puzzle's base is its `base`, as the engine reads it. A key `#N` is the number N.
  What its levels and Easier change is in `base_by`: `{ "LEVEL|": {...}, "LEVEL|easier": {...}, "|easier": {...} }`,
  each the base's keys that it replaces.
- The script defines `KIT_BASE(base, by, def)` once and opens the puzzle as
  `neo.puzzle.make(KIT_BASE(<base>, <base_by>, { <the puzzle's own keys> }))`. As the puzzle opens, `KIT_BASE` takes
  the variant for the level and Easier in play, then joins the puzzle's own keys over the base as the kit joins a
  maker's keys over a preset's: a layout part by part (the puzzle's over the base's); `parts`, `decor`, `spots` and
  `layers` the base's, then the puzzle's; any other key the base's where the puzzle gives none.

**Detach to base** (on a preset puzzle's page) turns it into a make puzzle. It warns first, since it is one way. The
engine makes the base:

- The editor writes a package that opens each variant: the puzzle's options; with each level's options over them; and
  with Easier's over those, at each level and with none. Where the runtime has `neo.puzzle.detach(name, def)`, each
  variant is that; otherwise it is the preset opened, and the definition and base keys it opened with (so what its play
  changes as it opens, such as an order shuffled, is taken along). Each is logged
  (`krol-kit-detached KEY FUNCTIONS JSON`).
- In the browser, the package is handed to the player as Try hands a trial over. The player sends the lines back to
  the editor (`{ type: "krol-log", text }`). `tests/kit-base.js` opens it in `krolneo`.
- The variant of the puzzle's options is its `base`, and what each other variant changes is its `base_by`. The options
  leave the puzzle's `kit`, `levels` and `easier`; its other settings stay. Where the base keeps the preset's own play
  (`behavior_of`), the options are kept in the base too, since that play may read them.
- A base that holds a Lua function (a part's `act` or `draw`, a take's `when`) cannot be kept as data. That puzzle is
  not detached and is left as it was. At their defaults, these presets give one: ball, balance (with its weigh
  button), cipher, clock, code_breaking, dials, dots, drop_machine, graph_path, hangman, keypad, logic,
  physics_stack, safe_dial and simon.
- The stock kinds the editor edits on pages of their own (code, order, match, sequence) are not detached in the
  editor.

Tests (in `krolmeister-neo/editor`):

- `node tests/kit-base.js KROLNEO FONTS OUT --runtime DIR [--all] [--family NAME]`:
  - a make puzzle written, checked and played;
  - a code puzzle detached and played (solved, a wrong try, a level);
  - for one preset of each family, the family's own test game played with its own scripts. Every preset puzzle the
    game opens is detached by the editor and opened as a make puzzle in its place (a wrapper in a copy of the
    runtime's last part). The scripts must pass as they do for the preset.
- `tests/smoke.html`: a make puzzle's page (its lists, an entry edited in its inspector), and Detach to base (the
  warning, the page after).

## Arcade stage (G1, `40_kit_arcade.lua`)

The structure kind `arcade` is a stage of **actors**: parts that move, by keys, the pointer, a path or a rule. Spawners
make more of them, they meet each other (and any other part) in **hits**, which are events, and the stage keeps a
score, lives and rounds.

```lua
structures = { { kind = "arcade", lives = 3,
    actors = { { id = "ship", x = 300, y = 600, w = 60, h = 40, control = "key", step = 200, axis = "x", player = true } },
    spawners = { { id = "rock", at = "edge:top", every_ms = 1000, speed = 400,
                   actor = { w = 40, h = 40, shape = "circle", color = "red" } } },
    hits = { { a = "ship", b = "rock:*", lives = -1, remove = "b" } } } },
goals = { { kind = "survive", for_ms = 10000 } },
```

Places are the scene's points (an actor's `x` and `y` are its top left), speeds are points a second, times are
milliseconds. The stage's time is the puzzle's, so it waits while a caption shows, and while a show keeps the
player's hands off (B6).

### The stage's options

| Option | Default | What it does |
|---|---|---|
| `id` | `stage` | Its name. Its readouts are the parts `ID:score`, `ID:lives`, `ID:round` and `ID:time`, each holding its count as its value |
| `bounds` | the puzzle's area | The stage's edges, `{x, y, w, h}` |
| `speed` | 1 | A factor on every speed of the stage (per level) |
| `actors`, `spawners`, `hits`, `events`, `rounds` | none | Below; their options are the `items` of these options in the schema |
| `score`, `score_var` | 0, none | The score at the start; a game variable that holds the score as it changes |
| `lives` | 0 | Lives (0: lives are not counted) |
| `invulnerable_ms` | 1000 | After a life is lost, no other is lost for so long |
| `on_life_lost` | `none` | `reset_players`: the player's actors go back where they began |
| `out_of_lives` | `lose` | The outcome (B5) as the last life goes |
| `after_rounds` | `solve` | The outcome as the last round ends |
| `hud` | score; lives when counted; the round when there are rounds | The readouts shown (`score`, `lives`, `round`, `time`), at the top right; the layout moves them |

A puzzle's levels (B7, boards by level) replace the whole `structures` list, so a level may have a stage of its own.

### Actors

Each actor is a part (its `id`, else `actor:N`). Every field that is not the stage's (`color`, `label`, `picture`,
`looks`, `kind`, `groups`, `takes`, `layer`...) is the part's, and the layout restyles it as any part. A layout's `x`
and `y` for an actor move where it starts; `w` and `h` change its size. An actor with `shape = "circle"` is drawn as
a disc (the look kind `body` of G2) and meets others as a circle.

| Option | Default | What it does |
|---|---|---|
| `x`, `y`, `w`, `h`, `r` | 0, 0, 40, 40 | Its box (`r`: a circle's radius, its `w` and `h` twice that) |
| `shape` | `box` | `box` or `circle` |
| `control` | `none` | What moves it (below) |
| `velocity` | none | Its speed `{x, y}` as it starts |
| `speed` | 100 | Its speed for the controls that use one (per level) |
| `at_edge` | `stop` (a spawned one: `leave`) | At the stage's edge: `stop`, `bounce`, `wrap`, `leave` (it is gone once wholly out, raising `removed` and `out`) or `none` |
| `player` | false | The player's: put back where it began when a life is lost (with `on_life_lost = "reset_players"`) |

The controls:

| `control` | Options | What moves it |
|---|---|---|
| `none` | | its `velocity` |
| `key` | `keys` (a key's name or code to `up`, `down`, `left`, `right` or an event's name; default the arrows), `key_mode` (`step`: `step` points a press, default 20, and with `hold_ms` again every so long while the key is held; `push`: `speed` for `key_ms` a press, default 200, kept going while the key is held), `axis` (`xy`, `x`, `y`) | the keys pressed (a held key acts as the system repeats it unless `hold_ms` or `push` says otherwise); a key given an event's name raises that event on the actor |
| `pointer` | `follow` (`xy`, `x`, `y`), `speed` (0: at once), `only_down` | its middle goes to the pointer (by `R.kit.toward`, as the `steer` take's `follow`) |
| `path` | `path` (`{x, y, ms}` in turn: where it is at that time) or `route` (`{x, y}` in turn, at its `speed`), `loop` (`loop`, `pingpong`, `once`), `wait_ms` | along the path; `arrived` at the end of a path or route run `once` |
| `rule` | `rule` (`straight`, `wander`, `chase`, `flee`), `target` (a part, `pointer`, or a selector: the nearest of its parts), `radius` (0: any distance), `otherwise` (`stop`, `wander`, `keep`), `turn_ms` (1000) | `straight` keeps its velocity; `wander` takes a new heading every `turn_ms`; `chase` and `flee` go toward or away from the target while it is within `radius`, and do as `otherwise` says when it is not |
| `runner` | | a mover runner (B6) names it in its `parts`; the stage reads where it is, for hits |

An actor's values `x` and `y` are its top left in whole points.

### Spawners

| Option | Default | What it does |
|---|---|---|
| `id` | `spawnN` | Its name; what it makes is `ID:1`, `ID:2`... (the layout styles them all as `ID:*`) |
| `actor` | | What each one is: an actor's options |
| `at` | the stage's corner | `edge:top`, `edge:bottom`, `edge:left`, `edge:right`, `edge:any` (just outside that edge, anywhere along it), a part's id (over its middle), or a list of points `{x, y}` (top left) or part ids |
| `order` | `random` | `random` or `cycle` through the list |
| `every_ms`, `jitter_ms`, `first_ms` | 1000, 0, `every_ms` | Timing (per level) |
| `chance` | 1 | The chance one comes at each time |
| `max_alive`, `total` | none | How many at once; how many in all (then `finished` is raised with `{ spawner }` once all are gone) |
| `speed` | none | A speed (or `{min, max}`, by chance between them) in the direction of `aim` |
| `aim` | across from its edge (down from the top) | `up`, `down`, `left`, `right`, `{x, y}`, or `at:PART` (toward that part's middle) |
| `spread` | 0 | Degrees either way, by chance |
| `spawn_on` | none | `{ event, part }` (or a list): one comes as that event happens (on that part: a selector), over the part's middle when `at` is not given; then it does not spawn by time unless `every = true` |
| `life_ms` | none | Each is gone after so long |

Each one raises `spawned` as it comes and `removed` (`{ why = "hit"|"left"|"expired" }`) as it goes.

### Hits and events

`hits` is a list of rules, each `{ a, b, ... }`: `a` and `b` are selectors (an actor, `rock:*`, `group:sheep`), and
any part drawn may be named, not only actors: a wall, a physics body (G2), a spawner runner's targets (B6). Parts that
are hidden take no hits. As a pair begins to touch, `hit` is raised on both (`{ with }`), and as they part,
`hit_end`; then:

| Option | What it does |
|---|---|
| `remove` | `a`, `b` or `both`: taken away (another part than an actor is hidden) |
| `block` | `a`, `b` or `both`: put back out of the other, its speed that way stopped (walls, solid things) |
| `bounce` | the same, its speed that way turned back |
| `deflect` | with `bounce = "a"`: off `b` as off a paddle, the farther from `b`'s middle the steeper (up to so many degrees, 60 with `true`), the speed kept |
| `score`, `lives` | added (a life lost is not lost again within `invulnerable_ms`) |
| `steps` | steps (B6) run, `"$a"` and `"$b"` standing for the parts |
| `outcome` | an outcome (B5) run |
| `cooldown_ms` | the same pair is not hit again within so long |

The stage moves in short steps each frame, so that what is fast does not pass through what is thin.

`events` is a list of `{ event, part, score, lives, remove, steps, outcome }`: as that event happens (on a part that
the selector `part` names, if one is given), the score and lives change, the part is taken away, steps (`"$part"`)
and the outcome run. So a press (B3's `press` take on an actor), a physics `contact` or a spawner's `spawned` may score.

Events the stage raises: `hit`, `hit_end`, `scored` (`{ score, by }`), `life_lost` (`{ lives }`), `round`
(`{ round }`), `out`, and `spawned`, `removed`, `arrived` and `finished` as above.

### Rounds

`rounds` is a list. The stage begins in the first, and each round ends when its goals hold; the next then begins, and
after the last `after_rounds` runs (default: the puzzle is solved).

| Option | What it does |
|---|---|
| `goals` | predicates (B5) that end it |
| `score`, `time_ms`, `cleared` | shorthands: the score reached; so long in this round; these parts gone |
| `speed` | the round's factor on every speed |
| `lives` | lives added as it begins |
| `spawners` | changes to spawners by id, `{ rock = { every_ms = 400 } }` |
| `steps` | steps (B6) run as it begins |

### Goals

| Kind | Holds when | Keys |
|---|---|---|
| `score` | the score is reached; its share is the score so far | `at_least` (1), `stage` |
| `survive` | the stage has lasted so long; its share is the time gone | `for_ms` (10000), `of` (`stage` or `round`), `stage` |
| `cleared` | none of the parts named is left (actors gone, other parts hidden) | `parts` |
| `herded` | the middles of the parts named lie inside a part or a box (a herd in a pen; a walker at a door) | `parts`, `into` (a part's id or `{x, y, w, h}`), `count` (all if none) |

Losing all lives loses the puzzle (B5's ends: a second chance may take it over); a lost puzzle begins again with the
stage as it began.

### Calls

For the kit's other files, `R.kit.arcade`: `score(p[, stage])`, `add_score(p, n[, stage])`, `lives`, `add_lives`,
`round`, `next_round(p[, stage])`, `time`, `spawn(p, spawner[, x, y, stage])` (one made now, its middle at x, y if
given; its id), `add_actor(p, spec[, stage])` (its id), `remove(p, id)`, `velocity(p, id, x, y)` and `actor(p, id)`
(`{ x, y, w, h, vx, vy, stage }`). A maker's own Lua has the same as `p.arcade.score()`, `p.arcade.spawn(id)` and
so on, without `p`.

### Words

The manifest's `texts` replace any of: `stage_score` ("Score {score}"), `stage_lives` ("Lives {lives}"),
`stage_round` ("Round {round}"), `stage_time` ("{time}").

### Tests

`krolmeister-engine/tests/neo-kit-arcade`: a dodge game survived for 10 seconds, coins collected (`dodge.txt`); lost by
three hits (`dodge_lose.txt`); on the hard level, one life and faster rocks (`dodge_hard.txt`); moved by its layout
(`dodge_moved.txt`); two rounds, the second faster (`rounds.txt`); a shot fired by a key, a target cleared
(`shoot.txt`); a herd of three driven into a pen by a dog that follows the pointer (`herd.txt`); the herd moved, the
dog walked by keys (`herd_moved.txt`); a walker past a guard moved by a mover runner (`past.txt`, and lost:
`past_lose.txt`); keys held (`held.txt`: a pushed sled kept going while its key is held, a walker stepped every
100 ms by `hold_ms` to a flag).

## Physics (G2, `41_kit_physics.lua`)

The effect `scatter` tumbles places or parts into a box by physics before they are played: as the puzzle opens (and
again on a reset, with `again`), each place or part `parts` names (default `loose:*`) is dropped as a body of its own
size into `area` (walls at its left, right and bottom; none: the puzzle's area), from above it at a place along it
the kit's chance picks (`from = "above"`) or thrown from where it lies (`from = "where"`), with a sideways speed up to
`spread` (240) by the kit's chance, under `gravity` (900), with `bounce` (0.2) and `friction` (0.5). Each frame it is
drawn where it is (a place carries what lies on it); once all rest (or `most_ms`, 5000, has passed) each stays
there as the puzzle's own layout, and `scattered` is raised. While they fall no take acts (`hold`, true). A heap of
loose places (`jigsaw`'s `start = "scatter"`, or the maker's own free grid) tumbled so, then filled from: the test
`bento` in `neo-kit-physics` (foods tumbled into a tray, then dragged into a box so that its hints show, the goal
`contains` reading what lies in each cell).

Puzzle parts can be bodies that fall, roll, bounce, stack and swing, on the Box2D the engine already builds (2.0.1).
A puzzle gets them from the structure kind `physics`:

```lua
structures = { { kind = "physics", walls = { "left", "right", "bottom" }, bounds = { 240, 100, 800, 500 },
    bodies = { { id = "box:1", x = 640, y = 400, w = 120, h = 60, color = "red" },
               { id = "ball", shape = "circle", x = 600, y = 200, r = 20, drag = true } },
    joints = { { kind = "revolute", b = "box:1", at = { 640, 400 }, limits = { 0, 90 }, motor = { speed = 90, torque = 5000 } } } } },
goals = { { kind = "still", for_ms = 2000 } },
```

Places are in the scene's points, angles in degrees clockwise, speeds in points (or degrees) a second, times in
milliseconds. The world is stepped at a fixed rate whatever the frame rate, so the same play gives the same result.
Like the rest of the puzzle, it waits while a caption shows.

### The world's options

| Option | Default | What it does |
|---|---|---|
| `gravity` | `{0, 600}` | Points a second, each second (`{600, 0}` falls to the right) |
| `scale` | 50 | Points to a meter: how large the world's things are to the physics |
| `rate`, `iterations` | 60, 10 | Steps a second; the solver's passes a step |
| `sleep` | true | Bodies that stay at rest stop being worked on |
| `walls` | none | Fixed walls on those sides (`left`, `right`, `top`, `bottom`) round `bounds` (`{x, y, w, h}`, else the puzzle's area), `wall` thick (40), with `wall_friction` (0.3) and `wall_restitution` (0); drawn only with `show_walls` |
| `rest_speed`, `rest_spin` | 5, 5 | Below these (points or degrees a second) a body counts as resting |
| `half` | 1000 | How far the world reaches each way, in meters; a body past it stops |
| `bodies`, `joints` | none | Below; their options are the `items` of these options in the schema |

### Bodies

Each body is a part (its `id`, else `body:N`), drawn by the look kind `body` (its outline or circle in its `color`,
turned as it turns, its `label` in its middle) unless its look has a `picture`, which turns with it.

| Option | Default | What it does |
|---|---|---|
| `x`, `y`, `angle` | 0 | Its middle and its turn as it starts |
| `static` | false | It never moves (floors, shelves, pins, pegs) |
| `shape` | `box` | `box` (`w`, `h`), `circle` (`r`) or `polygon` (`points = {x1, y1, ...}` about its middle, convex, 3 to 8 corners) |
| `shapes` | none | More shapes fixed to it: each `{ shape, w, h, r, points, dx, dy, turn, density, friction, ... }` |
| `density`, `friction`, `restitution` | 1, 0.3, 0 | Weight, grip, bounce |
| `sensor` | false | It feels touches but stops nothing (a cup, a hole, a goal line) |
| `category`, `mask`, `group` | 1, 65535, 0 | Which bodies meet which |
| `fixed_rotation`, `bullet` | false | It never turns; it is checked between steps, so that at speed it does not pass through a thin wall |
| `linear_damping`, `angular_damping` | 0 | How fast its motion and its turning die away |
| `sleep` | true | It may sleep once at rest |
| `velocity`, `turning` | none | Its speed (`{x, y}`) and its turning (degrees a second) as it starts |
| `drag`, `drag_force` | false, 1000 | The player may drag it: held to the pointer while the button is down on it |

Every other field (`color`, `label`, `picture`, `looks`, `layer`, `sounds`, `groups`...) is the part's, and the
puzzle's `layout` restyles it as any part.

A body's part holds the values `x`, `y` (its middle, whole points), `angle` (whole degrees) and `resting`. Setting
`x`, `y` or `angle` from elsewhere (an effect, a runner) moves the body there.

### Joints

| Option | What it does |
|---|---|
| `kind` | `revolute` (a pin), `prismatic` (a slide along `axis`), `distance` (a rod), `mouse` (a pull to a point) |
| `a`, `b` | The two bodies by part id; one left out is the fixed world |
| `at`, `at_b` | The pin or anchor (`{x, y}`; a rod's two ends); the first body's middle if not given |
| `axis` | A slide's direction, `{x, y}` |
| `limits` | `{low, high}`: degrees for a pin, points for a slide |
| `motor` | `{ speed, torque }` for a pin (degrees a second), `{ speed, force }` for a slide (points a second) |
| `frequency`, `damping` | A soft rod's spring |
| `force` | A pull's greatest force |
| `collide` | Whether the two bodies still meet each other |
| `id` | Its name, for a motor changed in play |

### Events, the goal and calls

- `contact` and `contact_end` are raised on both bodies' parts as two bodies begin and stop touching, with
  `{ with, x, y, impulse }` (`with` is the other part; a wall's is `wall:left`, `wall:right`, `wall:top` or
  `wall:bottom`). So `check = "on:contact:cup"` judges a puzzle as something touches the cup.
- A dragged body raises `pick` as it is taken and `release` as it is let go.
- The goal `still`: `{ kind = "still", parts, for_ms, inside }`: the bodies named (a selector; every body that moves
  if none) have all rested for `for_ms` (2000) together, and their middles lie inside `inside` (`{x, y, w, h}`) if
  given. Its share is how much of that time has gone by.
- For the kit's other files, `R.kit.physics`: `push(p, id, x, y, impulse)`, `velocity(p, id, x, y)`,
  `motor(p, joint, speed)` and `still(p, parts, for_ms, inside)`; the maker's own parts have the same as
  `p.physics.push(id, x, y)`, `velocity`, `motor` and `still`.

### Tests

`krolmeister-engine/tests/neo-kit-physics`: three boxes stacked and resting 2 seconds (`stack.txt`), the same judged by
Try, wrong while they fall (`stack_try.txt`), a sideways world with other bodies, looks and a decoration
(`lean.txt`), a rod (`pendulum.txt`), a pin with a motor and limits (`arm.txt`), and a ball dragged into a cup
(`drop.txt`).

## The stock kinds as presets (P1, `20_preset_classic.lua`)

`code`, `order`, `match` and `sequence` are presets that take over the stock kinds of the same names
(`replaces = true`). They play exactly as the stock kinds do ([neo-package-format.md](neo-package-format.md),
Puzzles): the same parts and ids, layout, looks, press behavior, sounds and outcomes, and a sequence still begins
again after a wrong press without counting that press as a first step.

**Options.** Each preset's schema lists the kind's own settings, in groups:

| Preset | Options (defaults) |
|---|---|
| `code` | Answer: `input` (dials; keys), `answer` (a text, a list, or a function of the text and the list), `symbols` ("0123456789"; a text or a list), `length`, `given` (0, by level), `try_label`. Dials: `check` (try; auto), `tolerance` (0, by level), `wrap` (true), `turn` (arrows; face, drag), `reverse` (false), `drag_step` (24). Keys: `keys`, `columns` (3), `key_w`, `key_h` (64), `gap` (12), `display` (true), `mask` (false; a character, or true for `*`), `clear` (true), `enter` (`false`: no Enter key) |
| `order` | Pieces: `pieces`, `answer`, `start`, `shuffle` (true, by level), `given` (0, by level). Play: `move` (swap; slide), `lock_right` (false, by level), `check` (auto; try), `show_correct` (false, by level), `piece_height` (110), `try_label` |
| `match` | Pairs: `left`, `right`, `pairs`, `given` (0, by level). Play: `many` (false), `on_wrong` (keep; clear), `line_color` (green), `line_width` (3) |
| `sequence` | Steps: `buttons`, `steps`, `length` (by level). Show: `show` (true), `show_ms` (700), both by level. Play: `time_ms` (by level), `late_text`, `on_wrong_press` (restart; flash, fail), `tolerance` (0, by level). P3 adds its own options (below) |

**The board.** Each preset expands into a `make` definition whose first structure is its board, a structure kind
of its own: `code_board`, `order_row`, `match_columns` or `sequence_buttons`. The board holds every option in
`options`, and draws the kind's parts. A detached stock puzzle (`R.kit.detach`) therefore plays the same; a setting
given at the top of the definition, or by a level or Easier, is used over the board's.

**The base beside the board.** A stock puzzle may carry the base's keys as any `make` puzzle does: `goals`,
`answers`, `lose`, `progress`, `wrong_on`, `reset`, `takes`, `effects`, `runners`, `services`, and more
`structures` after the board. Its own `check` is the kind's setting, so its base goals and answers are judged on
every change. A keypad's wrong code resets it, and a reset clears the rules' counts unless `reset` leaves out
`"counters"`: a keypad lost after two wrong codes gives `lose = { tries = 2 }` with
`reset = { "parts", "values", "hand" }`.

**The board's state as values**, set as the puzzle opens, each frame and after a reset, for goals, selectors and
looks by value:

| Part | `value` |
|---|---|
| `dial:N` | the dial's symbol |
| `display` | the keypad's text typed (while there is a display) |
| `slot:N` | the id (else the label) of the piece in the slot |
| `left:N` | the id of the right one joined to it, or none |

**Opening.** A stock puzzle opens on the maker's own definition table, as the stock kinds did: a change the maker
makes to it while the puzzle is open (a `wrong_text` set by an `answer` function) is seen, and `enter = false` on a
keypad is kept. The maker's `parts` are drawn after the spots, as before.

**Tests.** `krolmeister-engine/tests/neo-kit-classic`: `dials.txt` (solved by the arrows, values), `dials_wrong.txt`
(a wrong try; a second answer over the dials' values), `dials_level.txt` (a dial given on the hard level),
`keypad.txt` (no Enter: tried at its length), `keypad_lose.txt` (lost after two wrong codes),
`keypad_moved.txt` (a key moved, sticky, with a pressed look), `order.txt` (swapped into order), `order_try.txt`
(slid, a Try, a slot moved), `match.txt` (a wrong pair clears the pairs), `sequence.txt` (begun again after a wrong
press), `sequence_shown.txt` (shown, a look for lit).

## Locks and codes (P2, `21_preset_locks.lua`)

Five presets: `keypad`, `dials`, `safe_dial`, `clock` and `lever_lock`. Each expands into parts with takes, effects
and rules, so `layout`, looks by state and by value, press behavior, `levels`, `easier`, the services
(`second_chance`, `repeatable`, `reward`) and `R.kit.detach` work on them as on any kit puzzle.

### Answers

Wherever a preset takes an `answer`, it is data:

- a text (a symbol a character: `"1234"`), a number, or a list (`{ "10", "20" }`, faces with long names);
- `{ from = "var:NAME" }`, `{ from = "value:PART" }` or `{ from = "value:PART:NAME" }`: the game's variable, or a
  part's value, when the entry is tried;
- a formula: `{ op = "sum"|"product"|"min"|"max"|"concat", of = { "var:a", "value:dial:1", 7, ... }, pad = n }` (a
  number written with at least n digits: `pad = 3` makes 42 into `042`);
- a function of the entry's text and list, giving true or false (the data forms above are always accepted instead).

Every lock with answers also takes:

| Option | Default | |
|---|---|---|
| `answers` | none | more answers, each `{ answer, outcome, id, again }`: the outcome runs (B5's outcomes) and the flag `answer.PUZZLE.ID` is set; the lock stays open unless the outcome says otherwise. `id` defaults to `more:N` |
| `lose_tries` | 0 | lost after so many wrong tries (by level; 0: never) |
| `lose_outcome` | `"reset"` | the outcome on losing (with the `second_chance` service, offered first) |

Answers in turn (`stages` of a keypad, `rounds` of dials) are the answers `stage:1` to `stage:N-1` and then the
goal: an answer moves the part `lock`'s value `stage` on, and the lamp `stage:K` (drawn top left, or beside the
keypad) holds `done = true` (lit with its look `by_done`). A found list (`found` of a keypad) is the answers
`found:1` to `found:N`, each marking its part `found:K` done (its label then shows the answer); the lock opens when
all are found.

### `keypad`

For the solver (`solve`): the codes still wanted (stages from the one reached, the found list, or the answer) pressed
key by key, then Enter.

| Option | Default | |
|---|---|---|
| `keys` | `1` to `9`, `0` | a text (a key a character) or a list; a key may be a table `{ symbol, label, picture, frame, color, x, y, w, h, press, sounds, looks }` |
| `columns`, `key_w`, `key_h`, `gap` | 3, 64, 64, 12 | the grid |
| `x`, `y` | in the middle | the keypad's top left |
| `toggle` | false | keys stay down until pressed again and are pressed together in no order: the answer is a set of their symbols |
| `keyboard` | true | typing presses the key of that symbol; Enter presses Enter; Backspace takes the last symbol back |
| `display`, `mask` | true, none | the display, and a character it shows for each symbol (`"*"`) |
| `length` | the answer's | the most symbols typed |
| `enter_key`, `clear_key` | true, true | the Enter and Clear keys; `enter_label`, `clear_label` |
| `auto` | without Enter: true | tried as the length is reached |
| `given` | 0 | the first symbols of the answer typed and kept (by level) |
| `answer`, `stages`, `found` | | one answer; answers in turn; answers all to be found |

Parts: `display`, `key:N` (its value is its symbol; with `toggle`, its value `on`), `clear`, `enter`, the lamps
`stage:K` or `found:K`, and `lock`, which shows nothing and holds the entry: `text`, `keys` (the symbols one a line),
`count` and `stage`. A sticky key (`press = "sticky"`) types its symbol as it goes down and takes it back as it comes
up. A wrong entry is said wrong and cleared, and the keys come up.

### `dials`

For the solver (`solve`): free knobs dragged round the shortest way to their angles; rings clicked on their bands; then
Try. Other ways of turning are searched.

| Option | Default | |
|---|---|---|
| `count` | the answer's length (else 4) | how many dials |
| `faces` | `0` to `9` | a text or a list; a face may be a table `{ symbol, label, picture, frame, color, text_color, warp, sound }` |
| `dials` | none | a table a dial: its own `faces`, `start`, `x`, `y`, `w`, `h` |
| `start` | the first face | the faces they start at |
| `random_start` | false | each dial not given starts at a face drawn by the kit's random numbers (a free dial: an angle, a multiple of 15 degrees), the same for the same seed (the manifest's, or the puzzle's `seed`); a reset puts the faces drawn back |
| `random_right` | false | false: drawn again (up to 20 times) while every dial would start right |
| `turn` | `"arrows"` | `arrows` (up and down arrows), `face` (a click turns it on), `halves` (top half on, bottom half back), `right_click` (right click back), `drag` (dragged up or down, `drag_step` points a face), `free` (dragged round to any angle), `column` (every face shown as a button, one picked a column), `rings` (concentric rings round the middle, turned by clicks, right click back) |
| `reverse`, `wrap` | false, true | up turns back; the faces go round |
| `links` | none | `{ from, to, by }`: turning dial `from` turns dial `to` by `by` faces (`-1`: the other way) |
| `face_sounds` | none | a sound a face (by the face, or by its place in the list) |
| `dial_w`, `dial_h`, `gap`, `x`, `y` | 64, 80, 14, in the middle | the row of dials (a free dial or the rings are at least 120 across) |
| `answer`, `rounds` | | faces in order (angles in degrees with `free`); answers in turn |
| `round_reset` | false | the dials go back to their start after each round |
| `given` | 0 | the first dials set right and fixed (shown correct; by level) |
| `tolerance` | 0 | faces (or degrees) a dial may be off (by level) |
| `check` | `"try"` | `try` (the Try part) or `auto` (opens as soon as it is right) |

Parts: `dial:N` (its value is its face; free dials: its value `angle`), `up:N`, `down:N`, `pick:N:K` (a column's
faces: values `value` and `dial`), `try`, `lock`, lamps `stage:K`. A face's look comes from `looks.by_value`, so a
`layout` over `dial:*` restyles every face, and a face's own table sets its picture or frame.

### `safe_dial`

For the solver (`solve`): each stop reached by clicks on the halves (or left and right clicks), then the handle. A
dragged dial is searched.

| Option | Default | |
|---|---|---|
| `numbers` | 40 | numbers round the dial (by level) |
| `start` | 0 | the number at the mark as it opens |
| `turn` | `"halves"` | `halves` (a click on the right half turns it right, clockwise, a number down; on the left half, left), `right_click` (left click left, right click right), `drag` (`drag_step` points a number) |
| `size`, `x`, `y`, `label_every` | 300, in the middle, by the count | the dial; a number written every so many |
| `click` | none | a sound each step |
| `answer` | | the stops: `"R12 L30 R5"` (or a list); a stop is where the dial rests before it turns the other way |
| `directions` | true | the stops' directions count |
| `tolerance` | 0 | numbers a stop may be off (by level) |
| `reset` | `"wrong"` | `wrong` (a wrong try starts the stops again), `over` (only as many of the last stops as the answer has count), `none` |
| `check`, `handle_label` | `"try"`, `"Open"` | the part `handle` tries it; `auto`: it opens as it comes right |

Parts: `dial` (its value is the number at the mark, its `angle` turns a picture given it, its value `stops` the stops
so far: `R7,L9`), `handle`, `lock`.

### `clock`

For the solver (`solve`): with no buttons, each minute hand dragged round to its time, then Try. With buttons, searched.

| Option | Default | |
|---|---|---|
| `clocks`, `list` | 1, none | how many clocks; a table a clock: `x`, `y`, `size`, `start`, `digital` |
| `style` | `"analog"` | `analog` or `digital` |
| `hours` | 12 | 12 or 24 (a clock's value is its minutes, 0 to 719 or 1439) |
| `start` | `"12:00"` | one time, or a list |
| `buttons`, `minute_step` | true, 5 | the buttons `hour:N:up`, `hour:N:down`, `minute:N:up`, `minute:N:down`; minutes a step (by level) |
| `drag` | `"minute"` | dragging an analog face round turns the `minute` or `hour` hand (in steps), or `none` |
| `size`, `gap`, `y` | 200, 40, in the middle | the row of clocks |
| `links` | none | `{ from, to, by }`: a clock moved moves another by `by` times as much |
| `sets_clock` | false | as it is solved, the game clock is set to the first clock's time (a 12-hour clock: in the half of the day the game is in) |
| `answer`, `tolerance` | | a time a clock (`"3:45"`, or minutes), in order; minutes it may be off (by level) |
| `check`, `try_label` | `"try"` | as dials |

Parts: `clock:N` (its value is its minutes; values `period` and `drag`), the buttons, `try`, `lock`.

### `lever_lock`

| Option | Default | |
|---|---|---|
| `levers`, `labels` | 4, their numbers | |
| `style` | `"lever"` | `lever` (a handle in a slot, down while lit) or `button` (lit with its `lit` look) |
| `lever_w`, `lever_h`, `gap`, `x`, `y` | 70, 160, 30, in the middle | |
| `order` | 1 to n | the lever numbers in order |
| `random` | `"fixed"` | `fixed`; `open` (a new order as it opens, by the kit's random numbers); `wrong` (and again after each wrong press) |
| `on_wrong` | `"flash"` | a wrong press puts every light out: `flash` (quietly, the parts flash), `restart` (said wrong), `reset` |
| `time_ms` | 0 | the order must be done within so long, a bar showing the time left (by level; dropped with `no_timers`) |
| `lose_errors`, `lose_outcome` | 0, `"reset"` | lost after so many wrong presses; the outcome (also when the time runs out) |

Parts: `lever:N` (lit while it counts toward the order), `clock:time` (the time's bar).

### The kinds they add

| Kind | Registry | What |
|---|---|---|
| `lock_code` | goal | an entry judged against an answer: `read` (`typed`: the part `entry`'s text; `set`: the keys `parts` names that are `on`, as a set; `faces`; `angles`; `stops`; `time`), `answer`, `tolerance`, `period`, `directions`, `stage` (holds only at that stage of the part `lock`) |
| `lock_judge` | effect | on its events (`on`, default press, from `from`, default `enter`) the goals are tried: stage and found answers as above, then `after_answer` or `after_wrong` (`{ part, name, value }` each) set, `release` let up, `untoggle` turned off; `quiet`: tried only when an answer holds |
| `lock_keypad` | effect | keys (`keys`) typed into the entry (`entry`): `mode` (`type` or `set`), `length`, `auto`, `given`, `keyboard`, `enter`, `clear` |
| `lock_pick` | effect | a press on a pick sets its dial to the pick's face |
| `lock_face_sound` | effect | a sound for each face a dial comes to |
| `lock_safe` | effect | a safe dial's stops kept as it turns: `count`, `keep`, `right`, `left`, `click` |
| `lock_clock` | effect | clock minutes kept within their period, hands dragged, `links`, `sets_clock` |
| `lock_shuffle` | effect | the sequence goal `goal` put in a new order as the puzzle opens and on its events |
| `lock_lit_steps` | effect | the parts a sequence goal has taken so far shown lit |
| `lock_key`, `lock_display`, `lock_dial`, `lock_arrow`, `lock_pick`, `lock_ring`, `lock_knob`, `lock_safe`, `lock_clock`, `lock_lever` | look | the parts' drawings (a look's `picture` or `shape` draws over them) |

The locks judge entries themselves, so their rules use `check = "on:lock_try"` (an event never raised), which keeps the
rules from adding a Try part of their own.

### Tests

`krolmeister-engine/tests/neo-kit-locks`: `keypad.txt` (wrong, cleared, typed on the keyboard), `keypad_lose.txt`
(lost after three wrong tries), `keypad_moved.txt` (letters, moved by the layout, masked, tried at the length),
`keypad_toggle.txt`, `keypad_stages.txt` (stages and a second answer), `keypad_var.txt` (a computed answer),
`keypad_found.txt`; `dials.txt`, `dials_extra.txt` (a second answer), `dials_linked.txt` (linked dials in rounds),
`dials_free.txt`, `dials_column.txt` (a pick moved by the layout), `dials_rings.txt`, a start by chance
(`dials_random.txt`, never right at the start `dials_random_wrong.txt`, the puzzle's own seed with a dial given and
faces as tables `dials_random_given.txt`); `safe.txt`, `safe_wrong.txt`,
`safe_moved.txt` and `safe_hard.txt` (an answer by level); `clock.txt`, `clock_linked.txt` (a digital clock moved with
an analog one, the game clock set), `clock_drag.txt`; `lever.txt`, `lever_random.txt`, `lever_time.txt`.

## Order and sequence (P3, `22_preset_sequence.lua`)

The stock `sequence` widened, and two presets: `simon` and `rhythm`. Each expands into parts with takes, a `sequence`
goal (B5), a `show` runner (B6) and `lose`, so `layout`, looks by state and by value, press behavior, `levels`,
`easier`, the services and `R.kit.detach` work on them as on any kit puzzle.

### `sequence`, widened

The preset `sequence` (P1) keeps today's options and behavior. These options are added to it. When any of them is
set (a `mode` other than `strict`, an `adjacent` other than `none`, or any of `answers`, `slots`, `controls`,
`floor`, `chords`, `step_ms`, `score`, `print`, `show_button`, `lose`, `stages`, `playback`, a `needs` or a button's
`needs` or `when`, a step with a range, or `goals` with no `steps`), the puzzle is built from the base as below,
today's options taken the same way.

Every step the player takes is one value, raised as the event `sequence_step` (`{ value }`), and the goal is a
`sequence` over those values (`match = "data"`). A step is:

- a button's id (`buttons`, parts `button:ID`);
- a control's `ID=VALUE` as it reaches a state (`controls`, parts `control:ID`);
- a stone's label, else its `R:C` (`floor`, parts `cell:R:C`);
- a chord's keys, sorted and joined by `+` (`chords`).

In `steps` (and an answer's `steps`), a chord may also be a list (`{ "c", "e" }`), and a stone `cell:R:C`.

**A step within a range.** A step may be a table `{ step = ..., min_ms, max_ms, part, name, min, max, value, when }`:
it counts only when the time since the step before (or since the order began) is within `min_ms` to `max_ms`, the
value `name` (default `value`) of `part` is within `min` to `max` (or is `value`), and the condition `when` holds;
taken outside its range it is a wrong step. In `strict` order the range is the one at the step's place; in
`any_order` a step fits when any step it could be is within its range.

| Option | Default | |
|---|---|---|
| `mode` | `strict` | `strict` (the next step must fit), `rolling` (the last steps must be the order; nothing is wrong), `any_order` |
| `answers` | none | more orders at once, each `{ id, steps, light, outcome }`: found, it sets `answer.PUZZLE.ID`, runs its outcome (default none) and lights the part `light` (a part of the maker's) |
| `answers_needed` | 0 | so many orders found solve the puzzle (0: every one, when there are no `steps`; with `steps`, the answers are extras) |
| `slots` | false | each step fills the next of the parts `slot:1` to `slot:N` (its label and color); full, the order is judged (`check = "full"`) |
| `partial` | `places` | after a wrong order: `places` (each slot shown right, lit, or wrong until the next step), `count` (the part `partial` holds the number in their right place), `none` |
| `controls` | none | `{ id, take = "toggle"|"cycle", values, label, color, x, y, w, h }` (default values `off`, `on`): switches and dials; a change is a step only when the state it reaches is named in an order |
| `floor` | none | a grid of stones: `{ rows, cols, cell_size, gap, x, y, labels, start, walls, holes, mask }`; `labels` in row order; `start` is the stones a first step may be on (a selector or a list: `row:3`, `2:1`; default any) |
| `adjacent` | `none` | `4` or `8`: only a stone beside the last stepped on is taken (others stay up) |
| `chords` | false | keys stay down when clicked (sticky); the part `play` (`play_label`) takes the keys down as one step and lets them up |
| `step_ms` | none | a step slower than this after the last is wrong (`late_text`, else "Time is up.") |
| `time_ms` | none | the whole order within this, from the end of the demonstration (the bar `timebar`) |
| `score` | false | the part `score` holds the right steps (value; its label "Score: N") |
| `print` | none | `{ x, y, w, h }`: the part `print`, and on it `print:1` to `print:N`, each step's button's `print` (a picture, else its color) laid on in order, each a little inside the last |
| `show_button` | false | the part `show` (`show_label`) plays the demonstration again |
| `lose` | none | B5's `lose` (`{ tries, errors, moves, time_ms, outcome }`); a wrong stone with `errors = 1` is a trap that loses |
| `needs` | none | what must be held for any button to take a press (`item:ID`, `tool:KIND`, a part; B3's gate); a button's own `needs` or `when` (a condition) gates it alone |
| `stages` | none | orders in turn, each `{ steps, light, outcome }` (or a list of steps): a stage done lights its `light`, raises `sequence_stage` (`{ stage }`) and runs its `outcome`; the part `stage` (`stage_shown`, default true) holds the stage. With a demonstration, each stage is shown as it begins (runners `show:K`), again after a wrong step, and on the Show part |
| `stage_wrong` | `stage` | after a wrong step: `stage` (the stages done stand, the stage begins again) or `first` (back to the first stage) |
| `goals` | none | with no `steps`: B5's goals in place of one order; with `slots`, the slot parts hold the steps placed as their values (`slot_count` slots) and are judged when full (`check`, default `on:sequence_full`: the event raised as the last slot fills); without slots, as they change |
| `playback` | false | the part `playback` (`playback_label`) plays back the steps taken so far, or after a wrong try the try's steps (with slots: the last order placed), each button lit and sounding its `note`, `playback_ms` apart (500); its value `played` lists the parts |

The demonstration (the runner `show`) plays as the puzzle opens unless `show = false`, again after each wrong try
(unless `show = false` or the puzzle is left on a wrong step), and on the Show part. The parts take no clicks while it
plays. Time limits stand still while words are shown.

The options join `sequence` through `R.kit.extend_preset` (Presets, above). Every part the three presets make is data
(the looks `pad_round`, `sequence_print`, `sequence_timebar` and the contract's `button_face`; no function), so a
detached puzzle is a base the editor keeps and plays the same.

### `simon`

The puzzle shows the first steps of an order on its pads, the player repeats them, and each round shows more, until
the whole order is repeated. The pads take clicks only while the player repeats.

| Option | Default | |
|---|---|---|
| `pads` | `red`, `green`, `blue`, `yellow` | ids, or `{ id, label, color, picture, x, y, w, h, ... }`; parts `pad:ID` (four in a square, else a row) |
| `sequence` | drawn by chance | the order (pad ids); else drawn from the kit's random numbers |
| `length` | 5 | the steps to repeat to win (by level) |
| `start_length`, `grow` | 1, 1 | steps in the first round; steps more each round |
| `stages` | 1 | so many runs in turn, each a new order (by level) |
| `step_ms`, `speedup_ms`, `min_step_ms` | 700, 0, 250 | the time a step is shown; less each round, never under the least (by level) |
| `between_ms` | 800 | the pause before each round is shown |
| `on_wrong` | `replay` | `replay` (the round shown again), `restart` (from the first round), `new` (a new order) |
| `wrong_text` | | said on a wrong pad |
| `round_shown` | true | the part `round`: value the round, label "R / N", value `order` the order (pad ids joined by commas) |
| `lose` | none | B5's `lose`: each wrong pad is a wrong try and an error |

### `rhythm`

A beat track: each beat's pad lights as its cue, and the player presses it on the beat. The part `track` shows the
beats coming toward a line, green when hit and red when missed.

| Option | Default | |
|---|---|---|
| `pads` | `1` to `4` (with a grid: `up`, `down`, `left`, `right`) | parts `pad:ID`, in a row near the bottom |
| `beats` | | in order: a pad's id, `{ at_ms, pad }`, or `-` (a rest); with a grid also `U`, `D`, `L`, `R` and `*` (any way) |
| `beat_ms`, `count_in_ms` | 800, 1000 | the time between beats (by level), and before the first |
| `window_ms` | 250 | a press this near its beat is a hit (by level) |
| `lead_ms` | `beat_ms` | how long the cue shows before its beat |
| `misses` | 0 | misses allowed (by level) |
| `extra` | `ignore` | `miss`: a press with no beat near is a miss |
| `keys` | none | `{ KEY = PAD }`: keys that press pads (with a grid, the arrow keys press the ways) |
| `grid` | none | a dance floor `{ rows, cols, cell_size, gap, x, y, walls, holes, dancer_color, dancer_label }`: the piece `dancer` steps a cell the way pressed, or to a cell beside it that is clicked |
| `start` | `1:1` | the dancer's first cell |
| `no_revisit` | true | a step onto a cell danced on in this routine (lit) is refused, and its beat missed |
| `fail_text` | "Too many beats missed." | said when the track ends with too many missed |
| `score_shown`, `track_shown` | true, true | the parts `score` (hits) and `track` (value: the time into the track, in tenths of a second) |
| `lose` | none | B5's `lose`: each miss is an error, each failed track a wrong try |

When the last beat is judged with no more than `misses` missed, the puzzle is solved; else it is a wrong try and the
track begins again, count-in first, once the words are read.

### Words

The manifest's `texts` replace any of: `show` ("Show"), `play` ("Play"), `score` ("Score: {score}"), `round`
("{round} / {length}"), `missed` ("Too many beats missed."), `right_places` ("{n} in the right place"), `stage`
("Stage {stage} / {stages}"), `play_back` ("Play back").

### Tests

`krolmeister-engine/tests/neo-kit-sequence`: the paving floor (`floor.txt`, a trap `floor_wrong.txt`, lost by two
wrong stones `floor_lose.txt`, a path of stones beside each other from the near row with a stone moved by the layout
`path.txt`), a rolling combination (`combo.txt`), order slots with marks and with a count (`slots.txt`,
`slots_count.txt`), levers and a dial (`levers.txt`), chords (`chords.txt`), two orders each lighting a lamp
(`answers.txt`), a printing press with a score (`press.txt`), a step time limit (`hurry.txt`), the demonstration and
a Show part (`shown.txt`), simon to level 3 (`simon.txt`), lost (`simon_lose.txt`) and on the hard level with a pad
moved (`simon_hard.txt`), a rhythm of eight beats by pads and keys (`rhythm.txt`), let pass (`rhythm_miss.txt`), and
dance steps on a grid (`dance.txt`, and `dance_hard.txt`: a refused step back fails the routine); steps within ranges
of time (`ranged.txt`, too soon and too late `ranged_wrong.txt`) and of a part's value (`ranged_part.txt`); buttons
that need a tool held (`prints.txt`, pressed without it `prints_wrong.txt`, every button needing one and a button
moved `prints_all.txt`); stages in turn (`stages.txt`, a wrong step in the second `stages_wrong.txt`, each stage
shown, an outcome, and back to the first `stages_shown.txt`); goals in place of one order (`rules.txt`, broken
`rules_wrong.txt`, neighbors differing with a playback of the wrong order `rules_pairs.txt`); a playback of the steps
as set (`music.txt`, after a wrong step `music_wrong.txt`).

For the solver (`solve`): the widened `sequence` takes its order (or each answer's order) as the player does: buttons
and stones clicked, controls clicked round to their values, chords' keys then Play, ranges waited or clicked into, after
the demonstration; with goals in place of an order, each filling of the slots tried by playing. `simon` and `rhythm` are
played (R.solver.play_out): the next pad while the pads take clicks; each beat's pad as it comes. Its handlers read the
puzzle's own state (`p.state.seq`), so a puzzle put back by the solver plays on.

## Arranging (P4, `23_preset_arrange.lua`)

Seven presets over the base: `zones`, `balance`, `levels`, `sums`, `strands`, `pouring` and `stacks`, each with
`about`, `player`, `examples` and `start` for the editor's puzzle types page, and a `help` line on every option (its
own, else its label). Runs of several numbered cells dragged in as one piece to row and column totals are
`packing`'s `row_totals` and `col_totals` (P5). Each expands
into structures (B2: slots, trays, grids, stacks, tracks, pages), takes (pick, drag and drop, B3) and goals, so
`layout`, looks, `levels`, the services and `R.kit.detach` work on them as on any kit puzzle.

### What every arranging preset takes

| Option | What |
|---|---|
| `check` | when goals are judged (B5; each preset has its default) |
| `goals` | goals in place of the preset's |
| `answers` | more answers, after the preset's (`{ id, goals, outcome }`) |
| `lose`, `progress`, `reset`, `wrong_on` | B5's |
| `keep` | false; true: the arrangement is kept as it is on leaving and found again on opening |
| `structures`, `takes`, `effects`, `runners` | more of each, after the preset's |

Every part the presets make is data: buttons take the contract's look `button_face`, parts that only take clicks
are `inert`, and the Weigh button, the jugs, taps and drain, and the crane's controls act through their `press`
events, so a detached puzzle plays the same.

Pieces are given as a kind's name alone, or `{ id, kind, label, color, value, weight, at, item, needs, page,
picture, looks, values }` (ids `piece:N` where none is given). A piece with `needs` moves only while that is held; an
`item` piece counts only while that inventory item is carried. `move_by` is `both` (a click picks a piece up and a
click puts it down, or a drag carries it), `click` or `drag`.

### `zones`

For the solver (`solve_moves`, every arranging preset that places pieces: zones, balance, sums, stacks): a piece and a
place at a time (R.kit.solve_placing); a belt waited a step at a time.

Pieces put into zones (`zone:ID`, slots), from a tray (`tray`) or a shelf (`start = "shelf"`, `shelf:N`).

| Option | Default | |
|---|---|---|
| `zones` | | each `{ id, x, y, w, h, label, color, picture, recipe, piece, pieces, sort, match, accepts, capacity, group, page, consume }`: `recipe` (`{ KIND = count }`, exactly), `piece` (one piece, an id or a kind; capacity 1), `pieces` (ids or kinds, any order), `sort` (the kinds or ids it takes) and `match` (`{ name, value }` or `{ name, min, max }`, or a list); `consume`: pieces put there are used up and counted toward its recipe |
| `zone_size` | 120 | a zone's size when it gives none (in a row across the middle) |
| `regions` | | overlapping bins: the zones are bins (their `sort` and `match`), the regions the places (`region:ID`: `{ id, x, y, w, h, in }`); a piece is right in a region when it meets exactly the bins the region is in |
| `pieces`, `start`, `tray`, `move_by` | | the pieces, where they start (`tray` or `shelf`) and the box they start in |
| `sources` | | sources of copies (`{ id, kind, count, label, color, x, y, w, h, needs, piece }`): a click gives a copy, `copy:SOURCE` |
| `use_items` | false | inventory items placed are used up on solving |
| `trash` | | `{ x, y, w, h, label }`: a piece put in `trash:1` goes back |
| `place_all` | false | every piece must be in a zone |
| `order` | | `{ by, dir }`: the zones in order by a value of their pieces (`up` or `down`) |
| `arrangements` | | outcomes by arrangement (`{ id, zones = { ZONE = piece, pieces or recipe }, outcome, again }`), judged in order on Try |
| `group_outcomes`, `lock_done` | | an outcome as each group of zones comes right; a group that is right keeps its pieces |
| `marks` | true | zones that are right are marked |
| `clues`, `log` | | the clue log's lines; its box and `title` (part `log`) |
| `pages` | | pages (names): zones, pieces and sources name theirs (tabs) |
| `belt` | | a belt the pieces ride one at a time (`{ count, x, y, points, place_size, step_ms, miss }`; `miss`: `back`, or `error`) |
| `budget` | | below |

**A budget.** `budget = { limit, min, name, zones, over, over_text, shown, label, x, y, w, h }`: the value `name`
(default `value`, a price) of every piece in the zones `zones` names (default every zone) is added up. The goal holds
only with the spending at most `limit` and at least `min` (a `min` makes the budget a rule of its own). `over`:
`refuse` (the default: a piece that would take the spending over `limit` goes back, and `over_text` is said) or
`allow` (it stays, and the goal waits). The readout `budget` (`shown`, default true; its box) holds the spending as
its value and shows `label` (default `{spent} / {limit}`; also `{left}`). Pieces used up in a zone are not counted.

Its goal kind is `zones_hold` (`zones`, `regions`, `rules`, `pieces`, `all_placed`, `places`, `order`, `budget`).
Default `check`: `every_change`, or `try` with arrangements.

### `balance`

Pans, trays or platforms weighed against each other or against targets (parts `pan:ID`, places), a tray, a `bin`.

| Option | Default | |
|---|---|---|
| `pans` | | `{ id, x, y, w, h, side = left or right, target, accepts, capacity, label, color }` |
| `pieces`, `weight` | , 10 | the pieces (with `weight`), and a piece's weight when it gives none |
| `tray`, `move_by`, `use_items`, `bin` | | as for zones (`bin:1` sends pieces back) |
| `goal` | `level` | `level` (the sides weigh the same; `use_all`: every piece on a pan), `targets` (each pan its `target`), `odd` (the odd one found) |
| `tolerance` | 0 | |
| `show_weights` | false | each pan shows what it holds |
| `beam` | | the beam's box; false: none |
| `weigh_button`, `weigh_label`, `weigh_box` | for `odd` | the scale moves only when `weigh` is pressed (its values `count` and `left`; the event `weigh`) |
| `odd`, `odd_dir`, `odd_by` | `random`, `random`, 1 | the odd piece (an id, or drawn by chance), heavier or lighter, by how much |
| `weighings` | 0 | weighings allowed (0: any); `limit_outcome`: what weighing past them does |
| `say_which` | false | two answer places, heavier and lighter; else one `answer` place |

### `levels`

For the solver (`solve`): switches chosen so every bar meets its target, arrows clicked so many steps, held bars held so
long by their rate; then Try.

Bars set to targets (parts `bar:ID`), judged by a test (right, close, a results row).

| Option | Default | |
|---|---|---|
| `bars` | | `{ id, x, y, w, h, min, max, step, start, target, tolerance, label, color, picture, looks }` |
| `control` | `arrows` | `arrows`, `click` (top half up, bottom down), `drag`, `hold` (filled while held: `hold_rate` a second; let go: `hold_release` `keep` or `drain`, `drain` a second), `switches` |
| `min`, `max`, `step`, `start`, `bar_w`, `bar_h` | 0, 10, 1, 0, 60, 200 | each bar's when it gives none |
| `numbers` | true | values written on the bars |
| `switches` | | `{ id, x, y, w, h, label, adds = { BAR = n } }` |
| `tolerance` | 0 | how close is right |
| `results`, `result_words` | true | a wrong test marks each bar and says higher, lower or right |
| `closeness`, `close_at`, `close_text` | false, 80 | a readout of closeness (0 to 100); a wrong test that is close says `close_text` |
| `test_label`, `test_sound` | | the test control's word; a sound played as a test is judged |

### `sums`

Values in groups reaching totals, on a grid (`cell:R:C`).

| Option | Default | |
|---|---|---|
| `grid` | | `{ rows, cols, cell_size, x, y, holes }` |
| `mode` | `place` | `place` (pieces placed in cells), `set` (cells set by clicks through `choices`), `switch` (cells opened and shut; `count`: those `open` or `shut` count), `flaps` (hinged numbered flaps flipped over, below) |
| `hinges` | | flaps: each cell's hinge side, rows of `N`, `E`, `S`, `W` (or `up`, `right`, `down`, `left`; `.` none: that flap does not flip); per level |
| `values`, `fixed` | | each cell's value (rows of numbers); cells given and fixed (`R:C`) |
| `choices` | 1 to 9 | the values a cell is set to, in turn |
| `pieces`, `tray`, `move_by` | | pieces to place (numbers, or `{ value, label, kind, color }`) |
| `row_totals`, `col_totals` | | each row's and column's total (false: none) |
| `groups` | | more groups (`{ id, parts, total, x, y }`; readouts `sum:ID`) |
| `distinct`, `filled` | false, false | no value twice in a group; every cell of a group holds a value |
| `readouts`, `marks` | true, true | each group's sum shown beside it; groups at their totals marked |

With `mode = "flaps"`, each cell holds a numbered flap (its `values` number) hinged on a side. A press on a cell
takes the flap on top there: a flap at home flips over onto its hinge neighbor and lies on top there; a flap lying
away flips back home and lies on top there, so the last one on comes back first. A cell shows the number of the flap
on top, and counts its own number only while its own flap is home and on top (else 0). This is the effect
`flap_over` (any `make` may use it): a place's values `stack` (the flaps on it as their homes' `R:C`, the top last),
`own` (its flap's number), `hinge`, `top`, `covered` (its top flap is another's; looked by `by_covered`) and
`value` (what sums read); options `parts` (`cell:*`), `on` (press), `prefix` (`cell`); each flip raises `flipped`
({ from, to }).

### `strands`

Beads strung from bins onto strands to match designs.

| Option | Default | |
|---|---|---|
| `strands` | | `{ id, length, design = kinds, x, y, dir = row or column }` |
| `bins` | | bins of beads (`{ id, kind, color, label, count, x, y, w, h, picture }`), sources of copies |
| `beads` | | beads already strung (`{ id, kind, color, label, at }`) |
| `bead_size` | 44 | |
| `in_turn` | true | beads go on at the strand's end and come off from it |
| `move_by` | `click` | |
| `any_order`, `reverse_ok` | false, false | designs met by the strands in any order; a design read either way |
| `by` | `kind` | the bead's value compared |
| `verdict` | `right` | what a wrong try says: `right` (the game's words), `close` (`close_text` from `close_at`, a share), `count` (`count_text`: "{n} of {total} are right.") |

### `pouring`

Containers of set sizes (parts `jug:ID`) poured into each other: a click picks one, a click on another pours as
much as it takes; taps (`tap:ID`) fill one, a `drain` empties one.

| Option | Default | |
|---|---|---|
| `containers` | | `{ id, size, start (an amount or { LIQUID = amount }), liquid, x, y, w, h, label, color, picture }` |
| `taps`, `drain` | | `{ id, liquid, x, y, w, h, label }`; `{ x, y, w, h, label }` |
| `liquids`, `liquid` | , `water` | liquids and their colors (`{ id, color }`); the liquid when none is named |
| `unit_h`, `numbers` | 24, true | a container's height for each unit of its size; amount and size written under each |
| `target`, `target_in` | , `any` | the amount wanted, and the container that must hold it |
| `targets`, `mix` | | an amount for each container (`ID = amount`); a mix for each (`ID = { LIQUID = amount }`) |
| `tolerance` | 0.001 | |

### `stacks`

Pieces moved one at a time between stacks (`stack:ID`) under a rule, by hand or by a crane.

| Option | Default | |
|---|---|---|
| `count`, `stacks` | 3 | how many stacks; or their boxes (`{ id, x, y, w, h, accepts, capacity }`) |
| `stack_w`, `stack_h`, `piece_h` | 150, 200, 26 | |
| `rule` | `smaller_on_larger` | `any`, `smaller_on_larger`, `same_kind` |
| `discs`, `pieces` | 3 | discs on the first stack when no pieces are given; else `{ id, size, kind, label, color, at }`, bottom first |
| `move_by` | `click` | |
| `goal` | `move_all` | `move_all` (every piece onto `to`, default the last stack), `order` (a stack in `order`, bottom first, by ids or by the value `order_by`), `take_out` (the piece `item` taken out to `out`) |
| `crane` | | a crane moves the pieces instead (`{ y, reach = { first, last }, start, claw_w, claw_h, grab_label }`): parts `crane:left`, `crane:right`, `crane:grab` |

### Tests

`krolmeister-engine/tests/neo-kit-arrange`: zones by recipe with a source, a tool and a trash (`zones.txt`), seats
from a clue log on Try (`zones_seats.txt`), sorting in groups (`zones_sort.txt`, moved `zones_sort_moved.txt`),
overlapping bins (`zones_venn.txt`), a belt (`zones_belt.txt`), an outcome per arrangement (`zones_trap.txt`), a
shelf in order of weight (`zones_books.txt`), dress-up on pages (`zones_dress.txt`), a budget met
(`shop.txt`), a piece refused over it (`shop_over.txt`) and allowed over it on one zone of two by another value with
the readout moved (`shop_allow.txt`); balance (`balance.txt`, `balance_targets.txt`, `balance_odd.txt`,
`balance_odd_hard.txt`), levels (`levels.txt`, `levels_hold.txt`, `levels_switches.txt`,
`levels_switches_hard.txt`), sums (`sums.txt`, `sums_lids.txt`, `sums_pair.txt`; flaps: `sums_flaps.txt` solved,
`sums_flaps_lose.txt` a flap covering another and taken back, lost by moves, `sums_flaps_stack.txt` two flaps on
one cell taken back last first, totals by level, a cell moved), strands (`strands.txt`,
`strands_kept.txt`), pouring (`pouring.txt`, `pouring_mix.txt`) and stacks (`stacks.txt`, `stacks_crane.txt`,
`stacks_hard.txt`, `stacks_order.txt`); `probe.txt` gives the kitchen's parts as it opens.

## Sliding and moving (P6, `25_preset_sliding.lua`)

For the solver: `slide` searches (`solve_moves`: `R.kit.solve_placing` with its `slide` take's drags, each piece
and each cell also clicked alone; with `follow`, each piece drawn by the pointer along open cells to each cell it can
reach, the item it needs taken in hand first; `solve_state`: what lies where, the parts' own values, the stage, the floor
symbols spent and the moves, tries and errors counted, its undo history left out), and plays each state again
from the start (`solve_replay`).

Five presets: `slide`, `push`, `pegs`, `shift_rows` and `letter_strip`. Each board is given as text rows, one
character a cell (a list of texts, or one text with a line a row). Every preset expands into a grid (`board`) whose
pieces are the board's characters, with takes, effects and goals; a detached puzzle plays the same.

Default looks follow the game's theme (R.theme): Undo, the arrows, pistons, ring and line buttons are drawn as the
theme's buttons (look kind `button_face`), the stage readout on `raised` with `text`; pieces and cells keep their
sketch colors. A part's own color wins.

### What every preset shares

| Option | Default | What |
|---|---|---|
| `cell_size`, `spacing` | 60, 4 | a cell's size and the space between cells (points) |
| `x`, `y` | the middle | the board's top left; the layout's entry `board` (`{ x, y }`) moves the whole board there (cells, pieces, walls, blocks' bounds and the goals with it) |
| `key` | | the pieces of characters: `{ [CH] = { kind, label, color, picture, frame, looks, angle, w, h } }` |
| `moves` | 0 | moves allowed (0: any); the puzzle is lost (and reset) as the last is spent; per level |
| `count_moves` | `slide` | `slide`: a piece sliding over several cells, or a line of pieces pushed, is one move (the event `slid` is counted in place of each piece's `move`); `cell`: every cell a piece passes counts |
| `tries` | 0 | wrong tries allowed (a fall that counts one, `fall_wrong`; 0: any); per level |
| `undo` | 0 | moves that may be taken back with the Undo button `undo` (-1: any; 0: no button); per level |
| `undo_label` | Undo | the button's label |
| `undo_to` | `move` | `stage`: Undo puts the board back as it was when the last stage was reached (as it began, before the first) |

Every preset has words for the editor's puzzle types page (`about`, `player`, `examples`, `start`), and every option
a `help` line.

A piece's kind, value and label are its character. Its id is `piece:CH` for a letter or digit found once on the
board, else `piece:pN` (N counted in reading order). Cells are `cell:R:C`. The arrows round a board are
`arrow:up`, `arrow:down`, `arrow:left` and `arrow:right`; each holds its `dir` value, and the keyboard's arrows press
them (`keys`, default true).

### `slide`

| Option | Default | What |
|---|---|---|
| `mode` | `tiles` | `tiles`, `ice`, `tilt`, `figure`, `place`, `pushed`, `blocks` or `rings` |
| `board` | `123`, `456`, `78.` | the board; per level |
| `goal` | | the board wanted (`?` any); per level. `tiles` without one: the board as given |
| `shuffle` | 0 | `tiles`: random moves into the gap as the puzzle opens and resets, so the board stays solvable; per level |
| `line` | false | `tiles`: a tile in line with the gap moves the tiles between too |
| `empty`, `hole`, `wall` | `.`, space, `#` | an empty cell, no cell, a wall |
| `exit` | `O` | `tilt`: an exit cell; `blocks`: the cell `R:C` the block's front must reach (default the last of its row, or column) |
| `out` | | `tilt`: the kinds that must leave (none: every piece, when there are exits) |
| `steps` | 0 | `tilt`: the most places a tilt moves a piece (0: until stopped); per level |
| `target` | `A` | `blocks`: the block that must get out |
| `rings` | | `rings`: `{ { cx, cy, r, count, start_angle }, ... }` |
| `figure` | `@` | `figure`: the figure's character (its piece `piece:me`) |
| `carry` | | `blocks`: the blocks that may be lifted and set down elsewhere (their characters; `*` any) |
| `carry_turn` | true | `blocks`: a lifted block clicked again turns a quarter where it lies |
| `stages` | | boards reached in turn, each text rows or `{ rows, lock }`; per level |
| `lock` | `none` | `right`: a piece that comes onto its place in the board wanted (`goal`, else the last stage) locks there |
| `fall` | `none` | `wrong`: a piece put on a place where the board wanted has another falls; `loose`: a piece with nothing under it falls down |
| `fall_to` | `home` | `off`: a wrong piece falls off the board |
| `fall_wrong` | false | a fall counts a wrong try (lost after `tries`) |
| `spin` | | pieces that turn a quarter (their characters; `*` any), their value `angle` |
| `spin_by` | `click` | or `right_click` |
| `pistons` | `none` | `rows`, `cols` or `both`: pistons at both ends of every row or column |
| `piston_lines` | | or these ends only: `row:R:left`, `row:R:right`, `col:C:top`, `col:C:bottom` |
| `piston_reach` | 0 | places a piston reaches along its line (0: the whole line) |
| `piston_chain` | 8 | the most pieces pushed ahead of the first |
| `piston_slide` | false | pushed pieces slide on until stopped |
| `flow` | false | a path joined through the pieces' pipe kinds (B4's `flow`) from `sources` to `targets` (selectors) |
| `doors`, `floor`, `visit`, `figure_values`, `hold_ms` | | `figure`: as `push`'s |
| `walls` | | walls between cells, as the grid's `walls` (sides `R:C:n`, pairs, or text rows); nothing slides, steps or follows across them; drawn as lines; per level |
| `follow` | false | `tiles`, `ice`: a piece held down follows the pointer through open cells (the effect `follow_pointer`) instead of sliding |
| `needs` | | the pieces move only while this is held (`item:ID`, `tool:KIND`, or a part): a magnet in hand |

`stages`, `lock`, `fall`, `spin`, the pistons and `flow` work in every grid mode (`tiles`, `ice`, `tilt`, `figure`,
`place`, `pushed`).

What the player does, by mode:

- **`tiles`**: clicks a tile beside the gap (or drags it) and it slides in. Solved when the board reads as `goal`.
- **`ice`**: drags a piece; it slides that way until a wall, an edge or another piece stops it.
- **`tilt`**: presses an arrow; every piece slides that way until stopped, those nearest that side first, and a
  piece that comes onto an exit leaves the board. Solved when the pieces that must leave are gone, and the board
  reads as `goal` if one is given.
- **`blocks`**: each run of one letter is a block (`block:CH`), sliding along its length (a block of one cell, both
  ways). A click moves it one cell, the first way it can go; a drag moves it as far as dragged. Walls are `wall:N`.
  Solved when `target` reaches `exit` (its value `x`, or `y` for a block standing up). With `undo`, Undo puts a
  slid, carried or turned block back too.
- **`rings`**: places stand round circles (places of rings that meet are shared). `board` and `goal` are one row,
  a character a place in order (`cell:N`). The buttons `ring:N:cw` and `ring:N:ccw` turn a ring one place.
- **`figure`**: one figure moves by the arrows, the keyboard's arrows or a click on a cell beside it, and slides
  that way until a wall, a closed door, another piece or the edge stops it, over floor symbols (as `push`'s).
  Solved when the board reads as `goal` (the figure's character where it must end) and every `visit` symbol is
  passed.
- **`place`**: pieces are dragged to any empty cell. Solved when the board reads as `goal`.
- **following** (`follow`): a piece held down steps into the cell under the pointer whenever that cell is beside its
  own, empty and not across a wall, and so follows the pointer round corners (a metal piece drawn by a magnet).
- **`pushed`**: pieces move only by the pistons (and turn, with `spin`).
- **carrying** (`blocks` with `carry`): a click on a block of those kinds lifts it (`selected`); a click on it again
  turns it a quarter where it lies (`carry_turn`; else it is set down); a click on a cell (`cell:R:C`) sets it down
  with its top left there. A block goes only where it fits (in the board, over no wall or block). Its value
  `turned` is true while it stands the other way, and it then slides the other way. Dragging still slides a block
  along its length. Solved when `target` covers `exit` (default: the last cell of its row, or of its column).
- **stages**: as the board reads as the next of `stages`, that stage is reached: the part `stage` shows the number
  reached, `stage` is raised, and a stage `{ rows, lock = true }` locks the pieces on the places it names. Solved
  when every stage is reached (and the board reads as `goal`, when one is given). With `undo_to = "stage"`, Undo goes
  back to the last stage reached.
- **locking** (`lock = "right"`): a locked piece shows `correct`, its value `locked` is true, and no take, tilt,
  ring, piston or push moves it again.
- **pistons**: a piston `piston:LINE` stands at a line's end; pressed, it pushes the first piece it meets along the
  line one place on, with the pieces ahead of it, if there is room. A wall (`#`) or a locked piece stops it.

### `push`

A figure walks a board pushing boxes onto goals. `board` (per level) uses the usual signs: `#` a wall, `@` the
figure (`piece:me`), `$` a box (`box:N`), `.` a goal, `*` a box on a goal, `+` the figure on a goal, a space or `-`
floor. The figure moves by the arrows, the keyboard, or a click on a place (or a box) beside it. Solved when every
goal holds a box.

| Option | Default | What |
|---|---|---|
| `chain` | 1 | the most boxes pushed at once; per level |
| `ice` | false | the figure slides on until stopped |
| `chaser` | none | a character for chasers (`chaser:N`): after each move each steps toward the figure along a free way, and the puzzle is lost when one reaches it |
| `chase_steps` | 1 | chasers' steps a move; per level |
| `keys` | true | the keyboard's arrows move the figure |
| `goal_color` | teal | the goal cells' color |
| `shape` | `square` | `hex`: hexagons, pointed at the top, rows 2, 4... shifted half a cell right; six ways (e, w, ne, nw, se, sw), six arrows (`arrow:e`...), the keys Q, E, A, D, Z and C (and the arrows left and right) |
| `exit` | | an exit character: solved when the figure stands on an exit (and every goal holds a box, when there are goals) |
| `doors` | | door characters, `{ [CH] = { open, opens_for, near, close_ms } }`: pieces `door:N` that stand closed (stopping the figure and boxes); `open = true`: open as the puzzle begins; `opens_for = { name = value or { values } }`: the door stands open while the figure's values match (a name left out, or the value `*`, takes any), with `near = true` only while the figure is also on its place or beside it, and when that stops holding it closes `close_ms` later (0: at once), once its place is empty; it raises `door` (`{ open }`) as it opens or closes |
| `floor` | | floor symbols, `{ [CH] = { ... } }`, each acting as the figure passes over it (`on = "pass"`) or comes to rest on it (`on = "stop"`): `stop` (it stops there), `turn` (`left`, `right`, `back` or a way: it goes on that way), `toggle`, `open`, `close` (door characters), `set` (`{ name = value }`: values given to the figure, such as a creature or a color, which doors' `opens_for` read), `lose`, `once` (only the first time) |
| `visit` | | floor symbols that must all be passed over (a place passed holds `visited`, and shows lit) |
| `figure_values` | | the figure's values at the start (`{ name = value }`), set again as the puzzle resets (values a floor symbol set are cleared then); shown by the figure's looks by value |
| `hold_ms` | 0 | an arrow button or arrow key held moves the figure again every so long (0: once a press); with `ice = false` the figure steps a cell at a time while it is held |

On hexagons and on graphs the figure, its chasers and the boxes move along the structure's own ways.

A figure that carries values and doors that open for them: `ice = false`, `hold_ms = 200` (it steps while an arrow
is held), `figure_values = { creature = "star", color = "blue" }`, floor symbols `{ c = { set = { color = "red" } } }`
and doors `{ D = { opens_for = { creature = { "star", "fish" }, color = "red" }, near = true, close_ms = 500 } }`.
The same `doors`, `floor`, `figure_values` and `hold_ms` work on `slide`'s figure mode.

### `pegs`

Peg solitaire. `board` (per level): `o` a peg (`peg:N`), `.` an empty hole, a space no hole; the default is the
English board. A click on a peg chooses it (again: no longer chosen); a click on an empty hole two away, in a line
across another peg, jumps it there and takes the one between off the board.

| Option | Default | What |
|---|---|---|
| `left` | 1 | pegs to be left; per level |
| `at` | | the last peg's hole, `R:C` |
| `diagonal` | false | jumps across corners too |
| `lines` | | more lines for any board: `{ { from, over, to }, ... }` (`R:C` or place ids; either way) |
| `stuck` | none | `lose`: a board with no jump left is lost |
| `peg`, `empty` | `o`, `.` | the characters |

### `shift_rows` and `letter_strip`

Rows, columns or both shift one place at a press of the buttons at their ends: `shift:row:R:left`,
`shift:row:R:right`, `shift:col:C:up`, `shift:col:C:down`. `letter_strip` is the same over letters, with words to
spell.

| Option | Default | What |
|---|---|---|
| `board` | `ABC`, `BCA`, `CAB` (`letter_strip`: `CAD`, `AOT`, `TGG`) | per level |
| `goal` | | the board wanted (`?` any); per level |
| `shift` | `rows` (`letter_strip`: `cols`) | `rows`, `cols`, `both` or `none` |
| `wrap` | true | off one end, on at the other; `false`: a line moves only into an empty end |
| `side` | false | lines shift through one spare place beside the board (`side:1`): the piece pushed off goes there, and the spare comes in at the other end |
| `side_piece` | | the spare place's piece (a character; its id `piece:side`) |
| `same` | none | `cols` or `rows`: each column (or row) holds one kind |
| `flow` | false | a path joined through the pieces' pipe kinds (B4's `flow`, the kinds from `key`), from `sources` to `targets` (selectors) |
| `empty`, `hole` | `.`, space | an empty cell, no cell |
| `words` | | `letter_strip`: the words the lines must read, in order (`""`: any); per level |
| `spell` | `rows` | `letter_strip`: the lines that spell, `rows` or `cols` |
| `swap` | none | `letter_strip`: a letter chosen, then another within the same `col` or `row` (or `any`), and they change places (also into an empty cell) |

### Effects and goals of this file

They are kinds like the base's, open to any `make` puzzle.

| Effect | What happens | Options (defaults) |
|---|---|---|
| `cycle_places` | what lies along `places` moves `by` places on | `on` (press), `from`, `places` (a list, in order), `by` (1; negative back), `wrap` (true; else the move needs an empty end), `of` (pieces; values), `name` (value) |
| `tilt` | every piece slides one way until stopped; exits take pieces off | `on`, `from`, `dir` (the event's, else the part's `dir` value), `grid`, `fixed` (`#`: kinds that stay), `exits`, `exit_kinds`, `steps` (0) |
| `walk_push` | the figure goes one place (as the part pressed points, or to the place clicked beside it), pushing what is ahead (B4's push) | `on`, `from`, `mover` (`piece:me`), `dir`, `chain` (1), `walls` (`#`), `grid`, `ice` (false), `chasers`, `chase_steps` (1), `catch` (lose; none) |
| `peg_jump` | a peg chosen jumps across another into an empty place | `on`, `from`, `pegs` (`peg:*`), `grid`, `prefix` (cell), `diagonal`, `lines`, `stuck` (none; lose) |
| `swap_places` | a piece chosen and another change places | `on`, `from`, `pieces` (`piece:*`), `within` (any; row; col), `empty` (true: a chosen piece may go to an empty place) |
| `slide_shuffle` | random moves into empty places as the puzzle opens and resets | `moves` (30), `grid`, `pieces`, `fixed` |
| `undo_moves` | the pieces put back as before the last move (or as the last stage was reached) | `on`, `from`, `limit` (-1: any), `to` (move; stage), `free` (a selector: parts placed by x and y, such as blocks, whose places and turns are kept and put back too) |
| `follow_pointer` | a piece held down steps into the cell under the pointer when it is beside its own, empty and not across a wall | `pieces` (`piece:*`), `grid` (board), `needs` (what must be held), `diagonal` (false) |
| `piston` | the first piece along a line from `start` (else the part's `start` value) pushed one place along `dir` (else its `dir` value), with the pieces ahead | `on`, `from`, `start`, `dir`, `reach` (0: the whole line), `chain` (8), `walls` (`#`), `slide` (false) |
| `stages` | boards reached in turn: each kept for an undo, its number shown on `show`, `stage` raised, pieces locked with `lock` | `stages` (text rows, or `{ rows, lock }`), `show` (stage), `prefix`, `read`, `any`, `empty` |
| `lock_right` | a piece on the place the board wanted names for it locks there | `rows`, `pieces` (`piece:*`), `prefix`, `read`, `any`, `empty` |
| `fall_wrong` | a piece put on a place the board wanted names for another falls home (or off); `fall` raised | `on` (move), `from`, `rows`, `pieces`, `to` (home; off), `wrong` (false: a wrong try), `prefix`, `read`, `any`, `empty` |
| `carry_block` | a block lifted, turned and set down on a cell where it fits | `on`, `from`, `blocks` (`block:*`), `carry` (`*`), `turn` (true), `cells` (cell), `x`, `y` (cell 1:1's top left), `pitch`, `margin` |

`walk_push` also takes `diagonal` (a click across a corner moves that way), `symbols` (`{ [place] = CH }`), `floor`,
`doors`, `figure_values` and `hold_ms` (as `push`'s; `hold_ms` repeats while the pointer holds one of its `from` parts
that has a `dir` value), and moves along any structure's ways (`dir` may be a hex way). `tilt` and `cycle_places`
leave a locked piece where it is (a ring or a line holding one does not turn).

A chosen piece shows `selected`.

| Goal | Holds when | Keys |
|---|---|---|
| `board_reads` | the board reads as text rows, or each line holds one kind | `rows` (`?` any, `empty` an empty cell), or `line` (one text over `structure`'s places in order); `prefix` (cell), `read` (value: what a cell reads as is its top piece's value, else its kind, else the cell's own value), `same` (none; rows; cols) |
| `pieces_left` | so many pieces are left on the board | `count` (1), `kinds`, `pieces` (a selector), `at` (the last one's place), `structure` |
| `stages_done` | so many stages reached | `count` (1) |
| `covers` | a part's box (where it lies now) covers a point | `part`, `x`, `y` |
| `passed` | every floor symbol of `chars` passed over | `symbols` (`{ [place] = CH }`), `chars` (none: all) |
| `on_place` | pieces on any of the places | `pieces` (piece:me), `places`, `count` (1) |

The events added are `stage`, `lock`, `fall`, `floor` (`{ symbol }`, as a floor symbol acts), `door` (`{ open }`, as
a door with `opens_for` opens or closes) and `slid`: in a puzzle
whose `lose.moves_on` names it, the pieces moved by one action of the player (a slide over several cells, a line
pushed) raise one `slid` on the next frame, so that a move limit counts slides.

### Tests

`krolmeister-engine/tests/neo-kit-sliding`, boards at (100, 100):

- `slide`: `tiles.txt` (solved), `tiles_moved.txt` (a cell moved by the layout), `tiles_line.txt`,
  `tiles_shuffle.txt`, `ice.txt`, `tilt.txt`, `tilt_lose.txt` (lost by moves), `blocks.txt`, `rings.txt`, `rings2.txt`
  (two rings sharing a place);
  - stages: `stages.txt` (Undo back to the stage), `stages_lock.txt`;
  - locking: `lock.txt` (a locked tile refuses a click), `lock_place.txt`;
  - carrying: `carry.txt` (a block that may not be lifted; one lifted, turned, set down), `carry_noturn.txt` (set
    down where it does not fit, refused);
  - falling: `fall.txt` (a wrong piece falls home), `fall_lose.txt` (lost by tries), `fall_off.txt`, `fall_loose.txt`;
  - pistons and turning: `pistons.txt`, `pistons_lose.txt` (a push refused by a wall, lost by moves),
    `pistons_slide.txt`, `spin_flow.txt` (pipes turned until the path joins);
  - one figure: `figure.txt` (a door stops it, a switch opens it), `figure_lose.txt` (a hole), `figure_turn.txt` (a
    floor arrow and a stop pad);
  - `blocks_undo.txt` (a block's slide taken back), `blocks_board.txt` (the board moved by the layout's `board`),
    `ice_moves.txt` (a slide over two cells is one move), `ice_cells.txt` (`count_moves = "cell"`: lost), `magnet.txt`
    (a piece follows the pointer through open cells while the magnet is held; a wall refuses it);
  - doors for the figure's values: `doors.txt` (`push`: blue, the door stays shut; made red by a symbol, it opens
    only beside it and closes 500 ms after it leaves; through to the exit), `doors_reset.txt` (opened again, the
    figure blue and the door shut once more), `doors_held.txt` (an arrow held, and an arrow key held, step on every
    200 ms and stop when let go), `doors_any.txt` (`slide` figure mode on ice: a door for fish or crabs of any color,
    opened by a symbol on the way);
- `push`: `push.txt` (by a click and by arrows; a wall refuses a move), `push_lose.txt`, `push_ice.txt`,
  `push_chase.txt` (caught), `push_undo.txt`; on hexagons `hex.txt` (a click, an arrow, a key), `hex_chase.txt`
  (caught on ice), `hex_ice.txt` (to an exit);
- `pegs`: `pegs.txt` (a jump that is not one refused), `pegs_stuck.txt`, `pegs_diagonal.txt`;
- `shift_rows`: `shift.txt`, `shift_lose.txt`, `shift_side.txt`;
- `letter_strip`: `strip.txt`, `strip_swap.txt` (a swap across columns refused), `strip_cols.txt`.

## Networks and paths (P7, `26_preset_networks.lua`)

For the solver: `connect`, `beams` and `gears` search with `R.kit.solve_placing` (a loose piece onto each place,
clicked or dragged, at the place's middle where it takes no click; every other part clicked); `untangle` gives its
answer (a round through every point along the lines, the points dragged onto a circle in that order); a `graph`
structure's `path` goal is answered by `R.kit.solve_path`. The effect `path_runs` keeps its runs in the puzzle's own
state (`p.kit.fx.path_runs`), so that a puzzle put back as it was plays on the same.

Eight presets: `toggles`, `connect`, `beams`, `gears`, `graph_path`, `dots`, `untangle` and `walkers`. Each expands
into the base (a grid, a graph or slots; takes; effects; goals; runners), so a detached puzzle plays the same. The
file also adds a goal kind (`route_match`), effect kinds (`exclusive`, `begin_again`) and a runner kind (`walkers`),
which any `make` puzzle may use. Every preset's base is data (no Lua functions), so the editor can detach it.

Default looks follow the game's theme (R.theme): Clear and Go are the theme's buttons (`button_face`), the chain meter
is on `raised` with `text`, a gear under the pointer is edged in `mark`, and labels on gears are `scene_text` in
`text_body`; board colors (`colors`) stay the maker's. A part's own color wins.

Effect kind `begin_again` (`on`, default `{ "press" }`; `from`, a selector): one of its events on a part `from` names
begins the puzzle again, as a reset does. The `clear` part of `graph_path` and `dots` is a `press` take with this
effect (`from = "clear"`).

### What every preset shares

Every preset here takes the rule keys of B5 as options, passed on to its `make` form: `check` (default
`every_change`; `try` makes a test run with a Try part), `goals` (in place of the preset's own), `answers`, `lose`
(joined with the preset's own lose rule), `progress`, `reset` and `wrong_on` (joined with the preset's). It also
takes `more_structures`, `more_takes`, `more_effects` and `more_runners`, added after the preset's own.

The presets on a grid (`toggles`, `connect` turning pipes, `beams`, `walkers`) share the board's options:

| Option | Default | What |
|---|---|---|
| `rows`, `cols` | the text board's size, else 3 | per level |
| `shape` | `square` | `square`, `hex` or `free` (cells given in `cells`, `{ x, y }` each, ids `cell:N`) |
| `cell_size`, `gap` | 60, 8 | points |
| `x`, `y` | the middle | the board's top left |
| `walls`, `holes` | | as B2's grid |
| `grid` | | any more of B2's grid options |

A text board (`board`, `start`...) is a list of rows, each a text (one character a cell; `.` or a space is empty) or
a list of tokens; or one text with a line a row. A cell is named `R:C` (or its id, `cell:R:C`) in lists of cells.

### `toggles`

A press on a cell changes the cells its pattern names: each steps to its next state, or, with `mode = "charge"`,
gains a charge that fires past `max` and cascades. Solved when every cell holds its goal.

| Option | Default | What |
|---|---|---|
| `mode` | `toggle` | `toggle` (states) or `charge` (counts) |
| `states` | 2 | states a cell has (values 0 up); per level |
| `pattern` | `cross` | the cells a press changes: `cross` (it and its four neighbors), `self`, `square` (it and its eight), `ring8` (the eight, not itself), `x` (it and its corners), `row_col` (its row and column), `neighbors` (the structure's neighbors: hex, free), `linked` (each cell's own `links` from the layout); per level |
| `targets` | | a selector in place of the pattern (`self` the cell pressed) |
| `by`, `wrap` | 1, true | states stepped by a press; whether the last goes round to the first |
| `start` | all 0 | the starting states, rows of digits (a free board: a list); per level |
| `goal_board` | | the states wanted (rows; `.` any); per level |
| `goal_value` | the last state (charge: `max`) | the state every cell must reach, without `goal_board` |
| `fixed` | | cells that take no press |
| `one_per` | `none` | `row`, `col` or `groups`: one cell on in each (switching one on puts the others off) |
| `gates` | | cells that take a press only while another part holds a value: `{ cell, part, value, name }` each (`cell` and `part` as `R:C` or any part's id; `value` one value, or a list: any of them; `name` the value's name, none: the cells' own); per level |
| `chain` | `none` | each cell waits on the one before it in reading order: `goal` (a press only while that cell holds its goal state: levers set one after another) or `moved` (only while it is off its starting state); per level |
| `moves` | | most presses: the last of them spent with the puzzle unsolved loses it; per level |
| `colors` | slate, yellow, sky, green... | a color for each state |
| `max`, `amount`, `cascade`, `dirs` | 3, 1, `pattern` | charge: most a cell holds before it fires (per level); charge a press adds; what a fired cell charges (`pattern`, `direction`: the next cell its arrow points to, `none`); the cells' arrows, rows of `^ > v <` |

Cells hold `value` (charge: `count`, shown); a look by value is the state's color. A test run (a crossbar passing the
pegs) is `check = "try"`. A gated cell is pressed by a `press` take of its own whose `when` is the gate; a press it
refuses is no move.

### `connect`

`mode = "turn"`: pipe pieces turned a quarter at a click (a right click turns back, with `back`) until power from the
sources reaches every target. `mode = "wire"`: nodes joined by wires the player draws.

| Option | Default | What |
|---|---|---|
| `board` | | turn: the pipes, a token a cell: a letter (`S` straight, `C` corner, `T` tee, `X` cross, `E` end) and quarter turns (`C1`), or a kind's name (`corner:1`); per level |
| `pipes` | | more letters: `{ [LETTER] = kind }` |
| `sources`, `targets` | | cells (turn) or node numbers (wire) |
| `fixed` | | pipes that do not turn |
| `turn_ends` | false | sources and targets turn too |
| `back` | true | a right click turns back |
| `goal` | `targets` | `targets` (every target reached) or `all` (every pipe carries) |
| `tray`, `tray_box` | | loose pipes (tokens) dragged onto empty cells; the tray's box `{ x, y, w, h }` |
| `nodes`, `node_size` | , 60 | wire: nodes `{ x, y, label, id, color }` (their middles), parts `node:N` |
| `links_mode`, `cross` | `many`, true | wire: wires a node may have (`one_to_one`); whether wires may cross |
| `pattern` | | wire: the wires asked for, pairs of node numbers (none: the sources reach every target) |
| `colors` | | pipe, powered, source, target |
| `chain` | false | turn: turns passed on in a chain (B4's `chain_turn` over the turnable pipes, group `turning`): solved when a chain ends with `chain_target` turns, in place of power |
| `chain_ms` | 200 | the time a turn takes before it is passed on |
| `chain_target` | 10 | the turns wanted as a chain ends; per level |
| `chain_count` | `total` | `total` (every turn since opening or a reset) or `chain` (the turns of the chain just ended) |
| `chain_mutual` | true | a neighbor turns only where it opens back (off: wherever the pipe opens toward it) |
| `chain_wait` | true | while a chain runs, clicks do nothing and spend no charge (off: a pipe clicked then joins the chain) |
| `charges` | 0 | the player's turns (0: no limit); as the last one's chain ends unsolved, the puzzle is lost (`lose.when` on the tally's `spent`; by default it begins again); per level |
| `meter` | `{ 20, 20, 220, 40 }` | the part `chain`, showing `spins` (false: none) |

A pipe cell holds `kind` and `turn`, and its sketch label is its open sides (`NE`); a reached cell holds
`powered = true` and shows lit. Loose pipes are `pipe:N`.

### `beams`

Sources send beams across the board; mirrors turn them, splitters split them, filters color them, blockers stop
them. A click turns a mirror. Solved when every target is hit in its color and no cell of `avoid` is crossed.

| Option | Default | What |
|---|---|---|
| `board` | | `/`, `\`, `#` (a blocker), or tokens `split/`, `split\`, `filter:COLOR`; per level |
| `sources` | | `{ at = R:C, dir, color, label }` (or a cell) |
| `targets` | | `{ at = R:C, color, label }` (or a cell; no color: any) |
| `avoid` | | cells no beam may cross |
| `turn` | `mirrors` | what turns: `mirrors` (every cell holding one of `mirror_values`), `listed` (`turnable`), `none` |
| `mirror_values` | `/`, `\` | what a click steps through (add `.` to let a mirror be taken away) |
| `back` | true | a right click turns back |
| `dir`, `color`, `blockers` | `right`, `white`, `#` | as B4's `beam` |
| `tray`, `tray_box` | | loose mirrors (`mirror:N`, holding their token) dragged onto empty cells |
| `colors` | | cell, beam, source, target, target hit |
| `letters` | | a letter on each cell (rows; `.` none); a lettered cell holds it as its `letter` and `label` values (shown where the cell holds no mirror); per level |
| `spells` | | the letters the beam from the first source passes, in order along its way, spell this (B5's `path` goal on the source's route); without `targets`, the only goal besides `avoid`; per level |
| `route_all` | false | the route lists every cell the beam crosses, not only the lettered ones (for a goal of the maker's own on it) |

Cells crossed hold `beam` (the colors) and show lit; a target holds `hit`. With `letters`, `spells` or `route_all`, each
source holds `route`: the cells its beam passes, in order (a `beam_route` effect).

### `gears`

Gears are set on pegs so that they mesh from the driver to the outputs. Solved when every output is driven (and
turns the way `dir` says).

| Option | Default | What |
|---|---|---|
| `pegs` | | `{ x, y, max }`: a peg's middle, and the largest radius it takes (none: any); parts `peg:N` |
| `gears` | | `{ r, teeth, at, fixed, label, color, id }`: `at` a peg's number (else loose in the tray); parts `gear:N` |
| `driver` | `gear:1` | the driving gear |
| `outputs` | the last gear | the gears to drive |
| `dir` | 0 | 1 or -1: the outputs must turn with or against the driver |
| `spin`, `steps` | true, 8 | a click turns the driver (and the train with it); steps a turn |
| `peg_size`, `tolerance`, `tray_box` | 16, 4 | |
| `look` | `gear` | `gear`: each gear drawn round with teeth (its `teeth`, else one for each 5 points of radius), turning with its `angle`, wherever no picture of the maker's is shown (a sketch); `plain`: the kit's box |

Loose gears are dragged onto pegs (a gear too large for a peg is not put there) or back into the tray. Each gear holds
B4's `driven`, `dir`, `jammed` and `angle`, and its `radius` and `teeth`.

### `graph_path`

A route drawn node to node along a graph's links.

| Option | Default | What |
|---|---|---|
| `nodes`, `links`, `letters`, `directed`, `node_size`, `x`, `y` | | as B2's graph (nodes' points from `x`, `y`) |
| `every_link_once`, `every_node_once` | false | per level |
| `length` | | exact steps (or, with `by = "length"`, the links' lengths added up); per level |
| `by` | `steps` | how `length` counts: `steps` (one a step) or `length` (each link's length: a link's `length` or third number, `{ 1, 2, 3 }`, else the distance between its nodes; a rope of a given length); per level |
| `no_crossing` | false | the route never crosses itself |
| `spells` | | the letters passed; per level |
| `from`, `to`, `start` | | node ids: where it must begin and end; `start`: the only node a route may begin on |
| `order`, `reverse` | , false | the route asked for, node by node (a security line); either way |
| `forbidden` | | nodes never landed on (drawn red); per level |
| `on_forbidden` | `lose` | landing on one: `lose` (lost, then the `lose` outcome or a reset) or `wrong` (a wrong try) |
| `on_revisit` | `none` | landing on a node already on the route (a point already lit): `none` (allowed; only not a solution where every node once is asked), `wrong` (a wrong try) or `lose`; per level |
| `revisit_ok`, `revisit_text` | | nodes that may be landed on again (the start, to close a loop); what is said when it happens |
| `undo`, `retrace` | -1, false | steps back allowed (-1: any); a link used again |
| `stuck`, `stuck_text` | `none` | when the route can go no further (no linked node is left off it) or has reached `to` unsolved, a moment later: `none`, `reset` (said `stuck_text`, begun again), `wrong` (a wrong try, begun again) or `lose`; per level (stepping stones that fall once left: it begins again by itself) |
| `runs` | | drawn in runs instead of one route: a run is as many presses as `runs` has kinds (a node's `kind`; `*` any), each node linked to the one before, a run begun on any unused node; a node pressed is used (value `used`, drawn `used_color`) and lit while its run goes on; solved when every node is used; per level |
| `run_order` | | nodes (numbers or ids) that must end runs in this order; per level |
| `on_run_order`, `run_cost_ms`, `run_text` | `reset`, 0 | a run ended on a later one first: `reset` (said `run_text`, begun again) or `wrong` (a wrong try, begun again), and `run_cost_ms` added to the time used toward `lose.time_ms` (per level) |
| `on_misfit`, `misfit_text` | `ignore` | a press on a used node, one of the wrong kind or one not linked to the last: ignored, or a wrong try (said `misfit_text`) |
| `clear`, `clear_label`, `clear_x`, `clear_y` | true, Clear | a part `clear` that begins the route again |

With `every_node_once` and forbidden nodes, every node but the forbidden ones is to be visited once. With `runs`,
the nodes take presses (the `press` take) and the effect `path_runs` judges them; buttons of three sizes pressed in
runs of small, small, medium, large against a countdown, the numbered large ones in order, are
`runs = { "small", "small", "medium", "large" }`, `run_order`, `run_cost_ms` and `lose = { time_ms }`.

### `dots`

| Option | Default | What |
|---|---|---|
| `dots`, `dot_size`, `numbers` | , 30, true | `{ x, y, label, id, color }`, parts `dot:N` |
| `draw` | `path` | `path` (one route dot to dot) or `lines` (lines between any two) |
| `links` | any two | the pairs that may be joined (path) |
| `order`, `reverse` | , true | the route asked for, from either end; per level |
| `pattern` | | the lines asked for (pairs), no more; per level |
| `undo`, `retrace`, `cross` | -1, false, true | |
| `clear`... | | as `graph_path` |

### `untangle`

Points (`dot:N`, dragged) joined by lines (`line:A:B`, B3's line look); solved when no two lines cross.

| Option | Default | What |
|---|---|---|
| `points`, `links` | | `{ x, y }` each; pairs of point numbers; per level (a harder board) |
| `dot_size`, `numbers`, `bounds` | 36, false | `bounds = { x, y, w, h }`: where points may go |
| `line_color`, `line_width` | sky, 3 | |

### `walkers`

Walkers walk the board on their own; the player steers them with switches and doors, or drops one in at an entry.
Solved when every walker stands on its target (or, with `goal`, when the switches face the ways wanted).

| Option | Default | What |
|---|---|---|
| `board` | | `.` floor, `#` no cell, `^ > v <` fixed arrows; per level |
| `walkers` | | `{ at, dir, target, label, color, id }`: pieces `walker:N` |
| `switches` | | `{ at, dir, choices, turn_after, want }`: a click steps the way through `choices` (default all four), a right click back; `turn_after` quarter turns after each walker passes (a spinner; 2 a flip-flop); `want` the way it must end facing (`goal = "switches"`) |
| `doors` | | `{ at, open }`: a click opens or shuts it |
| `rule` | `straight` | `straight` (on the way it faces; an arrow or switch turns it) or `shortest` (the shortest open way to its target) |
| `at_wall` | `reverse` | `reverse`, `right`, `left`, `stop` or `exit` (off the edge or into a hole it leaves the board; at a wall it stops) |
| `step_ms` | 400 | per level |
| `run` | `go` | `go` (a part `go` starts a run from where they began; a failed run is a wrong try and the puzzle begins again), `open` (they walk from the start) or `drop` (a press on an entry drops the walker in there, facing the entry's way, and it walks until it leaves the board: a marble run) |
| `entries`, `drops` | , 0 | `drop`: the entry cells (`"R:C"` or `{ at, dir, label }`; dir default down; with no `walkers`, one walker `walker:1` waits on the first); drops allowed (0 any): once used up and the last run over, an unsolved puzzle is lost; per level |
| `turn_switches` | true | false: the player cannot turn the switches; they turn only as walkers pass |
| `goal` | `arrive` | `arrive` (every walker on its target), `switches` (every switch facing its `want`) or `both`; per level |
| `go_label`, `solid`, `max_steps`, `fail_text` | Go, true, 200 | walkers do not share a place; a run fails after so many steps, or when none can move |
| `colors` | | floor, switch, door shut, target |

A walker holds `dir`, `target`, `arrived` and `exited`; a switch or arrow cell holds `dir`, a door `open` (1 or 0).
Every preset of this file has `about`, `player`, `examples` and `start`, and every option a `help` line.

### Kinds this file adds

| Kind | What | Options |
|---|---|---|
| goal `route_match` | the route drawn (`name`) is `order` (either way with `reverse`); and/or the links used (the route's steps, or with `source = "connect"` the connect take's) are `links` (`exact` false: at least those); and/or every node of `visit` is on the route (`once`: none twice) | `family` names numbers given (`node`) |
| effect `revisit` | a step of a drawn route (`name`, default `path`) landing on a node already on it, other than those of `allow`, is an error and a wrong try (`text` said); with `lose = { errors = 1 }` the puzzle is lost; a step back is not a landing | `name`, `allow`, `text` |
| effect `beam_route` | the way a beam takes from each source, as B4's `beam` steps it (mirrors in `name` or on the piece on top turn it, a splitter's beam goes on straight, a blocker stops it after its place, the edge or a place crossed again the same way ends it), set on the source as `as` (a list of ids in order); with `keep`, only places holding that value are listed. B5's `path` goal with `part` = the source and `links = {}` judges it (`spells`, `length`, `from`, `to`) | `sources` (`group:source`), `dir`, `blockers`, `name` (value), `keep`, `as` (route) |
| look `gear` | a part with `look_kind = "gear"` and no picture shown is drawn as a round toothed gear in its color, turned by its `angle`, its label in the middle | the part's `teeth` value |
| effect `exclusive` | a part set to anything but `off` puts the others `among` its row, column, groups or a selector back to `off` | `on`, `from`, `among`, `name`, `off` |
| runner `walkers` | pieces walking a structure's places one step every `step_ms`: by `rule`, turned by a place's `dir`, stopped by a place whose `open` is false or 0 (or `block` true); a place's `turn_after` turns its `dir` after a walker passes; `arrived` as each reaches its `target` value; with `at_wall = "exit"`, one stepping off the edge or into a hole leaves (`exited` true, the event `exited`), and the run ends once every walker has arrived or left; `on_fail` (`wrong`, `reset`, `none`) when none can move or after `max_steps` | B6's options every runner takes, `walkers` (`kind:walker`), `rule`, `at_wall`, `step_ms`, `solid`, `max_steps`, `on_fail`, `fail_text`, `from_home` |
| effect `path_runs` | presses (`on`) on nodes (`from`) in runs of the kinds of `runs` (the value `kind_name`, default `kind`; `*` any), each linked to the one before, a run begun on any unused node; each node pressed set `name` (`used`) true and lit while its run goes on; the nodes of `order` must end runs in that order, else `on_order` (`reset` said `order_text`, or `wrong`) begins it again and `cost_ms` is added to the time used; a press that does not fit is ignored or, with `on_misfit = "wrong"`, a wrong try (`misfit_text`); raises `run` ({ step, run }) and `run_done` ({ run }) | `on`, `from`, `runs`, `kind_name`, `name`, `order`, `on_order`, `cost_ms`, `order_text`, `on_misfit`, `misfit_text` |
| effect `path_stuck` | when a drawn route (`name`) has no linked node left off it, or has reached `to` while unsolved, then `after_ms` (600) later if still unsolved: `stuck` `reset` (said `text`), `wrong` (a wrong try, begun again) or `lose` (the lose outcome, else begun again) | `name`, `stuck`, `to`, `after_ms`, `text` |
| effect `drop_walker` | a press on an entry (`from`, default `entry:*`) puts `walker` (its first match) there facing the entry's value `dir` or `dir` (down) and starts the walkers runner `runner` (`walkers`) again; presses wait while it goes; with `drops` (0 any) used up, `after_ms` after the last run ends an unsolved puzzle is lost (the lose outcome, else begun again); raises `drop` | `on`, `from`, `walker`, `dir`, `runner`, `drops`, `after_ms` |

### Tests

`krolmeister-engine/tests/neo-kit-networks`:

- `toggles`: `lights.txt` (solved), `lights_lose.txt` (lost by moves), `lights_rows.txt` (rows and columns, a cell
  moved and given a look), `lights_easy.txt` and `lights_hard.txt` (two or three states by level), `switches.txt`
  (one on in each row, a wrong Try), `charge.txt` (a cascade by arrows), `levers.txt` (gated levers by `chain`,
  presses refused while the lever before waits), `levers_lose.txt` (lost by moves; refused presses not counted),
  `levers_gate.txt` (a gate of its own on a list of values, a cell moved);
- `connect`: `pipes.txt`, `pipes_try.txt` (lost on a wrong Try), `pipes_tray.txt` (a loose pipe placed, every pipe
  carrying, the target moved), `wires.txt`, `wires_pattern.txt`, `chain.txt` (a turn passed on and back, four
  turns: solved as the chain ends), `chain_lose.txt` (one charge, the chain too short: lost), `chain_open.txt` and
  `chain_open_hard.txt` (passed on wherever a pipe opens, one chain counted, a cell moved, more turns on hard);
- `beams`: `beams.txt`, `beams_try.txt` (lost), `beams_red.txt` (a filter, a mirror placed, a cell kept dark),
  `beam_word.txt` (letters spelled along the beam's way), `beam_word_try.txt` (lost on a wrong Try),
  `beam_word_levels.txt` (letters and word by level, a lettered mirror moved);
- `gears`: `gears.txt` (a gear too large refused), `gears_dir.txt` (the wrong way: not solved), `gears_hard.txt`
  (pegs moved by level), `gears_round.txt` and `gears_plain.txt` (round gears in a sketch, or `look = "plain"`; a shot
  each);
- `graph_path`: `route.txt`, `route_lit.txt` (lost on a forbidden node), `route_lit_solve.txt`, `route_order.txt`
  (in order, backward, a node moved), `star.txt` (lost landing on a lit point), `star_solve.txt`, `star_levels.txt`
  (a wrong try only on hard, the start fixed, cleared and solved), `bomb.txt` (runs of small, medium, large in
  order; presses that do not fit ignored), `bomb_order.txt` (a run ended out of order: said, begun again, then
  solved), `bomb_time.txt` (the time a run out of order costs loses it), `bomb_levels.txt` (any kind mid-run on
  hard, a press that does not fit a wrong try, a node moved), `boards.txt` (`stuck = "reset"`: the end reached with
  a board left begins again by itself, then solved);
- `dots`: `dots.txt`, `dots_wrong.txt` (a wrong order cleared), `dots_lines.txt`;
- `untangle`: `untangle.txt`, `untangle_hard.txt` (a harder board by level);
- `walkers`: `walk.txt` (a failed run, a door opened), `walk_switch.txt` (steered while walking),
  `walk_short.txt` (two walkers, the shortest way), `curls.txt` (`run = "drop"`: a marble dropped in flips a curl
  the player cannot turn, judged on the switches), `curls_lose.txt` (one drop of two curls: lost),
  `curls_two.txt` (another start, the curl's cell moved).

## Quiz and text (P9, `28_preset_text.lua`)

Four presets: `typed`, `quiz`, `chat` and `scored_talk`. Each expands into parts with takes and rules, so `layout`,
looks by state and by value, `levels`, `easier`, the services and `R.kit.detach` work on them as on any kit puzzle.
Their texts are drawn by the look kind `text_block` (a part's label wrapped in its box, in the part's `font`,
`align` and `valign`), and a chat's lines by `transcript`. Parts the preset has no use for at the moment (a third
choice on a two-choice question, the results of an empty search) are left out for that frame, so they take no clicks.

Default looks follow the game's theme (R.theme): `text_block` with `button` and no color is the theme's button
(R.kit.face), a field with no `field_color` (no default now) is the theme's field (`surface`, `control_line`, `accent`
while typing), other text is `scene_text`; the quiz heading is `scene_title`, the judge stamps `success` and `danger`;
sizes and the default font come from the theme. The transcript keeps its own colors (a chat screen), edged in
`control_line`.

Every preset has `about`, `player`, `examples` and `start` (a definition that solves), and every option a `help` line.

### Judging text

Wherever text is compared with accepted answers (a typed field, a typed quiz answer, a chat's keywords), these
options apply:

| Option | Default | |
|---|---|---|
| `match` | `whole` | `whole`: the text is the answer; `within`: the answer is anywhere in it; `word`: the answer is a word or words of it |
| `case` | `ignore` | `ignore` or `exact` |
| `spaces` | `trim` | `trim` (runs of spaces as one, none at the ends), `ignore` (no spaces counted) or `exact` |
| `punctuation` | `keep` | `keep` or `ignore` (left out before comparing) |

An answer is a text or a list of texts (any of them fits). Fields take B3's `type` options: `length` (0), `mask`
(`any`), `input_case` (`keep`, `upper`, `lower`), `keyboard` (`physical`; `onscreen`, with `keys`, `per_row`,
`key_size`); and the look `font` (`arial`, `arial-bold`, `arial-italic`, `arial-bolditalic`, `courier`,
`courier-bold`, `courier-italic`), `text_size` (18) and `field_color` (`slate`).

Losing, where a preset offers it: `tries` (wrong tries; 0: never, by level) and `on_lose` (B5's outcome; else the
puzzle resets). A reset of these presets keeps the rules' counts (`reset = { "parts", "values", "hand" }`), so a
quiz or talk begun again still counts toward losing.

### Goal kinds added

| Kind | Holds when | Keys |
|---|---|---|
| `text` | each part's text fits one of its answers | `parts = { [ID] = answer }`, `name` (default `value`), the judging options above |
| `compare` | a part's value meets a test | `part`, `name`, `equals`, `at_least`, `at_most`, `above`, `below` |
| `links` | the connect take's links join every pair | `pairs = { { A, B } }` (either way round), `only` (no other links) |

`R.kit.text_fits(given, answers, rules)` compares a text as above. These presets judge on the event `submit`
(`check = "on:submit"`), raised at the end of the frame in which an answer is sent.

### `typed`

| Option | Default | |
|---|---|---|
| `answer` | none | the accepted answer of the first field (by level); with `search`, the id of the row to choose |
| `fields` | one field | each `{ id, answer, label, x, y, w, h, length, mask, input_case }`; ids `field:1`... and captions `caption:1`... |
| `submit` | `enter` | `enter` (judged on Enter in a field), `button` (on the part `submit`, labeled `submit_label`), `auto` (solved as soon as every field fits; no wrong tries) |
| `clear_on_wrong` | true | a wrong try empties the fields |
| `answers` | none | more answers, each `{ id, answer, field, outcome }` (B5's answers: the flag `answer.PUZZLE.ID`) |
| `search` | none | rows `{ id, text, keys }`: the field `query` lists the rows holding what is typed as `result:1` to `result:N` |
| `results` | 5 | rows listed |
| `min_chars` | 1 | characters typed before rows are listed |
| `search_by` | `within` | `within`, or `start` (at the start of a word of the row's text or keys) |

Clicking a listed row sets `query`'s value `chosen` to its id, raises `pick` (`{ row }`) and judges it.

### `quiz`

| Option | Default | |
|---|---|---|
| `questions` | none | each `{ text, choices, answer, given, items, picture, points (1), category, form }` (by level) |
| `rounds` | one of `questions` | each `{ title, questions, pass }`, passed in turn (by level) |
| `pass` | 0 | points that pass a round (0: every point; a round's own `pass` first; by level) |
| `retry` | `round` | `round`: a round not passed is a wrong try and begins again; `quiz`: the quiz begins again; `question`: each wrong page is a wrong try at once and stays |
| `order`, `draw` | `given`, 0 | `shuffled` (the kit's seed); questions asked from each round (0: all) |
| `per_page` | 1 | questions shown and sent together (1 to 4) |
| `submit` | `click` | a page of one question is answered by its click (Enter for a typed one); `button`: by the part `submit` |
| `columns` | 1 | columns of choices |
| `right_text`, `wrong_text_page` | none | lines said when a page is right or wrong (rounds judged at their end) |
| `show_score`, `score_label` | false, `Score` | the score at the top right |
| `stamp_right`, `stamp_wrong` | `Right`, `Wrong` | the stamps' labels |

A question's form comes from its keys unless `form` names it:

| Form | Given by | Parts (slot Q of the page) | Answer |
|---|---|---|---|
| `choice` | `choices` | `choice:Q:N` | a choice's number, or its text |
| `all` | `choices` with a list `answer` | `choice:Q:N`, picked on and off (selected); always sent by `submit` | every choice that fits (numbers or texts) |
| `typed` | no choices | the field `answer:Q` | a text or a list |
| `judge` | `given` | `right:Q`, `wrong:Q` (the given answer under the question) | true when the given answer is right |
| `browse` | `items` (`{ label, picture, id }`) | `item:Q` with `prev:Q` and `next:Q`; a click on the item picks it | the item's number or id |

The parts `question:Q` and `heading` (the question's category, else the round's title) hold the texts. The part
`score` holds the points (`value`) and the rounds passed (`rounds`); once every round is passed the quiz is solved
(the goal `compare` on `score`'s `rounds`).

### `chat`

| Option | Default | |
|---|---|---|
| `nodes` | none | a list (or a table by id) of `{ id, say, replies, fallback, set, outcome }` |
| `start` | the first node | where it begins |
| `solve_at` | none | the node whose reaching solves (by level) |
| `fallback` | none | said when nothing fits (a node's own first) |
| `keywords_by` | `word` | `word` (a keyword is a word of the message) or `within` |
| `with`, `name`, `you` | none, the character's, `You` | the names heading the transcript's lines |
| `you_color`, `other_color`, `transcript_color` | `sky`, `cream`, `night` | the transcript's colors |
| `misses` | 0 | messages nothing fits before the chat is lost (0: never; by level), with `on_lose` |
| `clear_on_send` | true | the entry emptied once sent |

The player types into `entry` and sends with Enter; `transcript` shows the lines, the newest at the bottom, and its
value `node` is the node reached. A reply is `{ keywords (a list, or a text with commas; "*" fits anything), match
(any; all), say, set, outcome, go }`: the first reply that fits says its lines, sets its flags, runs its outcome and
goes to `go` (none: the node stays). A node says its lines, sets its flags and runs its `outcome` as it is reached. A
message nothing fits says the fallback and counts an error (B5's `errors`).

### `scored_talk`

| Option | Default | |
|---|---|---|
| `conversation` | none | one of the game's conversations (`neo.conversation`), by id |
| `nodes`, `start`, `with` | none | or a conversation given in place, in the same form |
| `pass` | 1 | points needed at the end (by level) |
| `on_pass` | solve | B5's outcome on passing |
| `on_fail` | a wrong try | B5's outcome on failing (the answer `fail`, found each time); the talk then begins again |
| `max_replies` | 6 | replies offered at once (`reply:1` to `reply:N`) |
| `show_score`, `score_label` | false, `Score` | the part `score` (its value: the points) |
| `tries`, `on_lose` | 0, reset | losing by wrong tries |

Replies and nodes may carry `points` (negative too); a reply's `when`, `once`, `set`, `run`, `say`, `quiet`, `go` and
`done` act as in a conversation. The lines are said as captions, and the replies are offered once they are done. At
the conversation's end (`done`, `go = "end"`, or a node with nowhere to go) the points are judged.

With `cards`, the puzzle is a deduction board instead:

| Option | Default | |
|---|---|---|
| `cards` | none | each `{ id, label, picture, x, y, w, h }`: the parts `card:ID`, joined by B3's connect take (click one, then another; again to take a link off) |
| `accuse` | none | pairs of card ids that must be joined (by level) |
| `only` | true | no other links |
| `accuse_label` | `Accuse` | the Try part's label; the accusation is judged on Try (the goal `links`) |

### Tests

`krolmeister-engine/tests/neo-kit-text`: `typed.txt` (a wrong try, then capitals and spaces aside), `typed_lose.txt`
(lost after two tries, with an outcome), `typed_moved.txt` (two fields and Submit moved by the layout, answers
within the text, a further answer), `typed_hard.txt` (the answer by level), `search.txt` (a catalog: a wrong row,
then the right one by its keys), `onscreen.txt` (the screen's keys), `quiz.txt`, `quiz_pass.txt` (a round not passed
begins again), `quiz_easy.txt` (the pass mark by level), `quiz_forms.txt` (pages of two: every form, wrong answers
at once), `quiz_moved.txt` (columns, a choice moved, Submit), `chat.txt` (a miss, keywords any and all),
`chat_lose.txt` (lost by misses), `chat_moved.txt` and `chat_hard.txt` (moved, begun elsewhere, keywords within; the
node that solves by level), `talk.txt`, `talk_fail.txt` (below the mark: a wrong try, begun again), `talk_game.txt`
(a game's conversation, its replies moved, a failing outcome), `talk_easy.txt` (the mark by level) and `board.txt`
(a wrong accusation, a link taken off, the right one).

For the solver (`solve`): `typed` empties each field with an answer and types its first accepted text (on a keyboard
drawn on the screen, its keys clicked), then sends it as the puzzle judges; with a search, the wanted row's text typed
and that row chosen. `quiz` is played page by page (R.solver.play_out), each question answered from its own answer.
`chat` sends, node by node, the keywords of the replies on the shortest way to `solve_at` (each message one that no
reply listed before it takes). `scored_talk` joins the accused pairs and tries (a board), or plays the talk, choosing
the offered reply with the most points that can still follow it.

## Matching and finding (P10, `29_preset_match.lua`)

Five presets: `memory`, `tile_match`, `spot_diff`, `hidden_objects` and `search`. Each expands into parts with values,
`press` takes (B3), goals and a `lose` rule (B5), and a clock runner (B6). What the preset's own play needs is kept in
the definition's `matching` key as data, so a detached puzzle plays the same (`behavior_of` keeps the play).

Default looks follow the game's theme (R.theme): every move, shift, fold, walk, browse and choose button is the
theme's button (`button_face`); readouts are `scene_text` (a found entry `muted`, struck in `danger`); a found mark
rings in `success`; a meter fills `success` on `raised`. Tiles keep their kinds' colors. A part's own color wins.

### Options every preset of the file takes

| Option | Default | What it does |
|---|---|---|
| `misses`, `time_ms` | 0, 0 | Lost after so many misses (B5's `errors`) or after so long (B5's `time_ms`; dropped with `no_timers`); both by level |
| `show_clock` | true | With `time_ms`, the time shown as a bar (the runner `clock:time`) |
| `lose_outcome` | | B5's `lose.outcome` (none: the puzzle begins again) |
| `show_score`, `score_text` | `tile_match` and `hidden_objects` true, "Score: {score}" | The readout `score` (top right; value `value`) |
| `show_count`, `count_text` | true (`tile_match` false), "{found} / {total}" | The readout `tally` (values `found`, `total`) |

A miss is an error (B5's `R.kit.error`), loses `miss_points` and plays `miss_sound`. Readouts are parts of the look kind
`match_readout` (their `label` value on their color; struck through while `correct`), so the layout moves and restyles
them. `repeatable = { score = "value:score", best = "high" }` (B7) keeps a high-score table for any of them.

Parts placed in a picture (`in_view`, below) are given in the picture's own points: they are drawn where the view part
shows them, so moving the view by the layout moves them, and panning moves them with the picture (hidden while
outside the view). A part's own layout entry still restyles it.

Kinds added: goals `match_reaches` (`part`, `name` (value), `at_least`, `at_most`: a part's value reaches a number;
its share is the value over `at_least`, so B5's meter shows it) and `match_board` (`prefix` (cell), `name` (kind),
`cleared` with `ignore` (kinds that may stay), `has` (a cell holds that kind), `none_of`); looks `match_readout`,
`match_mark` (a ring round a found part), `match_meter` (a bar of the value `near`) and `match_lens`.

### `memory`

Cards `card:N` laid face down in `columns`; a click turns one up. `copies` turned up with the same face are a found set;
a face that differs is a miss, and the cards up show for `reveal_ms` and turn back (a click on another card turns them
back at once).

| Option | Default | |
|---|---|---|
| `faces` | A to F | Texts, or `{ id, label, picture, frame, color }` (by level) |
| `copies` | 2 | Cards a set (2 to 4) |
| `deal`, `shuffle` | none, true | The cards' faces in order (face numbers or ids); without it the faces are dealt by the kit's random numbers |
| `columns`, `x`, `y`, `card_w`, `card_h`, `gap` | 4, centered, 80, 100, 12 | The table |
| `back_color`, `back_picture`, `back_label` | slate, none, "?" | The back's look |
| `found` | `stay` | `stay` (the cards stay up, `correct`) or `remove` |
| `reveal_ms`, `preview_ms` | 900, 0 | A miss shows so long; every card is shown so long at first (both by level) |
| `points`, `miss_points`, `miss_sound` | 10, 0 | |

Values: `face`, `shown` (the face's id, or `back`), `found`. A card's look is chosen by `shown`
(`looks.by_shown = { back = ..., A = ... }`), so
`layout["card:*"] = { looks = { by_shown = { back = { picture = ... } } } }` gives every card a back of its own. Solved
when every set is found (`match_reaches` on `tally`).

### `tile_match`

A board of cells (B2's grid `board`, `cell:R:C`) whose value `kind` is the tile there (`false`: empty), cleared by a rule
set:

| `rules` | The player | Then |
|---|---|---|
| `swap` | clicks a tile, then one beside it: they change places | lines of `min_match` go; a swap that makes none goes back (`swap_back`) |
| `shift` | clicks an arrow (`shift:left:R`, `shift:right:R`, `shift:up:C`, `shift:down:C`): the row or column goes round by one | matches go |
| `turn` | clicks a cell: the cells round it (six on a hex board, eight on a square one) turn one place (`turn` cw or ccw) | matches go |
| `drop` | clicks a column: the first waiting tile (`stage:1`; `stage_size` shown) lands on top of what is there | groups go |
| `same` | clicks a group of `min_match` (2) or more | it goes; nothing else matches by itself |
| `slide` | clicks an arrow (`move:up`, `move:down`, `move:left`, `move:right`; the arrow keys too) | every tile slides as far as it can; two of a kind meeting become one of the next kind (`combine`, else a number doubled), once a move; `spawn` new tiles come |
| `fall` | moves the falling piece (`move:left`, `move:right`, `move:turn`, `move:down`, `move:drop`; the arrow keys, up to turn, space to drop) | the piece falls a row each `fall_ms` and lands when it can fall no further; lines (or groups) go |

After a clear, tiles fall down their columns (`gravity`; a fixed tile holds those above it), empty columns close up
leftward (`across`, the default for `same`), and the emptied cells are refilled; the board is matched again until
nothing more goes (a cascade: step k scores `1 + cascade_bonus * (k - 1)` times).

| Option | Default | |
|---|---|---|
| `kinds` | red, green, blue, yellow | Texts, or `{ id, color, label, picture, frame, points, as, fixed, blast, chain, on_swap, blast_on_land, copies, hits }` (by level) |
| `rows`, `cols`, `shape`, `mask` | 6, 6, square | The board (`shape = "hex"`; `mask`: holes, as B2's) |
| `board`, `key` | none | The board as text rows: a character a cell (`key[ch]`, else a kind of that id, else a kind's number, else empty). Without it the board is drawn by the kit's random numbers, with no line made at once |
| `generate` | none | A board from G7's `tiles` generator (`{ kind = "tiles", seed, values, weights, ... }`; rows, columns and kinds from the board's) |
| `start_rows`, `start_tiles` | 0, 2 | Rows filled at first (`drop`), tiles at first (`slide`) |
| `cell_size`, `gap`, `x`, `y` | 56, 4, centered, 110 | |
| `match`, `min_match` | lines (`groups` for `drop`, `same` and `turn` on hex), 3 (`same`: 2) | What matches: lines along rows and columns, or groups joined by sides |
| `swap_back`, `miss_is_error` | true, false | A move that does nothing is a miss |
| `gravity`, `across` | down | `none`: nothing falls |
| `refill`, `refill_list`, `refill_kinds`, `weights` | random (`same`, `drop`, `slide`: none) | `random` (from `refill_kinds`, else every kind with no special field), `no_match` (G7's `R.kit.refill_value`: no line at once), `list` (in turn), `none` |
| `stage_size`, `stage_list` | 2, none | `drop`'s waiting tiles: in turn from the list, else as the refill draws |
| `combine`, `spawn`, `spawn_list` | none, 1, none | `slide`'s |
| `when_stuck` | `shuffle` for swap, else `lose` | No move left: the tiles shuffled, the puzzle lost, or `none` |
| `points`, `cascade_bonus`, `score_by` | 10, 1, tile | A tile's points (a kind's `points` over it); `score_by = "square"` scores a `same` group of n as (n - 2) squared |
| `target_score`, `clear`, `reach_kind`, `collect` | | The goals (all must hold): the score reached; the board cleared (fixed kinds may stay); a tile of that kind made; `{ kind = count }` tiles cleared. With none: `same` and `drop` clear the board, the rest reach 1000 |
| `moves`, `show_moves`, `moves_text` | 0, true, "Moves: {left}" | A move limit (lost when used up; the readout `moves`: values `made`, `left`, `stuck`) |
| `meter` | false | With `target_score`, B5's meter toward it |
| `fold`, `fold_dirs`, `fold_meet`, `fold_shrink`, `folds`, `fold_label` | false, all four, `block`, false, 0, "Fold" | `slide`'s board fold (below) |
| `piece`, `piece_list`, `piece_turn`, `fall_ms`, `entry_col`, `show_next` | three in a column, none, `cycle`, 800, the middle, true | `fall`'s pieces (below; `fall_ms` by level) |
| `scroll_ms`, `scroll_dir`, `scroll_lines`, `scroll_wrap`, `scroll_match` | 0, `down`, all, true, true | Lines that scroll by themselves (below; `scroll_ms` by level) |
| `rounds`, `round_board`, `round_score`, `show_round`, `round_text`, `round_outcome` | none, `new`, `round`, true, "Round {round} / {rounds}" | Rounds (below; `rounds` by level) |

Special kinds: `fixed` (a wall: never moves, never goes); `as` (matches as another kind: a colored bomb); `blast`
(`4`, `8`, `row`, `col`, `cross`, `kind` (every tile matching as it), `all`: what goes with it), set off in turn by
another's blast unless `chain = false`; `on_swap` (swapping it sets it off); `blast_on_land` (`drop`: it goes off as it
lands); `copies` (`drop`: it takes the kind under it, else beside it); `hits` (it goes only after so many clears; value
`hits`). Values: a cell's `kind` and `hits`; `score`; `moves`; `collected` (a count by kind); `stage:N`'s `kind`. A
selected tile shows `selected`. Looks by kind: `layout["cell:*"] = { looks = { by_kind = { red = { picture = ... } } } }`.

**The board fold** (`rules = "slide"`, `fold = true`). A button `fold:WAY` for each of `fold_dirs` lays the far half of
the board's live part over the near half, mirrored (`left`: the right half over the left; with an odd count the middle
line stays). A tile over an empty cell lands there; two of a kind become one, as in a slide (`combine`, else a number
doubled; scored the same); two that differ, or a fixed tile, clash: `fold_meet = "block"` (the fold is not made),
`"cover"` (the folded tile lies on top) or `"keep"` (the tile under it stays). With `fold_shrink` the folded half is taken
off the board (its cells hidden, value `off`; slides stop at it, no tile spawns there), so the board gets smaller with
each fold. A fold counts as a move, `spawn` tiles come after it, `folds` limits them (the readout `moves`' value
`folds`), and a fold that changes nothing is a miss with `miss_is_error` (a slide that changes nothing too).

**Falling pieces** (`rules = "fall"`). A piece is `piece`'s tiles, offsets `"R,C"` (or `{ R, C }`) from its pivot
(default `{ "-2,0", "-1,0", "0,0" }`: three in a column); its kinds from `piece_list` in turn (each a kind for the whole
piece, or a list of kinds by tile), else drawn by chance as the refill draws. It enters with its lowest tile on the top
row at `entry_col`, falls a row each `fall_ms` (0: only when pushed down), and is moved left and right, turned and
dropped; `piece_turn = "cycle"` moves its kinds round its places, `"rotate"` turns its shape a quarter round the pivot
(`turn`: `cw` or `ccw`; a turn that does not fit is not made). As it lands its tiles fall apart (`gravity`), the board is
matched (lines by default, `min_match` 3), and the next piece enters (parts `next:N` show it with `show_next`). A piece
that cannot enter, or lands with a tile above the board, ends the play: stuck, lost unless `when_stuck` says otherwise.
The falling piece is shown in the cells' value `piece` (its kind, else `false`), the board's `kind` holding only what
has landed; its looks are `by_piece` (given from the kinds; a maker's `layout["cell:*"].looks.by_piece` restyles it).
Each piece landed is a move. On a hex board (`shape = "hex"`) the offsets are rows and columns as the board numbers
them at the pivot the piece enters at, and the piece keeps that shape wherever it goes: it falls with its pivot down
the pivot's column (zigzag, as tiles fall), moves left and right along its row, and `"rotate"` turns it a sixth round
the pivot.

**Scrolling lines** (any rule set). With `scroll_ms` (or `scroll_lines`), lines of the board go round by one by
themselves while the player plays on: columns `up` or `down`, rows `left` or `right` (`scroll_dir`). `scroll_lines`
names them (numbers), each may be `{ line, dir, ms }` with a way and a time of its own; none: every column (or row).
Fixed tiles stay. Without `scroll_wrap`, a tile going off the edge is gone and a refill tile (or a gap, with `refill =
"none"`) comes in at the other end. A selected tile goes with its line. With `scroll_match`, the board is matched after a
scroll (cascades scored as after a move); a scroll is not a move. `gravity = "none"` and `refill = "none"` leave gaps.

**Rounds** (any rule set). `rounds` is a list of levels of the game played in turn, each `{ target_score, clear,
reach_kind, collect, moves, time_ms, board, kinds, fall_ms, scroll_ms, outcome, flag, say }`; a round without goals of
its own takes the puzzle's (`target_score`, `clear`, `reach_kind`, `collect`). As a round's goals hold, it is done (the
readout `round`: values `value`, the round played, and `done`, the last done; label `round_text`), `round_outcome` and its
own `outcome` (B5's form; `flag` and `say` are short for one) run, and the next begins: the board is laid again (the
round's `board`, else drawn by chance from its `kinds` or the puzzle's) unless `round_board = "keep"`, the moves and the
counts collected begin again, and so does the score unless `round_score = "total"` (then targets are judged on the
total). A round's `moves` limit loses when used up (the readout `moves`' value `out`); its `time_ms` loses when it runs
out (the bar `round_clock`, value `near`: the share left), each by `lose_outcome`. `kinds`, `fall_ms` and `scroll_ms` set
what is drawn and how fast for that round. Solved when the last round is done (`match_reaches` on `round`'s `done`).

### `spot_diff`

Two pictures, `left` and `right`, and their `differences` (`{ x, y, w, h }` in the pictures' points): parts `diff:a:N`
over the first and `diff:b:N` over the second, which follow their picture's layout. A click on either finds both
(`side = "a"` or `"b"`: only that picture's count); a click on a picture elsewhere is a miss. Found differences show
`correct` (a ring of `mark_color`; a look of the maker's for `correct` replaces it).

| Option | Default | |
|---|---|---|
| `picture_a`, `picture_b`, `color_a`, `color_b` | | The pictures (a color without one) |
| `w`, `h`, `gap`, `x`, `y` | 360, 270, 24, centered, 120 | |
| `differences` | | By level |
| `show_areas` | false | The areas shown (for making) |
| `grades` | | `{ within_ms, misses_at_most, outcome }`: as it is solved, the first that fits has its outcome run |
| `points`, `miss_points`, `miss_sound`, `found_sound` | 0, 0 | |

### `hidden_objects`

For the solver (`solve_moves`): each object clicked, and a view larger than the screen dragged a half view each way.

A picture (the part `view`; panned by dragging when `size` is larger than `view`, or `zoom_max` over 1: B3's `pan`, its
`parallax` layers moved with it) with `objects`, `object:ID` (`{ id, name, x, y, w, h, picture, frame, color, letter,
points, collect }`, in the picture's points). A click finds an object that is wanted; a click on the picture elsewhere,
or on an object not listed now, is a miss.

| Option | Default | |
|---|---|---|
| `picture`, `color`, `size`, `view`, `zoom_max`, `parallax` | | The picture and the view's box (`{ x, y, w, h }`) |
| `objects`, `show_objects` | | By level; objects without a picture are drawn (named) only with `show_objects` |
| `found_look` | `remove` | `remove`, or `mark` (it stays, `correct`) |
| `list` | `names` | `names` (`name:N`, struck through as found), `letters` (`word:N`: the `words`, a blank for each letter until an object with that `letter` is found), `none` |
| `list_size` | 0 | Listed (and findable) at once; 0: all. A found one's place takes the next |
| `list_box`, `list_columns` | under the view, 4 | |
| `points`, `bonus`, `time_bonus`, `miss_points` | 100, 50, 0, 0 | An object's points (its own `points` over it); a collectible's (`collect = true`: not listed, not needed); points a second left, as it is finished |

### `search`

A picture (as `hidden_objects`'s `view`) with zones, `zone:ID` (`{ id, x, y, w, h, find, flag, say, outcome, needs,
dig, lose, label, color, picture }`). A click finds a zone: its `outcome` runs (B5's form; `flag` and `say` are short for
one). `needs = "item:ID"` (B3's gate): it takes clicks only while that is held. `dig = true`: dug once (value `dug`,
shown `pressed` in `dug_color`); `lose = true`: digging there loses; `find = false`: it does not count toward the goal.

| Option | Default | |
|---|---|---|
| `zones`, `show_zones` | | By level |
| `find` | 0 | Zones to find (0: every one that counts) |
| `digs`, `digs_text`, `dug_color` | 0, "Digs left: {left}" | Lost when so many digs are made (the readout `digs`) |
| `detector`, `detector_radius`, `detector_sound`, `beep_ms`, `detector_box` | false, 200, none, 1200 | A nearness detector (the part `detector`, value `near`: 100 over a zone still to find, 0 at the radius); its sound comes faster as it nears |
| `detector_from` | `pointer` | Where nearness is measured from: the pointer, or a part's middle as drawn (a part that moves: the walked figure, a dragged tool, an arcade actor); `figure` when there is one |
| `figure`, `walk_step`, `walk_buttons`, `act_label` | none, 20, true, "Here" | A figure on the picture (`{ x, y, w, h, color, picture, label }`; the part `figure`, its values `x` and `y` in the picture's points, drawn with the view) walked by the arrow keys and the buttons `walk:left`, `walk:up`, `walk:down`, `walk:right` (hidden without `walk_buttons`), kept on the picture; `walk:act` (and the space key) acts on the zone under the figure's middle as a click would (its `needs` checked); nothing there is a miss |
| `lens`, `lens_size` | none, 120 | A lens (the part `lens`) following the pointer over the view, showing the picture `lens` at the same place: two charts compared |
| `files`, `reference`, `answer`, `compare_box`, `choose_label` | | A comparison file: `reference` (`{ label, picture }`) beside `file`, paged by `prev` and `next` (value `shown`); `choose` picks the one shown: `answer` solves (value `chosen`), any other is a wrong try |

### Tests

`krolmeister-engine/tests/neo-kit-match`, at the manifest's seed 7: `memory.txt` (a miss, then solved, scored),
`memory_lose.txt`, `memory_moved.txt` (sets of three, a card moved, found sets taken off, a miss turned back by the next
click); `swap.txt` (a swap back, a line, the fall and the refill list, a line of four to the target), `swap_moves.txt`
(lost by moves), `bombs.txt` (a bomb matching as red that blasts its row, a cell moved), `random.txt`, `generated.txt`
(G7's board and no-match refills), `shift.txt`, `turn.txt`, `hex.txt`, `drop.txt` (a wall, a cloner), `same.txt`,
`same_stuck.txt` (lost when no group is left), `slide.txt` (by button and by key); `fold.txt` (a fold combining and
landing, then a slide), `fold_lose.txt` (a blocked fold as an error), `fold_shrink.txt` (one fold up from a moved
button, covering, the half taken off); `fall.txt` (a pair moved, turned by cycling, dropped into a line),
`fall_lose.txt` (a well filled by the space key, topped out), `fall_timed.txt` (a level pair rotated upright, falling in
time, its turn button moved, a collect goal), `fall_hex.txt` (on a hex board, a pair turned a sixth and dropped, keeping
its shape); `scroll.txt` (a column scrolled, then a swap completes a line, gaps left), `scroll_lose.txt` (the swap
before the scroll, a miss as an error), `scroll_rows.txt` (a row scrolled left without wrapping on its own time, a
refill coming in, not matched until a swap); `rounds.txt` (two rounds with their own boards, a round's flag, the score
begun again), `rounds_lose.txt` (a round out of moves), `rounds_kept.txt` (`same` in rounds, the board kept, the score a
total, a round's clock); `spot.txt` (a grade), `spot_lose.txt`, `spot_moved.txt` (the pictures moved, one side only);
`hidden.txt` (a collectible), `hidden_lose.txt`, `hidden_pan.txt` (panned, one listed at a time, letters filling a
word); `search.txt` (a detector, a dig, a line said, a flag), `search_dig.txt` (a trap dug), `search_lens.txt` (a lens,
a zone that needs an item), `compare.txt` (a wrong file, then the right one), `walk.txt` (the detector read from a
walked figure, not the pointer; dug where it stands), `walk_lose.txt` (a dig on nothing as a miss) and `walk_keys.txt`
(walked by keys alone, a step of its own, the view moved, an empty hole dug first).

## Media parts (G4, `43_kit_media.lua`)

The structure kind `media` is a recording: a film, a sound, or both, with buttons to play, pause and wind it and a
bar to scrub along. Its time is the screen part's value, so goals judge a recording like any other part: the moment
found is `{ kind = "values", parts = { tape = 12000 }, tolerance = 600 }`, with `{ kind = "values", parts =
{ tape = "pause" }, name = "mode" }` when it must also be stopped there. Bands are sounds played with the recording,
each its own part whose loudness and speed are values: an equalizer's sliders, or a station heard as a dial nears its
frequency. Times are in milliseconds.

### Parts and values

| Part | What | Values |
|---|---|---|
| `ID` (the structure's `id`, default `media`) | the screen: the film's frame (a sketch where there is no picture), the captions of the time, the time at its top right; a click plays or pauses (`screen_does`) | `value` (the time), `mode` (`play`, `pause`, `wind`, `rewind`, `scrub`), `frame` (from 1), `volume` (0 to 100), `speed` (1: its own) |
| `ID:bar` | the bar: pressed or dragged, the recording follows the pointer (`mode` is `scrub` meanwhile); let go, it goes on as before | |
| `ID:DOES` (or a control's own `id`) | a button, drawn as its mark (a label or picture from the layout replaces the mark) | |
| a band's `id` (default `ID:band:N`) | a meter of what is heard of it | `volume` (0 to 100), `rate` (a percentage of its own speed), `heard` (0 to 100) |

Any of these values set from elsewhere (a take, an effect, a layout's starting `value`, the maker's `p.set_value`)
moves the recording: a time sets it there, a mode plays or stops it, a band's `volume` or `rate` changes what is
heard. A band's `heard` is the recording's `volume` times the band's `volume`, times how near its tuning is.

What the buttons do (`does`):

| `does` | |
|---|---|
| `play`, `pause`, `toggle` | play (from the start if at the end), pause, either |
| `stop` | pause and go back to the start |
| `rewind`, `wind` | wind back or on at `wind_speed` times the speed (a second click pauses); `hold = true`: only while held, then as before |
| `back`, `forward` | `step_ms` back or on |
| `start`, `end` | to the start or the end |

At the end the recording pauses and raises `ended` (with `loop`, it begins again); wound back to the start, it
pauses.

### Options

| Option | Default | What |
|---|---|---|
| `id` | `media` | the screen part's id, and the first word of the others' |
| `film` | | a sprite (its frames over time: `frame_ms`, else the sprite's `ms`) or a picture |
| `frames` | | pictures in turn: names, or `{ picture, ms }` (each its own time) |
| `frame_ms` | sprite's, else 100 | a frame's time |
| `sound` | | the recording's sound, played from the time shown |
| `length_ms` | the sound's, else the film's | its length; 0: no time (bands only) |
| `start_ms`, `autoplay`, `loop` | 0, false, false | |
| `speed` | 1 | the play speed |
| `wind_speed` | 4 | times the speed, winding either way |
| `wind_sound` | `mute` | `fast`: the sound is heard, faster, while winding on |
| `step_ms` | 1000 | `back` and `forward` |
| `snap_ms` | 0 | times from the bar rounded to this |
| `volume`, `channel`, `sound_kind` | 100, 9, `effects` | the sound's loudness, its channel (bands take the channels below it, unless given), and the player's volume it follows (`effects`, `music` or `voice`) |
| `bands` | | `{ id, sound, volume (100), rate (100), loop (true: plays on its own time; false: a track that follows the recording's time), channel, volume_from, volume_name, rate_from, rate_name (a part's value taken as the band's volume or rate each frame), tune = { from, name, at, width } (heard fully when that part's value is `at`, less with distance, nothing `width` away), allowed, x, y, w, h, label, color, takes... }` |
| `controls` | `rewind`, `play`, `pause`, `wind` | what each button does: a `does`, or `{ does, id, hold, x, y, w, h, label, color, picture }` |
| `screen_does` | `toggle` | `none`: the screen takes no clicks |
| `scrub`, `bar_h` | true, 14 | the bar |
| `button_w`, `button_h` | 56, 40 | |
| `cues` | | `{ at, id }`: as playing or winding on passes one, `cue` is raised on the screen part (`{ cue, at }`) |
| `show_cues` | false | cues marked on the bar |
| `captions` | | `{ from, to, text }` shown on the screen while the time is between |
| `show_time` | true | |
| `x`, `y`, `w`, `h`, `color` | middle, 80, 640, 360 | the screen; the bar, the buttons and the bands go under it in that order. The layout moves any of them |

The screen part also takes a part's `picture`, `looks`, `layer`, `label`, `takes`, `allowed` and `groups` from the
structure.

### Events and calls

Events: `media` on the screen part (`{ does, at }`) for each button used (and `scrub` as the bar is let go), `press`
on the button, `cue` (`{ cue, at }`) and `ended` (`{ at }`) on the screen part. So `check = "on:cue:ID"` judges the
goals as a cue passes, and `check = "on:media:ID"` as the player acts.

| Call | What |
|---|---|
| `R.kit.media.control(p, id, does)` | a button's `does`, for recording `id` |
| `R.kit.media.seek(p, id, ms)`, `R.kit.media.time(p, id)`, `R.kit.media.length(p, id)` | |

A maker's function has the same as `p.media.control(id, does)`, `p.media.seek(id, ms)`, `p.media.time(id)` and
`p.media.length(id)`.

The sounds stop as the puzzle is left or closes after it is solved, and as it resets. The engine moves a sound to
the time (`host.media_seek`), sets its loudness (`host.media_volume`) and speed (`host.media_rate`), and gives its
length (`host.media_length`) and where it has played to (`host.media_position`); a sound that has drifted from the
time shown is moved back to it.

### Tests

`krolmeister-engine/tests/neo-kit-media`: `wind.txt` (the moment found by winding, judged on Try), `wind_wrong.txt`
(a wrong moment tried, then wound back and on to the right one), `moved.txt` (the screen moved and restyled, a start
from the layout, step buttons, one moved and labeled by the layout, and a winding button held), `scrub.txt` (the bar
dragged to the moment), `film.txt` (four pictures, judged as a cue passes), `eq.txt` (three bands clicked to a mix)
and `radio.txt` (a band tuned by a dial).

## Logic and words (P8, `27_preset_logic.lua`)

Presets: `logic`, `word_search`, `hangman`, `anagram`, `cipher` and `code_breaking`. Each expands into the base: a
grid (B2), takes, goals and the rules' answers, losing and progress (B5). This file also adds two takes (`fill`,
`spell`) and eleven goal kinds that any `make` puzzle may use, a look kind and a part key. Every preset's base is data
(no Lua functions), so the editor can detach it.

Default looks follow the game's theme (R.theme): keypad, letter and cipher keys, Clear, Notes and page buttons are the
theme's buttons (`button_face`; Notes held down shows `selected` edged in `accent`); `text_face` text defaults to
`scene_text` in `text_body`; word lists, the legend and the output are on `raised` with `text` (a found word
`success`); a lit tile or glyph is `mark`. Board cells keep their sketch colors. A part's own color wins.

- Look kind `text_face`: the part's label on a fill of its color (no fill without one), in its `size` and
  `text_color`, with no button edge (clue labels, word lists, the cipher's text and output, hangman's slots).
- Part key `shown_when`: the part is there (drawn and taking clicks) only while the condition holds. The condition
  is a take's `when` (`{ part, name, value }`, `flag`, `var`, `solved`, `item`, `all` / `any` / `none`); a part's
  value is compared as a number with `min` and `max` (`{ part = "misses", name = "count", min = 3 }`). Hangman's slots
  (`used` = 1), its figure (`misses` at least N) and a paged cryptogram's glyphs (the value `page` of `page:on`) use it.
- The Notes part of `logic` (pencil marks) is `inert`; `code_breaking`'s Guess part has `look_kind = "button_face"`.

Options every one of these presets takes (beside its own):

| Option | What (default) |
|---|---|
| `check` | `every_change` (solved as soon as it holds) or `try` (judged on the Try part; a wrong answer is a wrong try) |
| `goals`, `answers` | more predicates and answers, joined with the preset's own |
| `lose` | a lose rule (B5's form), joined with the preset's (`errors`, `tries`...) |
| `lose_outcome` | what losing does (an outcome; `reset`) |
| `progress` | a progress readout (B5) |
| `x`, `y` | where the board begins (else in the middle) |

### `logic`

For the solver (`solve`): a board with a solution set cell by cell (typed digits or toggled cells), then Try. Without a
solution, searched.

A grid (or any structure) filled under a rule set. The player clicks cells, and the rules judge the board itself, so
any board that keeps the rules solves it.

**The board.** `board` is the givens and clues, as text rows: a row with commas is split at them, one with spaces at
the spaces, else into characters; `.`, `_` and `-` are blank. `solution` is the finished board (clues are made from
it where a rule set needs them, and wrong entries are found with it). `judge = "solution"` solves the puzzle only
when the board equals the solution. `rows` and `cols` size a board given no rows. `generate` is a generator spec
(G7): the rule set's generator (`sudoku`, `nonogram`, `number_chain` for `chain`, `minesweeper`, `bridges`) makes the
board from its seed; `rows`, `cols` and `size` come from the options when the spec has none.

**Parts.**

- Cells `cell:R:C` (B2's grid; `shape` hex or ring for minesweeper; or `structure`, a B2 structure whose places are
  named `cell:...`, such as a graph). A given cell has the value `given = 1`, is in the group `given` and takes no
  clicks; it shows in slate (`looks.by_given`).
- Clues: `clue:row:R` and `clue:col:C` (nonogram runs, totals; magnets also `clue:minus_row:R`, `clue:minus_col:C`),
  `view:top:C`, `view:bottom:C`, `view:left:R`, `view:right:R` (projections).
- Typed numbers: keys `digit:N` and `digit:clear` beside the grid (`keypad = false`: none), and `pencil` (Notes) when
  marks are pencil marks.
- Number link: brushes `brush:SYMBOL`. Bridges: `bridge:R1:C1:R2:C2`, one for each pair of islands that see each other.

Every part can be moved, restyled or given looks by the layout. Cells' values drive their looks: `by_value`,
`by_given`, `by_open`, `by_flag`, `by_region`, `by_found`, `by_noted`.

**Input.** `input` (`auto`: the rule set's) and `marks` (`auto`):

- `type`: a cell clicked takes the typing (keys or the on-screen keys); numbers above 9 are typed digit by digit.
  With `marks = "pencil"` and Notes down, typing toggles the cell's notes (`notes`, shown small).
- `toggle`: a click fills the cell (value 1) or empties it (0); with `marks = "cross"`, a right click marks it `x`.
- `cycle`: each click steps through `symbols` and then to blank; a right click steps back.
- `paint`: a brush (or an end) clicked, then cells painted with it; a cell clicked with its own color, or right
  clicked, is cleared.
- `rect`: a click on one corner and one on the other make the cells between a region (`region`); a region clicked
  twice, or right clicked, is cleared.
- `reveal`: minesweeper (below).
- `domino`: a click turns a magnet through + and -, - and +, and blank (its other half follows).

**Rule sets** (`rules`):

| Rule set | Board | Input | Goals |
|---|---|---|---|
| `sudoku` | numbers given; `size` (numbers a line), `symbols`, `box` (height, width; default by size; `{}`: none), `grids` (overlapping grids' top left cells, each `size` square), `regions` (letters: jigsaw regions in place of boxes), `cages` (`{ cells = { "R:C" ... }, total }`, `cage_distinct`), `diagonals` | type | `distinct` (rows, columns, boxes, regions, cages; filled), `sums` (cages) |
| `nonogram` | `solution` (`#` filled), or `row_clues` and `col_clues` (lists of runs) | toggle, cross | `runs` |
| `chain` | numbers given; `diagonal` | type | `chain` |
| `bridges` | numbers are islands; `max_bridges` (2), `diagonal`, `connected` (true) | a bridge clicked counts up and round | `bridges` |
| `queens` | `regions` (or the board's letters); `per` (1), `attack` (`king`: no two touching; `queen`, `rook`, `bishop`, `knight`, `side`, `none`) | toggle, cross | `counts` (rows, columns, regions), `apart` |
| `shikaku` | numbers | rect | `rectangles` |
| `magnets` | `dominoes` (a letter a magnet; `#` on the board: a neutral cell), `plus_rows`, `plus_cols`, `minus_rows`, `minus_cols` | domino | `counts`, `apart` (like poles never side by side) |
| `counts` | numbers are clues; `neighbors` (8), `relations` (`{ a, b, rule }`: less, greater, differ, match, next) | toggle, cross | `around`, `relations` |
| `light_up` | `#` walls, numbers numbered walls | toggle, cross | `sight` (every open cell lit, no lamp lighting another), `around` (by sides) |
| `sight` | `#` walls, cameras `C` (every way) or `^ > v <`, targets `T`; `place` (`blockers` or `seers`), `targets_must` (`unseen` or `seen`), `place_count` | toggle, cross | `sight`, `counts` |
| `projections` | numbers given; `top`, `bottom`, `left`, `right` (edge clues), `view_mode` (`visible`, `sum`, `first`, `count`), `distinct` (true) | type | `distinct`, `views` |
| `clues` | `row_clues`, `col_clues`, `clue_kind` (`count` of filled cells, or `sum` of numbers) | toggle (count) | `counts` or `sums` |
| `flow` | letters are ends; `fill` (true), `colors` | paint | `link_pairs` |
| `minesweeper` | `*` mines, `mines` (cells), `mine_count` (placed by the kit's random numbers), `neighbors` (8), `on_mine` (`lose`), `first_safe` (true) | reveal | `every` (every cell but the mines open) |
| `patterns` | `#` filled; `patterns` (text rows), `rotations`, `place_count` | toggle, cross | `contains`, `counts` |
| `custom` | numbers and `#` given | toggle | the maker's `goals` only |

**Minesweeper.** A cell clicked opens: a mine runs `on_mine`; otherwise it shows how many mines touch it (`around`,
its label), and a cell with none opens its neighbors in turn. A right click flags a closed cell (`flag`, label `F`).
The first cell opened is never a mine (a mine there moves to the first free cell). Neighbors are the structure's, so
any graph or ring of places works. A generated board's shown cells are open from the start.

**Errors.** With a `solution`, a wrong entry counts an error (B5) and flashes (`show_errors`); `error_limit` errors
lose the puzzle. Level settings (`by_level`): `board`, `solution`, `row_clues`, `col_clues`, `mines`, `mine_count`,
`error_limit`.

### `word_search`

Letters `cell:R:C` (`grid`, text rows) and the words to find, listed as `word:N` (`show_list`). A word is chosen by
clicking its first and last letters, or by dragging from one to the other (`along = "line"`, `dirs`: `8`, `4` or
`forward`; `either_end`: from either end), or letter by letter, each touching the last (`along = "path"`; the last
letter clicked again is taken back). Found letters and words get `found = 1` (lit by `looks.by_found`). `rounds`: a
list of `{ grid, words }`, each round after the last; `need` (0: all) words end a round. `wrong_on_miss`: a choice
that is no word is a wrong try. The goal is the part `round`'s `done` value reaching the number of rounds.

### `hangman`

Slots `slot:N` (value: the letter found; `shown` characters are shown at once), keys `letter:X` (`letters`; typed
letters too with `typing`), figure parts `figure:1` to `figure:N` (shown as misses grow; `figure` gives a picture
for each) and `misses` (its `count`). A letter used is disabled. `misses` misses lose. `words` are rounds, one word
each. `sequences`: `{ { letters = "ET", outcome } }`, letters chosen in that order (wherever they fall) run the
outcome, as extra answers.

### `anagram`

Tiles `tile:W:I`, a row a word (`words`), starting as `start` or shuffled by the kit's random numbers (never solved
as they start). A tile clicked is picked (lit); a second click on another tile swaps them (`move = "swap"`, between
words too unless `across = false`), or takes the first out and puts it in at the second's place (`move = "insert"`,
within its word). `accept`: other arrangements (lists of words) that also solve, each an extra answer.

### `cipher`

`mode`:

- `table`: keys `key:X` (and typed letters) are looked up in `table` (`"A=Q,B=W"` pairs, a map, or `{ from, to }`
  alphabets) and written on `output`; `key:back` and `key:clear`. At the target's length, a wrong text is a wrong try
  and is cleared.
- `rotors`: rotors `rotor:N` (click on, right click back) with a reflector (`rotors`, `reflector`, `notches`,
  `stepping`; the defaults are the historical Enigma rotors I to III and reflector B), starting at `positions`. The
  `source` text (`text`, else made from `target` with the settings `key`) is read through the rotors on `output` as
  they turn. With `typed`, keys go through the machine one by one, the rotors stepping.
- `discs`: discs `disc:N` (`discs`) set to letters; the k-th letter of the text is shifted back by disc
  ((k - 1) mod discs) + 1. `key` makes the text from the target.
- `cryptogram`: a glyph `glyph:X` for each cipher letter of `text` (`glyphs`: a picture each), the player's letter
  under it (`plain:X`). A glyph clicked, then a key, sets its letter (a letter used elsewhere moves); `output` shows
  the text read. `given` letters are known at first. `keep` names a variable that keeps the alphabet found
  (`"X=C,Y=A"`): another cryptogram with the same `keep` begins with it, and `R.kit.cipher_read(var, text)` reads any
  text with it. `legend` lists the letters known; `page_size` splits the glyphs over pages (`page:back`, `page:on`).

The goal is `output` reading `target` (typed modes: without its spaces).

### `code_breaking`

For the solver (`solve`): the hidden code set on the row going on, then the guess given.

Pegs `peg:T:N` (a row a try; `length` pegs, `tries` rows) clicked through `colors`; only the row in play takes
clicks (its pegs' `active` value). `submit` (Guess) judges a full row: its markers `mark:T:N` get `mark = "place"`
(right color, right place) or `"color"` (right color elsewhere), drawn in `place_color` and `color_color`. A wrong row
is a wrong try (said only with `say_wrong`); `tries` wrong rows lose; `time_ms` loses on time. `code` is the hidden
row, else one drawn by the kit's random numbers (`repeats`).

### The takes and goals added

| Take | What |
|---|---|
| `fill` | the logic input above: `mode` (cycle, toggle, type, paint, rect, reveal, domino), `values`, `blank`, `name`, `marks`, `mark`, `max`, `prefix`, and for reveal `neighbors`, `on_mine`, `first_safe`, `flood` |
| `spell` | letters chosen along a line or a path (`along`, `dirs`, `min`, `name`); raises the event `spell` (`{ text, cells, partial }`) |

| Goal | Holds when |
|---|---|
| `runs` | each row's and column's runs of cells meeting `of` (default value 1) are its clue (`rows`, `cols`) |
| `chain` | the numbers 1 to N (`length`, else every cell) are each there once, each beside the next (`diagonal`) |
| `bridges` | each island (`islands`, default value `island = 1`) holds bridges (`bridges`: parts with values `a`, `b` and a count) adding to its `clue`, none cross, all joined (`connected`) |
| `apart` | no two cells meeting `of` reach each other by `moves` (side, king, rook, bishop, queen, knight) |
| `rectangles` | the regions (value `name`, default `region`) are rectangles, each holding one `clue` equal to its size; with `cover` every cell is in one |
| `around` | each clue (value `clue`, or the parts `clues`) counts its neighbors meeting `of` (`neighbors` 4 or 8) |
| `sight` | from the `seers` (each its `dir`, else `dirs`) up to `blockers`: `must_see` (`open`: every cell not a blocker; or a selector) seen, `must_not_see` unseen, and with `no_mutual` no seer seeing another |
| `views` | the edge clues `top`, `bottom`, `left`, `right` hold by `mode`: `visible` (taller than all before), `sum`, `first`, `count` |
| `link_pairs` | each symbol's two ends (`ends`, default value `end = 1`) are joined by one line of its cells; with `fill` every cell is used |
| `every` | every part of `select` (default the cells) but those meeting `unless` meets `has`; or `at_least` of them |
| `relations` | each `{ a, b, rule }` of `list` holds (less, greater, differ, match, next) |

A value test (`of`, `has`, `seers`...) is `{ value = V or a list, name = N }`, `{ filled = bool, name }`, a selector
(a text), or a list of tests (any).

### Tests

`krolmeister-engine/tests/neo-kit-logic`, a script a sample: `sudoku` (4 by 4), `sudoku_errors` (lost on errors),
`sudoku_moved` (parts moved, looks, notes, on-screen keys), `sudoku_hard` (a level's board), `gen_sudoku` (a generated
board), `nonogram` (5 by 5), `nonogram_try` (judged on Try, crosses), `mines` (4 by 4), `mines_lose`, `mines_ring` (on a
graph), `mines_random`, `gen_mines` (generated), `chain`, `bridges`, `queens`, `shikaku`, `magnets`, `counts`,
`light_up`, `sight`, `skyscrapers`, `totals`, `flow`, `pattern`, `words`, `words_miss`, `words_rounds`, `hangman`,
`hangman_lose`, `hangman_rounds`, `anagram`, `anagram_try`, `anagram_insert` (an extra answer), `rotors`, `discs`,
`table`, `cryptogram` (the kept alphabet read again), `code`, `code_lose`, `code_short`.

## Generators (G7, `46_kit_generators.lua`)

Generators make boards from a seed: the same seed gives the same board on every platform. A board is plain data,
which a preset (or a maker's own Lua) turns into structures, parts and goals.

`R.kit.generate(spec)` (for a maker: `neo.puzzle.generate(spec)`) returns a board, or nil and why. `spec.kind` names
the generator; its other keys are the generator's options below.

- `seed`: the board's seed. Without one, the generator takes one draw of the kit's random numbers as its seed, so the
  board follows the manifest's seed (or `R.kit.seed`, a puzzle's `seed`, `test kit seed`). Beyond that draw the kit's
  stream is not touched: the board's own numbers come from a private stream of the same kind.
- Every board carries `kind` and `seed` (the seed used, so a board can be made again).
- Grids are rows of lists, `[r][c]` from 1; an empty cell is `false`. A cell named in text is `"R:C"`.
- `unique` (default true where a generator has it): the board's clues allow one solution only. A counting solver
  checks it, within `budget` steps (default 200000); a check that runs out counts as not proven, so the clue stays.

| Kind | Options (defaults) | Board |
|---|---|---|
| `sudoku` | `size` (9; boxes by size for 4, 6, 8, 9, 10, 12, 16), `box_rows`, `box_cols`, `givens` (none: as few as stay unique), `unique` | `rows`, `cols`, `size`, `box_rows`, `box_cols`, `solution`, `givens` (numbers or false), `given_count` |
| `nonogram` | `rows` (5), `cols` (5), `density` (0.55), `unique`, `tries` (200 boards) | `solution` (true or false), `row_clues`, `col_clues` (runs; `{}` for an empty line), `pattern` (text rows, `#` filled, `.` empty: a `states` goal's `grid`) |
| `number_chain` | `rows` (5), `cols` (5), `diagonal` (false), `givens` (none: as few as stay unique), `ends` (true: 1 and the last always shown), `unique`, `moves` (path changes; 20 a cell) | `solution` (1 to rows times cols, each next to the one before), `givens`, `given_count`, `diagonal` |
| `minesweeper` | `rows` (8), `cols` (8), or `nodes` and `links` (pairs of node numbers) for any graph; `mines` (one cell in six), `safe` (a cell, `R:C` or a node, kept clear), `safe_neighbors` (true: its neighbors too), `reveal` (`all`, or how many safe cells are shown), `unique` | `mines` (true or false), `counts` (mines next to each safe cell; false on a mine), `shown`, `list` (the mines' cells), `count`; a grid also `pattern` (`*` a mine). On a grid every cell's eight neighbors count |
| `slider` | `rows` (3), `cols` (3), `moves` (20 a cell), `gap` (`last`, `first` or `R:C`: where the gap is when solved) | `order` (tile numbers, 0 the gap), `gap`, `solved_order`, `solved_gap`, `moves`. Made by moves of the gap from the solved board, so it can always be solved; never solved as it starts |
| `tiles` | `rows` (8), `cols` (8), `values` (1 to 5; values or piece kinds), `weights`, `match` (3), `no_match` (true: no line of `match` at the start), `has_move` (true: one swap makes a line), `tries` (50) | `values` |
| `toggles` | `rows` (5), `cols` (5), `presses` (a third of the cells), `states` (2), `pattern` (`plus`, `x`, `ring`, `self`: what a press changes) | `state` (0 to states - 1), `presses` (the cells pressed from a clear board: pressing each `states - 1` more times clears it) |
| `bridges` | `rows` (7), `cols` (7), `islands` (one cell in five), `max` (2 bridges between two islands), `unique`, `tries` (100) | `islands` (`{ r, c, n }`: n bridges meet it), `links` (`{ a, b, count }` by island number: the solution) |

Options marked by level in the schemas (`size`, `rows`, `cols`, `givens`, `mines`, `density`...) are those a preset
offers per difficulty.

### Calls

| Call | What |
|---|---|
| `R.kit.generate(spec)` | a board (above) |
| `R.kit.count_solutions(board[, limit, steps])` | how many solutions the board's clues allow, counted up to `limit` (2); the first found; and whether the count finished within `steps`. For `sudoku`, `nonogram`, `number_chain`, `minesweeper` and `bridges` (also `neo.puzzle.count_solutions`) |
| `R.kit.solve_board(board)` | the first solution (as the board's `solution`, `mines` or `links` are written), or nil (also `neo.puzzle.solve_board`) |
| `R.kit.refill_value(p, spec, place)` | a value for an emptied place of a tile game, by the kit's random numbers: one of `spec.values` (by `weights`) that makes no line of `match` with the place's neighbors as they are now (unless `no_match = false`). The places' values are `name` (default `value`), or with `of = "pieces"` the kind of the piece on top |
| `R.kit.gen_rng(seed)` | a private stream: `random()`, `random(n)`, `random(a, b)`, `shuffle(list)`, as the kit's |
| `R.kit.register_generator(name, { schema, make(spec, rng), count(board, limit, budget) })` | a new generator; `make` returns a board or nil and why. The registry is made in `12_kit_contract.lua`, so any kit file registers its generators as it loads |

`--kit-schema` writes the generators' schemas as `generators`. A preset that offers generated boards takes a
`generate` option (a generator spec, with its own seed or none) and calls `R.kit.generate` as it expands (with a
seed) or as the puzzle opens.

### Tests

`krolmeister-engine/tests/neo-kit-gen`: `seed.txt` (every generator twice from one seed agrees, another seed
differs, every logic board has one solution, some boards' prints kept), `auto.txt` (a board without a seed follows
the kit's seed), `nonogram.txt` (a generated 6 by 6 nonogram, a wrong try, then solved by play) and
`nonogram_moved.txt` (the same board placed elsewhere with a cell moved by the layout, solved).

## Steering and mazes (P12, `31_preset_mazes.lua`)

Seven presets where the player moves a figure: `steer`, `drive`, `maze_chase`, `program_path`, `stealth`, `fp_maze`
and `dig`. The figure moves on a grid's places (B2), or freely in the scene's points; what moves by itself (hazards,
a chaser, pursuers, watchers) moves by B6's movers. Each preset expands into structures, parts, takes, runners,
goals and a lose rule, so its parts are parts as any other (the layout moves and restyles them, `test kit parts`
lists them). A preset's own play (pursuers, a program's run, digging, walking a maze) is kept in the puzzle's
`maze_play`, so a detached puzzle plays the same (`behavior_of`).

The interface parts follow the game's theme ([neo-design.md](neo-design.md)): the arrow buttons, the program's commands,
Run, Undo and Clear, the first-person turns and Use, and dig's Pace, Dig and Back are `look_kind = "button_face"`
(arrows as the icons `up`, `left`, `right`, `down`); the program's slots are `raised` with `text`; dig's bearings are
`control` faces, the chosen one `mark`; the program's preview line is `mark`. The figures, boards, hazards and the
first-person view are the sketch palette, as they stand in for the game's pictures.

### What the file adds to every kit puzzle

**The take `steer`.** The part moves freely; where it lies is its values `x` and `y` (its top left, placed as B6's
movers place parts).

| Option | Default | What it does |
|---|---|---|
| `mode` | `step` | `step`: each direction its `key` take raises (`keys = { left = "left", ... }`) moves it `step` points (20). `drive`: left and right turn its heading by `turn` degrees (15), up and down change its speed by `accel` (40) between `min_speed` (0) and `max_speed` (240); it goes on along its heading. `follow`: it goes toward the pointer at `speed` points a second (150), only while the button is down unless `hold = false` |
| `heading`, `start_speed` | 0, 0 | As it starts (degrees clockwise from up) |
| `bounds` | the puzzle | `{x, y, w, h}` it stays inside |
| `blocks` | none | A selector of parts it cannot enter (it slides along them) |
| `roads` | none | Boxes, or a selector of parts. Off them (its middle outside all), `off_road`: `free` (the default), `block` (it cannot leave them) or `slow` (its speed times `slow`, 0.4) |
| `wind` | none | `{x, y}` points a second that carry it; its values `wind_x` and `wind_y` take the place of these when set |
| `path`, `tolerance` | none, 20 | Points to keep to |

The take shares its key and pointer code with G1's actors: its keys come through B3's `key` take (`hold_ms` there:
a key held steps or turns again every so long), and `follow` moves by `R.kit.toward`. The presets `steer` and
`drive` take `hold_ms` (0) for their arrow keys.

Values: `heading` and `angle` (the same; a part with `spin` turns with it), `speed`, `off_road`, and with a path
`progress` (the share of the path's points reached in order, 0 to 100) and `off_path` (its middle farther than
`tolerance` from the path). A step raises `move` (`{ from, to, dir }`). A drive stopped by what it meets stops.

**The goal `touching`.** `{ kind = "touching", part, with, all, order, inside }`: the parts `part` names meet those
`with` names. On places (a piece, or a part with a `pos`), meeting is being in the same place, and `with` may name
places (`"cell:3:5"`); else the boxes overlap (`inside`: the middle within). Any of `with` (the default), `all` of
them, or each in turn, `order` (as `with` lists them; each met gets the value `reached`). Its count is the number met
(for `progress`).

**The goal `seen`.** `{ kind = "seen", part ("player"), watchers ("group:watcher"), range, cone, facing, facings,
hide, blockers, opaque, name, show, color }`: a watcher sees the part.

- A watcher faces the way it last moved; until it has moved, its value `facing`, else `facings[ID]`, else `facing`
  (`S`). Its value `facing` follows (a letter on places, whole degrees in points).
- On a grid, it sees its own place and `range` places (3) the way it faces, stopped by a wall, an edge, a place whose
  value `name` (`tile`) is among `opaque` (`#`, `wall`), or a place `blockers` names.
- In points, it sees within `range` points (200) and `cone` degrees (60) of its facing, unless a `blockers` part
  stands between.
- A part on a `hide` place, or with its middle over a `hide` part, is not seen.
- With `show` (true), each watcher's sight is drawn over the board (the parts `sight:ID`, look kind `sight`, in
  `color`, a pale yellow by default). `R.kit.sight(p, spec, watcher)` gives `{ cells }` or `{ cone }`.

**The look `fp_view`**: a first-person view down a grid maze from a piece's place and facing (below).

Events added: `ran`, `fell`, `dug`, `found`, `out`.

### `steer`

For the solver (`solve`): stepped by keys, the fewest steps on the step grid clear of walls and hazards to the goal;
following a path, the pointer held and moved along it at the figure's speed.

A figure (`avatar`) steered by the arrow keys (`mode = "keys"`, a `step` a press) or toward the pointer (`follow`, at
`speed`), past `walls` (boxes, parts `wall:N`) and moving `hazards`, to the `goal` (a box, the part `goal`). Each
hazard is `{ id, x, y, w, h, color, route (points), speed, rule, heading, at_wall, bounds, path, loop }` (the part
`hazard:N` in the group `hazard`, moved by a mover when it has a route, heading, path or rule). With a `path` (cloth
under a needle) there is no goal box: the figure's middle must stay within `tolerance` of the path to its end.
`limit_ms` (by level) is an air or time limit (the clock `clock:time`, shown as `limit_display`). Touching a hazard,
leaving the path or running out of time loses; the loss runs `on_hit` (`reset`, the default; `none`, `leave`,
`wrong`). Other options: `start` (x, y), `size`, `bounds`.

### `drive`

A vehicle (`vehicle`, from `start`, `size`, `heading`) on a map seen from above (the puzzle's `picture`): left and
right turn it by `turn`, up and down speed it up and slow it by `accel` up to `max_speed` (`reverse`: it goes
backward too). `roads` are boxes (parts `road:N`); off them, `off_road`: `slow` (the default), `block`, `free` or
`lose`. The `destinations` (boxes, `dest:N`, each lit as reached) are reached in order; with more than one, a count
shows. A `chaser` (`{ path = { {x, y, ms}, ... }, w, h, color, race }`, the part `chaser`) goes along its recorded path:
touching the vehicle loses, and with `race`, so does its getting to the end first. `wind` ({x, y} points a second)
carries the vehicle and `gusts` (`{ at_ms, x, y }`) change it as time goes. `hazards` as for steer; `limit_ms`; the
loss runs `on_lose`. A second chance is the kit's own (`second_chance = true`, B7).

### `maze_chase`

The player's piece (`player`, at `start`) is moved through a walled grid to an `exit` (R:C, a list) by the arrows
(`go:up`, `go:left`, `go:right`, `go:down`, each pressed by its arrow key too; at the bottom right unless `controls`
places them) or by a click on the place beside it. `pursuers` (`pursuer:N`, each `{ at, steps, rule, color }`) come
after it. With `turns` (the default) each pursuer takes its `steps` (`steps`, 2, by level) after each of the
player's moves, by its `rule`: `horizontal_first` (across toward the player if it can, else up or down),
`vertical_first`, or `shortest`. Without turns they chase it in time, a step each `step_ms`. Being caught loses
(`on_caught`). The board: `maze` (walls drawn in text rows, B2's picture form; the grid's size is read from it), else
`rows`, `cols` and `walls`; `holes`; `cell_size`; `x`, `y`.

### `program_path`

For the solver (`solve`): the shortest program (tried as the figure runs it, within the counts and slots) that lights
every light and ends on the goal, then Run.

Commands are chosen, then run by a figure (`figure`), one each `step_ms` (by level). The board is text rows
(`board`, by level); `legend` changes what a character is:

| Character | Place |
|---|---|
| `.` | floor |
| `#` | wall |
| `S` | the start (the figure faces `facing`) |
| `G` | the goal |
| `L` | a light |
| `P` | a pit: falling in fails the run |
| `B` | a barricade, closed until a switch is passed (value `open`) |
| `W` | a switch: opens or shuts every barricade |

Each place holds its value `tile`; a light holds `on` (1 when lit). Commands (`commands`; `labels` names their
buttons): `forward`, `left`, `right` (turns), `jump` (two places on, over anything but a wall) and `light` (lights the
light it stands on; with `light_on = "pass"` lights are lit by passing). A step into a wall stands (`bump = "fail"`:
fails the run).

Parts: `cmd:NAME` (adds the command; `counts` limits how many of each, shown as the button's value `count`),
`prog:1` to `prog:N` (`slots`, by level; a click takes that command out), `run`, `undo`, `clear`. As the run ends,
`ran` is raised and the goals are judged (`check = "on:ran"`): every light lit, and the figure on the goal, where the
board has them. A run that fails (`fell` raised for a pit) or ends short is a wrong try (`fail_text`): the figure goes
back, the program stays. `preview` draws the way the program would go (the parts `preview:N`). `limit_ms` is a
losing timer; `tries` failed runs lose.

### `stealth`

The player's figure (`player`) gets past watchers (`watcher:N`, in the group `watcher`) to the `exit`, out of their
sight (the goal `seen` as a lose rule; `range` and `cone` by level; `show_sight`). Being seen loses (`on_seen`).

- `space = "grid"` (the default): the board as for maze_chase; the player walks by the arrows, their keys, or a click
  beside it; each watcher is `{ at, route (places), facing, step_ms, wait_ms, loop, color }`; `hides` are places
  (drawn `Hide`); `blocks` are places that stop steps and sight.
- `space = "points"`: `start` is x, y; the player is steered by the keys (`step` points a press); `exit`, `hides`
  (parts `hide:N`) and `walls_points` (parts `wall:N`, which stop steps and sight) are boxes; each watcher is
  `{ x, y, w, h, route (points), speed, facing, wait_ms, loop, color }`.

### `fp_maze`

A maze walked place by place in a first-person view. The board is as for maze_chase (`maze`, or `rows`, `cols`,
`walls`); the walker (`walker`) starts at `start` facing `facing` (N, E, S or W; its value `facing`). The part `view`
(`view`, a box; 480 by 300 in the middle by default) draws the corridor ahead `depth` places deep (`wall_color`), or
the picture `views["R:C:F"]` names; a sign `signs["R:C:F"]` is read on the wall ahead; an exit ahead shows light.
`fp:left`, `fp:forward`, `fp:right` and `fp:back` (turn about) walk and turn, by the arrow keys too. Reaching an
`exit` solves it; a wrong way (`outs`) leads out (`out` raised): back to the start with a wrong try (`on_out =
"start"`, saying `out_text`), the puzzle left (`leave`) or lost (`lose`). With `show_map` the grid is drawn too.

With `over = "scenes"` the maze is walked over the game's own scenes instead: the puzzle hands over to a scene
puzzle (G6) of the same id built from the same options (a scene a place, a Forward place, turning by the edges), and
goes to its start. A game that may be saved inside it declares it as it loads:
`neo.scene_puzzle(id, R.kit.fp_maze_scenes(options))`.

Mechanisms (walked in the puzzle; not carried over to scenes):

- `switches["R:C:F"] = { open, close, toggle, label, say, flag, sound }`: a switch on the wall ahead at that place
  and facing, drawn on the view. The part `fp:use` (`use_label`, default "Use"; there only when there are switches)
  works the one ahead: the walls `open` lists come down and those `close` lists go up (each `R:C:D`, the wall on side
  D, one of N, E, S, W, of place R:C). With `toggle` (the default) a second use puts them back; with `toggle = false`
  a switch stays on. The view's value `switch:R:C:F` is whether it is on; `flag` follows it, `say` and `sound` play,
  and `switched` (`{ switch, on }`) is raised. A reset puts every wall back.
- `pushers["R:C"] = { to, facing, say }`: a place that carries the walker on to `to` (turned to `facing` when given)
  as it steps there, raising `pushed` (`{ from, to }`); a pusher may carry it onto another (up to eight), onto a way
  out (`exit` solves it) or onto a wrong way.

### `dig`

For the solver (`solve`, walk mode): the digger paced to each hidden spot wanted and dug.

A dig grid (`rows`, `cols`, `cell_size`, `x`, `y`) with hidden `spots` (R:C, by level); `find` of them (0: all) must be
found. `marks` (R:C to a label) are landmarks. By `mode`:

- `click`: a click on a place digs it;
- `walk`: a digger (`digger`) starts at `start`; `bear:N`, `bear:E`... choose a bearing (`bearings` 4 or 8; the one
  chosen has the value `chosen`), `pace` walks a place that way, `dig` digs under it, `back` returns it to the start.

A place holds `ground` (`plain`, `dug`, `found`, `sand`; looks `by_ground`), `found` (1 on a found spot) and `sand`
(a count). A miss piles sand on a neighbor (`pile`: `none`, `next` the way `pile_dir` points, `random`); a place
with sand takes digs to clear (`sand` a pile) before it can be dug. Digs raise `dug` (`{ miss }` or `{ cleared }`) and
`found`. `digs` (by level; 0: any) is how many digs there are before the puzzle is lost (the readout `digs` counts
down; `on_lose`). `needs` names what must be held to dig (`item:ID`, `tool:KIND`).

### Tests

`krolmeister-engine/tests/neo-kit-mazes`, one solved, one lost or wrong, one changed for each preset:

- `steer.txt`, `steer_hit.txt`, `steer_path.txt` (following the pointer along a seam, pulled off it once),
  `steer_held.txt` (the arrow held, the figure stepped every 150 ms by `hold_ms` to the goal);
- `drive.txt` (up a road to its end, turned, along the next), `drive_lose.txt` (a chaser, and a gust off the road),
  `drive_moved.txt` (the destination moved by the layout);
- `chase.txt`, `chase_caught.txt`, `chase_timed.txt` (a maze in text rows, a pursuer in time, a click beside the
  player, a moved arrow);
- `program.txt`, `program_fall.txt` (a pit; a command taken out), `program_switch.txt` (another board with a switch
  and a barricade, counts, a preview, Run moved);
- `stealth.txt`, `stealth_seen.txt`, `stealth_points.txt` (in points, under a watcher behind a hiding place);
- `fp.txt`, `fp_out.txt`, `fp_keys.txt` (keys, the map shown, the view moved), `fp_scenes.txt` (over scenes),
  `fp_switch.txt` (a switch opening a hidden passage), `fp_switch_wrong.txt` (worked twice it shuts; a wrong way out),
  `fp_push.txt` (the map shown, a relabeled Use moved by the layout, a switch that stays on, a pusher to the way out);
- `dig.txt` (a miss's sand cleared), `dig_lose.txt`, `dig_walk.txt` (paces and bearings).

## Ball and physics (P14, `33_preset_ball.lua`)

Three presets on the kit's physics (G2): `ball`, a table played with a ball; `drop_machine`, tokens dropped into
cases; and `physics_stack`, pieces fitted into a box. Each expands into one `physics` structure, its parts and a goal,
so its bodies are parts as any other (the layout restyles them, `test kit parts` lists them), and a detached puzzle
plays the same (`behavior_of` keeps the table's play; the expanded options are kept in the puzzle's `ball_table` or
`stack_table`). The base is data (no Lua functions): the table part `ball:pad` is `inert` and takes `press` when the
shot is `drop` or `serve` (the behavior drops or serves on that event); `stack:pad` is `inert` and takes `press` in
`drop` mode; the Turn part `stack:turn` is a `press` take with `look_kind = "button_face"`; the box `stack:fit` has
the look kind `outline` (added here: an unfilled box of the look's color, else the theme's `mark`, `outline_width`
points, default 2). The readouts `ball:NAME` are on the theme's `veil` in `veil_text` (`text_body`); the aim line,
the dropper and the fit box are `mark` unless `aim_color` or `fit_color` says otherwise.

### `ball`

`neo.puzzle.ball({ table = "mini_golf", shots = 4, holes = { { x = 500, y = 200, r = 18, win = true } } })`

`table` (`pachinko`, `mini_golf`, `skee_ball`, `bricks`, `air_hockey`) gives the defaults for every option below that
the maker leaves out; every option can be given on any table. `ball`, `paddle`, `mallet`, `opponent`, `pin_grid` and
`brick_grid` are joined field by field with the table's (`ball = { color = "orange" }` keeps its size).

| Table | What it is |
|---|---|
| `pachinko` | A board of pins; the ball is launched to the right from the top left with the power of a held press, and falls into one of five pockets (10, 20, 50, 20, 10); 10 balls, 100 to score |
| `mini_golf` | Seen from above, no gravity; the ball is pulled back and let go (power by the pull), rolls, slows and stays where it stops; a hole takes it when it is slow enough; a block; 6 strokes; a ball off the table comes back with a stroke added |
| `skee_ball` | A lane the ball rolls up, aimed at the pointer with a charge that rises and falls; rings of 10 to 50 take the ball as it slows over them, a gutter at the bottom; 9 balls, 150 to score |
| `bricks` | A paddle under the pointer (or the keys), the ball served off it by a click and sent back by where it meets the paddle; four rows of bricks; 3 lives; won when every brick is broken |
| `air_hockey` | The player's mallet under the pointer in the bottom half, the opponent's in the top; goals in the middle of the top and bottom walls; first to 3 |

| Option | What it does |
|---|---|
| `bounds` | The table, `{x, y, w, h}`: the walls' place, where a ball is off the table, and the part `ball:pad` that takes the clicks and presses of a shot |
| `walls`, `wall_restitution`, `show_walls`, `gravity` | As the physics structure's |
| `goal_gap` | The top and bottom walls have a gap of so many points in their middle (fixed bodies `rail:N`) |
| `ball`, `start` | The ball (a body: `r`, `color`, `picture`, `density`, `friction`, `restitution`, `linear_damping`, `bullet`) and where it starts. Its part is `ball` |
| `pins`, `pin_grid` | Pins (`pin:N`, each `{x, y, r}`), and pins in rows (`pin:R:C`: `rows`, `cols`, `x`, `y`, `dx`, `dy`, `r`, `stagger`); `pin_grid = { rows = 0 }` for none |
| `obstacles` | Walls, bumpers, dividers and funnels: bodies (`block:N`), fixed unless `static = false` |
| `holes` | Holes, pockets, rings, cases and goals: parts (`hole:N`, or their `id`), drawn as circles (`r`) or boxes (`w`, `h`) under the ball: `x`, `y` (the middle), `score` (to the player), `against` (to the opponent), `win` (sinking here wins the round), `sink_speed`, `label` (else the score), `color`, `looks`, `picture` |
| `sink_speed` | A hole takes the ball when its middle is over the hole and it is slower than this (points a second; 0: at any speed) |
| `bricks`, `brick_grid` | Bricks (`brick:N`: bodies with `hits` and `score`), and bricks in rows (`brick:R:C`: `rows`, `cols`, `x`, `y`, `w`, `h`, `gap`, `hits`, `score`, `colors` by row). A broken brick is no longer drawn |
| `paddle` | The paddle (part `paddle`): `w`, `h`, `y`, `x` (where it starts), `control` (`pointer` or `keys`), `key_step`, `color`, `picture` |
| `mallet`, `opponent` | The player's and the opponent's mallets (`mallet:you`, `mallet:them`): `r`, `speed` (the most, points a second), `home`, `color`, `density`. The opponent defends its goal and, with the puck in its half, comes round behind it and drives it at the player's goal (per level) |
| `shot` | `aim` (press on the table and let go), `drop` (a click drops the ball from the dropper), `serve` (a click sends it off the paddle) or `none` (the ball is always in play) |
| `aim`, `launch_angle` | Aimed `toward` the pointer, `away` from it (pulled back), or `fixed` at `launch_angle` (degrees clockwise from the right) |
| `power_by`, `charge_ms`, `curve`, `wobble`, `pull_max` | Power by the time held (the aim take's `charge_ms`, `curve`, `wobble`), or by the `distance` pulled (`pull_max` for full power) |
| `speed_min`, `speed_max` | The slowest and the fastest shot (points a second) |
| `ball_speed`, `serve_angle`, `max_angle` | A served ball's speed; its angle from straight up; the widest angle the paddle sends it back at (from its edge) |
| `drop_y`, `drop_range`, `chooser`, `sweep_speed` | Where a dropped ball starts: at `drop_y`, between `drop_range` (`{x1, x2}`), under the pointer or (`sweep`) where a dropper sweeping at `sweep_speed` is; the pad's value `drop_x` is the place |
| `keys` | The keys (B3's `key` take on the pad): `left`, `right` (the paddle), `press` (a serve or a drop). With `control = "keys"`: the arrows and the space bar |
| `aim_color` | The aim line's and the dropper's color (else the theme's `mark`) |
| `goal` | A round is won by `score` (`target` reached), `hole` (the ball sunk in a `win` hole), `clear` (every brick broken) or `points` (`points` goals first) |
| `shots`, `target`, `targets`, `rounds`, `lives`, `points` | Balls (or strokes) a round (0: no end); the score to reach (by round: `targets`); rounds; lives (a ball off the table loses one); goals in a match |
| `returns`, `out_penalty`, `out_margin`, `stop_speed`, `rest_ms`, `shot_ms` | After a shot the ball goes back to its `start` or `stays`; strokes added for a ball off the table (it comes back to where it was hit); off the table past so many points; a rolling ball is stopped below `stop_speed`; a shot ends at rest for `rest_ms`, or after `shot_ms` |
| `tries`, `time_ms`, `lose_outcome`, `wrong_text` | Rounds lost before the puzzle is lost, and the time it may take (B5's `lose`); its outcome (a name, or a table of B5's: words said, flags set, a reset...); the words said as a round is lost |
| `readouts`, `readout_at` | The readouts shown at the table's right (`score`, `balls`, `strokes`, `lives`, `points`, `round`), as parts `ball:NAME` |

A round is lost when its balls are used up, its lives are gone, or the opponent reaches `points`: that is a wrong try
(the words of `wrong_text`, else the puzzle's), and the round begins again (scores and balls new, bricks back). Each
round won begins the next, with its own target; the last solves the puzzle (the goal kind `ball_table`).

The part `ball:score` holds the values `score`, `used` (balls or strokes), `left`, `lives`, `against` and `round`;
each hole its `count` of balls taken; each brick its `hits` left. Events: `shot` (on `ball`: `{ speed, power }`),
`sunk` (on the hole: `{ ball, score, against }`), `out` (on `ball`), `broke` (on the brick: `{ score }`), and the
physics' `contact`.

Words (the manifest's `texts`): `ball_score` ("Score: {score}"), `ball_balls` ("Balls: {left}"), `ball_strokes`
("Strokes: {used}"), `ball_lives` ("Lives: {lives}"), `ball_points` ("You {score} : {against} Them"), `ball_round`
("Round {round} of {rounds}").

The tables' paddles and mallets are bodies of the physics world (moved to the pointer, or toward it at their speed),
so the ball and the puck bounce off them as off any body; they are not the arcade stage's (G1) actors.

### `drop_machine`

The same options as `ball` but `table`, with these defaults: a board of pins with walls at the sides and the bottom,
tokens (`ball`) dropped from `drop_y` 90 where the table is clicked (`chooser = "pointer"`; `sweep`: a dropper that
sweeps at `sweep_speed`), four cases at the bottom (0, 10, 30, 10); 5 tokens, 50 to score.

### `physics_stack`

`neo.puzzle.physics_stack({ mode = "drop", pieces = { { w = 60, h = 200 }, { w = 100, h = 100 } } })`

| Option | Default | What it does |
|---|---|---|
| `bounds`, `walls`, `gravity`, `show_walls` | `{340, 100, 600, 500}`; left, right, bottom; `{0, 600}`; false | The table, as the physics structure's |
| `fit`, `box_walls`, `fit_color` | `{490, 400, 300, 200}`, true, the theme's `mark` | The box every piece must rest in (the part `stack:fit`, an outline); with `box_walls` it has sides and a floor (`box:left`, `box:right`, `box:floor`) |
| `pieces`, `piece` | three: 200 by 60, and two 100 by 100 | The pieces (`piece:N`): bodies (`shape`, `w`, `h`, `r`, `points`, `x`, `y`, `angle`, `color`, `picture`, `looks`); `piece` gives every piece's `density`, `friction`, `restitution`. Each waits where it is given (one under another at the table's left, if not) |
| `mode` | `drag` | `drag`: each piece waits until it is dragged (held to the pointer), and a right click turns it; `drop`: the pieces are given in turn, hanging at `drop_y` under the pointer, and a click on the table (`stack:pad`) drops the one given |
| `turn_step` | 90 | A turn, in degrees (0: no turning); the Turn button (`stack:turn`) turns the piece given, or the last one dragged |
| `drop_y`, `next_ms`, `keys` | 60 under the table's top, 700, `{ up = "turn", space = "press" }` | Where a piece is given; the time before the next; keys on the pad |
| `for_ms` | 2000 | Solved when every piece has rested inside the box so long (G2's goal `still`) |
| `check` | `auto` | `try`: judged when the Try part is pressed |
| `fall`, `out_margin` | `wrong`, 80 | A piece past the table's edges by so much goes back where it waited; with `wrong` that is a wrong try |
| `tries`, `time_ms`, `lose_outcome`, `wrong_text` | | As `ball`'s |

Events: `turn` (on the piece: `{ from, to }`), `drop` (on the piece given, as it is dropped), and the physics'
`pick`, `release` and `contact`. The word `stack_turn` ("Turn") is the button's.

### Tests

`krolmeister-engine/tests/neo-kit-ball`, at the manifest's seed 14:

- `pachinko.txt` (two shots of other power: 10, then 50), `pachinko_lose.txt`;
- `golf.txt` (two strokes, the ball staying where it stopped), `golf_moved.txt` (the hole moved and relabeled by the
  layout, a bumper in the way, the ball recolored), `golf_lose.txt`;
- `skee.txt`, `skee_rounds.txt` (two rounds with targets of their own, the second lost once);
- `bricks.txt`, `bricks_lose.txt`, `bricks_keys.txt` (the paddle by keys, one brick of two hits);
- `hockey.txt` (a goal past the opponent), `hockey_lose.txt` (the opponent's goal), `hockey_moving.txt` (an
  opponent that moves, from a home by the right wall, beaten to the puck), `hockey_lose_outcome.txt` (the lose
  outcome a table: words said and a flag set);
- `drop.txt`, `drop_sweep.txt` (a sweeping dropper, a funnel, cases of other sizes), `drop_lose.txt`;
- `stack.txt` (dragged and turned), `stack_drop.txt` (given one at a time, turned by key and by button, a smaller
  box), `stack_try.txt` (judged by Try, wrong, lost).

For the solver (`solve_moves`, `solve_state`, `solve_near` on `ball` and `drop_machine`): while the ball waits, the
pad's charge held for a tenth of the charge time up to all of it, drags pulled back from the ball eight ways at four
lengths (aimed away by distance), or tokens dropped at five places; each with a wait for the ball to rest. States by
score, shots, lives, round and where the ball lies; nearer the goal the higher the score, or the nearer the ball to a
winning hole.

Answers played (`solve`, by R.solver.play_out): a paddle table (`bricks`) served, then its paddle kept where the ball
will come down (the path folded off the side walls), set off from the ball so it goes back toward the nearest brick
left, by the pointer or the paddle's keys as its control says; a mallet table (`air_hockey`) with the mallet taken back
behind the puck on the line from the opponent's goal and run through it while the puck is in the player's half, else
waiting before its own goal. `physics_stack` in drop mode answers directly: each piece given turned (Turn) to the turn
of the fewest rows in `fit` that still lies within its width, dropped over the box's middle, then a wait of `for_ms` for
them to rest.

## Puzzles across scenes (G6, `45_kit_scenegraph.lua`)

For the solver: a scene puzzle is met as its scenes are entered and counted solved once its flag `solved.ID` is
set; the search over the game's states plays it. Exploring, a state counts as new for what it has set, for the
state the runtime keeps in S by name (a spot dug once), for the place and facing it stands at, and for each of
those had at that place, so that a place come back to with something new in hand or done is searched on.

A **scene puzzle** is a puzzle whose board is the game's own scenes and facings. Walking among them is its move, and
its state (where the walker is, the scenes walked, spots dug, patrols on their rounds) is kept in the save while the
player walks, also out of its scenes and back. It is never modal: it is live whenever the player is in one of its
scenes. It covers first-person mazes, digging in scenes and hiding from a patrol.

It is declared with the game's scenes, not opened: `neo.scene_puzzle(id, def)` (or `neo.scene_puzzle "id" { ... }`)
returns its handle. `R.kit.scene_puzzle(id[, def])` is the same; without `def` it gives the handle of one declared.
`R.kit.scene_puzzles_of(scene)` gives the handles of those a scene belongs to.

### Its board

- `scenes`: the maker's own scenes it covers. The player walks by the scenes' own places (`go`), and each step is
  watched.
- or a grid it builds: `rows`, `cols`, `walls`, `holes` (or `grid = { rows, cols, walls, holes, mask }`; B2's square
  grid forms). Each place is a scene `ID:R:C` with the facings `N`, `E`, `S` and `W`. A facing that looks down an open
  way has a Forward place (`fwd`; `fwd_rect`, `fwd_label`), and the player turns by the scene's edges. `views` and
  `signs` (by `"R:C:F"`) give a facing's picture and the sign on the wall ahead (`sign_rect`), `descriptions` its
  words, `color` the scenes' color. `exit` (places `R:C`) solves it when no `goals` are given. Reaching one of `outs`
  leads out as `on_out` says: `start` (back to the start, a wrong try, `out_text` said), `leave` or `lose`. These are
  the names of P12's `fp_maze`.
- `start` (a scene, `"SCENE:FACING"`, or a grid's `R:C`) and `facing`: where it begins, and where "back to the start"
  sends the walker.
- `ways`: `{ id, from = "SCENE[:FACING]", to = "SCENE[:FACING]", rect | poly, label, pointer, shape, color, picture,
  when, outcome, text }`. A way with a box is a place the puzzle adds to that scene (or facing). One with no `to` leads
  nowhere: its outcome runs at once (a dead end). A way without a box names a step the maker's own places take, for
  its outcome. With `strict_ways`, a step along no way is a wrong try back to the start.
- `leave_to`: where leaving goes. Without it, leaving goes to the scene it was entered from.
- `keep`: `"always"` (the default) or `"inside"` (its state begins again as the player leaves its scenes).

### Spots and patrols

`spots`: places in its scenes, `{ id (default spot:N), scene, facing, rect | poly, label, pointer, shape, color,
picture, kind, value, values, allowed, looks, needs, needs_text, outcome, when }`.

| `kind` | A click |
|---|---|
| `press` (the default) | steps its value through `allowed` (or adds one to a number); then `outcome` |
| `dig` | digs once (value `dug`). Dug `depth` times (default 1), it is dug out (value `out`), `dug` is raised, and `find` (an item, given; or `true`) is found (value `found`, event `found`); then `outcome`. `pile = { to = SPOT, n }` (or a list) throws sand on another spot: its `depth` grows by n, and dug out, it is filled in again |
| `hide` | hides the walker there (the walker's value `hidden`, the spot's `hidden`) until it walks on |

- `needs`: an item that must be held or carried. Using that item on the spot also works.
- `looks = { by_NAME = { [value] = { picture, label, color, shape } } }`: the spot's look chosen by its value `NAME`
  (`by_value` for `value`).

`patrols`: `{ id, route (scenes, or `{ scene, ms }` pairs), step_ms (default 3000), loop (`loop`, `pingpong`, `once`),
first, rect, picture, shape (default a person), color, label, grace_ms (default 0), cooldown_ms (default 1500),
on_seen (default `"start"`), seen_text }`.

- A patrol walks its round while the player is in the puzzle's scenes (`patrols_outside = true`: always). It is drawn
  in the scene it is in.
- It sees the walker when both are in the same scene and the walker is not hidden, for `grace_ms`. Then `caught` is
  raised, `seen_text` is said (else the manifest's `seen` text) and `on_seen` runs.

### Rules

- `goals` and `answers` take the rules' forms (B5) and are judged after every step, turn, spot and sighting. Every
  predicate kind works over the puzzle's parts and the game's variables (`values`, `counts`, `var`, `all`, `any`,
  `not`). Three are added, and they work in any kit puzzle:
  - `at_scene { scene (an id or a list), facing }`: the walker is there (in a modal puzzle: the player);
  - `walked { list, mode }`: the scenes walked since the start (or since being sent back) end with the list
    (`rolling`, the default), or are the list (`strict`);
  - `visited { scenes (a list, or "all"), count }`: so many of the scenes have been visited (default: every one).
- `lose = { tries, steps, time_ms, when, outcome }`: counts since the walker began or was last lost. The default
  outcome is back to the start. `time_ms` runs only while the player is in its scenes, and not with `no_timers`.
- Outcomes are B5's, plus `"start"` (a wrong try, then back to the start) and `"out"` (the event `out` raised), also
  as table keys (`{ start = true, add = { ... } }`). A way's or spot's `text` is what a wrong try says.
- `solved_text`, `wrong_text`; `on_solve`, `on_wrong` and `on_lose` (a handler's name, or a function).
- The flags are `solved.ID`, `lost.ID` and `answer.ID.AID`.
- Settings by level and for easier puzzles: `levels` and `easier`, as a puzzle's. A way, spot or patrol named there
  (by id, or by its place in the list) takes the settings given over its own. Its scenes and boxes stay as declared.

### Parts, events and the handle

- Parts, for `R.kit.get` and `R.kit.set` on `handle.p`, and for selectors:
  - `walker` (`scene`, `facing`, `node`, `steps`, `hidden`, `inside`);
  - `node:SCENE` (`visited`, group `nodes`);
  - each spot by its id;
  - `patrol:ID` (`scene`, `index`, group `patrols`).
- Events:
  - `step` (`{ from, to, way }`; the walker's, or `patrol:ID`'s);
  - `turn` (`{ from, to }`), `press`, `dug`, `found`, `hidden`, `caught`;
  - `out` (a way out of a grid, or the player leaving its scenes);
  - `wrong`, `solved`, `lost`, `changed`.
- The handle: `h.p`, `h:state()`, `h:at()`, `h:go()` (to its start), `h:reset([go])`, `h:solve()`, `h:wrong(text)`,
  `h:lose()`, `h:outcome(o)`, `h:topology()` (its ways as a B2 grid or graph, for `R.kit.path` and the rest), and
  `h:path(a, b)` (the shortest way between two of its scenes, as scenes).
- `--kit-schema` writes its options as `scene_puzzle`, and the goal kinds with the other goals.

### Tests

`krolmeister-engine/tests/neo-kit-scenes`:

- a hedge maze of the game's own scenes: `maze.txt` (walked out), `maze_wrong.txt` (a wrong turn and a dead end lead
  back to the entrance), `maze_lose.txt` (lost by tries), `maze_kept.txt` (left midway and walked again: the scenes
  visited before still count);
- a grid of scenes it builds: `cave.txt` (walked out), `cave_out.txt` (a way that leads out), `cave_hard.txt` (another
  way out by level);
- dig spots in two scenes: `dig.txt` (dug across a walk), `dig_pile.txt` (sand thrown from the other scene; no
  shovel);
- a patrol with hiding: `stealth.txt` (hidden as the guard comes), `stealth_seen.txt` (seen in the open),
  `stealth_hard.txt` (a faster patrol by level).

## The table engine (G3, `42_kit_tables.lua`)

The structure kind `table` plays a board or card game over the puzzle's other structures. The board is their places
(a grid, a graph, a track: any of them), the pieces are theirs, and a piece belongs to the side whose `kinds` hold
its kind. The table adds sides that take turns, dice, a spinner, a deck with hands and a pile, moves declared as
patterns, rules for winning, and an opponent that looks ahead through the declared moves. The presets `board_game`
and `card_game` (P13) are made over it.

### Options

| Option | What (default) |
|---|---|
| `board` | the structures whose places are the board (every other structure's) |
| `sides` | a list of sides (`player`, `opponent`): `{ id, name, kinds ({ id }), color, label, looks, control ("player" for the first, "opponent" for the rest), route, reverse, home, waiting, stock, strength, score, show }` |
| `first` | the side to move first, or `"random"` (the first side) |
| `dice` | `{ count (1), faces (6, or a list of values), weights (one a face), use ("sum": the roll is one number; "each": each die is used for a move of its own), color }` |
| `spinner` | `{ faces, weights, color }` |
| `deck` | `{ cards (a list of { value, suit, label, color, count, values, looks, picture, w, h }; `values`, `{ NAME = number }`, are the card piece's values and what battles compare) or ranks and suits (1 to 13 in four suits), copies (1), shuffle (true), deal (cards to each side), table (cards face up on the pile), refill (cards drawn when a side's hand is empty), redeal (each side dealt again when every hand is empty), hidden (true: other sides' cards face down), back (their color), last_takes (true: the pile left at the end goes to the side that took last), max_hand (0: none; the most a hand holds by an act's draw or steal), recycle (false: an empty deck takes the discards and the pile, shuffled) }` |
| `turn` | `{ roll ("auto"; "button": the player rolls with the Roll part; "none"), sources (what a roll is made of: "dice", "spinner", "card"; default the dice and spinner given), moves (moves a turn, 1), again ({ rolls = values that give another turn, capture = true: a capture gives another turn }), pass (true: the player may pass), no_moves ("pass"; "lose"; "draw") }` |
| `route` | every side's way along the board: a list of places or a structure's id (its places in order); a side's own `route` and `reverse` take its place |
| `moves` | the move patterns (below) |
| `must_capture` | when a capture can be made, only captures may (false) |
| `win` | the ways to win (below) |
| `end_when` | what ends the game: `"no_moves"` (every side passed in a row), `"board_full"` (with place moves), `"deck_empty"` (the deck and every hand empty, with a deck), `"all_owned"` (with a flood) |
| `turn_limit` | the game ends after so many moves (0: never) |
| `opponent` | `{ strength (1 to 3, or { [level id] = n }), depth ({ 1, 2, 3 }: moves looked ahead at each strength), random ({ 0.5, 0.2, 0 }: the chance of a random move at each strength), delay_ms (400), budget (20000 positions at most), choose }` |
| `score` | what the opponent counts in a position, as weights: `pieces` (1), `captured`, `off` (3), `progress` (0.1: places along the route), `owned` (1), `books` (3), `cards` (1), `score` (2), `lines` (1 with a line rule: each open line by the square of the pieces in it), `mobility`, `waiting`; a side's own `score` takes its place |
| `show` | the count a side's readout shows (pieces; books, cards, owned or off by the game) |
| `finish` | true: the player's win solves the puzzle, a loss loses it (the kit's ends), after `end_ms` (600) |
| `on_draw` | `"reset"` (another game), `"solve"`, `"lose"`, `"none"` |
| `acts` | `{ [place] = { step, ... } }`: what happens in turn when a step ends on the place (not when a special carries the piece on): `"draw"` (a card, while the hand is under the deck's `max_hand`; `{ act = "draw", n }` for more), `"discard"` (the mover gives up a card of its choice, holding more than one), `"steal"` (the mover takes a card at random from a rival it chooses among those holding more than one; not at `max_hand`), `{ battle = VALUE }` (below). An act that waits for a choice keeps the turn until it is made |
| `battle` | `{ win_by ("forward"), lose_by ("backward"), redraw (1), finish (true) }`: in a battle the mover chooses a rival (holding a card) and a card, the rival a card; the cards' value VALUE (their `values`) is compared, and the mover's piece goes on along its route by its card's `win_by` value when higher, back by the rival card's `lose_by` value when lower, and stays on a tie. Both cards are laid on the pile (the pile before them is discarded) and each side draws `redraw`. With `finish`, a battle won on the last place a step reaches (`stop_short`) goes onto the route's end |
| `x`, `y` | the top left of the table's panel (the scene's right side) |

Without `strength`, the opponent's strength follows the difficulty level: the easiest level 1, the hardest 3, the
middle 2 (2 when the game has no levels); the player's easier puzzles option makes it 1. The opponent plays plainly in
its own way: it tries every move it may make, looks ahead as deep as its strength says (taking each roll that may come
by its chance), and counts the position with `score`; a sooner win counts for more. An act's choice is not looked
ahead: `choose = { attack, defend, discard }` gives, for each strength 1 to 3 (a list) or for all (one table), weights
of a card's values, by name, `stat` (the battle's value), `all` (every value added), `max:a,b`, `min:a,b` or
`sum:a,b`; the card scoring highest is played (attack, defend) or given up (discard). By default: attack by
`win_by` (1), the battle value (2), half each (3); defend the same with `lose_by`; discard the richest card (1), the
poorest (2, 3). The rival to battle or take from is chosen at random. Where other sides' cards are
hidden, it looks one move ahead, and asks for the rank it holds most of, or (from strength 2) a rank the other side has
asked for and still holds.

### Move patterns

Each pattern is `{ move = KIND, side (a side's id or a list; none: every side), pieces (kinds; none: the side's),
when ("stock_left", "stock_empty", or a condition), ... }`.

| Kind | What the side does | Options |
|---|---|---|
| `place` | puts a new piece on an empty place | `places` (place ids, `"family:*"`; the board), `kind` (the side's first), `stock` (pieces each side has to place), `flank` ("flip": enemy pieces in a line between it and one of the side's turn the side's; "remove"), `must_flank`, `diagonal` (false: flanking straight only) |
| `step` | moves a piece | `n` (a number, a list, `"roll"` (the whole roll), `"each"` (each value rolled); default the roll with dice or a spinner, else 1), `along` (`"links"`: straight on along the board's ways; `"route"`: along the side's route), `dirs` (the first way's direction names: up, down, left, right, e, ne, cw, next...), `diagonal`, `upto` (any number up to n, stopped by a piece), `capture` (`"remove"`, `"send_back"` (to where it began, or waiting), `"swap"` (to where the mover came from); none: no landing on an enemy), `stack` (landing on the side's own), `share` (any side's pieces may share a place; none is taken), `safe` (places where no piece is taken), `protect` (a piece beside one of its side's on the route cannot be taken), `block` (so many enemies in a row on the route cannot be passed), `bear_off` (moving past the route's end takes the piece off), `exact` (only exactly one past the end), `stop_short` (a route step that would go past the place so many before the route's end stops there; already there, it stays, and the place's acts come again), `specials` (`{ [place] = { to = place, by = n, again = true } }`, beside a track's own `special` places), `flank` |
| `jump` | jumps a piece over the next place to the one straight beyond, which must be empty | `over` (`"enemy"`, `"own"`, `"any"`), `capture` (true for enemies), `chain` (`"may"`: after a capture the same piece may jump again, or stop with Done; `"must"`), `dirs`, `diagonal` |
| `flood` | chooses a color: the side's places take it, and every place of that color touching them becomes the side's | `colors`, `forbid` (`"both"`: neither side's own color; `"own"`; `"none"`), `rows` and `letters` (the board's colors as text rows, a letter a cell), else random by the seed; a side's `home` (first and last place) starts its region |
| `ask` | asks another side for a rank it holds: the cards of that rank are handed over (and the side asks again, `again`), else it draws one (`fish`; `again_on_fish`: another ask when it is the rank asked for); `book` (4) of a rank are laid down. When no other side holds a card, it draws instead | `again`, `fish`, `again_on_fish`, `book` |
| `capture_sum` | plays a card: it takes pile cards whose values add up to its own, else it is laid on the pile | `single_first` (true: a single card of equal value must be taken), `sweep` (points for taking the whole pile, 1) |
| `draw` | draws a card | |

### Winning

Each rule is `{ kind, side (only that side wins so; none: any) }`:

| Kind | A side wins when |
|---|---|
| `line` | it has `length` (3) pieces in a straight line (`diagonal`, true) |
| `reach` | `count` (all its pieces) of its pieces are on `places`, or off the board (`"off"`, the default) |
| `capture` | it has taken `count` pieces, or (`"all"`, the default) no other side has a piece left |
| `stuck` | the side named, to move, can make no move: it loses |
| `majority` | it owns more than half the board |
| `score` | its `of` (score) reaches `at_least` |
| `most` | as the game ends: it has the most of `of` (`pieces`, `owned`, `books`, `cards`, `captured`, `off`, `score`, or a table of weights); a tie is a draw. Without it, a game that ends is a draw |

### Parts and values

| Part | What |
|---|---|
| `table:turn` (the table's prefix) | whose turn, or who won; values `turn`, `winner` (a side's id, or `draw`), `rolled` |
| `side:ID` | a side's readout; values `pieces`, `waiting`, `owned`, `hand`, `cards`, `captured`, `off`, `score`, `books`, `place` (the place along its route of its piece furthest on). A click on the player's own chooses a waiting piece to bring in, or bears the chosen piece off |
| `die:N`, `spinner` | the faces rolled (value) |
| `roll`, `pass` | buttons: Roll (`turn.roll = "button"`), Pass or Done (`turn.pass`, or a chain of jumps) |
| `color:NAME` | the flood's colors |
| `cards:ID`, `deck`, `pile` | places of a card game: a side's hand (a click on another side's chooses whom to ask, battle or take from), the deck (its `count` as its label; a click on it plays the player's `draw` move), the pile (a battle's attacking card waits there face down, and the battle's two cards stay there face up). Cards are pieces `card:N` (values `value`, `label`, `color`, and each of the card's `values`) |
| `draw` | a card game's Draw button, under the deck while the player may draw (the `draw` pattern, or an `ask` with no other side holding a card); text `table_draw_card` |

Board places of a flood hold `color` and `owner`. Pieces a side places are made as pieces (`piece:N`) with the side's
`color`, `label` and `looks`.

The player plays by clicking: a piece of the side's (the places it may go are lit), then a lit place; an empty place for
a place move; a color, or a place of that color, for a flood; a card in hand to ask for its rank or to play it (pile
cards clicked first choose what it takes). A piece clicked again while its own place is lit stays there (a step stopped
short). While an act waits on the player, the turn readout says what to choose and the cards and hands it may click are
lit: a card of its own to give up or defend with, a rival's hand (or a card in it) to take from, or a rival's hand and
then a card to battle with (with one rival, the card alone). After a capturing jump that may go on, the piece stays
chosen. A turn with no move but a pass is passed for the player after the delay.

Events: `turn` { side }, `roll` { values, side }, `played` { side, move, piece, from, to, color, rank, card, target,
takes, captured } (move also `discard`, `steal`, `attack`, `defend`), `capture` (on the piece taken) { by },
`won` { side, draw }, `battle` { stat, attacker, defender, attack, defense, attack_value, defense_value, result (won,
lost, tie), moved }.

Goals: `table_won` { side (the player's), table } and `table_over` { result = "any" | "win" | "loss" | "draw", table },
for a puzzle judged by the rules (B5) instead of `finish`.

Calls: `R.kit.table(p[, id])` (and `p.table`, the first table) gives `moves()` (what the side to move may do now:
`{ move, piece, from, to, color, rank, card, target, takes }`), `play(move)` (a move given by those fields, if
legal), `roll()`, `best([side[, strength]])` (the move the opponent would choose now), `state()` (a copy of the game's
state), `side()`, `winner()` and `restart()`. Texts in the manifest's `texts`: `table_roll`, `table_pass`,
`table_done`, `table_you`, `table_opponent`, `table_your_turn`, `table_turn` ("{side}'s turn"), `table_won`
("{side} wins"), `table_you_won`, `table_draw`, `table_rolled`, `table_side` ("{name}: {count}"), `table_deck`,
`table_discard`, `table_steal`, `table_attack`, `table_defend` (what an act asks the player to choose).

### Tests

`krolmeister-engine/tests/neo-kit-tables`:

- `won.txt` (three in a row won against strength 1), `lost.txt` (lost against strength 3);
- `graph.txt` (three in a row on a graph, a node moved by the layout, the strength given by level);
- `chain.txt` (the player as the fox: two geese taken by a chain of jumps);
- `race_player.txt` (the Roll button, a waiting piece brought in, an enemy sent back);
- the opponent against itself to the end: `race.txt` (a die, a route, a special place, bearing off), `fox.txt` (jumps,
  the turn limit), `trap.txt` (stuck), `flood.txt`, `fish.txt` (go fish), `scopa.txt` (capture by sum).

For the solver (R.kit.solve_by_structure.table, for `board_game`, `card_game` and base puzzles alike): played
(R.solver.play_out) by the move the strongest opponent would make for the player's side, taken as the player takes it
(Roll, a piece then its place, a place, a color, Pass, Draw, a rival's hand and a card, the pile's cards then the card
played); an act's choice waiting on the player's side (a card to defend with) is made whoever's turn it is, and a part
not yet there to click is waited for. A game lost or drawn that begins again is played again, up to four more times,
each searched a ply deeper (up to three). A base puzzle with a table and no goals of its own is judged by the table's
win where a side is the player's (`R.kit.structure_judges.table`); with every side the opponent's, the sides play each
other and there is nothing to solve.

## Pieces and pictures (P5, `24_preset_pieces.lua`)

For the solver: `jigsaw` gives its answer (`R.kit.solve_homes`: each piece moved home as its takes let it, picked
and put, dragged, or swapped, its page shown first by its tab or by the buttons that turn the pages, then turned home
by right clicks, or, where it turns only on the turntable, moved onto it, Turn clicked round, and moved home);
`packing` searches (`solve_moves`: each shape and
bin dragged by its middle onto each place of the board, or each corner and the middle of the outline, each shape
turned as the puzzle turns shapes, the Turn, Flip, Try and page buttons; `solve_state`: each shape's place, turn
and flip, those on a page not shown as well, and the page shown).

Five presets: `jigsaw`, `packing`, `edges`, `paint` and `layer_order`, each with `about`, `player`, `examples` and
`start` for the editor's puzzle types page, and a `help` line on every option. Each also takes the rule keys, passed on
to the base as they are: `check` (`every_change`, the default, `try`, `full` or `on:EVENT`), `answers`, `lose`,
`progress`, `wrong_on`, `reset`, `services`, `effects`, `runners`, and `more_takes` (takes added to the preset's own). A
`seed` option gives the order of a preset's shuffle (else the manifest's `seed`): the same options always give the same
board, so a detached puzzle plays the same.

### `jigsaw`

Pieces of a picture put back on a board. Without a `picture` the pieces are numbered (`labels`).

| Option | What (default) |
|---|---|
| `rows`, `cols` | the board (3 by 3; by level) |
| `piece_w`, `piece_h`, `gap` | a piece's size (80) and the space between places (0) |
| `x`, `y` | the board's top left (else centered, 60 down) |
| `cells` | free places instead of rows (`{ x, y, w, h, id }`; without `w` and `h`, `x`, `y` is the middle): round or torn pieces where they belong |
| `boards` | several boards (`{ id, rows, cols, cells, x, y, picture, label, color }`), side by side, or a page each with `pages` |
| `page_by` (`tabs`) | with `pages`: a tab a board (`tabs`), the buttons `tab:back` and `tab:on` that turn to the board before and after with its name between (`turn`: the views of one thing turned round), or `both` |
| `picture`, `picture_w`, `picture_h` | each piece shows its section of the picture (the picture's size, else the board's) |
| `guide` | the picture shown faintly on the board |
| `color`, `piece_shape` | the pieces' color and sketch shape |
| `start` | `tray` (a tray under the board), `scatter` (a heap of loose places) or `board` (on the board, swapped: enhancing) |
| `shuffle` (true), `tray` (`{ x, y, w, h }`) | the pieces' order, and where the tray or heap lies |
| `move` | `auto` (`swap` when the pieces start on the board, else `drag`), `drag`, `click` (picked, then put), `swap` |
| `snap` | how near a place a dragged piece snaps (60 points) |
| `turn` | turns (0: none; 4: quarter turns; by level) |
| `turn_by` | `right_click`, `click`, `drag` or `turntable` (a place `turntable:1` at `turntable = { x, y, w, h }`, and a part `turn`, labeled `turn_label`: each click turns the piece on the turntable a step) |
| `turned` (true) | pieces start turned |
| `lock_right`, `show_correct` | a piece put right (and turned right) stays; shows lit (by level) |

Part ids: places `cell:R:C` (with several boards, `BOARD:R:C`; free places `cell:N` or `cell:ID`); pieces `piece:N`
(numbered by their home, row by row; `piece:BOARD:N`); `tray`, or `loose:N`; `turntable:1` and `turn`; `tab:BOARD`
with pages. A piece's home is the place it is numbered by: the goal is `placed` with each piece's home, and its angle
0 when pieces turn. With several boards, a board's places take only its own pieces.

### `packing`

Shapes set, turned and flipped to fill a board: shapes of whole cells on a grid (`mode = "cells"`, the default), or
free shapes laid over an outline and judged by the share of it they cover (`mode = "outline"`: tangrams, tiles on a
grid, shapes fitted by area).

| Option | What (default) |
|---|---|
| `mode` | `cells` or `outline` |
| `board` | text rows (`"###"`, `"###"`): `#` a cell to fill, a digit a cell filled that many shapes deep, `o` a cell for a peg, `+` a cell that may stay empty, `.` none (by level); in outline mode, the outline when `outline` is not given (its cells) |
| `cell_size`, `x`, `y` | the board's cells (50) and top left (else centered, 60 down); in outline mode, where the outline's points are measured from |
| `shapes` | `{ cells, poly, values, id, color, label, at, angle, flipped }`: `cells` text rows, `#` a cell and `o` a cell with a peg; `values` rows as `cells` (a string a row, a character a cell, a digit read as a number; or a list a row, an entry a cell): each cell's value, drawn on it and added up by `row_totals` and `col_totals`; in outline mode `poly` instead (corners `{ x1, y1, ... }` in points; else the cells' outline at `cell_size`); `at` a board cell (`R:C`) for its top left to start on, or in outline mode `{ x, y }`, its middle from `x`, `y` (two L shapes; by level) |
| `bins` | `{ id, cells or poly, count, color, label, bin_color, x, y }`: each a box in the tray (`label` and `bin_color` its own) that hands out a copy of its shape at each drag, `count` of them (else enough to fill the board); a copy let go off the board goes back into its bin (by level) |
| `tray` | where the shapes and bins wait (`{ x, y, w, h }`; under the board) |
| `turn` (4), `turn_by` (`right_click`) | steps to a turn (cells: 4 or 0; outline: any, 8 for eighth turns); turned by `right_click`, `click` (left on, right back), `handle` (a knob above each shape: a click turns it a step, a drag turns it round) or `turntable` |
| `turn_free` (false) | outline mode: any angle by a drag (the handle, or the Turn button); with `turn` above 0, snapped to a step on letting go |
| `flip` (false), `flip_by` (`auto`) | shapes turned over left to right (by level); by `click`, `right_click`, `button` (a Flip button at `flip_x`, `flip_y`: flips the shape picked last) or `turntable` (a Flip button under the turntable); `auto`: `click` when turned by right click, `turntable` with a turntable, else `button` |
| `turntable`, `turn_label` (`Turn`), `flip_label` (`Flip`) | with `turn_by = "turntable"`: the turntable (`{ x, y, w, h }`; else the screen's right): a shape let go on it lies there, the part `turn` turns it a step (a right click back, a drag round) and the part `flip` flips it; a shape let go there sends the one before back to the tray |
| `outline` | outline mode: polygons to cover (`{ x1, y1, ... }`, or a list of them; points from `x`, `y`; by level) |
| `tolerance` (0.03) | outline mode: the share of the outline's area that may stay uncovered, and the share that may be covered outside it or covered twice |
| `sample` (0) | outline mode: coverage judged at points this far apart (0: a fiftieth of the outline's size) |
| `snap` (10) | outline mode: let go, a shape's corner this near a corner of the outline or of another shape on the board moves onto it (0: none) |
| `snap_grid` (0) | outline mode: let go or turned, the shape's box lands on a grid of this step from the outline's top left (tiles on a grid) |
| `margin` (40), `outline_color` | outline mode: a shape let go with its middle this near the outline's box stays; the outline's color |
| `fill` | cells mode: `exact` (every cell to its depth) or `fit` (no cell past its depth) |
| `use_all` (true) | every shape must be on the board (a bin's copies never must) |
| `overlap` (false) | cells mode: shapes may be laid past a cell's depth; outline mode: shapes covering each other are not judged |
| `turntable_drag` (true) | a drag round the turntable, off the shape, turns the shape lying on it round the turntable's middle; let go, its angle lands on a step of `turn` (any angle with `turn_free` and `turn = 0`), and `rotate` is raised |
| `row_totals`, `col_totals` | cells mode: each board row's and column's total (none or false: any; by level): the values of the shape cells covering it must add up to it (runs of numbers dragged into a grid); shown beside the board as the parts `total:row:R` and `total:col:C` |
| `pages`, `page_by` (`tabs`) | boards a page each (`{ id, label, ... }`, any board options of their own over the puzzle's: `board`, `outline`, `shapes`, `bins`, `x`, `y`, `cell_size`, `tray`...; by level), chosen by tabs, by the turn buttons (`turn`) or both, as the pages structure's `show`; every page's board must be filled |

In outline mode a shape that starts on the board (`at`) is set as if let go there: its angle on a step of `turn`,
its corners snapped (`snap` or `snap_grid`).

With `pages`, page N's ids carry its number: the grid `boardN` (cells `cellN:R:C`), the structure `shapesN`, its
shapes `shape:N:I` (unless given an `id`), its bins `bN.I`; the tabs `tab:PAGE` (or `tab:back`, `tab:on`). A page's
shapes, bins and buttons show only on it, and each page has its own `shapes_cover` goal.

Part ids: the board's cells `cell:R:C` (the structure `board`; none in outline mode), the shapes `shape:N` (or their
`id`; the structure `shapes`), a bin's copies `shape:BIN:N` and the bins `bin:BIN`, and `turntable`, `turn`, `flip`
and `handle:SHAPE`. A shape is dragged by any of it. In cells mode, let go over the board, its top left cell goes to
the cell under it when every cell of it lands on the board and no cell then holds more than its depth (unless
`overlap`); else it goes back where it was; a shape turned or flipped so that it no longer fits goes back to the tray.
In outline mode it stays where it is let go (snapped). Let go off the board, it goes back to the tray (a copy to its
bin); let go on the turntable, it lies there. Only one copy of a bin shows in it at a time. Values: `pos` (cells: the
cell of its top left; outline: `board`; `turntable`; or `false`), `x` and `y` (outline: its middle on the board),
`angle`, `flipped` and `kind` (a copy's bin); a bin's `left` (the copies in it), which its look shows.

Kinds added: the structure `shape_pieces` (`mode`, `board`, `shapes`, `bins`, `tray`, `cell_size`, `outline` and `area`
in the scene's points, `snap`, `snap_grid`, `tolerance`, `sample`, `turn`, `turn_free`, `turn_by`, `flip`, `flip_by`,
`flip_x`, `flip_y`, `turntable`, `turntable_drag`, `turn_label`, `flip_label`, `overlap`, `heights`: the board's rows,
`page`: the page its parts show on), its looks `shape_piece` and `shape_bin`, the take `shape_flip` (`by`: `click` or
`right_click`; turns the part's value `flipped` over and raises `rotate` with `{ from, to, flip = true }`), and the goal
`shapes_cover` (`structure`, `board`, `exact`, `use_all`, `tolerance`, `sample`, `row_totals`, `col_totals`): in cells
mode each cell holds what its mark says (and each row and column with a total adds up to it), every peg is on an `o` and
every `o` has one, its share that of the cells filled; in outline mode the coverage is within the tolerance, its share
that of the outline covered.

### `edges`

Pieces set, and turned, so that every touching edge matches.

| Option | What (default) |
|---|---|
| `layout` | `grid` (four marks a piece: top, right, bottom, left), `ring` (two: the side toward the turn back, then the side toward the turn on) or `wheel` (one: the inner wheel turned against an outer ring) |
| `rows`, `cols`, `cell_size`, `x`, `y` | the grid (2 by 2, 90-point cells; by level) |
| `count`, `cx`, `cy`, `radius` | the ring (as many places as pieces) |
| `outer`, `outer_radius` | the wheel's outer marks, one a place |
| `pieces` | `{ edges, id, label, color, picture, angle }`; `edges` as `"A,b,C,d"` or a list (by level) |
| `edge_colors` | a color for each mark (else each mark one of its own) |
| `match` | `same` (the same mark), or `pairs` (marks that go together, `pairs = { { "A", "a" } }`: a head and a tail) |
| `border` | the mark every side on the grid's edge must have (none: any) |
| `start` (`tray`; or `board`), `shuffle` (true), `tray` | where the pieces start |
| `move` | `auto`, `drag`, `click`, `swap` or `none` |
| `turn` | turns (4 on a grid, 2 round a ring, 0 on a wheel); `turn_by` (`right_click`, `click`, `turntable`), `turned` (true), `turntable` and `turn_label` as for `jigsaw` |

Part ids: places `cell:R:C`, `ring:N`, or `inner:N` and `outer:N`; pieces `piece:N` (the outer ring's
`outer_piece:N`); the wheel's buttons `wheel:ccw` and `wheel:cw`. A piece's marks are its value `edges`. A turned
grid piece's marks move round a side each quarter turn, and a ring piece turned half way has its sides swapped. The
look `edge_piece` shows them.

Kinds added: the goal `edges_match` (`layout`, `structure`, `outer`, `match`, `pairs`, `border`, `filled`, true:
every place holds a piece; its share is that of the edges matched), the look `edge_piece`, and the take `ring_turn`
(`structure`, `by`): a click moves every piece of the ring `by` places on.

### `paint`

Grid cells or regions filled from a palette.

| Option | What (default) |
|---|---|
| `rows`, `cols`, `cell_size`, `x`, `y` | the grid (3 by 3; by level) |
| `regions` | regions instead (`{ id, x, y, w, h, poly, picture, label, neighbors }`, and any part field) |
| `palette` | brushes (`"red"`, or `{ id, color, label, mark, stamp }`; red, yellow, blue): `mark` the letter that stands for the brush in an answer (its id's first), `stamp` text rows of a pattern painted at a click (`#` painted, `x` the cell clicked, else the middle) |
| `palette_x`, `palette_y`, `swatch` | where the brushes lie, and their size (48) |
| `mix` | `{ a, b, to, color }`: painting b over a (or a over b) gives `to` (tints) |
| `rule` | `answer`, `differ` (no two neighbors alike, every cell painted: map coloring by the regions' `neighbors`) or `both` |
| `answer` | text rows of marks (`.` any), or `{ region = brush }` (by level) |
| `start`, `given_fixed` (true) | painted at the start (as the answer), and kept so |
| `erase` (true) | a right click clears a cell |
| `remember`, `flags` | each cell's paint kept in the variable `paint.PUZZLE.CELL`; the flag `painted.PUZZLE.BRUSH` once a brush is used |
| `tint` (`none`), `tint_alpha` (0.6) | a painted cell or region with a `picture` (its own, or the layout's) tinted by its paint's color: `multiply` (the picture darkened by the color) or `wash` (the color laid over it, `tint_alpha` see-through); over its click outline (`poly`), its warp's corners, or its box; `none`: a look of its own shows the paint |

Part ids: `cell:R:C` or `region:ID`, and `brush:ID`. The first brush is chosen as the puzzle opens, and the brush
chosen shows `selected`. A painted cell holds the values `paint` (the brush's id) and `color` (its color, which its
look takes).

Kinds added: the takes `paint_brush` (`start`: chosen as the puzzle opens) and `paint_cell` (`name`, `brushes`, `erase`,
`mix`, `fixed`, `remember`, `flags`, `tint`, `tint_alpha`). A brush's values say what it paints: `paint`, `color`, and
`stamp` (rows split by `/`). Painting raises `step` (`{ from, to, name }`) on the cell.

### `layer_order`

Panes laid over each other, brought to the front or sent back until they lie in order.

| Option | What (default) |
|---|---|
| `panes` | `{ id, x, y, w, h, picture, color, label }` and any part field (three colored sheets) |
| `answer` | their ids, the bottom first; only those named are judged (by level) |
| `start` | the order at the start, the bottom first (else as listed, shuffled unless `shuffle` is false) |
| `left`, `right` | what a click and a right click do: `front` (`left`'s default), `back` (`right`'s), `up`, `down`, `none` |

Part ids: `pane:ID`. A pane's value `order` (1 at the bottom) says where it lies. Panes are drawn, and clicked, the
bottom first, so the one in front takes a click.

Kinds added: the structure `panes` (`panes`, `prefix`, `left`, `right`), the take `pane_order` (`left`, `right`,
`among`; raises `move` with `{ from, to }`, the pane's orders), and the goal `values_rising` (`parts` in order,
`name`, default `order`).

### More kinds

The take `piece_swap` (`places`, true): a click picks a piece (it shows `selected`), a click on another swaps the two,
a click on the picked one puts it down, and a click on an empty place moves the picked piece there. Raises `pick`,
then `move` for each piece moved, and `drop`.

### Tests

`krolmeister-engine/tests/neo-kit-pieces` (places are found at the points the scripts name; a wrong try adds to the
variable `wrong`):

- `jigsaw.txt` (dragged home from a tray), `jigsaw_wrong.txt` (picked and put by clicks, judged on Try), and the
  general changes `jigsaw_turned.txt` (a heap, turned pieces, pieces put right lit and held, the board moved, a place
  moved by the layout), `jigsaw_hard.txt` (more columns on a level), `jigsaw_swap.txt` (swapped where they lie, a
  turntable), `jigsaw_boards.txt` (two boards on pages, free places) and `jigsaw_views.txt` (two views turned to by
  the < and > buttons);
- `packing.txt`, `packing_wrong.txt` (turned, an overlap refused, judged on Try), `packing_pegs.txt` (depths and a
  peg, the board moved, turned by a click);
- `packing_outline.txt` (two triangles cover a square, corners snapped), `packing_outline_wrong.txt` (a shape spilling
  over, judged on Try), and the general changes `packing_outline_grid.txt` (the board's cells as the outline, tiles
  on a grid) and `packing_outline_free.txt` (turned to any angle by its handle);
- `packing_flip.txt` (flipped by a click), `packing_flip_wrong.txt` (unflipped refused, judged on Try), and the
  general change `packing_flip_free.txt` (a free shape flipped by the Flip button);
- `packing_bins.txt` (copies handed out until the board is full), `packing_bins_wrong.txt` (a bin emptied, a copy let
  go off the board back in its bin, judged on Try);
- `packing_turntable.txt` (turned upright on the turntable), `packing_turntable_wrong.txt` (no other turning, the
  button with nothing on it, judged on Try), and the general change for bins, the turntable and flipping
  `packing_turntable_free.txt` (a free shape from a bin flipped on the turntable);
- `packing_pages.txt` (a board a page: one page filled is not enough; a page's shapes only on it),
  `packing_start.txt` (a shape that starts on the outline turned and a little off, set as if let go there) and
  `packing_turntable_drag.txt` (the shape on the turntable turned by a drag round it);
- `packing_runs.txt` (bars carrying numbers laid so rows and columns add up), `packing_runs_wrong.txt` (the bars the
  other way up fill the board but miss the totals, judged on Try), and the general change `packing_runs_turn.txt`
  (runs turned upright, judged by the columns only);
- `edges.txt`, `edges_wrong.txt` (heads and tails, a border mark, swapped, judged on Try), `edges_wheel.txt` (a wheel
  turned, and a ring);
- `paint.txt`, `paint_wrong.txt` (a stamp and a mix, judged on Try), `paint_map.txt` (regions, map coloring, the
  paint kept in variables);
- `paint_tint.txt` (picture regions tinted by multiply), `paint_tint_wrong.txt` (washed, judged on Try), and the general
  change `paint_tint_grid.txt` (grid cells given a picture by the layout, a mix);
- `layers.txt`, `layers_wrong.txt` (a click sends back, judged on Try).

## Dexterity (P11, `30_preset_dexterity.lua`)

The presets `whack`, `watch`, `spar`, `typing_test`, `catch`, `throw` and `orders`. Each one runs on an arcade stage
(G1): the stage `stage` holds the score and lives, and its readouts are `stage:score`, `stage:lives` and so on. A
stage made by a preset takes no time to recover after a life is lost (`invulnerable_ms` 0).

Default looks follow the game's theme (R.theme): typing keys and Serve are the theme's buttons (`button_face`), a
throw kind's button too (edged in `mark` when chosen; a kind's shot color fills it); counters are on the `veil` with
`veil_text`, the orders feedback in `scene_text`. The order ticket keeps its paper look.

### Options every dexterity preset takes

| Option | Default | What it does |
|---|---|---|
| `target` | 10 (per preset below) | the score that wins (0: none) |
| `time_ms` | 0 | a clock, the part `clock:time`. With a score to win (or rounds), the time running out loses. Without one, lasting the time wins |
| `clock` | `"bar"` | the clock shown as `bar`, `number` or `none` |
| `rounds` | none | the stage's rounds (G1: `{ score, time_ms, speed, lives, spawners = { ID = changes } }`); the last round played wins |
| `lives`, `miss_lives` | 3, 1 | the lives at the start (0: not counted); lives lost by a miss |
| `hud`, `bounds`, `speed` | | the stage's readouts, edges and speed factor |
| `hit_sound`, `miss_sound` | | played as a point is scored and as a miss happens |

Events added: `blocked`, `parried`, `hooked`, `thrown`, `landed`, `served`.

### `whack`, `watch`: targets that come and go

For the solver (`solve_moves`, `solve_state`): each live target clicked (held where it is caught by holding) or a wait,
the time told apart to a tenth of a second.

Targets come at places, one place at a time. The player clicks a target, or holds it for `hold_ms`, before it goes.
`whack`'s places are holes (`hole:N`, a grid of 2 by 3 when none are given). `watch`'s places are windows
(`window:N`, 2 by 4), and in `watch` a click on an empty window is a miss.

| Option | Default (whack / watch) | What it does |
|---|---|---|
| `places` | a grid | points `{x, y}` (a box's top left), `{x, y, w, h}` (with an `id`), or ids of the maker's own parts |
| `rows`, `cols`, `place_size`, `gap`, `place_color` | 2, 3, 100, 40, ink / 2, 4, 100, 40, sky | the grid |
| `miss_on_empty` | false / true | a click on a place with nothing in it is a miss |
| `kinds` | one kind (`mole` / `figure`) | `{ kind, weight, score (1), lives (0), escape, label, color, picture, frame }`. The kind of each target that comes is chosen by weight. Struck, it adds its `score` and `lives` (a decoy: score 0, lives -1). If it goes unstruck, it adds `escape` (by default a miss for a kind that scores, else nothing) |
| `target_part` | 70 by 70, brown | what comes: any part fields. Its looks by kind come from `kinds` (`looks.by_kind`) |
| `every_ms`, `jitter_ms`, `first_ms` | 900, 0, 500 / 1400, 600, 800 | the timing |
| `life_ms` | 1200 / 1500 | how long each one stays |
| `max_alive`, `total`, `order` | 1, none, random | how many at once; how many come; `random` or `cycle` |
| `move_speed`, `move_aim` | | moving targets: a speed (or `{min, max}`) and a way |
| `hold_ms` | 0 | held so long to catch (0: a click). The target's value `held` fills from 0 to 100 |

Targets are `target:N` (in `watch`, `figure:N`), in the group `target` (`figure`). Each target's value `kind` is its
kind. A held target raises `caught` once it is full.

### `spar`: attacks blocked

Attacks (`attack:N`) come at guard places (`guard:N`: three in a column by default). Each attack must be blocked
before its `life_ms` (1100) is up. An attack that is not blocked strikes and costs a life. The places and kinds
options are as in `whack`, without `miss_on_empty`, `hold_ms` or moving targets.

| Option | Default | What it does |
|---|---|---|
| `block` | `"click"` | `click` (the attack is clicked); `cover` (the actor `glove` follows the pointer, and the attack is blocked once the glove touches it); `keys` (each place has a key, in order, and a press of a place blocks the attack there) |
| `keys` | 1 to 9 | a key for each place (a single character is that key) |
| `glove` | 60 by 60, red | the glove's part fields |
| `opponent` | | the opponent's box `{x, y, w, h}` and look (the part `opponent`) |
| `opening_ms`, `opening_score` | 0, 2 | after a block (`parried`), an opening (`opening:N`) shows on the opponent for so long. Struck, it scores `opening_score` |

A block raises `blocked` on the attack.

### `typing_test`: letters to type

For the solver (`solve_moves`, `solve_state`): the letters (or what is left of the words) on the carriers typed, or a
wait.

Things drift across the stage, each carrying a letter (`carrier:N`, the letter as its value `label`). Typing a
letter pops the oldest carrier of it and scores a point. A carrier that drifts away is a miss.

With `mode = "words"` each carrier carries a word of `words` (its value `word`). The first letter typed picks the
oldest carrier whose word begins with it; the letters after it go on that word (the value `typed` counts them, and
the label shows what is left), and its last letter pops it and scores a point. A letter that does not go on begins
the word again and costs `wrong_lives`. The screen's keys are the letters of the words.

| Option | Default | What it does |
|---|---|---|
| `mode` | `letters` | `letters` or `words` |
| `words` | `CAT`, `DOG`, `SUN` | the words carried (`words` mode), each chosen by the kit's random numbers (by level) |
| `letters` | `ASDFJKL` | the letters carried, each chosen by the kit's random numbers |
| `case` | false | case counts |
| `wrong_lives` | 0 | lives lost by a letter that no carrier holds |
| `keyboard` | `"both"` | `physical`, `onscreen` (keys `key:A`... at the bottom) or `both` |
| `key_size` | 44 | |
| `carrier` | a 56 by 70 red circle | any part fields |
| `from` | `"edge:bottom"` | the edge they come from (they drift across, away from it) |
| `drift_speed` | `{60, 90}` | points a second, or `{min, max}` |
| `every_ms`, `jitter_ms`, `first_ms`, `max_alive`, `total` | 1200, 300, 300, 5, none | |

### `catch`: a line dropped

Things move across in bands. A rod at the top follows the pointer. A click on the water (the part `water`), or
`drop_key`, drops the hook (`hook`, joined to the rod by the part `line`). On the way down, the hook catches the
first thing it meets and scores that band's score. Then the hook comes back up. A hook that reaches its depth with
nothing is a miss.

| Option | Default | What it does |
|---|---|---|
| `bands` | three bands | each `{ y, h, w, kind, score, speed, every_ms, first_ms, jitter_ms, from ("left" or "right"), color, label, picture, looks }`; things are `bandN:M` |
| `water` | under y 200 | the water's box |
| `drop_to` | `"pointer"` | down to the point clicked, or to the `bottom` |
| `drop_speed`, `reel_speed` | 600, 600 | points a second |
| `drop_key` | `space` | |
| `rod`, `hook`, `line_color` | | their looks |
| `max_alive` | 3 | at once in a band |
| `target`, `lives`, `miss_lives` | 5, 0, 0 | |

The hook's value `open` is 1 while it goes down. A catch raises `hooked`.

### `throw`: aimed and charged

For the solver (`solve`): each throw held on a point that lands in the target wanted (the highest, or for a count down
the highest not going below zero; with kinds, each kind chosen) as long as the best power takes, then let go. An easing
curve is searched.

The player holds the button down on the board (`board`) to charge a throw (B3's `aim`: its power and a wobbling aim
about the pointer). When the button is let go, the shot (`shot`) flies from `from` to where it lands: the aim point,
moved by `power_error` points for each point of power away from `sweet_power` beyond `power_tolerance` (too little
power lands low). The first target in the list that holds the landing point scores. An obstacle that the shot meets
on the way stops it, and the throw is a miss.

| Option | Default | What it does |
|---|---|---|
| `targets` | a board of three rings | each `{ id, x, y, w, h, shape = "circle", score, color, label, picture }`, with an actor's motion if it moves (`control`, `route`, `path`, `loop`, `rule`, `speed`, `velocity`, `at_edge`...). The inner ones come first. Each holds its value `score` |
| `obstacles` | none | the same, without scores (group `obstacle`) |
| `board`, `from` | most of the stage; the bottom middle | where the throw is held; where it flies from |
| `flight_ms`, `shot` | 400 | the flight; the shot's look |
| `charge_ms`, `curve`, `wobble`, `wobble_ms` | 1000, pingpong, 0, 1500 | the `aim` take's |
| `sweet_power`, `power_tolerance`, `power_error` | 100, 10, 0 | power off the sweet spot puts the throw off (0: power does not count) |
| `scoring` | `"sum"` | `sum`: added up to `target` (50). `countdown`: taken off `start_score` (301), and won at exactly zero; a throw that would go below zero is a bust, and the round's score comes back and the round ends |
| `throws`, `rounds` | 3, 3 | throws a round (the part `throws` shows those left); rounds (0: no end). The puzzle is lost when the throws run out |
| `lives`, `miss_lives` | 0, 0 | |
| `kinds` | none | kinds of shot counted apart, each `{ kind, label, throws, target, score, shot, x, y }` (by level): chosen by its part `kind:K` (its value `left` the throws left; `chosen` true for the one chosen, the first at the start), thrown with its own `shot` look. A hit adds 1 to the readout `hits:K` and the kind's `score` (else the target's) to the score. Won when every kind with a `target` has that many hits (none: by the score); out of every kind's throws, lost. `throws` and `rounds` then do not count |

A throw raises `thrown`; a landing raises `landed` on the target hit (none for a miss) with `{ x, y }`.

### `orders`: orders made up

For the solver (`solve`): every order still to come made up (station items put on, waited for to their state, then
plated; the rest plated from their bins) and served.

Orders come one at a time on the ticket (`ticket`). Ingredients are taken from their bins (`bin:KIND`, B2 sources)
into the hand, and put on the plate (`plate:N`) or at stations (`station:ID`). A station works what is put on it
over time. The Serve part (`serve`) gives the plate. If the plate holds the order's items (kinds and states; in the
plate's order with `ordered`), the order's tip is scored, `served` counts one more, and the next order comes. A wrong
plate, or an order not served within `order_ms`, is a miss. The feedback shows on the part `feedback`. Trash
(`trash`) sends back what is held. The puzzle is won when every order is served (or at `target` tips); it is lost when
no lives are left.

| Option | Default | What it does |
|---|---|---|
| `orders` | one order | each `{ items = { "KIND" or "KIND:STATE" }, clue, tip, right, wrong, late }` (by level) |
| `order` | `"list"` | `list`, or `random` |
| `show_items` | true | the ticket shows the items; false: the order's `clue` |
| `ordered` | false | |
| `order_ms` | 0 | each order's time (the clock `clock:order`; 0: no clock) |
| `tip`, `tip_by_time` | 1, false | the tip when an order gives none; the tip shrinks with the time gone |
| `ingredients` | bun, patty, lettuce | `{ kind, label, color, picture, count, x, y, w, h }` |
| `stations` | a grill for patties | `{ id, label, accepts, times = { ms, ... }, states, makes = { KIND = KIND }, x, y, w, h }`: at each time, a thing on the station reaches the next state (its value `cook`). With `makes`, it becomes another kind once its first time is reached |
| `states`, `state_colors` | under, well, over; well brown, over ink | the states; a thing's color in each |
| `plate_size`, `trash`, `clear_on_wrong` | 4, true, true | |
| `lives`, `target` | 3, 0 | misses allowed (0: no end); tips that win (0: every order served) |

An item that names no state matches a thing of that kind in any state. A thing that was never worked counts as in
the first state. The manifest's `texts` replace `serve`, `trash`, `order_right`, `order_wrong`, `order_late`,
`order_ticket` (`{items}`, `{clue}`) and `order_done`.

### Tests

The tests are in `krolmeister-engine/tests/neo-kit-dexterity`:

- `whack`, `whack_lose`, `whack_held` (holes given as points and moved by the layout, held to catch);
- `watch`, `watch_lose` (an empty window clicked), `watch_kinds` (the maker's own panes, a suspect and a neighbor by
  weight);
- `spar`, `spar_lose`, `spar_keys` (keys, an opening);
- `typing`, `typing_lose`, `typing_falling` (from the top, the screen's keys, a time lasted);
- `whack_rounds` (the stage's `rounds`: one struck ends the first, a score of three the last);
- `typing_words` (words mode: a word typed letter by letter, a wrong letter beginning it again);
- `catch`, `catch_miss` (the water moved, dropped by a key to the bottom, an empty drop loses), `catch_deep` (two
  bands from the right, Enter, the hook passing an empty band to the one below);
- `throw`, `throw_lose`, `throw_countdown` (half power falls short), `throw_bust` (an obstacle, a bust),
  `throw_kinds` and `throw_kinds_lose` (pebbles and a stone counted apart);
- `orders`, `orders_lose` (a wrong plate, a burned patty, Trash), `orders_clue` (a clue, a blender), `orders_late`,
  `orders_extra` (the maker's `answers` beside the preset's goal: an extra found while the orders go on).

## Board and card games (P13, `32_preset_tables.lua`)

Two presets over the table engine (`42_kit_tables.lua`): `board_game` and `card_game`. Each plays a game against the
opponent from a rule set chosen with `rules`. A rule set expands into a board (a grid or a track) and a `table`
structure: sides, the throw (dice, spinner or cards), move patterns and win rules. Places, pieces, cards and the
turn panel are kit parts, so `layout`, looks, `levels`, `easier`, the services and `R.kit.detach` work on them as on
any kit puzzle. The player's win solves the puzzle and a loss loses it (the flag `lost.PUZZLE`, then a reset, or the
`second_chance` service). A draw does what `on_draw` says. The tutorial's Show button is `look_kind = "button_face"`.

The opponent plays in its own way, not as the originals' opponents did. Its strength is `strength` (1 weakest, 3
strongest). When `strength` is not given, it comes from the level's place among the game's levels (the first level
1, the last 3, those between 2), and the player's easier puzzles option makes it 1.

### Options of both presets

| Option | Default | |
|---|---|---|
| `rules` | `capture_color`, `go_fish` | the rule set (below) |
| `strength` | by the level | 1 to 3 (by level) |
| `first` | the rule set's (the player's; in a hunt, the side that begins it) | `player`, `opponent` or `random` |
| `delay_ms` | 400 | the opponent's pause before each move and throw |
| `x`, `y` | in the middle | the board's top left (a ring race: the ring's middle) |
| `panel_x`, `panel_y` | right | the turn panel's top left (the turn, each side's count, dice, spinner, Roll, Pass, colors) |
| `on_draw` | `reset` | `reset`, `solve` or `lose` |
| `turn_limit` | 0 | the game ends after so many moves (0: never): in capture by color and the card games the most wins, in the races and hunts it is a draw |
| `scored` | false | the player's count at the end is kept in the variable `PUZZLE_score`, and the game can be played again for a better one (the `replay` service) |
| `tutorial` | none | demonstration steps (B6's `show` steps), played by a Show part |
| `tutorial_ms` | 900 | the time of a demonstration step |
| `guided` | false | the strongest move is lit for the player each turn (its piece and place, its color, or its cards) |

### `board_game` rule sets

| `rules` | The game |
|---|---|
| `capture_color` | A grid of colored cells (`board` as letter rows with `letters`, else at random by the kit's seed, from `colors`). The player owns the bottom left cell, the opponent the top right. A turn names a color, by a color button or by a cell of that color: every owned cell takes it, and owned cells spread into touching cells of the color. Neither side may name its own color or its rival's. Owning more than half the cells wins; when all are owned, the most wins |
| `ring_race` | A ring of `track_length` places (16). Each side has `pieces` (2) waiting outside and enters them at its own start, the opponent's across the ring. A throw moves one piece. Once round, a piece goes off. Landing on a rival sends it back out (`capture`). All pieces off first wins |
| `fox_geese` | A cross-shaped board of 33 places. One fox (`F`) against 13 geese that step up or sideways (`herd_dirs`). The fox steps any way and jumps a goose to take it, and may jump on in a row (`chain`). The fox wins with `hunters_win` (6) geese taken. The geese win when the fox cannot move. The player plays the geese, who begin, unless `play_as = "hunter"` |
| `monsters_cows` | The same hunt on a 5x5 board with corner steps (`diagonal`): two monsters (`M`) against ten cows, the cows beginning. The monsters need 5 cows |
| `senet` | Thirty places in three rows that turn at each end. `pieces` (5) a side alternate on the first places. A throw moves one piece forward. A rival alone is swapped back to where the piece came from. A rival next to one of its own is guarded (`protect`), and `block` (3) rivals in a row cannot be passed. The water (27) sends a piece to 15 (`specials`). Throws of 1, 4 and 5 go again (`again`). Past the last place a piece goes off, and all off first wins |
| `track_race` | `track_length` (20) places in `track_rows` (2) that turn at each end. Each side has `pieces` (1) waiting, moved by the spinner (`spinner`, faces 1 to 4), a card drawn from a shared pile (`source = "cards"`, values in `cards`; the race is a draw when the cards run out) or a die (`source = "dice"`). `specials` carry a racer on or back. Landing on a rival sends it back (`capture`). Off the end first wins |

The throw in `ring_race` and `senet` is four two-sided sticks: the marked sides counted, none marked counting five
(faces 1 to 5, weights 4, 6, 4, 1, 1).

| Option | | Option | |
|---|---|---|---|
| `rows`, `cols` | the grid's size (by level) | `cell_size` | a place's size |
| `radius` | the ring's radius | `mask` | the board's shape (text rows; a space or `.` a hole) |
| `board`, `letters`, `colors` | capture by color's cells | `track_length`, `track_rows`, `pieces` | (by level) |
| `specials` | `{ [N] = { to = M } }` or `{ [N] = { by = n } }` | `capture` | `send_back`, `swap`, `remove` or `none` (a rival's place is closed) |
| `exact` | an exact throw to go off | `source` | `spinner`, `cards`, `dice` (track race) |
| `roll` | `button` (the player presses Roll) or `auto` | `dice_count`, `dice_faces`, `dice_weights` | the throw |
| `spinner`, `cards` | faces, card values | `again` | throws that go again |
| `protect`, `block` | senet's guards and blocks | `play_as` | `herd` or `hunter` |
| `hunters_win` | captures the hunters need (by level) | `hunters_at`, `herd_at` | where the pieces begin |
| `herd_dirs` | the herd's ways (`up`, `left`, `right`, `up_left`...) | `diagonal` | corner steps |
| `chain` | `may`, `must` or `none` | `must_capture` | a capture must be taken |

### `card_game` rule sets

| `rules` | The game |
|---|---|
| `go_fish` | A deck of `ranks` and `suits` (13 and 4), `copies` (1) of each, `hand` (7) dealt. The player clicks a card of the rank to ask for: the opponent hands over every card of it and the player asks again, else the player draws (and goes again if it is the rank asked, `again_on_fish`). `book` (4) of a rank are laid down. When the opponent holds no card, the player draws with the Draw button under the deck. Most books wins |
| `scopa` | Forty cards (1 to 10, four suits), `hand` (3) dealt, `table_cards` (4) face up, dealt again as the hands run out. A card played takes a table card of its value (one card first, `single_first`), else table cards that add up to it: the player clicks those, then the card. A card that takes nothing stays on the table. Clearing the table scores `sweep` (1). The last to take gets what is left (`last_takes`). The most cards won, with each point weighing `sweep_points` (3) cards, wins |

| `battle_race` | Racers (the player and `rivals`, two by default) on a track of places (`track`, a code a place), moved by a spinner (`spinner`, 1 to 5; the player spins with Roll). A step stops on the place before the end. Each place acts as a racer lands, its letters in order: `1` to `4` a battle on that card value (`stats`, places colored by `stat_colors`), `+` draw a card (up to `max_hand`, 8), `-` give up a card of one's choice (holding more than one), `t` take a card at random from a rival holding more than one, `a` on to the next `a` (none ahead: draw a card), `b` back to the last `b` (else the start); `s` and `e` the start and the end. In a battle the player clicks a rival's hand and a card, the rival plays a card, and the higher value wins: the mover goes on by its card's `forward` or back by the rival card's `backward` (`win_by`, `lose_by`); a tie stays. Both cards go on the pile and each side draws one. A battle won on the place before the end reaches the end, and wins. `hand` (3) dealt; `cards` the deck's kinds (`{ label, count, values }`), shown as their label, their values and forward/back unless `text` is given; `letters` adds or replaces letters (`{ [CH] = { act, color, label } }`, act `battle:VALUE`, `draw`, `draw:N`, `discard`, `steal`, `advance`, `back` or `none`); `choose` sets how the rivals choose (the table's `opponent.choose`) |

The opponent's hand is face down (`hidden`). A battle race's rivals choose their cards by the strength's weights
(the table engine's `opponent.choose`; by default the card with the most `forward` at strength 1, the highest battle
value at 2, half of each at 3; given up: the richest card at 1, the poorest at 2 and 3) and their rival and the card
they take at random. Its readouts show each side's place along the track (`show = "place"`).

### Part ids

The board's places are the structures' (`cell:R:C`, `track:N`). Pieces are `fox:1` and `goose:N`, `monster:N` and
`cow:N`, `cone:N` and `spool:N`; pieces that enter from outside (the races) are given `piece:N` as they come on,
entered by a click on `side:player`. The table's parts are the engine's: `table:turn`, `side:player`,
`side:opponent`, `die:N`, `spinner`, `roll`, `pass`, `color:NAME`, cards `card:N`, and the places `cards:player`,
`cards:opponent`, `deck` and `pile`, and `draw` (shown while the player may draw; a click on `deck` draws too).
With a tutorial, `show` plays it. A battle race's racers are `mine:1` and `rival1:1`, `rival2:1`; its sides
`player`, `rival1`, `rival2` (hands `cards:rival1`...).

### Tests

`krolmeister-engine/tests/neo-kit-tables-presets`: for each rule set a game won at strength 1 (`color.txt`,
`ring.txt`, `fox.txt`, `cows.txt`, `senet.txt`, `track.txt`, `fish.txt`, `scopa.txt`), one lost at the hard level
(`*_lose.txt`; the cows' by a move limit, `turn_limit = 40` with `on_draw = "lose"`) and one with its options,
layout or level changed (`*_moved.txt`), all at fixed seeds. A Probe spot
of the test game's own writes the clicks of the player's next move. The battle race has `race.txt`, `race_lose.txt`,
`race_moved.txt` (one rival, two values renamed, a track and a letter of its own, a hand limit, a deck of three
kinds, a place recolored by the layout) and `race_acts.txt` (a spinner of one: each act in turn, the hand and
place counts checked).

## Tracing (G5, `44_kit_trace.lua`)

The player draws strokes on a part with the pointer: pressed on it, moved, let go. Each stroke is compared with the
part's stencil and kept in ink when it fits.

### The take `trace`

Beside every take's options (`only_when`, `when`, `needs`):

| Option | What (default) |
|---|---|
| `strokes` | the stencil: a list of strokes, each a list of points in the part's own box (`{ x1, y1, x2, y2, ... }` or `{ { x, y }, ... }`), or `{ path = points }`, or `{ marks = points }`; each may carry its own `tolerance`. None: free drawing, every stroke kept |
| `tolerance` | how far, in points, a stroke may stray from its stencil (14; per level) |
| `order` | strokes judged in the order listed (true); false: against any still to draw |
| `direction` | `forward`: from a stroke's first point to its last; `either`: both ways |
| `coverage` | the share of a stencil path, in percent, that the stroke must pass near, and in turn (85; per level) |
| `inside` | the share of the drawn stroke, in percent, that must lie near the stencil (85; per level) |
| `samples` | how many points along each stroke are compared (32) |
| `min_length` | a shorter stroke, in points, is a click and is ignored (8) |
| `miss` | a stroke that fits none: `erase` (it vanishes), `wrong` (it vanishes and is a wrong try; the default), `restart` (every stroke is wiped and it is a wrong try), `keep` (it stays as a stray mark) |
| `wrong_text` | the words of a wrong try (none: the puzzle's own) |
| `show_stencil` | `all` (every stroke still to draw), `next` (only the next one; every one when `order` is off), `none` (a picture of the maker's may show it) |
| `show_start` | a dot where each shown stroke begins (true) |
| `stencil_color`, `stencil_width` | the stencil's lines (stone, 3) |
| `line_color`, `width` | the ink (ink, 6) |
| `width_by_speed`, `min_width`, `fast` | a brush: slow strokes at the full width, thinner as they speed up, `min_width` (2) at `fast` points per ms (1.5) and faster |

How a stroke is judged:

- A **path** fits when both it and the drawn stroke, measured at `samples` points evenly along each, lie near each
  other: `coverage` of the path is within `tolerance` of the drawn line, `inside` of the drawn line is within
  `tolerance` of the path, and `coverage` of the points matched in turn along both are within twice `tolerance` (the
  direction, and no part skipped). A loop that ends where it began is judged the same way.
- **Marks** fit when the drawn stroke passes within `tolerance` of each mark in turn, whatever its shape between them
  (with `direction = "either"`, in the other turn too). A stroke of one point is a mark.

The part holds the values `strokes` (strokes done; with free drawing, strokes drawn), `stroke` (the next to draw, 0
when all are done or with free drawing), `misses` and `score` (the last stroke's fit, 0 to 100). As each stroke ends
it raises `trace` (`{ stroke, ok, score }`; on a miss, `stroke` is the one it came nearest). The stencil and ink are
drawn by the part `trace:ID` (look kind `trace_ink`) over the part, and follow it wherever the layout puts it. A reset
(of parts or values) wipes the ink and the misses.

### The goal `traced`

`{ kind = "traced", parts, count }`: every stroke of the stencils of `parts` (a selector; none: every part that takes
`trace`) is drawn; a part with no stencil needs `count` strokes (1). Its share is the strokes done out of all.

### The preset `trace`

A sheet (`sheet`, the part's id, default `sheet`) at `x`, `y` (none: in the middle), `w`, `h` (360 by 280), with a
`picture` or a plain `color` (paper), taking `trace` with every option of the take above; `tool` is what must be held
to draw (`item:ID`, `tool:KIND`). Solved when every stroke is traced (the goal `traced`). `tries` (0: never) wrong
strokes lose it, with `lose_outcome` (reset).

### Tests

`krolmeister-engine/tests/neo-kit-trace`: a character of three strokes traced in order, a click no stroke
(`three.txt`); a stroke out of order and a curve drawn backwards losing the puzzle after two wrong strokes
(`strict_lose.txt`); the sheet moved by its layout, strokes in any order and either way, the last a row of marks, a
stroke near nothing wrong (`moved.txt`); free drawing on a `make` puzzle's pad with a brush by speed (`pad.txt`).

For the solver (`solve`, and R.kit.solve_by_take.trace for a base puzzle): each stencil stroke not yet drawn traced
along its own points (R.kit.solve_stroke), or, with no stencil, as many strokes across the part as the goal `traced`
counts.

## Combination tables (G8, `47_kit_combine.lua`)

Kinds put together give the kind a table names, and the kinds found are kept. This is an effect, `combine`, in a
`make` definition's `effects`, with two goal kinds beside B5's. Its places are a structure's (B2), usually a `slots`
structure.

### The effect `combine`

When every input place holds a piece (`full`, the default), or on its events with what they hold, the kinds of the
pieces on top of the input places are looked up in `table`. A kind found there is made:

- the pieces put together are used up (`consume`);
- the kind given is made as a piece `made:KIND` in `output`; with no output, it goes on the shelf only (and with no
  shelf, into the first input place);
- the kind is kept as found, and an entry's `outcome` (an outcome as B5's) runs the first time it is made.

When the table names nothing, the pieces go back (`miss`).

| Option | What (default) |
|---|---|
| `id` | its name, for the goals' `of` (`combine`) |
| `inputs` | the input places, a selector (`slot:*`) |
| `output` | the place the result is made in (none) |
| `table` | entries `{ of = { KIND, ... }, gives = KIND, outcome }` |
| `ordered` | whether the kinds must be in the input places' order (false) |
| `full` | put together as soon as every input holds a piece (true); false: on the events of `on` |
| `least` | with `full = false`, the fewest pieces put together (2; fewer, with `miss = "wrong"`, is a wrong try) |
| `on`, `from` | the events that put the inputs together (`move`, `drop`), and the parts they must come from (a selector; any) |
| `consume` | the pieces are used up when they give a result (true) |
| `miss` | `back` (the pieces go back), `keep` (they stay) or `wrong` (they go back, and it is a wrong try) |
| `miss_text` | the words for that wrong try (none: the game's) |
| `kinds` | `{ KIND = { color, label, picture, frame, looks } }`: how each kind's pieces and shelf parts are drawn; the label is the kind's name without one |
| `start` | the kinds on the shelf before anything is found |
| `show_shelf` | whether there is a shelf (true) |
| `shelf` | `{ x, y, size, gap, per_row }` (40, near the bottom, 56, 8, 8) |
| `shelf_to` | where a shelf copy goes: `input` (the first empty input place that takes it; else the hand) or `hand` |
| `click_out` | a click on a piece in an input place sends it back (true; not for a piece that has takes of its own) |
| `keep` | `game` (the kinds found are kept in the variable `var`, after leaving too), `open` (while the puzzle is open, through resets) or `none` (a reset clears them) |
| `var` | the variable that keeps them, joined by commas (`found.PUZZLE`; `found.PUZZLE.ID` for an `id` other than `combine`) |

The shelf has a part `found:KIND` for each kind at the start and each kind found, in that order. A click on one
gives a copy, the piece `copy:KIND`; a copy sent back is taken away. The layout moves shelf parts as any others.
Each try raises the event `combine` on the output place: `{ kinds, gives, new }`, or `{ kinds, miss = true }`.

### The preset `combine`

For the solver: the effect `combine` gives its answer (`solve` on the effect kind, lent to R.solver.effect_solvers): the
recipes that make the kinds wanted, planned back, then others while more kinds or more results are counted; each made
from the shelf (and Mix).

`neo.puzzle.combine(def)` lays the effect out: a row of input slots (`slot:1` to `slot:N`), the effect over them,
and the goal `found`. Options: `slots` (2), `slot_size` (70), `y` (150: the row's top); `mix` (false: put together
as every slot fills; true: the part `mix`, `mix_label` "Mix", puts together what the slots hold, at least `least`);
`output` (false; true: the place `out:1` under the slots, the result made there); `want` (the kinds to make) and
`count` (how many kinds to make), or `goals` in their place; `lose` (B5's); and the effect's own `table`, `kinds`,
`start`, `ordered`, `consume`, `miss`, `miss_text`, `keep`, `var`, `show_shelf`, `shelf`, `shelf_to`, `click_out`,
passed on as they are. The preset carries its words for the puzzle types page (`about`, `player`, `examples`,
`start`).

### Goals

| Kind | Holds when | Keys |
|---|---|---|
| `found` | the kinds have been made | `of` (the effect's `id`; none: the first), `kinds` (every one listed), `count` (at least this many found) |
| `combinations` | a count is within bounds | `of`, `count` (`made`, `tries` or `misses`; default `made`), `at_least`, `at_most` |

A reset puts the counts of `combinations` back to 0. A maker's Lua reads the kinds found with
`R.kit.found(p[, of])`.

### Tests

`krolmeister-engine/tests/neo-kit-combine`: three steps to the wanted element, each result used from the shelf for
the next, with an entry's outcome (`elements.txt`); a pair the table names nothing for, a wrong try, a piece clicked
out of its slot, and the puzzle lost on the second wrong try (`elements_lose.txt`); a kind found, the puzzle left and
opened again with the kind still on the shelf (`elements_kept.txt`); a mixer moved by its layout, three slots put
together by a Mix part with what they hold, results made in an output place, and a count of results made
(`mixer.txt`); the preset `combine`: two steps to the kind wanted (`preset.txt`), a pair giving nothing lost at once
(`preset_lose.txt`), and three slots, a relabeled Mix part moved by the layout, an output place and a count goal
(`preset_mix.txt`).

## Terminal and hacking (34, 35)

Four presets for games of espionage and infiltration: `terminal` (`34_preset_terminal.lua`), and `memory_dump`,
`trace_race` and `signal_align` (`35_preset_hacking.lua`). Each expands into parts, takes, runners and rules, so
`layout`, looks by state and by value, `levels`, `easier`, the services and `R.kit.detach` work on them as on any
kit puzzle; their bases are plain data (the play of each is its preset's own, kept by `behavior_of`). Every preset
has `about`, `player`, `examples` and `start`, and every option a `help` line. The screens (the terminal, the memory
dump, the scope) are depictions and keep their own `theme` colors and typeface; the controls round them follow the
game's theme (below).

### A puzzle opened from another

`R.kit.hack_open(p, target, back, delay_ms)` opens a puzzle from another: `target` is a defined puzzle's id
(`neo.puzzle.define`) or a definition with `kind` (a preset's name or a stock kind) and the puzzle's own keys. It
opens after `delay_ms` of the game's time, once no caption or conversation is showing. With `back`, and `p` still
open then, `p` opens again (as it was opened, `R.kit.open`) once the other closes, solved or left. A terminal's
commands and files open puzzles this way (`open`, `back`), and so does a trace race's firewall (`puzzle`).

### `terminal`

For the solver (`solve`): what solves it typed and entered in turn: a command, a file opened (with its password), the
command or file that sets a flag; with an on-screen keyboard, its keys clicked.

A command-line screen: the part `screen` (look kind `terminal_screen`) shows the transcript, the newest line at the
bottom, then the prompt with what is typed and a cursor. The player types into it (B3's `type` take, the physical
keyboard or an on-screen one) and sends with Enter; Up and Down bring back earlier commands.

| Option | Default | |
|---|---|---|
| `theme` | `green` | `green`, `amber`, `white`, `blue`; `text_color` and `screen_color` over it |
| `font`, `text_size` | `courier`, 16 | the screen's typeface (a fixed-width one keeps columns) and size |
| `cursor`, `blink_ms` | `block`, 500 | `block`, `bar`, `underline`, `none`; its blink (0: steady) |
| `effect` | `none` | a look over the screen: `scanlines`, `glow` or `both` |
| `x`, `y`, `w`, `h` | 40, 60, 720, 0 | the screen's box (`h` 0: 380, or 230 with an on-screen keyboard); the layout moves it as any part |
| `warp` | none | `{ x1, y1, ... x4, y4 }`: the screen is drawn on a layer of its own (`layer`, default `screen`) laid onto those corners, as a monitor seen in the scene; the screen's box is then in the layer's points |
| `layer` | none | the layer the screen is drawn on |
| `prompt` | `{folder}> ` | the prompt (`{folder}`: the folder the player is in) |
| `banner` | none | lines shown as the terminal first opens |
| `history` | 20 | commands kept for Up and Down (0: none) |
| `keyboard`, `keys`, `per_row`, `key_size` | `physical`; letters, digits, space, `.` and `/`; 13; 30 | the on-screen keys (`typekey:N`, `typekey:back`, `typekey:enter`) |
| `input_case`, `max_length` | `keep`, 60 | letters as typed or turned; the longest command |
| `commands` | none | the declared commands (below) |
| `case` | `ignore` | command names' capitals |
| `files` | none | the file system (below) |
| `start_folder` | `/` | |
| `builtins` | all five | the built-in commands there: `list`, `open`, `folder`, `help`, `clear` |
| `solve_on` | none | `{ command = NAME }`, `{ file = PATH }`, `{ flag = NAME }`, or a list of them, all needed (by level) |
| `type_cps` | 60 | characters a second replies are typed out at (0: at once; by level) |
| `skip` | true | a click on the screen, or Escape, shows the rest of a reply at once |
| `open_delay_ms` | 400 | the time after a reply is shown before a puzzle it opens comes up |
| `keep_session` | true | the terminal opened again goes on where it was: its lines, folder, history, unlocked files and what was run or read (kept in the game's state, so in saves) |
| `tries`, `on_lose` | 0, reset | wrong passwords before it is lost (by level), and B5's outcome then |
| `mask_char` | `*` | shown for each letter of a password |

**Commands** are data: `{ name, aliases, help, usage, args, reply, set, steps, outcome, open, back, when, hidden,
cases }`. A command is there while its `when` (a take's condition) holds; `hidden` leaves it out of `help`; fewer
words after it than `args` say its `usage`. Run, it says its `reply` (a line or lines; `{args}` and `{arg1}`... are
the words after it), sets its flags (`set`: a list of names, or names and values), runs B6's `steps` and B5's
`outcome`, and opens `open` (a defined puzzle's id, or `{ kind, ... }`; `back`, default true: the terminal comes
back after it). `cases = { { arg, reply, set, steps, outcome, open, back } }`: the first whose `arg` (a word or a
list) is the words after the command, or the first of them, is run in its place.

**Files** are a table by path: `{ ["/home/notes.txt"] = "text", ["/vault/plan.txt"] = { text, password, unlocked_by,
hidden, set, steps, outcome, open, back } }`. Folders are the paths' folders; a path ending in `/` is an empty one.
A file with a `password` asks for it (`term_password`) until it is given once (or while `unlocked_by`, a condition,
holds); a wrong one is a wrong try. Read, a file shows its text and runs its `set`, `steps`, `outcome` and `open`.

**Built-ins**, named by the manifest's `texts` (each a list of names separated by spaces, the first shown in help):
`term_list` (`ls dir`; lists a folder, hidden files left out), `term_open` (`cat type read open`), `term_folder`
(`cd`; `..` and `/` as usual), `term_help` (`help ?`) and `term_clear` (`clear cls`). Their help lines are
`term_list_help` and so on; the replies are `term_unknown` ("Unknown command: {name}"), `term_no_file`,
`term_no_folder`, `term_is_folder`, `term_password` ("Password:"), `term_denied`, `term_granted`, `term_empty`,
`term_usage` ("Usage: {usage}") and `term_help_head`.

The screen's values: `value` (what is typed), `folder`, `last` (the last command's name), `typing` (a reply still
being typed out), and, once a reply is shown, `ran:NAME` (a command run; `ran:NAME ARG` for a case) and
`read:PATH` (a file read), each `true`. `solve_on` is goals on them (B5's `values`), so a goal holds only once its
reply is on the screen. Events: `command` (`{ name, args, text }`) and `read` (`{ path }`) on `screen`.

### `memory_dump`

A password hidden in a screen of scrambled memory. The board is made by the generator `memory_dump` (registered as
35 loads): candidate words placed among symbols, in `columns` of `rows` lines of `cols` characters, and
`brackets` bracket pairs (`()`, `[]`, `{}`, `<>`) in the symbols.

| Option | Default | |
|---|---|---|
| `words`, `answer` | none | the candidate words (all shown) and the password; else `count` words of `word_length` are drawn from `word_list` (else the kit's own) and the password among them |
| `word_length`, `count` | 0 (any), 8 | by level |
| `rows`, `cols`, `columns` | 16, 12, 2 | |
| `brackets`, `bracket_does` | 2, `mixed` | pairs (by level); each removes a dud (`dud`), restores the tries (`restore`), or `mixed` (the first removes a dud, the others one in three restores) |
| `symbols` | punctuation | the symbols the words hide among (bracket characters left out) |
| `tries`, `on_lose` | 4, reset | wrong guesses before the lockout (by level), and B5's outcome then |
| `seed` | 0 | the board's seed; 0: drawn from the kit's random numbers as it opens |
| `theme`, `text_color`, `screen_color` | `green` | as the terminal's |
| `x`, `y`, `cell_w`, `line_h`, `gap`, `addresses`, `text_size`, `font`, `log_w` | 60, 110, 12, 22, 28, true, 17, courier, 260 | |
| `answer_var` | none | a variable set to the password once it is found |

Parts: `dump` (the lines, look kind `memory_dump`, a character to a cell so columns stay straight in any typeface;
values `left`, the tries left, and `found`), `word:N` (each word over its letters, look kind `dump_word`: shown
inverted under the pointer, dotted once removed, dimmed once tried; values `dud`, `guessed`), `bracket:N` (value
`used`), `tries` (`dump_tries`) and `log` (`dump_log`: each guess, "Entry denied." and "Likeness=N", the letters
right in place). Solved when `found` is true; lost when `left` reaches 0 (B5's `lose.when`). With a `seed` the
words and brackets are in the base; with none they are made as it opens. Words: `dump_tries`, `dump_denied`,
`dump_likeness`, `dump_dud`, `dump_restored`, `dump_locked`, `dump_granted`.

### `trace_race`

A race across a network (B2's `graph`, `capacity = 0`): the player's piece `piece:me` steps along links (B3's
`step_to`, only to an empty node), while the trace `piece:trace`, a B6 mover (`chase` in `steps`, every `trace_ms`,
after `trace_after_ms`, gliding), follows the shortest way toward the part `lure`. The lure is where the player is,
where a decoy is while it draws the trace off, and nowhere while a proxy stalls it. With the player's `no_timers`
option the trace never starts.

| Option | Default | |
|---|---|---|
| `graph` | | `{ nodes, links, directed }` as B2's graph |
| `start`, `target`, `trace_from` | `1`, none, `1` | nodes (a number or id, as text) |
| `trace_ms`, `trace_after_ms` | 1200, 2000 | by level |
| `firewalls` | none | `{ { node, clicks, flag, puzzle } }`: pieces `firewall:N` on their nodes, so the player cannot step there (a click on the node is a click on the firewall). Passed after `clicks` clicks (its value `count` and label count down), once `flag` is set, or once the defined puzzle `puzzle` is solved: a click opens it, and the race comes back as it was (`R.kit.hack_open`; the pieces and what was used kept) |
| `proxies` | none | `{ { node, ms } }`: the player's first pass stalls the trace so long |
| `decoys` | none | `{ { node, ms } }`: the player's first pass draws the trace toward it so long, or until it gets there |
| `data` | none | `{ { node, outcome, item, label } }`: the first visit runs B5's outcome and gives the item; the node's value `visited` |
| `node_size`, `you_color`, `trace_color`, `target_color` | 44, sky, red, gold | proxies, decoys and data nodes are colored and labeled by the layout the preset gives (`P`, `D`, `$`), which the maker's layout overrides |
| `on_lose` | reset | B5's outcome on being caught |

Solved when `piece:me` stands on the target (B5's `values` on `pos`); lost when the trace reaches the player's node
(the value `caught` of `piece:me`, B5's `lose.when`). The trace starting on the player's node catches them only if
they are still there when it takes its first step. Events: `breach` on a firewall passed. Words: `race_you`,
`race_trace` (the pieces' labels).

### `signal_align`

For the solver (`solve`): each control set to the allowed value nearest its wave's target, then Try. A wave driven by
another part is searched.

Waveforms on a scope (`scope`, look kind `signal_scope`: the targets faint, the player's waves bright), lined up by
controls; the part `meter` holds `match` (0 to 100), worked out again as any control steps and each frame. The
controls follow the game's theme: a dial and a slider's handle are drawn as `R.kit.face` gives (look `color` and
`text_color` first), the arrows are `button_face` with the `left` and `right` icons beside a `raised` value box, the
labels are `scene_text` in `text_small`; the meter is `raised`, filled `success` at the tolerance, `warning` from 70,
else `danger`, its words in `text` (`text_reply`, bold).

| Option | Default | |
|---|---|---|
| `waves` | | each `{ shape (sine, square, saw, triangle, points), points (heights -1 to 1, for points), amp, freq, phase (degrees), offset, target = { amp, freq, phase, offset } (those left out stay as they start), color, from = { part, name } }`. `from`: the height is scaled by that part's value out of 100 (a G4 media band's `heard`, or any part's) |
| `controls` | | each `{ wave (1), param (amp, freq, phase, offset), form (dial, slider, arrows), min, max, step, id, label, x, y, w, h }`: the part `ctl:N` holds the setting as its value, stepped through its allowed values (B1). A dial (`signal_dial`) steps on a click and back on a right click, or by dragging; a slider (`signal_slider`) steps by a click on its right or left half; arrows are `ctl:N:up` and `ctl:N:down` (B3's `cycle` with a `target`) beside the value. Defaults: amp 0 to 5 by 0.5, freq 1 to 6, phase 0 to 345 by 15 (wrapping), offset -3 to 3 by 0.5 |
| `tolerance` | 95 | the match that solves (by level) |
| `combine` | `each` | `each`: every wave against its own target (the worst counts); `sum`: the waves added up against the targets added up |
| `match_by` | `range` | how the gap is measured (below): `range` or `flat` |
| `check` | `every_change` | or `try`: judged on a Try part, a wrong try when short |
| `show_target`, `show_meter` | true, true | |
| `range` | 6 | the heights the scope shows above and below its middle |
| `x`, `y`, `w`, `h` | 80, 70, 640, 260 | the scope; the meter and the controls go under it |
| `media` | none | a G4 media structure added to the puzzle, for `from` |

The match is one less the root of the mean squared gap between the waves and the targets (96 points across the scope),
over a scale, as a percentage. With `match_by = "range"` the scale is the targets' height from lowest to highest (at
least 1), so a flat line still scores well against a low wave (about 65 against a sine of height 1). With `"flat"` it is
the gap a flat line at the targets' mean height would leave: a flat line scores 0 against any wave, and the match reads
the wave's shape and height (a target that is itself flat falls back to the range). Solved when it is at least
`tolerance` (B5's `compare` on `meter`). Words: `signal_match` ("Match {n}%").

### Tests

`krolmeister-engine/tests/neo-kit-hacking` (one game):

- terminal: `term.txt` (help, a listing without the hidden file, a file read, a command's case, a wrong password,
  then the right one solves), `term_lose.txt` (lost after two wrong passwords, with an outcome), `term_moved.txt`
  (amber with scanlines and glow, moved by the layout, an on-screen keyboard, a reply typed out and skipped by a
  click, a case of a command solving), `term_hard.txt` (by level: a hidden command needed too; Up brings back the
  last command), `term_warp.txt` (the screen on a warped layer);
- memory_dump: `dump.txt` (a wrong guess, a bracket removing a dud, the password), `dump_lose.txt` (locked out, with
  an outcome), `dump_gen.txt` (a board drawn as it opens, amber, one column, the log moved; three duds removed, then
  the password), `dump_hard.txt` (more words and fewer tries by level);
- trace_race: `race.txt` (a node not linked refused, reached ahead of the trace), `race_lose.txt` (caught at the
  start), `race_moved.txt` (a data node, a proxy stalling the trace, a firewall of two clicks, restyled by the
  layout), `race_hard.txt` (a faster trace by level, drawn off by a decoy);
- signal_align: `signal.txt` (arrows and a dial, turned back by a right click), `signal_wrong.txt` (judged on Try: a
  wrong try, then a slider), `signal_moved.txt` (two waves, the maker's points, the scope moved, a tighter
  tolerance), `signal_easy.txt` (the tolerance by level), `signal_driven.txt` (a wave's height following a maker's
  part), `signal_flat.txt` (a flat line against a low sine: 65 measured by the range, 0 by a flat line, and the
  height raised to solve);
- `chain.txt`: a terminal command opens a memory dump; its password, back at the terminal, unlocks a file whose
  reading starts a trace race, which is won.

## Solving: what the solver asks of a puzzle (`51_authoring_solver.lua`)

The solver ([neo-package-format.md](neo-package-format.md#solvability-the-solver), "Solvability: the solver") solves
each puzzle it meets through what the puzzle's kind knows, before it searches. A preset may give, in its spec (beside
`expand`):

- `solve(p)`: the puzzle open, its answer as the test tool's commands (`{ "click puzzle:up:1", "click puzzle:try" }`),
  worked out from its options and its state now; nil when it has none. Asked again, up to twice, if the puzzle is
  still open once the commands are given (an answer that comes in rounds).
- `solve_moves(p, targets)`: the command lists to search with (each a move), in place of every part's click.
- `solve_state(p)`: what tells the puzzle's states apart (any value; it is written out), in place of its own values
  less what only counts time.
- `solve_near(p)`: how near the puzzle is to solved, 0 to 1, in place of the share its goals report; the search takes
  the nearest first.
- `solve_replay = true`: the search reaches each state by playing its commands again from the start, in place of
  putting the puzzle's own values back (for a preset that keeps some of its play elsewhere).
- The test aid word `moves` (`test moves` in krolneo) prints the moves the solver would search with.

An answer that depends on how the play goes (a vehicle steered, a herd driven) is found by playing:
`R.solver.play_out(p, decide, most)` plays `decide(p)`'s commands (each round's few, decided from the puzzle as it is
then) on the game itself, up to `most` rounds, puts the game back as it was, and gives the commands played if they
solved the puzzle (else nil). Deciding draws on none of the game's chance (the kit's and the host's generators are
put back after each decision), so that the commands played again from the start meet the same dice and draws; they
are played again exactly so, nothing waited for between them. The preset's `solve` gives that answer. A command whose
part is not there just now is passed over (its frame kept as a wait) and the next round decides again.

Kit structures with no preset of their own have their own solvers too: `R.solver.structure_solvers[kind] = { solve,
moves, state, near }`, each `function(p, spec, ...)` as the preset's, used where the preset gives none: `arcade` (the
stage's goals read: herded parts driven into their box, the player's actor walked there or got behind each part
and pushed; cleared parts lined up with and fired at; actors that score gone after; never a step to where an actor
whose touch costs a life would meet it within half a second; played by R.solver.play_out, with moves, states and
nearness for the search) and `physics` (each draggable body carried over each other body and over each `still`
goal's box, and let go; states by where the bodies lie and how long they have rested).

A puzzle's definition may give `solution` (a list of commands) or `solve = function(p)` the same way (a preset with
an option of its own named `solution`, such as `logic`'s board, keeps that name for the option). Without any of
these the solver's own answers serve for the stock kinds (`R.solver.solvers.code`, `order`, `match`, `sequence`: a
code's answer given as a function is asked of every text its dials or keys make, up to 200000), and else a search:
each part's click, keys where the puzzle takes them, its answer's words typed, and a wait, nearest the kit's goals
first (`R.kit.goal_holds`). While it searches, the puzzle's own values are copied and put back into the open puzzle
(its definitions and functions untouched); a solution found so is played again from the start to be sure.

The kit's own helpers for these (`19_kit_services.lua`): `R.kit.solve_target(key)` and `R.kit.solve_try(out)` (Try
added where there is one), `R.kit.solve_box(key)` (a target's box, a polygon's bounds), `R.kit.solve_turn(key, from,
by, reach)` (drags round a target's middle), `R.kit.solve_pairs(targets, spec)` and `R.kit.solve_placing(p, targets,
opts)` (moves of a piece then a place, read from the live takes), `R.kit.solve_live(p, targets, spec)` (clicks on live
parts of a group, texts typed, a wait), `R.kit.solve_timed_state(p, step_ms)` (values and time told apart),
`R.kit.solve_place_middle(p, id)` (a place's middle on the screen, as the layout leaves it),
`R.kit.solve_homes(p)` (a `placed` goal's pieces moved and turned home) and `R.kit.solve_path(p)` (routes over a
draw_path take's nodes tried against the `path` goal itself, the first that holds clicked). A structure kind's
`solve`, `solve_moves`, `solve_state` and `solve_near` serve as `R.solver.structure_solvers[kind]` unless the solver
has its own (19 lends them as a kit puzzle opens). The goals' own states (`R.kit.goal_state`: a sequence's log, a
route) count in telling a puzzle's states apart. An
effect kind's own `solve(p, spec)` serves as `R.solver.effect_solvers[kind]` while a kit puzzle is open. The test
aid word `answer` (`test answer` in krolneo) prints the open puzzle's preset answer.

The presets' own answers (each read from the puzzle's tables, the game judging it): `logic` (a board's solution,
else a filling found from its goals: distinct, sums, counts, apart and runs kept cell by cell, the most constrained
cell first, so a sudoku, a queens board or a nonogram given only by its clues is solved from its board),
`word_search` (each word found along the ways the spell take allows, in each round, chosen first letter to last or
letter by letter), `hangman` (each word's letters not shown), `cipher` (table and typed rotors: each letter put
through the cipher as it stands; rotors read through: every setting tried; discs: each disc's setting alone;
cryptogram: each glyph's letter from the target at its place), `drive` (played: along the roads, from where they
meet to the next, toward each destination in turn, heading and speed chosen against the wind) and `stealth` (in
points, played straight to the exit; on a grid, searched with the steps, a watcher's step's wait, states by where
the player and the watchers are and how the watchers face, nearer the exit first).

A kit test game's `tests/solve-expect.json` may list `unsolvable` puzzles (`{ "PUZZLE": "why" }`): samples made to be
lost or left, which must be reported unsolved (tests/run_solve.py). A base puzzle with no goals or answers and no
function of the maker's in its definition is nothing to solve; one with such functions is searched, since they may
solve it.

A base puzzle judged by its maker's own code (a Done or Try spot whose act calls `p.solve()` when the parts are right,
else `p.wrong()`) is read for what it wants (`R.solver.judged(p)`): each act is played on the puzzle as it stands, its
solve, wrong and leave caught and everything it changed put back, with every value it reads noted (the puzzle's
reads, such as `p.value`, `p.where`, `p.contents` and `p.values_by_place`, and the game's variables and flags). An act
that ends in solve or wrong is a judge. Where it stopped, the read is given in turn each literal of the judge's own
source and of the functions it holds (and true, false, none) until the judge reads on past it or solves: that value
is wanted there (a table read: a stand-in noting each entry read, else a table of each length named). The wants
steer the solver: an answer moves toward each want in turn with the take or structure of the part it names (each
kind's `solve`), then clicks the judge; failing that, a search with each take's and structure's own moves
(`solve_moves`), nearest first by the share of wants met, its states told apart by the puzzle's own values (each
take's `solve_state`, each structure's arrangement) and only the variables the acts read (the rest are the maker's
notes: counts of events, messages), a wrong try kept as no state of its own.

Each take kind answers, for the solver: `solve(p, l, want)` (the commands that bring the part it acts on toward
`want`, its wanted values by name, R.kit.NONE for none; `l` is `{ id, o }`), `solve_moves(p, l)` (the moves the take
offers on its part) and `solve_state(p, l, vals)` (the part's values that tell its states apart: aim leaves out the
aim point, hover the nearness, press the press length). Every take kind has them: press (marks by short and long
presses, letters encoded through Morse or the maker's table with their pauses), toggle, cycle (by its click areas,
the shorter way where it can step back), rotate (clicks, right clicks, a knob, or drags round its middle), drag (to a
point, onto a slot or place, or home), drop and pick (a piece by id or kind, a source's copy first, brought by its
takes), slide (by drags in the way wanted, away and back where it never moved), connect, draw_path, step_to (along
a way of free places, a piece chosen first), type (the keyboard or the on-screen keys), hold, hover, key, pan (drags,
and the wheel's turns found to a zoom) and aim. Each structure kind that holds pieces (grid, graph, slots, stack,
track, tray, hand, pages) answers `solve(p, spec, wants)` (toward `{ piece, place }`, `{ place, value, name }` or
`{ place, count }`; with no wants, a graph's route for a `path` goal), `solve_moves(p, spec, targets)` (every piece
brought to each of its places by the puzzle's own inputs: R.kit.solve_bring, by its takes or else the maker's clicks
on the piece and then on the place) and `solve_state(p, spec)` (each place's pieces in order, the page, the first
piece shown, each source's copies left), on base puzzles with no goals of their own.

`R.kit.random_state([state])` reads and sets the kit's chance (`R.kit.random`), so the solver keeps it with each
snapshot; it is in `12_kit_contract.lua`, beside `R.kit.seed` and `R.kit.random` (false: as before the first number).
