-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's runners: a demonstration shown before play (and again on a part or a wrong try), clocks,
-- a schedule, a spawner (targets clicked as they come) and movers (a walk by the shortest way round a wall on a
-- grid, a patrol, a bounce, a chase and a recorded path), hourglasses turned over as they run, and a music box
-- played back as its pins are set. Every puzzle is a base puzzle (`make`) built from data.

local function pad(id, x, color)
    return { id = "pad:" .. id, x = x, y = 180, w = 100, h = 100, color = color, takes = { "press" } }
end

neo.scene("room", {
    description = "A test room: one panel for each runner.",
    color = "night",
    places = {
        { id = "show", label = "Show", rect = { 20, 120, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "show", title = "Watch, then repeat",
                  parts = { pad("red", 140, "red"), pad("green", 270, "green"), pad("blue", 400, "blue"),
                      { id = "again", x = 560, y = 380, w = 100, h = 40, color = "stone", label = "Again", takes = { "press" } } },
                  runners = { { kind = "show", id = "demo", steps = { "pad:green", "pad:red", "pad:blue" }, step_ms = 400,
                      start_on = { { event = "press", part = "again" }, { event = "wrong" } } } },
                  goals = { { kind = "sequence", list = { "pad:green", "pad:red", "pad:blue" }, among = "pad:*" } } })
          end },
        -- (The same show moved: pads laid out elsewhere, shown pressed instead of lit, more slowly, twice over.)
        { id = "show2", label = "Show 2", rect = { 120, 120, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "show2", title = "Watch twice",
                  parts = { pad("red", 140, "red"), pad("green", 270, "green") },
                  layout = { ["pad:red"] = { x = 400, y = 300 }, ["pad:green"] = { looks = { pressed = { color = "white" } } } },
                  runners = { { kind = "show", id = "demo", steps = { "pad:red", { part = "pad:green", wait_ms = 900 } },
                      step_ms = 600, look = "pressed", times = 2 } },
                  goals = { { kind = "sequence", list = { "pad:red", "pad:green" }, among = "pad:*" } } })
          end },
        { id = "clock", label = "Clock", rect = { 220, 120, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "clock", title = "Beat the clock",
                  layout = { ["clock:timer"] = { x = 300, y = 400, color = "yellow" } },
                  runners = { { kind = "clock", id = "timer", ms = 2000, display = "number" },
                      { kind = "clock", id = "up", dir = "up", ms = 0, display = "bar" } } })
          end },
        { id = "schedule", label = "Schedule", rect = { 320, 120, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "schedule", title = "The hourglass",
                  parts = { { id = "glass", x = 100, y = 200, w = 80, h = 120, color = "stone", value = 0, show = "value" },
                      { id = "bell", x = 300, y = 200, w = 80, h = 80, color = "stone" } },
                  runners = { { kind = "schedule", id = "sand",
                      events = { { at_ms = 500, every_ms = 500, times = 4, part = "glass", add = { value = 1 } },
                          { at_ms = 1000, light = "bell", for_ms = false },
                          { at_ms = 2200, unlight = "bell", var = { rung = 1 } } },
                      ["then"] = { { solve = true } } } } })
          end },
        { id = "whack", label = "Whack", rect = { 420, 120, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "whack", title = "Catch them all",
                  parts = { { id = "score", x = 20, y = 60, w = 120, h = 40, color = "stone", value = 0, show = "value" },
                      { id = "spot", x = 480, y = 180, w = 120, h = 120, color = "stone" } },
                  runners = { { kind = "spawner", id = "mole", places = { { 100, 200 }, { 300, 200 }, "spot" }, order = "cycle",
                      every_ms = 600, first_ms = 200, life_ms = 1500, total = 3, part = { w = 80, h = 80, color = "brown", kind = "mole" },
                      on_click_steps = { { part = "score", add = { value = 1 } } }, on_expire = { { lose = true } },
                      ["then"] = { { solve = true } } } } })
          end },
        -- (The whack moved: other places, a look for its targets by family, faster.)
        { id = "whack2", label = "Whack 2", rect = { 520, 120, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "whack2", title = "Catch them all, quickly",
                  layout = { ["mole:*"] = { color = "green", looks = { hover = { color = "yellow" } } } },
                  runners = { { kind = "spawner", id = "mole", places = { { 500, 300 }, { 60, 300 } }, order = "cycle",
                      every_ms = 300, first_ms = 100, life_ms = 700, total = 2, part = { w = 60, h = 60, kind = "mole" },
                      on_expire = { { lose = true } }, ["then"] = { { solve = true } } } } })
          end },
        { id = "walk", label = "Walk", rect = { 20, 260, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "walk", title = "The long way round",
                  structures = { { kind = "grid", rows = 3, cols = 4, x = 100, y = 120, cell_size = 70,
                      walls = { "1:1:e", "2:1:e" } } },
                  parts = { { id = "guard", x = 0, y = 0, w = 40, h = 40, color = "red", pos = "cell:1:1" } },
                  runners = { { kind = "mover", id = "guard", parts = "guard", space = "steps", rule = "shortest", to = "cell:1:4",
                      step_ms = 600, on_arrive = { { solve = true } } } } })
          end },
        { id = "patrol", label = "Patrol", rect = { 120, 260, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "patrol", title = "The patrol",
                  structures = { { kind = "grid", rows = 2, cols = 4, x = 100, y = 120, cell_size = 70 } },
                  parts = { { id = "guard", x = 0, y = 0, w = 40, h = 40, color = "red", pos = "cell:1:1" },
                      { id = "ball", x = 100, y = 400, w = 20, h = 20, color = "white" },
                      { id = "ghost", x = 0, y = 0, w = 20, h = 20, color = "blue" } },
                  layout = { ball = { x = 200 } },
                  runners = { { kind = "mover", id = "round", parts = "guard", space = "steps", rule = "route",
                      route = { "cell:1:1", "cell:1:4", "cell:2:4" }, loop = "pingpong", step_ms = 500 },
                      { kind = "mover", id = "bounce", parts = "ball", rule = "straight", heading = { 1, 0 }, speed = 600,
                          at_wall = "bounce", bounds = { 100, 0, 400, 520 } },
                      { kind = "mover", id = "path", parts = "ghost", rule = "script", from_point = { 0, 0 },
                          path = { { 100, 0, 500 }, { 100, 100, 1000 } } } } })
          end },
        { id = "chase", label = "Chase", rect = { 220, 260, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "chase", title = "Run",
                  structures = { { kind = "grid", rows = 1, cols = 6, x = 60, y = 200, cell_size = 70 } },
                  parts = { { id = "hound", x = 0, y = 0, w = 40, h = 40, color = "red", pos = "cell:1:1" },
                      { id = "hare", x = 0, y = 0, w = 30, h = 30, color = "white", pos = "cell:1:3" } },
                  runners = { { kind = "mover", id = "hound", parts = "hound", space = "steps", rule = "chase", target = "hare",
                      step_ms = 400, on_catch = { { lose = true } } },
                      { kind = "mover", id = "hare", parts = "hare", space = "steps", rule = "flee", target = "hound", step_ms = 100 } } })
          end },
        -- (Hourglasses: a glass turned over as it runs, its sand run so far becoming its sand left.)
        { id = "glass", label = "Glass", rect = { 320, 260, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "glass", title = "Four seconds", check = "on:press:ring",
                  parts = { { id = "flip:a", x = 100, y = 300, w = 90, h = 40, color = "brass", label = "Turn", takes = { "press" } },
                      { id = "ring", x = 220, y = 300, w = 90, h = 40, color = "red", label = "Ring", takes = { "press" } } },
                  runners = { { kind = "clock", id = "a", ms = 3000, display = "number", on_end = "none",
                          flip_on = { event = "press", part = "flip:a" } },
                      { kind = "clock", id = "total", dir = "up", ms = 0, display = "none" } },
                  goals = { kind = "values", parts = { ["clock:total"] = 4 } } })
          end },
        { id = "glass2", label = "Glass 2", rect = { 420, 260, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "glass2", title = "Turned by a schedule",
                  runners = { { kind = "clock", id = "a", ms = 3000, dir = "up", display = "number", on_end = "solve" },
                      { kind = "schedule", id = "hand", events = { { at_ms = 1000, flip = "a" } } } } })
          end },
        -- (A music box: pins set on a drum, played back column by column as they are set.)
        { id = "drum", label = "Drum", rect = { 520, 260, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "drum", title = "Music box", check = "on:finished",
                  structures = { { kind = "grid", rows = 3, cols = 4, cell_size = 50, gap = 6, x = 100, y = 100 } },
                  layout = { ["cell:*"] = { value = 0, allowed = { 0, 1 }, looks = { by_value = { [1] = { color = "yellow" } } } } },
                  takes = { { take = "cycle", parts = "cell:*" } },
                  parts = { { id = "knob", x = 400, y = 300, w = 80, h = 40, color = "brass", label = "Play", takes = { "press" } } },
                  runners = { { kind = "show", id = "tune", start = "event", start_on = { event = "press", part = "knob" },
                      step_ms = 500, lit_ms = 450, play = { parts = "cell:*", by = "col", when = { part = "self", value = 1 },
                          sounds = { "high", "mid", "low" } } } },
                  goals = { kind = "values", parts = { ["cell:3:1"] = 1, ["cell:2:2"] = 1, ["cell:1:4"] = 1 } } })
          end },
        { id = "drum2", label = "Drum 2", rect = { 620, 260, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "drum2", title = "Bells by row",
                  structures = { { kind = "grid", rows = 2, cols = 3, cell_size = 50, gap = 6, x = 100, y = 100 } },
                  layout = { ["cell:*"] = { press = "sticky", values = { sound = "bell" } } },
                  takes = { { take = "press", parts = "cell:*" } },
                  parts = { { id = "knob", x = 400, y = 300, w = 80, h = 40, color = "brass", label = "Play", takes = { "press" } } },
                  runners = { { kind = "show", id = "tune", start = "event", start_on = { event = "press", part = "knob" },
                      step_ms = 500, lit_ms = 450, look = "lit", play = { parts = "cell:*", by = "row", when = { part = "self", state = "pressed" } },
                      ["then"] = { { flag = "rang" } } } } })
          end },
        -- (A lottery: five numbers, picks toggled; a draw runner draws three of them by chance against a countdown;
        -- each drawn that is also picked scores, two scored win; the draw over short of it, lost.)
        { id = "lottery", label = "Lottery", rect = { 20, 400, 90, 90 }, shape = "panel",
          on_click = function()
              local picks = {}
              for i = 1, 5 do
                  picks[i] = { id = "ball:" .. i, x = 100 + (i - 1) * 80, y = 120, w = 60, h = 60, label = tostring(i), value = false,
                      values = { hit = 0 }, looks = { by_value = { [true] = { color = "yellow" } } },
                      takes = { { take = "toggle", latch = true } } }
              end
              picks[6] = { id = "score", x = 100, y = 220, w = 80, h = 40, color = "stone", value = 0, show = "value" }
              picks[7] = { id = "last", x = 200, y = 220, w = 80, h = 40, color = "stone", value = "", show = "value" }
              picks[8] = { id = "start", x = 300, y = 220, w = 80, h = 40, color = "brass", label = "Draw", takes = { "press" } }
              neo.puzzle.make({ id = "lottery", title = "Lottery", parts = picks,
                  runners = { { kind = "draw", id = "draw", from = "ball:*", start = "event",
                      start_on = { event = "press", part = "start" }, every_ms = 400, count = 3, mark = "hit", show = "last",
                      ["then"] = { { lose = true } } } },
                  effects = { { kind = "formula", op = "count", of = "ball:* & value:value=true & !value:hit=0", to = "score" } },
                  goals = { { kind = "compare", part = "score", at_least = 2 } } })
          end },
    },
})
