-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: structures (grids, graphs, slots, stacks, tracks, trays, the hand, pages) ───
-- A `make` definition's `structures` is a list of structures, each { kind = ..., id = ..., ... }. A structure makes
-- places, and every place is a container: pieces (parts that move) sit in places. Places and pieces are parts, with
-- ids the layout, looks and takes name:
--   grid     cell:R:C (a free grid: cell:N)      graph   node:N, its links link:A:B
--   slots    slot:N      stack   stack:N         track   track:N
--   tray     tray        hand    hand            pages   tab:NAME (one per page)
--   pieces   piece:N, or the id given
-- A structure's `prefix` replaces the first word of its ids (a second grid: prefix = "b" gives b:R:C).
-- Places carry the values row, col and index; pieces carry pos (the place they are in), kind, value, size, color,
-- label, angle and count as given.
do
local K = R.kit

-- ── a puzzle's structures ───────────────────────────────────────────────────
-- p.kit.struct: list (the structures in order), by (by id), place (a place's facts by its id), order (every place
-- id in order), where (a piece's place), inside (a place's pieces, bottom first), pieces (a piece's own fields),
-- piece_order, start (where each piece began), sources, page (each pages structure's page shown), scroll (a tray's
-- first piece shown), hand (the hand's place id).
local function T(p) return p.kit and p.kit.struct end

local function copy(t)
    local out = {}
    for k, v in pairs(type(t) == "table" and t or {}) do out[k] = v end
    return out
end

local function as_list(v)
    if v == nil then return nil end
    if type(v) == "table" then return v end
    return { v }
end

local function has(list, x)
    for _, v in ipairs(list or {}) do if v == x then return true end end
    return false
end

-- A place added to a structure (for a structure kind's `places`): its facts are id, x, y, w, h and any more.
function K.add_place(p, st, id, info)
    local t = T(p)
    if t.place[id] then
        R.log("kit: the place " .. id .. " is made twice; the second is left out")
        return nil
    end
    info.id, info.structure, info.kind = id, st.id, st.kind
    info.index = info.index or (#st.places + 1)
    info.cx = info.cx or (info.x + info.w / 2)
    info.cy = info.cy or (info.y + info.h / 2)
    info.page = info.page or st.spec.page
    if info.accepts == nil then info.accepts = st.spec.accepts end
    if info.capacity == nil then
        if st.spec.capacity ~= nil then info.capacity = st.spec.capacity else info.capacity = st.entry.capacity end
    end
    if info.capacity == 0 then info.capacity = nil end
    info.adj = {}
    st.places[#st.places + 1] = id
    t.place[id] = info
    t.order[#t.order + 1] = id
    t.inside[id] = {}
    return info
end

-- A way from one place to another: { dir, wall, diag, length, link }; both ways unless one_way.
function K.add_link(p, a, b, fields, one_way)
    local t = T(p)
    local A, B = t.place[a], t.place[b]
    if not A or not B then return end
    local function add(from, to, dir)
        local e = copy(fields)
        e.to, e.dir = to, dir
        e.length = e.length or 1
        from.adj[#from.adj + 1] = e
    end
    add(A, b, fields and fields.dir)
    if not one_way then add(B, a, fields and fields.back) end
end

-- ── geometry ────────────────────────────────────────────────────────────────
local function area() return R.area or { w = 800, h = 520 } end

local function inside_poly(poly, x, y)
    local n = #poly / 2
    local hit = false
    local j = n
    for i = 1, n do
        local xi, yi, xj, yj = poly[2 * i - 1], poly[2 * i], poly[2 * j - 1], poly[2 * j]
        if (yi > y) ~= (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi then hit = not hit end
        j = i
    end
    return hit
end

local function bounds(poly)
    local x1, y1, x2, y2 = 1e9, 1e9, -1e9, -1e9
    for i = 1, #poly, 2 do
        x1, x2 = math.min(x1, poly[i]), math.max(x2, poly[i])
        y1, y2 = math.min(y1, poly[i + 1]), math.max(y2, poly[i + 1])
    end
    return math.floor(x1), math.floor(y1), math.ceil(x2 - x1), math.ceil(y2 - y1)
end

-- A row of n boxes w x h with `gap` between, from x, y (or centered), across (dir "row") or down ("column").
local function row_of(spec, n, w, h)
    local gap = spec.gap or 12
    local across = spec.dir ~= "column"
    local total = across and (n * w + (n - 1) * gap) or (n * h + (n - 1) * gap)
    local a = area()
    local x = spec.x or (across and math.floor((a.w - total) / 2) or math.floor((a.w - w) / 2))
    local y = spec.y or (across and math.floor((a.h - h) / 2) or math.floor((a.h - total) / 2))
    local out = {}
    for i = 1, n do
        local d = (i - 1) * ((across and w or h) + gap)
        out[i] = { x = across and (x + d) or x, y = across and y or (y + d), w = w, h = h }
    end
    return out
end

-- A list of boxes given ({ x, y, w, h } or { rect = {...} }), with w, h defaults.
local function given_boxes(list, w, h)
    local out = {}
    for i, b in ipairs(list) do
        local r = type(b.rect) == "table" and b.rect or b
        out[i] = { x = r.x or r[1] or 0, y = r.y or r[2] or 0, w = r.w or r[3] or w, h = r.h or r[4] or h, src = b }
    end
    return out
end

local function cell_wh(spec, dw, dh)
    local w = spec.cell_w or spec.cell_size or dw
    local h = spec.cell_h or spec.cell_size or dh or w
    return w, h
end

-- "R:C" or "cell:R:C" (any prefix) to row and column.
local function rc(text)
    if type(text) == "table" then return text[1], text[2] end
    local r, c = tostring(text):match("(%d+):(%d+)$")
    return tonumber(r), tonumber(c)
end

-- ── grids ───────────────────────────────────────────────────────────────────
local SQUARE_DIRS = {
    { "up", -1, 0, "down" }, { "down", 1, 0, "up" }, { "left", 0, -1, "right" }, { "right", 0, 1, "left" },
}
local DIAG_DIRS = {
    { "up_left", -1, -1, "down_right" }, { "up_right", -1, 1, "down_left" },
    { "down_left", 1, -1, "up_right" }, { "down_right", 1, 1, "up_left" },
}

-- Walls between cells: a list of pairs ({ "1:1", "1:2" }) or sides ("R:C:n|e|s|w"), or a picture in text rows:
-- 2 * rows + 1 lines, where "-" on an even line is a wall above or below a cell and "|" on an odd line is a wall
-- beside one (cell C's middle is column 2C of its line, counted from 1 at the left edge "+").
local SIDE = { n = { -1, 0 }, s = { 1, 0 }, w = { 0, -1 }, e = { 0, 1 } }
local function wall_key(r1, c1, r2, c2)
    local a, b = r1 .. ":" .. c1, r2 .. ":" .. c2
    if a > b then a, b = b, a end
    return a .. "|" .. b
end
local function walls_of(spec)
    local out = {}
    local w = spec.walls
    if type(w) == "string" then
        local lines = {}
        for l in (w .. "\n"):gmatch("([^\n]*)\n") do lines[#lines + 1] = l end
        w = lines
    end
    if type(w) ~= "table" then return out end
    if type(w[1]) == "string" and w[1]:find("+", 1, true) then
        for li, line in ipairs(w) do
            local r = math.floor((li - 1) / 2)
            if (li - 1) % 2 == 0 then
                for c = 1, math.floor((#line - 1) / 2) do
                    if line:sub(2 * c, 2 * c) == "-" and r >= 1 and r < (spec.rows or 0) then out[wall_key(r, c, r + 1, c)] = true end
                end
            else
                local row = r + 1
                for c = 1, math.floor(#line / 2) do
                    if line:sub(2 * c + 1, 2 * c + 1) == "|" and c < (spec.cols or 0) then out[wall_key(row, c, row, c + 1)] = true end
                end
            end
        end
        return out
    end
    for _, e in ipairs(w) do
        if type(e) == "table" then
            local r1, c1 = rc(e[1])
            local r2, c2 = rc(e[2])
            if r1 and r2 then out[wall_key(r1, c1, r2, c2)] = true end
        elseif type(e) == "string" then
            local r, c, side = e:match("(%d+):(%d+):([nesw])$")
            if r then
                local d = SIDE[side]
                out[wall_key(tonumber(r), tonumber(c), tonumber(r) + d[1], tonumber(c) + d[2])] = true
            end
        end
    end
    return out
end

-- Holes: cells left out, as a list ("R:C") or a mask of text rows ("." or " " for a hole).
local function holes_of(spec)
    local out = {}
    for _, h in ipairs(type(spec.holes) == "table" and spec.holes or {}) do
        local r, c = rc(h)
        if r then out[r .. ":" .. c] = true end
    end
    for r, line in ipairs(type(spec.mask) == "table" and spec.mask or {}) do
        for c = 1, #line do
            local ch = line:sub(c, c)
            if ch == "." or ch == " " then out[r .. ":" .. c] = true end
        end
    end
    return out
end

local function hex_poly(cx, cy, w, h)
    return { cx, cy - h / 2, cx + w / 2, cy - h / 4, cx + w / 2, cy + h / 4, cx, cy + h / 2, cx - w / 2, cy + h / 4,
        cx - w / 2, cy - h / 4 }
end

-- Hexagons, pointed at the top, rows 2, 4, ... shifted half a cell right.
local function hex_dirs(r)
    if r % 2 == 0 then
        return { { "e", 0, 1, "w" }, { "w", 0, -1, "e" }, { "ne", -1, 1, "sw" }, { "nw", -1, 0, "se" },
            { "se", 1, 1, "nw" }, { "sw", 1, 0, "ne" } }
    end
    return { { "e", 0, 1, "w" }, { "w", 0, -1, "e" }, { "ne", -1, 0, "sw" }, { "nw", -1, -1, "se" },
        { "se", 1, 0, "nw" }, { "sw", 1, -1, "ne" } }
end

local function grid_places(p, spec, st)
    local shape = spec.shape or "square"
    local pre = st.prefix
    local t = T(p)
    if shape == "free" then
        local w, h = cell_wh(spec, 56)
        for i, b in ipairs(given_boxes(type(spec.cells) == "table" and spec.cells or {}, w, h)) do
            local id = pre .. ":" .. tostring(b.src.id or i)
            local box = b
            if b.src.w == nil and b.src[3] == nil and not b.src.rect then box = { x = b.x - w / 2, y = b.y - h / 2, w = w, h = h } end
            K.add_place(p, st, id, { x = box.x, y = box.y, w = box.w, h = box.h, index = i,
                accepts = b.src.accepts, capacity = b.src.capacity, zone = b.src.zone })
        end
        for _, l in ipairs(type(spec.links) == "table" and spec.links or {}) do
            local a, b = l[1] or l.a, l[2] or l.b
            K.add_link(p, pre .. ":" .. tostring(a), pre .. ":" .. tostring(b), { kind = l.kind })
        end
        if spec.near then
            for i, a in ipairs(st.places) do
                for j = i + 1, #st.places do
                    local A, B = t.place[a], t.place[st.places[j]]
                    if math.sqrt((A.cx - B.cx) ^ 2 + (A.cy - B.cy) ^ 2) <= spec.near then K.add_link(p, a, st.places[j], {}) end
                end
            end
        end
        return
    end
    if shape == "ring" then
        local rings = spec.rings or 3
        local a = area()
        local cx, cy = spec.cx or math.floor(a.w / 2), spec.cy or math.floor(a.h / 2) + 20
        local inner, rw = spec.inner or 40, spec.ring_w or 50
        local start = math.rad(spec.start_angle or -90)
        local function sectors(r)
            if type(spec.sectors) == "table" then return spec.sectors[r] or spec.sectors[#spec.sectors] or 8 end
            return spec.sectors or 8
        end
        local span = {}
        for r = 1, rings do
            local n = sectors(r)
            local r1, r2 = inner + (r - 1) * rw, inner + r * rw
            for s = 1, n do
                local a1, a2 = start + (s - 1) * 2 * math.pi / n, start + s * 2 * math.pi / n
                local seg = math.max(2, math.ceil(32 / n))
                local poly = {}
                for k = 0, seg do
                    local an = a1 + (a2 - a1) * k / seg
                    poly[#poly + 1], poly[#poly + 2] = cx + r2 * math.cos(an), cy + r2 * math.sin(an)
                end
                if r1 > 0 then
                    for k = seg, 0, -1 do
                        local an = a1 + (a2 - a1) * k / seg
                        poly[#poly + 1], poly[#poly + 2] = cx + r1 * math.cos(an), cy + r1 * math.sin(an)
                    end
                elseif n > 1 then
                    poly[#poly + 1], poly[#poly + 2] = cx, cy
                end
                local x, y, w, h = bounds(poly)
                local mid, rm = (a1 + a2) / 2, (r1 + r2) / 2
                K.add_place(p, st, pre .. ":" .. r .. ":" .. s, { x = x, y = y, w = w, h = h, poly = poly, row = r, col = s,
                    cx = cx + rm * math.cos(mid), cy = cy + rm * math.sin(mid) })
                span[r .. ":" .. s] = { a1, a2 }
            end
        end
        for r = 1, rings do
            local n = sectors(r)
            for s = 1, n do
                if n > 1 then
                    K.add_link(p, pre .. ":" .. r .. ":" .. s, pre .. ":" .. r .. ":" .. (s % n + 1), { dir = "cw", back = "ccw" })
                end
                if r < rings then
                    local A = span[r .. ":" .. s]
                    for s2 = 1, sectors(r + 1) do
                        local B = span[(r + 1) .. ":" .. s2]
                        if math.min(A[2], B[2]) - math.max(A[1], B[1]) > 1e-6 then
                            K.add_link(p, pre .. ":" .. r .. ":" .. s, pre .. ":" .. (r + 1) .. ":" .. s2, { dir = "out", back = "in" })
                        end
                    end
                end
            end
        end
        return
    end
    local rows, cols = spec.rows or 3, spec.cols or 3
    local hex = shape == "hex"
    local w, h = cell_wh(spec, 64)
    if hex and not (spec.cell_h or spec.cell_size) then h = math.floor(w * 1.1547 + 0.5) end
    local gap = spec.gap or (hex and 0 or 4)
    local sx, sy = w + gap, hex and (h * 0.75 + gap) or (h + gap)
    local tw = hex and (cols * sx + w / 2) or (cols * sx - gap)
    local th = hex and ((rows - 1) * sy + h) or (rows * sy - gap)
    local a = area()
    local x0 = spec.x or math.floor((a.w - tw) / 2)
    local y0 = spec.y or math.floor((a.h - th) / 2) + 20
    local holes = holes_of(spec)
    local walls = walls_of(spec)
    for r = 1, rows do
        for c = 1, cols do
            if not holes[r .. ":" .. c] then
                local x = x0 + (c - 1) * sx + ((hex and r % 2 == 0) and w / 2 or 0)
                local y = y0 + (r - 1) * sy
                local info = { x = math.floor(x), y = math.floor(y), w = w, h = h, row = r, col = c }
                if hex then info.poly = hex_poly(x + w / 2, y + h / 2, w, h) end
                K.add_place(p, st, pre .. ":" .. r .. ":" .. c, info)
            end
        end
    end
    for r = 1, rows do
        for c = 1, cols do
            local here = pre .. ":" .. r .. ":" .. c
            if t.place[here] then
                local function join(list, diag)
                    for _, d in ipairs(list) do
                        local r2, c2 = r + d[2], c + d[3]
                        local there = pre .. ":" .. r2 .. ":" .. c2
                        if t.place[there] then
                            local e = { to = there, dir = d[1], diag = diag or nil, length = 1,
                                wall = walls[wall_key(r, c, r2, c2)] or nil }
                            local info = t.place[here]
                            info.adj[#info.adj + 1] = e
                        end
                    end
                end
                if hex then join(hex_dirs(r)) else
                    join(SQUARE_DIRS)
                    join(DIAG_DIRS, true)
                end
            end
        end
    end
end

-- ── graphs ──────────────────────────────────────────────────────────────────
local function graph_places(p, spec, st)
    local pre = st.prefix
    local size = spec.node_size or 44
    local letters = spec.letters
    local ids = {}
    for i, n in ipairs(type(spec.nodes) == "table" and spec.nodes or {}) do
        local x, y = n.x or n[1] or 0, n.y or n[2] or 0
        local s = n.size or size
        local id = pre .. ":" .. tostring(n.id or i)
        local letter = n.letter
        if letter == nil and type(letters) == "string" then letter = letters:sub(i, i) end
        if letter == nil and type(letters) == "table" then letter = letters[i] end
        if letter == "" then letter = nil end
        K.add_place(p, st, id, { x = x - s / 2, y = y - s / 2, w = s, h = s, cx = x, cy = y, index = i,
            round = true, letter = letter, accepts = n.accepts, capacity = n.capacity, own_kind = n.kind })
        ids[i] = id
        if n.id ~= nil then ids[n.id] = id end
    end
    st.links = {}
    local link_pre = (pre == "node") and "link" or ("link:" .. pre)
    for _, l in ipairs(type(spec.links) == "table" and spec.links or {}) do
        local a, b = ids[l[1] or l.a], ids[l[2] or l.b]
        if a and b then
            local A, B = T(p).place[a], T(p).place[b]
            local len = l.length or l[3] or math.floor(math.sqrt((A.cx - B.cx) ^ 2 + (A.cy - B.cy) ^ 2) + 0.5)
            local lid = link_pre .. ":" .. tostring(l[1] or l.a) .. ":" .. tostring(l[2] or l.b)
            local link = { id = lid, a = a, b = b, kind = l.kind, length = len, directed = spec.directed == true }
            st.links[#st.links + 1] = link
            K.add_link(p, a, b, { kind = l.kind, length = len, link = lid }, spec.directed == true)
        else
            R.log("kit: a link of " .. st.id .. " names a node there is not")
        end
    end
end

-- ── slots, stacks, tracks ───────────────────────────────────────────────────
local function row_places(dw, dh)
    return function(p, spec, st)
        local w, h = spec.w or dw, spec.h or dh
        local boxes = type(spec.places) == "table" and given_boxes(spec.places, w, h) or row_of(spec, spec.count or 3, w, h)
        for i, b in ipairs(boxes) do
            local src = b.src or {}
            K.add_place(p, st, st.prefix .. ":" .. tostring(src.id or i), { x = b.x, y = b.y, w = b.w, h = b.h, index = i,
                accepts = src.accepts, capacity = src.capacity, zone = src.zone or (type(spec.zones) == "table" and spec.zones[i]) or nil })
        end
        if spec.zone and #st.places > 0 then
            for _, id in ipairs(st.places) do T(p).place[id].zone = T(p).place[id].zone or spec.zone end
        end
        for i = 1, #st.places - 1 do K.add_link(p, st.places[i], st.places[i + 1], { dir = "next", back = "back" }) end
    end
end

local function track_places(p, spec, st)
    local s = spec.place_size or 40
    local pts = {}
    if type(spec.points) == "table" then
        for i, pt in ipairs(spec.points) do pts[i] = { pt.x or pt[1], pt.y or pt[2], pt } end
    elseif type(spec.ring) == "table" then
        local n = spec.count or 12
        local cx, cy, r = spec.ring.cx or spec.ring[1], spec.ring.cy or spec.ring[2], spec.ring.r or spec.ring[3]
        local start = math.rad(spec.start_angle or -90)
        for i = 1, n do
            local an = start + (i - 1) * 2 * math.pi / n
            pts[i] = { cx + r * math.cos(an), cy + r * math.sin(an), {} }
        end
    else
        for i, b in ipairs(row_of(spec, spec.count or 8, s, s)) do pts[i] = { b.x + s / 2, b.y + s / 2, {} } end
    end
    for i, pt in ipairs(pts) do
        K.add_place(p, st, st.prefix .. ":" .. i, { x = math.floor(pt[1] - s / 2), y = math.floor(pt[2] - s / 2), w = s, h = s,
            cx = pt[1], cy = pt[2], index = i, round = true, accepts = pt[3].accepts, capacity = pt[3].capacity })
    end
    local n = #st.places
    for i = 1, n - 1 do K.add_link(p, st.places[i], st.places[i + 1], { dir = "next", back = "back" }) end
    if spec.loop and n > 1 then K.add_link(p, st.places[n], st.places[1], { dir = "next", back = "back" }) end
    for k, v in pairs(type(spec.special) == "table" and spec.special or {}) do
        local id = type(k) == "number" and st.places[k] or (st.prefix .. ":" .. tostring(k))
        local info = T(p).place[id]
        if info and type(v) == "table" then
            local sp = copy(v)
            if type(sp.to) == "number" then sp.to = st.places[sp.to] end
            info.special = sp
        end
    end
end

local function one_place(dx, dy, dw, dh)
    return function(p, spec, st)
        local a = area()
        local w, h = spec.w or dw or (a.w - 80), spec.h or dh
        K.add_place(p, st, st.prefix, { x = spec.x or dx or 40, y = spec.y or dy or (a.h - h - 52), w = w, h = h,
            capacity = st.kind == "hand" and (spec.size or 1) or nil })
    end
end

-- ── drawing ─────────────────────────────────────────────────────────────────
local function centered_text(s, x, y, w, h, size, color)
    local sx, sy = R.scene_point(x, y)
    R.text(tostring(s), sx, sy, w, h, size or R.theme.text_body, color or R.theme.scene_text, 0, 0, true, false)
end

local function edge_color(on)
    local T = R.theme
    if on.selected or on.lit then return T.mark, 3 end
    if on.correct then return T.success, 3 end
    if on.wrong then return T.danger, 3 end
    if on.pressed then return T.scene_text, 3 end
    if on.hover then return R.color(T.scene_text, 200), 2 end
    return R.color(T.scene_text, 90), 1
end

-- A place's own drawing: its fill (the look's color, else faint), its edge by state, its label.
local function draw_place(info)
    return function(look, on, x, y, w, h)
        local fill = look.color and R.color(look.color) or (info.round and R.theme.control or R.color(R.theme.scene_text, 22))
        local edge, t = edge_color(on)
        if info.poly then
            local sx = info.w ~= 0 and w / info.w or 1
            local sy = info.h ~= 0 and h / info.h or 1
            local pts = {}
            for i = 1, #info.poly, 2 do pts[i], pts[i + 1] = x + (info.poly[i] - info.x) * sx, y + (info.poly[i + 1] - info.y) * sy end
            neo.draw.poly(pts, fill, true)
            neo.draw.poly(pts, edge, false, t)
        elseif info.round then
            local r = math.min(w, h) / 2
            neo.draw.circle(x + w / 2, y + h / 2, r, fill, true)
            neo.draw.circle(x + w / 2, y + h / 2, r, edge, false)
        else
            neo.draw.fill(x, y, w, h, fill)
            neo.draw.frame(x, y, w, h, edge, t)
        end
        if look.label and look.label ~= "" then centered_text(look.label, x, y, w, h, look.size or R.theme.text_body, look.text_color) end
    end
end

-- A link: a line between its nodes' middles (an arrowhead at the far node's edge when it goes one way).
local function draw_link(a, b, directed)
    return function(look, on)
        local color = (on.lit or on.selected) and R.theme.mark or (look.color or R.color(R.theme.scene_text, 120))
        neo.draw.line(a.cx, a.cy, b.cx, b.cy, color, (on.lit or on.selected) and 5 or (look.size or 3))
        if directed then
            local dx, dy = b.cx - a.cx, b.cy - a.cy
            local len = math.sqrt(dx * dx + dy * dy)
            if len > 0 then
                dx, dy = dx / len, dy / len
                local r = math.min(b.w, b.h) / 2
                local tx, ty = b.cx - dx * r, b.cy - dy * r
                neo.draw.poly({ tx, ty, tx - dx * 12 - dy * 6, ty - dy * 12 + dx * 6, tx - dx * 12 + dy * 6, ty - dy * 12 - dx * 6 }, color, true)
            end
        end
    end
end

-- A link's click area: a band `reach` points each side of the line between its nodes' middles.
local function link_band(a, b, reach)
    local dx, dy = b.cx - a.cx, b.cy - a.cy
    local len = math.sqrt(dx * dx + dy * dy)
    if len < 1 then return nil end
    local ux, uy = -dy / len * reach, dx / len * reach
    return { a.cx + ux, a.cy + uy, b.cx + ux, b.cy + uy, b.cx - ux, b.cy - uy, a.cx - ux, a.cy - uy }
end

-- A place's box as the layout leaves it (its family's fields, then its own).
local function placed_box(p, info)
    local layout = K.layout(p)
    local x, y, w, h = info.x, info.y, info.w, info.h
    local family = info.id:match("^([^:]+):")
    local entries = { family and layout[family .. ":*"] or false, layout[info.id] or false }
    for i = 1, 2 do
        local f = entries[i]
        if type(f) == "table" then x, y, w, h = f.x or x, f.y or y, f.w or w, f.h or h end
    end
    return x, y, w, h
end

-- A place's outline (hexagons, ring sectors) as the layout leaves it: moved with its box, and stretched when the box
-- was resized; nil for a place without one.
local function placed_poly(p, info)
    if not info.poly then return nil end
    local x, y, w, h = placed_box(p, info)
    if x == info.x and y == info.y and w == info.w and h == info.h then return info.poly end
    local sx = info.w ~= 0 and w / info.w or 1
    local sy = info.h ~= 0 and h / info.h or 1
    local out = {}
    for i = 1, #info.poly, 2 do
        out[i], out[i + 1] = x + (info.poly[i] - info.x) * sx, y + (info.poly[i + 1] - info.y) * sy
    end
    return out
end

local function page_shown(p, page)
    if page == nil then return true end
    local t = T(p)
    for sid, now in pairs(t.page) do
        local st = t.by[sid]
        for _, tab in ipairs(st.tabs) do
            if tab.id == page then return now == page end
        end
    end
    return true
end

-- The values a place starts with (and is given again on a reset).
local function place_values(info)
    return { row = info.row, col = info.col, index = info.index, label = info.letter, kind = info.own_kind }
end

-- A place's box and middle as the layout leaves them (a moved or resized place keeps its middle's share of the box).
local function placed_middle(p, info)
    local x, y, w, h = placed_box(p, info)
    local fx = info.w ~= 0 and (info.cx - info.x) / info.w or 0.5
    local fy = info.h ~= 0 and (info.cy - info.y) / info.h or 0.5
    return { x = x, y = y, w = w, h = h, cx = x + fx * w, cy = y + fy * h }
end

local function place_parts(p, st)
    local out = {}
    local t = T(p)
    for _, l in ipairs(st.links or {}) do
        local a, b = placed_middle(p, t.place[l.a]), placed_middle(p, t.place[l.b])
        out[#out + 1] = { id = l.id, x = math.min(a.cx, b.cx), y = math.min(a.cy, b.cy), w = math.max(1, math.abs(a.cx - b.cx)),
            h = math.max(1, math.abs(a.cy - b.cy)), poly = link_band(a, b, st.spec.link_reach or 8), draw = draw_link(a, b, l.directed),
            link = true, page = st.spec.page }
    end
    if st.kind == "hand" and (st.spec.show_at_pointer ~= false or st.spec.x == nil) then return out end
    for _, id in ipairs(st.places) do
        local info = t.place[id]
        out[#out + 1] = { id = id, x = info.x, y = info.y, w = info.w, h = info.h, poly = placed_poly(p, info), place = true,
            structure = st.id, label = info.letter, draw = draw_place(info), page = info.page, values = place_values(info) }
    end
    if st.kind == "grid" and st.spec.show_walls ~= false then
        -- (A wall between two places: a line across the way between their middles, as long as a cell's side.)
        local n = 0
        local color, width = st.spec.wall_color or R.theme.scene_text, st.spec.wall_width or 4
        for _, id in ipairs(st.places) do
            local info = t.place[id]
            for _, e in ipairs(info.adj) do
                if e.wall and id < e.to and t.place[e.to] then
                    local a, b = placed_middle(p, info), placed_middle(p, t.place[e.to])
                    local mx, my = (a.cx + b.cx) / 2, (a.cy + b.cy) / 2
                    local dx, dy = b.cx - a.cx, b.cy - a.cy
                    local len = math.sqrt(dx * dx + dy * dy)
                    if len > 0 then
                        local half = (info.poly and math.min(a.w, a.h) / 2 or math.max(a.w, a.h)) / 2
                        local ux, uy = -dy / len * half, dx / len * half
                        local x1, y1, x2, y2 = mx - ux, my - uy, mx + ux, my + uy
                        n = n + 1
                        out[#out + 1] = { id = st.prefix .. "_wall:" .. n, x = math.min(x1, x2), y = math.min(y1, y2),
                            w = math.max(1, math.abs(x2 - x1)), h = math.max(1, math.abs(y2 - y1)), page = st.spec.page,
                            draw = function(look) neo.draw.line(x1, y1, x2, y2, look.color or color, width) end }
                    end
                end
            end
        end
    end
    return out
end

-- ── pieces ──────────────────────────────────────────────────────────────────
local PIECE_VALUES = { "kind", "value", "size", "color", "label", "angle", "count" }
local PIECE_SKIP = { id = true, at = true, value = true, size = true, angle = true, count = true }

local function new_piece(p, spec, home)
    local t = T(p)
    t.next_piece = t.next_piece + 1
    local id = spec.id or ("piece:" .. t.next_piece)
    if t.pieces[id] then
        t.next_piece = t.next_piece + 1
        id = id .. ":" .. t.next_piece
    end
    t.pieces[id] = spec
    t.piece_order[#t.piece_order + 1] = id
    local ps = R.part_state(p, id)
    ps.values = ps.values or {}
    for _, k in ipairs(PIECE_VALUES) do
        if spec[k] ~= nil then ps.values[k] = spec[k] end
    end
    return id
end

local function place_piece(p, piece, place)
    local t = T(p)
    local from = t.where[piece]
    if from then
        local list = t.inside[from]
        for i = #list, 1, -1 do if list[i] == piece then table.remove(list, i) end end
    end
    t.where[piece] = place
    if place then
        local list = t.inside[place]
        list[#list + 1] = piece
    end
    return from
end

-- The boxes of a place's pieces, bottom first.
local function arrange(p, info, list)
    local t = T(p)
    local st = t.by[info.structure]
    local x, y, w, h = placed_box(p, info)
    local out = {}
    local function own(piece, dw, dh)
        local s = t.pieces[piece] or {}
        return s.w or dw, s.h or dh
    end
    if st.kind == "stack" then
        local ph = st.spec.piece_h or 24
        local most = 0
        for _, piece in ipairs(list) do most = math.max(most, tonumber(K.get(p, piece, "size")) or 0) end
        for i, piece in ipairs(list) do
            local size = tonumber(K.get(p, piece, "size"))
            local dw = (size and most > 0) and math.floor((w - 8) * (0.3 + 0.7 * size / most)) or (w - 8)
            local pw, hh = own(piece, dw, ph)
            out[i] = { x = x + (w - pw) / 2, y = y + h - 4 - i * (hh + 2), w = pw, h = hh }
        end
    elseif st.kind == "tray" then
        local pw, ph, gap = st.spec.piece_w or 56, st.spec.piece_h or 56, st.spec.gap or 8
        local cols = math.max(1, math.floor((w - gap) / (pw + gap)))
        local rows = math.max(1, math.floor((h - gap) / (ph + gap)))
        local first = st.spec.scroll and (t.scroll[info.id] or 0) or 0
        for i, piece in ipairs(list) do
            local k = i - 1 - first
            if k >= 0 and (not st.spec.scroll or k < cols * rows) then
                local a, b = own(piece, pw, ph)
                out[i] = { x = x + gap + (k % cols) * (pw + gap), y = y + gap + math.floor(k / cols) * (ph + gap), w = a, h = b }
            end
        end
    elseif st.kind == "hand" and st.spec.show_at_pointer ~= false then
        local pt = p.pointer or {}
        if (pt.x or -1) >= 0 then
            for i, piece in ipairs(list) do
                local a, b = own(piece, st.spec.piece_w or 48, st.spec.piece_h or 48)
                out[i] = { x = pt.x + 10 + (i - 1) * 6, y = pt.y + 10 + (i - 1) * 6, w = a, h = b }
            end
        end
    else
        local n = #list
        local m = st.spec.margin or 6
        for i, piece in ipairs(list) do
            local cw = (w - 2 * m - (n - 1) * 4) / math.max(1, n)
            local a, b = own(piece, math.floor(cw), h - 2 * m)
            out[i] = { x = x + m + (i - 1) * (cw + 4) + (cw - a) / 2, y = y + (h - b) / 2, w = a, h = b }
        end
    end
    return out
end

local function piece_parts(p, hand_too)
    local t = T(p)
    local out = {}
    for _, place in ipairs(t.order) do
        local info = t.place[place]
        local is_hand = place == t.hand
        if is_hand == hand_too and page_shown(p, info.page) and #t.inside[place] > 0 then
            local boxes = arrange(p, info, t.inside[place])
            for i, piece in ipairs(t.inside[place]) do
                local b = boxes[i]
                local ps = p.state.parts[piece] or {}
                if not t.pieces[piece] then b = nil end
                if t.pieces[piece] and type(ps.float) == "table" then
                    b = { x = ps.float.x or ps.float[1], y = ps.float.y or ps.float[2], w = b and b.w or 48, h = b and b.h or 48 }
                end
                if b then
                    local s = t.pieces[piece] or {}
                    local raw = {}
                    for k, v in pairs(s) do if not PIECE_SKIP[k] then raw[k] = v end end
                    raw.id, raw.x, raw.y, raw.w, raw.h = piece, math.floor(b.x), math.floor(b.y), math.floor(b.w), math.floor(b.h)
                    raw.piece, raw.place, raw.pos = true, nil, place
                    raw.label = K.get(p, piece, "label") or s.label
                    raw.color = K.get(p, piece, "color") or s.color or "brass"
                    raw.kind = K.get(p, piece, "kind") or s.kind
                    raw.in_hand = is_hand or nil
                    out[#out + 1] = raw
                end
            end
        end
    end
    return out
end

local function source_parts(p)
    local t = T(p)
    local out = {}
    for _, sid in ipairs(t.source_order) do
        local src = t.sources[sid]
        if page_shown(p, src.page) then
            local s = src.spec
            local left = src.left
            out[#out + 1] = { id = sid, x = s.x or 0, y = s.y or 0, w = s.w or 56, h = s.h or 56, source = true,
                color = s.color or (s.piece and s.piece.color) or "brass", kind = s.kind,
                label = s.label or (left and tostring(left) or nil) }
        end
    end
    return out
end

-- A page's tabs (`show` tabs or both), and with `show` turn or both the buttons PREFIX:back and PREFIX:on that turn
-- to the page before and after (round from the last to the first), with the page's name between them
-- (PREFIX:name; `turn_label` false: none). Turned as a thing is turned to show another side of it.
local function tab_parts(p, st)
    local t = T(p)
    local out = {}
    local tw, th, gap = st.spec.tab_w or 110, st.spec.tab_h or 32, st.spec.gap or 6
    local x0, y0 = st.spec.x or 20, st.spec.y or 88
    local show = st.spec.show or "tabs"
    if show == "turn" or show == "both" then
        local n = #st.tabs
        local now = 1
        for i, tab in ipairs(st.tabs) do if tab.id == t.page[st.id] then now = i end end
        local function to(by)
            return function()
                if n > 0 then K.show_page(p, st.id, st.tabs[(now - 1 + by) % n + 1].id) end
            end
        end
        local bx = st.spec.turn_x or x0
        local by = st.spec.turn_y or (show == "both" and (y0 + th + gap) or y0)
        local bw = st.spec.turn_w or 44
        out[#out + 1] = { id = st.prefix .. ":back", x = bx, y = by, w = bw, h = th, label = st.spec.back_label or "<",
            draw = R.button_part_face, act = to(-1) }
        local lw = 0
        if st.spec.turn_label ~= false then
            lw = tw
            local tab = st.tabs[now]
            out[#out + 1] = { id = st.prefix .. ":name", x = bx + bw + gap, y = by, w = lw, h = th,
                label = tab and (tab.label or tab.id) or "",
                draw = function(look, on, x, y, w, h) centered_text(look.label or "", x, y, w, h, look.size or R.theme.text_body, look.text_color) end }
        end
        out[#out + 1] = { id = st.prefix .. ":on", x = bx + bw + gap + (lw > 0 and (lw + gap) or 0), y = by, w = bw, h = th,
            label = st.spec.on_label or ">", draw = R.button_part_face, act = to(1) }
        if show == "turn" then return out end
    end
    for i, tab in ipairs(st.tabs) do
        local name = tab.id
        out[#out + 1] = { id = st.prefix .. ":" .. name, x = x0 + (i - 1) * (tw + gap), y = y0, w = tw, h = th, label = tab.label or name,
            selected = t.page[st.id] == name or nil, tab = true,
            draw = function(look, on, x, y, w, h)
                local sx, sy = R.scene_point(x, y)
                R.button_box(sx, sy, w, h, look.label or "", on.hover or on.pressed or on.selected, on.disabled, look.size)
            end,
            act = function() K.show_page(p, st.id, name) end }
    end
    return out
end

local function tray_arrows(p, st)
    local t = T(p)
    if not st.spec.scroll then return {} end
    local info = t.place[st.prefix]
    if not info or not page_shown(p, info.page) then return {} end
    local x, y, w, h = placed_box(p, info)
    local function step(by)
        return function()
            local n = #t.inside[info.id]
            t.scroll[info.id] = math.max(0, math.min(math.max(0, n - 1), (t.scroll[info.id] or 0) + by))
        end
    end
    local per = st.spec.scroll_by or 1
    return {
        { id = st.prefix .. ":back", x = x - 36, y = y + h / 2 - 20, w = 32, h = 40, label = "<", draw = R.button_part_face, act = step(-per) },
        { id = st.prefix .. ":on", x = x + w + 4, y = y + h / 2 - 20, w = 32, h = 40, label = ">", draw = R.button_part_face, act = step(per) },
    }
end

-- ── the kinds ───────────────────────────────────────────────────────────────
local function common(more)
    local out = {
        { id = "id", type = "text", group = "Structure", label = "Id", help = "The structure's name, which its parts' ids begin with (none: its kind)." },
        { id = "prefix", type = "text", group = "Structure", label = "Part id prefix", help = "What the ids of its places begin with (cell:1:1, slot:2...); none: the kind's own." },
        { id = "page", type = "text", group = "Structure", label = "Shown on page", help = "The page of a pages structure it is shown on; none: every page." },
        { id = "x", type = "number", group = "Place", label = "Left", help = "The left of the structure in the scene's points; none: it is put in the middle." },
        { id = "y", type = "number", group = "Place", label = "Top", help = "The top of the structure in the scene's points; none: it is put in the middle." },
        { id = "accepts", type = "list", group = "Contents", label = "Kinds accepted (any when empty)", help = "The kinds of piece its places take (a kind or a list); none or *: any kind." },
        { id = "capacity", type = "int", min = 0, group = "Contents", label = "Pieces a place holds (0: any number)", help = "How many pieces one place holds; 0: any number (default 1 for grids, graphs and slots)." },
        { id = "pieces", type = "list", group = "Contents", label = "Pieces (id, kind, value, size, color, label, looks, at)", help = "The pieces it starts with; each one's at names its place, else they fill the places in order." },
        { id = "sources", type = "list", group = "Contents", label = "Sources (id, kind, count, piece, x, y, w, h)", help = "Parts that hand out copies of a piece, each with how many are left (a number, or infinite)." },
        { id = "return_to", type = "part", group = "Contents", label = "Where a piece sent back goes", help = "Where a piece of this structure goes when it is sent back; none: where it began." },
    }
    for _, o in ipairs(more) do out[#out + 1] = o end
    return out
end

local function build_places(p, spec)
    local st = T(p) and T(p).of_spec[spec]
    if not st then return {} end
    if st.kind == "pages" then return tab_parts(p, st) end
    local out = place_parts(p, st)
    if st.kind == "tray" then for _, a in ipairs(tray_arrows(p, st)) do out[#out + 1] = a end end
    return out
end

K.register("structure", "grid", { prefix = "cell", capacity = 1, places = grid_places, build = build_places, schema = common({
    { id = "shape", type = "choice", choices = { "square", "hex", "ring", "free" }, default = "square", group = "Grid", help = "square, hex (pointed at the top, every second row shifted), ring (sectors round a middle) or free (cells placed one by one)." },
    { id = "rows", type = "int", min = 1, default = 3, by_level = true, group = "Grid", help = "How many rows of cells (square and hex grids)." },
    { id = "cols", type = "int", min = 1, default = 3, by_level = true, group = "Grid", help = "How many cells in a row (square and hex grids)." },
    { id = "cell_size", type = "number", min = 1, default = 64, group = "Grid", help = "The width and height of a cell, in points." },
    { id = "cell_w", type = "number", min = 1, group = "Grid", help = "A cell's width, in place of cell_size." },
    { id = "cell_h", type = "number", min = 1, group = "Grid", help = "A cell's height, in place of cell_size." },
    { id = "gap", type = "number", min = 0, group = "Grid", help = "The space between two cells, in points." },
    { id = "walls", type = "grid", by_level = true, group = "Grid", label = "Walls (pairs, R:C:side, or text rows)", help = "Walls between cells: sides (R:C:n, e, s or w), pairs of cells, or text rows drawn with + - and |." },
    { id = "show_walls", type = "bool", default = true, group = "Grid", label = "Walls drawn",
        help = "Each wall drawn as a line between its two cells (PREFIX_wall:N parts)" },
    { id = "wall_color", type = "text", group = "Grid", label = "Walls' color", help = "The walls' color; none given: the theme's scene_text." },
    { id = "wall_width", type = "number", min = 1, default = 4, group = "Grid", label = "Walls' width", help = "How thick a wall is drawn, in points." },
    { id = "holes", type = "list", by_level = true, group = "Grid", label = "Cells left out (R:C)", help = "Cells left out of the grid, each R:C." },
    { id = "mask", type = "grid", by_level = true, group = "Grid", label = "Cells left out, as text rows (. or space)", help = "Cells left out, as text rows: a dot or a space is a hole, anything else a cell." },
    { id = "rings", type = "int", min = 1, default = 3, group = "Ring", help = "How many rings a ring grid has, from the middle out." },
    { id = "sectors", type = "list", group = "Ring", label = "Sectors (a number, or one per ring)", help = "How many sectors each ring is cut into: one number for all, or a list, one a ring from the middle out." },
    { id = "inner", type = "number", min = 0, default = 40, group = "Ring", help = "The radius of the innermost ring's inner edge; 0 with one sector makes a disc." },
    { id = "ring_w", type = "number", min = 1, default = 50, group = "Ring", help = "How wide each ring is, in points." },
    { id = "cx", type = "number", group = "Ring", help = "The middle of a ring grid, across; none: the middle of the puzzle." },
    { id = "cy", type = "number", group = "Ring", help = "The middle of a ring grid, down; none: the middle of the puzzle." },
    { id = "start_angle", type = "number", default = -90, group = "Ring", help = "Where the first sector begins, in degrees (-90 is the top)." },
    { id = "cells", type = "list", group = "Free", label = "Cells (x, y[, w, h], id)", help = "A free grid's cells, each { x, y } (its middle) or { x, y, w, h } with an id of its own." },
    { id = "links", type = "list", group = "Free", label = "Links between cells", help = "Which cells of a free grid are neighbors, as pairs of their ids." },
    { id = "near", type = "number", min = 0, group = "Free", label = "Cells this near are linked", help = "Cells of a free grid whose middles are this near are linked as neighbors." },
}) })

K.register("structure", "graph", { prefix = "node", capacity = 1, places = graph_places, build = build_places, schema = common({
    { id = "nodes", type = "graph", group = "Graph", label = "Nodes (x, y, id, letter, size, kind)",
        help = "A node's kind is its value `kind` (a run of graph_path, a selector kind:K)." },
    { id = "links", type = "graph", group = "Graph", label = "Links (a, b, kind, length)", help = "The links between nodes, each { A, B } or { a, b, kind, length } by number or id (length: the distance, unless given)." },
    { id = "directed", type = "bool", default = false, group = "Graph", help = "On: a link goes only from its first node to its second." },
    { id = "letters", type = "text", group = "Graph", label = "A letter per node", help = "A letter for each node, as a text or a list, for routes that spell words." },
    { id = "node_size", type = "number", min = 1, default = 44, group = "Graph", help = "A node's width and height, in points." },
    { id = "link_reach", type = "number", min = 1, default = 8, group = "Graph", label = "A link's click reach",
        help = "A link part is clicked within this many points of its line." },
}) })

local ROW = {
    { id = "count", type = "int", min = 1, default = 3, by_level = true, group = "Places", help = "How many places in the row." },
    { id = "places", type = "list", group = "Places", label = "Places (x, y, w, h, id, accepts, capacity, zone)", help = "Places of your own in place of a row, each { x, y, w, h, id, accepts, capacity, zone }." },
    { id = "w", type = "number", min = 1, group = "Places", help = "A place's width, in points." },
    { id = "h", type = "number", min = 1, group = "Places", help = "A place's height, in points." },
    { id = "gap", type = "number", min = 0, default = 12, group = "Places", help = "The space between two places, in points." },
    { id = "dir", type = "choice", choices = { "row", "column" }, default = "row", group = "Places", help = "row: the places run left to right; column: top to bottom." },
}
local function with(list, more)
    local out = {}
    for _, o in ipairs(list) do out[#out + 1] = o end
    for _, o in ipairs(more) do out[#out + 1] = o end
    return out
end

K.register("structure", "slots", { prefix = "slot", capacity = 1, places = row_places(80, 80), build = build_places,
    schema = common(with(ROW, {
        { id = "ordered", type = "bool", default = false, group = "Slots", label = "A place in a row (order counts)", help = "On: a place's position in the row counts (as an order judged first to last)." },
        { id = "zone", type = "list", group = "Slots", label = "Recipe each place holds (kind = count)", help = "A recipe every place holds ({ kind = count }), judged by goals that read zones." },
        { id = "zones", type = "list", group = "Slots", label = "A recipe per place", help = "A recipe for each place, in order, in place of one zone for all." },
    })) })

K.register("structure", "stack", { prefix = "stack", places = row_places(140, 200), build = build_places, fill = "first",
    schema = common(with(ROW, {
        { id = "rule", type = "choice", choices = { "any", "smaller_on_larger", "same_kind" }, default = "any", group = "Stack", help = "What may go on top: any piece, only a smaller one on a larger (by size, else value), or only one of the same kind." },
        { id = "take", type = "choice", choices = { "top", "any" }, default = "top", group = "Stack", help = "top: only the top piece can be taken; any: any piece in the stack." },
        { id = "piece_h", type = "number", min = 1, default = 24, group = "Stack", help = "How tall a piece in the stack is drawn, in points." },
    })) })

K.register("structure", "track", { prefix = "track", places = track_places, build = build_places, schema = common({
    { id = "count", type = "int", min = 1, default = 8, group = "Track", help = "How many places along the track (with ring, or in a row when there are no points)." },
    { id = "points", type = "list", group = "Track", label = "Places (x, y), in order", help = "The track's places, each { x, y }, in the order a piece goes along them." },
    { id = "ring", type = "list", group = "Track", label = "Around a circle (cx, cy, r)", help = "The track's places spaced round a circle { cx, cy, r }, count of them." },
    { id = "loop", type = "bool", default = false, group = "Track", help = "On: the last place leads back to the first." },
    { id = "special", type = "list", group = "Track", label = "Places that send a piece on or back (to, by)", help = "Places that send a piece on or back: { [N] = { to = M } } or { [N] = { by = n } }." },
    { id = "place_size", type = "number", min = 1, default = 40, group = "Track", help = "A place's width and height, in points." },
    { id = "start_angle", type = "number", default = -90, group = "Track", help = "Where the first place stands on a ring track, in degrees (-90 is the top)." },
}) })

K.register("structure", "tray", { prefix = "tray", places = one_place(nil, nil, nil, 90), build = build_places, fill = "first",
    schema = common({
        { id = "w", type = "number", min = 1, group = "Tray", help = "The tray's width; none: as wide as its pieces need." },
        { id = "h", type = "number", min = 1, default = 90, group = "Tray", help = "The tray's height, in points." },
        { id = "piece_w", type = "number", min = 1, default = 56, group = "Tray", help = "A piece's width in the tray, in points." },
        { id = "piece_h", type = "number", min = 1, default = 56, group = "Tray", help = "A piece's height in the tray, in points." },
        { id = "gap", type = "number", min = 0, default = 8, group = "Tray", help = "The space between two pieces in the tray." },
        { id = "scroll", type = "bool", default = false, group = "Tray", help = "On: pieces that do not fit are reached with arrows at the tray's ends." },
        { id = "scroll_by", type = "int", min = 1, default = 1, group = "Tray", help = "How many pieces one press of an arrow scrolls." },
    }) })

K.register("structure", "hand", { prefix = "hand", places = one_place(20, 20, 80, 80), build = build_places, fill = "first",
    schema = common({
        { id = "size", type = "int", min = 1, default = 1, group = "Hand", label = "Pieces held at once", help = "How many pieces the hand holds at once." },
        { id = "show_at_pointer", type = "bool", default = true, group = "Hand", help = "On: held pieces follow the pointer, just below and right of it; off: the hand is a box of its own at x, y, w, h." },
        { id = "w", type = "number", min = 1, group = "Hand", help = "The hand's width, when it is a box of its own." },
        { id = "h", type = "number", min = 1, group = "Hand", help = "The hand's height, when it is a box of its own." },
        { id = "piece_w", type = "number", min = 1, default = 48, group = "Hand", help = "A held piece's width, in points." },
        { id = "piece_h", type = "number", min = 1, default = 48, group = "Hand", help = "A held piece's height, in points." },
    }) })

K.register("structure", "pages", { prefix = "tab", build = build_places, schema = {
    { id = "id", type = "text", group = "Pages", help = "The pages structure's name, which its tabs' ids begin with." },
    { id = "prefix", type = "text", group = "Pages", label = "Part id prefix", help = "What the ids of its tabs and turn buttons begin with." },
    { id = "tabs", type = "list", group = "Pages", label = "Pages (a name, or id and label)", help = "The pages, each a name, or { id, label }." },
    { id = "move_between", type = "bool", default = true, group = "Pages", label = "Held pieces carried across pages", help = "On: a held piece is carried to the page turned to; off: it goes back." },
    { id = "x", type = "number", group = "Pages", help = "The left of the tabs or turn buttons, in points." },
    { id = "y", type = "number", group = "Pages", help = "The top of the tabs or turn buttons, in points." },
    { id = "tab_w", type = "number", min = 1, default = 110, group = "Pages", help = "A tab's width, in points." },
    { id = "tab_h", type = "number", min = 1, default = 32, group = "Pages", help = "A tab's height, in points." },
    { id = "gap", type = "number", min = 0, default = 6, group = "Pages", help = "The space between two tabs, in points." },
    { id = "show", type = "choice", choices = { "tabs", "turn", "both" }, default = "tabs", group = "Pages", label = "Pages chosen by",
        help = "tabs: a tab a page; turn: buttons < and > turn to the page before and after (as a thing is turned round); both." },
    { id = "turn_label", type = "bool", default = true, group = "Pages", label = "The page's name between the turn buttons", help = "On: the page's name is shown between the turn buttons." },
    { id = "back_label", type = "text", default = "<", group = "Pages", label = "The back button's label", help = "The text on the button that turns to the page before." },
    { id = "on_label", type = "text", default = ">", group = "Pages", label = "The on button's label", help = "The text on the button that turns to the page after." },
    { id = "turn_x", type = "number", group = "Pages", label = "The turn buttons' left (none: as the tabs)", help = "The left of the turn buttons; none: where the tabs begin." },
    { id = "turn_y", type = "number", group = "Pages", label = "The turn buttons' top (none: as the tabs, or under them)", help = "The top of the turn buttons; none: where the tabs are, or under them with both." },
    { id = "turn_w", type = "number", min = 1, default = 44, group = "Pages", label = "A turn button's width", help = "A turn button's width, in points." },
} })

-- ── opening and resetting ───────────────────────────────────────────────────
local function start_pieces(p, st)
    local t = T(p)
    local first_fill = st.entry.fill == "first"
    local k = 0
    for _, ps in ipairs(type(st.spec.pieces) == "table" and st.spec.pieces or {}) do
        if type(ps) == "string" then ps = { kind = ps } end
        local id = new_piece(p, ps, nil)
        local at = ps.at
        if at == nil then
            if first_fill then at = st.places[1] else
                k = k + 1
                at = st.places[k]
            end
        end
        t.start[id] = at or false
        t.made_by[id] = st.id
    end
    for i, s in ipairs(type(st.spec.sources) == "table" and st.spec.sources or {}) do
        local id = s.id or ("source:" .. (#t.source_order + 1))
        t.sources[id] = { spec = s, left = (s.count ~= "infinite" and s.count) or nil, page = s.page or st.spec.page, structure = st.id }
        t.source_order[#t.source_order + 1] = id
    end
end

local function place_all(p)
    local t = T(p)
    for _, place in ipairs(t.order) do t.inside[place] = {} end
    t.where = {}
    for _, id in ipairs(t.piece_order) do
        local at = t.start[id]
        if at and t.place[at] then
            place_piece(p, id, at)
            R.part_state(p, id).values.pos = at
        elseif at then
            R.log("kit: the piece " .. id .. " starts in " .. tostring(at) .. ", a place there is not")
        end
    end
end

-- The calls a maker's own Lua finds on the puzzle (p.put(piece, place) is R.kit.put(p, piece, place); p.walk is
-- R.kit.step).
local PUZZLE_CALLS = { "structure", "place", "places", "neighbors", "open_between", "links", "path", "place_at",
    "nearest", "contents", "top", "where", "home", "can_put", "can_take", "put", "remove", "add_piece", "hold", "held",
    "issue", "send_back", "page", "show_page", "values_by_place", "zone_holds", walk = "step" }

local function seed_places(p)
    local t = T(p)
    for _, place in ipairs(t.order) do
        local ps = R.part_state(p, place)
        ps.values = ps.values or {}
        for k, v in pairs(place_values(t.place[place])) do ps.values[k] = v end
    end
end

local function enter(p, m)
    local t = { list = {}, by = {}, of_spec = {}, place = {}, order = {}, where = {}, inside = {}, pieces = {}, piece_order = {},
        start = {}, made_by = {}, sources = {}, source_order = {}, page = {}, scroll = {}, next_piece = 0, prefixes = {} }
    p.kit.struct = t
    local specs = type(m.structures) == "table" and m.structures or {}
    if specs.kind then specs = { specs } end
    local has_hand = false
    for _, s in ipairs(specs) do if type(s) == "table" and s.kind == "hand" then has_hand = true end end
    local list = {}
    for _, s in ipairs(specs) do list[#list + 1] = s end
    if not has_hand then list[#list + 1] = { kind = "hand", id = "hand" } end
    for i, spec in ipairs(list) do
        local entry = type(spec) == "table" and K.structure_kinds[spec.kind]
        if not entry then
            R.log("kit: no structure kind " .. tostring(type(spec) == "table" and spec.kind or spec))
        else
            local sid = spec.id or (spec.kind .. (i > 1 and tostring(i) or ""))
            if t.by[sid] then sid = sid .. ":" .. i end
            local prefix = spec.prefix or entry.prefix or spec.kind
            if t.prefixes[prefix] and not spec.prefix then
                local n = 2
                while t.prefixes[prefix .. n] do n = n + 1 end
                R.log("kit: a second " .. spec.kind .. " in " .. tostring(p.def.id) .. " takes the prefix " .. prefix .. n)
                prefix = prefix .. n
            end
            t.prefixes[prefix] = true
            local st = { id = sid, kind = spec.kind, spec = spec, entry = entry, prefix = prefix, places = {}, links = nil }
            t.list[#t.list + 1] = st
            t.by[sid] = st
            t.of_spec[spec] = st
            if entry.places then entry.places(p, spec, st) end
            if spec.kind == "hand" and not t.hand then t.hand = st.places[1] end
            if spec.kind == "pages" then
                st.tabs = {}
                for _, tab in ipairs(type(spec.tabs) == "table" and spec.tabs or {}) do
                    st.tabs[#st.tabs + 1] = type(tab) == "table" and { id = tostring(tab.id), label = tab.label } or { id = tostring(tab) }
                end
                t.page[sid] = st.tabs[1] and st.tabs[1].id
            end
        end
    end
    seed_places(p)
    for _, st in ipairs(t.list) do start_pieces(p, st) end
    place_all(p)
    for key, name in pairs(PUZZLE_CALLS) do
        local as = type(key) == "string" and key or name
        if p[as] == nil then p[as] = function(...) return K[name](p, ...) end end
    end
end

local function wants(m, what)
    local r = m.reset
    if r == nil then return true end
    if type(r) == "string" then r = { r } end
    return type(r) == "table" and has(r, what)
end

local function reset(p, m)
    local t = T(p)
    if not t then return end
    if wants(m, "parts") then
        for i = #t.piece_order, 1, -1 do
            local id = t.piece_order[i]
            if t.start[id] == nil then
                table.remove(t.piece_order, i)
                t.pieces[id] = nil
                p.state.parts[id] = nil
            end
        end
        for _, id in ipairs(t.piece_order) do
            local ps = R.part_state(p, id)
            ps.float = nil
            local s = t.pieces[id]
            ps.values = ps.values or {}
            for _, k in ipairs(PIECE_VALUES) do ps.values[k] = s[k] end
        end
        place_all(p)
        for _, src in pairs(t.sources) do
            local c = src.spec.count
            src.left = (c ~= "infinite" and c) or nil
        end
        for _, st in ipairs(t.list) do if st.kind == "pages" then t.page[st.id] = st.tabs[1] and st.tabs[1].id end end
        t.scroll = {}
        seed_places(p)
    elseif wants(m, "hand") and t.hand then
        for _, piece in ipairs(K.contents(p, t.hand)) do K.send_back(p, piece) end
    end
    for _, st in ipairs(t.list) do
        if st.entry.reset then st.entry.reset(p, st.spec) end
    end
end

K.base_hook("structures", {
    enter = enter,
    parts = function(p, m, out)
        local t = T(p)
        if not t then return end
        for _, st in ipairs(t.list) do
            local raw = st.entry.build and st.entry.build(p, st.spec) or {}
            for _, part in ipairs(raw) do
                if page_shown(p, part.page) then out[#out + 1] = part end
            end
        end
        for _, part in ipairs(source_parts(p)) do out[#out + 1] = part end
        for _, part in ipairs(piece_parts(p, false)) do out[#out + 1] = part end
        for _, part in ipairs(piece_parts(p, true)) do out[#out + 1] = part end
    end,
    tick = function(p, ms, m)
        local t = T(p)
        if not t then return end
        for _, st in ipairs(t.list) do
            if st.entry.tick then st.entry.tick(p, ms, st.spec) end
        end
    end,
    reset = reset,
})

-- ── asking about places ─────────────────────────────────────────────────────
function K.structure(p, sid)
    local t = T(p)
    return t and t.by[sid]
end

function K.place(p, id)
    local t = T(p)
    return t and t.place[id]
end

-- Every place of a structure (or of all), in order.
function K.places(p, sid)
    local t = T(p)
    if not t then return {} end
    local src = sid and (t.by[sid] and t.by[sid].places or {}) or t.order
    local out = {}
    for i, id in ipairs(src) do out[i] = id end
    return out
end

-- How a question about neighbors is put: "4" (the default: across sides), "8" (corners too), or { diagonal,
-- walls (across walls too), free (only empty places) }.
local function ask(opts)
    if opts == "8" then return { diagonal = true } end
    if type(opts) == "table" then return opts end
    return {}
end

local function usable(p, e, o)
    if e.diag and not o.diagonal then return false end
    if e.wall and not o.walls then return false end
    if o.free and #T(p).inside[e.to] > 0 then return false end
    if o.avoid and has(o.avoid, e.to) then return false end
    return true
end

-- The places next to a place: across sides for a grid (corners with "8"), the linked nodes of a graph, the next
-- and the one before on a track or a row of slots, both sides and the overlapping sectors of a ring.
function K.neighbors(p, id, opts)
    local t = T(p)
    local info = t and t.place[id]
    if not info then return {} end
    local o = ask(opts)
    local out, seen = {}, {}
    for _, e in ipairs(info.adj) do
        if usable(p, e, o) and not seen[e.to] then
            seen[e.to] = true
            out[#out + 1] = e.to
        end
    end
    return out
end

-- The place n steps (default 1) from a place in a direction: up, down, left, right, up_left, up_right, down_left,
-- down_right (square); e, w, ne, nw, se, sw (hex); cw, ccw, in, out (ring); next, back (tracks, slots, stacks).
-- nil when a step leaves the structure or meets a wall (opts.walls: walls let through).
function K.step(p, id, dir, n, opts)
    local t = T(p)
    if not t then return nil end
    local o = copy(ask(opts))
    local at = id
    for _ = 1, n or 1 do
        local info = t.place[at]
        if not info then return nil end
        local nxt
        for _, e in ipairs(info.adj) do
            if e.dir == dir then
                if e.wall and not o.walls then return nil end
                nxt = e.to
                break
            end
        end
        if not nxt then return nil end
        at = nxt
    end
    return at
end

-- Whether a piece can go straight from one place to the next (linked, no wall between).
function K.open_between(p, a, b)
    local info = K.place(p, a)
    for _, e in ipairs(info and info.adj or {}) do
        if e.to == b and not e.wall then return true end
    end
    return false
end

-- A graph's links ({ id, a, b, kind, length, directed }), of one structure or of all.
function K.links(p, sid)
    local t = T(p)
    local out = {}
    for _, st in ipairs(t and t.list or {}) do
        if sid == nil or st.id == sid then
            for _, l in ipairs(st.links or {}) do out[#out + 1] = copy(l) end
        end
    end
    return out
end

-- The shortest way between two places, both included (by link lengths on a graph), or nil. opts as for neighbors;
-- with `free`, the places on the way must be empty (the last need not be).
function K.path(p, from, to, opts)
    local t = T(p)
    if not t or not t.place[from] or not t.place[to] then return nil end
    local o = ask(opts)
    local dist, prev, done = { [from] = 0 }, {}, {}
    while true do
        local best, bd
        for id, d in pairs(dist) do
            if not done[id] and (bd == nil or d < bd or (d == bd and id < best)) then best, bd = id, d end
        end
        if not best then return nil end
        if best == to then break end
        done[best] = true
        for _, e in ipairs(t.place[best].adj) do
            local ok = usable(p, e, { diagonal = o.diagonal, walls = o.walls, avoid = o.avoid })
            if ok and o.free and e.to ~= to and #t.inside[e.to] > 0 then ok = false end
            if ok then
                local nd = bd + (e.length or 1)
                if dist[e.to] == nil or nd < dist[e.to] then
                    dist[e.to], prev[e.to] = nd, best
                end
            end
        end
    end
    local out = { to }
    while out[1] ~= from do table.insert(out, 1, prev[out[1]]) end
    return out
end

-- The place under a point in the scene (the last drawn first), or nil.
function K.place_at(p, x, y)
    local t = T(p)
    if not t then return nil end
    for i = #t.order, 1, -1 do
        local info = t.place[t.order[i]]
        if page_shown(p, info.page) and t.order[i] ~= t.hand then
            local bx, by, bw, bh = placed_box(p, info)
            if info.poly then
                if inside_poly(placed_poly(p, info), x, y) then return info.id end
            elseif x >= bx and y >= by and x < bx + bw and y < by + bh then
                return info.id
            end
        end
    end
    return nil
end

-- The place whose middle is nearest a point, within `within` (any distance when nil), that takes the piece if one
-- is named.
function K.nearest(p, x, y, within, piece)
    local t = T(p)
    if not t then return nil end
    local best, bd
    for _, id in ipairs(t.order) do
        local info = t.place[id]
        if id ~= t.hand and page_shown(p, info.page) and (piece == nil or K.can_put(p, piece, id)) then
            local bx, by, bw, bh = placed_box(p, info)
            local cx, cy = info.cx + (bx - info.x) + (bw - info.w) / 2, info.cy + (by - info.y) + (bh - info.h) / 2
            local d = math.sqrt((cx - x) ^ 2 + (cy - y) ^ 2)
            if (within == nil or d <= within) and (bd == nil or d < bd) then best, bd = id, d end
        end
    end
    return best
end

-- ── contents ────────────────────────────────────────────────────────────────
function K.contents(p, place)
    local t = T(p)
    local out = {}
    for i, id in ipairs(t and t.inside[place] or {}) do out[i] = id end
    return out
end

function K.top(p, place)
    local t = T(p)
    local list = t and t.inside[place]
    return list and list[#list]
end

function K.where(p, piece)
    local t = T(p)
    return t and t.where[piece]
end

-- Where a piece began (nil for one made since).
function K.home(p, piece)
    local t = T(p)
    local at = t and t.start[piece]
    return at or nil
end

local function kind_of(p, piece)
    local t = T(p)
    return K.get(p, piece, "kind") or (t.pieces[piece] and t.pieces[piece].kind)
end

local function size_of(p, piece)
    return tonumber(K.get(p, piece, "size")) or tonumber(K.get(p, piece, "value"))
end

-- Whether a piece may go into a place: true, or false and why (no_place, not_accepted, full, rule).
function K.can_put(p, piece, place)
    local t = T(p)
    local info = t and t.place[place]
    if not info then return false, "no_place" end
    if t.where[piece] == place then return true end
    local acc = as_list(info.accepts)
    if acc and #acc > 0 and not has(acc, "*") and not has(acc, kind_of(p, piece)) then return false, "not_accepted" end
    if info.capacity and #t.inside[place] >= info.capacity then return false, "full" end
    local st = t.by[info.structure]
    local top = K.top(p, place)
    if st.kind == "stack" and top then
        local rule = st.spec.rule or "any"
        if rule == "smaller_on_larger" then
            local a, b = size_of(p, piece), size_of(p, top)
            if a and b and a >= b then return false, "rule" end
        elseif rule == "same_kind" and kind_of(p, piece) ~= kind_of(p, top) then
            return false, "rule"
        end
    end
    return true
end

-- Whether a piece may be taken from where it is (from a stack taken from the top: only the top piece).
function K.can_take(p, piece)
    local t = T(p)
    local place = t and t.where[piece]
    if not place then return t ~= nil end
    local st = t.by[t.place[place].structure]
    if st.kind == "stack" and (st.spec.take or "top") == "top" then return K.top(p, place) == piece end
    return true
end

-- A piece put into a place (unless it may not: false and why; opts.force puts it all the same). Its `pos` value
-- changes, and `move` is raised with { from, to } (not with opts.quiet).
function K.put(p, piece, place, opts)
    local t = T(p)
    if not t then return false, "no_structures" end
    opts = opts or {}
    if not opts.force then
        local ok, why = K.can_put(p, piece, place)
        if not ok then return false, why end
    end
    if t.where[piece] == place then return true end
    local from = place_piece(p, piece, place)
    R.part_state(p, piece).float = nil
    if opts.quiet then
        local ps = R.part_state(p, piece)
        ps.values = ps.values or {}
        ps.values.pos = place
    else
        K.set(p, piece, "pos", place)
        K.emit(p, "move", piece, { from = from, to = place })
    end
    return true
end

-- A piece taken off the board (not drawn; it can be put again).
function K.remove(p, piece, opts)
    local t = T(p)
    if not t or not t.where[piece] then return end
    local from = place_piece(p, piece, nil)
    if opts and opts.quiet then
        R.part_state(p, piece).values.pos = nil
    else
        K.set(p, piece, "pos", nil)
        K.emit(p, "move", piece, { from = from })
    end
end

-- A new piece ({ id, kind, value, size, color, label, looks, ... }), put in a place if one is named; its id.
function K.add_piece(p, spec, place)
    local t = T(p)
    if not t then return nil end
    local id = new_piece(p, copy(spec), nil)
    if place then K.put(p, id, place, { force = true }) end
    return id
end

-- The hand: the puzzle's own holding place (one is made when the puzzle declares none).
function K.hold(p, piece)
    local t = T(p)
    if not t or not t.hand then return false, "no_hand" end
    if not K.can_take(p, piece) then return false, "not_top" end
    return K.put(p, piece, t.hand)
end

-- The piece held last, or nil.
function K.held(p)
    local t = T(p)
    return t and t.hand and K.top(p, t.hand)
end

-- A copy of a source's piece, put in the place named (else the hand); nil when the source has run out or the
-- place will not take it.
function K.issue(p, source, place)
    local t = T(p)
    local src = t and t.sources[source]
    if not src then return nil end
    if src.left and src.left <= 0 then return nil end
    local s = copy(src.spec.piece)
    s.kind = s.kind or src.spec.kind
    s.color = s.color or src.spec.color
    s.from_source = source
    local id = new_piece(p, s, nil)
    local ok = K.put(p, id, place or t.hand)
    if not ok then
        for i = #t.piece_order, 1, -1 do if t.piece_order[i] == id then table.remove(t.piece_order, i) end end
        t.pieces[id] = nil
        p.state.parts[id] = nil
        return nil
    end
    if src.left then src.left = src.left - 1 end
    return id
end

-- A piece sent back: to its structure's return_to, else where it began, else (a source's copy) into its source.
function K.send_back(p, piece)
    local t = T(p)
    if not t then return end
    local s = t.pieces[piece] or {}
    local st = t.by[t.made_by[piece] or ""]
    local to = st and st.spec.return_to or t.start[piece]
    if s.from_source and not to then
        K.remove(p, piece)
        local src = t.sources[s.from_source]
        if src and src.left then src.left = src.left + 1 end
        for i = #t.piece_order, 1, -1 do if t.piece_order[i] == piece then table.remove(t.piece_order, i) end end
        t.pieces[piece] = nil
        return
    end
    if to then K.put(p, piece, to, { force = true }) end
end

-- ── pages ───────────────────────────────────────────────────────────────────
function K.page(p, sid)
    local t = T(p)
    return t and t.page[sid]
end

-- The page shown changed; held pieces go back unless the pages let them be carried across (move_between).
function K.show_page(p, sid, name)
    local t = T(p)
    local st = t and t.by[sid]
    if not st or st.kind ~= "pages" or t.page[sid] == name then return end
    t.page[sid] = name
    if st.spec.move_between == false and t.hand then
        for _, piece in ipairs(K.contents(p, t.hand)) do K.send_back(p, piece) end
    end
end

-- ── reading a structure as a whole ──────────────────────────────────────────
-- In place order, the top piece's value named (its id when no name is given; false for an empty place).
function K.values_by_place(p, sid, name)
    local out = {}
    for i, id in ipairs(K.places(p, sid)) do
        local top = K.top(p, id)
        if top == nil then out[i] = false
        elseif name == nil then out[i] = top
        else
            local v = K.get(p, top, name)
            if v == nil then v = false end
            out[i] = v
        end
    end
    return out
end

-- Whether a place holds its recipe (zone = { kind = count, ... }) exactly, and the share of the recipe there.
function K.zone_holds(p, place)
    local info = K.place(p, place)
    if not info or type(info.zone) ~= "table" then return false, 0 end
    local counts = {}
    for _, piece in ipairs(K.contents(p, place)) do
        local k = kind_of(p, piece) or "?"
        counts[k] = (counts[k] or 0) + 1
    end
    local want, got, exact = 0, 0, true
    for k, n in pairs(info.zone) do
        want = want + n
        got = got + math.min(n, counts[k] or 0)
        if (counts[k] or 0) ~= n then exact = false end
    end
    for k in pairs(counts) do if info.zone[k] == nil then exact = false end end
    return exact, want > 0 and got / want or 1
end

-- ── for the solver: pieces carried between places ───────────────────────────
-- Each structure kind answers, for the authoring solver, on a base puzzle with no goals of its own (one its maker's
-- own code judges; nothing here runs while a game is played):
--   solve(p, spec, wants)          the commands toward the first of `wants` it can move toward (with no wants: its
--                                  own answer, a graph's route drawn for a `path` goal), each one of
--                                  { piece = ID, place = ID } (that piece there), { place = ID, value = V, name = N }
--                                  (a piece whose value N is V on top there; no name: that piece), { place = ID,
--                                  count = N } (so many pieces there); nil when it can do nothing toward them
--   solve_moves(p, spec, targets)  every piece moved to each of its places, by the puzzle's own inputs (its takes,
--                                  else the maker's clicks on the piece and then on the place)
--   solve_state(p, spec)           its arrangement: each place's pieces in order, the page shown, the first piece
--                                  shown, each of its sources' copies left
local function judged_base(p) return p.kind == "make" and p.make ~= nil and p.make.goals == nil and p.make.answers == nil end

local function st_of(p, spec)
    local t = T(p)
    if not (t and type(spec) == "table") then return nil end
    if t.of_spec[spec] then return t.of_spec[spec] end
    for _, st in ipairs(t.list) do if st.spec == spec then return st end end
    return nil
end

local function alike(a, b) return a == b or (a ~= nil and b ~= nil and tostring(a) == tostring(b)) end

-- (One piece, of those that pass `test`, brought to the place: one the place takes first, one it may not take only
-- after them, so that the game judges.)
local function bring_to(p, place, test)
    local later = {}
    for _, piece in ipairs(K.solve_movable and K.solve_movable(p) or {}) do
        if K.where(p, piece) ~= place and test(piece) then
            local on = K.where(p, piece)
            local free = (on == nil or K.can_take(p, piece)) and (on == nil or K.can_put(p, piece, place))
            if free then
                local cmds = K.solve_bring and K.solve_bring(p, piece, place)
                if cmds then return cmds end
            else
                later[#later + 1] = piece
            end
        end
    end
    for _, piece in ipairs(later) do
        local cmds = K.solve_bring and K.solve_bring(p, piece, place)
        if cmds then return cmds end
    end
    return nil
end

local function structure_solve(p, spec, wants)
    if wants == nil then
        local st = st_of(p, spec)
        if st and st.kind == "graph" and K.solve_path then return K.solve_path(p) end
        return nil
    end
    if not judged_base(p) or type(wants) ~= "table" or not st_of(p, spec) then return nil end
    for _, w in ipairs(wants) do
        local cmds
        if w.piece and w.place then
            if K.where(p, w.piece) ~= w.place and K.solve_bring then cmds = K.solve_bring(p, w.piece, w.place) end
        elseif w.place and w.count then
            if #K.contents(p, w.place) < w.count then cmds = bring_to(p, w.place, function() return true end) end
        elseif w.place and w.value ~= nil then
            local top = K.top(p, w.place)
            local now = top and (w.name and K.get(p, top, w.name) or top)
            if not alike(now, w.value) then
                cmds = bring_to(p, w.place, function(piece)
                    if w.name == nil then return piece == w.value end
                    return alike(K.get(p, piece, w.name), w.value)
                end)
            end
        end
        if cmds then return cmds end
    end
    return nil
end

local function structure_moves(p, spec)
    local st = judged_base(p) and st_of(p, spec)
    if not st or not K.solve_bring then return nil end
    local out = {}
    for _, piece in ipairs(K.solve_movable and K.solve_movable(p) or {}) do
        local at = K.where(p, piece)
        for _, place in ipairs(st.places) do
            if place ~= at and place ~= piece and #out < 60 then
                local cmds = K.solve_bring(p, piece, place)
                if cmds then out[#out + 1] = cmds end
            end
        end
    end
    return out
end

local function structure_state(p, spec)
    local st = judged_base(p) and st_of(p, spec)
    if not st then return nil end
    local t = T(p)
    local out = { places = {}, page = t.page[st.id], scroll = t.scroll[st.id], left = {} }
    for _, place in ipairs(st.places) do out.places[place] = K.contents(p, place) end
    for _, id in ipairs(t.source_order) do
        local src = t.sources[id]
        if src.structure == st.id then out.left[id] = src.left or "endless" end
    end
    return out
end

for _, name in ipairs({ "grid", "graph", "slots", "stack", "track", "tray", "hand", "pages" }) do
    local kind = K.structure_kinds[name]
    if kind then
        kind.solve, kind.solve_moves, kind.solve_state = structure_solve, structure_moves, structure_state
    end
end
end
