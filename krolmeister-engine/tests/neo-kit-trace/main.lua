-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's tracing (the take `trace`, the goal `traced` and the preset `trace`): a character of three
-- strokes traced in order on a sheet; the same character lost after two wrong strokes; the character on a sheet moved
-- by the layout, its strokes in any order and either way, the last a row of marks to pass through; free drawing of
-- two strokes on a base puzzle's pad, with a brush whose width follows its speed.

-- The three strokes, in the sheet's own points: a bar across the top, a stroke down the middle, a curve at the foot.
local CHARACTER = {
    { 40, 40, 320, 40 },
    { 180, 40, 180, 240 },
    { path = { 60, 240, 120, 200, 180, 180, 240, 200, 300, 240 } },
}

local function counting(p)
    p.kit.on.trace = p.kit.on.trace or {}
    table.insert(p.kit.on.trace, function(_, _, id, data)
        neo.var.traces = (neo.var.traces or 0) + 1
        neo.var.last_ok = data.ok and "yes" or "no"
    end)
end

neo.scene("room", {
    description = "A test room: panels open tracing puzzles.",
    color = "night",
    places = {
        { id = "three", label = "Three strokes", rect = { 40, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.trace({ id = "three", title = "Trace the character", x = 200, y = 150, strokes = CHARACTER,
                  enter = counting })
          end },
        { id = "strict", label = "Strict", rect = { 280, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.trace({ id = "strict", title = "Trace the character, carefully", x = 200, y = 150,
                  strokes = CHARACTER, tries = 2, tolerance = 10, enter = counting })
          end },
        { id = "moved", label = "Moved", rect = { 520, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.trace({ id = "moved", title = "Trace the character, any way", x = 200, y = 150,
                  strokes = { CHARACTER[1], CHARACTER[2], { marks = { 60, 240, 180, 180, 300, 240 }, tolerance = 20 } },
                  order = false, direction = "either", show_stencil = "next", color = "wood",
                  layout = { sheet = { x = 500, y = 300 } }, enter = counting })
          end },
        { id = "pad", label = "Pad", rect = { 760, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "pad", title = "Draw two strokes", enter = counting,
                  parts = { { id = "pad", x = 100, y = 100, w = 400, h = 300, color = "paper",
                      takes = { { take = "trace", width = 10, width_by_speed = true, min_width = 2, fast = 0.5 } } } },
                  goals = { { kind = "traced", parts = "pad", count = 2 } } })
          end },
    },
})
