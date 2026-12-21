-- Part of the Krolmeister Project (2019-2026).
-- A test of the puzzle kit's services: a safe with a second chance (hints and Skip carried over), a game played
-- again for a score and a reward in brass tokens, the arcade menu that lists it, and a board that differs by level.

-- A safe that can be lost: Count changes the game, Lose loses it, Wrong is a wrong try, Open solves it.
neo.puzzle.define("make", { id = "safe", title = "A safe", skip_after = 2,
    hints = { "First step.", "Second step." },
    services = { second_chance = { chances = 2 } },
    spots = {
        { id = "count", x = 40, y = 120, w = 100, h = 60, color = "blue", label = "Count",
          act = function() neo.var.count = (neo.var.count or 0) + 1 end },
        { id = "lose", x = 160, y = 120, w = 100, h = 60, color = "red", label = "Lose", act = function(p) p.lose() end },
        { id = "wrong", x = 280, y = 120, w = 100, h = 60, color = "orange", label = "Wrong", act = function(p) p.wrong() end },
        { id = "open", x = 400, y = 120, w = 100, h = 60, color = "green", label = "Open", act = function(p) p.solve() end },
    },
    on_solve = function() neo.flag.safe_open = true end })

-- A game played for a score: each Hit adds a point; Done ends it. Two tokens a point.
neo.puzzle.define("make", { id = "whack", title = "Whack", repeatable = { score = "var:hits", say = true },
    reward = { per_score = 2 },
    enter = function() neo.var.hits = 0 end,
    spots = {
        { id = "hit", x = 100, y = 150, w = 100, h = 80, color = "yellow", label = "Hit",
          act = function() neo.var.hits = (neo.var.hits or 0) + 1 end },
        { id = "done", x = 300, y = 150, w = 100, h = 60, color = "green", label = "Done", act = function(p) p.solve() end },
    },
    on_solve = function() neo.var.whack_wins = (neo.var.whack_wins or 0) + 1 end })

-- A second game, timed (lowest best), never finished in the tests.
neo.puzzle.define("make", { id = "race", title = "Race", repeatable = { score = "time", format = "time" },
    spots = { { id = "done", x = 300, y = 150, w = 100, h = 60, color = "green", label = "Done", act = function(p) p.solve() end } } })

-- The arcade menu, moved down on the hard level, where it also shows games not yet finished.
neo.puzzle.define("arcade_menu", { id = "arcade", title = "Arcade", entries = { "whack", "race" },
    layout = { ["arcade:whack"] = { color = "gold" } },
    levels = { hard = { y = 160, unfinished = "show" } } })

-- A board by level: two buttons on easy (and a second chance), three on hard (none).
neo.puzzle.define("make", { id = "board", title = "A board by level",
    levels = {
        easy = { services = { second_chance = { ask = false } },
            spots = {
                { id = "a", x = 100, y = 150, w = 80, h = 60, color = "blue", label = "A", act = function(p) p.lose() end },
                { id = "b", x = 300, y = 150, w = 80, h = 60, color = "green", label = "B", act = function(p) p.solve() end },
            } },
        hard = { spots = {
                { id = "a", x = 60, y = 150, w = 80, h = 60, color = "blue", label = "A", act = function(p) p.lose() end },
                { id = "b", x = 200, y = 150, w = 80, h = 60, color = "blue", label = "B" },
                { id = "c", x = 340, y = 150, w = 80, h = 60, color = "green", label = "C", act = function(p) p.solve() end },
            } },
    } })

-- A chest with rules: Gold three times opens it; Silver twice is an extra answer (a flag and 5 tokens); Boom loses
-- it, with a second chance given inside `lose`; giving up sets a flag and leaves.
neo.puzzle.define("make", { id = "chest", title = "A chest",
    goals = { { kind = "var", var = "gold", equals = 3 } },
    answers = { { id = "secret", goals = { { kind = "var", var = "silver", equals = 2 } },
        outcome = { flag = "found_secret", add = { tokens = 5 } } } },
    lose = { when = { { kind = "var", var = "boom", equals = true } }, second_chance = true,
        outcome = { flag = "chest_lost", leave = true } },
    spots = {
        { id = "gold", x = 40, y = 150, w = 100, h = 60, color = "gold", label = "Gold",
          act = function() neo.var.gold = (neo.var.gold or 0) + 1 end },
        { id = "silver", x = 180, y = 150, w = 100, h = 60, color = "silver", label = "Silver",
          act = function() neo.var.silver = (neo.var.silver or 0) + 1 end },
        { id = "boom", x = 320, y = 150, w = 100, h = 60, color = "red", label = "Boom", act = function() neo.var.boom = true end },
    } })

-- Scores are kept with the player's options, across games: each test starts with none.
neo.on_start(function() neo.puzzle.clear_scores() end)

neo.scene("room", {
    description = "A test room: a panel for each service.",
    color = "night",
    places = {
        { id = "safe", label = "Safe", rect = { 30, 150, 100, 100 }, shape = "safe", on_click = function() neo.puzzle.open("safe") end },
        { id = "whack", label = "Whack", rect = { 150, 150, 100, 100 }, shape = "panel", on_click = function() neo.puzzle.open("whack") end },
        { id = "arcade", label = "Arcade", rect = { 270, 150, 100, 100 }, shape = "panel", on_click = function() neo.puzzle.open("arcade") end },
        { id = "board", label = "Board", rect = { 390, 150, 100, 100 }, shape = "panel", on_click = function() neo.puzzle.open("board") end },
        { id = "chest", label = "Chest", rect = { 510, 150, 100, 100 }, shape = "panel", on_click = function() neo.puzzle.open("chest") end },
    },
})
