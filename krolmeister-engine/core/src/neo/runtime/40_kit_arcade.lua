-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: the arcade stage (actors, collisions, lives, score) ─────────────
-- The structure kind `arcade`: a stage of actors (parts that move), moved by keys, the pointer, a path or a rule,
-- made by spawners, meeting each other (and any other part) in hits that are events; with a score, lives and rounds.
--   { kind = "arcade", id ("stage": its readouts are STAGE:score, STAGE:lives, STAGE:round, STAGE:time),
--     bounds = {x, y, w, h} (the stage's edges; default the puzzle's area), speed (a factor on every speed),
--     actors = { { id, x, y (top left), w, h, shape = "box" | "circle", control, velocity = {x, y}, speed, at_edge,
--                  player, ...the control's options, and any part field (color, label, looks, kind, groups, takes) } },
--     spawners = { { id, actor (what each one is), at, order, every_ms, jitter_ms, first_ms, chance, max_alive,
--                    total, speed, aim, spread, spawn_on, life_ms } },
--     hits = { { a = SEL, b = SEL, remove, bounce, block, deflect, score, lives, steps, outcome, cooldown_ms } },
--     events = { { event, part = SEL, score, lives, remove, steps, outcome } },
--     lives (0: not counted), invulnerable_ms, out_of_lives (an outcome), on_life_lost, score_var,
--     rounds = { { goals, score, time_ms, cleared, speed, spawners = { ID = changes }, steps } }, after_rounds,
--     hud = { "score", "lives", "round", "time" } }
-- Controls: "none" (its velocity), "key" (keys = { KEY = "up"|"down"|"left"|"right"|EVENT }, key_mode "step" (step
-- points a press, again every hold_ms while held) or "push" (speed for key_ms a press, kept while held)), "pointer"
-- (follow "xy"|"x"|"y", speed (0: at once), only_down), "path" (path = { {x, y, ms} }, or route = { {x, y} } at speed; loop "loop"|"pingpong"|"once"), "rule"
-- (rule "straight"|"wander"|"chase"|"flee", target (a part, "pointer", or a selector: the nearest), radius (0: any
-- distance), otherwise "stop"|"wander"|"keep", turn_ms), "runner" (placed by a mover runner).
-- An actor's values x and y are its top left in whole points. Hits raise `hit` and `hit_end` on both parts
-- ({ with }); the score raises `scored`, a life lost `life_lost`, a round begun `round`, an actor leaving `out`.
do
local K = R.kit

for _, e in ipairs({ "hit", "hit_end", "scored", "life_lost", "round", "out", "spawned", "removed", "arrived", "finished" }) do
    K.add_event(e)
end

local TEXTS = { stage_score = "Score {score}", stage_lives = "Lives {lives}", stage_round = "Round {round}",
    stage_time = "{time}" }
local function text(key, fill)
    local texts = R.manifest.texts
    local s = (type(texts) == "table" and texts[key]) or TEXTS[key] or key
    for k, v in pairs(fill or {}) do s = s:gsub("{" .. k .. "}", (tostring(v):gsub("%%", "%%%%"))) end
    return s
end

local function num(v, d) return type(v) == "number" and v or d end
local function round(v) return math.floor(v + 0.5) end
local function pair(t, dx, dy)
    if type(t) ~= "table" then return dx, dy end
    return num(t[1] or t.x, dx), num(t[2] or t.y, dy)
end

-- The fields of an actor that are the stage's, not the part's.
local ACTOR_KEYS = { x = true, y = true, w = true, h = true, r = true, control = true, velocity = true, speed = true,
    at_edge = true, player = true, keys = true, key_mode = true, step = true, key_ms = true, follow = true,
    only_down = true, path = true, route = true, loop = true, rule = true, target = true, radius = true,
    otherwise = true, turn_ms = true, axis = true, hold_ms = true }

local DIRS = { up = { 0, -1 }, down = { 0, 1 }, left = { -1, 0 }, right = { 1, 0 } }
local key_code = R.key_code
local DEFAULT_KEYS = { left = "left", right = "right", up = "up", down = "down" }

-- ── the stages of an open puzzle ────────────────────────────────────────────
-- p.kit.arcade: list (stages in order), by_id, of_spec, actor (an actor's id to its stage).
local function A(p) return p.kit and p.kit.arcade end

local function stage_of(p, sid)
    local a = A(p)
    if not a then return nil end
    if sid == nil then return a.list[1] end
    return a.by_id[sid]
end

local function bounds_of(st)
    local ar = R.area
    local b = st.spec.bounds
    if type(b) == "table" then
        return num(b[1] or b.x, 0), num(b[2] or b.y, 0), num(b[3] or b.w, ar.w), num(b[4] or b.h, ar.h)
    end
    return 0, 0, ar.w, ar.h
end

local function speed_of(st) return num(st.spec.speed, 1) * num(st.round_speed, 1) end

local function write_xy(p, a)
    K.set(p, a.id, "x", round(a.x))
    K.set(p, a.id, "y", round(a.y))
end

-- An actor made from its definition (a copy; the definition's layout's x, y, w and h for it taken as where it starts).
local function new_actor(p, st, def, id, spawned)
    local layout = type(p.def.layout) == "table" and p.def.layout or {}
    local x, y, w, h = num(def.x, 0), num(def.y, 0), num(def.w, def.r and 2 * def.r or 40), num(def.h, def.r and 2 * def.r or 40)
    local family = tostring(id):match("^([^:]+):")
    for _, f in ipairs({ family and layout[family .. ":*"] or false, layout[id] or false }) do
        if type(f) == "table" and not spawned then x, y = num(f.x, x), num(f.y, y) end
        if type(f) == "table" then w, h = num(f.w, w), num(f.h, h) end
    end
    local vx, vy = pair(def.velocity, 0, 0)
    local a = { id = id, def = def, x = x, y = y, w = w, h = h, vx = vx, vy = vy, home = { x = x, y = y, vx = vx, vy = vy },
        control = def.control or "none", spawned = spawned, age = 0, leg = 1, t = 0, turn = 0, push = 0,
        at_edge = def.at_edge or (spawned and "leave" or "stop") }
    if a.control == "path" and type(def.path) == "table" and def.path[1] and not def.route then
        a.x, a.y = pair(def.path[1], a.x, a.y)
    end
    st.actors[#st.actors + 1] = a
    st.by[id] = a
    A(p).actor[id] = st
    if a.control ~= "runner" then write_xy(p, a) end
    return a
end

local function remove_actor(p, st, a, why)
    if not a or a.gone then return end
    a.gone = true
    st.by[a.id] = nil
    for i, x in ipairs(st.actors) do
        if x == a then table.remove(st.actors, i) break end
    end
    A(p).actor[a.id] = nil
    A(p).gone[a.id] = true
    if a.spawner then
        local sp = st.spawner_by[a.spawner]
        if sp then sp.alive = sp.alive - 1 end
    end
    K.emit(p, "removed", a.id, { stage = st.id, why = why })
    if why == "left" then K.emit(p, "out", a.id, { stage = st.id }) end
    if a.spawned then p.state.parts[a.id] = nil end
end

-- ── score, lives and rounds ─────────────────────────────────────────────────
local function show_counts(p, st)
    K.set(p, st.id .. ":score", "value", st.score)
    K.set(p, st.id .. ":lives", "value", st.lives)
    K.set(p, st.id .. ":round", "value", st.round)
    if type(st.spec.score_var) == "string" then S.vars[st.spec.score_var] = st.score end
end

local function add_score(p, st, n, by)
    n = num(n, 0)
    if n == 0 then return end
    st.score = st.score + n
    show_counts(p, st)
    K.emit(p, "scored", by, { stage = st.id, score = st.score, by = n })
end

local function players(st)
    local out = {}
    for _, a in ipairs(st.actors) do if a.def.player then out[#out + 1] = a end end
    return out
end

local function add_lives(p, st, n, by)
    n = num(n, 0)
    if n == 0 then return end
    if n < 0 and p.clock < st.safe_until then return end
    st.lives = math.max(0, st.lives + n)
    show_counts(p, st)
    if n > 0 then return end
    st.safe_until = p.clock + num(st.spec.invulnerable_ms, 1000)
    K.emit(p, "life_lost", by, { stage = st.id, lives = st.lives })
    if R.puzzle ~= p then return end
    if st.spec.on_life_lost == "reset_players" then
        for _, a in ipairs(players(st)) do
            a.x, a.y, a.vx, a.vy = a.home.x, a.home.y, a.home.vx, a.home.vy
            if a.control ~= "runner" then write_xy(p, a) end
        end
    end
    if num(st.spec.lives, 0) > 0 and st.lives <= 0 then
        K.run_outcome(p, st.spec.out_of_lives == nil and "lose" or st.spec.out_of_lives)
    end
end

local apply_round

local function next_round(p, st)
    local rounds = type(st.spec.rounds) == "table" and st.spec.rounds or {}
    if st.round >= #rounds then
        st.done = true
        K.run_outcome(p, st.spec.after_rounds == nil and "solve" or st.spec.after_rounds)
        return
    end
    apply_round(p, st, st.round + 1)
end

-- A round's goals as predicates: its own `goals`, and its shorthands (score, time_ms, cleared).
local function round_goals(st, r)
    local out = {}
    if type(r.goals) == "table" then
        if r.goals.kind then out[#out + 1] = r.goals else for _, g in ipairs(r.goals) do out[#out + 1] = g end end
    end
    if r.score then out[#out + 1] = { kind = "score", at_least = r.score, stage = st.id } end
    if r.time_ms then out[#out + 1] = { kind = "survive", for_ms = r.time_ms, stage = st.id, of = "round" } end
    if r.cleared then out[#out + 1] = { kind = "cleared", parts = r.cleared } end
    return out
end

-- ── spawners ────────────────────────────────────────────────────────────────
local function make_spawner(spec, i)
    local sp = { spec = {}, id = spec.id or ("spawn" .. i), made = 0, alive = 0, next_at = 1 }
    for k, v in pairs(spec) do sp.spec[k] = v end
    sp.clock = num(spec.first_ms, num(spec.every_ms, 1000))
    return sp
end

local function middle_of(p, id)
    local st = A(p) and A(p).actor[id]
    local a = st and st.by[id]
    if a then return a.x + a.w / 2, a.y + a.h / 2 end
    local part = K.part(p, id)
    if part and not part.hidden then return part.x + (part.w or 0) / 2, part.y + (part.h or 0) / 2 end
    return nil
end

local function random_between(v, d)
    if type(v) == "table" then
        local lo, hi = num(v[1] or v.min, d), num(v[2] or v.max, d)
        return lo + (hi - lo) * K.random()
    end
    return num(v, d)
end

-- One made by a spawner, at a point given (its middle) or where the spawner's `at` says.
local function spawn(p, st, sp, mx, my)
    local s = sp.spec
    local tpl = type(s.actor) == "table" and s.actor or {}
    local w, h = num(tpl.w, tpl.r and 2 * tpl.r or 40), num(tpl.h, tpl.r and 2 * tpl.r or 40)
    local bx, by, bw, bh = bounds_of(st)
    local x, y
    local edge
    if mx then
        x, y = mx - w / 2, my - h / 2
    else
        local at = s.at
        if type(at) == "string" then
            edge = at:match("^edge:(.+)$")
            if edge == "any" then edge = ({ "top", "bottom", "left", "right" })[K.random(4)] end
            if edge == "top" then x, y = bx + K.random() * math.max(0, bw - w), by - h
            elseif edge == "bottom" then x, y = bx + K.random() * math.max(0, bw - w), by + bh
            elseif edge == "left" then x, y = bx - w, by + K.random() * math.max(0, bh - h)
            elseif edge == "right" then x, y = bx + bw, by + K.random() * math.max(0, bh - h)
            else
                local cx, cy = middle_of(p, at)
                if not cx then return nil end
                x, y = cx - w / 2, cy - h / 2
            end
        elseif type(at) == "table" and #at > 0 then
            local i
            if s.order == "cycle" then
                i = sp.next_at
                sp.next_at = i % #at + 1
            else
                i = K.random(#at)
            end
            local pl = at[i]
            if type(pl) == "table" then
                x, y = pair(pl, 0, 0)
            else
                local cx, cy = middle_of(p, pl)
                if not cx then return nil end
                x, y = cx - w / 2, cy - h / 2
            end
        else
            x, y = bx, by
        end
    end
    sp.made = sp.made + 1
    local def = {}
    for k, v in pairs(tpl) do def[k] = v end
    def.x, def.y, def.w, def.h = x, y, w, h
    local speed = random_between(s.speed, nil)
    if speed then
        local dx, dy
        local aim = s.aim
        if type(aim) == "table" then dx, dy = pair(aim, 0, 1)
        elseif type(aim) == "string" and aim:match("^at:") then
            local tx, ty = middle_of(p, aim:sub(4))
            if tx then dx, dy = tx - (x + w / 2), ty - (y + h / 2) end
        elseif type(aim) == "string" and DIRS[aim] then dx, dy = DIRS[aim][1], DIRS[aim][2]
        end
        if not dx then
            local across = { top = { 0, 1 }, bottom = { 0, -1 }, left = { 1, 0 }, right = { -1, 0 } }
            local d = across[edge or "top"] or { 0, 1 }
            dx, dy = d[1], d[2]
        end
        local n = math.sqrt(dx * dx + dy * dy)
        if n == 0 then dx, dy, n = 0, 1, 1 end
        local turn = num(s.spread, 0) > 0 and (K.random() * 2 - 1) * s.spread * math.pi / 180 or 0
        local c, sn = math.cos(turn), math.sin(turn)
        dx, dy = (dx * c - dy * sn) / n, (dx * sn + dy * c) / n
        def.velocity = { dx * speed, dy * speed }
    end
    local a = new_actor(p, st, def, sp.id .. ":" .. sp.made, true)
    a.spawner = sp.id
    a.life_ms = s.life_ms
    sp.alive = sp.alive + 1
    K.emit(p, "spawned", a.id, { stage = st.id, spawner = sp.id })
    return a.id
end

local function tick_spawner(p, st, sp, ms)
    local s = sp.spec
    if s.spawn_on ~= nil and not s.every then return end
    if s.total and sp.made >= s.total then
        if sp.alive <= 0 and not sp.finished then
            sp.finished = true
            K.emit(p, "finished", nil, { stage = st.id, spawner = sp.id })
        end
        return
    end
    sp.clock = sp.clock - ms
    if sp.clock > 0 then return end
    sp.clock = sp.clock + num(s.every_ms, 1000) + (num(s.jitter_ms, 0) > 0 and K.random(0, s.jitter_ms) or 0)
    if num(s.chance, 1) < 1 and K.random() >= s.chance then return end
    if s.max_alive and sp.alive >= s.max_alive then return end
    spawn(p, st, sp)
end

-- ── a stage ─────────────────────────────────────────────────────────────────
local function when_list(w)
    if type(w) ~= "table" then return {} end
    if w.event then return { w } end
    return w
end

-- Whether a selector names a part, an actor made this frame (not yet drawn) among them.
local function names(p, sel, id)
    if sel == nil or id == nil then return false end
    if type(sel) == "table" then
        for _, s in ipairs(sel) do if names(p, s, id) then return true end end
        return false
    end
    sel = tostring(sel)
    if sel == id then return true end
    local st = A(p) and A(p).actor[id]
    local a = st and st.by[id]
    if a then
        local family = sel:match("^(.-):%*$")
        if family then return id:sub(1, #family + 1) == family .. ":" end
        local g = sel:match("^group:(.+)$")
        if g then
            for _, x in ipairs(type(a.def.groups) == "table" and a.def.groups or {}) do if x == g then return true end end
            return false
        end
        local k = sel:match("^kind:(.+)$")
        if k then
            local v = K.get(p, id, "kind")
            if v == nil then v = a.def.kind end
            return tostring(v) == k
        end
    end
    return K.matches(p, sel, id) and true or false
end

-- Steps run for a hit or an event: "$a", "$b" and "$part" stand for the parts.
local function steps_for(steps, a, b)
    if type(steps) ~= "table" then return nil end
    local list = steps[1] == nil and { steps } or steps
    local out = {}
    for i, s in ipairs(list) do
        local t = {}
        for k, v in pairs(s) do
            if v == "$a" or v == "$part" then t[k] = a elseif v == "$b" then t[k] = b else t[k] = v end
        end
        if t.part == nil and (t.set or t.add or t.emit) then t.part = a end
        out[i] = t
    end
    return out
end

local function remove_part(p, id)
    local st = A(p).actor[id]
    if st then remove_actor(p, st, st.by[id], "hit") return end
    if K.run_step then K.run_step(p, { hide = id }) end
end

local function make_stage(p, spec, sid)
    local st = { id = sid, spec = spec, actors = {}, by = {}, spawners = {}, spawner_by = {}, score = num(spec.score, 0),
        lives = num(spec.lives, 0), round = 0, time = 0, round_time = 0, safe_until = -1, touching = {}, last_hit = {},
        round_speed = 1 }
    A(p).list[#A(p).list + 1] = st
    A(p).by_id[sid] = st
    A(p).of_spec[spec] = st
    for i, def in ipairs(type(spec.actors) == "table" and spec.actors or {}) do
        if type(def) == "table" then new_actor(p, st, def, def.id or ("actor:" .. i), false) end
    end
    for i, s in ipairs(type(spec.spawners) == "table" and spec.spawners or {}) do
        if type(s) == "table" then
            local sp = make_spawner(s, i)
            st.spawners[#st.spawners + 1] = sp
            st.spawner_by[sp.id] = sp
        end
    end
    show_counts(p, st)
    if type(spec.rounds) == "table" and #spec.rounds > 0 then apply_round(p, st, 1) end
    return st
end

apply_round = function(p, st, n)
    local r = st.spec.rounds[n]
    st.round, st.round_time = n, 0
    st.round_speed = num(r.speed, 1)
    for sid, changes in pairs(type(r.spawners) == "table" and r.spawners or {}) do
        local sp = st.spawner_by[sid]
        if sp and type(changes) == "table" then
            for k, v in pairs(changes) do sp.spec[k] = v end
            if changes.total then sp.made, sp.finished = 0, nil end
        end
    end
    if r.lives then st.lives = st.lives + r.lives end
    show_counts(p, st)
    K.emit(p, "round", nil, { stage = st.id, round = n })
    if r.steps and K.run_steps then K.run_steps(p, r.steps) end
end

-- ── moving ──────────────────────────────────────────────────────────────────
local function point_of(p, st, a, target)
    if target == nil then return nil end
    if target == "pointer" then
        local pt = p.pointer
        if pt and pt.inside then return pt.x, pt.y end
        return nil
    end
    local cx, cy = middle_of(p, target)
    if cx then return cx, cy end
    -- (A selector: the nearest of its parts.)
    local best, bx, by
    local mx, my = a.x + a.w / 2, a.y + a.h / 2
    for _, id in ipairs(K.select and K.select(p, target) or {}) do
        if id ~= a.id then
            local x, y = middle_of(p, id)
            if x then
                local d = (x - mx) ^ 2 + (y - my) ^ 2
                if not best or d < best then best, bx, by = d, x, y end
            end
        end
    end
    return bx, by
end

local function set_heading(a, dx, dy, speed)
    local n = math.sqrt(dx * dx + dy * dy)
    if n == 0 then a.vx, a.vy = 0, 0 return end
    a.vx, a.vy = dx / n * speed, dy / n * speed
end

local function wander(a, ms, speed)
    a.turn = a.turn - ms
    if a.turn <= 0 or (a.vx == 0 and a.vy == 0) then
        a.turn = num(a.def.turn_ms, 1000)
        local t = K.random() * 2 * math.pi
        a.vx, a.vy = math.cos(t) * speed, math.sin(t) * speed
    end
end

-- What the keys do this frame to the actors that take keys: a press (or, with `hold_ms`, a key held) steps or
-- pushes; in "push", a key held keeps the push going.
local function keys(p, st)
    if R.caption then return end
    if #((R.input or {}).keys or {}) == 0 and next(R.keys_held) == nil then return end
    for _, a in ipairs(st.actors) do
        if a.control == "key" and not a.gone then
            a.key_at = a.key_at or {}
            local map = type(a.def.keys) == "table" and a.def.keys or DEFAULT_KEYS
            for name, does in pairs(map) do
                local code = key_code(name)
                local d = DIRS[does]
                local push = d and (a.def.key_mode or "step") ~= "step"
                if code and R.key_fires(a.key_at, code, code, p.clock, push and 0 or a.def.hold_ms) then
                    if d then
                        local ax = a.def.axis
                        local dx, dy = (ax == "y") and 0 or d[1], (ax == "x") and 0 or d[2]
                        if not push then
                            a.x, a.y = a.x + dx * num(a.def.step, 20), a.y + dy * num(a.def.step, 20)
                        else
                            a.vx, a.vy = dx * num(a.def.speed, 200), dy * num(a.def.speed, 200)
                            a.push = num(a.def.key_ms, 200)
                        end
                    else
                        K.emit(p, tostring(does), a.id, { key = code })
                    end
                elseif push and R.key_held(code) and a.push > 0 then
                    a.push = math.max(a.push, num(a.def.key_ms, 200))
                end
            end
        end
    end
end

-- Where the actors that are placed (not moved by a velocity) are this frame, and the velocities of the rest.
local function steer(p, st, ms)
    local f = speed_of(st)
    for _, a in ipairs(st.actors) do
        local d = a.def
        local speed = num(d.speed, 100)
        a.age = a.age + ms
        if a.control == "key" and (d.key_mode or "step") ~= "step" then
            a.push = a.push - ms
            if a.push <= 0 then a.vx, a.vy = 0, 0 end
        elseif a.control == "pointer" then
            local pt = p.pointer
            if pt and pt.inside and (not d.only_down or pt.down) then
                local tx, ty = pt.x - a.w / 2, pt.y - a.h / 2
                local follow = d.follow or "xy"
                if follow == "x" then ty = a.y elseif follow == "y" then tx = a.x end
                local dx, dy = K.toward(a.x, a.y, tx, ty, num(d.speed, 0) * f, ms, 0)
                a.x, a.y = a.x + dx, a.y + dy
            end
            a.vx, a.vy = 0, 0
        elseif a.control == "path" then
            if type(d.route) == "table" and #d.route > 0 then
                if a.wait and a.wait > 0 then a.wait = a.wait - ms else
                    local tx, ty = pair(d.route[a.leg], a.x, a.y)
                    local dx, dy = tx - a.x, ty - a.y
                    local n = math.sqrt(dx * dx + dy * dy)
                    local go = speed * f * ms / 1000
                    if n <= go then
                        a.x, a.y = tx, ty
                        local i = a.leg + (a.back and -1 or 1)
                        if i > #d.route then
                            if d.loop == "pingpong" then a.back, i = true, math.max(1, #d.route - 1)
                            elseif d.loop == "once" then
                                i = #d.route
                                if not a.arrived then
                                    a.arrived = true
                                    K.emit(p, "arrived", a.id, { stage = st.id })
                                end
                            else i = 1 end
                        elseif i < 1 then a.back, i = false, math.min(2, #d.route) end
                        a.leg = i
                        a.wait = num(d.wait_ms, 0)
                    else
                        a.x, a.y = a.x + dx / n * go, a.y + dy / n * go
                    end
                end
            elseif type(d.path) == "table" and #d.path > 0 then
                a.t = a.t + ms * f
                local last = d.path[#d.path]
                local total = num(last.ms or last[3], 0)
                local t = a.t
                if t >= total and d.loop == "loop" and total > 0 then t = t % total end
                local px, py = pair(d.path[1], a.x, a.y)
                local pm = num(d.path[1].ms or d.path[1][3], 0)
                a.x, a.y = px, py
                for i = 2, #d.path do
                    local q = d.path[i]
                    local qx, qy = pair(q, px, py)
                    local qm = num(q.ms or q[3], pm)
                    if t <= qm then
                        local span = qm - pm
                        local share = span > 0 and (t - pm) / span or 1
                        a.x, a.y = px + (qx - px) * share, py + (qy - py) * share
                        break
                    end
                    px, py, pm = qx, qy, qm
                    a.x, a.y = qx, qy
                end
                if a.t >= total and d.loop ~= "loop" and not a.arrived then
                    a.arrived = true
                    K.emit(p, "arrived", a.id, { stage = st.id })
                end
            end
            a.vx, a.vy = 0, 0
        elseif a.control == "rule" then
            local rule = d.rule or "straight"
            if rule == "wander" then
                wander(a, ms, speed)
            elseif rule == "chase" or rule == "flee" then
                local tx, ty = point_of(p, st, a, d.target)
                local mx, my = a.x + a.w / 2, a.y + a.h / 2
                local near = tx and (num(d.radius, 0) <= 0 or (tx - mx) ^ 2 + (ty - my) ^ 2 <= d.radius ^ 2)
                if near then
                    if rule == "chase" then set_heading(a, tx - mx, ty - my, speed) else set_heading(a, mx - tx, my - ty, speed) end
                    a.turn = 0
                else
                    local how = d.otherwise or "stop"
                    if how == "wander" then wander(a, ms, speed)
                    elseif how == "stop" then a.vx, a.vy = 0, 0 end
                end
            end
        elseif a.control == "runner" then
            a.x, a.y = num(K.get(p, a.id, "x"), a.x), num(K.get(p, a.id, "y"), a.y)
        end
    end
end

-- An actor kept to the stage's edges as its `at_edge` says; true when it has left.
local function edges(p, st, a)
    local bx, by, bw, bh = bounds_of(st)
    local how = a.at_edge
    if how == "none" then return false end
    if how == "leave" then
        return a.x + a.w < bx or a.y + a.h < by or a.x > bx + bw or a.y > by + bh
    end
    if how == "wrap" then
        if a.x + a.w < bx then a.x = bx + bw elseif a.x > bx + bw then a.x = bx - a.w end
        if a.y + a.h < by then a.y = by + bh elseif a.y > by + bh then a.y = by - a.h end
        return false
    end
    if a.x < bx then a.x = bx if how == "bounce" then a.vx = math.abs(a.vx) else a.vx = 0 end end
    if a.x + a.w > bx + bw then a.x = bx + bw - a.w if how == "bounce" then a.vx = -math.abs(a.vx) else a.vx = 0 end end
    if a.y < by then a.y = by if how == "bounce" then a.vy = math.abs(a.vy) else a.vy = 0 end end
    if a.y + a.h > by + bh then a.y = by + bh - a.h if how == "bounce" then a.vy = -math.abs(a.vy) else a.vy = 0 end end
    return false
end

-- ── hits ────────────────────────────────────────────────────────────────────
-- A part's box and shape for hits: an actor's own, else as last drawn (none when hidden or gone).
local function box_of(p, id)
    local st = A(p).actor[id]
    local a = st and st.by[id]
    if a then return { x = a.x, y = a.y, w = a.w, h = a.h, circle = a.def.shape == "circle", actor = a } end
    if A(p).gone[id] then return nil end
    local part = K.part(p, id)
    if not part or part.hidden or part.ui then return nil end
    return { x = part.x, y = part.y, w = part.w or 0, h = part.h or 0, circle = part.shape == "circle" }
end

local function overlap(a, b)
    if a.x >= b.x + b.w or b.x >= a.x + a.w or a.y >= b.y + b.h or b.y >= a.y + a.h then return false end
    if not a.circle and not b.circle then return true end
    local function mid(t) return t.x + t.w / 2, t.y + t.h / 2, math.min(t.w, t.h) / 2 end
    if a.circle and b.circle then
        local ax, ay, ar = mid(a)
        local bx, by, br = mid(b)
        return (ax - bx) ^ 2 + (ay - by) ^ 2 < (ar + br) ^ 2
    end
    local c, r = a.circle and a or b, a.circle and b or a
    local cx, cy, cr = mid(c)
    local nx, ny = math.max(r.x, math.min(cx, r.x + r.w)), math.max(r.y, math.min(cy, r.y + r.h))
    return (cx - nx) ^ 2 + (cy - ny) ^ 2 < cr * cr
end

-- An actor put out of a box it went into, by the shorter way; its speed that way turned back (bounce) or stopped.
local function push_out(a, b, bounce, deflect)
    local left, right = (a.x + a.w) - b.x, (b.x + b.w) - a.x
    local up, down = (a.y + a.h) - b.y, (b.y + b.h) - a.y
    local m = math.min(left, right, up, down)
    local sideways = m == left or m == right
    if m == left then a.x = b.x - a.w elseif m == right then a.x = b.x + b.w
    elseif m == up then a.y = b.y - a.h else a.y = b.y + b.h end
    if deflect then
        -- (Off a paddle: the farther from its middle, the steeper away, the speed kept.)
        local speed = math.sqrt(a.vx * a.vx + a.vy * a.vy)
        local most = num(type(deflect) == "number" and deflect, 60) * math.pi / 180
        if sideways then
            local off = ((a.y + a.h / 2) - (b.y + b.h / 2)) / math.max(1, b.h / 2)
            local t = math.max(-1, math.min(1, off)) * most
            local out = (m == left) and -1 or 1
            a.vx, a.vy = out * speed * math.cos(t), speed * math.sin(t)
        else
            local off = ((a.x + a.w / 2) - (b.x + b.w / 2)) / math.max(1, b.w / 2)
            local t = math.max(-1, math.min(1, off)) * most
            local out = (m == up) and -1 or 1
            a.vx, a.vy = speed * math.sin(t), out * speed * math.cos(t)
        end
        return
    end
    if sideways then
        if bounce then a.vx = (m == left) and -math.abs(a.vx) or math.abs(a.vx) else a.vx = 0 end
    else
        if bounce then a.vy = (m == up) and -math.abs(a.vy) or math.abs(a.vy) else a.vy = 0 end
    end
end

local function which(v, side)
    return v == side or v == "both" or v == true and side == "a"
end

local function hit_begins(p, st, rule, ida, idb, ba, bb)
    local key = tostring(rule) .. "|" .. ida .. "|" .. idb
    local cool = num(rule.cooldown_ms, 0)
    if cool > 0 and st.last_hit[key] and p.clock - st.last_hit[key] < cool then return end
    st.last_hit[key] = p.clock
    K.emit(p, "hit", ida, { with = idb, stage = st.id })
    K.emit(p, "hit", idb, { with = ida, stage = st.id })
    if R.puzzle ~= p then return end
    if rule.score then add_score(p, st, rule.score, ida) end
    if rule.lives then add_lives(p, st, rule.lives, ida) end
    if R.puzzle ~= p then return end
    if rule.steps and K.run_steps then K.run_steps(p, steps_for(rule.steps, ida, idb)) end
    if rule.outcome ~= nil then K.run_outcome(p, rule.outcome) end
    if R.puzzle ~= p then return end
    if which(rule.remove, "a") then remove_part(p, ida) end
    if which(rule.remove, "b") then remove_part(p, idb) end
end

-- The hits of one moment: each rule's pairs that touch, those that begin raising `hit`, those that end `hit_end`.
local function hits(p, st)
    local now = {}
    for _, rule in ipairs(type(st.spec.hits) == "table" and st.spec.hits or {}) do
        if type(rule) == "table" and rule.a and rule.b then
            local as, bs = K.select(p, rule.a), K.select(p, rule.b)
            for _, ida in ipairs(as) do
                local ba = box_of(p, ida)
                if ba then
                    for _, idb in ipairs(bs) do
                        if idb ~= ida and R.puzzle == p then
                            local bb = box_of(p, idb)
                            ba = box_of(p, ida)
                            if ba and bb and overlap(ba, bb) then
                                local key = tostring(rule) .. "|" .. ida .. "|" .. idb
                                -- (Blocking and bouncing act while they touch; the hit is raised as they begin.)
                                for _, side in ipairs({ "a", "b" }) do
                                    local me, other = side == "a" and ba or bb, side == "a" and bb or ba
                                    if me.actor and (which(rule.block, side) or which(rule.bounce, side)) then
                                        push_out(me.actor, other, which(rule.bounce, side), side == "a" and rule.deflect)
                                    end
                                end
                                now[key] = { ida, idb }
                                if not st.touching[key] then hit_begins(p, st, rule, ida, idb, ba, bb) end
                                if R.puzzle ~= p then return end
                            end
                        end
                    end
                end
            end
        end
    end
    for key, ids in pairs(st.touching) do
        if not now[key] then
            K.emit(p, "hit_end", ids[1], { with = ids[2], stage = st.id })
            K.emit(p, "hit_end", ids[2], { with = ids[1], stage = st.id })
        end
    end
    st.touching = now
end

local function tick_stage(p, st, ms)
    if st.done then return end
    st.time, st.round_time = st.time + ms, st.round_time + ms
    keys(p, st)
    for _, sp in ipairs(st.spawners) do
        tick_spawner(p, st, sp, ms)
        if R.puzzle ~= p then return end
    end
    steer(p, st, ms)
    -- (Moved in short steps, so that what is fast does not pass through what is thin.)
    local far = 0
    for _, a in ipairs(st.actors) do far = math.max(far, math.abs(a.vx) * speed_of(st), math.abs(a.vy) * speed_of(st)) end
    local n = math.max(1, math.min(8, math.ceil(far * ms / 1000 / 8)))
    for _ = 1, n do
        local list = {}
        for i, a in ipairs(st.actors) do list[i] = a end
        for _, a in ipairs(list) do
            if not a.gone then
                local f = speed_of(st)
                a.x, a.y = a.x + a.vx * f * ms / n / 1000, a.y + a.vy * f * ms / n / 1000
                if edges(p, st, a) then remove_actor(p, st, a, "left") end
                if a.life_ms and a.age >= a.life_ms and not a.gone then remove_actor(p, st, a, "expired") end
            end
        end
        hits(p, st)
        if R.puzzle ~= p then return end
    end
    for _, a in ipairs(st.actors) do
        if a.control ~= "runner" then write_xy(p, a) end
    end
    K.set(p, st.id .. ":time", "value", math.floor(st.time / 1000))
    local rounds = type(st.spec.rounds) == "table" and st.spec.rounds or {}
    local r = rounds[st.round]
    if r and K.goal_holds then
        local goals = round_goals(st, r)
        if #goals > 0 and K.goal_holds(p, goals) then next_round(p, st) end
    end
end

-- ── the parts ───────────────────────────────────────────────────────────────
local function hud_parts(p, st, out)
    local spec = st.spec
    local list = spec.hud
    if list == nil then
        list = { "score" }
        if num(spec.lives, 0) > 0 then list[#list + 1] = "lives" end
        if type(spec.rounds) == "table" and #spec.rounds > 1 then list[#list + 1] = "round" end
    end
    local ar = R.area
    for i, what in ipairs(type(list) == "table" and list or {}) do
        local label
        if what == "score" then label = text("stage_score", { score = st.score })
        elseif what == "lives" then label = text("stage_lives", { lives = st.lives })
        elseif what == "round" then label = text("stage_round", { round = st.round })
        elseif what == "time" then
            local s = math.floor(st.time / 1000)
            label = text("stage_time", { time = string.format("%d:%02d", math.floor(s / 60), s % 60) })
        end
        if label then
            out[#out + 1] = { id = st.id .. ":" .. what, x = ar.w - 190, y = 50 + (i - 1) * 40, w = 180, h = 34, label = label,
                color = R.theme.veil, text_color = R.theme.veil_text, hud = true }
        end
    end
end

local function build(p, spec)
    local a = A(p)
    local st = a and a.of_spec[spec]
    if not st then return {} end
    local out = {}
    for _, act in ipairs(st.actors) do
        local t = {}
        for k, v in pairs(act.def) do if not ACTOR_KEYS[k] then t[k] = v end end
        t.id, t.x, t.y, t.w, t.h = act.id, act.x, act.y, act.w, act.h
        if act.def.shape == "circle" and not t.picture and not t.look_kind and not t.draw then
            t.look_kind, t.body = "body", { shape = "circle" }
        end
        t.color = t.color or (act.def.player and "white" or "sand")
        out[#out + 1] = t
    end
    hud_parts(p, st, out)
    return out
end

-- ── opening, each frame, resetting ──────────────────────────────────────────
local function specs_of(m)
    local list = type(m.structures) == "table" and m.structures or {}
    if list.kind then list = { list } end
    local out = {}
    for _, s in ipairs(list) do
        if type(s) == "table" and s.kind == "arcade" then out[#out + 1] = s end
    end
    return out
end

-- (The layout's x and y for an actor move where it starts; afterward the stage places it, so they are taken out of
-- the puzzle's own layout. The definition's layout keeps them: a reset starts each actor there again.)
local function free_layout(p, ids)
    if type(p.def.layout) ~= "table" then return end
    local own = K.own_layout(p)
    for key, f in pairs(own) do
        local family = tostring(key):match("^(.-):%*$")
        if type(f) == "table" and (ids[key] or (family and ids[family .. ":*"])) then
            f.x, f.y = nil, nil
        end
    end
end

local function open_all(p, m)
    p.kit.arcade = { list = {}, by_id = {}, of_spec = {}, actor = {}, gone = {} }
    local specs = specs_of(m)
    for i, spec in ipairs(specs) do
        local sid = spec.id or ("stage" .. (i > 1 and tostring(i) or ""))
        make_stage(p, spec, sid)
    end
    local ids = {}
    for _, st in ipairs(p.kit.arcade.list) do
        for _, a in ipairs(st.actors) do
            ids[a.id] = true
            local family = tostring(a.id):match("^([^:]+):")
            if family then ids[family .. ":*"] = true end
        end
        for _, sp in ipairs(st.spawners) do ids[sp.id .. ":*"] = true end
    end
    if not p.kit.arcade.layout_freed then
        free_layout(p, ids)
        p.kit.arcade.layout_freed = true
    end
    -- (Events that keys raise, that spawn and that score are event names of the kit's from now.)
    for _, st in ipairs(p.kit.arcade.list) do
        for _, a in ipairs(st.actors) do
            if a.control == "key" and type(a.def.keys) == "table" then
                for _, does in pairs(a.def.keys) do
                    if not DIRS[does] then K.add_event(tostring(does)) end
                end
            end
        end
        for _, sp in ipairs(st.spawners) do
            for _, w in ipairs(when_list(sp.spec.spawn_on)) do if w.event then K.add_event(w.event) end end
        end
        for _, e in ipairs(type(st.spec.events) == "table" and st.spec.events or {}) do
            if type(e) == "table" and e.event then K.add_event(e.event) end
        end
    end
    -- (Spawning on events, and events that score: each handler finds its stage and spawner by id as it runs, so
    -- that they hold over a reset.)
    for _, st in ipairs(p.kit.arcade.list) do
        local sid = st.id
        for _, sp in ipairs(st.spawners) do
            local spid = sp.id
            for _, w in ipairs(when_list(sp.spec.spawn_on)) do
                if w.event then
                    K.on(p, w.event, function(_, _, part)
                        local now = stage_of(p, sid)
                        local s2 = now and now.spawner_by[spid]
                        if not s2 or now.done then return end
                        if w.part ~= nil and not names(p, w.part, part) then return end
                        local s = s2.spec
                        if s.max_alive and s2.alive >= s.max_alive then return end
                        if s.total and s2.made >= s.total then return end
                        local mx, my
                        if s.at == nil and part then mx, my = middle_of(p, part) end
                        spawn(p, now, s2, mx, my)
                    end)
                end
            end
        end
        for _, e in ipairs(type(st.spec.events) == "table" and st.spec.events or {}) do
            if type(e) == "table" and e.event then
                K.on(p, e.event, function(_, _, part)
                    local now = stage_of(p, sid)
                    if not now or now.done then return end
                    if e.part ~= nil and not names(p, e.part, part) then return end
                    if e.score then add_score(p, now, e.score, part) end
                    if e.lives then add_lives(p, now, e.lives, part) end
                    if R.puzzle ~= p then return end
                    if e.steps and K.run_steps then K.run_steps(p, steps_for(e.steps, part, nil)) end
                    if e.outcome ~= nil then K.run_outcome(p, e.outcome) end
                    if e.remove and part and R.puzzle == p then remove_part(p, part) end
                end)
            end
        end
    end
end

-- (Every stage made again as it began: actors home, spawned ones gone, score, lives and rounds as at the start.)
local function reset_all(p, m)
    local a = A(p)
    if not a then return end
    for _, st in ipairs(a.list) do
        for _, act in ipairs(st.actors) do
            if act.spawned then p.state.parts[act.id] = nil end
        end
    end
    p.kit.arcade = { list = {}, by_id = {}, of_spec = {}, actor = {}, gone = a.gone, layout_freed = a.layout_freed }
    for _, st in ipairs(a.list) do make_stage(p, st.spec, st.id) end
end

K.base_hook("arcade", {
    enter = function(p, m)
        open_all(p, m)
        local function stage(sid) return stage_of(p, sid) end
        p.arcade = {
            score = function(sid) return K.arcade.score(p, sid) end,
            add_score = function(n, sid) K.arcade.add_score(p, n, sid) end,
            lives = function(sid) return K.arcade.lives(p, sid) end,
            add_lives = function(n, sid) K.arcade.add_lives(p, n, sid) end,
            round = function(sid) return K.arcade.round(p, sid) end,
            next_round = function(sid) K.arcade.next_round(p, sid) end,
            spawn = function(id, x, y, sid) return K.arcade.spawn(p, id, x, y, sid) end,
            add_actor = function(spec, sid) return K.arcade.add_actor(p, spec, sid) end,
            remove = function(id) K.arcade.remove(p, id) end,
            velocity = function(id, x, y) K.arcade.velocity(p, id, x, y) end,
            actor = function(id) return K.arcade.actor(p, id) end,
            time = function(sid) return K.arcade.time(p, sid) end,
            stage = stage,
        }
    end,
    tick = function(p, ms, m)
        local a = A(p)
        if not a then return end
        for _, st in ipairs(a.list) do
            if R.puzzle ~= p or A(p) ~= a then return end
            if not (K.input_blocked and K.input_blocked(p)) then tick_stage(p, st, ms) end
        end
    end,
    reset = reset_all,
})

-- ── what other parts of the kit and the maker's own Lua may ask ─────────────
K.arcade = {}
function K.arcade.score(p, sid) local st = stage_of(p, sid) return st and st.score end
function K.arcade.add_score(p, n, sid) local st = stage_of(p, sid) if st then add_score(p, st, n) end end
function K.arcade.lives(p, sid) local st = stage_of(p, sid) return st and st.lives end
function K.arcade.add_lives(p, n, sid) local st = stage_of(p, sid) if st then add_lives(p, st, n) end end
function K.arcade.round(p, sid) local st = stage_of(p, sid) return st and st.round end
function K.arcade.next_round(p, sid) local st = stage_of(p, sid) if st then next_round(p, st) end end
function K.arcade.time(p, sid) local st = stage_of(p, sid) return st and st.time end

-- One made by a spawner now: at a point (its middle), else where the spawner's `at` says. Its id.
function K.arcade.spawn(p, spawner, x, y, sid)
    local st = stage_of(p, sid)
    local sp = st and st.spawner_by[spawner]
    if not sp then return nil end
    return spawn(p, st, sp, x, y)
end

-- A new actor on the stage (an actor's definition); its id.
function K.arcade.add_actor(p, spec, sid)
    local st = stage_of(p, sid)
    if not st or type(spec) ~= "table" then return nil end
    local id = spec.id or ("actor:" .. (#st.actors + 1))
    while st.by[id] do id = id .. "+" end
    local def = {}
    for k, v in pairs(spec) do def[k] = v end
    return new_actor(p, st, def, id, true).id
end

-- An actor taken off the stage (another part: hidden).
function K.arcade.remove(p, id)
    if A(p) then remove_part(p, id) end
end

function K.arcade.velocity(p, id, x, y)
    local st = A(p) and A(p).actor[id]
    local a = st and st.by[id]
    if a then a.vx, a.vy = num(x, 0), num(y, 0) end
end

-- An actor's place and speed: { x, y, w, h, vx, vy } (a copy), or nil.
function K.arcade.actor(p, id)
    local st = A(p) and A(p).actor[id]
    local a = st and st.by[id]
    if not a then return nil end
    return { x = a.x, y = a.y, w = a.w, h = a.h, vx = a.vx, vy = a.vy, stage = st.id }
end

-- ── goals ───────────────────────────────────────────────────────────────────
K.register("goal", "score", {
    schema = {
        { id = "at_least", type = "int", default = 1, label = "Score at least", by_level = true, help = "The score the stage must reach." },
        { id = "stage", type = "text", label = "Stage (the first if none)", help = "The arcade stage whose score is read; none: the first." },
    },
    check = function(p, spec)
        local st = stage_of(p, spec.stage)
        if not st then return false, 0 end
        local need = num(spec.at_least, 1)
        if need <= 0 then return true, 1 end
        return st.score >= need, math.max(0, math.min(1, st.score / need))
    end,
})

K.register("goal", "survive", {
    schema = {
        { id = "for_ms", type = "int", default = 10000, min = 0, label = "Lasted (ms)", by_level = true, help = "How long the player must last, in milliseconds." },
        { id = "of", type = "choice", choices = { "stage", "round" }, default = "stage", label = "Counted over", help = "stage: counted from the stage's start; round: from the start of the round under way." },
        { id = "stage", type = "text", label = "Stage (the first if none)", help = "The arcade stage read; none: the first." },
    },
    check = function(p, spec)
        local st = stage_of(p, spec.stage)
        if not st then return false, 0 end
        local t = spec.of == "round" and st.round_time or st.time
        local need = num(spec.for_ms, 10000)
        if need <= 0 then return true, 1 end
        return t >= need, math.min(1, t / need)
    end,
})

-- (Parts that are there: actors on a stage, or other parts drawn and not hidden.)
local function present(p, sel)
    local out = {}
    if not A(p) then return out end
    for _, id in ipairs(K.select(p, sel)) do
        if box_of(p, id) then out[#out + 1] = id end
    end
    return out
end

K.register("goal", "cleared", {
    schema = { { id = "parts", type = "selector", label = "Parts that must all be gone", help = "The parts that must all be gone (a selector)." } },
    check = function(p, spec)
        local st = stage_of(p)
        if st and st.time <= 0 then return false, 0 end
        return #present(p, spec.parts) == 0
    end,
})

K.register("goal", "herded", {
    schema = {
        { id = "parts", type = "selector", label = "Parts herded", help = "The parts that must be herded (a selector)." },
        { id = "into", type = "part", label = "Into (a part, or a box x, y, w, h)", help = "Where they must be: a part, or a box { x, y, w, h }." },
        { id = "count", type = "int", min = 1, label = "How many (all if none)", by_level = true, help = "How many of them must be there; none: all of them." },
    },
    check = function(p, spec)
        local ids = present(p, spec.parts)
        local x, y, w, h
        if type(spec.into) == "table" then
            x, y, w, h = num(spec.into[1] or spec.into.x, 0), num(spec.into[2] or spec.into.y, 0),
                num(spec.into[3] or spec.into.w, 0), num(spec.into[4] or spec.into.h, 0)
        else
            local b = spec.into and K.part(p, spec.into)
            if not b then return false, 0 end
            x, y, w, h = b.x, b.y, b.w or 0, b.h or 0
        end
        local n = 0
        for _, id in ipairs(ids) do
            local cx, cy = middle_of(p, id)
            if cx and cx >= x and cx <= x + w and cy >= y and cy <= y + h then n = n + 1 end
        end
        local need = num(spec.count, #ids)
        if need <= 0 then return #ids > 0, 1 end
        return n >= need, math.min(1, n / need)
    end,
})

-- ── the schema: the stage's options, and its actors', spawners', hits', events' and rounds' (`items`) ─────────────
local ACTOR_SCHEMA = {
    { id = "id", type = "text" }, { id = "x", type = "number", default = 0 }, { id = "y", type = "number", default = 0 },
    { id = "w", type = "number", default = 40, min = 0 }, { id = "h", type = "number", default = 40, min = 0 },
    { id = "r", type = "number", min = 0, label = "Radius (a circle's w and h)" },
    { id = "shape", type = "choice", choices = { "box", "circle" }, default = "box" },
    { id = "control", type = "choice", choices = { "none", "key", "pointer", "path", "rule", "runner" }, default = "none" },
    { id = "velocity", type = "list", label = "Velocity (x, y points a second)" },
    { id = "speed", type = "number", min = 0, default = 100, by_level = true },
    { id = "at_edge", type = "choice", choices = { "stop", "bounce", "wrap", "leave", "none" }, default = "stop",
      label = "At the stage's edge (spawned: leave)" },
    { id = "player", type = "bool", default = false, label = "The player's (put back when a life is lost)" },
    { id = "keys", type = "list", default = DEFAULT_KEYS, group = "key", label = "Keys and what they do (up, down, left, right, or an event)" },
    { id = "key_mode", type = "choice", choices = { "step", "push" }, default = "step", group = "key" },
    { id = "step", type = "number", min = 0, default = 20, group = "key", label = "Points a press (step)" },
    { id = "key_ms", type = "int", min = 0, default = 200, group = "key", label = "Moves so long a press (push)" },
    { id = "hold_ms", type = "int", min = 0, default = 0, group = "key", label = "Steps again so often while held (step; ms; 0: by the system's repeats)",
        help = "While a key is held down the actor steps again every so long (step mode); in push mode a key held keeps it moving." },
    { id = "axis", type = "choice", choices = { "xy", "x", "y" }, default = "xy", group = "key" },
    { id = "follow", type = "choice", choices = { "xy", "x", "y" }, default = "xy", group = "pointer" },
    { id = "only_down", type = "bool", default = false, group = "pointer", label = "Only while the button is held" },
    { id = "path", type = "list", group = "path", label = "Path ({x, y, ms} in turn)" },
    { id = "route", type = "list", group = "path", label = "Route ({x, y} in turn, at its speed)" },
    { id = "loop", type = "choice", choices = { "loop", "pingpong", "once" }, default = "loop", group = "path" },
    { id = "wait_ms", type = "int", min = 0, default = 0, group = "path" },
    { id = "rule", type = "choice", choices = { "straight", "wander", "chase", "flee" }, default = "straight", group = "rule" },
    { id = "target", type = "selector", group = "rule", label = "Target (a part, pointer, or the nearest of a selector)" },
    { id = "radius", type = "number", min = 0, default = 0, group = "rule", label = "Acts within (0: any distance)", by_level = true },
    { id = "otherwise", type = "choice", choices = { "stop", "wander", "keep" }, default = "stop", group = "rule" },
    { id = "turn_ms", type = "int", min = 1, default = 1000, group = "rule" },
}
local SPAWNER_SCHEMA = {
    { id = "id", type = "text" }, { id = "actor", type = "list", default = {}, label = "What each one is (an actor)" },
    { id = "at", type = "list", label = "Where: edge:top|bottom|left|right|any, points {x, y}, or part ids" },
    { id = "order", type = "choice", choices = { "random", "cycle" }, default = "random" },
    { id = "every_ms", type = "int", min = 1, default = 1000, by_level = true },
    { id = "jitter_ms", type = "int", min = 0, default = 0, by_level = true },
    { id = "first_ms", type = "int", min = 0 },
    { id = "chance", type = "number", min = 0, max = 1, default = 1, by_level = true },
    { id = "max_alive", type = "int", min = 1, by_level = true }, { id = "total", type = "int", min = 1, by_level = true },
    { id = "speed", type = "list", label = "Speed (a number, or {min, max})", by_level = true },
    { id = "aim", type = "list", label = "Aim (up, down, left, right, {x, y}, or at:PART; default across from the edge)" },
    { id = "spread", type = "number", min = 0, default = 0, label = "Spread (degrees either way)" },
    { id = "spawn_on", type = "list", label = "Spawns on (event, part) instead of by time" },
    { id = "every", type = "bool", default = false, label = "By time too, with spawn_on" },
    { id = "life_ms", type = "int", min = 1 },
}
local HIT_SCHEMA = {
    { id = "a", type = "selector" }, { id = "b", type = "selector" },
    { id = "remove", type = "choice", choices = { "a", "b", "both" } },
    { id = "bounce", type = "choice", choices = { "a", "b", "both" } },
    { id = "block", type = "choice", choices = { "a", "b", "both" } },
    { id = "deflect", type = "number", min = 0, max = 89, label = "Deflects a off b, up to so many degrees (a paddle)" },
    { id = "score", type = "int" }, { id = "lives", type = "int" },
    { id = "steps", type = "list", label = "Steps ($a, $b)" }, { id = "outcome", type = "answer" },
    { id = "cooldown_ms", type = "int", min = 0, default = 0 },
}
local EVENT_SCHEMA = {
    { id = "event", type = "text" }, { id = "part", type = "selector" },
    { id = "score", type = "int" }, { id = "lives", type = "int" }, { id = "remove", type = "bool", default = false },
    { id = "steps", type = "list", label = "Steps ($part)" }, { id = "outcome", type = "answer" },
}
local ROUND_SCHEMA = {
    { id = "goals", type = "list", label = "Ends when these hold (predicates)" },
    { id = "score", type = "int", label = "Ends at this score" }, { id = "time_ms", type = "int", min = 0, label = "Ends after (ms)" },
    { id = "cleared", type = "selector", label = "Ends when these are gone" },
    { id = "speed", type = "number", min = 0, default = 1 }, { id = "lives", type = "int", label = "Lives added" },
    { id = "spawners", type = "list", label = "Spawners changed ({ ID = options })" },
    { id = "steps", type = "list", label = "Steps as it begins" },
}

K.register("structure", "arcade", { prefix = "stage", build = build, schema = {
    { id = "id", type = "text", default = "stage", label = "Name (its readouts are NAME:score, :lives, :round, :time)", help = "The stage's name; its readouts are NAME:score, NAME:lives, NAME:round and NAME:time." },
    { id = "bounds", type = "list", group = "stage", label = "Edges (x, y, w, h; the puzzle's if none)", help = "The stage's edges { x, y, w, h }, which actors stay within; none: the puzzle's." },
    { id = "speed", type = "number", min = 0, default = 1, group = "stage", label = "Speed (a factor)", by_level = true, help = "A factor on every speed on the stage (2: twice as fast)." },
    { id = "actors", type = "list", default = {}, group = "actors", items = ACTOR_SCHEMA, help = "The parts that move on the stage: the player's own, steered by keys or the pointer, and others by their rules." },
    { id = "spawners", type = "list", default = {}, group = "spawners", items = SPAWNER_SCHEMA, help = "Places that send out actors over time: what they send, how often, how many." },
    { id = "hits", type = "list", default = {}, group = "hits", items = HIT_SCHEMA, help = "What happens when actors of two kinds touch: score, lives, removal, steps." },
    { id = "events", type = "list", default = {}, group = "hits", items = EVENT_SCHEMA, label = "Events that score", help = "Events that change the score, each with the points it gives." },
    { id = "score", type = "int", default = 0, group = "score", label = "Score at the start", help = "The score at the start." },
    { id = "score_var", type = "text", group = "score", label = "Kept in the variable", help = "A game variable the score is kept in." },
    { id = "lives", type = "int", min = 0, default = 0, group = "lives", label = "Lives (0: not counted)", by_level = true, help = "How many lives the player has; 0: lives are not counted." },
    { id = "invulnerable_ms", type = "int", min = 0, default = 1000, group = "lives", label = "Safe after a life lost (ms)", help = "How long the player is safe after losing a life, in milliseconds." },
    { id = "on_life_lost", type = "choice", choices = { "none", "reset_players" }, default = "none", group = "lives", help = "none: play goes on; reset_players: the player's actors go back to where they began." },
    { id = "out_of_lives", type = "answer", default = "lose", group = "lives", label = "Outcome with no lives left", help = "The outcome when no lives are left." },
    { id = "rounds", type = "list", default = {}, group = "rounds", items = ROUND_SCHEMA, help = "Rounds played in turn, each with its own time, score to reach and changes to the stage." },
    { id = "after_rounds", type = "answer", default = "solve", group = "rounds", label = "Outcome after the last round", help = "The outcome after the last round." },
    { id = "hud", type = "list", group = "stage", label = "Readouts (score, lives, round, time)", help = "The readouts shown: score, lives, round, time." },
} })
end
