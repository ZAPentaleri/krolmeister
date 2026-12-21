-- Part of the Krolmeister Project (2019-2026).
-- ── presets: pieces and pictures ─────────────────────────────────────────────
-- The presets jigsaw, packing, edges, paint and layer_order, each a `make` definition built from its options. What
-- they need beyond the base is added here as kinds of the shared registries:
--   structures  shape_pieces (shapes of several cells dragged onto a grid, or free shapes laid over an outline;
--               turned, flipped, handed out by bins, laid on a turntable), panes (parts stacked in an order that the
--               player changes; drawn bottom first)
--   takes       piece_swap (a click picks a piece, a second click on another swaps them), ring_turn (every piece of
--               a ring moved one place on), paint_brush (a click chooses the brush), paint_cell (a click paints with
--               it; a right click clears; a painted picture tinted), pane_order (a click brings a pane to the front, a
--               right click sends it back), shape_flip (a click turns a shape over)
--   goals       shapes_cover (the shapes fill a board's cells to their heights, pegs on pegs, or cover an outline's
--               area), edges_match (every touching edge of the pieces matches), values_rising (a value rises along a
--               list of parts)
--   looks       shape_piece, shape_bin, edge_piece
do
local K = R.kit

local function num(v, d) return tonumber(v) or d end
local function area() return R.area or { w = 800, h = 520 } end
local function noop() end

-- The presets' own state of an open puzzle.
local function P5(p)
    p.kit.p5 = p.kit.p5 or { shapes = {}, panes = {} }
    return p.kit.p5
end

-- Text rows from "##/#." (or lines), or from a list of rows.
local function rows_of(v)
    local out = {}
    if type(v) == "table" then
        for i, r in ipairs(v) do out[i] = tostring(r) end
        return out
    end
    if type(v) ~= "string" then return out end
    for line in (v:gsub("\r", ""):gsub("\n", "/") .. "/"):gmatch("([^/]*)/") do out[#out + 1] = line end
    while #out > 0 and out[#out] == "" do out[#out] = nil end
    return out
end

local function widest(rows)
    local n = 0
    for _, r in ipairs(rows) do n = math.max(n, #r) end
    return n
end

-- A shuffle that depends on its seed alone (the kit's own formula), so a preset's board is the same for the same
-- options.
local function chance(seed)
    local s = math.floor(num(seed, 1)) % 2147483647
    if s <= 0 then s = s + 2147483646 end
    return function(n)
        s = s * 16807 % 2147483647
        return 1 + math.floor((s - 1) / 2147483646 * n)
    end
end

local function shuffled(list, roll)
    for i = #list, 2, -1 do
        local j = roll(i)
        list[i], list[j] = list[j], list[i]
    end
    return list
end

local function seed_of(o) return o.seed or (R.manifest and R.manifest.seed) or 1 end

local function as_list(v)
    if v == nil then return {} end
    if type(v) == "table" then return v end
    return { v }
end

-- A part's box as drawn last, else its place's.
local function box_of(p, id)
    local part = p.by_id and p.by_id[id]
    if part then return part.x, part.y, part.w, part.h end
    local info = K.place and K.place(p, id)
    if type(info) == "table" then return info.x, info.y, info.w, info.h end
end

-- The rule keys every preset here passes on to the base, and their options.
local RULES = {
    { id = "check", type = "text", default = "every_change", group = "Rules", label = "Judged (every_change, try, full, on:EVENT)" },
    { id = "answers", type = "list", group = "Rules", label = "More answers" },
    { id = "lose", type = "list", group = "Rules", label = "Losing" },
    { id = "progress", type = "list", group = "Rules", label = "Progress" },
    { id = "wrong_on", type = "list", group = "Rules", label = "Events that count as wrong" },
    { id = "reset", type = "list", group = "Rules", label = "What a reset clears" },
    { id = "services", type = "list", group = "Rules", label = "Services" },
    { id = "effects", type = "list", group = "Rules", label = "Effects added" },
    { id = "runners", type = "list", group = "Rules", label = "Runners added" },
    { id = "more_takes", type = "list", group = "Rules", label = "Takes added" },
}

-- Help lines for options whose label does not say enough; every other option's help is its label.
local HELP = {
    rows = "Rows of the board.", cols = "Columns of the board.", gap = "Space between the board's cells, in points.",
    picture = "The picture cut into the pieces.", shuffle = "The pieces start mixed (by the game's seed, or seed).",
    turn_label = "The Turn button's label.", layout = "The board: a grid, a ring of places, or a wheel turned against an outer ring.",
    cell_size = "A cell's size in points.", cx = "The ring's middle, from the left.", cy = "The ring's middle, from the top.",
    radius = "The ring's radius.", outer_radius = "The outer ring's radius (wheel).",
    match = "same: a mark meets its own; pairs: a mark meets the one listed with it.",
    start = "Where the pieces start.", palette_x = "The palette's left.", palette_y = "The palette's top.",
}

local function schema_of(list)
    local out = {}
    for _, o in ipairs(list) do out[#out + 1] = o end
    for _, o in ipairs(RULES) do out[#out + 1] = o end
    for _, o in ipairs(out) do
        if not o.help then o.help = HELP[o.id] or o.label end
    end
    return out
end

-- What each preset is, what the player does, the kinds of puzzle it makes, and a small definition that solves (for the
-- editor's puzzle types page).
local DESCRIBE = {
    jigsaw = { about = "Pieces with homes, snapping into place, turned in steps: gridded or round pieces, a scatter area or a tray, boards on pages or views.",
        player = "Drags each piece to its place and turns it until the picture is whole.",
        examples = { "a torn letter put back together", "a jigsaw of a photo", "a broken plate mended", "a map's pieces turned and placed" },
        start = { title = "A jigsaw", rows = 2, cols = 2 } },
    packing = { about = "Shapes turned, flipped and placed to fill a board or an outline, by cells or by covered area: stacked layers, pegs, bins, a turntable, pages, and shapes whose cells carry values adding up to totals.",
        player = "Places and turns the shapes until they fill the board.",
        examples = { "a box packed with oddly shaped parcels", "tiles fitted into a frame", "a tangram laid into an outline", "numbered runs dragged into a grid to totals" },
        start = { title = "Packing", board = { "###", "###" }, shapes = { { cells = { "##", "#." } }, { cells = { ".#", "##" } } } } },
    edges = { about = "Pieces set and turned so that every touching edge matches, on a grid, a ring or a wheel.",
        player = "Places and turns tiles until all neighboring edges match.",
        examples = { "tiles whose patterns run on across the edges", "a ring of symbols matched pair by pair", "dominoes laid to match" },
        start = { title = "Edges", turn_by = "click", shuffle = false, turned = false,
            pieces = { { edges = "-,a,b,-" }, { edges = "-,-,c,a" }, { edges = "b,d,-,-" }, { edges = "c,-,-,d" } } } },
    paint = { about = "Regions or cells filled from a palette, strictly or by matched colors; stamps, tints over pictures and a rule between neighbors.",
        player = "Picks a color and paints each region.",
        examples = { "a stained-glass window colored in", "a map colored so no neighbors match", "a picture by numbers" },
        start = { title = "Paint", rows = 2, cols = 2, palette = { "red", "blue" }, answer = { "rb", "br" } } },
    layer_order = { about = "Panes brought to the front or sent back until their layers make the picture.",
        player = "Clicks panes to bring them forward or send them back.",
        examples = { "transparent slides stacked into a picture", "stage scenery set in order", "overlays laid on a map" },
        start = { title = "Layers", start = { "house", "sky", "hill" } } },
}

local function described(name, spec)
    for k, v in pairs(DESCRIBE[name] or {}) do if spec[k] == nil then spec[k] = v end end
    return spec
end

local function with_rules(o, m)
    m.check = o.check
    m.answers, m.lose, m.progress, m.wrong_on, m.reset = o.answers, o.lose, o.progress, o.wrong_on, o.reset
    m.services, m.effects, m.runners = o.services, o.effects, o.runners
    m.takes = m.takes or {}
    for _, t in ipairs(type(o.more_takes) == "table" and o.more_takes or {}) do m.takes[#m.takes + 1] = t end
    return m
end

-- The options every take has (the take, the parts it is on, and its gates), before its own.
local function take_schema(list) return K.take_common(list) end

-- A gesture taken by a take or a structure here: the click it ends in does nothing more, and its release goes no
-- further.
local function swallow(p)
    if p.kit.takes then p.kit.takes.swallow = p.clock end
    if R.input and R.input.released then R.input.released = false end
end

-- ── piece_swap ──────────────────────────────────────────────────────────────
-- A click on a piece picks it (it shows `selected`); a click on another piece swaps the two places; a click on the
-- picked one puts it down. With `places`, a click on an empty place moves the picked piece there. Raises `pick`, then
-- `move` for each piece moved and `drop` on the place.
local function swap_click(p, id, o)
    local st = P5(p)
    local pick = st.swap_pick
    if K.where(p, id) ~= nil then
        if pick == nil then
            if K.can_take(p, id) then
                st.swap_pick = id
                K.emit(p, "pick", id, { part = id })
            end
            return
        end
        st.swap_pick = nil
        if pick == id then return end
        local a, b = K.where(p, pick), K.where(p, id)
        K.put(p, pick, b, { force = true, quiet = true })
        K.put(p, id, a, { force = true, quiet = true })
        K.emit(p, "changed", pick, { name = "pos", from = a, to = b })
        K.emit(p, "changed", id, { name = "pos", from = b, to = a })
        K.emit(p, "move", pick, { from = a, to = b })
        K.emit(p, "move", id, { from = b, to = a })
        K.emit(p, "drop", b, { piece = pick, slot = b, swap = id })
    elseif pick and o.places and K.place(p, id) then
        if K.can_put(p, pick, id) then
            st.swap_pick = nil
            K.put(p, pick, id)
            K.emit(p, "drop", id, { piece = pick, slot = id })
        end
    end
end

K.register("take", "piece_swap", {
    schema = take_schema({
        { id = "places", type = "bool", default = true, group = "swap", label = "A picked piece may go to an empty place", help = "On: a picked piece may also go to an empty place, not only swap with another." },
    }),
    attach = function(p, part, o)
        if P5(p).swap_pick == part.id then part.selected = true end
        if not part.act then part.act = noop end
        K.take_click(p, part.id, o, function(pp, rp) swap_click(pp, rp.id, o) end)
    end,
})

-- ── ring_turn ───────────────────────────────────────────────────────────────
-- A click moves every piece in the places of `structure` `by` places on (round the end to the start): a wheel
-- turned. Raises `move` for each piece and `rotate` on the part clicked ({ by }).
local function ring_turn(p, sid, by)
    local places = K.places(p, sid)
    local n = #places
    if n == 0 then return end
    local moves = {}
    for i, place in ipairs(places) do
        local to = places[((i - 1 + by) % n) + 1]
        for _, piece in ipairs(K.contents(p, place)) do moves[#moves + 1] = { piece, place, to } end
    end
    for _, mv in ipairs(moves) do K.put(p, mv[1], mv[3], { force = true, quiet = true }) end
    for _, mv in ipairs(moves) do
        K.emit(p, "changed", mv[1], { name = "pos", from = mv[2], to = mv[3] })
        K.emit(p, "move", mv[1], { from = mv[2], to = mv[3] })
    end
end

K.register("take", "ring_turn", {
    schema = take_schema({
        { id = "structure", type = "text", default = "inner", group = "ring", label = "The ring (a structure's id)", help = "The ring structure whose pieces the take turns." },
        { id = "by", type = "int", default = 1, group = "ring", label = "Places a click moves (-1: back)", help = "How many places a click moves the ring's pieces round (-1: back one)." },
    }),
    attach = function(p, part, o)
        if not part.act then part.act = noop end
        K.take_click(p, part.id, o, function(pp, rp)
            ring_turn(pp, o.structure, o.by)
            K.emit(pp, "rotate", rp.id, { by = o.by })
        end)
    end,
})

-- ── paint_brush and paint_cell ──────────────────────────────────────────────
-- A brush is a part whose values say what it paints: `paint` (its id, the value painted), `color` (the color the
-- painted part takes) and `stamp` (rows of a pattern, "#" painted, as text rows split by "/": the part clicked is
-- the pattern's middle, or its "x"). A click on a brush chooses it (it shows `selected`); `start`: chosen as the
-- puzzle opens.
K.register("take", "paint_brush", {
    schema = take_schema({
        { id = "start", type = "bool", default = false, group = "brush", label = "Chosen as the puzzle opens", help = "On: this brush is chosen as the puzzle opens." },
    }),
    attach = function(p, part, o)
        local st = P5(p)
        if st.brush == nil and o.start then st.brush = part.id end
        if st.brush == part.id then part.selected = true end
        if not part.act then part.act = noop end
        K.take_click(p, part.id, o, function(pp, rp)
            local s = P5(pp)
            local was = s.brush
            s.brush = rp.id
            K.emit(pp, "pick", rp.id, { part = rp.id, from = was })
        end)
    end,
})

-- The parts a stamp paints round the part clicked (a grid's cells, by row and column).
local function stamp_cells(p, id, stamp)
    local rows = rows_of(stamp)
    local r0, c0 = K.grid_place(p, id)
    local family = tostring(id):match("^(.-):%d+:%d+$")
    if not (r0 and family) or #rows == 0 then return { id } end
    local mr, mc = math.ceil(#rows / 2), math.ceil(widest(rows) / 2)
    for i, row in ipairs(rows) do
        local j = row:find("x", 1, true)
        if j then mr, mc = i, j end
    end
    local out = {}
    for i, row in ipairs(rows) do
        for j = 1, #row do
            local ch = row:sub(j, j)
            if ch == "#" or ch == "x" then
                local cell = family .. ":" .. (r0 + i - mr) .. ":" .. (c0 + j - mc)
                if p.by_id and p.by_id[cell] then out[#out + 1] = cell end
            end
        end
    end
    return out
end

-- What painting `to` over `was` gives with the `mix` list ({ a, b, to, color }, either order), or nil.
local function mixed(mix, was, to)
    if was == nil or type(mix) ~= "table" then return nil end
    for _, m in ipairs(mix) do
        local a, b = m.a or m[1], m.b or m[2]
        if (tostring(a) == tostring(was) and tostring(b) == tostring(to)) or (tostring(b) == tostring(was) and tostring(a) == tostring(to)) then
            return m.to or m[3], m.color
        end
    end
end

-- The color of what a brush paints (its `color` value), found among the brushes by its `paint` value.
local function brush_color(p, o, paint)
    for _, b in ipairs(K.select(p, o.brushes)) do
        if tostring(K.get(p, b, "paint")) == tostring(paint) then return K.get(p, b, "color") end
    end
end

local function paint(p, id, o, erase)
    local st = P5(p)
    local brush = st.brush
    if not erase and brush == nil then return end
    local targets = { id }
    local stamp = (not erase) and K.get(p, brush, "stamp")
    if stamp and stamp ~= "" then targets = stamp_cells(p, id, stamp) end
    for _, t in ipairs(targets) do
        if not (o.fixed and K.matches(p, o.fixed, t)) then
            local was = K.get(p, t, o.name)
            local to, color
            if not erase then
                to, color = K.get(p, brush, "paint"), K.get(p, brush, "color")
                local m, mcolor = mixed(o.mix, was, to)
                if m ~= nil then to, color = m, mcolor or brush_color(p, o, m) end
            end
            if was ~= to then
                K.set(p, t, "color", color)
                K.set(p, t, o.name, to)
                if o.remember then neo.var["paint." .. tostring(p.def.id) .. "." .. t] = to end
                if o.flags and to ~= nil then S.flags["painted." .. tostring(p.def.id) .. "." .. tostring(to)] = true end
                K.emit(p, "step", t, { from = was, to = to, name = o.name })
            end
        end
    end
end

-- A painted part with a picture tinted by its paint's color over the picture (its click outline, its warp's corners,
-- else its box): multiply (the picture darkened by the color) or wash (the color laid over it, `tint_alpha` see-through).
local function tint_marks(p, part, o)
    local id = part.id
    return function(look, on, x, y, w, h)
        if not look.picture or K.get(p, id, o.name) == nil then return end
        local color = K.get(p, id, "color")
        if color == nil or color == false then return end
        local pts = part.poly
        if not pts and type(look.warp) == "table" and R.warp_corners then pts = R.warp_corners(x, y, w, h, look.warp, 0, 0) end
        local alpha = math.max(0, math.min(1, num(o.tint_alpha, 0.6)))
        local c = R.color(color)
        local function lay(k)
            if pts then neo.draw.poly(pts, k, true) else neo.draw.fill(x, y, w, h, k) end
        end
        if o.tint == "multiply" and host and host.layer_begin then
            host.layer_begin()
            lay({ c[1], c[2], c[3], 255 })
            host.layer_end(math.floor(alpha * 255 + 0.5), "multiply", 0, 0)
        else
            lay({ c[1], c[2], c[3], math.floor(alpha * 255 + 0.5) })
        end
    end
end

K.register("take", "paint_cell", {
    schema = take_schema({
        { id = "name", type = "text", default = "paint", group = "paint", label = "The value painted", help = "The value a click paints on the part." },
        { id = "brushes", type = "selector", default = "brush:*", group = "paint", label = "The brushes", help = "The brush parts the paint is chosen from." },
        { id = "erase", type = "bool", default = true, group = "paint", label = "A right click clears", help = "On: a right click clears a part's paint." },
        { id = "mix", type = "list", group = "paint", label = "Mixes (a, b, to, color)", help = "Paints that mix when laid over each other: { a, b, to, color }." },
        { id = "fixed", type = "selector", group = "paint", label = "Parts that keep their paint", help = "Parts whose paint never changes (a selector)." },
        { id = "remember", type = "bool", default = false, group = "paint", label = "Each part's paint kept in a variable", help = "On: each part's paint is kept in a game variable, so it is there on coming back." },
        { id = "flags", type = "bool", default = false, group = "paint", label = "A flag for each paint used", help = "On: a flag is set for each paint used." },
        { id = "tint", type = "choice", choices = { "none", "multiply", "wash" }, default = "none", group = "paint", label = "A painted picture is tinted",
            help = "none; multiply: the picture darkened by the paint's color; wash: the color laid over it, see-through" },
        { id = "tint_alpha", type = "number", default = 0.6, min = 0, max = 1, group = "paint", label = "Tint strength", help = "0 to 1" },
    }),
    attach = function(p, part, o)
        if not part.act then part.act = noop end
        if o.tint and o.tint ~= "none" and part.marks == nil then part.marks = tint_marks(p, part, o) end
        K.take_click(p, part.id, o, function(pp, rp) paint(pp, rp.id, o, false) end)
        if o.erase then K.take_click(p, part.id, o, function(pp, rp) paint(pp, rp.id, o, true) end, "right") end
    end,
})

-- ── panes ───────────────────────────────────────────────────────────────────
-- Parts stacked in an order: each pane's value `order` (1 at the bottom) says where it lies, and they are drawn (and
-- clicked) bottom first, so the one in front takes the click. `panes`: { id, x, y, w, h, picture, color, label,
-- order, ... } (any part field); `left` and `right`: what a click and a right click do (front, back, up, down, none).
local PANE_SKIP = { order = true }

local function pane_state(p, spec)
    local all = P5(p).panes
    local s = all[spec]
    if s then return s end
    s = { list = {}, prefix = spec.prefix or "pane" }
    s.takes = { { take = "pane_order", left = spec.left or "front", right = spec.right or "back", among = s.prefix .. ":*" } }
    for i, d in ipairs(type(spec.panes) == "table" and spec.panes or {}) do
        if type(d) == "string" then d = { id = d } end
        s.list[#s.list + 1] = { id = s.prefix .. ":" .. tostring(d.id or i), def = d, order = num(d.order, i) }
    end
    all[spec] = s
    return s
end

local function order_of(p, e) return num(K.get(p, e.id, "order"), e.order) end

local function build_panes(p, spec)
    local s = pane_state(p, spec)
    local list = {}
    for i, e in ipairs(s.list) do list[i] = e end
    table.sort(list, function(a, b)
        local x, y = order_of(p, a), order_of(p, b)
        if x ~= y then return x < y end
        return a.order < b.order
    end)
    local out = {}
    for _, e in ipairs(list) do
        local t = {}
        for k, v in pairs(e.def) do if not PANE_SKIP[k] then t[k] = v end end
        t.id = e.id
        t.x, t.y, t.w, t.h = num(t.x, 0), num(t.y, 0), num(t.w, 160), num(t.h, 120)
        t.values = { order = e.order }
        t.color = t.color or "stone"
        t.label = t.label or tostring(e.def.id or "")
        t.takes = t.takes or s.takes
        t.pane = true
        out[#out + 1] = t
    end
    return out
end

K.register("structure", "panes", {
    prefix = "pane",
    schema = {
        { id = "id", type = "text", group = "Panes", help = "The structure's name, which its panes' ids begin with." },
        { id = "prefix", type = "text", default = "pane", group = "Panes", label = "Part id prefix", help = "What its panes' ids begin with." },
        { id = "panes", type = "list", default = {}, group = "Panes", label = "Panes (id, x, y, w, h, picture, color, label, order)", help = "The panes, each { id, x, y, w, h, picture, color, label, order }." },
        { id = "left", type = "choice", choices = { "front", "back", "up", "down", "none" }, default = "front", group = "Panes", label = "A click", help = "What a click on a pane does: bring it to the front, send it to the back, move it up or down one, or nothing." },
        { id = "right", type = "choice", choices = { "front", "back", "up", "down", "none" }, default = "back", group = "Panes", label = "A right click", help = "What a right click on a pane does: bring it to the front, send it to the back, move it up or down one, or nothing." },
    },
    build = build_panes,
    reset = function(p, spec) P5(p).panes[spec] = nil end,
})

-- The panes' order changed: `how` front, back, up or down for the pane `id` among the parts `among` names. Each
-- pane's `order` is set again (1 to n), and `move` is raised on the pane ({ from, to }: its order).
local function restack(p, id, among, how)
    if how == "none" then return end
    local ids = K.select(p, among, id)
    table.sort(ids, function(a, b)
        local x, y = num(K.get(p, a, "order"), 0), num(K.get(p, b, "order"), 0)
        if x ~= y then return x < y end
        return a < b
    end)
    local at
    for i, x in ipairs(ids) do if x == id then at = i end end
    if not at then return end
    local to = ({ front = #ids, back = 1, up = math.min(#ids, at + 1), down = math.max(1, at - 1) })[how] or at
    if to == at then return end
    table.remove(ids, at)
    table.insert(ids, to, id)
    local from = num(K.get(p, id, "order"), at)
    for i, x in ipairs(ids) do K.set(p, x, "order", i) end
    K.emit(p, "move", id, { from = from, to = to, order = true })
end

K.register("take", "pane_order", {
    schema = take_schema({
        { id = "left", type = "choice", choices = { "front", "back", "up", "down", "none" }, default = "front", group = "order", label = "A click", help = "What a click on a pane does: bring it to the front, send it to the back, move it up or down one, or nothing." },
        { id = "right", type = "choice", choices = { "front", "back", "up", "down", "none" }, default = "back", group = "order", label = "A right click", help = "What a right click on a pane does: bring it to the front, send it to the back, move it up or down one, or nothing." },
        { id = "among", type = "selector", default = "pane:*", group = "order", label = "The panes stacked", help = "The panes stacked together (a selector)." },
    }),
    attach = function(p, part, o)
        if not part.act then part.act = noop end
        K.take_click(p, part.id, o, function(pp, rp) restack(pp, rp.id, o.among, o.left) end)
        K.take_click(p, part.id, o, function(pp, rp) restack(pp, rp.id, o.among, o.right) end, "right")
    end,
})

-- values_rising: a value (`name`, default `order`) rises along `parts` (ids, first lowest); the share is that of
-- the neighbors in the list that rise.
K.register("goal", "values_rising", {
    schema = {
        { id = "parts", type = "selector", group = "goal", label = "Parts, the lowest first", help = "The parts whose values must rise, the lowest first." },
        { id = "name", type = "text", default = "order", group = "goal", label = "Value name", help = "The value of each part that is read." },
    },
    check = function(p, spec)
        local ids = type(spec.parts) == "table" and spec.parts or K.select(p, spec.parts)
        local name = spec.name or "order"
        if #ids < 2 then return #ids == 1, 1 end
        local n = 0
        for i = 1, #ids - 1 do
            local a, b = tonumber(K.get(p, ids[i], name)), tonumber(K.get(p, ids[i + 1], name))
            if a and b and a < b then n = n + 1 end
        end
        return n == #ids - 1, n / (#ids - 1)
    end,
})

-- ── shape_pieces ────────────────────────────────────────────────────────────
-- Pieces laid onto a board and turned, in one of two modes:
--   cells    pieces of several cells (`shapes`: { id, cells (text rows: "#" a cell, "o" a cell with a peg), color,
--            label, at (a board cell for its top left to start on), angle, flipped }) dragged onto the grid `board`
--            (a structure's id). Let go over the board, a shape's top left cell goes to the cell under it if every
--            cell of the shape lands on a cell of the board and, unless `overlap`, no cell holds more than its height
--            (`heights`: the board's rows, a digit a cell's height, other marks 1); else it goes back where it was.
--            A shape turned or flipped so that it no longer fits goes back to the tray.
--   outline  free shapes (`shapes`: { id, poly (corners x1, y1, ... in points) or cells (at `cell_size`), color,
--            label, at ({ x, y }: its middle), angle, flipped }) laid anywhere in `area` ({ x, y, w, h }) and judged
--            by the share of `outline` (polygons, in the scene's points) they cover. Let go, a shape's corner within
--            `snap` points of a corner of the outline or of another shape moves onto it (or, with `snap_grid`, its
--            box's top left goes to the nearest point of that grid from the outline's top left).
-- Let go off the board (or the area), a shape goes back to the tray. Turned (`turn` steps to a turn, 0: none;
-- `turn_free`: any angle) by `turn_by`: right_click, click (left on, right back), handle (a drag on the knob
-- `handle:ID` above the shape) or turntable; flipped left to right (`flip`) by `flip_by`. `turntable` ({ x, y, w, h }):
-- a shape let go on it lies there; the part `turn` turns it a step (a right click back, a drag round), the part `flip`
-- flips it. `bins` ({ id, cells or poly, count, color, label, x, y }): each a box that hands out a copy of its shape
-- (`shape:BIN:N`) at each drag, `count` of them (else enough to fill the board); a copy let go off the board goes
-- back into its bin. Values: `pos` (cells: the board cell of its top left; outline: "board"; on the turntable:
-- "turntable"; else false), `x` and `y` (outline: its middle), `angle` and `flipped`; a bin's `left`. Raises `pick`
-- and `move` ({ from, to }).
-- A shape's cells: { row, col, peg, value } from 0, 0. `values` (rows as `cells`: a string a row, a character a
-- cell, a digit read as a number; or a list a row, an entry a cell) gives each cell a value.
local function cell_value(values, r, c)
    local row = type(values) == "table" and values[r] or (r == 1 and values or nil)
    if type(row) == "table" then
        local v = row[c]
        return tonumber(v) or v
    elseif type(row) == "string" then
        local ch = row:sub(c, c)
        if ch == "" or ch == " " or ch == "." then return nil end
        return tonumber(ch) or ch
    end
end

local function shape_cells(rows, values)
    local out = {}
    for r, row in ipairs(rows_of(rows)) do
        for c = 1, #row do
            local ch = row:sub(c, c)
            if ch == "#" or ch == "o" then
                out[#out + 1] = { r - 1, c - 1, ch == "o", values ~= nil and cell_value(values, r, c) or nil }
            end
        end
    end
    return out
end

-- The cells turned by quarter turns clockwise, their top left at 0, 0.
local function turned(cells, quarters)
    local out = {}
    for i, c in ipairs(cells) do out[i] = { c[1], c[2], c[3], c[4] } end
    for _ = 1, quarters % 4 do
        local h = 0
        for _, c in ipairs(out) do h = math.max(h, c[1]) end
        for _, c in ipairs(out) do c[1], c[2] = c[2], h - c[1] end
    end
    local r0, c0 = math.huge, math.huge
    for _, c in ipairs(out) do r0, c0 = math.min(r0, c[1]), math.min(c0, c[2]) end
    for _, c in ipairs(out) do c[1], c[2] = c[1] - r0, c[2] - c0 end
    return out
end

-- The cells mirrored left to right.
local function mirrored(cells)
    local cols = 0
    for _, c in ipairs(cells) do cols = math.max(cols, c[2]) end
    local out = {}
    for i, c in ipairs(cells) do out[i] = { c[1], cols - c[2], c[3], c[4] } end
    return out
end

local function extent(cells)
    local rows, cols = 0, 0
    for _, c in ipairs(cells) do rows, cols = math.max(rows, c[1] + 1), math.max(cols, c[2] + 1) end
    return rows, cols
end

-- The outline of cells, as a polygon at x, y (cells cw by ch).
local function outline(cells, x, y, cw, ch)
    local set = {}
    for _, c in ipairs(cells) do set[c[1] .. ":" .. c[2]] = true end
    local out_of = {}
    local function edge(r1, c1, r2, c2)
        local k = r1 .. ":" .. c1
        out_of[k] = out_of[k] or {}
        table.insert(out_of[k], { r2, c2 })
    end
    local start
    for _, c in ipairs(cells) do
        local r, q = c[1], c[2]
        if not set[(r - 1) .. ":" .. q] then edge(r, q, r, q + 1) end
        if not set[r .. ":" .. (q + 1)] then edge(r, q + 1, r + 1, q + 1) end
        if not set[(r + 1) .. ":" .. q] then edge(r + 1, q + 1, r + 1, q) end
        if not set[r .. ":" .. (q - 1)] then edge(r + 1, q, r, q) end
        if not set[(r - 1) .. ":" .. q] and (not start or r < start[1] or (r == start[1] and q < start[2])) then start = { r, q } end
    end
    if not start then return nil end
    local pts = {}
    local cur = start
    for _ = 1, 4 * #cells + 4 do
        pts[#pts + 1] = x + cur[2] * cw
        pts[#pts + 1] = y + cur[1] * ch
        local list = out_of[cur[1] .. ":" .. cur[2]]
        if not list or #list == 0 then break end
        cur = table.remove(list, 1)
        if cur[1] == start[1] and cur[2] == start[2] then break end
    end
    return pts
end

local function height_at(rows, r, c)
    local row = rows[r]
    local ch = row and row:sub(c, c) or ""
    if ch == "" or ch == "." or ch == " " then return 0 end
    return tonumber(ch) or 1
end

-- ── free shapes: corners, turning and coverage ──
local function bounds(pts)
    local x0, y0, x1, y1 = math.huge, math.huge, -math.huge, -math.huge
    for i = 1, #pts - 1, 2 do
        x0, x1 = math.min(x0, pts[i]), math.max(x1, pts[i])
        y0, y1 = math.min(y0, pts[i + 1]), math.max(y1, pts[i + 1])
    end
    return x0, y0, x1, y1
end

local function poly_area(pts)
    local a, n = 0, #pts
    for i = 1, n - 1, 2 do
        local j = (i + 2 > n) and 1 or i + 2
        a = a + pts[i] * pts[j + 1] - pts[j] * pts[i + 1]
    end
    return math.abs(a) / 2
end

-- A free shape's corners about the middle of its box: from `poly` (x1, y1, ...), else its cells at cw by ch.
local function free_corners(d, cw, ch)
    local flat
    if type(d.poly) == "table" and #d.poly >= 6 then
        flat = {}
        for i, v in ipairs(d.poly) do flat[i] = num(v, 0) end
    else
        flat = outline(shape_cells(d.cells or "#"), 0, 0, cw, ch) or { 0, 0, cw, 0, cw, ch, 0, ch }
    end
    local x0, y0, x1, y1 = bounds(flat)
    local mx, my = (x0 + x1) / 2, (y0 + y1) / 2
    local out = {}
    for i = 1, #flat - 1, 2 do out[#out + 1] = { flat[i] - mx, flat[i + 1] - my } end
    return out, x1 - x0, y1 - y0, poly_area(flat)
end

-- The corners mirrored left to right when `flipped`, then turned `angle` degrees clockwise, about cx, cy.
local function placed_corners(corners, angle, flipped, cx, cy)
    local a = math.rad(angle or 0)
    local cs, sn = math.cos(a), math.sin(a)
    local out = {}
    for _, c in ipairs(corners) do
        local x, y = c[1], c[2]
        if flipped then x = -x end
        out[#out + 1] = cx + x * cs - y * sn
        out[#out + 1] = cy + x * sn + y * cs
    end
    return out
end

local function point_in(poly, x, y)
    local inside, n = false, #poly
    local j = n - 1
    for i = 1, n - 1, 2 do
        local xi, yi, xj, yj = poly[i], poly[i + 1], poly[j], poly[j + 1]
        if (yi > y) ~= (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi then inside = not inside end
        j = i
    end
    return inside
end

local function in_box(b, x, y)
    return b ~= nil and x >= b[1] and y >= b[2] and x < b[1] + b[3] and y < b[2] + b[4]
end

local function box4(v, d)
    if type(v) ~= "table" then return d end
    return { num(v[1] or v.x, 0), num(v[2] or v.y, 0), num(v[3] or v.w, 100), num(v[4] or v.h, 100) }
end

-- Polygons from one flat list or a list of them, moved by dx, dy.
local function polygons(v, dx, dy)
    local out = {}
    if type(v) ~= "table" or #v == 0 then return out end
    local list = type(v[1]) == "table" and v or { v }
    for _, poly in ipairs(list) do
        local pts = {}
        for i = 1, #poly - 1, 2 do
            pts[#pts + 1] = num(poly[i], 0) + (dx or 0)
            pts[#pts + 1] = num(poly[i + 1], 0) + (dy or 0)
        end
        if #pts >= 6 then out[#out + 1] = pts end
    end
    return out
end

-- ── the structure's state ──
local function new_entry(spec, d, id, cw, ch)
    local e = { id = id, def = d, start = d.at }
    if spec.mode == "outline" then
        e.free = true
        e.corners, e.w, e.h, e.area = free_corners(d, cw, ch)
        if type(d.at) == "table" then e.start = { num(d.at[1] or d.at.x, 0), num(d.at[2] or d.at.y, 0) } end
    else
        e.cells = shape_cells(d.cells or "#", d.values)
        local rows, cols = extent(e.cells)
        e.w, e.h, e.area = cols * cw, rows * ch, #e.cells
    end
    e.at = e.start
    return e
end

-- How many copies a bin with no `count` hands out: enough to fill the board (its cells' depths, or the outline's
-- area) with that shape.
local function bin_fill(spec, s, e)
    local need = 0
    if spec.mode == "outline" then
        for _, poly in ipairs(s.outline) do need = need + poly_area(poly) end
    else
        for r, row in ipairs(s.heights) do
            for c = 1, #row do need = need + height_at(s.heights, r, c) end
        end
    end
    return math.max(1, math.min(50, math.ceil(need / math.max(1e-6, e.area))))
end

local function shapes_state(p, spec)
    local all = P5(p).shapes
    local s = all[spec]
    if s then return s end
    s = { list = {}, by = {}, bins = {}, heights = rows_of(spec.heights), outline = polygons(spec.outline),
        area = box4(spec.area), turntable = box4(spec.turntable) }
    local tray = type(spec.tray) == "table" and spec.tray or {}
    local tx, ty = num(tray[1] or tray.x, 20), num(tray[2] or tray.y, 330)
    local tw = num(tray[3] or tray.w, area().w - 40)
    local cw, ch = num(spec.cell_w or spec.cell_size, 40), num(spec.cell_h or spec.cell_size, 40)
    local x, y, line = tx, ty, 0
    local function slot(w, h, d)
        if d.x or d.y then return num(d.x, x), num(d.y, y) end
        if x > tx and x + w > tx + tw then x, y, line = tx, y + line + 12, 0 end
        local sx, sy = x, y
        x = x + w + 12
        line = math.max(line, h)
        return sx, sy
    end
    local function home(e, sx, sy)
        if e.free then return { sx + e.w / 2, sy + e.h / 2 } end
        return { sx, sy }
    end
    for i, d in ipairs(type(spec.shapes) == "table" and spec.shapes or {}) do
        if type(d) == "string" then d = { cells = d } end
        local e = new_entry(spec, d, tostring(d.id or ("shape:" .. i)), cw, ch)
        e.home = home(e, slot(e.w, e.h, d))
        s.list[#s.list + 1] = e
        s.by[e.id] = e
    end
    for i, d in ipairs(type(spec.bins) == "table" and spec.bins or {}) do
        if type(d) == "string" then d = { cells = d } end
        local bid = tostring(d.id or ("bin" .. i))
        local first = new_entry(spec, d, "", cw, ch)
        local pad = 10
        local bx, by = slot(first.w + 2 * pad, first.h + 2 * pad + 16, d)
        local b = { id = bid, def = d, box = { bx, by, first.w + 2 * pad, first.h + 2 * pad + 16 }, copies = {} }
        local n = d.count and math.max(0, math.floor(num(d.count, 1))) or bin_fill(spec, s, first)
        for k = 1, n do
            local own = {}
            for key, v in pairs(d) do own[key] = v end
            own.at, own.count, own.label = nil, nil, nil
            local e = new_entry(spec, own, "shape:" .. bid .. ":" .. k, cw, ch)
            e.bin = b
            e.home = home(e, bx + pad, by + pad)
            b.copies[k] = e
            s.list[#s.list + 1] = e
            s.by[e.id] = e
        end
        s.bins[#s.bins + 1] = b
    end
    all[spec] = s
    return s
end

local function board_prefix(p, spec)
    local st = K.structure(p, spec.board or "board")
    return st and st.prefix or "cell"
end

local function cell_size(p, spec)
    if spec.mode ~= "outline" then
        local x, y, w, h = box_of(p, board_prefix(p, spec) .. ":1:1")
        if w then
            local gap = num((K.structure(p, spec.board or "board") or { spec = {} }).spec.gap, 0)
            return w + gap, h + gap, w, h
        end
    end
    local cw, ch = num(spec.cell_w or spec.cell_size, 40), num(spec.cell_h or spec.cell_size, 40)
    return cw, ch, cw, ch
end

local function angle_now(p, e) return num(K.get(p, e.id, "angle"), num(e.def.angle, 0)) end

local function flipped_now(p, e)
    local f = K.get(p, e.id, "flipped")
    if f == nil then f = e.def.flipped end
    return f == true
end

local function cells_now(p, e)
    local steps = num(e.spec_turn, 4)
    local q = steps > 0 and math.floor(angle_now(p, e) / 90 + 0.5) or 0
    return turned(flipped_now(p, e) and mirrored(e.cells) or e.cells, q)
end

local function free_now(p, e, cx, cy) return placed_corners(e.corners, angle_now(p, e), flipped_now(p, e), cx, cy) end

-- The board cells a shape's cells cover from the board cell `at` (its top left), or nil if one is off the board.
local function covered(p, spec, cells, at)
    local prefix = board_prefix(p, spec)
    local r0, c0 = tostring(at):match(":(%d+):(%d+)$")
    if not r0 then return nil end
    r0, c0 = tonumber(r0), tonumber(c0)
    local out = {}
    for _, c in ipairs(cells) do
        local id = prefix .. ":" .. (r0 + c[1]) .. ":" .. (c0 + c[2])
        if not K.place(p, id) then return nil end
        out[#out + 1] = { id = id, r = r0 + c[1], c = c0 + c[2], peg = c[3], value = c[4] }
    end
    return out
end

-- What the shapes on the board cover: { [cell id] = { n, pegs } }, and the shapes (not a bin's copies) not on it.
local function coverage(p, spec, except)
    local s = shapes_state(p, spec)
    local map, off = {}, {}
    for _, e in ipairs(s.list) do
        if e.id ~= except then
            local list = e.at and e.at ~= "turntable" and covered(p, spec, cells_now(p, e), e.at)
            if list then
                for _, c in ipairs(list) do
                    local m = map[c.id] or { n = 0, pegs = 0, r = c.r, c = c.c, sum = 0 }
                    m.n = m.n + 1
                    if c.peg then m.pegs = m.pegs + 1 end
                    if tonumber(c.value) then m.sum = m.sum + tonumber(c.value) end
                    map[c.id] = m
                end
            elseif not e.bin then
                off[#off + 1] = e.id
            end
        end
    end
    return map, off
end

local function fits(p, spec, e, at, cells)
    local list = covered(p, spec, cells or cells_now(p, e), at)
    if not list then return false end
    if spec.overlap then return true end
    local s = shapes_state(p, spec)
    local map = coverage(p, spec, e.id)
    for _, c in ipairs(list) do
        local n = (map[c.id] and map[c.id].n or 0) + 1
        local most = #s.heights > 0 and height_at(s.heights, c.r, c.c) or 1
        if n > math.max(1, most) then return false end
    end
    return true
end

local function bin_left(p, b)
    local n = 0
    for _, e in ipairs(b.copies) do if e.at == nil then n = n + 1 end end
    K.set(p, "bin:" .. b.id, "left", n)
    return n
end

local function place_shape(p, e, at)
    local from = e.at
    if from == at then return end
    e.at = at
    if e.free then
        local on = type(at) == "table"
        K.set(p, e.id, "pos", on and "board" or at or false)
        K.set(p, e.id, "x", on and math.floor(at[1] + 0.5) or false)
        K.set(p, e.id, "y", on and math.floor(at[2] + 0.5) or false)
    else
        K.set(p, e.id, "pos", at or false)
    end
    if e.bin then bin_left(p, e.bin) end
    K.emit(p, "move", e.id, { from = type(from) == "table" and "board" or from, to = type(at) == "table" and "board" or at })
end

-- Where a free shape lies on the board after it is let go at cx, cy (its middle): on the grid `snap_grid`, else with
-- its nearest corner within `snap` of a corner of the outline or of another shape on it.
local function settled(p, s, spec, e, cx, cy)
    local pts = free_now(p, e, cx, cy)
    local g = num(spec.snap_grid, 0)
    if g > 0 then
        local x0, y0 = bounds(pts)
        local ox, oy = 0, 0
        if #s.outline > 0 then
            ox, oy = math.huge, math.huge
            for _, poly in ipairs(s.outline) do
                local a, b = bounds(poly)
                ox, oy = math.min(ox, a), math.min(oy, b)
            end
        end
        return cx + ox + math.floor((x0 - ox) / g + 0.5) * g - x0, cy + oy + math.floor((y0 - oy) / g + 0.5) * g - y0
    end
    local near = num(spec.snap, 10)
    if near <= 0 then return cx, cy end
    local targets = {}
    for _, poly in ipairs(s.outline) do targets[#targets + 1] = poly end
    for _, o in ipairs(s.list) do
        if o ~= e and type(o.at) == "table" then targets[#targets + 1] = free_now(p, o, o.at[1], o.at[2]) end
    end
    local best, dx, dy = near + 1e-6, nil, nil
    for i = 1, #pts - 1, 2 do
        for _, t in ipairs(targets) do
            for j = 1, #t - 1, 2 do
                local d = math.sqrt((t[j] - pts[i]) ^ 2 + (t[j + 1] - pts[i + 1]) ^ 2)
                if d < best then best, dx, dy = d, t[j] - pts[i], t[j + 1] - pts[i + 1] end
            end
        end
    end
    if dx then return cx + dx, cy + dy end
    return cx, cy
end

local function to_turntable(p, s, e)
    for _, o in ipairs(s.list) do
        if o ~= e and o.at == "turntable" then place_shape(p, o, nil) end
    end
    place_shape(p, e, "turntable")
end

-- The shape a Flip button flips: the one on the turntable, else the one picked last.
local function flip_shape(p, s, id)
    local e = s.by[id or ""]
    if not e then return end
    local from = flipped_now(p, e)
    K.set(p, e.id, "flipped", not from)
    local a = angle_now(p, e)
    K.emit(p, "rotate", e.id, { from = a, to = a, flip = true })
end

-- A turn's step in degrees (0: any angle).
local function turn_step(spec)
    local turn = num(spec.turn, 4)
    return turn > 0 and 360 / turn or 0
end

-- The shapes that start on the board in outline mode, set as if let go there: the angle on a step of `turn`, and
-- the place snapped (corner or grid).
local function settle_start(p, s, spec)
    if spec.mode ~= "outline" then return end
    local step = turn_step(spec)
    for _, e in ipairs(s.list) do
        if e.free and type(e.at) == "table" then
            local a = angle_now(p, e)
            if step > 0 then
                local q = math.floor(a / step + 0.5) * step % 360
                if q ~= a then K.set(p, e.id, "angle", q) end
            end
            local cx, cy = settled(p, s, spec, e, e.at[1], e.at[2])
            e.at = { cx, cy }
            K.set(p, e.id, "pos", "board")
            K.set(p, e.id, "x", math.floor(cx + 0.5))
            K.set(p, e.id, "y", math.floor(cy + 0.5))
        end
    end
end

-- A drag on the turntable (not on the shape) turns the shape lying on it round the turntable's middle; let go, the
-- angle lands on a step of `turn` (any angle with `turn_free` and no steps). Raises `rotate` as it is let go.
local function turntable_drag(p, s, spec, ptr)
    local tt = s.turntable
    local d = s.spin
    local function angle_at()
        return math.deg((math.atan2 or math.atan)(ptr.y - (tt[2] + tt[4] / 2), ptr.x - (tt[1] + tt[3] / 2)))
    end
    if d then
        local e = s.by[d.id]
        if ptr.down then
            if e then K.set(p, e.id, "angle", (d.from + angle_at() - d.a0) % 360) end
            return true
        end
        s.spin = nil
        if e then
            local a = angle_now(p, e)
            local step = turn_step(spec)
            if step > 0 then a = math.floor(a / step + 0.5) * step % 360 end
            K.set(p, e.id, "angle", a)
            K.emit(p, "rotate", e.id, { from = d.from, to = a })
        end
        return true
    end
    if spec.turntable_drag == false or not tt or not ptr.down or p.held_key ~= "puzzle:turntable" then return false end
    for _, e in ipairs(s.list) do
        if e.at == "turntable" then
            s.spin = { id = e.id, a0 = angle_at(), from = angle_now(p, e) }
            return true
        end
    end
    return false
end

local function shape_tick(p, ms, spec)
    local s = shapes_state(p, spec)
    local ptr = p.pointer or {}
    if not s.bound then
        s.bound = true
        settle_start(p, s, spec)
        K.on(p, "rotate", function(pp, _, id)
            local e = s.by[id]
            if not e then return end
            if e.free then
                if type(e.at) == "table" and num(spec.snap_grid, 0) > 0 then
                    local cx, cy = settled(pp, s, spec, e, e.at[1], e.at[2])
                    if cx ~= e.at[1] or cy ~= e.at[2] then place_shape(pp, e, { cx, cy }) end
                end
            elseif e.at and e.at ~= "turntable" and not fits(pp, spec, e, e.at) then
                place_shape(pp, e, nil)
            end
        end)
    end
    if turntable_drag(p, s, spec, ptr) then return end
    local d = s.drag
    if d then
        if ptr.down then
            if math.abs(ptr.x - d.x0) + math.abs(ptr.y - d.y0) > 4 then d.moved = true end
            if d.moved then d.float = { ptr.x - d.gx, ptr.y - d.gy } end
            return
        end
        s.drag = nil
        if not d.moved then return end
        swallow(p)
        local e = s.by[d.id]
        if s.turntable and in_box(s.turntable, ptr.x, ptr.y) then
            to_turntable(p, s, e)
            return
        end
        if e.free then
            local cx, cy = d.float[1], d.float[2]
            if in_box(s.area, cx, cy) then
                place_shape(p, e, { settled(p, s, spec, e, cx, cy) })
            else
                place_shape(p, e, nil)
            end
            return
        end
        local cw, ch = cell_size(p, spec)
        local place = K.place_at(p, d.float[1] + cw / 2, d.float[2] + ch / 2)
        local info = place and K.place(p, place)
        if info and info.structure == (spec.board or "board") then
            if fits(p, spec, e, place) then place_shape(p, e, place) end
        else
            place_shape(p, e, nil)
        end
        return
    end
    if not ptr.down or not p.held_key or p.solving or (K.input_blocked and K.input_blocked(p)) then return end
    for _, e in ipairs(s.list) do
        if p.held_key == "puzzle:" .. e.id then
            local part = p.by_id and p.by_id[e.id]
            if part then
                local gx, gy = part.x, part.y
                if e.free then gx, gy = part.mid_x, part.mid_y end
                s.drag = { id = e.id, x0 = ptr.x, y0 = ptr.y, gx = ptr.x - gx, gy = ptr.y - gy }
                s.picked = e.id
                K.emit(p, "pick", e.id, { part = e.id })
            end
            return
        end
    end
end

local SHAPE_SKIP = { id = true, cells = true, poly = true, at = true, x = true, y = true, angle = true, flipped = true, count = true }

local function flip_by(spec)
    local fb = spec.flip_by or "auto"
    if fb ~= "auto" then return fb end
    local by = spec.turn_by or "right_click"
    return (by == "right_click" and "click") or (by == "turntable" and "turntable") or "button"
end

-- The takes that turn and flip a shape.
local function shape_takes(s, spec, e)
    local turn, free = num(spec.turn, 4), spec.turn_free == true
    local by = spec.turn_by or "right_click"
    local list = {}
    if turn > 0 or free then
        local t = { take = "rotate", by = by, steps = e.free and math.max(1, turn > 0 and turn or 24) or 4, free = free,
            snap = turn > 0, spin = false }
        if by == "turntable" then
            t.by, t.knob, t.when = "knob", "turn", { part = e.id, name = "pos", value = "turntable" }
        elseif by == "handle" then
            t.by, t.knob = "knob", "handle:" .. e.id
        end
        list[#list + 1] = t
    end
    if spec.flip then
        local fb = flip_by(spec)
        if fb == "click" or fb == "right_click" then list[#list + 1] = { take = "shape_flip", by = fb } end
    end
    return list
end

local function build_shapes(p, spec)
    local s = shapes_state(p, spec)
    local cw, ch, iw, ih = cell_size(p, spec)
    local out, top = {}, nil
    local tt = s.turntable
    if tt then
        out[#out + 1] = { id = "turntable", x = tt[1], y = tt[2], w = tt[3], h = tt[4], look_kind = "shape_bin", color = spec.turntable_color or "steel",
            round = true, label = "", act = spec.turntable_drag ~= false and noop or nil }
        out[#out + 1] = { id = "turn", x = tt[1], y = tt[2] + tt[4] + 8, w = tt[3], h = 36, label = spec.turn_label or "Turn", color = "steel", takes = { "press" } }
    end
    local fb = spec.flip and flip_by(spec)
    if fb == "turntable" or fb == "button" then
        local bx = tt and tt[1] or num(spec.flip_x, 20)
        local by = tt and (tt[2] + tt[4] + 52) or num(spec.flip_y, 20)
        local key = fb == "turntable" and "turntable" or nil
        out[#out + 1] = { id = "flip", x = bx, y = by, w = tt and tt[3] or 100, h = 36, label = spec.flip_label or "Flip", color = "steel",
            act = function(pp)
                if key then
                    for _, e in ipairs(s.list) do if e.at == "turntable" then flip_shape(pp, s, e.id) end end
                else
                    flip_shape(pp, s, s.picked)
                end
            end }
    end
    for _, b in ipairs(s.bins) do
        local left = 0
        for _, e in ipairs(b.copies) do if e.at == nil then left = left + 1 end end
        out[#out + 1] = { id = "bin:" .. b.id, x = b.box[1], y = b.box[2], w = b.box[3], h = b.box[4], look_kind = "shape_bin",
            color = b.def.bin_color or "stone", label = b.def.label or "", values = { left = left } }
    end
    local shown = {}
    for _, e in ipairs(s.list) do
        e.spec_turn = num(spec.turn, 4)
        local dragged = s.drag and s.drag.id == e.id
        local skip = false
        if e.bin and e.at == nil and not dragged then
            skip = shown[e.bin] ~= nil
            shown[e.bin] = shown[e.bin] or e.id
        end
        if not skip then
            local t = {}
            for k, v in pairs(e.def) do if not SHAPE_SKIP[k] then t[k] = v end end
            local float = dragged and s.drag.float
            if e.free then
                local cx, cy
                if float then cx, cy = float[1], float[2]
                elseif type(e.at) == "table" then cx, cy = e.at[1], e.at[2]
                elseif e.at == "turntable" and tt then cx, cy = tt[1] + tt[3] / 2, tt[2] + tt[4] / 2
                else cx, cy = e.home[1], e.home[2] end
                local pts = free_now(p, e, cx, cy)
                local x0, y0, x1, y1 = bounds(pts)
                t.x, t.y, t.w, t.h = math.floor(x0), math.floor(y0), math.ceil(x1 - x0), math.ceil(y1 - y0)
                t.mid_x, t.mid_y = cx, cy
                t.poly, t.free_poly = pts, pts
            else
                local cells = cells_now(p, e)
                local rows, cols = extent(cells)
                local x, y
                if float then
                    x, y = float[1], float[2]
                elseif e.at == "turntable" and tt then
                    x, y = tt[1] + (tt[3] - cols * cw) / 2, tt[2] + (tt[4] - rows * ch) / 2
                elseif e.at then
                    x, y = box_of(p, e.at)
                end
                if not x then x, y = e.home[1], e.home[2] end
                t.x, t.y, t.w, t.h = math.floor(x), math.floor(y), cols * cw, rows * ch
                t.cells_now, t.cell_w, t.cell_h, t.inner_w, t.inner_h = cells, cw, ch, iw, ih
                t.poly = outline(cells, t.x, t.y, cw, ch)
            end
            t.id = e.id
            t.look_kind = t.look_kind or "shape_piece"
            t.color = t.color or "brass"
            t.angle = angle_now(p, e)
            t.values = { pos = (type(e.at) == "table" and "board") or e.at or false, flipped = flipped_now(p, e), kind = e.bin and e.bin.id or nil }
            if type(e.at) == "table" then t.values.x, t.values.y = math.floor(e.at[1] + 0.5), math.floor(e.at[2] + 0.5) end
            s.takes = s.takes or {}
            s.takes[e.id] = s.takes[e.id] or shape_takes(s, spec, e)
            t.takes = t.takes or s.takes[e.id]
            t.act = t.act or noop
            if dragged then top = t else out[#out + 1] = t end
            if spec.turn_by == "handle" and not dragged then
                out[#out + 1] = { id = "handle:" .. e.id, x = math.floor(t.x + t.w / 2 - 9), y = t.y - 26, w = 18, h = 18,
                    look_kind = "shape_bin", round = true, color = R.theme.mark, label = "", takes = { "press" } }
            end
        end
    end
    if top then out[#out + 1] = top end
    if spec.page ~= nil then
        for _, part in ipairs(out) do part.page = spec.page end
    end
    return out
end

K.register("structure", "shape_pieces", {
    prefix = "shape",
    schema = {
        { id = "id", type = "text", group = "Shapes", help = "The structure's name, which its shapes' ids begin with." },
        { id = "mode", type = "choice", choices = { "cells", "outline" }, default = "cells", group = "Shapes", label = "Shapes are",
            help = "cells: shapes of whole cells on a grid; outline: free shapes judged by how much of an outline they cover" },
        { id = "board", type = "text", default = "board", group = "Shapes", label = "The board (a grid's id)", help = "cells mode: the grid the shapes are laid on" },
        { id = "shapes", type = "list", default = {}, group = "Shapes", label = "Shapes (id, cells or poly, values, color, label, at, angle, flipped)",
            help = "Each shape: cells (text rows, # a cell, o a cell with a peg) or, in outline mode, poly (corners x1, y1, ...)" },
        { id = "bins", type = "list", group = "Shapes", label = "Bins (id, cells or poly, count, color, label, x, y)",
            help = "Each bin hands out a copy of its shape at each drag, count of them (else enough to fill the board)" },
        { id = "tray", type = "list", group = "Shapes", label = "Where shapes wait (x, y, w, h)", help = "The shapes and bins are laid out in this box" },
        { id = "cell_size", type = "number", min = 1, default = 40, group = "Shapes", help = "A cell's size in points" },
        { id = "outline", type = "list", group = "Outline", label = "The outline (polygons, scene points)",
            help = "outline mode: the polygons to cover (x1, y1, ... each), in the scene's points" },
        { id = "area", type = "list", group = "Outline", label = "Where shapes may lie (x, y, w, h)",
            help = "outline mode: a shape let go with its middle in this box stays there" },
        { id = "snap", type = "number", min = 0, default = 10, group = "Outline", label = "Corner snap (points)",
            help = "outline mode: a corner let go this near a corner of the outline or another shape moves onto it; 0: none" },
        { id = "snap_grid", type = "number", min = 0, default = 0, group = "Outline", label = "Grid step (points)",
            help = "outline mode: the shape's box lands on a grid of this step from the outline's top left; 0: none" },
        { id = "turn", type = "int", min = 0, default = 4, group = "Turning", label = "Steps to a turn (0: none)",
            help = "cells mode: 4 (quarter turns) or 0; outline mode: any number of steps (8: eighth turns)" },
        { id = "turn_free", type = "bool", default = false, group = "Turning", label = "Any angle",
            help = "outline mode: turned to any angle by a drag (a handle or the turntable); with steps, snapped to one on letting go" },
        { id = "turn_by", type = "choice", choices = { "right_click", "click", "handle", "turntable" }, default = "right_click", group = "Turning", label = "Turned by",
            help = "right_click; click (left on, right back); handle (a knob above each shape: a click turns it, a drag turns it round); turntable" },
        { id = "flip", type = "bool", default = false, group = "Turning", label = "Shapes may be flipped", help = "Shapes are turned over left to right" },
        { id = "flip_by", type = "choice", choices = { "auto", "click", "right_click", "button", "turntable" }, default = "auto", group = "Turning", label = "Flipped by",
            help = "auto: a click when turned by right click, the turntable's Flip button with a turntable, else a Flip button for the shape picked last" },
        { id = "turntable", type = "list", group = "Turning", label = "Turntable (x, y, w, h)",
            help = "A shape let go on it lies there; the part turn turns it a step and the part flip flips it" },
        { id = "turn_label", type = "text", default = "Turn", group = "Turning", help = "The turntable's Turn button" },
        { id = "turntable_drag", type = "bool", default = true, group = "Turning", label = "A drag on the turntable turns its shape",
            help = "A drag round the turntable (off the shape) turns the shape lying on it; let go, it lands on a step of turn" },
        { id = "flip_label", type = "text", default = "Flip", group = "Turning", help = "The Flip button" },
        { id = "page", type = "text", group = "Shapes", label = "Shown on page", help = "A pages structure's page: the shapes, bins and buttons are shown only on it" },
        { id = "overlap", type = "bool", default = false, group = "Shapes", label = "Shapes may overlap", help = "cells mode: a cell may hold more than its height" },
        { id = "heights", type = "grid", group = "Shapes", label = "Board heights (text rows)", help = "cells mode: a digit a cell's height, other marks 1" },
    },
    build = build_shapes,
    tick = shape_tick,
    reset = function(p, spec) P5(p).shapes[spec] = nil end,
})

-- shape_flip: a click (or a right click, `by`) turns the shape over left to right: its value `flipped`. Raises
-- `rotate` ({ from, to, flip = true }).
K.register("take", "shape_flip", {
    schema = take_schema({
        { id = "by", type = "choice", choices = { "click", "right_click" }, default = "click", group = "flip", label = "Flipped by",
            help = "click or right_click" },
    }),
    attach = function(p, part, o)
        if not part.act then part.act = noop end
        K.take_click(p, part.id, o, function(pp, rp)
            local from = K.get(pp, rp.id, "flipped") == true
            K.set(pp, rp.id, "flipped", not from)
            local a = num(K.get(pp, rp.id, "angle"), 0)
            K.emit(pp, "rotate", rp.id, { from = a, to = a, flip = true })
        end, o.by == "right_click" and "right" or nil)
    end,
})

K.register("look", "shape_piece", {
    draw = function(p, part, look, on, x, y, w, h)
        local color = look.color or "brass"
        local edge = (on.hover or on.pressed or on.selected) and R.theme.mark or (on.correct and R.theme.success or { 20, 20, 24 })
        if part.free_poly then
            neo.draw.poly(part.free_poly, color, true)
            neo.draw.poly(part.free_poly, edge, false, 2)
            if look.label and look.label ~= "" then
                neo.draw.text(tostring(look.label), (part.mid_x or x) - 20, (part.mid_y or y) - 10, 40, 20, look.size or R.theme.text_body, look.text_color or "white", 0, true)
            end
            return
        end
        local cw, ch = part.cell_w or 40, part.cell_h or 40
        local iw, ih = part.inner_w or cw, part.inner_h or ch
        for _, c in ipairs(part.cells_now or {}) do
            local cx, cy = x + c[2] * cw, y + c[1] * ch
            neo.draw.fill(cx + 1, cy + 1, iw - 2, ih - 2, color)
            if c[3] then neo.draw.circle(cx + iw / 2, cy + ih / 2, math.min(iw, ih) / 5, { 30, 30, 34 }, true) end
            if c[4] ~= nil then neo.draw.text(tostring(c[4]), cx, cy, iw, ih, look.size or R.theme.text_body, look.text_color or "white", 0, true) end
        end
        local pts = outline(part.cells_now or {}, x, y, cw, ch)
        if pts then neo.draw.poly(pts, edge, false, 2) end
        local first = (part.cells_now or {})[1]
        if look.label and look.label ~= "" and first and first[4] == nil then
            neo.draw.text(tostring(look.label), x + first[2] * cw, y + first[1] * ch, iw, ih, look.size or R.theme.text_body, look.text_color or "white", 0, true)
        end
    end,
})

-- A bin's (or a turntable's, `round`) box: a frame, its label above its foot, and what it has `left`.
K.register("look", "shape_bin", {
    draw = function(p, part, look, on, x, y, w, h)
        local color = look.color or "stone"
        if part.round then
            neo.draw.circle(x + w / 2, y + h / 2, math.min(w, h) / 2, R.shade(color, 0.6), true)
            neo.draw.circle(x + w / 2, y + h / 2, math.min(w, h) / 2, (on.hover or on.pressed) and R.theme.mark or color, false)
            return
        end
        neo.draw.fill(x, y, w, h, R.shade(color, 0.45))
        neo.draw.frame(x, y, w, h, color, 2)
        local left = K.get(p, part.id, "left")
        local text = tostring(look.label or "")
        if left ~= nil then text = (text ~= "" and (text .. " ") or "") .. tostring(left) end
        if text ~= "" then neo.draw.text(text, x, y + h - 18, w, 16, R.theme.text_small, look.text_color or "white", 0, false) end
    end,
})

-- The share of the outline the free shapes on the board cover, from points `sample` apart: { inside, covered,
-- spilled (covered outside the outline), doubled (covered twice) }, kept until a shape moves.
local function free_cover(p, sspec, outlines, sample)
    local s = shapes_state(p, sspec)
    local polys, sig = {}, {}
    for _, e in ipairs(s.list) do
        if type(e.at) == "table" then
            local pts = free_now(p, e, e.at[1], e.at[2])
            local x0, y0, x1, y1 = bounds(pts)
            polys[#polys + 1] = { pts, x0, y0, x1, y1 }
            sig[#sig + 1] = e.id .. "@" .. table.concat(pts, ",")
        end
    end
    local key = table.concat(sig, ";") .. "|" .. tostring(sample) .. "|" .. tostring(outlines)
    if s.cover_key == key then return s.cover end
    local X0, Y0, X1, Y1 = math.huge, math.huge, -math.huge, -math.huge
    local function grow(x0, y0, x1, y1) X0, Y0, X1, Y1 = math.min(X0, x0), math.min(Y0, y0), math.max(X1, x1), math.max(Y1, y1) end
    local oboxes = {}
    for i, poly in ipairs(outlines) do
        local x0, y0, x1, y1 = bounds(poly)
        oboxes[i] = { x0, y0, x1, y1 }
        grow(x0, y0, x1, y1)
    end
    for _, q in ipairs(polys) do grow(q[2], q[3], q[4], q[5]) end
    local c = { inside = 0, covered = 0, spilled = 0, doubled = 0 }
    if X0 < X1 then
        if sample <= 0 then
            local ow, oh = 0, 0
            for _, b in ipairs(oboxes) do ow, oh = math.max(ow, b[3] - b[1]), math.max(oh, b[4] - b[2]) end
            sample = math.max(2, math.min(ow, oh) / 50)
        end
        local y = Y0 + sample * 0.381966
        while y < Y1 do
            local x = X0 + sample * 0.381966
            while x < X1 do
                local inside = false
                for i, poly in ipairs(outlines) do
                    local b = oboxes[i]
                    if x >= b[1] and x <= b[3] and y >= b[2] and y <= b[4] and point_in(poly, x, y) then inside = true break end
                end
                local n = 0
                for _, q in ipairs(polys) do
                    if x >= q[2] and x <= q[4] and y >= q[3] and y <= q[5] and point_in(q[1], x, y) then n = n + 1 end
                end
                if inside then
                    c.inside = c.inside + 1
                    if n > 0 then c.covered = c.covered + 1 end
                elseif n > 0 then
                    c.spilled = c.spilled + 1
                end
                if n > 1 then c.doubled = c.doubled + 1 end
                x = x + sample
            end
            y = y + sample
        end
    end
    s.cover_key, s.cover = key, c
    return c
end

-- shapes_cover: the shapes of `structure` (a shape_pieces structure) fill the board.
-- In cells mode: `board` (text rows over its cells: "." no cell, "#" one shape deep, a digit that many shapes deep,
-- "o" one deep with a peg, "+" may stay empty). With `exact` (the default) each cell holds as many as its mark says,
-- else no more. Every shape's peg is on an "o" and every "o" has a peg. The share is that of the cells filled.
-- In outline mode: no more than `tolerance` (a share of the outline's area; else the structure's, else 0.03) of the
-- outline is left uncovered, covered outside it, or (unless the structure's `overlap`) covered twice; judged at
-- points `sample` apart (0: a fiftieth of the outline's size). The share is that of the outline covered.
-- `use_all` (the default): every shape (not a bin's copies) is on the board.
K.register("goal", "shapes_cover", {
    schema = {
        { id = "structure", type = "text", default = "shapes", group = "goal", label = "The shapes (a structure's id)", help = "The shapes structure whose shapes must cover the outline." },
        { id = "board", type = "grid", group = "goal", label = "The board's marks (text rows)", help = "cells mode: what each cell must hold" },
        { id = "exact", type = "bool", default = true, group = "goal", label = "Each cell filled exactly", help = "cells mode: off, no cell over its mark" },
        { id = "use_all", type = "bool", default = true, group = "goal", label = "Every shape used", help = "A bin's copies are never required" },
        { id = "tolerance", type = "number", min = 0, group = "goal", label = "Tolerance (share of the outline)",
            help = "outline mode: how much may be left uncovered, spill over, or be covered twice (else the structure's, else 0.03)" },
        { id = "sample", type = "number", min = 0, group = "goal", label = "Sample step (points)",
            help = "outline mode: coverage is judged at points this far apart (0: a fiftieth of the outline's size)" },
        { id = "row_totals", type = "list", group = "goal", label = "Each row's total (none or false: any)",
            help = "cells mode: the values of the shapes' cells covering each board row must add up to this" },
        { id = "col_totals", type = "list", group = "goal", label = "Each column's total (none or false: any)",
            help = "cells mode: the values of the shapes' cells covering each board column must add up to this" },
    },
    check = function(p, spec)
        local st = K.structure(p, spec.structure or "shapes")
        if not st then return false, 0 end
        local sspec = st.spec
        if sspec.mode == "outline" then
            local s = shapes_state(p, sspec)
            local tol = num(spec.tolerance, num(sspec.tolerance, 0.03))
            local c = free_cover(p, sspec, s.outline, num(spec.sample, num(sspec.sample, 0)))
            if c.inside == 0 then return false, 0 end
            local ok = (c.inside - c.covered) / c.inside <= tol and c.spilled / c.inside <= tol
                and (sspec.overlap or c.doubled / c.inside <= tol)
            if spec.use_all ~= false then
                for _, e in ipairs(s.list) do
                    if not e.bin and type(e.at) ~= "table" then ok = false end
                end
            end
            return ok, c.covered / c.inside
        end
        local map, off = coverage(p, sspec)
        local rows = rows_of(spec.board)
        local prefix = board_prefix(p, sspec)
        local ok = not (spec.use_all ~= false and #off > 0)
        local want, have = 0, 0
        for r, row in ipairs(rows) do
            for c = 1, #row do
                local mark = row:sub(c, c)
                local id = prefix .. ":" .. r .. ":" .. c
                local m = map[id] or { n = 0, pegs = 0 }
                local need = (mark == "." or mark == " ") and 0 or (mark == "+" and -1) or tonumber(mark) or 1
                if need > 0 then
                    want = want + need
                    have = have + math.min(need, m.n)
                    if (spec.exact ~= false and m.n ~= need) or m.n > need then ok = false end
                    if mark == "o" and m.pegs ~= 1 then ok = false end
                    if mark ~= "o" and m.pegs > 0 then ok = false end
                elseif need == -1 then
                    if m.n > 1 or m.pegs > 0 then ok = false end
                elseif m.n > 0 then
                    ok = false
                end
            end
        end
        local function totals(list, of_row)
            if type(list) ~= "table" then return end
            local sums = {}
            for _, m in pairs(map) do
                local k = of_row and m.r or m.c
                sums[k] = (sums[k] or 0) + (m.sum or 0)
            end
            for i, t in pairs(list) do
                if tonumber(t) and (sums[i] or 0) ~= tonumber(t) then ok = false end
            end
        end
        totals(spec.row_totals, true)
        totals(spec.col_totals, false)
        return ok and want > 0, want > 0 and have / want or 0
    end,
})

-- ── edges ───────────────────────────────────────────────────────────────────
-- A piece's edges are its value `edges`: its sides' marks joined by commas, as it lies unturned (top, right,
-- bottom, left on a grid; the side toward the turn back, then the side toward the turn on, on a ring; one mark on a
-- wheel). Turned by its `angle`, a grid piece's marks move round a side a quarter turn; a ring piece turned half
-- way has its two sides swapped.
local function marks(v)
    local out = {}
    for m in (tostring(v or "") .. ","):gmatch("([^,]*),") do out[#out + 1] = m end
    return out
end

local function edges_now(p, piece)
    local v = piece ~= nil and K.get(p, piece, "edges")
    if v == nil or v == false or v == "" then return nil end
    local e = marks(v)
    local n = #e
    if n <= 1 then return e end
    local turn = 360 / n
    local k = math.floor(num(K.get(p, piece, "angle"), 0) / turn + 0.5) % n
    local out = {}
    for i = 1, n do out[i] = e[((i - 1 - k) % n) + 1] end
    return out
end

local function marks_match(spec, a, b, plain)
    if a == nil or b == nil or a == "" or b == "" then return false end
    if plain or (spec.match or "same") == "same" then return a == b end
    for _, pr in ipairs(type(spec.pairs) == "table" and spec.pairs or {}) do
        local x, y = tostring(pr[1] or pr.a), tostring(pr[2] or pr.b)
        if (a == x and b == y) or (a == y and b == x) then return true end
    end
    return false
end

-- edges_match: every touching edge of the pieces matches. `layout`: grid (the places of `structure`, each beside
-- the next by sides; with `border`, every side on the board's edge must be that mark), ring (each place's piece
-- beside the next round the ring) or wheel (the piece in each place of `structure` against the one in the same place
-- of `outer`). `match`: same (the same mark), or pairs (marks that go together, as `pairs` lists them). `filled`
-- (the default): every place holds a piece. The share is that of the edges matched.
K.register("goal", "edges_match", {
    schema = {
        { id = "layout", type = "choice", choices = { "grid", "ring", "wheel" }, default = "grid", group = "goal", help = "How the board's places neighbor each other: a grid, a ring, or a wheel (rings round a middle)." },
        { id = "structure", type = "text", default = "cell", group = "goal", label = "The board (a structure's id)", help = "The board whose pieces' edges are judged." },
        { id = "outer", type = "text", default = "outer", group = "goal", label = "The wheel's outer ring", help = "With a wheel: the ring that is outermost." },
        { id = "match", type = "choice", choices = { "same", "pairs" }, default = "same", group = "goal", help = "same: facing edges must bear the same mark; pairs: marks that go together (pairs)." },
        { id = "pairs", type = "list", group = "goal", label = "Marks that go together", help = "With match = pairs: the marks that go together, each { A, B }." },
        { id = "border", type = "text", group = "goal", label = "The mark on the board's edges", help = "The mark that edges on the board's border must bear; none: any." },
        { id = "filled", type = "bool", default = true, group = "goal", label = "Every place filled", help = "On: every place must hold a piece." },
    },
    check = function(p, spec)
        local places = K.places(p, spec.structure or "cell")
        local n, total, filled = 0, 0, true
        local function judge(a, b, plain)
            total = total + 1
            if marks_match(spec, a, b, plain) then n = n + 1 end
        end
        local layout = spec.layout or "grid"
        for i, place in ipairs(places) do
            local piece = K.top(p, place)
            if piece == nil then filled = false end
            local e = edges_now(p, piece)
            if layout == "grid" then
                for side, dir in ipairs({ "up", "right", "down", "left" }) do
                    local next_place = K.step(p, place, dir)
                    if next_place == nil then
                        if spec.border and spec.border ~= "" then judge(e and e[side], spec.border, true) end
                    elseif side == 2 or side == 3 then
                        local f = edges_now(p, K.top(p, next_place))
                        judge(e and e[side], f and f[side == 2 and 4 or 1])
                    end
                end
            elseif layout == "ring" then
                local f = edges_now(p, K.top(p, places[(i % #places) + 1]))
                judge(e and e[2], f and f[1])
            else
                local outer = K.places(p, spec.outer or "outer")[i]
                local f = outer and edges_now(p, K.top(p, outer))
                judge(e and e[1], f and f[1])
            end
        end
        if spec.filled ~= false and not filled then return false, total > 0 and n / total or 0 end
        return total > 0 and n == total, total > 0 and n / total or 0
    end,
})

-- A piece's look with its edges' marks: its color, and a mark at each side (a wedge in the mark's color when
-- `edge_colors` names one, and the mark's text), turned with the piece.
local EDGE_COLORS = { "red", "blue", "green", "gold", "violet", "orange", "teal", "pink" }
local function mark_color(part, m)
    local named = type(part.edge_colors) == "table" and part.edge_colors[m]
    if named then return named end
    local h = 0
    for i = 1, #m do h = (h * 31 + m:byte(i)) % 997 end
    return EDGE_COLORS[(h % #EDGE_COLORS) + 1]
end

K.register("look", "edge_piece", {
    draw = function(p, part, look, on, x, y, w, h)
        neo.draw.fill(x, y, w, h, look.color or "stone")
        local e = edges_now(p, part.id) or {}
        local cx, cy = x + w / 2, y + h / 2
        if #e == 1 then
            if e[1] ~= "" then
                neo.draw.circle(cx, cy, math.min(w, h) / 3, mark_color(part, e[1]), true)
                neo.draw.text(e[1], x, y, w, h, look.size or R.theme.text_body, look.text_color or "white", 0, true)
            end
        elseif #e == 2 then
            for side = 1, 2 do
                local m = e[side]
                if m ~= "" then
                    local sx = side == 1 and x or (x + w / 2)
                    neo.draw.fill(sx + 2, y + h / 4, w / 2 - 4, h / 2, mark_color(part, m))
                    neo.draw.text(m, sx, y, w / 2, h, look.size or R.theme.text_small, look.text_color or "white", 0, true)
                end
            end
        else
            local corners = { { x, y }, { x + w, y }, { x + w, y + h }, { x, y + h } }
            for side = 1, 4 do
                local m = e[side]
                if m and m ~= "" then
                    local a, b = corners[side], corners[(side % 4) + 1]
                    neo.draw.poly({ a[1], a[2], b[1], b[2], cx, cy }, mark_color(part, m), true)
                    local tx, ty = (a[1] + b[1] + cx) / 3, (a[2] + b[2] + cy) / 3
                    neo.draw.text(m, tx - 12, ty - 10, 24, 20, look.size or R.theme.text_small, look.text_color or "white", 0, true)
                end
            end
        end
        local edge = (on.hover or on.pressed or on.selected or on.lit) and R.theme.mark or { 20, 20, 24 }
        neo.draw.frame(x, y, w, h, edge, 2)
        if look.label and look.label ~= "" and #e ~= 1 then
            neo.draw.text(tostring(look.label), x, y + h - 18, w, 16, R.theme.text_small, look.text_color or "white", 0, false)
        end
    end,
})

-- ── shared by the presets ───────────────────────────────────────────────────
-- Where a tray goes by default: under a board that ends at `bottom`.
local function tray_box(o, bottom)
    local A = area()
    local t = type(o.tray) == "table" and o.tray or {}
    local y = num(t[2] or t.y, bottom + 20)
    return num(t[1] or t.x, 20), y, num(t[3] or t.w, A.w - 40), num(t[4] or t.h, math.max(80, A.h - y - 60))
end

-- How the pieces move: drag, click (picked, then put), or swap; and how they turn.
local function move_takes(o, m, places, start_board)
    local how = o.move or "auto"
    if how == "auto" then how = start_board and "swap" or "drag" end
    if how == "drag" then
        m.takes[#m.takes + 1] = { take = "drag", parts = "piece:*", snap_to = "places", within = o.snap, ["return"] = "last" }
    elseif how == "click" then
        m.takes[#m.takes + 1] = { take = "pick", parts = "piece:*" }
        m.takes[#m.takes + 1] = { take = "drop", parts = places }
    elseif how == "swap" then
        local sel = { "piece:*" }
        for _, s in ipairs(places) do sel[#sel + 1] = s end
        m.takes[#m.takes + 1] = { take = "piece_swap", parts = sel }
    end
end

local function turn_takes(o, m, steps, ids)
    if steps <= 0 then return end
    local by = o.turn_by or "right_click"
    if by == "turntable" then
        for _, id in ipairs(ids) do
            m.takes[#m.takes + 1] = { take = "rotate", parts = id, by = "knob", knob = "turn", steps = steps,
                when = { part = id, name = "pos", value = "turntable:1" } }
        end
    else
        m.takes[#m.takes + 1] = { take = "rotate", parts = "piece:*", by = by, steps = steps }
    end
end

local function turntable_parts(o, m)
    if (o.turn_by or "") ~= "turntable" then return {} end
    local A = area()
    local t = type(o.turntable) == "table" and o.turntable or {}
    local x, y = num(t[1] or t.x, A.w - 140), num(t[2] or t.y, 60)
    local w, h = num(t[3] or t.w, 100), num(t[4] or t.h, 100)
    m.structures[#m.structures + 1] = { kind = "slots", id = "turntable", prefix = "turntable", places = { { x = x, y = y, w = w, h = h } } }
    m.parts[#m.parts + 1] = { id = "turn", x = x, y = y + h + 8, w = w, h = 36, label = o.turn_label or "Turn", color = "steel", takes = { "press" } }
    return { "turntable:*" }
end

-- ── jigsaw ──────────────────────────────────────────────────────────────────
-- Pieces of a picture (each its section of `picture`, else numbered) put back on a board: dragged (or clicked,
-- picked and put) from a tray or a scattered heap to their places, or swapped where they lie (`start = "board"`).
-- Turned when `turn` is more than 0. Several `boards` (each { id, rows, cols, cells, x, y, picture, label }) take
-- their own pieces, side by side or, with `pages`, a page each. `cells` (free places: { x, y, w, h, id }) lay round
-- or torn pieces where they belong.
local JIGSAW = {
    { id = "rows", type = "int", default = 3, min = 1, by_level = true, group = "Board" },
    { id = "cols", type = "int", default = 3, min = 1, by_level = true, group = "Board" },
    { id = "piece_w", type = "number", default = 80, min = 8, group = "Board", label = "Piece width" },
    { id = "piece_h", type = "number", default = 80, min = 8, group = "Board", label = "Piece height" },
    { id = "gap", type = "number", default = 0, min = 0, group = "Board" },
    { id = "x", type = "number", group = "Board", label = "Left" },
    { id = "y", type = "number", group = "Board", label = "Top" },
    { id = "cells", type = "list", group = "Board", label = "Free places (x, y, w, h, id) instead of rows" },
    { id = "boards", type = "list", group = "Board", label = "Several boards (id, rows, cols, cells, x, y, picture, label)" },
    { id = "pages", type = "bool", default = false, group = "Board", label = "A page for each board" },
    { id = "page_by", type = "choice", choices = { "tabs", "turn", "both" }, default = "tabs", group = "Board", label = "Pages chosen by",
        help = "With pages: tabs (a tab a board), turn (buttons < and > turn to the board before and after, as a thing turned to show its sides), or both." },
    { id = "picture", type = "picture", group = "Picture" },
    { id = "picture_w", type = "number", min = 1, group = "Picture", label = "Picture width (else the board's)" },
    { id = "picture_h", type = "number", min = 1, group = "Picture", label = "Picture height (else the board's)" },
    { id = "guide", type = "bool", default = false, group = "Picture", label = "The picture shown faintly on the board" },
    { id = "labels", type = "bool", default = true, group = "Picture", label = "Numbered pieces (without a picture)" },
    { id = "color", type = "text", group = "Picture", label = "Piece color" },
    { id = "piece_shape", type = "text", group = "Picture", label = "Piece shape (a sketch shape)" },
    { id = "start", type = "choice", choices = { "tray", "scatter", "board" }, default = "tray", group = "Start", label = "Pieces start" },
    { id = "shuffle", type = "bool", default = true, group = "Start" },
    { id = "seed", type = "int", min = 1, group = "Start", label = "Shuffle seed (else the game's)" },
    { id = "tray", type = "list", group = "Start", label = "Tray or heap (x, y, w, h)" },
    { id = "move", type = "choice", choices = { "auto", "drag", "click", "swap" }, default = "auto", group = "Play", label = "Pieces move by" },
    { id = "snap", type = "int", default = 60, min = 0, group = "Play", label = "Snaps within (points)" },
    { id = "turn", type = "int", default = 0, min = 0, by_level = true, group = "Play", label = "Turns (4: quarter turns; 0: none)" },
    { id = "turn_by", type = "choice", choices = { "right_click", "click", "drag", "turntable" }, default = "right_click", group = "Play", label = "Turned by" },
    { id = "turned", type = "bool", default = true, group = "Play", label = "Pieces start turned" },
    { id = "turntable", type = "list", group = "Play", label = "Turntable (x, y, w, h)" },
    { id = "turn_label", type = "text", default = "Turn", group = "Play" },
    { id = "lock_right", type = "bool", default = false, by_level = true, group = "Play", label = "A piece put right stays" },
    { id = "show_correct", type = "bool", default = false, by_level = true, group = "Play", label = "Pieces put right show lit" },
}

local function jigsaw_expand(o)
    local A = area()
    local roll = chance(seed_of(o))
    local m = with_rules(o, { structures = {}, parts = {}, decor = {} })
    local boards = type(o.boards) == "table" and #o.boards > 0 and o.boards or { {} }
    local single = #boards == 1
    local turn = math.max(0, math.floor(num(o.turn, 0)))
    local pages = (not single and o.pages) and { kind = "pages", id = "pages", tabs = {}, x = 20, y = 50, show = o.page_by } or nil
    if pages then m.structures[#m.structures + 1] = pages end
    local pieces, homes, places, ids, bottom = {}, {}, {}, {}, 0
    local next_x = num(o.x, 20)
    for bi, b in ipairs(boards) do
        local bid = single and "cell" or tostring(b.id or ("b" .. bi))
        local pw, ph = num(b.piece_w, o.piece_w), num(b.piece_h, o.piece_h)
        local gap = num(o.gap, 0)
        local cells = b.cells or (single and o.cells) or nil
        local rows, cols = num(b.rows, o.rows), num(b.cols, o.cols)
        local bw, bh = cols * pw + (cols - 1) * gap, rows * ph + (rows - 1) * gap
        local bx = num(b.x, (single or pages) and num(o.x, math.floor((A.w - bw) / 2)) or next_x)
        local by = num(b.y, num(o.y, pages and 100 or 60))
        next_x = bx + bw + 30
        local grid = { kind = "grid", id = bid, prefix = bid, cell_w = pw, cell_h = ph, gap = gap, x = bx, y = by,
            accepts = (not single) and { bid } or nil, page = pages and bid or nil }
        local list = {}
        if type(cells) == "table" then
            grid.shape, grid.cells = "free", cells
            local x0, y0, x1, y1 = math.huge, math.huge, -math.huge, -math.huge
            for k, c in ipairs(cells) do
                local w, h = num(c.w, pw), num(c.h, ph)
                local cx, cy = c.w and num(c.x, 0) or num(c.x or c[1], 0) - w / 2, c.h and num(c.y, 0) or num(c.y or c[2], 0) - h / 2
                list[k] = { home = bid .. ":" .. tostring(c.id or k), x = cx, y = cy, w = w, h = h }
                x0, y0, x1, y1 = math.min(x0, cx), math.min(y0, cy), math.max(x1, cx + w), math.max(y1, cy + h)
            end
            bx, by, bw, bh = x0, y0, x1 - x0, y1 - y0
        else
            grid.rows, grid.cols = rows, cols
            for r = 1, rows do
                for c = 1, cols do
                    list[#list + 1] = { home = bid .. ":" .. r .. ":" .. c, x = bx + (c - 1) * (pw + gap), y = by + (r - 1) * (ph + gap), w = pw, h = ph }
                end
            end
        end
        bottom = math.max(bottom, by + bh)
        if pages then pages.tabs[#pages.tabs + 1] = { id = bid, label = b.label or bid } end
        m.structures[#m.structures + 1] = grid
        places[#places + 1] = bid .. ":*"
        local pic = b.picture or o.picture
        local sx, sy = num(b.picture_w or o.picture_w, bw) / bw, num(b.picture_h or o.picture_h, bh) / bh
        if pic and o.guide then
            m.decor[#m.decor + 1] = { picture = pic, x = bx, y = by, w = bw, h = bh, warp = { alpha = 0.3 }, page = pages and bid or nil }
        end
        local board_pieces = {}
        for k, cell in ipairs(list) do
            local id = single and ("piece:" .. k) or ("piece:" .. bid .. ":" .. k)
            local spec = { id = id, kind = single and "piece" or bid, w = cell.w, h = cell.h, color = b.color or o.color,
                shape = o.piece_shape }
            if pic then
                spec.picture = pic
                spec.warp = { src = { (cell.x - bx) * sx, (cell.y - by) * sy, cell.w * sx, cell.h * sy } }
            elseif o.labels ~= false then
                spec.label = tostring(k)
            end
            if turn > 0 and o.turned ~= false then spec.angle = (roll(turn) - 1) * (360 / turn) end
            homes[id] = cell.home
            ids[#ids + 1] = id
            pieces[#pieces + 1] = spec
            board_pieces[#board_pieces + 1] = spec
        end
        if o.start == "board" then
            local spots = {}
            for k, cell in ipairs(list) do spots[k] = cell.home end
            if o.shuffle ~= false then
                shuffled(spots, roll)
                local same = true
                for k, cell in ipairs(list) do if spots[k] ~= cell.home then same = false end end
                if same and #spots > 1 then spots[1], spots[2] = spots[2], spots[1] end
            end
            for k, spec in ipairs(board_pieces) do spec.at = spots[k] end
            grid.pieces = board_pieces
        end
    end
    if o.start ~= "board" then
        local order = {}
        for i, s in ipairs(pieces) do order[i] = s end
        if o.shuffle ~= false then shuffled(order, roll) end
        local tx, ty, tw, th = tray_box(o, bottom)
        if o.start == "scatter" then
            local loose = {}
            local pw, ph = num(o.piece_w, 80), num(o.piece_h, 80)
            local per = math.max(1, math.floor(tw / (pw + 10)))
            for i = 1, #order do
                local k = i - 1
                local jx, jy = roll(11) - 6, roll(11) - 6
                loose[i] = { x = tx + (k % per) * (pw + 10) + pw / 2 + jx, y = ty + math.floor(k / per) * (ph + 10) + ph / 2 + jy, w = pw, h = ph }
                order[i].at = "loose:" .. i
            end
            m.structures[#m.structures + 1] = { kind = "grid", id = "loose", prefix = "loose", shape = "free", cells = loose, pieces = order }
            places[#places + 1] = "loose:*"
        else
            m.structures[#m.structures + 1] = { kind = "tray", id = "tray", x = tx, y = ty, w = tw, h = th,
                piece_w = num(o.piece_w, 80), piece_h = num(o.piece_h, 80), pieces = order }
            places[#places + 1] = "tray"
        end
    end
    for _, s in ipairs(turntable_parts(o, m)) do places[#places + 1] = s end
    move_takes(o, m, places, o.start == "board")
    turn_takes(o, m, turn, ids)
    m.goals = { { kind = "placed", homes = homes, turn = turn > 0 } }
    return m
end

-- The pieces at home (and turned right, when they turn): lit with `show_correct`, held with `lock_right`.
local function homes_of(p)
    for _, g in ipairs(type(p.make.goals) == "table" and p.make.goals or {}) do
        if type(g) == "table" and g.kind == "placed" and type(g.homes) == "table" then return g.homes, g.turn end
    end
    return {}, false
end

local function mark_right(p)
    local o = p.def
    if not (o.lock_right or o.show_correct) then return end
    local homes, turn = homes_of(p)
    for id, home in pairs(homes) do
        local right = K.where(p, id) == home and (not turn or math.floor(num(K.get(p, id, "angle"), 0) + 0.5) % 360 == 0)
        local ps = R.part_state(p, id)
        if o.show_correct then ps.lit = right or nil end
        if o.lock_right and right then ps.locked = true end
    end
end

K.preset("jigsaw", described("jigsaw", {
    solve = function(p) return K.solve_homes(p) end,
    schema = schema_of(JIGSAW),
    expand = jigsaw_expand,
    enter = function(p)
        K.on(p, "move", function(pp) mark_right(pp) end)
        K.on(p, "rotate", function(pp) mark_right(pp) end)
        mark_right(p)
    end,
    reset = function(p)
        local homes = homes_of(p)
        for id in pairs(homes) do R.part_state(p, id).locked = nil end
        mark_right(p)
    end,
}))

-- ── packing ─────────────────────────────────────────────────────────────────
-- Shapes set, turned and flipped to fill a board. `mode`: cells (shapes of whole cells on the board's cells: `board`
-- text rows, "#" a cell to fill, a digit a cell filled that many shapes deep, "o" a cell for a peg, "+" a cell that
-- may stay empty, "." none; `fill`: exact, every cell to its depth, or fit, no cell over its depth) or outline (free
-- shapes, `poly` corners or `cells`, laid over `outline` and judged by the share of it they cover within
-- `tolerance`; without `outline`, the board's cells are the outline). `bins` hand out copies of a shape;
-- `turntable` turns and flips the shape laid on it. Every shape must be used unless `use_all` is false.
local PACKING = {
    { id = "mode", type = "choice", choices = { "cells", "outline" }, default = "cells", group = "Board", label = "Shapes are",
        help = "cells: shapes of whole cells fill the board's cells; outline: free shapes cover an outline, judged by area" },
    { id = "board", type = "grid", default = { "###", "###" }, by_level = true, group = "Board", label = "The board (text rows)",
        help = "# a cell to fill, a digit that many shapes deep, o a cell for a peg, + may stay empty, . none; in outline mode, the outline when none is given" },
    { id = "cell_size", type = "number", default = 50, min = 8, group = "Board", help = "A cell's size in points (also a free shape's cells)" },
    { id = "x", type = "number", group = "Board", label = "Left", help = "The board's (or the outline's points') left; else centered" },
    { id = "y", type = "number", group = "Board", label = "Top", help = "The board's (or the outline's points') top; else 60" },
    { id = "outline", type = "list", by_level = true, group = "Outline", label = "The outline (x1, y1, ... or a list of polygons)",
        help = "outline mode: the polygons to cover, in points from x, y; else the board's cells" },
    { id = "tolerance", type = "number", default = 0.03, min = 0, max = 1, group = "Outline", label = "Tolerance (share of the area)",
        help = "outline mode: how much of the outline may stay uncovered, and how much may spill over it or be covered twice" },
    { id = "sample", type = "number", default = 0, min = 0, group = "Outline", label = "Judged every (points)",
        help = "outline mode: coverage is judged at points this far apart; 0: a fiftieth of the outline's size" },
    { id = "snap", type = "number", default = 10, min = 0, group = "Outline", label = "Corner snap (points)",
        help = "outline mode: a corner let go this near a corner of the outline or of another shape moves onto it; 0: none" },
    { id = "snap_grid", type = "number", default = 0, min = 0, group = "Outline", label = "Grid step (points)",
        help = "outline mode: a shape's box lands on a grid of this step from the outline's top left (tiles on a grid); 0: none" },
    { id = "margin", type = "number", default = 40, min = 0, group = "Outline", label = "Room round the outline (points)",
        help = "outline mode: a shape let go with its middle this near the outline stays on the board" },
    { id = "outline_color", type = "text", group = "Outline", label = "The outline's color", help = "outline mode: the color the outline is drawn in" },
    { id = "shapes", type = "list", default = { { cells = { "##", "#." } }, { cells = { ".#", "##" } } }, by_level = true, group = "Shapes",
        label = "Shapes (id, cells or poly, values, color, label, at, angle, flipped)",
        help = "cells: text rows with # and o; poly (outline mode): corners x1, y1, ...; at: a cell R:C (cells) or { x, y }, its middle from x, y (outline)" },
    { id = "bins", type = "list", by_level = true, group = "Shapes", label = "Bins (id, cells or poly, count, color, label, x, y)",
        help = "Each bin hands out a copy of its shape at each drag, count of them (else enough to fill the board); a copy let go off the board goes back" },
    { id = "tray", type = "list", group = "Shapes", label = "Where shapes wait (x, y, w, h)", help = "The shapes and bins are laid out in this box (else under the board)" },
    { id = "turn", type = "int", default = 4, min = 0, group = "Play", label = "Steps to a turn (0: none)",
        help = "cells mode: 4 (quarter turns) or 0; outline mode: any number (8: eighth turns)" },
    { id = "turn_free", type = "bool", default = false, group = "Play", label = "Any angle",
        help = "outline mode: turned to any angle by a drag on the handle or the Turn button; with steps, snapped to one on letting go" },
    { id = "turn_by", type = "choice", choices = { "right_click", "click", "handle", "turntable" }, default = "right_click", group = "Play", label = "Turned by",
        help = "right_click; click (left on, right back); handle (a knob above each shape: a click turns it, a drag turns it round); turntable" },
    { id = "flip", type = "bool", default = false, by_level = true, group = "Play", label = "Shapes may be flipped", help = "Shapes are turned over left to right" },
    { id = "flip_by", type = "choice", choices = { "auto", "click", "right_click", "button", "turntable" }, default = "auto", group = "Play", label = "Flipped by",
        help = "auto: a click when turned by right click, the turntable's Flip button with a turntable, else a Flip button for the shape picked last" },
    { id = "flip_x", type = "number", default = 20, group = "Play", label = "Flip button left", help = "Where the Flip button lies without a turntable" },
    { id = "flip_y", type = "number", default = 20, group = "Play", label = "Flip button top", help = "Where the Flip button lies without a turntable" },
    { id = "turntable", type = "list", group = "Play", label = "Turntable (x, y, w, h)",
        help = "With turn_by = turntable: where it lies (else the right of the screen); a shape let go on it lies there" },
    { id = "turn_label", type = "text", default = "Turn", group = "Play", help = "The turntable's Turn button" },
    { id = "flip_label", type = "text", default = "Flip", group = "Play", help = "The Flip button" },
    { id = "fill", type = "choice", choices = { "exact", "fit" }, default = "exact", group = "Play", label = "Solved when",
        help = "cells mode: exact, every cell to its depth; fit, no cell past its depth" },
    { id = "use_all", type = "bool", default = true, group = "Play", label = "Every shape used", help = "A bin's copies are never required" },
    { id = "overlap", type = "bool", default = false, group = "Play", label = "Shapes may overlap",
        help = "cells mode: past a cell's depth; outline mode: shapes covering each other are not judged" },
    { id = "turntable_drag", type = "bool", default = true, group = "Play", label = "A drag on the turntable turns its shape",
        help = "A drag round the turntable (off the shape) turns the shape lying on it; let go, it lands on a step of turn" },
    { id = "pages", type = "list", by_level = true, group = "Pages", label = "Boards a page each ({ id, label, board, outline, shapes, bins, x, y, ... })",
        help = "Each page its own board (any board options: board, outline, shapes, bins, x, y, cell_size, tray); every page must be filled" },
    { id = "page_by", type = "choice", choices = { "tabs", "turn", "both" }, default = "tabs", group = "Pages", label = "Pages chosen by",
        help = "tabs (a tab a page), turn (buttons < and > to the page before and after), or both" },
    { id = "row_totals", type = "list", by_level = true, group = "Totals", label = "Each row's total (none or false: any)",
        help = "cells mode: shapes carry values (a shape's values, rows as its cells); the values covering each row must add up to its total, shown at the row's right" },
    { id = "col_totals", type = "list", by_level = true, group = "Totals", label = "Each column's total (none or false: any)",
        help = "cells mode: the values covering each column must add up to its total, shown under the column" },
}

local SHAPE_COLORS = { "brass", "red", "blue", "green", "violet", "orange", "teal", "pink" }

-- One board of shapes: its grid (cells mode), its shapes and their goal. On page `n` (with `pages`) the ids carry
-- the page: board`n`, cell`n`:R:C, shapes`n`, shape:`n`:I, bins b`n`.I, and every part is on the page `tab`.
local function packing_board(o, m, n, tab)
    local sfx = n and tostring(n) or ""
    local A = area()
    local rows = rows_of(o.board)
    local cols = widest(rows)
    local cs = num(o.cell_size, 50)
    local free = o.mode == "outline"
    local x, y = num(o.x, math.floor((A.w - cols * cs) / 2)), num(o.y, 60)
    local mask, layout = {}, {}
    for r = 1, #rows do
        local row = rows[r] .. string.rep(".", cols - #rows[r])
        rows[r] = row
        mask[r] = row:gsub("[^%. ]", "#")
        for c = 1, cols do
            local mark = row:sub(c, c)
            if not free and (mark == "o" or (tonumber(mark) or 1) > 1 or mark == "+") then
                layout["cell:" .. r .. ":" .. c] = { label = mark == "+" and "" or mark }
            end
        end
    end
    local outlines, area_box, bottom = nil, nil, y + #rows * cs
    if free then
        local rel = polygons(o.outline)
        if #rel == 0 then
            for r = 1, #rows do
                for c = 1, cols do
                    if mask[r]:sub(c, c) == "#" then
                        local cx, cy = (c - 1) * cs, (r - 1) * cs
                        rel[#rel + 1] = { cx, cy, cx + cs, cy, cx + cs, cy + cs, cx, cy + cs }
                    end
                end
            end
        end
        local x0, y0, x1, y1 = math.huge, math.huge, -math.huge, -math.huge
        for _, poly in ipairs(rel) do
            local a, b, c, d = bounds(poly)
            x0, y0, x1, y1 = math.min(x0, a), math.min(y0, b), math.max(x1, c), math.max(y1, d)
        end
        if x0 > x1 then x0, y0, x1, y1 = 0, 0, cs, cs end
        x = num(o.x, math.floor((A.w - (x1 - x0)) / 2 - x0))
        outlines = {}
        for i, poly in ipairs(rel) do
            local pts = {}
            for k = 1, #poly - 1, 2 do pts[k], pts[k + 1] = poly[k] + x, poly[k + 1] + y end
            outlines[i] = pts
        end
        local mg = num(o.margin, 40)
        area_box = { x + x0 - mg, y + y0 - mg, x1 - x0 + 2 * mg, y1 - y0 + 2 * mg }
        bottom = y + y1
    end
    local function own(list, bins)
        local out = {}
        for i, s in ipairs(type(list) == "table" and list or {}) do
            local d = {}
            if type(s) == "string" then d.cells = s else for k, v in pairs(s) do d[k] = v end end
            if n and d.id == nil then d.id = bins and ("b" .. n .. "." .. i) or ("shape:" .. n .. ":" .. i) end
            d.color = d.color or SHAPE_COLORS[((i - 1) % #SHAPE_COLORS) + 1]
            if free then
                if type(d.at) == "table" then d.at = { num(d.at[1] or d.at.x, 0) + x, num(d.at[2] or d.at.y, 0) + y } else d.at = nil end
            elseif d.at and not tostring(d.at):find(":") then
                d.at = "cell" .. sfx .. ":" .. d.at
            end
            out[i] = d
        end
        return out
    end
    local shapes = own(o.shapes)
    for i, d in ipairs(shapes) do d.label = d.label or tostring(i) end
    local turntable = o.turntable
    if o.turn_by == "turntable" and type(turntable) ~= "table" then turntable = { A.w - 140, 60, 100, 100 } end
    for id, f in pairs(layout) do m.layout[(id:gsub("^cell:", "cell" .. sfx .. ":"))] = f end
    local sspec = { kind = "shape_pieces", id = "shapes" .. sfx, board = "board" .. sfx, shapes = shapes, bins = own(o.bins, true), cell_size = cs,
        mode = free and "outline" or "cells", outline = outlines, area = area_box, snap = o.snap, snap_grid = o.snap_grid,
        tolerance = o.tolerance, sample = o.sample, turn = o.turn, turn_free = o.turn_free, turn_by = o.turn_by,
        flip = o.flip, flip_by = o.flip_by, flip_x = o.flip_x, flip_y = o.flip_y, turntable = turntable, turntable_drag = o.turntable_drag,
        turn_label = o.turn_label, flip_label = o.flip_label, overlap = o.overlap, heights = rows, outline_color = o.outline_color,
        tray = type(o.tray) == "table" and o.tray or { 20, bottom + 30, A.w - 40, 160 }, page = tab,
        prefix = n and ("shape" .. sfx) or nil }
    if not free then
        m.structures[#m.structures + 1] = { kind = "grid", id = "board" .. sfx, prefix = "cell" .. sfx, rows = #rows, cols = cols,
            cell_size = cs, gap = 0, x = x, y = y, mask = mask, page = tab }
    end
    m.structures[#m.structures + 1] = sspec
    m.goals[#m.goals + 1] = { kind = "shapes_cover", structure = "shapes" .. sfx, board = rows, exact = o.fill ~= "fit", use_all = o.use_all ~= false,
        row_totals = o.row_totals, col_totals = o.col_totals }
    if not free then
        m.parts = m.parts or {}
        for r, t in pairs(type(o.row_totals) == "table" and o.row_totals or {}) do
            if tonumber(t) then
                m.parts[#m.parts + 1] = { id = "total" .. sfx .. ":row:" .. r, x = x + cols * cs + 6, y = y + (r - 1) * cs, w = cs, h = cs,
                    label = tostring(t), color = "night", inert = true, page = tab }
            end
        end
        for c, t in pairs(type(o.col_totals) == "table" and o.col_totals or {}) do
            if tonumber(t) then
                m.parts[#m.parts + 1] = { id = "total" .. sfx .. ":col:" .. c, x = x + (c - 1) * cs, y = y + #rows * cs + 6, w = cs, h = cs,
                    label = tostring(t), color = "night", inert = true, page = tab }
            end
        end
    end
end

-- With `pages` (each { id, label, and any board options: board, outline, shapes, bins, x, y, cell_size, tray... }),
-- a board a page, chosen by `page_by`; every page's board must be filled.
local function packing_expand(o)
    local m = with_rules(o, { layout = {}, structures = {}, goals = {} })
    local pages = type(o.pages) == "table" and #o.pages > 0 and o.pages or nil
    if not pages then
        packing_board(o, m)
        return m
    end
    local tabs = {}
    m.structures[1] = { kind = "pages", id = "pages", tabs = tabs, x = 20, y = 14, show = o.page_by }
    for i, page in ipairs(pages) do
        local po = {}
        for k, v in pairs(o) do po[k] = v end
        for k, v in pairs(type(page) == "table" and page or {}) do po[k] = v end
        local tab = tostring(type(page) == "table" and page.id or ("page" .. i))
        tabs[i] = { id = tab, label = type(page) == "table" and page.label or tostring(i) }
        packing_board(po, m, i, tab)
    end
    return m
end

-- The outlines to cover (of the page shown), drawn under the shapes.
local function packing_under(p)
    for _, def in ipairs(p.make and type(p.make.structures) == "table" and p.make.structures or {}) do
        local st = def.kind == "shape_pieces" and K.structure(p, def.id)
        local spec = st and st.spec
        if spec and spec.mode == "outline" and (spec.page == nil or K.page(p, "pages") == spec.page) then
            local color = spec.outline_color or { 44, 44, 52 }
            for _, poly in ipairs(shapes_state(p, spec).outline) do
                neo.draw.poly(poly, color, true)
                neo.draw.poly(poly, R.shade(color, 1.8), false, 2)
            end
        end
    end
end

-- For the solver (packing's solve_moves, solve_state): each shape (and each bin's) dragged by its middle onto each spot
-- of the board: each place's middle in cells mode, each corner and the middle of the outline in outline mode; each
-- shape turned as its puzzle turns shapes (a right click, a click, its handle's click); the Turn, Flip and Try
-- buttons where there are; a wait. Its states are told apart by each shape's place, turn and flip.
local function packing_moves(p, targets)
    local spots = {}
    local outline = false
    local cell_w, cell_h
    for _, def in ipairs(p.make and type(p.make.structures) == "table" and p.make.structures or {}) do
        local st = type(def) == "table" and def.kind == "shape_pieces" and K.structure(p, def.id)
        local spec = st and st.spec
        if spec and (spec.page == nil or K.page(p, "pages") == spec.page) then
            cell_w = num(spec.cell_w or spec.cell_size, 40)
            cell_h = num(spec.cell_h or spec.cell_size, 40)
            local tt = shapes_state(p, spec).turntable
            if type(tt) == "table" and tt[3] then spots[#spots + 1] = { tt[1] + tt[3] / 2, tt[2] + tt[4] / 2 } end
            if spec.mode == "outline" then
                outline = true
                for _, poly in ipairs(shapes_state(p, spec).outline) do
                    local sx, sy, n = 0, 0, 0
                    for i = 1, #poly - 1, 2 do
                        spots[#spots + 1] = { poly[i], poly[i + 1] }
                        sx, sy, n = sx + poly[i], sy + poly[i + 1], n + 1
                    end
                    if n > 0 then spots[#spots + 1] = { sx / n, sy / n } end
                end
            end
        end
    end
    if not outline then
        for _, id in ipairs(K.places and K.places(p) or {}) do
            local tid = tostring(id)
            if not (tid:match("^tray") or tid:match("^bin")) then
                local x, y = K.solve_place_middle(p, id)
                if x then spots[#spots + 1] = { x - R.area.x, y - R.area.y } end
            end
        end
    end
    local o = p.def or {}
    local by = o.turn_by or "right_click"
    local out = {}
    for _, t in ipairs(targets or {}) do
        local key = tostring(t.key or "")
        local own = key:match("^puzzle:(.+)$")
        if own and (own:match("^shape:") or own:match("^bin:")) then
            -- (The shape's box set with its middle on the spot (an outline), or its top left cell's middle (cells): the
            -- drag goes where the point it is taken by lands so.)
            local dx, dy = 0, 0
            if R.target_point then
                local gx, gy = R.target_point(key)
                local bx, by, bw, bh = K.solve_box(own)
                if gx and bx and outline then dx, dy = gx - (bx + bw / 2), gy - (by + bh / 2)
                elseif gx and bx and cell_w then dx, dy = gx - (bx + cell_w / 2), gy - (by + cell_h / 2) end
            end
            for _, s in ipairs(spots) do
                out[#out + 1] = { string.format("drag %s %d %d", key, math.floor(R.area.x + s[1] + dx + 0.5), math.floor(R.area.y + s[2] + dy + 0.5)) }
            end
            if own:match("^shape:") and (tonumber(o.turn) or 4) > 0 then
                if by == "right_click" then out[#out + 1] = { "right " .. key }
                elseif by == "click" then out[#out + 1] = { "click " .. key } end
            end
            -- (Flipped by a click of its own where shapes may be flipped and turns take no click.)
            if own:match("^shape:") and o.flip and (o.flip_by or "auto") ~= "button" and (o.flip_by or "auto") ~= "turntable" and by ~= "click" then
                out[#out + 1] = { ((o.flip_by == "right_click") and "right " or "click ") .. key }
            end
        elseif own and (own:match("^handle:") or own:match("^tab") or own == "turn" or own == "flip" or own == "try") then
            out[#out + 1] = { "click " .. key }
        end
    end
    out[#out + 1] = { "wait 300" }
    return out
end

local function packing_state(p)
    local out = {}
    -- (Every shape, those on a page not shown as well: their values are kept in the puzzle's state.)
    local ids = {}
    for id in pairs(p.state and p.state.parts or {}) do
        if tostring(id):match("^shape:") then ids[#ids + 1] = id end
    end
    for _, id in ipairs(ids) do
        out[#out + 1] = table.concat({ id, tostring(K.get(p, id, "pos")), tostring(K.get(p, id, "angle")), tostring(K.get(p, id, "flipped")),
            tostring(math.floor((tonumber(K.get(p, id, "x")) or 0) / 5)), tostring(math.floor((tonumber(K.get(p, id, "y")) or 0) / 5)) }, "/")
    end
    table.sort(out)
    out[#out + 1] = tostring(K.page and K.page(p, "pages"))
    return table.concat(out, ";")
end

K.preset("packing", described("packing", { schema = schema_of(PACKING), expand = packing_expand, draw_extra = packing_under,
    solve_moves = packing_moves, solve_state = packing_state }))

-- ── edges ───────────────────────────────────────────────────────────────────
-- Pieces set, and turned, so that every touching edge matches: on a grid (four marks a piece), round a ring (two),
-- or on a wheel (one a piece: the inner wheel turned by its buttons until each piece meets the outer piece beside
-- it). `pieces`: { id, edges (marks, "A,b,C,d" or a list), label, color, picture, angle }.
local EDGES = {
    { id = "layout", type = "choice", choices = { "grid", "ring", "wheel" }, default = "grid", group = "Board" },
    { id = "rows", type = "int", default = 2, min = 1, by_level = true, group = "Board" },
    { id = "cols", type = "int", default = 2, min = 1, by_level = true, group = "Board" },
    { id = "cell_size", type = "number", default = 90, min = 8, group = "Board" },
    { id = "x", type = "number", group = "Board", label = "Left" },
    { id = "y", type = "number", group = "Board", label = "Top" },
    { id = "count", type = "int", min = 2, group = "Ring", label = "Places round (else the pieces)" },
    { id = "cx", type = "number", group = "Ring" },
    { id = "cy", type = "number", group = "Ring" },
    { id = "radius", type = "number", default = 150, min = 10, group = "Ring" },
    { id = "outer", type = "list", group = "Ring", label = "The wheel's outer marks (one a place)" },
    { id = "outer_radius", type = "number", default = 220, min = 10, group = "Ring" },
    { id = "pieces", type = "list", by_level = true, group = "Pieces", label = "Pieces (id, edges, label, color, picture, angle)",
        default = { { edges = "-,a,b,-" }, { edges = "-,-,c,a" }, { edges = "b,d,-,-" }, { edges = "c,-,-,d" } } },
    { id = "edge_colors", type = "list", group = "Pieces", label = "A color for each mark" },
    { id = "match", type = "choice", choices = { "same", "pairs" }, default = "same", group = "Play" },
    { id = "pairs", type = "list", group = "Play", label = "Marks that go together" },
    { id = "border", type = "text", group = "Play", label = "The mark on the board's edges" },
    { id = "start", type = "choice", choices = { "tray", "board" }, default = "tray", group = "Start" },
    { id = "shuffle", type = "bool", default = true, group = "Start" },
    { id = "seed", type = "int", min = 1, group = "Start", label = "Shuffle seed (else the game's)" },
    { id = "tray", type = "list", group = "Start", label = "Tray (x, y, w, h)" },
    { id = "move", type = "choice", choices = { "auto", "drag", "click", "swap", "none" }, default = "auto", group = "Play", label = "Pieces move by" },
    { id = "snap", type = "int", default = 60, min = 0, group = "Play", label = "Snaps within (points)" },
    { id = "turn", type = "int", min = 0, group = "Play", label = "Turns (else 4 on a grid, 2 round a ring, 0 on a wheel)" },
    { id = "turn_by", type = "choice", choices = { "right_click", "click", "turntable" }, default = "right_click", group = "Play", label = "Turned by" },
    { id = "turned", type = "bool", default = true, group = "Play", label = "Pieces start turned" },
    { id = "turntable", type = "list", group = "Play", label = "Turntable (x, y, w, h)" },
    { id = "turn_label", type = "text", default = "Turn", group = "Play" },
}

local function edges_text(v)
    if type(v) == "table" then
        local out = {}
        for i, x in ipairs(v) do out[i] = tostring(x) end
        return table.concat(out, ",")
    end
    return tostring(v or "")
end

local function edges_expand(o)
    local A = area()
    local roll = chance(seed_of(o))
    local layout = o.layout or "grid"
    local m = with_rules(o, { structures = {}, parts = {} })
    local turn = o.turn or (layout == "grid" and 4 or layout == "ring" and 2 or 0)
    local cs = num(o.cell_size, 90)
    local list = type(o.pieces) == "table" and o.pieces or {}
    local board, places, bottom
    if layout == "grid" then
        local rows, cols = num(o.rows, 2), num(o.cols, 2)
        local x = num(o.x, math.floor((A.w - cols * cs) / 2))
        local y = num(o.y, 50)
        board = { kind = "grid", id = "cell", prefix = "cell", rows = rows, cols = cols, cell_size = cs, x = x, y = y }
        bottom = y + rows * cs
    else
        local n = num(o.count, #list)
        local cx, cy = num(o.cx, A.w / 2), num(o.cy, layout == "wheel" and 250 or 200)
        local sid = layout == "ring" and "ring" or "inner"
        board = { kind = "track", id = sid, prefix = sid, ring = { cx, cy, num(o.radius, 150) }, count = n, loop = true, place_size = cs }
        bottom = cy + num(o.radius, 150) + cs / 2
        if layout == "wheel" then
            local outer = {}
            for i, mk in ipairs(type(o.outer) == "table" and o.outer or {}) do
                outer[i] = { id = "outer_piece:" .. i, kind = "outer", values = { edges = tostring(mk) }, look_kind = "edge_piece",
                    edge_colors = o.edge_colors, w = cs - 10, h = cs - 10, at = "outer:" .. i }
            end
            m.structures[#m.structures + 1] = { kind = "track", id = "outer", prefix = "outer", ring = { cx, cy, num(o.outer_radius, 220) },
                count = n, loop = true, place_size = cs, accepts = { "outer" }, pieces = outer }
            local by = cy + num(o.outer_radius, 220) + cs / 2 + 10
            m.parts[#m.parts + 1] = { id = "wheel:ccw", x = cx - 110, y = by, w = 100, h = 36, label = "Turn back", color = "steel",
                takes = { { take = "ring_turn", structure = "inner", by = -1 } } }
            m.parts[#m.parts + 1] = { id = "wheel:cw", x = cx + 10, y = by, w = 100, h = 36, label = "Turn on", color = "steel",
                takes = { { take = "ring_turn", structure = "inner", by = 1 } } }
            bottom = by + 36
        end
        board.accepts = { "piece" }
    end
    m.structures[#m.structures + 1] = board
    local pieces, ids = {}, {}
    for i, d in ipairs(list) do
        if type(d) == "string" then d = { edges = d } end
        local spec = { id = "piece:" .. i, kind = "piece", look_kind = d.picture and nil or "edge_piece", edge_colors = o.edge_colors,
            values = { edges = edges_text(d.edges) }, label = d.label, color = d.color, picture = d.picture, w = cs - 10, h = cs - 10 }
        if d.angle then spec.angle = d.angle elseif turn > 0 and o.turned ~= false then spec.angle = (roll(turn) - 1) * (360 / turn) end
        pieces[i], ids[i] = spec, spec.id
    end
    local order = {}
    for i, s in ipairs(pieces) do order[i] = s end
    if o.shuffle ~= false then shuffled(order, roll) end
    places = { board.prefix .. ":*" }
    local start_board = o.start == "board" or layout == "wheel"
    if start_board then
        for i, s in ipairs(order) do s.at = board.prefix .. ":" .. (layout == "grid" and (math.floor((i - 1) / num(o.cols, 2)) + 1 .. ":" .. ((i - 1) % num(o.cols, 2) + 1)) or i) end
        board.pieces = order
    else
        local tx, ty, tw, th = tray_box(o, bottom)
        m.structures[#m.structures + 1] = { kind = "tray", id = "tray", x = tx, y = ty, w = tw, h = th, piece_w = cs - 10, piece_h = cs - 10, pieces = order }
        places[#places + 1] = "tray"
    end
    for _, s in ipairs(turntable_parts(o, m)) do places[#places + 1] = s end
    m.takes = m.takes or {}
    if o.move ~= "none" then move_takes(o, m, places, start_board) end
    turn_takes(o, m, turn, ids)
    m.goals = { { kind = "edges_match", layout = layout, structure = board.id, outer = "outer", match = o.match, pairs = o.pairs, border = o.border } }
    return m
end

-- For the solver (edges' solve_moves): each piece dragged onto each place (at its middle where it takes no click),
-- clicked (a turn, or a pick), and turned back by a right click; a wait.
local function edges_moves(p, targets)
    local out = K.solve_placing(p, targets, { click_pieces = true })
    for _, t in ipairs(targets or {}) do
        if tostring(t.key):match("^puzzle:piece:") then table.insert(out, #out, { "right " .. t.key }) end
    end
    return out
end
K.preset("edges", described("edges", { schema = schema_of(EDGES), expand = edges_expand, solve_moves = edges_moves }))

-- ── paint ───────────────────────────────────────────────────────────────────
-- Grid cells or regions filled from a palette of brushes: a click on a brush chooses it, a click on a cell paints it
-- (a stamp brush paints its pattern), a right click clears it. Solved when `rule` holds: answer (each cell its paint:
-- `answer` text rows of the brushes' marks, or { region = brush }), differ (no two neighbors alike, every cell
-- painted: map coloring) or both.
local PAINT = {
    { id = "rows", type = "int", default = 3, min = 1, by_level = true, group = "Board" },
    { id = "cols", type = "int", default = 3, min = 1, by_level = true, group = "Board" },
    { id = "cell_size", type = "number", default = 64, min = 8, group = "Board" },
    { id = "x", type = "number", group = "Board", label = "Left" },
    { id = "y", type = "number", group = "Board", label = "Top" },
    { id = "regions", type = "list", group = "Board", label = "Regions instead of a grid (id, x, y, w, h, poly, picture, label, neighbors)" },
    { id = "palette", type = "list", default = { "red", "yellow", "blue" }, group = "Palette",
        label = "Brushes (id, color, label, mark, stamp)" },
    { id = "palette_x", type = "number", default = 20, group = "Palette" },
    { id = "palette_y", type = "number", default = 60, group = "Palette" },
    { id = "swatch", type = "number", default = 48, min = 8, group = "Palette", label = "Brush size" },
    { id = "mix", type = "list", group = "Palette", label = "Mixes (a, b, to, color)" },
    { id = "rule", type = "choice", choices = { "answer", "differ", "both" }, default = "answer", group = "Rules", label = "Solved by" },
    { id = "answer", type = "answer", by_level = true, group = "Rules", label = "The answer (text rows of marks, or region = brush)" },
    { id = "start", type = "answer", group = "Start", label = "Painted at the start (as the answer)" },
    { id = "given_fixed", type = "bool", default = true, group = "Start", label = "What is painted at the start stays" },
    { id = "erase", type = "bool", default = true, group = "Play", label = "A right click clears" },
    { id = "remember", type = "bool", default = false, group = "Play", label = "Each cell's paint kept in a variable" },
    { id = "flags", type = "bool", default = false, group = "Play", label = "A flag for each paint used" },
    { id = "tint", type = "choice", choices = { "none", "multiply", "wash" }, default = "none", group = "Play", label = "A painted picture is tinted",
        help = "For cells or regions with a picture: none (a look of their own shows the paint); multiply: the picture darkened by the paint's color; wash: the color laid over it, see-through" },
    { id = "tint_alpha", type = "number", default = 0.6, min = 0, max = 1, group = "Play", label = "Tint strength", help = "0 to 1" },
}

local function brushes_of(o)
    local out = {}
    for i, b in ipairs(type(o.palette) == "table" and o.palette or {}) do
        if type(b) == "string" then b = { id = b } end
        local id = tostring(b.id or b.color or i)
        out[i] = { id = id, color = b.color or id, label = b.label, mark = tostring(b.mark or id:sub(1, 1)), stamp = b.stamp, def = b }
    end
    return out
end

-- The cells and their brush ids that an answer (or a start) gives.
local function painted(o, v, brushes)
    local out = {}
    if v == nil then return out end
    local by_mark, by_id = {}, {}
    for _, b in ipairs(brushes) do by_mark[b.mark] = b.id by_id[b.id] = b.id end
    if type(o.regions) == "table" then
        for k, x in pairs(type(v) == "table" and v or {}) do
            if type(k) == "string" then out["region:" .. k] = by_id[tostring(x)] or tostring(x) end
        end
        return out
    end
    for r, row in ipairs(rows_of(v)) do
        for c = 1, #row do
            local ch = row:sub(c, c)
            if by_mark[ch] then out["cell:" .. r .. ":" .. c] = by_mark[ch] end
        end
    end
    return out
end

local function paint_expand(o)
    local A = area()
    local m = with_rules(o, { structures = {}, parts = {}, layout = {} })
    local brushes = brushes_of(o)
    local color_of = {}
    local sw = num(o.swatch, 48)
    for i, b in ipairs(brushes) do
        color_of[b.id] = b.color
        local part = {}
        for k, v in pairs(b.def) do if k ~= "id" and k ~= "stamp" and k ~= "mark" then part[k] = v end end
        part.id = "brush:" .. b.id
        part.x, part.y, part.w, part.h = num(b.def.x, num(o.palette_x, 20)), num(b.def.y, num(o.palette_y, 60) + (i - 1) * (sw + 8)), sw, sw
        part.color, part.label = b.color, b.label or ""
        part.values = { paint = b.id, color = b.color, stamp = b.stamp and table.concat(rows_of(b.stamp), "/") or nil }
        part.takes = { { take = "paint_brush", start = i == 1 } }
        m.parts[#m.parts + 1] = part
    end
    local targets, pairs_list = "cell:*", "grid4"
    if type(o.regions) == "table" then
        targets, pairs_list = "region:*", {}
        local seen = {}
        for i, rg in ipairs(o.regions) do
            local part = {}
            for k, v in pairs(rg) do if k ~= "id" and k ~= "neighbors" then part[k] = v end end
            local rid = tostring(rg.id or i)
            part.id = "region:" .. rid
            part.color = part.color or "stone"
            part.label = part.label or ""
            m.parts[#m.parts + 1] = part
            for _, nb in ipairs(as_list(rg.neighbors)) do
                local a, b = part.id, "region:" .. tostring(nb)
                local key = a < b and (a .. "|" .. b) or (b .. "|" .. a)
                if not seen[key] then
                    seen[key] = true
                    pairs_list[#pairs_list + 1] = { a, b }
                end
            end
        end
    else
        local rows, cols, cs = num(o.rows, 3), num(o.cols, 3), num(o.cell_size, 64)
        m.structures[#m.structures + 1] = { kind = "grid", id = "cell", prefix = "cell", rows = rows, cols = cols, cell_size = cs,
            x = num(o.x, math.floor((A.w - cols * cs) / 2)), y = num(o.y, 60) }
    end
    local given, fixed = painted(o, o.start, brushes), {}
    for id, b in pairs(given) do
        m.layout[id] = { values = { paint = b, color = color_of[b] } }
        fixed[#fixed + 1] = id
    end
    table.sort(fixed)
    m.takes[#m.takes + 1] = { take = "paint_cell", parts = targets, erase = o.erase, mix = o.mix, remember = o.remember, flags = o.flags, tint = o.tint, tint_alpha = o.tint_alpha,
        fixed = (o.given_fixed ~= false and #fixed > 0) and fixed or nil }
    m.goals = {}
    local rule = o.rule or "answer"
    if rule == "answer" or rule == "both" then
        local want = painted(o, o.answer, brushes)
        m.goals[#m.goals + 1] = { kind = "values", parts = want, name = "paint" }
    end
    if rule == "differ" or rule == "both" then
        m.goals[#m.goals + 1] = { kind = "adjacent", rule = "differ", name = "paint", filled = true, pairs = pairs_list, prefix = "cell" }
    end
    return m
end

K.preset("paint", described("paint", { schema = schema_of(PAINT), expand = paint_expand }))

-- ── layer_order ─────────────────────────────────────────────────────────────
-- Panes (pictures or colored sheets laid over each other) brought to the front with a click and sent back with a
-- right click until they lie in the order `answer` gives (their ids, the bottom first; only those named are judged).
-- The panes start in `start`'s order (their ids, the bottom first), else as listed, shuffled unless `shuffle` is
-- false.
local LAYER_ORDER = {
    { id = "panes", type = "list", group = "Panes", label = "Panes (id, x, y, w, h, picture, color, label; any part field)",
        default = {
            { id = "sky", x = 250, y = 100, w = 300, h = 220, color = "blue", label = "Sky" },
            { id = "hill", x = 280, y = 180, w = 240, h = 160, color = "green", label = "Hill" },
            { id = "house", x = 340, y = 220, w = 120, h = 140, color = "red", label = "House" },
        } },
    { id = "answer", type = "list", default = { "sky", "hill", "house" }, by_level = true, group = "Rules", label = "The order (ids, the bottom first)" },
    { id = "start", type = "list", group = "Start", label = "The order at the start (ids, the bottom first)" },
    { id = "shuffle", type = "bool", default = true, group = "Start" },
    { id = "seed", type = "int", min = 1, group = "Start", label = "Shuffle seed (else the game's)" },
    { id = "left", type = "choice", choices = { "front", "back", "up", "down", "none" }, default = "front", group = "Play", label = "A click" },
    { id = "right", type = "choice", choices = { "front", "back", "up", "down", "none" }, default = "back", group = "Play", label = "A right click" },
}

local function layer_order_expand(o)
    local roll = chance(seed_of(o))
    local panes = {}
    for i, d in ipairs(type(o.panes) == "table" and o.panes or {}) do
        local t = {}
        if type(d) == "string" then t.id = d else for k, v in pairs(d) do t[k] = v end end
        t.id = tostring(t.id or i)
        panes[i] = t
    end
    local order = {}
    if type(o.start) == "table" and #o.start > 0 then
        for _, id in ipairs(o.start) do order[#order + 1] = tostring(id) end
    else
        for i, t in ipairs(panes) do order[i] = t.id end
        if o.shuffle ~= false and #order > 1 then
            shuffled(order, roll)
            local same = true
            for i, id in ipairs(order) do if panes[i].id ~= id then same = false end end
            if same then table.insert(order, 1, table.remove(order)) end
        end
    end
    local at = {}
    for i, id in ipairs(order) do at[id] = i end
    local n = #order
    for _, t in ipairs(panes) do
        if not at[t.id] then
            n = n + 1
            at[t.id] = n
        end
        t.order = at[t.id]
    end
    local want = {}
    for _, id in ipairs(type(o.answer) == "table" and o.answer or {}) do want[#want + 1] = "pane:" .. tostring(id) end
    local m = with_rules(o, {})
    m.structures = { { kind = "panes", id = "panes", prefix = "pane", panes = panes, left = o.left, right = o.right } }
    m.goals = { { kind = "values_rising", parts = want, name = "order" } }
    return m
end

-- The answer, for the solver: each pane of the order wanted brought to the front in turn, bottom first, by a click
-- (or a right click, whichever brings a pane to the front) at a point of it no pane above it covers; then Try where
-- there is one. Nil when no click brings a pane to the front, or a pane has no such point.
local function layer_answer(p)
    local goal
    for _, g in ipairs(type(p.make.goals) == "table" and p.make.goals or {}) do
        if type(g) == "table" and g.kind == "values_rising" then goal = g end
    end
    local o = p.def or {}
    local word = (o.left or "front") == "front" and "click" or ((o.right or "back") == "front" and "right") or nil
    if not (goal and word) then return nil end
    local order = {}
    for _, id in ipairs(K.select(p, "pane:*") or {}) do order[#order + 1] = id end
    table.sort(order, function(a, b) return (tonumber(K.get(p, a, "order")) or 0) < (tonumber(K.get(p, b, "order")) or 0) end)
    local out = {}
    for _, id in ipairs(goal.parts or {}) do
        -- (The pane goes to the top; a point of it outside every pane above it now.)
        local above = {}
        local seen = false
        for _, x in ipairs(order) do
            if seen then above[#above + 1] = x end
            if x == id then seen = true end
        end
        local x, y, w, h = K.solve_box(id)
        if not x then return nil end
        local px, py
        for gy = 1, 9 do
            for gx = 1, 9 do
                local cx, cy = x + w * gx / 10, y + h * gy / 10
                local covered = false
                for _, a in ipairs(above) do
                    local ax, ay, aw, ah = K.solve_box(a)
                    if ax and cx >= ax and cx <= ax + aw and cy >= ay and cy <= ay + ah then covered = true end
                end
                if not covered and not px then px, py = cx, cy end
            end
        end
        if not px then return nil end
        out[#out + 1] = string.format("%s %d %d", word, math.floor(px), math.floor(py))
        for i, x2 in ipairs(order) do if x2 == id then table.remove(order, i) break end end
        order[#order + 1] = id
    end
    return K.solve_try(out)
end

K.preset("layer_order", described("layer_order", {
    solve = function(p) return layer_answer(p) end, schema = schema_of(LAYER_ORDER), expand = layer_order_expand }))
end
