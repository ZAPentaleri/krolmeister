# Puzzle mechanics

The puzzles of game 11, Curse of Blackmoor Manor, described mechanic by mechanic, for developers: each puzzle's record,
field by field, and its behavior step by step. Several of them are shared by other games. The other games' puzzles are
summarized in [chunk-records.md](../../docs/spec/chunk-records.md), and every record's layout is in
[chunk-record-layouts.md](../../docs/spec/chunk-record-layouts.md).

How mechanics are named:

- A mechanic has one implementation, shared by every game that has that puzzle.
- A form that differs only in layout or in which features are present is written `name:form`.
- A form that works by different rules is a version, written `name/form`, where form is the data form (the packager's
  form name) of the first games known to use it.
- The engine does not know record type numbers. The package names the mechanic for each number.

Where the behavior described here differs from the reference project's reading (ScummVM's Nancy engine), the step says
so in brackets.

## Reading the records

The extractor lists the action records of the games whose scenes are chunk files, to compare one kind of record across
games:

```sh
python -m krolmeister_extract records <folder of game folders>                 # every record type in every game
python -m krolmeister_extract records <game folder> --type 118 --dump         # the records of one type, with their bytes
python -m krolmeister_extract records <game folder> --name password           # records by the text of their description
```

Type numbers differ between games, so the same kind of record is found under other numbers by its description and
size.

## The mechanics

| Mechanic | The puzzle | Record type in game 11 |
|---|---|---|
| [`password`](#password) | Typed answers: a name and a password | 118 |
| [`set-clock`](#set-clock) | An alarm clock whose hour can be set | 170 |
| [`memory`](#memory) | Cards face down in pairs | 238 |
| [`typing-quiz`](#typing-quiz) | A typing test against the clock (balloons) | 245 |
| [`bul`](#bul) | A board game for two on a ring of cells | 218 |
| [`collision`](#collision) | Pieces that slide until something stops them | 211 |
| [`match`](#match) | A grid of tiles matched against the clock | 228 |
| [`card-game`](#card-game) | A card game for two in the manner of "go fish" | 246 |
| [`one-build`](#one-build) | A jigsaw: pieces put in their places | 234 |
| [`multi-build`](#multi-build) | Things of several kinds put into one area | 235 |

## `password`

Two typed fields: a name, and, if the record lists any passwords, a password after it. Enter checks the field being
typed in.

### Record

Offsets are from the start of the record's own data.

| Offset | Size | Meaning |
|---|---|---|
| 0 | 2 | Font for the typed text |
| 2 | 2 | Cursor blink time in milliseconds |
| 4 | 16 | Name field: left, top, right, bottom in the viewport |
| 20 | 16 | Password field |
| 36 | 16 | Area covering both fields (not used by the engine) |
| 52 | 2 + 5 × 33 | Number of accepted names, then five text slots |
| 219 | 2 + 5 × 33 | Number of accepted passwords, then five text slots |
| 386 | 25 | Outcome when solved: scene and flag |
| 411 | 49 | Sound when solved |
| 460 | 25 | Outcome when wrong |
| 485 | 49 | Sound when wrong |
| 534 | 25 | Outcome when left by the exit area |
| 559 | 16 | Exit area |

### Behavior

Emulates the behavior of game 11 (its disc release), not that of the reference project, which differs in three places
marked below.

1. On starting, both fields are empty and the cursor is on.
2. Keys accepted: letters, digits, space, backspace, enter, `. , ? ! / $ ( ) & : ; + % = -`, and 27 accented letters of
   Western European languages. Other keys are ignored.
3. A character is added only while the text is at most 30 characters long and its width in pixels is less than the
   field's width minus 20. (The reference limits the length to that of the longest answer.)
4. Backspace removes the last character.
5. The cursor is a hyphen kept at the end of the text. It is taken off before each key is handled and put back after,
   and it is switched on or off each time the blink time passes. Because of this a typed hyphen at the end of the text
   is lost at the next key.
6. Enter in the name field: the text is right if any accepted name appears anywhere in it, ignoring the case of
   unaccented letters. With no accepted names it is always wrong. (The reference accepts anything when there are no
   names.) If right and there are passwords, typing moves to the password field; if right and there are none, the puzzle
   is solved.
7. Enter in the password field: the same test against the passwords. Each password that does not match marks the attempt
   wrong, and a later match does not clear that mark: the solved sound plays, and then the wrong outcome is taken. (The
   reference treats this as solved.)
8. Solved or wrong: on the next frame the matching sound starts, unless it is named `NO SOUND`. When it has finished,
   the matching outcome is applied: go to the scene unless it is 9999, and set the flag unless it is -1.
9. Tapping the exit area leaves by the exit outcome at once. This works until the answer has been accepted, including
   while the "wrong" sound is playing.

Differences from the original that are known and accepted:

- The original holds one key at a time and drops a key that arrives before the last one was handled. The engine keeps
  them in order and handles one per frame.
- Where the text sits inside its field (left edge, resting on the bottom edge) follows the reference project and has not
  been compared.

On Android the on-screen keyboard is shown while the puzzle waits for text, and the picture slides up if the keyboard
would cover the field.

## `set-clock`

A clock showing the player's time, with an alarm mode in which the hour can be changed and set. Setting it moves the
player's clock to that hour.

### Record (game 11's layout)

| Offset | Size | Meaning |
|---|---|---|
| 0 | 33 | Picture holding the digits, lights and pressed buttons |
| 33 | 3 x 16 | Where the minutes, the hours and the AM/PM sign are drawn |
| 81 | 6 x 16 | Buttons: time, alarm, set, cancel, up, down |
| 177 | 16 | Where the mode light is drawn |
| 193 | 4 x 16 | Minute pictures: 00, 15, 30, 45 |
| 257 | 12 x 16 | Hour pictures: 1 to 12 |
| 449 | 2 x 16 | AM and PM pictures |
| 481 | 6 x 16 | Pressed-button pictures, in the order of the buttons |
| 577 | 2 x 16 | Mode light pictures: time, alarm |
| 609 | 2 | How long a button shows pressed, in milliseconds |
| 611 | 2 | Pointer shape over a button (not used on a touch screen) |
| 613 | 49 | Button sound |
| 662 | 25 | Outcome when the alarm is set |
| 687 | 2 | Seconds between pressing set and the solved sound |
| 689 | 49 | Solved sound |
| 738 | 25 | Outcome when canceled |

### Behavior

Emulates the behavior of game 11 (its disc release). Where the reference project differs is marked.

1. On opening, the time is read once and does not change while the clock is open. Hours 0 and 24 show as 12 AM, 12 as 12
   PM. Minutes show as a quarter: 0 to 15 as the first, 16 to 30 the second, 31 to 45 the third, 46 to 59 the fourth.
   (The reference divides the minutes by 15 and redraws as time passes.)
2. The alarm starts at the hour shown if the time is in the first quarter, otherwise at the next hour, always on the
   hour. (The reference starts it at the current hour.)
3. In time mode only the alarm button and cancel act. In alarm mode the time button, up, down, set and cancel act.
4. Up moves the hour one step round a 12-hour dial; AM and PM swap on reaching 12. Down moves it back; AM and PM swap on
   reaching 11.
5. A press plays the button sound (unless it is already playing), shows the button pressed for the record's press time,
   then acts. In game 11 that time is one millisecond, so the pressed picture lasts a single frame. (The reference keeps
   it pressed while the sound plays.)
6. The button the pointer is over is noted as the pointer moves, and a click anywhere in the area of the buttons acts on
   the button noted last, even if the click is not on a button. This is reproduced: the pointer moves by the steering
   pad or a mouse as well as by a tap.
7. Set: after the record's delay the solved sound plays (unless `NO SOUND`); when it ends, the player's clock is set to
   the alarm's hour, on the hour, and the solved outcome is applied.
8. Cancel leaves by the cancel outcome. While the cancel button shows pressed, the display shows the time, whichever
   mode it was in.
9. A click during the wait after "set" starts another press. This is reproduced; it can undo a pending set if cancel is
   tapped.

Setting the alarm changes the hour and the minutes only. The day stays as it is, even when the hour set has already gone
by, as in the original.

## `memory`

Cards face down in pairs. Two that match stay showing; two that differ turn back. Won by finding enough pairs within a
number of tries, lost when the tries run out.

### Record (game 11's layout)

| Offset | Size | Meaning |
|---|---|---|
| 0 | 33 | Picture holding the faces |
| 33 | 12 x 16 | Face pictures |
| 225 | 3 x 16 | Page marker pictures |
| 273 | 24 x 16 | Card places on a page |
| 657 | 16 | Where the page marker is drawn |
| 673 | 9 x 16 | Page-change areas: for each page shown, the area that leads to each page |
| 817 | 4 | Time before two differing cards turn back, in milliseconds |
| 821 | 4 | Faces in play, as a percentage of the faces available |
| 825 | 4 | Pairs needed to win, as a percentage of all pairs; -1 means use the next field |
| 829 | 4 | Pairs needed to win, as a count |
| 833 | 4 | Most tries allowed |
| 837 | 1 | Whether the pointer changes over a card |
| 838 | 1 | Whether a pair may be split across pages |
| 839 | 5 x 4 | Pages, cards across, cards down, faces across and down in the picture |
| 859 | 1 | Whether page markers are used |
| 860 | 27 x 182 | Remarks: a sound and the key of a caption. 1 for the first card, 1 for the second, 5 for a match, 10 for a mismatch, 10 for winning |
| 5774 | 26 | Outcome when won (the flag's value takes two bytes) |
| 5800 | 26 | Outcome when lost |

### Behavior

Emulates the behavior of game 11 (its disc release). Where the reference project differs is marked.

1. Faces in play: the percentage of the faces available, at least 4. Pairs needed: the percentage of all pairs or the
   count, at least 2 and at most all of them. With one page, pairs are never split across pages.
2. Dealing: going through the places in order, each empty one gets a face not yet used (once every face is used, any
   face at random), and the same face goes to an empty place chosen at random on the same page, or anywhere if pairs may
   be split.
3. A card answers a click only from 3 pixels inside its edges, and only if it is face down.
4. First card: it turns and the first-card sound plays. Second card: it turns, the second-card sound plays, and the try
   is counted.
5. A match: both stay showing. If the puzzle is not thereby won, one of the match remarks that has a sound is played,
   chosen at random.
6. A mismatch: if the puzzle is not thereby lost, one of the mismatch remarks is played the same way. The two cards turn
   back once the turn-back time has passed, and no card can be turned until then.
7. Won: pairs found reach the number needed with tries not over the limit. Lost: pairs found are short of the number
   needed with tries at the limit. (The reference has no limit on tries and no losing; it reads the limit as unused and
   the second outcome as an unused alternate.)
8. On winning, one of the winning remarks is played if any has a sound, and the won outcome is applied when it ends. On
   losing the same happens with a mismatch remark and the lost outcome.
9. A remark with a caption key shows that caption. (The reference plays one fixed match sound and no captions.)

Known differences, accepted:

- Random choices are made with this engine's generator, so a given start does not deal the same layout as the original
  would. The method is the same.
- The sound the original plays when the page is changed has not been identified, so changing page is silent. Game 11 has
  one page.
- At the start the original calls a routine when the "pointer changes" field is set; what it does is not established and
  it is not reproduced.

## `typing-quiz`

A typing test against the clock: balloons carrying a character appear, and typing the character pops the balloon. At the
end the rate of popping is compared with a target.

### Record

| Offset | Size | Meaning |
|---|---|---|
| 0 | 33 | Picture |
| 33 | 2 + 20 x 16 | Number of balloon pictures, then the pictures |
| 355 | 16 | Burst picture |
| 371 | 2 + 20 x 16 | Number of places, then the places |
| 693 | 10 x 16 | Digit pictures for the score |
| 853 | 10 x 16 | Digit pictures for the time |
| 1013 | 16 | Colon picture for the time |
| 1029 | 4 x 4 | Where the score and the time are drawn |
| 1045 | 2 x 4 | Gap after each score digit and each time digit |
| 1053 | 16 + 4 | Message picture shown when time is up, and how long it stays, in milliseconds |
| 1073 | 3 | Exact case wanted; digits included; wider character range |
| 1076 | 30 | Further characters allowed |
| 1106 | 2 x 2 | Shortest and longest life of a balloon, in seconds |
| 1110 | 2 x 2 | Fewest and most balloons at once |
| 1114 | 2 | Length of the test in seconds |
| 1116 | 2 | Divisor of the score (2 in game 11, whose display reads "words per minute") |
| 1118 | 2 | Score that counts as nearly passing |
| 1120 | 2 | Target score |
| 1122 | 2 x 2 | Percentage of the last score to use as the target instead, and its floor |
| 1126 | 3 x 49 | Sounds: pop, wrong key, balloon gone |
| 1273 | 22 | Scene when passed, and a flag to set |
| 1297 | 49 | Sound when passed |
| 1346 | 22 + 2 x 2 | Scene when not passed; flag for nearly passed; flag for failed |
| 1372 | 2 + 16 | Pointer shape over the exit area, and the exit area |

### Behavior

Emulates the behavior of game 11 (its disc release). Where the reference project differs is marked.

1. Target: the record's, unless the percentage is set and the test has been taken before since the game was started or
   loaded; then that percentage of the last score, but not below the floor.
2. Start: a random number of balloons within the limits. Each takes a random free place, a random picture, a random
   allowed character and a random life.
3. Characters: letters of both cases; digits if the record includes them; the further characters listed, where they fall
   in the range drawn from. The range runs from the digits (or the capitals) up to the small letters, a little further
   with further characters, to 255 with the wider range. The first balloons of a test draw from the range the test
   before set; in the program's first test that range runs from the lowest allowed character as far again above it (up
   to 0x81 from the capitals, 0x5F from the digits, so with digits no small letters at first).
4. A typed character pops the first balloon carrying it. Unless exact case is wanted, a letter matches in either case.
5. Any key the keyboard hands over that pops nothing plays the wrong-key sound: the keyboard hands over letters, digits,
   Backspace, Enter, the space, the marks . , ? ! / $ ( ) & : ; + % = - and 27 accented letters; other keys never reach
   the puzzle. A key above 127 is compared as a signed character, so it pops nothing.
6. A popped balloon shows the burst picture for one second, then goes; up to two new balloons come.
7. A balloon whose life has passed goes, with the gone sound; balloons going at the same moment are followed by one
   top-up of up to two.
8. Score = pops / (divisor x seconds gone) x 60, cut to a whole number, once a second has gone and something has been
   popped. (The reference leaves out the divisor, which doubles every score in game 11.)
9. Display: the score as plain digits; the time left as minutes and seconds, two digits each with a colon between, 00:00
   until the test's first moment. (The reference shows seconds as one number.)
10. When the time is up: the message is shown for its time. Score at or above the target is a pass, and the pass sound
    plays; otherwise at or above the "nearly" score counts as nearly.
11. Then: passed goes to the pass scene and sets its flag. Otherwise the other scene, setting the nearly flag or the
    failed flag.
12. Clicking the exit area during the test ends it at once as failed. (The reference has no exit and reads these bytes
    as unused.)
13. The letters are drawn in font 10, which the original fixes for this puzzle, each with its own bottom row 6 below the
    middle of the balloon's place and its left 8 left of the middle.

When so many balloons go at once that two new ones would still leave fewer than the minimum, the count is set to the
minimum but the number of new balloons is never set: it takes the unset-number sentinel (the largest 16-bit number), so
every free place gets a balloon.

Known differences, accepted: random choices are equivalent, not the same sequence; keys are queued and handled one a
frame, where the original holds one key and drops any that arrive before it is handled.

On Android the on-screen keyboard is shown during the test and the picture is shrunk to fit above it.

## `bul`

A board game for two on a ring of cells. Each side has one piece on the board and spare pieces waiting; the pieces move
in opposite directions by throws of four corn dice. Landing on the other piece captures it. Whoever captures all the
other side's pieces wins.

### Record

| Offset | Size | Meaning |
|---|---|---|
| 0 | 33 | Picture |
| 33 | 3 x 2 | Cells on the ring; pieces a side; throws a turn (the program always allows two) |
| 39 | 1 | Zero if the program plays the opponent |
| 40 | 1 | Whether that opponent passes by position (otherwise at random) |
| 41 | 2 x 2 | Starting cells of the player and the opponent, counted from 1 |
| 45 | 8 x 16 | Where each side's four dice are drawn |
| 173 | 15 x 16 | Cells |
| 413 | 4 x 6 x 16 | Player's barracks and jail places, opponent's barracks and jail places |
| 797 | 5 x 16 | Roll, pass and reset buttons; the two turn lights |
| 877 | 8 x 16 | Dice pictures: four looks, each unmarked and marked |
| 1005 | 13 x 16 | Pictures: the two pieces, each capturing, barracks, jail, the three buttons pressed, the two lights, the pass button disabled |
| 1229 | 4 x 49 | Sounds: move, roll, pass, reset |
| 1425 | 2 x 732 | Each side's voice: channel, volume, and 22 line names in tables of 1, 1, 4, 4, 4, 4, 4 |
| 2889 | 22 + 3 + 3 | Scene when the game is finished; flag and value for a win; flag and value for a loss |
| 2917 | 25 | Outcome when given up |
| 2942 | 16 | Exit area |

The voice tables, in order: opening, passing, starting a turn, ending a turn, capturing, winning, giving up.

### Behavior

Emulates the behavior of game 11 (its disc release). Where the reference project differs is marked.

1. Start: pieces on their starting cells, the player to move. The opponent's opening line is spoken.
2. A turn is two throws. The pass button works only for the second.
3. A throw: four dice, each marked or not at random and shown in one of four looks. The move is the number marked; none
   marked counts as five.
4. After the button, 800 ms pass (1000 for an opponent played by the program), then the piece moves a cell at a time,
   200 ms apart (400 for that opponent), with the move sound. The player's piece goes up the ring, the opponent's down.
5. Ending on the other piece's cell captures it: the capturing line is spoken, the capture shows for 1200 ms, then the
   board is set up again and the player moves next, whoever captured.
6. Otherwise the turn moves on. After a side's second throw its turn-ending line is spoken, then the other side's
   turn-starting line. After a pass, the passing line, then the turn-starting line.
7. The program's opponent always throws first. For its second throw: by position, it passes if the gap from the player's
   piece to its own is more than five cells (counting round the ring when the player is ahead); otherwise it tosses a
   coin. Its button shows pressed for 300 ms; the player's for 250. Its pass makes no sound.
8. While a line is being spoken nothing can be clicked, and while the program's opponent has the move nothing can be
   clicked either, the exit included. (The reference lets the exit work at any time.)
9. Reset: when its sound has ended, all captures are undone and the board is set up again.
10. Win or loss: the winner's line is spoken, then the finished scene, with the win flag or the loss flag.
11. Exit: the player's giving-up line is spoken, then the given-up outcome.
12. The roll button answers from 5 pixels above to 5 below its picture; the pass button from 10 pixels inside each side
    and shifted 5 down.

How spare and captured pieces are laid out in the barracks and jail rows follows the reference project; which pieces are
drawn, and when, emulates the original.

Known differences, accepted: random choices are equivalent, not the same sequence.

## `collision`

Pieces on a grid that slide until something stops them. Each has a home cell; solved when all are at home.

### Record

| Offset | Size | Meaning |
|---|---|---|
| 0 | 33 | Picture |
| 33 | 1 | Whether the board is kept as it was left between visits (0: it starts afresh each time) |
| 34 | 3 x 2 | Rows, columns, pieces |
| 40 | 8 x 8 x 2 | The grid: 0 empty; 1 to 10 the home of that piece; 16, 17, 18, 19 a wall on the cell's left, top, bottom, right; 20 a block |
| 168 | 10 x 4 | Where each piece starts: column, row |
| 208 | 10 x 16 | Piece pictures |
| 368 | 10 x 16 | Home pictures (none in game 11: the homes are in the scene's art) |
| 528 | 3 x 16 | Upright wall, level wall and block pictures (none in game 11) |
| 576 | 2 x 4 | Where the grid starts in the viewport |
| 584 | 2 | Width of the line between cells |
| 586 | 2 | Steps a piece takes to cross one cell |
| 588 | 3 | Not known; zero in game 11 |
| 591 | 3 x 49 | Sounds: sliding, stopping at home, stopping elsewhere |
| 738 | 25 | Outcome when solved |
| 763 | 2 + 49 | Seconds before the solved sound, and the sound |
| 814 | 25 | Outcome when left |
| 839 | 16 | Exit area |

### Behavior

Emulates the behavior of game 11 (its disc release). Where the reference project differs is marked.

1. The byte at 33: when 0 the pieces start from their starting cells on every visit; otherwise the board is as it was
   left, for as long as the program runs. (The reference takes 0 to mean the pieces are placed at random.)
2. A cell is as wide and tall as the first piece's picture less one pixel; cells are separated by the line width.
3. Pushing: a click in the outer quarter of a piece's width, on its left or right, pushes it that way; a click in the
   upper or lower half of the middle part pushes it up or down. The click counts only if the piece can move that way.
   (The reference uses 10-pixel strips along each edge.)
4. A piece cannot move past the edge of the board, through a wall on its own cell's side or on the facing side of the
   next cell, into a block, or into another piece.
5. A pushed piece slides a cell in the record's number of steps, takes its place in the next cell, and goes on while it
   can. Homes do not stop it.
6. Where it stops, the home sound plays if the cell is its own home, otherwise the other stopping sound.
7. When every piece is at home: after the record's delay the solved sound plays, and when it ends the solved outcome is
   applied.
8. A click that pushes nothing and lies in the exit area leaves by the exit outcome. Pieces are tested before the exit
   area, so the exit area does not work where a piece that can be pushed lies over it.

Known differences, accepted: the original's steps per second are not known, so a step is one engine tick (about 30 a
second). Wall, home and block pictures are drawn where the original's set-up routine puts them, but game 11 has none, so
that drawing is untested.

## `match`

A grid of tiles against the clock. Two clicks swap two tiles; a swap that leaves three or more of a kind in a line
scores, adds time and replaces those tiles. Reaching the target score wins.

### Record

| Offset | Size | Meaning |
|---|---|---|
| 0 | 2 x 33 | Picture of the tiles; picture of the score screen |
| 66 | 3 x 2 | Rows, columns, kinds of tile (the last kind is never dealt) |
| 72 | 16 | Shuffle button, pressed |
| 88 | 26 x 16 | Tile pictures |
| 504 | 64 | Not known; zero in game 11 |
| 568 | 1 + 1 | Whether the matched kind is shown beside the board; padding |
| 570 | 2 | Font for the numbers |
| 572 | 2 | Not known |
| 574 | 33 | A label (empty in game 11) |
| 607 | 26 x 33 | A name for each kind (empty in game 11) |
| 1465 | 132 | Not known; zero in game 11 |
| 1597 | 1 | Whether the numbers are shown |
| 1598 | 2 + 4 + 2 | Seconds allowed; target score; points per matched tile |
| 1606 | 16 | Picture of a matched tile |
| 1622 | 5 x 2 | Seconds added for a run of 3; points and seconds added for 4; points and seconds added for 5 |
| 1632 | 4 x 2 | Where the grid starts; gap between rows; gap between columns |
| 1640 | 8 x 16 | Areas: label, shuffle button, target, score, time, matched kind's name, matched kind's picture, score-screen positions |
| 1768 | 2 | Seconds the score screen stays |
| 1770 | 3 x 49 | Sounds: a run, shuffle, a click on a tile |
| 1917 | 25 | Outcome when won |
| 1942 | 2 | Seconds between the end of a round and the score screen |
| 1944 | 49 | Sound at the end of a round |
| 1993 | 25 + 16 | Outcome when left; exit area |

### Behavior

Emulates the behavior of game 11 (its disc release) in its rules and timings. Where the reference project differs is
marked.

1. Dealing: each tile is any kind but the last, chosen at random until it differs from the tile above and the tile to
   the left.
2. The first click on a tile picks it; the second swaps it with the tile clicked, wherever that is. Nothing shows which
   tile is picked, and a second click on the same tile is a swap with itself. (The reference un-picks on a second click
   of the same tile.)
3. After a swap the first tile is checked for a run through it, upright and level; on the next tick, the second tile.
4. A run of 3 or more scores per tile. A run of 3 adds time; 4 and 5 add points and time. The score is held at the
   target.
5. Matched tiles show the matched picture for at least 800 ms; the run sound repeats, and the tiles are replaced when
   the 800 ms have passed and the sound has ended.
6. Shuffle: after 250 ms everything is dealt again; the button shows pressed meanwhile. (The reference waits 500 ms.)
7. Each tick the time left is shown as minutes and seconds. The round ends when the score reaches the target, or when
   less than half a second is left.
8. End of round: the end sound plays; after the record's first wait, and then the record's second wait with the score
   screen showing, the round's score takes its place among the best five. A win then applies the won outcome; otherwise
   a new round starts. (The reference ignores the first wait and instead waits for the end sound to finish.)
9. The exit area leaves by the exit outcome while a round is being played.

Drawing, from the original's drawing code: text in an area starts at the area's left edge with its foot on the area's
bottom edge. On the score screen the round's score and the best five are placed from the record's four numbers, with a
row as tall as the width of a "T" in the record's font plus 13. In the engine's picture the board's numbers sit
correctly in their signs, but the list of best scores does not line up with its labels (the rows come out 33 pixels
apart where the labels are 28 apart). The behavior was checked a second time, together with the letter widths, and gives
the same 33 (a "T" of 18 in font 2, the font's spacing of 2, and 13); so the original's list may itself sit askew of its
labels. This needs the comparison.

Text that the game keeps in its own program (taken from the player's package when the game runs): the two words shown
when a round ends and the pattern the time is written in are kept in the original's program, not in the game data. They
are game content, so they are written nowhere in the engine or the packager. The packager records where they sit in the
program (the manifest's `exe.texts`) and the engine reads them from the package's copy of the program. If a package does
not place them, no words are shown and the time is written plainly as minutes and seconds.

Known differences, accepted: random choices are equivalent, not the same sequence. The best five scores are kept while
the app runs, as the original keeps them while it runs.

## `card-game`

A card game for two in the manner of "go fish". The cards form a grid of columns (kinds) and rows; three of a column
make a set. A side asks the other for a column it holds one or two of. If the other has any, it hands them over and the
asker goes again; if not, the asker draws a card and the turn passes. When the cards run out, the side with more sets
wins.

### Record

| Offset | Size | Meaning |
|---|---|---|
| 0 | 33 | Picture |
| 33 | 1 | Whether the opponent thinks about what to ask for |
| 34 | 1 | Whether a side goes again when the card it draws is of the column it asked for |
| 35 | 1 | Which side starts |
| 36 | 1 | Equal scores: 255 a tie; 2 the side that reached for the last card wins; 0 the opponent wins; otherwise the player wins |
| 37 | 3 x 2 | Columns, rows, rounds of dealing |
| 43 | 4 x 16 | Turn markers: two pictures, two places |
| 107 | 4 x 13 x 16 | Card faces, by row and column |
| 939 | 13 x 16 | The button under each column, pressed |
| 1147 | 16 | Picture of the mark for a finished set |
| 1163 | 2 x 13 x 16 | Where each side's set marks go |
| 1579 | 2 + 2 + 4 | A card flip: its number of frames, how far apart the frames lie in the picture, and milliseconds a frame |
| 1587 | 2 x 16 | Show-places: where a card is shown while it changes hands |
| 1619 | 13 x 16 | The button under each column (empty when the player clicks cards) |
| 1827 | 3 x 13 x 16 | Where the player's cards lie |
| 2451 | 2 x 264 | Two hand animations, "a card is delivered" then "there is no card": frames, repeats, milliseconds a frame, 15 pictures, a place |
| 2979 | 4 x 33 | Sounds: button, card moving, card dealt, drawing a card |
| 3111 | 2 x 829 | Each side's lines, opponent first: volume, then 13 asks (one per column), 5 "go fish", 3 handing over, 2 scoring, 2 winning |
| 4769 | 3 x 33 | Lines for a tie |
| 4868 | 2 + 2 + 20 | Scene when the game ends; scene for a tie; their shared settings |
| 4892 | 2 x 2 | Flag set when the player wins; flag set on a tie |
| 4896 | 22 | Scene when left by the exit |
| 4918 | 16 | Exit area |

### Behavior

Rules and order emulate those of game 11 (its disc release). The reference project's version is a looser reconstruction
and differs in most details (its own timings, a different way for the opponent to choose, ties going to the player, no
draw rules); it was not used.

1. The deal: every card starts on the table. For each round the opponent draws a card, then the player.
2. A draw takes a random card still on the table. While more cards remain than there are columns, a card that would give
   the side three of a column is never drawn.
3. On the player's turn, a column is asked for by its button, or by clicking one of the player's own cards where there
   are no buttons. Only columns the player holds one or two of can be asked for.
4. On the opponent's turn, after a second's wait it chooses at random any column it holds one or two of (it has no
   preference for pairs). If the record says it thinks, it avoids columns it has asked for since the turn came to it
   while it has more columns to ask for than it has asked for.
5. Before asking, a side whose cards are all in finished sets draws a card.
6. The asker's line for that column is spoken. Then the other side's cards of that column pass across one at a time.
7. If any passed: the other side's "handing over" line; the asker has a set if it now holds three, with its scoring
   line; the asker goes again. A side left with no cards, or only finished sets, draws one.
8. If none passed: the other side's "go fish" line (in the layout with hand animations the opponent shows an empty hand
   in its place); the asker draws. If the drawn card completes a set it is scored. The asker goes again only if the
   record says so and the card is of the column asked for; otherwise the turn passes.
9. A draw with no cards left ends the game: the higher score wins; equal scores go by the record: 2 the side that
   reached for the last card, 0 the opponent, any other value (255 among them, Jane's game) the player. Equal scores are
   never a tie: the record's tie lines, tie scene and tie flag are never used. The winner's line is spoken; after it the
   winner's marker blinks for two seconds and the game goes to the end scene, setting the flag for a player's win. When
   the winner has no line (the automaton's records have none for the automaton), the end comes only after a line already
   under way; otherwise play stays at the table, and the exit is the only way on.
10. The exit area leaves by the exit scene at any time except while a line or sound of the game is being heard out, and
    not once the game is over.
11. A set completed by a draw other than the one in step 8 is never scored: the original has no check there. This is
    reproduced.

How a card changes hands, in the layout that has the hand pictures (emulating the original, stage by stage). For the
player, for each card: a hand delivers it; it flips face up in the first show-place, stays half a second, and flips face
down again; it then lies among the player's cards and flips face up over its own picture there. For the opponent: the
hand plays once, and a card of the opponent's own from the column it asked for shows and hides in the first show-place;
then each card taken leaves the player's cards, flipping face down where it lay, and shows and hides in a show-place,
the first taken in the first place and a second in the second. A flip is the card's picture stepped across a strip of
frames, with half a second after it. In this layout neither side says a hand-over line, and when the player has no card
for the opponent there is a wait of 0.3 seconds in place of a line. When nothing can be handed to the player, a second
hand animation plays in place of the opponent's "go fish" line, then a 0.3 s wait. While a hand moves the move sound
starts again whenever it has ended, as the deal sound does while a card flips. In the layout without the hand pictures
the cards change hands at once and the lines are said.

What the game draws stays on the screen until drawn over or wiped. At every moment the player's places are drawn (a
card) or wiped (none), and the turn markers likewise (once the game is over, the marker place of the side whose turn it
was, unless it won, is covered with the scene's picture from the other marker's place, as the original copies it); the
hand pictures' places are wiped when a hand animation ends and when a card has flipped face down in the first
show-place; both show-places are wiped as a card comes to lie among the player's cards and once the opponent has taken
its cards. So a card flipped face down in the second show-place stays there until then, and the frames of a flip are
drawn over what the show-place already holds.

A line is chosen at random among those present. A step that asks for a line the record lacks stays as it is and is taken
again at the next moment (a scoring step scores again), except the asking line, which is simply left out; without a
hand-over line the asking is looked at again, and with nothing left to take the asker goes fishing. The game's own
records lack only the automaton's winning line (see 9).

Filled in: where the opponent holds no column it can ask for, or every column it could ask for has been asked for since
the turn came to it, the original searches without end and the program stops. Here, in the first case, play stays as it
is when the cards have run out (the only way to reach it) and the turn goes to the player otherwise; in the second a
column already asked for is asked for again.

Every line and sound of this game plays on channel 8, at the player's loudness (the second of the record's two), as in
the original.

Known differences, accepted: random choices are equivalent, not the same sequence.

## `one-build`

The jigsaw: pieces to be put in their places. Record type 234 in game 11.

### Record (game 11's layout)

3,847 bytes, then the conditions. Offsets in hexadecimal.

| At | What |
|---|---|
| 0 | Picture name |
| 21 | Number of pieces (word; at most 20) |
| 23 | Byte: a piece put down away from its place goes back to where it started (0 in game 11) |
| 24 | Byte: pieces can be turned (1) |
| 25 | Byte: turned by a handle at the piece's top-left corner instead of the right button (0); the handle's height and width follow (words, 10 and 10) |
| 2a | Byte: use the tolerance (1); the tolerance in pixels follows (word, 6) |
| 2d | Byte: pieces must be placed in a set order (0); the order follows (20 words) |
| 56 | Byte: pieces take their layer from a list (0); the list follows (20 words) |
| 7f | 20 piece entries of 42 bytes: picture area; a second picture area (empty in game 11); its place; where it starts; byte, quarter turns at the start; byte, starts in its place |
| 5a7 | The board's area; 5b7: an area the pointer must be in for a piece to be put down (empty) |
| 5c7 | An animation: picture name, place, 5f8 the area of a "check" control, 608 frame layout, 614 its sound (all unused in game 11) |
| 645 | Sound for "not solved yet" after the check control |
| 676 | Sound for a turn; 6a7 for picking up; 6d8 for putting down, with two other names to be chosen among by chance |
| 74b | What is said when a piece goes into its place: a sound, two other names, three caption keys, three texts of 200 bytes |
| a79 | The same for a piece put down outside the board's area |
| da7 | Pointer kind over pieces (word), then over the exit (word) |
| dab | Solved outcome; dc4 solved sound; df5 its caption key; e16 its text |
| ede | Exit outcome; ef7 exit area |

### Behavior

Emulates the behavior of game 11 (its disc release).

1. Pieces are not dragged with the button held. A click on a loose piece picks it up and it follows the pointer,
   centered on it and kept inside the view; a second click puts it down.
2. Of the loose pieces under the pointer, the one on top is picked up. A piece put down goes on top of every piece it
   overlaps.
3. Picking up and putting down each play their sound and start a wait of 0.3 seconds, during which clicks do nothing.
4. A held piece is over its place when it is unturned and its whole outline lies within the place's outline grown by the
   tolerance on every side. Put down there, it goes exactly into its place and cannot be picked up again. Put down
   anywhere else it stays where it was put (or goes back to its start, if the record says so).
5. A click of the right button turns the held piece a quarter turn clockwise about its middle. On a loose piece that is
   not held it turns it and also picks it up.
6. After the put-down wait: if the piece went into its place, the record's remark for that is said (none in two of game
   11's scenes, a silent sound in the third) and the puzzle is tested; if it was put down outside the board's area the
   other remark is said.
7. Solved when every piece that has a place is in it. The solved sound plays with its caption, and when it ends the
   solved outcome is applied.
8. A click in the exit area, with nothing held and no piece under the pointer, leaves by the exit outcome.
9. The pointer shows the record's kind for pieces over a loose piece and while one is held, and its kind for the exit
   over the exit area.

Added for touch, not in the original: a press on a loose piece that moves before it is let go is taken as pick up, carry
and put down, so a piece can be dragged with a finger.

Known differences: the original puts a piece down where it was on the frame before the click; here it is put down where
it is at the click. The check control, the animation, the set order, layers from a list and the corner handle are read
from the record, and all but the animation are acted on, but no game looked at uses them, so they are untested. The
second picture area of a piece is handled as the original does (the first picture shows while the piece lies where it
started) and is likewise untested.

## `multi-build`

Things of several kinds to be put into one area. Record type 235 in game 11, where it is used twice: arranging plants in
a planter (scene 2348) and putting ingredients in a tray for the oven (scene 3600). It behaves much like the jigsaw.

### Record (game 11's layout)

2,612 bytes, with no conditions after it. Offsets in hexadecimal.

| At | What |
|---|---|
| 0 | Picture name; 21: name of a picture of close-ups (`NO_FILE` for none) |
| 42 | Byte: things are kept between visits (0 in both) |
| 43 | Number of kinds (word; at most 20) |
| 45 | How many things make "enough" to be judged (word) |
| 47 | Byte: finishes by itself when right |
| 48 | Byte: things can be turned; 49: by a corner handle, whose height and width follow (words) |
| 4e | The area things go into |
| 5e | Byte, mode: 0 plain; 1 a thing may also be set on top of another; 2 a thing put in is counted and goes back to rest |
| 5f | Byte: things in the area may not overlap |
| 60 | An animation: picture name, place, frame layout (unused in game 11) |
| 99 | 20 kinds of 53 bytes: picture area as it rests; where it rests; picture area while held and in the area (empty: the same picture); close-up's area in the close-up picture; where the close-up shows (empty: over the thing); byte, a source; byte, how many are wanted (0: any number); byte, must not be in the area |
| 715 | Sound for a turn; 746 picking up; 777 putting down; 7a8 "does not go there", with a caption key and text |
| 8c2 | Pointer kind over things (word), then over each of the two finish areas |
| 8c8 | Solved outcome; 8e1 solved sound; 912 its caption key; 933 its text |
| 9fb | Exit outcome; a14 and a24: two areas that finish the puzzle when clicked |

### Behavior

Emulates the behavior of game 11 (its disc release).

1. A click on a thing picks it up and it follows the pointer, centered on it; a second click puts it down. As in the
   jigsaw there is no dragging with the button held, the topmost thing under the pointer is the one picked, and a thing
   put down goes on top of what it overlaps.
2. Where the record has a close-up picture, the first click on a thing shows its close-up, and a click on the close-up
   picks the thing up.
3. A source hands out a new thing every time: another appears where it rests. A thing from a source that is in the area
   cannot be picked up again.
4. A held thing fits when the pointer, by half the thing's size each way, lies strictly inside the area. If the record
   forbids overlapping, it does not fit where it would overlap a thing already in the area by 3 pixels or more both
   across and down.
5. Put down where it fits, it stays and counts as in the area. Put down anywhere else, the "does not go there" sound and
   caption play if the record has them, and it goes back to where its kind rests, the right way up.
6. A right click turns the held thing a quarter turn clockwise; on a thing not held it also picks it up.
7. Judging happens each time a thing is put into the area, and when a finish area is clicked. "Enough" counts the things
   in the area that are not from sources, plus every thing ever taken from a source, wherever it ended up. With too few:
   the exit outcome's flag is set to the opposite of its value. With enough: the exit's flag is set to its value, and
   the solved flag is set to its value if nothing unwanted is in the area and every kind with a wanted number has
   exactly that many, otherwise to the opposite.
8. When right, the puzzle finishes at once if the record says so (the planter), playing the solved sound first. A click
   on a finish area ends it either way: by the solved outcome's scene if right, otherwise the exit outcome's. The flags
   are set by the judging, not by leaving.
9. The pointer shows the record's kind for things over a thing that can be picked up and while a held thing fits;
   another shape while it does not fit; and the record's kinds for the finish areas.

Known differences: the animation is not played; things are not kept between visits (no game looked at asks for it); the
original compares the held thing's place one frame late, as in the jigsaw. Modes 1 and 2 and the corner handle are acted
on but untested.

One oddity kept: for the overlap rule the original looks up "is this kind in the area" by a thing's number in its list,
not by its kind. That is the same for the first thing of each kind, which is all the planter has.
