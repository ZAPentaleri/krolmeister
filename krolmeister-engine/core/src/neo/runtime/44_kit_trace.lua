-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: tracing strokes over a stencil ──────────────────────────────────
-- The take `trace`: the player draws strokes on the part with the pointer (pressed, moved, let go). Each stroke is
-- compared with the part's stencil (`strokes`, points in the part's own box): a path to follow, within `tolerance`
-- points, from its first point to its last (`direction`), or marks to pass through in turn. With `order` the strokes
-- are judged in the order listed, else against any still to draw. A stroke that fits is kept in ink; one that fits
-- none is a miss (`miss`: erased, a wrong try, all begun again, or kept). With no stencil, every stroke is kept
-- (free drawing). The part holds the values strokes (done), stroke (the next to draw; 0 when all are done), misses and
-- score (the last stroke's fit, 0 to 100). Raises `trace` ({ stroke, ok, score }) as each stroke ends.
-- The goal kind `traced`: every stroke of the parts' stencils drawn (or `count` strokes, for free drawing).
-- The preset `trace`: a sheet with a stencil, solved when every stroke is traced.
do
local K = R.kit

K.add_event("trace")

local function num(v, d) return type(v) == "number" and v or d end
local function clamp(v, a, b) return math.max(a, math.min(b, v)) end

-- ── a stencil ───────────────────────────────────────────────────────────────
-- Points given as a flat list { x1, y1, x2, y2, ... } or as pairs { { x, y }, ... }: a list of { x, y }.
local function points_of(list)
    local out = {}
    if type(list) ~= "table" then return out end
    if type(list[1]) == "table" then
        for _, pt in ipairs(list) do
            if type(pt) == "table" then out[#out + 1] = { num(pt[1] or pt.x, 0), num(pt[2] or pt.y, 0) } end
        end
    else
        for i = 1, #list - 1, 2 do out[#out + 1] = { num(list[i], 0), num(list[i + 1], 0) } end
    end
    return out
end

-- A stencil stroke: a list of points (a path), or { path = points } or { marks = points }, with its own `tolerance`
-- and `label` if given.
local function stroke_of(s)
    if type(s) ~= "table" then return nil end
    local st = { kind = "path" }
    if s.marks then
        st.kind, st.pts = "marks", points_of(s.marks)
    elseif s.path then
        st.pts = points_of(s.path)
    else
        st.pts = points_of(s)
    end
    st.tolerance, st.label = s.tolerance, s.label
    if #st.pts == 0 then return nil end
    if #st.pts == 1 then st.kind = "marks" end
    return st
end

local stencils = setmetatable({}, { __mode = "k" })

local function stencil_of(o)
    local s = stencils[o]
    if not s then
        s = {}
        for _, x in ipairs(type(o.strokes) == "table" and o.strokes or {}) do
            local st = stroke_of(x)
            if st then s[#s + 1] = st end
        end
        stencils[o] = s
    end
    return s
end

-- ── geometry ────────────────────────────────────────────────────────────────
local function dist(a, b) return math.sqrt((a[1] - b[1]) ^ 2 + (a[2] - b[2]) ^ 2) end

local function seg_dist(pt, a, b)
    local dx, dy = b[1] - a[1], b[2] - a[2]
    local len2 = dx * dx + dy * dy
    if len2 == 0 then return dist(pt, a) end
    local t = clamp(((pt[1] - a[1]) * dx + (pt[2] - a[2]) * dy) / len2, 0, 1)
    return dist(pt, { a[1] + t * dx, a[2] + t * dy })
end

local function line_dist(pt, pts)
    if #pts == 1 then return dist(pt, pts[1]) end
    local best = math.huge
    for i = 2, #pts do best = math.min(best, seg_dist(pt, pts[i - 1], pts[i])) end
    return best
end

local function length_of(pts)
    local n = 0
    for i = 2, #pts do n = n + dist(pts[i - 1], pts[i]) end
    return n
end

-- n points evenly spaced along a line.
local function resample(pts, n)
    local out = { { pts[1][1], pts[1][2] } }
    local total = length_of(pts)
    if total == 0 or n < 2 then
        for i = 2, n do out[i] = { pts[1][1], pts[1][2] } end
        return out
    end
    local step, seg, into, walked = total / (n - 1), 2, 0, 0
    for i = 2, n - 1 do
        local want = step * (i - 1)
        while seg <= #pts do
            local d = dist(pts[seg - 1], pts[seg])
            if walked + d >= want then
                into = d > 0 and (want - walked) / d or 0
                break
            end
            walked = walked + d
            seg = seg + 1
        end
        local a, b = pts[seg - 1] or pts[#pts], pts[seg] or pts[#pts]
        out[i] = { a[1] + (b[1] - a[1]) * into, a[2] + (b[2] - a[2]) * into }
    end
    out[n] = { pts[#pts][1], pts[#pts][2] }
    return out
end

local function reversed(pts)
    local out = {}
    for i = #pts, 1, -1 do out[#out + 1] = pts[i] end
    return out
end

-- How well a drawn line fits a path, 0 to 1 for each test: the share of the path near the line (cover), of the line
-- near the path (inside), and of points matched in turn along both (way).
local function fit_path(st, drawn, tol, n)
    local s = resample(st.pts, n)
    local d = resample(drawn, n)
    local cover, inside, way, back = 0, 0, 0, 0
    for i = 1, n do
        if line_dist(s[i], drawn) <= tol then cover = cover + 1 end
        if line_dist(d[i], st.pts) <= tol then inside = inside + 1 end
        if dist(s[i], d[i]) <= 2 * tol then way = way + 1 end
        if dist(s[i], d[n + 1 - i]) <= 2 * tol then back = back + 1 end
    end
    return cover / n, inside / n, way / n, back / n
end

-- How many of the marks a drawn line passes within tol of, in turn.
local function fit_marks(st, drawn, tol)
    local at, found = 1, 0
    for _, mark in ipairs(st.pts) do
        local hit
        for j = at, #drawn do
            local near = j > 1 and seg_dist(mark, drawn[j - 1], drawn[j]) or dist(mark, drawn[j])
            if near <= tol then hit = j break end
        end
        if not hit then break end
        found, at = found + 1, hit
    end
    return found / #st.pts
end

-- Whether a drawn line fits a stencil stroke, and its score (0 to 100).
local function judge(st, drawn, o)
    local tol = num(st.tolerance, o.tolerance)
    local need = o.coverage / 100
    if st.kind == "marks" then
        local f = fit_marks(st, drawn, tol)
        if o.direction == "either" and f < 1 then f = math.max(f, fit_marks(st, reversed(drawn), tol)) end
        return f >= 1, math.floor(f * 100 + 0.5)
    end
    local cover, inside, way, back = fit_path(st, drawn, tol, o.samples)
    if o.direction == "either" then way = math.max(way, back) end
    local ok = cover >= need and way >= need and inside >= o.inside / 100
    return ok, math.floor(math.min(cover, inside, way) * 100 + 0.5)
end

-- ── a part's strokes ────────────────────────────────────────────────────────
local function TR(p)
    local t = p.kit.trace
    if not t then
        t = {}
        p.kit.trace = t
    end
    return t
end

local function state_of(p, id)
    local t = TR(p)
    local s = t[id]
    if not s then
        s = { done = {}, ink = {}, misses = 0, score = 0 }
        t[id] = s
    end
    return s
end

local function box(p, id)
    local part = p.by_id and p.by_id[id]
    if not part then return nil end
    if part.poly then
        local x1, y1, x2, y2 = math.huge, math.huge, -math.huge, -math.huge
        for i = 1, #part.poly, 2 do
            x1, x2 = math.min(x1, part.poly[i]), math.max(x2, part.poly[i])
            y1, y2 = math.min(y1, part.poly[i + 1]), math.max(y2, part.poly[i + 1])
        end
        return x1, y1, x2 - x1, y2 - y1
    end
    return part.x, part.y, part.w, part.h
end

local function next_stroke(p, id, o)
    local s = state_of(p, id)
    for i = 1, #stencil_of(o) do if not s.done[i] then return i end end
    return 0
end

local function count_done(s)
    local n = 0
    for _ in pairs(s.done) do n = n + 1 end
    return n
end

local function show_values(p, id, o)
    local s = state_of(p, id)
    local free = #stencil_of(o) == 0
    K.set(p, id, "strokes", free and #s.ink or count_done(s))
    K.set(p, id, "stroke", free and 0 or next_stroke(p, id, o))
    K.set(p, id, "misses", s.misses)
    K.set(p, id, "score", s.score)
end

local function clear(p, id, o)
    local s = state_of(p, id)
    s.done, s.ink, s.cur = {}, {}, nil
    show_values(p, id, o)
end

-- A stroke let go: judged against the stencil, kept or missed.
local function finish(p, id, o, s)
    local cur = s.cur
    s.cur = nil
    if not cur or #cur.pts < 2 or length_of(cur.pts) < o.min_length then return end
    local stencil = stencil_of(o)
    if #stencil == 0 then
        s.ink[#s.ink + 1] = cur
        s.score = 100
        show_values(p, id, o)
        K.emit(p, "trace", id, { stroke = #s.ink, ok = true, score = 100 })
        return
    end
    local best, best_score = nil, -1
    for i, st in ipairs(stencil) do
        if not s.done[i] then
            local ok, score = judge(st, cur.pts, o)
            if ok then
                s.done[i], s.score = true, score
                cur.stroke = i
                s.ink[#s.ink + 1] = cur
                show_values(p, id, o)
                K.emit(p, "trace", id, { stroke = i, ok = true, score = score })
                return
            end
            if score > best_score then best, best_score = i, score end
            if o.order then break end
        end
    end
    s.misses, s.score = s.misses + 1, math.max(0, best_score)
    if o.miss == "keep" then s.ink[#s.ink + 1] = cur end
    show_values(p, id, o)
    K.emit(p, "trace", id, { stroke = best, ok = false, score = s.score })
    if o.miss == "restart" then clear(p, id, o) end
    if o.miss == "wrong" or o.miss == "restart" then K.wrong(p, o.wrong_text) end
end

-- ── the take ────────────────────────────────────────────────────────────────
local OWN = {
    { id = "strokes", type = "list", default = {}, group = "stencil", label = "Stencil strokes",
        help = "Each stroke a list of points in the part's box (x1, y1, x2, y2, ...), or { path = ... } or { marks = ... } with its own tolerance; none: free drawing" },
    { id = "tolerance", type = "number", default = 14, min = 1, by_level = true, group = "judging", label = "Tolerance (points)",
        help = "How far a drawn stroke may stray from the stencil" },
    { id = "order", type = "bool", default = true, group = "judging", label = "Strokes in order",
        help = "Each stroke is judged against the next one listed; off: against any still to draw" },
    { id = "direction", type = "choice", default = "forward", choices = { "forward", "either" }, group = "judging",
        label = "Direction", help = "forward: from a stroke's first point to its last; either: both ways" },
    { id = "coverage", type = "int", default = 85, min = 1, max = 100, by_level = true, group = "judging",
        label = "Stencil covered (%)", help = "The share of the stencil stroke the drawn one must pass near, in turn" },
    { id = "inside", type = "int", default = 85, min = 0, max = 100, by_level = true, group = "judging",
        label = "Stroke on the stencil (%)", help = "The share of the drawn stroke that must lie near the stencil" },
    { id = "samples", type = "int", default = 32, min = 4, max = 256, group = "judging", label = "Points compared",
        help = "How many points along each stroke are compared" },
    { id = "min_length", type = "number", default = 8, min = 0, group = "judging", label = "Shortest stroke (points)",
        help = "A shorter stroke is taken as a click and ignored" },
    { id = "miss", type = "choice", default = "wrong", choices = { "erase", "wrong", "restart", "keep" }, group = "judging",
        label = "A stroke that fits none", help = "erase: it vanishes; wrong: it vanishes and counts a wrong try; restart: every stroke is erased and a wrong try counted; keep: it stays as a stray mark" },
    { id = "wrong_text", type = "text", group = "judging", label = "Said on a wrong stroke",
        help = "The words of a wrong try (none: the puzzle's own)" },
    { id = "show_stencil", type = "choice", default = "all", choices = { "all", "next", "none" }, group = "look",
        label = "Stencil shown", help = "all: every stroke still to draw; next: only the next; none: hidden (a picture may show it)" },
    { id = "show_start", type = "bool", default = true, group = "look", label = "Start marked",
        help = "A dot where each shown stroke begins" },
    { id = "stencil_color", type = "text", default = "stone", group = "look", label = "Stencil color",
        help = "The color of the stencil's lines" },
    { id = "stencil_width", type = "int", default = 3, min = 1, group = "look", label = "Stencil width",
        help = "The width of the stencil's lines" },
    { id = "line_color", type = "text", default = "ink", group = "look", label = "Ink color",
        help = "The color of the strokes drawn" },
    { id = "width", type = "int", default = 6, min = 1, group = "look", label = "Ink width", help = "The width of a stroke drawn" },
    { id = "width_by_speed", type = "bool", default = false, group = "look", label = "Width by speed",
        help = "A brush: slow strokes are drawn at the full width, fast ones thinner" },
    { id = "min_width", type = "int", default = 2, min = 1, group = "look", label = "Thinnest ink",
        help = "The width of the fastest strokes (width by speed)" },
    { id = "fast", type = "number", default = 1.5, min = 0.01, group = "look", label = "Fast (points per ms)",
        help = "The speed at which a stroke is drawn thinnest (width by speed)" },
}

local schema = K.take_common(OWN)

K.register("take", "trace", {
    schema = schema,
    attach = function(p, part, o)
        if not part.act then part.act = function() end end
        local t = TR(p)
        t.opts = t.opts or {}
        t.opts[part.id] = o
        if not state_of(p, part.id).shown then
            state_of(p, part.id).shown = true
            show_values(p, part.id, o)
        end
    end,
    tick = function(p)
        local d, up = K.take_down(p), K.take_up(p)
        for _, l in ipairs(K.take_parts(p, "trace")) do
            local g = (d and d.id == l.id and d) or (up and up.id == l.id and up) or nil
            local s = state_of(p, l.id)
            if g and K.take_gate(p, l.id, l.o) then
                local bx, by = box(p, l.id)
                bx, by = bx or 0, by or 0
                local px, py = p.pointer.x, p.pointer.y
                if g == up then px, py = up.x2 or px, up.y2 or py end
                if not s.cur or s.cur.at ~= g.at then
                    s.cur = { at = g.at, pts = { { g.x - bx, g.y - by } }, widths = {}, last_ms = p.clock }
                end
                local cur = s.cur
                local pt = { px - bx, py - by }
                local last = cur.pts[#cur.pts]
                local step = dist(pt, last)
                if step >= 1 then
                    local w = l.o.width
                    if l.o.width_by_speed then
                        local speed = step / math.max(1, p.clock - cur.last_ms)
                        w = l.o.min_width + (l.o.width - l.o.min_width) * clamp(1 - speed / l.o.fast, 0, 1)
                    end
                    cur.pts[#cur.pts + 1] = pt
                    cur.widths[#cur.pts] = w
                    cur.last_ms = p.clock
                end
                if g.moved then K.take_swallow(p) end
                if g == up then finish(p, l.id, l.o, s) end
            elseif s.cur and not d then
                s.cur = nil
            end
        end
    end,
})

-- ── drawing ─────────────────────────────────────────────────────────────────
local function draw_line(pts, widths, ox, oy, color, width)
    for i = 2, #pts do
        local w = widths and widths[i] or width
        neo.draw.line(ox + pts[i - 1][1], oy + pts[i - 1][2], ox + pts[i][1], oy + pts[i][2], color, math.max(1, math.floor(w + 0.5)))
    end
end

K.register("look", "trace_ink", {
    draw = function(p, part, look, on, x, y, w, h)
        local id, o = part.trace_of, part.trace_opts
        if not (id and o) then return end
        local bx, by = box(p, id)
        if not bx then return end
        local s = state_of(p, id)
        local nxt = next_stroke(p, id, o)
        for i, st in ipairs(stencil_of(o)) do
            local shown = not s.done[i] and (o.show_stencil == "all" or (o.show_stencil == "next" and (i == nxt or not o.order)))
            if shown then
                if st.kind == "marks" then
                    for _, m in ipairs(st.pts) do neo.draw.circle(bx + m[1], by + m[2], math.max(3, o.stencil_width * 2), o.stencil_color, false) end
                else
                    draw_line(st.pts, nil, bx, by, o.stencil_color, o.stencil_width)
                end
                if o.show_start then neo.draw.circle(bx + st.pts[1][1], by + st.pts[1][2], math.max(3, o.stencil_width + 2), o.stencil_color, true) end
            end
        end
        for _, ink in ipairs(s.ink) do draw_line(ink.pts, ink.widths, bx, by, look.color or o.line_color, o.width) end
        if s.cur then draw_line(s.cur.pts, s.cur.widths, bx, by, look.color or o.line_color, o.width) end
    end,
})

K.base_hook("trace", {
    dress = function(p, m, out)
        local t = p.kit.trace
        if not (t and t.opts) then return end
        local live = {}
        for _, l in ipairs(K.take_parts(p, "trace")) do live[l.id] = l.o end
        for id, o in pairs(t.opts) do
            local bx, by, bw, bh = box(p, id)
            if live[id] and bx then
                out[#out + 1] = { id = "trace:" .. id, x = bx, y = by, w = bw, h = bh, look_kind = "trace_ink",
                    trace_of = id, trace_opts = o }
            end
        end
    end,
    reset = function(p, m)
        local t = p.kit.trace
        if not (t and t.opts) or not (K.resets(p, "parts") or K.resets(p, "values")) then return end
        for id, o in pairs(t.opts) do
            clear(p, id, o)
            state_of(p, id).misses = 0
            show_values(p, id, o)
        end
    end,
})

-- ── the goal ────────────────────────────────────────────────────────────────
-- traced: every stroke of each trace part's stencil drawn (`parts`, a selector; else every part that takes trace);
-- for free drawing, `count` strokes drawn on each.
local function traced_parts(p, spec)
    local out = {}
    if spec.parts and K.select then
        for _, id in ipairs(K.select(p, spec.parts)) do out[#out + 1] = id end
    else
        for _, l in ipairs(K.take_parts(p, "trace")) do out[#out + 1] = l.id end
    end
    return out
end

local function traced_count(p, spec)
    local t = p.kit.trace or {}
    local n, total = 0, 0
    for _, id in ipairs(traced_parts(p, spec)) do
        local o = t.opts and t.opts[id]
        if o then
            local s = state_of(p, id)
            local want = #stencil_of(o)
            if want == 0 then
                want = math.max(1, num(spec.count, 1))
                n = n + math.min(want, #s.ink)
            else
                n = n + count_done(s)
            end
            total = total + want
        end
    end
    return n, total
end

K.register("goal", "traced", {
    schema = {
        { id = "parts", type = "selector", group = "goal", label = "Parts traced (none: every one)",
            help = "The parts whose stencils must be traced" },
        { id = "count", type = "int", default = 1, min = 1, group = "goal", label = "Strokes (free drawing)",
            help = "For a part with no stencil: how many strokes drawn" },
    },
    check = function(p, spec)
        local n, total = traced_count(p, spec)
        return total > 0 and n >= total, total > 0 and n / total or 0
    end,
    count = function(p, spec) return traced_count(p, spec) end,
    ready = function(p, spec)
        local n, total = traced_count(p, spec)
        return total > 0 and n >= total
    end,
})

-- ── the solver's answer ─────────────────────────────────────────────────────
-- Every part drawn on: each stencil stroke not yet drawn traced along its own points (marks: through each in turn;
-- one mark: a short stroke across it), in the order listed; with no stencil, as many strokes as the goals `traced`
-- want (each across the part, a row apart). Nil where a part is not on the screen.
local function trace_answer(p)
    local out = {}
    for _, l in ipairs(K.take_parts(p, "trace")) do
        local sx, sy, sw, sh = K.solve_box(l.id)
        if not sx then return nil end
        local o, s = l.o, state_of(p, l.id)
        local stencil = stencil_of(o)
        if #stencil == 0 then
            local want = 1
            for _, g in ipairs(type(p.make.goals) == "table" and p.make.goals or {}) do
                if type(g) == "table" and g.kind == "traced" then want = math.max(want, num(g.count, 1)) end
            end
            for k = #s.ink + 1, want do
                local y = math.min(sh - 4, 10 + (k - 1) * 30)
                K.solve_stroke({ { 10, y }, { math.max(20, sw - 10), y } }, sx, sy, out)
            end
        else
            for i, st in ipairs(stencil) do
                if not s.done[i] then
                    local pts = st.pts
                    if #pts == 1 then pts = { { pts[1][1] - 12, pts[1][2] }, { pts[1][1] + 12, pts[1][2] } } end
                    K.solve_stroke(pts, sx, sy, out)
                end
            end
        end
    end
    return out
end
K.solve_by_take.trace = trace_answer

-- ── the preset ──────────────────────────────────────────────────────────────
local TAKE_KEYS = { "strokes", "tolerance", "order", "direction", "coverage", "inside", "samples", "min_length", "miss",
    "wrong_text", "show_stencil", "show_start", "stencil_color", "stencil_width", "line_color", "width", "width_by_speed",
    "min_width", "fast" }

local preset_schema = {
    { id = "sheet", type = "text", default = "sheet", group = "sheet", label = "Sheet's id", help = "The id of the part drawn on" },
    { id = "x", type = "int", group = "sheet", label = "Left (none: in the middle)", help = "The sheet's left edge" },
    { id = "y", type = "int", group = "sheet", label = "Top (none: in the middle)", help = "The sheet's top edge" },
    { id = "w", type = "int", default = 360, min = 16, group = "sheet", label = "Width", help = "The sheet's width" },
    { id = "h", type = "int", default = 280, min = 16, group = "sheet", label = "Height", help = "The sheet's height" },
    { id = "picture", type = "picture", group = "sheet", label = "Picture", help = "The sheet's picture (none: a plain sheet)" },
    { id = "color", type = "text", default = "paper", group = "sheet", label = "Color", help = "The plain sheet's color" },
    { id = "tool", type = "text", group = "sheet", label = "Needs held", help = "What must be held to draw (item:ID or tool:KIND); none: nothing" },
    { id = "tries", type = "int", default = 0, min = 0, by_level = true, group = "losing", label = "Lost after wrong strokes (0: never)",
        help = "How many wrong strokes lose the puzzle" },
    { id = "lose_outcome", type = "answer", default = "reset", group = "losing", label = "Outcome on losing",
        help = "What happens when the puzzle is lost" },
}
for _, o in ipairs(OWN) do preset_schema[#preset_schema + 1] = o end

K.preset("trace", {
    solve = function(p) return trace_answer(p) end,
    about = "A sheet with a stencil drawn on it: strokes traced over it with the pointer, each compared within a tolerance.",
    player = "Draws each stroke over the stencil, in order, from its start; a stroke too far off is wiped and counts as wrong.",
    examples = { "calligraphy over a model character", "tracing a signature", "drawing over marks to join them",
        "copying a symbol stroke by stroke", "connecting stars by drawing through them" },
    start = { strokes = { { 40, 140, 320, 140 }, { 180, 40, 180, 240 } } },
    schema = preset_schema,
    expand = function(o)
        local a = R.area
        local x = o.x or math.floor((a.w - o.w) / 2)
        local y = o.y or math.floor((a.h - o.h) / 2)
        local t = { take = "trace" }
        for _, k in ipairs(TAKE_KEYS) do t[k] = o[k] end
        if o.tool and o.tool ~= "" then t.needs = o.tool end
        local sheet = { id = o.sheet, x = x, y = y, w = o.w, h = o.h, takes = { t } }
        if o.picture then sheet.picture = o.picture else sheet.color = o.color end
        local m = { parts = { sheet }, goals = { { kind = "traced", parts = o.sheet } } }
        if o.tries > 0 then m.lose = { tries = o.tries, outcome = o.lose_outcome } end
        return m
    end,
})
end
