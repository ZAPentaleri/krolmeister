# krolmeister-engine

The Krolmeister engine, for contributors: the state of every game and every part, how the engine is laid out, built and
tested. It is a portable C++ core, with a client around it for Android (Kotlin), Windows and the browser (WebAssembly);
the clients are in [krolmeister-emu](../krolmeister-emu), beside this folder. The project's design principles are in the
repository's [README.md](../README.md); how to use each part is in [docs/README.md](../docs/README.md).

## Games

Every Nancy Drew game Krolmeister supports, mainline and Dossier. **Runs**: the game is nominally supported — there is
good confidence a complete game could be played from start to finish: nothing known is unbuilt (records, puzzles,
interface, managers, scripts) and no question about the game or its engine is open or unconfirmed. Starting, entering
scenes or navigating without crashing is not enough. A title is nominal only when
`tools/certify.py TITLE` lists nothing for it but differences recorded as known in `OPEN_QUESTIONS.md`. **Playable**:
the project's self-play tools have played it from a new game to the credits, every puzzle by play, and the run went
again the same way. **Human-confirmed**: a person has played it through with no significant bugs. A person's
play-through is marked only by that person.

| # | Game | Year | State of play | Runs | Playable | Human-confirmed |
|---|---|---|---|:---:|:---:|:---:|
| 1 | Secrets Can Kill | 1998 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| 2 | Stay Tuned for Danger | 1999 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| 3 | Message in a Haunted Mansion | 2000 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; replayed to the credits on 0.35.15, recorded again after 0.35.13's pointer fixes | ☑ | ☑ | ☐ |
| 4 | Treasure in the Royal Tower | 2001 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; replayed to the credits on 0.35.15, recorded again after 0.35.13's pointer fixes | ☑ | ☑ | ☐ |
| 5 | The Final Scene | 2001 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; replayed to the credits on 0.35.15, recorded again after 0.35.13's pointer fixes | ☑ | ☑ | ☐ |
| 6 | Secret of the Scarlet Hand | 2002 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; replayed to the credits on 0.35.15, recorded again after 0.35.13's pointer fixes | ☑ | ☑ | ☐ |
| 7 | Ghost Dogs of Moon Lake | 2002 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; replayed to the credits on 0.35.15, recorded again after 0.35.13's pointer fixes | ☑ | ☑ | ☐ |
| 8 | The Haunted Carousel | 2003 | Not nominal: one open question (the notebook list page's entry marks; see `OPEN_QUESTIONS.md`); the smoke floor passes on 0.35.15; played to the credits; replayed to the credits on 0.35.15, recorded again after 0.35.13's pointer fixes | ☐ | ☑ | ☐ |
| 9 | Danger on Deception Island | 2003 | Not nominal: one open question (the notebook list page's entry marks; see `OPEN_QUESTIONS.md`); the smoke floor passes on 0.35.15; played to the credits; replayed to the credits on 0.35.15, recorded again after 0.35.13's pointer fixes | ☐ | ☑ | ☐ |
| 10 | The Secret of Shadow Ranch | 2004 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.13 | ☑ | ☑ | ☐ |
| 11 | Curse of Blackmoor Manor | 2004 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.13 | ☑ | ☑ | ☐ |
| 12 | Secret of the Old Clock | 2005 | Not nominal: one open question (conversation picture lines; see `OPEN_QUESTIONS.md`); the smoke floor passes on 0.35.15; played to the credits on an earlier build; to be replayed on a recent release | ☐ | ☑ | ☐ |
| 13 | Last Train to Blue Moon Canyon | 2005 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; its recording goes astray early since 0.35.9 and is to be recorded again | ☑ | ☑ | ☐ |
| 14 | Danger by Design | 2006 | Not nominal: one open question (the time between conversation sounds; see `OPEN_QUESTIONS.md`); the smoke floor passes on 0.35.15; played to the credits on an earlier build; to be replayed on a recent release | ☐ | ☑ | ☐ |
| 15 | The Creature of Kapu Cave | 2006 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits on an earlier build; to be replayed on a recent release | ☑ | ☑ | ☐ |
| 16 | The White Wolf of Icicle Creek | 2007 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| 17 | Legend of the Crystal Skull | 2007 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| 18 | The Phantom of Venice | 2008 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| 19 | The Haunting of Castle Malloy | 2008 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits on an earlier build; its recording clicks on the moor before Nancy has moved, which the original does not allow, and is to be recorded again | ☑ | ☑ | ☐ |
| 20 | Ransom of the Seven Ships | 2009 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| 21 | Warnings at Waverly Academy | 2009 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| 22 | Trail of the Twister | 2010 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| 23 | Shadow at the Water's Edge | 2010 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| 24 | The Captive Curse | 2011 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| 25 | Alibi in Ashes | 2011 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| 26 | Tomb of the Lost Queen | 2012 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| 27 | The Deadly Device | 2012 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits on an earlier build; to be replayed on a recent release | ☑ | ☑ | ☐ |
| 28 | Ghost of Thornton Hall | 2013 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed on 0.35.2; being replayed after 0.35.13 made turning at a room's edge match the original | ☑ | ☑ | ☐ |
| 29 | The Silent Spy | 2013 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed on 0.35.2; being replayed after 0.35.13 made turning at a room's edge match the original | ☑ | ☑ | ☐ |
| 30 | The Shattered Medallion | 2014 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed on 0.35.2; being replayed after 0.35.13 made turning at a room's edge match the original | ☑ | ☑ | ☐ |
| 31 | Labyrinth of Lies | 2014 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed on 0.35.2; being replayed after 0.35.13 made turning at a room's edge match the original | ☑ | ☑ | ☐ |
| 32 | Sea of Darkness | 2015 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; its recording goes astray on recent builds (issue #97) | ☑ | ☑ | ☐ |
| 01R | Secrets Can Kill Remastered | 2010 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| D01 | Dossier: Lights, Camera, Curses! | 2008 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |
| D02 | Dossier: Resorting to Danger! | 2009 | Nominal: `tools/certify.py` lists nothing and the smoke floor passes on 0.35.15; played to the credits; last replayed the same way on 0.35.2 | ☑ | ☑ | ☐ |

**The smoke floor**: a title is nominal only when `tools/certify.py TITLE` prints nothing **and** it passes the smoke
floor on the current build: quick automated checks of simple, obvious things every game has (boot, the pointer drawn as
its shape and changing over a hotspot, menu and options text, captions of the first words and of each caption-making
record kind, the first conversation, animation without dropped frames, sound, save and load, typing with Shift), so that
a first human play meets no major obvious defect. `tools/smoke_floor.py TITLE` runs the engine layer (krolrun or
krollua, fixed seed, tools built with KROL_TEST_TOOLS) and writes `krolmeister-data/keep/smoke/TITLE.json` (see [Where
things are](../docs/testing.md#where-things-are)); certify reads it and lists `[smoke]` for a missing result, an item
failed or not automated ("todo"), or a result made on other engine code than the current tree. The client layer
(`tests/client_harness/smoke_clients.py PLATFORM`, one script per engine family: pointer visible, keys with Shift, pause
and resume) writes `krolmeister-data/keep/smoke/clients-PLATFORM.json`. The marks above take the floor into account.

## Status

The engine is two engines: Sikes, the chunk engine, which runs the games of chunk scripts, and Christensen, the scripted
engine, which runs the scripted games. The full specification of what it emulates is in
[docs/spec/](../docs/spec/README.md). The rows below describe the chunk engine as Curse of Blackmoor Manor (game 11)
shows it.

| Area | State |
|---|---|
| Game packages (uncompressed ZIP, ZIP64, manifest) | Working |
| CIF trees, hashed (versions 2.0 to 2.3) and flat; standalone CIF files; LZSS | Working |
| Images: PNG, TGA, bare 16/24/32-bit pixels | Working |
| HIS sound: PCM and Ogg Vorbis, and the earliest "Her Interactive Sound" form | Working |
| AVF video 2.0, including patch frames | Working |
| Bink video and its sound tracks (revision i, as every game has it) | Working, by the engine's own decoder (`core/src/media/bink1.cpp`), with no other library. Compared with FFmpeg's decoder on 786 videos of all 25 games (pictures equal byte for byte) and 145 sound tracks (never more than one step apart), and with the original's pictures on a sample (within 7 of 255) |
| Bink 2 video, revisions f and g (The Silent Spy, Labyrinth of Lies) | Decoding, by the engine's own decoder (`core/src/media/bink2.cpp`). Compared with the original's pictures on a sample: first frames agree to a small fraction of a level of 255; moving frames are about half a level off on average in revision f and a third in revision g. See `OPEN_QUESTIONS.md` for what is not settled |
| Chunk scripts | Scenes, navigation, flags, values, timers, sounds, overlays, movies and conversations run |
| Mechanics by name | The engine finds each record's mechanic by the name the package gives for its type number; it holds no type numbers. A name it lacks is skipped and logged |
| Bitmap fonts, captions, reply choices | Working |
| Inventory: the pop-up with the game's own art, taking an item in hand, using it on things, putting it away, items that open a close-up | Working |
| Saving and resuming: the app saves when the game leaves the screen; the game's own menu offers Continue Game and New Game | Working. One save per game; resuming re-enters the scene from its start |
| Video clips that follow one another | Working: a clip that leads to another scene holds its last frame until that scene has drawn, so the still picture behind never shows between clips; and while such a clip plays, the next scene's clip is opened and its sound decoded on another thread, so the join does not stall. Checked by picture on the arrival sequence (scenes 4803 to 4808); not compared with the original |
| The game's pointer | Working: the shapes and their hot spots are read from the boot data, the engine picks one each tick from what is under the pointer (plain or lit over something usable, the exit arrows a hotspot asks for, the arrow over the frame, the held item) and draws it. Which shape the original shows at the turning edges of a wide view is assumed (the left and right arrows). Not compared with the original |
| On-screen controls for touch; mouse and keyboard | Working on the emulator: see [Controls](#controls). How it feels in the hand is untested, and so are a real mouse's hover and right button (the emulator's injected mouse arrives as a finger) |
| The game's menu and help screens | Working. The bar's MENU button opens the game's own menu, drawn from the boot data, with buttons that light under the pointer; New Game, Load & Save Game, Continue Game, Second Chance, Game Setup, Help, Credits and Exit Game work (Exit Game closes the game in the app); Game Setup has the three sliders for voice, music and effects loudness (each plays the game's trial sound when let go), closed captioning (which, as in the original, turns the writing-out of spoken sounds and of what is said in conversations on or off; the replies to choose from always show) and auto move (with it on, as in the original, the view turns when the pointer rests at a turning edge; with it off the button must be held there). They start at the values in the game's own settings file as it was on the disc, and the app keeps the player's choices between runs, for each game apart; the help page's Done button goes back to where it was opened from, and the credits scroll over their background until a click. Load & Save Game opens the game's own screen: a name is typed (the keyboard comes up when the name's row is clicked), Save keeps the game under that name, a click on a saved game picks it and Load brings it back; the game's arrows turn the list a page at a time (eight saved games on the first page, nine on each after it, 35 in all, newest first). As in the original, the game asks first, with its own Yes, No and Cancel dialogs, before a saved game is replaced, before a game that has not been saved is given up for a new or a loaded one, and before leaving such a game from the menu. These behaviors match the original's. Named saves go through a store the platform supplies (the Android app keeps one file for each in its own storage; without a store they last only while the program runs). Second Chance is lit once the game has passed one of its save points and takes the game back to the last one; it is kept in the same store, so it outlasts the app being closed. Losing the game brings the menu up with nothing to continue; winning shows the credits and then the menu. More Nancy Drew shows the game's own pages, which are scenes of the game (8000 to 8011 in game 11) begun at the scene the boot data names and ended by the "go to main menu" record; as in the original, a game under way is kept aside meanwhile and is as it was when the menu comes back. On the Load & Save screen a page arrow with no page to turn to is not shown, and Save is shown only on the first page. The game stands still behind a screen and its sounds wait where they were; the menu and the credits play their own music. A game opens at this menu: Continue Game is enabled when there is a saved game or one under way, and nothing is saved until a game has been begun. Tried by hand on the emulator; not compared with the original |
| The bar's icons | Working: the records that control them are run, so the toolbox, notebook and phone icons are switched off where the game says (for a range of scenes, or everywhere) and show their switched-off look, and they light under the pointer and when pressed, with the game's own art. As in the original, an icon lights when there is something new behind it (an item; a journal entry or a task; a number, a message or a link) until that has been looked at, and a click on an icon that is switched off gets the remark its record names, or none. Kept in saved games. Not compared with the original |
| The notebook | Working: the notebook icon builds the journal and the task list from the story so far, by reading through the chain of scenes the game keeps for the purpose (their records each add an entry if its conditions hold), and shows the game's own pop-up over the scene: two tabs with their headings, the list in the game's handwriting font, a scroll slider, and a close button. Tasks carry a checkbox; clicking a task ticks it if the game counts it done and Nancy says one of three lines either way. Above the junior level, where the notebook's data asks for it (Curse of Blackmoor Manor and Secret of the Old Clock do), the task list is one line of the game's saying that none is needed. Ticks are kept in saved games. Changes of font and underlining marked inside the text are followed, as in the original. As in the original, the newest entry is listed first, the entries follow one another with the empty line their own text ends with, and the notebook's icon lights when there is a new journal entry or task until its tab has been looked at. Not compared with the original |
| The phone | Calls and the web side work. A call the game itself puts through (the phone ringing by itself) brings the phone up at the moment of picking up, with the pick-up sound, and connects to the call's scene, as in the original. Each step of a call lasts as long as its sound (the ringing tone, the pick-up, the "dial again" voice), and the phone goes away when a call connects, as in the original. The phone is a class of its own (`core/src/chunk/phone.cpp`), shared by every game that has one. Its bar icon shows the game's own phone over the scene: home screen, keypad with a tone for each key, and a directory. Digits are typed as in the original: a number starting with 1 wants eleven digits and any other seven, and when enough are in the call is placed; the call button places it sooner. A number in the phone's table rings and leads to that person's scene, and the record that ends a call comes back to where the phone was used; any other number gets the "dial again" voice. The table starts with the numbers in the boot data and is added to by the game's records; it is kept in saved games. Not confirmed against the original: how the directory is worked (here, click a name, then the call button; the original's way of stepping through it with two of the phone's buttons is not built). The directory lists what the original lists: entries marked to show always, and entries tied to an event flag while that flag is set. The web button leads to the game's online menu: e-mail (a list of the messages received, each opening on the tall screen) and the browser (its first page, a search list of the links found so far, and each link's page with its picture), with the game's own back, home and scroll buttons; the records that add links and messages are run, and both are kept in saved games. A scroll arrow moves a page as far as the original does (a line and a quarter, plus a tenth of the page's length). As in the original, a link opens the page its record numbers and sets the event flag its record names, and the newest message is listed first. In this game the phone has no no-signal or battery states and no help page. As in the original, a message picked from the list shows its opened envelope for a moment before it opens. The phone's icon lights when there is a new number, message or link, until its list has been looked at. Not compared with the original |
| Story-dependent replies and goodbye lines (games 1 to 11) | Working where the package carries the game program: the engine interprets the original machine code of its reply routines (`core/src/chunk/exelogic.cpp`). Checked on the disc executables of Secrets Can Kill and Curse of Blackmoor Manor: every reply in the reference project's tables (46 and 145) is offered when its conditions are met and withheld when one is reversed, and every routine runs to the end. `krolreplies <package> --program <scenarios>` runs this check without starting the game |
| Text panels and scrolling text (notes, signs, the laptop's pages) | Working, drawn with the game's fonts. Colored and highlighted text is shown plain |
| The light around the pointer in dark scenes | Working. On a touch screen the light stays where the finger last was. Not compared with the original |
| Puzzles | Every kind built; see [Puzzles](#puzzles) below and [docs/puzzles.md](docs/puzzles.md) |
| Typed text | Working. While a puzzle waits for text the on-screen keyboard is shown, and the picture slides up if the keyboard would cover the text, or shrinks to fit above it when the whole picture is needed (the typing test). Checked on the emulator with both |
| Dragging | Records can take hold of a press and follow it until release. The jigsaw uses it, so a piece can be dragged with a finger as well as picked up and put down with two clicks |
| Skipping an unsupported puzzle | When the player reaches a puzzle the engine cannot run, a dialog offers **Skip the puzzle** (the game carries on as if it had been solved) and **Leave it for now** |
| Timer control | Working, emulating the original's behavior. A record can clear a timer, start or hold it, move its time on or back, or give it a time at which it sets event flags, plays a sound and shows a line of text (gated by closed captioning, as in the original), after which the timer is cleared or goes on counting. Curse of Blackmoor Manor uses this for the jigsaw's countdown. Timers and what they are waiting to do are kept in saved games |
| Screen effects | Working, emulating the original's behavior: a fade to black that rests there, a cross-fade from the picture showing to the next one drawn (the next scene), and a fade through black to the next picture, each over the time its record gives and along the original's own curve. As in the original the game stands still while the picture is moving. A cross-fade or a fade through black is asked for by a record of a scene and plays when that scene is left; a plain fade to black plays at once. |
| Random movies | Working, emulating the original's behavior: short clips strung together by chance, each naming the clips that may follow it with a weight, and a weight for resting on its last frame for a random time. A control record stops one, holds it or lets it go on, and may set a flag and change scene. Curse of Blackmoor Manor uses this for the parrot and for one character |
| Interactive videos | Working, emulating the original's behavior: places to click that follow a playing clip frame by frame, listed in a file beside the scripts, with an optional "missed" area that is the rest of the picture. The record gives the flags and pointer shapes |
| Idle characters (secondary video) | Working. One clip in three parts: a loop, a part played while the pointer is over the character, and a run backward to the loop when it leaves; a click leads to another scene. The frame stepping emulates the original's; the record's layout follows the reference and fits the data |
| The library's order | By each package's canonical number (`game.canonical` in its manifest: `11`, `D01`). The number is shown in a column of its own before the title, with `#` before a main-series number and without the zeros it begins with (`#11`, `#1`), and with a period after any other number's letter (`D.1`). Titles from packages without one come first, by name |

## Saved games

Krolmeister's saved games are in its own format: the original games cannot open them, and Krolmeister does not open the
originals' `.SAV` files. Krolmeister's save format can change between versions.

## Open questions

Everything built on a guess and not confirmed against an original game is summarized in
[OPEN_QUESTIONS.md](../OPEN_QUESTIONS.md).

## Puzzles

Each puzzle is a general mechanic that takes everything from its record in the game data. The table lists the mechanics
of Curse of Blackmoor Manor; every mechanic of every game is in [docs/puzzles.md](docs/puzzles.md). "Compared" means its
behavior has been checked side by side with the original game; otherwise it is unverified, however well it tests.

| Record type | Mechanic | Scenes in Curse of Blackmoor Manor | State | Compared |
|---|---|---|---|---|
| 209 | Turning spindles (the word locks) | 11 | Built. None has linked spindles or the solved animation, so those paths are untested | No |
| 119 | Ordering (zodiac panel, rune lock) | 2 | Built. | No |
| 224 | Grid keypad (the card game's code entry) | 2 | Built to emulate the original: a right code reaches the accepted scene; a wrong code brings the keys up, and Enter with nothing entered reaches the rejected scene. | No |
| 208 | Piano keys (stair lock) | 2 | Built. The per-key release sounds in the record are not used; their purpose is not established | No |
| 214 | Keypad in stages (alchemy test) | 1 | Built. | No |
| 118 | Password (Alan's computer) | 1 | Built to emulate the original's behavior step for step; see `docs/puzzles.md`. Where the text sits in its field is not established | No |
| 238 | Memory (the constellation cards) | 1 | Built to emulate the original's behavior step for step, including its limit on tries and its losing outcome; see `docs/puzzles.md`. Several pages and spoken remarks are built but this game does not use them, so they are untested | No |
| 245 | Typing test (balloons) | 2 | Built to emulate the original's behavior step for step; see `docs/puzzles.md`. One case the original leaves undefined is filled in | No |
| 218 | Bul (the board game) | 1 | Built to emulate the original's turn handling, opponent and spoken lines; see `docs/puzzles.md`. The layout of spare and captured pieces follows the reference. | No |
| 211 | Collision (the sliding stones) | 2 | Built to emulate the original's behavior step for step; see `docs/puzzles.md`. | No |
| 228 | Matching (the glyph game) | 2 | Built with the original's rules, timings and text placing; the list on its score screen does not line up with its labels and needs the comparison. Its end-of-round words and time pattern come from the packaged game program. See `docs/puzzles.md`. | No |
| 246 | Card game (the automaton's, and Jane's) | 3 | Built with the original's rules and order; see `docs/puzzles.md`. Cards changing hands (the delivering hand, the flips, the pressed buttons, the end blink) follow the original, stage by stage. | No |
| 234 | Jigsaw | 3 | Built to emulate the original's behavior step for step; see `docs/puzzles.md`. | No |
| 235 | Arranging things in an area (the planter, the cake) | 2 | Built to emulate the original's behavior step for step; see `docs/puzzles.md`. | No |
| 170 | Alarm clock | 1 | Built to emulate the original's behavior step for step; see `docs/puzzles.md`. The engine's clock has no day count, so setting an earlier hour does not move to the next day | No |

## Skipping unsupported puzzles

The package says which mechanics are puzzles and, for each, where its record keeps the outcome for solving it and for
leaving it (a scene to go to and a flag to set). For a puzzle whose mechanic the engine lacks, the engine shows the
dialog and applies whichever outcome the player picks. If the record has no known place for the leaving outcome, leaving
returns to the scene the player came from.

- Skipping sets only the one flag stored with the solved outcome. If the real puzzle would have changed other state on
  the way (items used, values set), that does not happen.
- Which stored outcome means "solved" is inferred from the data for the unbuilt mechanics, not confirmed against the
  original.
- The engine does not know the layout of a record it cannot run, so it finds the record's conditions by their shape at
  the end of the record. This is a best effort and could misjudge when such a puzzle is active.
- The dialog reuses the conversation text panel. It is not styled for the game's design era.

## Controls

The games expect a mouse and, in places, a keyboard. The engine sees only that: a pointer with two buttons, and keys.
Everything about touch is translated into it by `core/src/input/touch.cpp`, which has no platform code.

| On a touch screen | What the game sees |
|---|---|
| Tap the picture | The pointer jumps there and left-clicks |
| Press the picture, move, lift | A drag with the left button held |
| Two fingers on the picture together, then lift | A right click midway between them |
| A finger on the steering pad | The pointer moves with no button held, so the finger is never over what it points at |
| A finger on a mouse button | That button is held for as long as the finger is down; steer with the other hand to drag |

The steering pad sits in one bottom corner and the two mouse buttons in the other. While a game follows the pointer from
side to side (the lock-picking game of Lights, Camera, Curses does), a **pointer slider** shows above the pad: it is as
tall as the row of buttons under it, its track stands for the width the game's piece can move over, and it goes away
when the game stops asking. Three small buttons above the pad switch how it steers, at any time: a **trackpad** (the
pointer moves as far as the finger does, from wherever it was), an **absolute pad** (the pad stands for the whole
picture, and a dot shows where the pointer is), or a **thumbstick** (the further the knob is pushed, the faster the
pointer travels). The first finger to land owns the pointer until it lifts.

The game's own pointer is drawn while it is in use and for a set time afterward, from one second to forever.

The other buttons are the app's: pause, settings, swap sides, keyboard, and the four arrow keys as a D-pad. The keyboard
button and the D-pad show when the game is asking for them or when the package says the game uses them at all (the
manifest's `controls` section, written by the packager per form of the game's data); each can also be set to always or
never.

**Placement.** Controls are placed against a description of the screen (`ScreenLayout` in `Controls.kt`): the areas
showing game content, each with the game pixels it stands for, and the areas left free. A control goes in free space if
there is enough at its corner, and is otherwise drawn over the content, see-through and with a broken outline, fading
when left alone. How the controls look comes from a theme (`ControlsTheme`), with one look for docked controls and one
for floating ones; there is one neutral theme.

Over a 4:3 screen there are no bars, so the floating controls cover the corners of the picture, including the game's own
MENU and HELP buttons at the bottom. Swapping sides or hiding the pad in settings uncovers them.

**Settings** (from the library screen or the in-game button): how long the pointer stays; the pad's starting mode,
trackpad speed, thumbstick top speed and side; the floating controls' least and greatest solidity and the time before
they fade; and whether the pad with its mouse buttons, the D-pad and the keyboard button show.

**A real mouse and keyboard** are passed to the engine as themselves: movement with no button is hovering, the left and
right buttons are the game's, the system's arrow is hidden over the picture so only the game's shows, and the hardware
arrow keys and typed characters reach the game. While a mouse is in use the pad and mouse buttons step aside.

The alarm clock follows the pointer as the original does (it notes the button under the pointer as it moves). Whether
the sliding stones show a different pointer over the side of a stone that can be pushed has not been confirmed against
the original.

## The automatic player

`krolrun` can play a game by itself: the script line `explore SECONDS [SEED [SCENE...]]` runs for that many seconds of
real time (for the scenes named, it also reports the hours at which it stood in them). The player knows nothing of the
game. It clicks live hotspots, picks replies in conversations, waits, turns a view that turns, takes carried items in
hand (first those that something in the scene is waiting for), and, when the phone comes up, rings one of the numbers it
has or puts the phone away. Every new state of the game it reaches (scene, flags, items, hour of the player's clock) is
kept with the way there.

How it chooses:

- Which kept state to go back to: the one whose contents are rarest among all kept states (a scene few of them are in, a
  flag few have set, a scene at an hour it has seldom been seen at), less for each time it has been tried already and
  much less if trying it ended outside the game.
- Which kept state to go back to, further: it plans. From the facts described below it works out, every 150 tries, the
  least that still has to happen for the game to be won, and gives up to twelve times the weight to kept states that
  stand in a scene where one of the plan's next steps can be taken, the more the more of what that step needs they have.
- The plan knows the hours: a step whose record waits for a time of day (someone who answers the door only in the
  afternoon) counts only for kept states at such an hour. When a next step is waiting for an hour, states that have what
  it needs are favored where the clock can be moved (a place where ending a puzzle as solved was seen to move it) and
  wherever the hour is already right.
- What to do there: whatever has been done least often in that scene at that hour.

While it plays, nothing is drawn, no clip frames are decoded, and every sound is replaced by a silent one of the same
length (decoded once). That makes the game run between sixty and a hundred and fifty times faster than life.

It cannot solve puzzles, so now and then it ends a running puzzle as if it had just been solved, through a hook that
exists only for tests (the script line `solve` does the same). The alarm clock's hook sets a random hour.

When it stops it prints how many steps of the plan are left and which come next, how many states and scenes it reached
(scenes only passed through are counted), the flags it saw set and the items it held, where tries ended outside the
game, and every line of the engine's log that tells of something the engine could not do (with the scene). It writes two
files in the output folder: `explore-path.txt`, the way to the state that got furthest, as a script (it uses the script
line `settle`, which lets the game run on while there is nothing to click or answer); and `explore-wants.txt`, every
condition that kept a record from running in the states it kept, with the scenes.

### Watching it play

The automatic player can also be watched, on an Android emulator. The debug build of the app has a test-only start,
given from the computer, that hands a new game to the player: the picture is drawn as it goes (about thirty pictures a
second, with the game running on in between), there is no sound, no saved game is read or written, and a line across the
top of the screen gives the game time played, the real time, the speed, the scene, the tries, the states kept, the
scenes reached, how much of the plan is done, and the problems logged. It is not in the app's menus and a release build
ignores it.

`python ../krolmeister-emu/tests/watch_run.py <apk> <text in the package's name> <seconds> [seed [tries]] [--out
folder]` does the whole thing: installs the build, turns the emulator on its side so that its window shows the game the
right way up, says aloud that a run is starting, starts it, prints the status line now and then, and at the end fetches
what the player found (the same report and files as `krolrun` writes), stops the app and turns the emulator upright
again. The package must already be in the app's library on the emulator.

A watched run takes the same steps as a hidden one with the same seed. That can be checked: the script line
`explore-tries N` before `explore` stops the player after N tries and writes every step to `explore-trace.txt`, the
watched run does the same when given a number of tries, and the two files should be alike. (`explore-drawn on` makes
`krolrun` itself draw as a watched run does.) A watched run is slower, since pictures, clips and sounds are really read:
about a sixth of the hidden speed on the emulator.

The player's code is in `core/src/testaids/explorer.h`, used by `krolrun` and by the app's bridge.

### Facts for planning

The script line `facts` writes `facts.txt`: one line for every record of every scene, with the conditions it waits for
and what it can bring about (a change of scene, a flag set, an item given, the game won), as the engine itself reads
them. Conversations include the replies and goodbyes that the game's program adds. Those are decided by the game's own
program, which the player's package carries, so they are found by running its routines on some thousands of made-up
states: a reply's conditions are taken to be what all the states it was offered in had in common, among the flags and
items the routine looked at. A reply that needs one thing or another shows neither. A condition on the player's clock is
written with its hours. A flag is written as 1 set and 0 clear in every game (games 1 and 2 hold 2 and 1). Game 1's map
screen, opened from the frame's map button or a scene's map record, is written as lines of its own (the scenes that open
it, the night's flags, and where each place leads by day and by night), and a drive goes that way with the line `map
PLACE RECORD`. A drive may be given a goal (`drive SECONDS SEED GOAL`, a scene, flag or item such as s1500, f2155 or
i7); several such drives in one script make one way. Some kinds of record do not report what they do: the idle-character
and interactive videos, the timers, the losing outcomes of puzzles and "go back to the scene before" do not.

Together with the automatic player's report, this is enough to work out what still stands between the player and the end
of the game, and in what order.

When a `drive` ends with no plan to the win, `krolrun` writes `frontier.txt` to the output folder: walking back from the
win, the unreached things nearest to what is reached, each with the conditions blocking it. Test builds only (it is in
`core/src/testaids/explorer.h`, which is not compiled into a distributed build).

## Watching a test on the emulator

Most tests here show nothing on the emulator's screen. When the app itself is driven on the emulator,
`../krolmeister-emu/tests/announce.py` says so aloud on the computer running the test, so that someone can turn to the
screen and watch: `python ../krolmeister-emu/tests/announce.py start "New game, then the arrival clips"` before, and
`python ../krolmeister-emu/tests/announce.py end "Finished"` after. A rising tone and a computer voice mark the start, a
falling tone and the voice the end. It uses the speech that comes with Windows and picks an English voice if one is
installed.

**Checks in the clients themselves.** `python -m client_harness CLIENT SCRIPT` (from `../krolmeister-emu/tests/`) drives
the Windows client, the browser page (headless Edge) or the Android app on the emulator with one script format (clicks,
keys, the wheel, shots, expected log lines, the window's focus), with a given build and package, and keeps the client's
log and pictures in `krolmeister-data/temp/harness/RUN`; it announces runs on the screen itself. See [the client harness
README](../krolmeister-emu/tests/client_harness/README.md).

## Layout

```text
core/                 portable engine core; no platform's code
  src/base/           byte sources (bytes.h), json, the shared random ranges, the platforms' file access
  src/archive/        CIF trees, LZSS, zip, the .krolpkg package
  src/media/          images, sound and AVF (media.cpp), the two Bink decoders, the Vorbis unit
  src/game/           what both engines use: sound mixing, awards, the record reader, drawing, resources, typefaces
  src/chunk/          the Sikes engine (games 1 to 18 and the earliest form of the engine): class Engine, its boot data, outlines, text, the phone
  src/chunk/engine/   the Engine's own sources, one file per subject (engine*.cpp)
  src/chunk/records/  the action records, one file per kind (records*.cpp)
  src/chunk/puzzles/  the puzzles, one file for each kind (telephone, locks, word_puzzles, sorting, pieces, drawing,
                      board_games, mazes, skill_games, courses, devices, scene_areas, build, turning, raycast_maze;
                      unbuilt_puzzle.cpp the stand-in for a puzzle not built), their shared base and helpers
                      (puzzle.h) and their zones
  src/lua/            the Christensen engine: luagame.cpp, luagame_api.cpp (the functions given to Lua), physics.cpp,
                      krolmath (the shared math), ltable_numbers.c (the interpreter's tables, with a game's number
                      hash), and the engine's own Lua in parts, joined in order at build time (prelude/, and games
                      26 to 32's manager framework, framework/); features.def, the
                      features and layouts a title may have (the Sikes engine's: chunk/features.def)
  src/testaids/       test-only code: the content survey's counters, the automatic player, the engine's query aids,
                      the records', puzzles' and phone's test aids (*.inc, included at their sources' ends, built
                      only in a build for tests, KROL_TEST_TOOLS: see query.h), the tools' load check and PNG
                      writer
  src/input/          touch translated into a mouse and keys
  src/neo/            NEO, the engine for new games (KROL_NEO): neogame.cpp, its models, panoramas, physics and
                      voices (babble), and its runtime's Lua in parts, joined in order at build time (runtime/)
  src/client/         opening a game, the same in every client, with whichever engines the flavor has (opening.h)
  tools/               the command-line test tools, built only with KROL_TEST_TOOLS (tools/build_test_tools.py):
  tools/krolassets.cpp  command-line check of the asset pipeline
  tools/kroltouch.cpp  command-line check of the touch-to-pointer translation
  tools/krolreplies.cpp  command-line checks of the reply logic (games 1 to 11)
  tools/tool_common.h  what those three share
  tools/krolrun.cpp   runs a Sikes-engine game without a screen from a script and saves pictures
  tools/krollua.cpp   the same for the scripted games: play, sweep, serve, replay
  tools/krolneo.cpp   a NEO game run without a screen from a script of clicks; its solver and the editor's link
  third_party/stb/    PNG, Ogg Vorbis and TrueType readers (public domain)
  third_party/fonts/  open typefaces that stand in for the Windows ones the scripted games ask for, each with its license
  third_party/lua/    Lua 5.1.5 (MIT license; see its COPYRIGHT), with marked changes so that it reads the games' compiled scripts and uses the shared math
  third_party/box2d/  Box2D 2.0.1 (zlib license), with marked changes for the shared math
  third_party/fdlibm/ FDLIBM 5.3 (Sun's notice), the math every platform shares
tests/                tests worked out from each game's own data: puzzle scripts, link tests, scene sweeps, save
                      fidelity, the planner's route to the credits (docs/testing.md); and the NEO test games
                      (neo-sample, neo-kit)
tools/                build_test_tools.py (the build for tests); the checks of a title: certify.py, the smoke floor
                      (smoke_floor.py, smoke_chunk.py, smoke_lua.py, smoke_common.py), load_check.py, start_check.py,
                      name_check.py, puzzle_check.py, long_session.py (docs/testing.md); NEO's tools for making and
                      shipping games (neo_art.py, neo_space_art.py, neo_lines.py, neo_pack.py, neo_export.py,
                      neo_upgrade_check.py); spec_layouts.py and spec_scripted.py, which write the generated chapters
                      of docs/spec/ from the engine's code (with spec_common.py, the writing they share);
                      rules_check.py, the repository's wording and naming rules checked over every tracked file; and
                      workspace.py, where the things never committed are kept
docs/puzzles.md       every puzzle mechanic: its forms, the games that use it, its behavior, what to compare with the original
```

In `../krolmeister-emu`, the clients:

```text
platforms/android/    the Android application: the whole Gradle project
  app/src/main/cpp/     JNI bridge: the only place the core meets Android
  app/src/main/kotlin/  library screen, game screen, settings and debug browser
platforms/windows/    the Windows client (krolwin.cpp) and build.cmd, which with --test-tools makes the build for tests
platforms/linux/      the Linux client (krollinux.cpp) and build.sh
platforms/desktop/    what the Windows and Linux clients share: settings, saved games, a game being played (desktop.cpp)
platforms/web/        the browser client (shell/) and the container build, which with KROL_TEST_TOOLS=1 makes the
                      test tools for Node
tests/                client_harness (checks in the clients themselves), announce.py, watch_run.py, emulator_turn.py,
                      web_try.mjs
tools/                build_clients.py (every client, one version), arrange_builds.py, and the checks of the builds
                      it runs: check_no_authoring.py (no authoring aids in a client for players) and check_flavors.py
                      (a flavor holds its own engines and no others)
version.properties    the version, shared by every platform
```

The core reaches files only through `krol::Reader` and has no dependency on the app. `platform_posix.cpp` is the one
file a non-POSIX port would replace.

## Building

Clients are built only through one script, from `../krolmeister-emu`:

```sh
python tools/build_clients.py android web windows linux
```

It raises the shared version (`version.properties` there) once, builds each client named, and writes them to
`../../builds/` as `Krolmeister-X.Y.Z-android.apk` (the signed release), `Krolmeister-X.Y.Z-web.html`,
`Krolmeister-X.Y.Z-windows.exe` and `Krolmeister-X.Y.Z-linux`, and the other builds the same way (`android-neo`, `web-site`, `web-authoring`,
`windows-neo`). Name only the clients a change touches; a change to the core touches them all. `--links` prints where
the latest of each is. Do not build the app with `gradlew assembleRelease` or `assembleDebug` by itself: the version
would be raised for one client alone.

`../../builds/<platform>/` holds the newest five versions of each client; older versions are moved into
`../../builds/<platform>/older/` by `../krolmeister-emu/tools/arrange_builds.py`, which `build_clients.py` runs after
every build (nothing is deleted).

The command-line test tools (`krolrun`, `krollua`, `krolassets`, `kroltouch`, `krolreplies`) and the engine's test aids
are only in the build for tests (CMake option `KROL_TEST_TOOLS`), never in a client. For this computer and for Node they
are built by `python tools/build_test_tools.py [windows] [web]`, into `../../build-dirs/windows/dist-tests/` and
`../../build-dirs/web/dist-tests/`; for a device, `gradlew buildCMakeDebug -PkrolTestTools=true` in
`../krolmeister-emu/platforms/android`, which leaves the version alone.

Requirements: Java 17 or later; Android SDK platform 37, NDK r30, CMake 4.1.2 (the app targets `arm64-v8a`, and `x86_64`
too in a build for tests or the emulator, `-PkrolTestTools=true` or `-PkrolEmulator=true`; minimum Android 9); Docker
with the `emscripten/emsdk:6.0.12` image (browser); Visual Studio Build Tools 2022 (Windows). The full guide is
[docs/engine.md](../docs/engine.md).

### The WebAssembly build

The same core also compiles to WebAssembly, for the browser client in `../krolmeister-emu/platforms/web/` and for the
test tools under Node. It is built in the Emscripten container.

```sh
docker run --rm -v "<the workspace, the folder holding the repository folder>:/work" emscripten/emsdk:6.0.12 bash /work/krolmeister/krolmeister-emu/platforms/web/build-in-container.sh
```

That writes `../../build-dirs/web/dist/`, the browser page. With `-e KROL_TEST_TOOLS=1` (`python
tools/build_test_tools.py web`) it writes instead `../../build-dirs/web/dist-tests/`: `krolrun`, `krollua`,
`krolassets`, `kroltouch` and `krolreplies` for Node, which read a package from the computer's own files.

State: the core builds with two small guarded changes (file reading, and no second thread for making clips ready). The
math the scripts and the physics use is the engine's own (FDLIBM), so a game goes the same way under Node as natively.

#### The browser page

`../krolmeister-emu/platforms/web/shell/` holds a page that plays a package in a browser: `index.html` and `page.js`
(the picture on a canvas, sound, the pointer, keys and typing), `worker.js` (the engine runs in a worker of the page),
and `krolweb.cpp` (the few functions the worker calls). The build puts them in `../../build-dirs/web/dist/` beside
`krolweb.js`, `krolweb.wasm` and `krolweb.data` (the stand-in typefaces).

```sh
python ../krolmeister-emu/platforms/web/serve.py
```

It serves the page to this computer only, at `http://127.0.0.1:8765/`; choose a `.krolpkg` file on the page. The package
is read where it lies (the worker mounts the file; it is not copied into memory and nothing is uploaded), and saved
games are kept in the browser's own storage for the page, a folder for each package's name.

The build also makes `../../build-dirs/web/dist/krolmeister.html`, the same page as one file (about 12 MB): the engine
with its WebAssembly inside, the worker, and the stand-in typefaces with their licenses (under "Typefaces and their
licenses" on its first screen). It opens from a disk by itself, with no server, and a package is chosen on it as on the
served page. Saved games are kept by the browser for the page (for the one-file page, for that file's place on the
disk), and can also be kept in a file of the player's: one file for each game, `NAME.krolsave`, the game's saved games
put together as text. Where the browser lets a page write files (Chrome, Edge), the player can give the page a folder of
games, and each game's file is then kept beside its package in that folder, or choose a file anywhere under any name;
the file is read when the game is opened and written as the game goes (each time its saved games change, checked every
five seconds and when the page is left). Where it does not (Firefox, Safari), the page offers loading such a file for
the next game and downloading the latest.

State: plays both kinds of game. A game of the chunk engine is shown with the game's own interface (the classic view);
where it has got to is kept as the page is left, so that its menu offers to continue next time, and its named saves are
kept in the same storage. The page shows every game in the classic view and is played with a keyboard and a mouse only:
no modern view and no touch controls. Its start screen has the Bonus Edition Content setting, for all games and for each
game opened before. The page has no control of its own to leave or pause a game, and no full-screen button.

### The Windows build

The same core builds for Windows with Microsoft's compiler, from Visual Studio Build Tools 2022 (its compiler, CMake and
Ninja; nothing else is needed):

```powershell
..\krolmeister-emu\platforms\windows\build.cmd [VERSION]
```

It leaves the Windows client, `Krolmeister.exe`, in `../../build-dirs/windows/dist/`. `build.cmd --test-tools` (`python
tools/build_test_tools.py`) makes the build for tests instead: the command-line tools (`krollua.exe`, `krolrun.exe`,
`krolassets.exe`, `kroltouch.exe`, `krolreplies.exe`) and a client with the test aids, in
`../../build-dirs/windows/dist-tests/`. If one of the programs is still in use (a test or a replay holding it), it says
so and stops with exit code 3 rather than leave an old copy in place. `../krolmeister-emu/tools/build_clients.py
windows` builds the client as `../../builds/windows/Krolmeister-X.Y.Z-windows.exe`;
`../krolmeister-emu/tools/build_clients.py windows --scratch FOLDER` makes a trial build at the current version, not
raised, with its build, its programs and the client all in FOLDER.

### The Linux build

The same core builds for Linux with GCC 9 or later (or Clang), CMake 3.16 or later and the X11 headers:

```sh
sh ../krolmeister-emu/platforms/linux/build.sh [VERSION]
```

It leaves the Linux client, `Krolmeister`, in `../../build-dirs/linux/dist/`: one program needing beside it only
`libX11` and `libXext`, its C++ library put inside it and its sound libraries (PulseAudio's, else ALSA's) looked for as
it runs. `../krolmeister-emu/tools/build_clients.py linux` builds it, on Windows in WSL, as
`../../builds/linux/Krolmeister-X.Y.Z-linux`, its build folders in the working data's `build-dirs/linux`;
`linux --scratch FOLDER` makes a trial build as for Windows. Built on an older system (Ubuntu 20.04 under WSL), it runs
on that one and later ones. The build for tests is not made for Linux.

**The same results everywhere.** The engine deals chance by its own rule (`core/src/base/random.h`) and gives the Lua
games a `math.random` and a math library of its own, all the same on every platform, so a seed or a recorded route goes
the same way natively, in the browser and on Android.

**The client** (the classic view, keyboard and mouse only). One program file, needing nothing beside it: the stand-in
typefaces are inside it as resources, one for each file under `core/third_party/fonts`, named for its path with every
character but a letter, a digit or `_` as `_` (the start of a game logs "typeface ... is missing" for any it does not
find). It opens on a plain Windows dialog: the games played before, "Open game package…", where the chosen game's saved
games go, Bonus Edition Content for the chosen game (as for all games, on or off), Settings… (full screen or a window,
the window's size, smoothing, sound, the game's pointer or the system's, the default place for saved games, Bonus
Edition Content in all games), Play and Close, and the version in small type. Saved games go by default into one file
beside the package, `NAME.krolsave`, in the browser client's format, so a game saved in one goes on in the other; any
other place and name can be chosen, for one game or for all. While a game is played its saves are worked on in
`%LOCALAPPDATA%\Krolmeister\work\`, and packed into the file whenever something new is in them and when the game is
left. Alt+Enter or F11 changes between full screen and a window. The client's settings are kept in
`%APPDATA%\Krolmeister\krolmeister.ini`. `Krolmeister.exe PACKAGE` goes straight into a game. For tests,
`Krolmeister.exe --play PACKAGE SECONDS --shot FILE.png [--saves FOLDER]` runs a game unseen for so long and keeps its
last picture (only in a build with the test tools, KROL_TEST_TOOLS; never in a client for players).

## Trying it

1. Make a package with `krolmeister-package` and copy it to the device.
2. In the app, choose **Add game package** and pick the file. The package is read in place and not copied.
3. Tap the game to play it.

Long-press a game in the library to remove it. If a package file is moved or deleted, the game is shown as missing and
can be located again. A package the engine cannot play can still be opened to browse its **Archives**, **Sounds** and
**Videos**. The guides to each client, in [docs/](../docs/README.md), say more.

## Testing the core on a device

`krolassets` decodes a spread of everything in a package and reports failures. It is built with the app for each ABI:

```sh
adb push ../../build-dirs/android/app/intermediates/cxx/Debug/<id>/obj/x86_64/krolassets /data/local/tmp/
adb push <game>.krolpkg /data/local/tmp/
adb shell /data/local/tmp/krolassets /data/local/tmp/<game>.krolpkg [--all] [--sample N]
```

`krollua` is the same kind of tool for the Lua games; its modes `serve` (driven by another program) and `replay` (a
recorded route checked line for line) and its environment settings (`KROL_SAVES`, `KROL_ROUTE`, `KROL_REPLAY_SCENES`,
`KROL_BONUS`, `KROL_PROFILE`) are described in [docs/engine.md](../docs/engine.md). `krollua <package> play <seconds>
<folder> [every-ms] [click X Y AT | move X Y AT | type TEXT - AT | key CODE - AT | goto SCENE FLAGS AT | auto - -
AT]...` plays the game unheard for that long, doing those things at those times, and saves its screen into the folder;
`krollua <package> sweep [seconds]` goes to every numbered scene in turn and prints what the log says of each. It looks
for the stand-in typefaces in a folder `fonts` beside where it is run (a copy of `core/third_party/fonts`), and keeps
players and saved games in the folder named by `KROL_SAVES`, if any. `auto - - AT` has the tool play by itself from that
time on, a click every two and a half seconds, and say in the log what it chose: it pairs the things of a room as the
game's own matching script lists them (the thing in the room, then its partner or tool), presses a button that sits in
front of everything or on a box of words, picks the reply a conversation's script will accept, leaves a screen of the
interface's by its one button, and takes the way on when a room has nothing left to pair. It reads all of this from the
game as it runs; nothing about any one room is written into it. A pairing the game turns down is tried again only after
the others. It plays the lock-picking game, reading the pattern wanted and the board from the game's own grids and
dropping each block on the column that needs it; changing a block of no use for one of those waiting. It plays the
smoothie game the same way (the bin of an ingredient a glass lacks, then the glass), quicker than its usual pace since
that game is against the clock, and takes the first choice of a box that asks something, such as trying a lost game
again. With no pair to make it opens a thing it has not opened, and failing that tries each way out of the room in turn.
It plays the data-mine game (each piece steered by its shade to where it leaves the fewest gaps, then dropped; a piece
changed for the one waiting if that fits better; pieces are not turned) and the memory game (by the pairs the game
itself lists, so it never guesses). Pairs tried equally often are taken in an order left to chance, so that a set of
pairs that is a code gets tried in every order. A set of keys as near as each other is pressed in the order the scene
made them. It plays the bombs game and its duels (each color's bombs and fuse dropped onto a rock of their own; a crate
dropped out of the way; in a duel, on the player's board, the left one). With `KROL_PROFILE` set, `krollua play` ends by
printing where the time went: the lines of script run most, and the seconds spent in each of the engine's own functions.
