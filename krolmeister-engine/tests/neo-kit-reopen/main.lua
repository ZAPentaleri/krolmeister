-- Part of the Krolmeister Project (2019-2026).
-- A test that play never changes a puzzle's definition: one puzzle of each family is kept as the maker's own table,
-- opened, played, left and opened again; the Check panel then compares every definition with a print of it made as
-- the game began (neo.var.changed: how many differ; changed_ids: which).

local function arcade_stage()
    return { kind = "arcade", lives = 3, invulnerable_ms = 500,
        actors = { { id = "ship", x = 300, y = 600, w = 60, h = 40, control = "key", step = 200, axis = "x", player = true,
            color = "white", label = "ship" } },
        spawners = {
            { id = "rock", at = { { 310, -40 } }, every_ms = 1000, first_ms = 200, speed = 400, aim = "down",
              actor = { w = 40, h = 40, shape = "circle", color = "red", kind = "rock" } } },
        hits = { { a = "ship", b = "rock:*", lives = -1, remove = "b" } } }
end

-- Each family's puzzle: { panel id, opener, definition }.
local DEFS = {
    { "classic", "code", { id = "classic", title = "Two dials", answer = "42" } },
    { "locks", "keypad", { id = "locks", title = "Keypad", answer = "12", layout = { ["key:1"] = { x = 60, y = 300 } } } },
    { "sequence", "simon", { id = "sequence", title = "Simon", sequence = { "green", "red" }, length = 2, step_ms = 300,
        between_ms = 200 } },
    { "arrange", "stacks", { id = "arrange", title = "Crane", count = 2, rule = "any", goal = "take_out", item = "box",
        pieces = { { id = "box", label = "box", color = "brass" }, { id = "key", label = "key", color = "steel" } },
        out = { label = "out" }, crane = { reach = { 1, 3 } }, layout = { ["claw:1"] = { color = "red" } } } },
    { "sliding", "push", { id = "sliding", title = "Hexagons", shape = "hex", board = { "@---", "$---", "-.--" } } },
    { "networks", "toggles", { id = "networks", title = "Lights" } },
    { "logic", "hangman", { id = "logic", title = "Hangman", words = { "kit" } } },
    { "text", "scored_talk", { id = "text", title = "Accusation", cards = {
        { id = "cook", label = "The cook" }, { id = "maid", label = "The maid" },
        { id = "knife", label = "A knife" }, { id = "rope", label = "A rope" } },
        accuse = { { "maid", "rope" } }, tries = 3, layout = { ["card:rope"] = { x = 500, y = 300 } } } },
    { "match", "memory", { id = "match", title = "Pairs", faces = { "A", "B", "C" }, deal = { 1, 2, 3, 1, 2, 3 },
        columns = 3, reveal_ms = 300 } },
    { "dexterity", "whack", { id = "dexterity", title = "Whack", rows = 1, cols = 3, order = "cycle", every_ms = 500,
        first_ms = 300, life_ms = 1500, target = 3, lives = 2 } },
    { "mazes", "steer", { id = "mazes", title = "Passage", step = 40, walls = { { 300, 0, 30, 200 } } } },
    { "tables", "card_game", { id = "tables", rules = "go_fish", strength = 1, ranks = { "A", "K", "Q", "J" }, copies = 3,
        book = 3, hand = 4 } },
    { "ball", "ball", { id = "ball", title = "Pachinko", shots = 3, target = 60 } },
    { "pieces", "jigsaw", { id = "pieces", title = "Jigsaw" } },
    { "arcade", "make", { id = "arcade", title = "Dodge, moved", structures = { arcade_stage() },
        layout = { ship = { x = 700, color = "blue" }, ["rock:*"] = { color = "stone" } },
        goals = { { kind = "survive", for_ms = 60000 } } } },
    { "runners", "make", { id = "runners", title = "Movers",
        parts = { { id = "ball", x = 100, y = 400, w = 20, h = 20, color = "white" } },
        layout = { ball = { x = 200 } },
        runners = { { kind = "mover", id = "bounce", parts = "ball", rule = "straight", heading = { 1, 0 }, speed = 600,
            at_wall = "bounce", bounds = { 100, 0, 400, 520 } } } } },
}

-- A definition as text: every key, in order, down through its tables (a function by its identity).
local function print_of(v, seen)
    local t = type(v)
    if t == "string" then return string.format("%q", v) end
    if t ~= "table" then return tostring(v) end
    seen = seen or {}
    if seen[v] then return "<again>" end
    seen[v] = true
    local keys = {}
    for k in pairs(v) do keys[#keys + 1] = k end
    table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)
    local out = {}
    for _, k in ipairs(keys) do out[#out + 1] = tostring(k) .. "=" .. print_of(v[k], seen) end
    seen[v] = nil
    return "{" .. table.concat(out, ",") .. "}"
end

local PRINTS = {}
for _, d in ipairs(DEFS) do PRINTS[d[1]] = print_of(d[3]) end

local places = {}
for i, d in ipairs(DEFS) do
    local x, y = 20 + ((i - 1) % 8) * 95, 120 + math.floor((i - 1) / 8) * 100
    places[#places + 1] = { id = d[1], label = d[1], rect = { x, y, 85, 85 }, shape = "panel",
        on_click = function() neo.puzzle[d[2]](d[3]) end }
end
places[#places + 1] = { id = "check", label = "Check", rect = { 20, 400, 120, 80 }, shape = "panel",
    on_click = function()
        local changed, ids = 0, {}
        for _, d in ipairs(DEFS) do
            if print_of(d[3]) ~= PRINTS[d[1]] then
                changed = changed + 1
                ids[#ids + 1] = d[1]
            end
        end
        neo.var.changed, neo.var.changed_ids = changed, table.concat(ids, " ")
    end }

neo.scene("room", {
    description = "A test room: one panel for each family's puzzle, and a check of the definitions.",
    color = "night",
    places = places,
})
