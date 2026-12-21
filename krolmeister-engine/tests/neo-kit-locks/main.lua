-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's lock presets: keypads (typed, masked and tried at the length, keys pressed together, stages
-- with a second answer, a computed answer, a found list, losing after wrong tries), dials (arrows, a second answer,
-- a start by chance, linked dials in rounds, any angle, a pick per column, concentric rings), safe dials, clocks
-- (buttons, clocks moved together that set the game clock, a dragged hand) and lever locks (a fixed order, a new
-- order, a time limit).

local function said_clock() neo.var.clock_now = neo.clock.time() end

local places = {
    { "keypad", function()
        neo.puzzle.keypad({ id = "keypad", title = "Keypad", answer = "1234", lose_tries = 3,
            lose_outcome = { leave = true, flag = "alarm" } })
    end },
    { "keypad_moved", function()
        neo.puzzle.keypad({ id = "keypad_moved", title = "Moved keypad", keys = { "A", "B", "C", { symbol = "D", label = "Dee", color = "red" } },
            columns = 2, answer = "DAB", enter_key = false, mask = "*",
            layout = { ["key:1"] = { x = 60, y = 300 }, ["key:*"] = { looks = { hover = { color = "green" } } } } })
    end },
    { "keypad_toggle", function()
        neo.puzzle.keypad({ id = "keypad_toggle", title = "Pressed together", keys = "12345", toggle = true, answer = "315", clear_key = false })
    end },
    { "keypad_stages", function()
        neo.puzzle.keypad({ id = "keypad_stages", title = "Stages", stages = { "12", "34" },
            answers = { { id = "nines", answer = "99", outcome = { flag = "nines", say = "Nines." } } } })
    end },
    { "keypad_var", function()
        neo.var.a, neo.var.b = 40, 2
        neo.puzzle.keypad({ id = "keypad_var", title = "Computed", answer = { op = "sum", of = { "var:a", "var:b" }, pad = 3 },
            length = 3 })
    end },
    { "keypad_found", function()
        neo.puzzle.keypad({ id = "keypad_found", title = "Found list", found = { "11", "22" } })
    end },
    { "dials", function()
        neo.puzzle.dials({ id = "dials", title = "Dials", answer = "372",
            answers = { { id = "nines", answer = "999", outcome = { flag = "nines", say = "Nines." } } } })
    end },
    { "dials_linked", function()
        neo.puzzle.dials({ id = "dials_linked", title = "Linked rounds", faces = "ABCD", count = 2,
            links = { { from = 1, to = 2, by = -1 } }, rounds = { "BD", "CC" } })
    end },
    { "dials_free", function()
        neo.puzzle.dials({ id = "dials_free", title = "Any angle", turn = "free", count = 1, x = 300, y = 100, answer = { 90 },
            tolerance = 10, check = "auto" })
    end },
    { "dials_column", function()
        neo.puzzle.dials({ id = "dials_column", title = "A pick per column", turn = "column", count = 2, x = 200, y = 120,
            faces = { { symbol = "r", label = "Red", color = "red" }, { symbol = "g", label = "Green", color = "green" },
                { symbol = "b", label = "Blue", color = "blue" } },
            answer = { "g", "b" }, layout = { ["pick:2:3"] = { x = 500, y = 120 } } })
    end },
    { "dials_rings", function()
        neo.puzzle.dials({ id = "dials_rings", title = "Rings", turn = "rings", count = 2, faces = "ABCDEF", answer = "CB",
            check = "auto" })
    end },
    { "dials_random", function()
        neo.puzzle.dials({ id = "dials_random", title = "Dials by chance", faces = "0123", answer = "123", random_start = true })
    end },
    { "dials_random_given", function()
        neo.puzzle.dials({ id = "dials_random_given", title = "Dials by chance, one given", seed = 99, given = 1, turn = "face",
            faces = { { symbol = "a", color = "red" }, { symbol = "b", color = "green" }, { symbol = "c", color = "blue" } },
            answer = { "b", "c", "a" }, random_start = true, check = "auto" })
    end },
    { "safe", function()
        neo.puzzle.safe_dial({ id = "safe", title = "Safe", numbers = 10, x = 100, y = 100, size = 200, answer = "R7 L9 R6" })
    end },
    { "safe_moved", function()
        neo.puzzle.safe_dial({ id = "safe_moved", title = "Safe, moved", numbers = 10, size = 200, answer = "R8", check = "auto",
            layout = { dial = { x = 400, y = 150 } }, levels = { hard = { answer = "R7" } } })
    end },
    { "clock", function()
        neo.puzzle.clock({ id = "clock", title = "Clock", answer = "3:45", minute_step = 15 })
    end },
    { "clock_linked", function()
        neo.puzzle.clock({ id = "clock_linked", title = "Two clocks", clocks = 2, start = { "12:00", "1:00" },
            list = { {}, { digital = true } }, links = { { from = 1, to = 2, by = 1 } }, answer = { "2:00", "3:00" },
            sets_clock = true, on_solve = said_clock })
    end },
    { "clock_drag", function()
        neo.puzzle.clock({ id = "clock_drag", title = "A hand dragged", buttons = false, list = { { x = 500, y = 150 } },
            answer = "12:15", check = "auto" })
    end },
    { "lever", function()
        neo.puzzle.lever_lock({ id = "lever", title = "Levers", order = { 3, 1, 4, 2 } })
    end },
    { "lever_random", function()
        neo.puzzle.lever_lock({ id = "lever_random", title = "Buttons", style = "button", levers = 3, labels = { "Sun", "Moon", "Star" },
            random = "open", on_wrong = "restart", looks = { lit = { color = "gold" } } })
    end },
    { "lever_time", function()
        neo.puzzle.lever_lock({ id = "lever_time", title = "In time", levers = 3, time_ms = 2000,
            lose_outcome = { leave = true, flag = "too_slow" } })
    end },
}

local list = {}
for i, pl in ipairs(places) do
    list[i] = { id = pl[1], label = pl[1], rect = { 20 + ((i - 1) % 4) * 190, 10 + math.floor((i - 1) / 4) * 36, 170, 30 },
        shape = "panel", on_click = pl[2] }
end

neo.scene("room", {
    description = "A test room: each panel opens a lock.",
    color = "night",
    places = list,
})
