-- Part of the Krolmeister Project (2019-2026).
-- A test of the networks and paths presets: toggles, connect, beams, gears, graph_path, dots, untangle and walkers.
-- Each preset has a sample solved by play, one that is lost or answered wrong, and one changed (parts moved, a
-- state's look, a level's setting, another rule) to show it is not a fixed board. No puzzle has code.

local list = {}
local function place(id, kind, def)
    def.id = def.id or id
    def.title = def.title or id
    local n = #list
    list[#list + 1] = { id = id, label = id, rect = { 10 + (n % 5) * 158, 10 + math.floor(n / 5) * 36, 150, 30 },
        shape = "panel", on_click = function() neo.puzzle[kind](def) end }
end

-- ── toggles ─────────────────────────────────────────────────────────────────
-- Lights-out, 3 by 3: a press turns the cell and its four neighbors.
place("lights", "toggles", {})
-- The same, lost after two presses.
place("lights_lose", "toggles", { moves = 2, lose = { outcome = { leave = true, flag = "lights_out" } } })
-- Rows and columns on 2 by 2, one cell moved and given a look of its own, to a board of states asked for.
place("lights_rows", "toggles", { rows = 2, cols = 2, pattern = "row_col", goal_board = { "11", "10" },
    layout = { ["cell:2:2"] = { x = 500, y = 300, looks = { by_value = { [0] = { color = "red" } } } } } })
-- Three states on hard (each cell alone), two on easy.
place("lights_levels", "toggles", { rows = 1, cols = 2, pattern = "self", levels = { hard = { states = 3 } } })
-- Switches, one on in each row, judged on Try.
place("switches", "toggles", { rows = 2, cols = 3, pattern = "self", one_per = "row", check = "try",
    goal_board = { "100", "010" } })
-- Charge: a press adds one; past one a cell fires to the next its arrow points to.
place("charge", "toggles", { mode = "charge", rows = 1, cols = 4, pattern = "self", max = 1, cascade = "direction",
    start = { "1110" }, dirs = { ">>><" }, goal_board = { "0001" } })
-- Levers of four places in a row, each moving only while the one before it is at its place.
place("levers", "toggles", { rows = 1, cols = 3, pattern = "self", states = 4, goal_board = { "213" }, chain = "goal" })
-- The same levers, lost after five presses.
place("levers_lose", "toggles", { rows = 1, cols = 3, pattern = "self", states = 4, goal_board = { "213" }, chain = "goal",
    moves = 5, lose = { outcome = { leave = true, flag = "levers_jammed" } } })
-- A gate of its own: the right cell waits on the left one holding 1 or 2, a lever moved down by the layout.
place("levers_gate", "toggles", { rows = 1, cols = 2, pattern = "self", states = 3, goal_board = { "12" },
    gates = { { cell = "1:2", part = "1:1", value = { 1, 2 } } }, layout = { ["cell:1:2"] = { y = 300 } } })

-- ── connect ─────────────────────────────────────────────────────────────────
-- A source end, a straight pipe standing up, and a target end: the pipe turned a quarter joins them.
place("pipes", "connect", { board = { { "E1", "S0", "E3" } }, sources = { "1:1" }, targets = { "1:3" } })
-- The same judged on Try, lost at the first wrong try.
place("pipes_try", "connect", { board = { { "E1", "S0", "E3" } }, sources = { "1:1" }, targets = { "1:3" },
    check = "try", lose = { tries = 1, outcome = { leave = true, flag = "pipes_burst" } } })
-- A gap filled with a loose pipe from the tray; every pipe must carry; the target moved down.
place("pipes_tray", "connect", { board = { { "E1", ".", "E3" } }, sources = { "1:1" }, targets = { "1:3" },
    tray = { "S1" }, goal = "all", x = 100, y = 100, layout = { ["cell:1:3"] = { y = 160 } } })
-- Wires drawn from the plant through the joint to the lamp.
place("wires", "connect", { mode = "wire", nodes = { { x = 150, y = 250, label = "Plant" }, { x = 400, y = 150, label = "Joint" },
    { x = 650, y = 250, label = "Lamp" } }, sources = { 1 }, targets = { 3 } })
-- Wires to a pattern: exactly 1-2 and 1-3.
place("wires_pattern", "connect", { mode = "wire", nodes = { { x = 150, y = 250 }, { x = 400, y = 150 }, { x = 650, y = 250 } },
    pattern = { { 1, 2 }, { 1, 3 } } })
-- A chain of turns: the corner on the left turned meets the next, which turns and turns it again, four turns in all.
place("chain", "connect", { board = { { "C3", "C2", "C1" } }, chain = true, chain_ms = 200, chain_target = 4 })
-- The same wanting five turns with one charge: the chain ends at four, the charge is spent, lost.
place("chain_lose", "connect", { board = { { "C3", "C2", "C1" } }, chain = true, chain_ms = 100, chain_target = 5,
    charges = 1, lose = { outcome = { leave = true, flag = "chain_out" } } })
-- Passed on wherever a pipe opens toward its neighbor, the straight pipe moved down; one chain's own turns counted;
-- four wanted on easy, five on hard.
place("chain_open", "connect", { board = { { "C3", "S0" } }, chain = true, chain_ms = 100, chain_mutual = false,
    chain_count = "chain", chain_target = 4, levels = { hard = { chain_target = 5 } }, layout = { ["cell:1:2"] = { y = 300 } } })

-- ── beams ───────────────────────────────────────────────────────────────────
-- A source at the top left beams right; the mirror at the row's end turned sends it down to the target.
place("beams", "beams", { board = { "../", "...", "..." }, sources = { { at = "1:1", dir = "right" } }, targets = { "3:3" } })
-- The same judged on Try, answered wrong once: lost.
place("beams_try", "beams", { board = { "../", "...", "..." }, sources = { { at = "1:1", dir = "right" } }, targets = { "3:3" },
    check = "try", lose = { tries = 1, outcome = { leave = true, flag = "beam_lost" } } })
-- A red filter, a mirror to place from the tray, a cell to keep dark, and the target hit in red only.
place("beams_red", "beams", { board = { { ".", ".", "." }, { "filter:red", ".", "." }, { ".", ".", "." } },
    sources = { { at = "1:1", dir = "down" } }, targets = { { at = "3:3", color = "red" } }, avoid = { "1:2" },
    tray = { "\\" }, x = 100, y = 100, layout = { ["cell:3:3"] = { x = 400, y = 330 } } })
-- Letters and mirrors: the beam from the top left passes C and A; the mirror at the row's end, turned, sends it down
-- through R and T, spelling CART along its way.
place("beam_word", "beams", { board = { ".../", "....", "...." }, letters = { ".CA.", "...R", "...T" },
    sources = { { at = "1:1", dir = "right" } }, spells = "CART" })
-- The same judged on Try, lost on a wrong Try.
place("beam_word_try", "beams", { board = { ".../", "....", "...." }, letters = { ".CA.", "...R", "...T" },
    sources = { { at = "1:1", dir = "right" } }, spells = "CART", check = "try",
    lose = { tries = 1, outcome = { leave = true, flag = "beam_word_lost" } } })
-- Another word and letters by level, the beam going left and up from the bottom right, a lettered mirror moved by the
-- layout: WON on easy, WONT on hard.
place("beam_word_levels", "beams", { board = { "/..", "...", "/.." }, letters = { "N..", "O..", ".W." },
    sources = { { at = "3:3", dir = "left" } }, spells = "WON",
    levels = { hard = { letters = { "NT.", "O..", ".W." }, spells = "WONT" } },
    layout = { ["cell:1:1"] = { x = 500, y = 120 } } })

-- ── gears ───────────────────────────────────────────────────────────────────
-- The driver on peg 1, the output on peg 3; the large gear from the tray on peg 2 meshes them; the largest does not fit.
local PEGS = { { x = 150, y = 230 }, { x = 240, y = 230, max = 50 }, { x = 330, y = 230 } }
local GEARS = { { r = 40, at = 1, label = "D" }, { r = 50, label = "50" }, { r = 40, at = 3, label = "O" }, { r = 60, label = "60" } }
place("gears", "gears", { pegs = PEGS, gears = GEARS, driver = "gear:1", outputs = { "gear:3" } })
-- The output must turn the other way from the driver: a three-gear train turns it the same way, so it is not solved.
place("gears_dir", "gears", { pegs = PEGS, gears = GEARS, outputs = { "gear:3" }, dir = -1 })
-- Drawn plain (the kit's box) in place of the round gears.
place("gears_plain", "gears", { pegs = PEGS, gears = GEARS, outputs = { "gear:3" }, look = "plain" })
-- The pegs moved apart by a level: on hard, the middle peg holds the gear of 60 only.
place("gears_hard", "gears", { pegs = PEGS, gears = GEARS, outputs = { "gear:3" },
    levels = { hard = { pegs = { { x = 150, y = 230 }, { x = 250, y = 230, max = 60 }, { x = 350, y = 230 } } } } })

-- ── graph_path ──────────────────────────────────────────────────────────────
local SQUARE = { { 150, 150 }, { 450, 150 }, { 450, 400 }, { 150, 400 } }
local RING = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 1 } }
-- Every link once, from node 1, spelling CODEC.
place("route", "graph_path", { nodes = SQUARE, links = RING, letters = "CODE", every_link_once = true, from = "node:1", spells = "CODEC" })
-- Every node once; landing on the lit middle node loses.
place("route_lit", "graph_path", { nodes = { { 150, 150 }, { 450, 150 }, { 450, 400 }, { 150, 400 }, { 300, 275 } },
    links = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 1, 5 }, { 5, 3 } }, every_node_once = true, forbidden = { 5 },
    lose = { outcome = { leave = true, flag = "route_lit_lost" } } })
-- Every point lit once; landing on a point already lit loses (a star of five, drawn point to point).
local STAR_NODES = { { 300, 100 }, { 480, 230 }, { 410, 420 }, { 190, 420 }, { 120, 230 } }
local STAR_LINKS = { { 1, 3 }, { 3, 5 }, { 5, 2 }, { 2, 4 }, { 4, 1 }, { 1, 2 } }
place("star", "graph_path", { nodes = STAR_NODES, links = STAR_LINKS, every_node_once = true, on_revisit = "lose",
    undo = 0, lose = { outcome = { leave = true, flag = "star_broken" } } })
-- On hard, landing on a lit point is only a wrong try (point 5 may be landed on again), and the route may begin
-- only on point 2.
place("star_levels", "graph_path", { nodes = STAR_NODES, links = STAR_LINKS, every_node_once = true, on_revisit = "lose",
    retrace = true, levels = { hard = { on_revisit = "wrong" } }, start = "node:2", revisit_ok = { 5 }, revisit_text = "That point is lit already." })
-- A security line through the nodes in a given order, either way, with the nodes moved by the layout.
place("route_order", "graph_path", { nodes = SQUARE, links = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 1 }, { 1, 3 } },
    order = { 1, 3, 2 }, reverse = true, layout = { ["node:2"] = { x = 600, y = 100 } } })
-- A rope of length 6 from node 1 to node 4, the links' lengths given: 1-2-4 (3 + 3) is it, 1-3-4 (2 + 5) is not.
place("rope", "graph_path", { nodes = SQUARE, links = { { 1, 2, 3 }, { 2, 3, 3 }, { 1, 4, 2 }, { 4, 3, 5 } },
    from = "node:1", to = "node:3", length = 6, by = "length", undo = 0 })
-- The lengths as the distances between the nodes (1-2 300, 2-4 200, 1-3 400, 3-4 361): 500 on easy (by node 2), 761 on
-- hard (by node 3).
place("rope_levels", "graph_path", { nodes = { { 100, 100 }, { 400, 100 }, { 100, 500 }, { 400, 300 } },
    links = { { 1, 2 }, { 2, 4 }, { 1, 3 }, { 3, 4 } }, from = "node:1", to = "node:4", length = 500, by = "length",
    levels = { hard = { length = 761 } } })

-- Buttons pressed in runs of small, medium, large, each touching the last; the large buttons 3 and 6 end the runs
-- in that order (a run ended on 6 first begins again).
local RUN_NODES = { { x = 150, y = 150, kind = "s" }, { x = 300, y = 150, kind = "m" }, { x = 450, y = 150, kind = "L", size = 60 },
    { x = 150, y = 330, kind = "s" }, { x = 300, y = 330, kind = "m" }, { x = 450, y = 330, kind = "L", size = 60, letter = "2" } }
local RUN_LINKS = { { 1, 2 }, { 2, 3 }, { 4, 5 }, { 5, 6 }, { 1, 4 }, { 2, 5 }, { 3, 6 } }
place("bomb", "graph_path", { nodes = RUN_NODES, links = RUN_LINKS, runs = { "s", "m", "L" }, run_order = { 3, 6 },
    run_text = "Out of order." })
-- The same against the clock: a run out of order costs 10 seconds of 8, so it is lost at once.
place("bomb_time", "graph_path", { nodes = RUN_NODES, links = RUN_LINKS, runs = { "s", "m", "L" }, run_order = { 3, 6 },
    run_cost_ms = 10000, lose = { time_ms = 8000, outcome = { leave = true, flag = "bomb_blown" } } })
-- On hard any kind may stand in the middle of a run, a press that does not fit is a wrong try, and the first large
-- button is moved by the layout.
place("bomb_levels", "graph_path", { nodes = RUN_NODES, links = RUN_LINKS, runs = { "s", "m", "L" }, run_order = { 3, 6 },
    levels = { hard = { runs = { "s", "*", "L" } } }, on_misfit = "wrong", misfit_text = "Not that one.",
    layout = { ["node:3"] = { x = 560, y = 100 } } })
-- Boards in a row: a hop goes one or two boards on, the board left behind falls; the end reached with a board still
-- hanging begins it again by itself.
local BOARDS = { { 100, 250 }, { 250, 250 }, { 400, 250 }, { 550, 250 } }
place("boards", "graph_path", { nodes = BOARDS, links = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 1, 3 }, { 2, 4 } }, every_node_once = true,
    from = "node:1", to = "node:4", start = "node:1", undo = 0, stuck = "reset", stuck_text = "The boards fall." })

-- ── dots ────────────────────────────────────────────────────────────────────
local DOTS = { { x = 150, y = 150 }, { x = 350, y = 150 }, { x = 350, y = 350 }, { x = 150, y = 350 } }
-- Joined in order 1-2-3-4, from either end.
place("dots", "dots", { dots = DOTS, order = { 1, 2, 3, 4 } })
-- Drawn as lines, to the pattern of an L, with a dot moved.
place("dots_lines", "dots", { dots = DOTS, draw = "lines", pattern = { { 1, 2 }, { 2, 3 } },
    layout = { ["dot:4"] = { x = 500, y = 400 } } })

-- ── untangle ────────────────────────────────────────────────────────────────
-- A ring of four whose lines cross at first.
place("untangle", "untangle", { points = { { 120, 120 }, { 420, 320 }, { 420, 120 }, { 120, 320 } }, links = RING })
-- The same on a harder board by level: five points, a star.
place("untangle_hard", "untangle", { points = { { 120, 120 }, { 420, 320 }, { 420, 120 }, { 120, 320 } }, links = RING,
    levels = { hard = { points = { { 300, 100 }, { 400, 380 }, { 150, 200 }, { 450, 200 }, { 200, 380 } },
        links = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 5 }, { 5, 1 } } } } })

-- ── walkers ─────────────────────────────────────────────────────────────────
-- A walker heading right to the end of a corridor; a door on the way, shut, is clicked open; Go starts the run.
place("walk", "walkers", { board = { "....." }, walkers = { { at = "1:1", dir = "right", target = "1:5" } },
    doors = { { at = "1:3", open = false } }, step_ms = 50, max_steps = 12, fail_text = "It cannot get through." })
-- A switch at the corner sends the walker down to its target; a hole in the middle; a fixed arrow; walking from the
-- start, steered while it goes.
place("walk_switch", "walkers", { board = { "...", ".#v", "..." }, walkers = { { at = "1:1", dir = "right", target = "3:3" } },
    switches = { { at = "1:3", dir = "left", choices = { "left", "down" } } }, run = "open", step_ms = 100 })
-- The shortest way, round a shut door that is opened, two walkers that do not share a place.
place("walk_short", "walkers", { board = { "...", "...", "..." }, rule = "shortest", run = "go", step_ms = 50,
    walkers = { { at = "1:1", target = "3:3" }, { at = "3:1", target = "1:3", color = "blue" } },
    doors = { { at = "2:2", open = true } } })

-- A marble dropped in at the top falls through a curl that sends it left and flips; the curl must end pointing
-- right. Only drops turn it.
local CURL = { board = { "...", "v.v", "..." }, run = "drop", entries = { { at = "1:2", label = "In" } }, step_ms = 50,
    turn_switches = false, goal = "switches" }
local function curl(more)
    local def = {}
    for k, v in pairs(CURL) do def[k] = v end
    for k, v in pairs(more) do def[k] = v end
    return def
end
place("curls", "walkers", curl({ switches = { { at = "2:2", dir = "left", choices = { "left", "right" }, turn_after = 2, want = "right" } } }))
-- Two curls side by side, one drop only: the drop on the left flips the left curl right, the right one stays left:
-- lost.
place("curls_lose", "walkers", curl({ board = { "...", ".v.", "..." }, drops = 1, entries = { "1:1", "1:3" },
    switches = { { at = "2:1", dir = "left", choices = { "left", "right" }, turn_after = 2, want = "right" },
        { at = "2:3", dir = "left", choices = { "left", "right" }, turn_after = 2, want = "right" } },
    lose = { outcome = { leave = true, flag = "curls_spent" } } }))
-- The curl starting right, wanted left: one drop sends the marble right and flips it; its cell moved by the layout.
place("curls_two", "walkers", curl({ switches = { { at = "2:2", dir = "right", choices = { "left", "right" }, turn_after = 2,
    want = "left" } }, layout = { ["cell:2:2"] = { x = 520, y = 300 } } }))

neo.scene("room", {
    description = "A test room: each panel opens a networks and paths puzzle.",
    color = "night",
    places = list,
})
