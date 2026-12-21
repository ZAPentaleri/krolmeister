-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's part values and selectors: a base puzzle (`make`) with a 3 by 3 board of cells (values 0 to 2,
-- a look by value, kinds, groups), a token placed on a cell, linked dials, a wheel turned by angle and a readout.
-- Each button steps the parts its selector names; a cell steps itself and its neighbors.

-- A click steps the parts that `t_sel` names by `t_by` (and those of `t2_sel` by `t2_by`), and counts on the readout.
local function step_named(p, part)
    for _, id in ipairs(p.select(part.t_sel)) do p.step(id, part.t_by or 1, part.t_name) end
    if part.t2_sel then
        for _, id in ipairs(p.select(part.t2_sel)) do p.step(id, part.t2_by or 1, part.t_name) end
    end
    p.set_value("readout", (p.value("readout", "count") or 0) + 1, "count")
end

local function board(id, layout)
    local parts = {}
    for r = 1, 3 do
        for c = 1, 3 do
            local gem = (r == 1 and c == 2) or (r == 2 and c == 3)
            local corner = (r ~= 2 and c ~= 2) and not (r == 3 and c == 3)
            parts[#parts + 1] = { id = "cell:" .. r .. ":" .. c, x = 40 + (c - 1) * 90, y = 100 + (r - 1) * 90, w = 80, h = 80,
                color = "stone", value = 0, allowed = { 0, 1, 2 }, kind = gem and "gem" or "stone",
                groups = corner and { "corner" } or nil, show = "value",
                looks = { by_value = { [1] = { color = "yellow" }, [2] = { color = "red" } } },
                t_sel = { "self", "neighbors4" }, act = step_named }
        end
    end
    parts[#parts + 1] = { id = "token:1", x = 60, y = 300, w = 40, h = 40, color = "blue", pos = "cell:3:1", kind = "token", value = 0 }
    parts[#parts + 1] = { id = "dial:a", x = 40, y = 400, w = 60, h = 60, color = "green", value = 1, allowed = { 1, 2, 3, 4 },
        show = "value", links = { "dial:b", "dial:c" }, t_sel = "self", t2_sel = "linked", t2_by = -1, act = step_named }
    parts[#parts + 1] = { id = "dial:b", x = 110, y = 400, w = 60, h = 60, color = "green", value = 1, allowed = { 1, 2, 3, 4 }, show = "value" }
    parts[#parts + 1] = { id = "dial:c", x = 180, y = 400, w = 60, h = 60, color = "green", value = 1, allowed = { 1, 2, 3, 4 },
        wrap = false, show = "value" }
    parts[#parts + 1] = { id = "wheel", x = 260, y = 400, w = 60, h = 60, shape = "panel", color = "stone", angle = 0, spin = true,
        allowed = { angle = { 0, 90, 180, 270 } }, looks = { by_angle = { [180] = { color = "red" } } },
        t_sel = "self", t_name = "angle", act = step_named }
    parts[#parts + 1] = { id = "readout", x = 340, y = 400, w = 80, h = 40, color = "night", values = { count = 0 }, show = "count" }
    local buttons = {
        { "row2", "row:2 & cell:*" }, { "col3", "col:3" }, { "gems", "kind:gem" }, { "corner", "group:corner" },
        { "n8", "neighbors8:cell:2:2" }, { "and", "kind:gem & row:1" }, { "not", "!kind:gem & cell:*" },
        { "val2", "value:2" }, { "tokcol", "col:3 & token:*" },
    }
    for i, b in ipairs(buttons) do
        parts[#parts + 1] = { id = "b:" .. b[1], x = 600, y = 60 + (i - 1) * 40, w = 160, h = 34, color = "stone", label = b[1],
            t_sel = b[2], act = step_named }
    end
    parts[#parts + 1] = { id = "b:move", x = 420, y = 60, w = 160, h = 34, color = "stone", label = "move",
        act = function(p) p.set_value("token:1", "cell:1:3", "pos") end }
    parts[#parts + 1] = { id = "b:reset", x = 420, y = 100, w = 160, h = 34, color = "stone", label = "reset",
        act = function(p) p.reset() end }
    parts[#parts + 1] = { id = "b:done", x = 420, y = 140, w = 160, h = 34, color = "green", label = "done",
        act = function(p)
            if p.value("cell:2:2") == 2 and p.value("dial:a") == 1 then p.solve() else p.wrong("Not yet.") end
        end }
    neo.puzzle.make({ id = id, title = "Values", parts = parts, layout = layout })
end

neo.scene("room", {
    description = "A test room: the panels open the board, as made and with a layout of the maker's.",
    color = "night",
    places = {
        { id = "panel", label = "Panel", rect = { 100, 150, 200, 150 }, shape = "panel",
          on_click = function() board("board", { ["cell:1:1"] = { value = 1 }, ["cell:3:3"] = { groups = { "corner" } } }) end },
        { id = "changed", label = "Changed", rect = { 400, 150, 200, 150 }, shape = "panel",
          on_click = function()
              board("changed", {
                  ["cell:*"] = { allowed = { 0, 1 } },
                  ["cell:2:2"] = { value = 1, groups = { "corner" }, x = 500, y = 450 },
                  ["dial:a"] = { links = { "dial:c" } },
                  ["token:1"] = { pos = "cell:2:2" },
              })
          end },
    },
})
