# The NEO design language

This page is the one design system for everything a NEO maker or player sees from Krolmeister itself: the NEO
editor and its authoring tools, NEO's default in-game interface (menus, captions, replies, the journal, puzzle
buttons...), the browser client's page and the site. It is for anyone changing those interfaces; a game's own
pictures, sounds and words are not part of it.

The in-game interface is the quietest part: a game restyles it through its manifest's `theme`
([neo-package-format.md](neo-package-format.md#theme), "Theme", and [Theming a game](#theming-a-game) below).

Where it lives:

| Side | Tokens | Components and icons |
|---|---|---|
| Editor | `krolmeister-neo/editor/editor.css`, the `:root` block (CSS custom properties) | `editor.css` (classes below); `js/theme.js` (icons, colors for canvases, the scheme switch) |
| In-game | `krolmeister-engine/core/src/neo/runtime/01_preface.lua`, `R.theme` (one Lua table) | `R.ui` in `01_preface.lua` (boxes, buttons, tabs, notices, icons), used by every default panel |
| Browser client | `krolmeister-emu/platforms/web/shell/index.html`, its `:root` block | the same roles, the same button and field look |
| Site | `site/site.css`, its `:root` block | the same roles |

The token names are the same on every side: an editor style says `var(--accent)`, in-game code says `T.accent`
(`R.theme.accent`), a manifest says `"accent"`.

## Principles

- **Quiet.** The interface frames a game; it never competes with it. Neutral surfaces, one accent, one warm mark for
  titles and selection. No gradients, no shadows in-game, no motion in-game.
- **One of everything.** One button, one field, one list row, one panel, one way to say each action. A new feature
  uses the components here before inventing a look.
- **Readable first.** Text meets WCAG AA contrast in both schemes; every control can be reached and worked by the
  keyboard; nothing is told by color alone (a task done has a check mark, an error has a word).
- **Both schemes.** The editor, the browser client and the site follow the system's light or dark choice, and the
  editor's scheme switch can fix one. In-game, the scheme is the game's (`theme.scheme`, dark by default).

## Tokens

### Color roles

| Role | What it colors | Dark | Light |
|---|---|---|---|
| `ground` | the page or screen behind everything | `#16171b` | `#f4f3ef` |
| `surface` | panels, bars, dialogs, cards | `#202228` | `#ffffff` |
| `raised` | a surface on a surface: nested cards, list hover, gutters | `#2a2d35` | `#ecebe6` |
| `line` | borders, rules, separators | `#3c404b` | `#d6d3cb` |
| `text` | body text | `#e8e7e3` | `#22242a` |
| `muted` | secondary text: hints, counts, labels | `#a3a6ae` | `#5f626a` |
| `accent` | the one action color: primary buttons, links, focus, the selected tab's rule | `#7ba6e8` | `#3a6bb0` |
| `accent_text` | text on `accent` | `#0e1420` | `#ffffff` |
| `selected` | the background of a chosen row, tab or item | `#2e3c52` | `#dbe6f6` |
| `mark` | titles in-game; selection and handles on editor canvases; the start scene | `#f2c94c` | `#94670a` |
| `danger` | errors, wrong answers, a lost ending, a countdown's last minute, Remove on hover | `#f07f73` | `#b3362b` |
| `warning` | warnings, unsaved changes | `#e8b04e` | `#8f5a00` |
| `success` | done: a task ticked, a solved part, a reached box | `#7cc68c` | `#2c7a3c` |
| `note` | notes in the problems list; news (the journal's dot) | `#92b2d4` | `#4f6a86` |
| `control` | a button's face | `#30343f` | `#ffffff` |
| `control_hover` | a button under the pointer (in-game also the pressed look) | `#3f4656` | `#eef3fb` |
| `control_line` | a button's or field's edge | `#545b6b` | `#c9c5bb` |
| `control_text` | a button's label | `#e8e7e3` | `#22242a` |
| `disabled` | a control that cannot be used now | `#2a2c32` | `#ecebe6` |
| `disabled_text` | its label | `#7d8089` | `#808289` |
| `veil` | the box behind text laid over a scene: captions, replies, descriptions, labels, the countdown | `#0c0d10` at 80% | `#ffffff` at 88% |
| `veil_text` | text on the veil | `#f2f1ec` | `#22242a` |
| `scrim` | the dimming behind a dialog or menu | `#000000` at 60% | `#141418` at 45% |
| `canvas` | the editor's work areas behind scenes, puzzles, the map and the progression | `#141518` | `#2b2d33` |
| `page` | a document's paper: the journal, readable papers | `#f4eedc` | `#fffdf6` |
| `page_text` | text on paper | `#1c1e26` | `#1c1e26` |
| `page_muted` | secondary text on paper: alternatives, page numbers, "Nothing yet." | `#6b655a` | `#6b655a` |
| `page_line` | the paper's edge, bullets | `#80583a` | `#80583a` |
| `page_tab` | a tab on paper not chosen | `#e2d8bf` | `#ece4cc` |
| `scene_text` | interface text drawn straight on a game's picture: a puzzle's prompt | `#f2f1ec` | `#f2f1ec` |
| `scene_title` | a puzzle's title, on its backdrop | `#f2c94c` | `#f2c94c` |
| `graybox` | graybox outlines and ids (in the player) | `#ff50c8` | `#ff50c8` |

The editor's canvases add five overlay colors, the same in both schemes (they sit on `canvas`): `guide` `#5ec8ff`
(a drag's guides, a box being drawn), `spot` `#5ee0a0` (puzzle spots), `part` `#9fd3ff` (puzzle parts), `key`
`#c08cff` (a key frame's handle) and `link_go`, `link_zoom`, `link_via`, `link_back` for the map's arrows
(`#e9d38a`, `#8fc8ee`, `#c9a7e8`, gray at 35%).

Character colors (a caption's speaker name) and the sketch palette (`slate`, `sand`, `wood`...) are the game's, not
the interface's.

### Type

| Token | Editor | In-game | Use |
|---|---|---|---|
| `font` | `system-ui, -apple-system, "Segoe UI", sans-serif` | `arial` (Arimo, bundled) | everything |
| `font_bold` | the same, weight 600 | `arial-bold` | buttons, titles, names |
| `font_mono` | `ui-monospace, "Cascadia Mono", Consolas, monospace` | (none) | code, ids |
| `text_small` | 12 px | 13 | counts, badges, hints, labels on places |
| `text_body` | 14 px | 16 | body, captions, buttons |
| `text_reply` | (none) | 15 | conversation replies, a puzzle's prompt |
| `text_title` | 18 px | 20 | page and panel titles |
| `text_display` | 22 px | 26 | an ending's title, the countdown |

Line height 1.4 in the editor. Section heads (`h3`) are `text_small` + 1, muted, capitals, 0.05em apart. In-game,
a game swaps the typefaces through its manifest's `fonts` and names the kinds in `theme.font` and `theme.font_bold`.
No font is downloaded: the browser's system stack in the browser tools, the bundled Arimo in-game.

### Space, corners, lines

| Token | Value | Use |
|---|---|---|
| `space_1` ... `space_6` | 4, 8, 12, 16, 24, 32 | gaps and padding, always from this scale |
| `radius_control` | 4 | buttons, fields, tabs, list rows, chips |
| `radius_panel` | 6 | panels, cards, dialogs, menus, caption boxes |
| `line_thin` | 1 | borders and rules |
| `line_thick` | 2 | a panel's edge in-game, the focus ring, a held item |
| `focus_width` | 2 | the focus ring, `accent`, 2 px outside the control |

### Motion

| Token | Value | Use |
|---|---|---|
| `motion_fast` | 120 ms, ease-out | the editor's hover and focus changes |
| `motion_panel` | 0 | in-game panels appear at once; the game's own pictures carry the motion |

With the system's "reduce motion" on, the editor drops every transition.

## Components

Each component has one look, built from the tokens, the same in the editor (a class in `editor.css`) and in-game
(an `R.ui` function) where both have it.

| Component | Editor | In-game | Look |
|---|---|---|---|
| **Button** | `button`, `button.primary`, `button.small`, `button.danger`, `button.icon` | `R.ui.button` (`R.panel_button`, `R.button_box`) | `control` face, `control_line` edge, `radius_control`, bold label in `control_text`; hover: `control_hover` face and `accent` edge; primary: `accent` face, `accent_text`; disabled: `disabled` face, `disabled_text`; focus: the focus ring. Height 28 (editor), 24 (small); in-game at least 32. |
| **Toggle** | `input[type=checkbox]`, `button.on` (`aria-pressed`) | an option button whose label ends with its state (`Captions wait for a click: on`) | on: `selected` face and `accent` edge |
| **Field** | `input`, `select`, `textarea` | (a puzzle's typed entry is a puzzle part) | `surface` face, `control_line` edge, `radius_control`; focus: the focus ring; a bad value: `danger` edge |
| **List** | `.tree-item`, `.type-item`, `.layer-row`, `.problems-list li`, `.list-table` | the bar's items, the save slots | rows `space_1` apart; hover: `raised`; chosen: `selected` |
| **Tabs** | `.tabs` with `button`s, `.on` the chosen | `R.ui.tabs` (the journal's Journal and Tasks) | a row of buttons; the chosen one `selected` with a 2 px `accent` rule under it |
| **Panel** | `.card`, `.bar`, `.tree`, `.scene-side` | `R.ui.panel` (menu, options, slots, the level choice, an ending) | `surface` face, `radius_panel`; edge `line` in the editor, `control_line` and `line_thick` in-game (it stands over a scene); its title in `text_title`, in `mark` in-game |
| **Dialog** | (the browser's own `confirm`/`prompt`) | an ending; the level choice | a panel over the `scrim` |
| **Notice** | `.toast`, `.problems` | `R.ui.notice` (the script-error strip), the wrong answer said as a caption | `text` on `surface` with a 4 px left rule in the notice's role color (`danger`, `warning`, `note`, `success`) |
| **Menu** | the bar's actions | `R.draw_menu`: buttons in a column, `space_2` apart | a panel of full-width buttons |
| **Slot card** | (none) | a save slot: `Slot N: where - when`, `(empty)` | a full-width button; an empty slot to load is disabled |
| **Caption box** | the scene editor's description preview | `R.draw_caption`, a sketch scene's description | the `veil`, `radius_panel`, the speaker's name in the character's color and bold above `veil_text` |
| **Reply list** | the conversation editor's replies | `R.draw_replies` | the `veil`; each reply a row in `veil_text`; hover or keyboard focus: `selected` row with an `accent` rule at its left |
| **Label** | the canvas place labels | `R.ui.label`: a place's or item's name under the pointer, a sketch's tags | the `veil`, `text_small` bold; hovered sketch tags turn to `mark` |
| **Stock puzzle parts** | the layout view's sketch of them | `08_puzzle_kinds.lua`: dials, keys, match rows, sequence buttons, the time bar | keys and rows are buttons; a dial is `surface` with a `control_line` edge; arrows and labels on the backdrop in `scene_text`, `scene_title` when under the pointer; correct `success`, picked `mark`. A part's own `color` or look replaces them |
| **A puzzle's own parts** | (none) | `08_puzzles.lua`: a part drawn as its picture, shape or color, and `neo.draw.text` | labels in `scene_text`, `text_body` bold (on a light fill of the part's own color, dark ink); pressed or lit (a picture's sketch): a `mark` frame, `line_thick`; a puzzle with no picture on `ground`; match lines `success`. The part's or puzzle's own `text_color`, `size`, `color` and `line_color` replace them |
| **Countdown** | (none) | `R.draw_countdown` | the `veil`, `radius_panel`, `text_display`; the last minute in `danger`; as a bar: `veil_text` filling, `danger` under 20% |

### The bar (in-game)

`surface` face with a `line_thick` rule on top; items in `raised` boxes (`radius_control`, `line` edge; hover
`control_hover` with an `accent` edge; held: `mark` edge, `line_thick` + 1); the clock in `muted`; Hint, Journal and
Menu as buttons; the journal's news as a `note` dot. Arrows to page the items are icon buttons.

### Puzzle chrome (in-game)

The title in `scene_title`, `text_title` + 2, bold; the prompt in `scene_text`, `text_reply` (both sit on the game's
backdrop, so they keep light colors in either scheme); Try, Leave, Skip, Clear and Enter are buttons; a wrong answer is
said as a caption (the game's words, `texts.wrong`), a solved puzzle says `solved_text`.

### Sketches and the graybox

Sketch shapes keep their own palette (they stand in for the game's pictures). Their labels are the Label component;
a hovered shape's edge is `mark`. The graybox outlines every place, part and spot in `graybox`, ids on the `veil`.

## Icons

One set, drawn in code from the same numbers on both sides: `js/theme.js` (`NeoTheme.ICONS`, drawn as SVG) and
`01_preface.lua` (`R.ui.ICONS`, drawn with lines and polygons). Each icon is a list of strokes on a 16 by 16 grid,
drawn with a 1.75-unit line in the color of the text around it. The editor's check compares the two lists.

| Icon | Means |
|---|---|
| `add` | add one more (the tree's +, Zoom in) |
| `remove` | remove this one (a list row's ✕) |
| `minus` | Zoom out, less |
| `up`, `down` | move earlier or later in a list; a puzzle's dial |
| `left`, `right` | previous and next (pages, facings, the bar's items) |
| `play` | play a sound or recording |
| `close` | close a find bar or panel |
| `check` | done (a task) |
| `dot` | news |
| `menu` | the in-game menu (three lines) |

Pointer shapes (go, back, turn, look, zoom, talk, take, use) are the in-game pointer, drawn in
`10_interface_and_frame.lua`; they are white with a black edge in every scheme, so that they show over any picture.

## Words

The same action has the same name everywhere. Labels are sentence case, verbs first, no final period. An action that
asks for more before it acts ends with an ellipsis character (…), never three dots.

| Action | Word | Not |
|---|---|---|
| leave a panel or page | Back | Close, Return |
| leave a puzzle unsolved | Leave | Exit, Back |
| send a puzzle's answer | Try (a game may say Enter for a keypad) | Submit, Check |
| run a puzzle from the editor | Try it | Try, Test |
| take something out of a list | Remove | Delete, ✕ alone |
| put one more in a list | + *thing* (read aloud as "Add *thing*") | New *thing* |
| play a sound or recording | Play | Hear, Listen |
| draw outlines with ids | Graybox (manifest key `graybox`) | Greybox |
| draw sketches in place of pictures | Sketch only | Wireframe |
| the player's saved game places | Slot | Save file |
| return to the game from the menu | Resume | Continue |

In-game words are the game's to change (the manifest's `texts`); the defaults follow this table.

## Accessibility

- **Contrast.** Body text 4.5:1 or more on its surface in both schemes (the values above: `text` on `surface` 12.8:1
  dark, 15:1 light; `muted` 6.5:1 dark, 6.1:1 light; `accent` on `surface` 6.4:1 dark, 5.4:1 light; `veil_text` on
  the veil over any picture at least 9:1). Disabled controls are exempt but still 3.3:1 or more.
- **Focus.** Every editor control shows a 2 px `accent` ring when reached by the keyboard (`:focus-visible`).
  In-game, Tab and the arrow keys move a focus ring through the open panel's buttons (menu, options, slots, the
  level choice, an ending, the journal) and through the replies; Enter or Space presses the one in focus.
- **Sizes.** Editor controls are at least 24 px high; in-game buttons at least 32 px. Text never below 12 px
  (editor) or 13 points (in-game).
- **Not by color alone.** Errors say "error"; tasks done have a check mark; a held item has a thicker edge as well as
  its color.
- **Motion.** None in-game; the editor's short transitions stop under "reduce motion".

## Theming a game

A game restyles the in-game interface with the manifest's `theme` (all keys optional):
`scheme` (`"dark"` or `"light"`: the starting set of colors), any color role above by name, and the sizes
`radius_control`, `radius_panel`, `line_thin`, `line_thick`, `focus_width`, `text_small`, `text_body`, `text_reply`,
`text_title`, `text_display`, and the typeface kinds `font`, `font_bold`. A script may read `neo.theme()` (the table
in use). The theme changes looks only, never sizes of the places a player clicks, so a game's tests hold whatever its
theme.
