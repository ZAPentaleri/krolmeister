# Tools and tests

The command-line tools that run the core without a screen, the facts report they write, and the aids that let a test
play a game by itself; for developers.

## Command-line tools

All five (`krolrun`, `krollua`, `krolassets`, `kroltouch`, `krolreplies`; and `krolneo`, NEO's test tool, in a build
with NEO: [neo-package-format.md](neo-package-format.md)) are built from `krolmeister-engine/core/tools/` for Windows
(`krolmeister-emu/platforms/windows/build.cmd`), for Node (the container build) and for each Android ABI.

### krolassets, kroltouch, krolreplies

`krolassets PACKAGE` checks the asset side of a package: decodes a spread of everything in it (`--all`, `--sample N`)
and reports failures. `kroltouch SCRIPT...` runs scripts of touches through the touch-to-pointer translation and
checks the pointer. `krolreplies PACKAGE --program SCENARIOS` runs the game program's reply routines (games up to 11)
on test cases; `krolreplies --reply-compare GAME TABLE PROGRAM` compares a reply table with those routines. What they
share is in `core/tools/tool_common.h`.

### krolrun (chunk games)

`krolrun PACKAGE OUT SCRIPT` runs a game without a screen from a script and exits with 0 if every `expect` held. Every
script starts from random seed 1, so a test plays the same way every time. The full command list is at the top of
`core/tools/krolrun.cpp`; the groups:

| Group | Commands |
|---|---|
| Time and input | `wait MS`, `settle`, `tap X Y`, `tap @NAME`, `point NAME`, `hold`, `follow @NAME MS`, `move`, `rclick`, `drag`, `keydown`, `type TEXT`, `type @NAME`, `key N`, `choose N` |
| State | `scene N [FRAME]`, `flag N V`, `item N`, `take N`, `view N`, `difficulty N`, `clock MINUTES`, `resource N V`, `seed N`, `settings ...`, `startmenu`, `phone`, `notebook`, `save [FILE]`, `restore [FILE]`, `presentation modern\|classic` |
| Checks | `expect screen`, `expect pointer`, `expect flag`, `expect set`, `expect notset`, `expect visits`, `expect hour`, `expect item`, `expect resource`, `expect log`, `expect text`, `expect iff-log`, `expect view lit` |
| Control | `while scene N` ... `end` |
| Pictures | `shot NAME`, `pointers NAME`, `pointer on\|off`, `outlines`, `marks`, `targets` |
| Surveys | `hotspots`, `places`, `records N`, `facts`, `program` |
| Self-play | `solve`, `explore SECONDS [SEED [SCENE...]]`, `explore-tries N`, `explore-drawn on\|off`, `drive SECONDS [SEED]`, `relive FILE`, `playonly`, `keep FLAGS`, `links FILE` |

`tap @NAME`, `type @NAME`, `expect text NAME` and `follow @NAME` ask the running puzzle (or another record) for a named
point or text (`Record::testPoint`, `Record::testText`): every puzzle names its parts, its way out, and `next`, the next
click of a plain way of solving it, worked out from its own state.

### krollua (scripted games)

| Mode | What it does |
|---|---|
| `play SECONDS OUT [EVERY_MS [click X Y AT \| move X Y AT \| type TEXT - AT \| key CODE - AT \| goto SCENE FLAGS AT \| auto - - AT]...]` | Runs the game unheard, doing those things at those times, saving its screen every so often; `auto` plays Lights, Camera, Curses! by itself |
| `sweep [SECONDS]` | Goes to every numbered scene in turn and prints what the log says of each |
| `serve` | The game driven by another program, a command a line on standard input: `tick MS`, `click X Y`, `up X Y`, `down X Y`, `key CODE`, `type TEXT`, `lua CODE`, `shot FILE`, `quit` |
| `replay ROUTE [OUT [EVERY]]` | Plays a recorded route again and checks that the game says exactly what it said when recorded |

Environment: `KROL_SAVES` (the save folder), `KROL_ROUTE` (record a route under `serve`), `KROL_REPLAY_SCENES`,
`KROL_BONUS=0`, `KROL_PROFILE=1`. The stand-in typefaces are looked for in a `fonts` folder where it runs.

## The facts report

`krolrun`'s `facts` writes `facts.txt`: a line for every record of every scene,

```text
SCENE INDEX TYPE | CONDITIONS | FACTS
```

with the record's conditions as `kind:label:value` (with the four time fields after it for a condition on the
player's clock), joined by `&` and `|` with brackets as the record has them; and what it can bring about, each as `s`
(a scene), `f` (a flag given a value), `i` (an item given or taken), `w` (the game won), `p` and `g` (the replies and
goodbye the game's program adds for a character), `b` (a way back), each `=VALUE`, with conditions of its own in
brackets (`h12` is item 12 in hand; `exit` marks an outcome come by through a puzzle's way out). The replies the game's
program adds are found by running its routines on some thousands of made-up states; a reply's conditions are what all
the states it was offered in had in common. Lines starting `item N after-use K` give each item's use; `camera-subject`
lines give the camera's subjects. What the engine logged while reading goes in `facts-log.txt`.

## Self-play

### The automatic player (`explore`)

Keeps every new state it reaches (scene, flags, items, hour) with the way there, goes back to the rarest states,
planning from the facts toward the least that must still happen for the win, and does there whatever has been done
least. It knows nothing of the game and cannot solve puzzles; it ends a running puzzle through the test hook now and
then. With drawing off it runs sixty to a hundred and fifty times faster than life (sounds are silent stand-ins of the
same length).

### The driver (`drive`)

Takes a game forward along a plan worked back from the win (`core/src/testaids/explorer.h`), playing every puzzle by
play:

- **Rules from facts.** Every fact becomes a rule: what it gives (a scene, a flag, a flag cleared, an item), the
  scene it is done in, the conditions it needs (groups of alternatives) and those it forbids. A scene's own flags are
  kept per scene. Rules of their own kinds are made for phone calls, camera pictures (one per subject, needing the
  camera item), dialing, and items opened from the inventory (from anywhere).
- **Planning.** Each step, from what the game has now, rules are applied in rounds until the win is reached; the plan is
  the chain back from the win, and the first step of it that can be taken here is taken (walking to its scene by the
  rules that give scenes). A flag wanted clear as one of several alternatives ("this clear or that set") is had as
  cleared only while it is clear (a flag of the scene always), not taken as met. A condition that a scene has been
  entered more than no times is a visit, given by any rule that leads there and had once the game has been there; one
  that it has been entered exactly once is the same (a scene's records asking it of themselves on the first visit). In a
  game of several characters, a condition on who is played is a condition on that character's flag, and a reply that
  plays only when no other reply of its scene does is unplanned. Other conditions the facts cannot model (other counts
  of entries, values) are treated as unplanned and left to waiting and to the moves below. The rounds are first worked
  out without going from the scene the game is in into scenes that, as soon as they are entered, clear a flag set since
  the game came into its scene and that some rule needs (a puzzle's way out that empties it, where another way on keeps
  what it gave); only if the win is not reached that way are those scenes let in. A flag cleared with no conditions by a
  record that a later record of the same scene sets again, under conditions that hold now, is not counted as cleared (an
  offer cleared on coming in and shown again while there is money). An item given in a scene every way out of which
  leads into a scene that takes it away again on entering, with no conditions, is left out of plans (a handbook's page
  that hands over a camera to show it and takes it back on the next). An amount not had now is given by a record that
  pays only 25 rounds after that record's conditions are first met, so a way that spends what is had (a cheaper price)
  is preferred to one that must earn more first, and of two ways to earn it the one open sooner. Going back from a step,
  an amount it wants is seen to before its other wants, as what comes and goes (an offer) is had only just before it is
  wanted.
- **Carrying out a step**: a click on the record's place (with the item it wants in hand), a reply picked, a wait for a
  record that acts by itself, a puzzle played by its test points, a call dialed. When the reply does not matter to the
  step, the one whose scene leads soonest (by the facts' scene changes) to the scene of the plan's next step in another
  scene (else of the step being worked toward) is picked, so a cheaper offer leads to its own sale. A step that can be
  taken from anywhere (an item opened, the phone, the camera) is not taken from inside an item's close-up: the close-up
  is first left by its own way back, as one opened over another keeps the first one's way back. A step that did not come
  about counts against its rule; one that failed three times is left out until something is gained.
- **Kept states.** A state that gains something and stays in play for two and a half minutes of game time is kept. A
  loss goes back to the latest kept state and learns which flag would have saved it. A flag lost on the way counts
  toward a dead end, except one that some record sets on there being enough to spend (a seller's offers): paying clears
  it; and one that says where the game is, set with no conditions as some scene is entered and cleared again by some
  record: going back sets it again. With no lost flag to blame, a flag a step set that nothing clears again, and whose
  being clear alone would open a way to the win (an item taken too soon, marking a talk as past), sends the game back to
  the state kept before that step, which is set aside until something is gained. A step whose record clears a flag on
  purpose (an errand finished) is blamed neither for that flag nor for what it sets beside it, and a flag a step was
  taken to set (or set by the step the plan was making for) is not "set too soon". A loss after a puzzle was left
  unsolved by its way out (a trap left set) holds that way out to need the puzzle's solved flag first. When no way to
  the win is seen, a lesson of wanting flags clear first that alone shuts the way is dropped. A step that has led to the
  ending three times is left out until something is gained (what made it end the game, a trap, may be put right by
  then). A loss that comes while moves are made by chance, as when a clock started by the last step of the plan runs
  out, is laid to that step; a lesson that would hold it to want a flag clear first keeps only the flags with which a
  way to the win is still seen.
- **Dead ends.** When no way to the win remains, a flag lost on the way since the last gain (going back past a gain
  would throw it away), cleared by a record, not an item used up, that,
  had again, would open a way to the win is looked for, the one leading to the fewest things (a flag that much depends
  on marks a stage of the story, and losing it is the story moving on). The game goes back to the state kept before the
  step that lost it, and that step is held from then on to need one of the things the flag leads to first.
  It is no dead end at all if the way opens again once the steps set aside as failed are forgotten (a switch to another
  character tried too soon): nothing is undone. A flag that can still be had again from where the game stands is never
  blamed (bait taken again for every cast). Money that nothing in the game pays back counts as a flag here: having
  at least an amount some step wants is lost when a purchase spends below it, and that purchase is then held until
  what the larger amount leads to is done (a change of who is played, each with their own money, is no loss).
- **Paying steps.** A step that costs money nothing pays back and gains nothing is barred until something is gained
  (a coin machine takes a coin at every try); one that starts a puzzle it paid for is judged when the puzzle is
  over. A record that takes one named character's money says so in its facts (the resource plus a hundred for each
  place of the character, counting from one), and the plan weighs that character's purse, whoever is played.
- **Flags wiped on the way out.** A flag a scene sets that every way out of the scene clears again (in the scene led
  to, or in every scene one further) is no step on the way, unless the scene itself uses it: a practice round whose
  results are wiped as it is left is not taken for the round that counts.
- **The way noted, wait for wait.** While a drive notes its way, every wait and every settling that no noted line
  stands for is noted as a line of its own, and every going back to a kept state (after a search of buttons, a
  turning of dials, a dead end, the look ahead after a gain) as a "fresh" line that does the same when gone again.
  A way noted without them went astray when gone again: a puzzle left before a step done from anywhere waited a
  second and a half unnoted, and the replay ran that much behind from there on.
- **Places open for a moment.** After a click the driver waits step by step, and stops waiting as soon as a place is
  live that holds only up to a moment of a timer (a coin game to be pressed within half a second), so that the next
  step comes in time; elsewhere the wait goes step for step, so ways noted earlier go again the same.
- **Counters.** Where waiting for a test of a kept value does nothing: if the scene has places that set flags (dials),
  each is clicked up to twelve times from where the scene stands and the number of clicks that sets most of the scene
  flags the plan wants is kept; otherwise the game is taken out by a way of the scene and straight back in (many such
  counters count entries).
- **Puzzles of values.** A lasting flag set only by a scene's own flags that only tests of values set, where those
  values are stepped by records waiting on flags that buttons of another scene mark, is given by a step of its own in
  the scene of the buttons: a breadth-first search of the buttons from kept states (each state told by the values tested
  and the flags set), the clicks found then made from where the scene stood. What each click does is seen, not worked
  out. `KROL_PLAN_DUMP` and `KROL_REACH_DUMP` (file names) write each plan, and when no way is seen, everything reached,
  for looking into a plan.
- **Values in conditions.** Where a game's conditions test a value of the table against a number or another value, each
  test is a thing had while it holds as the game stands (a value never set fails it, as The Creature of Kapu Cave has
  it). A test of "at least", "more than" or "equals" is also had by raising the value so high: each record that raises
  it is a step giving the value one count higher than it needs it to be (up to fifteen). A record that raises it once,
  beside a flag it sets, counts only as far as its own amount. A record that sets a value outright gives every test of
  it against a number that the number set meets. A test that a value equals a number, where the value is stepped up or
  down by one by a record waiting on a flag of its scene that a place there sets, is a step that clicks that place until
  the value reads the number, stopping when a click does not turn it. Where that place also sets flags of its own (a
  bait taken for a cast), the value is weighed, while those flags are clear, as it will be once the place is clicked;
  the place's own tests are weighed as the value stands. An "equals" test on a value stepped down one at a time is not
  met by raising it so high: it may stand above the number already. A count raised one at a time and never stepped down
  so (fish caught) counts as progress, so that the state kept on a gain holds it. Timers of the engine are steps of
  waiting for their next alarm (things that come back on a timer). A reply's "no other reply here holds" is weighed from
  the game as it stands at each planning. A condition that a scene was seen exactly once is had only before the first
  visit. Going to bed clears the end-of-day flag.
- **Characters played.** Where the player changes between characters, a step that needs two of them played at once (a
  talk held as one whose way out asks for another) is never planned. Money is each character's own, so a change of
  character is no money earned. A change of character, the flag of whose turn it is or a scene that sets it on being
  entered (a call between the characters), is taken in planning only in a round where nothing else is reached, so
  that what the one played can reach alone is reached that way first. Items are each character's own: an item
  another character carries is had, in planning, by handing over to that character, and an item a condition wants in
  hand (not merely carried) is taken in hand before the click. `KROL_NO_HANDOVER` leaves changes of character
  out altogether, to see what the one played reaches alone. After two changes of character with
  nothing gained, the end last made for is not kept to. A step that moves a counted or turned value (a cast, a catch)
  is a step on the way, neither idle nor failed.
- **Going back from the end made for.** Of the records of a scene that give a flag of the scene a step needs, the one
  that wants most of what the step wants besides is taken (a shell clicked while the shell needed is shown). An
  alternative, or a giver, that the run of steps already goes back through is not taken while another will do, and a
  giver whose needs are had only through that run, followed through the scene's own flags a few deep, is none (an item
  handed back only on a flag the click that uses the item up sets). Of several things a step still wants, the one the
  plan reaches soonest is fetched first, so a change of character, reached last, waits until what the one played can do
  is done. A place wholly under an earlier place of the same scene, on the same frame, whose record waits for nothing is
  never planned: the first place under the pointer takes the click (the facts list every record's places as "hotspot"
  lines for this). A value some record sets back to nothing gives a reset, and an "equals" test the value has gone past
  wants that reset first; where one scene both raises a value and tests it step by step, only that scene's raises are
  counted. A quiz's boxes are typed in turn, each emptied first of what was kept from an earlier visit and given in with
  the key that ends it (`erase`, `enter`), and the quiz is handed in by its way out once all are right. A puzzle's place
  for a flag of its own scene is asked for as for any flag. A scene that sends the player off at once on some flag
  nothing clears (a word said, then a way out), as a puzzle lost for good, has its places and its search held to want
  that flag clear. A step that wants a flag of its scene clear, where the scene sets that flag by itself on entry under
  some condition, wants the opposite of that condition first. `KROL_CHAIN_DUMP` (a file name) writes the steps gone back
  through from the end made for to the step taken, and where going back gave up and why.
- **Output**: `drive-lineage.txt` (the way taken, exactly, for `relive`), `drive-end.sav`, marks along the way,
  `drive-trace.txt` (every step, and when stuck, what the win hangs on).

What a puzzle's facts give as solved is given only where it can be reached by play: a build puzzle with neither a
button to hand it in nor an end on its last piece is left by a way out; a matching game against the clock that adds no
time for a run, and whose score to beat lies beyond one scoring swap (a run of five crossing one of three, with both
bonuses) for every 800 ms of its time, is not won. This is for planning only; the puzzles play as they do.
