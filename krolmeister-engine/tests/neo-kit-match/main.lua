-- Part of the Krolmeister Project (2019-2026).
-- A test of the matching and finding presets: memory, tile_match (each rule set), spot_diff, hidden_objects and
-- search, each solved by play, lost or tried wrong, and changed (parts moved, levels, special tiles) to show that
-- none is a fixed template. Boards are given or drawn from the manifest's fixed seed.

local RGB = { R = "red", G = "green", B = "blue", Y = "yellow" }

local places = {
    { "memory", function()
        neo.puzzle.memory({ id = "memory", title = "Pairs", faces = { "A", "B", "C" }, deal = { 1, 2, 3, 1, 2, 3 },
            columns = 3, reveal_ms = 300, show_score = true })
    end },
    { "memory_lose", function()
        neo.puzzle.memory({ id = "memory_lose", title = "Pairs", faces = { "A", "B", "C" }, deal = { 1, 2, 3, 1, 2, 3 },
            columns = 3, reveal_ms = 300, misses = 2, lose_outcome = { leave = true, flag = "memory_lost" } })
    end },
    { "memory_moved", function()
        neo.puzzle.memory({ id = "memory_moved", title = "Triples", faces = { { id = "sun", color = "yellow" }, { id = "moon", color = "sky" } },
            copies = 3, deal = { "sun", "moon", "sun", "moon", "sun", "moon" }, columns = 6, card_w = 70, found = "remove",
            layout = { ["card:6"] = { x = 40, y = 420 } },
            levels = { hard = { reveal_ms = 100 } } })
    end },
    { "swap", function()
        neo.puzzle.tile_match({ id = "swap", title = "Swap", rows = 4, cols = 4, key = RGB,
            board = { "RRGB", "GBRG", "BGBR", "GRGB" }, refill = "list", refill_list = { "yellow", "green", "blue", "red" },
            target_score = 60, show_count = false })
    end },
    { "swap_moves", function()
        neo.puzzle.tile_match({ id = "swap_moves", title = "Swap", rows = 4, cols = 4, key = RGB,
            board = { "RRGB", "GBRG", "BGBR", "GRGB" }, refill = "list", refill_list = { "yellow", "green", "blue", "red" },
            target_score = 1000, moves = 1, lose_outcome = { leave = true, flag = "out_of_moves" } })
    end },
    { "bombs", function()
        neo.puzzle.tile_match({ id = "bombs", title = "Bombs", rows = 4, cols = 4,
            kinds = { "red", "green", "blue", { id = "bomb", color = "black", label = "*", as = "red", blast = "row" } },
            key = { R = "red", G = "green", B = "blue", X = "bomb" },
            board = { "GBGB", "RXGR", "BRBG", "GBGB" }, refill = "none", target_score = 60, cell_size = 48,
            layout = { ["cell:4:4"] = { x = 600, y = 400 } } })
    end },
    { "random", function()
        neo.puzzle.tile_match({ id = "random", title = "By chance", rows = 5, cols = 5, target_score = 10 })
    end },
    { "generated", function()
        neo.puzzle.tile_match({ id = "generated", title = "Generated", rows = 6, cols = 6, refill = "no_match",
            generate = { kind = "tiles", seed = 42 }, target_score = 2000 })
    end },
    { "shift", function()
        neo.puzzle.tile_match({ id = "shift", title = "Shift", rules = "shift", rows = 4, cols = 4, key = RGB,
            board = { "RRGR", "GBYG", "BGBY", "YRGB" }, refill = "none", target_score = 30 })
    end },
    { "turn", function()
        neo.puzzle.tile_match({ id = "turn", title = "Turn", rules = "turn", rows = 3, cols = 3, key = RGB,
            board = { "RRG", "RBG", "BGB" }, refill = "none", target_score = 30 })
    end },
    { "hex", function()
        neo.puzzle.tile_match({ id = "hex", title = "Hex turn", rules = "turn", shape = "hex", rows = 3, cols = 3, key = RGB,
            board = { "RGB", "GRB", "BGR" }, refill = "none", target_score = 1000 })
    end },
    { "drop", function()
        neo.puzzle.tile_match({ id = "drop", title = "Drop", rules = "drop", rows = 3, cols = 3,
            kinds = { "red", "green", { id = "wall", color = "stone", fixed = true }, { id = "clone", color = "white", label = "=", copies = true } },
            key = { W = "wall" }, board = { "...", "...", "..W" },
            stage_list = { "green", "red", "red", "clone" }, target_score = 30 })
    end },
    { "same", function()
        neo.puzzle.tile_match({ id = "same", title = "Same", rules = "same", rows = 2, cols = 3, key = RGB,
            board = { "RRB", "BBB" } })
    end },
    { "same_stuck", function()
        neo.puzzle.tile_match({ id = "same_stuck", title = "Same", rules = "same", rows = 2, cols = 3, key = RGB,
            board = { "RGB", "BBR" }, lose_outcome = { leave = true, flag = "stuck" } })
    end },
    { "slide", function()
        neo.puzzle.tile_match({ id = "slide", title = "Slide", rules = "slide", rows = 2, cols = 3,
            kinds = { "2", "4", "8" }, board = { "2.2", "..4" }, spawn = 0, reach_kind = "8", show_count = false })
    end },
    { "fold", function()
        neo.puzzle.tile_match({ id = "fold", title = "Fold", rules = "slide", rows = 2, cols = 4, fold = true,
            kinds = { "2", "4", "8" }, board = { "2.42", "...." }, spawn = 0, reach_kind = "8", show_count = false })
    end },
    { "fold_lose", function()
        neo.puzzle.tile_match({ id = "fold_lose", title = "Fold", rules = "slide", rows = 1, cols = 2, fold = true,
            kinds = { "2", "4", "8" }, board = { "24" }, spawn = 0, reach_kind = "8", miss_is_error = true, misses = 1,
            lose_outcome = { leave = true, flag = "fold_lost" } })
    end },
    { "fold_shrink", function()
        neo.puzzle.tile_match({ id = "fold_shrink", title = "Fold", rules = "slide", rows = 4, cols = 2, fold = true,
            fold_dirs = { "up" }, fold_meet = "cover", fold_shrink = true, folds = 1,
            kinds = { "2", "4", "8" }, board = { "22", "..", "..", "24" }, spawn = 0, reach_kind = "8",
            layout = { ["fold:up"] = { x = 40, y = 420 } } })
    end },
    { "fall", function()
        neo.puzzle.tile_match({ id = "fall", title = "Fall", rules = "fall", rows = 3, cols = 3, key = RGB,
            board = { "...", "...", "RR." }, piece = { "0,0", "-1,0" }, piece_list = { { "blue", "red" } },
            fall_ms = 0, target_score = 30 })
    end },
    { "fall_lose", function()
        neo.puzzle.tile_match({ id = "fall_lose", title = "Fall", rules = "fall", rows = 3, cols = 1,
            kinds = { "red", "green" }, piece = { "0,0", "-1,0" }, piece_list = { { "red", "green" } }, fall_ms = 0,
            target_score = 1000, lose_outcome = { leave = true, flag = "topped" } })
    end },
    { "fall_timed", function()
        neo.puzzle.tile_match({ id = "fall_timed", title = "Fall", rules = "fall", rows = 3, cols = 3, key = RGB,
            board = { "...", "...", "G.." }, piece = { "0,0", "0,1" }, piece_turn = "rotate", entry_col = 1,
            piece_list = { "green" }, fall_ms = 400, collect = { green = 3 },
            layout = { ["move:turn"] = { x = 600, y = 480 } } })
    end },
    { "fall_hex", function()
        neo.puzzle.tile_match({ id = "fall_hex", title = "Fall", rules = "fall", shape = "hex", rows = 3, cols = 3, key = RGB,
            board = { "...", "...", "G.." }, piece = { "0,0", "0,1" }, piece_turn = "rotate", entry_col = 1, match = "groups",
            piece_list = { "green" }, fall_ms = 0, collect = { green = 3 } })
    end },
    { "scroll", function()
        neo.puzzle.tile_match({ id = "scroll", title = "Scroll", rows = 3, cols = 3, key = RGB,
            board = { "GRY", "BYR", "RBG" }, scroll_ms = 1000, scroll_lines = { 1 }, gravity = "none", refill = "none",
            target_score = 30 })
    end },
    { "scroll_lose", function()
        neo.puzzle.tile_match({ id = "scroll_lose", title = "Scroll", rows = 3, cols = 3, key = RGB,
            board = { "GRY", "BYR", "RBG" }, scroll_ms = 1000, scroll_lines = { 1 }, gravity = "none", refill = "none",
            target_score = 30, miss_is_error = true, misses = 1, lose_outcome = { leave = true, flag = "scroll_lost" } })
    end },
    { "scroll_rows", function()
        neo.puzzle.tile_match({ id = "scroll_rows", title = "Scroll", rows = 3, cols = 3, key = RGB,
            board = { "RGB", "YRG", "RBY" }, scroll_lines = { { line = 2, dir = "left", ms = 500 } }, scroll_wrap = false,
            refill = "list", refill_list = { "yellow", "green", "blue" }, scroll_match = false, target_score = 30,
            layout = { ["cell:3:3"] = { x = 600, y = 400 } } })
    end },
    { "rounds", function()
        neo.puzzle.tile_match({ id = "rounds", title = "Rounds", rows = 4, cols = 4, key = RGB,
            refill = "list", refill_list = { "yellow", "green", "blue", "red" },
            rounds = { { board = { "RRGB", "GBRG", "BGBR", "GRGB" }, target_score = 30, flag = "round_one" },
                { board = { "GGBR", "RBGB", "BRGR", "GBRB" }, target_score = 30 } } })
    end },
    { "rounds_lose", function()
        neo.puzzle.tile_match({ id = "rounds_lose", title = "Rounds", rows = 4, cols = 4, key = RGB,
            refill = "list", refill_list = { "yellow", "green", "blue", "red" }, lose_outcome = { leave = true, flag = "round_lost" },
            rounds = { { board = { "RRGB", "GBRG", "BGBR", "GRGB" }, target_score = 1000, moves = 1 } } })
    end },
    { "rounds_kept", function()
        neo.puzzle.tile_match({ id = "rounds_kept", title = "Rounds", rules = "same", rows = 2, cols = 3, key = RGB,
            board = { "RRB", "BBB" }, round_board = "keep", round_score = "total",
            rounds = { { collect = { blue = 3 } }, { clear = true, time_ms = 60000 } } })
    end },
    { "spot", function()
        neo.puzzle.spot_diff({ id = "spot", title = "Differences", differences = { { 40, 40, 60, 60 }, { 200, 150, 50, 50 } },
            grades = { { within_ms = 60000, misses_at_most = 0, outcome = { flag = "grade_a" } }, { outcome = { flag = "grade_b" } } } })
    end },
    { "spot_lose", function()
        neo.puzzle.spot_diff({ id = "spot_lose", title = "Differences", differences = { { 40, 40, 60, 60 } }, misses = 2,
            lose_outcome = { leave = true, flag = "spot_lost" } })
    end },
    { "spot_moved", function()
        neo.puzzle.spot_diff({ id = "spot_moved", title = "Differences", side = "b", differences = { { 40, 40, 60, 60 } },
            layout = { left = { x = 60, y = 300 }, right = { x = 480, y = 60 } } })
    end },
    { "hidden", function()
        neo.puzzle.hidden_objects({ id = "hidden", title = "Find", show_objects = true, objects = {
            { id = "key", name = "Key", x = 40, y = 40 }, { id = "cup", name = "Cup", x = 300, y = 100 },
            { id = "coin", name = "Coin", x = 500, y = 200, collect = true } } })
    end },
    { "hidden_lose", function()
        neo.puzzle.hidden_objects({ id = "hidden_lose", title = "Find", show_objects = true, misses = 1,
            lose_outcome = { leave = true, flag = "hidden_lost" }, objects = { { id = "key", name = "Key", x = 40, y = 40 } } })
    end },
    { "hidden_pan", function()
        neo.puzzle.hidden_objects({ id = "hidden_pan", title = "Pan", show_objects = true, view = { 100, 100, 400, 300 },
            size = { 1000, 300 }, list = "letters", words = { "OK" }, list_size = 1, objects = {
            { id = "o", name = "Ring", letter = "O", x = 50, y = 50 }, { id = "k", name = "Kite", letter = "K", x = 550, y = 100 } } })
    end },
    { "search", function()
        neo.puzzle.search({ id = "search", title = "Search", show_zones = true, digs = 3, detector = true,
            detector_radius = 300, lose_outcome = { leave = true, flag = "out_of_digs" },
            zones = { { id = "chest", x = 300, y = 200, dig = true, flag = "chest_found" },
                { id = "hole1", x = 50, y = 50, dig = true, find = false },
                { id = "note", x = 500, y = 60, say = "A note under the stone." } } })
    end },
    { "search_dig", function()
        neo.puzzle.search({ id = "search_dig", title = "Dig", digs = 3, show_zones = true,
            levels = { hard = { digs = 1 } }, lose_outcome = { leave = true, flag = "out_of_digs" },
            zones = { { id = "chest", x = 300, y = 200, dig = true }, { id = "hole1", x = 50, y = 50, dig = true, find = false },
                { id = "trap", x = 500, y = 300, dig = true, lose = true } } })
    end },
    { "search_lens", function()
        neo.puzzle.search({ id = "search_lens", title = "Charts", show_zones = true, lens = "chart_b.png",
            zones = { { id = "island", x = 100, y = 100, needs = "item:compass" } } })
    end },
    { "compare", function()
        neo.puzzle.search({ id = "compare", title = "Prints", reference = { label = "Sample" },
            files = { "Ames", "Bell", "Cole" }, answer = "Cole" })
    end },
    { "walk", function()
        neo.puzzle.search({ id = "walk", title = "Detector", detector = true, detector_radius = 300, show_zones = true,
            view = { 40, 90, 600, 300 }, figure = { x = 0, y = 0, w = 40, h = 40 }, walk_step = 40,
            zones = { { id = "coin", x = 200, y = 0, dig = true, flag = "coin_found" } } })
    end },
    { "walk_lose", function()
        neo.puzzle.search({ id = "walk_lose", title = "Detector", detector = true, view = { 40, 90, 600, 300 },
            figure = { x = 0, y = 0, w = 40, h = 40 }, misses = 1, lose_outcome = { leave = true, flag = "walk_lost" },
            zones = { { id = "coin", x = 200, y = 0, dig = true } } })
    end },
    { "walk_keys", function()
        neo.puzzle.search({ id = "walk_keys", title = "Detector", detector = true, detector_radius = 300,
            detector_from = "figure", view = { 40, 90, 600, 300 }, figure = { x = 0, y = 0, w = 40, h = 40, color = "red" },
            walk_step = 30, walk_buttons = false, act_label = "Dig", digs = 3,
            layout = { view = { x = 100, y = 120 } },
            zones = { { id = "hole", x = 0, y = 30, dig = true, find = false }, { id = "coin", x = 0, y = 90, dig = true } } })
    end },
}

local list = {}
for i, pl in ipairs(places) do
    list[i] = { id = pl[1], label = pl[1], rect = { 20 + ((i - 1) % 4) * 190, 10 + math.floor((i - 1) / 4) * 36, 170, 30 },
        shape = "panel", on_click = pl[2] }
end

neo.scene("room", {
    description = "A test room: each panel opens a matching or finding puzzle.",
    color = "night",
    places = list,
})
