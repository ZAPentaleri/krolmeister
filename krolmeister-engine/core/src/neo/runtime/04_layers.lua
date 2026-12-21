-- Part of the Krolmeister Project (2019-2026).
-- ── layers: scenes and puzzles drawn as a stack, bottom to top ──────────────────
-- A scene (with its facings and close-ups) and a puzzle are each drawn as an ordered stack of layers. A layer has
-- an `id` and a `name`, and holds what is drawn on it: its own `picture` (fitted to the scene's part, or at `rect`; a sprite's at `frame`),
-- `color` (a fill over the scene's part), `draw(d)` (the maker's own drawing, with neo.draw), a scene's click places
-- (`places`) or a puzzle's parts (a part's `layer`), and layers of its own (`layers`: a group). Each layer is drawn
-- with `visible` (false hides it), `when` (a function: shown while it gives true), `opacity` (0 to 1), `blend`
-- (normal, multiply, screen, add, overlay, darken, lighten), `offset = {x, y}` and `warp` (as a picture's, over the
-- scene's part). A layer with any of these (or a group with them) is drawn on a surface of its own first and then
-- laid onto what is under it, so a group is flattened, then blended. Clicks go to the topmost place or part under
-- the pointer through the visible layers; a layer with `clickthrough = true` is drawn but takes no clicks, and one
-- with `blocks = true` takes every click over the scene's part, so that nothing under it is hit.
--
-- Every stack has two layers of its own, put at its bottom unless the maker's list places them: a scene's
-- `backdrop` (its picture or sketch) and `places` (its click places); a puzzle's `backdrop` (its picture or color)
-- and `parts` (the kit's parts). Listing one of them by id (`{ id = "places", opacity = 0.8 }`) places it and gives
-- it those settings.
--
-- Scripts change a layer as the game goes (kept in saves): neo.layer(id[, owner]) gives a handle with :show(),
-- :hide(), :fade(opacity, ms), :move(x, y[, ms]), :set{visible, opacity, x, y, warp}, :visible() and :opacity(). The owner
-- is a scene's id, or "puzzle:" and a puzzle's id; without one, the puzzle open if it has such a layer, else the
-- scene now.

-- What drawing and clicks inside the layers now are moved by, innermost last: offsets and warps.
R.layer_moves = {}

-- The plane's map taking the unit square's corners to a quadrilateral's (top left, top right, bottom right, bottom
-- left), as the engine warps pictures: {m1 ... m8}, x = (m1 u + m2 v + m3) / (m7 u + m8 v + 1), y likewise with m4..m6.
function R.projection(q)
    local x0, y0, x1, y1, x2, y2, x3, y3 = q[1], q[2], q[3], q[4], q[5], q[6], q[7], q[8]
    local sx, sy = x0 - x1 + x2 - x3, y0 - y1 + y2 - y3
    local g, h = 0, 0
    if math.abs(sx) > 1e-9 or math.abs(sy) > 1e-9 then
        local dx1, dx2, dy1, dy2 = x1 - x2, x3 - x2, y1 - y2, y3 - y2
        local den = dx1 * dy2 - dx2 * dy1
        if math.abs(den) < 1e-12 then return nil end
        g = (sx * dy2 - dx2 * sy) / den
        h = (dx1 * sy - sx * dy1) / den
    end
    return { x1 - x0 + g * x1, x3 - x0 + h * x3, x0, y1 - y0 + g * y1, y3 - y0 + h * y3, y0, g, h }
end

-- A point of a layer moved as the layer is drawn: by its warp (over the area), then by its offset.
local function moved_point(m, x, y)
    if m.map then
        local u, v = (x - m.area.x) / m.area.w, (y - m.area.y) / m.area.h
        local k = m.map
        local w = k[7] * u + k[8] * v + 1
        if math.abs(w) > 1e-12 then x, y = (k[1] * u + k[2] * v + k[3]) / w, (k[4] * u + k[5] * v + k[6]) / w end
    end
    return x + m.dx, y + m.dy
end

-- A click target listed inside moved layers: moved with them (a warped one becomes the quadrilateral it is drawn as).
function R.move_target(t)
    if #R.layer_moves == 0 then return t end
    local warped = false
    for _, m in ipairs(R.layer_moves) do warped = warped or m.map ~= nil end
    if warped and not t.poly then
        t.poly = { t.x, t.y, t.x + t.w, t.y, t.x + t.w, t.y + t.h, t.x, t.y + t.h }
    end
    for i = #R.layer_moves, 1, -1 do
        local m = R.layer_moves[i]
        if t.poly then
            for k = 1, #t.poly, 2 do t.poly[k], t.poly[k + 1] = moved_point(m, t.poly[k], t.poly[k + 1]) end
        else
            t.x, t.y = t.x + m.dx, t.y + m.dy
        end
    end
    if t.poly then
        -- (A box around the polygon, for what reads a target's place.)
        local l, tp, r, b = 1e9, 1e9, -1e9, -1e9
        for k = 1, #t.poly, 2 do
            l, r = math.min(l, t.poly[k]), math.max(r, t.poly[k])
            tp, b = math.min(tp, t.poly[k + 1]), math.max(b, t.poly[k + 1])
        end
        t.x, t.y, t.w, t.h = l, tp, r - l, b - tp
    end
    return t
end

-- ── a layer's state as the game changes it ──
local function layer_state(owner, id, make)
    S.layers = S.layers or {}
    local mine = S.layers[owner]
    if not mine then
        if not make then return nil end
        mine = {}
        S.layers[owner] = mine
    end
    local st = mine[id]
    if not st and make then
        st = {}
        mine[id] = st
    end
    return st
end

local function find_layer(list, id)
    for _, L in ipairs(type(list) == "table" and list or {}) do
        if L.id == id then return L end
        local inner = find_layer(L.layers, id)
        if inner then return inner end
    end
    return nil
end

-- The owner a layer's id belongs to, when a script names none: the puzzle open, if it has that layer, else the
-- scene now.
local function owner_of(id)
    local p = R.puzzle
    if p and (id == "backdrop" or id == "parts" or find_layer(p.def.layers, id)) then return "puzzle:" .. (p.def.id or p.kind) end
    return S.scene
end

local function animate(owner, id, field, to, ms)
    S.layer_moves = S.layer_moves or {}
    for i = #S.layer_moves, 1, -1 do
        local a = S.layer_moves[i]
        if a.owner == owner and a.id == id and a.field == field then table.remove(S.layer_moves, i) end
    end
    local st = layer_state(owner, id, true)
    if not ms or ms <= 0 then
        st[field] = to
        return
    end
    local from = st[field]
    if from == nil then
        local holder = R.D.scenes[owner] or (R.puzzle and R.puzzle.def) or nil
        local L = holder and find_layer(holder.layers, id) or nil
        if field == "opacity" then from = L and L.opacity or 1
        elseif field == "x" then from = L and L.offset and L.offset[1] or 0
        else from = L and L.offset and L.offset[2] or 0 end
    end
    S.layer_moves[#S.layer_moves + 1] = { owner = owner, id = id, field = field, from = from, to = to, ms = ms, at = 0 }
end

function neo.layer(id, owner)
    owner = owner or owner_of(id)
    local h = {}
    function h:show() layer_state(owner, id, true).visible = true return h end
    function h:hide() layer_state(owner, id, true).visible = false return h end
    function h:fade(to, ms)
        local st = layer_state(owner, id, true)
        if (to or 0) > 0 then st.visible = true end
        animate(owner, id, "opacity", to or 0, ms)
        return h
    end
    function h:move(x, y, ms)
        animate(owner, id, "x", x or 0, ms)
        animate(owner, id, "y", y or 0, ms)
        return h
    end
    function h:set(t)
        local st = layer_state(owner, id, true)
        for k, v in pairs(type(t) == "table" and t or {}) do st[k] = v end
        return h
    end
    function h:visible()
        local st = layer_state(owner, id, false)
        if st and st.visible ~= nil then return st.visible end
        return true
    end
    function h:opacity()
        local st = layer_state(owner, id, false)
        return st and st.opacity or 1
    end
    return h
end

-- Fades and moves of layers going on, advanced with the game's time.
function R.advance_layers(ms)
    local list = S.layer_moves
    if not list or #list == 0 then return end
    for i = #list, 1, -1 do
        local a = list[i]
        a.at = a.at + ms
        local k = math.min(1, a.at / a.ms)
        layer_state(a.owner, a.id, true)[a.field] = a.from + (a.to - a.from) * k
        if k >= 1 then table.remove(list, i) end
    end
end

-- ── drawing a stack ──
-- The stack's layers bottom to top: the default ones (by id) at the bottom where the maker's list does not have them.
function R.layer_stack(list, defaults)
    local out = {}
    for _, id in ipairs(defaults) do
        if not find_layer(list, id) then out[#out + 1] = { id = id } end
    end
    for _, L in ipairs(type(list) == "table" and list or {}) do out[#out + 1] = L end
    return out
end

-- Draws one layer (and those it holds) for an owner: `content(L)` draws what the layer itself holds.
function R.draw_layer(owner, L, content)
    local st = (L.id and layer_state(owner, L.id, false)) or {}
    local visible = st.visible
    if visible == nil then visible = R.value(L.visible) ~= false end
    if not visible then return end
    if L.when and not R.value(L.when, L) then return end
    local opacity = st.opacity or L.opacity or 1
    if opacity <= 0 then return end
    local a = R.area
    local dx = st.x or (type(L.offset) == "table" and (L.offset[1] or L.offset.x)) or 0
    local dy = st.y or (type(L.offset) == "table" and (L.offset[2] or L.offset.y)) or 0
    local blend = L.blend or "normal"
    local warp = st.warp or L.warp
    local corners = warp and R.warp_corners(a.x, a.y, a.w, a.h, warp, a.x, a.y) or nil
    local own = opacity < 1 or blend ~= "normal" or dx ~= 0 or dy ~= 0 or corners ~= nil
    local first = #R.targets + 1
    if own then
        host.layer_begin()
        R.layer_moves[#R.layer_moves + 1] = { dx = dx, dy = dy, map = corners and R.projection(corners) or nil, area = a }
    end
    content(L)
    if type(L.layers) == "table" then
        for _, inner in ipairs(L.layers) do R.draw_layer(owner, inner, content) end
    end
    if own then
        table.remove(R.layer_moves)
        local op = math.floor(math.min(1, opacity) * 255 + 0.5)
        if corners then
            for i = 1, 8, 2 do corners[i], corners[i + 1] = corners[i] + dx, corners[i + 1] + dy end
            host.layer_end(op, blend, 0, 0, corners, a.x, a.y, a.w, a.h)
        else
            host.layer_end(op, blend, dx, dy)
        end
    end
    if L.clickthrough then
        for i = #R.targets, first, -1 do R.targets[i] = nil end
    end
    if L.blocks then R.blocker("layer:" .. tostring(L.id), a.x, a.y, a.w, a.h) end
end

-- What every layer holds of its own, in a scene or a puzzle: its picture, its color, the maker's drawing.
function R.layer_own(L)
    local a = R.area
    if L.color then R.fill(a.x, a.y, a.w, a.h, R.value(L.color, L)) end
    local pic = R.value(L.picture, L)
    if pic then
        local r = type(L.rect) == "table" and L.rect or nil
        local o = { frame = L.frame, src = L.src }
        if r then R.picture(pic, a.x + r[1], a.y + r[2], r[3], r[4], o)
        else R.picture(pic, a.x, a.y, a.w, a.h, o) end
    end
    if type(L.draw) == "function" then R.run(L.draw, neo.draw, L) end
end
