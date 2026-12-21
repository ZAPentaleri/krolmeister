-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail: a NEO demo mystery. Five days on a coastal mail ship, a compass swapped for a brick, and the
-- truth under a brass plate. The scripts, by subject and by day:
--   scripts/core.lua        the game's helpers: bells, the clock's pace, photos and knowledge, shared scene parts
--   scripts/flow.lua        the shape of each day: morning, port, evening, night
--   scripts/characters.lua  the cast and their voices
--   scripts/items.lua       what Margo carries
--   scripts/ship.lua        the ship's scenes
--   scripts/ports.lua       the five ports
--   scripts/day1.lua ... day5.lua   each day's conversations and scripted moments
--   scripts/night.lua       the night patrol
--   scripts/phone.lua       Edmund's calls, the telegraph, and what begins on entering a scene
--   scripts/casebook.lua    the casebook, documents, and the timeline, knot and painting puzzles
--   scripts/puzzles.lua     the flags, the dealer's cabin, the sorting and the chart
--   scripts/hints.lua       hints in three steps

for _, name in ipairs({ "core", "flow", "characters", "items", "ship", "ports", "day1", "day2", "day3", "day4", "day5",
    "night", "phone", "casebook", "puzzles", "hints" }) do
    neo.include("scripts/" .. name .. ".lua")
end

neo.on_start(function()
    neo.var.act, neo.var.phase = 1, "morning"
    -- (Margo's camera is always in her bag: the casebook in each scene's corner holds its photos.)
    neo.give("item_pencil")
    for _, t in ipairs(NB.TASKS[1]) do neo.tasks.add(t[1], t[2]) end
    neo.timer.start("nb_tick", 500, 500, { play = true })
end)
