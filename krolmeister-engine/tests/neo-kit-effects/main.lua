-- Part of the Krolmeister Project (2019-2026).
-- A test of the puzzle kit's links and effects: one sketch scene, a place for each base puzzle (`make`) built on
-- an effect, and a second form of most that changes the board (other neighbors, other parts, pieces for values,
-- another direction). Everything is declared: structures, takes, effects and layouts; no puzzle has code.

-- A grid of rows x cols cells from (100, 100).
local function grid(rows, cols)
    return { { kind = "grid", rows = rows, cols = cols, cell_size = 50, gap = 10, x = 100, y = 100 } }
end
local PRESS_CELLS = { { take = "press", parts = "cell:*" } }

local places = {}
local function place(id, def)
    local n = #places
    places[#places + 1] = { id = id, label = id, rect = { 10 + (n % 8) * 98, 20 + math.floor(n / 8) * 105, 92, 95 },
        shape = "panel", on_click = function() neo.puzzle.make(def) end }
end

-- Lights: a press toggles the cell and its four neighbors; solved when every cell is lit.
place("lights", { id = "lights", title = "Lights", structures = grid(3, 3), takes = PRESS_CELLS,
    effects = { { kind = "toggle_targets", targets = "neighbors4" } },
    goals = { { kind = "values", select = "cell:*", value = 1 } } })

-- Lights by eight: the eight around it, not the cell itself, on a board of 2 by 3 that starts with one lit.
place("lights8", { id = "lights8", title = "Lights by eight", structures = grid(2, 3), takes = PRESS_CELLS,
    layout = { ["cell:1:1"] = { value = 1 } },
    effects = { { kind = "toggle_targets", targets = "neighbors8", self = false } } })

-- Dials of four faces: turning one (it steps itself) turns its linked partner back.
local function dials(links, allowed, wrap)
    local out = {}
    for i = 1, 3 do
        out[i] = { id = "dial:" .. i, x = 100 + (i - 1) * 90, y = 200, w = 70, h = 70, color = "stone", show = "value",
            value = 0, allowed = allowed, wrap = wrap, links = links[i], takes = { "cycle" } }
    end
    return out
end
place("dials", { id = "dials", title = "Dials", parts = dials({ { "dial:2" }, { "dial:3" }, {} }, { 0, 1, 2, 3 }),
    effects = { { kind = "step_targets", by = -1 } } })

-- Dials moving together the same way, by two, along a list of faces of their own, stopping at the ends.
place("dials2", { id = "dials2", title = "Dials by list", parts = dials({ { "dial:2", "dial:3" }, {}, {} }, { 0, 1, 2, 3, 4 }, false),
    effects = { { kind = "step_targets", from = "dial:1", by = 2, values = { 0, 1, 2, 3, 4 }, wrap = false } } })

-- Gears on pegs: A drives B (same size, the other way) and C (half as large, twice as fast); D lies off to one
-- side until the lever moves it to a peg beside C.
local function peg(n, x) return { id = "peg:" .. n, x = x - 10, y = 290, w = 20, h = 20, color = "stone" } end
local function gear(id, at, r, x) return { id = id, groups = { "gear" }, x = x - r, y = 300 - r, w = 2 * r, h = 2 * r,
    color = "stone", pos = at, values = { radius = r }, takes = { { take = "rotate", steps = 4 } } } end
place("gears", { id = "gears", title = "Gears",
    parts = { peg(1, 100), peg(2, 180), peg(3, 240), peg(4, 510), peg(5, 280),
        gear("gear:a", "peg:1", 40, 100), gear("gear:b", "peg:2", 40, 180), gear("gear:c", "peg:3", 20, 240),
        gear("gear:d", "peg:4", 20, 510),
        { id = "lever", x = 400, y = 400, w = 80, h = 40, color = "red", takes = { "press" } } },
    effects = {
        { kind = "gears", from = "gear:a", drivers = "gear:a" },
        { kind = "move_to", from = "lever", parts = "gear:d", to = "peg:5" },
    } })

-- Gears in a triangle: three of a size, each meshed with both others, jam.
place("jam", { id = "jam", title = "Jammed gears",
    parts = {
        { id = "gear:a", groups = { "gear" }, x = 100, y = 200, w = 80, h = 80, color = "stone", values = { radius = 40 },
          takes = { { take = "rotate", steps = 4 } } },
        { id = "gear:b", groups = { "gear" }, x = 180, y = 200, w = 80, h = 80, color = "stone", values = { radius = 40 } },
        { id = "gear:c", groups = { "gear" }, x = 140, y = 131, w = 80, h = 80, color = "stone", values = { radius = 40 } },
    },
    effects = { { kind = "gears", drivers = "gear:a", tolerance = 2 } } })

-- Gravity: values fall down their columns after a press; "W" stays and holds up what is above it.
place("gravity", { id = "gravity", title = "Gravity", structures = grid(3, 3), takes = PRESS_CELLS,
    layout = { ["cell:1:1"] = { value = "A" }, ["cell:1:2"] = { value = "B" }, ["cell:2:2"] = { value = "W" },
        ["cell:1:3"] = { value = "C" }, ["cell:2:3"] = { value = "D" }, ["cell:*"] = { show = "value" } },
    effects = { { kind = "gravity", fixed = { "W" } } } })

-- Gravity to the left, the emptied cells refilled with X.
place("gravity2", { id = "gravity2", title = "Gravity left", structures = grid(2, 3), takes = PRESS_CELLS,
    layout = { ["cell:1:3"] = { value = "A" }, ["cell:2:2"] = { value = "B" } },
    effects = { { kind = "gravity", dir = "left", refill = { "X" } } } })

-- Gravity of pieces: the pieces in the grid fall down when the button is pressed; a wall holds up piece 2.
place("gravity3", { id = "gravity3", title = "Falling pieces",
    structures = { { kind = "grid", rows = 3, cols = 2, cell_size = 50, gap = 10, x = 100, y = 100, walls = { "2:2:s" },
        pieces = { { id = "piece:1", kind = "A", at = "cell:1:1" }, { id = "piece:2", kind = "B", at = "cell:1:2" },
            { id = "piece:3", kind = "C", at = "cell:2:1" } } } },
    parts = { { id = "drop", x = 400, y = 300, w = 80, h = 40, color = "red", takes = { "press" } } },
    effects = { { kind = "gravity", of = "pieces", when = "on", on = "press" } } })

-- Charge: a press adds one to the cell; past one it fires to the next cell its arrow points to.
place("charge", { id = "charge", title = "Charge", structures = grid(1, 4), takes = PRESS_CELLS,
    layout = { ["cell:1:1"] = { count = 1, values = { dir = "right" } }, ["cell:1:2"] = { count = 1, values = { dir = "right" } },
        ["cell:1:3"] = { count = 1, values = { dir = "right" } }, ["cell:1:4"] = { count = 0, values = { dir = "left" } } },
    effects = { { kind = "charge", max = 1, cascade = "direction" } } })

-- Charge by pattern: a press adds one to the four around; past two a cell fires to its own four.
place("charge2", { id = "charge2", title = "Charge by pattern", structures = grid(3, 3), takes = PRESS_CELLS,
    layout = { ["cell:1:2"] = { count = 2 } },
    effects = { { kind = "charge", max = 2, pattern = "neighbors4", cascade = "pattern" } } })

-- Beam: from the source right; the mirror at the end of the row turns it down to the target once it is turned.
place("beam", { id = "beam", title = "Beam", structures = grid(3, 3),
    takes = { { take = "press", parts = "cell:1:3" } },
    layout = { ["cell:1:1"] = { groups = { "source" }, values = { dir = "right" } }, ["cell:1:3"] = { value = "/" },
        ["cell:3:3"] = { groups = { "target" } } },
    effects = {
        { kind = "step_targets", on = "press", targets = "self", self = true, values = { "/", "\\" } },
        { kind = "beam" },
    } })

-- A colored beam: down from the source, through a red filter, turned right by a mirror; the target wants red.
-- Solved when it is hit.
place("beam2", { id = "beam2", title = "Red beam", structures = grid(3, 3),
    takes = { { take = "press", parts = "cell:3:1" } },
    layout = { ["cell:1:1"] = { groups = { "source" }, values = { dir = "down" } }, ["cell:2:1"] = { value = "filter:red" },
        ["cell:3:1"] = { value = "/" }, ["cell:3:3"] = { groups = { "target" }, values = { color = "red" } } },
    effects = {
        { kind = "step_targets", on = "press", targets = "self", self = true, values = { "/", "\\" } },
        { kind = "beam" },
    },
    goals = { { kind = "values", select = "cell:3:3", name = "hit", value = true } } })

-- Flow: a source pipe, a straight pipe that turns a quarter at each press, and an end pipe.
place("flow", { id = "flow", title = "Pipes", structures = grid(1, 3), takes = { { take = "press", parts = "cell:1:2" } },
    layout = { ["cell:1:1"] = { kind = "end", values = { turn = 1 }, groups = { "source" } },
        ["cell:1:2"] = { kind = "straight", values = { turn = 0 } }, ["cell:1:3"] = { kind = "end", values = { turn = 3 } } },
    effects = {
        { kind = "step_targets", on = "press", targets = "self", self = true, name = "turn", count = 4 },
        { kind = "flow" },
    } })

-- Flow along links: power from the plant through a valve to a house; the valve opens and shuts at a press. Solved
-- when the house has power.
place("flow2", { id = "flow2", title = "Valve",
    parts = {
        { id = "node:plant", groups = { "source" }, links = { "node:valve" }, x = 100, y = 200, w = 60, h = 60, color = "stone" },
        { id = "node:valve", links = { "node:plant", "node:house" }, x = 200, y = 200, w = 60, h = 60, color = "stone",
          values = { open = 0 }, takes = { "press" } },
        { id = "node:house", links = { "node:valve" }, x = 300, y = 200, w = 60, h = 60, color = "stone" },
    },
    effects = {
        { kind = "toggle_targets", targets = "self", name = "open", light = false },
        { kind = "flow", over = "links", as = "power" },
    },
    goals = { { kind = "values", select = "node:house", name = "power", value = true } } })

-- Strings cut: a weight (node 1) hangs by strings (the graph's links) from three anchors; a press on a string cuts
-- it (its value `open` set to false, and it is no longer drawn). Flow over the links, shut by a cut string, tells
-- which anchors still hold the weight: solved when it hangs from anchor 2 alone.
place("strings", { id = "strings", title = "Strings",
    structures = { { kind = "graph", x = 0, y = 0, node_size = 50,
        nodes = { { 300, 300 }, { 300, 120 }, { 120, 300 }, { 480, 300 } }, links = { { 1, 2 }, { 1, 3 }, { 1, 4 } } } },
    layout = { ["node:1"] = { values = { source = true } }, ["link:*"] = { values = { open = true } } },
    takes = { { take = "press", parts = "link:*" } },
    effects = {
        { kind = "set_value", on = "press", from = "link:*", to = "self", name = "open", value = false },
        { kind = "set_value", on = "press", from = "link:*", to = "self", name = "color", value = { 0, 0, 0, 0 } },
        { kind = "flow", over = "links", sources = "node:1", link_gate = "open", as = "held" },
    },
    goals = { { kind = "values", parts = { ["node:2"] = true, ["node:3"] = false, ["node:4"] = false }, name = "held" } } })

-- Counters and formulas: each weight pressed grows by one; a counter counts the presses; a readout sums the
-- weights, a balance shows the left pans less the right, and a second value of the readout counts the weights of 4.
local function weight(n, side, v, x)
    return { id = "w:" .. n, groups = { "w", side }, x = x, y = 200, w = 60, h = 60, color = "stone", value = v, show = "value",
        takes = { "press" } }
end
place("counts", { id = "counts", title = "Counts",
    parts = {
        weight(1, "left", 2, 100), weight(2, "left", 3, 170), weight(3, "right", 4, 300),
        { id = "readout", x = 100, y = 300, w = 100, h = 40, color = "night", show = "value" },
        { id = "tilt", x = 220, y = 300, w = 100, h = 40, color = "night", show = "value" },
        { id = "presses", x = 340, y = 300, w = 100, h = 40, color = "night", show = "value" },
    },
    effects = {
        { kind = "step_targets", on = "press", targets = "self", self = true },
        { kind = "counter", from = "group:w", part = "presses" },
        { kind = "formula", op = "sum", of = "group:w", to = "readout" },
        { kind = "formula", op = "weight", left = "group:left", right = "group:right", to = "tilt" },
        { kind = "formula", op = "count", of = "group:w", equals = "4", to = "readout", as = "fours" },
    } })

-- Push: the arrow moves the piece right, pushing one box ahead of it; the wall stops them.
place("push", { id = "push", title = "Push", structures = grid(1, 5),
    layout = { ["cell:1:1"] = { value = "@" }, ["cell:1:2"] = { value = "o" }, ["cell:1:5"] = { value = "#" },
        ["cell:*"] = { show = "value" } },
    parts = {
        { id = "arrow:right", x = 100, y = 300, w = 60, h = 40, color = "stone", values = { dir = "right" }, takes = { "press" } },
        { id = "moves", x = 200, y = 300, w = 60, h = 40, color = "night", show = "value" },
    },
    effects = {
        { kind = "push", from = "arrow:*" },
        { kind = "counter", on = "move", part = "moves" },
    } })

-- Push with pieces: the mover pushes two crates in a row, which a chain of one would not allow; a wall stops it.
place("push2", { id = "push2", title = "Push pieces",
    structures = { { kind = "grid", rows = 1, cols = 5, cell_size = 50, gap = 10, x = 100, y = 100, walls = { "1:4:e" },
        pieces = { { id = "piece:me", kind = "me", at = "cell:1:1" }, { id = "piece:1", kind = "crate", at = "cell:1:2" },
            { id = "piece:2", kind = "crate", at = "cell:1:3" } } } },
    parts = { { id = "arrow:right", x = 100, y = 300, w = 60, h = 40, color = "stone", values = { dir = "right" }, takes = { "press" } },
        { id = "arrow:left", x = 30, y = 300, w = 60, h = 40, color = "stone", values = { dir = "left" }, takes = { "press" } } },
    effects = { { kind = "push", of = "pieces", from = "arrow:*", piece = "piece:me", chain = 2 } } })

-- set_value: a cut made where the carriage stands (the part its value names), as deep as the lever's notch, only
-- while the motor runs, never filled back (the deeper kept); and a second form on a grid's cells, each cut one deeper.
local function readout(id, x, y, v, more)
    local t = { id = id, x = x, y = y, w = 70, h = 40, color = "stone", value = v, show = "value" }
    for k, w in pairs(more or {}) do t[k] = w end
    return t
end
place("lathe", { id = "lathe", title = "Lathe",
    parts = {
        readout("carriage", 100, 100, 1, { allowed = { 1, 2, 3, 4 }, takes = { "cycle" } }),
        readout("lever", 190, 100, 1, { allowed = { 1, 2, 3 }, takes = { "cycle" } }),
        readout("motor", 280, 100, "off", { takes = { { take = "toggle", states = { "off", "on" } } } }),
        readout("cut", 370, 100, nil, { label = "Cut", takes = { "press" } }),
        readout("depth:1", 100, 220, 0), readout("depth:2", 190, 220, 0), readout("depth:3", 280, 220, 0),
        readout("depth:4", 370, 220, 0),
    },
    effects = { { kind = "set_value", from = "cut", at = { part = "carriage", prefix = "depth:" }, copy = { part = "lever" },
        op = "max", only_if = { part = "motor", value = "on" } } },
    goals = { kind = "values", parts = { ["depth:1"] = 2, ["depth:2"] = 3, ["depth:3"] = 1, ["depth:4"] = 0 } } })
place("lathe_grid", { id = "lathe_grid", title = "Lathe on a grid", structures = grid(1, 4),
    layout = { ["cell:*"] = { show = "value" } },
    parts = { readout("carriage", 100, 300, 1, { allowed = { 1, 2, 3, 4 }, takes = { "cycle" } }),
        readout("cut", 190, 300, nil, { label = "Cut", takes = { "press" } }) },
    effects = { { kind = "set_value", from = "cut", at = { part = "carriage", prefix = "cell:1:" }, add = 1, max = 2 } },
    goals = { kind = "values", parts = { ["cell:1:2"] = 2, ["cell:1:4"] = 1 } } })

-- step_targets by a part's value: each pull of a spigot counts; the release turns its letter wheel on by the count
-- and clears it. Two wheels: the first wanted at C (two pulls), the second at B (one pull, by a wheel that runs
-- backward round its letters).
place("spigots", { id = "spigots", title = "Spigots",
    parts = {
        readout("spigot:1", 100, 100, nil, { label = "Pull", takes = { "press" } }),
        readout("pulls:1", 100, 160, 0),
        readout("wheel:1", 100, 220, "A", { allowed = { "A", "B", "C", "D", "E" } }),
        readout("spigot:2", 190, 100, nil, { label = "Pull", takes = { "press" } }),
        readout("pulls:2", 190, 160, 0),
        readout("wheel:2", 190, 220, "C", { allowed = { "A", "B", "C", "D", "E" } }),
        readout("release", 280, 100, nil, { label = "Release", takes = { "press" } }),
    },
    effects = {
        { kind = "counter", from = "spigot:1", part = "pulls:1" },
        { kind = "counter", from = "spigot:2", part = "pulls:2" },
        { kind = "step_targets", on = "press", from = "release", targets = "wheel:1", by_from = { part = "pulls:1" }, clear_from = true },
        { kind = "step_targets", on = "press", from = "release", targets = "wheel:2", by = -1, by_from = { part = "pulls:2" }, clear_from = true },
    },
    goals = { kind = "values", parts = { ["wheel:1"] = "C", ["wheel:2"] = "B" } } })

-- A lock of a bar and two rings: the bar (0 to 6, at 3) is moved by Down and Up; each move turns the left ring by
-- the same amount while the bar stands below the middle, the right ring from the middle up; rings of eight
-- places wrap round. Solved with the left ring at 7 and the right at 1.
local function bar_lock(id, effect, goal)
    return { id = id, title = id,
        parts = {
            readout("bar", 300, 120, 3, { allowed = { 0, 1, 2, 3, 4, 5, 6 } }),
            readout("down", 200, 120, nil, { label = "Down", takes = { { take = "cycle", target = "bar", step = -1, wrap = false } } }),
            readout("up", 400, 120, nil, { label = "Up", takes = { { take = "cycle", target = "bar", step = 1, wrap = false } } }),
            readout("ring:left", 200, 250, 0),
            readout("ring:right", 400, 250, 0),
        },
        effects = { effect },
        goals = { kind = "values", parts = goal } }
end
place("lock", bar_lock("lock", { kind = "set_value", on = "step", from = "bar", add_change = { part = "self" },
    split = { at = 3, below = "ring:left", above = "ring:right" }, wrap = true, min = 0, max = 7 },
    { ["ring:left"] = 7, ["ring:right"] = 1 }))
-- The same bar turning both rings at twice its move, held between 0 and 9 (no wrap): two Ups make 4.
place("lock_both", bar_lock("lock_both", { kind = "set_value", on = "step", from = "bar", to = "ring:*",
    add_change = { part = "bar", scale = 2 }, min = 0, max = 9 }, { ["ring:left"] = 4, ["ring:right"] = 4 }))

-- A string from corner to corner, cut by a press on it: a link is clicked along its line, not over its whole box;
-- the same with a reach of 300 points takes a click far off the line.
local function cut(id, reach)
    return { id = id, title = id,
        structures = { { kind = "graph", x = 0, y = 0, node_size = 40, link_reach = reach, nodes = { { 100, 100 }, { 400, 400 } },
            links = { { 1, 2 } } } },
        layout = { ["link:*"] = { values = { open = true } } },
        takes = { { take = "press", parts = "link:*" } },
        effects = { { kind = "set_value", on = "press", from = "link:*", to = "self", name = "open", value = false } },
        goals = { { kind = "values", parts = { ["link:1:2"] = false }, name = "open" } } }
end
place("cut", cut("cut"))
place("cut_wide", cut("cut_wide", 300))

-- Boards of hexagons and rings: the same effects along the board's own ways.
local function hexes(rows, cols) return { { kind = "grid", shape = "hex", rows = rows, cols = cols, cell_size = 50, gap = 4, x = 100, y = 100 } } end
local function rings(n, sectors) return { { kind = "grid", shape = "ring", rings = n, sectors = sectors, cx = 300, cy = 260, inner = 40, ring_w = 50 } } end

-- A beam on hexagons: east from the source along the top row; the mirror at its end, "/" (east to north-west, off
-- the board), pressed to "|" (back west along the row), pressed again to "\" (east to south-west), then down the
-- slant to the target. Solved when it is hit.
place("hexbeam", { id = "hexbeam", title = "Hex beam", structures = hexes(3, 4),
    takes = { { take = "press", parts = "cell:1:4" } },
    layout = { ["cell:1:1"] = { groups = { "source" }, values = { dir = "e" } }, ["cell:1:4"] = { value = "/" },
        ["cell:3:3"] = { groups = { "target" } } },
    effects = {
        { kind = "step_targets", on = "press", targets = "self", self = true, values = { "/", "|", "\\" } },
        { kind = "beam" },
    },
    goals = { { kind = "values", select = "cell:3:3", name = "hit", value = true } } })

-- The same board with a mirror of the maker's own: "Z" sends a beam going east on to the south-east, and the target
-- moved there; the source says right (east on hexagons).
place("hexbeam2", { id = "hexbeam2", title = "Own mirror", structures = hexes(3, 4),
    layout = { ["cell:1:1"] = { groups = { "source" }, values = { dir = "right" } }, ["cell:1:3"] = { value = "Z" },
        ["cell:3:4"] = { groups = { "target" } } },
    effects = { { kind = "beam", turns = { { value = "Z", e = "se" } } } },
    goals = { { kind = "values", select = "cell:3:4", name = "hit", value = true } } })

-- Pipes on hexagons: a source end open east, a straight pipe turned a sixth at each press (a third of a turn brings
-- it round), an end open west. Solved when the last pipe is reached.
place("hexflow", { id = "hexflow", title = "Hex pipes", structures = hexes(1, 3), takes = { { take = "press", parts = "cell:1:2" } },
    layout = { ["cell:1:1"] = { kind = "end", values = { turn = 0 }, groups = { "source" } },
        ["cell:1:2"] = { kind = "straight", values = { turn = 2 } }, ["cell:1:3"] = { kind = "end", values = { turn = 3 } } },
    effects = {
        { kind = "step_targets", on = "press", targets = "self", self = true, name = "turn", count = 3 },
        { kind = "flow" },
    },
    goals = { { kind = "values", select = "cell:1:3", name = "powered", value = true } } })

-- Flow on a ring, by masks of the ring's ways: out from the inner sector, round clockwise on the outer ring; the
-- third sector's mask is a letter (W: counterclockwise) and joins; the fourth faces away.
place("ringflow", { id = "ringflow", title = "Ring pipes", structures = rings(2, 4),
    layout = { ["cell:1:1"] = { values = { mask = "out" }, groups = { "source" } }, ["cell:2:1"] = { values = { mask = "in cw" } },
        ["cell:2:2"] = { values = { mask = { "ccw", "cw" } } }, ["cell:2:3"] = { values = { mask = "W" } },
        ["cell:2:4"] = { values = { mask = "out" } } },
    effects = { { kind = "flow" } } })

-- Gravity on hexagons: down keeps the column (south-east and south-west in turn); a second form falls south-west.
place("hexfall", { id = "hexfall", title = "Hex gravity", structures = hexes(3, 2), takes = PRESS_CELLS,
    layout = { ["cell:1:1"] = { value = "A" }, ["cell:1:2"] = { value = "B" }, ["cell:*"] = { show = "value" } },
    effects = { { kind = "gravity" } } })
place("hexfall2", { id = "hexfall2", title = "Hex gravity sw", structures = hexes(3, 2), takes = PRESS_CELLS,
    layout = { ["cell:1:2"] = { value = "B" }, ["cell:*"] = { show = "value" } },
    effects = { { kind = "gravity", dir = "sw" } } })

-- Gravity on a ring: values fall inward; "W" on the middle ring holds up what is outside it.
place("ringfall", { id = "ringfall", title = "Ring gravity", structures = rings(3, 4), takes = PRESS_CELLS,
    layout = { ["cell:3:1"] = { value = "A" }, ["cell:3:2"] = { value = "B" }, ["cell:2:2"] = { value = "W" } },
    effects = { { kind = "gravity", dir = "in", fixed = { "W" } } } })

neo.scene("room", {
    description = "A test room: one panel for each effect.",
    color = "night",
    places = places,
})
