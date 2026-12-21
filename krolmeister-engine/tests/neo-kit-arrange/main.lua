-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's arranging presets: zones (a recipe with a source, a tool and a trash; seats from a clue log;
-- sorting into bins in groups; overlapping bins; a belt; an outcome per arrangement; a shelf in order of weight;
-- dress-up on pages), balance (level pans, target pans, the odd one), levels (arrows, holding, switches), sums
-- (pieces placed, lids opened, values set), strands, pouring (a tap and a drain, a mix) and stacks (Hanoi, a crane,
-- a stack in order) and a budget (refused over it, or allowed and judged). Each panel of the room opens one.

local puzzles = {}

puzzles.kitchen = function()
    neo.puzzle.zones({ id = "kitchen", title = "Kitchen",
        zones = { { id = "bowl", label = "Bowl", recipe = { sugar = 2, egg = 1 }, consume = true } },
        pieces = { { kind = "egg", label = "egg", color = "white" }, { kind = "salt", label = "salt", color = "steel" } },
        sources = { { id = "sugar", kind = "sugar", label = "sugar", needs = "item:scoop" } },
        trash = { label = "Trash" },
        spots = { { id = "use_scoop", x = 20, y = 110, w = 100, h = 40, color = "brass", label = "Scoop",
            act = function() neo.hand("scoop") end } } })
end

puzzles.seats = function()
    neo.puzzle.zones({ id = "seats", title = "Seating", check = "try", wrong_text = "Someone is unhappy.",
        zones = { { id = "1", piece = "ann", label = "1" }, { id = "2", piece = "bob", label = "2" }, { id = "3", piece = "cy", label = "3" } },
        pieces = { { id = "ann", kind = "guest", label = "Ann" }, { id = "bob", kind = "guest", label = "Bob" },
            { id = "cy", kind = "guest", label = "Cy" } },
        clues = { "Bob sits in the middle.", "Ann sits left of Bob." }, log = { x = 20, y = 100, w = 170, h = 200, title = "Wishes" } })
end

local function sort(id, moved)
    neo.puzzle.zones({ id = id, title = "Sorting",
        zones = { { id = "fruit", sort = { "apple", "pear" }, group = "food", label = "Fruit" },
            { id = "veg", sort = { "leek" }, group = "food", label = "Vegetables" },
            { id = "tools", sort = { "saw" }, group = "kit", label = "Tools" } },
        pieces = { { kind = "apple", label = "apple" }, { kind = "pear", label = "pear" }, { kind = "leek", label = "leek" },
            { kind = "saw", label = "saw" } },
        place_all = true, lock_done = true, group_outcomes = { kit = { flag = "kit_done" } },
        layout = moved and { ["zone:tools"] = { x = 600, y = 250, w = 140, h = 70 } } or nil })
end
puzzles.sort = function() sort("sort", false) end
puzzles.sort_moved = function() sort("sort_moved", true) end

puzzles.venn = function()
    neo.puzzle.zones({ id = "venn", title = "Overlapping bins",
        zones = { { id = "red", sort = { "apple", "cherry" }, label = "Red", x = 150, y = 90, w = 300, h = 200 },
            { id = "round", sort = { "apple", "ball" }, label = "Round", x = 350, y = 90, w = 300, h = 200 } },
        regions = { { id = "red", ["in"] = { "red" }, x = 190, y = 150, w = 90, h = 80 },
            { id = "both", ["in"] = { "red", "round" }, x = 355, y = 150, w = 90, h = 80 },
            { id = "round", ["in"] = { "round" }, x = 520, y = 150, w = 90, h = 80 },
            { id = "none", ["in"] = {}, x = 680, y = 150, w = 90, h = 80, label = "neither" } },
        pieces = { { kind = "apple", label = "apple" }, { kind = "cherry", label = "cherry" }, { kind = "ball", label = "ball" },
            { kind = "leek", label = "leek" } },
        place_all = true })
end

puzzles.belt = function()
    neo.puzzle.zones({ id = "belt", title = "Belt",
        zones = { { id = "a", sort = { "a" }, label = "A" }, { id = "b", sort = { "b" }, label = "B" } },
        pieces = { { kind = "a", label = "a" }, { kind = "b", label = "b" } },
        place_all = true, belt = { count = 4, y = 300, step_ms = 2000 } })
end

puzzles.trap = function()
    neo.puzzle.zones({ id = "trap", title = "A trap",
        zones = { { id = "1", label = "1" }, { id = "2", label = "2" } },
        pieces = { { id = "ball", kind = "ball", label = "ball" }, { id = "ramp", kind = "ramp", label = "ramp" } },
        arrangements = {
            { id = "good", zones = { ["1"] = "ramp", ["2"] = "ball" }, outcome = { solve = true, flag = "trap_good" } },
            { id = "dud", zones = { ["1"] = "ball" }, outcome = { say = "The ball just sits there.", flag = "trap_dud" } },
        } })
end

puzzles.books = function()
    neo.puzzle.zones({ id = "books", title = "Books by weight", start = "shelf",
        zones = { { id = "1", label = "1" }, { id = "2", label = "2" }, { id = "3", label = "3" } },
        pieces = { { id = "b1", weight = 3, label = "B1" }, { id = "b2", weight = 1, label = "B2" }, { id = "b3", weight = 2, label = "B3" } },
        order = { by = "weight" } })
end

puzzles.dress = function()
    neo.puzzle.zones({ id = "dress", title = "Dress-up", check = "try", pages = { "hats", "coats" },
        zones = { { id = "head", accepts = { "hat" }, capacity = 1, label = "head" }, { id = "body", accepts = { "coat" }, capacity = 1, label = "body" } },
        pieces = { { id = "cap", kind = "hat", label = "cap", page = "hats" }, { id = "topper", kind = "hat", label = "topper", page = "hats" },
            { id = "mac", kind = "coat", label = "mac", page = "coats" } } })
end

puzzles.scale = function()
    neo.puzzle.balance({ id = "scale", title = "Scale",
        pieces = { { id = "w5", weight = 5, label = "5" }, { id = "w3", weight = 3, label = "3" }, { id = "w2", weight = 2, label = "2" },
            { id = "w4", weight = 4, label = "4" } } })
end

puzzles.targets = function()
    neo.puzzle.balance({ id = "targets", title = "Platforms", goal = "targets", show_weights = true, beam = false,
        pans = { { id = "a", target = 7 }, { id = "b", target = 5 } },
        pieces = { { id = "w5", weight = 5, label = "5" }, { id = "w3", weight = 3, label = "3" }, { id = "w4", weight = 4, label = "4" } },
        layout = { ["pan:b"] = { x = 560, y = 120 } } })
end

puzzles.odd = function()
    neo.puzzle.balance({ id = "odd", title = "The odd coin", goal = "odd", odd = "c3", odd_dir = "heavier", weighings = 2,
        wrong_text = "That coin is true.",
        pieces = { { id = "c1", label = "1" }, { id = "c2", label = "2" }, { id = "c3", label = "3" }, { id = "c4", label = "4" } },
        levels = { hard = { weighings = 1 } }, lose = { outcome = { leave = true } } })
end

puzzles.mixer = function()
    neo.puzzle.levels({ id = "mixer", title = "Mixer", max = 6, wrong_text = "Not that blend.",
        bars = { { id = "r", target = 3, label = "red" }, { id = "g", target = 5, label = "green" } } })
end

puzzles.fill = function()
    neo.puzzle.levels({ id = "fill", title = "Battery", control = "hold", hold_rate = 4, tolerance = 1,
        bars = { { id = "cell", target = 6, label = "cell" } } })
end

puzzles.switches = function()
    neo.puzzle.levels({ id = "switches", title = "Switches", control = "switches", check = "every_change", closeness = true,
        bars = { { id = "v", target = 7 } },
        switches = { { id = "a", label = "4", adds = { v = 4 } }, { id = "b", label = "2", adds = { v = 2 } },
            { id = "c", label = "1", adds = { v = 1 } }, { id = "d", label = "3", adds = { v = 3 } } },
        levels = { hard = { bars = { { id = "v", target = 6 } } } } })
end

puzzles.square = function()
    neo.puzzle.sums({ id = "square", title = "Sums", grid = { rows = 2, cols = 2 }, pieces = { 1, 2, 3, 4 },
        row_totals = { 3, 7 }, col_totals = { 4, 6 } })
end

puzzles.lids = function()
    neo.puzzle.sums({ id = "lids", title = "Lids", mode = "switch", check = "try", grid = { rows = 1, cols = 6 },
        values = { "1 2 3 4 5 6" }, row_totals = { 9 } })
end

puzzles.pair = function()
    neo.puzzle.sums({ id = "pair", title = "Pair", mode = "set", grid = { rows = 1, cols = 2 }, values = { { 0, 0 } },
        choices = { 1, 2, 3 }, row_totals = { 4 }, distinct = true, filled = true, layout = { ["cell:1:2"] = { x = 500, y = 300 } } })
end

-- Flaps hinged on a side, flipped over onto the neighbor: the top left one covers the top right, so the top row
-- reads 0 and 5 below.
puzzles.flaps = function()
    neo.puzzle.sums({ id = "flaps", title = "Flaps", mode = "flaps", grid = { rows = 2, cols = 2 }, values = { "1 5", "2 3" },
        hinges = { "E.", ".." }, row_totals = { 0, 5 }, col_totals = { 2, 3 } })
end

-- The same board with a flap below hinged up, both columns at 0 and 3; lost after two flips.
puzzles.flaps_lose = function()
    neo.puzzle.sums({ id = "flaps_lose", title = "Flaps", mode = "flaps", grid = { rows = 2, cols = 2 }, values = { "1 5", "2 3" },
        hinges = { "E.", "N." }, row_totals = { 0, 3 }, col_totals = { 0, 3 },
        lose = { moves = 2, outcome = { leave = true, flag = "flaps_jammed" } } })
end

-- Two flaps flipped onto the middle cell, the last on coming back first; the right cell moved down; the row wants 3
-- on easy and 1 on hard.
puzzles.flaps_stack = function()
    neo.puzzle.sums({ id = "flaps_stack", title = "Flaps", mode = "flaps", grid = { rows = 1, cols = 3 }, values = { "1 2 3" },
        hinges = { "E.W" }, row_totals = { 3 }, levels = { hard = { row_totals = { 1 } } },
        layout = { ["cell:1:3"] = { y = 300 } } })
end

local function necklace(id, more)
    local def = { id = id, title = "Necklace", verdict = "close", close_at = 0.6,
        strands = { { id = "s", design = { "red", "blue", "red" } } },
        bins = { { id = "red", kind = "red", color = "red" }, { id = "blue", kind = "blue", color = "blue" } } }
    for k, v in pairs(more or {}) do def[k] = v end
    neo.puzzle.strands(def)
end
puzzles.necklace = function() necklace("necklace") end
puzzles.bracelets = function()
    necklace("bracelets", { verdict = "count", keep = true, any_order = true,
        strands = { { id = "s", design = { "red", "red" } }, { id = "t", design = { "blue", "red" } } },
        layout = { ["t:*"] = { y = 250 } } })
end

puzzles.jugs = function()
    neo.puzzle.pouring({ id = "jugs", title = "Jugs", target = 4, target_in = "five",
        containers = { { id = "five", size = 5 }, { id = "three", size = 3 } },
        taps = { { id = "tap", label = "tap" } }, drain = { label = "drain" },
        layout = { ["tap:tap"] = { x = 300, y = 60 } } })
end

puzzles.mix = function()
    neo.puzzle.pouring({ id = "mix", title = "Mix", check = "try", liquids = { { id = "red", color = "red" }, { id = "blue", color = "blue" } },
        containers = { { id = "a", size = 4, start = { red = 4 } }, { id = "b", size = 4, start = { blue = 4 } }, { id = "c", size = 4 },
            { id = "d", size = 2 } },
        mix = { c = { red = 2, blue = 2 } } })
end

puzzles.hanoi = function()
    neo.puzzle.stacks({ id = "hanoi", title = "Hanoi", levels = { hard = { discs = 2 } } })
end

puzzles.crane = function()
    neo.puzzle.stacks({ id = "crane", title = "Crane", count = 2, rule = "any", goal = "take_out", item = "box",
        pieces = { { id = "box", label = "box", color = "brass" }, { id = "key", label = "key", color = "steel" } },
        out = { label = "out" }, crane = { reach = { 1, 3 } } })
end

puzzles.tower = function()
    neo.puzzle.stacks({ id = "tower", title = "Tower", rule = "any", goal = "order", to = "2", order = { "c", "b", "a" }, check = "try",
        pieces = { { id = "a", label = "a" }, { id = "b", label = "b" }, { id = "c", label = "c" } },
        layout = { ["stack:2"] = { y = 160 } } })
end

local SUPPLIES = { { id = "rope", kind = "rope", label = "rope 3", value = 3 },
    { id = "fancy", kind = "tent", label = "tent 9", value = 9 }, { id = "plain", kind = "tent", label = "tent 5", value = 5 } }

puzzles.shop = function()
    neo.puzzle.zones({ id = "shop", title = "Supplies",
        zones = { { id = "cart", label = "Cart", recipe = { rope = 1, tent = 1 } } },
        pieces = SUPPLIES, budget = { limit = 10, over_text = "Too dear." } })
end

puzzles.shop_allow = function()
    local pieces = {}
    for i, s in ipairs(SUPPLIES) do pieces[i] = { id = s.id, kind = s.kind, label = s.label, values = { price = s.value } } end
    neo.puzzle.zones({ id = "shop_allow", title = "Supplies, over allowed",
        zones = { { id = "cart", label = "Cart", recipe = { rope = 1, tent = 1 } }, { id = "shelf", label = "Shelf" } },
        pieces = pieces, budget = { limit = 10, min = 7, name = "price", zones = { "cart" }, over = "allow",
            label = "{spent}/{limit}:{left}" },
        layout = { budget = { x = 500, y = 60 } } })
end

local names = { "kitchen", "seats", "sort", "sort_moved", "venn", "belt", "trap", "books", "dress", "scale", "targets", "odd",
    "mixer", "fill", "switches", "square", "lids", "pair", "necklace", "bracelets", "jugs", "mix", "hanoi", "crane", "tower",
    "shop", "shop_allow", "flaps", "flaps_lose", "flaps_stack" }
local places = {}
for i, name in ipairs(names) do
    local r, c = math.floor((i - 1) / 8), (i - 1) % 8
    places[#places + 1] = { id = name, label = name, rect = { 10 + c * 98, 20 + r * 110, 92, 96 }, shape = "panel",
        on_click = function() puzzles[name]() end }
end

neo.item("scoop", { name = "Scoop", description = "A sugar scoop." })
neo.on_start(function() neo.give("scoop") end)

neo.scene("room", {
    description = "A test room: each panel opens an arranging puzzle.",
    color = "night",
    places = places,
})
