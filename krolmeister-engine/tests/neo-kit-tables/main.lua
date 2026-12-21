-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's table engine (the structure kind `table`): three in a row against the opponent at its weakest
-- and at its strongest, the same on a graph with a node moved by the layout and the strength by level, and games the
-- opponent plays against itself to their ends: a dice race on a track, fox and geese, a color flood, go fish and
-- capture by sum. A Probe spot writes what the table answers into variables.

local function probe()
    return { id = "probe", x = 20, y = 470, w = 100, h = 36, color = "steel", label = "Probe", act = function(p)
        neo.var.moves = #p.table.moves()
        neo.var.side = p.table.side()
        neo.var.winner = tostring(p.table.winner())
        local best = p.table.best()
        neo.var.best = best and tostring(best.to or best.color or best.rank) or "none"
    end }
end

local SIDES = { { id = "x", name = "You", color = "gold", label = "X" }, { id = "o", name = "Opponent", color = "sea", label = "O" } }

local function three(id, strength, board, more)
    local def = { id = id, title = "Three in a row",
        structures = {
            board or { kind = "grid", id = "board", rows = 3, cols = 3, cell_size = 90, x = 120, y = 90 },
            { kind = "table", sides = SIDES, moves = { { move = "place" } }, win = { { kind = "line", length = 3 } },
              opponent = { strength = strength, delay_ms = 200 } },
        },
        spots = { probe() } }
    for k, v in pairs(more or {}) do def[k] = v end
    neo.puzzle.make(def)
end

local function grid_graph()
    local nodes, links = {}, {}
    for r = 1, 3 do for c = 1, 3 do nodes[#nodes + 1] = { x = 80 + c * 100, y = 40 + r * 100 } end end
    local function n(r, c) return (r - 1) * 3 + c end
    for r = 1, 3 do
        for c = 1, 3 do
            if c < 3 then links[#links + 1] = { n(r, c), n(r, c + 1) } end
            if r < 3 then links[#links + 1] = { n(r, c), n(r + 1, c) } end
            if r < 3 and c < 3 then links[#links + 1] = { n(r, c), n(r + 1, c + 1) } end
            if r < 3 and c > 1 then links[#links + 1] = { n(r, c), n(r + 1, c - 1) } end
        end
    end
    return { kind = "graph", id = "board", nodes = nodes, links = links, node_size = 70 }
end

local function selfplay(id, title, structures, more)
    local def = { id = id, title = title, structures = structures, spots = { probe() } }
    for k, v in pairs(more or {}) do def[k] = v end
    neo.puzzle.make(def)
end

local BOTH = { { id = "red", color = "brick", control = "opponent" }, { id = "blue", color = "sea", control = "opponent" } }

local function race(player)
    local red = { id = "red", color = "brick", control = player and "player" or "opponent", waiting = 2 }
    selfplay(player and "race_player" or "race", "A dice race", {
        { kind = "track", id = "lane", count = 10, points = (function()
            local pts = {}
            for k = 1, 10 do pts[k] = { 60 + k * 54, 240 } end
            return pts
        end)(), special = { [6] = { to = 2 } } },
        { kind = "table", board = "lane", route = "lane", dice = { count = 1, faces = 3 },
          sides = { red, { id = "blue", color = "sea", control = "opponent", waiting = 2 } },
          turn = { roll = player and "button" or "auto" },
          moves = { { move = "step", along = "route", capture = "send_back", bear_off = true } },
          win = { { kind = "reach", places = "off" } }, finish = player == true,
          opponent = { strength = player and 1 or 2, delay_ms = player and 200 or 0 } },
    })
end

-- Fox and geese; trapped: the fox in a corner, hemmed in, to move first; chain: the player as the fox, two geese
-- to be taken in one turn by two jumps.
local function fox(trapped, chain)
    local function goose(at) return { kind = "goose", color = "white", at = at } end
    local pieces = { { kind = "fox", color = "orange", label = "F", at = "cell:5:3" },
        goose("cell:1:1"), goose("cell:1:2"), goose("cell:1:3"), goose("cell:1:4"), goose("cell:1:5") }
    if trapped then
        pieces = { { kind = "fox", color = "orange", label = "F", at = "cell:1:1" },
            goose("cell:1:2"), goose("cell:2:1"), goose("cell:2:2"), goose("cell:1:3"), goose("cell:3:1"), goose("cell:3:3") }
    end
    if chain then
        pieces = { { kind = "fox", color = "orange", label = "F", at = "cell:5:1" }, goose("cell:4:2"), goose("cell:2:2"), goose("cell:1:5") }
    end
    selfplay((chain and "chain") or (trapped and "trap") or "fox", "Fox and geese", {
        { kind = "grid", id = "board", rows = 5, cols = 5, cell_size = 64, x = 140, y = 90, pieces = pieces },
        { kind = "table", first = (trapped or chain) and "fox" or "geese", turn_limit = 60, finish = chain == true,
          sides = { { id = "fox", kinds = { "fox" }, control = chain and "player" or "opponent", score = { pieces = 3, mobility = 0.2 } },
              { id = "geese", kinds = { "goose" }, control = "opponent", score = { pieces = 1, progress = 0 } } },
          moves = {
              { move = "step", side = "fox", diagonal = true },
              { move = "jump", side = "fox", diagonal = true, chain = "may" },
              { move = "step", side = "geese", dirs = { "down", "left", "right" } },
          },
          win = { { kind = "capture", side = "fox", count = chain and 2 or 3 }, { kind = "stuck", side = "fox" } },
          end_when = { "no_moves" }, opponent = { strength = 2, delay_ms = chain and 200 or 0 } },
    })
end

local function flood()
    selfplay("flood", "A color flood", {
        { kind = "grid", id = "board", rows = 5, cols = 5, cell_size = 60, x = 140, y = 90 },
        { kind = "table", sides = BOTH, moves = { { move = "flood", colors = { "red", "green", "blue", "gold" },
              rows = { "RGBYR", "GBYRG", "BYRGB", "YRGBY", "RGBYB" }, letters = { R = "red", G = "green", B = "blue", Y = "gold" } } },
          win = { { kind = "majority" }, { kind = "most", of = "owned" } }, finish = false, opponent = { strength = 2, delay_ms = 0 } },
    })
end

local function fish()
    selfplay("fish", "Go fish", {
        { kind = "table", sides = BOTH, deck = { ranks = { 1, 2, 3, 4, 5 }, deal = 5, refill = 1 },
          moves = { { move = "ask", book = 4 } }, win = { { kind = "most", of = "books" } },
          finish = false, opponent = { strength = 2, delay_ms = 0 } },
    })
end

local function scopa()
    selfplay("scopa", "Capture by sum", {
        { kind = "table", sides = BOTH, deck = { ranks = { 1, 2, 3, 4, 5, 6, 7 }, suits = { "coins", "cups" }, deal = 3, table = 4, redeal = true },
          moves = { { move = "capture_sum", sweep = 1 } }, win = { { kind = "most", of = { cards = 1, score = 1 } } },
          finish = false, opponent = { strength = 3, delay_ms = 0 } },
    })
end

neo.scene("room", {
    description = "A test room: each panel opens a table game.",
    color = "night",
    places = {
        { id = "weak", label = "Weak", rect = { 20, 20, 120, 80 }, shape = "panel", on_click = function() three("weak", 1) end },
        { id = "strong", label = "Strong", rect = { 150, 20, 120, 80 }, shape = "panel", on_click = function() three("strong", 3) end },
        { id = "graph", label = "Graph", rect = { 280, 20, 120, 80 }, shape = "panel", on_click = function()
            three("graph", { [""] = 1 }, grid_graph(), { layout = { ["node:5"] = { x = 240, y = 215 } } })
        end },
        { id = "race", label = "Race", rect = { 410, 20, 120, 80 }, shape = "panel", on_click = function() race(false) end },
        { id = "fox", label = "Fox", rect = { 540, 20, 120, 80 }, shape = "panel", on_click = function() fox(false) end },
        { id = "trap", label = "Trap", rect = { 670, 20, 120, 80 }, shape = "panel", on_click = function() fox(true) end },
        { id = "chain", label = "Chain", rect = { 540, 120, 120, 80 }, shape = "panel", on_click = function() fox(false, true) end },
        { id = "race_player", label = "Race (you)", rect = { 410, 120, 120, 80 }, shape = "panel", on_click = function() race(true) end },
        { id = "flood", label = "Flood", rect = { 20, 120, 120, 80 }, shape = "panel", on_click = flood },
        { id = "fish", label = "Fish", rect = { 150, 120, 120, 80 }, shape = "panel", on_click = fish },
        { id = "scopa", label = "Scopa", rect = { 280, 120, 120, 80 }, shape = "panel", on_click = scopa },
    },
})
