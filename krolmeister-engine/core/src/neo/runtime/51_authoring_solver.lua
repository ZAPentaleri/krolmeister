-- Part of the Krolmeister Project (2019-2026).
-- ── the solver: a game played through as a player plays it (authoring and test builds only) ───────────────
-- R.solver plays a game by its own rules, with no route written by hand. It clicks the places that are live, uses
-- items on places and on each other, chooses replies, turns and goes between scenes, waits where timers or the clock
-- matter, and solves each puzzle through what its kind knows: an answer the puzzle or its preset gives, else a search
-- of the puzzle's own small state. Its report says whether the game can be won and gives the shortest route found,
-- every ending reached, dead ends (states the game cannot be won from, with the step that led there), content no route
-- reaches, and puzzles it could not solve, with why. A route is a script of the test tool's commands, so krolneo
-- --script plays it back as it was found.
--
-- How it searches:
--   * Every input goes through the game's own frame (neo_frame) as the test tool gives it: a click is the pointer
--     moved, pressed, let go and a frame more, at the frame length the route is played at. Nothing is drawn while
--     it searches (the drawing calls do nothing; text is only measured), and the game's chance is kept in each
--     snapshot, so a route found plays back the same.
--   * A state where nothing goes on (no caption, conversation or puzzle) is a snapshot: the game's state S and the
--     few values beside it. States are told apart by S written out, less what only passes (the time played, how
--     often a scene was seen beyond twice, the clock to its step, timers to theirs, a countdown's time left).
--   * The map is a network at the state the game is in: from where the player stands, every click that only moves
--     (to another scene, facing or close-up) is an edge, found by trying it; the network is kept for that state
--     (less where the player stands), so it is built once for every place in it. An interaction is any other click,
--     an item used on a place, two items put together, or a wait for the next timer or clock alarm.
--   * An interaction may open a conversation or a puzzle: what follows is searched there and then, replaying from the
--     snapshot (a conversation: every way through its replies, keeping the outcomes no other outcome holds within; a
--     puzzle: its answer, else a search of its parts' states, shortest first, nearest the goal first).
--   * Finding a win: best first, the state with the most of its game state set first (as a player does what can be
--     done), shortest route among those. The route found is then made shorter: each step left out in turn, from the
--     last, while the rest still wins.
--   * Planning back from the win: the winning route's steps are what a state must still do. A state off the route is
--     tried by playing the route's later steps from it, then by a search of its own; one that cannot win is a dead end
--     (no ending can be reached at all from it: a soft lock), or doomed (only a loss can follow).
--   * Exploring: breadth first, a state kept only while it sets something no state before it did (a flag or variable
--     at a value, an item, a place seen), for the endings and the content any route reaches.
-- Budgets are counts (states, commands), never times, so the same game gives the same report on every computer.
do
local V = {}
R.solver = V

V.defaults = {
    frame = 33,            -- the frame length the route is played at (krolneo --frame)
    level = nil,           -- the difficulty chosen at a new game (the game's default when nil)
    options = nil,         -- the player's options while solving: { no_timers = true, ... }
    find_states = 3000,    -- states expanded at most while finding a win
    explore_states = 1500, -- states expanded at most while exploring
    dead_end_states = 200, -- states off the winning route tried for dead ends
    dead_end_search = 300, -- states a dead-end search may expand from one state
    puzzle_states = 1500,  -- moves a puzzle's search may try
    puzzle_commands = 30000, -- commands a puzzle's search may take
    talk_states = 600,     -- states a conversation's search may try
    talk_outcomes = 24,    -- outcomes kept from one conversation
    visited_cap = 2,       -- how often a scene was seen counts up to this, no further
    clock_step = 15,       -- the clock told apart to so many minutes
    timer_step = 5000,     -- timers told apart to so many milliseconds
    longest_wait = 120000, -- the longest wait for a timer or alarm, in milliseconds
    follow_steps = 4,      -- steps on from a state that set something new searched before the rest
    shorten = true,        -- make the route found shorter
    yield_every = 400,     -- commands between pauses (each "solve step")
    max_commands = 800000, -- commands at most in all: the search ends there and reports what it found
}

-- ── a session ───────────────────────────────────────────────────────────────
local function new_session(opts)
    local o = {}
    for k, v in pairs(V.defaults) do o[k] = v end
    for k, v in pairs(opts or {}) do o[k] = v end
    return {
        opts = o,
        commands = 0, frames = 0, episodes = 0, expanded = 0,
        heard = {}, saves = {},
        moves = {},       -- the moves seen, over every state: place -> { commands -> { to, lines } }
        covered = {},     -- the places expanded, by state less place: bare key -> { place -> true }
        choices = {},     -- the choices at a place, with what finding them read: place -> { { reads, cmds } }
        results = {},     -- what changed nothing or only moved, with what it read: place|commands -> { { reads, move, lines } }
        outcomes = {},    -- what changed the game, with what it read: place|commands -> { { reads, outs = { lines ... } } }
        endings = {}, ending_list = {},
        puzzles = {}, puzzle_list = {}, solutions = {},
        errors = {}, error_list = {},
        seen = { scenes = {}, facings = {}, places = {}, items = {}, conversations = {}, nodes = {}, replies = {} },
        problems = {},
        phase = "starting", spent = {},
    }
end
local X  -- the session running

-- ── what the game says while solving: kept, never printed ──────────────────
function V.heard(line)
    line = tostring(line)
    local h = X.heard
    h[#h + 1] = line
    if #h > 64 then table.remove(h, 1) end
    if line:find("^script error") or line:find("^a frame stopped") or line:find("^no scene named") or
        line:find("^no conversation named") or line:find("^no handler named") or line:find("has no part named") or
        line:find("^no item named") then
        if not X.errors[line] then
            X.errors[line] = true
            X.error_list[#X.error_list + 1] = { text = line, at = X.where_now, route = X.route_now }
        end
    end
    local pid = line:match("^puzzle solved: (.+)$")
    if pid then X.solved_now = pid end
end

-- ── drawing switched off, the host's other calls kept ──────────────────────
local DRAWN = { "fill", "frame", "line", "poly", "ellipse", "layer_begin", "layer_end", "pano_draw", "pano_patch" }
local KEPT = { "fill", "frame", "line", "poly", "ellipse", "layer_begin", "layer_end", "pano_draw", "pano_patch", "picture", "picture_quad", "text",
    "babble", "log", "save_write", "save_read" }
function V.quiet(on)
    if on and not V.host then
        local h = {}
        for _, k in ipairs(KEPT) do h[k] = host[k] end
        V.host = h
        local none = function() end
        for _, k in ipairs(DRAWN) do host[k] = none end
        local sizes = {}
        local function exists(name)
            if name == nil then return false end
            local known = sizes[name]
            if known == nil then
                known = host.picture_size(name) ~= nil
                sizes[name] = known
            end
            return known
        end
        host.picture = function(name) return exists(name) end
        host.picture_quad = function(name) return exists(name) end
        local measured, count = {}, 0
        host.text = function(s, x, y, w, ht, size, r, g, b, a, ax, ay, kind, wrap)
            local key = table.concat({ tostring(s), w or 0, ht or 0, size or 16, tostring(kind), tostring(wrap) }, "\1")
            local m = measured[key]
            if not m then
                local tall, widest = h.text(s, 0, 0, w, ht, size, 255, 255, 255, 255, ax, ay, kind, wrap, true)
                m = { tall, widest }
                count = count + 1
                if count > 20000 then measured, count = {}, 0 end
                measured[key] = m
            end
            return m[1], m[2]
        end
        local voiced = {}
        host.babble = function(...)
            local args = { ... }
            for i = 1, select("#", ...) do args[i] = tostring(args[i]) end
            local key = table.concat(args, "\1", 2)
            local ms = voiced[key]
            if ms == nil then
                ms = h.babble(...) or 0
                if host.stop then host.stop((...)) end
                voiced[key] = ms
            end
            return ms
        end
        host.log = function(line) V.heard(line) end
        V.asking(true)
        host.save_write = function(name, text)
            X.saves[name] = text
            return true
        end
        host.save_read = function(name)
            if X.saves[name] ~= nil then return X.saves[name] end
            if name == "options" then return h.save_read(name) end
            return nil
        end
    elseif not on and V.host then
        V.asking(false)
        for k, f in pairs(V.host) do host[k] = f end
        V.host = nil
    end
end

-- ── input, as the test tool gives it ────────────────────────────────────────
local IN = { x = -1, y = -1, down = false, right = false, pq = false, rq = false, rpq = false, rrq = false,
    keys = {}, keys_up = {}, held = {}, repeats = {}, typed = "", wheel = 0 }

local function pointer(x, y, down, right)
    IN.x, IN.y = x, y
    if down and not IN.down then IN.pq = true end
    if not down and IN.down then IN.rq = true end
    if right and not IN.right then IN.rpq = true end
    if not right and IN.right then IN.rrq = true end
    IN.down, IN.right = down, right
end

local function tick(ms)
    X.frames = X.frames + 1
    local held = {}
    for i, k in ipairs(IN.held) do held[i] = k end
    local input = { ms = ms, x = IN.x, y = IN.y, down = IN.down, pressed = IN.pq, released = IN.rq,
        right_pressed = IN.rpq, right_released = IN.rrq, pointer = false, wheel = IN.wheel,
        keys = IN.keys, keys_up = IN.keys_up, held = held, repeats = IN.repeats, typed = IN.typed }
    IN.pq, IN.rq, IN.rpq, IN.rrq, IN.wheel = false, false, false, false, 0
    IN.keys, IN.keys_up, IN.repeats, IN.typed = {}, {}, {}, ""
    if X.driving then
        coroutine.yield(input)
        return
    end
    local ok, why = pcall(neo_frame, input)
    if not ok then V.heard("a frame stopped: " .. tostring(why)) end
end

local function key_action(code, down)
    if code <= 0 or code >= 256 then return end
    local at
    for i, k in ipairs(IN.held) do if k == code then at = i end end
    if down then
        IN.keys[#IN.keys + 1] = code
        if not at then IN.held[#IN.held + 1] = code else IN.repeats[#IN.repeats + 1] = code end
    elseif at then
        table.remove(IN.held, at)
        IN.keys_up[#IN.keys_up + 1] = code
    end
end

-- Where a target is clicked: the middle of its box, or a point inside its polygon (the middle of its widest row
-- through its middle height); nil when no target has that key.
function R.target_point(key)
    for i = #R.targets, 1, -1 do
        local t = R.targets[i]
        if t.key == key then
            if t.poly then
                local top, bottom = 1e9, -1e9
                for k = 2, #t.poly, 2 do top, bottom = math.min(top, t.poly[k]), math.max(bottom, t.poly[k]) end
                local y = math.floor((top + bottom) / 2)
                for x = 0, R.W do
                    if R.hits(t, x, y) then
                        local x2 = x
                        while R.hits(t, x2 + 1, y) do x2 = x2 + 1 end
                        return math.floor((x + x2) / 2), y
                    end
                end
                return nil
            end
            return math.floor(t.x + t.w / 2), math.floor(t.y + t.h / 2)
        end
    end
    return nil
end

-- ── the test tool's commands, played here as krolneo plays them ─────────────
local function words(line)
    local out = {}
    for w in tostring(line):gmatch("%S+") do out[#out + 1] = w end
    return out
end

local function run_ms(ms)
    local F = X.opts.frame
    local t = 0
    while t < ms do
        tick(F)
        t = t + F
    end
end

local function where(w, at)
    if w[at] and w[at]:match("^%d") and w[at + 1] then return tonumber(w[at]), tonumber(w[at + 1]) end
    if not w[at] then return nil end
    return R.target_point(w[at])
end

local function click_at(x, y, right)
    local F = X.opts.frame
    pointer(x, y, false, false)
    tick(F)
    pointer(x, y, not right, right == true)
    tick(F)
    pointer(x, y, false, false)
    tick(F)
    tick(F)
end

local function point_to(x, y, down)
    pointer(x, y, down, false)
    tick(X.opts.frame)
end

local function saying(talk)
    if R.caption or R.cut then return true end
    return R.talk ~= nil and R.talk.id == talk and (R.talk.after ~= nil or #R.captions > 0)
end

-- One command; true, or false and why it could not be played.
function V.command(line)
    X.commands = X.commands + 1
    if X.commands > X.opts.max_commands then X.spent_all = true end
    local F = X.opts.frame
    local w = words(line)
    local cmd = w[1]
    if cmd == "wait" then
        run_ms(tonumber(w[2]) or 1000)
    elseif cmd == "click" or cmd == "right" then
        tick(F)
        local x, y = where(w, 2)
        if not x then return false, "nothing to click: " .. tostring(w[2]) end
        click_at(x, y, cmd == "right")
    elseif cmd == "move" or cmd == "down" then
        tick(F)
        local x, y = where(w, 2)
        if not x then return false, "nothing there: " .. tostring(w[2]) end
        if cmd == "move" then
            point_to(x, y, IN.down)
        else
            point_to(x, y, false)
            point_to(x, y, true)
        end
        run_ms(F)
    elseif cmd == "up" then
        point_to(IN.x, IN.y, false)
        run_ms(F)
    elseif cmd == "drag" then
        tick(F)
        local x1, y1 = where(w, 2)
        if not x1 then return false, "nothing to drag: " .. tostring(w[2]) end
        local to = (w[2] and w[2]:match("^%d")) and 4 or 3
        local x2, y2 = where(w, to)
        if not x2 then return false, "nowhere to drag to: " .. tostring(w[to]) end
        point_to(x1, y1, false)
        point_to(x1, y1, true)
        for i = 1, 10 do point_to(x1 + math.floor((x2 - x1) * i / 10), y1 + math.floor((y2 - y1) * i / 10), true) end
        point_to(x2, y2, false)
        run_ms(F)
    elseif cmd == "hold" then
        tick(F)
        local x, y = where(w, 2)
        if not x then return false, "nothing to hold: " .. tostring(w[2]) end
        point_to(x, y, false)
        point_to(x, y, true)
        run_ms(tonumber(w[3]) or 500)
        point_to(x, y, false)
        run_ms(F)
    elseif cmd == "key" then
        local code = tonumber(w[2]) or 0
        key_action(code, true)
        run_ms(F)
        key_action(code, false)
    elseif cmd == "keydown" or cmd == "keyup" then
        key_action(tonumber(w[2]) or 0, cmd == "keydown")
        run_ms(F)
    elseif cmd == "wheel" then
        IN.wheel = IN.wheel + (tonumber(w[2]) or 0)
        run_ms(F)
    elseif cmd == "type" then
        IN.typed = IN.typed .. (tostring(line):match("^%s*type (.*)$") or "")
        run_ms(F)
    elseif cmd == "skip" then
        local talk = R.talk and R.talk.id or ""
        for _ = 1, 600 do
            if not saying(talk) then break end
            local x, y = R.target_point("caption")
            if x then click_at(x, y, false) else run_ms(100) end
        end
        run_ms(F * 2)
    else
        return false, "unknown command: " .. tostring(cmd)
    end
    if X.commands % X.opts.yield_every == 0 and coroutine.running() and not X.no_yield then coroutine.yield() end
    return true
end

-- Commands in turn; true, or false and why at the first that could not be played.
local function play(lines)
    for _, line in ipairs(lines) do
        local ok, why = V.command(line)
        if not ok then return false, why end
    end
    return true
end

-- ── what an interaction reads ───────────────────────────────────────────────
-- While solving, S's maps (flags, vars, got, said, keep) sit behind stand-ins that note each key read, and the
-- runtime's questions of the state (an item carried, a scene seen, a task, the journal, the clock, a timer, the
-- countdown, the level) note what was asked. What an interaction read, with the values then, says when its outcome
-- found before still holds: a click that changed nothing, or only moved, is not played again while all it read is
-- as it was.
local MAPS = { flags = "flag", vars = "var", got = "got", said = "said", keep = "keep" }
local FIELD_OF = { flag = "flags", var = "vars", got = "got", said = "said", keep = "keep" }
local REC = nil

local function stand_ins()
    for field, prefix in pairs(MAPS) do
        local back = S[field] or {}
        local mt = getmetatable(back)
        if not (mt and mt.solver_back) then
            S[field] = setmetatable({}, {
                solver_back = back,
                __index = function(_, k)
                    if REC then REC[prefix .. ":" .. tostring(k)] = true end
                    return back[k]
                end,
                __newindex = function(_, k, v)
                    if REC then REC[prefix .. ":" .. tostring(k)] = true end
                    back[k] = v
                end,
            })
        end
    end
end

-- A map's own table, behind its stand-in.
local function own(t)
    local mt = type(t) == "table" and getmetatable(t)
    if mt and mt.solver_back then return mt.solver_back end
    return t
end

-- S as it is, its maps their own tables (not a copy).
local function plain_S()
    local c = {}
    for k, v in pairs(S) do c[k] = own(v) end
    return c
end

-- The value now of something read.
local function read_value(k, st)
    local kind, name = k:match("^(%w+):(.*)$")
    kind = kind or k
    local field = FIELD_OF[kind]
    if field then
        local map = own(st[field] or {})
        local v = map[name]
        if v == nil and tonumber(name) then v = map[tonumber(name)] end
        if type(v) == "table" then return V.serialize(v) end
        return v
    elseif kind == "has" then
        for _, it in ipairs(st.items) do if it == name then return true end end
        return false
    elseif kind == "items" then
        return table.concat(st.items, ",")
    elseif kind == "hand" then
        return st.hand
    elseif kind == "clock" then
        return st.clock.day .. ":" .. st.clock.minute .. ":" .. tostring(st.clock.rate)
    elseif kind == "visited" then
        return math.min((st.visited or {})[name] or 0, X.opts.visited_cap)
    elseif kind == "task" then
        for _, t in ipairs(st.tasks) do if t.id == name then return t.done and "done" or "open" end end
        return nil
    elseif kind == "journal" then
        for _, e in ipairs(st.journal) do if e.id == name then return true end end
        return false
    elseif kind == "timers" then
        -- (Each timer with what is left of it, in steps: a click that takes a while may see one run out.)
        local names = {}
        for n, t in pairs(st.timers or {}) do names[#names + 1] = n .. ":" .. math.floor((t.left or 0) / X.opts.timer_step) end
        table.sort(names)
        return table.concat(names, ",") .. "|" .. #(st.alarms or {}) .. "|" .. tostring(st.countdown ~= nil)
    elseif kind == "timer" then
        local t = (st.timers or {})[name]
        return t and math.floor((t.left or 0) / X.opts.timer_step) or nil
    elseif kind == "countdown" then
        -- (To the timers' step: what a countdown brings about may come seconds into a click that takes a while.)
        return st.countdown and math.floor((st.countdown.left or 0) / X.opts.timer_step) or nil
    elseif kind == "level" then
        return st.difficulty
    elseif kind == "time" then
        -- (The clock to its step, whether it runs, and the alarms set: what time brings about while a click plays.)
        local c = st.clock or {}
        local alarms = {}
        for _, a in ipairs(st.alarms or {}) do alarms[#alarms + 1] = tostring(a.day) .. ":" .. tostring(a.minute) end
        return tostring(c.day) .. ":" .. math.floor((c.minute or 0) / X.opts.clock_step) .. ":" .. tostring(c.rate) .. "|" ..
            table.concat(alarms, ",")
    elseif kind == "docs" then
        -- (Each document kept, with the pages of it read.)
        local out = {}
        for id, d in pairs(type(st.docs) == "table" and st.docs or {}) do
            local pages = {}
            for pg in pairs(type(d) == "table" and type(d.read) == "table" and d.read or {}) do pages[#pages + 1] = tostring(pg) end
            table.sort(pages)
            out[#out + 1] = tostring(id) .. ":" .. table.concat(pages, ".")
        end
        table.sort(out)
        return table.concat(out, ",")
    elseif kind == "hints" then
        return V.serialize(st.hint_steps or {}) .. "|" .. tostring(st.hints_used)
    elseif kind == "view" then
        -- (Where the player looks: the panorama's turn in the scene now and each model's, to five degrees.)
        local parts = {}
        local function step(v) return tostring(math.floor((tonumber(v) or 0) / 5 + 0.5)) end
        local pv = type(st.pano) == "table" and st.pano[st.scene]
        if type(pv) == "table" then parts[#parts + 1] = step(pv.yaw) .. "," .. step(pv.pitch) .. "," .. step(pv.fov) end
        local keys = {}
        for k in pairs(type(st.models) == "table" and st.models or {}) do keys[#keys + 1] = tostring(k) end
        table.sort(keys)
        for _, k in ipairs(keys) do
            local m = st.models[k]
            if type(m) == "table" then parts[#parts + 1] = k .. ":" .. step(m.yaw) .. "," .. step(m.pitch) .. "," .. step(m.roll) .. "," .. step((m.zoom or 1) * 20) end
        end
        return table.concat(parts, ";")
    elseif kind == "ask" then
        local fname, arg = name:match("^([%w_]+):(.*)$")
        local f = fname and V.asked_by_call[fname]
        if not f then return nil end
        local now = S
        S = st
        local ok, v = pcall(f, arg ~= "nil" and arg or nil)
        S = now
        if not ok then return nil end
        if type(v) == "table" then v = V.serialize(v) end
        return v
    end
    return nil
end

-- The reads noted, with their values now; whether they still hold.
-- (A value read that was nil is kept as NONE, so that it is checked too.)
local NONE = {}
local function reads_now(rec, st)
    local out = {}
    for k in pairs(rec) do
        local name = k:match("^var:(.*)$")
        if not (name and X.time_vars and X.time_vars[name]) then
            local v = read_value(k, st)
            if v == nil then v = NONE end
            out[k] = v
        end
    end
    out.timers = read_value("timers", st)
    -- (The hints given so far: a hint asked for gives the next, until there are none.)
    out.hints = read_value("hints", st)
    -- (So is the time: a click that takes a while lets the clock run on and its alarms ring.)
    out.time = read_value("time", st)
    -- (So are the documents kept: reading one keeps it, by the runtime's own hand.)
    out.docs = read_value("docs", st)
    -- (The item in hand is read by every click, by the runtime itself: a click with one in hand uses it.)
    local hand = read_value("hand", st)
    if hand == nil then hand = NONE end
    out.hand = hand
    -- (So is where the player looks: what can be clicked in a panorama, or on a model, is what is in view.)
    out.view = read_value("view", st)
    return out
end
local function reads_hold(reads, st)
    for k, v in pairs(reads) do
        local now = read_value(k, st)
        if now == nil then now = NONE end
        if now ~= v then return false end
    end
    return true
end
V.reads_hold = reads_hold

-- The runtime's questions of the state, noted while solving.
local ASKED = {
    { neo, "has", function(a) return "has:" .. tostring(a) end },
    { neo, "items", function() return "items" end },
    { neo, "hand", function() return "hand" end },
    { neo, "visited", function(a) return "visited:" .. tostring(a or S.scene) end },
    { neo, "difficulty", function() return "level" end },
    { neo.tasks, "is_done", function(a) return "task:" .. tostring(a) end },
    { neo.tasks, "has", function(a) return "task:" .. tostring(a) end },
    { neo.journal, "has", function(a) return "journal:" .. tostring(a) end },
    { neo.timer, "left", function(a) return "timer:" .. tostring(a) end },
    { neo, "give", function(a) return "has:" .. tostring(a) end },
    { neo, "take", function(a) return "has:" .. tostring(a) end },
    { neo.tasks, "add", function(a) return "task:" .. tostring(a) end },
    { neo.tasks, "done", function(a) return "task:" .. tostring(a) end },
    { neo.journal, "add", function(a) return "journal:" .. tostring(a) end },
    { neo.countdown, "left", function() return "countdown" end },
}
for _, name in ipairs({ "now", "day", "time", "period", "between", "text" }) do
    ASKED[#ASKED + 1] = { neo.clock, name, function() return "clock" end }
end
-- (Questions of the runtime's other parts, where the build has them: noted as "ask:NAME:ARGUMENT", and asked again
-- of a state when it is checked.)
V.asked_by_call = {}
local function ask_key(name) return function(a) return "ask:" .. name .. ":" .. tostring(a) end end
for _, q in ipairs({ { neo, "knows" }, { neo, "deduced" }, { neo, "known" }, { neo.documents, "has" }, { neo, "reading" } }) do
    -- (Learning a fact, keeping a document: depended on as asking whether it is known or kept.)
    if q[1] and q[1][q[2]] then
        ASKED[#ASKED + 1] = { q[1], q[2], ask_key(q[2]) }
        V.asked_by_call[q[2]] = q[1][q[2]]
    end
end
for _, q in ipairs({ { neo, "learn", "knows" }, { neo.documents, "give", "has" } }) do
    if q[1] and q[1][q[2]] then
        ASKED[#ASKED + 1] = { q[1], q[2], ask_key(q[3]) }
    end
end
local function asking(on)
    if on and not V.asked then
        V.asked = {}
        for i, a in ipairs(ASKED) do
            local t, name, key = a[1], a[2], a[3]
            local f = t and t[name]
            if f then
                V.asked[i] = f
                t[name] = function(...)
                    if REC then REC[key(...)] = true end
                    return f(...)
                end
            end
        end
        -- (The bar's clock and items are shown, not read: nothing it draws is noted.)
        local bar = R.draw_bar
        V.asked.bar = bar
        R.draw_bar = function(...)
            local rec = REC
            REC = nil
            bar(...)
            REC = rec
        end
        -- (While an interaction plays, what the scene's drawing reads is the choices' business, not the click's:
        -- the choices where it stands are found again when that changes.)
        local scene = R.draw_scene
        V.asked.scene = scene
        R.draw_scene = function(...)
            if not V.clicking then return scene(...) end
            local rec = REC
            REC = nil
            scene(...)
            REC = rec
        end
        local serialize = R.serialize
        V.asked.serialize = serialize
        R.serialize = function(v, indent)
            if v == S then v = plain_S() end
            return serialize(own(v), indent)
        end
        local copy = R.copy
        V.asked.copy = copy
        R.copy = function(v)
            if v == S then v = plain_S() end
            return copy(own(v))
        end
        stand_ins()
    elseif not on and V.asked then
        for i, a in ipairs(ASKED) do
            if V.asked[i] then a[1][a[2]] = V.asked[i] end
        end
        R.draw_bar, R.serialize, R.copy, R.draw_scene = V.asked.bar, V.asked.serialize, V.asked.copy, V.asked.scene
        V.asked = nil
        for field in pairs(MAPS) do S[field] = own(S[field]) end
    end
end

V.asking = asking

-- ── snapshots ───────────────────────────────────────────────────────────────
-- What other parts of the runtime keep outside S while a game plays and must be kept with a snapshot, so that it
-- plays on the same once put back: R.solver.beside[name] = { get = function() -> a copy, set = function(copy) }.
V.beside = {}
-- (A panorama's turn under way and the scene and facing it was last seen at: kept beside S by the panoramas' part.)
if R.pano and type(R.pano.live) == "table" then
    V.beside.pano = {
        get = function()
            local out = {}
            for k, v in pairs(R.pano.live) do
                if k ~= "keys" and k ~= "drag" then out[k] = R.copy(v) end
            end
            return out
        end,
        set = function(c)
            local live = R.pano.live
            for k in pairs(live) do
                if k ~= "keys" then live[k] = nil end
            end
            live.keys = {}
            for k, v in pairs(c or {}) do live[k] = R.copy(v) end
        end,
    }
end
local function beside_now()
    local out = {}
    for name, b in pairs(V.beside) do out[name] = b.get() end
    return out
end

local function snap()
    return {
        beside = beside_now(),
        S = R.copy(plain_S()), checkpoint = R.checkpoint, carry = R.clock_carry, bar_first = R.bar_first, news = R.journal_news,
        music = R.music_now, effect = R.next_effect, choosing = R.choosing, saves = R.copy(X.saves),
        krng = R.kit and R.kit.random_state and R.kit.random_state(), hrng = host.random_state and host.random_state(),
        x = IN.x, y = IN.y,
        -- (A conversation waiting on the player's reply, nothing said meanwhile: kept by name and part, so that each
        -- reply is tried from here without playing the way to it again.)
        talk = R.talk and R.talk.phase == "replies" and not R.caption and #R.captions == 0 and not R.puzzle and
            { id = R.talk.id, node = R.talk.node } or nil,
    }
end

local function restore(sn)
    S = R.copy(sn.S)
    if V.asked then stand_ins() end
    for name, b in pairs(V.beside) do b.set(sn.beside and sn.beside[name]) end
    R.talk, R.puzzle, R.captions, R.caption, R.panel, R.ending, R.pending = nil, nil, {}, nil, nil, nil, nil
    R.checkpoint, R.clock_carry, R.bar_first, R.journal_news = sn.checkpoint, sn.carry, sn.bar_first, sn.news
    R.music_now, R.next_effect, R.choosing = sn.music, sn.effect, sn.choosing
    R.release_taken, R.error_text, R.error_left, R.hovered_key = nil, nil, nil, nil
    R.reading, R.reading_from, R.overlay, R.credits_now, R.cut = nil, nil, nil, nil, nil
    if R.notebook_selected then R.notebook_selected, R.notebook_message, R.notebook_page = {}, nil, 1 end
    if R.notices then R.notices = {} end
    X.saves = R.copy(sn.saves)
    if R.kit and R.kit.random_state then R.kit.random_state(sn.krng or false) end
    if sn.hrng and host.random_state then host.random_state(sn.hrng) end
    IN.x, IN.y, IN.down, IN.right = sn.x, sn.y, false, false
    IN.pq, IN.rq, IN.rpq, IN.rrq, IN.wheel = false, false, false, false, 0
    IN.keys, IN.keys_up, IN.held, IN.repeats, IN.typed = {}, {}, {}, {}, ""
    R.targets = {}
    local conv = sn.talk and R.D.conversations[sn.talk.id]
    if conv then R.talk = { conv = conv, id = sn.talk.id, node = sn.talk.node, phase = "replies" } end
end

-- ── telling states apart ────────────────────────────────────────────────────
-- A value written compactly, keys in order (a table seen twice on the way down is written as "^").
local function ser(v, out, seen)
    local t = type(v)
    if t == "table" then
        if seen[v] then
            out[#out + 1] = "^"
            return
        end
        seen[v] = true
        local keys = {}
        for k in pairs(v) do
            local kt = type(k)
            if kt == "string" or kt == "number" or kt == "boolean" then keys[#keys + 1] = k end
        end
        table.sort(keys, function(a, b)
            local ta, tb = type(a), type(b)
            if ta ~= tb then return ta < tb end
            if ta == "boolean" then return (a and 1 or 0) < (b and 1 or 0) end
            return a < b
        end)
        out[#out + 1] = "{"
        for _, k in ipairs(keys) do
            local x = v[k]
            if type(x) ~= "function" and type(x) ~= "userdata" and type(x) ~= "thread" then
                out[#out + 1] = tostring(k)
                out[#out + 1] = "="
                ser(x, out, seen)
                out[#out + 1] = ";"
            end
        end
        out[#out + 1] = "}"
        seen[v] = nil
    elseif t == "string" then
        out[#out + 1] = string.format("%q", v)
    elseif t == "number" then
        out[#out + 1] = (v == math.floor(v)) and string.format("%d", v) or string.format("%.4g", v)
    elseif t == "boolean" then
        out[#out + 1] = v and "T" or "F"
    end
end
function V.serialize(v)
    local out = {}
    ser(v, out, {})
    return table.concat(out)
end

-- The state as it is told apart: S less what only passes; without the place where the player stands, with `bare`.
local function state_view(st, bare)
    local o = X.opts
    local c = {}
    for k, v in pairs(st) do c[k] = v end
    c.playtime, c.checkpoint_name, c.hints_used, c.hint_steps, c.layers = nil, nil, nil, nil, nil
    -- (How a panorama or a model is turned is where the player looks, not what the game has come to.)
    c.pano, c.models = nil, nil
    local visited = {}
    for k, n in pairs(st.visited or {}) do visited[k] = math.min(n, o.visited_cap) end
    c.visited = visited
    if X and X.time_vars and next(X.time_vars) and type(st.vars) == "table" then
        local vars = {}
        for k, v in pairs(own(st.vars)) do
            if not X.time_vars[k] then vars[k] = v end
        end
        c.vars = vars
    end
    if st.clock then
        c.clock = { day = st.clock.day, at = math.floor((st.clock.minute or 0) / o.clock_step), rate = st.clock.rate }
    end
    local timers = {}
    for k, t in pairs(st.timers or {}) do timers[k] = { math.floor((t.left or 0) / o.timer_step), t.every, t.play } end
    c.timers = timers
    if st.countdown then c.countdown = { total = st.countdown.total, on_end = st.countdown.on_end } end
    if bare then
        c.scene, c.facing, c.stack = nil, nil, nil
        local seen = {}
        for k in pairs(st.visited or {}) do seen[k] = true end
        c.visited = seen
    end
    return c
end
local function key_of(st) return V.serialize(state_view(st, false)) end
local function bare_key_of(st) return V.serialize(state_view(st, true)) end

local function place_of(st)
    local stack = {}
    for _, e in ipairs(st.stack or {}) do stack[#stack + 1] = tostring(e[1]) .. "/" .. tostring(e[2]) end
    return tostring(st.scene) .. "/" .. tostring(st.facing) .. (#stack > 0 and ("<" .. table.concat(stack, "<")) or "")
end
V.key_of, V.bare_key_of, V.place_of = key_of, bare_key_of, place_of

-- (The fields of S read one by one below, or that only pass.)
local ATOM_FIELDS = { flags = true, vars = true, items = true, got = true, said = true, keep = true, journal = true, tasks = true,
    visited = true, clock = true, stack = true, timers = true, alarms = true, countdown = true, hint_steps = true, layers = true }
-- What a state has set, as atoms ("flag:NAME=VALUE", "item:ID" ...), for progress and novelty.
local function atoms_of(st)
    local out = {}
    for k, v in pairs(st.flags or {}) do if v ~= nil and v ~= false then out[#out + 1] = "flag:" .. tostring(k) .. "=" .. tostring(v) end end
    local time_vars = X and X.time_vars or {}
    for k, v in pairs(st.vars or {}) do
        if type(v) ~= "table" and not time_vars[k] then out[#out + 1] = "var:" .. tostring(k) .. "=" .. tostring(v) end
    end
    for _, it in ipairs(st.items or {}) do out[#out + 1] = "item:" .. tostring(it) end
    for k in pairs(st.got or {}) do out[#out + 1] = "got:" .. tostring(k) end
    for k in pairs(st.said or {}) do out[#out + 1] = "said:" .. tostring(k) end
    for k, v in pairs(st.keep or {}) do if type(v) ~= "table" then out[#out + 1] = "keep:" .. tostring(k) .. "=" .. tostring(v) end end
    for _, e in ipairs(st.journal or {}) do out[#out + 1] = "journal:" .. tostring(type(e) == "table" and (e.id or e.text) or e) end
    for _, t in ipairs(st.tasks or {}) do out[#out + 1] = "task:" .. tostring(t.id) .. (t.done and "=done" or "") end
    for k in pairs(st.visited or {}) do out[#out + 1] = "seen:" .. tostring(k) end
    if st.clock then out[#out + 1] = "day:" .. tostring(st.clock.day) end
    if st.won then out[#out + 1] = "won" end
    -- (What other parts of the runtime keep in S, their maps' keys and values: facts known, documents kept ...)
    for field, t in pairs(st) do
        if type(t) == "table" and not ATOM_FIELDS[field] then
            for k, v in pairs(t) do
                if v ~= nil and v ~= false then out[#out + 1] = tostring(field) .. ":" .. tostring(k) end
            end
        end
    end
    return out
end
V.atoms_of = atoms_of

-- ── what was seen, for the content no route reaches ─────────────────────────
local function note_seen()
    local seen = X.seen
    if S.scene then
        seen.scenes[S.scene] = true
        if S.facing then seen.facings[S.scene .. "/" .. S.facing] = true end
    end
    for _, it in ipairs(S.items or {}) do seen.items[it] = true end
    for _, t in ipairs(R.targets or {}) do
        if t.place then seen.places[tostring(S.scene) .. "/" .. tostring(t.place.id)] = true end
    end
    if R.talk then
        seen.conversations[R.talk.id] = true
        if R.talk.node then seen.nodes[R.talk.id .. "/" .. R.talk.node] = true end
        if R.talk.phase == "replies" and R.talk.conv.nodes and R.talk.conv.nodes[R.talk.node] then
            for _, shown in ipairs(R.visible_replies(R.talk.conv.nodes[R.talk.node])) do seen.replies[shown.key] = true end
        end
    end
    if V.note_scene_puzzles then V.note_scene_puzzles() end
end

local function note_ending(route)
    local e = R.ending
    if not e then return end
    local id = e.kind .. ":" .. tostring(e.text)
    local known = X.endings[id]
    if not known or #route < #known.route then
        known = known or { kind = e.kind, text = e.text, route = route }
        known.route = route
        if not X.endings[id] then X.ending_list[#X.ending_list + 1] = known end
        X.endings[id] = known
    end
end

-- ── settling: the game played on until it waits for the player ──────────────
-- The state then: "quiet" (nothing goes on), "talk" (replies to choose), "puzzle" (a puzzle open), "choosing" (a
-- level to choose), "ending" (won or lost), or "busy" (still going on after every try).
-- (An open kit puzzle whose input is held off (a show playing, a chain running, pieces still falling) is busy too.)
local function busy()
    return R.caption ~= nil or #R.captions > 0 or R.pending ~= nil or (R.talk ~= nil and R.talk.phase ~= "replies") or
        (R.pano_turning ~= nil and R.pano_turning()) or R.cut ~= nil or
        (R.puzzle ~= nil and R.puzzle.kit ~= nil and R.kit ~= nil and R.kit.input_blocked ~= nil and R.kit.input_blocked(R.puzzle) == true)
end

-- An overlay over the game (a document being read, a notice, the credits): while one is open, the last target listed
-- whose key has no kind before a colon (its blocker), with the targets over it its own; nil when none is open.
local function overlay_at()
    if not (R.reading or R.overlay or (R.notices and #R.notices > 0)) then return nil end
    for i = #(R.targets or {}), 1, -1 do
        local k = tostring(R.targets[i].key)
        if not k:find(":") and k ~= "caption" and k ~= "puzzle" then return i end
    end
    return nil
end
V.overlay_at = overlay_at

local function status()
    if R.ending then return "ending" end
    if R.choosing then return "choosing" end
    if R.caption or #R.captions > 0 or R.pending or R.cut or (R.pano_turning and R.pano_turning()) then return "busy" end
    if overlay_at() then return "overlay" end
    if R.puzzle then
        if R.puzzle.solving or busy() then return "busy" end
        return "puzzle"
    end
    if R.talk and R.talk.phase == "replies" and not R.caption and #R.captions == 0 then return "talk" end
    if busy() then return "busy" end
    return "quiet"
end

-- Plays on after a command until the game waits for the player; the commands it took are added to `lines`.
local function settle(lines)
    local function add(line)
        lines[#lines + 1] = line
        V.command(line)
    end
    add("wait 100")
    for _ = 1, 30 do
        local s = status()
        note_seen()
        if s ~= "busy" then
            if s == "quiet" and S.timers and next(S.timers) then
                -- (A timer due within a moment is waited for: what follows a click may come a little later. A timer
                -- that runs again and again (a clock's tick) is always due soon: it is not waited for.)
                local soon
                for _, t in pairs(S.timers) do
                    if (t.left or 1e9) <= 600 and not (t.every and t.every > 0) then soon = true end
                end
                if not soon then return s end
                add("wait 600")
            else
                return s
            end
        elseif R.caption or #R.captions > 0 or R.cut or (R.talk and R.talk.phase ~= "replies") then
            add("skip")
            add("wait 200")
        else
            add("wait 300")
        end
    end
    return status()
end
V.settle = settle

-- ── choices where nothing goes on: the targets now ──────────────────────────
local function probe(sn)
    restore(sn)
    tick(0)
    note_seen()
    local out = {}
    for _, t in ipairs(R.targets) do out[#out + 1] = t end
    return out
end

-- R.solver.more_choices: functions giving more interactions where nothing goes on (each a list of commands).
V.more_choices = {}
-- (The notebook's deductions: each one not made whose facts are all known, linked as a player links them.)
if R.knowledge and neo.link then
    V.more_choices[#V.more_choices + 1] = function()
        local out = {}
        if not (R.knowledge.settings and R.knowledge.settings.notebook) then return out end
        for _, id in ipairs(R.knowledge.deduction_order or {}) do
            local d = R.knowledge.deductions[id]
            if d and not d.auto and not neo.deduced(id) and R.deduction_ready(d) then
                local cmd = { "click button:journal", "click journal:notebook" }
                for _, f in ipairs(d.from) do cmd[#cmd + 1] = "click fact:" .. f end
                cmd[#cmd + 1] = "click notebook:link"
                cmd[#cmd + 1] = "skip"
                cmd[#cmd + 1] = "click journal:close"
                out[#out + 1] = cmd
            end
        end
        return out
    end
end

local SKIPPED = { button = true, bar = true, menu = true, journal = true, caption = true, blocker = true, ending = true }
local function target_kind(key) return tostring(key):match("^([%w_]+):") or tostring(key) end

-- The interactions (and moves) to try where the player stands: click lists of commands.
local function choices_here(targets)
    local out, places, items = {}, {}, {}
    for _, t in ipairs(targets) do
        local kind = target_kind(t.key)
        if t.place then places[#places + 1] = t end
        if kind == "item" and t.item then items[#items + 1] = t.item end
        if not SKIPPED[kind] and kind ~= "item" then out[#out + 1] = { "click " .. t.key } end
    end
    for _, more in ipairs(V.more_choices) do
        for _, cmd in ipairs(more() or {}) do out[#out + 1] = cmd end
    end
    -- (An item left in hand, by what came before: put back, as a player puts it back before clicking anything else.)
    local held = own(S.hand)
    if held ~= nil then
        for _, it in ipairs(items) do
            if it == held then out[#out + 1] = { "click item:" .. it } end
        end
    end
    -- (Items: activated, used on each place that takes items, and put together where either names the other.)
    for _, it in ipairs(items) do
        local def = R.D.items[it] or {}
        if def.activate then out[#out + 1] = { "click item:" .. it } end
        for _, t in ipairs(places) do
            local p = t.place
            if (type(p.use) == "table" and p.use[it]) or p.on_item then out[#out + 1] = { "click item:" .. it, "click " .. t.key } end
        end
        for _, other in ipairs(items) do
            if other ~= it then
                local od = R.D.items[other] or {}
                if (type(od.use) == "table" and od.use[it]) or (type(def.use) == "table" and def.use[other]) then
                    out[#out + 1] = { "click item:" .. it, "click item:" .. other }
                end
            end
        end
    end
    return out
end

-- The wait for the next timer or clock alarm, in milliseconds (nil: nothing to wait for).
local function next_wait()
    local o = X.opts
    local ms
    for _, t in pairs(S.timers or {}) do
        if t.left and t.left > 0 then ms = math.min(ms or 1e12, t.left + o.frame) end
    end
    local rate = neo.clock.rate()
    if rate and rate > 0 then
        for _, a in ipairs(S.alarms or {}) do
            local minutes = a.minute - S.clock.minute
            if a.day then minutes = minutes + (a.day - S.clock.day) * 1440 end
            if minutes < 0 then minutes = minutes + 1440 end
            ms = math.min(ms or 1e12, math.ceil(minutes / rate * 1000) + o.frame)
        end
    end
    if not ms then return nil end
    return math.max(o.frame, math.min(ms, o.longest_wait))
end

-- ── puzzles ─────────────────────────────────────────────────────────────────
-- How a puzzle is solved, by what its kind knows. R.solver.solvers[kind] = { solve = function(p) -> a list of
-- commands (an answer), or nil; moves = function(p, targets) -> the commands to search with; state = function(p) ->
-- what tells its states apart }. A puzzle's own definition may give `solution` (a list of commands) or
-- `solve = function(p) -> commands`, and a preset may give the same functions in its spec (solve, solve_moves,
-- solve_state); those come first.
V.solvers = {}

local P_SKIP = { def = true, make = true, by_id = true, drawn = true, pointer = true, clock = true, last_part = true,
    shown = true, finish_at = true, reset_at = true, layout_cache = true }
local KIT_SKIP = { on = true, lent = true, behavior = true, preset = true, depth = true }
local function puzzle_view(p)
    local c = {}
    for k, v in pairs(p) do
        if not P_SKIP[k] and type(v) ~= "function" then c[k] = v end
    end
    if type(p.kit) == "table" then
        local kc = {}
        for k, v in pairs(p.kit) do if not KIT_SKIP[k] and type(v) ~= "function" then kc[k] = v end end
        c.kit = kc
    end
    return c
end

-- Numbers that only count time (…_until, …_at, …_ms, clock, t) are left out of a puzzle's state.
local function timeless(v, seen)
    if type(v) ~= "table" then return v end
    if seen[v] then return "^" end
    seen[v] = true
    local out = {}
    for k, x in pairs(v) do
        local ks = tostring(k)
        if not (type(x) == "number" and (ks:find("_until$") or ks:find("_at$") or ks:find("_ms$") or ks == "clock" or ks == "t" or
            ks == "time" or ks == "elapsed")) and type(x) ~= "function" then
            out[k] = timeless(x, seen)
        end
    end
    seen[v] = nil
    return out
end

local function puzzle_key(p)
    local judged = V.judged_now and V.judged_now(p)
    if judged then return V.judged_key(p, judged) end
    local kind = V.solvers[p.kind]
    local preset = R.kit and R.kit.presets and R.kit.presets[p.kind]
    local own
    if preset and preset.solve_state then own = R.run(preset.solve_state, p) end
    if own == nil and kind and kind.state then own = R.run(kind.state, p) end
    if own == nil then
        for _, st, sv in V.structures_solved(p) do
            if own == nil and sv.state and not V.kit_own(st, "solve_state", sv.state) then own = R.run(sv.state, p, st) end
        end
    end
    if own == nil then
        own = timeless(puzzle_view(p), {})
        -- (A part that springs back up once let go: whether it is down just now is only the moment.)
        for id, ps in pairs(type(own.state) == "table" and type(own.state.parts) == "table" and own.state.parts or {}) do
            local part = p.by_id and p.by_id[id]
            local press = part and part.press or "momentary"
            if type(ps) == "table" and (press == "momentary" or press == "release_ms") then ps.down = nil end
        end
        -- (The goals' own states (a sequence's log, a route walked) are kept by goal, a table, which no key names:
        -- written out in order of what they hold.)
        local r = p.kit and p.kit.rules
        if type(r) == "table" and type(r.goal_state) == "table" then
            local list = {}
            for _, st in pairs(r.goal_state) do list[#list + 1] = V.serialize(timeless(st, {})) end
            table.sort(list)
            own.goal_states = list
        end
    end
    -- (The puzzle's name too: two puzzles whose own states read the same are not one.)
    return V.serialize({ own, state_view(plain_S(), false), R.talk and { R.talk.id, R.talk.node, R.talk.phase },
        tostring(p.def and (p.def.id or p.def.title) or p.kind) })
end

-- How near its goal a kit puzzle is (0 to 1): as its preset says (solve_near), else from the kit's own goals.
local function nearness(p)
    local judged = V.judged_now and V.judged_now(p)
    if judged then return V.judged_near(p, judged) end
    local preset = R.kit and R.kit.presets and R.kit.presets[p.kind]
    if preset and preset.solve_near then
        local v = tonumber((R.run(preset.solve_near, p)))
        if v then return math.max(0, math.min(1, v)) end
    end
    for _, st, sv in V.structures_solved(p) do
        if sv.near then
            local v = tonumber((R.run(sv.near, p, st)))
            if v then return math.max(0, math.min(1, v)) end
        end
    end
    if not (R.kit and R.kit.goal_holds and p.make and p.make.goals ~= nil) then return 0 end
    local ok, ok2, share = pcall(R.kit.goal_holds, p, p.make.goals)
    if not ok then return 0 end
    if ok2 then return 1 end
    return tonumber(share) or 0
end

-- The texts a puzzle may want typed: its answers' words.
local function typed_answers(def)
    local out, seen = {}, {}
    local function add(s)
        if type(s) == "string" and s ~= "" and #s <= 64 and not seen[s] then
            seen[s] = true
            out[#out + 1] = s
        end
    end
    for _, k in ipairs({ "answer", "word", "solution_text", "phrase", "password", "code" }) do add(def[k]) end
    for _, k in ipairs({ "answers", "words", "accept" }) do
        if type(def[k]) == "table" then
            for _, s in ipairs(def[k]) do add(type(s) == "table" and (s.text or s[1]) or s) end
        end
    end
    return out
end

-- ── a base puzzle judged by its maker's own code ────────────────────────────
-- A base kit puzzle with no goals of its own may be judged by a function of its maker's: a spot's or a part's act that
-- calls p.solve() when the parts are right, else p.wrong(). What it wants is read from the judge itself. Each act is
-- played on the puzzle as it stands, its solve, wrong and leave caught and everything it changed put back, with every
-- value it reads noted (the puzzle's own reads, p.value, p.where, p.contents..., and the game's variables and flags).
-- An act that ends in solve or wrong is a judge. At the read where it stopped, the judge is given in turn each literal
-- of its own source and of the functions it calls (and true, false, none), until it reads on past it or solves: that
-- value is wanted there. A table it reads is first given as a stand-in that notes each entry read; else tables of
-- each length named. The wants then steer the solver: the takes and structures of the parts they name move toward
-- them, a state is as near its goal as its share of wants met, and its variables are told apart only by those the
-- acts read (the rest are the maker's notes: counts of events, messages).
local J = {}
do
local DBG = host.debug
local NIL, STOP = {}, {}
local SOURCES = {}

local function source_lines(src)
    local t = SOURCES[src]
    if t == nil then
        t = false
        local text = host.read and host.read(src:sub(2))
        if type(text) == "string" then
            t = {}
            for line in (text .. "\n"):gmatch("([^\n]*)\n") do t[#t + 1] = line end
        end
        SOURCES[src] = t
    end
    return t or nil
end

-- The strings and numbers written in one line of source (comments left out).
local function literals_in(line, out, seen)
    local function add(v)
        local k = type(v) .. ":" .. tostring(v)
        if not seen[k] then
            seen[k] = true
            out[#out + 1] = v
        end
    end
    local i, n = 1, #line
    while i <= n do
        local c = line:sub(i, i)
        if c == "-" and line:sub(i + 1, i + 1) == "-" then break end
        if c == '"' or c == "'" then
            local j, buf = i + 1, {}
            while j <= n do
                local d = line:sub(j, j)
                if d == "\\" then
                    local e = line:sub(j + 1, j + 1)
                    buf[#buf + 1] = (e == "n" and "\n") or (e == "t" and "\t") or e
                    j = j + 2
                elseif d == c then
                    break
                else
                    buf[#buf + 1] = d
                    j = j + 1
                end
            end
            add(table.concat(buf))
            i = j + 1
        elseif c:match("[%a_]") then
            i = i + #line:match("^[%w_]+", i)
        elseif c:match("%d") or (c == "." and line:sub(i + 1, i + 1):match("%d")) then
            local w = line:match("^%d*%.?%d+", i) or c
            local v = tonumber(w)
            if v then
                add(v)
                if line:sub(1, i - 1):match("%-%s*$") then add(-v) end
            end
            i = i + #w
        else
            i = i + 1
        end
    end
end

-- The literals of a function of the game's and of the functions it holds (up to a few deep).
local function literals_of(f, out, seen, done, depth)
    if type(f) ~= "function" or done[f] or depth > 4 or not DBG then return end
    done[f] = true
    local info = DBG.getinfo(f, "S")
    if info and type(info.source) == "string" and info.source:sub(1, 1) == "@" and (info.linedefined or 0) > 0 then
        local lines = source_lines(info.source)
        for i = info.linedefined, math.min(info.lastlinedefined or info.linedefined, lines and #lines or 0) do
            literals_in(lines[i], out, seen)
        end
    end
    for u = 1, 255 do
        local name, v = DBG.getupvalue(f, u)
        if name == nil then break end
        literals_of(v, out, seen, done, depth + 1)
    end
end

-- One act played and put back: its verdict ("solved", "wrong", "left" or nil) and what it read, in order, each
-- { key, value, name, args, sub }; `over` gives some reads other values (NIL: none), `proxied` names the table reads
-- given as stand-ins.
local function judge_run(p, part, over, proxied)
    local reads, verdict = {}, nil
    local kept = V.puzzle_snap(p)
    local function note(key, value, name, args, sub)
        reads[#reads + 1] = { key = key, value = value, name = name, args = args, sub = sub }
    end
    local function as_given(key, real)
        local v = over[key]
        if v == nil then return real end
        if v == NIL then return nil end
        return v
    end
    local wrapped = {}
    for k, f in pairs(p) do
        if type(f) == "function" and k ~= "solve" and k ~= "wrong" and k ~= "leave" then wrapped[k] = f end
    end
    for k, f in pairs(wrapped) do
        p[k] = function(...)
            local args = { ... }
            local key = k .. V.serialize(args)
            local r = { f(...) }
            local value = as_given(key, r[1])
            note(key, value, k, args)
            if proxied[key] and type(value) == "table" then
                local t = value
                value = setmetatable({}, { __index = function(_, sub)
                    local sk = key .. "[" .. tostring(sub) .. "]"
                    local v = as_given(sk, t[sub])
                    note(sk, v, k, args, sub)
                    return v
                end })
            end
            r[1] = value
            return unpack(r, 1, math.max(1, table.maxn(r)))
        end
    end
    local solve, wrong, leave = p.solve, p.wrong, p.leave
    p.solve = function() verdict = "solved" error(STOP, 0) end
    p.wrong = function() verdict = "wrong" error(STOP, 0) end
    p.leave = function() verdict = verdict or "left" error(STOP, 0) end
    local vars, flags = S.vars, S.flags
    local function map(prefix, t)
        return setmetatable({}, {
            __index = function(_, k)
                local key = prefix .. ":" .. tostring(k)
                local v = as_given(key, t[k])
                note(key, v, prefix, { k })
                return v
            end,
            __newindex = function(_, k, v)
                note(prefix .. ":" .. tostring(k), v, prefix, { k }, "written")
                t[k] = v
            end,
        })
    end
    S.vars, S.flags = map("var", vars), map("flag", flags)
    local quiet, run = X.no_yield, R.run
    X.no_yield = true
    -- (A maker's function the runtime runs inside the act stops with it at the verdict.)
    R.run = function(f, ...)
        if type(f) ~= "function" then return nil end
        local res = { pcall(f, ...) }
        if not res[1] and res[2] == STOP then error(STOP, 0) end
        if not res[1] then return run(function() error(res[2], 0) end) end
        return unpack(res, 2, math.max(2, table.maxn(res)))
    end
    local ok, why = pcall(part.act, p, part, false)
    R.run = run
    X.no_yield = quiet
    S.vars, S.flags = vars, flags
    for k, f in pairs(wrapped) do p[k] = f end
    p.solve, p.wrong, p.leave = solve, wrong, leave
    V.puzzle_back(kept, p)
    if not ok and why ~= STOP then verdict = nil end
    local clean = {}
    for _, r in ipairs(reads) do if r.sub ~= "written" then clean[#clean + 1] = r end end
    return verdict, clean, reads
end

-- (The values a read is given in turn: the literals of its own type first, then the others, true, false and none.)
local function candidates(r, lits)
    local out = {}
    local kind = type(r.value)
    local function add(ty)
        for _, c in ipairs(lits) do
            if type(c) == ty and c ~= r.value then out[#out + 1] = c end
        end
    end
    if kind == "boolean" then
        out[#out + 1] = not r.value
    end
    if kind == "number" then add("number") add("string") else add("string") add("number") end
    if kind ~= "boolean" then
        out[#out + 1] = true
        out[#out + 1] = false
    end
    if r.value ~= nil then out[#out + 1] = NIL end
    return out
end

-- (Tables of each length named, for a table read whose length is compared: its own entries, repeated.)
local function length_candidates(r, lits)
    local out, seen = {}, {}
    local function add(n)
        if n >= 0 and n <= 16 and n == math.floor(n) and not seen[n] and n ~= #r.value then
            seen[n] = true
            local t = {}
            for i = 1, n do t[i] = r.value[(i - 1) % math.max(1, #r.value) + 1] or ("x" .. i) end
            out[#out + 1] = t
        end
    end
    for _, c in ipairs(lits) do if type(c) == "number" then add(c) end end
    for n = 0, 4 do add(n) end
    return out
end

-- What one judge wants: a list of wants { key, name, args, sub, value (R.kit.NONE: none), len }, and whether it
-- solves once they are met.
local function wants_of(p, part, lits)
    local over, proxied, fixed, wants = {}, {}, {}, {}
    local verdict, reads, all = judge_run(p, part, over, proxied)
    -- (A read the act writes back is a count of its own, not what it judges by.)
    local function counts(list)
        for _, r in ipairs(list) do if r.sub == "written" then fixed[r.key] = true end end
    end
    counts(all)
    local function further(a, b)
        local had = {}
        for _, x in ipairs(a) do had[x.key] = true end
        for _, x in ipairs(b) do if not had[x.key] then return true end end
        return #b > #a
    end
    for _ = 1, 32 do
        if verdict ~= "wrong" then break end
        local r
        for i = #reads, 1, -1 do
            if not fixed[reads[i].key] then r = reads[i] break end
        end
        if not r then break end
        local accepted = false
        if type(r.value) == "table" and not proxied[r.key] then
            proxied[r.key] = true
            local v2, rs2, all2 = judge_run(p, part, over, proxied)
            if v2 == "solved" or further(reads, rs2) then
                counts(all2)
                accepted, fixed[r.key] = true, true
                verdict, reads = v2, rs2
            else
                proxied[r.key] = nil
            end
        end
        if not accepted then
            local list = type(r.value) == "table" and length_candidates(r, lits) or candidates(r, lits)
            for _, c in ipairs(list) do
                over[r.key] = c
                local v2, rs2, all2 = judge_run(p, part, over, proxied)
                if v2 == "solved" or (v2 ~= nil and further(reads, rs2)) then
                    counts(all2)
                    local w = { key = r.key, name = r.name, args = r.args, sub = r.sub }
                    if type(c) == "table" and c ~= NIL then w.len = #c
                    else w.value = c == NIL and R.kit.NONE or c end
                    wants[#wants + 1] = w
                    fixed[r.key], accepted = true, true
                    verdict, reads = v2, rs2
                    break
                end
                over[r.key] = nil
            end
            if not accepted then break end
        end
    end
    return wants, verdict == "solved"
end

-- (The variables a condition of the maker's names, wherever it is written in the definition.)
local function vars_named(t, out, depth, seen)
    if type(t) ~= "table" or depth > 8 or seen[t] then return end
    seen[t] = true
    if type(t.var) == "string" then out[t.var] = true end
    for _, v in pairs(t) do vars_named(v, out, depth + 1, seen) end
end

local UI_PARTS = { title = true, prompt = true, leave = true, hint = true, skip = true }

-- What a base puzzle's judges want, read once a puzzle is first searched: { judge = target key, wants, vars (the
-- variables told apart), solves (whether the wants met solve it) }, or false.
function V.judged(p)
    if not (p and p.kind == "make" and p.make and p.make.goals == nil and p.make.answers == nil and R.kit) then return nil end
    X.judged = X.judged or {}
    local id = tostring(p.def and (p.def.id or p.def.title) or p.kind)
    if X.judged[id] ~= nil then return X.judged[id] or nil end
    X.judged[id] = false
    if not (p.by_id and DBG) then return nil end
    local ids = {}
    for pid, part in pairs(p.by_id) do
        if type(part) == "table" and type(part.act) == "function" and not part.ui and not UI_PARTS[pid] then ids[#ids + 1] = pid end
    end
    table.sort(ids)
    local vars = {}
    vars_named(p.make, vars, 0, {})
    local best
    for _, pid in ipairs(ids) do
        local part = p.by_id[pid]
        local verdict, reads, all = judge_run(p, part, {}, {})
        -- (A variable an act reads, and does not write back as a count of its own, tells states apart.)
        local written = {}
        for _, r in ipairs(all) do if r.sub == "written" then written[r.key] = true end end
        for _, r in ipairs(reads) do
            if r.name == "var" and not written[r.key] then vars[tostring(r.args[1])] = true end
        end
        if verdict == "solved" or verdict == "wrong" then
            local lits, seen = {}, {}
            literals_of(part.act, lits, seen, {}, 0)
            local wants, solves = {}, verdict == "solved"
            if verdict == "wrong" then wants, solves = wants_of(p, part, lits) end
            for _, w in ipairs(wants) do if w.name == "var" then vars[tostring(w.args[1])] = true end end
            local info = { judge = "puzzle:" .. tostring(part.key or pid), wants = wants, solves = solves }
            if not best or (solves and not best.solves) or (solves == best.solves and #wants > #best.wants) then best = info end
        end
    end
    if best then
        best.vars = vars
        local said = {}
        for _, w in ipairs(best.wants) do said[#said + 1] = w.key .. "=" .. tostring(w.len and ("#" .. w.len) or w.value) end
        best.said = best.judge .. (best.solves and "" or " (not solved by the wants)") .. ": " ..
            (#said > 0 and table.concat(said, ", ") or "no wants")
    end
    X.judged[id] = best or false
    return best
end

-- The value now of what a want reads.
local function want_now(p, w)
    if w.name == "var" then return own(S.vars)[w.args[1]] end
    if w.name == "flag" then return own(S.flags)[w.args[1]] end
    local f = p[w.name]
    if type(f) ~= "function" then return nil end
    local ok, v = pcall(f, unpack(w.args, 1, table.maxn(w.args)))
    if not ok then return nil end
    if w.sub ~= nil then
        if type(v) ~= "table" then return nil end
        return v[w.sub]
    end
    return v
end

-- Whether a want is met now, and how near it is (0 to 1).
local function want_met(p, w)
    local v = want_now(p, w)
    if w.len then
        local n = type(v) == "table" and #v or 0
        return n == w.len, 1 - math.min(1, math.abs(n - w.len) / math.max(1, w.len))
    end
    if w.value == R.kit.NONE then return v == nil, 0 end
    if v == w.value or (v ~= nil and tostring(v) == tostring(w.value)) then return true, 1 end
    if type(v) == "number" and type(w.value) == "number" then
        return false, 0.5 * (1 - math.min(1, math.abs(v - w.value) / math.max(1, math.abs(w.value))))
    end
    return false, 0
end

local function judged_near(p, info)
    if #info.wants == 0 then return 0 end
    local sum = 0
    for _, w in ipairs(info.wants) do
        local met, part = want_met(p, w)
        sum = sum + (met and 1 or part)
    end
    return sum / #info.wants
end

-- (A want as a part's wanted value: the part, the value's name and the value; nil for a want of no one part.)
local function part_want(w)
    local a = w.args or {}
    if w.sub ~= nil then return nil end
    if w.name == "value" and a[1] ~= nil then return tostring(a[1]), tostring(a[2] or "value"), w.value end
    if w.name == "where" and a[1] ~= nil then return tostring(a[1]), "pos", w.value end
    if w.name == "contents" and a[1] ~= nil and w.len then return tostring(a[1]), "count", w.len end
    return nil
end

-- (A want as a structure's wanted placing: { piece, place }, { place, value, name } or { place, count }.)
local function placing_want(p, w)
    local a = w.args or {}
    if w.name == "where" and a[1] ~= nil and w.value ~= R.kit.NONE then return { piece = tostring(a[1]), place = tostring(w.value) } end
    if w.name == "contents" and a[1] ~= nil and w.len then return { place = tostring(a[1]), count = w.len } end
    if w.name == "values_by_place" and w.sub ~= nil and w.value ~= R.kit.NONE and R.kit.places then
        local place = R.kit.places(p, a[1])[tonumber(w.sub) or 0]
        if place then return { place = place, value = w.value, name = a[2] } end
    end
    return nil
end

local function sorted_names(t)
    local out = {}
    for k in pairs(t) do out[#out + 1] = k end
    table.sort(out)
    return out
end

-- The commands toward one want: the takes on the part it names, else the structures it is about.
local function toward(p, info, w)
    local K = R.kit
    local id = part_want(w)
    if id then
        local want = {}
        for _, x in ipairs(info.wants) do
            local xid, name, value = part_want(x)
            if xid == id then want[name] = value end
        end
        for _, name in ipairs(sorted_names(K.take_kinds)) do
            local entry = K.take_kinds[name]
            if entry.solve then
                for _, l in ipairs(K.take_parts(p, name)) do
                    if l.id == id or (l.o and l.o.target == id) then
                        local cmds = R.run(entry.solve, p, l, want)
                        if type(cmds) == "table" and #cmds > 0 then return cmds end
                    end
                end
            end
        end
    end
    local pw = placing_want(p, w)
    if pw then
        for _, st in ipairs(p.make and type(p.make.structures) == "table" and p.make.structures or {}) do
            local kind = type(st) == "table" and K.structure_kinds[st.kind]
            if kind and kind.solve then
                local cmds = R.run(kind.solve, p, st, { pw })
                if type(cmds) == "table" and #cmds > 0 then return cmds end
            end
        end
    end
    return nil
end

-- An answer from the wants: each want not met moved toward, in turn, as the game goes; then the judge clicked.
local function judged_answer(p, info)
    if not V.play_out then return nil end
    local tried, judged = {}, false
    return V.play_out(p, function(pp)
        if judged then return nil end
        for i, w in ipairs(info.wants) do
            if not want_met(pp, w) and (tried[i] or 0) < 3 then
                tried[i] = (tried[i] or 0) + 1
                local cmds = toward(pp, info, w)
                if cmds then return cmds end
            end
        end
        judged = true
        return { "click " .. info.judge }
    end, 80)
end

-- The moves searched in a judged puzzle: toward each want not met first, then each take's own moves on its part,
-- each structure's, every target clicked alone, the answers typed, and a wait.
local function judged_moves(p, targets, info)
    local K = R.kit
    local out, seen = {}, {}
    local function add(list)
        if type(list) ~= "table" or #list == 0 then return end
        local k = table.concat(list, "\n")
        if not seen[k] then
            seen[k] = true
            out[#out + 1] = list
        end
    end
    for _, w in ipairs(info.wants) do
        if not want_met(p, w) then add(toward(p, info, w)) end
    end
    for _, name in ipairs(sorted_names(K.take_kinds)) do
        local entry = K.take_kinds[name]
        if entry.solve_moves then
            for _, l in ipairs(K.take_parts(p, name)) do
                for _, mv in ipairs(R.run(entry.solve_moves, p, l) or {}) do add(mv) end
            end
        end
    end
    for _, st in ipairs(p.make and type(p.make.structures) == "table" and p.make.structures or {}) do
        local kind = type(st) == "table" and K.structure_kinds[st.kind]
        if kind and kind.solve_moves then
            for _, mv in ipairs(R.run(kind.solve_moves, p, st, targets) or {}) do add(mv) end
        end
    end
    for _, t in ipairs(targets or {}) do
        local k = tostring(t.key)
        local kind = k:match("^([%w_]+):")
        if kind == "puzzle" and k ~= "puzzle:leave" and k ~= "puzzle:hint" and k ~= "puzzle:skip" then add({ "click " .. k }) end
    end
    for _, s in ipairs(typed_answers(p.def or {})) do add({ "type " .. s, "key 13" }) end
    add({ "wait 500" })
    return out
end

-- What tells a judged puzzle's states apart: its own values (each take's own state as the take says, each
-- structure's arrangement as it says), and the game's state with only the variables the acts read.
local function judged_key(p, info)
    local K = R.kit
    local view = puzzle_view(p)
    local kit = {}
    for k, v in pairs(view.kit or {}) do kit[k] = v end
    if K.solve_take_state and kit.takes then kit.takes = K.solve_take_state(p) end
    -- (Where the runners draw the parts just now, and their glides, are only the moment.)
    if type(kit.runners) == "table" then
        local r = {}
        for k, v in pairs(kit.runners) do
            if k ~= "boxes" and k ~= "glides" and k ~= "order" and k ~= "by_id" then r[k] = v end
        end
        kit.runners = r
    end
    if kit.struct then
        local list = {}
        local whole = true
        for _, st in ipairs(kit.struct.list or {}) do
            local kind = K.structure_kinds[st.kind]
            local own_state = kind and kind.solve_state and R.run(kind.solve_state, p, st.spec)
            if own_state == nil then whole = false end
            list[#list + 1] = own_state
        end
        if whole then kit.struct = { list = list, hand = kit.struct.hand } end
    end
    view.kit = kit
    local own_view = timeless(view, {})
    local parts = type(own_view.state) == "table" and type(own_view.state.parts) == "table" and own_view.state.parts or {}
    for id, ps in pairs(parts) do
        local part = p.by_id and p.by_id[id]
        local press = part and part.press or "momentary"
        if type(ps) == "table" and (press == "momentary" or press == "release_ms") then ps.down = nil end
    end
    for _, name in ipairs(sorted_names(K.take_kinds)) do
        local entry = K.take_kinds[name]
        if entry.solve_state then
            for _, l in ipairs(K.take_parts(p, name)) do
                local ps = parts[l.id]
                if type(ps) == "table" and type(ps.values) == "table" then
                    ps.values = R.run(entry.solve_state, p, l, ps.values) or ps.values
                end
            end
        end
    end
    if type(own_view.state) == "table" then own_view.state.mistakes = nil end
    local s = plain_S()
    local vars = {}
    for k, v in pairs(s.vars or {}) do if info.vars[tostring(k)] then vars[k] = v end end
    s.vars = vars
    return V.serialize({ own_view, state_view(s, false), R.talk and { R.talk.id, R.talk.node, R.talk.phase },
        tostring(p.def and (p.def.id or p.def.title) or p.kind) })
end
J.moves, J.answer, J.key, J.near = judged_moves, judged_answer, judged_key, judged_near
end

-- (Read only once its judges have been read, as the puzzle is first answered: nil before that.)
function V.judged_now(p)
    if not (p and p.kind == "make" and X and X.judged) then return nil end
    return X.judged[tostring(p.def and (p.def.id or p.def.title) or p.kind)] or nil
end
V.judged_key, V.judged_near = J.key, J.near

-- How the puzzles of a kit structure with no preset of their own are solved: R.solver.structure_solvers[structure
-- kind] = { solve = function(p, spec) -> commands, moves = function(p, spec, targets) -> command lists, state =
-- function(p, spec) -> what tells its states apart, near = function(p, spec) -> 0 to 1 }, each used where the puzzle's
-- preset (or kind) gives none of its own.
V.structure_solvers = {}
-- (A structure kind's own moves and arrangement serve the puzzles its maker's code judges; elsewhere the puzzle's
-- own view and moves are kept.)
function V.kit_own(st, name, f)
    local kind = R.kit and type(st) == "table" and R.kit.structure_kinds[st.kind]
    return kind ~= nil and kind[name] == f
end
function V.structures_solved(p)
    local list = {}
    for _, st in ipairs(p.make and type(p.make.structures) == "table" and p.make.structures or {}) do
        local sv = type(st) == "table" and V.structure_solvers[st.kind]
        if sv then list[#list + 1] = { st, sv } end
    end
    local i = 0
    return function()
        i = i + 1
        if list[i] then return i, list[i][1], list[i][2] end
    end
end

local KEY_CODES = { 37, 38, 39, 40, 32, 13 }

-- Whether a puzzle's own code has asked for the item in hand while it was open (noted by puzzle, as it is played).
V.hand_readers = setmetatable({}, { __mode = "k" })
function V.reads_hand(p) return V.hand_readers[p.def or p] == true end
do
    local hand = neo.hand
    neo.hand = function(...)
        local p = R.puzzle
        if p and V.session then V.hand_readers[p.def or p] = true end
        return hand(...)
    end
end
-- Whether a definition's own functions read the pointer (p.pointer): read from their source, once a definition.
local POINTER_READS = setmetatable({}, { __mode = "k" })
function V.reads_pointer(def)
    local known = POINTER_READS[def]
    if known ~= nil then return known end
    local found, done = false, {}
    local function scan(f, depth)
        if found or type(f) ~= "function" or done[f] or depth > 3 then return end
        done[f] = true
        local info = DBG and DBG.getinfo(f, "S")
        if not (info and type(info.source) == "string" and info.source:sub(1, 1) == "@" and (info.linedefined or 0) > 0) then
            -- (Source not to be read: taken as reading it.)
            found = true
            return
        end
        local lines = source_lines(info.source)
        if not lines then
            found = true
            return
        end
        for i = info.linedefined, math.min(info.lastlinedefined or info.linedefined, #lines) do
            if lines[i]:find("pointer", 1, true) then
                found = true
                return
            end
        end
        for u = 1, 255 do
            local name, v = DBG.getupvalue(f, u)
            if name == nil then break end
            scan(v, depth + 1)
        end
    end
    for _, v in pairs(def) do scan(v, 0) end
    POINTER_READS[def] = found
    return found
end
-- The commands searched in a puzzle: each part clicked; with no answer known, keys, the answers typed and a wait.
local function puzzle_moves(p, targets)
    local judged = V.judged_now(p)
    if judged then return J.moves(p, targets, judged) end
    local preset = R.kit and R.kit.presets and R.kit.presets[p.kind]
    local kind = V.solvers[p.kind]
    if preset and preset.solve_moves then
        local own = R.run(preset.solve_moves, p, targets)
        if type(own) == "table" then return own end
    end
    if kind and kind.moves then
        local own = R.run(kind.moves, p, targets)
        if type(own) == "table" then return own end
    end
    for _, st, sv in V.structures_solved(p) do
        if sv.moves and not V.kit_own(st, "solve_moves", sv.moves) then
            local own = R.run(sv.moves, p, st, targets)
            if type(own) == "table" then return own end
        end
    end
    local out = {}
    local parts = {}
    for _, t in ipairs(targets) do
        local k = tostring(t.key)
        local kind = k:match("^([%w_]+):")
        if kind and not SKIPPED[kind] and kind ~= "item" and k ~= "puzzle:leave" and k ~= "puzzle:hint" and k ~= "puzzle:skip" then
            out[#out + 1] = { "click " .. k }
            parts[#parts + 1] = k
        end
    end
    local def = p.def or {}
    -- (An item carried, taken in hand and used on each part; in the maker's own puzzle drawn by its own code, only
    -- once that code has been seen asking for the item in hand.)
    local own_code = p.kind == "custom" and def.parts == nil and def.spots == nil
    if not own_code or V.reads_hand(p) then
        for _, t in ipairs(targets) do
            local it = tostring(t.key):match("^item:(.+)$")
            if it then
                for _, k in ipairs(parts) do out[#out + 1] = { "click item:" .. it, "click " .. k } end
            end
        end
    end
    -- (Pieces a player picks up, dragged onto each other part, up to so many; in the maker's own puzzle drawn by its
    -- own code, only where that code reads the pointer: its spots and buttons take clicks alone.)
    local sources = {}
    for _, k in ipairs(own_code and not V.reads_pointer(def) and {} or parts) do
        if k:find("piece") or k:find("card") or k:find("token") or k:find("block") or k:find("tile") or k:find("disc") or
            k:find("chip") or k:find("shape") or k:find("item") or k:find("word") or k:find("weight") then
            sources[#sources + 1] = k
        end
    end
    local drags = 0
    for _, a in ipairs(sources) do
        for _, b in ipairs(parts) do
            if a ~= b and drags < 240 then
                out[#out + 1] = { "drag " .. a .. " " .. b }
                drags = drags + 1
            end
        end
    end
    -- (A base puzzle's dragged pieces each dragged onto each place that takes no click of its own, at its middle.)
    if p.kind == "make" and R.kit and R.kit.take_parts and R.kit.places and R.kit.place then
        local listed = {}
        for _, k in ipairs(parts) do listed[k] = true end
        local layout = R.kit.layout and R.kit.layout(p) or {}
        for _, l in ipairs(R.kit.take_parts(p, "drag")) do
            if listed["puzzle:" .. l.id] then
                for _, pl in ipairs(R.kit.places(p)) do
                    local info = R.kit.place(p, pl)
                    if info and not listed["puzzle:" .. pl] and R.kit.where(p, l.id) ~= pl and drags < 480 then
                        local x, y = info.x, info.y
                        local lay = layout[pl]
                        if type(lay) == "table" then x, y = lay.x or x, lay.y or y end
                        out[#out + 1] = { string.format("drag puzzle:%s %d %d", l.id, math.floor(R.area.x + x + info.w / 2),
                            math.floor(R.area.y + y + info.h / 2)) }
                        drags = drags + 1
                    end
                end
            end
        end
    end
    local wants_keys = def.input == "keys" or def.keys_move or def.controls or def.arrows or def.keyboard
    if wants_keys or #parts == 0 then
        for _, code in ipairs(KEY_CODES) do
            out[#out + 1] = { "key " .. code }
            -- (Held a moment, for what moves while a key is down.)
            out[#out + 1] = { "keydown " .. code, "wait 300", "keyup " .. code }
        end
    end
    for _, s in ipairs(typed_answers(def)) do out[#out + 1] = { "type " .. s, "key 13" } end
    out[#out + 1] = { "wait 500" }
    return out
end
V.puzzle_moves = puzzle_moves

-- An answer the puzzle or its kind knows: a list of commands, or nil.
-- (A preset whose options hold a `solution` of their own, such as a board's, has no commands there.)
local function commands_given(p)
    local def = p.def or {}
    if type(def.solution) ~= "table" then return nil end
    local preset = R.kit and R.kit.presets and R.kit.presets[p.kind]
    for _, o in ipairs(preset and type(preset.schema) == "table" and preset.schema or {}) do
        if type(o) == "table" and o.id == "solution" then return nil end
    end
    return def.solution
end

local function puzzle_answer(p)
    local def = p.def or {}
    local given = commands_given(p)
    if given then return given end
    local judged = V.judged(p)
    if type(def.solve) == "function" then
        local own = R.run(def.solve, p)
        if type(own) == "table" then return own end
    end
    local preset = R.kit and R.kit.presets and R.kit.presets[p.kind]
    if preset and preset.solve then
        local own = R.run(preset.solve, p)
        if type(own) == "table" then return own end
    end
    local kind = V.solvers[p.kind]
    if kind and kind.solve then
        local own, why = R.run(kind.solve, p)
        if type(own) == "table" then return own end
        if type(why) == "string" then return nil, why end
    end
    for _, fx in ipairs(p.make and type(p.make.effects) == "table" and p.make.effects or {}) do
        local f = type(fx) == "table" and V.effect_solvers[fx.kind]
        if f then
            local ok, own = pcall(f, p, fx)
            if ok and type(own) == "table" then return own end
        end
    end
    for _, st, sv in V.structures_solved(p) do
        if sv.solve then
            local own = R.run(sv.solve, p, st)
            if type(own) == "table" then return own end
        end
    end
    -- (The kit's own answers by structure kind and by take kind: R.kit.solve_by_structure, R.kit.solve_by_take.)
    local kit = R.kit
    for _, st in ipairs(kit and p.make and type(p.make.structures) == "table" and p.make.structures or {}) do
        local f = type(st) == "table" and kit.solve_by_structure and kit.solve_by_structure[st.kind]
        if f then
            local own = R.run(f, p, st)
            if type(own) == "table" then return own end
        end
    end
    for name, f in pairs(kit and p.kit and kit.solve_by_take or {}) do
        if kit.take_parts and #kit.take_parts(p, name) > 0 then
            local own = R.run(f, p)
            if type(own) == "table" then return own end
        end
    end
    -- (A base puzzle its maker's own code judges: each want moved toward by its parts' takes and structures.)
    if judged and #judged.wants > 0 then
        local own = J.answer(p, judged)
        if type(own) == "table" then return own end
    end
    return nil
end

-- ── the answers the stock kinds give (code, order, match, sequence) ─────────
local function symbol_list(s)
    s = s or "0123456789"
    if type(s) == "table" then return s end
    local out = {}
    for ch in tostring(s):gmatch(".") do out[#out + 1] = ch end
    return out
end
local function answer_symbols(def, p)
    local a = def.answer
    if type(a) == "function" then return nil end
    if type(a) == "table" then return a end
    if a == nil then return nil end
    return symbol_list(tostring(a))
end
local function piece_name(piece) return type(piece) == "table" and (piece.id or piece.label) or tostring(piece) end
local function piece_label(piece) return type(piece) == "table" and (piece.label or piece.id) or tostring(piece) end
local function index_of(list, want)
    for i, v in ipairs(list) do
        if v == want or piece_name(v) == want or piece_label(v) == want then return i end
    end
    return nil
end

-- (An answer given as a function of the text and its list: every text the dials or keys can make is asked of it,
-- the game's state put back after each, up to so many texts.)
local MOST_TEXTS = 200000
local function answer_by_asking(def, st)
    local syms
    if st.dials then
        syms = symbol_list(def.symbols)
    else
        syms = {}
        for _, key in ipairs(type(def.keys) == "table" and def.keys or symbol_list(def.symbols)) do
            syms[#syms + 1] = tostring(type(key) == "table" and (key.symbol or key[1] or key.label) or key)
        end
    end
    local n = st.dials and #st.dials or tonumber(def.length)
    if not n or n < 1 or #syms == 0 or (#syms) ^ n > MOST_TEXTS then return nil end
    local kept = R.copy(plain_S())
    local wrong = def.wrong_text
    local found
    local list = {}
    local function try(i)
        if found then return end
        if i > n then
            local ok, yes = pcall(def.answer, table.concat(list), list)
            if ok and yes then
                found = {}
                for k, v in ipairs(list) do found[k] = v end
            end
            return
        end
        for _, sym in ipairs(syms) do
            list[i] = sym
            try(i + 1)
            if found then return end
        end
        list[i] = nil
    end
    try(1)
    S = R.copy(kept)
    if V.asked then stand_ins() end
    def.wrong_text = wrong
    if not found then return nil, "every text its " .. (st.dials and "dials" or "keys") .. " can make was tried (" .. math.floor((#syms) ^ n) .. "): none is the answer here" end
    return found
end

V.solvers.code = { solve = function(p)
    local def, st = p.def, p.state
    local answer = answer_symbols(def, p)
    if not answer and type(def.answer) == "function" then
        local why
        answer, why = answer_by_asking(def, st)
        if not answer then return nil, why end
    end
    if not answer then return nil end
    local out = {}
    if st.dials then
        if (def.turn or "arrows") ~= "arrows" then return nil end
        local syms = symbol_list(def.symbols)
        local n = #syms
        for i, cur in ipairs(st.dials) do
            local want = index_of(syms, answer[i])
            if not want then return nil end
            if not (st.fixed and st.fixed[i]) and want ~= cur then
                local up = (want - cur) % n
                local word, times = "up", up
                if def.wrap == false then
                    word, times = (want > cur) and "up" or "down", math.abs(want - cur)
                elseif up > n / 2 then
                    word, times = "down", n - up
                end
                if def.reverse then word = (word == "up") and "down" or "up" end
                for _ = 1, times do out[#out + 1] = "click puzzle:" .. word .. ":" .. i end
            end
        end
        if def.check ~= "auto" then out[#out + 1] = "click puzzle:try" end
        return out
    end
    if st.typed then
        local keys = def.keys or symbol_list(def.symbols)
        if type(keys) ~= "table" then return nil end
        out[#out + 1] = "click puzzle:clear"
        for i = 1, #answer do
            local k
            for j, key in ipairs(keys) do
                local sym = type(key) == "table" and (key.symbol or key[1] or key.label) or key
                if tostring(sym) == tostring(answer[i]) then k = j end
            end
            if not k then return nil end
            out[#out + 1] = "click puzzle:key:" .. k
        end
        if def.enter ~= false then out[#out + 1] = "click puzzle:enter" end
        return out
    end
    return nil
end }

V.solvers.order = { solve = function(p)
    local def, st = p.def, p.state
    if type(def.answer) ~= "table" or type(st.order) ~= "table" then return nil end
    local pieces = def.pieces or {}
    local o = {}
    for i, v in ipairs(st.order) do o[i] = v end
    local out = {}
    for slot, want in ipairs(def.answer) do
        local at
        for j = slot, #o do
            local piece = pieces[o[j]]
            if piece_name(piece) == want or piece_label(piece) == want then
                at = j
                break
            end
        end
        if not at then return nil end
        if at ~= slot then
            if def.move == "slide" then
                out[#out + 1] = "click puzzle:piece:" .. at
                out[#out + 1] = "click puzzle:piece:" .. slot
                table.insert(o, slot, table.remove(o, at))
            else
                out[#out + 1] = "click puzzle:piece:" .. slot
                out[#out + 1] = "click puzzle:piece:" .. at
                o[slot], o[at] = o[at], o[slot]
            end
        end
    end
    if def.check == "try" then out[#out + 1] = "click puzzle:try" end
    return out
end }

V.solvers.match = { solve = function(p)
    local def = p.def
    if type(def.pairs) ~= "table" then return nil end
    local out = {}
    for i, item in ipairs(def.left or {}) do
        local want = def.pairs[piece_name(item)] or def.pairs[piece_label(item)]
        if want ~= nil then
            local wants = type(want) == "table" and want or { want }
            for _, w in ipairs(wants) do
                local j = index_of(def.right or {}, w)
                if not j then return nil end
                out[#out + 1] = "click puzzle:left:" .. i
                out[#out + 1] = "click puzzle:right:" .. j
            end
        end
    end
    return out
end }

V.solvers.sequence = { solve = function(p)
    local def = p.def
    if type(def.steps) ~= "table" or def.kit_extension then return nil end
    local steps = def.steps
    local n = math.min(#steps, def.length or #steps)
    local out = {}
    if def.show ~= false then out[#out + 1] = "wait " .. ((def.show_ms or 700) * (n + 1) + 400) end
    for i = 1, n do out[#out + 1] = "click puzzle:button:" .. piece_name(steps[i]) end
    return out
end }

-- (A kit puzzle's effects that know their own answer: R.solver.effect_solvers[effect kind](p, spec) -> commands.)
V.effect_solvers = {}

-- The combination table's answer: from the kinds there are at the start, each recipe whose kinds are all had made in
-- turn, as few as reach the kinds wanted (planned back from them); each made by clicking its kinds on the shelf
-- (and Mix, where there is one).
V.effect_solvers.combine = function(p, spec)
    local want = {}
    local function wants(goals)
        for _, g in ipairs(type(goals) == "table" and (goals.kind and { goals } or goals) or {}) do
            if type(g) == "table" and g.kind == "found" then
                for _, k in ipairs(type(g.kinds) == "table" and g.kinds or { g.kinds }) do want[#want + 1] = tostring(k) end
            end
        end
    end
    wants(p.make and p.make.goals)
    if #want == 0 then return nil end
    local recipes = type(spec.table) == "table" and spec.table or {}
    local have = {}
    for _, k in ipairs(type(spec.start) == "table" and spec.start or {}) do have[tostring(k)] = true end
    for _, k in ipairs(R.kit.found and R.kit.found(p) or {}) do have[tostring(k)] = true end
    -- (Backward: the recipes each wanted kind needs, those it needs in turn, in an order that makes them.)
    local order, planned = {}, {}
    local function need(kind, depth)
        if have[kind] or planned[kind] or depth > 30 then return have[kind] or planned[kind] or false end
        for _, r in ipairs(recipes) do
            if tostring(r.gives) == kind and type(r.of) == "table" then
                local ok = true
                for _, k in ipairs(r.of) do ok = ok and need(tostring(k), depth + 1) end
                if ok then
                    planned[kind] = true
                    order[#order + 1] = r
                    return true
                end
            end
        end
        return false
    end
    for _, k in ipairs(want) do if not need(k, 0) then return nil end end
    local out = {}
    for _, r in ipairs(order) do
        for _, k in ipairs(r.of) do out[#out + 1] = "click puzzle:found:" .. tostring(k) end
        if spec.from then out[#out + 1] = "click puzzle:" .. tostring(spec.from) end
    end
    return out
end

-- ── the arcade stage's puzzles, played (structure kind arcade) ───────────────
-- The stage's own goals read for what to do: herded (each part not yet in driven there: the player's actor itself
-- walked in, or another got behind and pushed toward it), cleared (the player's actor lined up with what must go and
-- its key that is no direction pressed), score and survive (actors whose touch scores gone after, the rest kept
-- off). The player's actor moves as its control lets it (its keys, a step or a push a press; or the pointer, a little
-- at a time), never to where an actor whose touch costs a life would meet it soon. The play is the game's own
-- (R.solver.play_out), so an answer is given only where the stage was played to its goals so.
local ARC = {}
function ARC.stage(p) local a = p.kit and p.kit.arcade return a and a.list[1] end
local function arc_mid(b) return b.x + b.w / 2, b.y + b.h / 2 end
local function arc_box(p, st, id)
    local a = st.by[id]
    if a then return { x = a.x, y = a.y, w = a.w, h = a.h } end
    local part = R.kit.part and R.kit.part(p, id)
    if part and not part.hidden and not part.ui then return { x = part.x, y = part.y, w = part.w or 0, h = part.h or 0 } end
    return nil
end
local function arc_matches(p, sel, id)
    if sel == nil then return false end
    if R.kit.matches then return R.kit.matches(p, sel, id) end
    for _, x in ipairs(R.kit.select(p, sel) or {}) do if x == id then return true end end
    return false
end
local function arc_goals(p)
    local g = p.make and p.make.goals
    if type(g) ~= "table" then return {} end
    if g.kind then return { g } end
    return g
end
local function arc_into(p, st, goal)
    local into = goal.into
    if type(into) == "table" then
        return { x = into[1] or into.x or 0, y = into[2] or into.y or 0, w = into[3] or into.w or 0, h = into[4] or into.h or 0 }
    end
    return into and arc_box(p, st, into)
end
local function arc_inside(b, box)
    local cx, cy = arc_mid(b)
    return cx >= box.x and cx <= box.x + box.w and cy >= box.y and cy <= box.y + box.h
end

-- The player's actor (the first marked player, else the first steered by keys or the pointer), what its touch
-- costs a life with, and what it scores with.
function ARC.read(p, st)
    local me
    local steered = {}
    for _, a in ipairs(st.actors) do
        if not a.spawned and (a.control == "key" or a.control == "pointer") then
            steered[#steered + 1] = a
            if a.def.player or not me then me = a end
        end
    end
    if not me then return nil end
    local bad, good = {}, {}
    for _, h in ipairs(type(st.spec.hits) == "table" and st.spec.hits or {}) do
        local other
        if arc_matches(p, h.a, me.id) then other = h.b elseif arc_matches(p, h.b, me.id) then other = h.a end
        if other then
            if (tonumber(h.lives) or 0) < 0 or h.outcome == "lose" then bad[#bad + 1] = other
            elseif (tonumber(h.score) or 0) > 0 then good[#good + 1] = other end
        end
    end
    return me, bad, good, steered
end

-- The ways the player's actor can move now: { dx, dy, lines } (the pointer: toward a point, a little at a time).
local DIR_OF = { left = { -1, 0 }, right = { 1, 0 }, up = { 0, -1 }, down = { 0, 1 } }
local function arc_ways(p, me, toward)
    local out, fire = {}, {}
    local d = me.def
    if me.control == "pointer" then
        local cx, cy = arc_mid(me)
        local tx, ty = toward and toward[1] or cx, toward and toward[2] or cy
        local dx, dy = tx - cx, ty - cy
        local len = math.sqrt(dx * dx + dy * dy)
        if len > 60 then dx, dy = dx / len * 60, dy / len * 60 end
        if len > 1 then
            out[#out + 1] = { dx, dy, { string.format("move %d %d", math.floor(R.area.x + cx + dx), math.floor(R.area.y + cy + dy)) } }
        end
        return out, fire
    end
    local keys = type(d.keys) == "table" and d.keys or { left = "left", right = "right", up = "up", down = "down" }
    local axis = d.axis or "xy"
    for k, does in pairs(keys) do
        local code = R.key_code(k)
        if code then
            local v = DIR_OF[does]
            if v then
                if axis == "xy" or (axis == "x" and v[2] == 0) or (axis == "y" and v[1] == 0) then
                    local far = d.key_mode == "push" and (tonumber(d.speed) or 100) * (tonumber(d.key_ms) or 200) / 1000 or (tonumber(d.step) or 20)
                    out[#out + 1] = { v[1] * far, v[2] * far, { "key " .. code } }
                end
            else
                fire[#fire + 1] = "key " .. code
            end
        end
    end
    table.sort(out, function(a, b) return a[3][1] < b[3][1] end)
    table.sort(fire)
    return out, fire
end

-- Whether a box meets one of the actors `bad` names over the next half second, each at its speed (seen between
-- calls where it is moved by something else).
local function arc_danger(p, st, box, bad, seen)
    for _, a in ipairs(st.actors) do
        local hit = false
        for _, sel in ipairs(bad) do if arc_matches(p, sel, a.id) then hit = true break end end
        if hit then
            local vx, vy = a.vx or 0, a.vy or 0
            local was = seen and seen[a.id]
            if was and p.clock and was.clock and p.clock > was.clock and vx == 0 and vy == 0 then
                local dt = (p.clock - was.clock) / 1000
                vx, vy = (a.x - was.x) / dt, (a.y - was.y) / dt
            end
            for t = 0, 0.5, 0.05 do
                local ax, ay = a.x + vx * t, a.y + vy * t
                if box.x < ax + a.w + 8 and ax - 8 < box.x + box.w and box.y < ay + a.h + 8 and ay - 8 < box.y + box.h then return true end
            end
        end
    end
    return false
end

-- Where the player's actor should go next for the first goal not yet held: a point, and the key that fires there.
local function arc_aim(p, st, me, good)
    for _, g in ipairs(arc_goals(p)) do
        local ok = R.kit.goal_holds and R.kit.goal_holds(p, { g })
        if not ok and g.kind == "herded" then
            local box = arc_into(p, st, g)
            if box then
                local bx, by = arc_mid(box)
                local best, bd
                for _, id in ipairs(R.kit.select(p, g.parts) or {}) do
                    local b = arc_box(p, st, id)
                    if b and not arc_inside(b, box) then
                        local cx, cy = arc_mid(b)
                        local dd = (cx - bx) ^ 2 + (cy - by) ^ 2
                        local a = st.by[id]
                        if a and not a.spawned and (a.control == "key" or a.control == "pointer") then dd = -1 - dd end
                        if not bd or dd < bd then best, bd = id, dd end
                    end
                end
                local own = best and st.by[best]
                if own and not own.spawned and (own.control == "key" or own.control == "pointer") then return { bx, by }, false, own end
                if best then
                    local a = st.by[best]
                    local b = arc_box(p, st, best)
                    local sx, sy = arc_mid(b)
                    local ux, uy = bx - sx, by - sy
                    local len = math.max(1, math.sqrt(ux * ux + uy * uy))
                    ux, uy = ux / len, uy / len
                    local mx, my = arc_mid(me)
                    local reach = (a and tonumber(a.def.radius)) or 150
                    local gap = (b.w + me.w) / 2 + 20
                    local hx, hy = sx - ux * gap, sy - uy * gap
                    local ahead = (mx - sx) * ux + (my - sy) * uy
                    local dist = math.sqrt((mx - sx) ^ 2 + (my - sy) ^ 2)
                    if ahead > -gap / 2 and dist < reach + gap then
                        -- (On the wrong side: round it, out of its reach.)
                        local px, py = -uy, ux
                        if (mx - sx) * px + (my - sy) * py < 0 then px, py = -px, -py end
                        return { sx + px * (reach + gap) - ux * gap, sy + py * (reach + gap) - uy * gap }
                    end
                    if math.sqrt((mx - hx) ^ 2 + (my - hy) ^ 2) > 30 then return { hx, hy } end
                    return { sx + ux * 40, sy + uy * 40 }
                end
            end
        elseif not ok and g.kind == "cleared" then
            for _, id in ipairs(R.kit.select(p, g.parts) or {}) do
                local b = arc_box(p, st, id)
                if b then
                    local cx, cy = arc_mid(b)
                    return { cx, cy }, true
                end
            end
        end
    end
    local mx, my = arc_mid(me)
    local best, bd
    for _, a in ipairs(st.actors) do
        for _, sel in ipairs(good) do
            if arc_matches(p, sel, a.id) then
                local cx, cy = arc_mid(a)
                local dd = (cx - mx) ^ 2 + (cy - my) ^ 2
                if not bd or dd < bd then best, bd = { cx, cy }, dd end
            end
        end
    end
    return best
end

V.structure_solvers.arcade = {
    solve = function(p, spec)
        local st = ARC.stage(p)
        if not st then return nil end
        local seen = {}
        local function decide(pp)
            local s2 = ARC.stage(pp)
            if not s2 then return nil end
            local me, bad, good = ARC.read(pp, s2)
            if not me then return nil end
            local aim, firing, who = arc_aim(pp, s2, me, good)
            if who then me = who end
            local ways, fire = arc_ways(pp, me, aim)
            local mx, my = arc_mid(me)
            local function cost(dx, dy)
                if not aim then return 0 end
                local ax, ay = aim[1], aim[2]
                if firing then
                    -- (Lined up with what must go: across from it, the way the actor moves.)
                    if (me.def.axis or "xy") == "y" then return math.abs(my + dy - ay) end
                    return math.abs(mx + dx - ax)
                end
                return math.sqrt((mx + dx - ax) ^ 2 + (my + dy - ay) ^ 2)
            end
            local here = { x = me.x, y = me.y, w = me.w, h = me.h }
            local pick, pick_cost = nil, nil
            if not arc_danger(pp, s2, here, bad, seen) then pick, pick_cost = { lines = {} }, cost(0, 0) end
            for _, w in ipairs(ways) do
                local box = { x = me.x + w[1], y = me.y + w[2], w = me.w, h = me.h }
                if not arc_danger(pp, s2, box, bad, seen) then
                    local c = cost(w[1], w[2])
                    if not pick_cost or c < pick_cost - 1 then pick, pick_cost = { lines = w[3] }, c end
                end
            end
            for _, a in ipairs(s2.actors) do seen[a.id] = { x = a.x, y = a.y, clock = pp.clock } end
            local out = {}
            if pick then for _, l in ipairs(pick.lines) do out[#out + 1] = l end end
            if firing and #out == 0 and #fire > 0 then
                out[#out + 1] = fire[1]
                out[#out + 1] = "wait 300"
                return out
            end
            out[#out + 1] = "wait " .. ((#out > 0 and me.control == "key" and me.def.key_mode ~= "push") and 50 or 100)
            return out
        end
        return V.play_out(p, decide, 1200)
    end,
    moves = function(p, spec, targets)
        local st = ARC.stage(p)
        if not st then return nil end
        local me, _, _, steered = ARC.read(p, st)
        if not me then return nil end
        local out = {}
        for _, a in ipairs(steered) do
            if a.control == "pointer" then
                local cx, cy = arc_mid(a)
                for _, d in ipairs({ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } }) do
                    out[#out + 1] = { string.format("move %d %d", math.floor(R.area.x + cx + d[1] * 60), math.floor(R.area.y + cy + d[2] * 60)), "wait 200" }
                end
            else
                local ways, fire = arc_ways(p, a)
                for _, w in ipairs(ways) do out[#out + 1] = w[3] end
                for _, f in ipairs(fire) do out[#out + 1] = { f } end
            end
        end
        out[#out + 1] = { "wait 200" }
        return out
    end,
    state = function(p, spec)
        local st = ARC.stage(p)
        if not st then return nil end
        local out = { st.score or 0, st.lives or 0, st.round or 0 }
        for _, a in ipairs(st.actors) do out[#out + 1] = a.id .. "@" .. math.floor(a.x / 10) .. "," .. math.floor(a.y / 10) end
        table.sort(out, function(a, b) return tostring(a) < tostring(b) end)
        return table.concat(out, ";")
    end,
    near = function(p, spec)
        local st = ARC.stage(p)
        if not st then return nil end
        local share, n = 0, 0
        for _, g in ipairs(arc_goals(p)) do
            if g.kind == "herded" then
                local box = arc_into(p, st, g)
                if box then
                    local bx, by = arc_mid(box)
                    for _, id in ipairs(R.kit.select(p, g.parts) or {}) do
                        local b = arc_box(p, st, id)
                        if b then
                            local cx, cy = arc_mid(b)
                            n = n + 1
                            share = share + (arc_inside(b, box) and 1 or 0.9 / (1 + math.sqrt((cx - bx) ^ 2 + (cy - by) ^ 2) / 100))
                        end
                    end
                end
            end
        end
        if n == 0 then return nil end
        return share / n
    end,
}

-- ── a physics world's puzzles, searched (structure kind physics) ────────────
-- Moves: each body that can be dragged carried by the pointer to above each other body (and over the middle of
-- each box a `still` goal asks for) and let go, then time for it to fall and rest; and a wait. Its states are told
-- apart by where each body lies, to so many points, and how long it has rested.
local function phys_world(p, spec)
    local worlds = p.kit and p.kit.physics
    if type(worlds) ~= "table" then return nil end
    if type(worlds[spec]) == "table" then return worlds[spec] end
    for _, w in pairs(worlds) do
        if type(w) == "table" and w.order then return w end
    end
    return nil
end
V.structure_solvers.physics = {
    moves = function(p, spec, targets)
        local w = phys_world(p, spec)
        if not w then return nil end
        local spots = {}
        for _, e in ipairs(w.order or {}) do
            if not (e.def and e.def.wall) then spots[#spots + 1] = { e.id, e.x, e.y - (e.h or 0) / 2 - 60 } end
        end
        local goals = p.make and p.make.goals
        if type(goals) == "table" and goals.kind then goals = { goals } end
        for _, g in ipairs(type(goals) == "table" and goals or {}) do
            if type(g) == "table" and g.kind == "still" and type(g.inside) == "table" then
                local x, y, bw, bh = tonumber(g.inside[1]) or 0, tonumber(g.inside[2]) or 0, tonumber(g.inside[3]) or 0, tonumber(g.inside[4]) or 0
                spots[#spots + 1] = { "", x + bw / 2, y + bh / 2 }
            end
        end
        local out = {}
        for _, e in ipairs(w.order or {}) do
            if e.def and e.def.drag then
                for _, s in ipairs(spots) do
                    if s[1] ~= e.id then
                        out[#out + 1] = { "down puzzle:" .. e.id,
                            string.format("move %d %d", math.floor(R.area.x + (e.x + s[2]) / 2), math.floor(R.area.y + math.min(e.y, s[3]) - 40)),
                            "wait 300", string.format("move %d %d", math.floor(R.area.x + s[2]), math.floor(R.area.y + s[3])), "wait 800", "up", "wait 1500" }
                    end
                end
            end
        end
        out[#out + 1] = { "wait 500" }
        if p.def and p.def.check == "try" then out[#out + 1] = { "click puzzle:try" } end
        return out
    end,
    state = function(p, spec)
        local w = phys_world(p, spec)
        if not w then return nil end
        local out = {}
        for _, e in ipairs(w.order or {}) do
            if not (e.def and e.def.wall) then
                -- (How long it has rested counts too, in half seconds up to ten: a goal may wait on it.)
                local since = w.still_since and w.still_since[e.id]
                local rest = since and p.clock and math.min(10, math.floor((p.clock - since) / 500)) or -1
                out[#out + 1] = e.id .. "@" .. math.floor((e.x or 0) / 20) .. "," .. math.floor((e.y or 0) / 20) .. "/" .. rest
            end
        end
        return table.concat(out, ";")
    end,
}

-- ── a recording's puzzles, played (structure kind media) ────────────────────
-- The time its goals ask the recording to stand at (a `values` goal on the screen part's own value, within its
-- tolerance) reached as a player would: a click on the bar where that time lies (else played, or wound, on to it,
-- and stepped back past it), then paused where a goal asks for a pause, and Try where there is one. With no time
-- asked for, it is played, so that what is judged as it plays (a cue) comes. Played by R.solver.play_out.
local function media_goal(p, id)
    local goals = p.make and p.make.goals
    if type(goals) == "table" and goals.kind then goals = { goals } end
    local at, tol, pause
    for _, g in ipairs(type(goals) == "table" and goals or {}) do
        if type(g) == "table" and g.kind == "values" and type(g.parts) == "table" and g.parts[id] ~= nil then
            local want = g.parts[id]
            if (g.name == nil or g.name == "value") and tonumber(want) then at, tol = tonumber(want), tonumber(g.tolerance) or 0 end
            if g.name == "mode" and want == "pause" then pause = true end
        end
    end
    return at, tol, pause
end
V.structure_solvers.media = {
    solve = function(p, spec)
        local media = R.kit and R.kit.media
        if not media then return nil end
        local id = spec.id or "media"
        local tried, tries = 0, 0
        local function has(does) return R.kit.solve_target(id .. ":" .. does) end
        local function decide(pp)
            tried = tried + 1
            local at, tol, pause = media_goal(pp, id)
            local now = media.time(pp, id) or 0
            local mode = R.kit.get(pp, id, "mode")
            if not at then
                if mode ~= "play" and has("play") then return { "click puzzle:" .. id .. ":play", "wait 200" } end
                return { "wait 200" }
            end
            local near = math.max(tol * 0.4, 1)
            if math.abs(now - at) <= near then
                if pause and mode ~= "pause" then
                    if has("pause") then return { "click puzzle:" .. id .. ":pause", "wait 100" } end
                    if has("toggle") then return { "click puzzle:" .. id .. ":toggle", "wait 100" } end
                    return { "click puzzle:" .. id, "wait 100" }
                end
                if R.kit.solve_target("try") then
                    tries = tries + 1
                    if tries > 2 then return nil end
                    return { "click puzzle:try", "wait 300" }
                end
                return { "wait 200" }
            end
            local len = media.length and media.length(pp, id) or 0
            local bx, by, bw, bh = R.kit.solve_box(id .. ":bar")
            if bx and len > 0 and tried < 40 then
                return { string.format("click %d %d", math.floor(bx + bw * math.max(0, math.min(1, at / len)) + 0.5), math.floor(by + bh / 2)), "wait 100" }
            end
            if now < at then
                if mode ~= "play" and mode ~= "wind" then
                    if has("play") then return { "click puzzle:" .. id .. ":play", "wait 50" } end
                    if has("forward") then return { "click puzzle:" .. id .. ":forward", "wait 50" } end
                end
                return { "wait 50" }
            end
            if has("back") then return { "click puzzle:" .. id .. ":back", "wait 50" } end
            if has("stop") then return { "click puzzle:" .. id .. ":stop", "wait 50" } end
            if has("start") then return { "click puzzle:" .. id .. ":start", "wait 50" } end
            return nil
        end
        return V.play_out(p, decide, 600)
    end,
}

local function puzzle_id(p) return tostring(p.def and (p.def.id or p.def.title) or p.kind) end

-- An answer found by playing, for a puzzle whose answer depends on how it goes (R.solver.play_out(p, decide, most)):
-- from the puzzle as it is now, decide(p) gives the next commands (none: it stops), each played on the game as it
-- goes, up to `most` rounds (400), deciding without drawing on the game's chance (a click on a part not there just
-- now is passed over, and decided again next round); then the game is put back as it was. The commands played are given when they solved the puzzle (to be played again exactly so), else nil.
function V.play_out(p, decide, most)
    if R.puzzle ~= p or not X then return nil end
    local fast = not (p.kit and p.kit.physics) and not (p.def and p.def.physics)
    local here = X.here
    if not fast and not here then return nil end
    local kept = fast and V.puzzle_snap(p) or nil
    local was, quiet = X.solved_now, X.no_yield
    X.solved_now, X.no_yield = nil, true
    local lines, missed = {}, 0
    for _ = 1, most or 400 do
        if R.puzzle ~= p or X.spent_all then break end
        -- (Deciding takes no chance of the game's: whatever the decision draws is given back, so that the commands
        -- played again meet the same dice and draws.)
        local krng = R.kit and R.kit.random_state and R.kit.random_state()
        local hrng = host.random_state and host.random_state()
        local list = R.run(decide, p)
        if R.kit and R.kit.random_state then R.kit.random_state(krng or false) end
        if hrng and host.random_state then host.random_state(hrng) end
        if type(list) ~= "table" or #list == 0 then break end
        local stop = false
        for _, l in ipairs(list) do
            lines[#lines + 1] = l
            local done, why = V.command(l)
            if not done and tostring(why):find("^nothing") and R.puzzle == p then
                -- (A part not there to click just now: the frame it took is kept as a wait, and the next round
                -- decides again; so many in a row end the play.)
                lines[#lines] = "wait " .. X.opts.frame
                missed = missed + 1
                if missed > 30 then stop = true end
                break
            end
            if not done or R.puzzle ~= p then
                stop = true
                break
            end
            missed = 0
        end
        if stop then break end
    end
    local solved = R.puzzle ~= p and (X.solved_now ~= nil or (p.def.id ~= nil and S.flags["solved." .. tostring(p.def.id)] == true))
    X.solved_now = was
    if kept then
        V.puzzle_back(kept, p)
    else
        -- (Played again to where it began, still with no pause: this runs inside the answer's call.)
        restore(here.base)
        play(here.lines)
    end
    X.no_yield = quiet
    -- (Played so, the commands are given again exactly so: nothing waited for between them.)
    if solved then lines.exact = true end
    return solved and lines or nil
end

local function note_puzzle(id, fields)
    local e = X.puzzles[id]
    if not e then
        e = { id = id, opened = 0 }
        X.puzzles[id] = e
        X.puzzle_list[#X.puzzle_list + 1] = e
    end
    for k, v in pairs(fields or {}) do e[k] = v end
    return e
end

-- (A puzzle played over the game's own scenes (a scene puzzle) is met as its scenes are entered, and solved as its
-- flag solved.ID is set; the search over the game's states plays it.)
function V.note_scene_puzzles()
    if not (R.kit and R.kit.scene_puzzles_of and S.scene) then return end
    for _, h in ipairs(R.kit.scene_puzzles_of(S.scene)) do
        local id = type(h) == "table" and h.id or nil
        if id then
            local e = note_puzzle(tostring(id), { kind = "scene puzzle", scene = S.scene })
            if S.flags["solved." .. tostring(id)] == true and not e.solved then e.solved, e.how = true, "played over its scenes" end
        end
    end
end

-- A tiny priority queue (smallest first).
local function heap_push(h, item, pri)
    h[#h + 1] = { pri, item }
    local i = #h
    while i > 1 do
        local up = math.floor(i / 2)
        if h[up][1] <= h[i][1] then break end
        h[up], h[i] = h[i], h[up]
        i = up
    end
end
local function heap_pop(h)
    local n = #h
    if n == 0 then return nil end
    local top = h[1][2]
    h[1] = h[n]
    h[n] = nil
    n = n - 1
    local i = 1
    while true do
        local l, r, m = i * 2, i * 2 + 1, i
        if l <= n and h[l][1] < h[m][1] then m = l end
        if r <= n and h[r][1] < h[m][1] then m = r end
        if m == i then break end
        h[i], h[m] = h[m], h[i]
        i = m
    end
    return top
end
V.heap_push, V.heap_pop = heap_push, heap_pop

local function concat(a, b)
    local out = {}
    for _, x in ipairs(a) do out[#out + 1] = x end
    for _, x in ipairs(b or {}) do out[#out + 1] = x end
    return out
end

-- ── an open puzzle's own values, kept and put back ─────────────────────────
-- A deep copy of every value of the puzzle's own (its definition and its expanded definition left as they are,
-- functions and the tables used as keys kept as they are), and the same put back into the puzzle, with the game's
-- snapshot beside it.
local function deep(v, memo)
    if type(v) ~= "table" then return v end
    if memo[v] then return memo[v] end
    local out = {}
    memo[v] = out
    for k, x in pairs(v) do out[k] = deep(x, memo) end
    return setmetatable(out, getmetatable(v))
end
-- (The definitions' own tables, kept as they are wherever the puzzle's values point into them.)
local function fixed(t, memo)
    if type(t) ~= "table" or memo[t] then return end
    memo[t] = t
    for _, x in pairs(t) do fixed(x, memo) end
end
local function memo_of(p)
    local memo = { [p] = p }
    fixed(p.def, memo)
    fixed(p.make, memo)
    return memo
end
function V.puzzle_snap(p)
    local fields = {}
    local memo = memo_of(p)
    for k, v in pairs(p) do
        if k ~= "def" and k ~= "make" and type(v) ~= "function" then fields[k] = deep(v, memo) end
    end
    return { snap = snap(), fields = fields }
end
function V.puzzle_back(ps, p)
    restore(ps.snap)
    for k, v in pairs(p) do
        if k ~= "def" and k ~= "make" and type(v) ~= "function" and ps.fields[k] == nil then p[k] = nil end
    end
    local memo = memo_of(p)
    for k, v in pairs(ps.fields) do p[k] = deep(v, memo) end
    R.puzzle = p
end

-- ── one interaction played out: every outcome where nothing goes on any more ──
-- (A puzzle open at the end of `prefix`, played from `base`: solved by the solution found before, the answer its
-- kind knows, or a search; on success the commands to its end are queued on `queue` and true is given.)
local function solve_puzzle_here(base, prefix, queue)
    local p = R.puzzle
    local id = puzzle_id(p)
    local opened = R.copy(plain_S())
    local entry = note_puzzle(id, { kind = p.kind, scene = S.scene })
    entry.opened = entry.opened + 1
    local function open_still() return R.puzzle ~= nil and puzzle_id(R.puzzle) == id end
    local function solved_now()
        return not open_still() and (X.solved_now ~= nil or (p.def.id ~= nil and S.flags["solved." .. tostring(p.def.id)] == true))
    end
    local function done(lines, how)
        entry.solved = true
        entry.how = entry.how or how
        local own = {}
        for i = #prefix + 1, #lines do own[#own + 1] = lines[i] end
        if not entry.steps or #own < #entry.steps then entry.steps = own end
        if not X.solutions[id] then
            -- (Kept without its waits and skips: what follows a caption is waited for again where it is used.)
            local acting = {}
            for _, l in ipairs(own) do
                local w = l:match("^(%S+)")
                if w ~= "wait" and w ~= "skip" then acting[#acting + 1] = l end
            end
            X.solutions[id] = acting
        end
        heap_push(queue, { lines = lines }, #lines)
        return true
    end
    -- (1) The solution found before, (2) the answer its kind gives.
    local tries = {}
    if X.solutions[id] then tries[#tries + 1] = { lines = X.solutions[id], how = "the solution found before" } end
    X.here = { base = base, lines = prefix }
    local answer, none = puzzle_answer(p)
    if answer then tries[#tries + 1] = { lines = answer, how = "the answer its kind gives" } end
    -- (Each command given once nothing goes on: a caption that comes, from a timer say, is played out first; an
    -- answer is asked again, up to twice, if the puzzle is still open once it is given.)
    local function give(lines, list, again)
        for round = 1, again and 3 or 1 do
            local exact = type(list) == "table" and list.exact
            for _, l in ipairs(list or {}) do
                for _ = 1, exact and 0 or 20 do
                    if not open_still() or not (busy() or R.puzzle.solving) then break end
                    settle(lines)
                end
                if not open_still() then return end
                lines[#lines + 1] = l
                if not V.command(l) then return end
            end
            for _ = 1, 20 do
                if not open_still() or not (busy() or R.puzzle.solving) then break end
                settle(lines)
            end
            if not open_still() or not again then return end
            X.here = { base = base, lines = lines }
            list = puzzle_answer(R.puzzle)
            if not list or #list == 0 then return end
        end
    end
    local answered = false
    for _, try in ipairs(tries) do
        restore(base)
        if play(prefix) and R.puzzle then
            local lines = concat(prefix, {})
            X.solved_now = nil
            give(lines, try.lines, try.how == "the answer its kind gives")
            if try.how == "the answer its kind gives" then answered = true end
            if solved_now() then
                settle(lines)
                return done(lines, try.how)
            end
        end
    end
    -- (Its kind tried every answer there is, here, and none holds: proven, with no search.)
    if none and #tries == (X.solutions[id] and 1 or 0) then
        entry.proven, entry.why = true, none
        return false
    end
    -- (A base kit puzzle with neither goals nor answers, no answer of its own and no function of the maker's: nothing
    -- in it is judged, so nothing solves it; it is looked at and left. A preset's puzzle may be solved by its own play instead, and a
    -- structure that judges a win the player plays for (R.kit.structure_judges[kind](p, spec): a table game with a side
    -- of the player's own) judges it itself.)
    local judged_by_structure = false
    for _, st in ipairs(p.make and type(p.make.structures) == "table" and p.make.structures or {}) do
        local judges = type(st) == "table" and R.kit.structure_judges and R.kit.structure_judges[st.kind]
        if judges and R.run(judges, p, st) == true then
            judged_by_structure = true
        end
    end
    -- (The maker's own functions in its definition, a part's act or a spot's, may solve it: then it is searched.)
    local function has_code(t, depth, seen)
        if type(t) == "function" then return true end
        if type(t) ~= "table" or depth > 5 or seen[t] then return false end
        seen[t] = true
        for _, v in pairs(t) do
            if has_code(v, depth + 1, seen) then return true end
        end
        return false
    end
    if p.kind == "make" and p.make and p.make.goals == nil and p.make.answers == nil and not judged_by_structure and
        not entry.solved and not has_code(p.def, 0, {}) then
        entry.nothing_to_solve = true
        return false
    end
    -- (3) A search: nearest its goal first, then fewest commands. A state of the search is the game's snapshot with
    -- a copy of the open puzzle's own values, put back into the same puzzle (its functions untouched); a solution
    -- found so is played again from the start of the interaction to be sure. Where that does not hold (a puzzle
    -- with state outside itself, such as physics), every state is reached by playing its commands again instead.
    -- (Searched before from this very state without a solution: not searched again.)
    local start_key = puzzle_key(p)
    X.puzzle_fails = X.puzzle_fails or {}
    local failed_before = X.puzzle_fails[start_key]
    if failed_before then
        if failed_before.closed then
            restore(base)
            local lines = concat(prefix, failed_before.closed)
            if play(lines) then
                settle(lines)
                heap_push(queue, { lines = lines }, #lines)
            end
        end
        return false
    end
    -- (Searched before from the same values of its own, where all that search read of the game is as it was here:
    -- what it found played again from here, with no search. With audit on, searched again all the same, and a
    -- difference noted.)
    local own_key = id .. "|" .. V.serialize(timeless(puzzle_view(p), {}))
    X.puzzle_memo = X.puzzle_memo or {}
    local memo
    for _, e in ipairs(X.puzzle_memo[own_key] or {}) do
        if reads_hold(e.reads, opened) then
            memo = e
            break
        end
    end
    if memo then
        X.reused = (X.reused or 0) + 1
        if not X.opts.audit then
            for _, suffix in ipairs(memo.outs) do
                local lines = concat(prefix, suffix)
                heap_push(queue, { lines = lines }, #lines)
            end
            return false
        end
    end
    local outer_rec = REC
    REC = {}
    local outs = {}
    local closed_suffix
    local h, count, states = {}, 0, 1
    local closed_alone = false
    local seen = { [puzzle_key(p)] = true }
    local budget = X.opts.puzzle_states
    -- (An answer given that did not solve it: a short search only, for what the answer missed.)
    if answered then budget = math.min(budget, 300) end
    X.puzzle_now = id
    restore(base)
    play(prefix)
    local live = R.puzzle
    -- (A preset that keeps some of its play outside the puzzle's own values says so with `solve_replay`.)
    local own_preset = live and R.kit and R.kit.presets and R.kit.presets[live.kind]
    local fast = live ~= nil and puzzle_id(live) == id and not (live.kit and live.kit.physics) and not live.def.physics and
        not (own_preset and own_preset.solve_replay)
    local judged = V.judged_now(live or p)
    local function here()
        if fast then return { ps = V.puzzle_snap(live) } end
        return {}
    end
    local function back(node)
        if fast then
            V.puzzle_back(node.ps, live)
            return true
        end
        restore(base)
        return play(node.lines)
    end
    local root = here()
    root.lines, root.depth, root.key = prefix, 0, puzzle_key(p)
    local parts_seen = false
    -- (What the game holds as the puzzle opens: a move that sets more, the puzzle still open, is a way on of its own
    -- once the puzzle is left, as in a casebook whose pages tell something; and a move that opens another puzzle, or
    -- closes this one with the game changed, is an outcome followed from the interaction. Values (vars) a puzzle
    -- keeps its own parts in, as they stand when it is left, are not news.)
    local start_atoms = {}
    for _, a in ipairs(atoms_of(plain_S())) do start_atoms[a] = true end
    local passed_on = {}
    local function pass_on(lines, k)
        if passed_on[k] then return end
        passed_on[k] = true
        heap_push(queue, { lines = lines }, #lines)
        local suffix = {}
        for i = #prefix + 1, #lines do suffix[#suffix + 1] = lines[i] end
        outs[#outs + 1] = suffix
        if k:sub(1, 7) == "puzzle:" then entry.opens_others = true end
    end
    local function news()
        local new = {}
        for _, a in ipairs(atoms_of(plain_S())) do
            if not start_atoms[a] and a:sub(1, 4) ~= "var:" then new[#new + 1] = a end
        end
        table.sort(new)
        return #new > 0 and table.concat(new, " ") or nil
    end
    heap_push(h, root, 0)
    local from_commands = X.commands
    while count <= budget and not X.spent_all do
        if X.commands - from_commands > X.opts.puzzle_commands then
            count = budget + 1
            break
        end
        local node = heap_pop(h)
        if not node then break end
        local moves
        local hand_before
        if back(node) then
            tick(0)
            if open_still() then
                hand_before = V.reads_hand(R.puzzle)
                moves = puzzle_moves(R.puzzle, R.targets)
            end
        end
        for _, mv in ipairs(moves or {}) do
            if mv[1]:match("^click") or mv[1]:match("^drag") or mv[1]:match("^type") then parts_seen = true end
        end
        -- (Nothing to click, no goal and nothing that plays by itself, as it opens: a puzzle to look at.)
        if node == root and not parts_seen and not (p.make and (p.make.goals ~= nil or p.make.answers ~= nil)) and not p.tick and
            not (p.def and p.def.tick) then
            -- (Nothing plays in it by itself either: there is nothing to search; Leave is its way out.)
            moves = {}
        end
        for _, mv in ipairs(moves or {}) do
            count = count + 1
            if count > budget then break end
            -- (A wait that leaves the puzzle as it was, where it also takes clicks: waited longer, twice as long
            -- each time, so that what comes with time (a gust that passes, a light that turns) is reached.)
            local wait_ms = #mv == 1 and parts_seen and tonumber(mv[1]:match("^wait (%d+)$") or "")
            if wait_ms then
                while wait_ms < 16000 do
                    back(node)
                    if not (open_still() and play({ "wait " .. wait_ms })) then break end
                    if not open_still() or busy() or puzzle_key(R.puzzle) ~= node.key then break end
                    wait_ms = wait_ms * 2
                end
                mv = { "wait " .. wait_ms }
            end
            back(node)
            local lines = concat(node.lines, {})
            for _ = 1, 20 do
                if not open_still() or not busy() then break end
                settle(lines)
            end
            for _, l in ipairs(mv) do lines[#lines + 1] = l end
            X.solved_now = nil
            local wrongs = judged and R.puzzle and R.puzzle.state and (R.puzzle.state.mistakes or 0) or 0
            if open_still() and play(mv) then
                -- (One more frame: what the move brings about is judged in the frame after it.)
                if open_still() then tick(0) end
                if R.puzzle and (busy() or R.puzzle.solving) then settle(lines) end
                if solved_now() then
                    settle(lines)
                    -- (Played again from the start, to be sure.)
                    restore(base)
                    X.solved_now = nil
                    local sure = play(lines) and solved_now()
                    if sure then
                        entry.searched = count
                        X.puzzle_now = nil
                        local mine = REC
                        REC = outer_rec
                        if REC then for k in pairs(mine) do REC[k] = true end end
                        return done(lines, "a search (" .. count .. " moves tried)")
                    end
                    -- (It did not hold played again: the rest searched by playing again.)
                    fast = false
                elseif open_still() and judged and (R.puzzle.state.mistakes or 0) > wrongs then
                    -- (A judged puzzle's wrong try only judged it: no state of its own.)
                elseif open_still() then
                    local k = puzzle_key(R.puzzle)
                    local waiting = mv[1]:match("^wait") ~= nil
                    local waits = waiting and (node.waits or 0) + 1 or 0
                    -- (Waiting on, its values the same, only where nothing takes a click: a puzzle that plays by itself.)
                    if not seen[k] or (waiting and not parts_seen and waits <= 30 and k == node.key) then
                        seen[k] = true
                        states = states + 1
                        local child = here()
                        child.lines, child.depth, child.waits, child.key = lines, node.depth + 1, waits, k
                        heap_push(h, child, (1 - nearness(R.puzzle)) * 1000 + node.depth + 1)
                        local told = news()
                        if told and R.target_point("puzzle:leave") then
                            local out = concat(lines, { "click puzzle:leave" })
                            pass_on(out, "left:" .. told)
                        end
                    end
                elseif R.puzzle and not R.ending then
                    -- (Another puzzle opened from this one: searched in its turn.)
                    settle(lines)
                    if R.puzzle and not open_still() then pass_on(lines, "puzzle:" .. puzzle_key(R.puzzle)) end
                elseif not R.puzzle and not R.ending and not mv[1]:match("^wait") then
                    -- (Closed unsolved by a part of its own, the game changed: an outcome of its own.)
                    settle(lines)
                    local told = news()
                    if told and status() == "quiet" then pass_on(lines, "closed:" .. told .. "@" .. place_of(S)) end
                elseif R.ending and R.ending.kind == "lose" then
                    entry.can_lose = true
                elseif mv[1]:match("^wait") and not closed_alone then
                    -- (It closed by itself as time passed, unsolved: what follows is an outcome of its own.)
                    entry.closes_itself, closed_alone = true, true
                    closed_suffix = {}
                    for i = #prefix + 1, #lines do closed_suffix[#closed_suffix + 1] = lines[i] end
                    outs[#outs + 1] = closed_suffix
                    restore(base)
                    play(lines)
                    settle(lines)
                    heap_push(queue, { lines = lines }, #lines)
                end
            end
        end
        -- (Its code first seen asking for the item in hand among these moves: the state tried again with the items
        -- used on its parts as well.)
        if hand_before == false and live and V.reads_hand(live) and not node.with_items then
            node.with_items = true
            heap_push(h, node, node.depth)
        end
    end
    X.puzzle_now = nil
    local mine = REC
    REC = outer_rec
    if REC then for k in pairs(mine) do REC[k] = true end end
    if not X.spent_all then
        if memo then
            -- (Told apart by the states they come to, played from here.)
            local function ends_of(list)
                local r, seen_end = {}, {}
                for _, suffix in ipairs(list) do
                    restore(base)
                    local e = play(concat(prefix, suffix)) and (key_of(plain_S()) .. "|" .. status()) or "failed"
                    if not seen_end[e] then
                        seen_end[e] = true
                        r[#r + 1] = e
                    end
                end
                table.sort(r)
                return table.concat(r, " ; ")
            end
            if ends_of(memo.outs) ~= ends_of(outs) then
                local a, b = {}, {}
                for _, o in ipairs(memo.outs) do a[#a + 1] = table.concat(o, "|") end
                for _, o in ipairs(outs) do b[#b + 1] = table.concat(o, "|") end
                V.audit_note("puzzle", own_key:sub(1, 120), memo, { S = opened }, table.concat(a, " ; "):sub(1, 300), table.concat(b, " ; "):sub(1, 300))
            end
        else
            local list = X.puzzle_memo[own_key] or {}
            X.puzzle_memo[own_key] = list
            if #list >= 8 then table.remove(list, 1) end
            list[#list + 1] = { reads = reads_now(mine, opened), outs = outs, from = X.opts.audit and { S = opened } or nil }
        end
    end
    -- (Nothing in it takes a click but Leave: a puzzle to look at, not to solve.)
    local goals = p.make and (p.make.goals ~= nil or p.make.answers ~= nil)
    if not parts_seen and not goals and not entry.solved then entry.nothing_to_solve = true end
    -- (Proven only where the search ran to its end: not where the solver's commands in all ran out meanwhile.)
    if X.spent_all then
        entry.proven = nil
        entry.why = entry.why or ("the solver's commands ran out while it was searched (" .. states .. " states, " .. count .. " moves)")
        return false
    end
    entry.proven = count <= budget
    if entry.proven then entry.ever_proven = true end
    X.puzzle_fails[start_key] = { closed = closed_suffix }
    entry.why = entry.proven and ("every state its parts reach was tried (" .. states .. " states, " .. count .. " moves): none solves it")
        or ("no solution within " .. budget .. " moves (" .. states .. " states)")
    return false
end

local function count_keys(t)
    local n = 0
    for _ in pairs(t) do n = n + 1 end
    return n
end

-- Of several outcomes, those another holds within (every atom of it set there too, at the same place) are left out:
-- the player asks everything there is to ask.
local function widest(outcomes)
    if #outcomes < 2 then return outcomes end
    local sets, sizes = {}, {}
    for i, o in ipairs(outcomes) do
        local set = {}
        for _, a in ipairs(atoms_of(o.snap.S)) do set[a] = true end
        sets[i], sizes[i] = set, count_keys(set)
    end
    local kept = {}
    for i, o in ipairs(outcomes) do
        local within = false
        if not o.ending then
            for j, other in ipairs(outcomes) do
                if j ~= i and not other.ending and (sizes[j] > sizes[i] or j < i) and place_of(other.snap.S) == place_of(o.snap.S) then
                    local all = true
                    for a in pairs(sets[i]) do
                        if not sets[j][a] then
                            all = false
                            break
                        end
                    end
                    if all then
                        within = true
                        break
                    end
                end
            end
        end
        if not within then kept[#kept + 1] = o end
    end
    while #kept > X.opts.talk_outcomes do table.remove(kept) end
    return kept
end

-- From the snapshot `base`, the commands `first`; then what opens (conversations, puzzles) searched. Outcomes:
-- { lines, snap, status, ending, key }, the lines from `base`.
local function episode(base, first)
    X.episodes = X.episodes + 1
    local outcomes = {}
    restore(base)
    local lines = {}
    for _, l in ipairs(first) do
        lines[#lines + 1] = l
        local ok, why = V.command(l)
        if not ok then
            X.last_failed = why
            return outcomes, "failed"
        end
    end
    settle(lines)
    local queue = {}
    heap_push(queue, { lines = lines, fresh = true }, #lines)
    local seen_local, tried, keys_out = {}, 0, {}
    local talked = false
    while true do
        local node = heap_pop(queue)
        if not node then break end
        local ready = true
        if node.snap then
            restore(node.snap)
        elseif not node.fresh then
            restore(base)
            ready = play(node.lines)
        end
        local st = ready and status() or nil
        if st == "busy" then
            -- (Still going on after a settle, a run of lines heard one after another, say: played on a while
            -- longer, so that what follows is a state where the player can act.)
            local more = concat(node.lines, {})
            for _ = 1, 4 do
                settle(more)
                st = status()
                if st ~= "busy" then break end
            end
            node.lines = more
        end
        if st == "quiet" or st == "ending" or st == "busy" or st == "choosing" then
            local k = key_of(plain_S())
            if not keys_out[k] then
                keys_out[k] = true
                local e = R.ending and { kind = R.ending.kind, text = R.ending.text } or nil
                outcomes[#outcomes + 1] = { lines = node.lines, snap = snap(), status = st, ending = e, key = k }
            end
        elseif st == "puzzle" then
            local k = puzzle_key(R.puzzle)
            if not seen_local[k] then
                seen_local[k] = true
                local p = R.puzzle
                local solved = solve_puzzle_here(base, node.lines, queue)
                -- (Left unsolved is an outcome too, where it can be left.)
                restore(base)
                play(node.lines)
                tick(0)
                if R.puzzle and R.target_point("puzzle:leave") then
                    local more = { "click puzzle:leave" }
                    if V.command(more[1]) then
                        settle(more)
                        heap_push(queue, { lines = concat(node.lines, more) }, #node.lines + #more + 1000)
                    end
                end
                if not solved then
                    local e = X.puzzles[puzzle_id(p)]
                    if e and not e.solved and not e.at then e.at = X.where_now end
                end
            end
        elseif st == "overlay" then
            talked = true
            local at = overlay_at()
            local k = V.serialize({ key_of(plain_S()), R.targets[at].key, R.reading and { R.reading.id, R.reading.page }, R.overlay,
                R.notices and #R.notices })
            if not seen_local[k] and tried < X.opts.talk_states then
                seen_local[k] = true
                local keys = {}
                for i = at + 1, #R.targets do
                    local tk = tostring(R.targets[i].key)
                    local kind = tk:match("^([%w_]+):")
                    if not tk:find("zoom") and tk ~= "caption" and not (kind and (SKIPPED[kind] or kind == "item")) then keys[#keys + 1] = tk end
                end
                if X.opts.trace then X.okeys = X.okeys or {} X.okeys[#X.okeys + 1] = table.concat(keys, " ") end
                for _, tk in ipairs(keys) do
                    tried = tried + 1
                    restore(base)
                    play(node.lines)
                    local more = { "click " .. tk }
                    if V.command(more[1]) then
                        settle(more)
                        heap_push(queue, { lines = concat(node.lines, more) }, #node.lines + #more)
                    end
                end
            end
        elseif st == "talk" then
            talked = true
            local k = V.serialize({ key_of(plain_S()), R.talk.id, R.talk.node })
            if not seen_local[k] and tried < X.opts.talk_states then
                seen_local[k] = true
                tick(0)
                note_seen()
                local replies = {}
                for _, t in ipairs(R.targets) do
                    if target_kind(t.key) == "reply" then replies[#replies + 1] = t.key end
                end
                -- (Each reply tried from the conversation as it waits here, kept as a snapshot. A reply asked once
                -- that comes back to this same part with all that was set here still set and every other reply still
                -- offered only adds to the conversation: as the outcomes another holds within are left out, the
                -- replies after it are tried from where it leads, not from here, so that a menu of questions is
                -- asked through in one order instead of in every order.)
                local here = snap()
                if not here.talk then here = nil end
                local talk_id, part = R.talk.id, R.talk.node
                local shown_here = {}
                for i, shown in ipairs(R.visible_replies(R.talk.conv.nodes[part])) do shown_here[i] = shown.index end
                local atoms_here = {}
                for _, a in ipairs(atoms_of(plain_S())) do atoms_here[a] = true end
                for _, rk in ipairs(replies) do
                    tried = tried + 1
                    if here then
                        restore(here)
                    else
                        restore(base)
                        play(node.lines)
                    end
                    local more = { "click " .. rk }
                    if V.command(more[1]) then
                        local after = settle(more)
                        local lines = concat(node.lines, more)
                        heap_push(queue, { lines = lines, snap = after == "talk" and snap() or nil }, #lines)
                        local asked = shown_here[tonumber(rk:match("^reply:(%d+)$") or "")]
                        if here and asked and after == "talk" and R.talk.id == talk_id and R.talk.node == part then
                            local now, gone = {}, false
                            for _, shown in ipairs(R.visible_replies(R.talk.conv.nodes[part])) do now[shown.index] = true end
                            for _, i in ipairs(shown_here) do
                                if i ~= asked and not now[i] then gone = true end
                            end
                            local kept = not gone and not now[asked]
                            if kept then
                                local set = {}
                                for _, a in ipairs(atoms_of(plain_S())) do set[a] = true end
                                for a in pairs(atoms_here) do
                                    if not set[a] then
                                        kept = false
                                        break
                                    end
                                end
                            end
                            if kept then break end
                        end
                    end
                end
            end
        end
    end
    if X.opts.trace and talked then
        X.etrace = X.etrace or {}
        local o = {}
        for _, out in ipairs(outcomes) do o[#o + 1] = #atoms_of(out.snap.S) .. ":" .. table.concat(out.lines, ",") end
        if #X.etrace < 40 then X.etrace[#X.etrace + 1] = { first = table.concat(first, ","), tried = tried, outs = o, heard = table.concat(X.heard, " / ") } end
    end
    if talked then outcomes = widest(outcomes) end
    return outcomes
end
V.episode = episode

-- ── the network where the player can go without anything else changing ─────
-- The moves seen (from a place, a command, to a place, with the commands it took), joined over every state: moves
-- seldom depend on the state, so a way between places is looked for here first and then played to be sure.
local function note_move(from, cmd_lines, to)
    local m = X.moves[from]
    if not m then
        m = {}
        X.moves[from] = m
    end
    local id = table.concat(cmd_lines, "|")
    if not m[id] then m[id] = { to = to, lines = cmd_lines } end
end

-- From a snapshot: every place reachable by moves alone, and every interaction there played out. Returns the
-- places { place, lines, snap } and the outcomes { lines, own_from, snap, status, ending, key, step, at } (lines
-- from the snapshot given; own_from: where the step's own commands begin, after the moves to its place).
-- (With audit on: a reused answer that a fresh look disagrees with, kept with what its state and this one differ in.)
function V.audit_note(store, id, entry, now, was, fresh)
    X.audit = X.audit or {}
    if #X.audit >= 40 then return end
    local diffs = {}
    local a, b = entry.from and entry.from.S or {}, now.S
    local keys = {}
    for k in pairs(a) do keys[k] = true end
    for k in pairs(b) do keys[k] = true end
    for k in pairs(keys) do
        local x, y = V.serialize(a[k]), V.serialize(b[k])
        if x ~= y then diffs[#diffs + 1] = "S." .. tostring(k) .. ": " .. x:sub(1, 160) .. " | now " .. y:sub(1, 160) end
    end
    local ba, bb = V.serialize(entry.from and entry.from.beside or {}), V.serialize(now.beside or {})
    if ba ~= bb then diffs[#diffs + 1] = "beside: " .. ba:sub(1, 200) .. " | now " .. bb:sub(1, 200) end
    table.sort(diffs)
    X.audit[#X.audit + 1] = { store = store, id = id, was = was, fresh = fresh, differ = diffs }
end

-- Values that count time: a var that only a wait changed, nothing else in the game changed but the clock and the
-- timers (a minute's share kept by a timer of the game's, the seconds of a race counted): learned as the waits are
-- played, then told apart no more than the timers are (left out of states, atoms and what a click read).
local TIME_FIELDS = { clock = true, timers = true, playtime = true, alarms = true, countdown = true }
-- Whether two states differ only in what time moves: the clock, the timers, time played and the values that count it.
function V.time_only(a, b)
    local fields = {}
    for k in pairs(a) do fields[k] = true end
    for k in pairs(b) do fields[k] = true end
    for k in pairs(fields) do
        if k == "vars" then
            local x, y = own(a.vars or {}), own(b.vars or {})
            local names = {}
            for n in pairs(x) do names[n] = true end
            for n in pairs(y) do names[n] = true end
            for n in pairs(names) do
                if not (X.time_vars and X.time_vars[n]) and V.serialize(x[n]) ~= V.serialize(y[n]) then return false end
            end
        elseif not TIME_FIELDS[k] and V.serialize(a[k]) ~= V.serialize(b[k]) then
            return false
        end
    end
    return true
end

local function learn_time_vars(st0, outs)
    for _, o in ipairs(outs) do
        if o.status == "quiet" and not o.ending then
            local st = o.snap.S
            local pure, found = true, {}
            local fields = {}
            for k in pairs(st0) do fields[k] = true end
            for k in pairs(st) do fields[k] = true end
            for k in pairs(fields) do
                if k == "vars" then
                    local a, b = own(st0.vars or {}), own(st.vars or {})
                    local names = {}
                    for n in pairs(a) do names[n] = true end
                    for n in pairs(b) do names[n] = true end
                    for n in pairs(names) do
                        if a[n] ~= b[n] and V.serialize(a[n]) ~= V.serialize(b[n]) then
                            if type(a[n]) == "number" and type(b[n]) == "number" then found[n] = true else pure = false end
                        end
                    end
                elseif not TIME_FIELDS[k] and V.serialize(st0[k]) ~= V.serialize(st[k]) then
                    pure = false
                end
            end
            if pure and next(found) then
                X.time_vars = X.time_vars or {}
                for n in pairs(found) do X.time_vars[n] = true end
            end
        end
    end
end

local function expand(sn)
    local bare = bare_key_of(sn.S)
    local covered = X.covered[bare]
    if not covered then
        covered = {}
        X.covered[bare] = covered
    end
    local st0 = sn.S
    local start = place_of(st0)
    local places = { { place = start, lines = {}, snap = sn } }
    local at = { [start] = true }
    local outcomes = {}
    -- (A place's snapshot made when it is first needed: the moves to it played from the start's.)
    local function ready(here)
        if here.snap then return here.snap end
        restore(sn)
        local played = play(here.lines) and status() == "quiet"
        if played and place_of(S) ~= here.place and bare_key_of(plain_S()) == bare and not at[place_of(S)] then
            -- (The moves known led elsewhere from here, a view a little apart say: the place is where they led.)
            here.place = place_of(S)
            at[here.place] = true
            covered[here.place] = true
        end
        if not played or place_of(S) ~= here.place then
            here.failed = true
            X.ready_failed = (X.ready_failed or 0) + 1
            if X.opts.trace then
                X.rtrace = X.rtrace or {}
                if #X.rtrace < 40 then X.rtrace[#X.rtrace + 1] = here.place .. " -> " .. place_of(S) .. " " .. status() end
            end
            return nil
        end
        here.snap = snap()
        return here.snap
    end
    -- (What was found before holds where the player stands: checked against that place's own state, which in a
    -- panorama, where the view is part of what holds, is played to first.)
    local looks = read_value("view", st0) ~= ""
    local function cached(store, id, here)
        local st = st0
        if looks and here then
            local sn2 = ready(here)
            if not sn2 then return nil end
            st = sn2.S
        end
        for _, e in ipairs(store[id] or {}) do
            if reads_hold(e.reads, st) then return e end
        end
        return nil
    end
    local function remember(store, id, entry)
        local list = store[id]
        if not list then
            list = {}
            store[id] = list
        end
        if #list >= 8 then table.remove(list, 1) end
        list[#list + 1] = entry
    end
    local i = 1
    while i <= #places do
        local here = places[i]
        i = i + 1
        covered[here.place] = true
        -- The choices here: as found before while what they read holds, else from a frame here.
        local choice = cached(X.choices, here.place, here)
        local cmds
        if choice and X.opts.audit and ready(here) then
            local fresh = choices_here(probe(here.snap))
            local a, b = {}, {}
            for _, c in ipairs(choice.cmds) do a[#a + 1] = table.concat(c, "|") end
            for _, c in ipairs(fresh) do b[#b + 1] = table.concat(c, "|") end
            if table.concat(a, ";") ~= table.concat(b, ";") then
                V.audit_note("choices", here.place, choice, here.snap, table.concat(a, " ; "), table.concat(b, " ; "))
            end
        end
        if choice then
            cmds = choice.cmds
            X.reused = (X.reused or 0) + 1
        elseif ready(here) then
            REC = {}
            local targets = probe(here.snap)
            cmds = choices_here(targets)
            local rec = REC
            REC = nil
            rec.items = true
            remember(X.choices, here.place, { reads = reads_now(rec, here.snap.S), cmds = cmds,
                from = X.opts.audit and here.snap or nil })
        else
            cmds = {}
        end
        if i == 2 then
            restore(sn)
            local w = next_wait()
            if w then
                local more = {}
                for _, c in ipairs(cmds) do more[#more + 1] = c end
                more[#more + 1] = { "wait " .. w }
                cmds = more
            end
        end
        if X.opts.trace then
            X.ctrace = X.ctrace or {}
            local c = {}
            for _, cmd in ipairs(cmds) do c[#c + 1] = table.concat(cmd, "|") end
            if #X.ctrace < 3000 then X.ctrace[#X.ctrace + 1] = (choice and "cached " or "") .. here.place .. ": " .. table.concat(c, " ; ") end
        end
        for _, cmd in ipairs(cmds) do
            -- (A wait that changes nothing told apart, a timer of the game's that only keeps time, say: waited longer,
            -- twice as long each time, up to the longest wait, so that time passes as far as it takes to matter.)
            local wait_ms = tonumber(cmd[1]:match("^wait (%d+)$") or "")
            if wait_ms and #cmd == 1 and ready(here) then
                while true do
                    local outs = episode(here.snap, { "wait " .. wait_ms })
                    learn_time_vars(here.snap.S, outs)
                    local k0, moved = key_of(here.snap.S), false
                    for _, o in ipairs(outs) do
                        if o.ending or o.status ~= "quiet" or key_of(o.snap.S) ~= k0 then moved = true end
                    end
                    if moved or wait_ms >= X.opts.longest_wait then break end
                    wait_ms = math.min(wait_ms * 2, X.opts.longest_wait)
                end
                cmd = { "wait " .. wait_ms }
            end
            local id = here.place .. "|" .. table.concat(cmd, "|")
            local known = (cmd[1]:match("^wait") == nil) and cached(X.results, id, here) or nil
            if known and X.opts.audit and ready(here) then
                local outs = episode(here.snap, cmd)
                local fresh = "nothing"
                for _, o in ipairs(outs) do
                    if o.ending or o.status ~= "quiet" or bare_key_of(o.snap.S) ~= bare then
                        -- (Only the time moved on while the click played, a minute's share running over: no change
                        -- of the click's own.)
                        if (o.key ~= key_of(here.snap.S) and not V.time_only(here.snap.S, o.snap.S)) or o.ending then
                            fresh = "a change"
                        end
                    elseif o.key ~= key_of(here.snap.S) and fresh == "nothing" then
                        fresh = "a move to " .. place_of(o.snap.S)
                    end
                end
                local was = known.move and ("a move to " .. known.move) or "nothing"
                if was ~= fresh then V.audit_note("result", id, known, here.snap, was, fresh) end
            end
            if known then
                X.reused = (X.reused or 0) + 1
                if known.move and not at[known.move] then
                    at[known.move] = true
                    places[#places + 1] = { place = known.move, lines = concat(here.lines, known.lines) }
                end
            elseif ready(here) then
                local here_key = key_of(here.snap.S)
                -- (An interaction that changed the game, searched before where all it read was as it is here: each
                -- outcome it came to played again from here, with no search of its conversations and puzzles. With
                -- audit on, searched again all the same, and a difference noted.)
                local memo = (cmd[1]:match("^wait") == nil) and cached(X.outcomes, id, here) or nil
                REC = {}
                local c0 = X.commands
                V.clicking = true
                local outs, failed
                local function replayed()
                    local list, keys = {}, {}
                    for _, lines in ipairs(memo.outs) do
                        restore(here.snap)
                        if play(lines) then
                            local st = status()
                            local k = key_of(plain_S())
                            if not keys[k] then
                                keys[k] = true
                                local e = R.ending and { kind = R.ending.kind, text = R.ending.text } or nil
                                list[#list + 1] = { lines = lines, snap = snap(), status = st, ending = e, key = k }
                            end
                        end
                    end
                    return list
                end
                if memo and not X.opts.audit then
                    X.reused = (X.reused or 0) + 1
                    outs = replayed()
                else
                    outs, failed = episode(here.snap, cmd)
                    if memo then
                        -- (Told apart by the states they come to, not by the commands: a wait more or less where a
                        -- timer is due is the same outcome.)
                        local a, b = {}, {}
                        for _, o in ipairs(replayed()) do a[#a + 1] = o.key .. "|" .. o.status .. "|" .. tostring(o.ending and o.ending.kind) end
                        for _, o in ipairs(outs) do b[#b + 1] = o.key .. "|" .. o.status .. "|" .. tostring(o.ending and o.ending.kind) end
                        table.sort(a)
                        table.sort(b)
                        if table.concat(a, " ; ") ~= table.concat(b, " ; ") then
                            local la, lb = {}, {}
                            for _, lines in ipairs(memo.outs) do la[#la + 1] = table.concat(lines, "|") end
                            for _, o in ipairs(outs) do lb[#lb + 1] = table.concat(o.lines, "|") end
                            V.audit_note("outcomes", id, memo, here.snap, table.concat(la, " ; "):sub(1, 400), table.concat(lb, " ; "):sub(1, 400))
                        end
                    end
                end
                V.clicking = nil
                if X.opts.trace and (failed or #outs == 0) then
                    X.ftrace = X.ftrace or {}
                    if #X.ftrace < 60 then X.ftrace[#X.ftrace + 1] = here.place .. " " .. table.concat(cmd, " | ") .. " " .. tostring(failed) .. " " .. tostring(X.last_failed) end
                end
                if X.commands - c0 > 300 then
                    X.heavy = X.heavy or {}
                    if #X.heavy < 20 then X.heavy[#X.heavy + 1] = here.place .. " " .. table.concat(cmd, "|") .. " " .. (X.commands - c0) end
                end
                local rec = REC
                REC = nil
                local moved, changed = nil, false
                for _, o in ipairs(outs) do
                    if o.ending or o.status ~= "quiet" or bare_key_of(o.snap.S) ~= bare then
                        if o.key ~= here_key or o.ending then
                            changed = true
                            outcomes[#outcomes + 1] = { lines = concat(here.lines, o.lines), own_from = #here.lines + 1, snap = o.snap,
                                status = o.status, ending = o.ending, key = o.key, step = cmd, at = here.place }
                        end
                    elseif o.key ~= here_key then
                        local to = place_of(o.snap.S)
                        note_move(here.place, o.lines, to)
                        if #outs == 1 then moved = { to = to, lines = o.lines } end
                        if not at[to] then
                            at[to] = true
                            places[#places + 1] = { place = to, lines = concat(here.lines, o.lines), snap = o.snap }
                        end
                    end
                end
                if changed and not failed and not memo and cmd[1]:match("^wait") == nil then
                    local kept = {}
                    for _, o in ipairs(outs) do kept[#kept + 1] = o.lines end
                    remember(X.outcomes, id, { reads = reads_now(rec, here.snap.S), outs = kept, from = X.opts.audit and here.snap or nil })
                end
                -- (What changed nothing, or only moved, is kept with what it read.)
                -- (A command that could not be played, its target not there, is not kept: it says nothing of the click.)
                if not changed and not failed and cmd[1]:match("^wait") == nil and (moved or #outs <= 1) then
                    if moved then
                        local to_scene = tostring(moved.to):match("^([^/]+)")
                        if to_scene then rec["visited:" .. to_scene] = true end
                    end
                    remember(X.results, id, { reads = reads_now(rec, here.snap.S), move = moved and moved.to,
                        lines = moved and moved.lines, from = X.opts.audit and here.snap or nil })
                end
            end
        end
    end
    return places, outcomes
end
V.expand = expand

-- A way from the place a snapshot stands at to another, by the moves seen: its commands and the snapshot there, or
-- nil (no way known, or the way known did not get there).
local function go_to(sn, place)
    local from = place_of(sn.S)
    if from == place then return {}, sn end
    local prev, queue, head = { [from] = false }, { from }, 1
    while head <= #queue and prev[place] == nil do
        local here = queue[head]
        head = head + 1
        local ids = {}
        for id in pairs(X.moves[here] or {}) do ids[#ids + 1] = id end
        table.sort(ids)
        for _, id in ipairs(ids) do
            local m = X.moves[here][id]
            if prev[m.to] == nil then
                prev[m.to] = { here, m.lines }
                queue[#queue + 1] = m.to
            end
        end
    end
    if prev[place] == nil then return nil end
    local chain, p = {}, place
    while prev[p] do
        table.insert(chain, 1, prev[p][2])
        p = prev[p][1]
    end
    restore(sn)
    local bare = bare_key_of(plain_S())
    local lines = {}
    for _, part in ipairs(chain) do
        for _, l in ipairs(part) do
            lines[#lines + 1] = l
            if not V.command(l) then return nil end
        end
    end
    if status() ~= "quiet" or place_of(S) ~= place or bare_key_of(plain_S()) ~= bare then return nil end
    return lines, snap()
end
V.go_to = go_to

-- ── routes ──────────────────────────────────────────────────────────────────
-- A node's route: its steps back to the start, each { at, step, lines, own_from }.
local function steps_of(node)
    local chain = {}
    while node do
        table.insert(chain, 1, node)
        node = node.parent
    end
    local steps = {}
    for _, n in ipairs(chain) do
        steps[#steps + 1] = { at = n.at, step = n.step, lines = n.lines, own_from = n.own_from or 1 }
    end
    return steps
end
local function lines_of(steps)
    local out = {}
    for _, st in ipairs(steps) do
        for _, l in ipairs(st.lines) do out[#out + 1] = l end
    end
    return out
end
local function route_of(node) return lines_of(steps_of(node)) end

local ACTING = { click = true, right = true, drag = true, type = true, key = true, hold = true, down = true, keydown = true, wheel = true }
local function actions_in(lines)
    local n = 0
    for _, l in ipairs(lines) do if ACTING[l:match("^(%S+)") or ""] then n = n + 1 end end
    return n
end
V.actions_in = actions_in

-- Plays a route's lines from a snapshot: "win", "lose" or nil (a line that could not be played, or no ending).
local function plays_to(sn, lines)
    restore(sn)
    for _, l in ipairs(lines) do
        if not V.command(l) then return nil end
        if R.ending then return R.ending.kind end
    end
    if R.ending then return R.ending.kind end
    return nil
end

-- ── the start ───────────────────────────────────────────────────────────────
-- The commands a script may give that are the player's own (not its checks).
local FROM_WORDS = { wait = true, click = true, right = true, move = true, down = true, up = true, drag = true, hold = true,
    key = true, keydown = true, keyup = true, wheel = true, type = true, skip = true }

local function begin_lines()
    local lines = {}
    local function add(l)
        lines[#lines + 1] = l
        V.command(l)
    end
    add("wait 300")
    if R.choosing then
        local level = X.opts.level
        if not level then
            local d = R.manifest.difficulty
            level = type(d) == "table" and d.default or nil
            if not level and type(d) == "table" and type(d.levels) == "table" and d.levels[1] then level = d.levels[1].id end
        end
        add("click difficulty:" .. tostring(level))
        X.level = level
    end
    settle(lines)
    return lines
end

-- ── finding a win ───────────────────────────────────────────────────────────
local function progress_of(st) return #atoms_of(st) end

local function find_win(root)
    local o = X.opts
    local h = {}
    local seen = { [root.key] = root }
    heap_push(h, root, 0)
    X.all_nodes = { root }
    -- (What some state has set: a state that sets something none before it did comes first, as a player follows the
    -- story; next, the states a few steps on from such a state (the most set first, then nearest it), as a player
    -- follows up what just happened (waits on where they hid, goes where they just heard of); the others wait until
    -- those are spent, so that nothing is left out.)
    local novel = {}
    for _, a in ipairs(atoms_of(root.snap.S)) do novel[a] = true end
    local earliest = {}
    local best
    while true do
        local node = heap_pop(h)
        if not node then break end
        local covered = X.covered[bare_key_of(node.snap.S)]
        if not (covered and covered[place_of(node.snap.S)]) then
            if X.expanded >= o.find_states or X.spent_all then
                X.find_budget_spent = true
                break
            end
            X.expanded = X.expanded + 1
            X.where_now = place_of(node.snap.S)
            local _, outs = expand(node.snap)
            if X.opts.trace then
                X.trace = X.trace or {}
                local o = {}
                for _, out in ipairs(outs) do o[#o + 1] = table.concat(out.step or {}, " then ") .. " -> " .. tostring(out.status) .. " " .. #atoms_of(out.snap.S) end
                X.trace[#X.trace + 1] = { at = place_of(node.snap.S), atoms = #atoms_of(node.snap.S), outs = o }
            end
            for _, out in ipairs(outs) do
                local child = { parent = node, lines = out.lines, own_from = out.own_from, snap = out.snap, key = out.key,
                    step = out.step, at = out.at, cost = node.cost + actions_in(out.lines), ending = out.ending }
                if out.ending then
                    restore(out.snap)
                    R.ending = out.ending
                    note_ending(route_of(child))
                    R.ending = nil
                    if out.ending.kind == "win" and (not best or child.cost < best.cost) then best = child end
                elseif out.status == "quiet" and not seen[out.key] then
                    seen[out.key] = child
                    X.all_nodes[#X.all_nodes + 1] = child
                    local atoms = atoms_of(out.snap.S)
                    local new = 0
                    for _, a in ipairs(atoms) do
                        if not novel[a] then
                            novel[a] = true
                            new = new + 1
                        end
                    end
                    -- (A place reached earlier by the clock than ever before is news too, where the clock runs: what
                    -- can be done there in time may be done now.)
                    local at = place_of(out.snap.S)
                    local ck = out.snap.S.clock
                    if ck and node.snap.S.clock and ck.minute ~= node.snap.S.clock.minute then
                        local when = (tonumber(ck.day) or 0) * 1440 + (ck.minute or 0)
                        if earliest[at] == nil or when < earliest[at] then
                            if earliest[at] ~= nil then new = new + 1 end
                            earliest[at] = when
                        end
                    end
                    local tier = 1e12
                    if new > 0 then
                        child.follow, tier = 0, 0
                    elseif node.follow and node.follow < X.opts.follow_steps then
                        child.follow = node.follow + 1
                        tier = 5e11 + child.follow * 1000
                    end
                    heap_push(h, child, tier - #atoms * 100000 + child.cost)
                    if not X.furthest or #atoms > X.furthest_atoms then X.furthest, X.furthest_atoms = child, #atoms end
                end
            end
            if best then break end
        end
    end
    return best
end

-- ── the route made shorter ──────────────────────────────────────────────────
-- Each step's own commands left out in turn, from the last, where the rest still wins (the moves to its place are
-- kept, so every later step still begins where it began); then the moves between the steps kept found again by
-- the network, where a shorter way is known and plays.
local function shorten(root, steps)
    local keep = {}
    for i = 1, #steps do keep[i] = true end
    local function trial_lines(skip)
        local out = {}
        for i, st in ipairs(steps) do
            local own_from = st.own_from or 1
            for j, l in ipairs(st.lines) do
                if (keep[i] and i ~= skip) or j < own_from then out[#out + 1] = l end
            end
        end
        return out
    end
    for i = #steps, 2, -1 do
        if plays_to(root.snap, trial_lines(i)) == "win" then
            keep[i] = false
            X.shortened = (X.shortened or 0) + 1
        end
    end
    -- (The moves between the steps kept, found again.)
    local kept = {}
    for i, st in ipairs(steps) do if keep[i] then kept[#kept + 1] = st end end
    restore(root.snap)
    local lines = {}
    local out_steps = {}
    local sn = root.snap
    local ending
    for i, st in ipairs(kept) do
        local own = {}
        for j = st.own_from or 1, #st.lines do own[#own + 1] = st.lines[j] end
        local path, there
        if i > 1 then path, there = go_to(sn, st.at) end
        if not path then
            -- (No shorter way known: the moves as found.)
            restore(sn)
            path = {}
            for j = 1, (st.own_from or 1) - 1 do path[#path + 1] = st.lines[j] end
            there = nil
        end
        restore(there or sn)
        if not there then
            for _, l in ipairs(path) do if not V.command(l) then return nil end end
        end
        for _, l in ipairs(own) do if not V.command(l) then return nil end end
        local all = concat(path, own)
        out_steps[#out_steps + 1] = { at = st.at, step = st.step, lines = all, own_from = #path + 1 }
        for _, l in ipairs(all) do lines[#lines + 1] = l end
        if R.ending then
            ending = { kind = R.ending.kind, text = R.ending.text }
            break
        end
        sn = snap()
    end
    if ending and ending.kind == "win" and plays_to(root.snap, lines) == "win" then return out_steps, lines, ending end
    -- (Found again, it did not win: the steps kept, with their moves as found.)
    local plain = trial_lines(nil)
    if plays_to(root.snap, plain) == "win" then
        local s2 = {}
        for i, st in ipairs(steps) do
            if keep[i] then s2[#s2 + 1] = st
            else
                local moves = {}
                for j = 1, (st.own_from or 1) - 1 do moves[#moves + 1] = st.lines[j] end
                if #moves > 0 then s2[#s2 + 1] = { at = st.at, step = { "(moves)" }, lines = moves, own_from = #moves + 1 } end
            end
        end
        return s2, plain, { kind = R.ending.kind, text = R.ending.text }
    end
    return nil
end

-- ── dead ends: states off the winning route that cannot win ────────────────
-- Planning back from the win: a state off the route goes back to where the route stood and plays the route's later
-- steps; failing that, a search of its own (a state known to win ends it). Gives true, false (with whether any
-- ending could be reached: a loss), or nil (the budget ran out).
local function can_win_from(node, route_steps, index, winnable)
    local k = node.key
    if winnable[k] ~= nil then return winnable[k] end
    for start = index, math.max(2, index - 1), -1 do
        local st = route_steps[start]
        if st then
            local path, there = go_to(node.snap, st.at)
            if path then
                local rest = {}
                for j = st.own_from or 1, #st.lines do rest[#rest + 1] = st.lines[j] end
                for i = start + 1, #route_steps do
                    for _, l in ipairs(route_steps[i].lines) do rest[#rest + 1] = l end
                end
                if plays_to(there, rest) == "win" then
                    winnable[k] = true
                    return true
                end
            end
        end
    end
    local h, seen, expanded = {}, { [k] = true }, 0
    heap_push(h, { snap = node.snap }, 0)
    local any_end = false
    while true do
        local n = heap_pop(h)
        if not n then break end
        expanded = expanded + 1
        if expanded > X.opts.dead_end_search then return nil end
        local _, outs = expand(n.snap)
        for _, out in ipairs(outs) do
            if out.ending then
                any_end = true
                if out.ending.kind == "win" then
                    winnable[k] = true
                    return true
                end
            elseif winnable[out.key] then
                winnable[k] = true
                return true
            elseif not seen[out.key] and out.status == "quiet" then
                seen[out.key] = true
                heap_push(h, { snap = out.snap }, -progress_of(out.snap.S))
            end
        end
    end
    winnable[k] = false
    return false, any_end
end

-- ── exploring: every state that sets something new ──────────────────────────
-- (What is new in a state while exploring: its atoms, the state other parts of the runtime keep in S by name (a
-- puzzle over scenes: a spot dug once or twice; less what only counts time), the place and facing it stands at, and
-- each of those had at that place.)
local function untimed(v, depth)
    if type(v) ~= "table" or depth > 4 then return v end
    local out = {}
    for k, x in pairs(v) do
        local ks = tostring(k)
        if not (type(x) == "number" and (ks:find("_ms$") or ks:find("_at$") or ks:find("_until$") or ks == "clock" or
            ks == "t" or ks == "time" or ks == "elapsed")) and type(x) ~= "function" then
            out[k] = untimed(x, depth + 1)
        end
    end
    return out
end
local function novelties(st)
    local atoms = atoms_of(st)
    for field, t in pairs(st) do
        if type(t) == "table" and not ATOM_FIELDS[field] then
            for k, v in pairs(t) do
                if type(v) == "table" then atoms[#atoms + 1] = tostring(field) .. ":" .. tostring(k) .. "=" .. V.serialize(untimed(v, 1)) end
            end
        end
    end
    -- (Each of them at the place it was had: a place come back to with something new in hand or done is new.)
    local here = "at:" .. place_of(st)
    local out = { here }
    for _, a in ipairs(atoms) do
        out[#out + 1] = a
        out[#out + 1] = here .. "+" .. a
    end
    return out
end

local function explore(root)
    local novel = {}
    local queue, head = { root }, 1
    local seen = { [root.key] = true }
    local expanded = 0
    for _, a in ipairs(novelties(root.snap.S)) do novel[a] = true end
    while head <= #queue do
        local node = queue[head]
        head = head + 1
        if expanded >= X.opts.explore_states or X.spent_all then
            X.explore_budget_spent = true
            break
        end
        expanded = expanded + 1
        X.explored = expanded
        local _, outs = expand(node.snap)
        for _, out in ipairs(outs) do
            if out.ending then
                restore(out.snap)
                R.ending = out.ending
                note_ending(concat(route_of(node), out.lines))
                R.ending = nil
            elseif not seen[out.key] and out.status == "quiet" then
                seen[out.key] = true
                local new = false
                for _, a in ipairs(novelties(out.snap.S)) do
                    if not novel[a] then
                        novel[a] = true
                        new = true
                    end
                end
                if new then
                    queue[#queue + 1] = { parent = node, lines = out.lines, own_from = out.own_from, snap = out.snap, key = out.key,
                        step = out.step, at = out.at }
                end
            end
        end
    end
    X.explored = expanded
end

-- ── the content no route reaches ────────────────────────────────────────────
local function sorted_keys(t)
    local keys = {}
    for k in pairs(t) do keys[#keys + 1] = k end
    table.sort(keys)
    return keys
end
local function unreached()
    local seen = X.seen
    local out = { scenes = {}, facings = {}, places = {}, items = {}, conversations = {}, nodes = {}, replies = {} }
    for _, id in ipairs(sorted_keys(R.D.scenes)) do
        local def = R.D.scenes[id]
        if not seen.scenes[id] then
            out.scenes[#out.scenes + 1] = id
        else
            local facings = type(def.facings) == "table" and def.facings or {}
            for _, f in ipairs(facings) do
                if not seen.facings[id .. "/" .. tostring(f.id)] then out.facings[#out.facings + 1] = id .. "/" .. tostring(f.id) end
            end
            local function places(list)
                for _, p in ipairs(type(list) == "table" and list or {}) do
                    if not p.decor and not seen.places[id .. "/" .. tostring(p.id)] then out.places[#out.places + 1] = id .. "/" .. tostring(p.id) end
                end
            end
            places(def.places)
            for _, f in ipairs(facings) do places(f.places) end
            for _, L in ipairs(type(def.layers) == "table" and def.layers or {}) do places(L.places) end
        end
    end
    for _, id in ipairs(sorted_keys(R.D.items)) do if not seen.items[id] then out.items[#out.items + 1] = id end end
    for _, id in ipairs(sorted_keys(R.D.conversations)) do
        local conv = R.D.conversations[id]
        if not seen.conversations[id] then
            out.conversations[#out.conversations + 1] = id
        else
            local nodes = type(conv.nodes) == "table" and conv.nodes or {}
            for _, n in ipairs(sorted_keys(nodes)) do
                local nid = id .. "/" .. tostring(n)
                if not seen.nodes[nid] then
                    out.nodes[#out.nodes + 1] = nid
                else
                    for i in ipairs(type(nodes[n].replies) == "table" and nodes[n].replies or {}) do
                        if not seen.replies[nid .. "/" .. i] then out.replies[#out.replies + 1] = nid .. "/" .. i end
                    end
                end
            end
        end
    end
    return out
end

-- The phase the run is in; the commands each phase took are counted for the report.
function V.phase(name)
    local now = X.phase
    if now then X.spent[now] = (X.spent[now] or 0) + X.commands - (X.phase_from or 0) end
    X.phase, X.phase_from = name, X.commands
end

-- ── the whole run ───────────────────────────────────────────────────────────
local function main()
    local o = X.opts
    V.phase("start")
    local options = {}
    for k, v in pairs(R.options or {}) do options[k] = v end
    for k, v in pairs(o.options or {}) do options[k] = v end
    X.saved_options = R.options
    R.options = options
    local start = snap()
    local first = begin_lines()
    -- (Solving from a point in the story: the player's commands of a script among the game's files (`from`, its
    -- first `from_lines` lines; its checks left out) played first.)
    if o.from then
        local text = host.read and host.read(tostring(o.from))
        local n, upto = 0, tonumber(o.from_lines)
        for line in tostring(text or ""):gmatch("[^\r\n]+") do
            n = n + 1
            if upto and n > upto then break end
            local w = line:match("^%s*(%S+)")
            if w and FROM_WORDS[w] then
                first[#first + 1] = line
                V.command(line)
            end
        end
        settle(first)
    end
    if o.mode == "puzzle" then
        -- One puzzle: open at the start, else the first an interaction from the start opens (`puzzle` names which).
        V.phase("puzzle")
        local prefix = R.puzzle and first or nil
        if not prefix then
            local here = snap()
            for _, cmd in ipairs(choices_here(probe(here))) do
                restore(here)
                local lines = concat(first, {})
                local ok = true
                for _, l in ipairs(cmd) do
                    lines[#lines + 1] = l
                    ok = ok and V.command(l)
                end
                if ok then settle(lines) end
                if ok and R.puzzle and (not o.puzzle or puzzle_id(R.puzzle) == tostring(o.puzzle)) then
                    prefix = lines
                    break
                end
            end
        end
        if prefix then
            restore(start)
            play(prefix)
            if R.puzzle then
                X.puzzle_lines = prefix
                local queue = {}
                if solve_puzzle_here(start, prefix, queue) then
                    local best = heap_pop(queue)
                    X.puzzle_lines = best and best.lines or prefix
                end
            end
        else
            X.puzzle_missing = true
        end
        V.phase("done")
        R.options = X.saved_options
        return
    end
    local root = { snap = snap(), cost = actions_in(first), lines = first, own_from = 1, at = place_of(S), step = { "(start)" } }
    root.key = key_of(plain_S())
    X.root = root
    if R.ending then
        V.phase("done")
        return
    end
    -- (goal = "puzzles": a game of puzzles with no win, explored for its puzzles alone.)
    if o.goal == "puzzles" then
        V.phase("exploring")
        explore(root)
        V.phase("done")
        R.options = X.saved_options
        return
    end
    V.phase("finding")
    local win = find_win(root)
    if win then
        local steps = steps_of(win)
        X.found_lines = lines_of(steps)
        X.route_lines, X.route_steps, X.route_ending = X.found_lines, steps, win.ending
        if o.shorten and #steps > 2 then
            V.phase("shortening")
            local s2, lines, ending = shorten(root, steps)
            if s2 and actions_in(lines) <= actions_in(X.found_lines) then
                X.route_lines, X.route_steps, X.route_ending = lines, s2, ending
            end
        end
    end
    V.phase("exploring")
    explore(root)
    V.phase("dead ends")
    if win then
        local winnable, on_route, index_of = {}, {}, {}
        local chain = {}
        local n = win
        while n do
            table.insert(chain, 1, n)
            n = n.parent
        end
        for i, c in ipairs(chain) do
            on_route[c] = true
            index_of[c] = i
            if c.key then winnable[c.key] = true end
        end
        local route_steps = steps_of(win)
        -- (Nearest the route first: the states one step off it, then the rest.)
        local queue = {}
        for _, node in ipairs(X.all_nodes or {}) do
            if not on_route[node] and node.parent and on_route[node.parent] then queue[#queue + 1] = node end
        end
        for _, node in ipairs(X.all_nodes or {}) do
            if not on_route[node] and node.parent and not on_route[node.parent] then queue[#queue + 1] = node end
        end
        local tried = 0
        for _, node in ipairs(queue) do
            if tried >= o.dead_end_states or X.spent_all then
                X.dead_end_budget_spent = true
                break
            end
            if winnable[node.parent.key] ~= false then
                tried = tried + 1
                local a = node.parent
                while a and not index_of[a] do a = a.parent end
                local ok, any_end = can_win_from(node, route_steps, a and (index_of[a] + 1) or 2, winnable)
                if ok == false then
                    -- (A dead end is said only once a search with nothing kept from before (no outcome, choice, move
                    -- or puzzle known from other states) finds no way on either.)
                    local kept = { X.results, X.choices, X.moves, X.puzzle_fails, X.solutions, X.outcomes, X.puzzle_memo }
                    X.results, X.choices, X.moves, X.puzzle_fails, X.solutions, X.outcomes, X.puzzle_memo = {}, {}, {}, {}, {}, {}, {}
                    local fresh = {}
                    for kk, v in pairs(winnable) do if v == true then fresh[kk] = true end end
                    fresh[node.key] = nil
                    ok, any_end = can_win_from(node, route_steps, a and (index_of[a] + 1) or 2, fresh)
                    X.results, X.choices, X.moves, X.puzzle_fails, X.solutions = kept[1], kept[2], kept[3], kept[4], kept[5]
                    X.outcomes, X.puzzle_memo = kept[6], kept[7]
                    winnable[node.key] = ok
                    X.rechecked = (X.rechecked or 0) + 1
                    if ok ~= false then
                        -- (The fresh search found a way the first did not: something reused was wrong. Counted, so
                        -- that it is seen.)
                        X.recheck_disagreed = (X.recheck_disagreed or 0) + 1
                        X.disagreements = X.disagreements or {}
                        X.disagreements[#X.disagreements + 1] = { at = node.at, step = node.step and table.concat(node.step, " then ") or "?" }
                    end
                end
                if ok == false then
                    X.problems[#X.problems + 1] = { kind = any_end and "doomed" or "dead end", at = node.at,
                        step = node.step and table.concat(node.step, " then ") or "?", route = route_of(node),
                        why = any_end and "after this step only a loss can follow" or "after this step no ending can be reached" }
                end
            end
        end
        X.dead_ends_tried = tried
    end
    V.phase("done")
    R.options = X.saved_options
end

-- ── the report ──────────────────────────────────────────────────────────────
local function json(v, out)
    local t = type(v)
    if t == "table" then
        local n, count = #v, 0
        for _ in pairs(v) do count = count + 1 end
        if count == 0 then
            out[#out + 1] = (getmetatable(v) == V.OBJECT) and "{}" or "[]"
        elseif n > 0 and count == n then
            out[#out + 1] = "["
            for i = 1, n do
                if i > 1 then out[#out + 1] = "," end
                json(v[i], out)
            end
            out[#out + 1] = "]"
        else
            local keys = {}
            for k in pairs(v) do keys[#keys + 1] = tostring(k) end
            table.sort(keys)
            out[#out + 1] = "{"
            for i, k in ipairs(keys) do
                if i > 1 then out[#out + 1] = "," end
                json(k, out)
                out[#out + 1] = ":"
                local x = v[k]
                if x == nil then x = v[tonumber(k)] end
                json(x, out)
            end
            out[#out + 1] = "}"
        end
    elseif t == "string" then
        out[#out + 1] = '"' .. v:gsub('[%c"\\]', function(c)
            if c == '"' then return '\\"' elseif c == "\\" then return "\\\\" elseif c == "\n" then return "\\n" end
            return string.format("\\u%04x", c:byte())
        end) .. '"'
    elseif t == "number" then
        out[#out + 1] = (v == math.floor(v)) and string.format("%d", v) or tostring(v)
    elseif t == "boolean" then
        out[#out + 1] = tostring(v)
    else
        out[#out + 1] = "null"
    end
end
V.OBJECT = {}
function V.json(v)
    local out = {}
    json(v, out)
    return table.concat(out)
end

function V.report()
    local x = X
    local r = { game = R.manifest.id, title = R.manifest.title, level = x.level, frame = x.opts.frame,
        winnable = x.route_lines ~= nil, phase = x.phase, mode = x.opts.goal == "puzzles" and "puzzles" or x.opts.mode or "game" }
    if x.route_lines then
        r.route = { commands = #x.route_lines, actions = actions_in(x.route_lines),
            found_actions = x.found_lines and actions_in(x.found_lines) or nil, ending = x.route_ending, steps = {} }
        local upto = 0
        for _, st in ipairs(x.route_steps or {}) do
            upto = upto + #(st.lines or {})
            r.route.steps[#r.route.steps + 1] = { at = st.at, step = st.step and table.concat(st.step, " then ") or "", upto = upto,
                actions = actions_in(st.lines or {}) }
        end
        r.route.lines = x.route_lines
    end
    if not r.winnable and x.furthest then
        -- (Where the search got furthest: the state with the most set, and the last steps that led there.)
        local steps = steps_of(x.furthest)
        local last = {}
        for i = math.max(2, #steps - 11), #steps do last[#last + 1] = { at = steps[i].at, step = table.concat(steps[i].step or {}, " then ") } end
        r.furthest = { at = place_of(x.furthest.snap.S), atoms = x.furthest_atoms, actions = actions_in(route_of(x.furthest)),
            steps = last, route = route_of(x.furthest) }
    end
    r.endings = {}
    for _, e in ipairs(x.ending_list) do r.endings[#r.endings + 1] = { kind = e.kind, text = e.text, actions = actions_in(e.route) } end
    r.problems = {}
    for _, pr in ipairs(x.problems) do
        r.problems[#r.problems + 1] = { kind = pr.kind, at = pr.at, step = pr.step, why = pr.why, actions = actions_in(pr.route or {}),
            route = pr.route }
    end
    r.puzzles = {}
    for _, e in ipairs(x.puzzle_list) do
        r.puzzles[#r.puzzles + 1] = { id = e.id, kind = e.kind, scene = e.scene, solved = e.solved == true, how = e.how,
            steps = e.steps and actions_in(e.steps) or nil, why = (not e.solved) and e.why or nil, proven = (not e.solved) and e.proven or nil,
            judged = x.judged and x.judged[e.id] and x.judged[e.id].said or nil }
        if not e.solved and e.closes_itself and e.nothing_to_solve then
            r.puzzles[#r.puzzles].how, r.puzzles[#r.puzzles].why = "closes by itself as time passes", nil
        elseif not e.solved and e.nothing_to_solve and not e.closes_itself then
            r.puzzles[#r.puzzles].how, r.puzzles[#r.puzzles].why = "nothing to solve: it is looked at and left", nil
        elseif not e.solved and e.opens_others and e.ever_proven then
            -- (A menu of puzzles, a casebook say: searched to its end at least once, nothing in it solves it, but it
            -- opens others.)
            r.puzzles[#r.puzzles].how, r.puzzles[#r.puzzles].why = "a way to other puzzles: it opens them and is left", nil
        elseif not e.solved then
            r.problems[#r.problems + 1] = { kind = "unsolved puzzle", puzzle = e.id, at = e.scene, why = e.why or "not solved" }
        end
    end
    r.errors = {}
    for _, e in ipairs(x.error_list) do
        r.errors[#r.errors + 1] = { text = e.text, at = e.at }
        r.problems[#r.problems + 1] = { kind = "script error", at = e.at, why = e.text }
    end
    r.unreached = unreached()
    r.trace = x.trace
    r.etrace = x.etrace
    r.okeys = x.okeys
    r.ftrace = x.ftrace
    r.ctrace = x.ctrace
    r.rtrace = x.rtrace
    r.audit = x.audit
    r.rechecks = { checked = x.rechecked or 0, disagreed = x.recheck_disagreed or 0, disagreements = x.disagreements or {} }
    r.stats = { recheck_disagreed = x.recheck_disagreed or 0, rechecked = x.rechecked or 0, ready_failed = x.ready_failed or 0, heavy = x.heavy, spent = x.spent, reused = x.reused or 0, states = x.expanded, explored = x.explored, commands = x.commands, frames = x.frames, episodes = x.episodes,
        shortened = x.shortened or 0, dead_ends_tried = x.dead_ends_tried or 0,
        find_budget_spent = x.find_budget_spent or false, explore_budget_spent = x.explore_budget_spent or false,
        dead_end_budget_spent = x.dead_end_budget_spent or false, commands_spent = x.spent_all or false }
    if x.opts.mode == "puzzle" or x.opts.goal == "puzzles" then
        r.winnable = nil
        if x.puzzle_missing then r.problems[#r.problems + 1] = { kind = "unsolved puzzle", why = "no puzzle opens from the start" } end
    elseif not r.winnable then
        r.problems[#r.problems + 1] = { kind = "not winnable", why = x.find_budget_spent and
            ("no win found in " .. x.opts.find_states .. " states") or "every state the search reached was tried: none wins" }
    end
    return r
end

-- The route as a script for krolneo.
function V.route_text()
    local x = X
    if x and x.opts.mode == "puzzle" and x.puzzle_lines then
        return "# A puzzle solved by the solver (krolneo --solve mode=puzzle).\n" .. table.concat(x.puzzle_lines, "\n") .. "\n"
    end
    if not x or not x.route_lines then return "" end
    local out = { "# Part of the Krolmeister Project (2019-2026).",
        "# A route found by the solver (krolneo --solve): " .. tostring(R.manifest.title) .. ", " .. actions_in(x.route_lines) .. " actions.",
        "# Played back: krolneo GAME --script THIS --frame " .. x.opts.frame }
    local steps = x.route_steps or {}
    local at = 1
    for i, st in ipairs(steps) do
        local n = #(st.lines or {})
        if i > 1 and st.at then out[#out + 1] = "# " .. st.at .. ": " .. table.concat(st.step or {}, " then ") end
        for j = 1, n do
            out[#out + 1] = x.route_lines[at]
            at = at + 1
        end
    end
    while at <= #x.route_lines do
        out[#out + 1] = x.route_lines[at]
        at = at + 1
    end
    out[#out + 1] = "expect said " .. (x.route_ending and x.route_ending.kind == "win" and "won:" or "lost:")
    return table.concat(out, "\n") .. "\n"
end

-- ── the steps a host takes: begin, step until done, then the report and the route ──
-- The solver plays a new game of its own: between its steps the game that was going on (the editor's player's) is
-- put back as it was, so that it goes on untouched; the solver's game is put back as each step begins.
local WORLD = { "talk", "puzzle", "captions", "caption", "panel", "ending", "pending", "checkpoint", "clock_carry", "bar_first",
    "journal_news", "music_now", "next_effect", "choosing", "targets", "release_taken", "error_text", "error_left", "options",
    "hovered_key", "current_view", "input", "reading", "reading_from", "overlay", "credits_now", "notices", "toasts",
    "notebook_selected", "notebook_message", "notebook_page", "journal_tab", "journal_page" }
local function world_now()
    local w = { S = S, r = {} }
    for _, k in ipairs(WORLD) do w.r[k] = R[k] end
    w.krng = R.kit and R.kit.random_state and R.kit.random_state()
    w.hrng = host.random_state and host.random_state()
    w.beside = beside_now()
    return w
end
local function world_back(w)
    S = w.S
    for _, k in ipairs(WORLD) do R[k] = w.r[k] end
    if R.kit and R.kit.random_state then R.kit.random_state(w.krng or false) end
    if w.hrng and host.random_state then host.random_state(w.hrng) end
    for name, b in pairs(V.beside) do b.set(w.beside and w.beside[name]) end
end
-- (The authoring link's own reports are kept out of the solver's game.)
local function link_quiet(on)
    local A = R.author
    if not A then return end
    if on then
        V.link_was, A.on = A.on, false
    elseif V.link_was ~= nil then
        A.on, V.link_was = V.link_was, nil
    end
end

local base_frame = neo_frame
function V.begin(opts)
    X = new_session(opts)
    V.session = X
    V.co = coroutine.create(function()
        -- (A new game, its chance from the manifest's seed, whatever the game going on had used.)
        R.new_game()
        if host.random_state then host.random_state(tostring(R.manifest.seed or 1)) end
        if R.kit and R.kit.random_state then R.kit.random_state(false) end
        V.quiet(true)
        main()
        V.quiet(false)
    end)
    X.world = nil
    return "begun"
end

-- Runs the solver on until it pauses; "running PHASE ..." while it goes on, "done" once it is finished.
function V.step()
    if not V.co then return "not begun" end
    if coroutine.status(V.co) == "dead" then return X.failed and ("failed: " .. X.failed) or "done" end
    local live = world_now()
    if X.world then world_back(X.world) end
    link_quiet(true)
    V.quiet(true)
    local frame = neo_frame
    neo_frame = base_frame
    local ok, why = coroutine.resume(V.co)
    neo_frame = frame
    V.quiet(false)
    link_quiet(false)
    X.world = world_now()
    world_back(live)
    if not ok then
        X.failed = tostring(why)
        return "failed: " .. X.failed
    end
    if coroutine.status(V.co) == "dead" then return X.failed and ("failed: " .. X.failed) or "done" end
    return string.format("running %s: %d states (furthest %d set at %s), %d explored, %d commands, %d endings%s", X.phase, X.expanded,
        X.furthest_atoms or 0, X.furthest and place_of(X.furthest.snap.S) or "-", X.explored or 0, X.commands, #X.ending_list,
        X.puzzle_now and (", searching puzzle " .. X.puzzle_now) or "")
end

-- Options from words "name=value" (numbers and true/false read as such; option.NAME=VALUE a player's option).
local function option_value(v)
    if v == "true" then return true elseif v == "false" then return false elseif tonumber(v) then return tonumber(v) end
    return v
end
function V.options_from(list)
    local o = {}
    for _, w in ipairs(list) do
        local k, v = tostring(w):match("^([%w_%.]+)=(.*)$")
        if k then
            local opt = k:match("^option%.(.+)$")
            if opt then
                o.options = o.options or {}
                o.options[opt] = option_value(v)
            else
                o[k] = option_value(v)
            end
        end
    end
    return o
end

-- ── a route played where the player sees it ─────────────────────────────────
-- R.solver.watch(lines, opts): a new game, then the route's commands given as the player's own input, frame by frame
-- as the game runs (opts.fast: frames of the route a frame of the game's; opts.upto: only the first so many lines,
-- after which the player plays on from there). Each frame of the route is one frame of the game, at the route's frame
-- length, so the game plays as it did when the route was found.
function V.watch(lines, opts)
    opts = opts or {}
    local session = new_session({ frame = tonumber(opts.frame) or V.defaults.frame, options = opts.options })
    local upto = tonumber(opts.upto) or #lines
    session.driving = true
    local co = coroutine.create(function()
        for i = 1, math.min(upto, #lines) do
            session.line = i
            V.command(lines[i])
        end
    end)
    R.new_game()
    if host.random_state then host.random_state(tostring(R.manifest.seed or 1)) end
    if R.kit and R.kit.random_state then R.kit.random_state(false) end
    if type(opts.options) == "table" then
        local o = {}
        for k, v in pairs(R.options or {}) do o[k] = v end
        for k, v in pairs(opts.options) do o[k] = v end
        R.options = o
    end
    IN.x, IN.y, IN.down, IN.right = -1, -1, false, false
    IN.pq, IN.rq, IN.rpq, IN.rrq, IN.wheel = false, false, false, false, 0
    IN.keys, IN.keys_up, IN.held, IN.repeats, IN.typed = {}, {}, {}, {}, ""
    if not V.watch_on then
        local outer = neo_frame
        neo_frame = function(input) return V.watched_frame(input, outer) end
        V.watch_on = true
    end
    V.watching = { co = co, session = session, fast = math.max(1, tonumber(opts.fast) or 1), total = math.min(upto, #lines) }
    return true
end
function V.watch_stop() V.watching = nil end
function V.watch_state()
    local w = V.watching
    if not w then return { watching = false } end
    return { watching = true, line = w.session.line or 0, lines = w.total }
end

-- (While a route is watched, each of the game's frames is one of the route's: its input the route's, not the player's.)
local function watched_frame(input, inner)
    local w = V.watching
    if not w then return inner(input) end
    local before = X
    X = w.session
    for _ = 1, w.fast do
        local given
        while coroutine.status(w.co) ~= "dead" do
            local ok, got = coroutine.resume(w.co)
            if not ok then
                R.log("the route stopped: " .. tostring(got))
                break
            end
            if type(got) == "table" then
                given = got
                break
            end
        end
        if not given then
            V.watching = nil
            break
        end
        inner(given)
    end
    X = before
end
V.watched_frame = watched_frame

-- The test tool's words (runtime/90's neo_test): "solve begin [name=value ...]", "solve step", "solve report",
-- "solve route"; and for looking into a state by hand, "solve atoms" (what it has set), "solve choices" (the
-- interactions offered where the player stands) and "solve read" (what finding those choices reads, and its values).
function V.call(word, ...)
    if word == "begin" then return V.begin(V.options_from({ ... })) end
    if word == "step" then return V.step() end
    if word == "report" then return X and V.json(V.report()) or "{}" end
    if word == "route" then return V.route_text() end
    if word == "atoms" then return table.concat(atoms_of(plain_S()), " ") end
    if word == "key" then
        -- (What tells the state now apart, written out: for comparing two states by hand.)
        X = X or new_session({})
        return key_of(plain_S())
    end
    if word == "expand" then
        -- (The interactions from the state now, each with what it comes to: for looking into a search by hand.)
        X = new_session({})
        V.quiet(true)
        local sn = snap()
        local places, outs = V.expand(sn)
        local lines = { #places .. " places" }
        for _, pl in ipairs(places) do lines[#lines + 1] = "  place " .. pl.place .. (pl.failed and " (not reached)" or "") end
        for _, o in ipairs(outs) do
            lines[#lines + 1] = table.concat(o.step or {}, " | ") .. " -> " .. tostring(o.status) .. (o.ending and (" " .. o.ending.kind) or "") ..
                " at " .. place_of(o.snap.S)
        end
        restore(sn)
        V.quiet(false)
        return table.concat(lines, "\n")
    end
    if word == "canwin" then
        -- (A search from the state now for a win, as the dead-end check makes it: its steps, for looking into one.
        -- Words after the budget are settings, as "name=value".)
        local rest = { ... }
        table.remove(rest, 1)
        X = new_session(V.options_from(rest))
        V.quiet(true)
        local sn = snap()
        local h, seen, n, lines = {}, { [key_of(sn.S)] = true }, 0, {}
        V.heap_push(h, { snap = sn, depth = 0 }, 0)
        local result = "closed"
        while true do
            local node = V.heap_pop(h)
            if not node then break end
            n = n + 1
            if n > (tonumber((...)) or 300) then result = "budget" break end
            local _, outs = V.expand(node.snap)
            for _, o in ipairs(outs) do
                if #lines < 200 then lines[#lines + 1] = string.rep(" ", node.depth) .. table.concat(o.step or {}, " | "):sub(1, 60) .. " -> " .. tostring(o.status) .. (o.ending and (" " .. o.ending.kind) or "") .. " " .. place_of(o.snap.S) end
                if o.ending and o.ending.kind == "win" then result = "win" end
                if not seen[o.key] and o.status == "quiet" then
                    seen[o.key] = true
                    V.heap_push(h, { snap = o.snap, depth = node.depth + 1 }, -#atoms_of(o.snap.S))
                end
            end
            if result == "win" then break end
        end
        restore(sn)
        V.quiet(false)
        return result .. " after " .. n .. "\n" .. table.concat(lines, "\n")
    end
    if word == "read" then
        X = X or new_session({})
        V.quiet(true)
        local rec = {}
        REC = rec
        local _ = choices_here(R.targets)
        REC = nil
        local out = {}
        for k in pairs(rec) do out[#out + 1] = k .. "=" .. tostring(read_value(k, plain_S())) end
        table.sort(out)
        V.quiet(false)
        return table.concat(out, " ")
    end
    if word == "choices" then
        local out = {}
        for _, c in ipairs(choices_here(R.targets)) do out[#out + 1] = table.concat(c, " | ") end
        return table.concat(out, "\n")
    end
    return "unknown: solve " .. tostring(word)
end


-- The authoring link's command "solve" (runtime/50): action "begin" (options: a table of the settings), "step" (steps:
-- how many), "report", "route", "watch" (lines, upto, fast, options), "watch_stop", "watch_state".
if R.author and R.author.commands then
    R.author.commands.solve = function(cmd)
        local a = cmd.action
        if a == "begin" then
            local o = {}
            for k, v in pairs(type(cmd.options) == "table" and cmd.options or {}) do o[k] = v end
            o.yield_every = tonumber(o.yield_every) or 60
            return { status = V.begin(o) }
        elseif a == "step" then
            local status = "not begun"
            for _ = 1, math.max(1, tonumber(cmd.steps) or 1) do
                status = V.step()
                if status:sub(1, 7) ~= "running" then break end
            end
            return { status = status, done = status == "done", phase = X and X.phase, states = X and X.expanded }
        elseif a == "report" then
            return { report = X and V.json(V.report()) or "{}" }
        elseif a == "route" then
            return { route = V.route_text(), lines = X and X.route_lines and V.json(X.route_lines) or "[]" }
        elseif a == "watch" then
            local lines = {}
            for _, l in ipairs(type(cmd.lines) == "table" and cmd.lines or {}) do lines[#lines + 1] = tostring(l) end
            if #lines == 0 and X and X.route_lines then lines = X.route_lines end
            V.watch(lines, cmd)
            return V.watch_state()
        elseif a == "watch_stop" then
            V.watch_stop()
            return V.watch_state()
        elseif a == "watch_state" then
            return V.watch_state()
        end
        return nil, "solve needs an action: begin, step, report, route, watch, watch_stop or watch_state"
    end
end
end
