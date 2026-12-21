-- Part of the Krolmeister Project (2019-2026).
-- A test of the order and sequence presets: the widened `sequence` (a floor of paving stones, a rolling combination,
-- order slots with marks, levers set to states, chords, several orders that each light a lamp, a print laid in
-- order, a step time limit, losing, steps within ranges of time or of a part's value, buttons that need a tool held,
-- stages in turn, goals in place of one order, a playback of the steps as set), `simon` and `rhythm` (pads, and
-- dance steps on a grid).

local LETTERS = { "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L" }

local function floor(id, extra)
    local def = { id = id, title = "The paving stones", prompt = "Step on the stones.",
        floor = { rows = 3, cols = 4, cell_size = 90, x = 200, y = 120, labels = LETTERS },
        steps = { "H", "E", "A", "L" }, show = false, press = "latch", on_wrong_parts = "release",
        wrong_text = "The stones grind back up." }
    for k, v in pairs(extra or {}) do def[k] = v end
    neo.puzzle.sequence(def)
end

local function keys(id, extra)
    local def = { id = id, title = "Keys", buttons = { "1", "2", "3", "4" }, show = false }
    for k, v in pairs(extra or {}) do def[k] = v end
    neo.puzzle.sequence(def)
end

local places = {
    { "floor", function() floor("floor") end },
    -- (Stones beside the last only, from the near row; a stone moved by the layout.)
    { "path", function()
        floor("path", { floor = { rows = 3, cols = 3, cell_size = 90, x = 250, y = 120, start = "row:3" },
            steps = { "3:1", "2:1", "2:2", "1:2" }, adjacent = "4", layout = { ["cell:1:2"] = { x = 600, y = 100 } } })
    end },
    { "floor_lose", function()
        floor("floor_lose", { lose = { errors = 2, outcome = { leave = true, flag = "fell" } } })
    end },
    { "combo", function() keys("combo", { steps = { "1", "2", "3" }, mode = "rolling" }) end },
    { "slots", function()
        keys("slots", { buttons = { { id = "r", label = "R", color = "red" }, { id = "g", label = "G", color = "green" },
            { id = "b", label = "B", color = "blue" } }, steps = { "g", "r", "b" }, slots = true })
    end },
    { "slots_count", function()
        keys("slots_count", { steps = { "2", "1", "4" }, slots = true, partial = "count" })
    end },
    { "levers", function()
        neo.puzzle.sequence({ id = "levers", title = "Levers", show = false,
            controls = { { id = "a", values = { "down", "up" } }, { id = "b", values = { "down", "up" } },
                { id = "dial", take = "cycle", values = { 1, 2, 3 } } },
            steps = { "b=up", "dial=3", "a=up" } })
    end },
    { "chords", function()
        keys("chords", { buttons = { "c", "d", "e", "g" }, chords = true, steps = { { "c", "e" }, "d", { "e", "g", "c" } } })
    end },
    { "answers", function()
        keys("answers", { mode = "rolling", answers = { { id = "low", steps = { "1", "2" }, light = "lamp:1" },
                { id = "high", steps = { "3", "4" }, light = "lamp:2" } },
            parts = { { id = "lamp:1", x = 300, y = 80, w = 40, h = 40, color = "slate", looks = { lit = { color = "yellow" } } },
                { id = "lamp:2", x = 400, y = 80, w = 40, h = 40, color = "slate", looks = { lit = { color = "yellow" } } } } })
    end },
    { "press", function()
        keys("press", { buttons = { { id = "red", print = "red" }, { id = "blue", print = "blue" }, { id = "black", print = "black" } },
            steps = { "red", "blue", "black" }, print = { x = 420, y = 90, w = 200, h = 120 }, score = true })
    end },
    { "hurry", function() keys("hurry", { steps = { "4", "3" }, step_ms = 1000, late_text = "Too slow." }) end },
    { "shown", function() keys("shown", { steps = { "3", "1" }, show = true, show_ms = 400, show_button = true }) end },
    { "ranged", function()
        keys("ranged", { steps = { "1", { step = "2", min_ms = 1000 }, { step = "3", max_ms = 1500 } } })
    end },
    { "ranged_part", function()
        keys("ranged_part", { steps = { { step = "1", part = "gauge", min = 3, max = 4 }, "2" },
            parts = { { id = "gauge", x = 360, y = 80, w = 80, h = 40, value = 1, allowed = { 1, 2, 3, 4, 5 }, show = "value",
                color = "steel", takes = { "cycle" } } } })
    end },
    { "prints", function()
        neo.puzzle.sequence({ id = "prints", title = "Prints", show = false,
            buttons = { { id = "dust", needs = "item:brush" }, { id = "lift", needs = "item:tape" } }, steps = { "dust", "lift" },
            spots = { { id = "hold_brush", x = 20, y = 110, w = 100, h = 40, color = "brass", label = "Brush",
                    act = function() neo.hand("brush") end },
                { id = "hold_tape", x = 20, y = 160, w = 100, h = 40, color = "brass", label = "Tape",
                    act = function() neo.hand("tape") end } } })
    end },
    { "prints_all", function()
        keys("prints_all", { steps = { "1", "2" }, needs = "item:brush", layout = { ["button:1"] = { x = 40, y = 300 } },
            spots = { { id = "hold_brush", x = 20, y = 110, w = 100, h = 40, color = "brass", label = "Brush",
                act = function() neo.hand("brush") end } } })
    end },
    { "stages", function()
        keys("stages", { stages = { { steps = { "1", "2" }, light = "lamp:1" }, { steps = { "3", "1" }, light = "lamp:2" } },
            parts = { { id = "lamp:1", x = 300, y = 80, w = 40, h = 40, color = "slate", looks = { lit = { color = "yellow" } } },
                { id = "lamp:2", x = 400, y = 80, w = 40, h = 40, color = "slate", looks = { lit = { color = "yellow" } } } } })
    end },
    { "stages_shown", function()
        keys("stages_shown", { show = true, show_ms = 300, stage_wrong = "first",
            stages = { { steps = { "1", "2" }, outcome = { flag = "stage_one" } }, { "3", "1" } } })
    end },
    { "rules", function()
        keys("rules", { buttons = { "r", "g", "b", "y" }, slots = true, slot_count = 3,
            goals = { { kind = "values", parts = { ["slot:1"] = "r" } }, { kind = "distinct", groups = { "slot:*" } } } })
    end },
    { "rules_pairs", function()
        keys("rules_pairs", { buttons = { "r", "g" }, slots = true, slot_count = 3, playback = true, playback_ms = 400,
            goals = { kind = "adjacent", rule = "differ", pairs = { { "slot:1", "slot:2" }, { "slot:2", "slot:3" } } } })
    end },
    { "music", function()
        keys("music", { buttons = { { id = "c", note = "note_c" }, { id = "e", note = "note_e" }, { id = "g", note = "note_g" } },
            steps = { "c", "e", "g" }, playback = true })
    end },
    { "simon", function()
        neo.puzzle.simon({ id = "simon", title = "Simon", length = 3, step_ms = 400, between_ms = 300,
            levels = { hard = { length = 4 } }, layout = { ["pad:red"] = { x = 40, y = 120 } } })
    end },
    { "simon_start", function()
        neo.puzzle.simon({ id = "simon_start", title = "Simon", sequence = { "red", "green", "blue" }, length = 3, step_ms = 400,
            between_ms = 300 })
    end },
    { "simon_lose", function()
        neo.puzzle.simon({ id = "simon_lose", title = "Simon", sequence = { "green", "green", "red" }, length = 3, step_ms = 400,
            between_ms = 300, on_wrong = "restart", lose = { tries = 2, outcome = { leave = true, flag = "simon_lost" } } })
    end },
    { "rhythm", function()
        neo.puzzle.rhythm({ id = "rhythm", title = "Rhythm", beats = { "1", "2", "3", "4", "4", "3", "2", "1" },
            beat_ms = 1000, window_ms = 300, count_in_ms = 1000, keys = { a = "1", s = "2", d = "3", f = "4" } })
    end },
    { "dance", function()
        neo.puzzle.rhythm({ id = "dance", title = "Dance", grid = { rows = 3, cols = 3, cell_size = 70, x = 300, y = 90 },
            start = "2:2", beats = { "U", "R", "D", "D", "*", "L" }, beat_ms = 1000, window_ms = 300, count_in_ms = 1000,
            misses = 1, levels = { hard = { misses = 0 } } })
    end },
}

local list = {}
for i, pl in ipairs(places) do
    list[i] = { id = pl[1], label = pl[1], rect = { 20 + ((i - 1) % 5) * 150, 10 + math.floor((i - 1) / 5) * 36, 140, 30 },
        shape = "panel", on_click = pl[2] }
end

neo.item("brush", { name = "Brush", description = "A soft brush." })
neo.item("tape", { name = "Tape", description = "Lifting tape." })
neo.on_start(function()
    neo.give("brush")
    neo.give("tape")
end)

neo.scene("room", {
    description = "A test room: each panel opens an order or sequence puzzle.",
    color = "night",
    places = list,
})
