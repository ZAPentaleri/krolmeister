# Action records

What the kinds of action record of the chunk engine's games do, for developers, as games 10 to 14 have them. Every
record's byte layout, and the type number each form of the data gives it, are in
[chunk-record-layouts.md](chunk-record-layouts.md), the other forms' records included; how records are framed,
conditioned and run is in [chunk-engine.md](chunk-engine.md). Records are named here by mechanic, as packages name
them.

A record with a **place** has one or more rectangles in the view, each on one facing of a turning view (or on every
facing). While the record is active its place for the facing showing can be clicked; a click puts the record in its
Trigger state, and it does its work then.

## Moving between scenes

| Mechanic | What it does |
|---|---|
| `scene-change` | Goes to its scene at once |
| `scene-change:hotspot` | A place on one facing that leads to a scene |
| `scene-change:hotspot-same-view` | A place leading to a scene, keeping the facing and the sound; a pointer shape from 14 to 25 is kept, else the plain one |
| `scene-change:frames`, `scene-change:frames-short` | A place on several facings that leads to a scene |
| `scene-change:two-way` | (14) A place leading to one of two scenes, each with a flag to set, by whether a condition holds: a flag has a value (1), an item is or is not had (2), or an item is in hand (3) |
| `scene-change:by-item` | A place that leads to a scene chosen by the item in hand, with a scene for any other item |
| `scene-change:by-item/phone-camera` | A place that takes an item: each listed item has a remark, a scene, flags to set, and whether it is used up (otherwise it goes back); any other item gets the last entry's remark and scene and stays in hand. The scene follows when the remark is over |
| `push-scene`, `pop-scene` | Keep the scene now showing; go back to it (from an item's close-up, back to where it was opened) |
| `phone-pop-scene` | The end of a call: to its scene if it names one, else back as `pop-scene` |
| `view-item` | Goes to an item's close-up scene, giving the item first if the record says so |
| `main-menu` | Opens the game's menu with the game left as it is |
| `lose-game`, `win-game` | Ends the game: lost (the menu, with Second Chance), or won (the credits, then the menu) |
| `save-continue` | Keeps the game for Second Chance |

## Flags, values, items, the clock

| Mechanic | What it does |
|---|---|
| `event-flags`, `event-flags:short` | Sets ten (or two) flags at once |
| `event-flags:hotspot`, `event-flags:hotspot-cursor`, `event-flags:short-hotspot-cursor` | Sets them when its place is clicked |
| `set-value` | Sets a kept value, or adds to it |
| `set-value:combined` | Sets a combined value to the sum of five parts, each a value at a percentage or a number given outright (in the games with resources, only a combined value is set so) |
| `value-test` | Tests a value against every combined one, every single one, five named ones, or numbers given outright (kind 3; its conditions 5 and up compare with the first two numbers' product over 100); sets its flag if any comparison holds. Comparisons: 0 and 5 equal, 1 less, 2 greater, 3 and 6 at least, 4 and 7 at most. A value never set holds nothing |
| `difficulty` | Sets the difficulty and a flag |
| `add-item`, `remove-item` | Gives an item (into the hand if the record says so and the hand is empty, or if it takes the place of what is held; else into the inventory), or takes it away |
| `item-remark` | Gives an item a remark of its own for when a place wants it and it is not in hand |
| `resource-use` | (12 on) Changes how much the player has of a resource, at once or when a place is clicked; a change that would leave less than nothing is not made (its failure sound plays). It can show the resource's art and amount while active, set a flag, and go to a scene |
| `car-position` | (12) Puts the car at a place on the driving map, facing a way |
| `bump-clock` | Sets the player's clock, or moves it on |
| `timer:start`, `timer:stop` | (11) Starts a timer from zero; clears it |
| `timer-control` | (11) Clears a timer, starts or holds it, moves its count on or back (hours, minutes and seconds each, none below zero, the part of a second dropped), or gives it a time at which it sets flags, plays a sound and shows text, then clears or counts on |
| `timer-control/raycast-maze`, `timer-control/standalone-camera` | (12 on) Commands: 0 start (if not counting), 1 clear, 2 add a time to act at that then clears the timer, 3 add one after which it counts on, 4 hold, 5 move on, 6 move back, 7 set; up to game 15 commands 1 to 7 act only on a counting timer, from game 16 on any timer not off, held included. A time to act at sets its flags and plays one of three sounds. Version 14's times count milliseconds too, and its "own lengths of time" begin above 5000 |

## Sound

| Mechanic | What it does |
|---|---|
| `play-sound` | Plays a sound with its words; may go to a scene when it ends (or at once) |
| `play-sound:flag` | The same, setting a flag |
| `play-sound:random` | One of several sounds, each with its words, picked by chance (a name beginning with `*` is always the one) |
| `play-sound/phone-camera` | (13, 14) One record for every sound: one of a list of names by chance (`*` as above), its words from the text table, flags set, a scene at once or when it ends |
| `play-sound:joined` | (14) Groups of sounds said one after another, each group captioned as one, each sound followed by a pause; each group sets its flags as it begins. The next sound starts, and the scene change is made, in the same step the one before ends, so that the channel is never silent between them (a scene's records that wait for the channel to fall silent wait for the whole) |
| `play-sound:several` | (14) As joined, with one list of flags set as it starts |
| `stop-sound` | Stops a channel, sets a flag, goes to a scene |
| `set-volume` | Sets a channel's volume |
| `movie-volume` | (14) A playing film of the name takes the volume |

## Pictures and films

| Mechanic | What it does |
|---|---|
| `overlay` | A picture laid over the view: placements per facing, still or a run of frames (forward or backward, once or round), at a frame rate; an optional place to click that sets flags, plays a sound and goes to a scene; a flag that interrupts it |
| `overlay:static-short` | A part of a picture drawn at a depth, keyed |
| `overlay:animated-short` | Parts of a picture shown in turn, fifteen a second; once through it sets a flag and may go to a scene |
| `overlay:rollover` | (14) A picture shown only while the pointer is over its place, with a sound and a flag as the pointer comes onto it (the sound once only, if the record says so), and a flag, a sound and a scene when clicked |
| `movie` | A film played in the view with its sound: frames from first to last (or backward), placements per frame, flags set at given frames and at the start, a scene at the end. Its last frame is held on screen until the next scene has drawn |
| `secondary-video:movie/phone-camera`, `secondary-video:movie/standalone-camera`, `secondary-video:volume/standalone-camera` | The later films: a number of plays (none: for as long as the scene lasts), the film's own first and last frames named by 65535 and 65534, hidden at the end or not (14), a volume (14) |
| `movie:random`, `movie:random/phone-camera`, `movie:random/standalone-camera`, `secondary-video:fidget/phone-camera` | Short clips strung together by chance: each clip names the clips that may follow it with weights, and a weight for resting on its last frame for a random time. The later forms add someone to speak to (a pointer shape and a scene), and in 14 a gate flag, a volume and a mask picture |
| `movie-random-control`, `movie-random-control/phone-camera` | Stops a random film, holds and hides it, or lets it go on; may set a flag and go to a scene |
| `secondary-video` | (11) An idle character: one clip in three parts; the first loops; with the pointer over the character the second plays and rests on its last frame; when the pointer leaves, the clip runs backward to the loop. A click leads to a scene (often the conversation), pushing the scene first if the record says so |
| `interactive-video`, `interactive-video/phone-camera`, `interactive-video/standalone-camera` | Places to click that follow a film as it plays, frame by frame, from a place list (data-formats.md); the record gives each set of places its flag and pointer. Games 10 and 11's lists may have a "missed" place that is the rest of the picture. Version 14's places are in the scene's own terms, not moved with the film |
| `special-effect` | A fade: see [chunk-engine.md](chunk-engine.md) |
| `main-rendering:off`, `main-rendering:on` | Whether the view is drawn anew: see [chunk-engine.md](chunk-engine.md) |
| `pointer-light` | A dark scene lit around the pointer: a circle of the record's lit picture, of a radius, soft-edged or not, shown where the pointer is |
| `screen-file` | (14) Keeps a part of the screen as a picture of its own name (the award). The engine keeps it; offering it to the player is not built |
| `camera` | (14) The camera's album: the newest picture on the roll, and buttons to take a picture (the viewfinder opens over the scene the camera was looked at from; a click takes what is inside it and comes back), delete one, and step through the roll. A picture counts each marked subject inside it (boot data `UICM`) and sets its flags; deleting the last picture that holds a subject clears its flag |

## Text

| Mechanic | What it does |
|---|---|
| `text-box` | Writes a line in the caption area |
| `text-box:wait` | The same, kept up while a sound plays on a channel (mode 1) or for a time (mode 2), then taken down |
| `text-panel` | A block of text in a font, laid out in the view: a note, a sign, a page. Its text is its own, or the table's under a key |
| `text-panel:scroll` | The same, too long for its window, with arrow buttons that scroll it while held |
| `text-line`, `text-line/standalone-camera` | One line over the scene: a text from the table, or one of the kept values written out. Version 14's keeps a number's last digits and may draw them with digit pictures of its own, each on the line's foot a set gap apart |

## Conversations

| Mechanic | What it does |
|---|---|
| `conversation`, `conversation:cels` | (11, 12) A line of speech (channel 12) with its words, then the player's replies; each reply has conditions, its words, its sound (said on channel 13) and a scene. The cels form animates the speaker from a sheet of numbered pictures, chosen by how far the line has played. Effects (flags set, items given or taken) apply when it ends, each under its own conditions |
| `conversation/phone-camera` | (13, 14) The later form: the line's words are the table's under its sound's name; a line may be said in parts (`CONCAT`); the speech pictures are a sheet named as the sound, if there is one |
| `reply`, `reply:goodbye`, `reply:goodbye/phone-camera` | (12 on) One reply the player can give a character (a sound and a scene), or that character's goodbye (several sounds and scenes, one picked by chance). They do nothing by themselves: a conversation reads the records of its character's reply and goodbye scenes (boot data `UICO`) and offers those whose conditions hold |

Only one conversation has the floor at a time: another waits until it has ended without leading anywhere. While a
conversation has the floor the scene's places do not answer. Its replies: those whose conditions hold, then those the
game's program adds for the character (games up to 11) or the character's reply records (12 on), each once. With no
reply to offer it ends after its line, going to its next scene if it has one. A picked reply's words show and its sound
plays; when it ends, the conversation's effects apply and the reply's scene follows.

## The interface, the notebook, the phone

| Mechanic | What it does |
|---|---|
| `control-interface` | Opens a bar icon's pop-up, or switches the icon off or on, everywhere or over a range of scenes; a click on a switched-off icon gets the remark the record names |
| `list-entry:add` | Adds an entry to the notebook's tasks (list 3) or journal (list 4): a text key, a mark, a flag that says a task is done |
| `popup-prep` | Ends the scenes that build the notebook's lists |
| `phone-info` | Puts a person in the phone's directory (11 digits, a name, the scene a call leads to), or changes the entry |
| `search-link` | Gives the phone a link (list 1: its text key, its page, a flag set when opened) or a message (list 0: heading and text keys, a flag) |
| `phone-signal` | (13) The phone's battery low or not (0, 1), its signal there or not (2, 3) |
| `telephone/standalone-camera` | (14) The desk telephone: twelve keys over the scene's picture, the address book written out while it is up, and the numbers it can call, each leading to a scene with a flag |

`list-entry:delete` and `list-entry:mark` are not built; such a record is logged and left out.

## Puzzles

A puzzle is a record that takes over the view while it runs. Each is a general mechanic that takes everything from its
record. A puzzle names the area that leaves it (the pointer is the back arrow there) and the pointer shapes over its
working parts; leaving it applies its exit outcome. Most outcomes are an "outcome": a scene change with a flag.

| Mechanic | Engines | The puzzle |
|---|---|---|
| `password` | 11, 14 | Typed answers: a name field and, if the record lists passwords, a password field; right, other case, within other text, corrected with backspace |
| `set-clock` | 11 | An alarm clock: it shows the player's time, and in alarm mode the hour can be changed and set, which moves the clock to that hour |
| `memory`, `memory/raycast-maze` | 11, 12 | Cards laid face down in pairs, with a limit on tries and a losing outcome |
| `typing-quiz` | 11 | A typing test against the clock (balloons) |
| `bul` | 11 | A board game for two on a ring of cells, against a computer opponent |
| `collision`, `collision/raycast-maze` | 11, 12 | Pieces that slide until something stops them: the edge, a wall on a cell's side, a block, another piece |
| `match`, `match/standalone-camera` | 11, 14 | A grid of tiles matched against the clock, round after round |
| `card-game` | 11 | A card game for two in the manner of "go fish" |
| `one-build` | 11 | A jigsaw: pieces put in their places |
| `one-build/raycast-maze`, `one-build/phone-camera` | 12, 13 | The later form: pieces with a home and a place each; pieces that must also be turned; many small pieces strewn about |
| `multi-build` | 11 | Things of several kinds put into one area (plants in a planter, ingredients in a bowl) |
| `multi-build/phone-camera` | 13 | The counter where an order is made up |
| `build/standalone-camera` | 14 | Pieces taken from a shelf (by hand, or with the scoop a piece needs) and put into zones, each zone with a recipe of what it wants and how many |
| `turning`, `turning/raycast-maze` | 11, 12 | Spindles that each show one of several faces |
| `turning/phone-camera`, `turning/standalone-camera` | 13, 14 | Pieces turned a face on by a click, each click also turning the pieces that piece lists |
| `ordering`, `ordering:piano`, `ordering:piano/phone-camera`, `ordering:keypad`, `ordering:keypad/raycast-maze`, `ordering:grid-keypad` | 11 to 14 | Buttons pressed in some order: a row of symbols, a keypad with an enter button (in stages, in 11's alchemy test), piano keys, a grid keypad |
| `quiz` | 12 | Boxes to type answers into, one at a time |
| `driving`, `driving:chase` | 12 | Driving a car on a map seen from above, which scrolls under it (arrow keys or the pointer; the space bar to park); the chase adds a car following a recorded path |
| `sewing` | 12 | A long cloth passed under a needle that stays still |
| `mini-golf` | 12 | Mini golf |
| `mirror-light` | 12 | A beam of light steered by mirrors that can be turned |
| `board-game` | 12 | A piece on a track of numbered places, moved by cards that each move it a set number of places, once |
| `mind` | 12 | Code breaking: a hidden row of colored balls; each row submitted gets markers for right color and place, and right color only |
| `collision:tile-move` | 12 | Blocks of several lengths on a grid, each sliding along its own line |
| `two-dial` | 12 | Two dials, each stepped by a click, with a list of answers |
| `sort` | 12 | Pieces on a grid, to be sorted |
| `ripped-letter`, `ripped-letter/standalone-camera` | 12, 14 | Square pieces of a torn picture, each to be put and turned in its place on a grid |
| `safe-dial` | 12, 13 | A dial turned a step at a time either way, with an arrow that enters the position showing |
| `rotating-lock`, `rotating-lock/standalone-camera` | 13, 14 | Up to eight dials of pictures in a row, each stepped on or back by a click above or below it (version 14's may begin at random) |
| `drop-sort` | 13 | Pieces coming down a belt one at a time, each to be dropped into the right bin |
| `scale` | 13 | A balance with two pans and a tray of coins (the player's own coins, an item each) |
| `pegs` | 13 | Peg solitaire |
| `step-objects` | 13 | Steps of a dance: feet moved a cell at a time on a grid, each not twice to a cell in one routine |
| `override-lock` | 13 | Buttons pressed in an order of the puzzle's own, chosen at random each time; a press out of turn puts every light out |
| `blocks` | 13 | Shapes on a board of cells, each with turnings, taken up and put down |
| `word-find` | 13 | A grid of letters with words found one at a time, letters chosen along rows and columns |
| `pachinko` | 13 | A pachinko board where two climbers race up a mountain as balls fall into holes |
| `decoder` | 14 | Keys typed are looked up in a table of substitutions and the output builds a line that must come to one of the record's words |
| `hangman` | 14 | Hangman, with outcomes for the word filled, the figure finished, and the record's own sequence of letters |
| `letter-grid` | 14 | Columns of letter cells, each row one place in a strip of letters |
| `adjust` | 14 | Pieces each set to a level by an up and a down arrow, checked by a test control |
| `paint` | 14 | Painting by regions: a color taken from its swatch, a region clicked to fill it |
| `blocking` | 14 | Sparring: the opponent's clips picked by weight, each attack aimed at a place the player must cover with the pointer before its strike frame |
| `maze-chase` | 14 | A piece moved a cell at a time by four buttons through a walled grid, pursuers stepping toward it after each move |
| `meter` | 14 | Not a puzzle the player works: one frame of a film shown by how far a timer has counted toward its full time, or by a kept value against a full value |

The puzzles of game 11 are described step by step in [puzzles.md](../../krolmeister-engine/docs/puzzles.md).
Every puzzle of every engine is solved by play in a test (see [tools-and-tests.md](tools-and-tests.md)), through test
points the puzzle names (`next` gives the next click of a plain way of solving it, and so on).

### A puzzle the engine cannot run

The package names which mechanics are puzzles and, where known, where each keeps its outcomes (`solved_at`,
`exit_at`: offsets into the record's own data of a 25-byte scene-change-with-flag). For a puzzle whose mechanic the
engine lacks, a stand-in record offers the player **Skip the puzzle** (the game carries on as if it had been solved:
the solved outcome's scene and its one flag) and **Leave it for now** (the exit outcome, or back to the scene before
when the record has none). Not knowing the record's layout, the stand-in finds its conditions by their shape at the
end of the record.
