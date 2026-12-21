// Part of the Krolmeister Project (2019-2026).
// The words of the editor's Puzzle types page (js/kit-browser.js) where the kit's schema has none of its own: the
// families, what every puzzle shares, and for each type what it is, what the player does, the puzzles it makes and a
// starting example. A preset's own `about`, `player`, `examples` and `start` in the schema win over these
// (docs/spec/neo-kit.md, "Options schema"). `words` are more search words; `levels` a note on what a level or Easier
// changes beyond the options marked by level.
(function (root) {
    "use strict";
    const D = {};

    // The families, in the order the page lists them.
    D.FAMILIES = [
        { id: "locks", name: "Locks and codes", about: "Something is opened by the right code, setting or order: keys, dials, a safe's wheel, clock hands, levers." },
        { id: "sequence", name: "Order and sequence", about: "Things put in the right order, or pressed in the right order and time." },
        { id: "arranging", name: "Arranging", about: "Pieces put into places, pans, groups or containers until each holds what it should." },
        { id: "pieces", name: "Pieces and pictures", about: "A picture or shape made whole: pieces placed and turned, regions painted, panes put in order." },
        { id: "sliding", name: "Sliding and moving", about: "Tiles, blocks, pegs, rows or a figure moved by the rules of the board until it reads right." },
        { id: "networks", name: "Networks and paths", about: "Things joined up: lights linked to each other, pipes and beams, gears that mesh, routes drawn along lines." },
        { id: "logic", name: "Logic and words", about: "A grid or word filled in under rules: number and picture logic, word searches, hidden words, anagrams." },
        { id: "ciphers", name: "Ciphers and code breaking", about: "A secret text read or written through a cipher, or a hidden code guessed from the answers to guesses." },
        { id: "text", name: "Quiz and text", about: "Answers typed or chosen: passwords, quizzes, typed chats and conversations judged by points." },
        { id: "matching", name: "Matching and finding", about: "Things found or matched: pairs, rows of tiles, differences, hidden objects, places searched." },
        { id: "dexterity", name: "Dexterity", about: "Quick hands on the arcade stage: things to hit, catch, block, throw or serve in time." },
        { id: "mazes", name: "Steering and mazes", about: "Something steered or walked: a figure past hazards, a vehicle on a map, mazes, programmed routes, digging." },
        { id: "tables", name: "Board and card games", about: "A game against an opponent, with turns, dice or cards, and the kit's opponent at three strengths." },
        { id: "ball", name: "Ball and physics", about: "Balls, tokens and objects moved by physics: tables of pins and holes, drop machines, stacking." },
        { id: "hacking", name: "Computers and hacking", about: "Screens of espionage and infiltration: a command-line terminal with files and passwords, a password found in a memory dump, a race against a trace, signals aligned." },
        { id: "objects", name: "Objects in 3D", about: "A 3D model turned over in the player's hands until it shows the right way." },
        { id: "blocks", name: "Building blocks", about: "Not puzzles of their own: pages that other puzzles use." },
        { id: "base", name: "The base and your own", about: "The kit's own base, which every preset is made from, and a puzzle drawn wholly by your own Lua." },
        { id: "other", name: "Other", about: "Types the kit offers that this page has no words for yet." },
    ];

    // What every puzzle shares, written once: { id, title, body } (body: paragraphs; a list is an array of lines).
    D.GENERAL = [
        { id: "parts", title: "Parts, layout and moving parts", body: [
            "A puzzle is made of parts. Each part has a stable id (such as dial:1, key:7, cell:2:3 or piece:4), a box, a look and a state. Each type lists its own parts' ids.",
            "On the puzzle's page, Layout shows every part where the kit puts it. Any part can be dragged to another place, resized, restyled (a picture or a sprite frame, a shape, a color, a label and its size), or hidden. Reset puts it back. Nothing about a type is a fixed template: a keypad's keys can be paving stones on a floor, and a row of dials can be rings on a wheel.",
            "Parts made from a board (a grid's cells, a graph's nodes, a tray's pieces) are each a part of their own too, so one cell can be moved or restyled without the rest.",
        ] },
        { id: "states", title: "States and their looks", body: [
            "Every part is in one or more states at a time:",
            ["normal", "hover (the pointer is over it)", "pressed", "lit", "selected", "correct (in its right place)", "wrong", "solved", "disabled"],
            "Each state can have a look of its own: a picture or frame, a color, a shape, a label, a shift (a key sunk 2 points when pressed) and a warp. Fields left blank keep the normal look. A look can also follow a part's value, so a dial's face or a gear's turn needs no code.",
        ] },
        { id: "press", title: "Press behavior", body: [
            "How a part takes a press is set for the whole puzzle (Behavior) or for one part (in the layout):",
            ["momentary: down while held, up as the pointer lets go", "delayed release: down, then up after a set time", "sticky: each press toggles it down or up", "latch: down until the puzzle resets"],
            "Sounds can be set for a press, a release, a wrong try and the solve, for the puzzle or for one part.",
        ] },
        { id: "outcomes", title: "Outcomes on solve and on wrong", body: [
            "When it is solved, the parts can keep as they are, release, lock or light up, and the solved look can show for a time. On a wrong try they can keep, release or flash, and the puzzle can reset after a time.",
            "Solving sets the flag solved.ID and runs the steps under When solved. Leaving and a wrong try have steps of their own. A puzzle can also have more than one answer, each with its own outcome (a flag, a reward, or the solve), and a lose rule (tries, moves, errors or time) with an outcome of its own; without one, losing resets it.",
        ] },
        { id: "layers", title: "Layers, warp and sprites", body: [
            "A puzzle is drawn in layers, as in a paint program: by default the backdrop, then the parts. Layers can be added, grouped, hidden, faded, blended (multiply, screen, add, overlay, darken, lighten), moved, warped, and shown only under a condition, and steps can change them while it runs.",
            "Any picture can be warped: scaled on either axis, turned, skewed, flipped, or given four free corners. A picture can be a sprite sheet, with its frame picked from a strip.",
        ] },
        { id: "decor", title: "Decor and spots", body: [
            "Decor is a picture or shape that is drawn but never clicked, under the parts or over them, with a condition for when it shows.",
            "A spot is an extra place to click, with steps of its own and a condition for when it is there. A Lua step in a spot can solve the puzzle.",
        ] },
        { id: "hints", title: "Hints, Skip, levels and Easier", body: [
            "Hints are given one at a time by the Hint button while the puzzle is open; First hint at once gives the first as it opens.",
            "A Skip button can show after a number of wrong tries; skipping solves the puzzle as skipped.",
            "Every type can change by difficulty level: the grid By difficulty, and easier on the puzzle's page has a column for each of the game's levels, then Easier, which applies on top of the level while the player's Easier puzzles option is on. Options a type offers by level have these columns in its options too. A level may replace a whole board (a 3x3 board on one level, a 4x4 on another).",
            "The player's no-timers option drops a puzzle's time limits.",
        ] },
        { id: "services", title: "Second chance, replay, scores, rewards and the arcade", body: [
            "These services work with every type:",
            ["a second chance: when the puzzle is lost, the player is asked to try again from where it began", "replay: a repeatable puzzle can be played again, scored by time, mistakes or a value, with a high-score table kept with the player's options", "rewards: an amount of the game's own currency (its own named money) given on solving, once or each time", "the arcade: a menu (the Arcade menu type) that lists the finished repeatable puzzles to play again"],
            "The editor's puzzle page does not offer these fields; a script gives them in the puzzle's definition (docs/spec/neo-kit.md, \"Services\").",
        ] },
        { id: "graybox", title: "Graybox and sketch-only", body: [
            "Graybox outlines every part and spot with its id, over the pictures. Sketch only draws the puzzle as if no picture existed, as flat shapes of their kinds. Both are on the puzzle's Layout and beside Try and Play, so a puzzle can be made and played long before its art is drawn.",
        ] },
    ];

    // Detaching a preset into the base, said once.
    D.DETACH = "Detach to base turns a puzzle of this type into a puzzle of the base kind, make: the same parts, rules and behavior, written out as the base's own structures, interactions, effects and goals, so that anything about it can be changed. It plays the same as before. Detaching is one way: the puzzle no longer has this type's options panel, and it cannot be turned back into this type.";

    // Each type: family, about, player, examples, start (a starting definition: the type's options, and title or
    // prompt), words, levels, parts.
    D.TYPES = {
        // ── stock kinds and the base ─────────────────────────────────────────
        code: { family: "locks", about: "The stock code lock: dials of symbols turned to the code, or a keypad typed on.", player: "Turns each dial to its symbol and presses Try, or types the code on the keys.",
            examples: ["a combination lock on a case", "a door keypad", "a padlock of letter wheels", "a phone number dialed on buttons"], words: "turn dial wheel digits number combination keypad",
            start: { title: "Lock", answer: "314" }, parts: "dial:N, up:N, down:N and try (dials); display, key:N, clear and enter (a keypad)" },
        order: { family: "sequence", about: "The stock order puzzle: pieces swapped or slid until they stand in the right order.", player: "Clicks two pieces to swap them, or slides a piece along, until the row is in order.",
            examples: ["books put in order on a shelf", "photos put in the order things happened", "a family tree's portraits arranged", "letters swapped to spell a word"], words: "swap sort arrange row",
            start: { title: "In order", pieces: [{ id: "a", label: "1" }, { id: "b", label: "2" }, { id: "c", label: "3" }], order_answer: ["a", "b", "c"] }, parts: "slot:N, piece:ID (a piece's look wherever it lies) and try" },
        match: { family: "matching", about: "The stock match puzzle: things on the left joined to things on the right in pairs.", player: "Clicks one on the left, then its partner on the right, until every pair is joined.",
            examples: ["names joined to faces", "keys to the locks they open", "words joined to their meanings", "flags joined to countries"], words: "pair join connect line",
            start: { title: "Pairs", left: [{ id: "cat", label: "Cat" }, { id: "dog", label: "Dog" }], right: [{ id: "bark", label: "Woof" }, { id: "mew", label: "Meow" }], pairs: [{ left: "cat", right: "mew" }, { left: "dog", right: "bark" }] }, parts: "left:N and right:N" },
        sequence: { family: "sequence", about: "The stock sequence puzzle: buttons pressed in an order, shown first or clued elsewhere, against a time if wanted.", player: "Watches the order (or works it out from clues) and presses the buttons in it.",
            examples: ["stepping stones crossed in a clued order", "colored buttons pressed as they lit", "organ pipes played as a tune", "switches thrown in the order a note gives"], words: "press order simon tune stones floor",
            start: { title: "Buttons", buttons: [{ id: "red", label: "Red" }, { id: "green", label: "Green" }, { id: "blue", label: "Blue" }], sequence: ["red", "blue", "green"] }, parts: "button:ID and timebar" },
        custom: { family: "base", about: "A puzzle drawn and run wholly by your own Lua: a draw function each frame and a tick to move it on.", player: "Whatever your Lua lets the player do.",
            examples: ["anything the kit's types do not cover"], words: "lua script own code draw",
            parts: "its own parts and spots", levels: "A custom puzzle reads its settings for the level and for Easier in p.def." },
        make: { family: "base", about: "The base every preset is made from: parts with interactions (takes), structures (grids, graphs, slots, tracks, trays, stacks), effects that link parts, goals that judge them, runners that act over time, and services. A detached preset is a make puzzle.", player: "Whatever its parts and rules let the player do.",
            examples: ["a puzzle no preset covers, built from the kit's pieces", "a preset detached and changed past its options"], words: "base structures takes effects goals detach",
            parts: "its own parts, and those its structures make (cell:R:C, node:N, slot:N, piece:N...)" },

        // ── locks and codes ───────────────────────────────────────────────────
        keypad: { family: "locks", about: "A keypad of any keys, laid out in a grid or placed anywhere, with a display, Clear and Enter (or checked at the code's length), several answers, stages and a mask.", player: "Presses keys to type a code, then Enter.",
            examples: ["a door code", "an alarm panel", "a phone dialed", "symbol tiles pressed on a wall", "keys pressed together as a chord"], words: "keys buttons type code number pin" },
        dials: { family: "locks", about: "Dials of faces (symbols, pictures or sprite frames) stepped by arrows, halves, clicks or drags; free angles, linked dials, rounds and concentric rings.", player: "Turns each dial until the right faces line up.",
            examples: ["a combination lock", "a cryptex of letter rings", "rings of symbols on a wheel", "a box with picture dials"], words: "turn dial wheel ring rotate combination" },
        safe_dial: { family: "locks", about: "One safe dial turned either way: the code is a list of numbers each reached in a direction.", player: "Turns the wheel left and right to each number in turn, then the handle.",
            examples: ["a wall safe", "a vault door", "a strongbox's wheel"], words: "turn safe wheel left right combination" },
        clock: { family: "locks", about: "One or more clocks, analog or digital, whose hands are set by dragging or buttons; clocks whose hands move together; it can set the game's clock.", player: "Sets the hands to the time asked for and tries it.",
            examples: ["a grandfather clock set to a time to open it", "clocks in several cities set together", "a sundial's hour"], words: "turn time hands hour minute clock" },
        lever_lock: { family: "locks", about: "Levers or buttons pulled in an order that is fixed or new each time; a wrong one can put every light out.", player: "Pulls the levers in the right order.",
            examples: ["a lever lock on a vault", "switches in a machine room", "a row of pull handles"], words: "pull lever switch order" },

        // ── order and sequence ────────────────────────────────────────────────
        simon: { family: "sequence", about: "Pads that light a sequence growing a step each round, played back by the player; levels and speed.", player: "Watches the pads light, then presses them in the same order.",
            examples: ["a memory game of colored pads", "notes repeated back on a music box", "lights copied on a control panel"], words: "press memory repeat lights pads" },
        rhythm: { family: "sequence", about: "A beat track: each beat's pad lights as its cue and is pressed on the beat; or dance steps on a grid. Hits are scored.", player: "Presses each pad (or arrow key) as its beat reaches the line.",
            examples: ["a drum beat kept in time", "a dance routine stepped out", "a song played on the beat"], words: "beat rhythm time dance music keys",
            start: { title: "Rhythm", beats: ["1", "2", "3", "4", "4", "3", "2", "1"], beat_ms: 1000, window_ms: 300, keys: { a: "1", s: "2", d: "3", f: "4" } } },

        // ── arranging ─────────────────────────────────────────────────────────
        zones: { family: "arranging", about: "Pieces from trays, shelves, sources or the inventory put into zones, each with a recipe or one piece; sorting bins, overlapping regions, order by value, a belt, outcomes per arrangement.", player: "Drags pieces into the zones where they belong.",
            examples: ["a recipe put together in a bowl", "guests seated at a table by their wishes", "objects sorted into bins", "evidence pinned on a board", "a trap set from parts"], words: "drag drop sort place recipe seat",
            start: { title: "Sorting", place_all: true, zones: [{ id: "fruit", sort: ["apple", "pear"], label: "Fruit" }, { id: "tools", sort: ["saw"], label: "Tools" }], pieces: [{ kind: "apple", label: "apple" }, { kind: "pear", label: "pear" }, { kind: "saw", label: "saw" }] } },
        combine: { family: "arranging", about: "Kinds put together in slots give new kinds by a combination table; each kind made is kept on a shelf to be used again.", player: "Takes kinds from the shelf into the slots (and presses Mix where there is one) until the kinds wanted are made.",
            examples: ["elements combined into new ones", "potions brewed from ingredients", "an alloy made from metals"], words: "combine mix craft brew alchemy recipe make" },
        balance: { family: "arranging", about: "Pans or platforms that weigh what is put on them: balanced, set to targets, or used to find the odd one out with a limit of weighings.", player: "Puts weights or objects on the pans until they balance or meet their targets.",
            examples: ["a balance scale leveled with weights", "the one fake coin found by weighing", "platforms loaded to set weights"], words: "weigh scale balance weight drag" },
        levels: { family: "arranging", about: "Bars set to levels by arrows, sliders, holding or switches, checked by a test with a results table or a closeness meter.", player: "Raises and lowers each bar and tests the result.",
            examples: ["a mixing desk set to a sound", "colors mixed on sliders", "pressure valves set in a boiler", "a battery charged by holding"], words: "slider level bar raise mix hold",
            start: { title: "Mixer", max: 6, bars: [{ id: "r", target: 3, label: "red" }, { id: "g", target: 5, label: "green" }] } },
        sums: { family: "arranging", about: "Pieces with values placed or set in groups (rows, columns, joined places) until each group reaches its total.", player: "Places numbered pieces so every row and column adds up.",
            examples: ["a magic square", "weights placed so each row sums", "coins set to make totals", "lids opened to show a total"], words: "sum add numbers total math" },
        strands: { family: "arranging", about: "Beads or pieces strung onto strands to match designs, with right, close or count verdicts.", player: "Picks beads from the bins and strings them in the right order.",
            examples: ["a necklace strung to a pattern", "a bracelet copied from a drawing", "flags run up a line in order"], words: "bead string necklace pattern",
            start: { title: "Necklace", strands: [{ id: "s", design: ["red", "blue", "red"] }], bins: [{ id: "red", kind: "red", color: "red" }, { id: "blue", kind: "blue", color: "blue" }] } },
        pouring: { family: "arranging", about: "Containers of set sizes, filled from taps, poured into each other and emptied, to measure an amount or make a mix.", player: "Fills, pours and empties the containers until one holds the amount asked for.",
            examples: ["four gallons measured with a five and a three", "a potion mixed from liquids", "water shared out evenly"], words: "pour fill jug water measure mix",
            start: { title: "Jugs", target: 4, target_in: "five", containers: [{ id: "five", size: 5 }, { id: "three", size: 3 }], taps: [{ id: "tap", label: "tap" }], drain: { label: "drain" } } },
        stacks: { family: "arranging", about: "Items moved one at a time between stacks under a rule (smaller on larger), or by a crane; the goal is a stack's order or one item taken out.", player: "Moves the top item of a stack onto another until the stacks are right.",
            examples: ["rings moved between three posts", "crates restacked by a crane", "plates sorted onto shelves"], words: "stack tower move disc crane" },

        // ── pieces and pictures ──────────────────────────────────────────────
        jigsaw: { family: "pieces", about: "Pieces with homes, snapping into place, turned in steps; round or gridded pieces, a scatter area or tray, torn pieces joined by their edges.", player: "Drags each piece to its place and turns it until the picture is whole.",
            examples: ["a torn letter put back together", "a jigsaw of a photo", "a broken plate mended", "a map's pieces turned and placed"], words: "drag turn rotate picture torn photo" },
        packing: { family: "pieces", about: "Shapes turned and placed to fill a board or an outline, by cells or covered area; stacked layers and pegs.", player: "Places and turns the shapes until they fill the board.",
            examples: ["a box packed with oddly shaped parcels", "tiles fitted into a frame", "a suitcase packed"], words: "fit pack shapes tetromino fill drag" },
        edges: { family: "pieces", about: "Pieces set and turned so that every touching edge matches, on a grid, a ring or a wheel.", player: "Places and turns tiles until all neighboring edges match.",
            examples: ["tiles whose patterns run on across the edges", "a ring of symbols matched pair by pair", "dominoes laid to match"], words: "edges match turn tiles" },
        paint: { family: "pieces", about: "Regions or cells filled from a palette, strictly or by matched colors; stamps and a rule between neighbors.", player: "Picks a color and paints each region.",
            examples: ["a stained-glass window colored in", "a map colored so no neighbors match", "a picture by numbers"], words: "paint color fill palette map" },
        layer_order: { family: "pieces", about: "Panes brought to the front or sent back until their layers make the picture.", player: "Clicks panes to bring them forward or send them back.",
            examples: ["transparent slides stacked into a picture", "stage scenery set in order", "overlays laid on a map"], words: "layers front back stack picture" },

        trace: { family: "pieces", about: "Strokes traced over a stencil with the pointer, each compared to the stencil within a tolerance, in order.", player: "Draws each stroke over the stencil from its start.",
            examples: ["calligraphy over a model character", "a signature traced", "a symbol copied stroke by stroke"], words: "draw trace stroke pen calligraphy" },

        // ── sliding and moving ───────────────────────────────────────────────
        slide: { family: "sliding", about: "Tiles slid into a gap, pieces that slide on ice until stopped, a board tilted, blocks moved out of the way, or tiles turned around rings.", player: "Slides tiles or blocks (or tilts the board) until it reads right.",
            examples: ["a sliding picture puzzle", "carts moved so one can get out", "a marble tilted to the exit", "rings of tiles turned into place"], words: "slide tiles gap tilt ice blocks rings",
            start: { title: "Tiles", board: ["123", "456", "78."], shuffle: 30 } },
        push: { family: "sliding", about: "A figure walks a grid pushing boxes onto goals; ice, chains, keys and chasers that move in turn.", player: "Walks the figure with the arrows, pushing boxes onto the marked places.",
            examples: ["crates pushed onto marks in a warehouse", "statues pushed onto plates", "an escape from a chaser"], words: "push boxes walk warehouse arrows keys" },
        pegs: { family: "sliding", about: "Peg solitaire on any board: a peg jumps another into a hole, and the jumped one is taken; the goal is a count or a place.", player: "Jumps pegs over each other until one (or the asked number) is left.",
            examples: ["a peg board game", "marbles on a cross-shaped board", "pebbles jumped on a triangle"], words: "jump pegs solitaire marbles" },
        shift_rows: { family: "sliding", about: "Rows, columns or both shifted along, with wrapping and a spare place, until a pattern is made or a path joins.", player: "Shifts rows and columns until the picture or path is right.",
            examples: ["a lock of rotating rings of symbols", "a pipe board shifted to join", "rows of a picture lined up"], words: "shift row column rotate wrap" },
        letter_strip: { family: "sliding", about: "Columns of letters slid so rows spell words, or tiles swapped within a column.", player: "Slides strips of letters until words read across.",
            examples: ["a word lock of letter strips", "a dropped quote put back", "a cylinder lock spelling a name"], words: "letters words slide spell strips" },

        // ── networks and paths ───────────────────────────────────────────────
        toggles: { family: "networks", about: "Linked toggles: pressing one changes others, on a grid or in any layout, with two or more states, counts, move limits and a test run.", player: "Presses pieces until every one is lit (or in its state).",
            examples: ["lights that turn their neighbors on and off", "valves that open and shut each other", "a panel of linked switches"], words: "lights toggle switch press flip" },
        connect: { family: "networks", about: "Pieces turned in place (and placed) so that paths join sources to every target: pipes, circuits, vines and bridges.", player: "Turns pipe or wire pieces until the flow reaches every end.",
            examples: ["pipes turned to bring water through", "a circuit board rewired", "a power grid joined up"], words: "pipes connect turn rotate circuit flow" },
        beams: { family: "networks", about: "Mirrors turned or placed to send beams to sensors; splitters, blockers and colored beams.", player: "Turns and places mirrors until the light reaches every sensor.",
            examples: ["a laser guided by mirrors", "sunlight reflected onto a statue", "colored lights sent to lenses"], words: "light laser mirror beam turn rotate" },
        gears: { family: "networks", about: "Gears of sizes set on pegs so they mesh from a driver to the outputs, turning the right way; a gear too large does not fit.", player: "Drags gears onto pegs until the driver turns the output.",
            examples: ["a clockwork mechanism repaired", "a music box's gears put back", "a drawbridge's gear train"], words: "gears turn mesh drag mechanism",
            start: { title: "Gears", pegs: [{ x: 150, y: 230 }, { x: 240, y: 230, max: 50 }, { x: 330, y: 230 }], gears: [{ r: 40, at: 1, label: "D" }, { r: 50, label: "50" }, { r: 40, at: 3, label: "O" }, { r: 60, label: "60" }], driver: "gear:1", outputs: ["gear:3"] } },
        graph_path: { family: "networks", about: "A route drawn node to node along links: every link once, every node once, an exact length, no crossing, the letters passed spelling a word, a route in a given order.", player: "Draws a route from node to node along the lines.",
            examples: ["a figure drawn in one stroke", "a security pattern traced on nodes", "a route through rooms visiting each once", "letters joined to spell a word"], words: "path route draw nodes one stroke",
            start: { title: "One stroke", nodes: [[150, 150], [450, 150], [450, 400], [150, 400]], links: [[1, 2], [2, 3], [3, 4], [4, 1]], every_link_once: true } },
        dots: { family: "networks", about: "Dots joined by lines into a path from either end, or into a pattern of lines asked for.", player: "Joins the dots in order, or draws the lines of the pattern.",
            examples: ["a connect-the-dots picture", "stars joined into a constellation", "a pattern drawn between pins"], words: "dots join draw lines constellation",
            start: { title: "Dots", dots: [{ x: 150, y: 150 }, { x: 350, y: 150 }, { x: 350, y: 350 }, { x: 150, y: 350 }], order: [1, 2, 3, 4] } },
        untangle: { family: "networks", about: "Points joined by lines are dragged until no two lines cross.", player: "Drags the points until the lines are untangled.",
            examples: ["a tangle of strings straightened", "a web of wires laid flat", "a map's roads redrawn without crossings"], words: "drag untangle lines crossing",
            start: { title: "Untangle", points: [{ x: 120, y: 120 }, { x: 420, y: 320 }, { x: 420, y: 120 }, { x: 120, y: 320 }], links: [[1, 2], [2, 3], [3, 4], [4, 1]] } },
        walkers: { family: "networks", about: "Walkers walk the board by their own rule; the player steers them with switches, doors and turning tracks until each stands on its target.", player: "Sets switches and doors, then starts the walkers.",
            examples: ["toy trains switched onto the right tracks", "mice led through doors to cheese", "robots steered by arrows"], words: "walkers switches doors trains route" },

        // ── logic and words ───────────────────────────────────────────────────
        logic: { family: "logic", about: "A grid or graph filled under a rule set chosen from a list: sudoku, nonogram, number chain, bridges, queens, rectangles, magnets, counts, light-up, lines of sight, row and column clues, number link, minesweeper and pattern hints. Boards fixed or generated.", player: "Fills in the grid until every rule holds.",
            examples: ["a number grid where no row repeats", "a picture drawn from row and column counts", "islands joined by bridges", "mines found from the counts beside them"], words: "grid logic sudoku nonogram mines numbers bridges" },
        word_search: { family: "logic", about: "A grid of letters with words to find along lines, or along a path of touching letters; rounds.", player: "Clicks (or drags) from a word's first letter to its last.",
            examples: ["a word search in a newspaper", "names hidden in a carpet's pattern", "a path of letters spelling a word"], words: "words letters find search grid",
            start: { title: "Word search", grid: ["CATS", "OXOX", "DOGX", "XXXX"], words: ["cat", "dog", "cod"] } },
        hangman: { family: "logic", about: "A hidden word guessed letter by letter, with misses allowed and a figure drawn as they grow; rounds.", player: "Picks letters until the word is shown.",
            examples: ["a word guessed letter by letter", "a password worked out by trying letters", "a gallows game on a chalkboard"], words: "letters guess word hangman",
            start: { title: "Guess the word", words: ["lantern"] } },
        anagram: { family: "logic", about: "Letters swapped within words (or across them) until each word is right.", player: "Clicks two letters to swap them, until every word spells.",
            examples: ["a scrambled name put right", "letters of a sign rearranged", "two jumbled words unscrambled"], words: "anagram letters swap word scramble",
            start: { title: "Anagram", words: ["tar", "ace"], start: ["rat", "eac"] } },

        // ── ciphers and code breaking ────────────────────────────────────────
        cipher: { family: "ciphers", about: "A text read or written through a cipher: a substitution table, rotors with a reflector, turning discs, or a cryptogram whose alphabet the player fills in and keeps.", player: "Types or clicks letters through the cipher until the output reads the target.",
            examples: ["a message decoded with a cipher wheel", "a rotor machine set to a key", "a cryptogram of strange glyphs", "an alphabet of symbols learned and read elsewhere"], words: "cipher code decode letters rotor enigma glyphs",
            start: { title: "Cipher table", mode: "table", target: "EQZ", table: { from: "ABCDEFGHIJKLMNOPQRSTUVWXYZ", to: "QWERTYUIOPASDFGHJKLZXCVBNM" } } },
        code_breaking: { family: "ciphers", about: "A hidden row of colors guessed, each guess answered by right-place and right-color markers; tries and a countdown.", player: "Guesses rows of colors and reads the markers until the code is found.",
            examples: ["a code of colored pegs worked out", "a lock's code found from its clicks", "a sequence of symbols guessed"], words: "guess code colors pegs mastermind" },

        // ── quiz and text ────────────────────────────────────────────────────
        typed: { family: "text", about: "Fields the player types an answer into, with accepted answers and a case rule; or a search box that lists rows of a table.", player: "Types the answer and presses Enter.", words: "type password text answer search keyboard",
            examples: ["a password", "a name on a form", "a code typed on a terminal", "a library catalog search"] },
        quiz: { family: "text", about: "Questions answered by a choice, by typing, by picking every one that fits, or by stamping answers right or wrong; rounds and pass marks.", player: "Answers each question in turn.", words: "quiz questions answer choice test trivia",
            examples: ["a trivia quiz", "a test of what was learned", "an exam paper marked right or wrong"] },
        chat: { family: "text", about: "A typed conversation: the player types messages and the other side answers by keywords.", player: "Types messages until the chat reaches its end.", words: "chat type messages keywords computer",
            examples: ["a chat on a computer", "an instant messenger", "a terminal that answers commands"] },
        scored_talk: { family: "text", start: { title: "Witness", with: "narrator", pass: 1, nodes: { start: { say: "Yes?", replies: [{ text: "Please help me.", points: 1, done: true }, { text: "Never mind.", done: true }] } } }, about: "A conversation whose replies carry points, judged against a pass mark at its end; or a deduction board of cards linked to make an accusation.", player: "Chooses the replies that win the other over, or links the cards and accuses.", words: "talk conversation points persuade accuse deduction",
            examples: ["an interview to win someone's trust", "a persuasion", "an accusation made from linked clues"] },

        // ── matching and finding ─────────────────────────────────────────────
        memory: { family: "matching", about: "Cards turned two (or more) at a time to find pairs; reveal time, a try limit, scored and timed.", player: "Turns cards over two at a time to find the pairs.",
            examples: ["a memory game of picture cards", "tiles matched under a time limit", "symbols remembered and paired"], words: "memory cards pairs turn flip" },
        tile_match: { family: "matching", about: "A board cleared by a rule set: swap to match three, shift rows, turn hex clusters, drop from a staging area, same-color groups, slide and combine, chains of bombs. Levels, a meter and scoring.", player: "Swaps or moves tiles to make lines or groups that clear.",
            examples: ["gems swapped into rows of three", "same-colored groups cleared", "numbered tiles slid together"], words: "match three swap tiles gems clear" },
        spot_diff: { family: "matching", about: "Two pictures side by side with differences to find; a clock, grades and markers.", player: "Clicks each difference between the two pictures.",
            examples: ["two photos compared", "a forged painting found out", "a room before and after"], words: "differences compare pictures find spot",
            start: { title: "Differences", differences: [[40, 40, 60, 60], [200, 150, 50, 50]] } },
        hidden_objects: { family: "matching", about: "A picture (panned if large) with objects to find from a list of names or letters; collectibles, score and bonus.", player: "Finds and clicks each object on the list.",
            examples: ["items found in a cluttered attic", "objects that spell a word", "clues hidden in a painting"], words: "find hidden objects list picture",
            start: { title: "Find them", show_objects: true, objects: [{ id: "key", name: "Key", x: 40, y: 40 }, { id: "cup", name: "Cup", x: 300, y: 100 }, { id: "coin", name: "Coin", x: 500, y: 200 }] } },
        search: { family: "matching", about: "A picture with zones to find or dig, a nearness detector, a lens over two charts, or a file of prints compared with a reference.", player: "Searches the picture: clicks, digs, sweeps a detector or compares.",
            examples: ["a beach swept with a metal detector", "a map searched with a lens", "fingerprints compared with a file", "a garden dug up for a box"], words: "search dig detector lens compare find",
            start: { title: "Search", show_zones: true, zones: [{ id: "chest", x: 300, y: 200, dig: true }, { id: "note", x: 500, y: 60, say: "A note under the stone." }] } },

        // ── dexterity ─────────────────────────────────────────────────────────
        whack: { family: "dexterity", about: "Targets appear at holes and are clicked (or held) before they act; rounds and lives.", player: "Clicks each target as it pops up.",
            examples: ["moles knocked back into their holes", "pests swatted", "lights hit as they flash"], words: "click whack quick arcade reflex" },
        typing_test: { family: "dexterity", about: "Letters carried by drifting things, typed to pop them; a rate target.", player: "Types each letter before its carrier drifts away.",
            examples: ["a typing test", "bubbles popped by their letters", "words typed before they fall"], words: "type keys letters speed keyboard arcade" },
        catch: { family: "dexterity", about: "A line or tool dropped to catch moving things in bands, then reeled in.", player: "Drops the line as a fish passes, and reels it in.",
            examples: ["fishing from a pier", "a claw dropped on a prize", "a net swept at the right time"], words: "catch fish line drop reel arcade" },
        spar: { family: "dexterity", about: "Attacks blocked by covering the target place before the strike.", player: "Moves the guard to where the strike will land.",
            examples: ["a sword fight's parries", "a boxing practice", "a goalkeeper's saves"], words: "block guard fight parry arcade" },
        watch: { family: "dexterity", about: "Figures peek out at spots and are clicked as they show.", player: "Watches the windows and clicks whoever peeks out.",
            examples: ["a lookout spotting faces at windows", "a shooting gallery", "animals peeking from bushes"], words: "watch click spot peek arcade" },
        throw: { family: "dexterity", about: "A throw or shot aimed with a wobble and charged; targets, obstacles, rounds, scoring by sum or count down to zero.", player: "Aims, charges and throws at the targets.",
            examples: ["darts at a board", "a ball thrown at cans", "a horseshoe toss"], words: "throw aim darts charge shoot arcade" },
        orders: { family: "dexterity", about: "Orders made up from parts and processors, by time or by recipe; cooking states; orders deduced from clues.", player: "Makes each order from the parts before its time runs out.",
            examples: ["meals served at a diner", "drinks mixed to order", "sandwiches made from clues"], words: "orders cook serve recipe time arcade" },

        // ── steering and mazes ───────────────────────────────────────────────
        steer: { family: "mazes", about: "A figure steered by keys or toward the pointer past walls and moving hazards to a goal, or along a path; an air or time limit.", player: "Steers the figure to the goal without touching a hazard.",
            examples: ["a diver swimming past eels", "cloth guided under a needle", "a mouse through a moving maze"], words: "steer keys arrows avoid hazards swim" },
        drive: { family: "mazes", about: "A vehicle on a map seen from above, turned and sped up, to destinations in order; roads, a chaser, wind and gusts.", player: "Drives the vehicle to each destination.",
            examples: ["a boat sailed to a dock", "a car driven to an address", "a getaway from a chaser"], words: "drive steer car boat map keys" },
        maze_chase: { family: "mazes", about: "A piece moved through a walled grid to an exit while pursuers step toward it.", player: "Moves through the maze to the exit, keeping ahead of the pursuers.",
            examples: ["an escape from guards in a maze", "a mouse fleeing a cat", "a hedge maze with a ghost"], words: "maze chase escape arrows grid" },
        program_path: { family: "mazes", about: "Commands chosen, then run by a figure across a board of lights, pits, barricades and switches.", player: "Lines up commands, then runs them.",
            examples: ["a robot programmed to cross a room", "a toy given a list of moves", "a turtle drawing a route"], words: "program commands robot route run" },
        stealth: { family: "mazes", about: "Watchers with sight beams on routes; the player moves between hiding spots when a patrol comes.", player: "Moves from cover to cover without being seen.",
            examples: ["sneaking past a guard", "slipping by a searchlight", "hiding from a patrol in a hallway"], words: "sneak hide stealth guard patrol" },
        fp_maze: { family: "mazes", about: "A maze walked scene by scene in first person, read from signs; a wrong way leads out.", player: "Walks the maze, turning at each junction, to the way out.",
            examples: ["a hedge maze", "catacombs walked by their signs", "a cave's tunnels"], words: "maze walk turn first person tunnels" },
        dig: { family: "mazes", about: "Digging spots worked out from paces and bearings from a start, or from clues; digs that pile sand on a neighbor; a hidden spot.", player: "Paces out the clues and digs in the right spot.",
            examples: ["treasure dug from paces and bearings", "a beach dug from a map's clues", "a garden plot found from a riddle"], words: "dig treasure paces grid sand" },

        // ── board and card games ─────────────────────────────────────────────
        board_game: { family: "tables", about: "A board, pieces and a rule set chosen from a list (capture by color, a ring race with dice, fox and geese, senet, monsters and cows, a track race), played against the kit's opponent at three strengths; a tutorial.", player: "Takes turns with the opponent, rolling, moving and capturing, to win.",
            examples: ["an old race game with throwing sticks", "a hunt game of one fox and many geese", "a capture game of colored stones"], words: "board game dice turns opponent race capture", levels: "The opponent's strength follows the level by default; with Easier it plays at its weakest." },
        card_game: { family: "tables", about: "A deck, hands and a table with a rule set chosen from a list (sets by asking, capture by sum), against the kit's opponent.", player: "Plays cards in turn against the opponent to win.",
            examples: ["a game of asking for cards to make sets", "a capture game by sums on the table"], words: "cards deck hand opponent game", levels: "The opponent's strength follows the level by default; with Easier it plays at its weakest." },

        // ── ball and physics ─────────────────────────────────────────────────
        ball: { family: "ball", about: "Ball tables: pins and holes, mini golf, skee-ball, a paddle and bricks, air hockey against an opponent; table art, walls, shots and scores.", player: "Aims and shoots (or moves the paddle) to score.",
            examples: ["a pin board of falling balls", "a round of mini golf", "a rolled ball into scoring rings", "bricks broken with a paddle"], words: "ball shoot aim pins golf paddle physics" },
        physics_stack: { family: "ball", about: "Objects dropped and turned under physics until all fit and stay still.", player: "Drops and turns the objects so the stack stands.",
            examples: ["blocks stacked into a tower", "crates fitted in a cart", "stones balanced on a beam"], words: "stack drop physics balance turn" },
        drop_machine: { family: "ball", about: "Tokens dropped through pins and funnels into cases; rounds, tries and a score.", player: "Picks where to drop each token to land it in the best case.",
            examples: ["a coin pusher", "a token machine at a fair", "a pin board of prizes"], words: "drop tokens coins machine pins physics" },

        // ── computers and hacking ────────────────────────────────────────────
        terminal: { family: "hacking", about: "A command-line screen: a prompt and a scrolling transcript, commands declared as data, and a small file system of folders and files, some locked behind passwords.", player: "Types commands and presses Enter: lists folders, reads files, unlocks them with passwords, and runs the commands that matter.",
            examples: ["a computer terminal to search", "an old mainframe's files", "a password-protected log", "a console that starts other puzzles"], words: "terminal console command prompt files password computer hacking" },
        memory_dump: { family: "hacking", about: "A password hidden in a screen of scrambled memory: candidate words among symbols, each wrong guess telling how many letters are right in place.", player: "Clicks the words to guess the password, using the likeness of each wrong guess, and the brackets to remove duds or win back tries.",
            examples: ["a password guessed from a memory dump", "a terminal hacked by letter likeness", "a code word deduced from matching letters"], words: "password memory dump likeness guess words hacking" },
        trace_race: { family: "hacking", about: "A race across a network: hop from node to node toward a target before an intrusion trace, following the shortest way on a timer, catches up.", player: "Clicks linked nodes to move, breaks firewalls, uses proxies and decoys, and reaches the target first.",
            examples: ["an intrusion traced through a network", "a courier racing a pursuer across a map", "a signal routed ahead of a counter-trace"], words: "trace network nodes race firewall proxy decoy hacking" },
        signal_align: { family: "hacking", about: "Waveforms on a scope, turned, shifted and scaled by dials, sliders or arrows until they line up with their targets.", player: "Changes each wave's height, frequency, phase or offset, watching the match meter until it is close enough.",
            examples: ["a radio signal tuned to a carrier", "an oscilloscope matched to a reference", "a heartbeat monitor calibrated"], words: "signal wave oscilloscope tune frequency phase align" },

        // ── objects in 3D ────────────────────────────────────────────────────
        turn_model: { family: "objects", about: "A 3D model (OBJ, glTF or GLB) the player turns by dragging or with the arrow keys until a side faces them, or until it stands at a yaw and pitch.", player: "Turns the object over in their hands until it shows the right way, then lets go.",
            examples: ["a lens turned until its arrow faces you", "a statuette turned to face the door", "a carved die showing the right face", "a box turned over to find its maker's mark"], words: "model 3d turn rotate object lens statue obj gltf glb" },

        // ── building blocks ──────────────────────────────────────────────────
        arcade_menu: { family: "blocks", about: "A menu that lists the game's finished repeatable puzzles, each with its best score, to play again.", player: "Picks a puzzle to replay.",
            examples: ["an arcade cabinet of the games played so far", "a scoreboard of minigames"], words: "arcade replay scores menu" },
    };

    root.NeoKitDocs = D;
    if (typeof module !== "undefined") module.exports = D;
})(typeof self !== "undefined" ? self : globalThis);
