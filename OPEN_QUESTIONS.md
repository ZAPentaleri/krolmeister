# Open questions

What has not been confirmed against the original games, and the known differences from them, for players and
contributors. Krolmeister aims to behave exactly as the original games did; where a behavior has not been confirmed
against an original game, the engine does what seemed most likely, and the point is listed here. This is a summary by
area; a point that names no game concerns Curse of Blackmoor Manor (game 11).

Some of these came from the ScummVM project's understanding of how the original engines behave. That understanding has
proved wrong often enough that such points are treated as unconfirmed too.

## Pointer and input

- **Pointer shapes** of places, the frame and every puzzle of game 11. Left: the conditions under which a puzzle
  withholds its shape, the pop-ups' lit states, and one unidentified puzzle's up and down shapes. Not seen on screen or
  compared with the original in play.

- Every pointer of the classic view clicks from the same spot, 9 across and 9 down from the corner of its picture,
  whatever its shape, as the game's data gives for all 214 entries and as the original does. So the plain arrow does not
  click from its tip in the original either, as far as has been confirmed; it has not been tried in the original in
  play.
- The app's own on-screen keyboard (an option, and a fallback for keyboards that cannot type what a game takes) offers
  the characters each typing place's font can write. It has been tried on one screen of one game, and never on a device
  without a Latin keyboard.
- On screens with rounded corners the lower touch controls are lifted clear of the curve automatically; this has not
  been tried on such a phone.
- Views that turn the opposite way have their own pair of pointer shapes; no scene in this game has one, and they are
  not built.
- The timing and distances that tell a two-finger tap from two taps, and the speeds of the on-screen steering pad. These
  are tuning values that have not been tried enough in the hand.
- After a tap, the pointer left at the edge of a turning view does not turn the view until it is moved. This is an
  addition for touch screens.
- In games 7 to 15 a scene fade takes the pointer away (hidden, over nothing, clicks doing nothing) from its start to
  its end, as a film that takes the pointer does in games 3 to 15. Whether a click let go during a cross-fade is then
  taken by the next scene (as Krolmeister does in games 7 to 9) or lost with the pointer has not been settled.
- The keyboard input shared by every platform (`core/src/input/keyboard.cpp`) has not been tried with games 1 to 18's
  typing places, the on-screen keyboards, or the cheat keys.

## Timers

- How a timer's line of text should look on screen.

## Screen effects

- A cross-fade or a fade through black waits for the next scene to be made ready and plays then, as in the original; a
  plain fade to black plays at once. One point is the engine's own: the picture the fade starts from is taken as the
  scene is left, where the original takes it when the record runs.
- Whether a scene's last caption is still to be seen during the fade-out itself, before the next scene comes up, is not
  settled: the engine clears it as the scene changes.
- The pointer is hidden and clicks are ignored during a fade.

## Videos

- A Bink film whose color planes are an odd width (Danger by Design's overlay film of scene 3820 is 17 wide, its color
  planes 9) is decoded with the planes' width rounded up. Not compared with the original's Bink library on that film.
- A character filmed against green: the engine also trims a thin rim of green pixels around the cut-out. This is the
  engine's own addition; how the original avoided a green outline is not known.
- A green fringe shows round a character's idle clip. Seen on Nigel at his desk in the library (scene 4112), in the
  modern view on the emulator: a dotted green edge along his arm, back and chair. Not checked: whether the classic view
  shows it too, whether the other two idle clips (scenes 2332 and 3510) have it, whether the rim trim above is applied
  to this kind of clip at all, and whether the original shows any of it.
- A randomly sequenced movie is taken to belong to its scene.
- Interactive videos with more than one active place on a frame, and with an item in hand, are not fully built; no scene
  in this game needs them.
- **The Bink 2 decoder.** Bink 2 video (The Silent Spy, Labyrinth of Lies) is decoded by the engine's own decoder, for
  revisions f and g. Compared with the original on a sample of both games: first frames agree to a small fraction of a
  level, and revision f's moving frames to about half a level of 255 on average, with transparency equal. Not settled:
  revision g's moving frames (about a third of a level off on average, and its transparency a little off in places), the
  smoothing of edges by blocks coded afresh, a remaining level's difference in some color blocks of revision f, the
  per-row and per-column smoothing marks a frame can carry (no video looked at has them), and how a moved block behaves
  at the picture's edge.

## Text and captions

- **Games 8 and 9: the notebook list page's entry marks.** Where each entry's mark is drawn on a list page depends on
  a setting an earlier record leaves; which records set it is not yet read, so the marks may sit a few pixels off the
  original's.
- **Game 12: picture lines in conversations.** The original ends a line shown as a sequence of pictures at its last
  picture without waiting for its sound; Krolmeister waits for the sound. How the original steps those pictures is not
  yet read, so this is not built.
- **Game 14: the time between one line's sound and the next.** The program adds no pause; the rest of the gap in the
  original is the computer's own time to load the scene and decode the sound, which only a run of the original shows.
- Three marks inside a text that this game does not use (right-aligned text, a tab, and a line-spacing switch) are not
  built.
- With captions off, whether the player's own spoken reply is written out.
- Whether a sound that also sets a flag sets it as the sound starts or when it ends.
- **Story-dependent replies in games 6 to 9 and 11.** These games choose some replies and every goodbye in their
  program, not their data, and their installed (Steam) programs are wrapped. A supplement file (`.krolsup`) holds the
  same decisions as a table, which the packager adds to the package when the program gives none; the game program
  from an original disc, given with `--executable`, works as well. The supplement holds only logic (sound names as
  references, tests and scenes), no dialogue, and ships beside the packager, which finds it there by itself.
- **Native-resolution text** (the text setting's third choice). Seen in headless pictures only (games 16, 19 and 22 at
  two and three times): not yet on a phone or in the Windows or browser window. Open: how long the Android client
  takes to enlarge each frame itself with it on (the system enlarges it otherwise); letters inside a picture the game
  enlarges or blends itself (games 22 to 25's scene, a held frame's copy) stay as the game drew them; NEO games keep
  their smoothed text; the browser and Windows clients take the choice when a game is begun, Android at once.

## The bar, the notebook and the phone

- The phone (and the rest of the bar) can be opened in the middle of a conversation, and the person spoken to stands
  still behind it. The engine switches a bar control off only where the game's data says so, by scene, and the data does
  not switch the phone off in the conversation scenes looked at (1300, 1218, 1264). Whether the original also refuses
  the bar while someone is speaking or replies are offered has not been confirmed.

- The notebook's right-hand margin, and how a task of more than one line sits beside its checkbox.
- Whether a switched-off icon's remark is captioned.
- How the bar's inventory icon looks while an item is in hand (it keeps its usual look here).
- The phone directory's two scroll arrows are not built (they only matter when the directory has more entries than fit,
  which never happens in this game), and a chosen entry's number is not shown until the call is placed.

## Puzzles

- The turning spindles' show after solving, which no puzzle in this game uses, differs in its timing from the original.
- In the glyph matching game, the spacing of the score list, which does not line up with the labels painted on its
  picture.
- In the jigsaw and the arranging puzzle, small differences in where a piece is put down, and dragging a piece with a
  finger, which is an addition for touch.
- In the arranging puzzle, putting something back still counts toward "enough to judge", which looks like a slip in the
  original and has not been seen there.

## Comparison with the originals

No game has been compared side by side with the original from start to finish.

## The modern view

- **The modern view of games 22 to 25 and 01R.** Seen working in the test tool from a Shadow at the Water's Edge save,
  and in the app on the emulator at the game's start (controls, menu, task list, a caption); a conversation, saving and
  loading have not been tried in the app; games 22, 24, 25 and 01R have not been tried in it at all. Places are shown
  with their rectangles only, not their outlines. A scripted game keeps nothing of a game in play when the app is left
  (its progress lives in its own saves). Settled in the test tool: The Captive Curse's coin count is
  reported and drawn on the money control (its coin button is always switched off in the game, so the control only
  shows the count); a button the game flashes is reported as news while it flashes; the inventory control presses the
  game's own inventory button, which opens its pop-up with what is in hand still in hand, a choice in the pop-up putting
  it back, as the game's own button and pop-up do.
- **Caption colors.** With "The game's colors" (the usual choice) each line is written in the shared palette's nearest
  color. A part of a line in a chunk font's second color (`<c1>`) is not given its own color. The look has not been
  judged on a screen.
- **Help in the modern view.** The modern view has no help of its own, and the games' help pages describe the classic
  controls, so no help control is shown on its bar or in its menu (the grayed-out control is gone).
- **Finding the outlines of things.** Known to be wrong in these ways:
  - A thing that reaches well outside its box cannot be told from one whose outline has bled into the wall: both
    gargoyles in scenes 2660 and 2667 are rejected, though 2667's outline is right and 2660's only takes in part of a
    sconce.
  - The three-segment levers of scenes 3081 and 3082: some groups are found whole; one is found whole but rejected.
    A piece that covers little of its place is trusted only if it runs the length of the place, so
    the levers found only as the highlight on one segment, and other such fragments (in 2360, 3332), now fall back
    cleanly to the box and the oval, as do the shelf (3807) and a few small things that were right (2087, 2711).
  - Doors, the dragon statue (3331), the serving tray (2107), the table (2332) and two pitcher plants (2331, 2333)
    fall back to the game's box and the oval instead of being found.
  - Of the outlines in use (181 trusted after the change above), a sample has been looked at, most of them right; the
    rest, and the roughly 500 boxes left alone as "one of a set laid edge to edge", have not been looked at.
  - Every threshold was tuned on this one game.
  - Speed: about 150 ms a thing on the emulator, one a frame; not measured on a phone.

## The games after Curse of Blackmoor Manor

- **Games 17 and 18.** Game 18 keeps flags 1010 to 1059 with each scene and 1060 for the whole game; the engine clears
  1010 to 1060 as a scene is entered in both games. A condition on flag -1 with value 0 is true in the original and
  false here (no record of games 16 to 18 asks it). A main scene parked beside a side stream is not saved with a game.
  How game 16's scene keeps the first change asked for, and what becomes of an item used in game 17, are not confirmed.
- **Game 17's skee-ball (scene 4500).** Whether the original's scene waits for the outcome's sound before it changes is
  not confirmed (the engine ends the puzzle when the sound is over).
- **Streams side by side (games 17 and 18).** The original runs several scenes at once on named streams, and game 18's
  are built so. Open for game 18: whether a load should read the main scene afresh too. Game 17 runs one scene with the
  main one parked beside it; its own behavior has not been confirmed against the original.
- **The makers' cheat menus of games 16 to 18.** Each opens in the shipped game with Shift+Ctrl+Tab and then C, so each
  is owed by the rule that whatever the original lets a player reach is reachable the same way. Game 16's is a Windows
  property sheet (General, Inventory, Events, Values); changing its scene hung or closed the original, so what a working
  jump does there is unseen; it is not built. In games 17 and 18, Shift+Ctrl+Tab turns cheat mode on and off, C opens
  the menu while a scene is played, Escape shuts it, and its Scenes page and OK, Cancel and Enter work in Krolmeister (a
  scene typed for the chosen stream is gone to on that stream). Not built: (1) in game 17, the sheet the Flags,
  Variables and Timers tab buttons open (game 18 has it as a panel of Krolmeister's own, with the original's wording
  where it is generic); (2) the Inventory page (its list's marks are program text, and these games' packages carry no
  readable program); (3) game 17's Load and Save, a saved game of the program's own; (4) the stream details (their
  labels and number layout are program text); (5) the menu's texts and the typed scene do not show, as its font (named
  in the panels) is not among the game's fonts; (6) game 17's other cheat-mode keys (letters D, F, M, P, T, V and some
  function keys). In game 18, D, F, M, S and T only change what a debug overlay of text shows (D shows it), V changes
  nothing anything reads, and P takes a picture of the screen, kept as numbered PNG pictures in the client's save folder
  on Windows and in Downloads on Android.
- **The Secret of Shadow Ranch** runs on the Sikes engine: the difficulty screen, the bar, the menu, the opening letter,
  its own records, its eight puzzles, its phone and its framed text box. Its boot summary lacks Blackmoor's late-night
  hour and flag; how the original uses it is not confirmed. Open: whether the welcome caption is taken away when the
  letter opens, as it is not here. None of the following has been compared with the original; the larger open points:

- **Secret of the Old Clock**: every kind of puzzle is built, none compared with the original. At the senior level the
  notebook's Tasks tab shows only Nancy's line that a senior detective needs no list, as the game's data has it (the
  same in Curse of Blackmoor Manor); not compared with the original. The puzzles' pointers (the turning, arrow, hand and
  the records' own pointers over the parts that can be worked; the plain pointer in the moving-thing puzzles: mirrors,
  mini golf, sewing, driving) have not been seen in the app; the jigsaw's turning corner is not built. Whether the
  original takes a click on a place that moves with a film where the button went down or where it came up was not looked
  at; the engine takes it where it came up. Driving has no control of its own for a touch screen beyond the two mouse
  buttons and a short press on the car for the space bar. Of the plainer puzzles, the points most worth a look in the
  original are how a ball is moved in the code game, how pieces are taken and turned in the later jigsaw form, and which
  way a torn piece turns. Whether the purse shows a currency sign before the amount (the ScummVM project says so; the
  sign would be text the original keeps in its program, and none has been confirmed). What says the purse's six remarks.
  What the timer record's commands 4 to 7 do.
- **Last Train to Blue Moon Canyon**: every kind of puzzle is built and solved by play in a test, except that the drop
  sort's fastest round was not tried and the pachinko is won by chance. Its phone in the later form (calls, the
  directory, the camera and its marked subjects, sending, the menu with e-mail and the browser, help, and no signal):
  which key does what on which screen is partly the reference's and partly this project's, and none of it has been
  compared with the original. The battery's low look is not shown. The random film's sound conditions (-4 and -5) are
  not built; the film control's "hold at the end" is built though no record uses it. Whether a part's music goes on from
  scene to scene or is picked anew. What the sound record's "after the sound" byte does. An item coming into the
  inventory plays the boot data's common sound, as the reference reads it, in every game from 10 to 15. The pointers
  over the turning dials, the override locks and the pachinko's launcher follow the ScummVM project's reading of the
  pointer table (25, 26 and 34), and the dolls' swapping drop mode and close-ups its reading of the record; neither is
  compared with the original. Whether the original lists Home first in the phone's directory is open.
- **Danger by Design**: the day fields as built (the end of the day, bed and the waking hour) are the reference's and
  not compared; the telephone's "ringing" words are kept in the game's program, which this package does not carry; what
  the original shows for its broken water film, which this engine leaves out; the original hides its pointer while
  painting and while the camera's viewfinder is up, which is not done; a long caption grows up into the view and the
  view's top line covers it (all of the later games). Which flags are a scene's own: 1010 to 1040 here, as the ScummVM
  project has it for every game from 12 on; Old Clock and Last Train keep 1000 to 1030, with which they play through;
  neither has been checked against the original.
- **The Creature of Kapu Cave**: the phone's directory pick of a number listed twice; the caption and conversation
  pop-ups over the bar (shared with Last Train and Danger by Design); a place's music pieces following one another; the
  puzzles' pointers from game 13 on, translated from the earlier games' numbering by what each pointer means (the
  numbers some puzzles name themselves have not been checked against the two tables). None of it is compared with the
  original. The scenes' shared files of records (joined by their USE chunks) are in games 14 and 16 too, and what they
  change there has not been looked at.
- **The White Wolf of Icicle Creek**: its interface is panels described in its data and drawn by an interface library
  the engine emulates (`ndui.cpp`). The paper doll is shown and hidden by the game's records but has not been tried in
  play. When the original runs the journal's and task list's prep files is not confirmed: the engine builds both afresh
  as they are shown. The game asks for Lucida Handwriting, which has no open stand-in in the project; Verdana's stand-in
  takes its place. Not compared with the original.
  - A still picture laid over the scene in one of the woods' close-ups (scene 4823) names a picture the game data does
    not have (one with a near name exists as a film); nothing is drawn there. Whether the original draws the film, or
    nothing, has not been checked.
- **The Phantom of Venice**: every puzzle with records is built; the timer meter (179) has no records and is not built.
  Open: draw depths; the keyed store's place in saved games; how the dancer film takes the dance's commands; Scopa's
  fades, grid and primiera numbers.
- **Legend of the Crystal Skull**: runs on the Sikes engine with named scene streams and collections; its puzzles are
  built and each solved by play in a test. Open:
  - A side stream's scene runs here in place of the main scene's, with the main scene's records running after it each
    tick; the original runs both scenes at once. The trap's Goldberg records run so; only one side stream at a time,
    input going to the side stream alone, and a game saved during a side stream comes back without the main scene's
    records.
  - The cell phone is built (entries, calls on their own stream) and a call was made in a test; what the interface
    library hands the phone for a clicked line is taken to be the line's name. The inventory-cursor flags (28) were
    tried in the keypad scene (2950): the item's click leads on to the dusted keypad.
- **Shadow at the Water's Edge**: open: the second ending, second chances in play, the save and load screens; what
  counts as a change since the last save is guessed. Whether conversation replies sit as far apart as in the original:
  they looked close together on a phone, perhaps only because the original was set to the large text size. Tried by hand
  on a phone (the front desk, captions and their colors); the browser and Windows clients only by their test modes.
  Physics is built on Box2D.
- **Trail of the Twister**: guessed: the default rate of an animated overlay (15 frames a second).
- **The Captive Curse**: guessed: how a frame-counting timer reports its progress and wraps between plays; whether
  cleaning a record keeps a script's own data fields; how the original keeps a scene's globals apart; when on a load the
  original ends the scenes left; whether a film counts past its last picture or numbers its frames from one. Seen once
  and not explained: a test run stopped answering in the cell-bolt puzzle after a load late in a long run; it did not
  come back.
- **Alibi in Ashes**: guessed: that `Game.environment` answers at once with the place a scene's summary names, while the
  scene is being made; that sounds naming their kind and no channel do not cut each other off.
- **Dossier: Resorting to Danger!: the player's item place and count.** The game asks for an item's place among the
  player's items and for their number (`Player:GetInventoryIndex`, `GetInventorySize`), for the sparkle that flies to a
  newly taken item and for a marker over an item's slot. Which items the original passes over in that count is not
  settled; neither is built, and both effects are missing.

## Dossier: Lights, Camera, Curses!

- **Typefaces.** The game asks Windows for Verdana, Tahoma, Arial and Courier by name and carries none. Those cannot be
  shipped, so open stand-ins take their place: DejaVu Sans for Verdana, Wine's Tahoma for Tahoma, Arimo for
  Arial and TeX Gyre Cursor for Courier. How closely lines break where the original's did has not been compared.
- The goal box shows a "Done!" stamp through the tutorial's first steps and the goal's words only once the light is
  fixed ("Find Molly McKenna"). Whether the original shows a goal earlier has not been checked.
- Sparkles over a findable object: each speck keeps its size and goes from white to yellow, as in the original. That
  they are few and small, and sit at the middle of the thing and not at the pointer, is what the game's script asks for.
  Not compared with the original in a picture.
- The "Next" button's lit state and the arrow show that movies with see-through parts mostly work, but this has not been
  checked against the original.
- In the app the game runs in the classic view only, with the pointer, touch, typing, sound and saved games joined up.
  Not joined up: the app's loudness settings. How smoothly it runs has not been measured, on the emulator or on a phone.
  Sparkles show only under a pointer that hovers, which a finger does not do: on a touch screen an object is found by
  tapping it.
- Saved games and players (choosing, making, renaming and removing them) work in the test tool; the players' panel has
  not been tried in the app.
- The self-playing aid loses some mini-games several times before winning (it does not turn the data-mine game's pieces,
  and the last duel took thirteen tries), so whether they are as hard as in the original is not known. Nothing in play
  has been compared with the original, and nothing was heard.
- In the wide room of the second chapter, for the few seconds after its last cutscene, the background showed the room's
  left end while the things in it were placed as for its right end; they agreed again once the arrow there was clicked.
  Which of the two was wrong has not been found.
- A conversation with replies to choose from works when jumped to (the first talk with the producer): the replies show,
  the one under the pointer lights, picking one is spoken and answered, and the next question comes. Not checked: a
  wrong reply, and the scoring of replies.
- In that conversation the speaker's portrait sits in a black square over the left end of the lines of text. The
  portrait is a run of short clips on a black ground with no see-through channel, each left on its last frame, at a
  place the script gives; so the original most likely shows the same black square, but that has not been seen.
- The score counts: 50 after the first pairing, 4,550 on reaching the third area. Whether those are the original's
  figures has not been checked.
- A room wider than the screen scrolls when the pointer is at its edge: seen in the second chapter's street, by the
  self-playing aid. How fast, and whether it should also scroll by a drag on a touch screen, have not been looked at.
- The options screen is built: its three loudness sliders, the sparkle-sound pair and the window-mode set draw and take
  clicks, and "Okay" closes it. Not checked: that the loudness is heard to change.
- The flashlight's beam lights a round of a dark hallway under the pointer; switching it on by using the flashlight item
  in play has not been tried. Its shape is the record's own mask picture; the edge is hard. On a touch screen the beam
  sits where the last tap was. The darkness is taken to be the pictures the scene marks as such; not checked in a
  picture.
- **Which record takes a click.** Left: a script's own click handler is not given its place in the order; a place that
  tests a picture's point under the pointer is not built; where exactly the flashlight's mask sits, and its `source` and
  `transform`, are not done as the original does them.
- The comic-strip scenes between rooms run and their pictures show; they have not been compared with the original.
- **The hidden cheat dialog.** The shipped game has its makers' cheat dialog whole, and the program opens it for anyone:
  Shift and Ctrl held and Tab pressed turns a cheat mode on, then C opens the dialog during play. It is built to open
  the same way, from a keyboard (in the app, a hardware keyboard; there are no on-screen buttons for these keys). Not
  tried: changing a variable's value, and anything in the app. Not built as the original has it, because not confirmed:
  the texts beside the inventory and stream lists that tell more of the chosen row; the Misc. page, whose boxes take
  text and change nothing. The dialog's body is see-through, so its pale text is hard to read over a light scene; that
  is how its picture is drawn here, and whether the original's looks so is not known.
- **The music of places.** Each scene names its place, the boot script gives each place a list of pieces, and a place's
  piece starts when a scene begins, is left alone if it is already playing, and goes round without end on the theme
  channel. **Not heard**, so loudness, the joins between pieces and whether the right piece plays in each place are
  unchecked.
- Of the start-up settings, not acted on: the two scripts named for a change of the character played (this game has one
  character and the scripts only end), the sounds named for a task done or not done, the flag that is to make the
  program ask before saving, and the arcade's own shared saved game with its list of mini-games met.
- The credits scroll; the ending's credits use the same record and have not been checked separately.
- **The arcade** is built from the scripts, with the original program's part guessed. Not tried: winning a game there,
  entering a high score, the other four games from the arcade.
- Moving text: the original's test for "gone past" may be earlier than the engine's; the credits end by their own clock,
  so it does not show.
- **Compared with the original so far:** the first-player box, the main menu, the players panel, every page of the cheat
  dialog, and the opening and the tutorial's first steps. Seen and left: the original's letters are lighter than the
  stand-in's; the number on the goal's counter is larger there. Not seen in the original at all: sparkles over the sign,
  so the engine's sparkles are unchecked. Not compared: a spoken line's words written small at the top left of the
  screen, the end-of-chapter box breaking a line, and anything else in play (rooms, the goal box, the magnifier,
  conversations, mini-games, cutscenes), the arcade, the options, the credits, and sound.
- What the last yes-or-no of `BeginStream` does in the stream manager (built by a guess that fits what was seen).
- The conversation box's scroll bar appears once the lines outgrow the box, and a press in its track pages back to
  earlier lines, the handle moving with them. Not tried: its arrows, holding an arrow, dragging the handle. What each
  part does and the handle's length are guesses; it has not been compared in play. The map and the cutscene movies run
  as streams, which are built; neither has been tried.
- The lock-picking game is told when the pointer moves and of the right button (its "scroll" is its own board's, not the
  mouse wheel's). In the app a pointer slider shows above the steering pad while the game follows the pointer, and goes
  when it does not. Not tried in the app: dropping pieces to make the pattern and winning, swapping the piece with one
  waiting (a right click, or the on-screen right button), the timer. How the engine learns the board's width is a guess
  that leans on a name in this game's script; another game that follows the pointer may need its own.
- In the talk with the producer, one self-played run clicked the first reply's row twice, two and a half seconds apart,
  and the conversation then stood still for good with the question showing. A later run that clicked the same row a
  little earlier went on normally. Not reproduced by a jump to the talk (there a tutorial pause holds the talk); the
  reply click's own script reads plain yes-or-no answers, so a stray truthy value is ruled out. Not understood; it may
  be a fault in how a click during the change between steps is handled.
- In the data mine, some blocks lie outside its frame; not looked into.
