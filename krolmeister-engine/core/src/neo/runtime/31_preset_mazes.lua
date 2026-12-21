-- Part of the Krolmeister Project (2019-2026).
-- ── presets: steering and mazes ──────────────────────────────────────────────
-- steer, drive, maze_chase, program_path, stealth, fp_maze and dig. Each is a figure moved by the player (by keys, the
-- pointer, arrows, clicks on the places beside it, or a program run step by step), on a grid's places or freely in
-- the scene's points, among parts that move by themselves (B6's movers: hazards, chasers, pursuers, watchers).
--
-- For every kit puzzle, this file adds:
--   take `steer`     a part moved freely: a step a key press, driven (a heading and a speed), or toward the pointer;
--                    kept to bounds and roads, stopped by walls, pushed by wind, held to a path
--   goal `touching`  parts meet others (in the same place, else their boxes overlap); all, any, or in order
--   goal `seen`      a watcher sees a part: along its facing over a grid's places, or in a cone in points; hiding
--                    places hide it, walls and opaque places stop the sight
--   look `sight`     the sight of each watcher of a `seen` predicate, drawn over the board (`show = false`: not)
--   look `fp_view`   a first-person view down a grid maze from a piece's place and facing
-- Directions: up, right, down, left (and up_right...), or N, E, S, W (and NE...), or degrees clockwise from up.
do
local K = R.kit

for _, e in ipairs({ "ran", "fell", "dug", "found", "out" }) do K.add_event(e) end

local atan2 = math.atan2 or math.atan
local function deg(r) return r * 180 / math.pi end
local function rad(d) return d * math.pi / 180 end

-- ── shared pieces ───────────────────────────────────────────────────────────
-- This file's state of an open puzzle (p.kit.mazes): each steered part's motion, the parts added this frame, and
-- the behavior of the preset open.
local function MS(p)
    local m = p.kit.mazes
    if not m then
        m = { steer = {}, extra = {}, seen = {} }
        p.kit.mazes = m
    end
    return m
end

local function rect_of(r)
    if type(r) ~= "table" then return nil end
    return r.x or r[1] or 0, r.y or r[2] or 0, r.w or r[3] or 0, r.h or r[4] or 0
end

local function point_of(t)
    if type(t) ~= "table" then return nil end
    return t.x or t[1], t.y or t[2]
end

-- A part's box as drawn last (nil when it is not drawn).
local function box(p, id)
    local part = p.by_id and p.by_id[id]
    if not part or part.hidden then return nil end
    if part.poly then
        local x1, y1, x2, y2 = math.huge, math.huge, -math.huge, -math.huge
        for i = 1, #part.poly, 2 do
            x1, x2 = math.min(x1, part.poly[i]), math.max(x2, part.poly[i])
            y1, y2 = math.min(y1, part.poly[i + 1]), math.max(y2, part.poly[i + 1])
        end
        return x1, y1, x2 - x1, y2 - y1
    end
    return part.x, part.y, part.w or 0, part.h or 0
end

local function center(p, id)
    local x, y, w, h = box(p, id)
    if not x then return nil end
    return x + w / 2, y + h / 2
end

local function overlap(ax, ay, aw, ah, bx, by, bw, bh)
    return ax < bx + bw - 0.5 and bx < ax + aw - 0.5 and ay < by + bh - 0.5 and by < ay + ah - 0.5
end

local function sel(p, s, from)
    if s == nil then return {} end
    return K.select(p, s, from) or {}
end

-- The ids a selector names, in the order a list gives them (a selector alone: its natural order).
local function sel_ordered(p, s)
    if type(s) ~= "table" then return sel(p, s) end
    local out, seen = {}, {}
    for _, x in ipairs(s) do
        for _, id in ipairs(sel(p, x)) do
            if not seen[id] then
                seen[id] = true
                out[#out + 1] = id
            end
        end
    end
    return out
end

-- The place a part is in: a structure's piece's, else its value `pos`.
local function place_of(p, id)
    return (K.where and K.where(p, id)) or K.get(p, id, "pos")
end

local function is_place(p, id) return id ~= nil and K.place ~= nil and K.place(p, id) ~= nil end

-- Whether part a meets b: on places, the same place (b may be a place itself); else their boxes overlap (`inside`:
-- a's middle lies in b's box).
local function touches(p, a, b, inside)
    local pa = place_of(p, a)
    if pa ~= nil and is_place(p, pa) then
        if is_place(p, b) then return pa == b end
        local pb = place_of(p, b)
        if pb ~= nil and is_place(p, pb) then return pa == pb end
    end
    local ax, ay, aw, ah = box(p, a)
    local bx, by, bw, bh = box(p, b)
    if not ax or not bx then return false end
    if inside then
        local cx, cy = ax + aw / 2, ay + ah / 2
        return cx >= bx and cy >= by and cx < bx + bw and cy < by + bh
    end
    return overlap(ax, ay, aw, ah, bx, by, bw, bh)
end

-- Directions as degrees clockwise from up, and back.
local COMPASS = { N = 0, NE = 45, E = 90, SE = 135, S = 180, SW = 225, W = 270, NW = 315,
    up = 0, up_right = 45, right = 90, down_right = 135, down = 180, down_left = 225, left = 270, up_left = 315 }
local DIR_OF = { [0] = "up", [45] = "up_right", [90] = "right", [135] = "down_right", [180] = "down", [225] = "down_left",
    [270] = "left", [315] = "up_left" }
local LETTER_OF = { [0] = "N", [45] = "NE", [90] = "E", [135] = "SE", [180] = "S", [225] = "SW", [270] = "W", [315] = "NW" }
local ARROW_OF = { [0] = "^", [90] = ">", [180] = "v", [270] = "<" }

local function deg_of(v)
    if type(v) == "number" then return v % 360 end
    if v == nil then return nil end
    local d = COMPASS[v] or COMPASS[tostring(v):upper()]
    if d then return d end
    local n = tonumber(v)
    return n and n % 360 or nil
end

local function snap(d, step) return (math.floor(d / step + 0.5) * step) % 360 end
local function dir_of(v, step)
    local d = deg_of(v)
    return d and DIR_OF[snap(d, step or 90)] or nil
end
local function letter_of(v, step)
    local d = deg_of(v)
    return d and LETTER_OF[snap(d, step or 90)] or nil
end

-- "R:C" as a cell's id ("cell:R:C"); an id given whole is kept.
local function cid(s, prefix)
    if s == nil then return nil end
    s = tostring(s)
    if s:match("^%d") then return (prefix or "cell") .. ":" .. s end
    return s
end

local function cids(list, prefix)
    local out = {}
    if type(list) == "string" then list = { list } end
    for _, s in ipairs(type(list) == "table" and list or {}) do out[#out + 1] = cid(s, prefix) end
    return out
end

local function in_list(list, v)
    for _, x in ipairs(type(list) == "table" and list or {}) do
        if x == v or tostring(x) == tostring(v) then return true end
    end
    return false
end

-- The parts this file adds each frame (a behavior's lines, readouts), drawn over the board.
local function extra(p, part) local m = MS(p) m.extra[#m.extra + 1] = part end

-- ── goal: touching ──────────────────────────────────────────────────────────
-- Parts (`part`, a selector) meet others (`with`): in the same place when both are on places (or `with` names places),
-- else their boxes overlap (`inside`: the middle within). Any of `with` (the default), `all` of them, or each in turn
-- (`order`: met one after another, in the order listed; each met is given the value `reached`).
K.register("goal", "touching", {
    schema = {
        { id = "part", type = "selector", group = "goal", label = "The parts that move", help = "The parts that must meet the others (a selector)." },
        { id = "with", type = "selector", group = "goal", label = "What they must meet (parts or places)", help = "What they must meet: parts or places." },
        { id = "all", type = "bool", default = false, group = "goal", label = "Every one of them (else any)", help = "They must meet every one of them; without, any one will do." },
        { id = "order", type = "bool", default = false, group = "goal", label = "One after another, in order", help = "They must meet them one after another, in the order listed (each met is given the value reached)." },
        { id = "inside", type = "bool", default = false, group = "goal", label = "The middle inside (else any overlap)", help = "A part's middle must be inside the other; without, any overlap counts." },
    },
    check = function(p, spec)
        local who = sel(p, spec.part)
        local with = sel_ordered(p, spec.with)
        if #who == 0 or #with == 0 then return false, 0 end
        local function met(b)
            for _, a in ipairs(who) do
                if a ~= b and touches(p, a, b, spec.inside) then return true end
            end
            return false
        end
        if spec.order then
            local st = K.goal_state(p, spec)
            st.done = st.done or 0
            while st.done < #with and met(with[st.done + 1]) do
                st.done = st.done + 1
                K.set(p, with[st.done], "reached", true)
            end
            return st.done == #with, st.done / #with
        end
        local n = 0
        for _, b in ipairs(with) do if met(b) then n = n + 1 end end
        if spec.all then return n == #with, n / #with end
        return n > 0, n > 0 and 1 or 0
    end,
    reset = function(p, spec, st) st.done = 0 end,
    count = function(p, spec)
        local st = K.goal_state(p, spec)
        return st.done or 0, #sel_ordered(p, spec.with)
    end,
})

-- ── goal: seen ──────────────────────────────────────────────────────────────
-- A watcher (`watchers`, a selector) sees a part (`part`). A watcher faces the way it last moved, else its value
-- `facing`, else `facings[ID]`, else `facing`; its value `facing` follows (a letter on places, degrees in points).
-- On a grid's places it sees its own place and `range` places on the way it faces, stopped by a wall, an edge, a
-- place whose value `name` is among `opaque`, or a place `blockers` names. In points it sees within `range` points
-- and `cone` degrees of its facing, unless a `blockers` part stands between. A part on (or over) a `hide` place or
-- part is not seen.
local function opaque(p, spec, cell)
    local v = K.get(p, cell, spec.name or "tile")
    if v ~= nil and in_list(spec.opaque or { "#", "wall" }, v) then return true end
    return spec.blockers ~= nil and K.matches(p, spec.blockers, cell)
end

local function sight_cells(p, spec, w, face)
    local at = place_of(p, w)
    if not is_place(p, at) then return {} end
    local out, cur = { at }, at
    local dir = dir_of(face, 90)
    for _ = 1, spec.range or 3 do
        local n = dir and K.step(p, cur, dir)
        if not n or opaque(p, spec, n) then break end
        out[#out + 1] = n
        cur = n
    end
    return out
end

-- Whether the segment from (x1, y1) to (x2, y2) crosses a box.
local function crosses_box(x1, y1, x2, y2, bx, by, bw, bh)
    local t0, t1 = 0, 1
    local dx, dy = x2 - x1, y2 - y1
    for _, e in ipairs({ { -dx, x1 - bx }, { dx, bx + bw - x1 }, { -dy, y1 - by }, { dy, by + bh - y1 } }) do
        local q, r = e[1], e[2]
        if q == 0 then
            if r < 0 then return false end
        else
            local t = r / q
            if q < 0 then
                if t > t1 then return false end
                if t > t0 then t0 = t end
            else
                if t < t0 then return false end
                if t < t1 then t1 = t end
            end
        end
    end
    return t0 <= t1
end

local function watcher_face(p, spec, st, w)
    st.last, st.face = st.last or {}, st.face or {}
    local at = place_of(p, w)
    local now
    if is_place(p, at) then now = at else
        local cx, cy = center(p, w)
        now = cx and { cx, cy } or nil
    end
    local was = st.last[w]
    if was ~= nil and now ~= nil then
        local d
        if type(now) == "string" and type(was) == "string" and now ~= was then
            local a, b = K.place(p, was), K.place(p, now)
            if a and b and a.row and b.row and a.col and b.col then d = deg(atan2(b.col - a.col, -(b.row - a.row))) end
        elseif type(now) == "table" and type(was) == "table" then
            local dx, dy = now[1] - was[1], now[2] - was[2]
            if dx * dx + dy * dy > 0.25 then d = deg(atan2(dx, -dy)) end
        end
        if d then
            d = d % 360
            st.face[w] = d
            K.set(p, w, "facing", type(now) == "string" and letter_of(d, 45) or math.floor(d + 0.5))
        end
    end
    st.last[w] = now
    return st.face[w] or deg_of(K.get(p, w, "facing")) or deg_of(type(spec.facings) == "table" and spec.facings[w])
        or deg_of(spec.facing) or 180
end

local function sees(p, spec, w, face, a)
    local wa, aa = place_of(p, w), place_of(p, a)
    if is_place(p, wa) and is_place(p, aa) then
        for _, h in ipairs(sel(p, spec.hide)) do
            if aa == h or (not is_place(p, h) and touches(p, a, h)) then return false end
        end
        for _, c in ipairs(sight_cells(p, spec, w, face)) do
            if c == aa then return true end
        end
        return false
    end
    local cx, cy = center(p, w)
    local px, py = center(p, a)
    if not cx or not px then return false end
    for _, h in ipairs(sel(p, spec.hide)) do
        local hx, hy, hw, hh = box(p, h)
        if hx and px >= hx and py >= hy and px < hx + hw and py < hy + hh then return false end
    end
    local dx, dy = px - cx, py - cy
    local d = math.sqrt(dx * dx + dy * dy)
    if d > (spec.range or 200) then return false end
    if d > 0.5 then
        local diff = math.abs((deg(atan2(dx, -dy)) - face + 540) % 360 - 180)
        if diff > math.max(1, (spec.cone or 60) / 2) then return false end
    end
    for _, b in ipairs(sel(p, spec.blockers)) do
        if b ~= w and b ~= a then
            local bx, by, bw, bh = box(p, b)
            if bx and crosses_box(cx, cy, px, py, bx, by, bw, bh) then return false end
        end
    end
    return true
end

K.register("goal", "seen", {
    schema = {
        { id = "part", type = "selector", default = "player", group = "goal", label = "Who must not be seen", help = "The part that must not be seen." },
        { id = "watchers", type = "selector", default = "group:watcher", group = "goal", label = "The watchers (a selector)", help = "The parts that watch (a selector)." },
        { id = "range", type = "number", min = 0, group = "goal", by_level = true, label = "Range (places, or points)", help = "How far a watcher sees: in places on a grid, or in points." },
        { id = "cone", type = "number", default = 60, min = 0, max = 360, group = "goal", by_level = true, label = "Cone (degrees, in points)", help = "How wide a watcher's sight is, in degrees (in points)." },
        { id = "facing", type = "text", default = "S", group = "goal", label = "Facing as it starts", help = "The way the watchers face as it starts." },
        { id = "facings", type = "list", group = "goal", label = "Facing of each watcher as it starts", help = "The way each watcher faces as it starts, in order." },
        { id = "hide", type = "selector", group = "goal", label = "Hiding places", help = "Places or parts where the part cannot be seen." },
        { id = "blockers", type = "selector", group = "goal", label = "What stops the sight", help = "What stops the sight (a selector)." },
        { id = "opaque", type = "list", default = { "#", "wall" }, group = "goal", label = "Place values that stop the sight", help = "Place values that stop the sight." },
        { id = "name", type = "text", default = "tile", group = "goal", label = "The place value read", help = "The place value read for opaque." },
        { id = "show", type = "bool", default = true, group = "look", label = "The sight drawn", help = "The sight is drawn." },
        { id = "color", type = "list", group = "look", label = "The sight's color", help = "The color the sight is drawn in." },
    },
    check = function(p, spec)
        local st = K.goal_state(p, spec)
        local who = sel(p, spec.part or "player")
        local seen = false
        for _, w in ipairs(sel(p, spec.watchers or "group:watcher")) do
            local face = watcher_face(p, spec, st, w)
            for _, a in ipairs(who) do
                if not seen and sees(p, spec, w, face, a) then seen = true end
            end
        end
        return seen, seen and 1 or 0
    end,
    reset = function(p, spec, st) st.last, st.face = {}, {} end,
})

-- The sight of a watcher: the places it sees (on a grid), else its cone ({ cx, cy, face, range, cone }).
function K.sight(p, spec, w)
    local st = K.goal_state(p, spec)
    local face = (st.face and st.face[w]) or deg_of(K.get(p, w, "facing")) or deg_of(type(spec.facings) == "table" and spec.facings[w])
        or deg_of(spec.facing) or 180
    if is_place(p, place_of(p, w)) then return { cells = sight_cells(p, spec, w, face) } end
    local cx, cy = center(p, w)
    if not cx then return {} end
    return { cone = { cx, cy, face, spec.range or 200, spec.cone or 60 } }
end

K.register("look", "sight", {
    draw = function(p, part, look, on, x, y, w, h)
        local s = K.sight(p, part.sight_spec, part.watcher)
        local color = look.color or part.sight_color or { 255, 225, 90, 70 }
        if type(color) == "table" and color[4] == nil and color[1] then color = { color[1], color[2], color[3], 70 } end
        for _, c in ipairs(s.cells or {}) do
            local bx, by, bw, bh = box(p, c)
            if bx then neo.draw.fill(bx, by, bw, bh, color) end
        end
        if s.cone then
            local cx, cy, face, range, cone = s.cone[1], s.cone[2], s.cone[3], s.cone[4], s.cone[5]
            local pts = { cx, cy }
            local half = math.max(1, cone / 2)
            for i = 0, 8 do
                local a = rad(face - half + (2 * half) * i / 8)
                pts[#pts + 1] = cx + math.sin(a) * range
                pts[#pts + 1] = cy - math.cos(a) * range
            end
            neo.draw.poly(pts, color, true)
        end
    end,
})

-- ── take: steer ─────────────────────────────────────────────────────────────
-- The part moves freely in the scene's points; where it lies is its values `x` and `y` (its top left).
--   mode "step"    each direction its `key` take raises (left, right, up, down) moves it `step` points
--   mode "drive"   left and right turn its heading by `turn` degrees, up and down change its speed by `accel`
--                  (between `min_speed` and `max_speed`); it goes on along its heading at its speed
--   mode "follow"  it goes toward the pointer at `speed` points a second (`hold`: only while the button is down)
-- It keeps within `bounds` and out of the parts `blocks` names. `roads` (boxes, or a selector of parts): off them
-- (its middle outside all) it is `block`ed, `slow`ed (by `slow`) or `free`; its value `off_road` says which.
-- `wind` ({ x, y } points a second; its values `wind_x` and `wind_y` over that) carries it. `path` (points) and
-- `tolerance`: its value `progress` is the share (0 to 100) of the path's points it has come to in order, and
-- `off_path` whether its middle is farther than `tolerance` from the path. Values `heading` (degrees clockwise from
-- up; `angle` too, so a part that spins turns with it) and `speed`. A step raises `move` ({ from, to, dir }).
local STEP_DIRS = { left = { -1, 0 }, right = { 1, 0 }, up = { 0, -1 }, down = { 0, 1 } }

local function steer_state(p, id, o)
    local m = MS(p)
    local s = m.steer[id]
    if not s then
        s = { heading = deg_of(K.get(p, id, "heading")) or deg_of(o.heading) or 0, speed = o.start_speed or 0, reach = 0 }
        m.steer[id] = s
    end
    return s
end

-- Where a steered part lies now: as a runner placed it, else its values, else as drawn.
local function where_now(p, id)
    local bx, by, w, h = box(p, id)
    if not bx then return nil end
    local rn = p.kit.runners
    local at = rn and rn.at and rn.at[id]
    if at then return at.x, at.y, w, h end
    local x, y = tonumber(K.get(p, id, "x")), tonumber(K.get(p, id, "y"))
    return x or bx, y or by, w, h
end

local function boxes_of(p, list_or_sel, except)
    local out = {}
    if type(list_or_sel) == "table" and type(list_or_sel[1]) == "table" then
        for _, r in ipairs(list_or_sel) do out[#out + 1] = { rect_of(r) } end
        return out
    end
    for _, id in ipairs(sel(p, list_or_sel)) do
        if id ~= except then
            local x, y, w, h = box(p, id)
            if x then out[#out + 1] = { x, y, w, h } end
        end
    end
    return out
end

local function on_road(p, o, id, cx, cy)
    if o.roads == nil then return true end
    local roads = boxes_of(p, o.roads, id)
    if #roads == 0 then return true end
    for _, r in ipairs(roads) do
        if cx >= r[1] and cy >= r[2] and cx < r[1] + r[3] and cy < r[2] + r[4] then return true end
    end
    return false
end

local function seg_dist(px, py, ax, ay, bx, by)
    local dx, dy = bx - ax, by - ay
    local len = dx * dx + dy * dy
    local t = len > 0 and math.max(0, math.min(1, ((px - ax) * dx + (py - ay) * dy) / len)) or 0
    local qx, qy = ax + t * dx, ay + t * dy
    return math.sqrt((px - qx) ^ 2 + (py - qy) ^ 2)
end

-- The part's values after it moved (or stood): off the road, along its path.
local function steer_values(p, id, o, s, x, y, w, h)
    local cx, cy = x + w / 2, y + h / 2
    K.set(p, id, "off_road", not on_road(p, o, id, cx, cy))
    local path = type(o.path) == "table" and o.path or nil
    if path and #path > 0 then
        local tol = o.tolerance or 20
        while s.reach < #path do
            local nx, ny = point_of(path[s.reach + 1])
            if math.sqrt((cx - nx) ^ 2 + (cy - ny) ^ 2) > tol then break end
            s.reach = s.reach + 1
        end
        local best = math.huge
        if #path == 1 then
            local ax, ay = point_of(path[1])
            best = math.sqrt((cx - ax) ^ 2 + (cy - ay) ^ 2)
        end
        for i = 1, #path - 1 do
            local ax, ay = point_of(path[i])
            local bx, by = point_of(path[i + 1])
            best = math.min(best, seg_dist(cx, cy, ax, ay, bx, by))
        end
        K.set(p, id, "progress", math.floor(100 * s.reach / #path))
        K.set(p, id, "off_path", best > tol)
    end
end

-- Moves the part by dx, dy as far as its bounds, blocks and roads let it (sliding along what stops it); whether it
-- moved.
local function steer_move(p, id, o, dx, dy)
    local x, y, w, h = where_now(p, id)
    if not x then return false end
    local a = R.area
    local bx, by, bw, bh = 0, 0, a.w, a.h
    if type(o.bounds) == "table" then bx, by, bw, bh = rect_of(o.bounds) end
    local blocks = o.blocks and boxes_of(p, o.blocks, id) or {}
    local function fits(nx, ny)
        for _, b in ipairs(blocks) do
            if overlap(nx, ny, w, h, b[1], b[2], b[3], b[4]) then return false end
        end
        if o.off_road == "block" and not on_road(p, o, id, nx + w / 2, ny + h / 2) then return false end
        return true
    end
    local nx = math.max(bx, math.min(bx + bw - w, x + dx))
    local ny = math.max(by, math.min(by + bh - h, y + dy))
    if not fits(nx, ny) then
        if fits(nx, y) then ny = y elseif fits(x, ny) then nx = x else return false end
    end
    if math.abs(nx - x) < 1e-6 and math.abs(ny - y) < 1e-6 then return false end
    K.run_step(p, { move = id, to = { nx, ny } })
    return true, x, y, nx, ny
end

local function steer_key(p, id, o, does)
    local s = steer_state(p, id, o)
    local v = STEP_DIRS[does]
    if not v then return end
    if o.mode == "drive" then
        if does == "left" or does == "right" then
            s.heading = (s.heading + (does == "left" and -1 or 1) * (o.turn or 15)) % 360
            K.set(p, id, "heading", s.heading)
            K.set(p, id, "angle", s.heading)
        else
            local sp = s.speed + (does == "up" and 1 or -1) * (o.accel or 40)
            s.speed = math.max(o.min_speed or 0, math.min(o.max_speed or 240, sp))
            K.set(p, id, "speed", s.speed)
        end
        return
    end
    if o.mode ~= "step" then return end
    local step = o.step or 20
    local moved, fx, fy, tx, ty = steer_move(p, id, o, v[1] * step, v[2] * step)
    if moved then
        local _, _, w, h = where_now(p, id)
        steer_values(p, id, o, s, tx, ty, w, h)
        K.emit(p, "move", id, { from = { fx, fy }, to = { tx, ty }, dir = does })
    end
end

local function live_steer(p, id)
    for _, l in ipairs(K.take_parts(p, "steer")) do
        if l.id == id then return l end
    end
    return nil
end

K.register("take", "steer", {
    schema = {
        { id = "take", type = "text", group = "take", label = "Take", help = "The take's kind." },
        { id = "parts", type = "selector", group = "take", label = "Parts (a selector)", help = "The parts it applies to (a selector)." },
        { id = "only_when", type = "choice", default = "any", group = "gates", label = "Only in state",
            choices = { "any", "normal", "disabled", "solved", "wrong", "pressed", "lit", "selected", "correct", "hover" }, help = "It works only while the part is in this state." },
        { id = "when", type = "function", form = "list", group = "gates", label = "When (a condition)", help = "It works only while this condition holds." },
        { id = "needs", type = "text", group = "gates", label = "Needs held (item:ID, tool:KIND, or a part)", help = "What must be held for it to work: item:ID, tool:KIND, or a part." },
        { id = "mode", type = "choice", default = "step", choices = { "step", "drive", "follow" }, group = "steer", label = "Steered by", help = "step: a step a key; drive: turned and sped up by keys; follow: toward the pointer." },
        { id = "step", type = "number", default = 20, min = 0, by_level = true, group = "steer", label = "Step (points a key)", help = "How far a key moves it (step)." },
        { id = "speed", type = "number", default = 150, min = 0, by_level = true, group = "steer", label = "Speed following (points a second)", help = "How fast it follows the pointer (points a second)." },
        { id = "hold", type = "bool", default = true, group = "steer", label = "Follows only while the button is down", help = "It follows only while the button is held down." },
        { id = "heading", type = "number", default = 0, group = "drive", label = "Heading as it starts (degrees)", help = "The way it heads as it starts (degrees)." },
        { id = "start_speed", type = "number", default = 0, group = "drive", label = "Speed as it starts", help = "The speed it starts at (drive)." },
        { id = "min_speed", type = "number", default = 0, group = "drive", label = "Lowest speed", help = "The lowest speed it slows to (drive)." },
        { id = "max_speed", type = "number", default = 240, min = 0, by_level = true, group = "drive", label = "Highest speed (points a second)", help = "The highest speed it goes (points a second)." },
        { id = "accel", type = "number", default = 40, min = 0, by_level = true, group = "drive", label = "Speed a key", help = "How much a key speeds it up or slows it." },
        { id = "turn", type = "number", default = 15, min = 0, by_level = true, group = "drive", label = "Turn a key (degrees)", help = "How far a key turns it (degrees)." },
        { id = "bounds", type = "list", group = "where", label = "Bounds (x, y, w, h)", help = "The box it is kept inside (x, y, w, h)." },
        { id = "blocks", type = "selector", group = "where", label = "Stopped by (a selector)", help = "Parts that stop it (a selector)." },
        { id = "roads", type = "selector", group = "where", label = "Roads (boxes, or a selector)", help = "The roads: boxes, or a selector of parts." },
        { id = "off_road", type = "choice", default = "free", choices = { "free", "block", "slow" }, group = "where", label = "Off the roads", help = "free: as on them; block: it cannot leave them; slow: at the share slow." },
        { id = "slow", type = "number", default = 0.4, min = 0, max = 1, group = "where", label = "Speed off the road (share)", help = "Its share of speed off the road (slow)." },
        { id = "wind", type = "list", group = "where", label = "Wind (x, y points a second)", help = "Wind that carries it (x, y points a second)." },
        { id = "path", type = "list", group = "path", label = "Path (points)", help = "The path to keep to (points)." },
        { id = "tolerance", type = "number", default = 20, min = 0, by_level = true, group = "path", label = "Off the path that still counts (points)", help = "How far off the path still counts (points)." },
    },
    tick = function(p, ms)
        for _, l in ipairs(K.take_parts(p, "steer")) do
            local id, o = l.id, l.o
            if K.take_gate(p, id, o) then
                local s = steer_state(p, id, o)
                local x, y, w, h = where_now(p, id)
                if x then
                    local dx, dy = 0, 0
                    local t = ms / 1000
                    if o.mode == "drive" and s.speed ~= 0 then
                        local a = rad(s.heading)
                        dx, dy = math.sin(a) * s.speed * t, -math.cos(a) * s.speed * t
                    elseif o.mode == "follow" then
                        local ptr = p.pointer
                        if ptr and ptr.inside and (ptr.down or o.hold == false) and (o.speed or 150) > 0 then
                            dx, dy = K.toward(x + w / 2, y + h / 2, ptr.x, ptr.y, o.speed or 150, ms, 0.5)
                        end
                    end
                    local wx, wy = point_of(o.wind)
                    wx = tonumber(K.get(p, id, "wind_x")) or wx or 0
                    wy = tonumber(K.get(p, id, "wind_y")) or wy or 0
                    dx, dy = dx + wx * t, dy + wy * t
                    if o.off_road == "slow" and not on_road(p, o, id, x + w / 2, y + h / 2) then
                        dx, dy = dx * (o.slow or 0.4), dy * (o.slow or 0.4)
                    end
                    if dx ~= 0 or dy ~= 0 then
                        local moved, _, _, nx, ny = steer_move(p, id, o, dx, dy)
                        if moved then x, y = nx, ny elseif o.mode == "drive" and s.speed ~= 0 then
                            s.speed = 0
                            K.set(p, id, "speed", 0)
                        end
                    end
                    steer_values(p, id, o, s, x, y, w, h)
                end
            end
        end
    end,
})

-- ── the base hook: keys for steered parts, sights, and the parts added each frame ───
local function each_seen(goals, fn)
    if type(goals) ~= "table" then return end
    if goals.kind then
        if goals.kind == "seen" then fn(goals) end
        if goals.kind == "all" or goals.kind == "any" or goals.kind == "not" then each_seen(goals.of, fn) end
        return
    end
    for _, g in ipairs(goals) do each_seen(g, fn) end
end

K.base_hook("mazes", {
    enter = function(p, m)
        p.kit.mazes = nil
        local ms = MS(p)
        each_seen(m.goals, function(g) ms.seen[#ms.seen + 1] = g end)
        for _, a in ipairs(type(m.answers) == "table" and m.answers or {}) do
            if type(a) == "table" then each_seen(a.goals, function(g) ms.seen[#ms.seen + 1] = g end) end
        end
        if type(m.lose) == "table" then each_seen(m.lose.when, function(g) ms.seen[#ms.seen + 1] = g end) end
        K.on(p, "key", function(pp, _, id, data)
            local l = id and live_steer(pp, id)
            if l and data and K.take_gate(pp, id, l.o) then steer_key(pp, id, l.o, data.does) end
        end)
    end,
    parts = function(p, m, out)
        local ms = MS(p)
        -- (The watchers are known once the parts have been drawn.)
        local drawn = p.by_id and next(p.by_id) ~= nil
        for _, g in ipairs(drawn and ms.seen or {}) do
            if g.show ~= false then
                for _, w in ipairs(sel(p, g.watchers or "group:watcher")) do
                    out[#out + 1] = { id = "sight:" .. w, x = 0, y = 0, w = 1, h = 1, look_kind = "sight", watcher = w,
                        sight_spec = g, sight_color = g.color }
                end
            end
        end
        for _, part in ipairs(ms.extra) do out[#out + 1] = part end
    end,
    reset = function(p, m)
        local ms = MS(p)
        ms.steer = {}
    end,
})

-- ── shared by the presets ───────────────────────────────────────────────────
-- A preset's own settings for its behavior, kept in the definition (`maze_play`), so that a detached puzzle plays
-- the same.
local function play(p) return type(p.def.maze_play) == "table" and p.def.maze_play or {} end

-- A grid structure from a preset's board options: `maze` (walls drawn in text rows: its size read from them), else
-- `rows`, `cols` and `walls`; `holes`; `cell_size`; `x`, `y`. Any number of pieces a place.
local function grid_of(o, pieces)
    local rows, cols, walls = o.rows, o.cols, o.walls
    if type(o.maze) == "table" and #o.maze >= 3 then
        rows = math.floor((#o.maze - 1) / 2)
        cols = math.floor((#tostring(o.maze[1]) - 1) / 2)
        walls = o.maze
    end
    return { kind = "grid", rows = rows, cols = cols, cell_size = o.cell_size, x = o.x, y = o.y, walls = walls,
        holes = o.holes, capacity = 0, pieces = pieces }
end

local function board_options(group, more)
    local out = {
        { id = "maze", type = "grid", group = group, by_level = true, label = "Maze (walls drawn in text rows)", help = "The maze's walls drawn in text rows (+, - and | for walls)." },
        { id = "rows", type = "int", default = 5, min = 1, group = group, by_level = true, label = "Rows (with no maze drawn)", help = "How many rows, with no maze drawn." },
        { id = "cols", type = "int", default = 5, min = 1, group = group, by_level = true, label = "Columns (with no maze drawn)", help = "How many columns, with no maze drawn." },
        { id = "walls", type = "list", group = group, label = "Walls (R:C:side, or pairs)", help = "Walls between places: R:C:side (n, e, s, w), or pairs of places." },
        { id = "holes", type = "list", group = group, label = "Places that are not there (R:C)", help = "Places that are not there (R:C)." },
        { id = "cell_size", type = "int", default = 60, min = 8, group = group, label = "A place's size", help = "Each place's size." },
        { id = "x", type = "int", group = group, label = "Left (none: centered)", help = "The board's left edge (none: centered)." },
        { id = "y", type = "int", group = group, label = "Top (none: centered)", help = "The board's top (none: centered)." },
    }
    for _, o in ipairs(more or {}) do out[#out + 1] = o end
    return out
end

-- Arrow buttons (`PREFIX:up`, `:left`, `:right`, `:down`), each pressed by its arrow key too; at the bottom right
-- unless placed.
local function arrow_parts(prefix, at, size)
    local x, y = point_of(at)
    size = size or 44
    x, y = x or (R.area.w - 3 * size - 30), y or (R.area.h - 3 * size - 60)
    local function b(dir, bx, by, label)
        return { id = prefix .. ":" .. dir, x = bx, y = by, w = size, h = size, label = label, look_kind = "button_face",
            takes = { "press", { take = "key", keys = { [dir] = "press" } } } }
    end
    return { b("up", x + size, y, "icon:up"), b("left", x, y + size, "icon:left"), b("right", x + 2 * size, y + size, "icon:right"),
        b("down", x + size, y + 2 * size, "icon:down") }
end

-- The direction from one place to a neighbor beside it (nil when it is not one step away).
local function dir_to(p, from, to)
    for _, d in ipairs({ "up", "right", "down", "left" }) do
        if K.step(p, from, d) == to then return d end
    end
    return nil
end

-- A piece walked one place: stopped by walls, edges and places whose value `tile` is in `solid`; the place it
-- reached, or nil.
local function walk(p, piece, dir, solid)
    local at = K.where(p, piece)
    local to = at and K.step(p, at, dir)
    if not to then return nil end
    if solid and in_list(solid, K.get(p, to, "tile")) then return nil end
    if not K.can_put(p, piece, to) then return nil end
    K.put(p, piece, to)
    return to
end

-- Moves the player's piece by the arrows (and their keys) and by clicks on the places beside it.
local function bind_walker(p, piece, prefix, solid, gate)
    K.on(p, "press", function(pp, _, id)
        if not id or (gate and not gate(pp)) then return end
        local dir = id:match("^" .. prefix .. ":(%a+)$")
        if dir and STEP_DIRS[dir] then
            walk(pp, piece, dir, solid)
        elseif is_place(pp, id) then
            local at = K.where(pp, piece)
            local d = at and dir_to(pp, at, id)
            if d then walk(pp, piece, d, solid) end
        end
    end)
end

local function runner_for(h, i, space)
    local id = h.id or ("hazard:" .. i)
    return { kind = "mover", id = "move:" .. id, parts = id, space = space or "points", rule = h.rule or (h.route and "route") or "straight",
        route = h.route, loop = h.loop or "pingpong", speed = h.speed, step_ms = h.step_ms, dir = h.dir, heading = h.heading,
        at_wall = h.at_wall or "bounce", bounds = h.bounds, path = h.path, wait_ms = h.wait_ms, target = h.target }
end

-- Moving hazards: each { id, x, y, w, h, color, route = points, speed, rule, heading, at_wall, bounds, path, loop }
-- becomes a part in the group `hazard` and a mover.
local function hazards_of(list, parts, runners)
    for i, h in ipairs(type(list) == "table" and list or {}) do
        local id = h.id or ("hazard:" .. i)
        parts[#parts + 1] = { id = id, x = h.x or 0, y = h.y or 0, w = h.w or 40, h = h.h or 40, color = h.color or "red",
            label = h.label, groups = { "hazard" } }
        if h.route or h.heading or h.dir or h.path or h.rule then runners[#runners + 1] = runner_for(h, i) end
    end
end

local function rect_parts(list, family, color, parts, group)
    for i, r in ipairs(type(list) == "table" and list or {}) do
        local x, y, w, h = rect_of(r)
        parts[#parts + 1] = { id = (r.id or (family .. ":" .. i)), x = x, y = y, w = w, h = h, color = r.color or color,
            label = r.label, groups = group and { group } or nil }
    end
end

local function limit_clock(o, runners, label)
    if (o.limit_ms or 0) > 0 then
        runners[#runners + 1] = { kind = "clock", id = label or "time", ms = o.limit_ms, display = o.limit_display or "bar",
            on_end = "lose" }
    end
end

local LOSE_OUTCOMES = { "reset", "none", "leave", "wrong" }

-- ── steer ───────────────────────────────────────────────────────────────────
-- A figure (`avatar`) steered by the arrow keys (a `step` a press) or toward the pointer (`follow`), past moving
-- hazards and walls, to the `goal` (a box); or along a `path` (cloth under a needle: the needle's point must stay
-- within `tolerance` of the path to its end). An air or time limit (`limit_ms`, the clock `clock:time`). Touching a
-- hazard (or leaving the path) loses; the loss resets the puzzle unless `on_hit` says otherwise.
-- The answer, for the solver. Stepped by keys: the fewest steps (searched on the step's grid from where the figure
-- stands, inside the bounds, clear of the walls and of where the hazards stand now) to a place touching the goal,
-- each its arrow key. Along a path: the pointer pressed on the figure and moved along the path at the figure's speed,
-- then let go. Neither: none.
local KEY_OF = { left = 37, up = 38, right = 39, down = 40 }
local function steer_answer(p)
    local o = K.with_defaults(K.presets.steer.schema, p.def)
    local x, y, w, h = where_now(p, "avatar")
    if not x then return nil end
    if o.mode == "follow" then
        if type(o.path) ~= "table" or #o.path == 0 then return nil end
        local ax, ay = R.area.x, R.area.y
        local cx, cy = x + w / 2, y + h / 2
        local out = { string.format("down %d %d", math.floor(ax + cx), math.floor(ay + cy)) }
        local speed = math.max(1, tonumber(o.speed) or 150)
        for _, pt in ipairs(o.path) do
            local tx, ty = tonumber(pt[1]) or cx, tonumber(pt[2]) or cy
            local dist = math.sqrt((tx - cx) ^ 2 + (ty - cy) ^ 2)
            local n = math.max(1, math.ceil(dist / 10))
            for i = 1, n do
                local px, py = cx + (tx - cx) * i / n, cy + (ty - cy) * i / n
                out[#out + 1] = string.format("move %d %d", math.floor(ax + px + 0.5), math.floor(ay + py + 0.5))
                out[#out + 1] = "wait " .. math.ceil(dist / n / speed * 1000 + 20)
            end
            cx, cy = tx, ty
        end
        out[#out + 1] = "wait 300"
        out[#out + 1] = "up"
        return out
    end
    local step = tonumber(o.step) or 20
    local a = R.area
    local bx, by, bw, bh = 0, 0, a.w, a.h
    if type(o.bounds) == "table" then bx, by, bw, bh = rect_of(o.bounds) end
    local blocks = boxes_of(p, "group:wall", "avatar")
    for _, b in ipairs(boxes_of(p, "group:hazard", "avatar")) do blocks[#blocks + 1] = b end
    local gx, gy, gw, gh = where_now(p, "goal")
    if not gx then return nil end
    local function fits(nx, ny)
        if nx < bx - 1e-6 or ny < by - 1e-6 or nx + w > bx + bw + 1e-6 or ny + h > by + bh + 1e-6 then return false end
        for _, b in ipairs(blocks) do
            if overlap(nx, ny, w, h, b[1], b[2], b[3], b[4]) then return false end
        end
        return true
    end
    local start = { x = x, y = y, keys = {} }
    local queue, head, seen = { start }, 1, { [x .. "," .. y] = true }
    while head <= #queue and head <= 20000 do
        local node = queue[head]
        head = head + 1
        if overlap(node.x, node.y, w, h, gx, gy, gw, gh) then
            local out = {}
            for _, k in ipairs(node.keys) do out[#out + 1] = "key " .. KEY_OF[k] end
            out[#out + 1] = "wait 200"
            return out
        end
        for _, d in ipairs({ { "right", 1, 0 }, { "down", 0, 1 }, { "up", 0, -1 }, { "left", -1, 0 } }) do
            local nx, ny = node.x + d[2] * step, node.y + d[3] * step
            local k = nx .. "," .. ny
            if not seen[k] and fits(nx, ny) then
                seen[k] = true
                local keys = {}
                for i, v in ipairs(node.keys) do keys[i] = v end
                keys[#keys + 1] = d[1]
                queue[#queue + 1] = { x = nx, y = ny, keys = keys }
            end
        end
    end
    return nil
end

K.preset("steer", {
    solve = function(p) return steer_answer(p) end,
    about = "A figure steered by keys (stepped or held) or toward the pointer past walls and moving hazards to a goal, or along a path; an air or time limit.",
    player = "Steers the figure to the goal without touching a hazard.",
    examples = { "a diver swimming past eels", "cloth guided under a needle", "a mouse through a moving maze" },
    start = { title = "Through the passage", step = 40, walls = { { 300, 0, 30, 200 } }, hazards = { { x = 500, y = 40, w = 40, h = 40, route = { { 500, 40 }, { 500, 120 } }, speed = 100 } } },
    schema = {
        { id = "mode", type = "choice", default = "keys", choices = { "keys", "follow" }, group = "steer", label = "Steered by", help = "keys: the arrow keys step it; follow: it moves toward the pointer." },
        { id = "start", type = "list", default = { 80, 240 }, group = "steer", label = "The figure's place (x, y)", help = "Where the figure starts (x, y)." },
        { id = "size", type = "int", default = 40, min = 4, group = "steer", label = "The figure's size", help = "The figure's size." },
        { id = "step", type = "number", default = 20, min = 1, by_level = true, group = "steer", label = "A key's step (points)", help = "How far an arrow key steps the figure (points)." },
        { id = "speed", type = "number", default = 150, min = 1, by_level = true, group = "steer", label = "Speed following the pointer (points a second)", help = "How fast the figure moves toward the pointer (points a second)." },
        { id = "hold_ms", type = "int", default = 0, min = 0, group = "steer", label = "A key held steps again so often (ms; 0: by the system's repeats)",
            help = "While an arrow key is held, the figure steps again every so long." },
        { id = "bounds", type = "list", group = "steer", label = "Bounds (x, y, w, h)", help = "The box the figure is kept inside (x, y, w, h)." },
        { id = "goal", type = "list", default = { 680, 220, 80, 100 }, group = "board", label = "The goal (x, y, w, h)", help = "The goal's box (x, y, w, h): reaching it solves the puzzle." },
        { id = "walls", type = "list", group = "board", label = "Walls (boxes)", help = "Walls the figure cannot pass (boxes)." },
        { id = "hazards", type = "list", group = "board", label = "Moving hazards", help = "Hazards (moving on their routes) that touched lose the puzzle." },
        { id = "path", type = "list", group = "board", label = "A path to keep to (points)", help = "A path the figure must keep to (points)." },
        { id = "tolerance", type = "number", default = 20, min = 1, by_level = true, group = "board", label = "Off the path that still counts (points)", help = "How far off the path still counts (points)." },
        { id = "limit_ms", type = "int", default = 0, min = 0, by_level = true, group = "time", label = "Air or time (ms; 0: none)", help = "The air or time there is; running out loses (0: no limit)." },
        { id = "limit_display", type = "choice", default = "bar", choices = { "bar", "number", "none" }, group = "time", label = "The limit shown as", help = "How the limit is shown: a bar, a number, or not at all." },
        { id = "on_hit", type = "choice", default = "reset", choices = LOSE_OUTCOMES, group = "time", label = "After a loss", help = "After a loss: reset, none, leave (the puzzle is left) or wrong (a wrong try)." },
    },
    expand = function(o)
        local sx, sy = point_of(o.start)
        local parts, runners = {}, {}
        local has_path = type(o.path) == "table" and #o.path > 0
        if not has_path then
            local gx, gy, gw, gh = rect_of(o.goal)
            parts[#parts + 1] = { id = "goal", x = gx, y = gy, w = gw, h = gh, color = "green" }
        end
        rect_parts(o.walls, "wall", "slate", parts, "wall")
        hazards_of(o.hazards, parts, runners)
        parts[#parts + 1] = { id = "avatar", x = sx, y = sy, w = o.size, h = o.size, color = "yellow",
            takes = { { take = "key", keys = { left = "left", right = "right", up = "up", down = "down" }, hold_ms = o.hold_ms },
                { take = "steer", mode = o.mode == "follow" and "follow" or "step", step = o.step, speed = o.speed,
                  bounds = o.bounds, blocks = "group:wall", path = has_path and o.path or nil, tolerance = o.tolerance } } }
        limit_clock(o, runners)
        local lose_when = { kind = "touching", part = "avatar", with = "group:hazard" }
        if has_path then
            lose_when = { kind = "any", of = { lose_when, { kind = "values", parts = { avatar = true }, name = "off_path" } } }
        end
        local goals = has_path and { { kind = "values", parts = { avatar = 100 }, name = "progress" } }
            or { { kind = "touching", part = "avatar", with = "goal" } }
        return { parts = parts, runners = runners, goals = goals,
            lose = { when = lose_when, outcome = o.on_hit } }
    end,
})

-- ── drive ───────────────────────────────────────────────────────────────────
-- A vehicle (`vehicle`) on a map seen from above: left and right turn it, up and down speed it up and slow it.
-- `roads` (boxes, drawn as `road:N`): off them it is slowed, stopped, or loses (`off_road`). The `destinations`
-- (`dest:N`) are reached in order. A `chaser` goes along its recorded path (points with times): catching the vehicle
-- loses, and with `race`, so does its getting to its end first. `wind` (x, y) carries the vehicle; `gusts`
-- ({ at_ms, x, y }) change it as time goes. Moving `hazards` as for steer. A time limit (`limit_ms`). A second chance
-- is the kit's own (`second_chance = true`).
-- The answer, for the solver, found by driving (R.solver.play_out): toward the next destination not reached, by way
-- of the roads (from the road the vehicle is on, through where each road meets the next, to one that touches the
-- destination), the heading and speed that carry it there against the wind are chosen each tenth of a second, and a
-- key turns or speeds it toward them, one at a time; slowed as it nears a turn or its destination.
local KEY_CODE = { left = 37, up = 38, right = 39, down = 40 }
local function drive_answer(p)
    if not (R.solver and R.solver.play_out) then return nil end
    local l = live_steer(p, "vehicle")
    if not l then return nil end
    local o = l.o
    local function inside(r, x, y) return x >= r[1] and y >= r[2] and x < r[1] + r[3] and y < r[2] + r[4] end
    local function meet(a, b)
        local x1, y1 = math.max(a[1], b[1]), math.max(a[2], b[2])
        local x2, y2 = math.min(a[1] + a[3], b[1] + b[3]), math.min(a[2] + a[4], b[2] + b[4])
        if x2 <= x1 or y2 <= y1 then return nil end
        return { x1, y1, x2 - x1, y2 - y1 }
    end
    local function middle(r) return r[1] + r[3] / 2, r[2] + r[4] / 2 end
    local function next_point(cx, cy, tx, ty, tbox)
        local roads = o.roads and boxes_of(p, o.roads, "vehicle") or {}
        if #roads == 0 then return tx, ty, true end
        -- (From every road it is on at once, so that where two meet it goes on along the next.)
        local prev, queue, head = {}, {}, 1
        for i, r in ipairs(roads) do
            if inside(r, cx, cy) then prev[i], queue[#queue + 1] = 0, i end
        end
        if #queue == 0 then
            local best, near = math.huge, nil
            for i, r in ipairs(roads) do
                local mx, my = middle(r)
                local d = (mx - cx) ^ 2 + (my - cy) ^ 2
                if d < best then best, near = d, i end
            end
            prev[near], queue[1] = 0, near
        end
        local function ends(i) return meet(roads[i], tbox) ~= nil or inside(roads[i], tx, ty) end
        local last
        while queue[head] do
            local i = queue[head]
            head = head + 1
            if ends(i) then last = i break end
            for j in ipairs(roads) do
                if prev[j] == nil and meet(roads[i], roads[j]) then prev[j] = i queue[#queue + 1] = j end
            end
        end
        if not last then return tx, ty, true end
        if prev[last] == 0 then
            local m = meet(roads[last], tbox)
            if m and not inside(roads[last], tx, ty) then tx, ty = middle(m) end
            return tx, ty, true
        end
        local step = last
        while prev[prev[step]] ~= 0 do step = prev[step] end
        local mx, my = middle(meet(roads[prev[step]], roads[step]))
        return mx, my, false
    end
    local function decide(pp)
        local m = MS(pp)
        local st = m.steer.vehicle
        local x, y, w, h = where_now(pp, "vehicle")
        if not x then return nil end
        local target
        for i = 1, 64 do
            local id = "dest:" .. i
            if not (pp.by_id and pp.by_id[id]) then break end
            if K.get(pp, id, "reached") ~= true then target = id break end
        end
        if not target then return { "wait 100" } end
        local bx, by, bw, bh = box(pp, target)
        local cx, cy = x + w / 2, y + h / 2
        local tx, ty, final = next_point(cx, cy, bx + bw / 2, by + bh / 2, { bx, by, bw, bh })
        local dist = math.sqrt((tx - cx) ^ 2 + (ty - cy) ^ 2)
        local heading, speed = st and st.heading or deg_of(o.heading) or 0, st and st.speed or 0
        local wx, wy = point_of(o.wind)
        wx = tonumber(K.get(pp, "vehicle", "wind_x")) or wx or 0
        wy = tonumber(K.get(pp, "vehicle", "wind_y")) or wy or 0
        local most = o.max_speed or 240
        local want = math.min(most, math.max(o.accel or 40, dist * (final and 3 or 1.5)))
        local gx, gy = 0, 0
        if dist > 0 then gx, gy = (tx - cx) / dist * want, (ty - cy) / dist * want end
        local ax, ay = gx - wx, gy - wy
        local need = math.sqrt(ax * ax + ay * ay)
        local face = (deg(atan2(ax, -ay)) + 360) % 360
        local off = (face - heading + 540) % 360 - 180
        local turn = o.turn or 15
        if math.abs(off) > turn / 2 then
            -- (Facing far from its way: slowed to turn, then turned.)
            if math.abs(off) > 45 and speed > (o.accel or 40) then return { "key " .. KEY_CODE.down, "wait 100" } end
            return { "key " .. (off < 0 and KEY_CODE.left or KEY_CODE.right), "wait 100" }
        end
        local accel = o.accel or 40
        if speed < need - accel / 2 then return { "key " .. KEY_CODE.up, "wait 100" } end
        if speed > need + accel / 2 then return { "key " .. KEY_CODE.down, "wait 100" } end
        return { "wait 100" }
    end
    return R.solver.play_out(p, decide, 900)
end

K.preset("drive", {
    solve = function(p) return drive_answer(p) end,
    about = "A vehicle on a map seen from above, turned and sped up, to destinations in order; roads, a chaser, wind and gusts.",
    player = "Drives the vehicle to each destination.",
    examples = { "a boat sailed to a dock", "a car driven to an address", "a getaway from a chaser" },
    start = { title = "To the harbor", roads = { { 40, 60, 80, 420 }, { 40, 60, 720, 80 } }, off_road = "block", accel = 50 },
    schema = {
        { id = "start", type = "list", default = { 60, 400 }, group = "vehicle", label = "Its place (x, y)", help = "Where the vehicle starts (x, y)." },
        { id = "size", type = "list", default = { 36, 36 }, group = "vehicle", label = "Its size (w, h)", help = "The vehicle's size (w, h)." },
        { id = "heading", type = "number", default = 0, group = "vehicle", label = "Heading as it starts (degrees)", help = "The way it heads as it starts (degrees)." },
        { id = "max_speed", type = "number", default = 200, min = 1, by_level = true, group = "vehicle", label = "Highest speed (points a second)", help = "The highest speed it goes (points a second)." },
        { id = "accel", type = "number", default = 50, min = 1, by_level = true, group = "vehicle", label = "Speed a key", help = "How much a key speeds it up or slows it." },
        { id = "turn", type = "number", default = 45, min = 1, by_level = true, group = "vehicle", label = "Turn a key (degrees)", help = "How far a key turns it (degrees)." },
        { id = "reverse", type = "bool", default = false, group = "vehicle", label = "Goes backward too", help = "It may go backward too." },
        { id = "hold_ms", type = "int", default = 0, min = 0, group = "vehicle", label = "A key held acts again so often (ms; 0: by the system's repeats)",
            help = "While an arrow key is held, it turns or changes speed again every so long." },
        { id = "roads", type = "list", group = "map", label = "Roads (boxes)", help = "The roads (boxes)." },
        { id = "off_road", type = "choice", default = "slow", choices = { "free", "slow", "block", "lose" }, group = "map", label = "Off the roads", help = "free: as on them; slow: slower; block: it cannot leave them; lose: leaving them loses." },
        { id = "destinations", type = "list", default = { { 680, 60, 80, 80 } }, group = "map", label = "Destinations, in order (boxes)", help = "The destinations to reach, in order (boxes)." },
        { id = "hazards", type = "list", group = "map", label = "Moving hazards", help = "Hazards (moving on their routes) that touched lose the puzzle." },
        { id = "chaser", type = "list", group = "chase", label = "A chaser: { path = { {x, y, ms}... }, w, h, race }", help = "A chaser on a recorded path ({ x, y, ms } points); catching the vehicle loses, and with race so does reaching its end first." },
        { id = "wind", type = "list", group = "wind", label = "Wind (x, y points a second)", help = "Wind that carries the vehicle (x, y points a second)." },
        { id = "gusts", type = "list", group = "wind", label = "Wind changes ({ at_ms, x, y })", help = "Changes of the wind in time: { at_ms, x, y }." },
        { id = "limit_ms", type = "int", default = 0, min = 0, by_level = true, group = "time", label = "Time (ms; 0: none)", help = "The time there is; running out loses (0: no limit)." },
        { id = "limit_display", type = "choice", default = "bar", choices = { "bar", "number", "none" }, group = "time", label = "The limit shown as", help = "How the limit is shown: a bar, a number, or not at all." },
        { id = "on_lose", type = "choice", default = "reset", choices = LOSE_OUTCOMES, group = "time", label = "After a loss", help = "After a loss: reset, none, leave (the puzzle is left) or wrong (a wrong try)." },
    },
    expand = function(o)
        local sx, sy = point_of(o.start)
        local w, h = point_of(o.size)
        local parts, runners = {}, {}
        rect_parts(o.roads, "road", "stone", parts)
        local dests = {}
        for i, r in ipairs(type(o.destinations) == "table" and o.destinations or {}) do
            local x, y, dw, dh = rect_of(r)
            parts[#parts + 1] = { id = "dest:" .. i, x = x, y = y, w = dw, h = dh, color = "green", label = r.label or tostring(i),
                looks = { by_reached = { [true] = { color = "teal" } } } }
            dests[#dests + 1] = "dest:" .. i
        end
        hazards_of(o.hazards, parts, runners)
        local lose_any = { { kind = "touching", part = "vehicle", with = "group:hazard" } }
        local c = type(o.chaser) == "table" and o.chaser or nil
        if c and type(c.path) == "table" and #c.path > 0 then
            local cw, ch = c.w or 32, c.h or 32
            local first = c.path[1]
            parts[#parts + 1] = { id = "chaser", x = first[1] or first.x or 0, y = first[2] or first.y or 0, w = cw, h = ch,
                color = c.color or "red", groups = { "chaser" } }
            runners[#runners + 1] = { kind = "mover", id = "chase", parts = "chaser", rule = "script", path = c.path,
                on_arrive = c.race and { { lose = true } } or nil }
            lose_any[#lose_any + 1] = { kind = "touching", part = "vehicle", with = "chaser" }
        end
        local roads = {}
        for i in ipairs(type(o.roads) == "table" and o.roads or {}) do roads[#roads + 1] = "road:" .. i end
        parts[#parts + 1] = { id = "vehicle", x = sx, y = sy, w = w, h = h, color = "yellow", label = "^", spin = true,
            takes = { { take = "key", keys = { left = "left", right = "right", up = "up", down = "down" }, hold_ms = o.hold_ms },
                { take = "steer", mode = "drive", heading = o.heading, max_speed = o.max_speed, accel = o.accel, turn = o.turn,
                  min_speed = o.reverse and -o.max_speed or 0, roads = #roads > 0 and roads or nil, wind = o.wind,
                  off_road = (o.off_road == "lose" or o.off_road == "free") and "free" or o.off_road } } }
        if o.off_road == "lose" and #roads > 0 then
            lose_any[#lose_any + 1] = { kind = "values", parts = { vehicle = true }, name = "off_road" }
        end
        if type(o.gusts) == "table" and #o.gusts > 0 then
            local events = {}
            for _, g in ipairs(o.gusts) do
                events[#events + 1] = { at_ms = g.at_ms or g[1] or 0, part = "vehicle", set = { wind_x = g.x or g[2] or 0, wind_y = g.y or g[3] or 0 } }
            end
            runners[#runners + 1] = { kind = "schedule", id = "gusts", events = events }
        end
        limit_clock(o, runners)
        return { parts = parts, runners = runners,
            goals = { { kind = "touching", part = "vehicle", with = dests, order = true } },
            progress = #dests > 1 and { show = "count", of = "touching" } or nil,
            lose = { when = { kind = "any", of = lose_any }, outcome = o.on_lose } }
    end,
})

-- ── maze_chase ──────────────────────────────────────────────────────────────
-- The player's piece (`player`) is moved through a walled grid by the arrows, their keys, or a click on a place
-- beside it, to an `exit`; `pursuers` (`pursuer:N`, each { at, steps, rule }) come after it. With `turns` (the
-- default) each pursuer takes its `steps` after each of the player's moves, by its `rule`: `horizontal_first` (across
-- toward the player if it can, else up or down), `vertical_first`, or `shortest` (the shortest way). Without turns
-- they chase it in time, a step each `step_ms`. Being caught loses.
local PURSUE_RULES = { "horizontal_first", "vertical_first", "shortest" }

local function pursue_step(p, id, rule, target)
    local at, goal = K.where(p, id), K.where(p, target)
    if not at or not goal or at == goal then return end
    local a, b = K.place(p, at), K.place(p, goal)
    local function try(dir)
        local to = dir and K.step(p, at, dir)
        if to then K.put(p, id, to, { force = true }) return true end
        return false
    end
    if rule == "shortest" or not (a and b and a.row and b.row) then
        local way = K.path(p, at, goal)
        if way and way[2] then K.put(p, id, way[2], { force = true }) end
        return
    end
    local across = (b.col > a.col and "right") or (b.col < a.col and "left") or nil
    local upright = (b.row > a.row and "down") or (b.row < a.row and "up") or nil
    if rule == "vertical_first" then across, upright = upright, across end
    if not try(across) then try(upright) end
end

K.preset("maze_chase", {
    about = "A piece moved through a walled grid to an exit while pursuers step toward it.",
    player = "Moves through the maze to the exit, keeping ahead of the pursuers.",
    examples = { "an escape from guards in a maze", "a mouse fleeing a cat", "a hedge maze with a ghost" },
    start = { title = "Out before it catches you", rows = 3, cols = 5, cell_size = 70, walls = { "1:2:s", "1:3:s", "1:4:s", "1:5:s" }, start = "3:1", exit = { "3:3" }, pursuers = { { at = "1:5" } } },
    schema = board_options("board", {
        { id = "start", type = "text", default = "1:1", group = "board", label = "The player's place (R:C)", help = "The place the player starts on (R:C)." },
        { id = "exit", type = "list", default = { "5:5" }, group = "board", label = "The exits (R:C)", help = "The places that lead out (R:C)." },
        { id = "pursuers", type = "list", default = { { at = "3:3" } }, group = "pursuers", label = "Pursuers ({ at, steps, rule })", help = "The pursuers: { at, steps, rule }." },
        { id = "steps", type = "int", default = 2, min = 1, by_level = true, group = "pursuers", label = "Steps a move", help = "How many steps a pursuer takes a move." },
        { id = "rule", type = "choice", default = "horizontal_first", choices = PURSUE_RULES, group = "pursuers", label = "How a pursuer steps", help = "Which way a pursuer tries first as it steps toward the player." },
        { id = "turns", type = "bool", default = true, group = "pursuers", label = "They move after each of the player's moves", help = "The pursuers move after each of the player's moves; without, they step on in time." },
        { id = "step_ms", type = "int", default = 600, min = 50, by_level = true, group = "pursuers", label = "A step's time (without turns)", help = "How long a pursuer's step takes, without turns." },
        { id = "on_caught", type = "choice", default = "reset", choices = LOSE_OUTCOMES, group = "pursuers", label = "After a loss", help = "After a loss: reset, none, leave (the puzzle is left) or wrong (a wrong try)." },
        { id = "controls", type = "list", group = "controls", label = "Arrows' place (x, y; none: bottom right)", help = "Where the arrow buttons stand (x, y; none: bottom right)." },
        { id = "control_size", type = "int", default = 44, min = 16, group = "controls", label = "An arrow's size", help = "Each arrow button's size." },
    }),
    expand = function(o)
        local pieces = { { id = "player", kind = "player", color = "yellow", at = cid(o.start) } }
        local chasers = {}
        for i, c in ipairs(type(o.pursuers) == "table" and o.pursuers or {}) do
            local at = type(c) == "table" and (c.at or c[1]) or c
            pieces[#pieces + 1] = { id = "pursuer:" .. i, kind = "pursuer", color = (type(c) == "table" and c.color) or "red",
                at = cid(at) }
            chasers[#chasers + 1] = { id = "pursuer:" .. i, steps = type(c) == "table" and c.steps or nil,
                rule = type(c) == "table" and c.rule or nil }
        end
        local layout = {}
        local exits = cids(o.exit)
        for _, e in ipairs(exits) do layout[e] = { color = "green", label = "Exit" } end
        local runners = {}
        if not o.turns then
            runners[1] = { kind = "mover", id = "pursuers", parts = "pursuer:*", space = "steps", rule = "chase", target = "player",
                step_ms = o.step_ms }
        end
        return {
            structures = { grid_of(o, pieces) },
            parts = arrow_parts("go", o.controls, o.control_size),
            takes = { { take = "press", parts = "cell:*" } },
            layout = layout,
            runners = runners,
            goals = { { kind = "touching", part = "player", with = exits } },
            lose = { when = { kind = "touching", part = "pursuer:*", with = "player" }, outcome = o.on_caught },
            maze_play = { kind = "maze_chase", turns = o.turns, chasers = chasers, steps = o.steps, rule = o.rule },
        }
    end,
    enter = function(p)
        local d = play(p)
        bind_walker(p, "player", "go")
        if not d.turns then return end
        K.on(p, "move", function(pp, _, id, data)
            if id ~= "player" or not (data and data.to) or pp.solving then return end
            for _, c in ipairs(d.chasers or {}) do
                for _ = 1, c.steps or d.steps or 2 do
                    if K.where(pp, c.id) == K.where(pp, "player") then break end
                    pursue_step(pp, c.id, c.rule or d.rule, "player")
                end
            end
        end)
    end,
})

-- ── program_path ────────────────────────────────────────────────────────────
-- Commands chosen (`cmd:NAME` buttons; at most `slots`, each command at most `counts[NAME]` times), then run by a
-- figure on a board of text rows (`board`), one a `step_ms`: `forward`, `left`, `right` (turns), `jump` (two places
-- on, over anything but a wall), `light` (lights the light it stands on). Board characters (`legend` changes them):
-- `.` floor, `#` wall, `S` the start, `G` the goal, `L` a light, `P` a pit (falling in fails the run), `B` a
-- barricade (closed until a switch is passed), `W` a switch (opens or shuts every barricade). The run is judged as it
-- ends: every light lit and the figure on the goal (where the board has them). A failed run is a wrong try: the figure
-- goes back, the program stays. `preview` draws the way the program would go; `limit_ms` is a losing timer; `tries`
-- runs lose. Parts: `prog:N` (the program, a click takes a command out), `run`, `undo`, `clear`, `figure`.
local LEGEND = { ["."] = "floor", ["#"] = "wall", S = "start", G = "goal", L = "light", P = "pit", B = "barricade", W = "switch" }
local TILE_COLOR = { floor = "stone", wall = "slate", start = "stone", goal = "green", light = "brass", pit = "night",
    barricade = "brick", switch = "steel" }
local SHORT = { forward = "F", left = "L", right = "R", jump = "J", light = "*" }

local function tile_of(p, cell) return K.get(p, cell, "tile") end

-- One command done on a board (`b`: the board's state, real or a dry run). Returns false and why when the run fails.
local function do_command(p, b, cmd, d)
    local function blocked(cell)
        local t = b.tile(cell)
        if t == "wall" then return true end
        if t == "barricade" and not b.open then return true end
        return false
    end
    local function enter(cell)
        b.at = cell
        b.trail[#b.trail + 1] = cell
        local t = b.tile(cell)
        if t == "pit" then return false, "fell" end
        if t == "switch" then b.open = not b.open end
        if t == "light" and d.light_on == "pass" then b.lit[cell] = true end
        return true
    end
    if cmd == "left" or cmd == "right" then
        b.face = (b.face + (cmd == "left" and -90 or 90)) % 360
        return true
    end
    if cmd == "light" then
        if b.tile(b.at) == "light" then b.lit[b.at] = true end
        return true
    end
    local dir = dir_of(b.face, 90)
    if cmd == "forward" then
        local to = K.step(p, b.at, dir)
        if not to or blocked(to) then
            if d.bump == "fail" then return false, "bumped" end
            return true
        end
        return enter(to)
    end
    if cmd == "jump" then
        local mid = K.step(p, b.at, dir)
        local to = mid and K.step(p, mid, dir)
        if not to or b.tile(mid) == "wall" or blocked(to) then
            if d.bump == "fail" then return false, "bumped" end
            return true
        end
        return enter(to)
    end
    return true
end

local function program_of(p) return MS(p).program or {} end

local function show_program(p)
    local d = play(p)
    local prog = program_of(p)
    for i = 1, d.slots or 8 do
        local c = prog[i]
        K.set(p, "prog:" .. i, "value", c or false)
        K.set(p, "prog:" .. i, "label", c and (d.short[c] or c) or "")
    end
    for _, c in ipairs(d.commands or {}) do
        local n = d.counts and d.counts[c]
        if n then
            local used = 0
            for _, x in ipairs(prog) do if x == c then used = used + 1 end end
            K.set(p, "cmd:" .. c, "count", n - used)
        end
    end
    -- (The preview: the way the program would go, as lines from place to place.)
    local m = MS(p)
    m.extra = {}
    if d.preview and #prog > 0 then
        local b = { at = d.start, face = d.face, open = false, lit = {}, trail = { d.start },
            tile = function(c) return tile_of(p, c) end }
        for _, c in ipairs(prog) do
            if not do_command(p, b, c, d) then break end
        end
        for i = 2, #b.trail do
            if b.trail[i] ~= b.trail[i - 1] then
                m.extra[#m.extra + 1] = K.line_part("preview:" .. (i - 1), b.trail[i - 1], b.trail[i], d.preview_color or R.theme.mark, 4)
            end
        end
    end
end

local function restore_board(p)
    local d = play(p)
    local m = MS(p)
    m.board = { at = d.start, face = d.face, open = false, lit = {}, trail = { d.start },
        tile = function(c) return tile_of(p, c) end }
    m.running = nil
    if K.where(p, "figure") ~= d.start then K.put(p, "figure", d.start, { force = true, quiet = false }) end
    K.set(p, "figure", "facing", letter_of(d.face))
    K.set(p, "figure", "label", ARROW_OF[d.face] or "^")
    for _, c in ipairs(d.lights or {}) do
        K.set(p, c, "on", 0)
        p.unlight(c)
    end
    for _, c in ipairs(d.barricades or {}) do K.set(p, c, "open", 0) end
end

-- The answer, for the solver: the shortest program (tried as the figure runs it, every command offered within its
-- count and the slots) that lights every light and ends on the goal; each command clicked into the program, then Run
-- and the run waited out. No such program: none.
local function program_answer(p)
    local d = play(p)
    if not d.start then return nil end
    local goal
    for _, g in ipairs(type(p.make.goals) == "table" and p.make.goals or {}) do
        if type(g) == "table" and g.kind == "touching" and g.part == "figure" then goal = g.with end
    end
    local function key_of(b, used)
        local lit = {}
        for _, l in ipairs(d.lights or {}) do lit[#lit + 1] = b.lit[l] and "1" or "0" end
        local u = {}
        for _, c in ipairs(d.commands or {}) do u[#u + 1] = tostring(used[c] or 0) end
        return table.concat({ b.at, b.face, tostring(b.open), table.concat(lit), table.concat(u, ",") }, "|")
    end
    local function done(b)
        for _, l in ipairs(d.lights or {}) do if not b.lit[l] then return false end end
        return goal == nil or b.at == goal
    end
    local function copy_board(b)
        local lit = {}
        for k, v in pairs(b.lit) do lit[k] = v end
        return { at = b.at, face = b.face, open = b.open, lit = lit, trail = {}, tile = b.tile }
    end
    local root = { b = { at = d.start, face = d.face, open = false, lit = {}, trail = {}, tile = function(c) return tile_of(p, c) end },
        prog = {}, used = {} }
    local queue, head, seen = { root }, 1, { [key_of(root.b, root.used)] = true }
    local found
    while head <= #queue and head <= 20000 do
        local node = queue[head]
        head = head + 1
        if done(node.b) and #node.prog > 0 then found = node break end
        if #node.prog < (d.slots or 8) then
            for _, c in ipairs(d.commands or {}) do
                local limit = d.counts and tonumber(d.counts[c])
                if not limit or (node.used[c] or 0) < limit then
                    local b = copy_board(node.b)
                    local ok = do_command(p, b, c, d)
                    if ok then
                        local used = {}
                        for k, v in pairs(node.used) do used[k] = v end
                        used[c] = (used[c] or 0) + 1
                        local k = key_of(b, used)
                        if not seen[k] then
                            seen[k] = true
                            local prog = {}
                            for i, x in ipairs(node.prog) do prog[i] = x end
                            prog[#prog + 1] = c
                            queue[#queue + 1] = { b = b, prog = prog, used = used }
                        end
                    end
                end
            end
        end
    end
    if not found then return nil end
    local out = {}
    if #program_of(p) > 0 and K.solve_target("clear") then out[#out + 1] = "click puzzle:clear" end
    for _, c in ipairs(found.prog) do out[#out + 1] = "click puzzle:cmd:" .. c end
    out[#out + 1] = "click puzzle:run"
    out[#out + 1] = "wait " .. ((#found.prog + 2) * (tonumber(d.step_ms) or 400) + 600)
    return out
end

K.preset("program_path", {
    solve = function(p) return program_answer(p) end,
    about = "Commands chosen, then run by a figure across a board of lights, pits, barricades and switches.",
    player = "Lines up commands, then runs them.",
    examples = { "a robot programmed to cross a room", "a toy given a list of moves", "a turtle drawing a route" },
    start = { title = "Light the lamp, reach the goal", preview = true },
    schema = {
        { id = "board", type = "grid", by_level = true, group = "board", label = "The board (text rows)",
          default = { "S.L.", ".#..", "..PG" }, help = "The board as text rows, a character a place (see legend)." },
        { id = "legend", type = "list", group = "board", label = "What each character is", help = "What each character of the board is (start, light, wall, pit, switch, barricade, goal)." },
        { id = "cell_size", type = "int", default = 64, min = 8, group = "board", label = "A place's size", help = "Each place's size." },
        { id = "x", type = "int", group = "board", label = "Left (none: centered)", help = "The board's left edge (none: centered)." },
        { id = "y", type = "int", default = 90, group = "board", label = "Top", help = "The board's top." },
        { id = "facing", type = "text", default = "E", group = "board", label = "The figure faces as it starts", help = "The way the figure faces as it starts (N, E, S or W)." },
        { id = "commands", type = "list", default = { "forward", "left", "right", "light" }, group = "program", label = "The commands offered", help = "The commands the player may line up." },
        { id = "labels", type = "list", group = "program", label = "Each command's button label", help = "Each command's button label." },
        { id = "counts", type = "list", group = "program", label = "How many of each command", help = "How many of each command may be used." },
        { id = "slots", type = "int", default = 8, min = 1, max = 32, by_level = true, group = "program", label = "Commands in a program", help = "How many commands a program holds." },
        { id = "step_ms", type = "int", default = 400, min = 50, by_level = true, group = "program", label = "A command runs so long (ms)", help = "How long each command takes as the program runs." },
        { id = "light_on", type = "choice", default = "command", choices = { "command", "pass" }, group = "program",
          label = "A light lit by the light command, or by passing", help = "command: a light is lit by the light command on it; pass: by passing over it." },
        { id = "bump", type = "choice", default = "stop", choices = { "stop", "fail" }, group = "program",
          label = "A step into a wall: stands, or fails", help = "stop: a step into a wall stands still; fail: it fails the run." },
        { id = "preview", type = "bool", default = false, group = "program", label = "The way shown before running", help = "The way the program will go is drawn before it runs." },
        { id = "fail_text", type = "text", group = "program", label = "Said as a run fails", help = "What is said as a run fails." },
        { id = "limit_ms", type = "int", default = 0, min = 0, by_level = true, group = "lose", label = "Time (ms; 0: none)", help = "The time there is; running out loses (0: no limit)." },
        { id = "limit_display", type = "choice", default = "bar", choices = { "bar", "number", "none" }, group = "lose", label = "The limit shown as", help = "How the limit is shown: a bar, a number, or not at all." },
        { id = "tries", type = "int", default = 0, min = 0, by_level = true, group = "lose", label = "Failed runs that lose (0: none)", help = "So many failed runs lose the puzzle (0: never)." },
    },
    expand = function(o)
        local legend = {}
        for k, v in pairs(LEGEND) do legend[k] = v end
        for k, v in pairs(type(o.legend) == "table" and o.legend or {}) do legend[k] = v end
        local rows = type(o.board) == "table" and o.board or {}
        local nrows, ncols = #rows, 0
        for _, r in ipairs(rows) do ncols = math.max(ncols, #r) end
        local layout, start, lights, barricades, goal = {}, nil, {}, {}, nil
        for r, line in ipairs(rows) do
            for c = 1, ncols do
                local ch = line:sub(c, c)
                local tile = legend[ch] or "floor"
                local id = "cell:" .. r .. ":" .. c
                local entry = { values = { tile = tile }, color = TILE_COLOR[tile] }
                if tile == "light" then
                    entry.values.on = 0
                    entry.looks = { by_on = { [1] = { color = "yellow" } } }
                    lights[#lights + 1] = id
                elseif tile == "barricade" then
                    entry.values.open = 0
                    entry.looks = { by_open = { [1] = { color = "stone" } } }
                    barricades[#barricades + 1] = id
                elseif tile == "start" then start = id
                elseif tile == "goal" then goal = id
                end
                layout[id] = entry
            end
        end
        start = start or "cell:1:1"
        local face = deg_of(o.facing) or 90
        local size = o.cell_size
        local parts = {}
        local cmds = type(o.commands) == "table" and o.commands or {}
        local labels = type(o.labels) == "table" and o.labels or {}
        local short = {}
        for k, v in pairs(SHORT) do short[k] = v end
        local a = R.area
        local row1, row2, right = a.h - 190, a.h - 140, a.w - 300
        for i, c in ipairs(cmds) do
            parts[#parts + 1] = { id = "cmd:" .. c, x = 40 + (i - 1) * 110, y = row1, w = 100, h = 40, look_kind = "button_face",
                label = labels[c] or (c:sub(1, 1):upper() .. c:sub(2)), takes = { "press" } }
            short[c] = short[c] or c:sub(1, 1):upper()
        end
        for i = 1, o.slots do
            parts[#parts + 1] = { id = "prog:" .. i, x = 40 + (i - 1) * 46, y = row2, w = 40, h = 40, color = R.theme.raised, text_color = R.theme.text,
                size = R.theme.text_body, label = "", takes = { "press" } }
        end
        parts[#parts + 1] = { id = "run", x = right, y = row1, w = 120, h = 40, look_kind = "button_face", label = "Run", takes = { "press" } }
        parts[#parts + 1] = { id = "undo", x = right, y = row2, w = 56, h = 40, look_kind = "button_face", label = "Undo", takes = { "press" } }
        parts[#parts + 1] = { id = "clear", x = right + 64, y = row2, w = 56, h = 40, look_kind = "button_face", label = "Clear", takes = { "press" } }
        local goals = {}
        if #lights > 0 then
            local want = {}
            for _, l in ipairs(lights) do want[l] = 1 end
            goals[#goals + 1] = { kind = "values", parts = want, name = "on" }
        end
        if goal then goals[#goals + 1] = { kind = "touching", part = "figure", with = goal } end
        local runners = {}
        limit_clock(o, runners)
        return {
            structures = { { kind = "grid", rows = nrows, cols = ncols, cell_size = size, x = o.x, y = o.y, capacity = 0,
                pieces = { { id = "figure", kind = "figure", color = "yellow", label = ARROW_OF[snap(face, 90)] or ">", at = start,
                    values = { facing = letter_of(face) } } } } },
            parts = parts,
            layout = layout,
            runners = runners,
            goals = goals,
            check = "on:ran",
            lose = (o.tries or 0) > 0 and { tries = o.tries } or nil,
            maze_play = { kind = "program_path", start = start, face = snap(face, 90), commands = cmds, short = short,
                counts = type(o.counts) == "table" and o.counts or nil, slots = o.slots, step_ms = o.step_ms, light_on = o.light_on,
                bump = o.bump, preview = o.preview, lights = lights, barricades = barricades, fail_text = o.fail_text },
        }
    end,
    enter = function(p)
        local d = play(p)
        local m = MS(p)
        m.program = {}
        restore_board(p)
        show_program(p)
        K.on(p, "press", function(pp, _, id)
            if not id or m.running or pp.solving then return end
            local prog = m.program
            local cmd = id:match("^cmd:(.+)$")
            if cmd then
                local n = d.counts and d.counts[cmd]
                local used = 0
                for _, x in ipairs(prog) do if x == cmd then used = used + 1 end end
                if #prog < (d.slots or 8) and (n == nil or used < n) then prog[#prog + 1] = cmd end
            elseif id == "undo" then
                prog[#prog] = nil
            elseif id == "clear" then
                m.program = {}
            elseif id:match("^prog:%d+$") then
                local i = tonumber(id:match("(%d+)$"))
                if prog[i] then table.remove(prog, i) end
            elseif id == "run" and #prog > 0 then
                restore_board(pp)
                m.running = { i = 0, t = 0 }
            end
            show_program(pp)
        end)
        K.on(p, "wrong", function(pp)
            restore_board(pp)
        end)
    end,
    tick = function(p, ms)
        local d = play(p)
        local m = MS(p)
        local run = m.running
        if not run or p.solving then return end
        run.t = run.t + ms
        while m.running == run and run.t >= (d.step_ms or 400) do
            run.t = run.t - (d.step_ms or 400)
            run.i = run.i + 1
            local cmd = m.program[run.i]
            local b = m.board
            local ok, why = do_command(p, b, cmd, d)
            if b.at ~= K.where(p, "figure") then K.put(p, "figure", b.at, { force = true }) end
            K.set(p, "figure", "facing", letter_of(b.face))
            K.set(p, "figure", "label", ARROW_OF[b.face] or "^")
            for _, c in ipairs(d.lights or {}) do
                if b.lit[c] then
                    K.set(p, c, "on", 1)
                    p.light(c)
                end
            end
            for _, c in ipairs(d.barricades or {}) do K.set(p, c, "open", b.open and 1 or 0) end
            if not ok then
                m.running = nil
                if why == "fell" then K.emit(p, "fell", "figure", { at = b.at }) end
                K.wrong(p, d.fail_text)
                return
            end
            if run.i >= #m.program then
                m.running = nil
                K.emit(p, "ran", "figure", { at = b.at })
                return
            end
        end
    end,
    reset = function(p)
        MS(p).program = {}
        restore_board(p)
        show_program(p)
    end,
})

-- ── stealth ─────────────────────────────────────────────────────────────────
-- The player's figure (`player`) gets past watchers (`watcher:N`, each { at, route, facing, step_ms, wait_ms } on a
-- grid, or { x, y, w, h, route = points, speed, facing } in points) to the `exit`, staying out of their sight (the
-- goal `seen`; drawn as `sight:watcher:N`). Hiding places (`hides`: places, or boxes `hide:N`) hide it while it is on
-- them. On a grid (`space = "grid"`) it walks by the arrows, their keys, or a click beside it; walls and `#` places
-- stop it and the sight. In points it is steered by the keys (`step` points a press), stopped by `walls` (boxes,
-- `wall:N`), which also stop the sight. Being seen loses.
-- For the solver's search: the player's steps (the arrows' clicks on a grid, the arrow keys in points) and a wait of a
-- watcher's step; its states told apart by where the player and each watcher are and the way each watcher faces;
-- nearer the exit the shorter the player's way there.
local function stealth_moves(p, targets)
    local out = {}
    if play(p).space == "points" then
        for _, code in ipairs({ 37, 38, 39, 40 }) do out[#out + 1] = { "key " .. code } end
    else
        for _, t in ipairs(targets or {}) do
            if tostring(t.key):match("^puzzle:go:") then out[#out + 1] = { "click " .. t.key } end
        end
    end
    local wait = 300
    for _, r in ipairs(p.make and p.make.runners or {}) do
        if type(r) == "table" and (r.step_ms or 0) > 0 then wait = math.min(wait, r.step_ms) end
    end
    out[#out + 1] = { "wait " .. wait }
    return out
end
local function stealth_spot(p, id)
    if play(p).space == "points" then
        local x, y = where_now(p, id)
        return x and (math.floor(x / 5) .. "," .. math.floor(y / 5)) or "-"
    end
    return tostring(K.where(p, id) or "-")
end
local function stealth_state(p)
    local out = { stealth_spot(p, "player") }
    for _, w in ipairs(sel(p, "group:watcher")) do
        out[#out + 1] = stealth_spot(p, w) .. "/" .. tostring(K.get(p, w, "facing") or "")
    end
    return table.concat(out, ";")
end
local function stealth_near(p)
    if play(p).space == "points" then
        local x, y, w, h = where_now(p, "player")
        local ex, ey, ew, eh = box(p, "exit")
        if not (x and ex) then return nil end
        local d = math.sqrt((x + w / 2 - ex - ew / 2) ^ 2 + (y + h / 2 - ey - eh / 2) ^ 2)
        return 1 / (1 + d / 20)
    end
    local at = K.where(p, "player")
    local best
    for _, goal in ipairs(p.make and p.make.goals or {}) do
        for _, e in ipairs(type(goal.with) == "table" and goal.with or { goal.with }) do
            local way = at and K.path(p, at, e)
            if way and (not best or #way < best) then best = #way end
        end
    end
    if not best then return nil end
    return 1 / best
end

-- The answer, for the solver, in points: the player walked straight toward the exit by its keys, the longer way
-- across first (R.solver.play_out); none on a grid (searched, for the watchers' timing).
local function stealth_answer(p)
    if play(p).space ~= "points" or not (R.solver and R.solver.play_out) then return nil end
    local function decide(pp)
        local x, y, w, h = where_now(pp, "player")
        local ex, ey, ew, eh = box(pp, "exit")
        if not (x and ex) then return nil end
        local dx, dy = ex + ew / 2 - (x + w / 2), ey + eh / 2 - (y + h / 2)
        if math.abs(dx) < 4 and math.abs(dy) < 4 then return { "wait 100" } end
        local code
        if math.abs(dx) >= math.abs(dy) then code = dx > 0 and 39 or 37 else code = dy > 0 and 40 or 38 end
        return { "key " .. code, "wait 50" }
    end
    return R.solver.play_out(p, decide, 300)
end

K.preset("stealth", {
    solve = function(p) return stealth_answer(p) end,
    solve_moves = stealth_moves,
    solve_state = stealth_state,
    solve_near = stealth_near,
    about = "Watchers with sight beams on routes, on a grid or in points; the player moves between hiding spots when a patrol comes.",
    player = "Moves from cover to cover without being seen.",
    examples = { "sneaking past a guard", "slipping by a searchlight", "hiding from a patrol in a hallway" },
    start = { title = "Past the guard", start = { "1:1" }, exit = { "5:5" }, range = 2, watchers = { { at = "3:5", route = { "3:5", "3:1" } } } },
    schema = board_options("board", {
        { id = "space", type = "choice", default = "grid", choices = { "grid", "points" }, group = "board", label = "Moved in", help = "grid: place to place; points: freely, a step a key." },
        { id = "start", type = "list", default = { "1:1" }, group = "board", label = "The player's place (R:C, or x, y)", help = "Where the player starts: R:C on a grid, or x, y in points." },
        { id = "exit", type = "list", default = { "5:5" }, group = "board", label = "The exit (R:C, or x, y, w, h)", help = "The exit: R:C on a grid, or a box in points." },
        { id = "hides", type = "list", group = "board", label = "Hiding places (R:C, or boxes)", help = "Hiding places where the player cannot be seen: R:C, or boxes." },
        { id = "blocks", type = "list", group = "board", label = "Places that stop sight and steps (R:C)", help = "Places that stop both sight and steps (R:C)." },
        { id = "walls_points", type = "list", group = "board", label = "Walls in points (boxes)", help = "Walls in points (boxes), which stop sight and steps." },
        { id = "watchers", type = "list", default = { { at = "3:5", route = { "3:5", "3:1" } } }, group = "watchers", label = "Watchers ({ at, route } on a grid; { x, y, w, h, facing, route } in points)", help = "The watchers and their routes." },
        { id = "range", type = "number", default = 2, min = 0, by_level = true, group = "watchers", label = "Sight (places, or points)", help = "How far a watcher sees: in places on a grid, or in points." },
        { id = "cone", type = "number", default = 60, min = 0, max = 360, by_level = true, group = "watchers", label = "Sight cone (degrees, in points)", help = "How wide a watcher's sight is, in degrees (in points)." },
        { id = "step_ms", type = "int", default = 500, min = 50, by_level = true, group = "watchers", label = "A watcher's step (ms)", help = "How long a watcher's step takes along its route." },
        { id = "speed", type = "number", default = 80, min = 1, by_level = true, group = "watchers", label = "Speed in points", help = "How fast watchers move in points (points a second)." },
        { id = "show_sight", type = "bool", default = true, group = "watchers", label = "Sight shown", help = "The watchers' sight is drawn." },
        { id = "size", type = "int", default = 30, min = 4, group = "player", label = "The player's size in points", help = "The player's size in points." },
        { id = "step", type = "number", default = 20, min = 1, by_level = true, group = "player", label = "A key's step in points", help = "How far a key steps the player in points." },
        { id = "on_seen", type = "choice", default = "reset", choices = LOSE_OUTCOMES, group = "player", label = "After a loss", help = "After being seen: reset, none, leave (the puzzle is left) or wrong (a wrong try)." },
        { id = "controls", type = "list", group = "controls", label = "Arrows' place (x, y; none: bottom right)", help = "Where the arrow buttons stand (x, y; none: bottom right)." },
        { id = "control_size", type = "int", default = 44, min = 16, group = "controls", label = "An arrow's size", help = "Each arrow button's size." },
    }),
    expand = function(o)
        local parts, runners, layout, structures = {}, {}, {}, {}
        local watchers = type(o.watchers) == "table" and o.watchers or {}
        local facings = {}
        local exit_with, hide_sel
        if o.space == "points" then
            local sx, sy = point_of(o.start)
            local ex, ey, ew, eh = rect_of(o.exit)
            parts[#parts + 1] = { id = "exit", x = ex, y = ey, w = ew, h = eh, color = "green", label = "Exit" }
            rect_parts(o.walls_points, "wall", "slate", parts, "wall")
            rect_parts(o.hides, "hide", "teal", parts, "hide")
            for i, w in ipairs(watchers) do
                local id = "watcher:" .. i
                parts[#parts + 1] = { id = id, x = w.x or 0, y = w.y or 0, w = w.w or 30, h = w.h or 30, color = w.color or "red",
                    groups = { "watcher" } }
                facings[id] = w.facing
                if w.route then
                    runners[#runners + 1] = { kind = "mover", id = "patrol:" .. i, parts = id, rule = "route", route = w.route,
                        loop = w.loop or "pingpong", speed = w.speed or o.speed, wait_ms = w.wait_ms }
                end
            end
            parts[#parts + 1] = { id = "player", x = sx, y = sy, w = o.size, h = o.size, color = "yellow",
                takes = { { take = "key", keys = { left = "left", right = "right", up = "up", down = "down" } },
                    { take = "steer", mode = "step", step = o.step, blocks = "group:wall" } } }
            exit_with, hide_sel = "exit", "group:hide"
        else
            local pieces = { { id = "player", kind = "player", color = "yellow", at = cid(o.start[1] or o.start) } }
            for i, w in ipairs(watchers) do
                local id = "watcher:" .. i
                pieces[#pieces + 1] = { id = id, kind = "watcher", color = w.color or "red", at = cid(w.at), groups = { "watcher" } }
                facings[id] = w.facing
                if w.route then
                    runners[#runners + 1] = { kind = "mover", id = "patrol:" .. i, parts = id, space = "steps", rule = "route",
                        route = cids(w.route), loop = w.loop or "pingpong", step_ms = w.step_ms or o.step_ms, wait_ms = w.wait_ms }
                end
            end
            structures[1] = grid_of(o, pieces)
            exit_with = cids(o.exit)
            for _, e in ipairs(exit_with) do layout[e] = { color = "green", label = "Exit" } end
            local hides = cids(o.hides)
            for _, h in ipairs(hides) do layout[h] = { color = "teal", label = "Hide" } end
            for _, b in ipairs(cids(o.blocks)) do layout[b] = { color = "slate", values = { tile = "#" } } end
            hide_sel = hides
            local arrows = arrow_parts("go", o.controls, o.control_size)
            for _, a in ipairs(arrows) do parts[#parts + 1] = a end
        end
        return {
            structures = structures,
            parts = parts,
            takes = o.space ~= "points" and { { take = "press", parts = "cell:*" } } or nil,
            layout = layout,
            runners = runners,
            goals = { { kind = "touching", part = "player", with = exit_with } },
            lose = { when = { kind = "seen", part = "player", watchers = "group:watcher", range = o.range, cone = o.cone,
                facings = facings, hide = hide_sel, blockers = o.space == "points" and "group:wall" or nil, show = o.show_sight },
                outcome = o.on_seen },
            maze_play = { kind = "stealth", space = o.space },
        }
    end,
    enter = function(p)
        if play(p).space ~= "points" then bind_walker(p, "player", "go", { "#", "wall" }) end
    end,
})

-- ── fp_maze ─────────────────────────────────────────────────────────────────
-- A maze walked place by place in a first-person view (`view`, the look `fp_view`): the walker's place and facing
-- on a walled grid (`maze`), drawn as a corridor `depth` places deep, or as the picture `views["R:C:F"]` names (F one
-- of N, E, S, W); a sign `signs["R:C:F"]` is read on the wall ahead. `fp:forward`, `fp:left`, `fp:right` and
-- `fp:back` (turn about) walk and turn, by their arrow keys too. Reaching an `exit` solves it; a wrong way (`outs`)
-- leads out: back to the start with a wrong try (`on_out = "start"`), or the puzzle left, or lost. With `show_map`
-- the grid is drawn too, the walker on it. `switches["R:C:F"]`: a switch on the wall ahead there, worked by `fp:use`,
-- opens and shuts walls (`open`, `close`: "R:C:D", D one of N, E, S, W); `pushers["R:C"]`: a place that carries the
-- walker on to another (`to`, turned to `facing`).
-- With `over = "scenes"` the maze is walked over the game's own scenes instead (a scene puzzle, G6): a scene a place,
-- built from the same options; the puzzle hands over to it as it opens, declaring it under the puzzle's id unless it
-- was declared before (a game that saves inside it declares it as it loads: neo.scene_puzzle(id,
-- R.kit.fp_maze_scenes(options))).

-- A scene puzzle's definition (G6's grid form) from fp_maze's options.
function K.fp_maze_scenes(o)
    local out = {}
    for k, v in pairs(type(o) == "table" and o or {}) do out[k] = v end
    local rows, cols, walls = o.rows, o.cols, o.walls
    if type(o.maze) == "table" and #o.maze >= 3 then
        rows = math.floor((#o.maze - 1) / 2)
        cols = math.floor((#tostring(o.maze[1]) - 1) / 2)
        walls = o.maze
    end
    out.maze, out.over, out.view, out.depth, out.wall_color, out.show_map, out.controls = nil, nil, nil, nil, nil, nil, nil
    out.x, out.y, out.cell_size, out.id = nil, nil, nil, nil
    out.grid = { rows = rows, cols = cols, walls = walls, holes = o.holes }
    out.rows, out.cols, out.walls, out.holes = rows, cols, walls, nil
    return out
end

-- A wall of the board ("R:C:D") put up or taken down between that place and the next that way; what it was before.
K.add_event("switched")
K.add_event("pushed")
local FP_SIDES = { N = "up", E = "right", S = "down", W = "left" }
local function fp_wall(p, spec, wall)
    local r, c, side = tostring(spec):match("^(%d+):(%d+):(%a)$")
    local dir = side and FP_SIDES[side:upper()]
    if not dir then return nil end
    local a = "cell:" .. r .. ":" .. c
    local b = K.step(p, a, dir, 1, { walls = true })
    local A, B = K.place(p, a), b and K.place(p, b)
    if not (A and B) then return nil end
    local was
    for _, pair in ipairs({ { A, b }, { B, a } }) do
        for _, e in ipairs(pair[1].adj or {}) do
            if e.to == pair[2] then
                if was == nil then was = e.wall == true end
                e.wall = wall or nil
            end
        end
    end
    return was
end

-- The switch on the wall ahead worked: its walls opened and shut (a second use puts them back, unless toggle = false).
local function fp_use(p, d)
    local at = K.where(p, "walker")
    local key = at and (tostring(at):gsub("^[^:]+:", "") .. ":" .. (letter_of(deg_of(K.get(p, "walker", "facing")) or 180) or "S"))
    local sw = key and type(d.switches) == "table" and d.switches[key]
    if type(sw) ~= "table" then return end
    local on = K.get(p, "view", "switch:" .. key) == true
    if on and sw.toggle == false then return end
    local function apply(list, wall)
        for _, spec in ipairs(type(list) == "table" and list or { list }) do
            local was = fp_wall(p, spec, wall)
            if was ~= nil then
                local walls = p.state.fp_walls
                walls[#walls + 1] = { spec = spec, was = was }
            end
        end
    end
    apply(sw.open, on)
    apply(sw.close, not on)
    K.set(p, "view", "switch:" .. key, not on)
    K.emit(p, "switched", "walker", { switch = key, on = not on })
    if sw.sound then neo.sound(sw.sound) end
    if sw.flag then S.flags[sw.flag] = not on or nil end
    if sw.say then neo.say("player", sw.say) end
end

-- A pusher stepped on carries the walker on (a chain of them, up to eight).
local function fp_pushed(p, d, at)
    local n = 0
    while at and type(d.pushers) == "table" and n < 8 do
        local ps = d.pushers[(tostring(at):gsub("^[^:]+:", ""))]
        if type(ps) ~= "table" or not ps.to then break end
        local to = cid(ps.to)
        K.put(p, "walker", to, { force = true })
        if ps.facing then
            K.set(p, "walker", "facing", ps.facing)
            K.set(p, "walker", "label", ARROW_OF[deg_of(ps.facing) or 180])
        end
        K.emit(p, "pushed", "walker", { from = at, to = to })
        if ps.say then neo.say("player", ps.say) end
        at, n = to, n + 1
    end
    return at
end

K.preset("fp_maze", {
    about = "A maze walked scene by scene in first person, read from signs; switches and pushers; a wrong way leads out.",
    player = "Walks the maze, turning at each junction, to the way out.",
    examples = { "a hedge maze", "catacombs walked by their signs", "a cave's tunnels" },
    start = { title = "The hedge maze", maze = { "+-+-+-+", "|   | |", "+ +-+ +", "|     |", "+-+ +-+", "|     |", "+-+-+-+" }, start = "1:1", facing = "S", exit = { "3:2" } },
    schema = board_options("maze", {
        { id = "start", type = "text", default = "1:1", group = "maze", label = "The start (R:C)", help = "The place the walk starts at (R:C)." },
        { id = "facing", type = "choice", default = "S", choices = { "N", "E", "S", "W" }, group = "maze", label = "Facing as it starts", help = "The way it faces as it starts." },
        { id = "exit", type = "list", default = { "5:5" }, group = "maze", label = "The ways out (R:C)", help = "The places that are the way out (R:C)." },
        { id = "outs", type = "list", group = "maze", label = "Wrong ways that lead out (R:C)", help = "Wrong ways that lead out of the maze (R:C)." },
        { id = "on_out", type = "choice", default = "start", choices = { "start", "leave", "lose" }, group = "maze", label = "A wrong way out", help = "start: back at the start; leave: the puzzle is left; lose: it is lost." },
        { id = "out_text", type = "text", group = "maze", label = "Said as a wrong way leads out", help = "What is said as a wrong way leads out." },
        { id = "views", type = "list", group = "view", label = "Pictures by place and facing (R:C:F)", help = "A picture for each place and facing (R:C:F), in place of the drawn view." },
        { id = "signs", type = "list", group = "view", label = "Signs by place and facing (R:C:F)", help = "Signs read at a place and facing (R:C:F)." },
        { id = "view", type = "list", group = "view", label = "The view's box (none: 480 by 300 in the middle)", help = "The view's box (none: 480 by 300 in the middle)." },
        { id = "depth", type = "int", default = 3, min = 1, max = 8, group = "view", label = "Places seen ahead", help = "How many places ahead the drawn view shows." },
        { id = "wall_color", type = "list", group = "view", label = "The walls' color", help = "The color the drawn walls are in." },
        { id = "show_map", type = "bool", default = false, group = "view", label = "A map shown", help = "A small map of the maze is shown." },
        { id = "controls", type = "list", group = "controls", label = "Buttons' place (x, y; none: under the view)", help = "Where the walk buttons stand (x, y; none: under the view)." },
        { id = "over", type = "choice", default = "puzzle", choices = { "puzzle", "scenes" }, group = "maze",
          label = "Walked in the puzzle, or over the game's scenes", help = "puzzle: walked inside the puzzle's view; scenes: walked over the game's own scenes, a scene a place (a scene puzzle)." },
        { id = "switches", type = "list", group = "mechanisms",
            label = "Switches by place and facing (R:C:F = { open, close, toggle, label, say, flag, sound })",
            help = "A switch on the wall ahead at that place and facing; fp:use works it: the walls `open` lists open and those `close` lists shut (each R:C:D, D one of N, E, S, W); with toggle (the default) a second use puts them back. Walked in the puzzle only." },
        { id = "pushers", type = "list", group = "mechanisms", label = "Pushers by place (R:C = { to, facing, say })",
            help = "A place that carries the walker on to `to` (R:C), turned to `facing` when given, as it steps there." },
        { id = "use_label", type = "text", group = "mechanisms", label = "The Use button's label", help = "The label of the Use button that works a switch." },
    }),
    expand = function(o)
        local g = grid_of(o, { { id = "walker", kind = "walker", color = "yellow", at = cid(o.start),
            label = ARROW_OF[deg_of(o.facing) or 180], values = { facing = o.facing } } })
        if not o.show_map then
            g.x, g.y = g.x or 0, g.y or 0
            g.cell_size = math.min(o.cell_size, 8)
        end
        local vx, vy, vw, vh = rect_of(o.view)
        if not vx then vx, vy, vw, vh = math.floor((R.area.w - 480) / 2), 70, 480, 300 end
        local cx, cy = point_of(o.controls)
        if not cx then cx, cy = math.floor(vx + vw / 2 - 140), vy + vh + 12 end
        local function b(id, x, key, label)
            return { id = "fp:" .. id, x = cx + x, y = cy, w = 64, h = 40, look_kind = "button_face", label = label,
                takes = { "press", { take = "key", keys = { [key] = "press" } } } }
        end
        local layout = {}
        if not o.show_map then
            layout["cell:*"] = { hidden = true }
            layout.walker = { hidden = true }
        end
        local parts = { { id = "view", x = vx, y = vy, w = vw, h = vh, look_kind = "fp_view", fp_walker = "walker",
                fp_views = o.views, fp_signs = o.signs, fp_depth = o.depth, fp_exits = cids(o.exit), color = o.wall_color,
                fp_switches = o.switches },
            b("left", 0, "left", "icon:left"), b("forward", 72, "up", "icon:up"), b("right", 144, "right", "icon:right"),
            b("back", 216, "down", "icon:down") }
        if type(o.switches) == "table" and next(o.switches) then
            parts[#parts + 1] = { id = "fp:use", x = cx + 288, y = cy, w = 80, h = 40, look_kind = "button_face",
                label = o.use_label or (type(R.manifest.texts) == "table" and R.manifest.texts.use) or "Use", takes = { "press" } }
        end
        return {
            structures = { g },
            parts = parts,
            layout = layout,
            goals = { { kind = "touching", part = "walker", with = cids(o.exit) } },
            maze_play = { kind = "fp_maze", start = cid(o.start), facing = o.facing, outs = cids(o.outs), on_out = o.on_out,
                out_text = o.out_text, over = o.over, switches = o.switches, pushers = o.pushers,
                scenes = o.over == "scenes" and K.fp_maze_scenes({ maze = o.maze, rows = o.rows, cols = o.cols, walls = o.walls,
                    holes = o.holes, start = o.start, facing = o.facing, exit = o.exit, outs = o.outs, on_out = o.on_out,
                    out_text = o.out_text, views = o.views, signs = o.signs }) or nil },
        }
    end,
    enter = function(p)
        local d = play(p)
        if d.over == "scenes" then
            local id = p.def.id or "fp_maze"
            local h = K.scene_puzzle and (K.scene_puzzle(id) or K.scene_puzzle(id, d.scenes))
            if h then
                neo.puzzle.close()
                h:go()
                return
            end
            R.log("kit: fp_maze " .. id .. ": no scene puzzles in this runtime; walked in the puzzle")
        end
        p.state.fp_walls = {}
        K.on(p, "press", function(pp, _, id)
            if not id or pp.solving then return end
            local what = id:match("^fp:(%a+)$")
            if not what then return end
            if what == "use" then
                fp_use(pp, d)
                return
            end
            local face = deg_of(K.get(pp, "walker", "facing")) or 180
            if what == "left" or what == "right" or what == "back" then
                face = (face + (what == "left" and -90 or what == "right" and 90 or 180)) % 360
                K.set(pp, "walker", "facing", letter_of(face))
                K.set(pp, "walker", "label", ARROW_OF[face])
                return
            end
            local at = walk(pp, "walker", dir_of(face, 90))
            at = fp_pushed(pp, d, at)
            if at and in_list(d.outs, at) then
                K.emit(pp, "out", "walker", { at = at })
                if d.on_out == "leave" then pp.leave()
                elseif d.on_out == "lose" then K.lose(pp)
                else
                    K.put(pp, "walker", d.start, { force = true })
                    K.set(pp, "walker", "facing", d.facing)
                    K.set(pp, "walker", "label", ARROW_OF[deg_of(d.facing) or 180])
                    K.wrong(pp, d.out_text)
                end
            end
        end)
    end,
    reset = function(p)
        local d = play(p)
        for _, w in ipairs(p.state.fp_walls or {}) do fp_wall(p, w.spec, w.was) end
        p.state.fp_walls = {}
        for key in pairs(type(d.switches) == "table" and d.switches or {}) do K.set(p, "view", "switch:" .. key, nil) end
    end,
})

-- (The view: nested boxes, one a place ahead; a wall on a side where no way leads off, the wall ahead where the
-- corridor ends; an exit ahead shows light.)
local SIDE = { up = { "left", "right" }, right = { "up", "down" }, down = { "right", "left" }, left = { "down", "up" } }

K.register("look", "fp_view", {
    draw = function(p, part, look, on, x, y, w, h)
        local at = K.where(p, part.fp_walker or "walker")
        local face = deg_of(K.get(p, part.fp_walker or "walker", "facing")) or 180
        local letter = letter_of(face) or "S"
        local key = at and (tostring(at):gsub("^[^:]+:", "") .. ":" .. letter)
        neo.draw.fill(x, y, w, h, { 20, 20, 28 })
        local pic = key and type(part.fp_views) == "table" and part.fp_views[key]
        if not (pic and neo.draw.picture(pic, x, y, w, h)) and at then
            local wall = look.color or { 120, 110, 95 }
            local dir = dir_of(face, 90)
            local function box_at(i)
                local f = 1 / (1 + 0.9 * i)
                local bw, bh = w * f, h * f
                return x + (w - bw) / 2, y + (h - bh) / 2, bw, bh
            end
            local cell = at
            for i = 0, (part.fp_depth or 3) - 1 do
                local x1, y1, w1, h1 = box_at(i)
                local x2, y2, w2, h2 = box_at(i + 1)
                local shade = math.max(40, 255 - i * 50) / 255
                local c = type(wall) == "table" and { math.floor(wall[1] * shade), math.floor(wall[2] * shade), math.floor(wall[3] * shade) } or wall
                local l, r = SIDE[dir][1], SIDE[dir][2]
                if not K.step(p, cell, l) then
                    neo.draw.poly({ x1, y1, x2, y2, x2, y2 + h2, x1, y1 + h1 }, c, true)
                else
                    neo.draw.fill(x1, y2, x2 - x1, h2, { math.floor(30 * shade), math.floor(30 * shade), math.floor(36 * shade) })
                end
                if not K.step(p, cell, r) then
                    neo.draw.poly({ x1 + w1, y1, x2 + w2, y2, x2 + w2, y2 + h2, x1 + w1, y1 + h1 }, c, true)
                else
                    neo.draw.fill(x2 + w2, y2, x1 + w1 - x2 - w2, h2, { math.floor(30 * shade), math.floor(30 * shade), math.floor(36 * shade) })
                end
                neo.draw.line(x1, y1, x2, y2, "black", 1)
                neo.draw.line(x1 + w1, y1, x2 + w2, y2, "black", 1)
                neo.draw.line(x1, y1 + h1, x2, y2 + h2, "black", 1)
                neo.draw.line(x1 + w1, y1 + h1, x2 + w2, y2 + h2, "black", 1)
                local nxt = K.step(p, cell, dir)
                if not nxt then
                    neo.draw.fill(x2, y2, w2, h2, c)
                    break
                end
                if in_list(part.fp_exits, nxt) then
                    neo.draw.fill(x2, y2, w2, h2, { 250, 240, 200 })
                    break
                end
                cell = nxt
            end
        end
        local sw = key and type(part.fp_switches) == "table" and part.fp_switches[key]
        if type(sw) == "table" then
            local on = K.get(p, "view", "switch:" .. key) == true
            neo.draw.fill(x + w / 2 - 14, y + h / 2 - 20, 28, 40, on and { 90, 200, 90 } or { 150, 120, 60 })
            neo.draw.frame(x + w / 2 - 14, y + h / 2 - 20, 28, 40, "black", 2)
        end
        local sign = key and type(part.fp_signs) == "table" and part.fp_signs[key]
        if sign then
            neo.draw.fill(x + w / 2 - 90, y + 20, 180, 36, { 70, 50, 30 })
            neo.draw.text(tostring(sign), x + w / 2 - 90, y + 20, 180, 36, R.theme.text_body, "white", 0, true)
        end
        neo.draw.frame(x, y, w, h, "black", 2)
    end,
})

-- ── dig ─────────────────────────────────────────────────────────────────────
-- A dig grid with hidden spots (`spots`, R:C; `find` of them to find). By `mode`:
--   "click"   a click on a place digs it
--   "walk"    a digger (`digger`) starts at `start`; `bear:N`, `bear:E`... choose a bearing (4 or 8, `bearings`),
--             `pace` walks one place that way, `dig` digs under it, `back` returns it to the start: paces and
--             bearings from a landmark (the clue the puzzle's prompt gives).
-- A place dug shows `ground` = "dug" (or "found" on a spot). A miss piles sand on a neighbor (`pile`: "none", "next"
-- the way `pile_dir` points, "random"); a place with sand (`sand`, a count) must be cleared, a dig a pile, before it
-- can be dug. `marks` (R:C to a label) are landmarks. `digs` (0: any) is how many digs there are before the puzzle
-- is lost (the readout `digs` counts them down). `needs` names what must be held to dig (item:ID, tool:KIND).
local BEARINGS4 = { "N", "E", "S", "W" }
local BEARINGS8 = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" }

local function dig_at(p, cell)
    local d = play(p)
    local m = MS(p)
    if not is_place(p, cell) or p.solving then return end
    local sand = tonumber(K.get(p, cell, "sand")) or 0
    local ground = K.get(p, cell, "ground")
    if sand <= 0 and (ground == "dug" or ground == "found") then return end
    m.digs = (m.digs or 0) + 1
    if (d.digs or 0) > 0 then K.set(p, "digs", "value", math.max(0, d.digs - m.digs)) end
    if sand > 0 then
        sand = sand - 1
        K.set(p, cell, "sand", sand)
        K.set(p, cell, "label", sand > 0 and tostring(sand) or nil)
        if sand == 0 then K.set(p, cell, "ground", "plain") end
        K.emit(p, "dug", cell, { cleared = true })
        return
    end
    if in_list(d.spots, cell) then
        K.set(p, cell, "ground", "found")
        K.set(p, cell, "found", 1)
        K.emit(p, "found", cell, {})
        return
    end
    K.set(p, cell, "ground", "dug")
    K.emit(p, "dug", cell, { miss = true })
    if d.pile == "none" then return end
    local ways = {}
    if d.pile == "random" then
        for _, w in ipairs({ "up", "right", "down", "left" }) do ways[#ways + 1] = w end
        K.shuffle(ways)
    else
        ways = { dir_of(d.pile_dir, 90) or "right", "right", "down", "left", "up" }
    end
    for _, w in ipairs(ways) do
        local n = K.step(p, cell, w)
        if n and K.get(p, n, "ground") ~= "found" then
            local s = (tonumber(K.get(p, n, "sand")) or 0) + (d.sand or 1)
            K.set(p, n, "sand", s)
            K.set(p, n, "ground", "sand")
            K.set(p, n, "label", tostring(s))
            return
        end
    end
end

-- The answer, for the solver, with a digger walked: for each spot still hidden, as many found as are wanted, the
-- digger paced there from where it stands (rows first, then columns, a bearing chosen for each) and dug. A spot
-- under sand, or the other mode: none (the solver clicks the places).
local function dig_answer(p)
    local d = play(p)
    if d.mode ~= "walk" then return nil end
    local at = K.where(p, "digger")
    local r, c = tostring(at or ""):match("^cell:(%d+):(%d+)$")
    r, c = tonumber(r), tonumber(c)
    if not r then return nil end
    local out, need = {}, (d.find or 0) > 0 and d.find or #(d.spots or {})
    local bearing = K.get(p, "digger", "bearing") or "N"
    for _, spot in ipairs(d.spots or {}) do
        if need <= 0 then break end
        if K.get(p, spot, "found") ~= 1 then
            local r2, c2 = tostring(spot):match("^cell:(%d+):(%d+)$")
            r2, c2 = tonumber(r2), tonumber(c2)
            if not r2 then return nil end
            for _, leg in ipairs({ { r2 - r, "S", "N" }, { c2 - c, "E", "W" } }) do
                if leg[1] ~= 0 then
                    local b = leg[1] > 0 and leg[2] or leg[3]
                    if b ~= bearing then out[#out + 1] = "click puzzle:bear:" .. b bearing = b end
                    for _ = 1, math.abs(leg[1]) do out[#out + 1] = "click puzzle:pace" end
                end
            end
            out[#out + 1] = "click puzzle:dig"
            out[#out + 1] = "wait 100"
            r, c, need = r2, c2, need - 1
        end
    end
    return #out > 0 and out or nil
end

K.preset("dig", {
    solve = function(p) return dig_answer(p) end,
    about = "Digging spots worked out from paces and bearings from a start, or from clues; digs that pile sand on a neighbor; a hidden spot.",
    player = "Paces out the clues and digs in the right spot.",
    examples = { "treasure dug from paces and bearings", "a beach dug from a map's clues", "a garden plot found from a riddle" },
    start = { title = "Where X marks the spot", rows = 4, cols = 4, spots = { "3:2" } },
    schema = {
        { id = "rows", type = "int", default = 5, min = 1, by_level = true, group = "ground", label = "Rows", help = "How many rows of ground." },
        { id = "cols", type = "int", default = 5, min = 1, by_level = true, group = "ground", label = "Columns", help = "How many columns of ground." },
        { id = "cell_size", type = "int", default = 56, min = 8, group = "ground", label = "A place's size", help = "Each place's size." },
        { id = "x", type = "int", group = "ground", label = "Left (none: centered)", help = "The ground's left edge (none: centered)." },
        { id = "y", type = "int", group = "ground", label = "Top (none: centered)", help = "The ground's top (none: centered)." },
        { id = "spots", type = "list", default = { "3:3" }, by_level = true, group = "ground", label = "Hidden spots (R:C)", help = "The hidden spots to dig up (R:C)." },
        { id = "find", type = "int", default = 0, min = 0, group = "ground", label = "How many to find (0: all)", help = "How many spots must be found (0: all)." },
        { id = "marks", type = "list", group = "ground", label = "Landmarks (R:C to a label)", help = "Landmarks shown on the ground: R:C to a label." },
        { id = "mode", type = "choice", default = "click", choices = { "click", "walk" }, group = "dig", label = "Dug by", help = "click: a click on a place digs it; walk: the digger is walked by paces and bearings, then digs." },
        { id = "start", type = "text", default = "1:1", group = "dig", label = "Where the digger starts (R:C)", help = "Where the digger starts (R:C)." },
        { id = "bearings", type = "choice", default = 4, choices = { 4, 8 }, group = "dig", label = "Bearings (4 or 8)", help = "The bearings the digger may walk: the 4 compass points, or 8 with the corners between." },
        { id = "pile", type = "choice", default = "none", choices = { "none", "next", "random" }, group = "dig",
          label = "Where a miss's sand goes", help = "Where a miss's sand goes: none; next (onto the place beside it, by pile_dir); random (onto a place beside it by chance)." },
        { id = "pile_dir", type = "text", default = "E", group = "dig", label = "The way sand is thrown (next)", help = "The way the sand is thrown (pile next): N, E, S or W." },
        { id = "sand", type = "int", default = 1, min = 1, group = "dig", label = "Digs to clear a pile", help = "How many digs clear a pile of sand." },
        { id = "digs", type = "int", default = 0, min = 0, by_level = true, group = "dig", label = "Digs allowed (0: any)", help = "How many digs are allowed (0: any number)." },
        { id = "needs", type = "text", group = "dig", label = "Needs held to dig (item:ID, tool:KIND)", help = "What must be held to dig: item:ID or tool:KIND." },
        { id = "on_lose", type = "choice", default = "reset", choices = LOSE_OUTCOMES, group = "dig", label = "After a loss", help = "After a loss: reset, none, leave (the puzzle is left) or wrong (a wrong try)." },
    },
    expand = function(o)
        local spots = cids(o.spots)
        local find = (o.find or 0) > 0 and o.find or #spots
        local layout = { ["cell:*"] = { color = "sand", values = { ground = "plain", found = 0 },
            looks = { by_ground = { dug = { color = "wood" }, found = { color = "yellow", label = "X" }, sand = { color = "brass" } } } } }
        for k, label in pairs(type(o.marks) == "table" and o.marks or {}) do
            layout[cid(k)] = { label = tostring(label) }
        end
        local parts, pieces, takes = {}, nil, nil
        if o.mode == "walk" then
            pieces = { { id = "digger", kind = "digger", color = "yellow", at = cid(o.start), values = { bearing = "N" } } }
            local list = o.bearings == 8 and BEARINGS8 or BEARINGS4
            local row = R.area.h - 150
            for i, b in ipairs(list) do
                parts[#parts + 1] = { id = "bear:" .. b, x = 40 + (i - 1) * 54, y = row, w = 48, h = 36, color = R.theme.control,
                    text_color = R.theme.control_text, size = R.theme.text_body, label = b, takes = { "press" },
                    looks = { by_chosen = { [1] = { color = R.theme.mark, text_color = R.theme.accent_text } } } }
            end
            local bx = 40 + #list * 54 + 20
            parts[#parts + 1] = { id = "pace", x = bx, y = row, w = 80, h = 36, look_kind = "button_face", label = "Pace", takes = { "press" } }
            parts[#parts + 1] = { id = "dig", x = bx + 90, y = row, w = 80, h = 36, look_kind = "button_face", label = "Dig",
                takes = { { take = "press", needs = o.needs } } }
            parts[#parts + 1] = { id = "back", x = bx + 180, y = row, w = 80, h = 36, look_kind = "button_face", label = "Back", takes = { "press" } }
        else
            takes = { { take = "press", parts = "cell:*", needs = o.needs } }
        end
        if (o.digs or 0) > 0 then
            parts[#parts + 1] = { id = "digs", x = 20, y = 90, w = 90, h = 32, color = "slate", value = o.digs, show = "value" }
        end
        return {
            structures = { { kind = "grid", rows = o.rows, cols = o.cols, cell_size = o.cell_size, x = o.x, y = o.y, capacity = 0,
                pieces = pieces } },
            parts = parts,
            takes = takes,
            layout = layout,
            goals = { { kind = "counts", groups = { { select = "cell:*", count = find } }, of = { value = 1, name = "found" } } },
            maze_play = { kind = "dig", mode = o.mode, spots = spots, find = find, start = cid(o.start), pile = o.pile,
                pile_dir = o.pile_dir, sand = o.sand, digs = o.digs, on_lose = o.on_lose, bearings = o.bearings },
        }
    end,
    enter = function(p)
        local d = play(p)
        MS(p).digs = 0
        if d.mode == "walk" then K.set(p, "bear:N", "chosen", 1) end
        K.on(p, "press", function(pp, _, id)
            if not id or pp.solving then return end
            if d.mode ~= "walk" then
                if is_place(pp, id) then dig_at(pp, id) end
                return
            end
            local b = id:match("^bear:(%a+)$")
            if b then
                for _, x in ipairs(d.bearings == 8 and BEARINGS8 or BEARINGS4) do K.set(pp, "bear:" .. x, "chosen", x == b and 1 or 0) end
                K.set(pp, "digger", "bearing", b)
            elseif id == "pace" then
                local at = K.where(pp, "digger")
                local to = at and K.step(pp, at, dir_of(K.get(pp, "digger", "bearing") or "N", 45))
                if to then K.put(pp, "digger", to) end
            elseif id == "back" then
                K.put(pp, "digger", d.start, { force = true })
            elseif id == "dig" then
                dig_at(pp, K.where(pp, "digger"))
            end
        end)
    end,
    tick = function(p)
        local d = play(p)
        if (d.digs or 0) > 0 and (MS(p).digs or 0) >= d.digs and not p.solving then
            MS(p).digs = 0
            if d.on_lose == "reset" or d.on_lose == nil then K.lose(p)
            else K.lose(p, function(pp) K.run_outcome(pp, d.on_lose) end) end
        end
    end,
    reset = function(p)
        MS(p).digs = 0
        local d = play(p)
        if d.mode == "walk" then
            for _, x in ipairs(d.bearings == 8 and BEARINGS8 or BEARINGS4) do K.set(p, "bear:" .. x, "chosen", x == "N" and 1 or 0) end
        end
    end,
})
end
