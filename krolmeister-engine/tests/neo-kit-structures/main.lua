-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's structures: base puzzles (`make`) with grids (square, hex, ring, free), graphs, slots, a tray
-- with a source, pages, stacks and a track. Clicking a piece holds it (or, with one held, puts the held one where
-- the clicked one is); clicking a place puts the held piece there. A Probe spot writes what the structures answer
-- into variables; a Try spot solves the puzzle when its pieces are placed right, else counts a wrong try.

local function pick(p, part)
    local h = p.held()
    if h == nil then
        local ok, why = p.hold(part.id)
        neo.var.why = ok and "held" or why
    elseif h ~= part.id then
        local ok, why = p.put(h, p.where(part.id))
        neo.var.why = ok and "ok" or why
    end
end

local function drop(p, part)
    local h = p.held()
    if not h then
        neo.var.why = "empty"
        return
    end
    local ok, why = p.put(h, part.id)
    neo.var.why = ok and "ok" or why
end

local function list(t)
    if t == nil then return "none" end
    local out = {}
    for i, v in ipairs(t) do out[i] = tostring(v) end
    return #out > 0 and table.concat(out, ",") or "empty"
end

local function try_spot(check)
    return { id = "try", x = 680, y = 440, w = 100, h = 40, color = "green", label = "Try",
        act = function(p)
            if check(p) then p.solve() else
                neo.var.tries = (neo.var.tries or 0) + 1
                p.wrong("Not yet.", true)
            end
        end }
end

local function probe_spot(fn)
    return { id = "probe", x = 20, y = 440, w = 100, h = 40, color = "steel", label = "Probe", act = function(p) fn(p) end }
end

local acts = {
    ["piece:*"] = { act = pick }, ["cell:*"] = { act = drop }, ["node:*"] = { act = drop }, ["slot:*"] = { act = drop },
    ["stack:*"] = { act = drop }, ["track:*"] = { act = drop }, ["bin:*"] = { act = drop }, tray = { act = drop },
}
local function with_acts(more)
    local out = {}
    for k, v in pairs(acts) do out[k] = v end
    for k, v in pairs(more or {}) do out[k] = v end
    return out
end

-- A square grid: a wall right of 1:1, no cell at 2:2; the red piece goes to the top right corner.
local function square(moved)
    neo.puzzle.make({ id = "square", title = "A square grid",
        structures = { { kind = "grid", rows = 3, cols = 3, cell_size = 80, x = 240, y = 100, walls = { "1:1:e" }, holes = { "2:2" },
            pieces = { { kind = "red", color = "red", at = "cell:1:1" }, { kind = "blue", color = "blue", at = "cell:3:3" } } } },
        layout = with_acts(moved and { ["cell:1:3"] = { x = 600, y = 300 } } or nil),
        spots = {
            probe_spot(function(p)
                neo.var.n4 = list(p.neighbors("cell:1:1"))
                neo.var.n8 = list(p.neighbors("cell:2:1", "8"))
                neo.var.path = list(p.path("cell:1:1", "cell:1:3"))
                neo.var.free = list(p.path("cell:1:1", "cell:2:3", { free = true }))
                neo.var.walled = tostring(p.walk("cell:1:1", "right"))
                neo.var.two = tostring(p.walk("cell:3:1", "right", 2))
                neo.var.at = tostring(p.place_at(630, 330))
            end),
            try_spot(function(p) return p.where("piece:1") == "cell:1:3" end),
        } })
end

neo.scene("room", {
    description = "A test room: each panel opens a base puzzle with structures.",
    color = "night",
    places = {
        { id = "square", label = "Square", rect = { 20, 20, 120, 80 }, shape = "panel", on_click = function() square(false) end },
        { id = "moved", label = "Moved", rect = { 150, 20, 120, 80 }, shape = "panel", on_click = function() square(true) end },
        { id = "hex", label = "Hex", rect = { 280, 20, 120, 80 }, shape = "panel", on_click = function()
            neo.puzzle.make({ id = "hex", title = "A hex grid", layout = acts,
                structures = { { kind = "grid", shape = "hex", rows = 3, cols = 3, cell_size = 70, x = 260, y = 110 } },
                spots = { probe_spot(function(p)
                    neo.var.n6 = list(p.neighbors("cell:2:2"))
                    neo.var.se = tostring(p.walk("cell:1:1", "se"))
                    neo.var.at = tostring(p.place_at(p.place("cell:2:2").cx, p.place("cell:2:2").cy))
                end) } })
        end },
        { id = "hex_moved", label = "Hex moved", rect = { 540, 120, 120, 80 }, shape = "panel", on_click = function()
            neo.puzzle.make({ id = "hex_moved", title = "A hex cell moved", layout = with_acts({ ["cell:1:1"] = { x = 600, y = 300 } }),
                structures = { { kind = "grid", shape = "hex", rows = 3, cols = 3, cell_size = 70, x = 260, y = 110 } },
                spots = { probe_spot(function(p)
                    neo.var.at = tostring(p.place_at(635, 340))
                    neo.var.old = tostring(p.place_at(295, 150))
                end) } })
        end },
        { id = "ring_moved", label = "Ring moved", rect = { 670, 120, 120, 80 }, shape = "panel", on_click = function()
            neo.puzzle.make({ id = "ring_moved", title = "A ring sector moved", layout = with_acts({ ["cell:2:1"] = { x = 560, y = 300 } }),
                structures = { { kind = "grid", shape = "ring", rings = 2, sectors = { 1, 4 }, inner = 0, ring_w = 80, cx = 400, cy = 280 } },
                spots = { probe_spot(function(p)
                    local info = p.place("cell:2:1")
                    neo.var.at = tostring(p.place_at(560 + (info.cx - info.x), 300 + (info.cy - info.y)))
                end) } })
        end },
        { id = "ring", label = "Ring", rect = { 410, 20, 120, 80 }, shape = "panel", on_click = function()
            neo.puzzle.make({ id = "ring", title = "A ring grid", layout = acts,
                structures = { { kind = "grid", shape = "ring", rings = 2, sectors = { 1, 4 }, inner = 0, ring_w = 80, cx = 400, cy = 280 } },
                spots = { probe_spot(function(p)
                    neo.var.disc = list(p.neighbors("cell:1:1"))
                    neo.var.n = list(p.neighbors("cell:2:1"))
                    neo.var.ccw = tostring(p.walk("cell:2:1", "ccw"))
                    neo.var.out = tostring(p.walk("cell:1:1", "out"))
                end) } })
        end },
        { id = "free", label = "Free", rect = { 540, 20, 120, 80 }, shape = "panel", on_click = function()
            neo.puzzle.make({ id = "free", title = "A free grid", layout = acts,
                structures = { { kind = "grid", shape = "free", cell_size = 60, near = 120,
                    cells = { { x = 200, y = 300 }, { x = 300, y = 300 }, { x = 500, y = 300 } } } },
                spots = { probe_spot(function(p)
                    neo.var.n1 = list(p.neighbors("cell:1"))
                    neo.var.n3 = list(p.neighbors("cell:3"))
                end) } })
        end },
        { id = "graph", label = "Graph", rect = { 20, 120, 120, 80 }, shape = "panel", on_click = function()
            neo.puzzle.make({ id = "graph", title = "A graph",
                structures = {
                    { kind = "graph", letters = "ABCD", nodes = { { 200, 150 }, { 400, 150 }, { 400, 350 }, { 200, 350 } },
                      links = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 1, 3, length = 900 } },
                      pieces = { { id = "token", kind = "token", color = "gold", at = "node:1" } } },
                    { kind = "graph", id = "oneway", prefix = "d", directed = true, nodes = { { 600, 150 }, { 600, 250 }, { 600, 350 } },
                      links = { { 1, 2 }, { 2, 3 } } },
                },
                layout = { ["node:*"] = { act = function(p, part)
                    local at = p.where("token")
                    if p.open_between(at, part.id) then p.put("token", part.id) neo.var.why = "ok" else neo.var.why = "unlinked" end
                end } },
                spots = {
                    probe_spot(function(p)
                        neo.var.path = list(p.path("node:1", "node:3"))
                        neo.var.back = list(p.path("d:3", "d:1"))
                        neo.var.ahead = list(p.path("d:1", "d:3"))
                        local ids = {}
                        for _, l in ipairs(p.links()) do ids[#ids + 1] = l.id end
                        neo.var.links = list(ids)
                    end),
                    try_spot(function(p) return p.where("token") == "node:4" end),
                } })
        end },
        { id = "slots", label = "Slots", rect = { 150, 120, 120, 80 }, shape = "panel", on_click = function()
            neo.puzzle.make({ id = "slots", title = "Slots, a tray and pages", layout = acts,
                structures = {
                    { kind = "pages", tabs = { "shelf", "bin" }, x = 20, y = 60 },
                    { kind = "slots", id = "shelf", page = "shelf", count = 3, ordered = true, y = 120, accepts = { "a", "b", "c" } },
                    { kind = "slots", id = "bin", prefix = "bin", page = "bin", count = 1, w = 200, h = 120, y = 120, capacity = 0,
                      zone = { c = 2 } },
                    { kind = "tray", y = 300, h = 80, w = 400, x = 200,
                      pieces = { { kind = "c", value = 3, label = "3" }, { kind = "a", value = 1, label = "1" }, { kind = "b", value = 2, label = "2" } },
                      sources = { { id = "well", kind = "c", count = 1, x = 640, y = 310, w = 60, h = 60, piece = { label = "c" } } } },
                },
                spots = {
                    { id = "draw", x = 640, y = 380, w = 100, h = 40, color = "brass", label = "Draw",
                      act = function(p) neo.var.drawn = tostring(p.issue("well")) end },
                    probe_spot(function(p)
                        neo.var.row = list(p.values_by_place("shelf", "value"))
                        neo.var.zone = tostring((p.zone_holds("bin:1")))
                        neo.var.page = tostring(p.page("pages"))
                    end),
                    try_spot(function(p)
                        local v = p.values_by_place("shelf", "value")
                        return v[1] == 1 and v[2] == 2 and v[3] == 3
                    end),
                } })
        end },
        { id = "stacks", label = "Stacks", rect = { 280, 120, 120, 80 }, shape = "panel", on_click = function()
            neo.puzzle.make({ id = "stacks", title = "Two discs on three pegs", layout = acts,
                structures = { { kind = "stack", count = 3, rule = "smaller_on_larger", w = 160, h = 200, y = 160,
                    pieces = { { kind = "disc", size = 2, color = "brick" }, { kind = "disc", size = 1, color = "sea" } } } },
                spots = {
                    probe_spot(function(p) neo.var.peg3 = list(p.contents("stack:3")) end),
                    { id = "reset", x = 360, y = 440, w = 100, h = 40, color = "brick", label = "Reset", act = function(p) p.reset() end },
                    try_spot(function(p) return #p.contents("stack:3") == 2 end),
                } })
        end },
        { id = "track", label = "Track", rect = { 410, 120, 120, 80 }, shape = "panel", on_click = function()
            neo.puzzle.make({ id = "track", title = "A loop", layout = with_acts({ runner = { act = pick } }),
                structures = { { kind = "track", count = 6, loop = true, ring = { 400, 280, 140 }, special = { [3] = { to = 5 } },
                    pieces = { { id = "runner", kind = "runner", color = "orange", at = "track:5" } } } },
                spots = { probe_spot(function(p)
                    local four = p.walk("track:5", "next", 4)
                    neo.var.four = tostring(four)
                    local sp = p.place(four).special
                    neo.var.sent = tostring(sp and sp.to)
                    neo.var.back = tostring(p.walk("track:1", "back"))
                end) } })
        end },
    },
})
