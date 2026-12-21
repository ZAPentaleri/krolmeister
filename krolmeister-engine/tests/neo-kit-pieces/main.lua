-- Part of the Krolmeister Project (2019-2026).
-- A test of the pieces and pictures presets: jigsaw, packing, edges, paint and layer_order. Each panel opens one
-- puzzle; a wrong try adds one to the variable `wrong`, and solving one adds one to `solved_count`.

local function wrong() neo.var.wrong = (neo.var.wrong or 0) + 1 end
local function solved() neo.var.solved_count = (neo.var.solved_count or 0) + 1 end

local function with(def)
    def.on_wrong = def.on_wrong or wrong
    def.on_solve = def.on_solve or solved
    return def
end

-- jigsaw: four numbered pieces from a tray, dragged home.
neo.puzzle.define("jigsaw", with({ id = "jig", title = "A jigsaw", rows = 2, cols = 2 }))

-- jigsaw judged on Try, pieces picked and put by clicks.
neo.puzzle.define("jigsaw", with({ id = "jig_try", title = "A jigsaw tried", rows = 2, cols = 2, move = "click", check = "try",
    shuffle = false }))

-- jigsaw with turned pieces (right click), a heap instead of a tray, pieces put right held and lit; the board moved by
-- its options, one cell moved by the layout, and three columns on the hard level.
neo.puzzle.define("jigsaw", with({ id = "jig_turn", title = "A jigsaw turned", rows = 2, cols = 2, turn = 4, start = "scatter",
    x = 100, y = 40, lock_right = true, show_correct = true, piece_w = 70, piece_h = 70,
    layout = { ["cell:*"] = {}, ["cell:2:2"] = { x = 500, y = 120 } },
    levels = { hard = { cols = 3 } } }))

-- jigsaw sections swapped where they lie (enhancing), a turntable to turn them.
neo.puzzle.define("jigsaw", with({ id = "jig_swap", title = "Sections swapped", rows = 2, cols = 2, start = "board", turn = 4,
    turn_by = "turntable", turntable = { 900, 60, 100, 100 } }))

-- jigsaw over two boards on pages, round pieces in free places on the second.
neo.puzzle.define("jigsaw", with({ id = "jig_boards", title = "Two boards", pages = true, shuffle = false, move = "click",
    boards = {
        { id = "map", rows = 1, cols = 2, label = "Map" },
        { id = "coin", label = "Coin", cells = { { id = "a", x = 300, y = 200 }, { id = "b", x = 420, y = 200 } } },
    } }))

-- packing: two L shapes fill a two by three board.
neo.puzzle.define("packing", with({ id = "pack", title = "Packing", tray = { 20, 190, 760, 160 } }))

-- packing judged on Try.
neo.puzzle.define("packing", with({ id = "pack_try", title = "Packing tried", check = "try", tray = { 20, 190, 760, 160 } }))

-- packing with heights and a peg: a bar laid twice over the first cell's column, a peg block on the peg; turning by a
-- click, the board moved, shapes given their own colors.
neo.puzzle.define("packing", with({ id = "pack_pegs", title = "Packing with pegs", board = { "2o", "1." }, x = 100, y = 40,
    turn_by = "click", tray = { 20, 190, 760, 160 },
    shapes = { { cells = { "#", "#" }, color = "red" }, { cells = { "#" }, color = "blue" }, { cells = { "o" }, color = "green" } } }))

-- packing by outline: two triangles cover a square, judged by area; corners snap onto the outline's.
neo.puzzle.define("packing", with({ id = "pack_tan", title = "Tangram", mode = "outline", x = 300, y = 40, turn = 8,
    outline = { 0, 0, 200, 0, 200, 200, 0, 200 }, tray = { 20, 280, 760, 160 },
    shapes = { { poly = { 0, 0, 200, 0, 0, 200 } }, { poly = { 200, 0, 200, 200, 0, 200 } } } }))

-- the same judged on Try, corner snap off.
neo.puzzle.define("packing", with({ id = "pack_tan_try", title = "Tangram tried", mode = "outline", x = 300, y = 40, turn = 8, check = "try",
    snap = 0, outline = { 0, 0, 200, 0, 200, 200, 0, 200 }, tray = { 20, 280, 760, 160 },
    shapes = { { poly = { 0, 0, 200, 0, 0, 200 } }, { poly = { 200, 0, 200, 200, 0, 200 } } } }))

-- outline, a general change: the board's cells (an L) are the outline, moved; squares and two triangles laid on a
-- grid of the cell's step.
neo.puzzle.define("packing", with({ id = "pack_grid", title = "Tiles on a grid", mode = "outline", board = { "##", "#." }, x = 100, y = 60,
    snap_grid = 50, tray = { 20, 220, 760, 160 },
    shapes = { { cells = { "#" } }, { cells = { "#" } }, { poly = { 0, 0, 50, 0, 0, 50 } }, { poly = { 50, 0, 50, 50, 0, 50 } } } }))

-- outline, a general change: a bar turned to any angle by its handle, a looser tolerance.
neo.puzzle.define("packing", with({ id = "pack_free", title = "Turned freely", mode = "outline", x = 300, y = 60, turn = 0, turn_free = true,
    turn_by = "handle", tolerance = 0.06, outline = { 0, 0, 50, 0, 50, 100, 0, 100 }, tray = { 20, 280, 760, 160 },
    shapes = { { poly = { 0, 0, 100, 0, 100, 50, 0, 50 } } } }))

-- packing with flipping: an S shape flipped by a click (turned by right click) into a Z-shaped board.
neo.puzzle.define("packing", with({ id = "pack_flip", title = "Flipped", board = { "##.", ".##" }, x = 100, y = 60, turn = 0, flip = true,
    tray = { 20, 220, 760, 160 }, shapes = { { cells = { ".##", "##." } } } }))

-- the same judged on Try.
neo.puzzle.define("packing", with({ id = "pack_flip_try", title = "Flipped, tried", board = { "##.", ".##" }, x = 100, y = 60, turn = 0, flip = true,
    check = "try", tray = { 20, 220, 760, 160 }, shapes = { { cells = { ".##", "##." } } } }))

-- flipping, a general change: a free parallelogram flipped by a Flip button (the shape picked last) to fit its mirror.
neo.puzzle.define("packing", with({ id = "pack_flip_free", title = "Flipped freely", mode = "outline", x = 300, y = 60, turn = 0, flip = true,
    flip_by = "button", flip_x = 600, flip_y = 300, outline = { 50, 0, 150, 0, 100, 50, 0, 50 }, tray = { 20, 220, 760, 160 },
    shapes = { { poly = { 0, 0, 100, 0, 150, 50, 50, 50 } } } }))

-- packing from a bin: bars handed out until the board is full.
neo.puzzle.define("packing", with({ id = "pack_bins", title = "Bins", board = { "###", "###" }, x = 100, y = 60, shapes = {},
    tray = { 20, 220, 760, 160 }, bins = { { id = "bar", cells = { "###" }, label = "Bars" } } }))

-- bins of a set count, judged on Try.
neo.puzzle.define("packing", with({ id = "pack_bins_try", title = "Bins, tried", board = { "###", "###" }, x = 100, y = 60, shapes = {},
    check = "try", tray = { 20, 220, 760, 160 },
    bins = { { id = "bar", cells = { "###" }, count = 1 }, { id = "dot", cells = { "#" }, count = 3 } } }))

-- packing with a turntable: a bar laid on it and turned upright for an upright board.
neo.puzzle.define("packing", with({ id = "pack_tt", title = "Turntable", board = { "#", "#", "#" }, x = 100, y = 60, turn_by = "turntable",
    turntable = { 600, 60, 100, 100 }, tray = { 20, 240, 500, 160 }, shapes = { { cells = { "###" } } } }))

-- the same judged on Try.
neo.puzzle.define("packing", with({ id = "pack_tt_try", title = "Turntable, tried", board = { "#", "#", "#" }, x = 100, y = 60, turn_by = "turntable",
    check = "try", turntable = { 600, 60, 100, 100 }, tray = { 20, 240, 500, 160 }, shapes = { { cells = { "###" } } } }))

-- a general change for bins, the turntable and flipping: a free parallelogram from a bin, flipped on the turntable.
neo.puzzle.define("packing", with({ id = "pack_tt_free", title = "Bin and turntable", mode = "outline", x = 300, y = 60, turn = 8, flip = true,
    turn_by = "turntable", turntable = { 600, 60, 160, 100 }, outline = { 50, 0, 150, 0, 100, 50, 0, 50 }, tray = { 20, 220, 500, 160 },
    shapes = {}, bins = { { id = "par", poly = { 0, 0, 100, 0, 150, 50, 50, 50 }, count = 1 } } }))

-- jigsaw on two views of one thing, turned to by the < and > buttons instead of tabs.
neo.puzzle.define("jigsaw", with({ id = "jig_views", title = "Two views", pages = true, page_by = "turn", shuffle = false, move = "click",
    boards = {
        { id = "front", rows = 1, cols = 2, label = "Front" },
        { id = "back", rows = 1, cols = 2, label = "Back" },
    } }))

-- packing on two pages, a board each (a bar laid flat, a bar upright); both must be filled.
neo.puzzle.define("packing", with({ id = "pack_pages", title = "Two pages", x = 100, y = 60, turn = 0,
    pages = { { id = "flat", label = "Flat", board = { "##" }, shapes = { "##" } },
        { id = "tall", label = "Tall", board = { "#", "#" }, shapes = { { cells = { "#", "#" } } } } } }))

-- outline, a general change: a triangle that starts on the outline a little off and turned 3 degrees is set as if let
-- go there: its angle on a step (eighths) and its corners snapped.
neo.puzzle.define("packing", with({ id = "pack_start", title = "Started off", mode = "outline", x = 300, y = 40, turn = 8,
    outline = { 0, 0, 200, 0, 200, 200, 0, 200 }, tray = { 20, 280, 760, 160 },
    shapes = { { poly = { 0, 0, 200, 0, 0, 200 }, at = { 96, 97 }, angle = 3 }, { poly = { 200, 0, 200, 200, 0, 200 } } } }))

-- the turntable, a general change: the bar on it turned upright by a drag round the turntable, not the Turn button.
neo.puzzle.define("packing", with({ id = "pack_tt_drag", title = "Turntable dragged", board = { "#", "#", "#" }, x = 100, y = 60, turn_by = "turntable",
    turntable = { 600, 60, 100, 100 }, tray = { 20, 240, 500, 160 }, shapes = { { cells = { "###" } } } }))

-- edges: four pieces matched on a two by two board, turned by clicks.
neo.puzzle.define("edges", with({ id = "edge", title = "Edges", turn_by = "click", shuffle = false, turned = false,
    pieces = { { edges = "-,a,b,-" }, { edges = "-,-,c,a" }, { edges = "b,d,-,-" }, { edges = "c,-,-,d" } },
    tray = { 20, 260, 760, 120 } }))

-- edges with pairs that go together (a head and a tail), a border mark, judged on Try.
neo.puzzle.define("edges", with({ id = "edge_pairs", title = "Heads and tails", check = "try", match = "pairs", border = "-",
    pairs = { { "A", "a" } }, cols = 2, rows = 1, shuffle = false, turned = false, move = "swap", start = "board",
    pieces = { { edges = "-,a,-,-" }, { edges = "-,-,-,A" } } }))

-- edges on a wheel: the inner wheel turned until each mark meets its own.
neo.puzzle.define("edges", with({ id = "wheel", title = "A wheel", layout = "wheel", shuffle = false, move = "none",
    pieces = { "N", "E", "S", "W" }, outer = { "E", "S", "W", "N" }, cell_size = 60, radius = 90, outer_radius = 170 }))

-- edges round a ring: three pieces of two marks each, the second turned half way (a right click turns it).
neo.puzzle.define("edges", with({ id = "ring", title = "A ring", layout = "ring", start = "board", shuffle = false, turned = false, cell_size = 70,
    radius = 100, pieces = { { edges = "a,b" }, { edges = "b,c", angle = 180 }, { edges = "c,a" } } }))

-- paint: a two by two grid painted to its answer.
neo.puzzle.define("paint", with({ id = "paint", title = "Paint", rows = 2, cols = 2, palette = { "red", "blue" },
    answer = { "rb", "br" } }))

-- paint, map coloring over regions (no two neighbors alike), with a stamp brush on a grid elsewhere.
neo.puzzle.define("paint", with({ id = "paint_map", title = "Map", rule = "differ", palette = { "red", "green", "blue" },
    regions = {
        { id = "a", x = 200, y = 100, w = 120, h = 120, neighbors = { "b", "c" } },
        { id = "b", x = 330, y = 100, w = 120, h = 120, neighbors = { "c" } },
        { id = "c", x = 200, y = 230, w = 250, h = 100 },
    }, remember = true }))

-- paint with a stamp, a mix over a cell painted at the start, judged on Try; the palette moved.
neo.puzzle.define("paint", with({ id = "paint_stamp", title = "Stamps", rows = 3, cols = 3, check = "try", palette_x = 1000, given_fixed = false,
    palette = { { id = "yellow" }, { id = "blue" }, { id = "green", mark = "g" }, { id = "cross", color = "red", mark = "r", stamp = { ".#.", "#x#", ".#." } } },
    mix = { { "yellow", "blue", "green" } }, start = { "...", "...", "..y" },
    answer = { ".r.", "rrr", ".rg" } }))

-- paint over regions with a picture, each tinted by its paint (multiply).
neo.puzzle.define("paint", with({ id = "paint_tint", title = "Tinted", palette = { "red", "blue" }, tint = "multiply",
    regions = {
        { id = "a", x = 200, y = 100, w = 120, h = 120, picture = "pictures/checker.png" },
        { id = "b", x = 330, y = 100, w = 120, h = 120, picture = "pictures/checker.png", poly = { 330, 100, 450, 100, 390, 220 } },
    }, answer = { a = "red", b = "blue" } }))

-- the same washed over, judged on Try.
neo.puzzle.define("paint", with({ id = "paint_tint_try", title = "Washed", palette = { "red", "blue" }, tint = "wash", tint_alpha = 0.5, check = "try",
    regions = {
        { id = "a", x = 200, y = 100, w = 120, h = 120, picture = "pictures/checker.png" },
        { id = "b", x = 330, y = 100, w = 120, h = 120, picture = "pictures/checker.png" },
    }, answer = { a = "red", b = "blue" } }))

-- tinting, a general change: grid cells given a picture by the layout, a mix painted over one.
neo.puzzle.define("paint", with({ id = "paint_tint_grid", title = "Tinted cells", rows = 1, cols = 2, x = 200, y = 100, palette_x = 600,
    palette = { { id = "yellow" }, { id = "blue" }, { id = "green", mark = "g" } }, mix = { { "yellow", "blue", "green" } }, tint = "multiply",
    layout = { ["cell:*"] = { picture = "pictures/checker.png" } }, answer = { "gy" } }))

-- layer_order: three panes put in order.
neo.puzzle.define("layer_order", with({ id = "layers", title = "Layers", start = { "house", "sky", "hill" } }))

-- layer_order judged on Try, a click sending a pane back.
neo.puzzle.define("layer_order", with({ id = "layers_try", title = "Layers tried", check = "try", left = "back", right = "front",
    start = { "sky", "house", "hill" } }))

-- packing with runs: bars carrying a number a cell, laid into a two by two grid so each row and column adds up to
-- its total (rows 3 and 7, columns 4 and 6): the 1-2 bar on top, the 3-4 bar under it.
neo.puzzle.define("packing", with({ id = "pack_runs", title = "Runs to totals", board = { "##", "##" }, x = 100, y = 60, turn = 0,
    shapes = { { cells = "##", values = "12" }, { cells = "##", values = "34" } }, row_totals = { 3, 7 }, col_totals = { 4, 6 } }))

-- The same judged on Try: the bars the other way up fill the grid but miss the totals, a wrong try.
neo.puzzle.define("packing", with({ id = "pack_runs_try", title = "Runs, tried", board = { "##", "##" }, x = 100, y = 60, turn = 0,
    check = "try", shapes = { { cells = "##", values = "12" }, { cells = "##", values = "34" } }, row_totals = { 3, 7 }, col_totals = { 4, 6 } }))

-- Runs turned upright (a right click), judged by the columns only: 1 over 2, then 3 over 4.
neo.puzzle.define("packing", with({ id = "pack_runs_turn", title = "Runs turned", board = { "##", "##" }, x = 100, y = 60,
    shapes = { { cells = "##", values = { { 1, 2 } } }, { cells = "##", values = { { 3, 4 } } } }, col_totals = { 3, 7 } }))

local panels = { "jig", "jig_try", "jig_turn", "jig_swap", "jig_boards", "pack", "pack_try", "pack_pegs", "edge", "edge_pairs",
    "wheel", "ring", "paint", "paint_map", "paint_stamp", "layers", "layers_try",
    "pack_tan", "pack_tan_try", "pack_grid", "pack_free", "pack_flip", "pack_flip_try", "pack_flip_free", "pack_bins", "pack_bins_try",
    "pack_tt", "pack_tt_try", "pack_tt_free", "paint_tint", "paint_tint_try", "paint_tint_grid",
    "jig_views", "pack_pages", "pack_start", "pack_tt_drag", "pack_runs", "pack_runs_try", "pack_runs_turn" }
local places = {}
for i, id in ipairs(panels) do
    local col, row = (i - 1) % 6, math.floor((i - 1) / 6)
    places[i] = { id = id, label = id, rect = { 20 + col * 128, 20 + row * 60, 118, 54 }, shape = "panel",
        on_click = function() neo.puzzle.open(id) end }
end

neo.scene("room", { description = "A test room: each panel opens a puzzle of pieces and pictures.", color = "night", places = places })
