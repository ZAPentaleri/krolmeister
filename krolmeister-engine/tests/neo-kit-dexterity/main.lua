-- Part of the Krolmeister Project (2019-2026).
-- A test of the dexterity presets: whack, watch, spar, typing_test, catch, throw and orders, each with easy
-- settings, a form that can be lost, and a form changed (places moved, held catches, decoys, keys, other bands,
-- a moving target, counting down, orders from clues with no clock).

local puzzles = {}

-- Whack: three holes in a row, targets in turn, three struck to win; two left alone lose.
puzzles.whack = function()
    neo.puzzle.whack({ id = "whack", title = "Whack", rows = 1, cols = 3, order = "cycle", every_ms = 500, first_ms = 300,
        life_ms = 1500, target = 3, lives = 2 })
end

-- Whack changed: holes given as points (one moved by the layout), targets held to catch, a decoy that costs a life.
puzzles.whack2 = function()
    neo.puzzle.whack({ id = "whack2", title = "Whack, held", places = { { 100, 420 }, { 400, 420, 120, 120 } }, order = "cycle",
        every_ms = 400, first_ms = 200, life_ms = 2500, hold_ms = 500, target = 2, lives = 1,
        kinds = { { kind = "dog", color = "brown" }, { kind = "cat", color = "white", score = 0, lives = -1, weight = 0 } },
        layout = { ["hole:1"] = { x = 700, y = 440 } } })
end

-- Watch: three windows, a figure in each in turn; two clicked as they show win; an empty window clicked loses.
puzzles.watch = function()
    neo.puzzle.watch({ id = "watch", title = "Stake-out", rows = 1, cols = 3, order = "cycle", every_ms = 600, first_ms = 300,
        jitter_ms = 0, life_ms = 2000, target = 2, lives = 1 })
end

-- Watch changed: the windows are the scene's own (parts given), two kinds of figure (the wanted one by weight).
puzzles.watch2 = function()
    neo.puzzle.watch({ id = "watch2", title = "Who is it?", places = { "pane:a", "pane:b" }, order = "cycle", every_ms = 500,
        first_ms = 300, jitter_ms = 0, life_ms = 3000, max_alive = 2, target = 1, lives = 2,
        kinds = { { kind = "suspect", color = "red", weight = 1 }, { kind = "neighbor", color = "green", score = 0, lives = -1, weight = 3 } },
        parts = { { id = "pane:a", x = 100, y = 150, w = 120, h = 160, color = "sky" }, { id = "pane:b", x = 500, y = 150, w = 120, h = 160, color = "sky" } } })
end

-- Spar: attacks at three guard places in turn, each blocked by a click; two blocks win, one strike loses.
puzzles.spar = function()
    neo.puzzle.spar({ id = "spar", title = "Sparring", order = "cycle", every_ms = 500, first_ms = 300, life_ms = 1000,
        target = 2, lives = 1 })
end

-- Spar changed: blocked by keys (1, 2, 3), and an opening on the opponent after each block.
puzzles.spar2 = function()
    neo.puzzle.spar({ id = "spar2", title = "Sparring, keys", block = "keys", order = "cycle", every_ms = 500, first_ms = 300,
        life_ms = 1200, target = 3, lives = 1, opening_ms = 1500, opening_score = 2 })
end

-- Typing: balloons rising with A on them; three typed win; a letter on none loses (one life).
puzzles.typing = function()
    neo.puzzle.typing_test({ id = "typing", title = "Balloons", letters = "A", every_ms = 400, first_ms = 200, jitter_ms = 0,
        drift_speed = 40, target = 3, lives = 1, wrong_lives = 1, keyboard = "physical" })
end

-- Typing changed: falling from the top, B and C, the screen's keys clicked; a time to last instead of a score.
puzzles.typing2 = function()
    neo.puzzle.typing_test({ id = "typing2", title = "Falling letters", letters = "B", from = "edge:top", every_ms = 300,
        first_ms = 100, jitter_ms = 0, drift_speed = 30, target = 0, time_ms = 1500, lives = 0, keyboard = "onscreen" })
end

-- Catch: one band of wide, slow fish; the hook dropped in the water's middle catches one.
puzzles.catch = function()
    neo.puzzle.catch({ id = "catch", title = "Fishing", target = 2, lives = 0,
        bands = { { y = 300, h = 60, w = 200, kind = "trout", score = 2, speed = 300, every_ms = 5000, first_ms = 100 } } })
end

-- Catch changed: an empty drop is a miss with one life; the water moved and the fish faster from the right.
puzzles.catch2 = function()
    neo.puzzle.catch({ id = "catch2", title = "Fishing, hard", target = 1, lives = 1, miss_lives = 1, drop_to = "bottom",
        water = { 100, 250, 1000, 300 },
        bands = { { y = 300, kind = "eel", speed = 300, every_ms = 9000, first_ms = 8000, from = "right" } } })
end

-- Throw: a board with a bull at its middle; a throw at full power lands there.
local BOARD = { 340, 100, 600, 400 }
puzzles.throw = function()
    neo.puzzle.throw({ id = "throw", title = "Darts", board = BOARD, target = 50, throws = 3, rounds = 1,
        targets = { { id = "target:bull", x = 610, y = 270, w = 60, h = 60, shape = "circle", score = 50, color = "red" },
            { id = "target:ring", x = 540, y = 200, w = 200, h = 200, shape = "circle", score = 10, color = "cream" } } })
end

-- Throw changed: counted down from 30 (a bull is 20, a ring 10), too little power lands low, an obstacle on a route.
puzzles.throw2 = function()
    neo.puzzle.throw({ id = "throw2", title = "Darts, down to zero", board = { 0, 100, 1280, 400 }, scoring = "countdown",
        start_score = 30, throws = 3, rounds = 2, power_error = 3, sweet_power = 100, power_tolerance = 10,
        targets = { { id = "target:bull", x = 610, y = 270, w = 60, h = 60, shape = "circle", score = 20, color = "red" },
            { id = "target:ring", x = 540, y = 200, w = 200, h = 200, shape = "circle", score = 10, color = "cream" } },
        obstacles = { { id = "post", x = 0, y = 380, w = 40, h = 40, control = "path", route = { { 0, 380 }, { 1200, 380 } },
            speed = 1, loop = "pingpong" } } })
end

-- Orders: a bun with a well-done patty; the patty grilled 2 to 4 seconds. Two misses lose.
puzzles.orders = function()
    neo.puzzle.orders({ id = "orders", title = "The grill", lives = 2,
        orders = { { items = { "bun", "patty:well" }, tip = 3 }, { items = { "lettuce" }, tip = 1 } } })
end

-- Orders changed: from clues with no clock but each order timed, a blender that makes juice, in random order.
puzzles.orders2 = function()
    neo.puzzle.orders({ id = "orders2", title = "The juice bar", lives = 1, show_items = false, order_ms = 2000,
        ingredients = { { kind = "orange", label = "Orange", color = "orange" }, { kind = "ice", label = "Ice", color = "white" } },
        stations = { { id = "blender", label = "Blender", accepts = { "orange" }, times = { 1000 }, states = { "whole", "blended" },
            makes = { orange = "juice" } } },
        orders = { { items = { "juice" }, clue = "Something to drink, not too cold." } } })
end

-- Whack in rounds: one struck ends the first round; the second, with targets that stay longer, ends at a score of three.
puzzles.whack3 = function()
    neo.puzzle.whack({ id = "whack3", title = "Whack, rounds", rows = 1, cols = 3, order = "cycle", every_ms = 500,
        first_ms = 300, life_ms = 1500, lives = 3, hud = { "score", "round" },
        rounds = { { score = 1 }, { score = 3, spawners = { target = { life_ms = 4000 } } } } })
end

-- Typing words: balloons carrying GO; G then O pops one; a wrong letter begins the word again; two words win.
puzzles.typing3 = function()
    neo.puzzle.typing_test({ id = "typing3", title = "Words", mode = "words", words = { "GO" }, every_ms = 400,
        first_ms = 200, jitter_ms = 0, drift_speed = 20, target = 2, lives = 0, keyboard = "both" })
end

-- Catch changed: two bands from the right, the near one empty for now; dropped by Enter to the bottom, the hook
-- passes the empty band and takes the big fish below (three points: the score to win).
puzzles.catch3 = function()
    neo.puzzle.catch({ id = "catch3", title = "Fishing, deep", target = 3, lives = 0, drop_to = "bottom", drop_key = "enter",
        bands = { { y = 240, kind = "minnow", score = 1, speed = 100, every_ms = 60000, first_ms = 60000, from = "right" },
            { y = 440, h = 60, w = 300, kind = "pike", score = 3, speed = 300, every_ms = 60000, first_ms = 100, from = "right" } } })
end

-- Throw with two kinds of shot counted apart: pebbles (three throws, two hits wanted) and a stone (one throw, one
-- hit wanted) at a window, chosen by their parts; won when both counts are reached.
puzzles.throw3 = function()
    neo.puzzle.throw({ id = "throw3", title = "Pebbles at a window", board = BOARD,
        targets = { { id = "target:window", x = 590, y = 250, w = 100, h = 100, score = 1, color = "sky" } },
        kinds = { { kind = "pebble", label = "Pebbles", throws = 3, target = 2, shot = { w = 10, h = 10, color = "stone" } },
            { kind = "stone", label = "Stone", throws = 1, target = 1, shot = { w = 22, h = 22, color = "brown" } } } })
end

-- Orders with an extra: the maker's answers beside the preset's own goal; a tip of 3 or more on the first order sets
-- the flag of an extra (an answer found, the puzzle going on), and the orders served still win.
puzzles.orders3 = function()
    neo.puzzle.orders({ id = "orders3", title = "The grill, tips", lives = 2,
        orders = { { items = { "bun", "patty:well" }, tip = 3 }, { items = { "lettuce" }, tip = 1 } },
        answers = { { id = "big_tip", goals = { kind = "compare", part = "stage:score", at_least = 3 },
            outcome = { flag = "big_tip", say = "A big tip!" } } } })
end

-- Typing as the preset's own start gives it: a speed as a range of one value.
puzzles.typing4 = function()
    neo.puzzle.typing_test({ id = "typing4", title = "Balloons", letters = "A", every_ms = 400, first_ms = 200, jitter_ms = 0,
        drift_speed = { 40, 40 }, target = 3, lives = 1, keyboard = "physical" })
end

local places = {}
local names = { "whack", "whack2", "watch", "watch2", "spar", "spar2", "typing", "typing2", "catch", "catch2", "throw",
    "throw2", "orders", "orders2", "whack3", "typing3", "catch3", "throw3", "orders3", "typing4" }
for i, name in ipairs(names) do
    local col, row = (i - 1) % 7, math.floor((i - 1) / 7)
    places[#places + 1] = { id = name, label = name, rect = { 20 + col * 110, 120 + row * 120, 100, 100 }, shape = "panel",
        on_click = puzzles[name] }
end

neo.scene("room", { description = "A test room: one panel for each dexterity puzzle.", color = "night", places = places })
