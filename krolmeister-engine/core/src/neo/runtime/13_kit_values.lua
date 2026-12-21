-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: part values, groups and selectors ───────────────────────────────
-- A kit part holds named values beside its states (value, angle, pos, kind, color, label, count, or any other name),
-- starting from its fields (value, angle, pos, kind, count, values = {...}) as it is first made and put back on a
-- reset. Its look may be chosen by a value (looks.by_value, looks.by_<name>); its color and label values are its
-- look's; `show` puts a value in its label and `spin` turns its picture by its angle. Selectors name parts by id,
-- family, group, kind, value, state, row, column, neighbors and links.
do
local K = R.kit

local VALUE_FIELDS = { "value", "angle", "pos", "kind", "count" }

local function same(a, b)
    if a == b then return true end
    if a == nil or b == nil then return false end
    return tostring(a) == tostring(b)
end

-- Ids in natural order: "cell:2:9" before "cell:2:10".
local function chunks(s)
    local out = {}
    for text, num in tostring(s):gmatch("(%D*)(%d*)") do
        if text ~= "" then out[#out + 1] = text end
        if num ~= "" then out[#out + 1] = tonumber(num) end
    end
    return out
end
local function natural_less(a, b)
    local x, y = chunks(a), chunks(b)
    for i = 1, math.max(#x, #y) do
        local u, v = x[i], y[i]
        if u == nil then return true end
        if v == nil then return false end
        if type(u) ~= type(v) then return type(u) == "number" end
        if u ~= v then return u < v end
    end
    return false
end
function K.sort_ids(list)
    table.sort(list, natural_less)
    return list
end

-- ── the kit's parts as drawn ────────────────────────────────────────────────
local function index(p)
    if not p.by_id or next(p.by_id) == nil then R.puzzle_parts(p) end
    return p.by_id or {}
end

function K.part(p, id)
    return index(p)[id]
end

function K.ids(p)
    local out = {}
    for id, part in pairs(index(p)) do
        if not part.ui then out[#out + 1] = id end
    end
    return K.sort_ids(out)
end

-- ── values ──────────────────────────────────────────────────────────────────
local function b1(p)
    local kit = p.kit
    if not kit.values_b1 then kit.values_b1 = { start = {}, seen = {} } end
    return kit.values_b1
end

function K.values(p, id)
    local ps = p.state.parts[id]
    local out = {}
    for k, v in pairs(ps and ps.values or {}) do out[k] = v end
    return out
end

function K.init(p, id, values)
    local b = b1(p)
    local start = b.start[id] or {}
    b.start[id] = start
    local ps = R.part_state(p, id)
    ps.values = ps.values or {}
    for name, v in pairs(values or {}) do
        start[name] = v
        ps.values[name] = v
    end
end

-- The starting values a part's fields give.
local function start_values(part)
    local out = {}
    if type(part.values) == "table" then
        for k, v in pairs(part.values) do out[k] = v end
    end
    for _, k in ipairs(VALUE_FIELDS) do
        if part[k] ~= nil then out[k] = part[k] end
    end
    return out
end

function K.allowed(p, id, name)
    local part = K.part(p, id)
    local a = part and part.allowed
    if type(a) ~= "table" then return nil end
    name = name or "value"
    if a[1] ~= nil then return name == "value" and a or nil end
    return type(a[name]) == "table" and a[name] or nil
end

function K.step_value(p, id, n, name)
    n = n or 1
    name = name or "value"
    local now = K.get(p, id, name)
    local list = K.allowed(p, id, name)
    local new
    if list and #list > 0 then
        local at
        for i, v in ipairs(list) do
            if same(v, now) then at = i break end
        end
        if not at then at = n > 0 and 0 or #list + 1 end
        local j = at + n
        local part = K.part(p, id)
        if part and part.wrap == false then
            j = math.max(1, math.min(#list, j))
        else
            j = (j - 1) % #list + 1
        end
        new = list[j]
    else
        new = (tonumber(now) or 0) + n
        if name == "angle" then new = new % 360 end
    end
    K.set(p, id, name, new)
    return new
end

-- ── places ──────────────────────────────────────────────────────────────────
local function id_place(id)
    local r, c = tostring(id):match("^[^:]+:(%-?%d+):(%-?%d+)$")
    if r then return tonumber(r), tonumber(c) end
end

-- A place's row and column: a structure's place's, else its part's `row` and `col`, else from its id.
local function row_col(p, id)
    local info = K.place and K.place(p, id)
    if type(info) == "table" and tonumber(info.row) and tonumber(info.col) then return tonumber(info.row), tonumber(info.col) end
    local part = K.part(p, id)
    if part and tonumber(part.row) and tonumber(part.col) then return tonumber(part.row), tonumber(part.col) end
    return id_place(id)
end

function K.grid_place(p, id)
    local pos = K.get(p, id, "pos")
    if pos ~= nil and not same(pos, id) then
        local r, c = row_col(p, tostring(pos))
        if r then return r, c end
    end
    return row_col(p, id)
end

local function family(id)
    return tostring(id):match("^([^:]+):") or tostring(id)
end

-- ── selectors ───────────────────────────────────────────────────────────────
local SELECTORS = {}

function K.add_selector(name, fn)
    if type(name) ~= "string" or name == "" or name:find("[:&!%*%s]") then
        error("kit: a selector needs a plain name", 2)
    end
    if SELECTORS[name] then error("kit: the selector " .. name .. " is added twice", 2) end
    SELECTORS[name] = fn
end

local function trim(s) return (s:gsub("^%s+", ""):gsub("%s+$", "")) end

local function target(arg, from)
    if arg == nil or arg == "" or arg == "self" then return from end
    return arg
end

local function where(p, test)
    local out = {}
    for _, id in ipairs(K.ids(p)) do
        if test(id) then out[#out + 1] = id end
    end
    return out
end

local select_one

-- A part's own list of selectors (its links or neighbors), read with `self` as that part.
local function own_list(p, id, field)
    local part = id and K.part(p, id)
    local list = part and part[field]
    if type(list) == "string" then list = { list } end
    if type(list) ~= "table" then return nil end
    local out = {}
    for _, s in ipairs(list) do
        for _, x in ipairs(select_one(p, s, id)) do out[#out + 1] = x end
    end
    return out
end

local function neighbors(p, id, corners)
    if not id then return {} end
    local r, c = K.grid_place(p, id)
    if not r then return {} end
    local fam = family(id)
    return where(p, function(x)
        if x == id or family(x) ~= fam then return false end
        local xr, xc = K.grid_place(p, x)
        if not xr then return false end
        local dr, dc = math.abs(xr - r), math.abs(xc - c)
        if corners then return math.max(dr, dc) == 1 end
        return dr + dc == 1
    end)
end

local function states_now(p, id)
    local part = K.part(p, id)
    if not part then return {} end
    local _, on = R.part_look(p, part)
    local out, any = {}, false
    for _, name in ipairs(R.part_states) do
        if on[name] then out[name] = true any = true end
    end
    if not any then out.normal = true end
    return out
end

SELECTORS.all = function(p) return K.ids(p) end
SELECTORS.self = function(p, arg, from) return { from } end
SELECTORS.id = function(p, arg) return { arg } end
SELECTORS.group = function(p, arg)
    return where(p, function(id)
        local g = K.part(p, id).groups
        if type(g) == "string" then return g == arg end
        for _, x in ipairs(type(g) == "table" and g or {}) do
            if x == arg then return true end
        end
        return false
    end)
end
SELECTORS.kind = function(p, arg)
    return where(p, function(id)
        local k = K.get(p, id, "kind")
        if k == nil then k = K.part(p, id).kind end
        return same(k, arg)
    end)
end
SELECTORS.value = function(p, arg)
    local name, v = arg:match("^([%w_]+)=(.*)$")
    if not name then name, v = "value", arg end
    return where(p, function(id) return same(K.get(p, id, name), v) end)
end
SELECTORS.state = function(p, arg)
    return where(p, function(id) return states_now(p, id)[arg] == true end)
end
SELECTORS.row = function(p, arg)
    return where(p, function(id)
        local r = K.grid_place(p, id)
        return r ~= nil and same(r, arg)
    end)
end
SELECTORS.col = function(p, arg)
    return where(p, function(id)
        local r, c = K.grid_place(p, id)
        return c ~= nil and same(c, arg)
    end)
end
SELECTORS.neighbors4 = function(p, arg, from) return neighbors(p, target(arg, from), false) end
SELECTORS.neighbors8 = function(p, arg, from) return neighbors(p, target(arg, from), true) end
SELECTORS.neighbors = function(p, arg, from)
    local id = target(arg, from)
    local own = own_list(p, id, "neighbors")
    if own then return own end
    local near = id and K.neighbors and K.neighbors(p, id)
    if type(near) == "table" and #near > 0 then return near end
    return neighbors(p, id, false)
end
SELECTORS.linked = function(p, arg, from) return own_list(p, target(arg, from), "links") or {} end

local function as_set(list)
    local s = {}
    for _, x in ipairs(list) do s[x] = true end
    return s
end

function select_one(p, s, from)
    s = trim(tostring(s))
    if s == "" then return {} end
    if s:find("&", 1, true) then
        local out
        for piece in s:gmatch("[^&]+") do
            local got = select_one(p, piece, from)
            if out == nil then
                out = got
            else
                local keep = as_set(got)
                local next_out = {}
                for _, x in ipairs(out) do
                    if keep[x] then next_out[#next_out + 1] = x end
                end
                out = next_out
            end
        end
        return out or {}
    end
    if s:sub(1, 1) == "!" then
        local drop = as_set(select_one(p, s:sub(2), from))
        return where(p, function(id) return not drop[id] end)
    end
    local name, arg = s:match("^([^:]+):?(.*)$")
    local fn = SELECTORS[name]
    if fn then return fn(p, arg, from) or {} end
    if s:find("*", 1, true) then
        local pattern = "^" .. s:gsub("[%^%$%(%)%%%.%[%]%+%-%?]", "%%%0"):gsub("%*", ".*") .. "$"
        return where(p, function(id) return id:match(pattern) ~= nil end)
    end
    return { s }
end

function K.select(p, sel, from)
    local list = {}
    if type(sel) == "table" then
        for _, s in ipairs(sel) do
            for _, x in ipairs(select_one(p, s, from)) do list[#list + 1] = x end
        end
    elseif sel ~= nil then
        list = select_one(p, sel, from)
    end
    local seen, out = {}, {}
    for _, x in ipairs(list) do
        if x ~= nil and not seen[x] then
            seen[x] = true
            out[#out + 1] = x
        end
    end
    return K.sort_ids(out)
end

function K.matches(p, sel, id, from)
    for _, x in ipairs(K.select(p, sel, from)) do
        if x == id then return true end
    end
    return false
end

-- ── looks by value ──────────────────────────────────────────────────────────
local function by_key(t, v)
    local l = t[v]
    if l == nil then l = t[tostring(v)] end
    if l == nil and type(v) == "string" and tonumber(v) then l = t[tonumber(v)] end
    return type(l) == "table" and l or nil
end

-- A kit part's look takes its looks by value, its color and label values, its shown value and its turn, under the
-- looks of its states.
K.around("part_look", "values", 13, function(base_look, p, part)
    if not (p.kit and p.kit.values_b1) then return base_look(p, part) end
    local ps = p.state.parts[part.id]
    local vals = ps and ps.values or {}
    local over, any = {}, false
    if type(part.looks) == "table" then
        local names = {}
        for key, t in pairs(part.looks) do
            if type(key) == "string" and key:sub(1, 3) == "by_" and type(t) == "table" then names[#names + 1] = key:sub(4) end
        end
        table.sort(names, function(a, b)
            if (a == "value") ~= (b == "value") then return a == "value" end
            return a < b
        end)
        for _, name in ipairs(names) do
            local v = vals[name]
            local l = v ~= nil and by_key(part.looks["by_" .. name], v)
            if l then
                for k, x in pairs(l) do over[k] = x end
                any = true
            end
        end
    end
    if vals.color ~= nil then over.color, any = vals.color, true end
    if vals.label ~= nil then over.label, any = tostring(vals.label), true end
    if part.show and vals[part.show] ~= nil then over.label, any = tostring(vals[part.show]), true end
    if part.spin and tonumber(vals.angle) then
        local w = {}
        local from = over.warp
        if from == nil then from = part.warp end
        for k, x in pairs(type(from) == "table" and from or {}) do w[k] = x end
        w.rotate = (w.rotate or 0) + tonumber(vals.angle)
        over.warp, any = w, true
    end
    if not any then return base_look(p, part) end
    return base_look(p, setmetatable(over, { __index = part }))
end)

-- ── the base hook ───────────────────────────────────────────────────────────
-- A `make` definition's parts: as the maker's spots, live while `when` holds.
local function made_parts(p, list)
    local out = {}
    for i, d in ipairs(type(list) == "table" and list or {}) do
        if type(d) == "table" and (d.when == nil or R.value(d.when, p)) then
            local t = {}
            for k, v in pairs(d) do t[k] = v end
            local r = d.rect
            t.id = d.id or ("part:" .. i)
            t.x = d.x or (r and r[1]) or 0
            t.y = d.y or (r and r[2]) or 0
            t.w = d.w or (r and r[3]) or 0
            t.h = d.h or (r and r[4]) or 0
            t.when, t.rect = nil, nil
            out[#out + 1] = t
        end
    end
    return out
end

local function first_seen(p, raw)
    local b = b1(p)
    if b.seen[raw.id] then return end
    b.seen[raw.id] = true
    local vals = start_values(R.resolve_part(p, raw))
    if next(vals) ~= nil or not b.start[raw.id] then K.init(p, raw.id, vals) end
end

K.base_hook("values", {
    enter = function(p, m)
        b1(p)
        function p.value(id, name) return K.get(p, id, name) end
        function p.set_value(id, value, name) K.set(p, id, name, value) end
        function p.step(id, n, name) return K.step_value(p, id, n, name) end
        function p.select(sel) return K.select(p, sel, p.last_part and p.last_part.id) end
        for _, raw in ipairs(made_parts(p, m.parts)) do first_seen(p, raw) end
    end,
    parts = function(p, m, out)
        for _, t in ipairs(made_parts(p, m.parts)) do out[#out + 1] = t end
    end,
    dress = function(p, m, out)
        for _, raw in ipairs(out) do
            if raw.id then first_seen(p, raw) end
        end
    end,
    reset = function(p, m)
        if type(m.reset) == "table" then
            local keep = true
            for _, what in ipairs(m.reset) do
                if what == "values" then keep = false end
            end
            if keep then return end
        end
        local b = b1(p)
        local ids = {}
        for id in pairs(b.start) do ids[#ids + 1] = id end
        K.sort_ids(ids)
        for _, id in ipairs(ids) do
            local start = b.start[id]
            local ps = p.state.parts[id]
            local names = {}
            for name in pairs(ps and ps.values or {}) do names[#names + 1] = name end
            for name in pairs(start) do
                if not (ps and ps.values and ps.values[name] ~= nil) then names[#names + 1] = name end
            end
            table.sort(names)
            for _, name in ipairs(names) do K.set(p, id, name, start[name]) end
        end
    end,
})
end
