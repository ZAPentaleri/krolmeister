# The modern view's common interface

How the engine reports each game's interface, captions and awards to the modern view, for contributors to the engine and
the clients. Every static element of a game's interface (its bar's and frame's buttons, its dialogs, its counters) is
classified the same way in every title, so that the modern view hooks into each by its role. The modern view knows
nothing of any one game: the engine translates each game's specifics into the same fields, and the client handles each
role the same way everywhere.

## Where it comes from

- The chunk engine (games 1 to 18, and the earliest form of the engine): `Engine::uiFacts` in
  `core/src/chunk/engine/engine_presentation.cpp`, part of `Engine::presentationFacts`.
- The scripted engine (games 19 to 32, Secrets Can Kill Remastered, the Dossier games): `KrolBoot.uiElements` in
  `core/src/lua/prelude/`, part of `krol_modern_facts`; games 26 to 32 add theirs in `KrolBoot.recordUiElements`
  (`core/src/lua/framework/`).

Both write the array `"ui"` in the modern view's facts. The older fields (`bar`, `money`) stay for the tools.

Beside it the facts carry `theme`: the look of the controls for the character played, where a game gives its
characters their own (the package's `icon_themes`; game 15's Hardy brothers "wood"), absent for the era's own. The
client knows each look by that name alone.

## One element

| Field | Meaning |
|---|---|
| `role` | What it is, from the vocabulary below |
| `kind` | `button` (a control of the game's bar or frame), `bar` (a strip always on the frame that holds items), `dialog` (a panel or screen the game draws), `counter` (an amount the game shows) |
| `action` | The number to send as `act(0, action)` to press it as a click on it would; -1 when it is not pressed from the platform. For a `dialog`: the number that closes it as its own close control does, where the game keeps it up itself (the chunk engine's inventory pop-up); -1 otherwise |
| `shown` | Whether the original shows it now. A counter is shown only while the original shows it (a game's money appears when the story brings it in) |
| `enabled` | Whether the original takes a click on it now |
| `open` | A button: what it opens is up (its "Hide" twin shown, its screen up). A dialog: it is up |
| `news` | Something new behind it (the original's flashing or marked look; game 21's phone while its scripts mark a text message not yet read, though its button shows no mark) |
| `page` | For a dialog with pages: which (the question's number for `query`); "" otherwise |
| `icon` | A drawing the engine names for the element's own look (the package's name for the money's picture; the game's own name for a button of its own); "" for the role's |
| `value`, `currency` | A counter's amount as the game writes it, and its unit as the game names it (from the package, never assumed) |

Every element's state is the emulated game's own: shown, hidden, enabled and disabled exactly as the original's
program or scripts do it, because the engine reports the state of the game's own interface rather than rules of its own.

## The vocabulary

| Role | What it stands for |
|---|---|
| `menu` | The game's menu (its button: the bar's, the frame's in games 1 to 9 and the earliest form of the engine, games 26 to 32's frame; or the platform's own menu where the game has none) |
| `help` | The game's help pages (games 1 to 9 and the earliest form of the engine: the frame's Help button) |
| `inventory` | The inventory: a bar button (games 10 and later), the frame's box (games 1 to 9 and the earliest form of the engine, kind `bar`), or games 26 to 32's strip (kind `bar`); and its pop-up (kind `dialog`) |
| `journal` | The journal, notebook, notes or scrapbook |
| `tasks` | The task list or goal |
| `phone` | The phone, or another device for calling (game 20's walkie-talkie, game 18's PDA with its icon `pda`); a second one is numbered after its action |
| `map` | A map or GPS |
| `clock` | A clock or watch: a button and its dialog (the earliest form of the engine and game 2), or a counter of the time of day (game 16's time strip) |
| `money` | The player's money: the purse's or coin's button, and the counter, shown only while the game shows the money (games 12 to 15's purse, game 18's coin purse, game 19's purse of tokens, the scripted games' button or item) |
| `count` | Another amount a strip shows (counter): game 19's sheep penned, game 20's guavas (Nancy's and George's) and air; its `icon` the read-out's own name (`sheepcounter`, `guava`, `georgeguava`, `scuba`), shown only while the game shows it |
| `hint` | The game's hints |
| `puzzle-help` | A puzzle's own help button (games 20's and 22's help-making buttons, games 26 to 32's), and its message (kind `dialog`) |
| `camera` | A camera of the bar's own (no game reports one) |
| `options`, `save`, `load`, `saves`, `quit` | The game's own options, save, load (or a screen of both, `saves`) and quit |
| `query` | A yes/no box |
| `cheat`, `debug` | The makers' cheat menu, console and watches |
| `character` | Switching the character played (none reported: game 25's forced-switch strip is a cover with no use) |
| `tool` | An item kept on the bar for use (game 19's whistle, game 20's guava) |
| `manual` | A reference book kept on the bar (game 20's sailing manual) |
| `wardrobe` | A disguise or clothing screen (game 18's paper doll) |
| `progress` | A progress bar (counter; games 27 to 32): its `value` the filled share, 0 to 100 |
| `other` | A button of the game's own with none of these roles |

## The client

The Android client (`Modern.kt`) builds its bar from the elements: each shown `button` or `bar` element with an action,
numbered by its role; the roles `save`, `load`, `options` and `quit` give way to the app's own stand-ins, and `menu` and
`help` stay off the modern bar. The money's control appears only while the money counter is shown. A button whose `open`
is set is drawn pressed. A role with no drawing gets a placeholder line mark. The controls' look comes from the facts'
`controls`: `squareOnBlack` (square controls on plain black), `violetOnPlum` (a placeholder look of violet controls on
plum), and round controls on blue otherwise; the facts' `theme` ("wood") picks a character's own look within it. Two
buttons of one role (game 18's phone and PDA) both stand, the second numbered after its action.

The inventory: while the `inventory` dialog is open with an action (the game's own pop-up up, kept by the game), the
client shows its inventory for it and follows the game: it opens and closes when the game reports it, an item in hand
or not; a tap on an item sends `act(1, item)` and a tap elsewhere in it `act(1, -1)`, each the pop-up's own click
(games 10 and 11: the item in hand goes back in on a tap, the pop-up staying up, as the original's click does; the
scripted games whose strips have an inventory button: the pop-up's action is that button's, and `act(0, 1)` presses it,
opening or closing the pop-up with what is in hand kept, as the game's own button does, a choice in it putting that
back); a tap off it, or the inventory button, sends `act(0, action)`, the pop-up's own close. Otherwise the inventory is the
client's own, opened by its button and put away as an item is taken. While the pop-up is up the engine reports the
bar's other buttons disabled (the originals' bar takes no click then), the menu among them.

The menu: the `menu` element is `enabled` only while the classic view's own way into the game's menu would take a click
now, in either view: the chunk engine's `Engine::gameMenuOpenable` (the bar's or frame's menu button within reach and
live: not under the text pop-up, not while the pointer is held to a pop-up, a film or record has the pointer, a fade
runs, the button is switched off; games 16 to 18 the panels' save button, else load, options or quit), the scripted
engine's `KrolBoot.menuOpenable` (games 26 to 32 the frame's menu button; the others the strips' menu button, else their
save button, else load, options or quit, shown, enabled and with no panel in front of it taking the click). While it is
off, `act(0, 0)` does nothing, and the client draws its saved games, quick save and quit stand-ins switched off; Back
and Escape do nothing during play. The scripted games' `menu` actions `new`, `load` and `save` act only while the
platform's menu is up.

Games 26 to 32 report the scene-only view (`screen` "game") while their frame is up and nothing of their interface
reaches over the scene's edge (the conversation's box, the journal's pane opened, the phone, the hints' close-up, the
menu's pop-up), as the other scripted games do, and their frame's caption as the facts' text.

## Captions

Captions are hooked the same way as the other shared mechanisms. Every word a game shows (a caption of something said or
sounded, a conversation's line, a call's, a note, the replies on offer) is reported in one form, the facts' array
`"captions"`, by `Engine::captionFacts` (`engine_presentation.cpp`) for the chunk engine and `KrolBoot.captions`
(`lua/prelude/`) for the scripted engine. The modern view draws them all the same way, in its own caption style (the
player's "Captions" settings, the era's look; "The game's colors" maps each `ink` into the app's palette), and knows
nothing of any one game. Each entry is up exactly while the original has the words up: the engine reports the game's own
text as the game puts it up, changes it and takes it down. The older fields (`text`, `kind`, `ink`, `replies`,
`replyInks`) stay for the tools.

| Field | Meaning |
|---|---|
| `kind` | `spoken` (words said) or `sound` (a caption of a sound), sorted as below, `conversation` (a conversation's line), `phone` (a conversation's line while the game's phone is up, or, in games 10 to 15, while the call's scene the phone put up runs), `note` (words that are only text: a text record, a script's own line), `reply` (a reply on offer) |
| `text` | The words, with the game's own marks in them (the client takes them out, `<n>` a new line) |
| `speaker` | The name the original writes with the words; "" where it writes none (no title writes one apart from the words) |
| `ink` | The color the original writes them in, `#rrggbb`; "" when not known |
| `shown` | Whether the original shows them now |
| `gated` | Whether the game's own closed-captioning setting takes them away when off. The modern view's captions setting stands for the game's: a gated entry is drawn only with it on |
| `until` | How long they stay: `sound` (while their sound plays, then `ms` more), `time` (`ms` more), `kept` (until the game takes them down or puts up other words), `pick` (a reply: until one is picked) |
| `ms` | The milliseconds counted for `until`; -1 where none are |
| `place` | Where the original writes them: `strip` (a caption strip along the bar or the lower strip), `box` (the text pop-up over the bar; the frame's text box of games 1 to 9 and the earliest form of the engine), `bar` (game 13's raised task bar), `framed` (game 10's framed box), `conversation` (the conversation's own box), `top` (a caption band along the screen's top: the first Dossier game's), `frame` (the frame's caption line of games 26 to 32) |
| `action` | A reply's number, sent as `choose(action)` to pick it as a click on it would; -1 otherwise |

Spoken or sound: the originals write both alike, so the sorting is Krolmeister's own, for the modern view. Shared by
every engine (`Engine::captionSortOfWords`, `KrolBoot.captionSortOfWords`), it goes by the caption's words first, then
by its sound's channel:

1. Words wholly between the games' double stars, the game's own marks aside (`** A Long, Faint Howl **`,
   `** Nancy Gasps **`, `<c2>**Phone Rings**`), are a sound's: `sound`, whatever channel plays it.
2. Words with any letter outside the stars are said: `spoken`, whatever channel plays them (`** Snoring Stops **
   Wh...what?` is said).
3. Words with no letter at all (`...`, `???`) go by the channel: `sound` on a channel of the music or the effects (the
   channels' kinds the package or the game's scripts give), else `spoken`, as with no sound at all.

A script's own line in games 26 to 32 stays a `note` whatever its words. The reason: every title with a text table
read (10, 13 to 18, and the scripted games' scripts) writes each sound's caption between double stars and no line said
that way (games 13 to 18: 24, 67, 46, 33, 55 and 65 such captions); the channel alone mislabels, since game 16 plays
36 of Nancy's thoughts (`NIC...`) on its effects channel 8 and its `** Nancy Gasps **` on voice channel 13. The record
type cannot tell them apart (games 13 to 18 play every sound through one record type), nor the sound's name (its
`NIC275` is a gasp, its `WolfGrowl` plays on a voice channel).

The client: the entries shown that are not replies, gated ones only with the captions setting on, one under the other
in the caption band; the replies in their order under them, a tap on one choosing its number.

Where each family's captions come from (as the originals put them up):

| Titles | Caption box | Conversation | Gated by the game's setting |
|---|---|---|---|
| The earliest form of the engine, 1 to 9 | The frame's text box: sound records' words, item remarks, text records, conversation lines and replies | The same box | Words said and conversation lines (the reply picked is not written out with captions off, as built); notes and replies not |
| 10 to 15 | The bar's two-line strip, or the caption pop-up over the bar for longer words (13: the raised bar; 10: its framed box) | The conversation pop-up | As above; game 13's sound words routed to the raised bar are written whatever the setting |
| 16 to 18 | The caption strip panel; words in the game's numbered colors | The conversation panel's line | As above |
| 20, 21, 22 to 25, 01R, D02 | `CCText` along the lower strip: a sound record's caption (unless `useCC = false`) up while its sound plays, a script's own (`ShowCC`), the task line's | `ConvoCCText`; D02: the last text its conversation script made in `ConvoDialog`, and the shown answers of its `ConvoPuzzleAR` record as replies | The caption box only (the setting shows and hides it) |
| 19 | `CCText` along the lower strip: a sound record's caption (unless `useCC = false`) up while its sound plays, as games 22 to 25 and 01R's | `ConvoCCText` | The caption box only (the setting shows and hides it; not hidden at the start) |
| D01 | `CCTextText` in a band along the top, from its scripts' own caption sounds (and the task line's); its sound records' own captions go to the band panel's title, which is never drawn | The last text its conversation script made in `ConvoDialog` (its interface has no `ConvoCCText`); the replies the shown answers of its `ConvoPuzzle` record | The caption box only |
| 26 to 32 | The frame's caption line (the handler "CC"): a sound record's caption (unless `useCC = false`), cleared as the sound stops; a script's own line | The conversation handler's line and replies | None (their options have no captioning control) |

## Awards

Every title's awards and achievements are recorded the same way, in one
book per title, whatever the game's own way of keeping them. The book is `krol::game::AwardBook`
(`core/src/game/awards.h`), shared by both engines: a file `awards.json` in the title's folder of saves (on Windows
packed into its `.krolsave` with the saves; on Android in the app's folder of the game's saves; in the browser in its
stored folder). Each game keeps its own behavior (its flags, its achievement ids, its screens); the book only adds the
record.

The facts carry it as `"awards"`, an array in the order recorded, in both engines (`Engine::presentationFacts`,
`LuaGame::modernFacts`), for any client to list:

| Field | Meaning |
|---|---|
| `id` | The game's own id for it: an achievement's id, a meta award's `award`, an award screen's scene number |
| `name` | Its name from the game's own data: the same id for the scripted games (their award texts are pictures), the award screen's picture name for the chunk games |
| `time` | When it was first recorded, seconds since 1970 (UTC) |
| `picture` | The file its picture was written to, if one was (game 14's award pictures, below); "" otherwise |

Where each title records (the uniform hook in each engine):

| Titles | The game's own way | Recorded |
|---|---|---|
| 9 to 15 | Award screens at the end, each with a screen-picture record named "Award" (games 9, 10: scenes 6662 to 6677; 11: 6520 to 6531; 12: 6520 to 6529; 13 to 15: 6520 to 6529 and 6554 to 6557) | `Engine::keepScreenPicture` -> `recordAwardScene` when the record is named "Award" (game 9's "Sandcastle" keepsake is not an award; its file is written as the original writes it) |
| 16 | Award screens 6521 to 6531, each with a screen-shot record named "Award" (it does nothing in the original) | `ScreenShot` -> `recordAwardScene` |
| 20, 21 | `AR:Achievement{id}` records (Steam's), set on their first active frame; 21 also clears with `clear` | `KrolBoot.kindStart.Achievement` -> `krol.award` / `krol.award_withdraw` |
| 22 to 27, 01R | `metaAwardsData` ({award, flag, active}) in MetaAwardsData_SC; MetaAwardsManager_SC sets the flag when `active` first answers yes | `KrolBoot.watchAwards` (on its include) -> `krol.award(award)` |
| 28 to 32 | `Achievements:Unlock` from MetaAwardsManager_SC (kept in the attic in place of Steam); `ClearAll` | `Achievements` (`lua/framework/`) -> `krol.award` / `krol.award_withdraw` |
| 19 | Award flags set by scattered scripts; its awards screen (scene 6316) marks twelve awards, each an overlay whose `active` is the award | `KrolBoot.watchAwardScreen`: that screen's script run once apart, each test asked every frame until its first yes -> `krol.award` under the name of the flag or number it reads (META_Ace, ..., fortuneitems, MixSolves, UI_Solved_Trivia) |
| 1 to 8, 17, 18, D01, D02, the earliest form of the engine | No awards or achievements | — |

### Award pictures

Games 9 to 15's originals write each award screen as a file in the game's folder, each in its own form:

- **Games 13, 14, 15:** `Award<n>.jpg`, 620 by 375 from the view's top-left corner, JPEG quality 80, the count from 0
  at each start of the program, a file of that name replaced.
- **Games 9, 10, 11, 12:** `Award.BMP`, the record's own rectangle (535 by 291 at 52, 18), an uncompressed 24-bit
  bitmap of five bits a channel; the name alone, so each award's file replaces the one before. Game 9's sand castle
  keepsake (scene 2025) is written the same way as `Sandcastle.BMP`.

In Krolmeister this is a setting of each title's own, off by default, with four values:

- **Off** (the default): nothing written.
- **As the original** (the faithful value): in the game's own form: for 13 to 15 by Krolmeister's own baseline JPEG
  encoder (`picture_files.cpp`, from ITU-T T.81: 4:2:0 color, the standard's Annex K quantization and Huffman tables
  scaled for quality 80 the way the IJG library takes "quality"; its arithmetic is its own, so the bytes may differ);
  for 9 to 12 the original's bitmap (`encodeBmp`). The clients call it "As the original"; the chunk engine's facts carry
  the form as `awardForm` ("JPEG", "BMP", "" where the original writes none), and the Android client, whose game
  settings are opened from the running game, names it: "As the original (BMP)". The Windows and browser clients set it
  before a game runs and name no form.
- **PNG**: the same area, lossless, by Krolmeister's own PNG encoder (its own deflate; no library), the same name.
- **PNG (high resolution)**: the same area made `kAwardPictureScale` (4) times larger (2480 by 1500 for 13 to 15),
  by nearest neighbor, every point an exact square: one fixed factor on every device and client, not the display's
  scale.

The files go beside the title's saves on Windows (a folder "<save file's name> awards" beside the `.krolsave`), to
Pictures/Krolmeister/<title> on Android (shareable), and are offered as a download in the browser. The other titles
record their awards without pictures (their originals write none).

## Which games offer the modern view

Every game on the Sikes engine, every main-series game on the Christensen engine (games 22 to 25 and 01R, and games 19,
20, 21 and 26 to 32 by their game numbers), and not the Dossier games.
