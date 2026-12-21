-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: presets over the base kind `make` ──────────────────────────────
-- Every stock puzzle is a preset: options (described by a schema) and an expander that turns them into a `make`
-- definition. neo.puzzle.make(def) opens a base puzzle; neo.puzzle.<preset>(def) opens a preset's.
--
-- A `make` definition holds, beside every key a puzzle takes (title, layout, decor, spots, layers, looks, press,
-- on_solve_parts...), the base's keys (R.kit.MAKE_KEYS): structures, parts, takes, effects, goals, answers, check,
-- try, lose, progress, reset, wrong_on, runners and services. Each is read by one base hook (R.kit.base_hook); the
-- kinds they name come from the registries below.
--
-- The kit's files (12 to 47) share nothing but what is in R.kit and R: each file's body is one `do ... end` block,
-- and a file may use another file's registrations only when it is called (as a puzzle opens or runs), never as it
-- loads, so the order the files load in does not matter.
do
local K = {}
R.kit = K

-- ── registries ──────────────────────────────────────────────────────────────
-- Each registry maps a kind's name to its entry; an entry may carry `schema` (its options, in the format below).
-- What the kit calls on an entry, by registry:
--   structure   build(p, spec) -> raw parts (ids such as cell:R:C, node:N, slot:N, piece:N); tick(p, ms, spec),
--               reset(p, spec)
--   take        attach(p, part, opts) as each part is made (each frame); tick(p, ms) once a frame while in use
--   effect      bind(p, spec) as the puzzle opens: subscribes to events with R.kit.on
--   goal        check(p, spec) -> holds (bool), share done (0 to 1, optional)
--   runner      start(p, spec) -> its state; tick(p, ms, spec, state); reset(p, spec, state)
--   service     enter(p, spec) as the puzzle opens: subscribes to events with R.kit.on
--   look        draw(p, part, look, on, x, y, w, h): a part's own drawing, chosen by the part's `look_kind`
K.structure_kinds, K.take_kinds, K.effect_kinds, K.goal_kinds = {}, {}, {}, {}
K.runner_kinds, K.service_kinds, K.look_kinds = {}, {}, {}
local REGISTRIES = { structure = K.structure_kinds, take = K.take_kinds, effect = K.effect_kinds, goal = K.goal_kinds,
    runner = K.runner_kinds, service = K.service_kinds, look = K.look_kinds }
K.presets = {}
K.base = {}

-- The base's keys of a `make` definition and the registry each names its kinds from (false: none).
K.MAKE_KEYS = { structures = "structure", parts = false, takes = "take", effects = "effect", goals = "goal",
    answers = "goal", check = false, try = false, lose = false, progress = false, reset = false, wrong_on = false,
    runners = "runner", services = "service" }

-- The options every take has, beside its kind's own: where it applies and its gates. R.kit.take_common(schema) is
-- a new schema of these, then the kind's.
K.TAKE_COMMON = {
    { id = "take", type = "text", group = "take", label = "Take", help = "The kind of take (press, drag, drop, cycle...)." },
    { id = "parts", type = "selector", group = "take", label = "Parts (a selector)", help = "The parts the take applies to, beside any part that names it among its own takes." },
    { id = "only_when", type = "choice", default = "any", group = "gates", label = "Only in state",
        choices = { "any", "normal", "disabled", "solved", "wrong", "pressed", "lit", "selected", "correct", "hover" },
        help = "The take works only while the part is in this state; any: in every state." },
    { id = "when", type = "function", form = "list", group = "gates", label = "When (a condition)",
        help = "A condition that must hold for the take to work: a part's value, a flag, a variable..." },
    { id = "needs", type = "text", group = "gates", label = "Needs held (item:ID, tool:KIND, or a part)",
        help = "What the player must be holding for the take to work: an inventory item, a kind of piece in the hand, or a part." },
}
function K.take_common(schema)
    local out = {}
    for _, o in ipairs(K.TAKE_COMMON) do out[#out + 1] = o end
    for _, o in ipairs(schema or {}) do out[#out + 1] = o end
    return out
end

-- ── options schema ──────────────────────────────────────────────────────────
-- A schema is a list of options: { id, type, default, min, max, choices, by_level = true, group, label, form }.
-- `type` is one of K.OPTION_TYPES; "choice" needs `choices`; "function" needs `form`, the type of the data accepted
-- in its place (a function is never the only way to give an option); "selector" is a selector of parts (a text) or a
-- list of them. The editor builds its panels from this alone.
K.OPTION_TYPES = { "int", "number", "bool", "text", "choice", "list", "part", "picture", "sound", "grid", "graph",
    "answer", "function", "selector" }
local TYPE_OK = {}
for _, t in ipairs(K.OPTION_TYPES) do TYPE_OK[t] = true end

-- Whether a schema is well made: true, or nil and what is wrong.
function K.check_schema(schema)
    if schema == nil then return true end
    if type(schema) ~= "table" then return nil, "a schema is a list of options" end
    local seen = {}
    for i, o in ipairs(schema) do
        if type(o) ~= "table" or type(o.id) ~= "string" or o.id == "" then return nil, "option " .. i .. " has no id" end
        if seen[o.id] then return nil, "option " .. o.id .. " is given twice" end
        seen[o.id] = true
        if not TYPE_OK[o.type] then return nil, "option " .. o.id .. " has no known type: " .. tostring(o.type) end
        if o.type == "choice" and (type(o.choices) ~= "table" or #o.choices == 0) then
            return nil, "option " .. o.id .. " is a choice with no choices"
        end
        if o.type == "function" and (not TYPE_OK[o.form] or o.form == "function") then
            return nil, "option " .. o.id .. " takes a function but declares no data form"
        end
        if type(o.min) == "number" and type(o.max) == "number" and o.min > o.max then
            return nil, "option " .. o.id .. " has min over max"
        end
    end
    return true
end

local function copy_deep(v)
    if type(v) ~= "table" then return v end
    local out = {}
    for k, x in pairs(v) do out[k] = copy_deep(x) end
    return out
end

-- A puzzle's options with the schema's defaults where none is given (a new table; table defaults copied).
function K.with_defaults(schema, def)
    local out = {}
    for k, v in pairs(def or {}) do out[k] = v end
    for _, o in ipairs(type(schema) == "table" and schema or {}) do
        if out[o.id] == nil and o.default ~= nil then out[o.id] = copy_deep(o.default) end
    end
    return out
end

local function fits(o, v, t)
    t = t or o.type
    if t == "int" then return type(v) == "number" and v == math.floor(v)
    elseif t == "number" then return type(v) == "number"
    elseif t == "bool" then return type(v) == "boolean"
    elseif t == "text" or t == "part" or t == "picture" or t == "sound" then return type(v) == "string"
    elseif t == "choice" then
        for _, c in ipairs(o.choices) do if c == v then return true end end
        return false
    elseif t == "list" then return type(v) == "table"
    elseif t == "grid" or t == "graph" or t == "selector" then return type(v) == "table" or type(v) == "string"
    elseif t == "function" then return type(v) == "function" or fits(o, v, o.form)
    end
    return true
end

-- The options given that do not fit their schema: a list of lines (empty when all fit).
function K.check_options(schema, def)
    local out = {}
    for _, o in ipairs(type(schema) == "table" and schema or {}) do
        local v = def[o.id]
        if v ~= nil then
            if not fits(o, v) then
                out[#out + 1] = o.id .. " is not a " .. (o.type == "function" and ("function or " .. o.form) or o.type)
            elseif type(v) == "number" and ((o.min and v < o.min) or (o.max and v > o.max)) then
                out[#out + 1] = o.id .. " is outside " .. tostring(o.min) .. " to " .. tostring(o.max)
            end
        end
    end
    return out
end

-- ── registering ─────────────────────────────────────────────────────────────
-- Where the caller of the function that asks was called from ("neo:LINE:", which a test build's log names as the
-- runtime file and its line); past a tail call, the next caller that has a place.
local function called_at()
    for level = 4, 8 do
        local _, at = pcall(error, "", level)
        at = tostring(at):gsub("%s+$", "")
        if at ~= "" then return at end
    end
    return "?"
end

-- A name registered twice (a kind or a preset): the first kept, the clash logged and listed in R.kit.clashes, and
-- the runtime goes on.
K.clashes = {}
local function clash(what, first, again)
    local line = "kit: " .. what .. " registered twice (" .. tostring(first) .. ", " .. again .. ")"
    K.clashes[#K.clashes + 1] = line
    R.log(line)
end

-- A kind in a registry ("structure", "take", "effect", "goal", "runner", "service", "look"); a name is taken once.
function K.register(registry, name, entry)
    local reg = REGISTRIES[registry]
    if not reg then error("kit: no registry " .. tostring(registry), 2) end
    if type(name) ~= "string" or name == "" then error("kit: a " .. registry .. " kind needs a name", 2) end
    if reg[name] then
        clash("the " .. registry .. " kind " .. name, reg[name].registered_at, called_at())
        return reg[name]
    end
    if type(entry) ~= "table" then error("kit: the " .. registry .. " kind " .. name .. " is not a table", 2) end
    local ok, why = K.check_schema(entry.schema)
    if not ok then error("kit: the " .. registry .. " kind " .. name .. ": " .. why, 2) end
    entry.name = name
    entry.registered_at = called_at()
    reg[name] = entry
    return entry
end

-- A generator (a seeded board maker, used by R.kit.generate): { schema, make(spec, rng) -> board | nil, why;
-- count(board, limit, budget) -> n, solution }. Its registry is made here so that any file registers its generators
-- as it loads.
K.generator_kinds = {}
function K.register_generator(name, entry)
    if type(name) ~= "string" or name == "" then error("kit: a generator needs a name", 2) end
    if K.generator_kinds[name] then error("kit: the generator " .. name .. " is registered twice", 2) end
    local ok, why = K.check_schema(entry.schema)
    if not ok then error("kit: the generator " .. name .. ": " .. why, 2) end
    entry.name = name
    K.generator_kinds[name] = entry
    return entry
end

-- A base hook: the part of the base that reads some of a `make` definition's keys, called in the order the hooks
-- were added. Every function is optional:
--   enter(p, m)          as the puzzle opens (m is p.make)
--   parts(p, m, out)     adds the raw parts it makes to the list `out`, each frame
--   dress(p, m, out)     once every hook has added its parts: changes any of them (takes attached, values shown)
--   tick(p, ms, m)       each frame of the puzzle's time
--   reset(p, m)          as the puzzle resets
function K.base_hook(name, hooks)
    for _, h in ipairs(K.base) do
        if h.name == name then error("kit: the base hook " .. name .. " is added twice", 2) end
    end
    hooks.name = name
    K.base[#K.base + 1] = hooks
    return hooks
end

-- ── hooks on the runtime's own functions ────────────────────────────────────
-- R.kit.around(name, id, order, fn): fn(next, ...) runs in place of R[name](...) and calls next(...) for the rest.
-- The functions that take them: part_look(p, part) (a part's look and states), apply_pending() (the changes of
-- scene asked for, made) and advance_timers(ms) (the game's timers). The hooks on one function run lowest `order`
-- first (then by id), each around those after it, whatever order they are added in.
local CORE = { part_look = R.part_look, apply_pending = R.apply_pending, advance_timers = R.advance_timers }
local AROUND = { part_look = {}, apply_pending = {}, advance_timers = {} }

function K.around(name, id, order, fn)
    local list = AROUND[name]
    if not list then error("kit: no hooks on " .. tostring(name), 2) end
    for _, h in ipairs(list) do
        if h.id == id then error("kit: the hook " .. tostring(id) .. " on " .. name .. " is added twice", 2) end
    end
    list[#list + 1] = { id = id, order = order or 0, fn = fn }
    table.sort(list, function(a, b)
        if a.order ~= b.order then return a.order < b.order end
        return tostring(a.id) < tostring(b.id)
    end)
    local call = CORE[name]
    for i = #list, 1, -1 do
        local f, rest = list[i].fn, call
        call = function(...) return f(rest, ...) end
    end
    R[name] = call
end

-- ── events ──────────────────────────────────────────────────────────────────
-- Events of an open puzzle: R.kit.emit(p, event, part_id, data) calls every handler given to R.kit.on(p, event, fn)
-- for it, then those given for "*", in the order they were given, as fn(p, event, part_id, data).
K.EVENTS = { "press", "release", "toggle", "step", "drop", "pick", "move", "rotate", "connect", "type", "tick",
    "changed", "wrong", "solved", "lost" }
local EVENT_OK = { ["*"] = true }
for _, e in ipairs(K.EVENTS) do EVENT_OK[e] = true end

-- An event name more (for the kit's additions: collisions, contacts, media times).
function K.add_event(name)
    if EVENT_OK[name] then return end
    EVENT_OK[name] = true
    K.EVENTS[#K.EVENTS + 1] = name
end

function K.on(p, event, fn)
    if not EVENT_OK[event] then error("kit: no event " .. tostring(event), 2) end
    local list = p.kit.on[event] or {}
    list[#list + 1] = fn
    p.kit.on[event] = list
end

-- (Events raised by handlers nest; past 32 deep the chain is taken for a loop and stopped.)
function K.emit(p, event, part, data)
    if not EVENT_OK[event] or event == "*" then error("kit: no event " .. tostring(event), 2) end
    local kit = p.kit
    if not kit then return end
    if kit.depth >= 32 then
        R.log("kit: events nested too deep at " .. event .. (part and (" on " .. part) or ""))
        return
    end
    kit.depth = kit.depth + 1
    for _, which in ipairs({ event, "*" }) do
        for _, fn in ipairs(kit.on[which] or {}) do R.run(fn, p, event, part, data) end
    end
    kit.depth = kit.depth - 1
end

-- ── part values ─────────────────────────────────────────────────────────────
-- A part's named values beside its state (value, angle, pos, kind, color, label, count, or any other name), kept in
-- R.part_state(p, id).values; setting one that changes raises `changed` with { name, from, to }.
function K.get(p, id, name)
    local ps = p.state.parts[id]
    return ps and ps.values and ps.values[name or "value"]
end

function K.set(p, id, name, value)
    local ps = R.part_state(p, id)
    ps.values = ps.values or {}
    local key = name or "value"
    local was = ps.values[key]
    if was == value then return end
    ps.values[key] = value
    K.emit(p, "changed", id, { name = key, from = was, to = value })
end

-- ── the puzzle's ends ───────────────────────────────────────────────────────
-- Solved (`solved` raised first), a wrong try (`wrong` raised first), and lost: the flag lost.<id> set, `lost`
-- raised; a handler that takes the loss over (a second chance) sets p.kit.loss_taken; else `run(p)` if given, else
-- the puzzle resets. A maker's own p.solve() and p.wrong() raise the same events, once each.
function K.solve(p, data)
    if R.puzzle ~= p or p.solving then return end
    K.emit(p, "solved", nil, data)
    p.kit.solved_raised = true
    p.solve()
end

function K.wrong(p, text, quiet)
    if R.puzzle ~= p or p.solving then return end
    K.emit(p, "wrong", nil, { text = text })
    p.kit.wrong_raised = true
    p.wrong(text, quiet)
end

-- (As a kit puzzle opens: its p.solve and p.wrong raise their events unless R.kit.solve or R.kit.wrong just did.)
local function raising_ends(p)
    local solve, wrong = p.solve, p.wrong
    p.solve = function()
        if not p.kit.solved_raised and R.puzzle == p and not p.solving then
            K.emit(p, "solved", nil, nil)
            p.kit.solved_raised = true
        end
        solve()
    end
    p.wrong = function(text, quiet)
        local raised = p.kit.wrong_raised
        p.kit.wrong_raised = nil
        if not raised and R.puzzle == p and not p.solving then K.emit(p, "wrong", nil, { text = text }) end
        wrong(text, quiet)
    end
end

function K.lose(p, run)
    if R.puzzle ~= p or p.solving then return end
    S.flags["lost." .. (p.def.id or p.kind)] = true
    p.kit.loss_taken = nil
    K.emit(p, "lost", nil, nil)
    if p.kit.loss_taken then return end
    if run then R.run(run, p) else p.reset() end
end

-- ── chance ──────────────────────────────────────────────────────────────────
-- The kit's own random numbers, the same for the same seed: the manifest's `seed` until R.kit.seed or a puzzle's
-- `seed` sets another. R.kit.random() is in [0, 1); R.kit.random(n) in 1..n; R.kit.random(a, b) in a..b.
local rng
function K.seed(n)
    n = math.floor(tonumber(n) or 1) % 2147483647
    if n <= 0 then n = n + 2147483646 end
    rng = n
end

function K.random(a, b)
    if not rng then K.seed(R.manifest.seed or 1) end
    rng = rng * 16807 % 2147483647
    local r = (rng - 1) / 2147483646
    if a == nil then return r end
    if b == nil then a, b = 1, a end
    return a + math.floor(r * (b - a + 1))
end

-- The generator's state: R.kit.random_state() gives it (nil before the first number), R.kit.random_state(v) sets it
-- (false: as before the first number, so the next starts again from the manifest's seed).
function K.random_state(v)
    if v ~= nil then rng = v or nil end
    return rng
end

-- A list put in a random order, in place.
function K.shuffle(list)
    for i = #list, 2, -1 do
        local j = K.random(i)
        list[i], list[j] = list[j], list[i]
    end
    return list
end

-- ── opening ─────────────────────────────────────────────────────────────────
-- A preset's definition beside the maker's: what the preset gives for a puzzle's own keys is kept where the maker
-- gave none; layouts are joined part by part (the maker's over the preset's); decor, spots and layers are the
-- preset's, then the maker's.
local LISTS = { decor = true, spots = true, layers = true }
local function joined(def, m)
    for k, v in pairs(m) do
        if K.MAKE_KEYS[k] == nil then
            if def[k] == nil then
                def[k] = v
            elseif k == "layout" and type(v) == "table" and type(def.layout) == "table" then
                local out = {}
                for id, f in pairs(v) do out[id] = f end
                for id, f in pairs(def.layout) do
                    local both = {}
                    for kk, vv in pairs(type(out[id]) == "table" and out[id] or {}) do both[kk] = vv end
                    for kk, vv in pairs(type(f) == "table" and f or {}) do both[kk] = vv end
                    out[id] = both
                end
                def.layout = out
            elseif LISTS[k] and type(v) == "table" and type(def[k]) == "table" then
                local out = {}
                for _, x in ipairs(v) do out[#out + 1] = x end
                for _, x in ipairs(def[k]) do out[#out + 1] = x end
                def[k] = out
            end
        end
    end
end

local function list_of(a, b)
    local out = {}
    for _, x in ipairs(type(a) == "table" and a or {}) do out[#out + 1] = x end
    for _, x in ipairs(type(b) == "table" and b or {}) do out[#out + 1] = x end
    return out
end

-- A preset's base keys with the maker's own joined in, for every preset alike: a key the preset's schema takes as
-- an option, or one the expansion passed on as given, is the preset's alone. Otherwise lists (structures, takes,
-- effects, answers, runners, wrong_on) are the expansion's items, then the maker's not among them; goals are both
-- (each holding as it would alone); services are the expansion's, the maker's over them by name; parts are the
-- expansion's, then the maker's; check, try, lose, progress and reset are the expansion's where it gives one.
local LIST_KEYS = { structures = true, takes = true, effects = true, answers = true, runners = true, wrong_on = true }

local function items(v)
    if v == nil then return {} end
    if type(v) ~= "table" or (v[1] == nil and next(v) ~= nil) then return { v } end
    return v
end

local function as_goal(v)
    if type(v) == "table" and v.kind == nil then return { kind = v.join == "any" and "any" or "all", of = v } end
    return v
end

local function base_of(preset, m, def)
    local make = {}
    for key in pairs(K.MAKE_KEYS) do make[key] = m[key] end
    make.parts = list_of(m.parts, def.parts)
    local own = {}
    for _, o in ipairs(preset.schema or {}) do own[o.id] = true end
    for key in pairs(K.MAKE_KEYS) do
        local mine, theirs = def[key], m[key]
        if key ~= "parts" and mine ~= nil and not own[key] and not rawequal(mine, theirs) then
            if theirs == nil then
                make[key] = mine
            elseif LIST_KEYS[key] then
                local out, seen = {}, {}
                for _, x in ipairs(items(theirs)) do
                    out[#out + 1] = x
                    seen[x] = true
                end
                for _, x in ipairs(items(mine)) do
                    if not seen[x] then out[#out + 1] = x end
                end
                make[key] = out
            elseif key == "goals" then
                make[key] = { as_goal(theirs), as_goal(mine) }
            elseif key == "services" and type(theirs) == "table" and type(mine) == "table" then
                local out = {}
                for k, v in pairs(theirs) do out[k] = v end
                for k, v in pairs(mine) do out[k] = v end
                make[key] = out
            end
        end
    end
    return make
end

-- A preset's options turned into its `make` definition, the maker's own keys joined in: what the puzzle would be
-- as a base puzzle (`behavior_of` keeps the preset's own enter, tick and drawing). The definition given is unchanged.
function K.detach(name, def)
    local preset = K.presets[name]
    if not preset then error("kit: no preset " .. tostring(name), 2) end
    local opts = K.with_defaults(preset.schema, def)
    local m = preset.expand(opts) or {}
    local out = {}
    local own = {}
    for _, o in ipairs(preset.schema or {}) do own[o.id] = true end
    for k, v in pairs(def or {}) do if not own[k] then out[k] = v end end
    joined(out, m)
    for key, v in pairs(base_of(preset, m, def or {})) do out[key] = v end
    if preset.enter or preset.tick or preset.reset or preset.draw_extra then out.behavior_of = name end
    return out
end

-- What the kit joined into a definition while its puzzle is open: { def, keys = { [key] = { was, now } } }. As the
-- puzzle closes (or the next kit puzzle opens), each key the puzzle has not changed since is given back as it was.
local lent = {}
local function give_back(only)
    local keep = {}
    for _, l in ipairs(lent) do
        if only == nil or l == only then
            for k, v in pairs(l.keys) do
                if rawequal(l.def[k], v.now) then l.def[k] = v.was end
            end
        else
            keep[#keep + 1] = l
        end
    end
    lent = keep
end

local function join_lent(def, m)
    local names, was = {}, {}
    for k in pairs(m) do
        names[#names + 1] = k
        was[k] = def[k]
    end
    joined(def, m)
    local keys, any = {}, false
    for _, k in ipairs(names) do
        if not rawequal(def[k], was[k]) then
            keys[k] = { was = was[k], now = def[k] }
            any = true
        end
    end
    if not any then return nil end
    local l = { def = def, keys = keys }
    lent[#lent + 1] = l
    return l
end

-- As a kit puzzle opens: its preset's options checked and expanded (a preset), the base keys taken into p.make,
-- every base hook's enter, then the preset's own. The definition's own `parts` are the kit's (p.kit.parts_taken:
-- the puzzle kit does not draw them as a maker's parts).
local function enter(p, preset)
    p.kit = { on = {}, depth = 0, preset = preset, parts_taken = true }
    raising_ends(p)
    local def = p.def
    local m = def
    if preset then
        local opts = K.with_defaults(preset.schema, def)
        for _, line in ipairs(K.check_options(preset.schema, opts)) do
            R.log("kit: puzzle " .. tostring(def.id or preset.name) .. ": " .. line)
        end
        m = preset.expand(opts) or {}
        p.kit.lent = join_lent(def, m)
    end
    local make
    if preset then
        make = base_of(preset, m, def)
    else
        make = {}
        for key in pairs(K.MAKE_KEYS) do make[key] = def[key] end
    end
    p.make = make
    for _, f in ipairs({ "finish", "leave" }) do
        local plain = p[f]
        p[f] = function(...)
            local open = R.puzzle == p
            plain(...)
            if open and R.puzzle ~= p and p.kit.lent then
                give_back(p.kit.lent)
                p.kit.lent = nil
            end
        end
    end
    p.kit.behavior = preset or K.presets[def.behavior_of or ""]
    if def.seed then K.seed(def.seed) end
    for _, h in ipairs(K.base) do
        if h.enter then h.enter(p, make) end
    end
    local b = p.kit.behavior
    if b and b.enter then b.enter(p) end
end

-- A part's `inert = true`: it takes clicks (and shows hover and pressed) and does nothing more of its own.
local function inert() end

local function parts(p)
    local out = {}
    if not p.make then return out end
    for _, h in ipairs(K.base) do
        if h.parts then h.parts(p, p.make, out) end
    end
    for _, part in ipairs(out) do
        if part.inert and not part.act then part.act = inert end
    end
    for _, h in ipairs(K.base) do
        if h.dress then h.dress(p, p.make, out) end
    end
    for _, part in ipairs(out) do
        local lk = part.look_kind and K.look_kinds[part.look_kind]
        if lk and not part.draw then
            local own = part
            own.draw = function(look, on, x, y, w, h) lk.draw(p, own, look, on, x, y, w, h) end
        end
    end
    return out
end

-- The kind a kit puzzle runs as: the base `make`, or a preset over it.
local function kit_kind(preset)
    return {
        kit = true,
        preset = preset,
        enter = function(p) enter(p, preset) end,
        parts = parts,
        under = function(p, by_id)
            local b = p.kit and p.kit.behavior
            if b and b.draw_extra then b.draw_extra(p, by_id) end
        end,
        tick = function(p, ms)
            if not p.make then return end
            for _, h in ipairs(K.base) do
                if h.tick then h.tick(p, ms, p.make) end
            end
            local b = p.kit.behavior
            if b and b.tick then b.tick(p, ms) end
            K.emit(p, "tick", nil, { ms = ms })
        end,
        reset = function(p)
            if not p.make then return end
            for _, h in ipairs(K.base) do
                if h.reset then h.reset(p, p.make) end
            end
            local b = p.kit.behavior
            if b and b.reset then b.reset(p) end
        end,
    }
end

-- A puzzle opened as the kind named, on the maker's own definition (a change the maker makes to it while the puzzle
-- is open is seen; its `enter` runs as every puzzle's does). What a kit puzzle open before joined into its
-- definition is given back first.
local function open(kind, def)
    give_back()
    return R.open_puzzle(kind, def or {})
end
K.open = open

-- ── what play changes, kept off the definition ──────────────────────────────
-- A kit puzzle plays on its own state: what it moves or adds as it goes is never written into the definition, so a
-- puzzle opened again, replayed or loaded starts from the definition as written.
-- R.kit.layout(p): the layout the parts are drawn by: the puzzle's own (p.layout) once play has moved a part, else
-- the definition's. R.kit.own_layout(p): the puzzle's own layout, made from the definition's (each entry copied) the
-- first time it is asked for; change its entries freely.
function K.layout(p)
    if p.layout then return p.layout end
    return type(p.def.layout) == "table" and p.def.layout or {}
end

function K.own_layout(p)
    if not p.layout then
        local out = {}
        for id, f in pairs(type(p.def.layout) == "table" and p.def.layout or {}) do
            if type(f) == "table" then
                local e = {}
                for k, v in pairs(f) do e[k] = v end
                out[id] = e
            else
                out[id] = f
            end
        end
        p.layout = out
    end
    return p.layout
end

-- R.kit.lend(p, key, value): a key of the definition set while the puzzle is open (for a stock kind that reads its
-- settings there), and given back as it was as the puzzle closes, unless the maker changed it meanwhile.
function K.lend(p, key, value)
    local l = p.kit.lent
    if not l then
        l = { def = p.def, keys = {} }
        lent[#lent + 1] = l
        p.kit.lent = l
    end
    if l.keys[key] == nil then l.keys[key] = { was = p.def[key] } end
    p.def[key] = value
    l.keys[key].now = value
end

-- ── a preset widened by another file: R.kit.extend_preset(name, ext) ────────
-- ext = { id, schema (options added where the preset has none of that id), takes_over(options) -> bool,
-- expand(options), enter(p), tick(p, ms), reset(p), draw_extra(p, by_id) }. With takes_over true, the puzzle is the
-- extension's: its expansion (the puzzle key kit_extension = ext.id marks it) and its behavior; else the preset's
-- own runs unchanged. It applies whether the preset is registered before or after.
K.preset_extensions = {}

local function apply_extension(preset, ext)
    preset.extended_by = preset.extended_by or {}
    if preset.extended_by[ext.id] then return end
    preset.extended_by[ext.id] = true
    preset.schema = preset.schema or {}
    local have = {}
    for _, o in ipairs(preset.schema) do have[o.id] = true end
    for _, o in ipairs(ext.schema or {}) do
        if not have[o.id] then preset.schema[#preset.schema + 1] = o end
    end
    local base = { expand = preset.expand, enter = preset.enter, tick = preset.tick, reset = preset.reset,
        draw_extra = preset.draw_extra }
    preset.expand = function(o)
        if ext.takes_over(o) then
            local m = ext.expand(o) or {}
            m.kit_extension = ext.id
            return m
        end
        return base.expand(o)
    end
    for _, f in ipairs({ "enter", "tick", "reset", "draw_extra" }) do
        if base[f] or ext[f] then
            preset[f] = function(p, ...)
                local fn
                if p.def.kit_extension == ext.id then fn = ext[f] else fn = base[f] end
                if fn then return fn(p, ...) end
            end
        end
    end
end

function K.extend_preset(name, ext)
    local list = K.preset_extensions[name] or {}
    list[#list + 1] = ext
    K.preset_extensions[name] = list
    if K.presets[name] then apply_extension(K.presets[name], ext) end
end

-- A preset: { schema = options, expand = function(options) -> make definition, enter(p), tick(p, ms), reset(p),
-- draw_extra(p, parts by id) (drawn on the parts layer, under the parts), replaces = true (it takes over a kind of
-- the puzzle kit's of the same name), and for the editor's puzzle types page: about (what it is), player (what the
-- player does), examples (a list of kinds of puzzle it makes), start (a starting definition that solves) }. An
-- option may carry help (a line on what it does). `expand` makes a new table from its options alone (no game state
-- read, nothing changed), and leaves the maker's `parts`, `layout`, `decor`, `spots` and `layers` out: the kit joins those.
-- neo.puzzle.<name>(def) opens it.
function K.preset(name, spec)
    if type(name) ~= "string" or name == "" then error("kit: a preset needs a name", 2) end
    if type(spec) ~= "table" or type(spec.expand) ~= "function" then error("kit: the preset " .. name .. " needs expand", 2) end
    if K.presets[name] then
        clash("the preset " .. name, K.presets[name].registered_at, called_at())
        return K.presets[name]
    end
    if name == "make" or (R.puzzle_kinds[name] and not spec.replaces) then
        error("kit: the preset " .. name .. " would take over a kind of that name", 2)
    end
    local ok, why = K.check_schema(spec.schema)
    if not ok then error("kit: the preset " .. name .. ": " .. why, 2) end
    spec.name = name
    spec.registered_at = called_at()
    K.presets[name] = spec
    R.puzzle_kinds[name] = kit_kind(spec)
    neo.puzzle[name] = function(def) return open(name, def) end
    for _, e in ipairs(K.preset_extensions[name] or {}) do apply_extension(spec, e) end
    return spec
end

-- The base kind: a puzzle made from the base's keys directly.
R.puzzle_kinds.make = kit_kind(nil)
function neo.puzzle.make(def) return open("make", def) end

-- A puzzle's `make` definition as R.kit.detach gives it, without opening it (a base puzzle's: a copy of its own).
function neo.puzzle.detach(kind, def)
    if kind == "make" then
        local out = {}
        for k, v in pairs(def or {}) do out[k] = v end
        return out
    end
    return K.detach(kind, def or {})
end

-- The theme's colors for a kit part drawn as a control (docs/spec/neo-design.md, "Stock puzzle parts"), for the
-- look kinds' defaults. R.kit.face(look, on) gives face, edge, ink and edge width: the face is look.color, else
-- `control` (`control_hover` under the pointer; darker while pressed or lit); the edge is `success` when correct,
-- `mark` when picked, selected or lit, `accent` under the pointer, else `control_line` (look.edge_color first); the
-- ink is look.text_color, else `control_text`. R.kit.role(name) is the theme's color of that role.
function K.role(name) return R.theme[name] end
function K.face(look, on)
    local T = R.theme
    look, on = look or {}, on or {}
    local face
    if look.color ~= nil then
        face = R.color(look.color)
        if on.pressed or on.lit then face = R.shade(face, 0.75) elseif on.hover then face = R.shade(face, 1.3) end
    else
        face = on.hover and T.control_hover or T.control
        if on.pressed or on.lit then face = R.shade(on.lit and T.selected or face, on.lit and 1 or 0.85) end
    end
    local edge, width = T.control_line, T.line_thin
    if look.edge_color ~= nil then edge = R.color(look.edge_color)
    elseif on.correct then edge, width = T.success, T.line_thick
    elseif on.picked or on.selected or on.lit then edge, width = T.mark, T.line_thick
    elseif on.hover then edge = T.accent end
    local ink = look.text_color ~= nil and R.color(look.text_color) or (on.disabled and T.disabled_text or T.control_text)
    return face, edge, ink, width
end

-- The stock button face (Try, Leave, Clear...) as a look kind, so that a part declares it as data.
-- A part's own color, text color or edge color (its layout entry, a look by value) draws the face through
-- R.kit.face instead, so that the maker's colors win; lit, picked, selected and correct show on its edge. On a face of
-- the part's own color with no text color, the label is dark ink on a light face, else `scene_text`.
K.register("look", "button_face", {
    draw = function(p, part, look, on, x, y, w, h)
        if look.color == nil and look.text_color == nil and look.edge_color == nil and not (on.lit or on.picked or on.selected or on.correct) then
            R.button_part_face(look, on, x, y, w, h)
            return
        end
        local T = R.theme
        local face, edge, ink, width = K.face(look, on)
        if look.color ~= nil and look.text_color == nil then
            local c = R.color(face)
            local light = 0.299 * c[1] + 0.587 * c[2] + 0.114 * c[3] > 115
            ink = light and R.color("ink") or T.scene_text
        end
        local sx, sy = R.area.x + x, R.area.y + y
        R.ui.box(sx, sy, w, h, T.radius_control, face, edge, width)
        local label = look.label
        if label ~= nil and label ~= false and label ~= "" then
            R.text(tostring(label), sx + 4, sy, w - 8, h, look.size or math.min(T.text_body, h - 8), ink, 0, 0, true, false)
        end
    end,
})

-- Every schema the kit knows, for the editor: presets and the registries' kinds, the events and the option types.
function K.schemas()
    local out = { presets = {}, option_types = K.OPTION_TYPES, events = K.EVENTS, make_keys = {} }
    for k, reg in pairs(K.MAKE_KEYS) do out.make_keys[k] = reg or "" end
    for name, spec in pairs(K.presets) do
        out.presets[name] = { schema = spec.schema or {}, replaces = spec.replaces == true, about = spec.about,
            player = spec.player, examples = spec.examples, start = spec.start }
    end
    for reg, kinds in pairs(REGISTRIES) do
        local t = {}
        for name, entry in pairs(kinds) do t[name] = { schema = entry.schema or {} } end
        out[reg] = t
    end
    local gens = {}
    for name, entry in pairs(K.generator_kinds) do gens[name] = { schema = entry.schema or {} } end
    out.generators = gens
    return out
end
end
