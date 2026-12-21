-- Part of the Krolmeister Project (2019-2026).
-- ── presets: matching and finding ────────────────────────────────────────────
-- memory (cards turned in pairs or sets), tile_match (a board cleared by a rule set: swap, shift, turn, drop, same,
-- slide), spot_diff (two pictures and their differences), hidden_objects (a list of things found in a picture that
-- may pan) and search (zones, a nearness detector, a lens, digging spots, a comparison file).
--
-- Every preset expands into the base: its places are parts (cards, cells, zones, objects) with values, its clicks are
-- takes, its ends are goals and a `lose` rule, its clock a runner. What the preset's own play needs is kept in the
-- definition's `matching` key as data, so a detached puzzle plays the same.
do
local K = R.kit

-- ── shared pieces ───────────────────────────────────────────────────────────
local function copy(v)
    if type(v) ~= "table" then return v end
    local out = {}
    for k, x in pairs(v) do out[k] = copy(x) end
    return out
end

-- A text with {name} filled from t.
local function fmt(s, t)
    return (tostring(s or ""):gsub("{(%w+)}", function(k) return t[k] ~= nil and tostring(t[k]) or "" end))
end

local function ST(p)
    local s = p.kit.matching
    if not s then
        s = {}
        p.kit.matching = s
    end
    return s
end

local function SET(p) return type(p.def.matching) == "table" and p.def.matching or {} end

-- A list of faces or kinds: each a text (its id and label) or a table with an `id`.
local function entries(list)
    local out = {}
    for i, f in ipairs(type(list) == "table" and list or {}) do
        local t = type(f) == "table" and copy(f) or { id = tostring(f) }
        t.id = tostring(t.id or t.label or i)
        out[#out + 1] = t
    end
    return out
end

-- The look an entry is drawn with: its picture or frame, its color (an id that names a color is its color), its label.
local function look_of(t)
    local label = t.label
    if label == nil and not (R.palette and R.palette[t.id]) and not t.picture then label = t.id end
    return { color = t.color or ((R.palette and R.palette[t.id]) and t.id or nil), label = label, picture = t.picture,
        frame = t.frame }
end

local function readout(id, x, y, w, h)
    return { id = id, x = x, y = y, w = w or 200, h = h or 24, look_kind = "match_readout" }
end

-- A readout: its words (its `label` value) on its color, if any; a found entry of a list struck through.
K.register("look", "match_readout", {
    draw = function(p, part, look, on, x, y, w, h)
        if look.color then neo.draw.fill(x, y, w, h, look.color) end
        local s = look.label
        if s ~= nil and s ~= false and s ~= "" then
            neo.draw.text(tostring(s), x + 4, y, w - 8, h, look.size or R.theme.text_body,
                look.text_color or (on.correct and R.theme.muted or R.theme.scene_text), -1, true)
        end
        if on.correct then neo.draw.line(x + 2, y + h / 2, x + w - 2, y + h / 2, look.mark_color or R.theme.danger, R.theme.line_thick) end
    end,
})

-- A found mark: a ring round the part once it is found (its `correct` state); nothing before.
K.register("look", "match_mark", {
    draw = function(p, part, look, on, x, y, w, h)
        if part.show_area and not (on.correct or on.lit) then neo.draw.fill(x, y, w, h, { 255, 0, 0, 60 }) end
        if not (on.correct or on.lit) then return end
        local sx, sy = R.scene_point(x + w / 2, y + h / 2)
        R.ellipse(sx, sy, w / 2, h / 2, false, R.theme.line_thick + 1, look.color or R.theme.success)
    end,
})

-- A meter: its `near` value (0 to 100) as a bar.
K.register("look", "match_meter", {
    draw = function(p, part, look, on, x, y, w, h)
        local v = tonumber(K.get(p, part.id, part.meter_of or "near")) or 0
        neo.draw.fill(x, y, w, h, R.theme.raised)
        neo.draw.fill(x, y, math.floor(w * math.max(0, math.min(100, v)) / 100), h, look.color or R.theme.success)
        if look.label and look.label ~= "" then
            neo.draw.text(tostring(look.label), x + 4, y, w - 8, h, look.size or R.theme.text_small, look.text_color or R.theme.text, -1, true)
        end
    end,
})

-- A lens: the second picture shown through it, at the place of the first picture it lies over.
K.register("look", "match_lens", {
    draw = function(p, part, look, on, x, y, w, h)
        local s = ST(p)
        local src = s.lens_src
        local drawn = false
        if part.lens_picture and src then
            local sx, sy = R.scene_point(x, y)
            drawn = R.picture(part.lens_picture, sx, sy, w, h, { src = src })
        end
        if not drawn then neo.draw.fill(x, y, w, h, look.color or { 200, 220, 255, 60 }) end
        local cx, cy = R.scene_point(x + w / 2, y + h / 2)
        R.ellipse(cx, cy, w / 2, h / 2, false, 3, look.frame_color or "brass")
    end,
})

-- ── goal kinds ──────────────────────────────────────────────────────────────
-- match_reaches: a part's value is at least `at_least` (and at most `at_most`).
K.register("goal", "match_reaches", {
    schema = {
        { id = "part", type = "part", group = "goal", label = "Part", help = "The part whose value is read." },
        { id = "name", type = "text", default = "value", group = "goal", label = "Value name", help = "The value read (default value)." },
        { id = "at_least", type = "number", group = "goal", label = "At least", help = "The value must be at least this." },
        { id = "at_most", type = "number", group = "goal", label = "At most", help = "The value must be at most this." },
    },
    check = function(p, spec)
        local v = tonumber(K.get(p, spec.part, spec.name or "value")) or 0
        local ok = (spec.at_least == nil or v >= spec.at_least) and (spec.at_most == nil or v <= spec.at_most)
        local share = ok and 1 or ((spec.at_least or 0) > 0 and math.max(0, math.min(1, v / spec.at_least)) or 0)
        return ok, share
    end,
    count = function(p, spec)
        return tonumber(K.get(p, spec.part, spec.name or "value")) or 0, spec.at_least or 0
    end,
})

-- match_board: what a board of cells holds: `cleared` (no tile but the kinds of `ignore`), `has` (some cell holds
-- that kind), `none_of` (no cell holds any of those kinds). Cells `PREFIX:*` (default cell), kinds in value `name`.
K.register("goal", "match_board", {
    schema = {
        { id = "prefix", type = "text", default = "cell", group = "goal", label = "Cells", help = "The id prefix of the board's cells (cell gives cell:*)." },
        { id = "name", type = "text", default = "kind", group = "goal", label = "Value name", help = "The cell value that holds its tile's kind." },
        { id = "cleared", type = "bool", group = "goal", label = "Board cleared", help = "No tile may be left on the board but the kinds of ignore." },
        { id = "ignore", type = "list", group = "goal", label = "Kinds that may stay", help = "Kinds that may stay on a cleared board (walls)." },
        { id = "has", type = "text", group = "goal", label = "A cell holds", help = "Some cell must hold this kind." },
        { id = "none_of", type = "list", group = "goal", label = "No cell holds", help = "No cell may hold any of these kinds." },
    },
    check = function(p, spec)
        local ignore, none = {}, {}
        for _, k in ipairs(type(spec.ignore) == "table" and spec.ignore or {}) do ignore[k] = true end
        for _, k in ipairs(type(spec.none_of) == "table" and spec.none_of or {}) do none[k] = true end
        local filled, total, has = 0, 0, false
        for _, id in ipairs(K.select(p, (spec.prefix or "cell") .. ":*")) do
            local k = K.get(p, id, spec.name or "kind")
            if k ~= nil and k ~= false and k ~= "" then
                if spec.has ~= nil and tostring(k) == tostring(spec.has) then has = true end
                if none[k] then return false, 0 end
                if not ignore[k] then filled = filled + 1 end
            end
            total = total + 1
        end
        if spec.has ~= nil and not has then return false, 0 end
        if spec.cleared then return filled == 0, total > 0 and (1 - filled / total) or 1 end
        return true, 1
    end,
})

-- ── the preset's own dressing ───────────────────────────────────────────────
-- Parts placed in a picture's points (`in_view` = the view part's id) are drawn where that view shows them: moved
-- with the view (its layout and its panning), hidden while outside it. A part with `at_pointer` follows the pointer
-- inside its view; one with `by_values` is placed by its own values `x` and `y` (moved in play). Then the preset's own
-- `match_dress`.
local function view_of(p, out, id, cache)
    if cache[id] ~= nil then return cache[id] end
    local v = false
    for _, raw in ipairs(out) do
        if raw.id == id then
            local r = R.resolve_part(p, raw)
            v = { x = r.x, y = r.y, w = r.w, h = r.h, px = K.get(p, id, "x") or 0, py = K.get(p, id, "y") or 0,
                zoom = K.get(p, id, "zoom") or 1 }
            break
        end
    end
    cache[id] = v
    return v
end

K.base_hook("matching", {
    dress = function(p, m, out)
        local b = p.kit and p.kit.behavior
        if not (b and b.matching) then return end
        local cache = {}
        for _, raw in ipairs(out) do
            local v = raw.in_view and view_of(p, out, raw.in_view, cache)
            if v then
                local r = R.resolve_part(p, raw)
                local rx, ry = r.x, r.y
                if raw.by_values then
                    rx = tonumber(K.get(p, raw.id, "x")) or rx
                    ry = tonumber(K.get(p, raw.id, "y")) or ry
                end
                local sx, sy = v.x + (rx - v.px) * v.zoom, v.y + (ry - v.py) * v.zoom
                local cx, cy = sx + r.w / 2, sy + r.h / 2
                if cx < v.x or cy < v.y or cx > v.x + v.w or cy > v.y + v.h then
                    raw.hidden = true
                else
                    K.place_drawn(p, raw, sx, sy)
                end
            end
            local f = raw.at_pointer and view_of(p, out, raw.at_pointer, cache)
            if f then
                local r = R.resolve_part(p, raw)
                local px, py = p.pointer.x, p.pointer.y
                if px < f.x or py < f.y or px > f.x + f.w or py > f.y + f.h then
                    raw.hidden = true
                    ST(p).lens_src = nil
                else
                    local x = math.max(f.x, math.min(f.x + f.w - r.w, px - r.w / 2))
                    local y = math.max(f.y, math.min(f.y + f.h - r.h, py - r.h / 2))
                    K.place_drawn(p, raw, x, y)
                    ST(p).lens_src = { f.px + (x - f.x) / f.zoom, f.py + (y - f.y) / f.zoom, r.w / f.zoom, r.h / f.zoom }
                end
            end
        end
        if b.match_dress then b.match_dress(p, out) end
    end,
})

-- ── shared options ──────────────────────────────────────────────────────────
local function with_common(schema, opts)
    opts = opts or {}
    local out = {}
    for _, o in ipairs(schema) do out[#out + 1] = o end
    local add = {
        { id = "misses", type = "int", default = 0, min = 0, by_level = true, group = "lose", label = "Lost after so many misses (0: never)", help = "So many misses lose the puzzle (0: never)." },
        { id = "time_ms", type = "int", default = 0, min = 0, by_level = true, group = "lose", label = "Time to finish (ms; 0: none)", help = "The time to finish it (0: no limit)." },
        { id = "show_clock", type = "bool", default = true, group = "lose", label = "The time shown as a bar", help = "The time left is shown as a bar." },
        { id = "lose_outcome", type = "answer", group = "lose", label = "On losing (an outcome; none: begun again)", help = "What happens as it is lost (an outcome; none: it begins again)." },
        { id = "show_score", type = "bool", default = opts.score == true, group = "score", label = "The score shown", help = "The score is shown." },
        { id = "score_text", type = "text", default = "Score: {score}", group = "score", label = "The score's words", help = "The words the score is shown with." },
        { id = "show_count", type = "bool", default = opts.count ~= false, group = "score", label = "How many found shown", help = "How many have been found is shown." },
        { id = "count_text", type = "text", default = "{found} / {total}", group = "score", label = "The count's words", help = "The words the count is shown with." },
    }
    for _, o in ipairs(add) do out[#out + 1] = o end
    return out
end

-- The rules every preset of the file shares: losing by misses (errors), time and `when`; the clock shown; the
-- readouts `score` and `tally` (top right).
local function common_make(o, m, when)
    local a = R.area
    local lose = {}
    if (o.misses or 0) > 0 then lose.errors = o.misses end
    if (o.time_ms or 0) > 0 then lose.time_ms = o.time_ms end
    if when then lose.when = when end
    if next(lose) then
        lose.outcome = o.lose_outcome
        m.lose = lose
    end
    if (o.time_ms or 0) > 0 and o.show_clock ~= false then
        m.runners = { { kind = "clock", id = "time", ms = o.time_ms, on_end = "none", display = "bar" } }
    end
    m.parts = m.parts or {}
    if o.show_score then m.parts[#m.parts + 1] = readout("score", a.w - 230, 56, 210, 24) end
    if o.show_count then m.parts[#m.parts + 1] = readout("tally", a.w - 230, o.show_score and 84 or 56, 210, 24) end
end

local function set_score(p, n)
    local c = SET(p)
    K.set(p, "score", "value", n)
    K.set(p, "score", "label", fmt(c.score_text, { score = n }))
end

local function add_score(p, n)
    if n == 0 then return end
    set_score(p, (tonumber(K.get(p, "score", "value")) or 0) + n)
end

local function set_tally(p, found, total)
    local c = SET(p)
    K.set(p, "tally", "found", found)
    K.set(p, "tally", "total", total)
    K.set(p, "tally", "label", fmt(c.count_text, { found = found, total = total }))
end

local function init_readouts(p, total)
    local c = SET(p)
    K.init(p, "score", { value = 0, label = fmt(c.score_text, { score = 0 }) })
    K.init(p, "tally", { found = 0, total = total, label = fmt(c.count_text, { found = 0, total = total }) })
end

local function miss(p)
    local c = SET(p)
    K.error(p)
    if (c.miss_points or 0) ~= 0 then add_score(p, -c.miss_points) end
    if c.miss_sound then neo.sound(c.miss_sound) end
end

-- ── memory ──────────────────────────────────────────────────────────────────
-- Cards `card:N` laid face down; a click turns one up; `copies` up with the same face are a found set, else they show
-- for `reveal_ms` and turn back (a miss). Values: `face`, `shown` (the face, or "back"), `found`. Looks by `shown`.
local function memory_up(p, id)
    local c, s = SET(p), ST(p)
    if (s.preview_until or 0) > p.clock then return end
    if s.busy then
        for _, cid in ipairs(s.up) do K.set(p, cid, "shown", "back") end
        s.up, s.busy = {}, nil
    end
    if K.get(p, id, "found") or K.get(p, id, "shown") ~= "back" then return end
    local face = K.get(p, id, "face")
    K.set(p, id, "shown", face)
    s.up[#s.up + 1] = id
    if K.get(p, s.up[1], "face") ~= face then
        s.busy = p.clock + (c.reveal_ms or 900)
        miss(p)
        return
    end
    if #s.up >= c.copies then
        for _, cid in ipairs(s.up) do K.set(p, cid, "found", true) end
        s.up = {}
        s.sets = (s.sets or 0) + 1
        add_score(p, c.points or 0)
        set_tally(p, s.sets, c.total)
    end
end

local function memory_deal(p, first)
    local c, s = SET(p), ST(p)
    s.up, s.busy, s.sets = {}, nil, 0
    if first then
        local deal = {}
        if type(c.deal) == "table" and #c.deal > 0 then
            for i, f in ipairs(c.deal) do
                local n = tonumber(f)
                deal[i] = (n and c.faces[n]) and c.faces[n] or tostring(f)
            end
        else
            for _, f in ipairs(c.faces) do
                for _ = 1, c.copies do deal[#deal + 1] = f end
            end
            if c.shuffle ~= false then K.shuffle(deal) end
        end
        for i = 1, c.cards do K.init(p, "card:" .. i, { face = deal[i] or "?", shown = "back", found = false }) end
        init_readouts(p, c.total)
    end
    if (c.preview_ms or 0) > 0 then
        s.preview_until = p.clock + c.preview_ms
        for i = 1, c.cards do K.set(p, "card:" .. i, "shown", K.get(p, "card:" .. i, "face")) end
    end
end

K.preset("memory", {
    matching = true,
    about = "Cards laid face down and turned two (or more) at a time; the same faces turned up together are a found set.",
    player = "Clicks cards to turn them up, remembering where each face was, until every set is found.",
    examples = { "memory pairs", "picture triples on a phone", "a timed matching game with a high-score table" },
    start = { title = "Pairs", faces = { "A", "B", "C" }, columns = 3 },
    schema = with_common({
        { id = "faces", type = "list", default = { "A", "B", "C", "D", "E", "F" }, by_level = true, group = "board", label = "Faces (texts, or { id, label, picture, color })", help = "The faces of the cards: texts, or { id, label, picture, color }." },
        { id = "copies", type = "int", default = 2, min = 2, max = 4, group = "board", label = "Cards a set", help = "How many cards of each face make a set (2: pairs)." },
        { id = "deal", type = "list", group = "board", label = "The cards' faces in order (none: shuffled)", help = "The cards' faces in order, a card a face (none: shuffled)." },
        { id = "shuffle", type = "bool", default = true, group = "board", label = "Shuffled", help = "The cards are dealt in an order by chance (by the game's seed)." },
        { id = "columns", type = "int", default = 4, min = 1, group = "layout", label = "Columns", help = "How many cards a row." },
        { id = "x", type = "int", group = "layout", label = "Left (none: centered)", help = "The cards' left edge (none: centered)." },
        { id = "y", type = "int", group = "layout", label = "Top (none: centered)", help = "The cards' top (none: centered)." },
        { id = "card_w", type = "int", default = 80, min = 8, group = "layout", label = "Card width", help = "A card's width." },
        { id = "card_h", type = "int", default = 100, min = 8, group = "layout", label = "Card height", help = "A card's height." },
        { id = "gap", type = "int", default = 12, min = 0, group = "layout", label = "Gap", help = "The space between cards." },
        { id = "back_color", type = "text", default = "slate", group = "looks", label = "Back color", help = "The color of a card's back." },
        { id = "back_picture", type = "picture", group = "looks", label = "Back picture", help = "A picture for a card's back." },
        { id = "back_label", type = "text", default = "?", group = "looks", label = "Back label", help = "Words on a card's back." },
        { id = "found", type = "choice", choices = { "stay", "remove" }, default = "stay", group = "play", label = "A found set", help = "stay: a found set stays face up; remove: it is taken away." },
        { id = "reveal_ms", type = "int", default = 900, min = 0, by_level = true, group = "play", label = "A miss shows (ms)", help = "How long the cards of a miss stay face up." },
        { id = "preview_ms", type = "int", default = 0, min = 0, by_level = true, group = "play", label = "All shown at first (ms)", help = "Every card is shown face up for so long at first (0: not at all)." },
        { id = "points", type = "int", default = 10, group = "score", label = "Points a set", help = "Points for each set found." },
        { id = "miss_points", type = "int", default = 0, group = "score", label = "Points lost a miss", help = "Points lost for each miss." },
        { id = "miss_sound", type = "sound", group = "play", label = "A miss's sound", help = "A sound played on a miss." },
    }),
    expand = function(o)
        local faces = entries(o.faces)
        local ids = {}
        for i, f in ipairs(faces) do ids[i] = f.id end
        local n = (type(o.deal) == "table" and #o.deal > 0) and #o.deal or #faces * o.copies
        local cols = math.max(1, o.columns)
        local rows = math.ceil(n / cols)
        local w, h, gap = o.card_w, o.card_h, o.gap
        local a = R.area
        local x0 = o.x or math.floor((a.w - (cols * (w + gap) - gap)) / 2)
        local y0 = o.y or math.max(90, math.floor((a.h - (rows * (h + gap) - gap)) / 2))
        local by_shown = { back = { color = o.back_color, picture = o.back_picture, label = o.back_label } }
        for _, f in ipairs(faces) do by_shown[f.id] = look_of(f) end
        local m = { parts = {} }
        for i = 1, n do
            local r, c = math.floor((i - 1) / cols), (i - 1) % cols
            m.parts[i] = { id = "card:" .. i, x = x0 + c * (w + gap), y = y0 + r * (h + gap), w = w, h = h,
                color = o.back_color, looks = { by_shown = copy(by_shown) } }
        end
        local total = math.floor(n / o.copies)
        m.takes = { { take = "press", parts = "card:*" } }
        m.goals = { { kind = "match_reaches", part = "tally", name = "found", at_least = total } }
        m.reset = { "values", "counters", "hand" }
        common_make(o, m)
        m.matching = { faces = ids, copies = o.copies, deal = copy(o.deal), shuffle = o.shuffle, cards = n, total = total,
            found = o.found, reveal_ms = o.reveal_ms, preview_ms = o.preview_ms, points = o.points,
            miss_points = o.miss_points, miss_sound = o.miss_sound, score_text = o.score_text, count_text = o.count_text }
        return m
    end,
    enter = function(p)
        memory_deal(p, true)
        K.on(p, "press", function(pp, _, id)
            if type(id) == "string" and id:match("^card:") then memory_up(pp, id) end
        end)
    end,
    tick = function(p)
        local s, c = ST(p), SET(p)
        if s.busy and p.clock >= s.busy then
            for _, cid in ipairs(s.up) do K.set(p, cid, "shown", "back") end
            s.up, s.busy = {}, nil
        end
        if s.preview_until and p.clock >= s.preview_until then
            s.preview_until = nil
            for i = 1, c.cards do
                if not K.get(p, "card:" .. i, "found") then K.set(p, "card:" .. i, "shown", "back") end
            end
        end
    end,
    reset = function(p) memory_deal(p, false) end,
    match_dress = function(p, out)
        local remove = SET(p).found == "remove"
        for _, raw in ipairs(out) do
            if type(raw.id) == "string" and raw.id:match("^card:") and K.get(p, raw.id, "found") then
                if remove then raw.hidden = true else raw.correct = true end
            end
        end
    end,
})

-- ── tile_match ──────────────────────────────────────────────────────────────
-- A board of cells (`cell:R:C`, a B2 grid with the id `board`) whose value `kind` is the tile there (false: empty).
-- The work is done on a copy of the board (kinds and hits by cell) and written back once.
local function prop(c, k) return (k and c.props[k]) or {} end
local function mkind(c, k) return prop(c, k).as or k end
local function movable(c, k) return k ~= nil and not prop(c, k).fixed end

local function read_board(p, s)
    local b = { kind = {}, hits = {} }
    for _, id in ipairs(s.cells) do
        local k = K.get(p, id, "kind")
        if k ~= false and k ~= "" and k ~= nil then b.kind[id] = k end
        b.hits[id] = K.get(p, id, "hits")
    end
    return b
end

local function write_board(p, s, b)
    for _, id in ipairs(s.cells) do
        local k = b.kind[id]
        if k == nil then k = false end
        K.set(p, id, "kind", k)
        K.set(p, id, "hits", b.hits[id])
    end
end

local function put_tile(c, b, id, k)
    b.kind[id] = k
    b.hits[id] = k and prop(c, k).hits or nil
end

-- Lines of at least `min` along rows and columns (square boards).
local function find_lines(c, s, b)
    local set = {}
    local function run(list)
        local i = 1
        while i <= #list do
            local k = list[i] and b.kind[list[i]]
            local mk = movable(c, k) and mkind(c, k) or nil
            local j = i
            if mk then
                while j + 1 <= #list do
                    local k2 = list[j + 1] and b.kind[list[j + 1]]
                    if not (movable(c, k2) and mkind(c, k2) == mk) then break end
                    j = j + 1
                end
                if j - i + 1 >= c.min then for t = i, j do set[list[t]] = true end end
            end
            i = j + 1
        end
    end
    for r = 1, s.rows do
        local list = {}
        for col = 1, s.cols do list[col] = s.grid[r] and s.grid[r][col] or false end
        run(list)
    end
    for col = 1, s.cols do
        local list = {}
        for r = 1, s.rows do list[r] = s.grid[r] and s.grid[r][col] or false end
        run(list)
    end
    return set
end

-- The connected tiles of the same kind as a cell's (by the board's own neighbors).
local function group_of(p, c, b, id)
    local mk = movable(c, b.kind[id]) and mkind(c, b.kind[id])
    if not mk then return {} end
    local seen, list, i = { [id] = true }, { id }, 1
    while i <= #list do
        for _, n in ipairs(K.neighbors(p, list[i])) do
            if not seen[n] and movable(c, b.kind[n]) and mkind(c, b.kind[n]) == mk then
                seen[n] = true
                list[#list + 1] = n
            end
        end
        i = i + 1
    end
    return list
end

local function find_groups(p, c, s, b)
    local set, seen = {}, {}
    for _, id in ipairs(s.cells) do
        if not seen[id] and b.kind[id] then
            local g = group_of(p, c, b, id)
            for _, x in ipairs(g) do seen[x] = true end
            if #g >= c.min then for _, x in ipairs(g) do set[x] = true end end
        end
    end
    return set
end

local function find(p, c, s, b)
    if c.match == "groups" then return find_groups(p, c, s, b) end
    return find_lines(c, s, b)
end

local function place_of(p, id) return K.place(p, id) or {} end

-- The cells a blast reaches: "4", "8" (neighbors), "row", "col", "cross", "kind" (every tile matched as it), "all".
local function blast_cells(p, c, s, b, id, how)
    local out = {}
    local pl = place_of(p, id)
    if how == "4" or how == "8" or how == true then
        for _, n in ipairs(K.neighbors(p, id, how == "8" and "8" or "4")) do out[#out + 1] = n end
    elseif how == "row" or how == "col" or how == "cross" then
        for _, x in ipairs(s.cells) do
            local q = place_of(p, x)
            if ((how == "row" or how == "cross") and q.row == pl.row) or ((how == "col" or how == "cross") and q.col == pl.col) then
                out[#out + 1] = x
            end
        end
    elseif how == "kind" then
        local mk = mkind(c, b.kind[id])
        for _, x in ipairs(s.cells) do if b.kind[x] and mkind(c, b.kind[x]) == mk then out[#out + 1] = x end end
    elseif how == "all" then
        for _, x in ipairs(s.cells) do out[#out + 1] = x end
    end
    return out
end

-- Clears a set of cells: blasts reach further (a bomb set off by another goes off too, unless chain = false), a
-- fixed tile stays, a tile with hits loses one. Returns how many tiles went; adds to the collected counts.
local function clear(p, c, s, b, set, step)
    local queue = {}
    for id in pairs(set) do queue[#queue + 1] = id end
    K.sort_ids(queue)
    local first = {}
    for _, id in ipairs(queue) do first[id] = true end
    local i = 1
    while i <= #queue do
        local id = queue[i]
        local pr = prop(c, b.kind[id])
        if pr.blast and (first[id] or pr.chain ~= false) then
            for _, t in ipairs(blast_cells(p, c, s, b, id, pr.blast)) do
                if not set[t] then
                    set[t] = true
                    queue[#queue + 1] = t
                end
            end
        end
        i = i + 1
    end
    local gone, points = 0, 0
    for _, id in ipairs(queue) do
        local k = b.kind[id]
        local pr = prop(c, k)
        if k and not pr.fixed then
            local h = b.hits[id] or 1
            if h > 1 then
                b.hits[id] = h - 1
            else
                b.kind[id], b.hits[id] = nil, nil
                gone = gone + 1
                points = points + (pr.points or c.points)
                s.collected[k] = (s.collected[k] or 0) + 1
            end
        end
    end
    local mult = 1 + (c.cascade_bonus or 0) * ((step or 1) - 1)
    add_score(p, math.floor(points * mult + 0.5))
    return gone
end

-- Tiles fall down their columns (a fixed tile holds those above it); with `across`, empty columns close up leftward.
local function fall(c, s, b)
    if c.gravity == "none" then return end
    for col = 1, s.cols do
        local seg = {}
        local function flush()
            local ks = {}
            for i = #seg, 1, -1 do
                local id = seg[i]
                if b.kind[id] then ks[#ks + 1] = { b.kind[id], b.hits[id] } end
            end
            for n = 1, #seg do
                local id = seg[#seg - n + 1]
                local t = ks[n]
                b.kind[id], b.hits[id] = t and t[1] or nil, t and t[2] or nil
            end
            seg = {}
        end
        for _, id in ipairs(s.colcells[col] or {}) do
            if b.kind[id] and prop(c, b.kind[id]).fixed then flush() else seg[#seg + 1] = id end
        end
        flush()
    end
    if not c.across then return end
    local keep = {}
    for col = 1, s.cols do
        local any = false
        for _, id in ipairs(s.colcells[col] or {}) do if b.kind[id] then any = true end end
        if any then keep[#keep + 1] = col end
    end
    if #keep == s.cols then return end
    local snap = { kind = {}, hits = {} }
    for id, k in pairs(b.kind) do snap.kind[id] = k end
    for id, h in pairs(b.hits) do snap.hits[id] = h end
    for r = 1, s.rows do
        for col = 1, s.cols do
            local to = s.grid[r] and s.grid[r][col]
            local from_col = keep[col]
            local from = from_col and s.grid[r] and s.grid[r][from_col]
            if to then b.kind[to], b.hits[to] = from and snap.kind[from] or nil, from and snap.hits[from] or nil end
        end
    end
end

-- The next tile a refill gives: from `refill_list` in turn, or drawn by chance from the pool.
local function next_tile(c, s)
    if c.refill == "list" and #c.refill_list > 0 then
        s.refill_i = (s.refill_i or 0) + 1
        return c.refill_list[(s.refill_i - 1) % #c.refill_list + 1]
    end
    if #(s.pool or c.pool) == 0 then return nil end
    return (s.pool or c.pool)[K.random(#(s.pool or c.pool))]
end

local function refill(p, c, s, b)
    if c.refill == "none" then return end
    if c.refill == "no_match" and K.refill_value then
        write_board(p, s, b)
        for col = 1, s.cols do
            for _, id in ipairs(s.colcells[col] or {}) do
                if not b.kind[id] then
                    local k = K.refill_value(p, { values = (s.pool or c.pool), weights = c.weights, match = c.min, name = "kind" }, id)
                    put_tile(c, b, id, k)
                    K.set(p, id, "kind", k)
                end
            end
        end
        return
    end
    for col = 1, s.cols do
        for _, id in ipairs(s.colcells[col] or {}) do
            if not b.kind[id] then put_tile(c, b, id, next_tile(c, s)) end
        end
    end
end

-- Matches cleared, tiles fallen and refilled, again until none is left: the steps it took.
local function resolve(p, c, s, b, quiet)
    local step = 0
    while step < 64 do
        local set = find(p, c, s, b)
        if not next(set) then break end
        step = step + 1
        if quiet then
            for id in pairs(set) do b.kind[id], b.hits[id] = nil, nil end
        else
            clear(p, c, s, b, set, step)
        end
        fall(c, s, b)
        refill(p, c, s, b)
    end
    return step
end

local function adjacent(p, a, b)
    for _, n in ipairs(K.neighbors(p, a)) do if n == b then return true end end
    return false
end

-- Whether any move is left: a swap that matches (swap), a group to clear (same), a slide that changes the board
-- (slide), an empty cell (drop).
local slide_board, fold_board, round_check
local function can_move(p, c, s, b)
    if c.rules == "swap" then
        for _, a in ipairs(s.cells) do
            for _, n in ipairs(K.neighbors(p, a)) do
                if movable(c, b.kind[a]) and movable(c, b.kind[n]) then
                    local ka, kn = b.kind[a], b.kind[n]
                    b.kind[a], b.kind[n] = kn, ka
                    local hit = next(find(p, c, s, b)) ~= nil
                    b.kind[a], b.kind[n] = ka, kn
                    if hit then return true end
                end
            end
        end
        return false
    elseif c.rules == "same" then
        for _, id in ipairs(s.cells) do
            if b.kind[id] and #group_of(p, c, b, id) >= c.min then return true end
        end
        return false
    elseif c.rules == "slide" then
        for _, dir in ipairs({ "up", "down", "left", "right" }) do
            local t = { kind = {}, hits = {} }
            for id, k in pairs(b.kind) do t.kind[id] = k end
            if slide_board(p, c, s, t, dir, true) then return true end
        end
        if c.fold and (c.folds == 0 or (s.folded or 0) < c.folds) then
            for _, dir in ipairs(c.fold_dirs) do
                local t = { kind = {}, hits = {} }
                for id, k in pairs(b.kind) do t.kind[id] = k end
                if fold_board(p, c, s, t, dir, true) then return true end
            end
        end
        return false
    elseif c.rules == "drop" then
        for _, id in ipairs(s.cells) do if not b.kind[id] then return true end end
        return false
    elseif c.rules == "fall" then
        return not s.topped
    end
    return true
end

-- The moves allowed now: the round's, else the puzzle's.
local function moves_cap(c, s) return s.moves_cap or c.moves end

-- The board written back with the counts of what was cleared, no move counted.
local function board_done(p, c, s, b)
    write_board(p, s, b)
    for k, n in pairs(s.collected) do K.set(p, "collected", k, n) end
end

local function show_stage(p, c, s)
    for i = 1, c.stage_size do K.set(p, "stage:" .. i, "kind", s.stage[i] or false) end
end

local function next_stage(c, s)
    if #c.stage_list > 0 then
        s.stage_i = (s.stage_i or 0) + 1
        return c.stage_list[(s.stage_i - 1) % #c.stage_list + 1]
    end
    return next_tile(c, s)
end

-- A move made: counted, the board written back, and whether any move is left (stuck: shuffled, or lost).
local function show_moves(p, c, s)
    local cap = moves_cap(c, s)
    K.set(p, "moves", "made", s.made)
    K.set(p, "moves", "left", math.max(0, cap - s.made))
    K.set(p, "moves", "label", fmt(c.moves_text, { made = s.made, left = math.max(0, cap - s.made), moves = cap }))
end

local function move_done(p, c, s, b)
    s.made = (s.made or 0) + 1
    board_done(p, c, s, b)
    show_moves(p, c, s)
    if c.rounds and moves_cap(c, s) > 0 and s.made >= moves_cap(c, s) then K.set(p, "moves", "out", true) end
    if c.rules == "drop" then show_stage(p, c, s) end
    if round_check(p, c, s) then return end
    if can_move(p, c, s, b) then return end
    if c.when_stuck == "shuffle" then
        for _ = 1, 20 do
            local ids, ks = {}, {}
            for _, id in ipairs(s.cells) do
                if movable(c, b.kind[id]) then
                    ids[#ids + 1] = id
                    ks[#ks + 1] = b.kind[id]
                end
            end
            K.shuffle(ks)
            for i, id in ipairs(ids) do b.kind[id] = ks[i] end
            if not next(find(p, c, s, b)) and can_move(p, c, s, b) then break end
        end
        write_board(p, s, b)
    elseif c.when_stuck == "lose" then
        K.set(p, "moves", "stuck", true)
    end
end

-- Two tiles meeting: the kind they become (`combine`, or a number doubled), or nil.
local function combined(c, a, b)
    if a == nil or a ~= b then return nil end
    return c.combine[a] or (tonumber(a) and tostring(tonumber(a) * 2)) or nil
end

-- slide: every tile moves as far as it can the way given; two of a kind meeting become the next kind (`combine`, or a
-- number doubled), once a move. Returns whether anything changed.
slide_board = function(p, c, s, b, dir, trial)
    local lines = {}
    if dir == "left" or dir == "right" then
        for r = 1, s.rows do
            local l = {}
            for col = 1, s.cols do l[#l + 1] = s.grid[r] and s.grid[r][col] or false end
            lines[#lines + 1] = l
        end
    else
        for col = 1, s.cols do
            local l = {}
            for r = 1, s.rows do l[#l + 1] = s.grid[r] and s.grid[r][col] or false end
            lines[#lines + 1] = l
        end
    end
    local changed = false
    for _, l in ipairs(lines) do
        if dir == "right" or dir == "down" then
            local rev = {}
            for i = #l, 1, -1 do rev[#rev + 1] = l[i] end
            l = rev
        end
        local seg = {}
        local function flush()
            local ks = {}
            for _, id in ipairs(seg) do if b.kind[id] then ks[#ks + 1] = b.kind[id] end end
            local merged, i = {}, 1
            while i <= #ks do
                local nk = i < #ks and combined(c, ks[i], ks[i + 1])
                if nk then
                    merged[#merged + 1] = nk
                    if not trial then
                        add_score(p, tonumber(nk) or c.points)
                        s.collected[nk] = (s.collected[nk] or 0) + 1
                    end
                    i = i + 2
                else
                    merged[#merged + 1] = ks[i]
                    i = i + 1
                end
            end
            for n, id in ipairs(seg) do
                if b.kind[id] ~= merged[n] then changed = true end
                b.kind[id] = merged[n]
            end
            seg = {}
        end
        for _, id in ipairs(l) do
            if not id or s.off[id] or (b.kind[id] and prop(c, b.kind[id]).fixed) then flush() else seg[#seg + 1] = id end
        end
        flush()
    end
    return changed
end

local function spawn(c, s, b)
    for _ = 1, c.spawn do
        local empty = {}
        for _, id in ipairs(s.cells) do if not b.kind[id] and not s.off[id] then empty[#empty + 1] = id end end
        if #empty == 0 then return end
        local list = #c.spawn_list > 0 and c.spawn_list or (s.pool or c.pool)
        put_tile(c, b, empty[K.random(#empty)], list[K.random(#list)])
    end
end

local function cell_at(s, r, col) return s.grid[r] and s.grid[r][col] end

-- fold: the far half of the board's live part is laid over the near half, mirrored ("left": the right half over the
-- left). A tile over an empty cell lands there; two of a kind become one (`combine`); two that differ, or a fixed tile,
-- clash: `fold_meet` "block" (no fold), "cover" (the folded tile on top) or "keep" (the tile under it stays). With
-- `fold_shrink`, the folded half is taken off the board. Returns whether anything changed.
fold_board = function(p, c, s, b, dir, trial)
    local sp = s.span
    local list = {}
    local across = dir == "left" or dir == "right"
    local lo, hi = across and sp.c1 or sp.r1, across and sp.c2 or sp.r2
    local half = math.floor((hi - lo + 1) / 2)
    if half < 1 then return false end
    for line = across and sp.r1 or sp.c1, across and sp.r2 or sp.c2 do
        for i = 0, half - 1 do
            local near, far = lo + i, hi - i
            if dir == "right" or dir == "down" then near, far = hi - i, lo + i end
            if across then list[#list + 1] = { cell_at(s, line, near), cell_at(s, line, far) }
            else list[#list + 1] = { cell_at(s, near, line), cell_at(s, far, line) } end
        end
    end
    local out, made, changed = {}, {}, false
    for _, pr in ipairs(list) do
        local n, f = pr[1], pr[2]
        local kf = f and b.kind[f]
        local kn = n and b.kind[n]
        if kf then
            local nk = n and combined(c, kn, kf)
            if not n then
                if c.fold_meet == "block" then return false end
            elseif not kn then
                out[n] = kf
            elseif nk and movable(c, kn) and movable(c, kf) then
                out[n] = nk
                made[#made + 1] = nk
            elseif c.fold_meet == "block" then
                return false
            elseif c.fold_meet == "cover" then
                out[n] = kf
            end
            changed = true
        end
    end
    if c.fold_shrink then changed = true end
    if trial or not changed then return changed end
    for n, k in pairs(out) do put_tile(c, b, n, k) end
    for _, pr in ipairs(list) do
        if pr[2] then b.kind[pr[2]], b.hits[pr[2]] = nil, nil end
        if c.fold_shrink and pr[2] then s.off[pr[2]] = true end
    end
    for _, nk in ipairs(made) do
        add_score(p, tonumber(nk) or c.points)
        s.collected[nk] = (s.collected[nk] or 0) + 1
    end
    if c.fold_shrink then
        if dir == "left" then sp.c2 = sp.c2 - half
        elseif dir == "right" then sp.c1 = sp.c1 + half
        elseif dir == "up" then sp.r2 = sp.r2 - half
        else sp.r1 = sp.r1 + half end
    end
    return true
end

-- ── falling pieces (rules = "fall") ─────────────────────────────────────────
-- A piece of `piece` tiles (offsets { row, col } from its pivot) enters at the top, falls a row each `fall_ms`, is
-- moved left and right, turned (`piece_turn`: "cycle" moves its kinds round its places, "rotate" turns its shape a
-- quarter; `turn` cw or ccw) and dropped; it lands when it can fall no further, and the board is matched. The piece
-- is shown in the cells' value `piece` (looks `by_piece`); a piece that cannot enter, or lands above the board, ends
-- the play (stuck). On a hex board the piece keeps its shape as it enters: it falls with its pivot down the pivot's
-- column, and "rotate" turns it a sixth round the pivot.
local function hex_axial(r, c)
    local r0 = r - 1
    return (c - 1) - (r0 - r0 % 2) / 2, r0
end
local function hex_cell(q, ar) return ar + 1, q + (ar - ar % 2) / 2 + 1 end

-- The cells of a shape at a pivot: offsets { rows, cols } on a square board; on a hex board { rows, columns } along
-- the board's own axes (axial), so the shape is the same wherever the pivot is.
local function shape_cells(s, shape, r0, c0)
    local out = {}
    if s.piece_hex then
        local q0, a0 = hex_axial(r0, c0)
        for i, off in ipairs(shape) do
            local r, col = hex_cell(q0 + off[2], a0 + off[1])
            out[i] = { r, col }
        end
    else
        for i, off in ipairs(shape) do out[i] = { r0 + off[1], c0 + off[2] } end
    end
    return out
end

-- A piece's offsets as given (rows and columns as the board numbers them, at the pivot it enters at) turned into
-- the shape kept: unchanged on a square board, along the axes on a hex board.
local function entry_shape(s, offsets, r0, c0)
    if not s.piece_hex then return offsets end
    local q0, a0 = hex_axial(r0, c0)
    local out = {}
    for i, off in ipairs(offsets) do
        local q, ar = hex_axial(r0 + off[1], c0 + off[2])
        out[i] = { ar - a0, q - q0 }
    end
    return out
end

local function piece_cells(s)
    local out = {}
    local pc = s.piece
    if not pc then return out end
    for i, at in ipairs(shape_cells(s, pc.shape, pc.r, pc.c)) do out[i] = { r = at[1], c = at[2], kind = pc.kinds[i] } end
    return out
end

local function piece_fits(s, b, shape, r0, c0)
    for _, at in ipairs(shape_cells(s, shape, r0, c0)) do
        local r, col = at[1], at[2]
        if col < 1 or col > s.cols or r > s.rows then return false end
        if r >= 1 then
            local id = cell_at(s, r, col)
            if not id or b.kind[id] then return false end
        end
    end
    return true
end

local function show_piece(p, c, s)
    local now = {}
    for _, t in ipairs(piece_cells(s)) do
        local id = t.r >= 1 and cell_at(s, t.r, t.c)
        if id then now[id] = t.kind end
    end
    for id in pairs(s.piece_shown or {}) do if now[id] == nil then K.set(p, id, "piece", false) end end
    for id, k in pairs(now) do K.set(p, id, "piece", k) end
    s.piece_shown = now
    for i = 1, #c.piece do K.set(p, "next:" .. i, "kind", s.queue and s.queue[i] or false) end
end

local function make_piece(c, s)
    local entry
    if #c.piece_list > 0 then
        s.piece_i = (s.piece_i or 0) + 1
        entry = c.piece_list[(s.piece_i - 1) % #c.piece_list + 1]
    end
    local kinds = {}
    for i = 1, #c.piece do
        if type(entry) == "table" then kinds[i] = entry[i] or entry[#entry]
        elseif entry ~= nil then kinds[i] = entry
        else kinds[i] = next_tile(c, s) end
    end
    return kinds
end

local function piece_enter(c, s, b)
    local kinds = s.queue or make_piece(c, s)
    s.queue = make_piece(c, s)
    local low = -math.huge
    for _, off in ipairs(c.piece) do low = math.max(low, off[1]) end
    local r0, c0 = 1 - low, c.entry_col
    s.piece_hex = c.hex
    local shape = entry_shape(s, copy(c.piece), r0, c0)
    s.fall_left = s.fall_ms or c.fall_ms
    if not piece_fits(s, b, shape, r0, c0) then
        s.piece = nil
        return false
    end
    s.piece = { r = r0, c = c0, shape = shape, kinds = kinds }
    return true
end

local function piece_land(p, c, s, b)
    local top = false
    for _, t in ipairs(piece_cells(s)) do
        local id = t.r >= 1 and cell_at(s, t.r, t.c)
        if id then put_tile(c, b, id, t.kind) else top = true end
    end
    s.piece = nil
    fall(c, s, b)
    resolve(p, c, s, b)
    if top or not piece_enter(c, s, b) then
        s.piece = nil
        s.topped = true
    end
    move_done(p, c, s, b)
    show_piece(p, c, s)
end

local function piece_act(p, c, s, act)
    local pc = s.piece
    if not pc then return end
    local b = read_board(p, s)
    if act == "left" or act == "right" then
        local dc = act == "left" and -1 or 1
        if piece_fits(s, b, pc.shape, pc.r, pc.c + dc) then pc.c = pc.c + dc end
    elseif act == "turn" then
        if c.piece_turn == "cycle" then
            if c.turn == "ccw" then table.insert(pc.kinds, table.remove(pc.kinds, 1))
            else table.insert(pc.kinds, 1, table.remove(pc.kinds)) end
        elseif c.piece_turn == "rotate" then
            local sh = {}
            for i, off in ipairs(pc.shape) do
                if s.piece_hex then
                    local x, z = off[2], off[1]
                    sh[i] = c.turn == "ccw" and { -x, x + z } or { x + z, -z }
                else
                    sh[i] = c.turn == "ccw" and { -off[2], off[1] } or { off[2], -off[1] }
                end
            end
            if piece_fits(s, b, sh, pc.r, pc.c) then pc.shape = sh end
        end
    elseif act == "down" then
        if not piece_fits(s, b, pc.shape, pc.r + 1, pc.c) then return piece_land(p, c, s, b) end
        pc.r = pc.r + 1
        s.fall_left = s.fall_ms or c.fall_ms
    elseif act == "drop" then
        while piece_fits(s, b, pc.shape, pc.r + 1, pc.c) do pc.r = pc.r + 1 end
        return piece_land(p, c, s, b)
    end
    show_piece(p, c, s)
end

-- ── scrolling lines (`scroll_ms`, `scroll_lines`) ───────────────────────────
-- Lines of the board go round by one by themselves (columns "up" or "down", rows "left" or "right"), each on its own
-- time. Without `scroll_wrap`, the tile going off the edge is gone and a refill tile comes in at the other end. A
-- selected tile goes with its line. With `scroll_match`, the board is matched after a scroll.
local function scroll_line(c, s, b, dir, n)
    local line = {}
    if dir == "up" or dir == "down" then
        for r = 1, s.rows do
            local x = cell_at(s, r, n)
            if x and (movable(c, b.kind[x]) or not b.kind[x]) then line[#line + 1] = x end
        end
    else
        for col = 1, s.cols do
            local x = cell_at(s, n, col)
            if x and (movable(c, b.kind[x]) or not b.kind[x]) then line[#line + 1] = x end
        end
    end
    if #line < 2 then return false end
    local ks, hs, sel_to = {}, {}, nil
    for i, x in ipairs(line) do ks[i], hs[i] = b.kind[x], b.hits[x] end
    local by = (dir == "left" or dir == "up") and 1 or -1
    for i, x in ipairs(line) do
        local from = i + by
        if c.scroll_wrap then from = (from - 1) % #line + 1 end
        if from >= 1 and from <= #line then
            b.kind[x], b.hits[x] = ks[from], hs[from]
            if s.sel == line[from] then sel_to = x end
        else
            put_tile(c, b, x, c.refill ~= "none" and next_tile(c, s) or nil)
        end
    end
    if s.sel then
        local inline = false
        for _, x in ipairs(line) do if x == s.sel then inline = true end end
        if inline then s.sel = sel_to end
    end
    return true
end

local function scroll_tick(p, c, s, ms)
    if type(c.scrolls) ~= "table" or #c.scrolls == 0 then return end
    local b, moved
    for i, sc in ipairs(c.scrolls) do
        local every = s.scroll_ms or sc.ms
        if every and every > 0 then
            s.scroll_left[i] = (s.scroll_left[i] or every) - ms
            while s.scroll_left[i] <= 0 do
                s.scroll_left[i] = s.scroll_left[i] + every
                b = b or read_board(p, s)
                if scroll_line(c, s, b, sc.dir, sc.line) then moved = true end
            end
        end
    end
    if not moved then return end
    if c.scroll_match then resolve(p, c, s, b) end
    board_done(p, c, s, b)
    round_check(p, c, s)
end

-- The cells round a cell in turning order (clockwise from the right): six on a hex board, eight on a square one.
local RING_HEX = { "e", "se", "sw", "w", "nw", "ne" }
local RING_SQUARE = { "right", "down_right", "down", "down_left", "left", "up_left", "up", "up_right" }

local function tile_press(p, id)
    local c, s = SET(p), ST(p)
    local b = read_board(p, s)
    local rules = c.rules
    local fam, rest = tostring(id):match("^([^:]+):(.+)$")
    if fam == "cell" then
        if rules == "swap" then
            local sel = s.sel
            if not sel then
                if movable(c, b.kind[id]) then s.sel = id end
                return
            end
            s.sel = nil
            if sel == id then return end
            if not (adjacent(p, sel, id) and movable(c, b.kind[id]) and movable(c, b.kind[sel])) then
                if movable(c, b.kind[id]) then s.sel = id end
                return
            end
            local ka, kb, ha, hb = b.kind[sel], b.kind[id], b.hits[sel], b.hits[id]
            b.kind[sel], b.kind[id], b.hits[sel], b.hits[id] = kb, ka, hb, ha
            local set = find(p, c, s, b)
            for _, x in ipairs({ sel, id }) do
                if prop(c, b.kind[x]).on_swap then set[x] = true end
            end
            if not next(set) then
                if c.swap_back then
                    if c.miss_is_error then miss(p) end
                    return
                end
                move_done(p, c, s, b)
                return
            end
            clear(p, c, s, b, set, 1)
            fall(c, s, b)
            refill(p, c, s, b)
            resolve(p, c, s, b)
            move_done(p, c, s, b)
        elseif rules == "turn" then
            local ring = {}
            for _, d in ipairs(c.hex and RING_HEX or RING_SQUARE) do
                local n = K.step(p, id, d)
                if n and movable(c, b.kind[n]) then ring[#ring + 1] = n end
            end
            if #ring < 2 then return end
            if c.turn == "ccw" then
                local rev = {}
                for i = #ring, 1, -1 do rev[#rev + 1] = ring[i] end
                ring = rev
            end
            local ks, hs = {}, {}
            for i, n in ipairs(ring) do ks[i], hs[i] = b.kind[n], b.hits[n] end
            for i, n in ipairs(ring) do
                local from = (i - 2) % #ring + 1
                b.kind[n], b.hits[n] = ks[from], hs[from]
            end
            resolve(p, c, s, b)
            move_done(p, c, s, b)
        elseif rules == "drop" then
            local col = place_of(p, id).col
            local list = s.colcells[col] or {}
            local target
            for i = #list, 1, -1 do
                if not b.kind[list[i]] then
                    target = list[i]
                    break
                end
            end
            if not target or not s.stage[1] then return end
            local k = table.remove(s.stage, 1)
            s.stage[#s.stage + 1] = next_stage(c, s)
            local pr = prop(c, k)
            if pr.copies then
                local from = K.step(p, target, "down")
                if not (from and b.kind[from] and not prop(c, b.kind[from]).fixed) then
                    from = nil
                    for _, n in ipairs(K.neighbors(p, target)) do
                        if not from and b.kind[n] and not prop(c, b.kind[n]).fixed then from = n end
                    end
                end
                if from then k = b.kind[from] end
            end
            put_tile(c, b, target, k)
            if pr.blast and pr.blast_on_land then
                clear(p, c, s, b, { [target] = true }, 1)
                fall(c, s, b)
            end
            resolve(p, c, s, b)
            move_done(p, c, s, b)
        elseif rules == "same" then
            local g = group_of(p, c, b, id)
            if #g < c.min then
                if c.miss_is_error then miss(p) end
                return
            end
            local set = {}
            for _, x in ipairs(g) do set[x] = true end
            if c.score_by == "square" then
                local n = #g
                clear(p, c, s, b, set, 1)
                add_score(p, (n - 2) * (n - 2) - n * c.points)
            else
                clear(p, c, s, b, set, 1)
            end
            fall(c, s, b)
            refill(p, c, s, b)
            move_done(p, c, s, b)
        end
    elseif fam == "shift" and rules == "shift" then
        local dir, n = rest:match("^(%a+):(%d+)$")
        n = tonumber(n)
        if not n then return end
        local line = {}
        if dir == "left" or dir == "right" then
            for col = 1, s.cols do
                local x = s.grid[n] and s.grid[n][col]
                if x and movable(c, b.kind[x]) or (x and not b.kind[x]) then line[#line + 1] = x end
            end
        else
            for r = 1, s.rows do
                local x = s.grid[r] and s.grid[r][n]
                if x and movable(c, b.kind[x]) or (x and not b.kind[x]) then line[#line + 1] = x end
            end
        end
        if #line < 2 then return end
        local ks, hs = {}, {}
        for i, x in ipairs(line) do ks[i], hs[i] = b.kind[x], b.hits[x] end
        local by = (dir == "left" or dir == "up") and 1 or -1
        for i, x in ipairs(line) do
            local from = (i - 1 + by) % #line + 1
            b.kind[x], b.hits[x] = ks[from], hs[from]
        end
        resolve(p, c, s, b)
        move_done(p, c, s, b)
    elseif fam == "move" and rules == "slide" then
        if slide_board(p, c, s, b, rest, false) then
            spawn(c, s, b)
            move_done(p, c, s, b)
        elseif c.miss_is_error then
            miss(p)
        end
    elseif fam == "fold" and rules == "slide" and c.fold then
        if (c.folds == 0 or (s.folded or 0) < c.folds) and fold_board(p, c, s, b, rest, false) then
            s.folded = (s.folded or 0) + 1
            K.set(p, "moves", "folds", s.folded)
            for x in pairs(s.off) do K.set(p, x, "off", true) end
            spawn(c, s, b)
            move_done(p, c, s, b)
        elseif c.miss_is_error then
            miss(p)
        end
    elseif fam == "move" and rules == "fall" then
        piece_act(p, c, s, rest)
    end
end

-- The board as it starts: the given rows (a character a cell: `key`, else a kind of that id, else a kind's number,
-- else empty), else filled by chance (no line made at once where lines match), or partly for drop and slide.
local function start_board(p, c, s, round)
    local b = { kind = {}, hits = {} }
    local rows = round and round.board or c.board
    if type(rows) == "table" and #rows > 0 then
        for r = 1, s.rows do
            local row = tostring(rows[r] or "")
            for col = 1, s.cols do
                local id = s.grid[r] and s.grid[r][col]
                local ch = row:sub(col, col)
                if id and ch ~= "" then
                    local k = c.key[ch]
                    if k == nil and c.props[ch] then k = ch end
                    if k == nil and tonumber(ch) and c.kinds[tonumber(ch)] then k = c.kinds[tonumber(ch)] end
                    if k then put_tile(c, b, id, k) end
                end
            end
        end
        return b
    end
    if type(c.generate) == "table" and K.generate then
        local spec = copy(c.generate)
        spec.kind = spec.kind or "tiles"
        spec.rows, spec.cols = spec.rows or s.rows, spec.cols or s.cols
        spec.values = spec.values or (s.pool or c.pool)
        spec.match = spec.match or c.min
        local board = K.generate(spec)
        if board and type(board.values) == "table" then
            for r = 1, s.rows do
                for col = 1, s.cols do
                    local id = s.grid[r] and s.grid[r][col]
                    local v = board.values[r] and board.values[r][col]
                    if id and v then put_tile(c, b, id, v) end
                end
            end
            return b
        end
        R.log("kit: tile_match: no board generated")
    end
    if #(s.pool or c.pool) == 0 then return b end
    local from_row = 1
    if c.rules == "drop" or c.rules == "fall" then from_row = s.rows - c.start_rows + 1 end
    if c.rules == "slide" then
        for _ = 1, c.start_tiles do spawn(c, s, b) end
        return b
    end
    for r = from_row, s.rows do
        for col = 1, s.cols do
            local id = s.grid[r] and s.grid[r][col]
            if id then
                local k
                for _ = 1, 12 do
                    k = (s.pool or c.pool)[K.random(#(s.pool or c.pool))]
                    local left1 = s.grid[r][col - 1]
                    local left2 = s.grid[r][col - 2]
                    local up1 = s.grid[r - 1] and s.grid[r - 1][col]
                    local up2 = s.grid[r - 2] and s.grid[r - 2][col]
                    local bad = c.match == "lines" and ((left1 and left2 and b.kind[left1] == k and b.kind[left2] == k)
                        or (up1 and up2 and b.kind[up1] == k and b.kind[up2] == k))
                    if not bad then break end
                end
                put_tile(c, b, id, k)
            end
        end
    end
    if c.rules ~= "same" and c.rules ~= "drop" and c.rules ~= "fall" then resolve(p, c, s, b, true) end
    return b
end

-- A round's own settings taken up: its kinds drawn, its moves, time, fall and scroll times.
local function round_settings(p, c, s)
    local r = c.rounds and c.rounds[s.round or 1]
    s.pool = r and r.pool or nil
    s.moves_cap = r and r.moves or nil
    s.fall_ms = r and r.fall_ms or nil
    s.scroll_ms = r and r.scroll_ms or nil
    s.round_left = r and (r.time_ms or 0) > 0 and r.time_ms or nil
    s.scroll_left = {}
    if c.rounds then
        K.set(p, "round", "value", s.round)
        K.set(p, "round", "label", fmt(c.round_text, { round = s.round, rounds = #c.rounds }))
        K.set(p, "round_clock", "near", s.round_left and 100 or 0)
    end
end

local function enter_first_piece(p, c, s)
    s.piece, s.queue, s.topped = nil, nil, false
    if c.rules ~= "fall" then return end
    s.queue = s.start_queue and copy(s.start_queue) or nil
    local b = read_board(p, s)
    if not piece_enter(c, s, b) then s.topped = true end
    show_piece(p, c, s)
end

-- The next round: the board new (or kept, `round_board = "keep"`), the moves and counts begun again, the score too
-- unless `round_score = "total"`.
local function start_round(p, c, s)
    s.made, s.collected, s.folded = 0, {}, 0
    for _, k in ipairs(c.kinds) do K.set(p, "collected", k, 0) end
    if c.round_score ~= "total" then set_score(p, 0) end
    round_settings(p, c, s)
    K.set(p, "moves", "out", false)
    K.set(p, "moves", "folds", 0)
    show_moves(p, c, s)
    local r = c.rounds[s.round]
    if c.round_board ~= "keep" or r.board then
        s.off = {}
        s.span = { r1 = 1, r2 = s.rows, c1 = 1, c2 = s.cols }
        local b = start_board(p, c, s, r)
        write_board(p, s, b)
        for _, id in ipairs(s.cells) do K.set(p, id, "off", false) end
    end
    if c.rules == "fall" then
        s.start_queue = nil
        enter_first_piece(p, c, s)
    end
end

-- Whether the round's goals hold: it is done (value `round`'s `done`), its outcome runs, and the next begins.
round_check = function(p, c, s)
    if not c.rounds then return false end
    local r = c.rounds[s.round or 1]
    if not r or (K.get(p, "round", "done") or 0) >= s.round then return false end
    if not K.goal_holds(p, r.goals) then return false end
    K.set(p, "round", "done", s.round)
    if c.round_outcome ~= nil then K.run_outcome(p, c.round_outcome) end
    if r.outcome ~= nil then K.run_outcome(p, r.outcome) end
    if s.round < #c.rounds then
        s.round = s.round + 1
        start_round(p, c, s)
        return true
    end
    return false
end

local function tile_setup(p, first)
    local c, s = SET(p), ST(p)
    s.sel, s.refill_i, s.stage_i, s.made = nil, 0, 0, 0
    s.collected, s.off, s.folded, s.round = {}, {}, 0, 1
    if first then
        s.grid, s.colcells, s.cells, s.rows, s.cols = {}, {}, {}, 0, 0
        for _, id in ipairs(K.places(p, "board")) do
            local pl = K.place(p, id)
            if pl and pl.row and pl.col then
                s.grid[pl.row] = s.grid[pl.row] or {}
                s.grid[pl.row][pl.col] = id
                s.rows, s.cols = math.max(s.rows, pl.row), math.max(s.cols, pl.col)
                s.cells[#s.cells + 1] = id
            end
        end
        for r = 1, s.rows do
            for col = 1, s.cols do
                local id = s.grid[r] and s.grid[r][col]
                if id then
                    s.colcells[col] = s.colcells[col] or {}
                    table.insert(s.colcells[col], id)
                end
            end
        end
        if c.rounds then
            K.init(p, "round", { value = 1, done = 0, label = fmt(c.round_text, { round = 1, rounds = #c.rounds }) })
            K.init(p, "round_clock", { near = 0 })
        end
        round_settings(p, c, s)
        local b = start_board(p, c, s, c.rounds and c.rounds[1])
        for _, id in ipairs(s.cells) do
            local k = b.kind[id]
            if k == nil then k = false end
            K.init(p, id, { kind = k })
            if b.hits[id] then K.init(p, id, { hits = b.hits[id] }) end
            if c.rules == "fall" then K.init(p, id, { piece = false }) end
            if c.fold then K.init(p, id, { off = false }) end
        end
        init_readouts(p, 0)
        local cap = moves_cap(c, s)
        K.init(p, "moves", { made = 0, left = cap, stuck = false, out = false, folds = 0,
            label = fmt(c.moves_text, { made = 0, left = cap, moves = cap }) })
        local zero = {}
        for _, k in ipairs(c.kinds) do zero[k] = 0 end
        K.init(p, "collected", zero)
        s.start_stage = {}
        if c.rules == "drop" then
            for i = 1, c.stage_size do s.start_stage[i] = next_stage(c, s) end
        end
        if c.rules == "fall" then
            for i = 1, #c.piece do K.init(p, "next:" .. i, { kind = false }) end
            s.piece_i = 0
            s.start_queue = make_piece(c, s)
        end
        s.start_refill_i, s.start_stage_i, s.start_piece_i = s.refill_i, s.stage_i, s.piece_i
    end
    s.span = { r1 = 1, r2 = s.rows, c1 = 1, c2 = s.cols }
    round_settings(p, c, s)
    s.piece_i = s.start_piece_i or 0
    s.stage = {}
    for i, k in ipairs(s.start_stage or {}) do s.stage[i] = k end
    s.refill_i, s.stage_i = s.start_refill_i or 0, s.start_stage_i or 0
    if c.rules == "drop" then
        for i = 1, c.stage_size do K.init(p, "stage:" .. i, { kind = s.stage[i] or false }) end
    end
    if c.rules == "fall" then
        s.piece_shown = {}
        enter_first_piece(p, c, s)
    end
end

local RULES = { "swap", "shift", "turn", "drop", "same", "slide", "fall" }

-- A rule set's goals from its options (the puzzle's, or a round's): all must hold.
local function goals_of(o, rules, fixed)
    local goals = {}
    if (o.target_score or 0) > 0 then goals[#goals + 1] = { kind = "match_reaches", part = "score", at_least = o.target_score } end
    if o.clear then goals[#goals + 1] = { kind = "match_board", cleared = true, ignore = fixed } end
    if o.reach_kind then goals[#goals + 1] = { kind = "match_board", has = o.reach_kind } end
    for k, n in pairs(type(o.collect) == "table" and o.collect or {}) do
        goals[#goals + 1] = { kind = "match_reaches", part = "collected", name = tostring(k), at_least = n }
    end
    if #goals == 0 then
        if rules == "same" or rules == "drop" then goals[1] = { kind = "match_board", cleared = true, ignore = fixed }
        else goals[1] = { kind = "match_reaches", part = "score", at_least = 1000 } end
    end
    return goals
end

-- Offsets { row, col }, from pairs or texts "R,C".
local function offsets(list)
    local out = {}
    for _, v in ipairs(type(list) == "table" and list or {}) do
        if type(v) == "table" then
            out[#out + 1] = { tonumber(v[1]) or 0, tonumber(v[2]) or 0 }
        else
            local r, col = tostring(v):match("^%s*(-?%d+)%s*,%s*(-?%d+)%s*$")
            if r then out[#out + 1] = { tonumber(r), tonumber(col) } end
        end
    end
    return out
end

K.preset("tile_match", {
    matching = true,
    about = "A board of tiles cleared by a rule set: swapping, shifting rows, turning clusters, dropping, clicking groups, sliding and combining (with a fold), or falling pieces; boards may scroll and come in rounds.",
    player = "Moves tiles by the rule set to make lines or groups of a kind, which go, until the targets are reached.",
    examples = { "match three by swapping", "rows and columns shifted round", "hex clusters turned",
        "tiles dropped from a waiting row", "groups clicked away", "numbers slid together and the board folded",
        "falling pieces turned to match colors", "scrolling columns swapped to complete lines", "a match game in rounds" },
    start = { title = "Match three", rows = 4, cols = 4, key = { R = "red", G = "green", B = "blue", Y = "yellow" },
        board = { "RRGB", "GBRG", "BGBR", "GRGB" }, target_score = 30 },
    schema = with_common({
        { id = "rules", type = "choice", choices = RULES, default = "swap", group = "rules", label = "Rule set", help = "swap: two tiles beside each other change places; shift: rows and columns go round; turn: the cells round one turn; drop: tiles dropped into columns; same: a group clicked goes; slide: every tile slides and two of a kind combine; fall: falling pieces moved and turned." },
        { id = "kinds", type = "list", default = { "red", "green", "blue", "yellow" }, by_level = true, group = "board", label = "Tile kinds (texts, or { id, color, label, picture, points, as, fixed, blast, chain, on_swap, blast_on_land, copies, hits })", help = "The tile kinds: texts, or tables with a color, label, picture, points and special fields (as, fixed, blast, chain, on_swap, blast_on_land, copies, hits)." },
        { id = "rows", type = "int", default = 6, min = 1, max = 30, by_level = true, group = "board", label = "Rows", help = "How many rows the board has." },
        { id = "cols", type = "int", default = 6, min = 1, max = 30, by_level = true, group = "board", label = "Columns", help = "How many columns the board has." },
        { id = "shape", type = "choice", choices = { "square", "hex" }, default = "square", group = "board", label = "Cell shape", help = "square cells, or hex cells." },
        { id = "mask", type = "list", group = "board", label = "Holes (text rows, . a hole)", help = "Holes in the board, as text rows (. a hole)." },
        { id = "board", type = "grid", by_level = true, group = "board", label = "The board (text rows; none: by chance)", help = "The board as text rows, a character a cell (none: drawn by chance, with no line made at once)." },
        { id = "key", type = "list", group = "board", label = "Characters of the board to kinds", help = "Which kind each character of the board stands for." },
        { id = "start_rows", type = "int", default = 0, min = 0, group = "board", label = "Rows filled at first (drop)", help = "How many rows are filled as it begins (drop)." },
        { id = "start_tiles", type = "int", default = 2, min = 0, group = "board", label = "Tiles at first (slide)", help = "How many tiles are on the board as it begins (slide)." },
        { id = "cell_size", type = "int", default = 56, min = 8, group = "layout", label = "Cell size", help = "A cell's size." },
        { id = "gap", type = "int", default = 4, min = 0, group = "layout", label = "Gap", help = "The space between cells." },
        { id = "x", type = "int", group = "layout", label = "Left (none: centered)", help = "The board's left edge (none: centered)." },
        { id = "y", type = "int", group = "layout", label = "Top", help = "The board's top." },
        { id = "match", type = "choice", choices = { "lines", "groups" }, group = "rules", label = "What matches (lines; groups for turn on hex, drop, same)", help = "lines: lines along rows and columns; groups: tiles of a kind joined by their sides." },
        { id = "min_match", type = "int", min = 1, by_level = true, group = "rules", label = "Tiles a match (3; same: 2)", help = "How many tiles make a match (3; same: 2)." },
        { id = "swap_back", type = "bool", default = true, group = "rules", label = "A swap that matches nothing goes back", help = "A swap that makes no match goes back." },
        { id = "miss_is_error", type = "bool", default = false, group = "rules", label = "A move that does nothing is a miss", help = "A move that does nothing counts as a miss (an error)." },
        { id = "turn", type = "choice", choices = { "cw", "ccw" }, default = "cw", group = "rules", label = "Turn (the cells round the one clicked)", help = "Which way the cells round the one clicked turn: cw or ccw." },
        { id = "gravity", type = "choice", choices = { "down", "none" }, default = "down", group = "rules", label = "Tiles fall", help = "down: tiles fall into emptied cells; none: nothing falls." },
        { id = "across", type = "bool", group = "rules", label = "Empty columns close up (same: yes)", help = "Empty columns close up leftward (the default for same)." },
        { id = "refill", type = "choice", choices = { "random", "no_match", "list", "none" }, group = "rules", label = "Refill (random; no_match: none that makes a line at once; same, drop, slide, fall: none)", help = "random: new tiles by chance; no_match: none that makes a line at once; list: from refill_list in turn; none: no new tiles." },
        { id = "weights", type = "list", group = "rules", label = "How often each kind is drawn (no_match)", help = "How often each kind is drawn (no_match)." },
        { id = "generate", type = "list", group = "board", label = "A generated board (a G7 generator spec; kind tiles)", help = "A board made by the tiles generator (a generator spec with its seed)." },
        { id = "refill_list", type = "list", group = "rules", label = "Refill kinds in turn", help = "The kinds that come in, in turn (refill list)." },
        { id = "refill_kinds", type = "list", group = "rules", label = "Kinds drawn by chance (none: the plain kinds)", help = "The kinds drawn by chance (none: every kind with no special field)." },
        { id = "stage_size", type = "int", default = 2, min = 1, max = 8, group = "rules", label = "Tiles waiting (drop)", help = "How many waiting tiles are shown (drop)." },
        { id = "stage_list", type = "list", group = "rules", label = "Tiles dropped in turn (drop; none: by chance)", help = "The tiles dropped, in turn (drop; none: drawn as the refill draws)." },
        { id = "combine", type = "list", group = "rules", label = "Two of a kind become (slide; none: a number doubled)", help = "What two of a kind become as they meet (slide; none: a number doubled)." },
        { id = "spawn", type = "int", default = 1, min = 0, group = "rules", label = "Tiles that come after a move (slide)", help = "How many new tiles come after each move (slide)." },
        { id = "spawn_list", type = "list", group = "rules", label = "Kinds that come (slide; drawn by chance)", help = "The kinds that come after a move (slide; drawn by chance)." },
        { id = "when_stuck", type = "choice", choices = { "shuffle", "lose", "none" }, group = "rules", label = "No move left (swap: shuffle; else lose)", help = "With no move left: shuffle (the tiles shuffled), lose, or none." },
        { id = "points", type = "int", default = 10, group = "score", label = "Points a tile", help = "Points for each tile cleared (a kind's own points win)." },
        { id = "cascade_bonus", type = "number", default = 1, min = 0, group = "score", label = "More for each step of a cascade", help = "Each further step of a cascade scores this much more." },
        { id = "score_by", type = "choice", choices = { "tile", "square" }, default = "tile", group = "score", label = "Score of a group (same)", help = "tile: points by tile; square: a group of n scores (n - 2) squared (same)." },
        { id = "target_score", type = "int", default = 0, min = 0, by_level = true, group = "goal", label = "Score to reach", help = "The score to reach." },
        { id = "clear", type = "bool", group = "goal", label = "Clear the board", help = "The board must be cleared (fixed kinds may stay)." },
        { id = "reach_kind", type = "text", group = "goal", label = "A tile of this kind made", help = "A tile of this kind must be made." },
        { id = "collect", type = "list", by_level = true, group = "goal", label = "Tiles to collect ({ kind = count })", help = "Tiles to clear by kind: { kind = count }." },
        { id = "moves", type = "int", default = 0, min = 0, by_level = true, group = "lose", label = "Moves allowed (0: any)", help = "How many moves are allowed; using them up loses (0: any number)." },
        { id = "show_moves", type = "bool", default = true, group = "score", label = "Moves shown (with a limit)", help = "The moves left are shown (with a limit)." },
        { id = "moves_text", type = "text", default = "Moves: {left}", group = "score", label = "The moves' words", help = "The words the moves are shown with ({left} the moves left)." },
        { id = "meter", type = "bool", default = false, group = "score", label = "A meter toward the score", help = "A meter toward the target score." },
        { id = "fold", type = "bool", default = false, group = "fold", label = "The board folds (slide)",
            help = "Fold buttons lay the far half of the board over the near half, mirrored; two of a kind meeting become one." },
        { id = "fold_dirs", type = "list", default = { "left", "right", "up", "down" }, group = "fold", label = "Ways it folds",
            help = "left: the right half over the left; right, up, down likewise. A button fold:WAY each." },
        { id = "fold_meet", type = "choice", choices = { "block", "cover", "keep" }, default = "block", group = "fold", label = "Two tiles that differ meeting",
            help = "block: the fold is not made; cover: the folded tile lies on top; keep: the tile under it stays." },
        { id = "fold_shrink", type = "bool", default = false, group = "fold", label = "The folded half taken off the board",
            help = "The board gets smaller with each fold (the cells folded away are hidden, value off)." },
        { id = "folds", type = "int", default = 0, min = 0, by_level = true, group = "fold", label = "Folds allowed (0: any)",
            help = "How many folds may be made; a fold counts as a move." },
        { id = "fold_label", type = "text", default = "Fold", group = "fold", label = "The fold buttons' words", help = "The words on the fold buttons." },
        { id = "piece", type = "list", group = "fall", label = "A falling piece's tiles (offsets R,C from its pivot)",
            help = "The shape of each falling piece; none: three tiles in a column. Offsets like \"-1,0\" or { -1, 0 }." },
        { id = "piece_list", type = "list", group = "fall", label = "Pieces in turn (each a kind, or a list of kinds)",
            help = "The pieces that fall, in turn; none: each tile drawn by chance from the kinds." },
        { id = "piece_turn", type = "choice", choices = { "cycle", "rotate", "none" }, default = "cycle", group = "fall", label = "Turning a piece",
            help = "cycle: its kinds move round its places; rotate: its shape turns a quarter (the option turn: cw or ccw)." },
        { id = "fall_ms", type = "int", default = 800, min = 0, by_level = true, group = "fall", label = "A row fallen every (ms; 0: only when pushed)",
            help = "How fast a piece falls by itself." },
        { id = "entry_col", type = "int", min = 1, group = "fall", label = "The column a piece enters (none: the middle)", help = "The column a falling piece enters at (none: the middle)." },
        { id = "show_next", type = "bool", default = true, group = "fall", label = "The next piece shown",
            help = "Parts next:N beside the board show the piece to come." },
        { id = "scroll_ms", type = "int", default = 0, min = 0, by_level = true, group = "scroll", label = "Lines scroll every (ms; 0: never)",
            help = "The board's lines go round by one by themselves, while the player plays on." },
        { id = "scroll_dir", type = "choice", choices = { "down", "up", "left", "right" }, default = "down", group = "scroll", label = "Which way they scroll",
            help = "down and up move columns; left and right move rows." },
        { id = "scroll_lines", type = "list", group = "scroll", label = "Lines that scroll (numbers, or { line, dir, ms }; none: all)",
            help = "Each line may have its own way and time." },
        { id = "scroll_wrap", type = "bool", default = true, group = "scroll", label = "A tile scrolled off comes back at the other end",
            help = "Off: it is gone, and a refill tile (or a gap) comes in." },
        { id = "scroll_match", type = "bool", default = true, group = "scroll", label = "The board matched after a scroll", help = "The board is matched after each scroll." },
        { id = "rounds", type = "list", by_level = true, group = "rounds", label = "Rounds ({ target_score, clear, reach_kind, collect, moves, time_ms, board, kinds, fall_ms, scroll_ms, outcome, flag, say })",
            help = "Levels of the game in turn, each with its own goals: as one is met the next begins; solved when the last is." },
        { id = "round_board", type = "choice", choices = { "new", "keep" }, default = "new", group = "rounds", label = "The board at a new round",
            help = "new: drawn again (or the round's board); keep: played on." },
        { id = "round_score", type = "choice", choices = { "round", "total" }, default = "round", group = "rounds", label = "A round's score",
            help = "round: the score begins again each round; total: it is kept, and targets are judged on the total." },
        { id = "show_round", type = "bool", default = true, group = "rounds", label = "The round shown", help = "The round reached is shown." },
        { id = "round_text", type = "text", default = "Round {round} / {rounds}", group = "rounds", label = "The round's words", help = "The words the round is shown with ({round} of {rounds})." },
        { id = "round_outcome", type = "answer", group = "rounds", label = "On each round done (an outcome)", help = "What happens as each round is done (an outcome)." },
    }, { score = true, count = false }),
    expand = function(o)
        local rules = o.rules
        local kinds = entries(o.kinds)
        local props, ids, pool, by_kind = {}, {}, {}, {}
        for i, k in ipairs(kinds) do
            props[k.id] = k
            ids[i] = k.id
            by_kind[k.id] = look_of(k)
            if not (k.fixed or k.blast or k.copies or k.hits) then pool[#pool + 1] = k.id end
        end
        if type(o.refill_kinds) == "table" and #o.refill_kinds > 0 then pool = copy(o.refill_kinds) end
        local hex = o.shape == "hex"
        local cs, gap = o.cell_size, o.gap
        local a = R.area
        local w = hex and (o.cols * cs + cs / 2) or (o.cols * (cs + gap) - gap)
        local x0 = o.x or math.floor((a.w - w) / 2)
        local y0 = o.y or ((rules == "drop") and (110 + cs + 16) or 110)
        local grid = { kind = "grid", id = "board", rows = o.rows, cols = o.cols, cell_size = cs, gap = gap, x = x0, y = y0,
            shape = hex and "hex" or "square", mask = o.mask }
        local m = { structures = { grid }, parts = {}, takes = {} }
        m.layout = { ["cell:*"] = { looks = { by_kind = copy(by_kind) } } }
        local step = hex and cs * 0.75 or cs + gap
        if rules == "shift" then
            for r = 1, o.rows do
                local y = y0 + (r - 1) * step
                m.parts[#m.parts + 1] = { id = "shift:left:" .. r, x = x0 - cs * 0.6 - 8, y = y, w = cs * 0.6, h = cs, look_kind = "button_face", label = "<" }
                m.parts[#m.parts + 1] = { id = "shift:right:" .. r, x = x0 + w + 8, y = y, w = cs * 0.6, h = cs, look_kind = "button_face", label = ">" }
            end
            for col = 1, o.cols do
                local x = x0 + (col - 1) * (cs + gap)
                m.parts[#m.parts + 1] = { id = "shift:up:" .. col, x = x, y = y0 - cs * 0.6 - 8, w = cs, h = cs * 0.6, look_kind = "button_face", label = "^" }
                m.parts[#m.parts + 1] = { id = "shift:down:" .. col, x = x, y = y0 + o.rows * step + 8, w = cs, h = cs * 0.6, look_kind = "button_face", label = "v" }
            end
            m.takes[#m.takes + 1] = { take = "press", parts = "shift:*" }
        elseif rules == "slide" then
            local by = y0 + o.rows * step + 12
            local mid = x0 + w / 2
            local keys = { up = "up", down = "down", left = "left", right = "right" }
            local at = { left = { mid - 130, by }, up = { mid - 62, by }, down = { mid + 6, by }, right = { mid + 74, by } }
            for _, d in ipairs({ "left", "up", "down", "right" }) do
                m.parts[#m.parts + 1] = { id = "move:" .. d, x = at[d][1], y = at[d][2], w = 56, h = 36, look_kind = "button_face",
                    label = ({ left = "<", up = "^", down = "v", right = ">" })[d] }
                m.takes[#m.takes + 1] = { take = "key", parts = "move:" .. d, keys = { [keys[d]] = "press" } }
            end
            m.takes[#m.takes + 1] = { take = "press", parts = "move:*" }
            if o.fold then
                local fy = by + 44
                for i, d in ipairs(type(o.fold_dirs) == "table" and o.fold_dirs or {}) do
                    m.parts[#m.parts + 1] = { id = "fold:" .. d, x = mid - 130 + (i - 1) * 68, y = fy, w = 64, h = 32,
                        look_kind = "button_face", label = o.fold_label .. " " .. ({ left = "<", up = "^", down = "v", right = ">" })[d] }
                end
                m.takes[#m.takes + 1] = { take = "press", parts = "fold:*" }
            end
        elseif rules == "fall" then
            local by = y0 + o.rows * step + 12
            local mid = x0 + w / 2
            local acts = { "left", "turn", "down", "right", "drop" }
            local keys = { left = "left", turn = "up", down = "down", right = "right", drop = "space" }
            local marks = { left = "<", turn = "@", down = "v", right = ">", drop = "_" }
            for i, d in ipairs(acts) do
                m.parts[#m.parts + 1] = { id = "move:" .. d, x = mid - 170 + (i - 1) * 68, y = by, w = 64, h = 36,
                    look_kind = "button_face", label = marks[d] }
                m.takes[#m.takes + 1] = { take = "key", parts = "move:" .. d, keys = { [keys[d]] = "press" } }
            end
            m.takes[#m.takes + 1] = { take = "press", parts = "move:*" }
            m.layout["cell:*"].looks.by_piece = copy(by_kind)
            if o.show_next then
                local pc = offsets(o.piece)
                if #pc == 0 then pc = { { -2, 0 }, { -1, 0 }, { 0, 0 } } end
                local minr, minc = math.huge, math.huge
                for _, off in ipairs(pc) do minr, minc = math.min(minr, off[1]), math.min(minc, off[2]) end
                for i, off in ipairs(pc) do
                    m.parts[#m.parts + 1] = { id = "next:" .. i, x = x0 + w + 24 + (off[2] - minc) * (cs + gap),
                        y = y0 + (off[1] - minr) * (cs + gap), w = cs, h = cs, color = "night", looks = { by_kind = copy(by_kind) } }
                end
            end
        elseif rules == "drop" then
            for i = 1, o.stage_size do
                m.parts[#m.parts + 1] = { id = "stage:" .. i, x = x0 + (i - 1) * (cs + gap), y = y0 - cs - 16, w = cs, h = cs,
                    color = i == 1 and "slate" or "night", looks = { by_kind = copy(by_kind) } }
            end
        end
        if rules ~= "shift" and rules ~= "slide" and rules ~= "fall" then m.takes[#m.takes + 1] = { take = "press", parts = "cell:*" } end
        local match = o.match or (((rules == "turn" and hex) or rules == "drop" or rules == "same") and "groups" or "lines")
        local min = o.min_match or (rules == "same" and 2 or 3)
        local fixed = {}
        for _, k in ipairs(kinds) do if k.fixed then fixed[#fixed + 1] = k.id end end
        local rounds
        if type(o.rounds) == "table" and #o.rounds > 0 then
            rounds = {}
            for i, r in ipairs(o.rounds) do
                r = type(r) == "table" and r or {}
                local g = {}
                if r.target_score == nil and r.clear == nil and r.reach_kind == nil and r.collect == nil then
                    g = { target_score = o.target_score, clear = o.clear, reach_kind = o.reach_kind, collect = o.collect }
                else
                    g = { target_score = r.target_score, clear = r.clear, reach_kind = r.reach_kind, collect = r.collect }
                end
                local out = r.outcome
                if out == nil and (r.flag or r.say) then out = { flag = r.flag, say = r.say } end
                rounds[i] = { goals = goals_of(g, rules, fixed), moves = r.moves or o.moves, time_ms = r.time_ms or 0,
                    board = copy(r.board), pool = type(r.kinds) == "table" and #r.kinds > 0 and copy(r.kinds) or nil,
                    fall_ms = r.fall_ms, scroll_ms = r.scroll_ms, outcome = copy(out) }
            end
            m.goals = { { kind = "match_reaches", part = "round", name = "done", at_least = #rounds } }
        else
            m.goals = goals_of(o, rules, fixed)
        end
        local when_stuck = o.when_stuck or (rules == "swap" and "shuffle" or "lose")
        local whens = {}
        local any_moves, any_time = o.moves > 0, false
        for _, r in ipairs(rounds or {}) do
            if r.moves > 0 then any_moves = true end
            if r.time_ms > 0 then any_time = true end
        end
        if rounds then
            if any_moves then whens[#whens + 1] = { kind = "values", parts = { moves = true }, name = "out" } end
        elseif o.moves > 0 then
            whens[#whens + 1] = { kind = "match_reaches", part = "moves", name = "made", at_least = o.moves }
        end
        if when_stuck == "lose" then whens[#whens + 1] = { kind = "values", parts = { moves = true }, name = "stuck" } end
        local when = #whens == 1 and whens[1] or (#whens > 1 and { kind = "any", of = whens } or nil)
        if o.meter and o.target_score > 0 then m.progress = { show = "meter", of = "match_reaches" } end
        m.reset = { "values", "counters", "hand" }
        common_make(o, m, when)
        if any_moves and o.show_moves then m.parts[#m.parts + 1] = readout("moves", a.w - 230, o.show_score and 84 or 56, 210, 24) end
        if rounds and o.show_round then m.parts[#m.parts + 1] = readout("round", a.w - 230, 112, 210, 24) end
        if any_time then
            m.parts[#m.parts + 1] = { id = "round_clock", x = a.w - 230, y = 140, w = 210, h = 12, look_kind = "match_meter" }
        end
        local scrolls = {}
        if (o.scroll_ms or 0) > 0 or (type(o.scroll_lines) == "table" and #o.scroll_lines > 0) then
            local dir = o.scroll_dir
            local lines = type(o.scroll_lines) == "table" and #o.scroll_lines > 0 and o.scroll_lines or nil
            if not lines then
                lines = {}
                for i = 1, (dir == "up" or dir == "down") and o.cols or o.rows do lines[i] = i end
            end
            for _, l in ipairs(lines) do
                if type(l) == "table" then
                    scrolls[#scrolls + 1] = { line = tonumber(l.line or l[1]) or 1, dir = l.dir or dir, ms = l.ms or o.scroll_ms }
                else
                    scrolls[#scrolls + 1] = { line = tonumber(l) or 1, dir = dir, ms = o.scroll_ms }
                end
            end
        end
        local piece = offsets(o.piece)
        if #piece == 0 then piece = { { -2, 0 }, { -1, 0 }, { 0, 0 } } end
        local key = {}
        for ch, k in pairs(type(o.key) == "table" and o.key or {}) do key[tostring(ch)] = k end
        local combine = {}
        for k, v in pairs(type(o.combine) == "table" and o.combine or {}) do combine[tostring(k)] = v end
        m.matching = { rules = rules, kinds = ids, props = props, pool = pool, hex = hex, match = match, min = min,
            swap_back = o.swap_back, miss_is_error = o.miss_is_error, turn = o.turn, gravity = o.gravity,
            across = o.across == nil and rules == "same" or o.across == true,
            refill = o.refill or ((rules == "same" or rules == "slide" or rules == "drop" or rules == "fall") and "none" or "random"),
            refill_list = copy(o.refill_list) or {}, stage_size = o.stage_size, stage_list = copy(o.stage_list) or {},
            combine = combine, spawn = o.spawn, spawn_list = copy(o.spawn_list) or {}, when_stuck = when_stuck,
            points = o.points, cascade_bonus = o.cascade_bonus, score_by = o.score_by, moves = o.moves,
            moves_text = o.moves_text, board = copy(o.board), key = key, start_rows = o.start_rows,
            start_tiles = o.start_tiles, weights = copy(o.weights), generate = copy(o.generate), score_text = o.score_text, count_text = o.count_text, miss_points = 0,
            fold = rules == "slide" and o.fold or false, fold_dirs = copy(o.fold_dirs), fold_meet = o.fold_meet,
            fold_shrink = o.fold_shrink, folds = o.folds,
            piece = piece, piece_turn = o.piece_turn, piece_list = copy(o.piece_list) or {}, fall_ms = o.fall_ms,
            entry_col = o.entry_col or math.floor((o.cols + 1) / 2),
            scrolls = scrolls, scroll_wrap = o.scroll_wrap, scroll_match = o.scroll_match,
            rounds = rounds, round_board = o.round_board, round_score = o.round_score, round_text = o.round_text,
            round_outcome = copy(o.round_outcome), lose_outcome = copy(o.lose_outcome) }
        return m
    end,
    enter = function(p)
        tile_setup(p, true)
        K.on(p, "press", function(pp, _, id)
            if type(id) == "string" then tile_press(pp, id) end
        end)
    end,
    tick = function(p, ms)
        local c, s = SET(p), ST(p)
        if not s.cells then return end
        if c.rules == "fall" and s.piece then
            local every = s.fall_ms or c.fall_ms
            if every > 0 then
                s.fall_left = (s.fall_left or every) - ms
                if s.fall_left <= 0 then piece_act(p, c, s, "down") end
            end
        end
        scroll_tick(p, c, s, ms)
        if s.round_left then
            local r = c.rounds[s.round]
            s.round_left = s.round_left - ms
            K.set(p, "round_clock", "near", math.max(0, math.floor(100 * s.round_left / r.time_ms + 0.5)))
            if s.round_left <= 0 then
                s.round_left = nil
                local o = c.lose_outcome
                K.lose(p, o ~= nil and o ~= "reset" and function(q) K.run_outcome(q, o) end or nil)
            end
        end
    end,
    reset = function(p) tile_setup(p, false) end,
    match_dress = function(p, out)
        local s = ST(p)
        for _, raw in ipairs(out) do
            if s.sel and raw.id == s.sel then raw.selected = true end
            if s.off and s.off[raw.id] then raw.hidden = true end
        end
    end,
})

-- ── spot_diff ───────────────────────────────────────────────────────────────
-- Two pictures, `left` and `right`, and their differences: `diff:a:N` over the first and `diff:b:N` over the
-- second (in the pictures' own points, so they follow the pictures' layout). A click on either finds both; a click
-- on a picture elsewhere is a miss. Found differences are marked (state `correct`; look `match_mark`).
local function found_all(p, prefix)
    local n = 0
    for _, id in ipairs(K.select(p, prefix)) do if K.get(p, id, "found") then n = n + 1 end end
    return n
end

K.preset("spot_diff", {
    matching = true,
    about = "Two pictures side by side and the places where they differ.",
    player = "Clicks each difference on either picture; a click elsewhere is a miss.",
    examples = { "spot the difference", "a graded difference game against the clock" },
    start = { title = "Differences", differences = { { 40, 40, 60, 60 } } },
    schema = with_common({
        { id = "picture_a", type = "picture", group = "pictures", label = "The first picture", help = "The first picture." },
        { id = "picture_b", type = "picture", group = "pictures", label = "The second picture", help = "The second picture, with the differences." },
        { id = "color_a", type = "text", default = "stone", group = "pictures", label = "The first's color (no picture)", help = "The first picture's color, with no picture given." },
        { id = "color_b", type = "text", default = "stone", group = "pictures", label = "The second's color (no picture)", help = "The second picture's color, with no picture given." },
        { id = "w", type = "int", default = 360, min = 8, group = "layout", label = "A picture's width", help = "A picture's width." },
        { id = "h", type = "int", default = 270, min = 8, group = "layout", label = "A picture's height", help = "A picture's height." },
        { id = "gap", type = "int", default = 24, min = 0, group = "layout", label = "Gap", help = "The space between the pictures." },
        { id = "x", type = "int", group = "layout", label = "Left (none: centered)", help = "The pictures' left edge (none: centered)." },
        { id = "y", type = "int", default = 120, group = "layout", label = "Top", help = "The pictures' top." },
        { id = "differences", type = "list", by_level = true, group = "differences", label = "Differences ({ x, y, w, h } in the pictures' points)", help = "The differences: { x, y, w, h } in the pictures' own points." },
        { id = "side", type = "choice", choices = { "both", "a", "b" }, default = "both", group = "differences", label = "Found by a click on", help = "Where a click finds a difference: on both pictures, or only on a or b." },
        { id = "mark_color", type = "text", default = "red", group = "looks", label = "The marks' color", help = "The color a found difference is marked in." },
        { id = "show_areas", type = "bool", default = false, group = "looks", label = "The areas shown (for making)", help = "The differences' areas are drawn (while the puzzle is made)." },
        { id = "grades", type = "list", group = "score", label = "Grades ({ within_ms, misses_at_most, outcome }, the first that fits)", help = "Grades given as it is finished: { within_ms, misses_at_most, outcome }, the first that fits." },
        { id = "points", type = "int", default = 0, group = "score", label = "Points a difference", help = "Points for each difference found." },
        { id = "miss_points", type = "int", default = 0, group = "score", label = "Points lost a miss", help = "Points lost for each miss." },
        { id = "miss_sound", type = "sound", group = "play", label = "A miss's sound", help = "A sound played on a miss." },
        { id = "found_sound", type = "sound", group = "play", label = "A find's sound", help = "A sound played as a difference is found." },
    }),
    expand = function(o)
        local a = R.area
        local x0 = o.x or math.floor((a.w - (2 * o.w + o.gap)) / 2)
        local m = { parts = {
            { id = "left", x = x0, y = o.y, w = o.w, h = o.h, picture = o.picture_a, color = o.color_a, label = false },
            { id = "right", x = x0 + o.w + o.gap, y = o.y, w = o.w, h = o.h, picture = o.picture_b, color = o.color_b, label = false },
        } }
        local diffs = type(o.differences) == "table" and o.differences or {}
        for i, d in ipairs(diffs) do
            local x, y, w, h = d.x or d[1] or 0, d.y or d[2] or 0, d.w or d[3] or 30, d.h or d[4] or 30
            for _, side in ipairs({ "a", "b" }) do
                m.parts[#m.parts + 1] = { id = "diff:" .. side .. ":" .. i, x = x, y = y, w = w, h = h,
                    in_view = side == "a" and "left" or "right", look_kind = "match_mark", color = o.mark_color,
                    values = { found = false }, show_area = o.show_areas or nil }
            end
        end
        local found_by = o.side == "both" and "diff:*" or ("diff:" .. o.side .. ":*")
        m.takes = { { take = "press", parts = { "left", "right" } }, { take = "press", parts = found_by } }
        m.goals = { { kind = "match_reaches", part = "tally", name = "found", at_least = #diffs } }
        m.reset = { "values", "counters", "hand" }
        common_make(o, m)
        m.matching = { total = #diffs, side = o.side, grades = copy(o.grades), points = o.points, miss_points = o.miss_points,
            miss_sound = o.miss_sound, found_sound = o.found_sound, score_text = o.score_text, count_text = o.count_text }
        return m
    end,
    enter = function(p)
        local c = SET(p)
        init_readouts(p, c.total)
        K.on(p, "press", function(pp, _, id)
            if id == "left" or id == "right" then
                miss(pp)
                return
            end
            local n = type(id) == "string" and id:match("^diff:%a:(%d+)$")
            if not n or K.get(pp, "diff:a:" .. n, "found") then return end
            K.set(pp, "diff:a:" .. n, "found", true)
            K.set(pp, "diff:b:" .. n, "found", true)
            if c.found_sound then neo.sound(c.found_sound) end
            add_score(pp, c.points or 0)
            set_tally(pp, found_all(pp, "diff:a:*"), c.total)
        end)
        K.on(p, "solved", function(pp)
            local counts = K.rule_counts(pp)
            for _, g in ipairs(type(c.grades) == "table" and c.grades or {}) do
                if (g.within_ms == nil or counts.time_ms <= g.within_ms) and (g.misses_at_most == nil or counts.errors <= g.misses_at_most) then
                    if g.outcome ~= nil then K.run_outcome(pp, g.outcome) end
                    break
                end
            end
        end)
    end,
    reset = function(p) set_tally(p, 0, SET(p).total) end,
    match_dress = function(p, out)
        for _, raw in ipairs(out) do
            if type(raw.id) == "string" and raw.id:match("^diff:") and K.get(p, raw.id, "found") then raw.correct = true end
        end
    end,
})

-- ── pictures that pan, shared by hidden_objects and search ──────────────────
local function view_options()
    return {
        { id = "picture", type = "picture", group = "picture", label = "The picture", help = "The picture searched." },
        { id = "color", type = "text", default = "stone", group = "picture", label = "Its color (no picture)", help = "The picture's color, with no picture given." },
        { id = "size", type = "list", group = "picture", label = "The picture's size (w, h; larger than the view: it pans)", help = "The picture's size (w, h); larger than the view, it pans." },
        { id = "view", type = "list", group = "layout", label = "The view's box (x, y, w, h)", help = "The box the picture is seen in (x, y, w, h)." },
        { id = "zoom_max", type = "number", default = 1, min = 1, group = "picture", label = "Most zoom", help = "How far it may be zoomed in." },
        { id = "parallax", type = "list", group = "picture", label = "Layers moved with it ({ layer, factor })", help = "Layers moved with the picture as it pans, each by a factor: { layer, factor }." },
    }
end

-- The view part (`view`): the picture, panned when `size` is larger than the view; a click on it is a miss.
local function view_make(o, m, default_box)
    local v = type(o.view) == "table" and o.view or default_box
    local vx, vy, vw, vh = v[1] or v.x, v[2] or v.y, v[3] or v.w, v[4] or v.h
    local size = type(o.size) == "table" and o.size or nil
    local sw, sh = size and (size[1] or size.w), size and (size[2] or size.h)
    local pans = sw and sh and (sw > vw or sh > vh) or (o.zoom_max or 1) > 1
    local view = { id = "view", x = vx, y = vy, w = vw, h = vh, color = o.color, label = false }
    if pans then
        m.takes[#m.takes + 1] = { take = "pan", parts = "view", picture = o.picture, size = size and { sw, sh } or nil,
            zoom_max = o.zoom_max, parallax = o.parallax }
    else
        view.picture = o.picture
    end
    m.parts[#m.parts + 1] = view
    m.takes[#m.takes + 1] = { take = "press", parts = "view" }
    return vx, vy, vw, vh
end

-- ── hidden_objects ──────────────────────────────────────────────────────────
-- Objects (`object:ID`, in the picture's points) found by a click; the list (`name:N` for names, `word:N` for words
-- filled by the objects' letters) shows what is wanted. Collectibles (`collect = true`) are not listed and score a
-- bonus. With `list_size`, only so many are listed (and can be found) at once, the next taking a found one's place.
local function listed_objects(p)
    local c, s = SET(p), ST(p)
    local out = {}
    for _, id in ipairs(c.wanted) do
        if not K.get(p, "object:" .. id, "found") then out[#out + 1] = id end
    end
    s.open = {}
    local n = c.list_size > 0 and math.min(c.list_size, #out) or #out
    for i = 1, n do s.open[out[i]] = true end
    return out
end

local function hidden_list(p)
    local c, s = SET(p), ST(p)
    local left = listed_objects(p)
    if c.list == "names" then
        if c.list_size > 0 then
            for i = 1, c.list_size do
                local id = left[i]
                K.set(p, "name:" .. i, "label", id and c.names[id] or "")
            end
        end
    elseif c.list == "letters" then
        local have = {}
        for _, id in ipairs(c.wanted) do
            if K.get(p, "object:" .. id, "found") and c.letters[id] then
                for ch in tostring(c.letters[id]):upper():gmatch(".") do have[ch] = (have[ch] or 0) + 1 end
            end
        end
        for i, word in ipairs(c.words) do
            local shown = {}
            for ch in tostring(word):upper():gmatch(".") do
                if ch == " " then shown[#shown + 1] = " "
                elseif (have[ch] or 0) > 0 then
                    have[ch] = have[ch] - 1
                    shown[#shown + 1] = ch
                else shown[#shown + 1] = "_" end
            end
            K.set(p, "word:" .. i, "label", table.concat(shown))
        end
    end
    s.found = #c.wanted - #left
    set_tally(p, s.found, #c.wanted)
end

-- (For the solver: each object that can be clicked now, clicked; a scene larger than its view also dragged a half
-- view each way; and a wait.)
local function hidden_moves(p, targets)
    local out = K.solve_pairs(targets, { singles = true, skip = { "view" } })
    local x, y, w, h = K.solve_box("view")
    if x then
        local cx, cy = math.floor(x + w / 2), math.floor(y + h / 2)
        for _, d in ipairs({ { w / 2, 0 }, { -w / 2, 0 }, { 0, h / 2 }, { 0, -h / 2 } }) do
            out[#out + 1] = { string.format("drag puzzle:view %d %d", math.floor(cx - d[1]), math.floor(cy - d[2])) }
        end
    end
    return out
end

K.preset("hidden_objects", {
    solve_moves = hidden_moves,
    matching = true,
    about = "A picture, perhaps wider than its view, with objects to find from a list of names or letters.",
    player = "Pans the picture and clicks the objects listed; a click on anything else is a miss.",
    examples = { "a hidden object scene", "letters found to fill a word", "a panning picture with collectibles" },
    start = { title = "Find", show_objects = true, objects = { { id = "key", name = "Key", x = 40, y = 40 } } },
    schema = with_common((function()
        local list = view_options()
        local more = {
            { id = "objects", type = "list", by_level = true, group = "objects", label = "Objects ({ id, name, x, y, w, h, picture, color, letter, points, collect })", help = "The objects: { id, name, x, y, w, h, picture, color, letter, points, collect }." },
            { id = "show_objects", type = "bool", default = false, group = "objects", label = "Objects with no picture shown (for making)", help = "Objects with no picture are drawn (while the puzzle is made)." },
            { id = "found_look", type = "choice", choices = { "remove", "mark" }, default = "remove", group = "objects", label = "A found object", help = "remove: a found object is taken away; mark: it is marked." },
            { id = "list", type = "choice", choices = { "names", "letters", "none" }, default = "names", group = "list", label = "The list", help = "names: the list names the objects; letters: it shows the letters the objects fill in; none: no list." },
            { id = "list_size", type = "int", default = 0, min = 0, by_level = true, group = "list", label = "Listed at once (0: all)", help = "How many objects are listed at once (0: all)." },
            { id = "words", type = "list", group = "list", label = "Words the letters fill (letters)", help = "The words the found objects' letters fill in (list letters)." },
            { id = "list_box", type = "list", group = "layout", label = "The list's box (x, y, w, h)", help = "The list's box (x, y, w, h)." },
            { id = "list_columns", type = "int", default = 4, min = 1, group = "layout", label = "The list's columns", help = "How many columns the list has." },
            { id = "points", type = "int", default = 100, group = "score", label = "Points an object", help = "Points for each object found." },
            { id = "bonus", type = "int", default = 50, group = "score", label = "Points a collectible", help = "Points for each collectible found." },
            { id = "time_bonus", type = "int", default = 0, group = "score", label = "Points a second left, as it is finished", help = "Points for each second left as it is finished." },
            { id = "miss_points", type = "int", default = 0, group = "score", label = "Points lost a miss", help = "Points lost for each miss." },
            { id = "miss_sound", type = "sound", group = "play", label = "A miss's sound", help = "A sound played on a miss." },
            { id = "found_sound", type = "sound", group = "play", label = "A find's sound", help = "A sound played as an object is found." },
        }
        for _, o in ipairs(more) do list[#list + 1] = o end
        return list
    end)(), { score = true }),
    expand = function(o)
        local a = R.area
        local m = { parts = {}, takes = {} }
        local vx, vy, vw, vh = view_make(o, m, { 40, 90, a.w - 80, a.h - 260 })
        local wanted, names, letters = {}, {}, {}
        local objects = type(o.objects) == "table" and o.objects or {}
        for i, ob in ipairs(objects) do
            local id = tostring(ob.id or i)
            m.parts[#m.parts + 1] = { id = "object:" .. id, x = ob.x or 0, y = ob.y or 0, w = ob.w or 40, h = ob.h or 40,
                in_view = "view", picture = ob.picture, frame = ob.frame,
                color = ob.color or (o.show_objects and not ob.picture and "brass" or nil),
                label = (o.show_objects and not ob.picture) and (ob.name or id) or false, values = { found = false } }
            if not ob.collect then
                wanted[#wanted + 1] = id
                names[id] = ob.name or id
                letters[id] = ob.letter
            end
        end
        m.takes[#m.takes + 1] = { take = "press", parts = "object:*" }
        local lb = type(o.list_box) == "table" and o.list_box or { vx, vy + vh + 12, vw, a.h - (vy + vh + 12) - 56 }
        local lx, ly, lw = lb[1] or lb.x, lb[2] or lb.y, lb[3] or lb.w
        local cols = math.max(1, o.list_columns)
        local cw = math.floor(lw / cols)
        if o.list == "names" then
            local n = o.list_size > 0 and o.list_size or #wanted
            for i = 1, n do
                local r, col = math.floor((i - 1) / cols), (i - 1) % cols
                local part = readout("name:" .. i, lx + col * cw, ly + r * 28, cw - 8, 24)
                if o.list_size == 0 then
                    part.label = names[wanted[i]]
                    part.entry_of = wanted[i]
                end
                m.parts[#m.parts + 1] = part
            end
        elseif o.list == "letters" then
            for i in ipairs(type(o.words) == "table" and o.words or {}) do
                m.parts[#m.parts + 1] = readout("word:" .. i, lx, ly + (i - 1) * 28, lw, 24)
            end
        end
        m.goals = { { kind = "match_reaches", part = "tally", name = "found", at_least = #wanted } }
        m.reset = { "values", "counters", "hand" }
        common_make(o, m)
        local collect = {}
        for i, ob in ipairs(objects) do if ob.collect then collect[tostring(ob.id or i)] = true end end
        local points = {}
        for i, ob in ipairs(objects) do points[tostring(ob.id or i)] = ob.points end
        m.matching = { wanted = wanted, names = names, letters = letters, collect = collect, obj_points = points,
            list = o.list, list_size = o.list_size, words = copy(o.words) or {}, found_look = o.found_look,
            points = o.points, bonus = o.bonus, time_bonus = o.time_bonus, time_ms = o.time_ms, miss_points = o.miss_points,
            miss_sound = o.miss_sound, found_sound = o.found_sound, score_text = o.score_text, count_text = o.count_text }
        return m
    end,
    enter = function(p)
        local c = SET(p)
        init_readouts(p, #c.wanted)
        hidden_list(p)
        K.on(p, "press", function(pp, _, id)
            if id == "view" then
                miss(pp)
                return
            end
            local oid = type(id) == "string" and id:match("^object:(.+)$")
            if not oid or K.get(pp, id, "found") then return end
            if not c.collect[oid] and not ST(pp).open[oid] then
                miss(pp)
                return
            end
            K.set(pp, id, "found", true)
            if c.found_sound then neo.sound(c.found_sound) end
            add_score(pp, c.collect[oid] and c.bonus or (c.obj_points[oid] or c.points))
            hidden_list(pp)
        end)
        K.on(p, "solved", function(pp)
            if (c.time_bonus or 0) > 0 and (c.time_ms or 0) > 0 then
                local left = math.max(0, c.time_ms - K.rule_counts(pp).time_ms)
                add_score(pp, math.floor(left / 1000) * c.time_bonus)
            end
        end)
    end,
    reset = function(p) hidden_list(p) end,
    match_dress = function(p, out)
        local c, s = SET(p), ST(p)
        for _, raw in ipairs(out) do
            local oid = type(raw.id) == "string" and raw.id:match("^object:(.+)$")
            if oid then
                if K.get(p, raw.id, "found") then
                    if c.found_look == "remove" then raw.hidden = true else
                        raw.correct = true
                        raw.act = nil
                    end
                elseif not c.collect[oid] and not s.open[oid] then
                    raw.act = nil
                end
            elseif raw.entry_of and K.get(p, "object:" .. raw.entry_of, "found") then
                raw.correct = true
            end
        end
    end,
})

-- ── search ──────────────────────────────────────────────────────────────────
-- Zones (`zone:ID`, in the picture's points) found by a click: each may set flags or run an outcome, need an item
-- held (`needs`), be dug (`dig`: dug once, its `pressed` look; `lose`: digging there loses), and count toward the goal
-- (`find`, default true). Beside them: a nearness `detector` (its value `near`, 0 to 100, beeping faster as the
-- pointer nears a zone still to find), a `lens` showing a second picture where it lies, a dig limit, and a
-- comparison file (`file`, `prev`, `next`, `choose`, beside `reference`): the file that matches is chosen.
local function search_tally(p)
    local c = SET(p)
    local n, dug = 0, 0
    for _, id in ipairs(c.finds) do if K.get(p, "zone:" .. id, "found") then n = n + 1 end end
    for _, id in ipairs(c.zones) do if K.get(p, "zone:" .. id, "dug") then dug = dug + 1 end end
    set_tally(p, n, c.need)
    K.set(p, "tally", "dug", dug)
    if c.digs > 0 then K.set(p, "digs", "label", fmt(c.digs_text, { left = math.max(0, c.digs - dug), digs = c.digs })) end
end

local function show_file(p)
    local c, s = SET(p), ST(p)
    local f = c.files[s.file or 1]
    if not f then return end
    K.set(p, "file", "shown", f.id)
    K.set(p, "file", "label", f.label or (f.picture and "" or f.id))
end

-- A zone clicked (or acted on where the figure stands): dug, lost, or found and its outcome run.
local function zone_press(pp, id, zid)
    local c = SET(pp)
    if c.dig[zid] then
        if K.get(pp, id, "dug") then return end
        K.set(pp, id, "dug", true)
        pp.press(id)
    end
    if c.loses[zid] then
        search_tally(pp)
        local o = c.lose_outcome
        K.lose(pp, o ~= nil and o ~= "reset" and function(q) K.run_outcome(q, o) end or nil)
        return
    end
    if K.get(pp, id, "found") then return end
    K.set(pp, id, "found", true)
    if c.found_sound then neo.sound(c.found_sound) end
    add_score(pp, c.points or 0)
    if c.outcomes[zid] ~= nil then K.run_outcome(pp, c.outcomes[zid]) end
    search_tally(pp)
end

K.preset("search", {
    matching = true,
    about = "A picture searched for zones: found by a click, dug, sensed by a detector (from the pointer or a walked figure), seen through a lens, or a file compared with a reference.",
    player = "Searches the picture (walking a figure, watching the detector) and clicks or digs where something is.",
    examples = { "a metal detector over the ground", "treasure dug with a limited number of digs",
        "two charts compared through a lens", "prints compared with a file" },
    start = { title = "Search", show_zones = true, zones = { { id = "chest", x = 300, y = 200 } } },
    schema = with_common((function()
        local list = view_options()
        local more = {
            { id = "zones", type = "list", by_level = true, group = "zones", label = "Zones ({ id, x, y, w, h, find, flag, say, outcome, needs, dig, lose, detect, label, color, picture })", help = "The zones: { id, x, y, w, h, find, flag, say, outcome, needs, dig, lose, detect, label, color, picture }." },
            { id = "show_zones", type = "bool", default = false, group = "zones", label = "Zones shown (for making)", help = "The zones are drawn (while the puzzle is made)." },
            { id = "find", type = "int", default = 0, min = 0, by_level = true, group = "goal", label = "Zones to find (0: all that count)", help = "How many zones must be found (0: every one that counts)." },
            { id = "digs", type = "int", default = 0, min = 0, by_level = true, group = "dig", label = "Digs allowed (0: any)", help = "How many digs are allowed (0: any number)." },
            { id = "digs_text", type = "text", default = "Digs left: {left}", group = "dig", label = "The digs' words", help = "The words the digs are shown with." },
            { id = "dug_color", type = "text", default = "night", group = "dig", label = "A dug zone's color", help = "The color a dug zone shows." },
            { id = "detector", type = "bool", default = false, group = "detector", label = "A nearness detector", help = "A detector beeps faster the nearer it comes to a zone." },
            { id = "detector_radius", type = "int", default = 200, min = 1, group = "detector", label = "It reaches (points)", help = "How far off the detector starts to beep." },
            { id = "detector_sound", type = "sound", group = "detector", label = "Its beep", help = "The detector's beep." },
            { id = "beep_ms", type = "int", default = 1200, min = 50, group = "detector", label = "Time between beeps far off (ms)", help = "The time between beeps when far off." },
            { id = "detector_box", type = "list", group = "layout", label = "The detector's box (x, y, w, h)", help = "The detector's box (x, y, w, h)." },
            { id = "detector_from", type = "text", default = "pointer", group = "detector", label = "Nearness measured from (pointer, or a part)",
                help = "pointer, or the id of a part that moves (the walked figure, a dragged tool, an arcade actor): the detector reads from its middle." },
            { id = "figure", type = "list", group = "figure", label = "A walked figure ({ x, y, w, h, color, picture, label })",
                help = "A figure on the picture (the part figure, values x and y in the picture's points) walked by the arrow keys and the walk buttons; the detector then reads from it." },
            { id = "walk_step", type = "int", default = 20, min = 1, group = "figure", label = "A step (points)", help = "How far a walk button moves the figure." },
            { id = "walk_buttons", type = "bool", default = true, group = "figure", label = "Walk buttons shown (walk:left, walk:up, walk:down, walk:right)", help = "The walk buttons are shown (walk:left, walk:up, walk:down, walk:right)." },
            { id = "act_label", type = "text", default = "Here", group = "figure", label = "The button that acts where the figure stands",
                help = "The part walk:act (and the space key): the zone under the figure's middle is found or dug, as by a click; nothing there is a miss." },
            { id = "lens", type = "picture", group = "lens", label = "The picture the lens shows", help = "The picture the lens shows under it." },
            { id = "lens_size", type = "int", default = 120, min = 8, group = "lens", label = "The lens's size", help = "The lens's size." },
            { id = "files", type = "list", group = "compare", label = "Files to compare ({ id, label, picture })", help = "The files to compare: { id, label, picture }." },
            { id = "reference", type = "list", group = "compare", label = "What they are compared with ({ label, picture })", help = "What the files are compared with: { label, picture }." },
            { id = "answer", type = "text", group = "compare", label = "The file that matches", help = "The id of the file that matches." },
            { id = "compare_box", type = "list", group = "layout", label = "The comparison's box (x, y, w, h)", help = "The comparison's box (x, y, w, h)." },
            { id = "choose_label", type = "text", default = "Compare", group = "compare", label = "The choosing button's words", help = "The words on the button that chooses a file." },
            { id = "miss_points", type = "int", default = 0, group = "score", label = "Points lost a miss", help = "Points lost for each miss." },
            { id = "points", type = "int", default = 0, group = "score", label = "Points a zone found", help = "Points for each zone found." },
            { id = "miss_sound", type = "sound", group = "play", label = "A miss's sound", help = "A sound played on a miss." },
            { id = "found_sound", type = "sound", group = "play", label = "A find's sound", help = "A sound played as a zone is found." },
        }
        for _, o in ipairs(more) do list[#list + 1] = o end
        return list
    end)()),
    expand = function(o)
        local a = R.area
        local m = { parts = {}, takes = {} }
        local files = type(o.files) == "table" and #o.files > 0 and entries(o.files) or nil
        local zones = type(o.zones) == "table" and o.zones or {}
        local has_view = o.picture ~= nil or #zones > 0 or o.size ~= nil or not files
        local zone_ids, finds, outcomes, dig, loses = {}, {}, {}, {}, {}
        if has_view then
            local default_box = files and { 40, 90, math.floor(a.w / 2) - 60, a.h - 200 } or { 40, 90, a.w - 80, a.h - 200 }
            view_make(o, m, default_box)
            for i, z in ipairs(zones) do
                local id = tostring(z.id or i)
                zone_ids[#zone_ids + 1] = id
                if z.find ~= false and not z.lose then finds[#finds + 1] = id end
                local out = z.outcome
                if out == nil and (z.flag or z.say) then out = { flag = z.flag, say = z.say } end
                outcomes[id] = out
                dig[id] = z.dig == true
                loses[id] = z.lose == true
                m.parts[#m.parts + 1] = { id = "zone:" .. id, x = z.x or 0, y = z.y or 0, w = z.w or 40, h = z.h or 40,
                    in_view = "view", picture = z.picture, label = (o.show_zones or z.label) and (z.label or id) or false,
                    color = z.color or (o.show_zones and { 255, 255, 0, 60 } or nil), values = { found = false, dug = false },
                    looks = { pressed = { color = o.dug_color } } }
                m.takes[#m.takes + 1] = { take = "press", parts = "zone:" .. id, needs = z.needs }
            end
            if o.lens then
                m.parts[#m.parts + 1] = { id = "lens", x = 0, y = 0, w = o.lens_size, h = o.lens_size, at_pointer = "view",
                    look_kind = "match_lens", lens_picture = o.lens }
            end
            if o.detector then
                local d = type(o.detector_box) == "table" and o.detector_box or { 40, 56, 200, 22 }
                m.parts[#m.parts + 1] = { id = "detector", x = d[1], y = d[2], w = d[3], h = d[4], look_kind = "match_meter",
                    values = { near = 0 } }
            end
            if o.digs > 0 then m.parts[#m.parts + 1] = readout("digs", a.w - 230, 112, 210, 24) end
            if type(o.figure) == "table" then
                local f = o.figure
                local fw, fh = f.w or 32, f.h or 32
                m.parts[#m.parts + 1] = { id = "figure", x = f.x or 0, y = f.y or 0, w = fw, h = fh, in_view = "view",
                    by_values = true, color = f.color or "brass", picture = f.picture, label = f.label or false,
                    values = { x = f.x or 0, y = f.y or 0 } }
                local vb = type(o.view) == "table" and o.view or { 40, 90, a.w - 80, a.h - 200 }
                local vx, vy, vh = vb[1] or vb.x, vb[2] or vb.y, vb[4] or vb.h
                local bx, by = vx, vy + vh + 8
                local acts = { "left", "up", "down", "right", "act" }
                local keys = { left = "left", up = "up", down = "down", right = "right", act = "space" }
                local marks = { left = "<", up = "^", down = "v", right = ">", act = o.act_label }
                for i, d in ipairs(acts) do
                    local part = { id = "walk:" .. d, x = bx + (i - 1) * 60, y = by, w = d == "act" and 96 or 56, h = 32,
                        look_kind = "button_face", label = marks[d] }
                    if not o.walk_buttons and d ~= "act" then part.hidden = true end
                    m.parts[#m.parts + 1] = part
                    m.takes[#m.takes + 1] = { take = "key", parts = "walk:" .. d, keys = { [keys[d]] = "press" } }
                end
                m.takes[#m.takes + 1] = { take = "press", parts = "walk:*" }
            end
        end
        local need = o.find > 0 and math.min(o.find, #finds) or #finds
        m.goals = {}
        if #finds > 0 then m.goals[#m.goals + 1] = { kind = "match_reaches", part = "tally", name = "found", at_least = need } end
        if files then
            local b = type(o.compare_box) == "table" and o.compare_box or (has_view and { math.floor(a.w / 2) + 20, 90, math.floor(a.w / 2) - 60, a.h - 200 } or { 40, 90, a.w - 80, a.h - 200 })
            local bx, by, bw, bh = b[1], b[2], b[3], b[4]
            local half = math.floor((bw - 12) / 2)
            local ref = type(o.reference) == "table" and o.reference or {}
            m.parts[#m.parts + 1] = { id = "reference", x = bx, y = by, w = half, h = bh - 50, picture = ref.picture,
                color = "stone", label = ref.label or false }
            local by_shown = {}
            for _, f in ipairs(files) do
                local label = f.label
                if label == nil then label = f.picture and false or f.id end
                by_shown[f.id] = { picture = f.picture, label = label }
            end
            m.parts[#m.parts + 1] = { id = "file", x = bx + half + 12, y = by, w = half, h = bh - 50, color = "stone",
                looks = { by_shown = by_shown } }
            m.parts[#m.parts + 1] = { id = "prev", x = bx + half + 12, y = by + bh - 40, w = 48, h = 36, look_kind = "button_face", label = "<" }
            m.parts[#m.parts + 1] = { id = "next", x = bx + bw - 48, y = by + bh - 40, w = 48, h = 36, look_kind = "button_face", label = ">" }
            m.parts[#m.parts + 1] = { id = "choose", x = bx + half + 68, y = by + bh - 40, w = half - 124, h = 36, look_kind = "button_face",
                label = o.choose_label }
            m.takes[#m.takes + 1] = { take = "press", parts = { "prev", "next", "choose" } }
            m.goals[#m.goals + 1] = { kind = "values", parts = { file = o.answer }, name = "chosen" }
        end
        local whens
        if o.digs > 0 then whens = { kind = "match_reaches", part = "tally", name = "dug", at_least = o.digs } end
        m.reset = { "values", "counters", "hand", "parts" }
        common_make(o, m, whens)
        local fl = {}
        for i, f in ipairs(files or {}) do fl[i] = { id = f.id, label = f.label, picture = f.picture } end
        local boxes, needs = {}, {}
        for i, z in ipairs(zones) do
            local id = tostring(z.id or i)
            boxes[id] = { z.x or 0, z.y or 0, z.w or 40, z.h or 40 }
            needs[id] = z.needs
        end
        local fig = type(o.figure) == "table" and o.figure or nil
        local size = type(o.size) == "table" and o.size or nil
        local vb = type(o.view) == "table" and o.view or nil
        m.matching = { zones = zone_ids, finds = finds, need = need, outcomes = outcomes, dig = dig, loses = loses,
            digs = o.digs, digs_text = o.digs_text, detector = o.detector, radius = o.detector_radius,
            detector_sound = o.detector_sound, beep_ms = o.beep_ms, files = fl, answer = o.answer, points = o.points,
            miss_points = o.miss_points, miss_sound = o.miss_sound, found_sound = o.found_sound,
            lose_outcome = copy(o.lose_outcome), score_text = o.score_text, count_text = o.count_text,
            boxes = boxes, needs = needs,
            detector_from = (o.detector_from ~= "pointer" and o.detector_from) or (fig and "figure") or "pointer",
            figure = fig and { w = fig.w or 32, h = fig.h or 32 } or nil, walk_step = o.walk_step,
            area = { size and (size[1] or size.w) or (vb and (vb[3] or vb.w)) or (a.w - 80),
                size and (size[2] or size.h) or (vb and (vb[4] or vb.h)) or (a.h - 200) } }
        return m
    end,
    enter = function(p)
        local c, s = SET(p), ST(p)
        init_readouts(p, c.need)
        s.file = 1
        if #c.files > 0 then show_file(p) end
        search_tally(p)
        K.on(p, "press", function(pp, _, id)
            if id == "view" then
                miss(pp)
                return
            end
            if id == "prev" or id == "next" then
                local n = #c.files
                ST(pp).file = ((ST(pp).file or 1) - 1 + (id == "next" and 1 or -1)) % n + 1
                show_file(pp)
                return
            end
            if id == "choose" then
                local f = c.files[ST(pp).file or 1]
                if f and f.id == c.answer then K.set(pp, "file", "chosen", f.id) else K.wrong(pp) end
                return
            end
            local walk = type(id) == "string" and id:match("^walk:(.+)$")
            if walk and c.figure then
                if walk == "act" then
                    local fx = (tonumber(K.get(pp, "figure", "x")) or 0) + c.figure.w / 2
                    local fy = (tonumber(K.get(pp, "figure", "y")) or 0) + c.figure.h / 2
                    for _, z in ipairs(c.zones) do
                        local bx = c.boxes[z]
                        if fx >= bx[1] and fy >= bx[2] and fx < bx[1] + bx[3] and fy < bx[2] + bx[4]
                            and (not c.needs[z] or K.take_gate(pp, "zone:" .. z, { needs = c.needs[z] })) then
                            zone_press(pp, "zone:" .. z, z)
                            return
                        end
                    end
                    miss(pp)
                    return
                end
                local dx = ({ left = -1, right = 1 })[walk] or 0
                local dy = ({ up = -1, down = 1 })[walk] or 0
                local st = c.walk_step
                local x = (tonumber(K.get(pp, "figure", "x")) or 0) + dx * st
                local y = (tonumber(K.get(pp, "figure", "y")) or 0) + dy * st
                K.set(pp, "figure", "x", math.max(0, math.min(c.area[1] - c.figure.w, x)))
                K.set(pp, "figure", "y", math.max(0, math.min(c.area[2] - c.figure.h, y)))
                return
            end
            local zid = type(id) == "string" and id:match("^zone:(.+)$")
            if not zid then return end
            zone_press(pp, id, zid)
        end)
    end,
    tick = function(p, ms)
        local c, s = SET(p), ST(p)
        if not c.detector then return end
        local ox, oy = p.pointer.x, p.pointer.y
        if c.detector_from ~= "pointer" then
            local part = p.by_id and p.by_id[c.detector_from]
            if not part or part.hidden then
                K.set(p, "detector", "near", 0)
                return
            end
            ox, oy = part.x + part.w / 2, part.y + part.h / 2
            if part.poly then ox, oy = (part.poly[1] + part.poly[3]) / 2, (part.poly[2] + part.poly[6]) / 2 end
        end
        local best
        for _, zid in ipairs(c.finds) do
            local part = p.by_id and p.by_id["zone:" .. zid]
            if part and not K.get(p, "zone:" .. zid, "found") then
                local x, y = part.x + part.w / 2, part.y + part.h / 2
                if part.poly then x, y = (part.poly[1] + part.poly[3]) / 2, (part.poly[2] + part.poly[6]) / 2 end
                local d = math.sqrt((ox - x) ^ 2 + (oy - y) ^ 2)
                if not best or d < best then best = d end
            end
        end
        local near = best and math.max(0, math.floor(100 * (1 - best / c.radius) + 0.5)) or 0
        K.set(p, "detector", "near", near)
        if near > 0 and c.detector_sound then
            s.beep = (s.beep or 0) - ms
            if s.beep <= 0 then
                neo.sound(c.detector_sound)
                s.beep = math.max(80, c.beep_ms * (100 - near) / 100)
            end
        end
    end,
    reset = function(p)
        ST(p).file = 1
        if #SET(p).files > 0 then show_file(p) end
        search_tally(p)
    end,
    match_dress = function(p, out)
        for _, raw in ipairs(out) do
            if type(raw.id) == "string" and raw.id:match("^zone:") and K.get(p, raw.id, "found") then raw.correct = true end
        end
    end,
})
end
