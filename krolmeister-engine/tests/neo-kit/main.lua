-- Part of the Krolmeister Project (2019-2026).
-- A test of NEO's puzzle kit, countdown, hints, timers, clock alarms and checkpoints: one sketch scene, a place
-- for each puzzle kind; and a second scene ("more", tests/more.txt) for close-ups, decorations, items that act,
-- the countdown's bar, the pointer in a custom puzzle, the clock's pace, hints started over and neo.keep.

neo.scene("room", {
    description = "A test room: one panel for each kind of puzzle.",
    color = "night",
    places = {
        { id = "order", label = "Order", rect = { 30, 120, 100, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.order({ id = "order", title = "Put them in order", pieces = { "A", "B", "C" }, start = { 3, 1, 2 },
                  answer = { "A", "B", "C" } })
          end },
        { id = "match", label = "Match", rect = { 150, 120, 100, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.match({ id = "match", title = "Pairs", left = { "cat", "dog" }, right = { "bark", "meow" },
                  pairs = { cat = "meow", dog = "bark" } })
          end },
        { id = "sequence", label = "Sequence", rect = { 270, 120, 100, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.sequence({ id = "sequence", title = "Repeat", buttons = { "red", "green", "blue" },
                  steps = { "green", "red", "blue" }, show_ms = 300, time_ms = 5000 })
          end },
        { id = "custom", label = "Custom", rect = { 390, 120, 100, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.custom({ id = "custom", title = "Press the lit square",
                  draw = function(p, d)
                      d.fill(270, 170, 100, 60, "yellow")
                      d.spot("square", 270, 170, 100, 60, function() p.solve() end)
                  end })
          end },
        { id = "doom", label = "Trap", rect = { 510, 120, 100, 120 }, shape = "safe",
          on_click = function() neo.lose("The trap closed.") end },
        { id = "lock", label = "Lock", rect = { 30, 270, 100, 80 }, shape = "keypad",
          on_click = function()
              neo.puzzle.code({ id = "lock", title = "Two figures", answer = "12",
                  hints = { "The order panel has the figures.", "One, then two.", "It opens on 12." } })
          end },
        { id = "camera", label = "Camera", rect = { 150, 270, 100, 80 }, shape = "item",
          on_click = function()
              neo.journal.add("gate", "A photo of the gate.",
                  { photo = "pictures/gate.png", recording = "sounds/gate.wav", alt = "The gate, chained shut." })
          end },
        { id = "guard", label = "Guard", rect = { 270, 250, 80, 110 }, shape = "person", talk = "guard" },
    },
})

neo.hints({
    { id = "more", when = function() return neo.scene_now() == "more" end, steps = { "First step.", "Second step." } },
    { when = function() return not neo.flag["solved.order"] end, text = "Start with the order panel." },
    { text = "Try the others." },
})

neo.conversation("guard", {
    with = "guard", start = "hi",
    nodes = { hi = { say = { "Move along." }, replies = { { "Bye.", done = true } } } },
})

neo.on("play_tick", function() neo.var.play_ticks = (neo.var.play_ticks or 0) + 1 end)
neo.on("tick", function() neo.var.ticks = (neo.var.ticks or 0) + 1 end)
neo.on("ten_pm", function() neo.flag.ten_pm = true end)
neo.on("out_of_time", function() neo.lose("Out of time.") end)

neo.on_start(function()
    neo.countdown.start({ ms = 600000, on_end = "out_of_time" })
    neo.timer.start("tick", 1000, 1000)
    neo.timer.start("play_tick", 1000, 1000, { play = true })
    neo.clock.at("ten_pm", "22:00")
end)

-- ── the second scene (tests/more.txt) ──
neo.item("card", { name = "Card", icon = "card", activate = function() neo.flag.card_read = true end })
neo.item("stone", { name = "Stone", icon = "coin", activate = function() return false end })

neo.scene("more", {
    description = "More of NEO: close-ups, decorations, items that act, the pointer, the clock's pace.",
    color = function() return neo.flag.dusk and "plum" or "sand" end,
    places = {
        { id = "plant", decor = true, shape = "plant", rect = { 20, 120, 60, 100 } },
        { id = "box", label = "Box", rect = { 100, 120, 100, 100 }, shape = "box", zoom = "inside" },
        { id = "dusk", label = "Dusk", rect = { 220, 120, 100, 100 }, shape = "lamp", on_click = function() neo.flag.dusk = true end },
        { id = "things", label = "Things", rect = { 340, 120, 100, 100 }, shape = "shelf",
          on_click = function() neo.give("card") neo.give("stone") end },
        { id = "draw", label = "Draw", rect = { 460, 120, 100, 100 }, shape = "panel",
          on_click = function()
              neo.puzzle.custom({ id = "draw", title = "A long title for a puzzle drawn under a countdown", tick_during_captions = true,
                  enter = function(p) neo.say("narrator", "Ticking on.") end,
                  tick = function(p, ms)
                      neo.var.ticked = (neo.var.ticked or 0) + ms
                      if p.pointer.released and p.pointer.inside then neo.var.px, neo.var.py = p.pointer.x, p.pointer.y end
                  end,
                  draw = function(p, d) d.poly({ 600, 200, 700, 400, 500, 400 }, "teal") end })
          end },
        { id = "fast", label = "Fast", rect = { 580, 120, 100, 100 }, shape = "clock",
          on_click = function() neo.clock.rate(60) end },
        { id = "still", label = "Still", rect = { 700, 120, 100, 100 }, shape = "clock",
          on_click = function()
              neo.clock.rate(0)
              neo.var.rate = neo.clock.rate()
              neo.var.minute = select(2, neo.clock.now())
          end },
        { id = "reset", label = "Reset", rect = { 820, 120, 100, 100 }, shape = "panel",
          on_click = function() neo.hints_reset("more") neo.var.steps = neo.hints_used("more") end },
        { id = "bar", label = "Bar", rect = { 940, 120, 100, 100 }, shape = "panel",
          on_click = function() neo.countdown.start({ ms = 60000, show = "bar", on_end = "out_of_time" }) end },
        { id = "try", label = "Try", rect = { 1060, 120, 100, 100 }, shape = "safe",
          on_click = function()
              neo.keep.tries = (neo.keep.tries or 0) + 1
              neo.var.tries = neo.keep.tries
              neo.lose("Tried.")
          end },
        { id = "save_point", label = "Checkpoint", rect = { 20, 260, 100, 100 }, shape = "panel",
          on_click = function() neo.checkpoint("more") end },
        { id = "count", label = "Count", rect = { 140, 260, 100, 100 }, shape = "panel",
          on_click = function() neo.var.tries = neo.keep.tries end },
        { id = "chat", label = "Chat", rect = { 260, 260, 80, 110 }, shape = "person", talk = "chat" },
    },
})
neo.scene("inside", {
    description = "Inside the box: a way out that goes elsewhere.",
    color = "wood",
    places = { { id = "out", label = "Out", rect = { 300, 200, 120, 120 }, shape = "door", on_click = function() neo.go("more") end } },
})
neo.conversation("chat", {
    with = "guard", start = "one",
    nodes = {
        one = { say = { "One." }, go = "two" },
        two = { say = { "Two." }, go = "three" },
        three = { say = { "Three, the last." } },
    },
})

-- ── the third scene (tests/parts.txt): puzzles' parts moved and changed, their states and behaviors, and layers ──
neo.scene("parts", {
    description = "Parts and layers: each panel a puzzle changed by its layout and options; a lamp on a layer.",
    color = "slate",
    layers = {
        { id = "lamp", opacity = 0, places = {
            { id = "lamp", label = "Lamp", rect = { 1060, 300, 100, 100 }, shape = "lamp", on_click = function() neo.flag.lamp = true end },
        } },
        { id = "shifted", offset = { 200, 0 }, places = {
            { id = "moved", label = "Moved", rect = { 20, 420, 100, 80 }, shape = "box", on_click = function() neo.flag.moved = true end },
        } },
        { id = "veil", color = { 0, 0, 0, 120 }, blend = "multiply", clickthrough = true },
    },
    places = {
        { id = "dials", label = "Dials", rect = { 20, 120, 100, 100 }, shape = "safe",
          on_click = function()
              neo.puzzle.code({ id = "dials", answer = "31", symbols = "0123", turn = "face", wrap = false, check = "auto",
                  layout = { ["dial:2"] = { x = 700, y = 300 } } })
          end },
        { id = "slide", label = "Slide", rect = { 140, 120, 100, 100 }, shape = "panel",
          on_click = function()
              neo.puzzle.order({ id = "slide", pieces = { "A", "B", "C", "D" }, start = { 4, 1, 2, 3 }, answer = { "A", "B", "C", "D" },
                  move = "slide", check = "try", layout = { ["slot:4"] = { x = 100, y = 500 }, ["piece:D"] = { color = "red" } } })
          end },
        { id = "pairs", label = "Pairs", rect = { 260, 120, 100, 100 }, shape = "panel",
          on_click = function()
              neo.puzzle.match({ id = "pairs", left = { "cat", "dog", "cow" }, right = { "meow", "bark", "moo" },
                  pairs = { cat = "meow", dog = "bark", cow = "moo" },
                  on_wrong = "clear", layout = { ["right:1"] = { x = 600, y = 500 } } })
          end },
        { id = "flash", label = "Flash", rect = { 380, 120, 100, 100 }, shape = "panel",
          on_click = function()
              neo.puzzle.sequence({ id = "flash", buttons = { "red", "blue" }, steps = { "red", "red", "blue" }, show = false,
                  on_wrong_press = "flash", press = "release_ms", release_ms = 300, on_wrong_parts = "flash",
                  decor = { { x = 10, y = 100, w = 50, h = 50, color = "gold" } },
                  spots = { { id = "bell", x = 1000, y = 100, w = 80, h = 80, color = "brass", label = "Bell",
                              act = function(p) neo.flag.bell = true end } } })
          end },
        { id = "fail", label = "Fail", rect = { 500, 120, 100, 100 }, shape = "panel",
          on_click = function()
              neo.puzzle.sequence({ id = "fail", buttons = { "red", "blue" }, steps = { "blue" }, show = false, on_wrong_press = "fail" })
          end },
        { id = "latch", label = "Latch", rect = { 620, 120, 100, 100 }, shape = "panel",
          on_click = function()
              neo.puzzle.custom({ id = "latch", press = "latch", on_solve_parts = "lock", solved_ms = 300,
                  parts = { { id = "lever", x = 300, y = 300, w = 80, h = 120, color = "steel", label = "Lever",
                              looks = { pressed = { color = "gold" } },
                              act = function(p, part, down) neo.var.lever = (neo.var.lever or 0) + 1 p.solve() end } } })
          end },
        { id = "light", label = "Light", rect = { 740, 120, 100, 100 }, shape = "lamp",
          on_click = function() neo.layer("lamp"):fade(1, 500) neo.layer("shifted"):move(0, 0, 300) end },
    },
})
