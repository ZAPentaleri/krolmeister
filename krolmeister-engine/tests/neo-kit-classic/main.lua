-- Part of the Krolmeister Project (2019-2026).
-- A test of the stock presets code, order, match and sequence over the base kind `make`: each panel opens one.
-- Dials with a second answer judged on their values and one dial given on the hard level; a keypad without Enter,
-- lost after two wrong codes, with a key moved that stays down; pieces in order, swapped, and slid with a Try and a
-- slot moved; pairs joined, a wrong pair clearing them; a sequence not shown that begins again after a wrong press;
-- a shown sequence with a look of its own for a lit button.

local list = {}
local function panel(id, label, x, y, open)
    list[#list + 1] = { id = id, label = label, rect = { x, y, 110, 90 }, shape = "panel", on_click = open }
end

panel("dials", "Dials", 40, 100, function()
    neo.puzzle.code({ id = "dials", title = "Two dials", answer = "42", wrong_text = "Not yet.",
        levels = { hard = { given = 1 } },
        answers = { { id = "sevens", goals = { kind = "values", parts = { ["dial:1"] = "7", ["dial:2"] = "7" } },
            outcome = { flag = "sevens", say = "Two sevens." } } } })
end)

panel("keypad", "Keypad", 170, 100, function()
    neo.puzzle.code({ id = "keypad", title = "Keypad", input = "keys", keys = { "1", "2", "3", "4" }, columns = 4,
        answer = "314", enter = false,
        layout = { ["key:2"] = { x = 900, y = 500, press = "sticky", looks = { pressed = { color = "gold" } } } },
        lose = { tries = 2, outcome = { leave = true } }, reset = { "parts", "values", "hand" } })
end)

panel("order", "Order", 300, 100, function()
    neo.puzzle.order({ id = "order", title = "In order", pieces = { "A", "B", "C" }, start = { 3, 1, 2 },
        answer = { "A", "B", "C" } })
end)

panel("slide", "Slide", 430, 100, function()
    neo.puzzle.order({ id = "slide", title = "Slide them", pieces = { "A", "B", "C" }, start = { 2, 3, 1 },
        answer = { "A", "B", "C" }, move = "slide", check = "try", wrong_text = "Out of order.",
        layout = { ["slot:3"] = { x = 100, y = 500 } } })
end)

panel("match", "Match", 560, 100, function()
    neo.puzzle.match({ id = "match", title = "Pairs", left = { "cat", "dog", "cow" }, right = { "moo", "meow", "bark" },
        pairs = { cat = "meow", dog = "bark", cow = "moo" }, on_wrong = "clear", wrong_text = "They don't go together." })
end)

panel("steps", "Steps", 690, 100, function()
    neo.puzzle.sequence({ id = "steps", title = "Steps", buttons = { "red", "blue" }, steps = { "red", "blue" },
        show = false, wrong_text = "Begin again." })
end)

panel("shown", "Shown", 820, 100, function()
    neo.puzzle.sequence({ id = "shown", title = "Watch", buttons = { "red", "green", "blue" },
        steps = { "green", "blue" }, show_ms = 500,
        layout = { ["button:green"] = { looks = { lit = { color = "white" } } } } })
end)

neo.scene("room", {
    description = "A test room: each panel opens a stock puzzle.",
    color = "night",
    places = list,
})
