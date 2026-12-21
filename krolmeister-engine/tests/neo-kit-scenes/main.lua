-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's puzzles across scenes (45_kit_scenegraph.lua): a hedge maze of the game's own scenes, a maze
-- built as a grid of scenes, dig spots on a beach of two scenes, and a yard with a patrol and a place to hide.

neo.item("shovel", { name = "Shovel" })
neo.item("coin", { name = "Old coin" })

neo.scene("gate", {
    description = "A gate with four ways: the hedge maze, the cave, the beach and the yard.",
    places = {
        { id = "hedge", label = "Hedge maze", rect = { 40, 120, 160, 200 }, go = "m1" },
        { id = "cave", label = "Cave", rect = { 220, 120, 160, 200 }, go = "cave:1:1" },
        { id = "beach", label = "Beach", rect = { 400, 120, 160, 200 }, go = "beach_a" },
        { id = "yard", label = "Yard", rect = { 580, 120, 160, 200 }, go = "yard1" },
        { id = "shovel", label = "Shovel", rect = { 340, 360, 120, 60 }, take = "shovel" },
    },
})

-- ── the hedge maze: the maker's scenes, the ways added by the puzzle ───────
neo.scene("m1", { description = "The hedge maze's entrance: a path left, a path right.", color = "moss",
    places = { { id = "out", label = "Out", rect = { 340, 420, 120, 50 }, go = "gate" } } })
neo.scene("m2", { description = "A fork in the hedges: straight on, or a turn to the left.", color = "moss",
    places = { { id = "out", label = "Out", rect = { 340, 420, 120, 50 }, go = "gate" } } })
neo.scene("m3", { description = "An arch in the hedge.", color = "moss" })
neo.scene("garden", { description = "The garden in the middle of the maze.", color = "sage" })

neo.scene_puzzle("hedge", {
    scenes = { "m1", "m2", "m3", "garden" },
    start = "m1",
    ways = {
        { id = "m1_left", from = "m1", to = "m2", label = "Left path", rect = { 60, 140, 160, 200 } },
        { id = "m1_right", from = "m1", label = "Right path", rect = { 580, 140, 160, 200 },
          outcome = { start = true, add = { hedge_wrong = 1 } }, text = "A dead end. You find your way back to the entrance." },
        { id = "m2_on", from = "m2", to = "m3", label = "Straight on", rect = { 320, 120, 160, 200 } },
        { id = "m2_left", from = "m2", to = "m1", label = "Left turn", rect = { 60, 140, 160, 200 },
          outcome = { start = true, add = { hedge_wrong = 1 } }, text = "The path bends round, back to the entrance." },
        { id = "m3_arch", from = "m3", to = "garden", label = "Through the arch", rect = { 320, 120, 160, 200 } },
    },
    goals = { kind = "at_scene", scene = "garden" },
    answers = { { id = "explorer", goals = { kind = "visited", scenes = { "m1", "m2", "m3" } }, outcome = { flag = "hedge_explored" } } },
    lose = { tries = 3 },
    solved_text = "You're in the garden.",
})

-- ── the cave: a grid of scenes built by the puzzle ─────────────────────────
-- 1:1 1:2
-- 2:1 2:2   (a wall between 2:1 and 2:2; 2:1 leads out)
neo.scene_puzzle("cave", {
    rows = 2, cols = 2, walls = { "2:1:e" },
    start = "1:1", facing = "E",
    exit = { "2:2" },
    outs = { "2:1" },
    on_out = "start",
    out_text = "The tunnel turns and brings you back to the cave mouth.",
    signs = { ["1:1:E"] = "This way" },
    levels = { hard = { exit = { "2:1" }, outs = {} } },
})

-- ── the beach: dig spots in two scenes, sand thrown from one onto the other ─
neo.scene("beach_a", { description = "Dunes, and a soft patch of sand.", color = "sand",
    places = { { id = "on", label = "Along the beach", rect = { 600, 400, 160, 60 }, go = "beach_b" } } })
neo.scene("beach_b", { description = "A rock half sunk in the sand.", color = "sand",
    places = { { id = "back", label = "Back along the beach", rect = { 40, 400, 200, 60 }, go = "beach_a" } } })

neo.scene_puzzle("beach", {
    scenes = { "beach_a", "beach_b" },
    spots = {
        { id = "dune", scene = "beach_a", kind = "dig", depth = 2, find = "coin", needs = "shovel", rect = { 300, 200, 200, 120 },
          label = "Soft sand", needs_text = "You'd need something to dig with.", outcome = { add = { dunes_dug = 1 } },
          looks = { by_out = { [true] = { label = "A hole" } } } },
        { id = "rock", scene = "beach_b", kind = "dig", needs = "shovel", rect = { 300, 200, 200, 120 }, label = "By the rock",
          pile = { to = "dune", n = 1 } },
    },
    goals = { kind = "values", parts = { dune = true }, name = "found" },
    solved_text = "An old coin!",
})

-- ── the yard: a guard walks between two scenes; a crate to hide behind ─────
neo.scene("yard1", { description = "The yard's gate.", color = "stone" })
neo.scene("yard2", { description = "The middle of the yard, crates stacked by the wall.", color = "stone" })
neo.scene("yard3", { description = "The back door.", color = "stone" })

neo.scene_puzzle("yard", {
    scenes = { "yard1", "yard2", "yard3" },
    start = "yard1",
    ways = {
        { id = "y1_on", from = "yard1", to = "yard2", label = "Into the yard", rect = { 600, 140, 160, 200 } },
        { id = "y2_on", from = "yard2", to = "yard3", label = "To the back door", rect = { 600, 140, 160, 200 } },
    },
    spots = { { id = "crate", scene = "yard2", kind = "hide", label = "Behind the crates", rect = { 60, 200, 200, 160 } } },
    patrols = { { id = "guard", route = { "yard3", "yard2" }, step_ms = 2000, loop = "loop", label = "Guard",
                  seen_text = "The guard spots you!", on_seen = { start = true, add = { yard_caught = 1 } } } },
    goals = { kind = "at_scene", scene = "yard3" },
    levels = { hard = { patrols = { { id = "guard", route = { "yard3", "yard2" }, step_ms = 800, loop = "loop", label = "Guard",
                  seen_text = "The guard spots you!", on_seen = { start = true, add = { yard_caught = 1 } } } } } },
})
