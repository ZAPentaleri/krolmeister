-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's rules: base puzzles (`make`) judged by declared goals. Lamps that stay down when clicked,
-- judged on a Try part; dials that step when clicked, with a second answer and progress lights; a fuse box lost
-- after two wrong tries; a puzzle lost when its time runs out; a 2 by 2 grid of numbers that must differ in rows
-- and columns, with a progress count; a sequence of keys; a route over a graph's nodes; a rope through every
-- pulley judged by its length along the links.

local function nothing() end
local function step(p, part) p.set_value(part.id, ((p.value(part.id) or 0) % 3) + 1) end

local function lamps(id, layout, lose)
    local parts = {}
    for i = 1, 3 do
        parts[i] = { id = "lamp:" .. i, x = 100 + (i - 1) * 140, y = 150, w = 100, h = 100, color = "slate", press = "sticky",
            looks = { pressed = { color = "yellow" } }, act = nothing }
    end
    neo.puzzle.make({ id = id, title = "Lamps", parts = parts, layout = layout, check = "try",
        goals = { { kind = "states", parts = { ["lamp:1"] = "pressed", ["lamp:2"] = "normal", ["lamp:3"] = "pressed" } } },
        lose = lose })
end

local function dials(id, levels)
    local parts = {}
    for i = 1, 3 do
        parts[i] = { id = "dial:" .. i, x = 100 + (i - 1) * 140, y = 150, w = 100, h = 100, color = "steel", value = 1,
            show = "value", act = step }
    end
    neo.puzzle.make({ id = id, title = "Dials", parts = parts, levels = levels,
        goals = { { kind = "values", parts = { ["dial:1"] = 2 } }, { kind = "values", parts = { ["dial:2"] = 3 } },
            { kind = "values", parts = { ["dial:3"] = 1 } } },
        answers = { { id = "alt", goals = { kind = "equal", parts = "dial:*", list = { 3, 3, 3 } },
            outcome = { flag = "alt_found", say = "A second answer." } } },
        progress = { show = "lights", of = "goals" } })
end

local function timed(id)
    neo.puzzle.make({ id = id, title = "Timed", parts = { { id = "dial:1", x = 100, y = 150, w = 100, h = 100, value = 1,
        color = "steel", show = "value", act = step } },
        goals = { kind = "values", parts = { ["dial:1"] = 3 } },
        lose = { time_ms = 1000, outcome = { leave = true, flag = "too_slow" } } })
end

local function latin(id, moved)
    neo.puzzle.make({ id = id, title = "Latin square",
        structures = { { kind = "grid", rows = 2, cols = 2, cell_size = 90, x = 200, y = 120 } },
        layout = { ["cell:*"] = { value = 1, show = "value", color = "stone", act = step },
            ["cell:2:2"] = moved and { x = 500, y = 300 } or nil },
        goals = { { kind = "distinct", rows = true, cols = true }, { kind = "sums", rows = { 3, 3 } } },
        progress = { show = "count", of = "goals" } })
end

local function keys(id, mode)
    local parts = {}
    for i = 1, 4 do
        parts[i] = { id = "key:" .. i, x = 100 + (i - 1) * 120, y = 150, w = 100, h = 100, color = "steel", label = tostring(i),
            act = nothing }
    end
    neo.puzzle.make({ id = id, title = "Keys", parts = parts, takes = { { take = "press", parts = "key:*" } },
        goals = { kind = "sequence", list = { "key:2", "key:4", "key:1" }, mode = mode },
        lose = { errors = 3, outcome = { leave = true } } })
end

-- Keys 1 to 4 with rules of the caller's.
local function keys_with(id, def)
    local parts = {}
    for i = 1, 4 do
        parts[i] = { id = "key:" .. i, x = 100 + (i - 1) * 120, y = 150, w = 100, h = 100, color = "steel", label = tostring(i) }
    end
    def.id, def.title, def.parts, def.takes = id, "Keys", parts, { { take = "press", parts = "key:*" } }
    neo.puzzle.make(def)
end

local function route(id)
    neo.puzzle.make({ id = id, title = "Route",
        structures = { { kind = "graph", x = 0, y = 0, nodes = { { 150, 150 }, { 450, 150 }, { 450, 400 }, { 150, 400 } },
            links = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 1 } }, letters = "CODE" } },
        takes = { { take = "draw_path", parts = "node:*" } },
        goals = { kind = "path", every_link_once = true, from = "node:1", spells = "CODEC" } })
end

-- A rope through every pulley once, judged by its length along the links (each link's own length), on Try.
local function rope(id, moved)
    local links = { { 1, 2, 3 }, { 2, 3, 4 }, { 3, 4, 2 }, { 1, 3, 5 }, { 2, 4, 6 }, { 1, 4, 1 } }
    local goal = { kind = "path", every_node_once = true, from = "node:1", by = "length", length = 9 }
    if moved then
        goal.length, goal.links = { 6, 7 }, links
        for _, l in ipairs(goal.links) do l.length = l[3] end
    end
    neo.puzzle.make({ id = id, title = "Rope", check = "try",
        structures = { { kind = "graph", x = 0, y = 0, nodes = { { 150, 150 }, { 450, 150 }, { 450, 400 }, { 150, 400 } },
            links = moved and { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 1, 3 }, { 2, 4 }, { 1, 4 } } or links } },
        takes = { { take = "draw_path", parts = "node:*" } },
        layout = moved and { ["node:3"] = { x = 520, y = 300 } } or nil,
        goals = goal })
end

-- A 2 by 3 grid of bits that cycle 0 and 1 when clicked.
local function bits(id, def)
    def.id, def.title = id, def.title or "Bits"
    def.structures = { { kind = "grid", rows = 2, cols = 3, cell_size = 80, x = 200, y = 120 } }
    def.layout = { ["cell:*"] = { value = 0, allowed = { 0, 1 }, show = "value", color = "stone",
        looks = { by_value = { [1] = { color = "yellow" } } } } }
    def.takes = { { take = "cycle", parts = "cell:*" }, { take = "press", parts = "bell" }, { take = "press", parts = "trap" } }
    def.parts = { { id = "bell", x = 560, y = 120, w = 100, h = 60, color = "brass", label = "Bell" },
        { id = "trap", x = 560, y = 220, w = 100, h = 60, color = "red", label = "Trap" } }
    neo.puzzle.make(def)
end

-- Two slots and a third, pieces a and b to swap: picked and dropped.
local function swap(id)
    neo.puzzle.make({ id = id, title = "Swap",
        structures = { { kind = "slots", count = 3, y = 160, accepts = { "a", "b" },
            pieces = { { kind = "a", label = "a", color = "red", at = "slot:1" }, { kind = "b", label = "b", color = "blue", at = "slot:2" } } } },
        takes = { { take = "pick", parts = "piece:*" }, { take = "drop", parts = "slot:*" } },
        goals = { kind = "placed", homes = { ["piece:1"] = "slot:2", ["piece:2"] = "slot:1" } },
        progress = { show = "count", of = "placed" } })
end

-- Four points joined in a ring whose lines cross at first; dragged until no two cross.
local function untangle(id)
    local parts = {}
    local at = { { 100, 100 }, { 400, 300 }, { 400, 100 }, { 100, 300 } }
    for i, xy in ipairs(at) do
        parts[i] = { id = "dot:" .. i, x = xy[1], y = xy[2], w = 40, h = 40, color = "sky", label = tostring(i) }
    end
    neo.puzzle.make({ id = id, title = "Untangle", parts = parts, takes = { { take = "drag", parts = "dot:*" } },
        goals = { kind = "no_crossing", links = { { "dot:1", "dot:2" }, { "dot:2", "dot:3" }, { "dot:3", "dot:4" }, { "dot:4", "dot:1" } } } })
end

-- Beacons on a network, each turned a quarter by a click, solved when each linked pair points at each other; the
-- second form moves the last beacon by the layout, below the third, so they must face down and up instead.
local function beacons(id, moved)
    neo.puzzle.make({ id = id, title = "Beacons",
        structures = { { kind = "graph", x = 0, y = 0, node_size = 60, nodes = { { 150, 150 }, { 450, 150 }, { 150, 400 }, { 450, 400 } },
            links = { { 1, 2 }, { 3, 4 } } } },
        takes = { { take = "rotate", parts = "node:*", steps = 4 } },
        layout = moved and { ["node:4"] = { x = 120, y = 490 } } or nil,
        goals = { kind = "facing", pairs = "links" } })
end

local places = {
    { "beacons", function() beacons("beacons") end },
    { "beacons_moved", function() beacons("beacons_moved", true) end },
    { "lamps", function() lamps("lamps") end },
    { "lamps_moved", function()
        lamps("lamps_moved", { ["lamp:2"] = { x = 100, y = 300 }, try = { x = 500, y = 40, label = "Test" } })
    end },
    { "fuse", function() lamps("fuse", nil, { tries = 2, outcome = { leave = true, flag = "fuse_blown" } }) end },
    { "dials", function() dials("dials") end },
    { "timed", function() timed("timed") end },
    { "latin", function() latin("latin") end },
    { "latin_moved", function() latin("latin_moved", true) end },
    { "keys", function() keys("keys") end },
    { "keys_any", function() keys("keys_any", "any_order") end },
    { "route", function() route("route") end },
    { "rope", function() rope("rope") end },
    { "rope_moved", function() rope("rope_moved", true) end },
    { "bits", function()
        bits("bits", { check = "on:press:bell", wrong_on = "press:trap",
            goals = { { kind = "counts", rows = { 1, 2 }, cols = { 1, 1, 1 }, of = { value = 1 } },
                { kind = "contains", patterns = { { "11" } } } } })
    end },
    { "checker", function()
        bits("checker", { goals = { kind = "adjacent", rule = "differ", filled = true },
            answers = { { id = "gift", goals = { kind = "var", var = "gift", at_least = 2 }, outcome = "solve" } },
            progress = { show = "meter", of = "adjacent" } })
    end },
    { "gift", function()
        neo.var.gift = 2
        bits("gift", { goals = { kind = "adjacent", rule = "differ", filled = true },
            answers = { { id = "gift", goals = { kind = "var", var = "gift", at_least = 2 }, outcome = "solve" } } })
    end },
    { "combo", function()
        keys_with("combo", { goals = { kind = "sequence", list = { "key:1", "key:2", "key:3" }, mode = "rolling" },
            lose = { moves = 6 } })
    end },
    { "code", function()
        keys_with("code", { check = "full", goals = { kind = "sequence", list = { "3", "1", "4" }, match = "label" } })
    end },
    { "wires", function()
        neo.puzzle.make({ id = "wires", title = "Wires",
            parts = { { id = "src", x = 100, y = 200, w = 80, h = 80, color = "green", label = "Source" },
                { id = "mid", x = 340, y = 100, w = 80, h = 80, color = "steel", label = "Joint" },
                { id = "lamp", x = 580, y = 200, w = 80, h = 80, color = "yellow", label = "Lamp" } },
            takes = { { take = "connect", parts = "src", from = "all", to = "all", mode = "many" },
                { take = "connect", parts = "mid", from = "all", to = "all", mode = "many" },
                { take = "connect", parts = "lamp", from = "all", to = "all", mode = "many" } },
            goals = { kind = "connected", sources = "src", targets = "lamp", via = "links" } })
    end },
    { "swap", function() swap("swap") end },
    { "untangle", function() untangle("untangle") end },
}

local list = {}
for i, pl in ipairs(places) do
    list[i] = { id = pl[1], label = pl[1], rect = { 20 + ((i - 1) % 4) * 190, 10 + math.floor((i - 1) / 4) * 36, 170, 30 },
        shape = "panel", on_click = pl[2] }
end

neo.scene("room", {
    description = "A test room: each panel opens a puzzle judged by the kit's rules.",
    color = "night",
    places = list,
})
