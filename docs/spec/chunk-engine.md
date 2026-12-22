# The chunk engine

The engine for the games whose scenes are lists of action records, games 1 (Secrets Can Kill) to 18 (The Phantom of
Venice), for developers. One `krol::game::Engine` (`core/src/chunk/engine.h`) runs one game from one package. This
chapter describes the engine as the games of the forms `inventory_controls`, `raycast_maze`, `phone_camera` and
`standalone_camera` (games 10 to 14) lay out their data; the other forms differ by the named features and layouts the game
feature table gives them (`core/data/game-features.json`, named in `core/src/chunk/features.def`), and their records' layouts are in
[chunk-record-layouts.md](chunk-record-layouts.md). The screen is 640 by 480; in games 16 to 18 the interface's
panels are drawn at 800 by 600 around the 640 by 480 game.

The engine recognizes mechanics by name. The package's manifest maps every record type number of the game to a mechanic
name (see [chunk-records.md](chunk-records.md)); the engine holds a table from name to the code that runs it, and
logs and leaves out any record whose name it lacks.

## The game's state

| State | Size | Notes |
|---|---|---|
| Event flags | 2,500 bytes | Labels 1000 to 3499; a flag's value is a byte (0 or 1 in practice). Labels are stored as themselves and 1000 is taken off to index; a number below 1000 is an index already |
| Items | 128 (or as many as the boot data lists) | Carried or not; the inventory's order is kept separately, oldest first |
| The item in hand | one item or none | An item in the hand is not in the inventory |
| Values | 110 numbers | The engine's "values" table: kept numbers the records set and test. A value never set reads as 9999, "none". See below |
| Resources | as the boot data lists | Things the player has an amount of (money, fuel), in the games that have them |
| Timers | 16 | See below |
| The player's clock | minutes since the first midnight | With the time each minute takes, from the boot data |
| Scene counts | per scene | How many times each scene has been entered |
| Difficulty | number | 0 junior, 1 senior |
| Bar icons | per icon | Switched off everywhere, on everywhere, or off over ranges of scenes; "something new" marks |
| Notebook | ticked tasks; entries seen | — |
| Phone | directory, links, mail, pictures, battery, signal | — |

### Values

A single table of numbers (doubles), with two layouts:

| Part | Games without resources (11) | Games with resources (12 on) |
|---|---|---|
| Single values | 0 to 29 | 0 to 99 |
| Combined values | 30 to 39 | 100 to 109 |
| "None" | 99 | 121 |
| "The number itself" | 100 | 120 |

A record naming a value outside the table does nothing. Saved games keep each value in thousandths.

## Boot data

The boot file (`BOOT` in the main archive, or a standalone `boot.cif`) is a chunk file. The engine reads these chunks;
others are left alone.

### `BSUM`: the summary

Its size says its form: 398 (Shadow Ranch), 402 (Curse of Blackmoor Manor), 468 (12, 13), 491 (14).

| Field | Notes |
|---|---|
| 155 bytes | Not used |
| name[33] | The conversation text table's file |
| name[33] | The autotext table's file |
| name[33], name[33] | (468 and 491 only) The font file, and the file listing the game's flags |
| u16 scene, u16 frame, u16 vertical offset | The first scene |
| u16 hours, u16 minutes | The player's clock at the start |
| (491) u8 day value, s16 end-of-day flag, u16 end-of-day hour, u16 waking hour | The value that counts the days, the flag set when the day ends, the hour it ends, the hour the player wakes |
| (402, 468) u16 hour, s16 flag | The late-night hour and its flag (398 has neither) |
| u16 scene, u16 frame, u16 vertical offset | Where the menu's "more" pages begin |
| 3 bytes | Picture counts |
| 32 bytes | An extra button |
| rect | The text box |
| 32 bytes | The inventory box, the clock's highlight |
| 9 bytes | The transparent color; black and white |
| u16, u16 | The width of the turning edges at the sides of the view, and at the top and bottom |
| 28 bytes | The font count; settings for the makers |
| s16 | Milliseconds of real time per minute of the player's clock |
| 2 bytes | Button press delay |
| u16, u16 | Daytime begins and ends, in minutes after midnight |
| 1 byte | Not used |
| s16 | The pause between steps of a turning view, in milliseconds |
| 6 bytes | Not used |
| 10 × u16 | The game's own lengths of time, in seconds (a timer or condition naming 5000 + n means the n-th) |

### The other chunks

| Chunk | What the engine takes from it |
|---|---|
| `VIEW` | rect: the viewport, where the scene is shown on the screen |
| `TASK` | The frame picture's name; 48 bytes; the caption area (rect; if empty, a strip under the viewport); then the bar's buttons, 354 bytes each: picture name, the picture it lies on, u32 id (0 menu, 1 inventory, 2 notebook, 3 phone, 4 help), four looks (rest, under the pointer, pressed, switched off), 16 bytes, its area, then at byte 223 its remark sound's channel, 10 bytes, volume, 2 bytes, its "something new" look, and three remark sound names. A bar of six buttons has a purse button (it only shows the money) at 4 and help at 5. A button with an empty area or the picture `NO_UI_ITEM` is left out |
| `OB0` | The name of the picture holding the pointer shapes |
| `INV` | u16 how long an item's caption stays; the item icons' picture; in the earlier form the items-as-pointers picture; the general "that does not work" sound (name, 16 more bytes) and its text (60 bytes of pieces); then the items, 365 bytes each: name[48], u16 what happens after use (0 used up, 1 stays in the hand, 2 goes back, 3 opens a close-up scene), u16 the close-up scene, 2 bytes, the icon's rect in the icons picture, the highlighted icon's rect, and three remarks (a sound name, 60 bytes of text) for when a place wants the item and it is not in hand |
| `CURS` | The pointer shapes (see "The pointer" below) |
| `MMIX` | (13, 14) The music table: u16 count of places, each a short name (name[33]) and a u16 count of pieces (name[33] each) |
| `UIRC` | (12 on) Resources, 257 bytes each (259 in 14, with a "most"): u16 start, [u16 most], picture name, rect of its art, u16 font, u16 decimals, u16 channel, u16 volume, six sound names |
| `UICO` | The conversation pop-up. When it is 752 + 16 + 40 bytes, its last 40 are the scenes holding each of ten characters' replies (10 × u16), then their goodbyes (10 × u16), for the games that keep replies as records |
| `MENU` | The menu: picture name, 6 bytes, its rect in the picture, then 9 places, 9 pressed looks, 9 switched-off looks, 9 lit looks. The buttons, in order: credits, new game, load and save, continue, second chance, set-up, exit, help, more |
| `MSND` | The menu's music: name, u16 channel, 4 bytes, u32 plays, u16 volume, 2 bytes |
| `CRED` | The credits: background picture name; then in the earlier form the picture of the names, the background's rect, the names' rect, the window, 16 bytes; in the 149-byte form (14) the key of a text of names, the background's rect, the window; then u16 step time (ms), u16 step size (pixels), and its music (as `MSND`) |
| `SET` | The set-up page: picture name, 4 bytes, rect, 16 bytes, three slider tracks (voice, music, effects), two checkboxes (captions, auto move), Done, the tick, 16 bytes, Done pressed, Done lit, the knob, 32 bytes, then for each slider u16 middle height, u16 leftmost and u16 rightmost knob middle, and three trial sounds (as `MSND`) |
| `HELP` | The help page: picture name, 4 bytes, rect, Done, Done pressed, Done lit |
| `UINB` | The notebook (journal and tasks), see below; `MARK` gives the empty and ticked box looks |
| `SDLG` | Three question dialogs (save before leaving, replace a saved game, give up the game in play): each a picture name, rect, three places (yes, no, cancel), 16 bytes, three lit looks, three pressed looks |
| `LOAD` | The Load & Save screen: three picture names (first page, later pages, buttons), four looks of each of five buttons (save, list up, list down, load, cancel), their places, nine name rows, the typing row, 25 bytes, u16 font, u16 typing font, u16 x and u16 y of a name in its row, the typing mark's rect, u16 its blink time, and the "saved" picture |
| `UICL` | The phone: 3,981 bytes in the earlier form; the later form (13), with a camera, is read by its own code |
| `UIBW` | The phone's web pages' pictures |
| `UICM` | (14) The camera: picture name, the viewfinder's rect, u16 most pictures, u8 the value counting them (255 none), 2 bytes, s16 count of shutter sounds and their names, then s16 channel, s32 plays, s16 volume (if any), u16 count of subjects, each u16 scene, rect, s16 flag "in a picture", s16 a flag to set besides, u8 its value, 1 byte |
| `UIIV` | The inventory pop-up: picture name, 6 bytes, its rect in the picture, 16 bytes, its area on screen; from byte 752 + 256, sixteen slot rects on screen |

The engine also reads the game's settings file under `config/` (`*.ini`): `VoiceMasterVolume`,
`MusicMasterVolume`, `SpecialEffectsMasterVolume`, `ClosedCaptioning`, `AutoMove`, as the player's starting
settings.

### Text and fonts

The autotext and conversation text tables (data-formats.md) are read into one table of keys. The fonts are read from
the font file the summary names (`font` in the earlier summary).

## Scenes

Scene N is the entry `S` + N (for example `S2400`). It is a chunk file with:

- `TSUM`, its summary: a description (name[50]), the scene's picture or video (name[33]), its sound (name[33]),
  u16 channel, u32 plays, u16 volume;
- one `ACT` chunk per action record, in order.

A record's place among its scene's `ACT` chunks (counting those that could not be read) is its number; the facts
report and the tests name records by scene and number.

### Entering a scene

A change of scene is asked for by a record (`changeScene`) and carried out at the start of the next frame, or within
the same frame between records: the records after the one that asked are not run (they belong to the scene being
left). When it is carried out:

1. A fade the scene being left asked for begins (see "Effects").
2. 31 flags are cleared: labels 1000 to 1030, or 1010 to 1040 in a game with days (14). These are a scene's own.
3. Text that stays until taken down (a conversation's) goes; a timed caption stays for its time.
4. The replies on offer go, the inventory pop-up closes, any drag ends, and the records of the old scene go (a scene
   whose picture is `NO_ART_SCENE` keeps those that say they survive it).
5. The scene entered becomes the current one; the one left becomes the "previous" scene unless it was a scene without
   art of its own. A scene whose picture is `NO_ART_SCENE` or `POPUP_PREP_SCENE` keeps the picture and the facing of
   the scene before.
6. Every `ACT` chunk is made into a record.
7. The scene's picture is opened: a video (whose frames are the facings of a view that turns) or a still picture.
   A facing number beyond the video's frames becomes 0.
8. Unless the change says to keep the sound playing: channels 0 to 13 are stopped, and the scene's sound is played.
   In a game with a music table, a scene's sound name may be a place's short name: one of that place's pieces is
   picked by chance, and if the music already playing on that channel is of the same place it goes on.
9. The scene's clock starts at 0 and its count goes up by one.

A film's last frame held on screen by the scene before stays until the new scene's film has a frame to show (at most a
second), so that films that follow one another join without the still picture between them.

### Going back

- **Push and pop.** A push record keeps the current scene; a pop record goes back to it, keeping the sound.
- **An item's close-up.** Taking an item whose kind is 3 opens its close-up scene, and the scene to come back to is
  kept apart from the push and pop. A pop record in a close-up comes back to it (to scene 0 if none was kept). An item
  looked at leaves the inventory's row until its close-up is left; looking at another first puts the first back.

## Action records

### Framing

An `ACT` chunk is:

| Field | Notes |
|---|---|
| name[48] | A description, for the makers |
| u8 | The type number; the manifest names its mechanic |
| u8 | How it runs: 1 once (done after it has run), 2 repeatedly (it waits for its conditions to hold again) |
| the record's own data | Laid out by mechanic: see [chunk-record-layouts.md](chunk-record-layouts.md) |
| 16 bytes × n | Its conditions |

A record whose data leaves a remainder that is not a multiple of 16 bytes is refused as unreadable.

### Conditions

Each condition is 16 bytes: u16 kind, s16 label, s16 condition, u16 "or the next", s16 hours, s16 minutes, s16
seconds, s16 milliseconds. Kinds 18 and 19 open and close a group. A run of conditions joined by "or the next" holds
if any of them does; a record runs while all its runs hold. For kinds other than 6, 9 and 18, a time is
`((hours × 60 + minutes) × 60 + seconds) × 1000 + milliseconds` when any of hours, minutes or seconds is not -1; for
kinds 13 and 14 a number of seconds from 5000 up names one of the game's lengths of time.

| Kind | Holds when |
|---|---|
| 0 | Always |
| 1 | The item (label) is carried, in the inventory or in hand, if the condition is not 0; carried by neither, if it is 0 |
| 2 | The flag (label) has the value (condition) |
| 3 | The condition is 0 (no record sets such a logic condition) |
| 4 | The game's time has reached the time |
| 5 | The scene's time has reached the time |
| 6 | The player's clock against hours:minutes (at): condition 0 at ≤ now, 1 at ≥ now, 2 equal; 3 between at and seconds:milliseconds read as hours:minutes (until), across midnight if until is before at |
| 9 | Scene (hours) has been entered: milliseconds 1 fewer than minutes times, 2 more than, 3 exactly so many |
| 10 | In a game with resources: resource (label) against the amount (milliseconds): condition 0 equal, 1 more, 2 at least, 3 less, 4 at most. Otherwise always |
| 11 | The item (label) is in hand; 254 means "nothing in hand". For a record that is clicked, this is checked at the click: if it fails there, the item it wanted is noted for the remark |
| 12 | Daytime (label 0) or night (label 1), by the boot data's daytime hours |
| 13 | Timer (label) is counting and has counted no more than the time. In Danger by Design (the 491-byte summary): value (label) against the number in the milliseconds field, or against value (milliseconds) when hours is 1; condition 0 equal, 1 greater, 2 at least, 3 less, 4 at most |
| 14, 25 | Timer (label) is counting and has counted more than the time. Kind 25 in games 12 to 18: the timer is not off (held counts) and its kept time is more than the time |
| 15 | The difficulty is the condition |
| 16 | Closed captioning is on (condition 2) or off (condition 1) |
| 17 | A sound is playing on channel (label) (condition 1), or not (0) |
| 20 | Chance: a number from 0 to 99 is below the condition; decided once, the first time it is asked, and kept until the record next waits |
| 21 | The record before it in the scene did not run this frame. In Danger by Design (the 491-byte summary): no record of this record's own type, nor of the further types (1 to 255) named in its hours, minutes, seconds and milliseconds fields, has run in the scene; once it holds, it holds until the record next waits |
| 22 | Timer (label) is counting. Games 12 to 15: the timer is not off (held counts). Games 16 to 18: the timer's state (0 off, 1 running, 2 held) equal to hours agrees with condition (1: equal, 0: not equal) |
| 23 | Timer (label) is counting and has counted exactly the time (games 12 to 18: not off, held counts) |
| 24 | Timer (label) is counting and has counted less than the time (games 12 to 18: not off, held counts) |

Any other kind never holds.

### Running

Every frame the records of the scene are run in order. For each that is not done: its conditions are worked out; it is
active while they hold, and then its `execute` runs; a record that was not active has no place to click. Whether the
record ran is kept, for kind 21 of the next. If a record asks for a change of scene, the rest are not run this frame.

A record's life has three states, Begin, Run and Trigger. Most records do their work at once and are done. A record
with a place to click shows its place while active and is put in Trigger by the click; it then does its work. A record
that runs repeatedly, when finished, waits for its conditions to hold again (its decided chance conditions are
forgotten).

## The pointer and clicks

The pointer is in screen coordinates; the viewport's records work in the view's.

Each frame, in order:

1. A record that has taken hold of a press (a drag) gets the pointer's moves and its release, and nothing else does.
2. The game's interface: with the inventory pop-up open, a release over a slot takes that item (an item of kind 3 opens
   its close-up; any other goes in hand, what was in hand going back), and a release elsewhere closes it; a release over
   a bar button presses it.
3. A release over one of the replies on offer picks it.
4. Outside the viewport nothing more happens. With the camera's viewfinder up, a release takes a picture.
5. Over a turning edge of a view with more than one facing, holding the button (or, with "auto move" on, resting the
   pointer there) turns the view a facing that way, then waits the boot data's pause before the next.
6. A right click is offered to each active record in order.
7. A press is offered to each active record; one that takes it holds the pointer until release.
8. A release is offered to each active record as a tap; the first that uses it takes it.
9. Otherwise the release goes to the first active record, in scene order, whose place holds the point. Its conditions
   are checked again at the click. If they fail for want of an item in hand, the wanted item's own remark is said (one
   of up to three, by chance, or a remark a record gave it), unless one is still being said. If they hold, the held
   item is used on it (by what the item does after use: used up, kept in hand, or put back) and the record goes to
   Trigger.

The pointer's shape is picked every frame from what is under it: the arrow over a reply, over the frame and bar (lit
over a button or a slot; the held item instead when one is held and no pop-up is open), and while a conversation has
the floor; the turning arrows at a turning edge; a puzzle's back arrow over its way out and the puzzle's own shapes over
its working parts; else the shape the place under it names (the scene-change and flag places name a shape, and an
arrow among shapes 4 to 26 shows even with an item in hand; the moving kinds each have their arrow; someone who can be
spoken to shows the speech mark). With an item in hand and nothing asking otherwise, the item is the pointer.

### Pointer shapes

The `CURS` chunk holds the shapes. The earlier form is three equal tables: every shape's rect in the pointer picture,
the same again, and every shape's hot spot (2 × s32), then 20 bytes about the conversation's pointer. The later form
(when its size, less 86, divides by 24) names the pointer picture and the items-as-pointers picture first, then the
rects, then the hot spots. Each kind has two shapes, plain and lit; the last pair of each item is that item as the
pointer, and the kinds before them are the game's own. The package's `pointers.move` says which kinds are arrows.

## Timers

Sixteen timers, each Off, Running, Held, or counting toward a time (5: then cleared; 6: then counting on). Each frame a
counting timer counts the frame's time. A timer given a time sets its flags, plays its sound and shows its line of text
(the text table's line under its key, or its own) once that time is reached; in the later games a timer can be given
any number of times to act at, each setting its flags and playing one of three sounds, picked by chance; one that
"clears" then resets the timer. Moving a timer's count back makes the times ahead of it fire again. The records that
work timers are in [chunk-records.md](chunk-records.md).

## The player's clock and days

The clock counts minutes; each takes the boot data's real time. In a game without days it wraps at midnight when
read. In a game with days (14: the summary names an end-of-day flag) it does not wrap, and each frame:

- if the end-of-day flag is clear and the hour has reached the end-of-day hour, the flag is set;
- else, if the player has been sent to bed (a record wrote the day's value), the clock goes to the waking hour, the
  day's value counts one more, and the flag is cleared.

## Sound

Sounds play on numbered channels (see [media-and-output.md](media-and-output.md) for the mixer). A sound named `NO
SOUND` (any case), or empty, is silence. The package says which channels are voices, music and effects; the player's
three volume settings act on those. Channel 17 is the "that does not work" remarks'. Channel 101 is a screen's own
music, and 102 to 104 the set-up page's trial sounds; while one of the game's screens is in front, every channel below
101 is held where it is.

## Text

Text is of three kinds, told apart for every mechanic:

- **Spoken**: the words of something said aloud. Shown only with closed captioning on.
- **Conversation**: a line of a conversation the player takes part in. With closed captioning off it is not written
  out; the replies to choose from always are.
- **Notice**: text that is only ever text.

A text shows in the caption area for 6 seconds plus 50 ms per character, or until taken down if it "stays". The
markup and the fonts are in [media-and-output.md](media-and-output.md).

## Drawing

Each frame (unless drawing is off for a fast test): the screen is blanked, the frame picture drawn, the scene's picture
(the current facing of its video, or the still) drawn in the viewport, then everything the records asked to draw this
frame, in order of their depth (stable for equal depths), clipped to the viewport; then the camera's viewfinder, the
text and replies, the interface (bar, inventory pop-up, held item), any fade, and the pointer.

**Main rendering off.** A record can say the view need not be drawn anew. While it is off and no record has anything to
draw, the view as last drawn is shown; as soon as one has, it is on again. A frame in which a record asked for another
scene is not shown either: the view keeps its last whole picture for it (the records after the asking one were not
run).

### Effects

One fade at a time. A record asks for a kind, a fade time, a rest time and an area (the whole view if empty):

- **Kind 1**: fade to black at once, rest there for the rest time.
- **Kind 2**: when the scene is left, cross-fade from its last picture to the next scene's first.
- **Kind 3**: when the scene is left, fade to black, rest, then fade up to the next scene.

The game stands still while a fade moves or rests. How much of the old picture shows, at a fraction *t* of the fade:
`1 - exp(-8 x⁴)` with `x = (min(t, 1) - 1.3) / 1.5` (1 at the start, a shade short of 0 at the end); the last step
shows the new picture whole. Colors are blended in 1/256 steps.

## The game's own screens

The game stands still behind each, and its sounds wait.

- **Menu**: nine buttons (from `MENU`), lit under the pointer, pressed while held, switched off when they can do
  nothing now: Continue needs a game under way, Second Chance one kept, Load & Save, Set-up and Credits their pictures,
  More its scene. New Game and leaving ask first (a question dialog) when the game in play has not been saved. More
  shows the game's own pages, which are scenes begun at the summary's "more" scene and ended by the main-menu record;
  a game under way is kept aside and brought back.
- **Set-up**: three sliders and two checkboxes; letting a slider go plays its trial sound at the new loudness. The
  choices belong to the player, not to a saved game.
- **Help**: one Done button, back to where it was opened from.
- **Credits**: the names scroll up through the window, a step every so many milliseconds, until a click. In the later
  form the names are a text of the game's, written in the first font and wrapped to the window.
- **Load & Save**: a name is typed (up to 32 characters) and saved; a saved game is picked and loaded. Eight names
  on the first page, nine on each after, 35 at most, newest first. Replacing a saved game, and loading over an unsaved
  game, ask first.
- **Questions**: yes, no and cancel.

**Second chance.** A save-continue record keeps the game as it stands (also in the save store, under a name the player
cannot type or see). Losing the game opens the menu with nothing to continue; Second Chance takes the game back to the
last kept point. Winning shows the credits, then the menu.

## The notebook

The notebook icon builds the journal and the task list from the story so far. It reads through the chain of scenes
that begins at the notebook's preparation scene (`UINB`), without entering them: each scene's records add entries
whose conditions hold, a change of scene leads to the next in the chain, and the pop-up preparation record ends it.
Lists: 3 tasks, 4 journal. Each entry is a text key, a mark (7: a box the player can tick) and, for a task, the flag
that says it is done. The newest entry is listed first. Clicking a task ticks it if its flag is set, and one of three
lines is said either way. Above the junior level, where the data asks, the task list is the one text that says none is
needed.

## The phone

`core/src/chunk/phone.cpp` (and `camera_phone.cpp` for the camera phone, with soft keys and a camera). The keypad
phone: a home screen, a
keypad (a tone per key), a directory, and an online side (mail and a browser of found links). A number beginning
with 1 wants eleven digits and any other seven; when enough are in, the call is placed (the call button places it
sooner). A number in the directory rings and leads to that person's scene; any other gets the "dial again" voice. The
directory starts with the boot data's numbers and records add to it. A call the game puts through by itself brings
the phone up already ringing. Records add links (each with its page and a flag set when opened) and mail (heading,
text, flag). The later form adds a camera whose pictures count the marked subjects in view, and sending pictures to a
number.

## Reply logic in the program

In the games up to Curse of Blackmoor Manor, which replies and goodbye a conversation offers beyond its own is decided
by routines in the game's program. A conversation record names a character for extra replies and for a goodbye; the
engine runs that character's routines from the player's packaged program (see [package-format.md](package-format.md))
with the game's flags, items and difficulty, and offers what they add. In the later games the same lists are records in
the scenes the `UICO` chunk names (see [chunk-records.md](chunk-records.md), `reply`).

## Saved games

`Engine::save()` writes the engine's own format (not the originals'): the magic `KROLSAVE`, then u32 version 13, then
u32 fields in this order:

1. the current scene (or the one being entered) and the pushed scene: scene, frame, vertical offset each;
2. the held item, difficulty, the player's clock, the minute's progress, the game's time;
3. the flags (count, then a byte each); the items (count, a byte each); the inventory's order (count, s32 each);
4. the values (count, each in thousandths as s32);
5. the timers (count; each: state, elapsed ms, fired, target ms, sound, text key, text as length-prefixed strings,
   channel, volume, loops, flags as count and pairs);
6. the scene counts (count, pairs); the bar icons' rules and scene ranges; the ticked tasks;
7. the phone: directory (11 digit bytes, scene, tag, name), links, mail; the icons' remarks for each range; the icons'
   "something new" marks; the phone's; each link's page and flag; each message's flag;
8. the notebook's entries seen; the resources (as 64-bit doubles); items' own remarks; where the car was left on the
   driving map; the timers' further times;
9. the item being looked at and the scene its close-up returns to; the later phone's battery and signal, and its
   pictures (sent, subjects, width, height, pixels).

Each version reads every earlier one (fields added later take their defaults). Restoring re-enters the saved scene from
its beginning.

## The modern view

The game can be presented in two ways that never change how it plays. **Classic** draws the whole frame as the
original did. **Modern** draws the scene picture only; the platform shows the bar, the inventory, the text, the
replies and the questions itself, from a JSON description the engine gives every frame (`presentationFacts`: screen,
view, bar buttons and their state, items carried and held, the text and its kind, replies, the question asked, whether
typing is wanted), and acts through `pressBarButton`, `takeItem`, `choose` and `answerQuestion`. See
[input-and-presentation.md](input-and-presentation.md).
