-- Part of the Krolmeister Project (2019-2026).
-- ── the game's state (S: everything a save keeps) and its definitions (D: what the scripts describe) ──────────
local S = {}
local D = { scenes = {}, items = {}, characters = {}, conversations = {}, handlers = {}, starts = {}, hints = {} }
R.D = D

function R.fresh_state()
    local clock = R.manifest.clock or {}
    return {
        scene = nil, facing = nil, stack = {},
        flags = {}, vars = {}, keep = {},
        items = {}, hand = nil, got = {},
        journal = {}, tasks = {},
        visited = {}, said = {},
        clock = { day = clock.start_day or 1, minute = R.minutes_of(clock.start or "08:00") },
        timers = {}, alarms = {},
        countdown = nil, hints_used = 0, hint_steps = {},
        playtime = 0, difficulty = R.default_level(),
    }
end

-- "HH:MM" (or a number of minutes) as minutes from midnight.
function R.minutes_of(t)
    if type(t) == "number" then return t end
    local h, m = tostring(t):match("^(%d+):(%d+)")
    if not h then return 0 end
    return tonumber(h) * 60 + tonumber(m)
end

-- ── flags and variables: neo.flag.name, neo.var.name ────────────────────────
neo.flag = setmetatable({}, {
    __index = function(_, k) return S.flags[k] end,
    __newindex = function(_, k, v) S.flags[k] = v end,
})
neo.var = setmetatable({}, {
    __index = function(_, k) return S.vars[k] end,
    __newindex = function(_, k, v) S.vars[k] = v end,
})
-- neo.keep.name: values that trying again from a checkpoint leaves as they are (tries counted, hints given); kept
-- in saves like the rest, and cleared by a new game.
neo.keep = setmetatable({}, {
    __index = function(_, k) return S.keep and S.keep[k] end,
    __newindex = function(_, k, v)
        S.keep = S.keep or {}
        S.keep[k] = v
    end,
})
-- Sets several flags at once from a table (a definition's `set`).
function R.set_flags(t)
    if type(t) ~= "table" then return end
    for k, v in pairs(t) do S.flags[k] = v end
end

-- ── definitions: neo.scene("id", {...}) or neo.scene "id" {...} ─────────────
local function definer(store, kind, fix)
    return function(id, def)
        if def == nil then
            return function(d) return R.define(store, kind, fix, id, d) end
        end
        return R.define(store, kind, fix, id, def)
    end
end
function R.define(store, kind, fix, id, def)
    if type(id) ~= "string" or type(def) ~= "table" then error("neo." .. kind .. " needs a name and a table", 3) end
    def.id = id
    if fix then fix(def) end
    store[id] = def
    return def
end

-- A click place's shape, whichever way it was given: rect = {x, y, w, h}, or x, y, w, h, or poly = {x1, y1, ...}.
function R.fix_place(p, i)
    if not p.rect and not p.poly and p.x and p.w then p.rect = { p.x, p.y, p.w, p.h } end
    p.id = p.id or p.label or ("place" .. i)
    return p
end
local function fix_places(list)
    if type(list) ~= "table" then return end
    for i, p in ipairs(list) do R.fix_place(p, i) end
end
local function fix_scene(def)
    fix_places(def.places)
    if type(def.facings) == "table" then
        for i, f in ipairs(def.facings) do
            f.id = f.id or ("facing" .. i)
            fix_places(f.places)
        end
    end
end

neo.scene = definer(D.scenes, "scene", fix_scene)
neo.item = definer(D.items, "item")
neo.character = definer(D.characters, "character")
neo.conversation = definer(D.conversations, "conversation")

-- A named handler, for what is kept in a save by name (timers, clock alarms, the countdown's end).
function neo.on(name, f) D.handlers[name] = f end
function R.handle(name, ...)
    local f = D.handlers[name]
    if not f then
        R.log("no handler named " .. tostring(name))
        return
    end
    R.run(f, ...)
end
-- What runs when a new game starts (after the start scene is set, before it is entered).
function neo.on_start(f) D.starts[#D.starts + 1] = f end

-- Another of the game's scripts, run as the main one is.
function neo.include(path)
    local code = host.read(path)
    if not code then error("script " .. tostring(path) .. " is missing", 2) end
    local f, why = loadstring(code, "@" .. path)
    if not f then error(why, 2) end
    return f()
end

-- What the game is at just now, for its scripts.
function neo.scene_now() return S.scene, S.facing end
function neo.visited(scene) return S.visited[scene or S.scene] or 0 end
