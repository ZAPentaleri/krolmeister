-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's arcade stage: a dodge game (a ship stepped by keys out of a lane of falling rocks, coins
-- collected, lives lost to hits; a board by level and rounds), a shot fired by a key at a target, and a herd of
-- three driven into a pen by a dog that follows the pointer. Every puzzle is a base puzzle (`make`) built from data.

-- The dodge stage: rocks fall in the ship's lane, coins in the lane to its right.
local function dodge_stage(o)
    o = o or {}
    return { kind = "arcade", lives = o.lives or 3, invulnerable_ms = 500, speed = o.speed,
        rounds = o.rounds,
        actors = { { id = "ship", x = 300, y = 600, w = 60, h = 40, control = "key", step = 200, axis = "x", player = true,
            color = "white", label = "ship" } },
        spawners = {
            { id = "rock", at = { { 310, -40 } }, every_ms = o.every_ms or 1000, first_ms = 200, speed = o.rock_speed or 400,
              aim = "down", actor = { w = 40, h = 40, shape = "circle", color = "red", kind = "rock" } },
            { id = "coin", at = { { 515, -30 } }, every_ms = 1500, first_ms = 700, speed = 400,
              actor = { w = 30, h = 30, shape = "circle", color = "yellow", kind = "coin" } },
        },
        hits = { { a = "ship", b = "rock:*", lives = -1, remove = "b" },
            { a = "ship", b = "coin:*", score = 1, remove = "b" } } }
end

neo.scene("room", {
    description = "A test room: one panel for each arcade game.",
    color = "night",
    places = {
        { id = "dodge", label = "Dodge", rect = { 20, 120, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "dodge", title = "Dodge the rocks",
                  structures = { dodge_stage() },
                  levels = { hard = { structures = { dodge_stage({ lives = 1, rock_speed = 600, every_ms = 600 }) } } },
                  goals = { { kind = "survive", for_ms = 10000 } } })
          end },
        -- (The same game moved: the ship starts out of the lane by the layout, and the rocks look otherwise.)
        { id = "dodge2", label = "Dodge 2", rect = { 120, 120, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "dodge2", title = "Dodge, moved",
                  structures = { dodge_stage() },
                  layout = { ship = { x = 700, color = "blue" }, ["rock:*"] = { color = "stone" } },
                  goals = { { kind = "survive", for_ms = 3000 } } })
          end },
        -- (Rounds: each lasts 2 seconds; the second is faster, with rocks more often; after it the puzzle is solved.)
        { id = "rounds", label = "Rounds", rect = { 220, 120, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "rounds", title = "Two rounds",
                  structures = { dodge_stage({ rounds = { { time_ms = 2000 },
                      { time_ms = 2000, speed = 1.5, spawners = { rock = { every_ms = 400 } } } } }) } })
          end },
        -- (A shot fired by the space key from the ship hits the target; each shot costs a point.)
        { id = "shoot", label = "Shoot", rect = { 320, 120, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "shoot", title = "One shot",
                  structures = { { kind = "arcade", score = 10, score_var = "shot_score", hud = { "score", "time" },
                      actors = { { id = "ship", x = 600, y = 600, w = 60, h = 40, control = "key", keys = { space = "fire" } },
                          { id = "target", x = 600, y = 100, w = 60, h = 40, color = "red" } },
                      spawners = { { id = "shot", spawn_on = { event = "fire", part = "ship" }, speed = 800, aim = "up",
                          actor = { w = 10, h = 20, color = "yellow" } } },
                      hits = { { a = "shot:*", b = "target", score = 5, remove = "both" } },
                      events = { { event = "spawned", part = "shot:*", score = -1 } } } },
                  goals = { { kind = "cleared", parts = "target" } } })
          end },
        { id = "herd", label = "Herd", rect = { 20, 260, 90, 90 }, shape = "panel",
          on_click = function()
              local sheep = {}
              for i, y in ipairs({ 200, 360, 520 }) do
                  sheep[i] = { id = "sheep:" .. i, x = 400, y = y, w = 40, h = 40, shape = "circle", color = "white",
                      groups = { "sheep" }, control = "rule", rule = "flee", target = "dog", radius = 150, speed = 200 }
              end
              sheep[4] = { id = "dog", x = 60, y = 360, w = 40, h = 40, control = "pointer", color = "brown" }
              neo.puzzle.make({ id = "herd", title = "Into the pen",
                  parts = { { id = "pen", x = 1000, y = 160, w = 260, h = 400, color = { 40, 120, 40 } } },
                  structures = { { kind = "arcade", hud = {}, actors = sheep,
                      hits = { { a = "group:sheep", b = "group:sheep", block = "a" } } } },
                  goals = { { kind = "herded", parts = "group:sheep", into = "pen" } } })
          end },
        -- (The same herd moved: the pen is above, the dog walked by keys in pushes, and two of three are enough.)
        { id = "herd2", label = "Herd 2", rect = { 120, 260, 90, 90 }, shape = "panel",
          on_click = function()
              local sheep = {}
              for i, x in ipairs({ 400, 640, 880 }) do
                  sheep[i] = { id = "sheep:" .. i, x = x, y = 400, w = 40, h = 40, shape = "circle", color = "white",
                      groups = { "sheep" }, control = "rule", rule = "flee", target = "dog", radius = 150, speed = 200 }
              end
              sheep[4] = { id = "dog", x = 640, y = 650, w = 40, h = 40, control = "key", key_mode = "push", speed = 300,
                  key_ms = 400, color = "brown" }
              neo.puzzle.make({ id = "herd2", title = "Up into the pen",
                  parts = { { id = "pen", x = 1000, y = 160, w = 260, h = 400, color = { 40, 120, 40 } } },
                  layout = { pen = { x = 360, y = 0, w = 560, h = 200 } },
                  structures = { { kind = "arcade", hud = {}, actors = sheep } },
                  goals = { { kind = "herded", parts = "group:sheep", into = "pen", count = 2 } } })
          end },
        -- (Walking past a hazard: a guard patrols up and down, moved by a mover runner; the walker, stepped by keys,
        -- must reach the door without meeting it. One life.)
        { id = "past", label = "Past", rect = { 220, 260, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "past", title = "Past the guard",
                  parts = { { id = "door", x = 900, y = 300, w = 80, h = 100, color = "brown" } },
                  structures = { { kind = "arcade", lives = 1, hud = { "lives" },
                      actors = { { id = "walker", x = 200, y = 330, w = 40, h = 40, control = "key", step = 100, axis = "x",
                          color = "white" },
                          { id = "guard", x = 400, y = 100, w = 60, h = 60, control = "runner", color = "red" } },
                      hits = { { a = "walker", b = "guard", lives = -1 } } } },
                  runners = { { kind = "mover", id = "patrol", parts = "guard", rule = "route", speed = 400,
                      route = { { 400, 600 }, { 400, 100 } } } },
                  goals = { { kind = "herded", parts = "walker", into = "door" } } })
          end },
        -- (Keys held: a sled pushed while the right arrow is held, which slows to a stop once let go, and a walker
        -- that steps again every 100 ms while it is held; the walker must reach the flag.)
        { id = "held", label = "Held", rect = { 320, 260, 90, 90 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "held", title = "Keys held",
                  parts = { { id = "flag", x = 400, y = 500, w = 100, h = 100, color = "green" } },
                  structures = { { kind = "arcade", hud = {},
                      actors = { { id = "sled", x = 100, y = 200, w = 40, h = 40, control = "key", key_mode = "push", speed = 300,
                          key_ms = 200, axis = "x", keys = { right = "right" }, color = "white" },
                          { id = "walker", x = 100, y = 520, w = 40, h = 40, control = "key", step = 20, hold_ms = 100,
                          axis = "x", keys = { ["68"] = "right" }, color = "brown" } } } },
                  goals = { { kind = "herded", parts = "walker", into = "flag" } } })
          end },
    },
})
