-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's physics (the structure kind `physics`): boxes dropped into a tray stack and come to rest; the
-- same judged by a Try button; a sideways world with boxes and a ball of other sizes and looks; a pendulum on a pin;
-- a ball dragged off a shelf into a cup; a bento box whose foods are tumbled by physics into a tray first.

-- Three boxes dropped one above another into a tray with walls on three sides.
local function tray(extra)
    local t = { kind = "physics", walls = { "left", "right", "bottom" }, bounds = { 240, 100, 800, 500 },
        bodies = {
            { id = "box:1", x = 640, y = 400, w = 120, h = 60, color = "red", label = "1" },
            { id = "box:2", x = 640, y = 300, w = 120, h = 60, color = "green", label = "2" },
            { id = "box:3", x = 640, y = 200, w = 120, h = 60, color = "blue", label = "3" },
        } }
    for k, v in pairs(extra or {}) do t[k] = v end
    return t
end

neo.scene("room", {
    description = "A test room: six panels open physics puzzles.",
    color = "night",
    places = {
        { id = "stack", label = "Stack", rect = { 40, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "stack", title = "Three boxes come to rest",
                  structures = { tray() },
                  goals = { { kind = "still", for_ms = 2000 } } })
          end },
        { id = "stack_try", label = "Stack (Try)", rect = { 280, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "stack_try", title = "Try once they rest",
                  structures = { tray() },
                  goals = { { kind = "still", for_ms = 2000 } }, check = "try" })
          end },
        { id = "lean", label = "Lean", rect = { 520, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "lean", title = "Everything falls to the right",
                  structures = { { kind = "physics", gravity = { 600, 0 }, walls = { "right", "top", "bottom" },
                      bounds = { 240, 150, 800, 400 },
                      bodies = {
                          { id = "crate", x = 400, y = 450, w = 160, h = 100, density = 2 },
                          { id = "ball", shape = "circle", x = 500, y = 250, r = 40, restitution = 0.2 },
                          { id = "wedge", shape = "polygon", x = 700, y = 350, points = { -50, 40, 50, 40, 0, -40 } },
                      } } },
                  layout = { crate = { color = "plum", label = "Crate" }, ball = { color = "yellow" } },
                  decor = { { id = "sign", x = 260, y = 110, w = 160, h = 30, color = "slate", label = "This way" } },
                  goals = { { kind = "still", parts = { "crate", "ball", "wedge" }, for_ms = 1500,
                      inside = { 700, 150, 340, 400 } } } })
          end },
        { id = "pendulum", label = "Pendulum", rect = { 760, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "pendulum", title = "The pendulum comes to rest",
                  structures = { { kind = "physics", rest_speed = 2, rest_spin = 2,
                      bodies = {
                          { id = "pin", static = true, shape = "circle", x = 640, y = 150, r = 8 },
                          { id = "bob", shape = "circle", x = 840, y = 150, r = 30, linear_damping = 4 },
                      },
                      joints = { { kind = "distance", a = "pin", b = "bob" } } } },
                  goals = { { kind = "still", parts = { "bob" }, for_ms = 1000 } } })
          end },
        { id = "drop", label = "Drop", rect = { 1000, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "drop", title = "Drag the ball into the cup",
                  structures = { { kind = "physics", walls = { "bottom" }, bounds = { 0, 0, 1280, 600 },
                      bodies = {
                          { id = "shelf", static = true, x = 300, y = 300, w = 200, h = 20 },
                          { id = "ball", shape = "circle", x = 300, y = 270, r = 20, drag = true, color = "orange" },
                          { id = "cup", static = true, sensor = true, x = 900, y = 560, w = 120, h = 60, color = "teal" },
                      } } },
                  check = "on:contact:cup",
                  goals = { { kind = "still", parts = { "cup" }, for_ms = 0 } } })
          end },
        { id = "arm", label = "Arm", rect = { 40, 300, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "arm", title = "A motor turns the arm to its stop",
                  structures = { { kind = "physics", gravity = { 0, 0 },
                      bodies = { { id = "arm", x = 640, y = 300, w = 300, h = 30, color = "steel" } },
                      joints = { { kind = "revolute", b = "arm", at = { 640, 300 }, limits = { 0, 90 },
                          motor = { speed = 90, torque = 5000 } } } } },
                  goals = { { kind = "still", parts = { "arm" }, for_ms = 500 } } })
          end },
        -- (A bento box: four foods tumbled by physics into the tray below the box (the effect scatter), then each
        -- dragged into the box so that both hints show: the egg left of the rice, the fish under the egg.)
        { id = "bento", label = "Bento", rect = { 280, 300, 200, 120 }, shape = "panel",
          on_click = function()
              local foods = { { "egg", "yellow" }, { "rice", "white" }, { "fish", "orange" }, { "plum", "plum" } }
              local loose, pieces = {}, {}
              for i, f in ipairs(foods) do
                  loose[i] = { x = 300 + i * 140, y = 560, w = 100, h = 100 }
                  pieces[i] = { id = "piece:" .. f[1], kind = f[1], label = f[1], color = f[2], at = "loose:" .. i }
              end
              neo.puzzle.make({ id = "bento", title = "Fill the bento box",
                  structures = { { kind = "grid", id = "box", rows = 2, cols = 2, cell_size = 100, gap = 4, x = 540, y = 60 },
                      { kind = "grid", id = "loose", prefix = "loose", shape = "free", cells = loose, pieces = pieces } },
                  takes = { { take = "drag", parts = "piece:*", snap_to = "places", within = 60, ["return"] = "last" } },
                  effects = { { kind = "scatter", parts = "loose:*", area = { 240, 300, 800, 400 } } },
                  goals = { { kind = "contains", read = "contents", patterns = { { "ER" }, { "E", "F" } },
                      chars = { E = { kind = "egg" }, R = { kind = "rice" }, F = { kind = "fish" } } } } })
          end },
    },
})
