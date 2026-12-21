-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: runners (shows, clocks, spawners, movers, schedules) ────────────
-- Runners act over the puzzle's time on their own. A `make` definition lists them in `runners`, each
-- { kind = "show"|"clock"|"spawner"|"mover"|"schedule", id = ..., <the kind's options> }, and every runner takes:
--   id          its name (default "runner<N>"): the part ids it makes and the steps that start or stop it use it
--   start       "open" (as the puzzle opens: the default), "event" (when `start_on` happens) or "never" (only by a
--               step's `start`)
--   start_on    { event = NAME, part = ID } (or a list of them): starts it (again, from the beginning) when that
--               event happens (on that part, if one is named)
--   stop_on     the same: stops it
--   after_ms    waits so long after starting before it runs
--   then        steps run as it finishes (below)
--   keep_on_reset  true: a reset of the puzzle leaves it as it is (else it begins again as it began)
-- A runner's time is the puzzle's: it stands still while a caption shows, as every puzzle's does.
--
-- Steps are what runners do, as data. A step is a table with any of these, done in this order:
--   light = SEL (for_ms)        lit for for_ms (default 500), or until put out
--   unlight = SEL
--   press = SEL (for_ms)        shown pressed for for_ms (default 300); its action does not run
--   act = SEL                   the part's action runs as if the player clicked it
--   show = SEL, hide = SEL      the part shown or hidden
--   move = SEL, to = {x, y} | ID, ms   the part glides there (top left at x, y; or centered on the part ID)
--   set = { NAME = VALUE }, add = { NAME = N }   the values of the parts that `part` names
--   emit = EVENT, part = SEL, data = {...}       an event raised (once for each part named, or once with none)
--   sound = NAME, say = TEXT
--   flag = NAME, unflag = NAME, var = { NAME = VALUE }
--   start = RUNNER, stop = RUNNER, pause = RUNNER, resume = RUNNER, flip = RUNNER (a clock turned over)
--   solve = true, wrong = true | TEXT, lose = true
-- SEL is a part's id, a list of ids, or a selector (as part values read them: "group:row1", "all"...).
do
local K = R.kit

for _, e in ipairs({ "started", "finished", "spawned", "removed", "arrived", "caught", "timeout", "flipped", "drawn" }) do K.add_event(e) end

-- ── what runners share ──────────────────────────────────────────────────────
-- p.kit.runners: list (the runners in order), by_id, boxes (each part's box as last drawn), links (each part's own
-- links), managed (parts a mover or a glide places), at (where they are), home (where they began), hidden, glides.
local function RS(p) return p.kit and p.kit.runners end

-- The ids a selector names, from the parts drawn last.
local function select(p, sel)
    if sel == nil then return {} end
    if type(sel) == "table" then
        local out = {}
        for _, s in ipairs(sel) do
            for _, id in ipairs(select(p, s)) do out[#out + 1] = id end
        end
        return out
    end
    sel = tostring(sel)
    if K.select then
        local ids = K.select(p, sel)
        if type(ids) == "table" and #ids > 0 then return ids end
    end
    local rn = RS(p)
    local boxes = rn and rn.boxes or {}
    local out = {}
    if sel == "all" then
        for _, id in ipairs(rn and rn.order or {}) do out[#out + 1] = id end
        return out
    end
    local group = sel:match("^group:(.+)$")
    if group then
        for _, id in ipairs(rn and rn.order or {}) do
            for _, g in ipairs(boxes[id].groups or {}) do
                if g == group then out[#out + 1] = id break end
            end
        end
        if #out > 0 then return out end
    end
    return { sel }
end
K.runner_select = select

local function center(b) return b.x + b.w / 2, b.y + b.h / 2 end

-- A part's place now: managed by a runner, else as last drawn.
local function box_of(p, id)
    local rn = RS(p)
    local b = rn.boxes[id]
    local at = rn.at[id]
    if b and at then return { x = at.x, y = at.y, w = b.w, h = b.h } end
    return b
end

-- A part placed by runners from now on: its home is where it was first drawn, a layout's x and y counted (so a
-- layout moves its start).
local function manage(p, id)
    local rn = RS(p)
    if rn.at[id] then return true end
    local b = rn.boxes[id]
    if not b then return false end
    rn.at[id] = { x = b.x, y = b.y }
    if not rn.home[id] then rn.home[id] = { x = b.x, y = b.y, pos = K.get(p, id, "pos") } end
    rn.managed[id] = true
    return true
end

local function place(p, id, x, y)
    local rn = RS(p)
    rn.at[id] = { x = x, y = y }
    K.set(p, id, "x", math.floor(x + 0.5))
    K.set(p, id, "y", math.floor(y + 0.5))
end

-- A structure's place (a table of its facts), or nil.
local function struct_place(p, id)
    local info = K.place and K.place(p, id)
    return type(info) == "table" and info or nil
end

-- A part's neighbors to step to: a structure's place's (across no wall), else its own `links`, else for a grid's
-- cell (cell:R:C) the cells above, right, below and left of it that are drawn.
local function neighbors(p, id)
    if K.neighbors and struct_place(p, id) then return K.neighbors(p, id) or {} end
    local rn = RS(p)
    if rn.links[id] then return rn.links[id] end
    local r, c = tostring(id):match("^cell:(%-?%d+):(%-?%d+)$")
    local out = {}
    if r then
        r, c = tonumber(r), tonumber(c)
        for _, d in ipairs({ { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } }) do
            local n = "cell:" .. (r + d[1]) .. ":" .. (c + d[2])
            if rn.boxes[n] then out[#out + 1] = n end
        end
    end
    return out
end

local DIRS = { up = { -1, 0 }, right = { 0, 1 }, down = { 1, 0 }, left = { 0, -1 } }
local TURN_RIGHT = { up = "right", right = "down", down = "left", left = "up" }
local TURN_LEFT = { up = "left", left = "down", down = "right", right = "up" }
local BACK = { up = "down", down = "up", left = "right", right = "left" }

-- The cell next to a grid's cell in a direction, if it is drawn and a neighbor.
local function cell_toward(p, id, dir)
    if struct_place(p, id) and K.step then return K.step(p, id, dir) end
    local r, c = tostring(id):match("^cell:(%-?%d+):(%-?%d+)$")
    local d = DIRS[dir]
    if not r or not d then return nil end
    local n = "cell:" .. (tonumber(r) + d[1]) .. ":" .. (tonumber(c) + d[2])
    for _, x in ipairs(neighbors(p, id)) do
        if x == n then return n end
    end
    return nil
end

-- The first step of a shortest way from one place to another over neighbors (not through `blocked`), and its length.
local function way(p, from, to, blocked)
    if from == to then return nil, 0 end
    local came, queue, head = { [from] = from }, { from }, 1
    while queue[head] do
        local at = queue[head]
        head = head + 1
        for _, n in ipairs(neighbors(p, at)) do
            if not came[n] and not (blocked and blocked[n] and n ~= to) then
                came[n] = at
                if n == to then
                    local step, len = n, 1
                    while came[step] ~= from do step, len = came[step], len + 1 end
                    return step, len
                end
                queue[#queue + 1] = n
            end
        end
    end
    return nil, nil
end

-- Lengths of the shortest ways from a place to every place reached.
local function distances(p, from)
    local d, queue, head = { [from] = 0 }, { from }, 1
    while queue[head] do
        local at = queue[head]
        head = head + 1
        for _, n in ipairs(neighbors(p, at)) do
            if not d[n] then
                d[n] = d[at] + 1
                queue[#queue + 1] = n
            end
        end
    end
    return d
end

-- ── steps ───────────────────────────────────────────────────────────────────
local start_runner, stop_runner

local function glide(p, id, tx, ty, ms)
    local rn = RS(p)
    if not manage(p, id) then return end
    local at = rn.at[id]
    if (ms or 0) <= 0 then
        place(p, id, tx, ty)
        return
    end
    rn.glides[id] = { fx = at.x, fy = at.y, tx = tx, ty = ty, t = 0, ms = ms }
end

function K.run_steps(p, steps, ctx)
    if type(steps) ~= "table" then return end
    if steps[1] == nil and next(steps) ~= nil then steps = { steps } end
    for _, s in ipairs(steps) do
        if R.puzzle ~= p or not p.kit then return end
        if type(s) == "table" then K.run_step(p, s, ctx) end
    end
end

function K.run_step(p, s, ctx)
    local rn = RS(p)
    if not rn then return end
    for _, id in ipairs(select(p, s.light)) do
        local ps = R.part_state(p, id)
        if s.for_ms == false then ps.lit = true else ps.lit_until = p.clock + (s.for_ms or 500) end
    end
    for _, id in ipairs(select(p, s.unlight)) do p.unlight(id) end
    for _, id in ipairs(select(p, s.press)) do
        local ps = R.part_state(p, id)
        ps.down, ps.release_at = true, p.clock + (s.for_ms or 300)
    end
    for _, id in ipairs(select(p, s.act)) do
        local part = p.by_id and p.by_id[id]
        if part and part.act then R.press_part(p, part) end
    end
    for _, id in ipairs(select(p, s.show)) do rn.hidden[id] = nil end
    for _, id in ipairs(select(p, s.hide)) do rn.hidden[id] = true end
    if s.move then
        local tx, ty
        if type(s.to) == "table" then
            tx, ty = s.to[1] or s.to.x, s.to[2] or s.to.y
        elseif s.to then
            local b = box_of(p, s.to)
            if b then tx, ty = center(b) end
        end
        for _, id in ipairs(select(p, s.move)) do
            local b = rn.boxes[id]
            if b and tx then
                local x, y = tx, ty
                if type(s.to) ~= "table" then x, y = tx - b.w / 2, ty - b.h / 2 end
                glide(p, id, x, y, s.ms)
            end
        end
    end
    if type(s.set) == "table" or type(s.add) == "table" then
        for _, id in ipairs(select(p, s.part)) do
            for name, v in pairs(type(s.set) == "table" and s.set or {}) do K.set(p, id, name, v) end
            for name, n in pairs(type(s.add) == "table" and s.add or {}) do
                K.set(p, id, name, (tonumber(K.get(p, id, name)) or 0) + n)
            end
        end
    end
    if s.emit then
        local ids = s.part and select(p, s.part) or { false }
        for _, id in ipairs(ids) do K.emit(p, s.emit, id or nil, s.data) end
    end
    if s.sound then neo.sound(s.sound) end
    if s.say then neo.say("player", s.say) end
    if s.flag then S.flags[s.flag] = true end
    if s.unflag then S.flags[s.unflag] = nil end
    if type(s.var) == "table" then
        for name, v in pairs(s.var) do neo.var[name] = v end
    end
    if s.start then start_runner(p, s.start) end
    if s.stop then stop_runner(p, s.stop) end
    if s.pause and rn.by_id[s.pause] then rn.by_id[s.pause].paused = true end
    if s.resume and rn.by_id[s.resume] then rn.by_id[s.resume].paused = nil end
    if s.flip then K.runner_flip(p, s.flip) end
    if s.solve then K.solve(p) end
    if s.wrong then K.wrong(p, type(s.wrong) == "string" and s.wrong or nil) end
    if s.lose then K.lose(p) end
end

-- ── running ─────────────────────────────────────────────────────────────────
local function finish(p, r)
    if not r.running then return end
    r.running, r.waiting = false, nil
    K.emit(p, "finished", nil, { runner = r.id })
    K.run_steps(p, r.spec["then"], { runner = r.id })
end
K.runner_finish = function(p, id)
    local r = RS(p) and RS(p).by_id[id]
    if r then finish(p, r) end
end

start_runner = function(p, id)
    local rn = RS(p)
    local r = rn and rn.by_id[id]
    if not r then return end
    if r.kind.reset and r.state then r.kind.reset(p, r.spec, r.state) end
    r.running, r.paused = true, nil
    r.waiting = (r.spec.after_ms or 0) > 0 and r.spec.after_ms or nil
    r.state = r.kind.start(p, r.spec, r) or {}
    r.state.runner = r.id
    K.emit(p, "started", nil, { runner = r.id })
end
K.runner_start = start_runner

stop_runner = function(p, id)
    local rn = RS(p)
    local r = rn and rn.by_id[id]
    if r then r.running, r.waiting = false, nil end
end
K.runner_stop = stop_runner

-- A runner turned over (an hourglass): the time it has run becomes the time it has left, and it runs on; one that
-- has finished (or never started) begins again. Only kinds with a `flip` turn over.
function K.runner_flip(p, id)
    local rn = RS(p)
    local r = rn and rn.by_id[id]
    if not (r and r.kind.flip) then return end
    if not r.running or not r.state then
        start_runner(p, id)
        return
    end
    r.kind.flip(p, r.spec, r.state, r)
    K.emit(p, "flipped", nil, { runner = r.id })
end

-- Whether a runner is going (started and not finished).
function K.runner_running(p, id)
    local r = RS(p) and RS(p).by_id[id]
    return r ~= nil and r.running == true
end

-- Whether a show that keeps the player's hands off is playing, or an effect holds the player's input off (each
-- function given to K.hold_input that gives true just now).
function K.input_blocked(p)
    for _, held in ipairs(p.kit and p.kit.input_holds or {}) do
        if held(p) then return true end
    end
    local rn = RS(p)
    if not rn then return false end
    for _, r in ipairs(rn.list) do
        if r.running and r.kind.blocks and r.kind.blocks(p, r.spec, r.state) then return true end
    end
    return false
end

-- An effect's own hold on the player's input: while fn(p) gives true, the takes act on nothing.
function K.hold_input(p, fn)
    p.kit.input_holds = p.kit.input_holds or {}
    p.kit.input_holds[#p.kit.input_holds + 1] = fn
end

-- (start_on and stop_on: one { event, part }, or a list of them.)
local function when(p, r, w, fn)
    if type(w) ~= "table" then return end
    if w.event == nil then
        for _, x in ipairs(w) do when(p, r, x, fn) end
        return
    end
    K.on(p, w.event, function(_, _, part)
        if w.part == nil or w.part == part then fn() end
    end)
end

K.base_hook("runners", {
    enter = function(p, m)
        local rn = { list = {}, by_id = {}, boxes = {}, order = {}, links = {}, managed = {}, at = {}, home = {},
            hidden = {}, glides = {} }
        p.kit.runners = rn
        for i, spec in ipairs(type(m.runners) == "table" and m.runners or {}) do
            local kind = type(spec) == "table" and K.runner_kinds[spec.kind or ""]
            if not kind then
                R.log("kit: puzzle " .. tostring(p.def.id) .. ": no runner kind " .. tostring(type(spec) == "table" and spec.kind))
            else
                local opts = K.with_defaults(kind.schema, spec)
                for _, line in ipairs(K.check_options(kind.schema, opts)) do
                    R.log("kit: puzzle " .. tostring(p.def.id) .. ": runner " .. tostring(opts.id or i) .. ": " .. line)
                end
                local r = { id = opts.id or ("runner" .. i), spec = opts, kind = kind, running = false }
                rn.list[#rn.list + 1] = r
                rn.by_id[r.id] = r
                when(p, r, opts.start_on, function() start_runner(p, r.id) end)
                when(p, r, opts.stop_on, function() stop_runner(p, r.id) end)
                if kind.flip then when(p, r, opts.flip_on, function() K.runner_flip(p, r.id) end) end
            end
        end
        for _, r in ipairs(rn.list) do
            if (r.spec.start or "open") == "open" then start_runner(p, r.id) end
        end
    end,
    parts = function(p, m, out)
        local rn = RS(p)
        if not rn then return end
        for _, r in ipairs(rn.list) do
            if r.kind.parts and r.state then r.kind.parts(p, r.spec, r.state, out, r) end
        end
    end,
    -- (Every part's box kept for the runners; managed parts placed; hidden ones hidden; while a show keeps the
    -- player's hands off, no part takes clicks.)
    dress = function(p, m, out)
        local rn = RS(p)
        if not rn then return end
        local blocked = K.input_blocked(p)
        local order = {}
        local layout = K.layout(p)
        for _, part in ipairs(out) do
            local id = part.id
            order[#order + 1] = id
            local at = rn.at[id]
            if at then
                -- (Placed by a runner: the layout's own entry for it takes the place, so that it wins over a layout.)
                layout = K.own_layout(p)
                local entry = {}
                for k, v in pairs(type(layout[id]) == "table" and layout[id] or {}) do entry[k] = v end
                entry.x, entry.y = at.x, at.y
                layout[id] = entry
                part.x, part.y = at.x, at.y
            end
            if rn.hidden[id] then part.hidden = true end
            if blocked then part.act = nil end
            local x, y, w, h = part.x, part.y, part.w or 0, part.h or 0
            local family = tostring(id):match("^([^:]+):")
            for _, f in ipairs({ family and layout[family .. ":*"] or false, layout[id] or false }) do
                if type(f) == "table" then x, y, w, h = f.x or x, f.y or y, f.w or w, f.h or h end
            end
            rn.boxes[id] = { x = x, y = y, w = w, h = h, groups = part.groups }
            if type(part.links) == "table" then rn.links[id] = part.links end
        end
        rn.order = order
        for _, r in ipairs(rn.list) do
            if r.kind.dress and r.state then r.kind.dress(p, r.spec, r.state, out, r) end
        end
    end,
    tick = function(p, ms, m)
        local rn = RS(p)
        if not rn then return end
        for id, g in pairs(rn.glides) do
            g.t = math.min(g.ms, g.t + ms)
            local f = g.t / g.ms
            place(p, id, g.fx + (g.tx - g.fx) * f, g.fy + (g.ty - g.fy) * f)
            if g.t >= g.ms then
                rn.glides[id] = nil
                K.emit(p, "arrived", id, {})
            end
        end
        for _, r in ipairs(rn.list) do
            if R.puzzle ~= p or RS(p) ~= rn then return end
            if r.running and not r.paused then
                local left = ms
                if r.waiting then
                    r.waiting = r.waiting - ms
                    if r.waiting > 0 then left = 0 else left, r.waiting = -r.waiting, nil end
                end
                if left > 0 and r.kind.tick then
                    local state = r.state
                    if r.kind.tick(p, left, r.spec, state, r) == "done" and r.state == state then finish(p, r) end
                end
            end
        end
    end,
    reset = function(p, m)
        local rn = RS(p)
        if not rn then return end
        rn.glides, rn.hidden = {}, {}
        for id, h in pairs(rn.home) do
            local kept = false
            for _, r in ipairs(rn.list) do
                if r.spec.keep_on_reset and r.state and r.state.moves and r.state.moves[id] then kept = true end
            end
            if not kept then
                place(p, id, h.x, h.y)
                if h.pos ~= nil then K.set(p, id, "pos", h.pos) end
            end
        end
        for _, r in ipairs(rn.list) do
            if not r.spec.keep_on_reset then
                if r.kind.reset and r.state then r.kind.reset(p, r.spec, r.state) end
                r.running, r.state, r.waiting, r.paused = false, nil, nil, nil
                if (r.spec.start or "open") == "open" then start_runner(p, r.id) end
            end
        end
    end,
})

-- The options every runner takes.
local function common(own)
    local out = {
        { id = "id", type = "text", label = "Name", help = "The runner's name: the parts it makes and the steps that start or stop it use it." },
        { id = "start", type = "choice", choices = { "open", "event", "never" }, default = "open", group = "Start", help = "open: it starts as the puzzle opens; event: on start_on; never: only when a step starts it." },
        { id = "start_on", type = "list", group = "Start", label = "Starts on (event, part)", help = "The event (and part) that starts it again from the beginning: { event, part }, or a list of them." },
        { id = "stop_on", type = "list", group = "Start", label = "Stops on (event, part)", help = "The event (and part) that stops it: { event, part }, or a list of them." },
        { id = "after_ms", type = "int", min = 0, default = 0, group = "Start", by_level = true, help = "How long it waits after starting before it runs, in milliseconds." },
        { id = "then", type = "list", group = "When it ends", label = "Steps", help = "Steps run as it finishes." },
        { id = "keep_on_reset", type = "bool", default = false, group = "Start", help = "On: a reset leaves it as it is; off: it begins again as it began." },
    }
    for _, o in ipairs(own) do out[#out + 1] = o end
    out[#out + 1] = { id = "kind", type = "text", help = "The kind of runner: show, clock, schedule, draw, spawner or mover." }
    return out
end

-- ── show: a demonstration ───────────────────────────────────────────────────
-- `steps`: in turn, each a part's id (lit for `lit_ms`) or a step (above, with its own `wait_ms`, the time to the
-- next); `step_ms` between steps (default 700); `lit_ms` (default 70% of step_ms); `look` "lit" or "pressed";
-- `block` (default true: the parts take no clicks while it plays); `times` (how many times it plays through).
-- `play`: the steps are read from the board as the show starts, so it plays back what the player has set (a music
-- box): `parts` (a selector) in turn, those that meet `when` (a condition, `part = "self"` the part; default lit)
-- lit and sounded, those that do not a rest; `by` "order" (a part a step), "col" or "row" (the parts of a grid
-- column, or row, together: ids ending R:C); a part's sound is `sounds[ID]`, else `sounds[N]` (N its row with
-- `by = "col"`, its column with `by = "row"`, its place in turn with "order"), else its value `sound`. Or `list` =
-- { part, name }: the ids that part's value lists (a list, or a text with commas), a step each.
local function play_sound(spec, id, n)
    local snd = type(spec.sounds) == "table" and (spec.sounds[id] or spec.sounds[n]) or nil
    return snd
end

local function play_steps(p, play)
    local out = {}
    if type(play.list) == "table" then
        local v = K.get(p, play.list.part, play.list.name or "value")
        local ids = {}
        if type(v) == "table" then ids = v
        elseif type(v) == "string" then for x in v:gmatch("[^,]+") do ids[#ids + 1] = x end end
        for i, id in ipairs(ids) do
            local snd = play_sound(play, tostring(id), i) or K.get(p, tostring(id), "sound")
            out[#out + 1] = { ids = { tostring(id) }, sounds = { snd } }
        end
        return out
    end
    local cond = play.when or { part = "self", state = "lit" }
    local by = play.by or "order"
    local groups, keys = {}, {}
    for i, id in ipairs(select(p, play.parts)) do
        local r, c = tostring(id):match(":(%d+):(%d+)$")
        local key, n = i, i
        if by == "col" and c then key, n = tonumber(c), tonumber(r)
        elseif by == "row" and r then key, n = tonumber(r), tonumber(c) end
        if not groups[key] then
            groups[key] = { ids = {}, sounds = {} }
            keys[#keys + 1] = key
        end
        if K.holds(p, cond, id) then
            local g = groups[key]
            g.ids[#g.ids + 1] = id
            g.sounds[#g.sounds + 1] = play_sound(play, id, n) or K.get(p, id, "sound")
        end
    end
    table.sort(keys)
    for k = keys[1] or 1, keys[#keys] or 0 do out[#out + 1] = groups[k] or { ids = {}, sounds = {} } end
    return out
end

K.register("runner", "show", {
    schema = common({
        { id = "steps", type = "list", default = {}, group = "Show", help = "The steps shown in turn: a part id (shown for lit_ms) or a step with its own wait_ms." },
        { id = "step_ms", type = "int", min = 1, default = 700, group = "Show", by_level = true, help = "The time from one step of the show to the next, in milliseconds." },
        { id = "lit_ms", type = "int", min = 0, group = "Show", by_level = true, help = "How long each part is shown, in milliseconds; none: 70% of step_ms." },
        { id = "look", type = "choice", choices = { "lit", "pressed" }, default = "lit", group = "Show", help = "How a part shows during the show: lit or pressed." },
        { id = "block", type = "bool", default = true, group = "Show", help = "On: while the show plays, no part takes clicks." },
        { id = "times", type = "int", min = 1, default = 1, group = "Show", help = "How many times the show plays through." },
        { id = "play", type = "list", group = "Show", label = "Played back from the board ({ parts, when, by, sounds, list })",
            help = "The steps read as it starts: the parts in turn (by order, grid column or row), those set lit and sounded, the rest rests; or the ids a part's value lists." },
    }),
    start = function(p, spec)
        local st = { at = 0, clock = 0, round = 1 }
        if type(spec.play) == "table" then st.steps = play_steps(p, spec.play) end
        return st
    end,
    blocks = function(p, spec, st) return spec.block ~= false and st.at > 0 end,
    tick = function(p, ms, spec, st)
        local steps = st.steps or spec.steps
        st.clock = st.clock - ms
        while st.clock <= 0 do
            st.at = st.at + 1
            if st.at > #steps then
                if st.round >= (spec.times or 1) then
                    st.at = 0
                    return "done"
                end
                st.round, st.at = st.round + 1, 1
            end
            local s = steps[st.at]
            local wait = spec.step_ms
            local lit = spec.lit_ms or math.floor(spec.step_ms * 0.7)
            if type(s) ~= "table" then
                s = { part = s }
            end
            if s.ids then
                for _, snd in ipairs(s.sounds or {}) do if snd then neo.sound(snd) end end
                s = { part = #s.ids > 0 and s.ids or nil }
            end
            if s.part and not (s.emit or s.set or s.add) then
                local step = {}
                for k, v in pairs(s) do step[k] = v end
                step[spec.look == "pressed" and "press" or "light"] = s.part
                step.for_ms = s.for_ms or lit
                s = step
            end
            K.run_step(p, s, { runner = st.runner })
            if R.puzzle ~= p then return end
            st.clock = st.clock + (s.wait_ms or wait)
        end
    end,
})

-- ── clock: the puzzle's own time ────────────────────────────────────────────
-- `ms` (its length), `dir` "down" (counts down to zero: the default) or "up" (counts up; with `ms`, ends there),
-- `display` "bar", "number" or "none" (part clock:ID), `on_end` "lose" (default), "wrong", "solve" or "none",
-- `end_text` (said on a wrong try), `restart` (begins again as it ends), `timed` (default true: dropped, neither
-- running nor shown, with the player's no_timers option). The part's value is the whole seconds shown. A clock turns
-- over (an hourglass: `flip_on`, or a step's `flip`): the time run so far becomes the time left.
local function clock_ms(spec, st) return spec.dir == "up" and st.ms or math.max(0, (spec.ms or 0) - st.ms) end
-- (Whole seconds as a clock shows them: those left, rounded up; those gone, rounded down.)
local function clock_secs(spec, st)
    if spec.dir == "up" then return math.floor(st.ms / 1000) end
    return math.ceil(clock_ms(spec, st) / 1000)
end

K.register("runner", "clock", {
    schema = common({
        { id = "ms", type = "int", min = 0, default = 30000, group = "Clock", by_level = true, help = "The clock's length, in milliseconds; 0 with dir up: it never ends." },
        { id = "dir", type = "choice", choices = { "down", "up" }, default = "down", group = "Clock", help = "down: it counts the time left; up: the time gone." },
        { id = "display", type = "choice", choices = { "bar", "number", "none" }, default = "bar", group = "Clock", help = "How it shows: a bar at the bottom, a number at the top left, or not at all." },
        { id = "on_end", type = "choice", choices = { "lose", "wrong", "solve", "none" }, default = "lose", group = "Clock", help = "As it runs out: the puzzle is lost, a wrong try (end_text said), solved, or nothing." },
        { id = "end_text", type = "text", group = "Clock", help = "Said as the clock runs out with on_end = wrong." },
        { id = "restart", type = "bool", default = false, group = "Clock", help = "On: it begins again as it ends." },
        { id = "timed", type = "bool", default = true, group = "Clock", help = "On: with the player's No timers option it neither runs nor shows." },
        { id = "flip_on", type = "list", group = "Clock", label = "Turned over on (event, part)",
            help = "{ event, part } or a list: the clock is turned over, its time run so far becoming its time left (an hourglass); one that has run out begins again." },
    }),
    flip = function(p, spec, st, r)
        local total = spec.ms or 0
        if total <= 0 then return end
        st.ms = math.max(0, total - math.min(st.ms, total))
        K.set(p, "clock:" .. r.id, "value", clock_secs(spec, st))
    end,
    start = function(p, spec, r)
        local st = { ms = 0 }
        K.set(p, "clock:" .. r.id, "value", clock_secs(spec, st))
        return st
    end,
    tick = function(p, ms, spec, st, r)
        if spec.timed ~= false and neo.relaxed() then return end
        st.ms = st.ms + ms
        local id = "clock:" .. r.id
        K.set(p, id, "value", clock_secs(spec, st))
        if (spec.ms or 0) > 0 and st.ms >= spec.ms then
            K.emit(p, "timeout", id, { runner = r.id })
            if R.puzzle ~= p or r.state ~= st then return end
            local how = spec.on_end
            if spec.restart then st.ms = 0 end
            if how == "lose" then K.lose(p)
            elseif how == "wrong" then K.wrong(p, spec.end_text or R.say_text("time_up"))
            elseif how == "solve" then K.solve(p)
            end
            if R.puzzle ~= p or r.state ~= st then return end
            if not spec.restart then return "done" end
        end
    end,
    parts = function(p, spec, st, out, r)
        if spec.display == "none" or (spec.timed ~= false and neo.relaxed()) or not r.running then return end
        local a = R.area
        local id = "clock:" .. r.id
        if spec.display == "number" then
            out[#out + 1] = { id = id, x = 10, y = 6, w = 110, h = 34,
                draw = function(look, on, x, y, w, h)
                    local secs = clock_secs(spec, st)
                    neo.draw.fill(x, y, w, h, R.theme.veil)
                    neo.draw.text(string.format("%d:%02d", math.floor(secs / 60), secs % 60), x, y, w, h, look.size or R.theme.text_display,
                        look.text_color or look.color or (secs < 60 and spec.dir ~= "up" and R.theme.danger or R.theme.veil_text), 0, true)
                end }
        else
            out[#out + 1] = { id = id, x = 60, y = a.h - 60, w = a.w - 120, h = 14,
                draw = function(look, on, x, y, w, h)
                    local total = math.max(1, spec.ms or 1)
                    local share = math.max(0, math.min(1, clock_ms(spec, st) / total))
                    neo.draw.fill(x, y, w, h, R.theme.veil)
                    neo.draw.fill(x, y, math.floor(w * share), h, look.color or ((spec.dir == "up" or share > 0.25) and R.theme.veil_text or R.theme.danger))
                end }
        end
    end,
})

-- ── schedule: steps at set times ────────────────────────────────────────────
-- `events`: each a step with `at_ms` (from the start), and optionally `every_ms` and `times` (it comes again so
-- often, so many times; with every_ms and no times, for as long as the schedule runs); `loop_ms` (the whole
-- schedule begins again so often). It ends when nothing more is to come.
K.register("runner", "schedule", {
    schema = common({
        { id = "events", type = "list", default = {}, group = "Schedule", help = "The steps and when they come: each a step with at_ms from the start, and every_ms and times to come again." },
        { id = "loop_ms", type = "int", min = 0, default = 0, group = "Schedule", by_level = true, help = "The whole schedule begins again so often, in milliseconds; 0: it does not." },
    }),
    start = function(p, spec)
        local st = { ms = 0, next = {}, count = {} }
        for i, e in ipairs(spec.events) do st.next[i], st.count[i] = e.at_ms or 0, 0 end
        return st
    end,
    tick = function(p, ms, spec, st)
        st.ms = st.ms + ms
        local any = false
        for i, e in ipairs(spec.events) do
            while st.next[i] and st.next[i] <= st.ms do
                st.count[i] = st.count[i] + 1
                local again = (e.every_ms or 0) > 0 and (e.times == nil or st.count[i] < e.times)
                st.next[i] = again and (st.next[i] + e.every_ms) or nil
                K.run_step(p, e, { runner = st.runner })
                if R.puzzle ~= p or (RS(p) and RS(p).by_id[st.runner].state ~= st) then return end
            end
            if st.next[i] then any = true end
        end
        if not any then
            if (spec.loop_ms or 0) > 0 then
                if st.ms >= spec.loop_ms then
                    st.ms = st.ms - spec.loop_ms
                    for i, e in ipairs(spec.events) do st.next[i], st.count[i] = e.at_ms or 0, 0 end
                end
            else
                return "done"
            end
        end
    end,
})

-- ── spawner: parts that come and go ─────────────────────────────────────────
-- `part` (the part each one is: size, looks, label, groups, kind...; `w`, `h`), `places` (where they come: points
-- {x, y} for their top left, or part ids they come centered over), `order` "random" (default) or "cycle",
-- `every_ms` (default 1000) and `jitter_ms`, `chance` (0 to 1 at each time), `first_ms` (the first's time, default
-- every_ms), `max_alive`, `one_per_place` (default true), `total` (it ends once so many have come and gone),
-- `life_ms` (each goes after so long: `on_expire` steps, run for each with `part` its id), `velocity` {x, y}
-- (points a second; it goes once out of the puzzle), `on_click` "remove" (default), "keep" or "none" (no clicks),
-- `on_click_steps` (run for the part clicked). A part made is `<id>:N` (N counting from 1), its value `kind` its
-- part's kind; each raises `spawned` as it comes and `removed` ({ why = "clicked"|"expired"|"left" }) as it goes.
-- Steps run for one part: "$part" in a step stands for its id, and a step that sets, adds or raises with no `part`
-- names it.
local function expand_part(steps, id)
    if type(steps) ~= "table" then return steps end
    local out = {}
    local list = steps[1] == nil and { steps } or steps
    for i, s in ipairs(list) do
        local t = {}
        for k, v in pairs(s) do t[k] = (v == "$part") and id or v end
        if t.part == nil and (t.set or t.add or t.emit) then t.part = id end
        out[i] = t
    end
    return out
end

local function despawn(p, st, n, why, spec)
    local s = st.alive[n]
    if not s then return end
    st.alive[n] = nil
    st.gone = st.gone + 1
    K.emit(p, "removed", s.id, { runner = st.runner, why = why })
    if why == "expired" then K.run_steps(p, expand_part(spec.on_expire, s.id), { part = s.id }) end
end

-- ── draw: parts drawn by chance, one at a time ──────────────────────────────
-- From the parts `from` names (a selector or a list), one is drawn every `every_ms` (the first at `first_ms`), by the
-- puzzle's random numbers, until `count` are drawn (default: all of them); with `again` false (the default) none is
-- drawn twice. A part drawn has its value `mark` (default "drawn") set to its place in the draw (1, 2...), raises
-- `drawn` ({ n }) and runs `on_draw` (steps; "$part" its id). `show` (a part's id) holds the label of the last drawn
-- (else its id) as its value. It ends when the count is drawn, or nothing is left to draw.
K.register("runner", "draw", {
    schema = common({
        { id = "from", type = "text", default = "all", group = "Draw", label = "Drawn from (selector)",
          help = "The parts drawn among: a selector, or a list of ids." },
        { id = "every_ms", type = "int", min = 1, default = 1000, group = "Draw", by_level = true, label = "One drawn so often (ms)", help = "One part is drawn so often, in milliseconds." },
        { id = "first_ms", type = "int", min = 0, group = "Draw", label = "The first drawn after (ms)",
          help = "The first draw's time (default every_ms)." },
        { id = "count", type = "int", min = 1, group = "Draw", by_level = true, label = "How many drawn (none: all)", help = "How many parts are drawn before it finishes; none: all of them." },
        { id = "again", type = "bool", default = false, group = "Draw", label = "A part may be drawn again", help = "On: a part already drawn may be drawn again." },
        { id = "mark", type = "text", default = "drawn", group = "Draw", label = "Value set on a part drawn",
          help = "Set to the draw's number (1 for the first drawn...)." },
        { id = "on_draw", type = "list", group = "Draw", label = "Steps as each is drawn", help = "Steps; $part stands for the part drawn." },
        { id = "show", type = "text", group = "Draw", label = "Part showing the last drawn",
          help = "A part whose value becomes the label (else the id) of the part last drawn." },
    }),
    start = function(p, spec)
        return { ms = 0, next = spec.first_ms or spec.every_ms, n = 0, used = {} }
    end,
    tick = function(p, ms, spec, st)
        st.ms = st.ms + ms
        while st.ms >= st.next do
            st.next = st.next + spec.every_ms
            local pool = {}
            for _, id in ipairs(select(p, spec.from)) do
                if spec.again or not st.used[id] then pool[#pool + 1] = id end
            end
            if #pool == 0 then return "done" end
            local id = pool[K.random(#pool)]
            st.used[id] = true
            st.n = st.n + 1
            K.set(p, id, spec.mark or "drawn", st.n)
            if spec.show then
                local part = K.part and K.part(p, id)
                K.set(p, spec.show, "value", part and part.label or id)
            end
            K.emit(p, "drawn", id, { n = st.n, runner = st.runner })
            if R.puzzle ~= p or (RS(p) and RS(p).by_id[st.runner].state ~= st) then return end
            K.run_steps(p, expand_part(spec.on_draw, id), { part = id })
            if R.puzzle ~= p or (RS(p) and RS(p).by_id[st.runner].state ~= st) then return end
            if spec.count and st.n >= spec.count then return "done" end
        end
    end,
})

K.register("runner", "spawner", {
    schema = common({
        { id = "part", type = "list", default = { w = 60, h = 60, color = "yellow" }, group = "Spawner", help = "The part each one made is (any part fields: w, h, looks, label, kind, groups...)." },
        { id = "places", type = "list", default = {}, group = "Spawner", help = "Where they come: points { x, y } (their top left) or part ids (centered over them)." },
        { id = "order", type = "choice", choices = { "random", "cycle" }, default = "random", group = "Spawner", help = "random: a place by chance each time; cycle: the places in turn." },
        { id = "every_ms", type = "int", min = 1, default = 1000, group = "Spawner", by_level = true, help = "How often one comes, in milliseconds." },
        { id = "jitter_ms", type = "int", min = 0, default = 0, group = "Spawner", by_level = true, help = "Up to this much is added to or taken from each wait, by chance." },
        { id = "first_ms", type = "int", min = 0, group = "Spawner", help = "When the first one comes; none: after every_ms." },
        { id = "chance", type = "number", min = 0, max = 1, default = 1, group = "Spawner", by_level = true, help = "The chance (0 to 1) that one comes each time." },
        { id = "max_alive", type = "int", min = 1, group = "Spawner", by_level = true, help = "The most there are at once; none: no limit." },
        { id = "one_per_place", type = "bool", default = true, group = "Spawner", help = "On: a place has at most one at a time." },
        { id = "total", type = "int", min = 1, group = "Spawner", by_level = true, help = "It finishes once so many have come and gone; none: it goes on." },
        { id = "life_ms", type = "int", min = 1, group = "Spawner", by_level = true, help = "Each one goes after so long, in milliseconds; none: it stays." },
        { id = "on_expire", type = "list", group = "Spawner", help = "Steps run as one goes by itself." },
        { id = "velocity", type = "list", group = "Spawner", help = "Each one moves so many points a second, { x, y }, and goes once out of the puzzle." },
        { id = "on_click", type = "choice", choices = { "remove", "keep", "none" }, default = "remove", group = "Spawner", help = "A click on one: remove takes it away, keep leaves it, none: clicks do nothing." },
        { id = "on_click_steps", type = "list", group = "Spawner", help = "Steps run as one is clicked." },
    }),
    start = function(p, spec)
        return { clock = spec.first_ms or spec.every_ms, alive = {}, made = 0, gone = 0, next_place = 1 }
    end,
    reset = function(p, spec, st)
        for n in pairs(st.alive) do st.alive[n] = nil end
    end,
    tick = function(p, ms, spec, st, r)
        local a = R.area
        for n, s in pairs(st.alive) do
            s.age = s.age + ms
            if type(spec.velocity) == "table" then
                s.x = s.x + (spec.velocity[1] or spec.velocity.x or 0) * ms / 1000
                s.y = s.y + (spec.velocity[2] or spec.velocity.y or 0) * ms / 1000
                if s.x + s.w < 0 or s.y + s.h < 0 or s.x > a.w or s.y > a.h then despawn(p, st, n, "left", spec) end
            end
            if st.alive[n] and spec.life_ms and s.age >= spec.life_ms then despawn(p, st, n, "expired", spec) end
            if R.puzzle ~= p or r.state ~= st then return end
        end
        if spec.total and st.made >= spec.total then
            if next(st.alive) == nil then return "done" end
            return
        end
        st.clock = st.clock - ms
        if st.clock > 0 then return end
        st.clock = st.clock + spec.every_ms + ((spec.jitter_ms or 0) > 0 and K.random(0, spec.jitter_ms) or 0)
        if spec.chance < 1 and K.random() >= spec.chance then return end
        local count = 0
        for _ in pairs(st.alive) do count = count + 1 end
        if spec.max_alive and count >= spec.max_alive then return end
        local places = spec.places
        if #places == 0 then places = { { 0, 0 } } end
        local free = {}
        for i = 1, #places do
            local taken = false
            if spec.one_per_place ~= false then
                for _, s in pairs(st.alive) do if s.place == i then taken = true end end
            end
            if not taken then free[#free + 1] = i end
        end
        if #free == 0 then return end
        local i
        if spec.order == "cycle" then
            for k = 0, #places - 1 do
                local c = (st.next_place - 1 + k) % #places + 1
                for _, f in ipairs(free) do if f == c then i = c end end
                if i then break end
            end
            st.next_place = i % #places + 1
        else
            i = free[K.random(#free)]
        end
        local w, h = spec.part.w or 60, spec.part.h or 60
        local pl, x, y = places[i], 0, 0
        if type(pl) == "table" then
            x, y = pl[1] or pl.x or 0, pl[2] or pl.y or 0
        else
            local b = box_of(p, pl)
            if b then x, y = b.x + (b.w - w) / 2, b.y + (b.h - h) / 2 end
        end
        st.made = st.made + 1
        local id = r.id .. ":" .. st.made
        st.alive[st.made] = { id = id, x = x, y = y, w = w, h = h, age = 0, place = i }
        if spec.part.kind then K.set(p, id, "kind", spec.part.kind) end
        K.emit(p, "spawned", id, { runner = r.id, place = i })
    end,
    parts = function(p, spec, st, out, r)
        local ns = {}
        for n in pairs(st.alive) do ns[#ns + 1] = n end
        table.sort(ns)
        for _, n in ipairs(ns) do
            local s = st.alive[n]
            local t = {}
            for k, v in pairs(spec.part) do t[k] = v end
            t.id, t.x, t.y, t.w, t.h = s.id, s.x, s.y, s.w, s.h
            if spec.on_click ~= "none" then
                t.act = function()
                    K.emit(p, "press", s.id, { runner = r.id })
                    K.run_steps(p, expand_part(spec.on_click_steps, s.id), { part = s.id })
                    if spec.on_click ~= "keep" and r.state == st then despawn(p, st, n, "clicked", spec) end
                end
            end
            out[#out + 1] = t
        end
    end,
})

-- ── mover: parts moved by a rule ────────────────────────────────────────────
-- `parts` (SEL), `rule`, and `space`: "points" (free movement at `speed` points a second: the default) or "steps"
-- (place to neighboring place, one every `step_ms`; a part's place is its value `pos`, a grid's cell:R:C or a
-- graph's node:N, and the part stands centered on it; `glide` slides it between places). The rules:
--   straight  on in `dir` ("up", "down", "left", "right"; in points `heading` {x, y} instead); at a wall (points: the edge of
--             `bounds`, default the puzzle; steps: no neighbor that way) `at_wall`: "bounce" (points), "reverse",
--             "right", "left", "stop" or "random"
--   route     through `route` (points {x, y} or part ids) in turn; `loop` "loop" (default), "pingpong" or "once";
--             `wait_ms` at each
--   shortest  the shortest way to `to` (a place; steps only: points go straight there)
--   wander    steps: a neighbor by chance (not back, unless nothing else); points: a new heading every `turn_ms`
--   chase     toward `target` (a part id, or "pointer"); `catch` (points: the distance that counts as caught,
--             default 8): raises `caught` and runs `on_catch`
--   flee      away from `target`
--   script    along `path` (points { x, y, ms }: where it is at that time from the start), `loop`
-- `from` (a start place) or `from_point` ({x, y}: a start in points), and `blocked` (SEL: places not entered; `solid`: movers do not share a place).
-- `arrived` is raised as each reaches `to` or the end of a route (`on_arrive` steps, `part` its id); the mover
-- ends when every part has arrived, a route or script is done, or each has stopped at a wall.
local function heading(dir)
    if type(dir) == "table" then
        local x, y = dir[1] or dir.x or 0, dir[2] or dir.y or 0
        local n = math.sqrt(x * x + y * y)
        if n == 0 then return 0, 0 end
        return x / n, y / n
    end
    local d = DIRS[dir or "right"] or DIRS.right
    return d[2], d[1]
end

local function target_point(p, target)
    if target == "pointer" then
        local pt = p.pointer
        if pt and pt.inside then return pt.x, pt.y end
        return nil
    end
    local b = box_of(p, target)
    if b then return center(b) end
    return nil
end

local function place_box(p, pos) return RS(p).boxes[pos] end

local function set_pos(p, st, id, pos, spec)
    local was = K.get(p, id, "pos")
    st.prev[id], st.since[id] = was, 0
    if K.where and K.where(p, id) ~= nil and K.put then
        K.put(p, id, pos, { force = true })
        return
    end
    K.set(p, id, "pos", pos)
    local b, own = place_box(p, pos), RS(p).boxes[id]
    if b and own then place(p, id, b.x + (b.w - own.w) / 2, b.y + (b.h - own.h) / 2) end
    K.emit(p, "move", id, { from = was, to = pos, runner = st.runner })
end

local function arrive(p, st, id, spec)
    if st.arrived[id] then return end
    st.arrived[id] = true
    K.emit(p, "arrived", id, { runner = st.runner })
    K.run_steps(p, expand_part(spec.on_arrive, id), { part = id })
end

local function caught(p, st, id, spec)
    K.emit(p, "caught", id, { runner = st.runner, target = spec.target })
    K.run_steps(p, expand_part(spec.on_catch, id), { part = id })
end

local function all_done(st)
    for _, id in ipairs(st.ids) do
        if not (st.arrived[id] or st.stopped[id]) then return false end
    end
    return #st.ids > 0
end

-- One step of a part moving place to place.
local function step_once(p, spec, st, id)
    local pos = K.get(p, id, "pos")
    if pos == nil then return end
    local blocked = {}
    for _, b in ipairs(select(p, spec.blocked)) do blocked[b] = true end
    if spec.solid then
        for _, other in ipairs(st.ids) do
            if other ~= id then
                local o = K.get(p, other, "pos")
                if o ~= nil then blocked[o] = true end
            end
        end
    end
    local function open_to(n) return n ~= nil and not blocked[n] end
    local rule, nxt = spec.rule
    if rule == "straight" then
        local dir = st.dir[id]
        local n = cell_toward(p, pos, dir)
        if not open_to(n) then
            local how = spec.at_wall
            if how == "stop" then
                st.stopped[id] = true
                return
            end
            local tries
            if how == "left" then tries = { TURN_LEFT[dir], TURN_RIGHT[dir], BACK[dir] }
            elseif how == "right" then tries = { TURN_RIGHT[dir], TURN_LEFT[dir], BACK[dir] }
            elseif how == "random" then
                tries = { TURN_RIGHT[dir], TURN_LEFT[dir], BACK[dir] }
                K.shuffle(tries)
            else tries = { BACK[dir] } end
            n = nil
            for _, d in ipairs(tries) do
                local c = cell_toward(p, pos, d)
                if open_to(c) then st.dir[id], n = d, c break end
            end
            if not n then
                st.stopped[id] = true
                return
            end
        end
        nxt = n
    elseif rule == "route" then
        local route = spec.route or {}
        local at = st.leg[id] or 1
        local goal = route[at]
        if goal == nil then return end
        if goal == pos then
            local i, back = at, st.back[id]
            if spec.loop == "pingpong" then
                if back then i = i - 1 else i = i + 1 end
                if i > #route then st.back[id], i = true, #route - 1 elseif i < 1 then st.back[id], i = false, 2 end
            else
                i = i + 1
                if i > #route then
                    if spec.loop == "once" then
                        arrive(p, st, id, spec)
                        return
                    end
                    i = 1
                end
            end
            st.leg[id] = math.max(1, math.min(#route, i))
            if (spec.wait_ms or 0) > 0 then st.wait[id] = spec.wait_ms return end
            goal = route[st.leg[id]]
        end
        nxt = way(p, pos, goal, blocked)
    elseif rule == "shortest" then
        if spec.to == nil then return end
        if pos == spec.to then arrive(p, st, id, spec) return end
        nxt = way(p, pos, spec.to, blocked)
    elseif rule == "chase" or rule == "flee" then
        local t = spec.target and K.get(p, spec.target, "pos")
        if t == nil then return end
        if rule == "chase" then
            if pos == t then caught(p, st, id, spec) return end
            nxt = way(p, pos, t, blocked)
        else
            local d = distances(p, t)
            local best, far = nil, d[pos] or -1
            for _, n in ipairs(neighbors(p, pos)) do
                if open_to(n) and (d[n] or math.huge) > far then best, far = n, d[n] or math.huge end
            end
            nxt = best
        end
    elseif rule == "wander" then
        local choices = {}
        for _, n in ipairs(neighbors(p, pos)) do
            if open_to(n) and n ~= st.prev[id] then choices[#choices + 1] = n end
        end
        if #choices == 0 and open_to(st.prev[id]) then choices = { st.prev[id] } end
        if #choices > 0 then nxt = choices[K.random(#choices)] end
    end
    if nxt then
        set_pos(p, st, id, nxt, spec)
        if rule == "shortest" and nxt == spec.to then arrive(p, st, id, spec) end
        if rule == "chase" and nxt == K.get(p, spec.target, "pos") then caught(p, st, id, spec) end
    end
end

-- A part moving freely, for ms.
local function glide_free(p, spec, st, id, ms)
    local rn = RS(p)
    local at, b = rn.at[id], rn.boxes[id]
    if not at or not b then return end
    local a = R.area
    local bx = type(spec.bounds) == "table" and spec.bounds or { 0, 0, a.w, a.h }
    local left, top = bx[1] or bx.x or 0, bx[2] or bx.y or 0
    local right, bottom = left + (bx[3] or bx.w or a.w), top + (bx[4] or bx.h or a.h)
    local x, y = at.x, at.y
    local dist = (spec.speed or 100) * ms / 1000
    local rule = spec.rule
    local function toward(tx, ty, away)
        local cx, cy = x + b.w / 2, y + b.h / 2
        local dx, dy = tx - cx, ty - cy
        if away then dx, dy = -dx, -dy end
        local n = math.sqrt(dx * dx + dy * dy)
        if n == 0 then return 0 end
        local go = away and dist or math.min(dist, n)
        x, y = x + dx / n * go, y + dy / n * go
        return n
    end
    if rule == "straight" or rule == "wander" then
        if rule == "wander" then
            st.turn[id] = (st.turn[id] or 0) - ms
            if st.turn[id] <= 0 then
                st.turn[id] = spec.turn_ms or 1000
                local t = K.random() * 2 * math.pi
                st.vx[id], st.vy[id] = math.cos(t), math.sin(t)
            end
        end
        local vx, vy = st.vx[id], st.vy[id]
        x, y = x + vx * dist, y + vy * dist
        local hit = x < left or y < top or x + b.w > right or y + b.h > bottom
        if hit then
            local how = rule == "wander" and "bounce" or spec.at_wall
            if how == "wrap" then
                if x + b.w < left then x = right elseif x > right then x = left - b.w end
                if y + b.h < top then y = bottom elseif y > bottom then y = top - b.h end
                hit = false
            elseif how == "stop" then
                x, y = math.max(left, math.min(right - b.w, x)), math.max(top, math.min(bottom - b.h, y))
                st.stopped[id] = true
            else
                if x < left or x + b.w > right then
                    if how == "bounce" or how == "reverse" then vx = -vx end
                end
                if y < top or y + b.h > bottom then
                    if how == "bounce" or how == "reverse" then vy = -vy end
                end
                if how == "reverse" then vx, vy = -st.vx[id], -st.vy[id] end
                if how == "right" then vx, vy = -st.vy[id], st.vx[id] end
                if how == "left" then vx, vy = st.vy[id], -st.vx[id] end
                if how == "random" then
                    local t = K.random() * 2 * math.pi
                    vx, vy = math.cos(t), math.sin(t)
                end
                st.vx[id], st.vy[id] = vx, vy
                x, y = math.max(left, math.min(right - b.w, x)), math.max(top, math.min(bottom - b.h, y))
            end
        end
    elseif rule == "route" or rule == "shortest" then
        local route = rule == "route" and (spec.route or {}) or { spec.to }
        if st.wait[id] then
            st.wait[id] = st.wait[id] - ms
            if st.wait[id] > 0 then return end
            st.wait[id] = nil
        end
        local leg = st.leg[id] or 1
        local goal = route[leg]
        local tx, ty
        if type(goal) == "table" then
            tx, ty = (goal[1] or goal.x or 0) + b.w / 2, (goal[2] or goal.y or 0) + b.h / 2
        elseif goal ~= nil then
            tx, ty = target_point(p, goal)
        end
        if not tx then return end
        local n = toward(tx, ty)
        if n <= dist then
            if rule == "shortest" then arrive(p, st, id, spec)
            else
                local i = leg
                if spec.loop == "pingpong" then
                    if st.back[id] then i = i - 1 else i = i + 1 end
                    if i > #route then st.back[id], i = true, #route - 1 elseif i < 1 then st.back[id], i = false, 2 end
                else
                    i = i + 1
                    if i > #route then
                        if spec.loop == "once" then arrive(p, st, id, spec) i = #route else i = 1 end
                    end
                end
                st.leg[id] = math.max(1, math.min(#route, i))
                if (spec.wait_ms or 0) > 0 then st.wait[id] = spec.wait_ms end
            end
        end
    elseif rule == "chase" or rule == "flee" then
        local tx, ty = target_point(p, spec.target)
        if not tx then return end
        local n = toward(tx, ty, rule == "flee")
        x, y = math.max(left, math.min(right - b.w, x)), math.max(top, math.min(bottom - b.h, y))
        if rule == "chase" then
            local cx, cy = x + b.w / 2, y + b.h / 2
            local d = math.sqrt((tx - cx) ^ 2 + (ty - cy) ^ 2)
            if d <= (spec.catch or 8) then
                if not st.caught[id] then
                    st.caught[id] = true
                    place(p, id, x, y)
                    caught(p, st, id, spec)
                    return
                end
            else
                st.caught[id] = nil
            end
        end
    elseif rule == "script" then
        local path = spec.path or {}
        if #path == 0 then return end
        st.t[id] = (st.t[id] or 0) + ms
        local last = path[#path]
        local total = last.ms or last[3] or 0
        local t = st.t[id]
        if t >= total then
            if spec.loop == "loop" and total > 0 then
                t = t % total
                st.t[id] = t
            else
                x, y = last[1] or last.x, last[2] or last.y
                place(p, id, x, y)
                arrive(p, st, id, spec)
                return
            end
        end
        local prev = { x = at.x, y = at.y, ms = 0 }
        for _, pt in ipairs(path) do
            local px, py, pm = pt[1] or pt.x, pt[2] or pt.y, pt.ms or pt[3] or 0
            if pm >= t then
                local span = pm - prev.ms
                local f = span > 0 and (t - prev.ms) / span or 1
                x, y = prev.x + (px - prev.x) * f, prev.y + (py - prev.y) * f
                break
            end
            prev = { x = px, y = py, ms = pm }
        end
    end
    place(p, id, x, y)
end

K.register("runner", "mover", {
    schema = common({
        { id = "parts", type = "part", group = "Mover", label = "Parts (selector)", help = "The parts moved (a selector)." },
        { id = "rule", type = "choice", choices = { "straight", "route", "shortest", "wander", "chase", "flee", "script" },
          default = "straight", group = "Mover", help = "straight: on in dir; route: through route; shortest: the shortest way to to; wander: by chance; chase: toward target; flee: away from it; script: along path." },
        { id = "space", type = "choice", choices = { "points", "steps" }, default = "points", group = "Mover", help = "points: freely, at speed; steps: from place to neighboring place every step_ms." },
        { id = "speed", type = "number", min = 0, default = 100, group = "Mover", by_level = true, help = "How fast it moves in points, in points a second." },
        { id = "step_ms", type = "int", min = 1, default = 500, group = "Mover", by_level = true, help = "How long each step takes in steps, in milliseconds." },
        { id = "glide", type = "bool", default = false, group = "Mover", help = "On: in steps it slides between places instead of jumping." },
        { id = "dir", type = "choice", choices = { "right", "down", "left", "up" }, default = "right", group = "Mover", help = "The way a straight mover goes." },
        { id = "heading", type = "list", group = "Mover", label = "Heading (x, y), over dir", help = "A straight mover's heading in points, { x, y }, in place of dir." },
        { id = "at_wall", type = "choice", choices = { "bounce", "reverse", "right", "left", "stop", "random", "wrap" },
          default = "reverse", group = "Mover", help = "At a wall: bounce, reverse, turn right or left, stop, a way by chance, or wrap to the other side." },
        { id = "bounds", type = "list", group = "Mover", help = "The box it moves within in points, { x, y, w, h }; none: the puzzle." },
        { id = "route", type = "list", group = "Mover", help = "The points or places a route mover goes through in turn." },
        { id = "loop", type = "choice", choices = { "loop", "pingpong", "once" }, default = "loop", group = "Mover", help = "At a route's end: loop to its start, pingpong back, or stop once." },
        { id = "wait_ms", type = "int", min = 0, default = 0, group = "Mover", by_level = true, help = "How long it waits at each point of a route, in milliseconds." },
        { id = "to", type = "part", group = "Mover", help = "Where a shortest mover goes: a point or a place." },
        { id = "target", type = "part", group = "Mover", help = "What a chase or flee mover goes toward or away from: a part, or pointer." },
        { id = "catch", type = "number", min = 0, default = 8, group = "Mover", help = "How near a chaser must come in points to catch its target." },
        { id = "turn_ms", type = "int", min = 1, default = 1000, group = "Mover", by_level = true, help = "How often a wanderer in points picks a new heading, in milliseconds." },
        { id = "path", type = "list", group = "Mover", help = "A script mover's path: { x, y, ms }, where it is at each time." },
        { id = "from", type = "part", group = "Mover", label = "Start place", help = "The place it starts at, in steps." },
        { id = "from_point", type = "list", group = "Mover", label = "Start point (x, y)", help = "The point it starts at, { x, y }, in points." },
        { id = "blocked", type = "part", group = "Mover", help = "Places it never enters." },
        { id = "solid", type = "bool", default = false, group = "Mover", help = "On: movers never share a place." },
        { id = "on_arrive", type = "list", group = "Mover", help = "Steps run as it reaches to, or a route's end." },
        { id = "on_catch", type = "list", group = "Mover", help = "Steps run as a chaser catches its target." },
    }),
    start = function(p, spec)
        local st = { ids = {}, moves = {}, dir = {}, vx = {}, vy = {}, leg = {}, back = {}, wait = {}, t = {}, turn = {},
            prev = {}, since = {}, arrived = {}, stopped = {}, caught = {}, clock = 0, ready = false }
        return st
    end,
    tick = function(p, ms, spec, st, r)
        local rn = RS(p)
        if not st.ready then
            -- (The parts are known once drawn: each is taken over where it stands, or put at `from`.)
            local ids = select(p, spec.parts)
            if #ids == 0 or not rn.boxes[ids[1]] then return end
            st.ids = ids
            for _, id in ipairs(ids) do
                local piece = spec.space == "steps" and K.where and K.where(p, id) ~= nil
                if piece or manage(p, id) then
                    st.moves[id] = true
                    local vx, vy = heading(spec.heading or spec.dir)
                    st.vx[id], st.vy[id] = vx, vy
                    st.dir[id] = DIRS[spec.dir] and spec.dir or "right"
                    if spec.space == "steps" then
                        local from = spec.from or K.get(p, id, "pos")
                        if from ~= nil then set_pos(p, st, id, from, spec) end
                    elseif type(spec.from_point) == "table" then
                        place(p, id, spec.from_point[1] or spec.from_point.x or 0, spec.from_point[2] or spec.from_point.y or 0)
                    end
                end
            end
            st.ready = true
            return
        end
        if spec.space == "steps" then
            st.clock = st.clock + ms
            for _, id in ipairs(st.ids) do st.since[id] = (st.since[id] or 0) + ms end
            while st.clock >= spec.step_ms do
                st.clock = st.clock - spec.step_ms
                for _, id in ipairs(st.ids) do
                    if not (st.arrived[id] or st.stopped[id]) then
                        if st.wait[id] then
                            st.wait[id] = st.wait[id] - spec.step_ms
                            if st.wait[id] <= 0 then st.wait[id] = nil end
                        else
                            step_once(p, spec, st, id)
                        end
                    end
                    if R.puzzle ~= p or r.state ~= st then return end
                end
            end
        else
            for _, id in ipairs(st.ids) do
                if not (st.arrived[id] or st.stopped[id]) then glide_free(p, spec, st, id, ms) end
                if R.puzzle ~= p or r.state ~= st then return end
            end
        end
        if all_done(st) then return "done" end
    end,
    -- (Gliding between places: drawn part of the way from the last place, by the share of step_ms gone.)
    dress = function(p, spec, st, out)
        if spec.space ~= "steps" or not spec.glide then return end
        for _, part in ipairs(out) do
            local id = part.id
            local from, to = st.prev[id], K.get(p, id, "pos")
            local fb, tb = from and place_box(p, from), to and place_box(p, to)
            if st.moves[id] and fb and tb and from ~= to then
                local f = math.min(1, (st.since[id] or 0) / spec.step_ms)
                local fx, fy = fb.x + (fb.w - part.w) / 2, fb.y + (fb.h - part.h) / 2
                local tx, ty = tb.x + (tb.w - part.w) / 2, tb.y + (tb.h - part.h) / 2
                part.x, part.y = fx + (tx - fx) * f, fy + (ty - fy) * f
            end
        end
    end,
})
end
