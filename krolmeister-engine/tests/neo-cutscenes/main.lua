-- Part of the Krolmeister Project (2019-2026).
-- Cutscenes and schedules, for krolneo: an opening cutscene (fade, title card, a shape on a path, the camera, a
-- caption, a step, a flag, a layer fade and a wait), one played on entering the garden, one only skippable once
-- seen, one defined in Lua that moves a click place and keeps its look, one that turns a panorama's view; the cook and
-- the gardener by the clock, a clock to wait at and a bed to sleep in.

neo.on("intro_step", function() neo.var.intro_step = (neo.var.intro_step or 0) + 1 end)
neo.on_start(function() neo.cutscene.play("intro") end)

neo.scene("hall", {
    title = "The hall",
    description = "A tall hall with a clock and a bed in an alcove. A lamp burns by the door.",
    color = "slate",
    layers = { { id = "lamp", color = "#f2c94c40" } },
    places = {
        { id = "to_kitchen", label = "Kitchen", rect = { 40, 200, 140, 300 }, shape = "door", go = "kitchen" },
        { id = "to_garden", label = "Garden", rect = { 1080, 200, 140, 300 }, shape = "door", go = "garden" },
        { id = "clock", label = "Clock", rect = { 600, 160, 80, 220 }, shape = "clock", wait = true },
        { id = "bed", label = "Bed", rect = { 300, 420, 260, 140 }, shape = "bed", sleep = true },
        { id = "cook_hall", label = "The cook", rect = { 760, 260, 90, 220 }, shape = "person", who = "cook" },
        { id = "door", label = "Cellar door", rect = { 900, 300, 100, 200 }, shape = "door",
          on_click = function() neo.cutscene.play("door_opens") end },
        { id = "to_tower", label = "Tower stairs", rect = { 1000, 560, 160, 120 }, shape = "stairs", go = "tower" },
        { id = "film", label = "Projector", rect = { 200, 120, 80, 60 }, shape = "machine",
          on_click = function() neo.cutscene.play("must_watch") end },
    },
})

neo.scene("kitchen", {
    title = "The kitchen",
    description = "A warm kitchen with a big stove.",
    color = "sand",
    back = "hall",
    places = {
        { id = "cook_stove", label = "The cook", rect = { 500, 240, 100, 240 }, shape = "person", who = "cook",
          talk = "cook_talk" },
    },
})

neo.scene("garden", {
    title = "The garden",
    description = "Beds of herbs, and a shed at the end.",
    color = "moss",
    back = "hall",
    places = {
        { id = "cook_herbs", label = "The cook", rect = { 300, 260, 90, 220 }, shape = "person", who = "cook",
          look = "The cook among the herbs." },
        { id = "gardener_beds", label = "The gardener", rect = { 700, 260, 90, 220 }, shape = "person", who = "gardener",
          look = "The gardener, weeding." },
        { id = "gardener_shed", label = "The gardener", rect = { 1000, 260, 90, 220 }, shape = "person", who = "gardener",
          look = "Snoring, in the shed." },
    },
})

neo.conversation("cook_talk", {
    with = "cook", start = "hello",
    nodes = { hello = { say = { { "cook", "Breakfast is at nine. Lunch is at one." } }, set = { met_cook = true } } },
})

-- A cutscene in Lua: the cellar door slides along a path and stays where it ends; its own step a function.
neo.cutscene("door_opens", {
    tracks = {
        { kind = "place", id = "door", place = "door", keep = true,
          keys = { { at = 0, x = 0, y = 0 }, { at = 1000, x = 120, y = 0, path = { 60, -20 }, ease = "out" } } },
        { kind = "sound", id = "creak", keys = { { at = 0, sound = "creak.wav", volume = 80 } } },
        { kind = "steps", id = "steps", keys = { { at = 900, run = function() neo.flag.door_open = true end } } },
        { kind = "caption", id = "lines", who = "player", keys = { { at = 200, text = "It slides open.", ms = 600, wait = false } } },
    },
    ["then"] = function() neo.var.door_then = "done" end,
})

-- A panorama (a sketch room: no picture) and a cutscene that turns its view: out to sea and nearer, then back a little.
neo.scene("tower", {
    title = "The tower",
    color = "sky",
    panorama = { fov = 75, zoom = { min = 40, max = 75 } },
    back = "hall",
    places = { { id = "spyglass", label = "Spyglass", at = { yaw = 0, pitch = -10, w = 20, h = 20 }, shape = "item",
        on_click = function() neo.cutscene.play("survey") end } },
})
neo.cutscene("survey", {
    tracks = {
        { kind = "view", id = "view", keys = { { at = 0, yaw = 0, pitch = 0, fov = 75 },
            { at = 1000, yaw = 120, pitch = 10, zoom = 1.875, ease = "in_out" }, { at = 1600, yaw = 90, pitch = 2, ease = "out" } } },
    },
})
