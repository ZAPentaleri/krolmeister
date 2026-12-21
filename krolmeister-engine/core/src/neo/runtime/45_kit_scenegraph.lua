-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: puzzles across scenes ───────────────────────────────────────────
-- A scene puzzle is a puzzle whose board is the game's own scenes and facings: walking among them is its move, and
-- its state (where the walker is, the scenes walked, spots dug, patrols on their rounds) is kept in the save while
-- the player walks. Nothing of it is modal: it is live whenever the player is in one of its scenes.
--
--   neo.scene_puzzle(id, def)          declares one (also neo.scene_puzzle "id" { ... }); returns its handle
--   R.kit.scene_puzzle(id[, def])      the same; without def, the handle of one declared
--
-- Its board is either the maker's own scenes (`scenes`; the player walks by the scenes' own places, and the steps
-- are watched) or a grid it builds (`grid`: a scene a place, ID:R:C, facing N, E, S and W, a Forward place on each
-- open facing, turning by the scene's edges). Its ways (`ways`) add places that lead on, or that lead wrong; its
-- spots (`spots`) are places in its scenes that are pressed, dug or hidden in; its patrols (`patrols`) walk a round
-- of its scenes and see the walker in the same scene unless it hides. Goals and answers are the rules' predicates
-- (B5), judged after every step, turn and spot; the goal kinds at_scene, walked and visited are added here.
--
-- Parts, for R.kit.get and R.kit.set on handle.p: walker { scene, facing, node, steps, hidden, inside },
-- node:SCENE { visited }, each spot by its id, patrol:ID { scene, index }.
-- Events: step { from, to, way } (the walker's, or a patrol's), turn { from, to }, press, dug, found, hidden,
-- caught, out, wrong, solved, lost, changed. Flags: solved.ID, lost.ID, answer.ID.AID.
do
local K = R.kit

for _, e in ipairs({ "turn", "dug", "found", "hidden", "caught", "out" }) do K.add_event(e) end
if R.default_texts.forward == nil then R.default_texts.forward = "Forward" end
if R.default_texts.seen == nil then R.default_texts.seen = "You've been seen." end

local PUZZLES, ORDER = {}, {}
local FACINGS = { "N", "E", "S", "W" }
local DIR = { N = "up", E = "right", S = "down", W = "left" }

local function as_list(v)
    if v == nil then return {} end
    if type(v) == "table" then return v end
    return { v }
end

local function copy(t)
    local out = {}
    for k, v in pairs(type(t) == "table" and t or {}) do out[k] = v end
    return out
end

local function has(list, x)
    for _, v in ipairs(list or {}) do if v == x then return true end end
    return false
end

-- ── settings and saved state ────────────────────────────────────────────────
-- The definition as it holds now: its own settings, then its level's, then its easier ones.
local function D(sp)
    local def = sp.def
    local per = type(def.levels) == "table" and def.levels[neo.difficulty() or ""] or nil
    local easier = neo.option("easier_puzzles") and type(def.easier) == "table" and def.easier or nil
    if type(per) ~= "table" and not easier then return def end
    local out = copy(def)
    for _, t in ipairs({ type(per) == "table" and per or {}, easier or {} }) do
        for k, v in pairs(t) do out[k] = v end
    end
    return out
end

-- A way, spot or patrol as its level has it: the level's entry of the same id (a way: of the same place in the list)
-- over the definition's own.
local function live_entry(sp, key, base, i)
    local list = D(sp)[key]
    if list == sp.def[key] or type(list) ~= "table" then return base end
    local over = list[i]
    for _, e in ipairs(list) do
        if type(e) == "table" and e.id ~= nil and tostring(e.id) == tostring(base.id) then over = e break end
    end
    if type(over) ~= "table" then return base end
    local out = copy(base)
    for k, v in pairs(over) do out[k] = v end
    out.id = base.id
    return out
end

local function saved()
    S.kit_scenes = S.kit_scenes or {}
    return S.kit_scenes
end

-- A spot's starting values: its own `values`, `value`, and for a dig the depth to dig.
local function spot_start(spot)
    local v = copy(spot.values)
    if spot.value ~= nil then v.value = spot.value end
    if spot.kind == "dig" then
        v.depth = v.depth or spot.depth or 1
        v.dug = v.dug or 0
        v.out = false
    elseif spot.kind == "hide" then
        v.hidden = false
    end
    return v
end

-- A patrol's round as a list of { scene, ms }.
local function round_of(pt)
    local out = {}
    for _, r in ipairs(as_list(pt.route)) do
        if type(r) == "table" then
            out[#out + 1] = { scene = r.scene or r[1], ms = r.ms or r[2] }
        else
            out[#out + 1] = { scene = r }
        end
    end
    return out
end

local function fresh(sp, keep_walker)
    local st = { parts = {}, log = {}, tries = 0, steps = 0, time = 0, found = {}, done = false }
    local w = { steps = 0 }
    if keep_walker then
        for _, k in ipairs({ "scene", "facing", "node", "inside", "outside" }) do w[k] = keep_walker[k] end
        if w.inside and w.scene then st.log = { w.scene } end
    end
    st.parts.walker = { values = w }
    for _, spot in ipairs(sp.spots) do st.parts[spot.id] = { values = spot_start(spot) } end
    for _, pt in ipairs(sp.patrols) do
        local round = round_of(pt)
        local i = math.max(1, math.min(#round, pt.first or 1))
        st.parts["patrol:" .. pt.id] = { values = { index = i, scene = round[i] and round[i].scene, t = 0, dir = 1, exposed = 0 } }
    end
    return st
end

-- The saved state of a scene puzzle (made as it is first needed), its parts behind handle.p.
local function state(sp)
    local all = saved()
    local st = all[sp.id]
    if type(st) ~= "table" then
        st = fresh(sp)
        all[sp.id] = st
    end
    sp.p.state.parts = st.parts
    return st
end

local function walker(st) return st.parts.walker.values end

-- ── scenes and ways ─────────────────────────────────────────────────────────
-- A scene named in the grid's short form (R:C) is the grid's scene ID:R:C.
local function scene_name(sp, s)
    if s == nil then return nil end
    s = tostring(s)
    if sp.grid and s:match("^%d+:%d+$") then return sp.id .. ":" .. s end
    return s
end

-- "SCENE" or "SCENE:FACING" as a scene and a facing.
local function scene_and_facing(sp, text)
    if text == nil then return nil end
    if type(text) == "table" then return scene_name(sp, text[1] or text.scene), text[2] or text.facing end
    local s = scene_name(sp, text)
    if sp.scenes[s] or R.D.scenes[s] then return s, nil end
    local head, tail = s:match("^(.*):([^:]+)$")
    if head and (sp.scenes[head] or R.D.scenes[head] or (sp.grid and head:match(":%d+:%d+$"))) then return head, tail end
    return s, nil
end

local function start_of(sp)
    local d = D(sp)
    local s, f = scene_and_facing(sp, d.start)
    if not s then s = sp.scene_list[1] end
    return s, f or d.facing
end

local function node_of(scene) return scene and ("node:" .. scene) or nil end

-- The ways' structure as a B2 structure on a puzzle of its own: a grid's cells (cell:R:C), or a graph whose nodes
-- are the scenes (node:SCENE) and whose links are the ways and the scenes' own places that go from one to another.
local function topology(sp)
    if sp.topo then return sp.topo end
    local tp = { def = { id = sp.id .. ":ways" }, kind = "make", kit = { on = {}, depth = 0 }, state = { parts = {} },
        by_id = { ways = { id = "ways" } }, clock = 0 }
    local spec
    if sp.grid then
        local g = sp.grid
        spec = { kind = "grid", rows = g.rows, cols = g.cols, walls = g.walls, holes = g.holes, mask = g.mask, x = 0, y = 0, cell_size = 4, gap = 0 }
    else
        local nodes, links, seen = {}, {}, {}
        for i, s in ipairs(sp.scene_list) do nodes[i] = { id = s, x = i * 10, y = 0 } end
        local function link(a, b)
            if a and b and a ~= b and sp.scenes[a] and sp.scenes[b] and not seen[a .. "|" .. b] then
                seen[a .. "|" .. b] = true
                links[#links + 1] = { a = a, b = b, length = 1 }
            end
        end
        for _, w in ipairs(sp.ways) do
            local a = scene_and_facing(sp, w.from)
            local b = scene_and_facing(sp, w.to)
            link(a, b)
        end
        for _, s in ipairs(sp.scene_list) do
            local def = R.D.scenes[s]
            if def then
                for _, pl in ipairs(type(def.places) == "table" and def.places or {}) do link(s, pl.go) end
                for _, f in ipairs(type(def.facings) == "table" and def.facings or {}) do
                    for _, pl in ipairs(type(f.places) == "table" and f.places or {}) do link(s, pl.go) end
                end
            end
        end
        spec = { kind = "graph", nodes = nodes, links = links, directed = true }
    end
    for _, h in ipairs(K.base) do
        if h.name == "structures" and h.enter then h.enter(tp, { structures = { spec } }) end
    end
    sp.topo = tp
    return tp
end

local function cell_of_scene(sp, scene)
    local r, c = tostring(scene or ""):match(":(%d+):(%d+)$")
    if r then return "cell:" .. r .. ":" .. c end
    return nil
end

local function scene_of_cell(sp, cell)
    local r, c = tostring(cell):match("^cell:(%d+):(%d+)$")
    return r and (sp.id .. ":" .. r .. ":" .. c) or nil
end

-- ── the puzzle's ends ───────────────────────────────────────────────────────
local judge, check_lose

local function run_hook(sp, v)
    if type(v) == "function" then R.run(v, sp.handle)
    elseif type(v) == "string" then R.handle(v, sp.handle) end
end

local function emit(sp, event, part, data) K.emit(sp.p, event, part, data) end

-- The walker sent back to the start; the step there is not a move, and the scenes walked begin again there.
local function go_start(sp)
    local st = state(sp)
    local s, f = start_of(sp)
    local w = walker(st)
    if w.hidden then
        K.set(sp.p, w.hidden, "hidden", false)
        w.hidden = nil
    end
    st.log = { s }
    if S.scene == s and (f == nil or S.facing == f) then
        st.warp = nil
        return
    end
    st.warp = { scene = s, facing = f }
    neo.go(s, f)
end

local function solve(sp)
    local st = state(sp)
    if st.done then return end
    local d = D(sp)
    st.done = true
    S.flags["solved." .. sp.id] = true
    emit(sp, "solved", nil, nil)
    R.log("puzzle solved: " .. sp.id)
    if d.solved_text then neo.say("player", d.solved_text) end
    run_hook(sp, d.on_solve)
end

local function wrong(sp, text, quiet)
    local st = state(sp)
    if st.done then return end
    local d = D(sp)
    st.tries = st.tries + 1
    st.lose_due = true
    emit(sp, "wrong", nil, { text = text })
    if not quiet then neo.say("player", text or d.wrong_text or R.say_text("wrong")) end
    run_hook(sp, d.on_wrong)
end

-- Leaves the puzzle's scenes: to `leave_to`, else the scene it was entered from.
local function leave(sp)
    local st = state(sp)
    local to = D(sp).leave_to or walker(st).outside
    if to then neo.go(to) end
end

-- Its state begun again (the walker kept where it is); with `go`, back to the start too.
local function reset(sp, go)
    local all = saved()
    local old = all[sp.id]
    all[sp.id] = fresh(sp, old and old.parts and old.parts.walker and old.parts.walker.values)
    state(sp)
    if go then go_start(sp) end
end

local outcome

local function lose(sp)
    local st = state(sp)
    if st.done then return end
    local d = D(sp)
    S.flags["lost." .. sp.id] = true
    sp.p.kit.loss_taken = nil
    emit(sp, "lost", nil, nil)
    st.tries, st.steps, st.time = 0, 0, 0
    if sp.p.kit.loss_taken then return end
    run_hook(sp, d.on_lose)
    local o = type(d.lose) == "table" and d.lose.outcome or nil
    if o == nil or o == "start" then go_start(sp) else outcome(sp, o) end
end

-- An outcome as data: the rules' (B5) strings and tables, and "start" (back to the start, a wrong try counted) and
-- "out" (the event out raised).
outcome = function(sp, o, text)
    if o == nil or o == "none" then return end
    if type(o) == "function" then return R.run(o, sp.handle) end
    if type(o) == "string" then
        local flag = o:match("^flag:(.+)$")
        if flag then S.flags[flag] = true
        elseif o == "solve" then solve(sp)
        elseif o == "wrong" then wrong(sp, text)
        elseif o == "start" then
            wrong(sp, text)
            go_start(sp)
        elseif o == "reset" then reset(sp, true)
        elseif o == "lose" then lose(sp)
        elseif o == "leave" then leave(sp)
        elseif o == "out" then emit(sp, "out", "walker", nil)
        elseif o == "game_over" then neo.lose()
        else R.handle(o, sp.handle) end
        return
    end
    if type(o) ~= "table" then return end
    local side = copy(o)
    for _, k in ipairs({ "solve", "leave", "reset", "lose", "wrong", "start", "out", "parts" }) do side[k] = nil end
    K.run_outcome(sp.p, side)
    if o.out then emit(sp, "out", "walker", nil) end
    if o.wrong or o.start then wrong(sp, type(o.wrong) == "string" and o.wrong or text) end
    if o.start then go_start(sp) end
    if o.solve then solve(sp)
    elseif o.leave then leave(sp)
    elseif o.reset then reset(sp, true)
    elseif o.lose then lose(sp)
    end
end

-- ── judging ─────────────────────────────────────────────────────────────────
local function answers_of(sp, d)
    local out = {}
    local goals = d.goals
    if goals == nil and sp.grid and #as_list(d.exit) > 0 then
        local ex = {}
        for i, e in ipairs(as_list(d.exit)) do ex[i] = scene_name(sp, e) end
        goals = { kind = "at_scene", scene = ex }
    end
    if goals ~= nil then out[#out + 1] = { id = "goals", goals = goals, outcome = "solve" } end
    for i, a in ipairs(type(d.answers) == "table" and d.answers or {}) do
        if type(a) == "table" then
            local o = a.outcome
            if o == nil then o = (#out == 0) and "solve" or "none" end
            local g = a.goals
            if a.join and type(g) == "table" and not g.kind then
                g = { join = a.join }
                for j, x in ipairs(a.goals) do g[j] = x end
            end
            out[#out + 1] = { id = a.id or tostring(i), goals = g, outcome = o, again = a.again }
        end
    end
    return out
end

judge = function(sp)
    local st = state(sp)
    if st.done or not K.goal_holds then return nil end
    for _, a in ipairs(answers_of(sp, D(sp))) do
        if (a.again or not st.found[a.id]) and K.goal_holds(sp.p, a.goals) then
            st.found[a.id] = true
            if a.id ~= "goals" then S.flags["answer." .. sp.id .. "." .. a.id] = true end
            outcome(sp, a.outcome)
            return a
        end
    end
    return nil
end

check_lose = function(sp)
    local st = state(sp)
    local l = D(sp).lose
    if st.done or type(l) ~= "table" then return end
    local due = (l.tries and st.tries >= l.tries) or (l.steps and st.steps >= l.steps)
        or (l.time_ms and not neo.relaxed() and st.time >= l.time_ms)
        or (l.when and K.goal_holds and K.goal_holds(sp.p, l.when))
    st.lose_due = nil
    if due then lose(sp) end
end

local function settle(sp)
    judge(sp)
    check_lose(sp)
end

-- ── spots ───────────────────────────────────────────────────────────────────
-- A spot's look now: its own fields, then each `looks.by_NAME` chosen by its value NAME (by_value: `value`).
local function refresh_spot(sp, spot, place)
    local look = { picture = spot.picture, label = spot.label, color = spot.color, shape = spot.shape }
    for key, list in pairs(type(spot.looks) == "table" and spot.looks or {}) do
        local name = tostring(key):match("^by_(.+)$")
        if name and type(list) == "table" then
            local v = K.get(sp.p, spot.id, name)
            local l = list[v]
            if l == nil then l = list[tostring(v)] end
            if l == nil and type(v) == "string" and tonumber(v) then l = list[tonumber(v)] end
            if type(l) == "table" then for k, x in pairs(l) do look[k] = x end end
        end
    end
    place.picture, place.label, place.color, place.shape = look.picture, look.label, look.color, look.shape
end

local function needs_met(spot, item)
    if not spot.needs then return true end
    return item == spot.needs or S.hand == spot.needs or neo.has(spot.needs)
end

local function spot_click(sp, base, item)
    local st = state(sp)
    local spot = base
    for i, x in ipairs(sp.spots) do if x == base then spot = live_entry(sp, "spots", base, i) end end
    local p, id = sp.p, spot.id
    if not needs_met(spot, item) then
        if spot.needs_text then neo.say("player", spot.needs_text) end
        return
    end
    emit(sp, "press", id, nil)
    local kind = spot.kind or "press"
    if kind == "dig" then
        if K.get(p, id, "out") then return end
        local dug = (tonumber(K.get(p, id, "dug")) or 0) + 1
        K.set(p, id, "dug", dug)
        for _, pile in ipairs(type(spot.pile) == "table" and (spot.pile.to and { spot.pile } or spot.pile) or {}) do
            local to = pile.to
            if st.parts[to] then
                K.set(p, to, "depth", (tonumber(K.get(p, to, "depth")) or 1) + (pile.n or 1))
                if K.get(p, to, "out") and (tonumber(K.get(p, to, "dug")) or 0) < K.get(p, to, "depth") then K.set(p, to, "out", false) end
            end
        end
        if dug >= (tonumber(K.get(p, id, "depth")) or 1) then
            K.set(p, id, "out", true)
            emit(sp, "dug", id, { dug = dug })
            if spot.find and not K.get(p, id, "found") then
                K.set(p, id, "found", true)
                if type(spot.find) == "string" then neo.give(spot.find) end
                emit(sp, "found", id, { item = type(spot.find) == "string" and spot.find or nil })
            end
            outcome(sp, spot.outcome)
        end
    elseif kind == "hide" then
        local w = walker(st)
        if w.hidden and w.hidden ~= id then K.set(p, w.hidden, "hidden", false) end
        K.set(p, "walker", "hidden", id)
        K.set(p, id, "hidden", true)
        emit(sp, "hidden", id, nil)
        outcome(sp, spot.outcome)
    else
        if spot.allowed or type(K.get(p, id, "value")) == "number" then K.step_value(p, id, 1) end
        outcome(sp, spot.outcome)
    end
    settle(sp)
end

-- ── the places it adds to scenes ────────────────────────────────────────────
-- Into a scene's places, or a facing's: a place given once.
local function add_place(sp, scene, facing, place)
    local def = R.D.scenes[scene]
    if not def then return false end
    local list
    if facing then
        local f = R.facing_def(def, facing)
        if not f then
            R.log("kit: scene puzzle " .. sp.id .. ": the scene " .. scene .. " has no facing " .. tostring(facing))
            return true
        end
        f.places = f.places or {}
        list = f.places
    else
        def.places = def.places or {}
        list = def.places
    end
    list[#list + 1] = R.fix_place(place, #list + 1)
    return true
end

local function live_in(sp, v)
    if v == nil then return true end
    return R.value(v, sp.handle) and true or false
end

-- The ways, spots and patrols put into their scenes, as each scene is there to take them.
local function prepare(sp)
    if sp.prepared then return end
    local all = true
    for i, w in ipairs(sp.ways) do
        local key = "way:" .. i
        if not sp.injected[key] and (w.rect or w.poly) then
            local s, f = scene_and_facing(sp, w.from)
            local place
            place = { id = w.id or (sp.id .. ":way:" .. i), rect = w.rect, poly = w.poly, label = w.label,
                pointer = w.pointer or "go", shape = w.shape, color = w.color, picture = w.picture, draw = w.draw,
                when = function() return live_in(sp, w.when) end,
                on_click = function()
                    local st = state(sp)
                    local to, tf = scene_and_facing(sp, w.to)
                    if to then
                        st.way_taken = i
                        neo.go(to, tf)
                    else
                        local lw = live_entry(sp, "ways", w, i)
                        emit(sp, "step", "walker", { from = S.scene, way = place.id })
                        outcome(sp, lw.outcome, lw.text)
                        settle(sp)
                    end
                end }
            if add_place(sp, s, f, place) then sp.injected[key] = true else all = false end
        end
    end
    for _, spot in ipairs(sp.spots) do
        local key = "spot:" .. spot.id
        if not sp.injected[key] then
            local s, f = scene_name(sp, spot.scene), spot.facing
            local place = { id = spot.id, rect = spot.rect, poly = spot.poly, label = spot.label, pointer = spot.pointer,
                shape = spot.shape, color = spot.color, picture = spot.picture, draw = spot.draw, look = spot.look,
                when = function() return live_in(sp, spot.when) end,
                on_click = function() spot_click(sp, spot) end,
                on_item = function(item)
                    if spot.needs and item == spot.needs then
                        spot_click(sp, spot, item)
                        return true
                    end
                    return false
                end }
            if add_place(sp, s, f, place) then
                sp.injected[key] = true
                sp.spot_place[spot.id] = place
            else
                all = false
            end
        end
    end
    for _, pt in ipairs(sp.patrols) do
        local pid = "patrol:" .. pt.id
        for _, r in ipairs(round_of(pt)) do
            local s = scene_name(sp, r.scene)
            local key = pid .. "@" .. s
            if not sp.injected[key] then
                local place = { id = pid, decor = true, rect = pt.rect or { 360, 160, 90, 220 }, picture = pt.picture,
                    shape = (pt.picture == nil) and (pt.shape or "person") or pt.shape, color = pt.color or "red", text = pt.label,
                    when = function()
                        state(sp)
                        return K.get(sp.p, pid, "scene") == s
                    end }
                if add_place(sp, s, nil, place) then sp.injected[key] = true else all = false end
            end
        end
    end
    sp.prepared = all
end

-- ── watching the walker ─────────────────────────────────────────────────────
local function find_way(sp, from, from_facing, to)
    local st = state(sp)
    if st.way_taken then
        local i = st.way_taken
        st.way_taken = nil
        return live_entry(sp, "ways", sp.ways[i], i), i
    end
    for i, w in ipairs(sp.ways) do
        local a, af = scene_and_facing(sp, w.from)
        local b = scene_and_facing(sp, w.to)
        if a == from and b == to and (af == nil or af == from_facing) then return live_entry(sp, "ways", w, i), i end
    end
    return nil
end

local function visit(sp, scene)
    local id = node_of(scene)
    K.set(sp.p, id, "visited", (tonumber(K.get(sp.p, id, "visited")) or 0) + 1)
end

local function place_walker(sp, scene, facing)
    local p = sp.p
    K.set(p, "walker", "scene", scene)
    K.set(p, "walker", "facing", facing)
    K.set(p, "walker", "node", node_of(scene))
end

local function unhide(sp)
    local st = state(sp)
    local w = walker(st)
    if w.hidden then
        K.set(sp.p, w.hidden, "hidden", false)
        K.set(sp.p, "walker", "hidden", nil)
    end
end

-- The grid's ways out: reached, they lead out as `on_out` says.
local function at_out(sp, scene)
    local d = D(sp)
    if not sp.grid then return false end
    for _, o in ipairs(as_list(d.outs)) do
        if scene_name(sp, o) == scene then
            emit(sp, "out", "walker", { at = scene })
            local how = d.on_out or "start"
            if how == "leave" then leave(sp)
            elseif how == "lose" then lose(sp)
            else outcome(sp, "start", d.out_text) end
            return true
        end
    end
    return false
end

local function watch(sp)
    prepare(sp)
    local st = state(sp)
    local p = sp.p
    local w = walker(st)
    local scene, facing = S.scene, S.facing
    if scene ~= nil and sp.scenes[scene] then
        if not w.inside then
            K.set(p, "walker", "inside", true)
            local from = w.outside
            place_walker(sp, scene, facing)
            st.warp = nil
            st.log = { scene }
            visit(sp, scene)
            emit(sp, "step", "walker", { from = from, to = scene })
            if not st.done then settle(sp) end
        elseif w.scene ~= scene then
            local from, from_facing = w.scene, w.facing
            unhide(sp)
            place_walker(sp, scene, facing)
            if st.warp and st.warp.scene == scene then
                st.warp = nil
                st.log = { scene }
                visit(sp, scene)
                return
            end
            st.warp = nil
            st.steps = st.steps + 1
            K.set(p, "walker", "steps", (tonumber(w.steps) or 0) + 1)
            st.log[#st.log + 1] = scene
            visit(sp, scene)
            local way, i = find_way(sp, from, from_facing, scene)
            emit(sp, "step", "walker", { from = from, to = scene, way = way and (way.id or (sp.id .. ":way:" .. i)) or nil })
            if st.done then return end
            if not at_out(sp, scene) then
                if way and way.outcome ~= nil then
                    outcome(sp, way.outcome, way.text)
                elseif not way and D(sp).strict_ways then
                    outcome(sp, "start", D(sp).wrong_text)
                end
            end
            settle(sp)
        elseif w.facing ~= facing then
            local from = w.facing
            K.set(p, "walker", "facing", facing)
            if st.warp and st.warp.scene == scene then
                st.warp = nil
                return
            end
            emit(sp, "turn", "walker", { from = from, to = facing })
            if not st.done then settle(sp) end
        end
    else
        if w.inside then
            K.set(p, "walker", "inside", false)
            unhide(sp)
            emit(sp, "out", "walker", { to = scene })
            if D(sp).keep == "inside" and not st.done then reset(sp) end
        end
        w = walker(state(sp))
        w.outside = scene
    end
end

local function looks(sp)
    if not S.scene or not sp.scenes[S.scene] then return end
    state(sp)
    for _, spot in ipairs(sp.spots) do
        local place = sp.spot_place[spot.id]
        if place and scene_name(sp, spot.scene) == S.scene then refresh_spot(sp, spot, place) end
    end
end

-- ── patrols and time ────────────────────────────────────────────────────────
local function tick(sp, ms)
    local st = state(sp)
    local d = D(sp)
    local w = walker(st)
    if not w.inside and not d.patrols_outside then return end
    if w.inside then
        st.time = st.time + ms
        if type(d.lose) == "table" and d.lose.time_ms then check_lose(sp) end
    end
    local p = sp.p
    for n, base in ipairs(sp.patrols) do
        local pt = live_entry(sp, "patrols", base, n)
        local pid = "patrol:" .. pt.id
        local v = st.parts[pid] and st.parts[pid].values
        local round = round_of(pt)
        if v and #round > 0 then
            v.t = (v.t or 0) + ms
            local guard = 0
            while guard < 64 do
                guard = guard + 1
                local here = round[v.index] or round[1]
                local step_ms = here.ms or pt.step_ms or 3000
                if v.t < step_ms or v.stopped then break end
                v.t = v.t - step_ms
                local nxt = v.index + (v.dir or 1)
                if nxt > #round or nxt < 1 then
                    local loop = pt.loop or "loop"
                    if loop == "pingpong" and #round > 1 then
                        v.dir = -(v.dir or 1)
                        nxt = v.index + v.dir
                    elseif loop == "once" then
                        v.stopped = true
                        nxt = v.index
                    else
                        nxt = 1
                    end
                end
                if nxt ~= v.index then
                    local from = v.scene
                    K.set(p, pid, "index", nxt)
                    K.set(p, pid, "scene", scene_name(sp, round[nxt].scene))
                    emit(sp, "step", pid, { from = from, to = v.scene })
                end
            end
            if w.inside and v.scene == S.scene and not w.hidden and not st.done then
                v.exposed = (v.exposed or 0) + ms
                if v.exposed >= (pt.grace_ms or 0) then
                    v.exposed = -(pt.cooldown_ms or 1500)
                    emit(sp, "caught", pid, { scene = S.scene })
                    local o = pt.on_seen
                    if o == nil then o = "start" end
                    outcome(sp, o, pt.seen_text or R.say_text("seen"))
                    settle(sp)
                end
            elseif (v.exposed or 0) > 0 then
                v.exposed = 0
            end
        end
    end
end

local function busy() return R.puzzle ~= nil or R.talk ~= nil or R.caption ~= nil or R.panel ~= nil or R.ending ~= nil end

-- (After every change of scene asked for is made, each scene puzzle looks where the player is now; a change its
-- outcome asks for is made at once.)
K.around("apply_pending", "scene_puzzles", 45, function(apply)
    for _ = 1, 3 do
        apply()
        for _, id in ipairs(ORDER) do watch(PUZZLES[id]) end
        if not R.pending then break end
    end
    for _, id in ipairs(ORDER) do looks(PUZZLES[id]) end
end)

K.around("advance_timers", "scene_puzzles", 45, function(advance, ms)
    advance(ms)
    if busy() then return end
    for _, id in ipairs(ORDER) do tick(PUZZLES[id], ms) end
end)

-- ── the goal kinds ──────────────────────────────────────────────────────────
-- Where the walker is: a scene puzzle's walker, else the player.
local function where(p)
    local sp = p.scene_puzzle
    if sp then
        local w = walker(state(sp))
        return w.inside and w.scene or nil, w.facing, sp
    end
    return S.scene, S.facing, nil
end

K.register("goal", "at_scene", {
    schema = {
        { id = "scene", type = "list", group = "goal", label = "Scenes (any of them)", help = "The scenes the player must be in (any of them)." },
        { id = "facing", type = "text", group = "goal", label = "Facing", help = "The way the player must be facing there." },
    },
    check = function(p, spec)
        local s, f, sp = where(p)
        if not s then return false, 0 end
        for _, want in ipairs(as_list(spec.scene)) do
            if (sp and scene_name(sp, want) or want) == s and (spec.facing == nil or spec.facing == f) then return true, 1 end
        end
        return false, 0
    end,
})

K.register("goal", "walked", {
    schema = {
        { id = "list", type = "list", group = "goal", label = "Scenes walked, in order", help = "The scenes that must be walked through, in order." },
        { id = "mode", type = "choice", choices = { "rolling", "strict" }, default = "rolling", group = "goal", help = "rolling: the last scenes walked, in order; strict: from the start, in order." },
    },
    check = function(p, spec)
        local sp = p.scene_puzzle
        if not sp then return false, 0 end
        local log = state(sp).log
        local want = {}
        for i, s in ipairs(as_list(spec.list)) do want[i] = scene_name(sp, s) end
        if #want == 0 then return false, 0 end
        if spec.mode == "strict" then
            local n = 0
            for i = 1, math.min(#log, #want) do
                if log[i] ~= want[i] then break end
                n = i
            end
            return #log == #want and n == #want, n / #want
        end
        local best = 0
        for k = #want, 1, -1 do
            local ok = #log >= k
            for j = 1, k do
                if not ok then break end
                if log[#log - k + j] ~= want[j] then ok = false end
            end
            if ok then best = k break end
        end
        return best == #want, best / #want
    end,
})

K.register("goal", "visited", {
    schema = {
        { id = "scenes", type = "list", group = "goal", label = "Scenes (or all)", help = "The scenes that must be visited; none: all of them." },
        { id = "count", type = "int", min = 1, group = "goal", label = "How many (default: every one)", help = "How many of them must be visited; none: every one." },
    },
    check = function(p, spec)
        local sp = p.scene_puzzle
        if not sp then return false, 0 end
        state(sp)
        local list = {}
        if spec.scenes == nil or spec.scenes == "all" then list = sp.scene_list
        else for i, s in ipairs(as_list(spec.scenes)) do list[i] = scene_name(sp, s) end end
        local n = 0
        for _, s in ipairs(list) do
            if (tonumber(K.get(sp.p, node_of(s), "visited")) or 0) > 0 then n = n + 1 end
        end
        local need = spec.count or #list
        return need > 0 and n >= need, need > 0 and math.min(1, n / need) or 0
    end,
})

-- ── declaring ───────────────────────────────────────────────────────────────
-- The grid's scenes: a scene a place, ID:R:C, with the facings N, E, S and W; a facing that looks down an open way
-- has a Forward place, and the sign there (signs["R:C:F"]) is written on the wall ahead.
local function build_grid(sp)
    local d = sp.def
    local tp = topology(sp)
    local views, signs, words = type(d.views) == "table" and d.views or {}, type(d.signs) == "table" and d.signs or {},
        type(d.descriptions) == "table" and d.descriptions or {}
    for _, cell in ipairs(K.places(tp, "grid")) do
        local r, c = cell:match("^cell:(%d+):(%d+)$")
        local scene = sp.id .. ":" .. r .. ":" .. c
        local facings = {}
        for _, F in ipairs(FACINGS) do
            local key = r .. ":" .. c .. ":" .. F
            local places = {}
            local nxt = K.step(tp, cell, DIR[F])
            if nxt then
                local to = scene_of_cell(sp, nxt)
                places[#places + 1] = R.fix_place({ id = "fwd", label = d.fwd_label or R.say_text("forward"),
                    rect = d.fwd_rect or { 300, 120, 200, 240 }, shape = d.fwd_shape or "door", color = d.fwd_color or "wood",
                    pointer = "go", draw = d.fwd_draw, on_click = function() neo.go(to, F) end }, 1)
            end
            if signs[key] then
                places[#places + 1] = R.fix_place({ id = "sign", decor = true, rect = d.sign_rect or { 310, 40, 180, 40 },
                    shape = "panel", color = d.sign_color or "wood", text = signs[key], size = 16 }, 2)
            end
            facings[#facings + 1] = { id = F, picture = views[key], description = words[key], places = places }
        end
        neo.scene(scene, { facings = facings, color = d.color or "stone", music = d.music, start_facing = d.facing or "N" })
    end
end

local SCHEMA = {
    { id = "scenes", type = "list", group = "board", label = "The scenes it covers", help = "The game's scenes the puzzle covers, which the player walks through." },
    { id = "grid", type = "grid", group = "board", label = "A grid of scenes it builds (rows, cols, walls, holes, mask)", help = "A grid of scenes the puzzle builds itself: { rows, cols, walls, holes, mask }, a scene for each place and facing." },
    { id = "start", type = "text", group = "board", label = "The start (scene, scene:facing, or R:C)", help = "Where the player begins: a scene, scene:facing, or a grid place R:C." },
    { id = "facing", type = "text", group = "board", label = "Facing at the start (a grid's: N, E, S or W)", help = "The way the player faces at the start on a grid: N, E, S or W." },
    { id = "rows", type = "int", min = 1, group = "grid", label = "The grid's rows (or in grid)", help = "The grid's rows, if not given in grid." },
    { id = "cols", type = "int", min = 1, group = "grid", label = "The grid's columns (or in grid)", help = "The grid's columns, if not given in grid." },
    { id = "walls", type = "grid", by_level = true, group = "grid", label = "The grid's walls (B2's forms)", help = "Walls between the grid's places, in any of the grid structure's forms." },
    { id = "holes", type = "grid", group = "grid", label = "Places left out (R:C)", help = "Places of the grid left out, each R:C." },
    { id = "ways", type = "list", group = "ways", label = "Ways (from, to, rect, label, outcome, text)", help = "The ways between scenes: { from, to, rect, label, outcome, text }." },
    { id = "strict_ways", type = "bool", default = false, group = "ways", label = "A step along no way is wrong", help = "On: a step that goes along no way is a wrong try." },
    { id = "exit", type = "list", group = "grid", label = "Ways out that solve it (R:C)", help = "Ways out of the grid that solve the puzzle (each R:C beside the edge)." },
    { id = "outs", type = "list", group = "grid", label = "Wrong ways that lead out (R:C)", help = "Wrong ways that lead out of the grid (each R:C)." },
    { id = "on_out", type = "choice", choices = { "start", "leave", "lose" }, default = "start", group = "grid", help = "A wrong way out: back to the start, out of the puzzle, or the puzzle lost." },
    { id = "out_text", type = "text", group = "grid", label = "Said as a wrong way leads out", help = "Said as a wrong way leads out." },
    { id = "views", type = "list", group = "grid", label = "Pictures by place and facing (R:C:F)", help = "The picture of each grid place by facing: { [R:C:F] = picture }." },
    { id = "signs", type = "list", group = "grid", label = "Signs by place and facing (R:C:F)", help = "Signs shown at a grid place by facing: { [R:C:F] = text }." },
    { id = "descriptions", type = "list", group = "grid", label = "Descriptions by place and facing (R:C:F)", help = "What is said of each grid place by facing: { [R:C:F] = text }." },
    { id = "fwd_rect", type = "list", group = "grid", label = "The Forward place's box", help = "The box of the Forward place in each grid scene." },
    { id = "fwd_label", type = "text", group = "grid", label = "The Forward place's label", help = "The label of the Forward place." },
    { id = "sign_rect", type = "list", group = "grid", label = "The sign's box", help = "The box a sign is shown in." },
    { id = "color", type = "text", group = "grid", label = "The scenes' color", help = "The color of the grid's scenes where no picture is given." },
    { id = "leave_to", type = "text", group = "board", label = "Where leaving goes (else where it was entered from)", help = "The scene leaving the puzzle goes to; none: the one it was entered from." },
    { id = "spots", type = "list", group = "spots", label = "Spots (id, scene, facing, rect, kind press|dig|hide, depth, pile, find, needs, looks, outcome)", help = "Spots in the scenes: { id, scene, facing, rect, kind (press, dig or hide), depth, pile, find, needs, looks, outcome }." },
    { id = "patrols", type = "list", group = "patrols", label = "Patrols (id, route, step_ms, loop, rect, picture, grace_ms, on_seen, seen_text)", help = "Watchers that walk routes through the scenes: { id, route, step_ms, loop, rect, picture, grace_ms, on_seen, seen_text }." },
    { id = "patrols_outside", type = "bool", default = false, group = "patrols", label = "Patrols go on while the player is elsewhere", help = "On: patrols go on walking while the player is in other scenes." },
    { id = "goals", type = "list", group = "rules", label = "Goals (predicates)", help = "Predicates (the base's goal kinds) that must hold for it to be solved." },
    { id = "answers", type = "list", group = "rules", label = "More answers", help = "Other answers, each with its own goals or answer and its own outcome (a flag, a reward, or the solve)." },
    { id = "lose", type = "list", group = "rules", label = "Lost after (tries, steps, time_ms, when, outcome)", help = "When the puzzle is lost (after so many tries, moves, errors or ms, or when a condition holds) and the outcome then; without an outcome it resets." },
    { id = "keep", type = "choice", choices = { "always", "inside" }, default = "always", group = "rules", label = "State kept", help = "always: its state is kept while the player is away; inside: kept only while within its scenes." },
    { id = "wrong_text", type = "text", group = "words", help = "Said on a wrong try." },
    { id = "solved_text", type = "text", group = "words", help = "Said as the puzzle is solved." },
    { id = "on_solve", type = "function", form = "text", group = "outcomes", label = "On solving (a handler)", help = "A handler run as the puzzle is solved." },
    { id = "on_wrong", type = "function", form = "text", group = "outcomes", label = "On a wrong try (a handler)", help = "A handler run on a wrong try." },
    { id = "on_lose", type = "function", form = "text", group = "outcomes", label = "On losing (a handler)", help = "A handler run as the puzzle is lost." },
    { id = "levels", type = "list", group = "levels", label = "Settings by level", help = "Settings by level: options changed at each difficulty." },
    { id = "easier", type = "list", group = "levels", label = "Settings for easier puzzles", help = "Settings for the player's Easier puzzles option." },
}
for _, o in ipairs(SCHEMA) do
    if o.id == "ways" or o.id == "spots" or o.id == "patrols" or o.id == "lose" or o.id == "goals" or o.id == "exit" or o.id == "outs" then o.by_level = true end
end
K.scene_puzzle_schema = SCHEMA

local function declare(id, def)
    if type(id) ~= "string" or id == "" then error("neo.scene_puzzle needs a name", 3) end
    if type(def) ~= "table" then error("neo.scene_puzzle " .. id .. " needs a table", 3) end
    if PUZZLES[id] then error("the scene puzzle " .. id .. " is declared twice", 3) end
    local ok, why = K.check_schema(SCHEMA)
    if not ok then error(why, 3) end
    for _, line in ipairs(K.check_options(SCHEMA, def)) do R.log("kit: scene puzzle " .. id .. ": " .. line) end
    local sp = { id = id, def = def, scenes = {}, scene_list = {}, ways = {}, spots = {}, patrols = {}, injected = {},
        spot_place = {} }
    sp.p = { def = { id = id }, kind = "scene_puzzle", kit = { on = {}, depth = 0 }, state = { parts = {} }, by_id = {},
        clock = 0, scene_puzzle = sp }
    if type(def.grid) == "table" then
        sp.grid = { rows = def.grid.rows or def.rows, cols = def.grid.cols or def.cols, walls = def.grid.walls or def.walls,
            holes = def.grid.holes, mask = def.grid.mask }
    elseif def.rows and def.cols then
        sp.grid = { rows = def.rows, cols = def.cols, walls = def.walls, holes = def.holes, mask = def.mask }
    end
    -- (Ways, spots and patrols are the definition's own: settings by level change their outcomes and timings.)
    for i, w in ipairs(type(def.ways) == "table" and def.ways or {}) do sp.ways[i] = w end
    for i, s in ipairs(type(def.spots) == "table" and def.spots or {}) do
        local spot = copy(s)
        spot.id = spot.id or ("spot:" .. i)
        sp.spots[i] = spot
    end
    for i, pt in ipairs(type(def.patrols) == "table" and def.patrols or {}) do
        local t = copy(pt)
        t.id = t.id or tostring(i)
        sp.patrols[i] = t
    end
    if sp.grid then
        build_grid(sp)
        for _, cell in ipairs(K.places(topology(sp), "grid")) do
            local s = scene_of_cell(sp, cell)
            sp.scenes[s] = true
            sp.scene_list[#sp.scene_list + 1] = s
        end
    end
    for _, s in ipairs(as_list(def.scenes)) do
        if not sp.scenes[s] then
            sp.scenes[s] = true
            sp.scene_list[#sp.scene_list + 1] = s
        end
    end
    local by = sp.p.by_id
    by.walker = { id = "walker" }
    for _, s in ipairs(sp.scene_list) do by[node_of(s)] = { id = node_of(s), groups = { "nodes" } } end
    for _, spot in ipairs(sp.spots) do
        by[spot.id] = { id = spot.id, allowed = spot.allowed, wrap = spot.wrap, groups = spot.groups, kind = spot.kind }
    end
    for _, pt in ipairs(sp.patrols) do by["patrol:" .. pt.id] = { id = "patrol:" .. pt.id, groups = { "patrols" } } end

    local h = { id = id, p = sp.p }
    function h:state() return state(sp) end
    function h:at() local w = walker(state(sp)) return w.scene, w.facing end
    function h:go() local s, f = start_of(sp) neo.go(s, f) end
    function h:reset(go) reset(sp, go) end
    function h:solve() solve(sp) end
    function h:wrong(text) wrong(sp, text) check_lose(sp) end
    function h:lose() lose(sp) end
    function h:outcome(o) outcome(sp, o) settle(sp) end
    function h:topology() return topology(sp) end
    -- The shortest way between two scenes of the puzzle, as scenes (both ends), or nil.
    function h:path(a, b)
        local tp = topology(sp)
        local from, to = scene_name(sp, a), scene_name(sp, b)
        if sp.grid then from, to = cell_of_scene(sp, from), cell_of_scene(sp, to) else from, to = node_of(from), node_of(to) end
        local path = K.path(tp, from, to)
        if not path then return nil end
        local out = {}
        for i, place in ipairs(path) do
            out[i] = sp.grid and scene_of_cell(sp, place) or place:gsub("^node:", "")
        end
        return out
    end
    sp.handle = h
    sp.p.handle = h
    PUZZLES[id] = sp
    ORDER[#ORDER + 1] = id
    return h
end

function K.scene_puzzle(id, def)
    if def == nil then
        local sp = PUZZLES[id]
        return sp and sp.handle or nil
    end
    return declare(id, def)
end

-- The scene puzzles a scene belongs to, as handles.
function K.scene_puzzles_of(scene)
    local out = {}
    for _, id in ipairs(ORDER) do
        if PUZZLES[id].scenes[scene] then out[#out + 1] = PUZZLES[id].handle end
    end
    return out
end

function neo.scene_puzzle(id, def)
    if def == nil then return function(d) return declare(id, d) end end
    return declare(id, def)
end

-- The schemas the kit gives the editor, with the scene puzzle's options as `scene_puzzle`.
local schemas = K.schemas
function K.schemas()
    local out = schemas()
    out.scene_puzzle = { schema = SCHEMA }
    return out
end
end
