-- Part of the Krolmeister Project (2019-2026).
-- ── presets: arranging ───────────────────────────────────────────────────────
-- Seven presets over the base:
--   zones     pieces put into zones: recipes, one piece a zone, sorting into bins, overlapping bins, zones in order
--             by a value, groups judged on their own, sources, tools, a trash, a clue log, pages, a belt, and an
--             outcome per arrangement
--   balance   pans, trays or platforms weighed against each other or against targets; the odd one found by weighing
--   levels    bars set by arrows, clicks, drags, holding or switches, judged by a test (right, close, a results row)
--   sums      values in groups (rows, columns, groups of parts) reaching totals: pieces placed, values set, or cells
--             opened and shut
--   strands   beads strung from bins onto strands to match designs
--   pouring   containers of set sizes poured into each other, filled from taps, emptied into a drain
--   stacks    pieces moved one at a time between stacks under a rule, by hand or by a crane
-- Every preset takes the rule keys (check, goals, answers, lose, progress, reset, wrong_on), more structures, takes,
-- effects and runners, and `keep` (the arrangement kept on leaving and found again on opening).
do
local K = R.kit

-- ── shared pieces ───────────────────────────────────────────────────────────
local function copy(t)
    local out = {}
    for k, v in pairs(type(t) == "table" and t or {}) do out[k] = v end
    return out
end

local function as_list(v)
    if v == nil then return {} end
    if type(v) == "table" then return v end
    return { v }
end

local function concat(a, b)
    local out = {}
    for _, x in ipairs(as_list(a)) do out[#out + 1] = x end
    for _, x in ipairs(as_list(b)) do out[#out + 1] = x end
    return out
end

local function has(list, x)
    for _, v in ipairs(as_list(list)) do
        if v == x or (v ~= nil and x ~= nil and tostring(v) == tostring(x)) then return true end
    end
    return false
end

local function area() return R.area or { w = 800, h = 520 } end
local function A(p) return p.kit and p.kit.arrange end
local function round(v) return math.floor(v * 1000 + 0.5) / 1000 end

-- A box from { x, y, w, h }, { rect = { x, y, w, h } } or { x, y, w, h } by position, with defaults.
local function box(t, x, y, w, h)
    t = type(t) == "table" and t or {}
    local r = type(t.rect) == "table" and t.rect or t
    return r.x or r[1] or x, r.y or r[2] or y, r.w or r[3] or w, r.h or r[4] or h
end

-- Boxes for a list of things: those with no place of their own in a row across the middle at `y`.
local function in_row(list, y, w, h, gap)
    local n = 0
    for _, t in ipairs(list) do if type(t) ~= "table" or (t.x == nil and t.rect == nil) then n = n + 1 end end
    local x0 = math.floor((area().w - (n * w + math.max(0, n - 1) * gap)) / 2)
    local out, k = {}, 0
    for i, t in ipairs(list) do
        if type(t) ~= "table" or (t.x == nil and t.rect == nil) then
            local own = type(t) == "table" and t or {}
            out[i] = { x = x0 + k * (w + gap), y = own.y or y, w = own.w or w, h = own.h or h }
            k = k + 1
        else
            local bx, by, bw, bh = box(t, 0, y, w, h)
            out[i] = { x = bx, y = by, w = bw, h = bh }
        end
    end
    return out
end

-- Pieces as data: a kind's name alone, or { id, kind, value, size, color, label, ... } (an id given where none is).
-- What the presets read beside B2's fields (weight, item, needs, page) is kept apart in `facts`.
local PIECE_KEYS = { "id", "kind", "value", "size", "color", "label", "angle", "count", "looks", "picture", "frame",
    "w", "h", "at", "groups", "layer", "sounds", "warp", "values" }
local function piece_list(list, prefix)
    local out, facts = {}, {}
    for i, s in ipairs(as_list(list)) do
        local t = type(s) == "table" and s or { kind = tostring(s) }
        local c = {}
        for _, k in ipairs(PIECE_KEYS) do c[k] = t[k] end
        c.id = c.id or ((prefix or "piece") .. ":" .. i)
        out[i] = c
        facts[c.id] = { weight = t.weight, item = t.item, needs = t.needs, page = t.page }
    end
    return out, facts
end

-- A source of copies for a structure's `sources`: its copies are "copy:SOURCE", then "copy:SOURCE:N".
local function source_spec(s, i)
    local id = s.id or ("source:" .. i)
    local piece = copy(type(s.piece) == "table" and s.piece or {})
    piece.id = "copy:" .. id
    piece.kind = piece.kind or s.kind
    piece.color = piece.color or s.color
    if piece.label == nil then piece.label = s.piece_label end
    return { id = id, kind = s.kind, count = s.count or "infinite", x = s.x, y = s.y, w = s.w or 56, h = s.h or 56,
        color = s.color, label = s.label, page = s.page, piece = piece }
end

-- The source a copy came from, among the sources named.
local function source_of(sources, id)
    for _, src in ipairs(sources or {}) do
        local pre = "copy:" .. src
        if id == pre or id:sub(1, #pre + 1) == pre .. ":" then return src end
    end
    return nil
end

-- A part that is not disabled (finished groups are disabled so that their pieces stay).
local NOT_DISABLED = { none = { { part = "self", state = "disabled" } } }

-- Takes that move pieces: a click picks one up and a click on a place puts it down ("click"), or a drag carries it
-- ("drag"), or both. A piece with `needs` moves only while that is held; a source with `needs` gives copies only
-- then (a scoop for sugar).
local function move_takes(ids, needs_of, sources, drop_on, how)
    local groups, order = {}, {}
    for _, id in ipairs(ids) do
        local n = needs_of[id] or ""
        if not groups[n] then
            groups[n] = {}
            order[#order + 1] = n
        end
        table.insert(groups[n], id)
    end
    if not groups[""] then
        groups[""] = {}
        order[#order + 1] = ""
    end
    table.insert(groups[""], "copy:*")
    local out = {}
    for _, n in ipairs(order) do
        local need = n ~= "" and n or nil
        if how ~= "drag" then out[#out + 1] = { take = "pick", parts = groups[n], needs = need, when = NOT_DISABLED } end
        if how ~= "click" then
            out[#out + 1] = { take = "drag", parts = groups[n], snap_to = "places", ["return"] = "last", needs = need,
                when = NOT_DISABLED }
        end
    end
    local by_need = {}
    for _, s in ipairs(sources or {}) do
        local n = s.needs or ""
        by_need[n] = by_need[n] or {}
        table.insert(by_need[n], s.id)
    end
    local needs = {}
    for n in pairs(by_need) do needs[#needs + 1] = n end
    table.sort(needs)
    for _, n in ipairs(needs) do
        out[#out + 1] = { take = "pick", parts = by_need[n], from = "source", needs = n ~= "" and n or nil }
    end
    if #as_list(drop_on) > 0 then out[#out + 1] = { take = "drop", parts = drop_on, when = NOT_DISABLED } end
    return out
end

-- ── the rule keys every arranging preset takes ──────────────────────────────
local function rule_options(check)
    return {
        { id = "check", type = "text", group = "Rules", label = "Judged: every_change, try, full, on:EVENT (default " .. check .. ")" },
        { id = "goals", type = "list", group = "Rules", label = "Goals in place of the preset's" },
        { id = "answers", type = "list", group = "Rules", label = "More answers (id, goals, outcome)" },
        { id = "lose", type = "list", group = "Rules", label = "Losing (tries, moves, errors, time_ms, when, outcome)" },
        { id = "progress", type = "list", group = "Rules", label = "Progress (show, of, on)" },
        { id = "reset", type = "list", group = "Rules", label = "What a reset clears (parts, values, hand, counters)" },
        { id = "wrong_on", type = "list", group = "Rules", label = "Events counted as wrong tries" },
        { id = "keep", type = "bool", default = false, group = "Rules", label = "Kept as it is on leaving" },
        { id = "structures", type = "list", group = "More", label = "More structures" },
        { id = "takes", type = "list", group = "More", label = "More takes" },
        { id = "effects", type = "list", group = "More", label = "More effects" },
        { id = "runners", type = "list", group = "More", label = "Runners" },
    }
end

local function schema(own, check)
    local out = {}
    for _, o in ipairs(own) do out[#out + 1] = o end
    for _, o in ipairs(rule_options(check)) do out[#out + 1] = o end
    return out
end

-- The rule keys and the base lists joined into a preset's `make` definition: the maker's goals replace the preset's;
-- the maker's answers, structures, takes, effects and runners come after the preset's.
local function with_rules(o, m, goals, answers, check)
    m.goals = o.goals or goals
    m.answers = concat(answers, o.answers)
    if #m.answers == 0 then m.answers = nil end
    m.check = o.check or check
    m.lose, m.progress, m.reset, m.wrong_on = o.lose, o.progress, o.reset, o.wrong_on
    m.structures = concat(m.structures, o.structures)
    m.takes = concat(m.takes, o.takes)
    m.effects = concat(m.effects, o.effects)
    m.runners = concat(m.runners, o.runners)
    m.arrange = m.arrange or {}
    m.arrange.keep = o.keep
    return m
end

-- ── values read the same way by every preset ────────────────────────────────
local function kind_of(p, id) return K.get(p, id, "kind") end

local function weight_of(p, id)
    return tonumber(K.get(p, id, "weight")) or tonumber(K.get(p, id, "value")) or 0
end

-- Whether a piece meets a rule: `sort` (kinds or ids it may be) and `match` ({ name, value } or { name, min, max },
-- or a list of them).
local function fits(p, piece, rule)
    if rule.sort ~= nil and not (has(rule.sort, kind_of(p, piece)) or has(rule.sort, piece)) then return false end
    if type(rule.match) == "table" then
        local list = rule.match.name ~= nil and { rule.match } or rule.match
        for _, mt in ipairs(list) do
            local v = K.get(p, piece, mt.name or "value")
            if mt.value ~= nil and tostring(v) ~= tostring(mt.value) then return false end
            if mt.min ~= nil and not (tonumber(v) and tonumber(v) >= mt.min) then return false end
            if mt.max ~= nil and not (tonumber(v) and tonumber(v) <= mt.max) then return false end
        end
    end
    return true
end

-- The kinds in a place, with those used up there (consumed) counted too.
local function tally(p, place)
    local a = A(p)
    local counts = {}
    for _, piece in ipairs(K.contents(p, place)) do
        local k = tostring(kind_of(p, piece) or "?")
        counts[k] = (counts[k] or 0) + 1
    end
    for k, n in pairs(a and a.used[place] or {}) do counts[k] = (counts[k] or 0) + n end
    return counts
end

-- Whether a zone holds what it should: its `recipe` exactly ({ kind = count }), its one `piece` (an id or a kind),
-- its `pieces` (ids or kinds, in any order), and every piece in it meets its `sort` and `match`; a zone that sorts is
-- right only once every piece of `ctx.pieces` that it takes lies in a zone of `ctx.zones` that takes it.
local counted
local function zone_right(p, z, ctx)
    local inside = K.contents(p, z.place)
    if type(z.recipe) == "table" then
        local counts = tally(p, z.place)
        for k, n in pairs(z.recipe) do if (counts[tostring(k)] or 0) ~= n then return false end end
        for k in pairs(counts) do if z.recipe[k] == nil then return false end end
    end
    if z.piece ~= nil then
        if #inside ~= 1 or not (inside[1] == z.piece or tostring(kind_of(p, inside[1])) == tostring(z.piece)) then return false end
    end
    if type(z.pieces) == "table" then
        if #inside ~= #z.pieces then return false end
        local left = {}
        for i, x in ipairs(inside) do left[i] = x end
        for _, want in ipairs(z.pieces) do
            local found
            for i, x in ipairs(left) do
                if x == want or tostring(kind_of(p, x)) == tostring(want) then found = i break end
            end
            if not found then return false end
            table.remove(left, found)
        end
    end
    if z.sort ~= nil or z.match ~= nil then
        for _, piece in ipairs(inside) do if not fits(p, piece, z) then return false end end
        if type(ctx) == "table" then
            for _, piece in ipairs(ctx.pieces or {}) do
                if counted(p, piece) and fits(p, piece, z) then
                    local home = false
                    for _, other in ipairs(ctx.zones or {}) do
                        if (other.sort ~= nil or other.match ~= nil) and K.where(p, piece) == other.place and fits(p, piece, other) then
                            home = true
                        end
                    end
                    if not home then return false end
                end
            end
        end
    end
    return true
end

-- Overlapping bins: a piece is right in a region when, for every bin, it meets the bin's rule exactly when the
-- region is inside that bin.
local function region_right(p, r, rules)
    for _, piece in ipairs(K.contents(p, r.place)) do
        for _, rule in ipairs(rules or {}) do
            if fits(p, piece, rule) ~= has(r["in"], rule.id) then return false end
        end
    end
    return true
end

-- Whether a piece counts (an inventory item's piece counts only while the item is carried).
function counted(p, id)
    local a = A(p)
    local item = a and a.cfg.items and a.cfg.items[id]
    return item == nil or neo.has(item)
end

local function all_placed(p, pieces, places)
    for _, id in ipairs(pieces or {}) do
        if counted(p, id) and not has(places, K.where(p, id)) then return false end
    end
    return true
end

-- Places in order holding pieces whose value `by` goes up (or down): every place filled.
local function in_order(p, o)
    local last
    for _, place in ipairs(o.places or {}) do
        local top = K.top(p, place)
        if top == nil then return false end
        local v = K.get(p, top, o.by or "value")
        if o.by == "weight" then v = weight_of(p, top) end
        if last ~= nil then
            local a, b = tonumber(last), tonumber(v)
            if a and b then
                if (o.dir == "down" and b > a) or (o.dir ~= "down" and b < a) then return false end
            elseif (o.dir == "down" and tostring(v) > tostring(last)) or (o.dir ~= "down" and tostring(v) < tostring(last)) then
                return false
            end
        end
        last = v
    end
    return true
end

-- A budget: the sum of the value `name` of every piece in the budget's places (its spending), and whether it is
-- within { limit, min }.
local function spent(p, b)
    local total = 0
    for _, place in ipairs(as_list(b.places)) do
        for _, piece in ipairs(K.contents(p, place)) do total = total + (tonumber(K.get(p, piece, b.name or "value")) or 0) end
    end
    return total
end

local function within_budget(p, b)
    local n = spent(p, b)
    if b.limit ~= nil and n > b.limit + 1e-9 then return false end
    if b.min ~= nil and n < b.min - 1e-9 then return false end
    return true
end

-- ── the goals ───────────────────────────────────────────────────────────────
-- zones_hold: { zones = { { place, recipe, piece, pieces, sort, match } }, regions = { { place, in } }, rules (the
-- overlapping bins' rules: { id, sort, match }), pieces, all_placed, places (where placed counts), order = { places,
-- by, dir } }, budget = { places, name, limit, min } (what the places hold, added up by a value, within bounds). Its
-- share is the share of zones (and regions, placing, order, budget) right.
K.register("goal", "zones_hold", {
    schema = {
        { id = "zones", type = "list", group = "goal", label = "Zones (place, recipe, piece, pieces, sort, match)", help = "The zones and what each must hold: { place, recipe (kind = count), piece, pieces, sort, match }." },
        { id = "regions", type = "list", group = "goal", label = "Regions of overlapping bins (place, in)", help = "Regions where bins overlap: { place, in = the bins it lies in }, so a piece there belongs to each." },
        { id = "rules", type = "list", group = "goal", label = "The overlapping bins' rules (id, sort, match)", help = "Each overlapping bin's rule: { id, sort (the kinds it takes), match (a value the pieces share) }." },
        { id = "pieces", type = "list", group = "goal", label = "Pieces that must all be placed", help = "Pieces that must all be placed somewhere for the goal to hold." },
        { id = "all_placed", type = "bool", default = false, group = "goal", label = "Every piece placed", help = "On: every piece must be placed." },
        { id = "places", type = "list", group = "goal", label = "Places that count as placed", help = "The places that count as placed (a selector); none: every place but the trays." },
        { id = "order", type = "list", group = "goal", label = "Places in order by a value (places, by, dir)", help = "Places whose pieces must be in order by a value: { places, by (the value), dir (up or down) }." },
        { id = "budget", type = "list", group = "goal", label = "A budget (places, name, limit, min)",
            help = "The values `name` of the pieces in the places, added up, are at most `limit` and at least `min`." },
    },
    check = function(p, spec)
        local n, total = 0, 0
        for _, z in ipairs(spec.zones or {}) do
            total = total + 1
            if zone_right(p, z, spec) then n = n + 1 end
        end
        for _, r in ipairs(spec.regions or {}) do
            total = total + 1
            if region_right(p, r, spec.rules) then n = n + 1 end
        end
        if spec.all_placed then
            total = total + 1
            if all_placed(p, spec.pieces, spec.places) then n = n + 1 end
        end
        if type(spec.order) == "table" then
            total = total + 1
            if in_order(p, spec.order) then n = n + 1 end
        end
        if type(spec.budget) == "table" then
            total = total + 1
            if within_budget(p, spec.budget) then n = n + 1 end
        end
        if total == 0 then return true, 1 end
        return n == total, n / total
    end,
    count = function(p, spec)
        local n, total = 0, 0
        for _, z in ipairs(spec.zones or {}) do
            total = total + 1
            if zone_right(p, z, spec) then n = n + 1 end
        end
        return n, total
    end,
})

local function pan_total(p, places)
    local s, n = 0, 0
    for _, place in ipairs(as_list(places)) do
        for _, piece in ipairs(K.contents(p, place)) do
            s = s + weight_of(p, piece)
            n = n + 1
        end
    end
    return s, n
end

-- pans_balance: the pans on the `left` weigh as much as those on the `right` (each side holding something, with
-- `filled`; every one of `pieces` on a pan, with `use_all`), or each pan of `targets` ({ [place] = weight }) holds
-- its weight; `tolerance`.
K.register("goal", "pans_balance", {
    schema = {
        { id = "left", type = "list", group = "goal", label = "Pans on the left", help = "The pans on the left side of the beam." },
        { id = "right", type = "list", group = "goal", label = "Pans on the right", help = "The pans on the right side of the beam." },
        { id = "targets", type = "list", group = "goal", label = "A weight for each pan (place = weight)", help = "The weight each pan must hold ({ [place] = weight }), in place of the sides balancing." },
        { id = "filled", type = "bool", default = true, group = "goal", label = "Each side holds something", help = "On: each side must hold something." },
        { id = "use_all", type = "bool", default = false, group = "goal", label = "Every piece on a pan", help = "On: every piece must be on a pan." },
        { id = "pieces", type = "list", group = "goal", label = "The pieces", help = "The pieces weighed (a selector)." },
        { id = "tolerance", type = "number", default = 0, min = 0, group = "goal", help = "How far the weights may be apart and still count as balanced." },
    },
    check = function(p, spec)
        local tol = (spec.tolerance or 0) + 1e-9
        if type(spec.targets) == "table" and next(spec.targets) then
            local n, total = 0, 0
            for place, want in pairs(spec.targets) do
                total = total + 1
                if math.abs(pan_total(p, place) - want) <= tol then n = n + 1 end
            end
            return n == total, n / total
        end
        local l, ln = pan_total(p, spec.left)
        local r, rn = pan_total(p, spec.right)
        if spec.filled ~= false and (ln == 0 or rn == 0) then return false, 0 end
        if spec.use_all then
            local places = concat(spec.left, spec.right)
            if not all_placed(p, spec.pieces, places) then return false, 0.5 end
        end
        return math.abs(l - r) <= tol, math.abs(l - r) <= tol and 1 or 0
    end,
})

-- odd_found: the odd piece (the one whose value `odd` is "heavier" or "lighter") is alone in the `answer` place; with
-- `heavier` and `lighter` places instead, in the one that says which it is.
K.register("goal", "odd_found", {
    schema = {
        { id = "answer", type = "part", group = "goal", label = "The answer place", help = "The place the odd one must be put in." },
        { id = "heavier", type = "part", group = "goal", label = "The place for a heavier one", help = "The place for the odd one when it is heavier (with heavier and lighter told apart)." },
        { id = "lighter", type = "part", group = "goal", label = "The place for a lighter one", help = "The place for the odd one when it is lighter." },
    },
    check = function(p, spec)
        local function only_odd(place, dir)
            local inside = K.contents(p, place)
            if #inside ~= 1 then return false end
            local v = K.get(p, inside[1], "odd")
            return v ~= nil and v ~= false and (dir == nil or v == dir)
        end
        if spec.heavier or spec.lighter then
            return (spec.heavier and only_odd(spec.heavier, "heavier")) or (spec.lighter and only_odd(spec.lighter, "lighter")) or false
        end
        return only_odd(spec.answer)
    end,
})

-- bars_set: each bar's value is its target, within its tolerance: { bars = { [id] = { target, tolerance } } }.
local function bar_right(p, id, b)
    local v = tonumber(K.get(p, id, "value")) or 0
    return math.abs(v - (b.target or 0)) <= (b.tolerance or 0) + 1e-9
end

K.register("goal", "bars_set", {
    schema = { { id = "bars", type = "list", group = "goal", label = "Bars (id = { target, tolerance })", help = "Each bar and the level it must stand at: { [id] = { target, tolerance } }." } },
    check = function(p, spec)
        local n, total = 0, 0
        for id, b in pairs(spec.bars or {}) do
            total = total + 1
            if bar_right(p, id, b) then n = n + 1 end
        end
        return total > 0 and n == total, total > 0 and n / total or 0
    end,
    count = function(p, spec)
        local n, total = 0, 0
        for id, b in pairs(spec.bars or {}) do
            total = total + 1
            if bar_right(p, id, b) then n = n + 1 end
        end
        return n, total
    end,
})

-- The value a group reads in a part: its own (`read = "self"`) or the top piece's (`"contents"`); with `only`, only
-- while the part's value of that name is `only_is` (an open lid).
local function cell_sum_value(p, spec, id)
    local src = id
    if spec.read == "contents" then
        src = K.top(p, id)
        if src == nil then return nil end
    end
    if spec.only then
        local v = K.get(p, id, spec.only)
        local want = spec.only_is
        if want == nil then want = true end
        if tostring(v) ~= tostring(want) then return 0 end
    end
    local v = tonumber(K.get(p, src, spec.name or "value"))
    if spec.blank ~= nil and v == spec.blank then return nil end
    return v
end

local function group_sum(p, spec, g)
    local s, filled, seen, repeats = 0, true, {}, false
    for _, id in ipairs(g.ids or {}) do
        local v = cell_sum_value(p, spec, id)
        if v == nil then filled = false else
            s = s + v
            if v ~= 0 then
                if seen[v] then repeats = true end
                seen[v] = true
            end
        end
    end
    return s, filled, repeats
end

local function group_right(p, spec, g)
    local s, filled, repeats = group_sum(p, spec, g)
    if spec.filled and not filled then return false end
    if spec.distinct and repeats then return false end
    return math.abs(s - (g.total or 0)) <= 1e-9
end

-- group_sums: each group's values add up to its total: { groups = { { ids, total } }, read, name, only, only_is,
-- distinct (no value twice in a group), filled (every part of a group holds a value) }.
K.register("goal", "group_sums", {
    schema = {
        { id = "groups", type = "list", group = "goal", label = "Groups (ids, total)", help = "The groups and the total each must add up to: { ids, total }." },
        { id = "read", type = "choice", choices = { "self", "contents" }, default = "self", group = "goal", help = "self: the places' own values are added; contents: the values of the pieces in them." },
        { id = "name", type = "text", default = "value", group = "goal", help = "The value that is added up." },
        { id = "only", type = "text", group = "goal", label = "Counted only while this value is only_is", help = "A value name: a part counts only while that value is only_is." },
        { id = "blank", type = "number", group = "goal", label = "A value that counts as empty", help = "A value that counts as empty." },
        { id = "distinct", type = "bool", default = false, group = "goal", help = "On: the values in a group must also all differ." },
        { id = "filled", type = "bool", default = false, group = "goal", help = "On: every place of a group must hold something." },
    },
    check = function(p, spec)
        local n, total = 0, 0
        for _, g in ipairs(spec.groups or {}) do
            total = total + 1
            if group_right(p, spec, g) then n = n + 1 end
        end
        return total > 0 and n == total, total > 0 and n / total or 0
    end,
    count = function(p, spec)
        local n, total = 0, 0
        for _, g in ipairs(spec.groups or {}) do
            total = total + 1
            if group_right(p, spec, g) then n = n + 1 end
        end
        return n, total
    end,
})

-- How many beads of a strand are right against a design (read either way with `reverse_ok`).
local function strand_score(p, places, design, by, reverse_ok)
    local function score(rev)
        local n = 0
        for i, place in ipairs(places) do
            local want = design[rev and (#design - i + 1) or i]
            local top = K.top(p, place)
            local v = top and K.get(p, top, by or "kind")
            if want ~= nil and v ~= nil and tostring(v) == tostring(want) then n = n + 1 end
            if want == nil and top == nil then n = n + 1 end
        end
        return n
    end
    local n = score(false)
    if reverse_ok then n = math.max(n, score(true)) end
    return n, #places
end

-- strands_match: each strand's beads (by `by`, default kind) are its design; with `any_order`, the designs may be
-- met by the strands in any order. Its count is the beads right.
local function strands_count(p, spec)
    local strands = spec.strands or {}
    local right, total = 0, 0
    if spec.any_order then
        local used = {}
        for _, s in ipairs(strands) do
            local best, bi = -1, nil
            for j, t in ipairs(strands) do
                if not used[j] then
                    local n = strand_score(p, s.places or {}, t.design or {}, spec.by, spec.reverse_ok)
                    if n > best then best, bi = n, j end
                end
            end
            if bi then used[bi] = true end
            right = right + math.max(0, best)
            total = total + #(s.places or {})
        end
    else
        for _, s in ipairs(strands) do
            local n, t = strand_score(p, s.places or {}, s.design or {}, spec.by, spec.reverse_ok)
            right, total = right + n, total + t
        end
    end
    return right, total
end

K.register("goal", "strands_match", {
    schema = {
        { id = "strands", type = "list", group = "goal", label = "Strands (places, design)", help = "The strands and the design each must show: { places, design }." },
        { id = "by", type = "text", default = "kind", group = "goal", label = "The value of a bead compared", help = "The value of a bead compared with the design (kind, color...)." },
        { id = "any_order", type = "bool", default = false, group = "goal", help = "On: a design may be on any of the strands." },
        { id = "reverse_ok", type = "bool", default = false, group = "goal", help = "On: a strand read backward counts too." },
    },
    check = function(p, spec)
        local n, total = strands_count(p, spec)
        return total > 0 and n == total, total > 0 and n / total or 0
    end,
    count = strands_count,
})

-- stack_order: the place holds `order` from the bottom up (pieces' ids, or their value `by`), and nothing more.
K.register("goal", "stack_order", {
    schema = {
        { id = "place", type = "part", group = "goal", label = "The stack", help = "The stack whose order is judged." },
        { id = "order", type = "list", group = "goal", label = "From the bottom up", help = "The pieces (or values) the stack must hold, from the bottom up." },
        { id = "by", type = "text", group = "goal", label = "The value compared (none: ids)", help = "The value of each piece compared with order; none: the pieces' ids." },
    },
    check = function(p, spec)
        local inside = K.contents(p, spec.place)
        local order = spec.order or {}
        local n = 0
        for i, want in ipairs(order) do
            local id = inside[i]
            local v = id and (spec.by and K.get(p, id, spec.by) or id)
            if v ~= nil and tostring(v) == tostring(want) then n = n + 1 else break end
        end
        return n == #order and #inside == #order, #order > 0 and n / #order or 0
    end,
})

-- ── looks ───────────────────────────────────────────────────────────────────
local function text_in(s, x, y, w, h, size, color, align)
    local sx, sy = R.scene_point(x, y)
    return R.text(tostring(s), sx, sy, w, h, size or R.theme.text_reply, color or R.theme.scene_text, align or 0, 0, false, true)
end

-- A clue log: a panel with a title and a line for each clue (`lines`).
K.register("look", "clue_log", {
    draw = function(p, part, look, on, x, y, w, h)
        local T = R.theme
        neo.draw.fill(x, y, w, h, look.color and R.color(look.color) or T.veil)
        neo.draw.frame(x, y, w, h, T.line, T.line_thin)
        local top = y + 8
        if part.title then
            text_in(part.title, x + 8, top, w - 16, 22, T.text_body, look.text_color or T.veil_text, -1)
            top = top + 26
        end
        local size = look.size or T.text_small
        for _, line in ipairs(as_list(part.lines)) do
            local sx, sy = R.scene_point(x + 8, top)
            local used = R.text("- " .. tostring(line), sx, sy, w - 16, y + h - top, size, look.text_color or T.veil_text, -1, -1, false, true)
            top = top + math.max(size + 4, tonumber(used) or 0) + 2
            if top > y + h then break end
        end
    end,
})

-- An overlapping bin's ring: an outline with its label at the top.
K.register("look", "zone_ring", {
    draw = function(p, part, look, on, x, y, w, h)
        local sx, sy = R.scene_point(x + w / 2, y + h / 2)
        R.ellipse(sx, sy, w / 2, h / 2, false, 3, look.color or R.color(R.theme.scene_text, 200))
        if look.label then text_in(look.label, x, y + 6, w, 22, R.theme.text_reply, look.text_color or R.theme.scene_text) end
    end,
})

-- A bar filled from the bottom by its value between `min` and `max`, its value written in it (`numbers`).
K.register("look", "level_bar", {
    draw = function(p, part, look, on, x, y, w, h)
        local v = tonumber(K.get(p, part.id, "value")) or 0
        local lo, hi = part.min or 0, part.max or 10
        local share = hi > lo and math.max(0, math.min(1, (v - lo) / (hi - lo))) or 0
        local T = R.theme
        neo.draw.fill(x, y, w, h, T.surface)
        local fh = math.floor((h - 4) * share)
        neo.draw.fill(x + 2, y + h - 2 - fh, w - 4, fh, look.color and R.color(look.color) or { 90, 160, 220 })
        local edge = (on.wrong and T.danger) or (on.correct and T.success) or ((on.selected or on.lit) and T.mark) or T.control_line
        neo.draw.frame(x, y, w, h, edge, (on.wrong or on.correct) and 3 or T.line_thin)
        if part.numbers ~= false then text_in(tostring(math.floor(v * 100 + 0.5) / 100), x, y + 4, w, 20, T.text_reply, look.text_color or T.text) end
        if look.label and look.label ~= "" then text_in(look.label, x - 10, y + h + 4, w + 20, 20, T.text_small, look.text_color or T.scene_text) end
    end,
})

-- A container: its outline, filled from the bottom by its amount over its size in the color of what fills it
-- most, with "amount / size" written under it.
K.register("look", "jug", {
    draw = function(p, part, look, on, x, y, w, h)
        local a = A(p)
        local f = a and a.fill and a.fill[part.id] or {}
        local size = part.size or 1
        local amount, most, color = 0, 0, nil
        for l, v in pairs(f) do
            amount = amount + v
            if v > most then most, color = v, a.cfg.colors and a.cfg.colors[l] end
        end
        local T = R.theme
        neo.draw.fill(x, y, w, h, T.surface)
        local fh = math.floor((h - 4) * math.max(0, math.min(1, amount / size)))
        neo.draw.fill(x + 2, y + h - 2 - fh, w - 4, fh, R.color(color or look.color or "blue"))
        neo.draw.frame(x, y, w, h, (on.selected and T.mark) or (on.hover and T.accent) or T.control_line, on.selected and 3 or T.line_thin)
        if part.numbers ~= false then text_in(tostring(round(amount)) .. " / " .. tostring(size), x - 10, y + h + 4, w + 20, 20, T.text_small, T.scene_text) end
        if look.label and look.label ~= "" then text_in(look.label, x - 10, y - 22, w + 20, 20, T.text_small, look.text_color or T.scene_text) end
    end,
})

-- A scale's beam: a post and a bar tipped toward the heavier side (its value `tilt`: left, right or level).
K.register("look", "scale_beam", {
    draw = function(p, part, look, on, x, y, w, h)
        local tilt = K.get(p, part.id, "tilt")
        local d = (tilt == "left" and 1) or (tilt == "right" and -1) or 0
        local cx = x + w / 2
        local dy = d * math.min(h / 2, w * 0.09)
        local c = look.color and R.color(look.color) or { 210, 190, 120 }
        neo.draw.line(cx, y + h / 2, cx, y + h, c, 4)
        neo.draw.line(x, y + h / 2 + dy, x + w, y + h / 2 - dy, c, 5)
        neo.draw.circle(cx, y + h / 2, 6, c, true)
    end,
})

-- ── the base hook: marks the presets keep on their parts ────────────────────
-- Right zones and finished groups are `correct`; a chosen container is `selected`; pieces in a hidden place (a belt's
-- queue) are not drawn.
K.base_hook("arrange", {
    dress = function(p, m, out)
        local a = A(p)
        if not a then return end
        for _, part in ipairs(out) do
            if a.correct[part.id] then part.correct = true end
            if a.selected ~= nil and a.selected == part.id then part.selected = true end
            if part.piece and part.pos and a.cfg.hide and a.cfg.hide[part.pos] then part.hidden = true end
        end
    end,
})

-- ── kept on leaving ─────────────────────────────────────────────────────────
-- With `keep`, leaving the puzzle writes where its pieces are (or what its containers hold) into the variable
-- kept.<puzzle id>, and opening it again puts them back.
local function kept_var(p) return "kept." .. tostring(p.def.id or p.kind) end

local function save_kept(p)
    local a = A(p)
    if a.cfg.preset == "pouring" then
        local out = {}
        for _, id in ipairs(a.cfg.order or {}) do
            local parts = {}
            local names = {}
            for l in pairs(a.fill[id] or {}) do names[#names + 1] = l end
            table.sort(names)
            for _, l in ipairs(names) do parts[#parts + 1] = l .. ":" .. tostring(round(a.fill[id][l])) end
            out[#out + 1] = id .. "=" .. table.concat(parts, ",")
        end
        S.vars[kept_var(p)] = table.concat(out, "|")
        return
    end
    local ids = {}
    for id, ps in pairs(p.state.parts) do
        if ps.values and K.where(p, id) then ids[#ids + 1] = id end
    end
    table.sort(ids)
    local out = {}
    for _, id in ipairs(ids) do
        local at = K.where(p, id)
        local src = source_of(a.cfg.source_ids, id)
        if at ~= "hand" and (src or at ~= K.home(p, id)) then
            out[#out + 1] = (src and ("+" .. src) or id) .. ">" .. at
        end
    end
    S.vars[kept_var(p)] = table.concat(out, "|")
end

local function load_kept(p)
    local a = A(p)
    local text = S.vars[kept_var(p)]
    if type(text) ~= "string" or text == "" then return end
    for entry in text:gmatch("[^|]+") do
        if a.cfg.preset == "pouring" then
            local id, rest = entry:match("^(.-)=(.*)$")
            if id and a.fill[id] then
                local f = {}
                for l, v in rest:gmatch("([^,:]+):([^,]+)") do f[l] = tonumber(v) end
                a.fill[id] = f
            end
        else
            local who, at = entry:match("^(.-)>(.+)$")
            if who and at then
                local src = who:match("^%+(.+)$")
                if src then
                    local c = K.issue(p, src)
                    if c then K.put(p, c, at, { force = true, quiet = true }) end
                elseif K.where(p, who) then
                    K.put(p, who, at, { force = true, quiet = true })
                end
            end
        end
    end
end

-- ── opening, running, resetting: what every arranging preset shares ─────────
local OWN = {}   -- each preset's own: enter(p, a), tick(p, ms, a), reset(p, a), move(p, piece, data, a), verdict(p, a)

local function hide_items(p)
    local a = A(p)
    for id, item in pairs(a.cfg.items or {}) do
        if not neo.has(item) and K.where(p, id) then K.remove(p, id, { quiet = true }) end
    end
end

local function on_move(p, event, piece, data)
    local a = A(p)
    if not a or type(data) ~= "table" then return end
    local to = data.to
    if to and a.cfg.trash and a.cfg.trash[to] then
        K.send_back(p, piece)
        return
    end
    if to and a.cfg.consume and a.cfg.consume[to] then
        local k = tostring(kind_of(p, piece) or "?")
        a.used[to] = a.used[to] or {}
        a.used[to][k] = (a.used[to][k] or 0) + 1
        K.remove(p, piece)
        return
    end
    local own = OWN[a.cfg.preset]
    if own and own.move then own.move(p, piece, data, a) end
end

local function enter(p)
    local cfg = type(p.def.arrange) == "table" and p.def.arrange or {}
    local a = { cfg = cfg, correct = {}, used = {}, done = {} }
    p.kit.arrange = a
    hide_items(p)
    K.on(p, "move", on_move)
    local own = OWN[cfg.preset]
    if own and own.press then
        K.on(p, "press", function(pp, _, id)
            if id and A(pp) and R.puzzle == pp and not pp.solving then own.press(pp, id, A(pp)) end
        end)
    end
    if own and own.enter then own.enter(p, a) end
    if cfg.keep then load_kept(p) end
    local leave = p.leave
    p.leave = function()
        if R.puzzle == p and A(p) and A(p).cfg.keep then save_kept(p) end
        leave()
    end
    local wrong = p.wrong
    p.wrong = function(text, quiet)
        if text == nil and own and own.verdict then text = own.verdict(p, A(p)) end
        return wrong(text, quiet)
    end
    if cfg.use_items then
        K.on(p, "solved", function(pp)
            for id, item in pairs(cfg.items or {}) do
                local at = K.where(pp, id)
                if at and at ~= K.home(pp, id) and neo.has(item) then neo.take(item) end
            end
        end)
    end
end

local function tick(p, ms)
    local a = A(p)
    if not a then return end
    local own = OWN[a.cfg.preset]
    if own and own.tick then own.tick(p, ms, a) end
end

local function reset(p)
    local a = A(p)
    if not a then return end
    a.correct, a.used, a.done, a.selected = {}, {}, {}, nil
    hide_items(p)
    local own = OWN[a.cfg.preset]
    if own and own.reset then own.reset(p, a) end
end

-- What each preset is, what the player does, the kinds of puzzle it makes, and a small definition that solves (for the
-- editor's puzzle types page).
local DESCRIBE = {
    zones = { about = "Pieces from trays, shelves, sources or the inventory put into zones, each with a recipe or one piece: sorting bins, overlapping regions, order by value, a belt, outcomes per arrangement.",
        player = "Drags pieces into the zones where they belong.",
        examples = { "a recipe put together in a bowl", "guests seated at a table by their wishes", "objects sorted into bins", "evidence pinned on a board", "a trap set from parts" },
        start = { title = "Sorting", place_all = true, zones = { { id = "fruit", sort = { "apple", "pear" }, label = "Fruit" }, { id = "tools", sort = { "saw" }, label = "Tools" } },
            pieces = { { kind = "apple", label = "apple" }, { kind = "pear", label = "pear" }, { kind = "saw", label = "saw" } } } },
    balance = { about = "Pans or platforms that weigh what is put on them: balanced, set to targets, or used to find the odd one out within a number of weighings.",
        player = "Puts weights or objects on the pans until they balance or meet their targets.",
        examples = { "a balance scale leveled with weights", "the one false coin found by weighing", "platforms loaded to set weights" },
        start = { title = "Scale", pieces = { { id = "w5", weight = 5, label = "5" }, { id = "w3", weight = 3, label = "3" }, { id = "w2", weight = 2, label = "2" } } } },
    levels = { about = "Bars set to levels by arrows, sliders, holding or switches, checked by a test with a results table or a closeness meter.",
        player = "Raises and lowers each bar and tests the result.",
        examples = { "a mixing desk set to a sound", "colors mixed on sliders", "pressure valves set in a boiler", "a battery charged by holding" },
        start = { title = "Mixer", max = 6, bars = { { id = "r", target = 3, label = "red" }, { id = "g", target = 5, label = "green" } } } },
    sums = { about = "Pieces with values placed or set in groups (rows, columns, joined places), cells opened, or hinged flaps folded over, until each group reaches its total.",
        player = "Places numbered pieces so every row and column adds up.",
        examples = { "a magic square", "weights placed so each row sums", "coins set to make totals", "lids opened to show a total", "hinged number flaps folded over to make totals" },
        start = { title = "Sums", grid = { rows = 2, cols = 2 }, pieces = { 1, 2, 3, 4 }, row_totals = { 3, 7 }, col_totals = { 4, 6 } } },
    strands = { about = "Beads or pieces strung onto strands to match designs, with right, close or count verdicts.",
        player = "Picks beads from the bins and strings them in the right order.",
        examples = { "a necklace strung to a pattern", "a bracelet copied from a drawing", "flags run up a line in order" },
        start = { title = "Necklace", strands = { { id = "s", design = { "red", "blue", "red" } } },
            bins = { { id = "red", kind = "red", color = "red" }, { id = "blue", kind = "blue", color = "blue" } } } },
    pouring = { about = "Containers of set sizes, filled from taps, poured into each other and emptied, to measure an amount or make a mix.",
        player = "Fills, pours and empties the containers until one holds the amount asked for.",
        examples = { "four gallons measured with a five and a three", "a potion mixed from liquids", "water shared out evenly" },
        start = { title = "Jugs", target = 4, target_in = "five", containers = { { id = "five", size = 5 }, { id = "three", size = 3 } },
            taps = { { id = "tap", label = "tap" } }, drain = { label = "drain" } } },
    stacks = { about = "Items moved one at a time between stacks under a rule (smaller on larger), or by a crane; the goal is a stack's order or one item taken out.",
        player = "Moves the top item of a stack onto another until the stacks are right.",
        examples = { "rings moved between three posts", "crates restacked by a crane", "plates sorted onto shelves" },
        start = { title = "Tower", discs = 2 } },
}

-- Help lines for options whose label does not say enough; every other option's help is its label.
local HELP = {
    tolerance = "How far from the target still counts as right (in the value's own units).",
    odd_dir = "Whether the odd one is heavier, lighter, or chosen by chance (the game's seed).",
    min = "A bar's lowest level.", max = "A bar's highest level.", step = "How much a press moves a bar.",
    start = "Where each piece, or bar, begins.", bar_w = "A bar's width in points.", bar_h = "A bar's height in points.",
    result_words = "The words of the results table: { higher, lower, right }.",
    bead_size = "A bead's size in points.", close_at = "The share of beads right that counts as close.",
    close_text = "Said when the strand is close but not right.", count_text = "Said with how many are right ({n} of {total}).",
    stack_w = "A stack's width in points.", stack_h = "A stack's height in points.", piece_h = "An item's height on a stack, in points.",
    rule = "What may go on what: any, smaller on larger, or the same kind.",
}

local function describe(name, spec)
    for k, v in pairs(DESCRIBE[name] or {}) do if spec[k] == nil then spec[k] = v end end
    for _, o in ipairs(type(spec.schema) == "table" and spec.schema or {}) do
        if type(o) == "table" and not o.help then o.help = HELP[o.id] or o.label end
    end
end

-- (For the solver: pieces put in places are searched a piece and a place at a time.)
local function placing_moves(p, targets)
    local a = A(p)
    local belt = a and a.cfg.belt
    return K.solve_placing(p, targets, { not_places = { "belt:", "queue:" }, wait_ms = belt and belt.step_ms or nil })
end

local function preset(name, spec)
    spec.enter, spec.tick, spec.reset = enter, tick, reset
    if spec.solve_moves == nil and spec.placing then spec.solve_moves = placing_moves end
    spec.placing = nil
    describe(name, spec)
    return K.preset(name, spec)
end

-- ── zones ───────────────────────────────────────────────────────────────────
local ZONES_SCHEMA = {
    { id = "zones", type = "list", group = "Zones",
        label = "Zones (id, x, y, w, h, label, color, picture, recipe, piece, pieces, sort, match, accepts, capacity, group, page, consume)" },
    { id = "zone_size", type = "number", default = 120, min = 1, group = "Zones", label = "A zone's size when it gives none" },
    { id = "regions", type = "list", group = "Zones",
        label = "Overlapping bins: the zones are bins (id, sort, match, x, y, w, h); the regions are places (id, x, y, w, h, in)" },
    { id = "pieces", type = "list", group = "Pieces",
        label = "Pieces (id, kind, label, color, value, weight, at, item, needs, page, picture, looks)" },
    { id = "start", type = "choice", choices = { "tray", "shelf" }, default = "tray", group = "Pieces", label = "Pieces start in" },
    { id = "tray", type = "list", group = "Pieces", label = "The tray's or shelf's box (x, y, w, h)" },
    { id = "sources", type = "list", group = "Pieces", label = "Sources of copies (id, kind, count, label, color, x, y, w, h, needs, piece)" },
    { id = "move_by", type = "choice", choices = { "both", "click", "drag" }, default = "both", group = "Pieces", label = "Pieces moved by" },
    { id = "use_items", type = "bool", default = false, group = "Pieces", label = "Inventory items placed are used up on solving" },
    { id = "trash", type = "list", group = "Pieces", label = "A trash (x, y, w, h, label): pieces put there go back" },
    { id = "place_all", type = "bool", default = false, group = "Goal", label = "Every piece must be in a zone" },
    { id = "order", type = "list", group = "Goal", label = "The zones in order by a value (by, dir = up or down)" },
    { id = "arrangements", type = "list", group = "Goal",
        label = "An outcome by arrangement (id, zones = { zone = piece, pieces or recipe }, outcome), judged in order" },
    { id = "group_outcomes", type = "list", group = "Goal", label = "An outcome as each group comes right (group = outcome)" },
    { id = "lock_done", type = "bool", default = false, group = "Goal", label = "A group that is right keeps its pieces" },
    { id = "marks", type = "bool", default = true, group = "Goal", label = "Zones that are right are marked" },
    { id = "clues", type = "list", group = "Clues", label = "The clue log's lines" },
    { id = "log", type = "list", group = "Clues", label = "The clue log's box (x, y, w, h) and title" },
    { id = "pages", type = "list", group = "Pages", label = "Pages (names); zones, pieces and sources name theirs" },
    { id = "belt", type = "list", group = "Belt",
        label = "A belt the pieces ride one at a time (count, x, y, points, place_size, step_ms, miss = back or error)" },
    { id = "budget", type = "list", group = "Budget",
        label = "A budget (limit, min, name, zones, over = refuse or allow, over_text, shown, label, x, y)",
        help = "The pieces' values `name` (default value: a price) in the zones named (default every zone) added up: at most `limit` and at least `min` for the goal. over = refuse: a piece that would go over goes back (over_text said); allow: it stays, and the goal waits. A readout `budget` shows the spending (`label`: {spent}, {limit}, {left})." },
}

local function zone_spec(z, place)
    return { place = place, recipe = type(z.recipe) == "table" and z.recipe or nil, piece = z.piece,
        pieces = type(z.pieces) == "table" and z.pieces or nil, sort = z.sort, match = z.match }
end

-- An arrangement's zones ({ zone = piece id or kind, or a list of them, or a recipe }) as zones_hold's zones.
local function arrangement_zones(list)
    local out = {}
    local ids = {}
    for zid in pairs(type(list) == "table" and list or {}) do ids[#ids + 1] = tostring(zid) end
    table.sort(ids)
    for _, zid in ipairs(ids) do
        local v = list[zid]
        if v == nil then v = list[tonumber(zid)] end
        local z = { place = "zone:" .. zid }
        if type(v) ~= "table" then z.piece = v
        elseif v[1] ~= nil then z.pieces = v
        else z.recipe = v end
        out[#out + 1] = z
    end
    return out
end

preset("zones", {
    placing = true,
    schema = schema(ZONES_SCHEMA, "every_change, or try with arrangements"),
    expand = function(o)
        local W = area().w
        local cfg = { preset = "zones", trash = {}, consume = {}, items = {}, hide = {}, source_ids = {}, zones = {}, weights = {},
            groups = {}, lock_done = o.lock_done, marks = o.marks, group_outcomes = o.group_outcomes, use_items = o.use_items }
        local m = { structures = {}, parts = {}, layout = {}, arrange = cfg }
        local pieces, facts = piece_list(o.pieces)
        local pages = as_list(o.pages)
        if #pages > 0 then m.structures[#m.structures + 1] = { kind = "pages", id = "pages", tabs = pages, x = 20, y = 52 } end
        local overlap = #as_list(o.regions) > 0
        local zs = as_list(o.zones)
        local boxes = in_row(zs, 110, o.zone_size, o.zone_size, 16)
        local zone_goals, rules, places = {}, {}, {}
        local by_page, page_order = {}, {}
        for i, z in ipairs(zs) do
            z = type(z) == "table" and z or { id = tostring(z) }
            local zid = tostring(z.id or i)
            local b = boxes[i]
            if overlap then
                rules[#rules + 1] = { id = zid, sort = z.sort, match = z.match }
                if z.x ~= nil or z.rect ~= nil then
                    m.parts[#m.parts + 1] = { id = "ring:" .. zid, x = b.x, y = b.y, w = b.w, h = b.h, look_kind = "zone_ring",
                        label = z.label or zid, color = z.color }
                end
            else
                local place = "zone:" .. zid
                local cap = z.capacity
                if cap == nil then cap = (z.piece ~= nil and not z.consume) and 1 or 0 end
                local pg = z.page or ""
                if not by_page[pg] then
                    by_page[pg] = {}
                    page_order[#page_order + 1] = pg
                end
                table.insert(by_page[pg], { id = zid, x = b.x, y = b.y, w = b.w, h = b.h, accepts = z.accepts, capacity = cap,
                    zone = type(z.recipe) == "table" and z.recipe or nil })
                local zg = zone_spec(z, place)
                zone_goals[#zone_goals + 1] = zg
                cfg.zones[#cfg.zones + 1] = { place = place, group = z.group, spec = zg }
                if z.group ~= nil then cfg.groups[tostring(z.group)] = true end
                if z.consume then cfg.consume[place] = true end
                places[#places + 1] = place
                local look = {}
                for _, k in ipairs({ "label", "color", "picture", "frame", "looks", "warp" }) do look[k] = z[k] end
                if next(look) then m.layout[place] = look end
            end
        end
        for _, pg in ipairs(page_order) do
            m.structures[#m.structures + 1] = { kind = "slots", id = "zones" .. (pg ~= "" and (":" .. pg) or ""), prefix = "zone",
                page = pg ~= "" and pg or nil, places = by_page[pg] }
        end
        local regions = {}
        if overlap then
            local rs = as_list(o.regions)
            local rboxes = in_row(rs, 110, o.zone_size, o.zone_size, 16)
            local list = {}
            for i, r in ipairs(rs) do
                local rid = tostring(r.id or i)
                local b = rboxes[i]
                list[#list + 1] = { id = rid, x = b.x, y = b.y, w = b.w, h = b.h, capacity = r.capacity or 0, accepts = r.accepts }
                regions[#regions + 1] = { place = "region:" .. rid, ["in"] = as_list(r["in"]) }
                places[#places + 1] = "region:" .. rid
                if r.label or r.color then m.layout["region:" .. rid] = { label = r.label, color = r.color } end
            end
            m.structures[#m.structures + 1] = { kind = "slots", id = "regions", prefix = "region", places = list }
        end
        -- (Where the pieces start: a tray or a shelf for each page, or the belt's queue.)
        local belt = type(o.belt) == "table" and o.belt or nil
        local sources = {}
        for i, s in ipairs(as_list(o.sources)) do
            local spec = source_spec(s, i)
            if spec.x == nil then spec.x, spec.y = W - 90, spec.y or (110 + (i - 1) * 70) end
            sources[#sources + 1] = spec
            cfg.source_ids[#cfg.source_ids + 1] = spec.id
            s.id = s.id or spec.id
        end
        local start_by_page, start_order = {}, {}
        for _, pc in ipairs(pieces) do
            local f = facts[pc.id]
            if f.item then cfg.items[pc.id] = f.item end
            local pg = belt and "\0belt" or (f.page or "")
            if not start_by_page[pg] then
                start_by_page[pg] = {}
                start_order[#start_order + 1] = pg
            end
            table.insert(start_by_page[pg], pc)
        end
        if #start_order == 0 then start_order[1], start_by_page[""] = "", {} end
        local tx, ty, tw, th = box(o.tray, 40, 330, W - 80, 90)
        local first
        for _, pg in ipairs(start_order) do
            local list = start_by_page[pg]
            local st
            if pg == "\0belt" then
                for _, pc in ipairs(list) do pc.at = pc.at or "queue:1" end
                st = { kind = "slots", id = "queue", prefix = "queue", count = 1, capacity = 0, x = -4000, y = -4000, accepts = { "\0queue" },
                    pieces = list }
            elseif o.start == "shelf" then
                st = { kind = "slots", id = "shelf" .. (pg ~= "" and (":" .. pg) or ""), prefix = pg ~= "" and ("shelf:" .. pg) or "shelf",
                    count = math.max(1, #list), w = math.min(72, th), h = math.min(72, th), gap = 8, x = tx, y = ty,
                    page = pg ~= "" and pg or nil, pieces = list }
            else
                st = { kind = "tray", id = "tray" .. (pg ~= "" and (":" .. pg) or ""), prefix = pg ~= "" and ("tray:" .. pg) or "tray",
                    x = tx, y = ty, w = tw, h = th, page = pg ~= "" and pg or nil, pieces = list }
            end
            m.structures[#m.structures + 1] = st
            first = first or st
        end
        first.sources = sources
        if belt then
            local n = belt.count or 6
            m.structures[#m.structures + 1] = { kind = "track", id = "belt", prefix = "belt", count = n, x = belt.x,
                y = belt.y or 330, points = belt.points, place_size = belt.place_size or 60, accepts = { "\0belt" } }
            cfg.belt = { count = n, step_ms = belt.step_ms or 1000, miss = belt.miss or "back" }
            cfg.hide["queue:1"] = true
            m.layout["queue:1"] = { hidden = true }
        end
        if type(o.trash) == "table" then
            local x, y, w, h = box(o.trash, W - 110, 250, 80, 70)
            m.structures[#m.structures + 1] = { kind = "slots", id = "trash", prefix = "trash", count = 1, capacity = 0, x = x, y = y, w = w, h = h }
            cfg.trash["trash:1"] = true
            m.layout["trash:1"] = { label = o.trash.label, color = o.trash.color }
        end
        if #as_list(o.clues) > 0 then
            local x, y, w, h = box(o.log, W - 270, 100, 250, 210)
            m.parts[#m.parts + 1] = { id = "log", x = x, y = y, w = w, h = h, look_kind = "clue_log", lines = o.clues,
                title = type(o.log) == "table" and o.log.title or nil, page = type(o.log) == "table" and o.log.page or nil }
        end
        local ids, needs = {}, {}
        for _, pc in ipairs(pieces) do
            ids[#ids + 1] = pc.id
            needs[pc.id] = facts[pc.id].needs
        end
        local s_needs = {}
        for i, s in ipairs(as_list(o.sources)) do s_needs[#s_needs + 1] = { id = sources[i].id, needs = s.needs } end
        m.takes = move_takes(ids, needs, s_needs, { "zone:*", "region:*", "tray", "tray:*", "shelf:*", "trash:*" }, o.move_by)
        local goal = { kind = "zones_hold", zones = zone_goals, regions = regions, rules = rules, pieces = ids,
            all_placed = o.place_all, places = places }
        cfg.goal = goal
        for _, pc in ipairs(pieces) do cfg.weights[pc.id] = facts[pc.id].weight end
        if type(o.order) == "table" then
            goal.order = { places = places, by = o.order.by or "value", dir = o.order.dir or "up" }
        end
        local any_rule = o.place_all or overlap or type(o.order) == "table"
        for _, z in ipairs(zone_goals) do
            if z.recipe or z.piece ~= nil or z.pieces or z.sort ~= nil or z.match ~= nil then any_rule = true end
        end
        local answers = {}
        for i, arr in ipairs(as_list(o.arrangements)) do
            answers[#answers + 1] = { id = arr.id or tostring(i), goals = { kind = "zones_hold", zones = arrangement_zones(arr.zones) },
                outcome = arr.outcome, again = arr.again }
        end
        if type(o.budget) == "table" then
            local bg = o.budget
            local bplaces = {}
            if bg.zones ~= nil then
                for _, zid in ipairs(as_list(bg.zones)) do bplaces[#bplaces + 1] = "zone:" .. tostring(zid) end
            else
                for _, place in ipairs(places) do if place:match("^zone:") then bplaces[#bplaces + 1] = place end end
            end
            goal.budget = { places = bplaces, name = bg.name or "value", limit = tonumber(bg.limit), min = tonumber(bg.min) }
            cfg.budget = { spec = goal.budget, over = bg.over or "refuse", over_text = bg.over_text, label = bg.label,
                shown = bg.shown ~= false }
            if bg.min ~= nil then any_rule = true end
            if bg.shown ~= false then
                local x, y, w, h = box(bg, 20, 56, 220, 26)
                m.parts[#m.parts + 1] = { id = "budget", x = x, y = y, w = w, h = h, value = 0, label = "" }
            end
        end
        local goals = (any_rule or #answers == 0) and { goal } or nil
        return with_rules(o, m, goals, answers, #answers > 0 and "try" or "every_change")
    end,
})

-- Zones as the puzzle runs: right zones marked, finished groups (and their outcomes), and the belt moving on.
local function belt_step(p, a)
    local b = a.cfg.belt
    local places = K.places(p, "belt")
    local n = #places
    if n == 0 then return end
    local last = K.top(p, places[n])
    if last then
        K.put(p, last, "queue:1", { force = true })
        if b.miss == "error" then K.error(p) end
    end
    for i = n - 1, 1, -1 do
        for _, piece in ipairs(K.contents(p, places[i])) do K.put(p, piece, places[i + 1], { force = true }) end
    end
    local q = K.contents(p, "queue:1")
    if #q > 0 then K.put(p, q[1], places[1], { force = true }) end
end

local function budget_label(cfg, n)
    local b = cfg.budget.spec
    local s = cfg.budget.label or (b.limit and "{spent} / {limit}" or "{spent}")
    local fill = { spent = n, limit = b.limit or "", left = b.limit and (b.limit - n) or "" }
    for k, v in pairs(fill) do s = s:gsub("{" .. k .. "}", (tostring(v):gsub("%%", "%%%%"))) end
    return s
end

OWN.zones = {
    enter = function(p, a)
        for id, w in pairs(a.cfg.weights or {}) do K.init(p, id, { weight = w }) end
    end,
    -- (A piece that would take the budget over goes back, when the budget refuses it.)
    move = function(p, piece, data, a)
        local b = a.cfg.budget
        if not b or b.over ~= "refuse" or not has(b.spec.places, data.to) then return end
        if b.spec.limit ~= nil and spent(p, b.spec) > b.spec.limit + 1e-9 then
            K.send_back(p, piece)
            if b.over_text then neo.say("player", b.over_text) end
        end
    end,
    tick = function(p, ms, a)
        local cfg = a.cfg
        if cfg.budget and cfg.budget.shown then
            local n = spent(p, cfg.budget.spec)
            K.set(p, "budget", "value", n)
            K.set(p, "budget", "label", budget_label(cfg, n))
        end
        local right_by_group = {}
        for _, z in ipairs(cfg.zones) do
            local ok = zone_right(p, z.spec, cfg.goal)
            a.correct[z.place] = (cfg.marks ~= false and ok) or nil
            if z.group ~= nil then
                local g = tostring(z.group)
                if right_by_group[g] == nil then right_by_group[g] = true end
                right_by_group[g] = right_by_group[g] and ok
            end
        end
        for g, ok in pairs(right_by_group) do
            if ok and not a.done[g] then
                a.done[g] = true
                if cfg.lock_done then
                    for _, z in ipairs(cfg.zones) do
                        if tostring(z.group) == g then
                            R.part_state(p, z.place).disabled = true
                            for _, piece in ipairs(K.contents(p, z.place)) do R.part_state(p, piece).disabled = true end
                        end
                    end
                end
                local outs = type(cfg.group_outcomes) == "table" and cfg.group_outcomes or {}
                local out = outs[g] or outs[tonumber(g) or ""]
                if out ~= nil then K.run_outcome(p, out) end
            end
        end
        if cfg.belt and R.puzzle == p and not p.solving then
            a.belt_ms = (a.belt_ms or 0) + ms
            while a.belt_ms >= cfg.belt.step_ms do
                a.belt_ms = a.belt_ms - cfg.belt.step_ms
                belt_step(p, a)
            end
        end
    end,
    reset = function(p, a)
        a.belt_ms = 0
        for _, z in ipairs(a.cfg.zones) do
            R.part_state(p, z.place).disabled = nil
        end
        for id, ps in pairs(p.state.parts) do
            if K.where(p, id) then ps.disabled = nil end
        end
    end,
}

-- ── balance ─────────────────────────────────────────────────────────────────
local BALANCE_SCHEMA = {
    { id = "pans", type = "list", group = "Pans",
        label = "Pans, trays or platforms (id, x, y, w, h, side = left or right, target, accepts, capacity, label, color)" },
    { id = "pieces", type = "list", group = "Pieces", label = "Pieces (id, kind, weight, label, color, at, item, needs, picture)" },
    { id = "weight", type = "number", default = 10, group = "Pieces", label = "A piece's weight when it gives none" },
    { id = "tray", type = "list", group = "Pieces", label = "The tray's box (x, y, w, h)" },
    { id = "move_by", type = "choice", choices = { "both", "click", "drag" }, default = "both", group = "Pieces", label = "Pieces moved by" },
    { id = "use_items", type = "bool", default = false, group = "Pieces", label = "Inventory items placed are used up on solving" },
    { id = "bin", type = "list", group = "Pieces", label = "A bin (x, y, w, h, label): pieces put there go back" },
    { id = "goal", type = "choice", choices = { "level", "targets", "odd" }, default = "level", group = "Goal",
        label = "Level (the sides weigh the same), targets (each pan its weight), odd (the odd one found)" },
    { id = "use_all", type = "bool", default = false, group = "Goal", label = "Every piece must be on a pan (level)" },
    { id = "tolerance", type = "number", default = 0, min = 0, by_level = true, group = "Goal" },
    { id = "show_weights", type = "bool", default = false, group = "Scale", label = "Each pan shows what it holds" },
    { id = "beam", type = "list", group = "Scale", label = "The beam's box (x, y, w, h); false: none" },
    { id = "weigh_button", type = "bool", group = "Scale", label = "The scale moves only when Weigh is pressed (default: for odd)" },
    { id = "weigh_label", type = "text", default = "Weigh", group = "Scale", label = "Weigh's word" },
    { id = "weigh_box", type = "list", group = "Scale", label = "Weigh's box (x, y, w, h)" },
    { id = "odd", type = "text", default = "random", group = "Odd one", label = "The odd piece's id, or random" },
    { id = "odd_dir", type = "choice", choices = { "heavier", "lighter", "random" }, default = "random", group = "Odd one" },
    { id = "odd_by", type = "number", default = 1, group = "Odd one", label = "How much the odd one differs" },
    { id = "weighings", type = "int", default = 0, min = 0, by_level = true, group = "Odd one", label = "Weighings allowed (0: any)" },
    { id = "limit_outcome", type = "function", form = "list", group = "Odd one", label = "What weighing past the limit does once lost (default: lose's outcome)" },
    { id = "say_which", type = "bool", default = false, group = "Odd one", label = "Two answer places: heavier and lighter" },
    { id = "answer", type = "list", group = "Odd one", label = "The answer place's box (x, y, w, h, label)" },
}

preset("balance", {
    placing = true,
    schema = schema(BALANCE_SCHEMA, "every_change, or try for odd"),
    expand = function(o)
        local W = area().w
        local odd = o.goal == "odd"
        local weigh = o.weigh_button
        if weigh == nil then weigh = odd end
        local cfg = { preset = "balance", trash = {}, items = {}, weights = {}, left = {}, right = {}, pans = {}, weigh = weigh,
            weighings = o.weighings, limit_outcome = o.limit_outcome, odd = odd and o.odd or nil, odd_dir = o.odd_dir,
            odd_by = o.odd_by, use_items = o.use_items, source_ids = {} }
        local m = { structures = {}, parts = {}, layout = {}, arrange = cfg }
        local pans = as_list(o.pans)
        if #pans == 0 then pans = { { id = "left", side = "left", x = 140, y = 200 }, { id = "right", side = "right", x = W - 300, y = 200 } } end
        local boxes = in_row(pans, 200, 160, 100, 40)
        local list, targets = {}, {}
        for i, pan in ipairs(pans) do
            local id = tostring(pan.id or i)
            local place = "pan:" .. id
            local b = boxes[i]
            list[#list + 1] = { id = id, x = b.x, y = b.y, w = b.w, h = b.h, accepts = pan.accepts, capacity = pan.capacity or 0 }
            local side = pan.side or (i == 1 and "left") or (i == 2 and "right") or nil
            if side == "left" then cfg.left[#cfg.left + 1] = place elseif side == "right" then cfg.right[#cfg.right + 1] = place end
            if pan.target ~= nil then targets[place] = pan.target end
            cfg.pans[#cfg.pans + 1] = place
            local look = { label = pan.label, color = pan.color, picture = pan.picture, looks = pan.looks }
            if o.show_weights then look.show = "total" end
            if next(look) then m.layout[place] = look end
        end
        m.structures[#m.structures + 1] = { kind = "slots", id = "pans", prefix = "pan", places = list }
        local pieces, facts = piece_list(o.pieces)
        local ids, needs = {}, {}
        for _, pc in ipairs(pieces) do
            local f = facts[pc.id]
            cfg.weights[pc.id] = f.weight or o.weight
            if f.item then cfg.items[pc.id] = f.item end
            ids[#ids + 1] = pc.id
            needs[pc.id] = f.needs
        end
        local tx, ty, tw, th = box(o.tray, 40, 340, W - 80, 80)
        m.structures[#m.structures + 1] = { kind = "tray", id = "tray", prefix = "tray", x = tx, y = ty, w = tw, h = th, pieces = pieces }
        local drop_on = { "pan:*", "tray", "bin:*", "answer:*" }
        if type(o.bin) == "table" then
            local x, y, w, h = box(o.bin, W - 110, 110, 80, 70)
            m.structures[#m.structures + 1] = { kind = "slots", id = "bin", prefix = "bin", count = 1, capacity = 0, x = x, y = y, w = w, h = h }
            cfg.trash["bin:1"] = true
            m.layout["bin:1"] = { label = o.bin.label, color = o.bin.color }
        end
        if o.beam ~= false then
            local x, y, w, h = box(o.beam, math.floor(W / 2) - 160, 130, 320, 60)
            m.parts[#m.parts + 1] = { id = "beam", x = x, y = y, w = w, h = h, look_kind = "scale_beam", values = { tilt = "level" } }
        end
        if weigh then
            local x, y, w, h = box(o.weigh_box, math.floor(W / 2) - 50, 260, 100, 36)
            m.parts[#m.parts + 1] = { id = "weigh", x = x, y = y, w = w, h = h, label = o.weigh_label, look_kind = "button_face",
                takes = { "press" } }
        end
        local goals
        local check = "every_change"
        if odd then
            check = "try"
            local ax, ay, aw, ah = box(o.answer, W - 130, 110, 100, 80)
            if o.say_which then
                m.structures[#m.structures + 1] = { kind = "slots", id = "answer", prefix = "answer", capacity = 1,
                    places = { { id = "heavier", x = ax, y = ay, w = aw, h = ah }, { id = "lighter", x = ax, y = ay + ah + 12, w = aw, h = ah } } }
                goals = { { kind = "odd_found", heavier = "answer:heavier", lighter = "answer:lighter" } }
            else
                m.structures[#m.structures + 1] = { kind = "slots", id = "answer", prefix = "answer", capacity = 1,
                    places = { { id = "1", x = ax, y = ay, w = aw, h = ah } } }
                goals = { { kind = "odd_found", answer = "answer:1" } }
                if type(o.answer) == "table" and o.answer.label then m.layout["answer:1"] = { label = o.answer.label } end
            end
        elseif o.goal == "targets" then
            goals = { { kind = "pans_balance", targets = targets, tolerance = o.tolerance } }
        else
            goals = { { kind = "pans_balance", left = cfg.left, right = cfg.right, use_all = o.use_all, pieces = ids,
                tolerance = o.tolerance } }
        end
        m.takes = move_takes(ids, needs, {}, drop_on, o.move_by)
        return with_rules(o, m, goals, nil, check)
    end,
})

local function tilt_of(p, cfg)
    local l = pan_total(p, cfg.left)
    local r = pan_total(p, cfg.right)
    return (l > r + 1e-9 and "left") or (r > l + 1e-9 and "right") or "level", l, r
end

OWN.balance = {
    press = function(p, id) if id == "weigh" then OWN.balance.weigh(p) end end,
    enter = function(p, a)
        local cfg = a.cfg
        local ids = {}
        for id in pairs(cfg.weights) do ids[#ids + 1] = id end
        if K.sort_ids then K.sort_ids(ids) else table.sort(ids) end
        local odd
        if cfg.odd ~= nil then
            odd = cfg.odd
            if odd == "random" and #ids > 0 then odd = ids[K.random(#ids)] end
        end
        local dir = cfg.odd_dir
        if dir == "random" then dir = K.random(2) == 1 and "heavier" or "lighter" end
        for _, id in ipairs(ids) do
            local w = cfg.weights[id]
            local v = { weight = w }
            if id == odd then
                v.weight = w + (dir == "lighter" and -cfg.odd_by or cfg.odd_by)
                v.odd = dir
            end
            K.init(p, id, v)
        end
        a.used_weighings = 0
        if cfg.weigh then K.init(p, "weigh", { count = 0, left = cfg.weighings > 0 and cfg.weighings or nil }) end
    end,
    tick = function(p, ms, a)
        for _, place in ipairs(a.cfg.pans) do K.set(p, place, "total", round(pan_total(p, place))) end
        if not a.cfg.weigh then
            local t = tilt_of(p, a.cfg)
            K.set(p, "beam", "tilt", t)
        end
    end,
    move = function(p, piece, data, a)
        if a.cfg.weigh and (has(a.cfg.pans, data.from) or has(a.cfg.pans, data.to)) then K.set(p, "beam", "tilt", "level") end
    end,
    reset = function(p, a)
        a.used_weighings = 0
    end,
    -- (Weighing: the beam shows which side is heavier; past the weighings allowed, the puzzle is lost.)
    weigh = function(p)
        local a = A(p)
        if not a or R.puzzle ~= p or p.solving then return end
        local cfg = a.cfg
        if cfg.weighings > 0 and a.used_weighings >= cfg.weighings then
            local out = cfg.limit_outcome
            if out == nil and type(p.make.lose) == "table" then out = p.make.lose.outcome end
            K.lose(p, out ~= nil and function(pp) K.run_outcome(pp, out) end or nil)
            return
        end
        a.used_weighings = a.used_weighings + 1
        local t, l, r = tilt_of(p, cfg)
        K.set(p, "beam", "tilt", t)
        K.set(p, "weigh", "count", a.used_weighings)
        if cfg.weighings > 0 then K.set(p, "weigh", "left", cfg.weighings - a.used_weighings) end
        K.emit(p, "weigh", "weigh", { tilt = t, left = l, right = r })
    end,
}

-- ── levels ──────────────────────────────────────────────────────────────────
local LEVELS_SCHEMA = {
    { id = "bars", type = "list", group = "Bars",
        label = "Bars (id, x, y, w, h, min, max, step, start, target, tolerance, label, color, picture, looks)" },
    { id = "control", type = "choice", choices = { "arrows", "click", "drag", "hold", "switches" }, default = "arrows", group = "Bars",
        label = "Set by arrows, clicks on the bar (top up, bottom down), drags, holding, or switches" },
    { id = "min", type = "number", default = 0, group = "Bars" },
    { id = "max", type = "number", default = 10, group = "Bars" },
    { id = "step", type = "number", default = 1, min = 0, group = "Bars" },
    { id = "start", type = "number", default = 0, group = "Bars" },
    { id = "bar_w", type = "number", default = 60, min = 1, group = "Bars" },
    { id = "bar_h", type = "number", default = 200, min = 1, group = "Bars" },
    { id = "numbers", type = "bool", default = true, group = "Bars", label = "Values written on the bars" },
    { id = "hold_rate", type = "number", default = 5, group = "Holding", label = "Fills a second" },
    { id = "hold_release", type = "choice", choices = { "keep", "drain" }, default = "keep", group = "Holding", label = "Let go" },
    { id = "drain", type = "number", default = 5, min = 0, group = "Holding", label = "Drains a second" },
    { id = "switches", type = "list", group = "Switches", label = "Switches (id, x, y, w, h, label, adds = { bar = n })" },
    { id = "tolerance", type = "number", default = 0, min = 0, by_level = true, group = "Judging", label = "How close is right" },
    { id = "results", type = "bool", default = true, group = "Judging", label = "A wrong test marks each bar and says higher or lower" },
    { id = "result_words", type = "list", default = { higher = "higher", lower = "lower", right = "right" }, group = "Judging" },
    { id = "closeness", type = "bool", default = false, group = "Judging", label = "A readout of closeness (0 to 100)" },
    { id = "close_at", type = "number", default = 80, min = 0, max = 100, group = "Judging", label = "Close from" },
    { id = "close_text", type = "text", group = "Judging", label = "Said on a wrong test that is close" },
    { id = "test_label", type = "text", group = "Judging", label = "The test control's word" },
    { id = "test_sound", type = "sound", group = "Judging", label = "Played as a test is judged" },
}

local levels_answer
preset("levels", {
    solve = function(p) return levels_answer(p) end,
    schema = schema(LEVELS_SCHEMA, "try"),
    expand = function(o)
        local W = area().w
        local cfg = { preset = "levels", bars = {}, order = {}, switches = {}, control = o.control, results = o.results,
            words = o.result_words, close_at = o.close_at, close_text = o.close_text, test_sound = o.test_sound }
        local m = { parts = {}, takes = {}, layout = {}, arrange = cfg, try_label = o.test_label }
        local bars = as_list(o.bars)
        local boxes = in_row(bars, 110, o.bar_w, o.bar_h, 60)
        local goal_bars = {}
        for i, b in ipairs(bars) do
            local id = "bar:" .. tostring(b.id or i)
            local lo, hi, step = b.min or o.min, b.max or o.max, b.step or o.step
            local start = b.start or o.start
            local allowed
            if step and step > 0 and (hi - lo) / step <= 1000 then
                allowed = {}
                for v = lo, hi + 1e-9, step do allowed[#allowed + 1] = round(v) end
            end
            local bx = boxes[i]
            m.parts[#m.parts + 1] = { id = id, x = bx.x, y = bx.y, w = bx.w, h = bx.h, look_kind = "level_bar", value = start,
                min = lo, max = hi, allowed = o.control ~= "hold" and allowed or nil, wrap = false, label = b.label,
                color = b.color, picture = b.picture, looks = b.looks, numbers = o.numbers,
                inert = true }
            goal_bars[id] = { target = b.target or 0, tolerance = b.tolerance or o.tolerance }
            cfg.bars[id] = { min = lo, max = hi, start = start, target = b.target or 0, tolerance = b.tolerance or o.tolerance }
            cfg.order[#cfg.order + 1] = id
            if o.control == "arrows" then
                local up, down = "up:" .. tostring(b.id or i), "down:" .. tostring(b.id or i)
                m.parts[#m.parts + 1] = { id = up, x = bx.x, y = bx.y - 40, w = bx.w, h = 32, label = "+", look_kind = "button_face", inert = true }
                m.parts[#m.parts + 1] = { id = down, x = bx.x, y = bx.y + bx.h + 28, w = bx.w, h = 32, label = "-", look_kind = "button_face", inert = true }
                m.takes[#m.takes + 1] = { take = "cycle", parts = up, target = id, step = 1, wrap = false }
                m.takes[#m.takes + 1] = { take = "cycle", parts = down, target = id, step = -1, wrap = false }
            elseif o.control == "click" then
                m.takes[#m.takes + 1] = { take = "cycle", parts = id, areas = "halves", wrap = false }
            elseif o.control == "drag" then
                m.takes[#m.takes + 1] = { take = "cycle", parts = id, drag_to_turn = true, wrap = false }
            elseif o.control == "hold" then
                m.takes[#m.takes + 1] = { take = "hold", parts = id, rate = o.hold_rate, min = lo, max = hi, release = o.hold_release,
                    drain = o.drain }
            end
            if o.results then
                m.parts[#m.parts + 1] = { id = "result:" .. tostring(b.id or i), x = bx.x - 20, y = bx.y + bx.h + 64, w = bx.w + 40, h = 22,
                    show = "result", label = "", color = { 0, 0, 0, 0 } }
            end
        end
        local sws = as_list(o.switches)
        local sboxes = in_row(sws, 380, 70, 40, 16)
        for i, s in ipairs(sws) do
            local id = "switch:" .. tostring(s.id or i)
            local b = sboxes[i]
            m.parts[#m.parts + 1] = { id = id, x = b.x, y = b.y, w = b.w, h = b.h, label = s.label, color = s.color or R.theme.control,
                picture = s.picture, looks = s.looks or { lit = { color = R.theme.mark } }, value = false, inert = true }
            local adds = {}
            for k, v in pairs(type(s.adds) == "table" and s.adds or {}) do
                local bid = tostring(k)
                adds[bid:match("^bar:") and bid or ("bar:" .. bid)] = v
            end
            cfg.switches[#cfg.switches + 1] = { id = id, adds = adds }
        end
        if #sws > 0 then m.takes[#m.takes + 1] = { take = "toggle", parts = "switch:*" } end
        if o.closeness then
            m.parts[#m.parts + 1] = { id = "closeness", x = 20, y = 56, w = 120, h = 24, show = "value", value = 0, color = R.theme.raised }
        end
        return with_rules(o, m, { { kind = "bars_set", bars = goal_bars } }, nil, "try")
    end,
})

-- The answer, for the solver: with switches, the set of switches whose adds bring every bar to its target (each
-- switch clicked whose state differs); with arrows, each bar's + or - clicked as often as it is steps away; held
-- bars held as long as their rate takes to reach the target; then Try where there is one. Other controls: none.
function levels_answer(p)
    local a = A(p)
    if not a then return nil end
    local cfg = a.cfg
    local out = {}
    local function right_with(add)
        for _, id in ipairs(cfg.order) do
            local b = cfg.bars[id]
            local v = math.max(b.min, math.min(b.max, round(b.start + (add[id] or 0))))
            if math.abs(v - b.target) > (b.tolerance or 0) + 1e-9 then return false end
        end
        return true
    end
    if cfg.control == "switches" then
        local sws = cfg.switches
        if #sws > 16 then return nil end
        for mask = 0, 2 ^ #sws - 1 do
            local add, on = {}, {}
            for i, s in ipairs(sws) do
                on[i] = math.floor(mask / 2 ^ (i - 1)) % 2 == 1
                if on[i] then
                    for bid, n in pairs(s.adds) do add[bid] = (add[bid] or 0) + n end
                end
            end
            if right_with(add) then
                for i, s in ipairs(sws) do
                    if on[i] ~= (K.get(p, s.id, "value") == true) then out[#out + 1] = "click puzzle:" .. s.id end
                end
                return K.solve_try(out)
            end
        end
        return nil
    end
    for _, id in ipairs(cfg.order) do
        local b = cfg.bars[id]
        local v = tonumber(K.get(p, id, "value")) or b.start
        local name = id:sub(5)
        if cfg.control == "arrows" then
            local step = 1
            for _, t in ipairs(type(p.make.takes) == "table" and p.make.takes or {}) do
                if type(t) == "table" and t.parts == "up:" .. name and tonumber(t.step) then step = math.abs(tonumber(t.step)) end
            end
            local allowed = p.by_id and p.by_id[id] and p.by_id[id].allowed
            if type(allowed) == "table" and #allowed > 1 then step = math.abs(allowed[2] - allowed[1]) end
            local n = math.floor(math.abs(b.target - v) / step + 0.5)
            for _ = 1, n do out[#out + 1] = "click puzzle:" .. (b.target > v and "up:" or "down:") .. name end
        elseif cfg.control == "hold" then
            local rate
            for _, t in ipairs(type(p.make.takes) == "table" and p.make.takes or {}) do
                if type(t) == "table" and t.take == "hold" and t.parts == id then rate = tonumber(t.rate) end
            end
            if not rate or rate <= 0 or b.target < v then return nil end
            if b.target > v then out[#out + 1] = "hold puzzle:" .. id .. " " .. math.floor((b.target - v) / rate * 1000 + 0.5) end
        else
            return nil
        end
    end
    return K.solve_try(out)
end

local function closeness(p, cfg)
    local sum, n = 0, 0
    for _, id in ipairs(cfg.order) do
        local b = cfg.bars[id]
        local v = tonumber(K.get(p, id, "value")) or 0
        local span = b.max - b.min
        sum = sum + (span > 0 and math.max(0, 1 - math.abs(v - b.target) / span) or (v == b.target and 1 or 0))
        n = n + 1
    end
    return n > 0 and math.floor(100 * sum / n + 0.5) or 0
end

OWN.levels = {
    enter = function(p, a)
        K.on(p, "wrong", function(pp)
            local cfg = a.cfg
            if cfg.test_sound then neo.sound(cfg.test_sound) end
            if not cfg.results then return end
            for _, id in ipairs(cfg.order) do
                local b = cfg.bars[id]
                local v = tonumber(K.get(pp, id, "value")) or 0
                local rid = "result:" .. id:sub(5)
                local words = type(cfg.words) == "table" and cfg.words or {}
                if bar_right(pp, id, b) then
                    a.correct[id] = true
                    K.set(pp, rid, "result", words.right or "right")
                else
                    a.correct[id] = nil
                    R.part_state(pp, id).wrong_until = pp.clock + 900
                    K.set(pp, rid, "result", v < b.target and (words.higher or "higher") or (words.lower or "lower"))
                end
            end
        end)
        K.on(p, "solved", function() if a.cfg.test_sound then neo.sound(a.cfg.test_sound) end end)
    end,
    tick = function(p, ms, a)
        local cfg = a.cfg
        if cfg.control == "switches" or #cfg.switches > 0 then
            local add = {}
            for _, s in ipairs(cfg.switches) do
                if K.get(p, s.id, "value") == true then
                    for bid, n in pairs(s.adds) do add[bid] = (add[bid] or 0) + n end
                end
            end
            if cfg.control == "switches" then
                for _, id in ipairs(cfg.order) do
                    local b = cfg.bars[id]
                    K.set(p, id, "value", math.max(b.min, math.min(b.max, round(b.start + (add[id] or 0)))))
                end
            end
        end
        a.closeness = closeness(p, cfg)
        if p.state.parts.closeness or (p.by_id and p.by_id.closeness) then K.set(p, "closeness", "value", a.closeness) end
    end,
    verdict = function(p, a)
        local cfg = a.cfg
        if cfg.close_text and closeness(p, cfg) >= (cfg.close_at or 80) then return cfg.close_text end
        return nil
    end,
    reset = function(p, a)
        for _, id in ipairs(a.cfg.order) do
            local ps = R.part_state(p, id)
            ps.wrong_until = nil
        end
    end,
}

-- ── sums ────────────────────────────────────────────────────────────────────
local SUMS_SCHEMA = {
    { id = "grid", type = "list", group = "Board", label = "The grid (rows, cols, cell_size, x, y, holes)" },
    { id = "mode", type = "choice", choices = { "place", "set", "switch", "flaps" }, default = "place", group = "Board",
        label = "Pieces placed in cells, cells set by clicks, cells opened and shut, or hinged flaps flipped over",
        help = "place: numbered pieces put in cells; set: a click steps a cell's value; switch: cells opened and shut; flaps: each cell's numbered flap flipped over onto its hinge neighbor and back (effect flap_over)." },
    { id = "hinges", type = "grid", by_level = true, group = "Board", label = "Each flap's hinge (flaps: rows of N, E, S, W; . none)",
        help = "The side each cell's flap is hinged on, the way it flips over (flaps mode): N, E, S or W (or up, right, down, left); . or none: the flap does not flip." },
    { id = "values", type = "grid", by_level = true, group = "Board", label = "Each cell's value (rows of numbers; a row may be text)" },
    { id = "fixed", type = "list", group = "Board", label = "Cells given and fixed (R:C)" },
    { id = "choices", type = "list", default = { 1, 2, 3, 4, 5, 6, 7, 8, 9 }, group = "Board", label = "The values a cell is set to, in turn" },
    { id = "count", type = "choice", choices = { "open", "shut" }, default = "open", group = "Board", label = "Switched cells counted while" },
    { id = "pieces", type = "list", group = "Board", label = "Pieces to place (numbers, or value, label, kind, color)" },
    { id = "tray", type = "list", group = "Board", label = "The tray's box (x, y, w, h)" },
    { id = "move_by", type = "choice", choices = { "both", "click", "drag" }, default = "both", group = "Board", label = "Pieces moved by" },
    { id = "row_totals", type = "list", by_level = true, group = "Totals", label = "Each row's total (false: none)" },
    { id = "col_totals", type = "list", by_level = true, group = "Totals", label = "Each column's total (false: none)" },
    { id = "groups", type = "list", by_level = true, group = "Totals", label = "More groups (id, parts, total, x, y)" },
    { id = "distinct", type = "bool", default = false, group = "Totals", label = "No value twice in a group" },
    { id = "filled", type = "bool", default = false, group = "Totals", label = "Every cell of a group holds a value" },
    { id = "readouts", type = "bool", default = true, group = "Totals", label = "Each group's sum shown beside it" },
    { id = "marks", type = "bool", default = true, group = "Totals", label = "Groups at their totals are marked" },
}

-- A grid of values given as rows: lists of numbers, or texts of numbers apart by spaces or commas.
local function rows_of(v)
    local out = {}
    if type(v) == "string" then
        local rows = {}
        for line in v:gmatch("[^\n]+") do rows[#rows + 1] = line end
        v = rows
    end
    for r, row in ipairs(as_list(v)) do
        if type(row) == "string" then
            local t = {}
            for x in row:gmatch("[^%s,]+") do t[#t + 1] = tonumber(x) or x end
            row = t
        end
        out[r] = row
    end
    return out
end

-- ── flap_over: numbered flaps flipped over onto a neighbor and back ──────────
-- Each place of `parts` keeps a stack of flaps (its value `stack`: the flaps' home places as R:C, the top last),
-- starting with its own. A press on a place takes its top flap: a flap at home flips over onto the place its
-- `hinge` value names (up, right, down, left, on the place's structure) and lies on top there; a flap lying away
-- flips back home and lies on top there. A place's value `top` is the number (`own`) of the flap on top, `covered`
-- is true while that flap is not its own, and `value` is its own number while its own flap is home and on top, else
-- 0 (what group sums read). Each flip raises `flipped` ({ from, to }).
local HINGE = { N = "up", E = "right", S = "down", W = "left", UP = "up", RIGHT = "right", DOWN = "down", LEFT = "left" }
K.add_event("flipped")

local function stack_of(p, id)
    local out = {}
    for x in tostring(K.get(p, id, "stack") or ""):gmatch("[^,]+") do out[#out + 1] = x end
    return out
end

K.register("effect", "flap_over", {
    schema = {
        { id = "parts", type = "text", default = "cell:*", label = "Places with flaps (selector)",
            help = "The places that hold flaps: each starts with its own flap (values own, hinge) on its stack." },
        { id = "on", type = "list", default = { "press" }, label = "When (events)",
            help = "The events on a place that flip its top flap." },
        { id = "prefix", type = "text", default = "cell", label = "Place ids (PREFIX:R:C)",
            help = "The first part of the places' ids; a flap is named by its home's R:C." },
    },
    bind = function(p, spec)
        local function place_of(home) return spec.prefix .. ":" .. home end
        local function show(id)
            local st = stack_of(p, id)
            local top = st[#st]
            local own = id:sub(#spec.prefix + 2)
            K.set(p, id, "top", top and K.get(p, place_of(top), "own") or 0)
            K.set(p, id, "covered", top ~= nil and top ~= own)
            K.set(p, id, "value", top == own and (K.get(p, id, "own") or 0) or 0)
        end
        for _, e in ipairs(as_list(spec.on)) do
            K.add_event(e)
            K.on(p, e, function(pp, event, id)
                if pp ~= p or not id or not K.matches(p, spec.parts, id) then return end
                local st = stack_of(p, id)
                local f = st[#st]
                if not f then return end
                local home = place_of(f)
                local to
                if home == id then
                    local d = K.get(p, id, "hinge")
                    to = d and d ~= "" and K.step(p, id, d) or nil
                else
                    to = home
                end
                if not to or not K.matches(p, spec.parts, to) then return end
                st[#st] = nil
                K.set(p, id, "stack", table.concat(st, ","))
                local there = stack_of(p, to)
                there[#there + 1] = f
                K.set(p, to, "stack", table.concat(there, ","))
                show(id)
                show(to)
                K.emit(p, "flipped", id, { from = id, to = to })
            end)
        end
    end,
})

preset("sums", {
    placing = true,
    schema = schema(SUMS_SCHEMA, "every_change"),
    expand = function(o)
        local W = area().w
        local g = type(o.grid) == "table" and o.grid or {}
        local vals = rows_of(o.values)
        local rows = g.rows or #vals
        if rows == 0 then rows = 3 end
        local cols = g.cols or (vals[1] and #vals[1]) or 3
        local size = g.cell_size or 64
        local gx = g.x or math.floor((W - cols * size) / 2) - 40
        local gy = g.y or 100
        local cfg = { preset = "sums", readouts = {}, marks = o.marks, source_ids = {} }
        local m = { structures = { { kind = "grid", rows = rows, cols = cols, cell_size = size, x = gx, y = gy, holes = g.holes } },
            parts = {}, layout = {}, takes = {}, arrange = cfg }
        local fixed = {}
        for _, f in ipairs(as_list(o.fixed)) do fixed["cell:" .. tostring(f)] = true end
        local hinges = {}
        for r, row in ipairs(as_list(o.hinges)) do
            if type(row) == "string" and not row:find("[%s,]") then
                hinges[r] = {}
                for ch in row:gmatch(".") do hinges[r][#hinges[r] + 1] = ch end
            else
                hinges[r] = rows_of({ row })[1] or {}
            end
        end
        for r = 1, rows do
            for c = 1, cols do
                local id = "cell:" .. r .. ":" .. c
                local v = vals[r] and vals[r][c]
                if type(v) ~= "number" then v = nil end
                local entry = { show = o.mode ~= "place" and "value" or nil, value = (o.mode ~= "place") and (v or (o.mode == "set" and 0 or nil)) or nil }
                if o.mode == "flaps" then
                    local hinge = HINGE[tostring((hinges[r] or {})[c] or ""):upper()]
                    entry.show = "top"
                    entry.values = { own = v or 0, top = v or 0, stack = r .. ":" .. c, covered = false, hinge = hinge or "" }
                    entry.looks = { by_covered = { [tostring(true)] = { color = { 120, 96, 60 } } } }
                end
                if o.mode == "switch" then
                    entry.values = { open = o.count ~= "open" }
                    entry.looks = { by_open = { [tostring(true)] = { color = { 90, 140, 90 } } } }
                end
                if fixed[id] then entry.color = R.theme.disabled end
                m.layout[id] = entry
                if not fixed[id] then
                    if o.mode == "set" then
                        m.takes[#m.takes + 1] = { take = "cycle", parts = id, values = concat({ 0 }, o.choices) }
                    elseif o.mode == "switch" then
                        m.takes[#m.takes + 1] = { take = "toggle", parts = id, name = "open", show = "none" }
                    elseif o.mode == "flaps" then
                        m.takes[#m.takes + 1] = { take = "press", parts = id }
                    end
                end
            end
        end
        local ids, needs = {}, {}
        if o.mode == "place" then
            local list = {}
            for i, s in ipairs(as_list(o.pieces)) do
                local t = type(s) == "table" and copy(s) or { value = tonumber(s) or s }
                t.id = t.id or ("piece:" .. i)
                if t.label == nil and t.value ~= nil then t.label = tostring(t.value) end
                list[#list + 1] = t
                ids[#ids + 1] = t.id
            end
            local tx, ty, tw, th = box(o.tray, 40, 350, W - 80, 76)
            m.structures[#m.structures + 1] = { kind = "tray", id = "tray", prefix = "tray", x = tx, y = ty, w = tw, h = th, pieces = list }
            for _, t in ipairs(move_takes(ids, needs, {}, { "cell:*", "tray" }, o.move_by)) do m.takes[#m.takes + 1] = t end
        end
        -- (The groups: rows, columns and more, each with a readout part beside it.)
        local groups = {}
        local function add_group(gid, list, total, rx, ry)
            groups[#groups + 1] = { ids = list, total = total }
            if o.readouts then
                local rid = "sum:" .. gid
                m.parts[#m.parts + 1] = { id = rid, x = rx, y = ry, w = 56, h = 28, show = "value", value = 0, color = R.theme.raised }
                cfg.readouts[#cfg.readouts + 1] = { id = rid, group = #groups, total = total }
            end
        end
        for r, total in ipairs(as_list(o.row_totals)) do
            if total ~= false then
                local list = {}
                for c = 1, cols do list[#list + 1] = "cell:" .. r .. ":" .. c end
                add_group("row:" .. r, list, total, gx + cols * size + 10, gy + (r - 1) * size + math.floor(size / 2) - 14)
            end
        end
        for c, total in ipairs(as_list(o.col_totals)) do
            if total ~= false then
                local list = {}
                for r = 1, rows do list[#list + 1] = "cell:" .. r .. ":" .. c end
                add_group("col:" .. c, list, total, gx + (c - 1) * size + math.floor((size - 56) / 2), gy + rows * size + 8)
            end
        end
        for i, gr in ipairs(as_list(o.groups)) do
            local list = {}
            for _, x in ipairs(as_list(gr.parts)) do list[#list + 1] = tostring(x):match(":") and tostring(x) or ("cell:" .. tostring(x)) end
            add_group(tostring(gr.id or i), list, gr.total or 0, gr.x or 20, gr.y or (100 + (i - 1) * 36))
        end
        if o.mode == "flaps" then m.effects = { { kind = "flap_over", parts = "cell:*" } } end
        cfg.goal = { kind = "group_sums", groups = groups, read = o.mode == "place" and "contents" or "self",
            only = o.mode == "switch" and "open" or nil, only_is = o.mode == "switch" and (o.count == "open") or nil,
            distinct = o.distinct, filled = o.filled, blank = o.mode == "set" and 0 or nil }
        return with_rules(o, m, { cfg.goal }, nil, "every_change")
    end,
})

OWN.sums = {
    tick = function(p, ms, a)
        local spec = a.cfg.goal
        for _, r in ipairs(a.cfg.readouts) do
            local g = spec.groups[r.group]
            K.set(p, r.id, "value", round(group_sum(p, spec, g)))
            a.correct[r.id] = (a.cfg.marks ~= false and group_right(p, spec, g)) or nil
        end
    end,
}

-- ── strands ─────────────────────────────────────────────────────────────────
local STRANDS_SCHEMA = {
    { id = "strands", type = "list", group = "Strands", label = "Strands (id, length, design = kinds, x, y, dir = row or column)" },
    { id = "bins", type = "list", group = "Strands", label = "Bins of beads (id, kind, color, label, count, x, y, w, h, picture)" },
    { id = "beads", type = "list", group = "Strands", label = "Beads already strung (id, kind, color, label, at)" },
    { id = "bead_size", type = "number", default = 44, min = 1, group = "Strands" },
    { id = "in_turn", type = "bool", default = true, group = "Strands",
        label = "Beads go on at the strand's end and come off from it" },
    { id = "move_by", type = "choice", choices = { "both", "click", "drag" }, default = "click", group = "Strands", label = "Beads moved by" },
    { id = "any_order", type = "bool", default = false, group = "Judging", label = "Designs met by the strands in any order" },
    { id = "reverse_ok", type = "bool", default = false, group = "Judging", label = "A design read either way" },
    { id = "by", type = "text", default = "kind", group = "Judging", label = "A bead's value compared" },
    { id = "verdict", type = "choice", choices = { "right", "close", "count" }, default = "right", group = "Judging",
        label = "A wrong try says: wrong, close (from close_at), or how many beads are right" },
    { id = "close_at", type = "number", default = 0.5, min = 0, max = 1, group = "Judging" },
    { id = "close_text", type = "text", default = "Close, but not quite.", group = "Judging" },
    { id = "count_text", type = "text", default = "{n} of {total} are right.", group = "Judging" },
}

preset("strands", {
    schema = schema(STRANDS_SCHEMA, "try"),
    expand = function(o)
        local W = area().w
        local cfg = { preset = "strands", strands = {}, in_turn = o.in_turn, verdict = o.verdict, close_at = o.close_at,
            close_text = o.close_text, count_text = o.count_text, source_ids = {} }
        local m = { structures = {}, parts = {}, layout = {}, arrange = cfg }
        local goal_strands = {}
        local s = o.bead_size
        local drop_on = {}
        for i, st in ipairs(as_list(o.strands)) do
            local sid = tostring(st.id or ("strand" .. i))
            local design = as_list(st.design)
            local n = st.length or #design
            if n < 1 then n = 1 end
            local x = st.x or math.floor((W - n * (s + 4)) / 2)
            local y = st.y or (110 + (i - 1) * (s + 30))
            m.structures[#m.structures + 1] = { kind = "slots", id = sid, prefix = sid, count = n, w = s, h = s, gap = 4, x = x, y = y,
                dir = st.dir, ordered = true }
            local places = {}
            for k = 1, n do places[k] = sid .. ":" .. k end
            goal_strands[#goal_strands + 1] = { places = places, design = design }
            cfg.strands[#cfg.strands + 1] = places
            drop_on[#drop_on + 1] = sid .. ":*"
        end
        local sources = {}
        for i, b in ipairs(as_list(o.bins)) do
            local spec = source_spec({ id = b.id or ("bin:" .. i), kind = b.kind, count = b.count, color = b.color, label = b.label,
                x = b.x or (40 + (i - 1) * 76), y = b.y or 360, w = b.w or 60, h = b.h or 60,
                piece = { kind = b.kind, color = b.color, label = b.bead_label, picture = b.picture, looks = b.looks } }, i)
            sources[#sources + 1] = spec
            cfg.source_ids[#cfg.source_ids + 1] = spec.id
        end
        local beads = piece_list(o.beads, "bead")
        if m.structures[1] then
            m.structures[1].sources = sources
            m.structures[1].pieces = beads
        end
        local ids = {}
        for _, b in ipairs(beads) do ids[#ids + 1] = b.id end
        local s_needs = {}
        for _, sp in ipairs(sources) do s_needs[#s_needs + 1] = { id = sp.id } end
        m.takes = move_takes(ids, {}, s_needs, drop_on, o.move_by)
        local goal = { kind = "strands_match", strands = goal_strands, by = o.by, any_order = o.any_order, reverse_ok = o.reverse_ok }
        cfg.goal = goal
        return with_rules(o, m, { goal }, nil, "try")
    end,
})

local function strand_of(a, place)
    for _, places in ipairs(a.cfg.strands) do
        for k, id in ipairs(places) do if id == place then return places, k end end
    end
    return nil
end

OWN.strands = {
    -- (Strung in turn: a bead put anywhere on a strand goes to its first empty place; only the last bead comes off.)
    move = function(p, piece, data, a)
        if not a.cfg.in_turn then return end
        local places, k = strand_of(a, data.to)
        if places then
            for i = 1, k - 1 do
                if K.top(p, places[i]) == nil then
                    K.put(p, piece, places[i], { force = true })
                    return
                end
            end
        end
        local from, j = strand_of(a, data.from)
        if from and data.to ~= nil then
            for i = j + 1, #from do
                if K.top(p, from[i]) ~= nil then
                    K.put(p, piece, data.from, { force = true })
                    return
                end
            end
        end
    end,
    verdict = function(p, a)
        local cfg = a.cfg
        if cfg.verdict == "right" then return nil end
        local n, total = strands_count(p, cfg.goal)
        if cfg.verdict == "count" then
            return (tostring(cfg.count_text):gsub("{n}", tostring(n)):gsub("{total}", tostring(total)))
        end
        if total > 0 and n / total >= (cfg.close_at or 0.5) then return cfg.close_text end
        return nil
    end,
}

-- ── pouring ─────────────────────────────────────────────────────────────────
local POURING_SCHEMA = {
    { id = "containers", type = "list", group = "Containers",
        label = "Containers (id, size, start: an amount or { liquid = amount }, liquid, x, y, w, h, label, color, picture)" },
    { id = "taps", type = "list", group = "Containers", label = "Taps that fill a container (id, liquid, x, y, w, h, label)" },
    { id = "drain", type = "list", group = "Containers", label = "A drain that empties one (x, y, w, h, label)" },
    { id = "liquids", type = "list", group = "Containers", label = "Liquids and their colors (id, color)" },
    { id = "liquid", type = "text", default = "water", group = "Containers", label = "The liquid when none is named" },
    { id = "unit_h", type = "number", default = 24, min = 1, group = "Containers", label = "A container's height for each unit of its size" },
    { id = "numbers", type = "bool", default = true, group = "Containers", label = "Amount and size written under each" },
    { id = "target", type = "number", by_level = true, group = "Goal", label = "The amount wanted" },
    { id = "target_in", type = "text", default = "any", group = "Goal", label = "The container that must hold it (any: one of them)" },
    { id = "targets", type = "list", by_level = true, group = "Goal", label = "An amount for each container (id = amount)" },
    { id = "mix", type = "list", by_level = true, group = "Goal", label = "A mix for each container (id = { liquid = amount })" },
    { id = "tolerance", type = "number", default = 0.001, min = 0, group = "Goal" },
}

preset("pouring", {
    schema = schema(POURING_SCHEMA, "every_change"),
    expand = function(o)
        local W = area().w
        local cfg = { preset = "pouring", sizes = {}, starts = {}, order = {}, taps = {}, colors = {}, liquids = {}, source_ids = {} }
        local m = { parts = {}, layout = {}, arrange = cfg }
        local seen = {}
        local function liquid(name)
            name = tostring(name or o.liquid)
            if not seen[name] then
                seen[name] = true
                cfg.liquids[#cfg.liquids + 1] = name
                cfg.colors[name] = false
            end
            return name
        end
        for _, l in ipairs(as_list(o.liquids)) do
            local name = type(l) == "table" and tostring(l.id) or tostring(l)
            liquid(name)
            if type(l) == "table" then cfg.colors[name] = l.color or false end
        end
        local cs = as_list(o.containers)
        local hs = {}
        for i, c in ipairs(cs) do hs[i] = { x = c.x, y = c.y, w = c.w or 80, h = c.h or math.floor((c.size or 1) * o.unit_h) } end
        local boxes = in_row(cs, 0, 80, 100, 50)
        local base = 330
        for i, c in ipairs(cs) do
            local id = "jug:" .. tostring(c.id or i)
            local b = boxes[i]
            local w, h = hs[i].w, hs[i].h
            local x, y = c.x or b.x, c.y or (base - h)
            local start = {}
            if type(c.start) == "table" then
                for l, v in pairs(c.start) do start[liquid(l)] = v end
            elseif (tonumber(c.start) or 0) > 0 then
                start[liquid(c.liquid)] = tonumber(c.start)
            end
            cfg.sizes[id] = c.size or 1
            cfg.starts[id] = start
            cfg.order[#cfg.order + 1] = id
            m.parts[#m.parts + 1] = { id = id, x = x, y = y, w = w, h = h, look_kind = "jug", size = c.size or 1, label = c.label,
                color = c.color, picture = c.picture, looks = c.looks, numbers = o.numbers,
                takes = { "press" } }
        end
        for i, t in ipairs(as_list(o.taps)) do
            local id = "tap:" .. tostring(t.id or i)
            local x, y, w, h = box(t, 40 + (i - 1) * 90, 60, 80, 40)
            cfg.taps[id] = { liquid = liquid(t.liquid) }
            m.parts[#m.parts + 1] = { id = id, x = x, y = y, w = w, h = h, label = t.label, color = t.color or "steel", picture = t.picture,
                looks = t.looks, takes = { "press" } }
        end
        if type(o.drain) == "table" then
            local x, y, w, h = box(o.drain, W - 120, 60, 90, 40)
            m.parts[#m.parts + 1] = { id = "drain", x = x, y = y, w = w, h = h, label = o.drain.label, color = o.drain.color or "slate",
                picture = o.drain.picture, takes = { "press" } }
        end
        if #cfg.liquids == 0 then liquid(o.liquid) end
        local goals = {}
        local tol = o.tolerance
        if o.target ~= nil then
            if o.target_in == "any" then
                local any = {}
                for _, id in ipairs(cfg.order) do
                    any[#any + 1] = { kind = "values", parts = { [id] = o.target }, name = "amount", tolerance = tol }
                end
                goals[#goals + 1] = { kind = "any", of = any }
            else
                local id = tostring(o.target_in)
                if not id:match("^jug:") then id = "jug:" .. id end
                goals[#goals + 1] = { kind = "values", parts = { [id] = o.target }, name = "amount", tolerance = tol }
            end
        end
        for k, v in pairs(type(o.targets) == "table" and o.targets or {}) do
            local id = tostring(k):match("^jug:") and tostring(k) or ("jug:" .. tostring(k))
            goals[#goals + 1] = { kind = "values", parts = { [id] = v }, name = "amount", tolerance = tol }
        end
        for k, mix in pairs(type(o.mix) == "table" and o.mix or {}) do
            local id = tostring(k):match("^jug:") and tostring(k) or ("jug:" .. tostring(k))
            for l, v in pairs(mix) do
                goals[#goals + 1] = { kind = "values", parts = { [id] = v }, name = "amount_" .. liquid(l), tolerance = tol }
            end
        end
        return with_rules(o, m, #goals > 0 and goals or nil, nil, "every_change")
    end,
})

local function fill_total(f)
    local s = 0
    for _, v in pairs(f or {}) do s = s + v end
    return s
end

local function show_fill(p, a, id)
    local f = a.fill[id] or {}
    K.set(p, id, "amount", round(fill_total(f)))
    for _, l in ipairs(a.cfg.liquids) do K.set(p, id, "amount_" .. l, round(f[l] or 0)) end
end

local function start_fill(p, a)
    a.fill = {}
    for _, id in ipairs(a.cfg.order) do
        a.fill[id] = copy(a.cfg.starts[id])
    end
end

OWN.pouring = {
    press = function(p, id)
        if id == "drain" or id:match("^jug:") or id:match("^tap:") then OWN.pouring.click(p, id) end
    end,
    enter = function(p, a)
        start_fill(p, a)
        for _, id in ipairs(a.cfg.order) do
            local f = a.fill[id]
            local v = { amount = round(fill_total(f)), size = a.cfg.sizes[id] }
            for _, l in ipairs(a.cfg.liquids) do v["amount_" .. l] = round(f[l] or 0) end
            K.init(p, id, v)
        end
    end,
    tick = function(p, ms, a)
        if a.kept_shown then return end
        a.kept_shown = true
        for _, id in ipairs(a.cfg.order) do show_fill(p, a, id) end
    end,
    reset = function(p, a)
        start_fill(p, a)
        for _, id in ipairs(a.cfg.order) do show_fill(p, a, id) end
    end,
    -- (A click chooses where to pour from, a second click pours it into another: until the first is empty or the
    -- second full. A tap fills what it is poured into; the drain empties what is poured into it.)
    click = function(p, id)
        local a = A(p)
        if not a or R.puzzle ~= p or p.solving then return end
        local from = a.selected
        if from == nil then
            if id ~= "drain" then a.selected = id end
            return
        end
        a.selected = nil
        if from == id or a.cfg.taps[id] then return end
        OWN.pouring.pour(p, from, id)
    end,
    pour = function(p, from, to)
        local a = A(p)
        local cfg = a.cfg
        local moved = 0
        if cfg.taps[from] then
            local g = a.fill[to]
            if not g then return false end
            local room = cfg.sizes[to] - fill_total(g)
            if room <= 1e-9 then return false end
            local l = cfg.taps[from].liquid
            g[l] = (g[l] or 0) + room
            moved = room
        elseif to == "drain" then
            moved = fill_total(a.fill[from])
            if moved <= 1e-9 then return false end
            a.fill[from] = {}
        else
            local f, g = a.fill[from], a.fill[to]
            if not f or not g then return false end
            local have = fill_total(f)
            moved = math.min(have, cfg.sizes[to] - fill_total(g))
            if moved <= 1e-9 then return false end
            for l, v in pairs(copy(f)) do
                local part = v * moved / have
                g[l] = (g[l] or 0) + part
                f[l] = v - part
                if f[l] <= 1e-9 then f[l] = nil end
            end
        end
        if a.fill[from] then show_fill(p, a, from) end
        if a.fill[to] then show_fill(p, a, to) end
        K.emit(p, "pour", to, { from = from, to = to, amount = round(moved) })
        return true
    end,
}

-- ── stacks ──────────────────────────────────────────────────────────────────
local STACKS_SCHEMA = {
    { id = "count", type = "int", default = 3, min = 1, group = "Stacks", label = "Stacks" },
    { id = "stacks", type = "list", group = "Stacks", label = "Stacks' boxes (id, x, y, w, h, accepts, capacity)" },
    { id = "stack_w", type = "number", default = 150, min = 1, group = "Stacks" },
    { id = "stack_h", type = "number", default = 200, min = 1, group = "Stacks" },
    { id = "piece_h", type = "number", default = 26, min = 1, group = "Stacks" },
    { id = "rule", type = "choice", choices = { "any", "smaller_on_larger", "same_kind" }, default = "smaller_on_larger", group = "Stacks" },
    { id = "discs", type = "int", default = 3, min = 1, by_level = true, group = "Pieces", label = "Discs on the first stack (when no pieces are given)" },
    { id = "pieces", type = "list", group = "Pieces", label = "Pieces (id, size, kind, label, color, at), bottom first" },
    { id = "move_by", type = "choice", choices = { "both", "click", "drag" }, default = "click", group = "Pieces", label = "Pieces moved by" },
    { id = "goal", type = "choice", choices = { "move_all", "order", "take_out" }, default = "move_all", group = "Goal",
        label = "Every piece onto one stack, a stack in an order, or one piece taken out" },
    { id = "to", type = "text", group = "Goal", label = "The stack they go to (default: the last)" },
    { id = "order", type = "list", group = "Goal", label = "The order wanted, bottom first (ids, or values by order_by)" },
    { id = "order_by", type = "text", group = "Goal", label = "The value the order compares (none: ids)" },
    { id = "item", type = "part", group = "Goal", label = "The piece to take out" },
    { id = "out", type = "list", group = "Goal", label = "The place it is taken out to (x, y, w, h, label)" },
    { id = "crane", type = "list", group = "Crane",
        label = "A crane moves the pieces (y, reach = { first, last }, start, claw_w, claw_h, grab_label); the player moves it left and right" },
}

preset("stacks", {
    placing = true,
    schema = schema(STACKS_SCHEMA, "every_change"),
    expand = function(o)
        local W = area().w
        local cfg = { preset = "stacks", source_ids = {} }
        local m = { structures = {}, parts = {}, layout = {}, arrange = cfg }
        local list = as_list(o.stacks)
        local n = #list > 0 and #list or o.count
        local given = {}
        for i = 1, n do given[i] = list[i] or {} end
        local boxes = in_row(given, 130, o.stack_w, o.stack_h, 30)
        local places, stack_ids = {}, {}
        for i, s in ipairs(given) do
            local sid = tostring(s.id or i)
            places[i] = { id = sid, x = boxes[i].x, y = boxes[i].y, w = boxes[i].w, h = boxes[i].h, accepts = s.accepts, capacity = s.capacity }
            stack_ids[i] = "stack:" .. sid
        end
        local pieces
        if #as_list(o.pieces) > 0 then
            pieces = piece_list(o.pieces)
        else
            pieces = {}
            local colors = { "red", "orange", "yellow", "green", "blue", "purple", "brass", "steel" }
            for k = 1, o.discs do
                local size = o.discs - k + 1
                pieces[k] = { id = "disc:" .. size, size = size, label = tostring(size), color = colors[(size - 1) % #colors + 1] }
            end
        end
        m.structures[1] = { kind = "stack", id = "stacks", prefix = "stack", places = places, rule = o.rule, piece_h = o.piece_h,
            pieces = pieces }
        local ids = {}
        for _, pc in ipairs(pieces) do ids[#ids + 1] = pc.id end
        local positions = {}
        for _, s in ipairs(stack_ids) do positions[#positions + 1] = s end
        if type(o.out) == "table" then
            local x, y, w, h = box(o.out, W - 120, 160, 90, 90)
            m.structures[#m.structures + 1] = { kind = "slots", id = "out", prefix = "out", count = 1, capacity = 1, x = x, y = y, w = w, h = h }
            if o.out.label then m.layout["out:1"] = { label = o.out.label } end
            positions[#positions + 1] = "out:1"
        end
        local to = o.to and ("stack:" .. tostring(o.to):gsub("^stack:", "")) or stack_ids[#stack_ids]
        local goals
        if o.goal == "order" then
            goals = { { kind = "stack_order", place = to, order = o.order, by = o.order_by } }
        elseif o.goal == "take_out" then
            goals = { { kind = "placed", homes = { [tostring(o.item)] = "out:1" } } }
        else
            local homes = {}
            for _, id in ipairs(ids) do homes[id] = to end
            goals = { { kind = "placed", homes = homes } }
        end
        if type(o.crane) == "table" then
            local c = o.crane
            local reach = type(c.reach) == "table" and c.reach or { 1, #positions }
            local cw, ch = c.claw_w or 90, c.claw_h or 40
            local cy = c.y or 60
            cfg.crane = { positions = positions, reach = { reach[1] or 1, reach[2] or #positions }, start = c.start or 1,
                y = cy, w = cw, h = ch }
            m.structures[#m.structures + 1] = { kind = "slots", id = "claw", prefix = "claw", count = 1, capacity = 1, x = 0, y = cy,
                w = cw, h = ch }
            m.parts[#m.parts + 1] = { id = "crane:left", x = 20, y = 440, w = 60, h = 36, label = "<", look_kind = "button_face",
                takes = { "press" } }
            m.parts[#m.parts + 1] = { id = "crane:right", x = 90, y = 440, w = 60, h = 36, label = ">", look_kind = "button_face",
                takes = { "press" } }
            m.parts[#m.parts + 1] = { id = "crane:grab", x = 160, y = 440, w = 90, h = 36, label = c.grab_label or "Grab", look_kind = "button_face",
                takes = { "press" } }
            for i = 1, #positions do
                m.parts[#m.parts + 1] = { id = "crane:at:" .. i, x = 0, y = cy - 30, w = 24, h = 20, color = R.theme.control,
                    stop = i, takes = { "press" } }
            end
            m.takes = {}
        else
            m.takes = move_takes(ids, {}, {}, { "stack:*", "out:*" }, o.move_by)
        end
        return with_rules(o, m, goals, nil, "every_change")
    end,
})

-- Where a place is drawn (its layout joined), for the crane above it.
local function drawn_box(p, id)
    local part = K.part and K.part(p, id)
    if part then return part.x, part.y, part.w, part.h end
    local info = K.place(p, id)
    if info then return info.x, info.y, info.w, info.h end
    return nil
end

OWN.stacks = {
    press = function(p, id, a)
        if id == "crane:left" then OWN.stacks.crane_to(p, (a.crane_at or 1) - 1)
        elseif id == "crane:right" then OWN.stacks.crane_to(p, (a.crane_at or 1) + 1)
        elseif id == "crane:grab" then OWN.stacks.grab(p)
        else
            local i = tonumber(id:match("^crane:at:(%d+)$") or "")
            if i then OWN.stacks.crane_to(p, i) end
        end
    end,
    enter = function(p, a)
        if a.cfg.crane then
            a.crane_at = a.cfg.crane.start
            K.init(p, "crane", { at = a.crane_at })
        end
    end,
    tick = function(p, ms, a)
        local c = a.cfg.crane
        if not c then return end
        local layout = K.own_layout(p)
        local x, _, w = drawn_box(p, c.positions[a.crane_at])
        if x then
            local entry = type(layout["claw:1"]) == "table" and layout["claw:1"] or {}
            entry.x, entry.y = math.floor(x + (w - c.w) / 2), c.y
            layout["claw:1"] = entry
        end
        for i, place in ipairs(c.positions) do
            local px, _, pw = drawn_box(p, place)
            if px then
                local e = type(layout["crane:at:" .. i]) == "table" and layout["crane:at:" .. i] or {}
                e.x = math.floor(px + pw / 2 - 12)
                e.color = i == a.crane_at and R.theme.mark or nil
                layout["crane:at:" .. i] = e
            end
        end
    end,
    reset = function(p, a)
        if a.cfg.crane then
            a.crane_at = a.cfg.crane.start
            K.set(p, "crane", "at", a.crane_at)
        end
    end,
    -- (The crane goes to a stop within its reach.)
    crane_to = function(p, i)
        local a = A(p)
        if not a or R.puzzle ~= p or p.solving then return end
        local c = a.cfg.crane
        i = math.max(c.reach[1], math.min(c.reach[2], i))
        if i == a.crane_at then return end
        local from = a.crane_at
        a.crane_at = i
        K.set(p, "crane", "at", i)
        K.emit(p, "step", "crane", { from = from, to = i, by = i - from })
    end,
    -- (Grab: the claw takes the top piece below it; with one held, it lets it down there if the stack's rule allows.)
    grab = function(p)
        local a = A(p)
        if not a or R.puzzle ~= p or p.solving then return end
        local place = a.cfg.crane.positions[a.crane_at]
        local held = K.top(p, "claw:1")
        if held == nil then
            local top = K.top(p, place)
            if top and K.can_take(p, top) then
                K.put(p, top, "claw:1", { force = true })
                K.emit(p, "pick", top, { part = top, kind = kind_of(p, top) })
            end
        else
            local ok = K.put(p, held, place)
            if ok then K.emit(p, "drop", place, { piece = held, slot = place, kind = kind_of(p, held) }) end
        end
    end,
}

K.add_event("pour")
K.add_event("weigh")
end
