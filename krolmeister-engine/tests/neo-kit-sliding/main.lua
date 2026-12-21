-- Part of the Krolmeister Project (2019-2026).
-- A test of the sliding and moving presets: one sketch scene, a place for each sample. Each preset has a sample
-- solved by play, one that is lost or refuses a wrong move, and one that changes a setting or the layout. Boards lie
-- at (100, 100) with cells of 60 and 4 between, so cell R:C has its middle at (130 + 64 (C - 1), 130 + 64 (R - 1)).
-- Everything is declared; no puzzle has code (the magnet sample's spot hands the magnet, as a game's inventory would).

local places = {}
local function place(id, kind, def)
    local n = #places
    def.id = def.id or id
    def.title = def.title or id
    def.x, def.y = def.x or 100, def.y or 100
    places[#places + 1] = { id = id, label = id, rect = { 10 + (n % 12) * 65, 330 + math.floor(n / 12) * 40, 62, 36 },
        shape = "panel", on_click = function() neo.puzzle[kind](def) end }
end

-- slide, tiles: two moves into the gap.
place("tiles", "slide", { board = { ".1", "32" }, goal = { "12", "3." } })
-- The same with a cell moved by the layout: the tile in it is drawn there and still slides.
place("tiles_moved", "slide", { board = { ".1", "32" }, goal = { "12", "3." },
    layout = { ["cell:1:1"] = { x = 400, y = 100 } } })
-- A whole line slides toward the gap.
place("tiles_line", "slide", { board = { "12." }, goal = { ".12" }, line = true })
-- One random move from the board wanted; the tile then goes back.
place("tiles_shuffle", "slide", { board = { "12." }, shuffle = 1 })
-- Ice: A slides until the wall, then down to the bottom.
place("ice", "slide", { mode = "ice", board = { "A.#", "...", "..." }, goal = { "?.?", "...", ".A." } })
-- Tilt: the board tipped up, then left, puts A out through the exit.
place("tilt", "slide", { mode = "tilt", board = { "O..", ".A.", "..." } })
-- Tilt with one move allowed: a wrong tilt loses.
place("tilt_lose", "slide", { mode = "tilt", board = { "O..", ".A.", "..." }, moves = 1 })
-- Blocks: B moves down out of A's way; A gets out on the right.
place("blocks", "slide", { mode = "blocks", board = { "AAB", "..B", "..." } })
-- Rings: one ring of four turned once; two rings that share a place.
place("rings", "slide", { mode = "rings", board = { "ABCD" }, goal = { "DABC" },
    rings = { { cx = 300, cy = 200, r = 80, count = 4 } } })
place("rings2", "slide", { mode = "rings", board = { "ABCDEFG" }, goal = { "GABCDEF" },
    rings = { { cx = 240, cy = 200, r = 64, count = 4, start_angle = 0 }, { cx = 368, cy = 200, r = 64, count = 4, start_angle = 180 } } })

-- push: three moves right push the box onto its goal (the first by a click on the place beside the figure).
place("push", "push", { board = { "#######", "#@ $ .#", "#######" } })
-- Two moves allowed: lost before the box is home.
place("push_lose", "push", { board = { "#######", "#@ $ .#", "#######" }, moves = 2 })
-- On ice the figure slides on, pushing the box until the wall stops it: one move.
place("push_ice", "push", { board = { "######", "#@ $.#", "######" }, ice = true })
-- A chaser steps toward the figure after each move and catches it.
place("push_chase", "push", { board = { "######", "# @ M#", "######" }, chaser = "M" })
-- Undo: a move taken back.
place("push_undo", "push", { board = { "#######", "#@ $ .#", "#######" }, undo = -1 })

-- pegs: one jump leaves one peg.
place("pegs", "pegs", { board = { "oo." } })
-- No jump left after the first: lost.
place("pegs_stuck", "pegs", { board = { "oo..o" }, stuck = "lose" })
-- A jump across a corner, the last peg where it must be.
place("pegs_diagonal", "pegs", { board = { "o..", ".o.", "..." }, diagonal = true, at = "3:3" })

-- shift_rows: rows shifted until each column holds one letter.
place("shift", "shift_rows", { same = "cols" })
-- One move allowed: a wrong shift loses.
place("shift_lose", "shift_rows", { same = "cols", moves = 1 })
-- Through a spare place: the row shifted right takes the spare in and puts B out.
place("shift_side", "shift_rows", { board = { "AB" }, goal = { "XA" }, side = true, side_piece = "X" })

-- letter_strip: column 3 shifted up so the top row reads CAT.
place("strip", "letter_strip", { words = { "CAT" } })
-- Letters swapped within a column (a swap across columns is refused).
place("strip_swap", "letter_strip", { board = { "DA", "CO" }, shift = "none", swap = "col", words = { "CA", "DO" } })
-- Rows shifted until the first column spells CAT.
place("strip_cols", "letter_strip", { board = { "XC", "AX", "TX" }, shift = "rows", spell = "cols", words = { "CAT" } })

-- slide, stages: the board 2.1 reached first, then .21; Undo goes back to the stage reached.
place("stages", "slide", { board = { "21." }, stages = { { "2.1" }, { ".21" } }, undo = -1, undo_to = "stage" })
-- The first stage locks the pieces it names.
place("stages_lock", "slide", { board = { "21." }, stages = { { rows = { "?.1" }, lock = true }, { ".21" } } })
-- Locking tabs: a tile on its place in the board wanted locks there.
place("lock", "slide", { board = { "AB." }, goal = { ".AB" }, lock = "right" })
-- The same over pieces placed by dragging.
place("lock_place", "slide", { mode = "place", board = { "AB", ".." }, goal = { "..", "BA" }, lock = "right" })
-- Posts lifted, turned and set down: B, walled in, is carried out of A's way.
place("carry", "slide", { mode = "blocks", board = { "AB.", ".B.", ".#." }, carry = { "B" } })
-- Lifted but not turned (a second click sets it down), the exit given.
place("carry_noturn", "slide", { mode = "blocks", board = { "AB.", ".B.", ".#." }, carry = { "*" }, carry_turn = false, exit = "1:3" })
-- Boards placed on the lower row; a wrong one falls back to its place.
place("fall", "slide", { mode = "place", board = { "AB", ".." }, goal = { "..", "AB" }, fall = "wrong" })
-- One wrong try allowed: a fall that counts as a wrong try loses.
place("fall_lose", "slide", { mode = "place", board = { "AB", ".." }, goal = { "..", "AB" }, fall = "wrong", fall_wrong = true, tries = 1 })
-- A wrong one falls off the board; and a piece put with nothing under it falls down.
place("fall_off", "slide", { mode = "place", board = { "AB", ".." }, goal = { "..", "AB" }, fall = "wrong", fall_to = "off" })
place("fall_loose", "slide", { mode = "place", board = { "A.", ".." }, goal = { "..", ".A" }, fall = "loose" })
-- Pistons: the piston at row 1's left end pushes A and B on.
place("pistons", "slide", { mode = "pushed", board = { "AB.", "...", "..." }, goal = { ".AB", "...", "..." }, piston_lines = { "row:1:left" } })
-- One move allowed: a push refused by the wall still spends it, and the puzzle is lost.
place("pistons_lose", "slide", { mode = "pushed", board = { "AB#", "...", "..." }, goal = { "...", ".AB", "..." }, pistons = "both", moves = 1 })
-- Pistons that push pieces sliding on; pipe pieces turned by a click until the path joins.
place("pistons_slide", "slide", { mode = "pushed", board = { "A..", "...", "..." }, goal = { "..A", "...", "..." }, pistons = "rows", piston_slide = true })
place("spin_flow", "slide", { mode = "pushed", board = { "SS" }, key = { S = { kind = "straight" } }, spin = { "S" },
    flow = true, sources = "cell:1:1", targets = "cell:1:2" })
-- One figure on ice: a switch on the floor opens the door, and the figure slides through to the far end.
place("figure", "slide", { mode = "figure", board = { "@.D..", ".....", "S...." }, goal = { "????@", "?????", "?????" },
    doors = { D = {} }, floor = { S = { toggle = "D" } }, visit = { "S" } })
-- A hole in the floor: sliding over it loses.
place("figure_lose", "slide", { mode = "figure", board = { "@.X." }, goal = { "???@" }, floor = { X = { lose = true } } })
-- A floor arrow turns the figure right as it passes; a stop pad holds it.
place("figure_turn", "slide", { mode = "figure", board = { "@..R", "....", "...P", "...." }, goal = { "????", "????", "???@", "????" },
    floor = { R = { turn = "right" }, P = { stop = true } } })

-- push on hexagons: a click beside the figure, then a push to the southeast puts the box on its goal.
place("hex", "push", { shape = "hex", board = { "@---", "$---", "-.--" } })
-- On ice, a race against a chaser: the figure slides up to it and is caught.
place("hex_chase", "push", { shape = "hex", board = { "@---M", "-----" }, ice = true, chaser = "M", exit = "E" })
-- On ice to an exit: east, then southeast.
place("hex_ice", "push", { shape = "hex", board = { "@----", "----E" }, ice = true, exit = "E" })

-- Blocks with Undo: a block's slide taken back puts it where it was.
place("blocks_undo", "slide", { mode = "blocks", board = { "AAB", "..B", "..." }, undo = -1 })
-- The whole board moved by the layout's entry `board`: its blocks, bounds and goal with it.
place("blocks_board", "slide", { mode = "blocks", board = { "AAB", "..B", "..." }, layout = { board = { x = 300, y = 120 } } })
-- Ice with two moves allowed: a slide over two cells is one move, so two slides solve it.
place("ice_moves", "slide", { mode = "ice", board = { "A..", "...", "..." }, goal = { "...", "...", "..A" }, moves = 2 })
-- The same counting every cell a piece passes: the first slide spends both moves, and the puzzle is lost.
place("ice_cells", "slide", { mode = "ice", board = { "A..", "...", "..." }, goal = { "...", "...", "..A" }, moves = 2, count_moves = "cell" })
-- A magnet maze: with the magnet held, the piece follows the pointer through open cells; the wall under 1:2 stops it.
place("magnet", "slide", { board = { "A..", "..." }, goal = { "...", "..A" }, follow = true, needs = "item:magnet",
    walls = { "1:2:s" }, spots = { { id = "hold_magnet", x = 20, y = 260, w = 100, h = 40, color = "brass", label = "Magnet",
        act = function() neo.hand("magnet") end } } })

-- A figure that steps a cell a press (held: again every 200 ms) and carries a color: the red symbol makes it red;
-- the door opens for red only while the figure is beside it or on it, and closes 500 ms after it leaves.
place("doors", "push", { board = { "@-D-E", "r----" }, exit = "E", figure_values = { color = "blue" }, hold_ms = 200,
    doors = { D = { opens_for = { color = "red" }, near = true, close_ms = 500 } }, floor = { r = { set = { color = "red" } } } })
-- The same figure held on an arrow (or its key) steps on by itself.
place("doors_held", "push", { board = { "@-------E" }, exit = "E", hold_ms = 200 })
-- Sliding on ice: the door opens for a fish or a crab of any color, wherever the figure is; the symbol on the way
-- makes the star a fish, so the slide goes through.
place("doors_any", "slide", { mode = "figure", board = { "@f.D..", "......" }, goal = { "?????@", "??????" },
    figure_values = { creature = "star", color = "green" }, doors = { D = { opens_for = { creature = { "fish", "crab" }, color = "*" } } },
    floor = { f = { set = { creature = "fish" } } } })

neo.item("magnet", { name = "Magnet", description = "A magnet." })
neo.on_start(function() neo.give("magnet") end)

neo.scene("room", {
    description = "A test room: one panel for each sliding sample.",
    color = "night",
    places = places,
})
