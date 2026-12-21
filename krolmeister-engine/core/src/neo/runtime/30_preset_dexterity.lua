-- Part of the Krolmeister Project (2019-2026).
-- ── presets: dexterity ───────────────────────────────────────────────────────
-- `whack` (targets that come at holes, clicked or held before they go), `watch` (figures that peek out at windows,
-- some wanted and some not), `spar` (attacks blocked at guard places before they strike, a counter after a block),
-- `typing_test` (letters on drifting things, typed to pop them), `catch` (a line dropped among things moving in
-- bands), `throw` (a charged, wobbling throw at targets past obstacles, in rounds, scored by sum or counted down to
-- zero) and `orders` (orders made up from ingredients and stations against the clock or from clues).
-- Every one runs on an arcade stage (the structure kind `arcade`): its score, lives, rounds, spawners, actors and hits.
do
local K = R.kit

K.add_event("blocked")
K.add_event("hooked")
K.add_event("thrown")
K.add_event("landed")
K.add_event("served")
K.add_event("parried")

local TEXTS = {
    serve = "Serve",
    trash = "Trash",
    order_right = "Just right!",
    order_wrong = "That's not what I asked for.",
    order_late = "Too slow!",
    order_ticket = "{items}",
    order_done = "All served.",
    throws_left = "Throws {n}",
    bust = "Bust!",
}
local function text(key, fill)
    local texts = R.manifest.texts
    local s = (type(texts) == "table" and texts[key]) or TEXTS[key] or key
    for k, v in pairs(fill or {}) do s = s:gsub("{" .. k .. "}", (tostring(v):gsub("%%", "%%%%"))) end
    return s
end

local function copy(t)
    local out = {}
    for k, v in pairs(type(t) == "table" and t or {}) do out[k] = v end
    return out
end
local function num(v, d) return type(v) == "number" and v or d end

-- ── what every dexterity preset takes ───────────────────────────────────────
-- The stage's score and lives, how it is won (a score reached, a time lasted, or rounds played through), a clock.
local COMMON = {
    { id = "target", type = "int", min = 0, default = 10, by_level = true, group = "Winning", label = "Score to win (0: none)", help = "The score that wins (0: no score to reach)." },
    { id = "time_ms", type = "int", min = 0, default = 0, by_level = true, group = "Winning",
      label = "Time (ms; 0: none). With a score to win, the time running out loses; without, lasting it wins", help = "How long it lasts (0: no limit). With a score to win, running out of time loses; without one, lasting the time wins." },
    { id = "clock", type = "choice", choices = { "bar", "number", "none" }, default = "bar", group = "Winning", label = "Clock shown as", help = "How the time left is shown: a bar, a number, or not at all." },
    { id = "rounds", type = "list", group = "Winning",
      label = "Rounds (the stage's: { score, time_ms, speed, lives, spawners = { ID = changes } }); the last one played wins", help = "Rounds in turn, each changing the stage: { score, time_ms, speed, lives, spawners = { ID = changes } }; the last one finished wins." },
    { id = "lives", type = "int", min = 0, default = 3, by_level = true, group = "Lives", label = "Lives (0: not counted)", help = "How many lives the player has (0: not counted)." },
    { id = "miss_lives", type = "int", min = 0, default = 1, by_level = true, group = "Lives", label = "Lives lost by a miss", help = "How many lives a miss costs." },
    { id = "hud", type = "list", group = "Stage", label = "Readouts (score, lives, round, time)", help = "Which readouts are shown: score, lives, round, time." },
    { id = "bounds", type = "list", group = "Stage", label = "The stage's edges (x, y, w, h)", help = "The stage's edges (x, y, w, h); things are kept inside them." },
    { id = "speed", type = "number", min = 0, default = 1, by_level = true, group = "Stage", label = "Speed (a factor)", help = "Every speed on the stage is multiplied by this." },
    { id = "hit_sound", type = "sound", group = "Sounds", label = "A hit", help = "A sound played on a hit." },
    { id = "miss_sound", type = "sound", group = "Sounds", label = "A miss", help = "A sound played on a miss." },
}

local function schema_of(own)
    local out = {}
    for _, o in ipairs(own) do out[#out + 1] = o end
    local have = {}
    for _, o in ipairs(own) do have[o.id] = true end
    for _, o in ipairs(COMMON) do
        if not have[o.id] then out[#out + 1] = o end
    end
    return out
end

-- The stage, the clock and the goals every preset shares; `own` is the stage's actors, spawners, hits and events.
local function base(o, own, glue)
    local stage = { kind = "arcade", id = "stage", lives = o.lives, invulnerable_ms = 0, bounds = o.bounds, speed = o.speed,
        hud = o.hud, actors = own.actors or {}, spawners = own.spawners or {}, hits = own.hits or {}, events = own.events or {},
        score = own.score }
    local m = { structures = { stage }, parts = own.parts or {}, takes = own.takes, runners = {}, goals = own.goals }
    for _, s in ipairs(own.structures or {}) do m.structures[#m.structures + 1] = s end
    local rounds = type(o.rounds) == "table" and #o.rounds > 0
    if rounds then
        stage.rounds = o.rounds
    elseif not m.goals and (o.target or 0) > 0 then
        m.goals = { { kind = "score", at_least = o.target } }
    end
    if (o.time_ms or 0) > 0 then
        m.runners[#m.runners + 1] = { kind = "clock", id = "time", ms = o.time_ms, display = o.clock,
            on_end = ((o.target or 0) > 0 or rounds or own.goals) and "lose" or "solve" }
    end
    for _, r in ipairs(own.runners or {}) do m.runners[#m.runners + 1] = r end
    m.dexterity = glue or {}
    m.dexterity.miss_lives, m.dexterity.hit_sound, m.dexterity.miss_sound = o.miss_lives, o.hit_sound, o.miss_sound
    m.lose = own.lose
    return m
end

local function D(p) return p.kit and p.kit.dexterity end

local function miss(p, n)
    local g = p.def.dexterity or {}
    if g.miss_sound then neo.sound(g.miss_sound) end
    n = n or -(g.miss_lives or 1)
    if n ~= 0 and K.arcade then K.arcade.add_lives(p, n) end
end

local function hit_sound(p)
    local g = p.def.dexterity or {}
    if g.hit_sound then neo.sound(g.hit_sound) end
end

-- ── targets that come and go: whack, watch, spar ────────────────────────────
-- Each target is of one of the `kinds` ({ kind, weight, score, lives, escape, label, color, picture, frame }): struck
-- (clicked, or held for hold_ms), it adds its `score` and `lives` (a decoy: lives -1) and goes; left alone until its
-- time is up it adds `escape` (default: a miss for a kind that scores, nothing for one that does not).
local KIND_FIELDS = { "label", "color", "picture", "frame", "shape", "text_color" }

local function kinds_of(o, default_kind)
    local list = type(o.kinds) == "table" and #o.kinds > 0 and o.kinds or { { kind = default_kind } }
    local out = {}
    for i, k in ipairs(list) do
        local t = type(k) == "table" and copy(k) or { kind = tostring(k) }
        t.kind = t.kind or (default_kind .. i)
        t.weight = num(t.weight, 1)
        t.score = num(t.score, 1)
        t.lives = num(t.lives, 0)
        if t.escape == nil then t.escape = t.score > 0 and -num(o.miss_lives, 1) or 0 end
        out[#out + 1] = t
    end
    return out
end

-- The template of what comes: the preset's `target_part` (any part fields) with a look a kind.
local function target_template(o, kinds, group, takes)
    local tpl = copy(o.target_part)
    tpl.w, tpl.h = num(tpl.w, 70), num(tpl.h, 70)
    tpl.color = tpl.color or "brown"
    tpl.groups = { group }
    tpl.takes = takes
    local looks = copy(tpl.looks)
    local by_kind = copy(looks.by_kind)
    for _, k in ipairs(kinds) do
        local l = copy(by_kind[k.kind])
        for _, f in ipairs(KIND_FIELDS) do if k[f] ~= nil and l[f] == nil then l[f] = k[f] end end
        if next(l) then by_kind[k.kind] = l end
    end
    if next(by_kind) then looks.by_kind = by_kind end
    if next(looks) then tpl.looks = looks end
    tpl.velocity = nil
    return tpl
end

-- Places in a grid of rows and columns, centered in the puzzle (top lefts of boxes of `size`).
local function grid_points(rows, cols, size, gap, top)
    local a = R.area
    local w = cols * size + (cols - 1) * gap
    local h = rows * size + (rows - 1) * gap
    local x0 = math.floor((a.w - w) / 2)
    local y0 = top or math.floor((a.h - h) / 2)
    local out = {}
    for r = 1, rows do
        for c = 1, cols do out[#out + 1] = { x0 + (c - 1) * (size + gap), y0 + (r - 1) * (size + gap) } end
    end
    return out
end

-- The places targets come at: `places` given (points {x, y} for a box's top left, {x, y, w, h}, or a part's id),
-- else a grid. Each becomes a part PREFIX:N (an id given is kept as it is).
local function place_parts(o, prefix, size, color)
    local out, ids = {}, {}
    local list = o.places
    if type(list) ~= "table" or #list == 0 then list = grid_points(o.rows, o.cols, size, o.gap) end
    for i, pl in ipairs(list) do
        if type(pl) == "table" then
            local id = pl.id or (prefix .. ":" .. i)
            out[#out + 1] = { id = id, x = pl[1] or pl.x or 0, y = pl[2] or pl.y or 0, w = pl[3] or pl.w or size,
                h = pl[4] or pl.h or size, color = pl.color or color, label = pl.label, picture = pl.picture, frame = pl.frame }
            ids[#ids + 1] = id
        else
            ids[#ids + 1] = tostring(pl)
        end
    end
    return out, ids
end

local TARGET_SCHEMA = {
    { id = "places", type = "list", group = "Places", label = "Places (x, y[, w, h], id; or part ids); none: a grid", help = "Where targets come: points (x, y, and a size if wanted, an id), or the ids of parts of the maker's; none: a grid." },
    { id = "rows", type = "int", min = 1, default = 2, by_level = true, group = "Places", label = "Rows of places (with no places given)", help = "Rows of places in the grid (with no places given)." },
    { id = "cols", type = "int", min = 1, default = 3, by_level = true, group = "Places", label = "Columns of places (with no places given)", help = "Columns of places in the grid (with no places given)." },
    { id = "place_size", type = "number", min = 1, default = 100, group = "Places", label = "A place's size", help = "Each place's size in the grid." },
    { id = "gap", type = "number", min = 0, default = 40, group = "Places", label = "Between places", help = "The space between places in the grid." },
    { id = "place_color", type = "text", default = "ink", group = "Places", label = "A place's color", help = "The color a place is drawn in." },
    { id = "miss_on_empty", type = "bool", default = false, by_level = true, group = "Places", label = "A click on an empty place is a miss", help = "A click on a place with nothing in it counts as a miss." },
    { id = "kinds", type = "list", group = "Targets", label = "Kinds (kind, weight, score, lives, escape, label, color, picture)", help = "Kinds of target: { kind, weight (how often), score, lives (lost when struck: a decoy), escape, label, color, picture }." },
    { id = "target_part", type = "list", default = {}, group = "Targets", label = "What comes (w, h, color, looks, any part field)", help = "How a target looks: its size, color, looks and any part field." },
    { id = "every_ms", type = "int", min = 1, default = 900, by_level = true, group = "Targets", label = "One comes so often (ms)", help = "A new target comes so often." },
    { id = "jitter_ms", type = "int", min = 0, default = 0, by_level = true, group = "Targets", label = "Up to so much later by chance (ms)", help = "Each comes up to so much later, by chance." },
    { id = "first_ms", type = "int", min = 0, default = 500, group = "Targets", label = "The first comes after (ms)", help = "The first comes after so long." },
    { id = "life_ms", type = "int", min = 1, default = 1200, by_level = true, group = "Targets", label = "Each stays so long (ms)", help = "Each target stays so long before it acts (a miss)." },
    { id = "max_alive", type = "int", min = 1, default = 1, by_level = true, group = "Targets", label = "At once", help = "How many targets may be out at once." },
    { id = "total", type = "int", min = 1, by_level = true, group = "Targets", label = "How many come (none: no end)", help = "How many targets come in all (none: no end)." },
    { id = "order", type = "choice", choices = { "random", "cycle" }, default = "random", group = "Targets", label = "Where the next one comes", help = "random: at a place by chance; cycle: at the places in turn." },
    { id = "move_speed", type = "list", by_level = true, group = "Targets", label = "Moving targets: speed (a number, or {min, max})", help = "Targets move at this speed (points a second; a number, or { min, max } for a speed by chance)." },
    { id = "move_aim", type = "list", group = "Targets", label = "Moving targets: the way (up, down, left, right, {x, y})", help = "The way moving targets go: up, down, left, right, or toward { x, y }." },
    { id = "hold_ms", type = "int", min = 0, default = 0, by_level = true, group = "Targets",
      label = "Held so long to catch (0: a click)", help = "A target must be held down so long to catch it (0: a click catches it)." },
}

local function target_spawner(o, id, tpl, at)
    return { id = id, actor = tpl, at = at, order = o.order, every_ms = o.every_ms, jitter_ms = o.jitter_ms,
        first_ms = o.first_ms, life_ms = o.life_ms, max_alive = o.max_alive, total = o.total, speed = o.move_speed, aim = o.move_aim }
end

-- `strike`: the event that strikes a target (press, caught, blocked); `after`: an event raised on it as it is struck.
local function targets_glue(kinds, group, strike, hold_ms, after)
    local by, list = {}, {}
    for _, k in ipairs(kinds) do
        by[k.kind] = { weight = k.weight, escape = k.escape, score = k.score, lives = k.lives }
        list[#list + 1] = k.kind
    end
    return { kinds = by, kind_list = list, group = group, strike = strike, hold_ms = hold_ms, after = after }
end

local function own_target(g, id) return id ~= nil and tostring(id):sub(1, #g.group + 1) == g.group .. ":" end

-- (As each comes, its kind by weight; one gone unstruck costs its `escape`; held targets caught once full.)
local function targets_enter(p)
    local g = p.def.dexterity
    if not g or not g.kinds then return end
    p.kit.dexterity = { }
    K.on(p, "spawned", function(pp, _, id, data)
        if not (data and data.spawner == g.group) then return end
        if #g.kind_list == 1 then
            K.set(pp, id, "kind", g.kind_list[1])
        else
            local total = 0
            for _, k in ipairs(g.kind_list) do total = total + g.kinds[k].weight end
            local r = K.random() * total
            local pick = g.kind_list[#g.kind_list]
            for _, k in ipairs(g.kind_list) do
                r = r - g.kinds[k].weight
                if r < 0 then pick = k break end
            end
            K.set(pp, id, "kind", pick)
        end
    end)
    K.on(p, g.strike, function(pp, _, id)
        if not own_target(g, id) or not K.arcade.actor(pp, id) then return end
        local k = g.kinds[tostring(K.get(pp, id, "kind"))]
        if not k then return end
        if g.after then K.emit(pp, g.after, id, nil) end
        if R.puzzle ~= pp then return end
        K.arcade.remove(pp, id)
        if k.score ~= 0 then K.arcade.add_score(pp, k.score) end
        if k.lives ~= 0 then miss(pp, k.lives) end
    end)
    K.on(p, "removed", function(pp, _, id, data)
        if not (data and data.why == "expired") then return end
        local k = g.kinds[tostring(K.get(pp, id, "kind"))]
        if k and k.escape ~= 0 then miss(pp, k.escape) end
    end)
    K.on(p, "scored", function(pp, _, _, data)
        if data and (data.by or 0) > 0 then hit_sound(pp) end
    end)
end

local function targets_tick(p)
    local g = p.def.dexterity
    if not g or (g.hold_ms or 0) <= 0 then return end
    for _, id in ipairs(K.select(p, "group:" .. g.group)) do
        if (tonumber(K.get(p, id, "held")) or 0) >= 100 then
            K.set(p, id, "held", 0)
            K.emit(p, "caught", id, nil)
            if R.puzzle ~= p then return end
        end
    end
end

local function hold_takes(o)
    if (o.hold_ms or 0) <= 0 then return { "press" } end
    return { { take = "hold", name = "held", rate = 100000 / o.hold_ms, max = 100, release = "drain", drain = 100000 } }
end

-- whack and watch: one builder, two sets of defaults.
local function whack_expand(o, default_kind, group)
    local kinds = kinds_of(o, default_kind)
    local prefix = group == "target" and "hole" or "window"
    local holes, at = place_parts(o, prefix, o.place_size, o.place_color)
    for _, h in ipairs(holes) do
        if o.miss_on_empty then h.takes = { "press" } end
    end
    local tpl = target_template(o, kinds, group, hold_takes(o))
    local events = {}
    if o.miss_on_empty then
        events[#events + 1] = { event = "press", part = prefix .. ":*", lives = o.miss_lives > 0 and -o.miss_lives or nil,
            steps = o.miss_sound and { { sound = o.miss_sound } } or nil }
    end
    local glue = targets_glue(kinds, group, (o.hold_ms or 0) > 0 and "caught" or "press", o.hold_ms)
    return base(o, { parts = holes, spawners = { target_spawner(o, group, tpl, at) }, events = events }, glue)
end

-- (For the solver: things that come and go are searched by clicking (or holding) each one live and by waiting, the
-- puzzle's time told apart to a tenth of a second.)
local function live_moves(group)
    return function(p, targets)
        local hold = tonumber(p.def.hold_ms) or 0
        return K.solve_live(p, targets, { group = group, hold_ms = hold > 0 and hold + 200 or nil })
    end
end
local function timed_state(p) return K.solve_timed_state(p, 100) end

local WHACK_SCHEMA = schema_of(TARGET_SCHEMA)

K.preset("whack", {
    about = "Targets appear at holes and are clicked (or held) before they act; decoys, rounds and lives.",
    player = "Clicks each target as it pops up.",
    examples = { "moles knocked back into their holes", "pests swatted", "lights hit as they flash" },
    start = { title = "Whack", rows = 1, cols = 3, order = "cycle", every_ms = 500, first_ms = 300, life_ms = 1500, target = 3, lives = 2 },
    schema = WHACK_SCHEMA,
    expand = function(o) return whack_expand(o, "mole", "target") end,
    solve_moves = live_moves("group:target"),
    solve_state = timed_state,
    enter = targets_enter,
    tick = targets_tick,
})

-- watch: windows where figures peek out; a click on an empty window is a miss.
local WATCH_SCHEMA = {}
do
    local changed = { rows = 2, cols = 4, every_ms = 1400, jitter_ms = 600, life_ms = 1500, miss_on_empty = true, target = 5,
        place_color = "sky", first_ms = 800 }
    for _, opt in ipairs(TARGET_SCHEMA) do
        local c = copy(opt)
        if changed[c.id] ~= nil then c.default = changed[c.id] end
        WATCH_SCHEMA[#WATCH_SCHEMA + 1] = c
    end
    WATCH_SCHEMA = schema_of(WATCH_SCHEMA)
end

K.preset("watch", {
    about = "Figures peek out at spots and are clicked as they show; kinds that must be left alone.",
    player = "Watches the windows and clicks whoever peeks out.",
    examples = { "a lookout spotting faces at windows", "a shooting gallery", "animals peeking from bushes" },
    start = { title = "Stake-out", rows = 1, cols = 3, order = "cycle", every_ms = 600, first_ms = 300, jitter_ms = 0, life_ms = 2000, target = 2, lives = 1 },
    schema = WATCH_SCHEMA,
    expand = function(o) return whack_expand(o, "figure", "figure") end,
    solve_moves = live_moves("group:figure"),
    solve_state = timed_state,
    enter = targets_enter,
    tick = targets_tick,
})

-- ── spar ────────────────────────────────────────────────────────────────────
-- Attacks come at guard places (the parts guard:N, or ids given); each is blocked before it strikes: by a click on
-- it (`block` "click"), by a glove that follows the pointer covering it ("cover"), or by a key a place ("keys"). A
-- strike costs a life. After a block, with `opening_ms`, an opening shows on the opponent for so long: struck, it
-- scores `opening_score`.
local SPAR_SCHEMA = {}
do
    local changed = { rows = 3, cols = 1, place_size = 110, gap = 20, every_ms = 1300, life_ms = 1100, first_ms = 800,
        place_color = "slate", target = 6 }
    for _, opt in ipairs(TARGET_SCHEMA) do
        if opt.id ~= "miss_on_empty" and opt.id ~= "hold_ms" and opt.id ~= "move_speed" and opt.id ~= "move_aim" then
            local c = copy(opt)
            if changed[c.id] ~= nil then c.default = changed[c.id] end
            SPAR_SCHEMA[#SPAR_SCHEMA + 1] = c
        end
    end
    local more = {
        { id = "block", type = "choice", choices = { "click", "cover", "keys" }, default = "click", group = "Blocking", label = "Blocked by", help = "click: a click on the place struck; cover: the glove, which follows the pointer, over it; keys: the place's key." },
        { id = "keys", type = "list", default = { "1", "2", "3", "4", "5", "6", "7", "8", "9" }, group = "Blocking",
          label = "Keys, one a place in order (keys)", help = "With block keys, the keys that block, one for each place, in order." },
        { id = "glove", type = "list", default = {}, group = "Blocking", label = "The glove (cover): w, h, color, any part field", help = "The glove that covers a place (block cover): its size, color and any part field." },
        { id = "opponent", type = "list", group = "Opponent", label = "The opponent's box (x, y, w, h) and look", help = "The opponent's box (x, y, w, h) and look." },
        { id = "opening_ms", type = "int", min = 0, default = 0, by_level = true, group = "Opponent",
          label = "An opening after a block, shown so long (0: none)", help = "After a block, an opening shows on the opponent for so long (0: no openings)." },
        { id = "opening_score", type = "int", default = 2, group = "Opponent", label = "An opening struck scores", help = "Points for striking an opening." },
    }
    for _, opt in ipairs(more) do SPAR_SCHEMA[#SPAR_SCHEMA + 1] = opt end
    SPAR_SCHEMA = schema_of(SPAR_SCHEMA)
end

local function spar_expand(o)
    local a = R.area
    if type(o.places) ~= "table" or #o.places == 0 then
        local pts = grid_points(o.rows, o.cols, o.place_size, o.gap)
        for _, pt in ipairs(pts) do pt[1] = pt[1] + math.floor(a.w / 5) end
        o.places = pts
    end
    local kinds = kinds_of(o, "attack")
    local guards, at = place_parts(o, "guard", o.place_size, o.place_color)
    local actors, hits = {}, {}
    local tpl = target_template(o, kinds, "attack", o.block == "click" and { "press" } or nil)
    if o.block == "keys" then
        for i, gpart in ipairs(guards) do
            local key = type(o.keys) == "table" and o.keys[i]
            -- (A key given as one character is that character's key: "1" is the key 1, not the key code 1.)
            if type(key) == "string" and #key == 1 then key = tostring(key:upper():byte()) end
            if key then gpart.takes = { "press", { take = "key", keys = { [tostring(key)] = "press" } } } else gpart.takes = { "press" } end
        end
    elseif o.block == "cover" then
        local glove = copy(o.glove)
        glove.id, glove.control, glove.follow = "glove", "pointer", "xy"
        glove.w, glove.h, glove.color = num(glove.w, 60), num(glove.h, 60), glove.color or "red"
        glove.x, glove.y = num(glove.x, a.w / 2), num(glove.y, a.h - 100)
        actors[#actors + 1] = glove
        hits[#hits + 1] = { a = "glove", b = "group:attack", steps = { { emit = "blocked", part = "$b" } } }
    end
    local events = {}
    local spawners = { target_spawner(o, "attack", tpl, at) }
    local parts = guards
    if (o.opening_ms or 0) > 0 then
        local op = copy(o.opponent)
        local ox, oy = num(op[1] or op.x, a.w - 360), num(op[2] or op.y, 120)
        local ow, oh = num(op[3] or op.w, 220), num(op[4] or op.h, 320)
        parts[#parts + 1] = { id = "opponent", x = ox, y = oy, w = ow, h = oh, color = op.color or "plum", label = op.label,
            picture = op.picture, frame = op.frame, looks = op.looks }
        spawners[#spawners + 1] = { id = "opening", actor = { w = 70, h = 70, color = "yellow", groups = { "opening" },
            takes = { "press" } }, at = { "opponent" }, spawn_on = { event = "parried" }, life_ms = o.opening_ms, max_alive = 1 }
        events[#events + 1] = { event = "press", part = "group:opening", score = o.opening_score, remove = true }
    elseif type(o.opponent) == "table" and next(o.opponent) then
        local op = o.opponent
        parts[#parts + 1] = { id = "opponent", x = num(op[1] or op.x, a.w - 360), y = num(op[2] or op.y, 120),
            w = num(op[3] or op.w, 220), h = num(op[4] or op.h, 320), color = op.color or "plum", label = op.label,
            picture = op.picture, frame = op.frame, looks = op.looks }
    end
    local glue = targets_glue(kinds, "attack", o.block == "click" and "press" or "blocked", 0,
        (o.opening_ms or 0) > 0 and "parried" or nil)
    glue.block, glue.guards = o.block, at
    return base(o, { parts = parts, actors = actors, hits = hits, spawners = spawners, events = events }, glue)
end

-- (With keys or clicks on the places: a press on a guard place blocks the attack there.)
local function spar_enter(p)
    targets_enter(p)
    local g = p.def.dexterity
    if not g or g.block ~= "keys" then return end
    local is_guard = {}
    for _, id in ipairs(g.guards or {}) do is_guard[id] = true end
    K.on(p, "press", function(pp, _, id)
        if not is_guard[id] then return end
        local gp = K.part(pp, id)
        if not gp then return end
        local gx, gy = gp.x + (gp.w or 0) / 2, gp.y + (gp.h or 0) / 2
        for _, aid in ipairs(K.select(pp, "group:attack")) do
            local act = K.arcade.actor(pp, aid)
            if act and gx >= act.x and gx <= act.x + act.w and gy >= act.y and gy <= act.y + act.h then
                K.emit(pp, "blocked", aid, nil)
                return
            end
        end
    end)
end

K.preset("spar", {
    about = "Attacks blocked by covering the target place before the strike, by clicks or keys; openings to strike back.",
    player = "Moves the guard to where the strike will land.",
    examples = { "a sword fight's parries", "a boxing practice", "a goalkeeper's saves" },
    start = { title = "Sparring", order = "cycle", every_ms = 500, first_ms = 300, life_ms = 1000, target = 2, lives = 1 },
    schema = SPAR_SCHEMA,
    expand = spar_expand,
    enter = spar_enter,
})

-- ── typing_test ─────────────────────────────────────────────────────────────
-- Things drift across (balloons rising, by default), each carrying a letter of `letters`; typing a letter pops the
-- one carrying it that has come farthest. One that drifts away is a miss; a letter carried by none costs
-- `wrong_lives`. With `keyboard` "onscreen", keys key:A... are drawn to be clicked as well. With `mode` "words",
-- each carries a word of `words`: its first letter typed picks the oldest one whose word begins so, the letters after
-- it go on that word (shown as what is left of it; value `typed` the letters typed), and the word's last letter pops
-- it; a letter that does not go on begins the word again and costs `wrong_lives`.
local TYPING_SCHEMA = schema_of({
    { id = "mode", type = "choice", choices = { "letters", "words" }, default = "letters", group = "Letters",
      label = "Each carries", help = "letters: one letter of `letters`, popped by typing it; words: a word of `words`, typed letter by letter." },
    { id = "words", type = "list", default = { "CAT", "DOG", "SUN" }, by_level = true, group = "Letters", label = "The words carried (words)",
      help = "The words, chosen by chance as each thing comes (mode words)." },
    { id = "letters", type = "text", default = "ASDFJKL", by_level = true, group = "Letters", label = "The letters carried", help = "The letters the drifting things carry, drawn by chance." },
    { id = "case", type = "bool", default = false, group = "Letters", label = "Case counts", help = "Typing must match the letters' case." },
    { id = "wrong_lives", type = "int", min = 0, default = 0, by_level = true, group = "Letters",
      label = "Lives lost by a letter no one carries", help = "Lives lost by typing a letter that nothing carries." },
    { id = "keyboard", type = "choice", choices = { "physical", "onscreen", "both" }, default = "both", group = "Letters", label = "Typed on", help = "physical: the keyboard; onscreen: keys drawn on the screen and clicked; both." },
    { id = "key_size", type = "number", min = 8, default = 44, group = "Letters", label = "An on-screen key's size", help = "The size of a key drawn on the screen." },
    { id = "carrier", type = "list", default = {}, group = "Drifting", label = "What carries a letter (w, h, color, looks...)", help = "How a thing that carries a letter looks: its size, color and looks." },
    { id = "from", type = "choice", choices = { "edge:bottom", "edge:top", "edge:left", "edge:right" }, default = "edge:bottom",
      group = "Drifting", label = "Where they come from", help = "The edge the things come from and drift away from." },
    { id = "drift_speed", type = "list", default = { 60, 90 }, by_level = true, group = "Drifting",
      label = "Speed (points a second, or {min, max})", help = "How fast they drift (points a second; a list of one, or { min, max } for a speed by chance)." },
    { id = "every_ms", type = "int", min = 1, default = 1200, by_level = true, group = "Drifting", label = "One comes so often (ms)", help = "A new one comes so often." },
    { id = "jitter_ms", type = "int", min = 0, default = 300, by_level = true, group = "Drifting", label = "Up to so much later by chance (ms)", help = "Each comes up to so much later, by chance." },
    { id = "first_ms", type = "int", min = 0, default = 300, group = "Drifting", label = "The first comes after (ms)", help = "The first comes after so long." },
    { id = "max_alive", type = "int", min = 1, default = 5, by_level = true, group = "Drifting", label = "At once", help = "How many may be drifting at once." },
    { id = "total", type = "int", min = 1, by_level = true, group = "Drifting", label = "How many come (none: no end)", help = "How many come in all (none: no end)." },
})

local function typing_expand(o)
    local a = R.area
    local tpl = copy(o.carrier)
    tpl.w, tpl.h = num(tpl.w, 56), num(tpl.h, 70)
    tpl.color = tpl.color or "red"
    tpl.shape = tpl.shape or "circle"
    tpl.groups = { "carrier" }
    tpl.size = tpl.size or 26
    local parts = {}
    local words = o.mode == "words" and type(o.words) == "table" and o.words or nil
    if o.keyboard ~= "physical" then
        local chars, seen = {}, {}
        local source = tostring(o.letters)
        if words then
            local all = {}
            for _, w in ipairs(words) do all[#all + 1] = tostring(w) end
            source = table.concat(all)
        end
        for ch in source:gmatch("%S") do
            local key = o.case and ch or ch:upper()
            if not seen[key] then seen[key], chars[#chars + 1] = true, key end
        end
        local s = o.key_size
        local w = #chars * (s + 6) - 6
        local x0 = math.floor((a.w - w) / 2)
        for i, ch in ipairs(chars) do
            parts[#parts + 1] = { id = "key:" .. ch, x = x0 + (i - 1) * (s + 6), y = a.h - s - 12, w = s, h = s, label = ch,
                look_kind = "button_face", takes = { "press" } }
        end
    end
    local speed = o.drift_speed
    local spawner = { id = "carrier", actor = tpl, at = o.from, every_ms = o.every_ms, jitter_ms = o.jitter_ms,
        first_ms = o.first_ms, max_alive = o.max_alive, total = o.total, speed = speed }
    local events = {
        { event = "type", part = "group:carrier", score = 1, remove = true },
        { event = "out", part = "group:carrier", lives = o.miss_lives > 0 and -o.miss_lives or nil },
    }
    local m = base(o, { parts = parts, spawners = { spawner }, events = events },
        { letters = o.letters, case = o.case, wrong_lives = o.wrong_lives, from = o.from, words = words })
    return m
end

local function typing_norm(g, ch) return g.case and ch or ch:upper() end

local function carrier_n(id) return tonumber(tostring(id):match(":(%d+)$")) or 0 end

-- (Words: the word going on, else the oldest whose word begins with the letter.)
local function typed_word(p, g, ch)
    local d = D(p)
    local want = typing_norm(g, ch)
    local function rest(id)
        local w = tostring(K.get(p, id, "word") or "")
        local n = tonumber(K.get(p, id, "typed")) or 0
        return w, n
    end
    local cur = d.word
    if cur and not K.arcade.actor(p, cur) then cur = nil end
    if not cur then
        local best_n
        for _, id in ipairs(K.select(p, "group:carrier")) do
            local w = rest(id)
            if w ~= "" and typing_norm(g, w:sub(1, 1)) == want then
                local n = carrier_n(id)
                if not best_n or n < best_n then cur, best_n = id, n end
            end
        end
        if not cur then
            if (g.wrong_lives or 0) > 0 then miss(p, -g.wrong_lives) end
            return
        end
    end
    local w, n = rest(cur)
    if typing_norm(g, w:sub(n + 1, n + 1)) ~= want then
        d.word = nil
        K.set(p, cur, "typed", 0)
        K.set(p, cur, "label", w)
        if (g.wrong_lives or 0) > 0 then miss(p, -g.wrong_lives) end
        return
    end
    n = n + 1
    if n >= #w then
        d.word = nil
        K.emit(p, "type", cur, { text = w, char = ch })
        return
    end
    d.word = cur
    K.set(p, cur, "typed", n)
    K.set(p, cur, "label", w:sub(n + 1))
end

-- (The carrier that has come farthest: the one made first.)
local function typed(p, ch)
    local g = p.def.dexterity
    if not g or R.puzzle ~= p then return end
    if g.words then return typed_word(p, g, ch) end
    local want = typing_norm(g, ch)
    local best, best_n
    for _, id in ipairs(K.select(p, "group:carrier")) do
        local label = K.get(p, id, "label")
        if label and typing_norm(g, tostring(label)) == want then
            local n = tonumber(tostring(id):match(":(%d+)$")) or 0
            if not best_n or n < best_n then best, best_n = id, n end
        end
    end
    if best then
        K.emit(p, "type", best, { text = ch, char = ch })
    elseif (g.wrong_lives or 0) > 0 then
        miss(p, -g.wrong_lives)
    end
end

-- (For the solver: the letters, or what is left of the words, on the carriers there now, typed; and waiting.)
local function typing_moves(p, targets)
    local texts, seen = {}, {}
    for _, id in ipairs(K.select(p, "group:carrier")) do
        local label = K.get(p, id, "label")
        if label ~= nil and tostring(label) ~= "" and not seen[tostring(label)] then
            seen[tostring(label)] = true
            texts[#texts + 1] = tostring(label)
        end
    end
    return K.solve_live(p, targets, { typed = texts })
end

K.preset("typing_test", {
    solve_moves = typing_moves,
    solve_state = timed_state,
    about = "Letters or words carried by drifting things, typed to pop them; a rate target or a time to last.",
    player = "Types each letter (or word) before its carrier drifts away.",
    examples = { "a typing test", "bubbles popped by their letters", "words typed before they fall" },
    start = { title = "Balloons", letters = "A", every_ms = 400, first_ms = 200, jitter_ms = 0, drift_speed = { 40, 40 }, target = 3, lives = 1, keyboard = "physical" },
    schema = TYPING_SCHEMA,
    expand = typing_expand,
    enter = function(p)
        local g = p.def.dexterity
        if not g then return end
        local chars = {}
        for ch in tostring(g.letters or ""):gmatch(".") do chars[#chars + 1] = ch end
        p.kit.dexterity = {}
        K.on(p, "spawned", function(pp, _, id, data)
            if not (data and data.spawner == "carrier") then return end
            if g.words then
                if #g.words > 0 then
                    local w = tostring(g.words[K.random(#g.words)])
                    K.set(pp, id, "word", w)
                    K.set(pp, id, "typed", 0)
                    K.set(pp, id, "label", w)
                end
            elseif #chars > 0 then
                K.set(pp, id, "label", chars[K.random(#chars)])
            end
        end)
        K.on(p, "press", function(pp, _, id)
            local ch = tostring(id or ""):match("^key:(.)$")
            if ch then typed(pp, ch) end
        end)
        K.on(p, "scored", function(pp, _, _, data) if data and (data.by or 0) > 0 then hit_sound(pp) end end)
        K.on(p, "out", function(pp, _, id) if tostring(id):match("^carrier:") then miss(pp, 0) end end)
    end,
    tick = function(p)
        local g = p.def.dexterity
        if not g or g.keyboard == "onscreen" or R.caption then return end
        local input = R.input or {}
        for ch in tostring(input.typed or ""):gmatch("%S") do
            typed(p, ch)
            if R.puzzle ~= p then return end
        end
    end,
})

-- ── catch ───────────────────────────────────────────────────────────────────
-- Things move across in bands ({ y, h, kind, score, speed, every_ms, from = "left"|"right", color, label, w });
-- a rod at the top follows the pointer, and a click on the water (or `drop_key`) drops the hook. Going down it
-- catches the first thing it meets (scoring its band's `score`), then comes back up; reaching its depth with
-- nothing, it is a miss. The hook goes down to the point clicked (`drop_to` "pointer") or to the bottom.
local CATCH_SCHEMA = schema_of({
    { id = "bands", type = "list", group = "Bands", label = "Bands (y, h, kind, score, speed, every_ms, from, color, label, w)", help = "The bands things move across in: { y, h, kind, score, speed, every_ms, from = left or right, color, label, w }." },
    { id = "water", type = "list", group = "Water", label = "The water's box (x, y, w, h)", help = "The water's box (x, y, w, h); a click in it drops the hook." },
    { id = "drop_to", type = "choice", choices = { "pointer", "bottom" }, default = "pointer", group = "Line", label = "The hook goes down to", help = "pointer: the depth clicked; bottom: the bottom of the water." },
    { id = "drop_speed", type = "number", min = 1, default = 600, by_level = true, group = "Line", label = "Down, points a second", help = "How fast the hook goes down (points a second)." },
    { id = "reel_speed", type = "number", min = 1, default = 600, by_level = true, group = "Line", label = "Up, points a second", help = "How fast it is reeled up (points a second)." },
    { id = "drop_key", type = "text", default = "space", group = "Line", label = "A key that drops it", help = "A key that drops the hook as a click does." },
    { id = "rod", type = "list", default = {}, group = "Line", label = "The rod (w, h, color, y...)", help = "How the rod looks: its size, color and height." },
    { id = "hook", type = "list", default = {}, group = "Line", label = "The hook (w, h, color...)", help = "How the hook looks: its size and color." },
    { id = "line_color", type = "text", default = "white", group = "Line", label = "The line's color", help = "The color of the line between the rod and the hook." },
    { id = "max_alive", type = "int", min = 1, default = 3, by_level = true, group = "Bands", label = "At once in a band", help = "How many things may be in a band at once." },
    { id = "miss_lives", type = "int", min = 0, default = 0, by_level = true, group = "Lives", label = "Lives lost by an empty drop", help = "Lives lost when the hook comes up empty." },
    { id = "lives", type = "int", min = 0, default = 0, by_level = true, group = "Lives", label = "Lives (0: not counted)", help = "How many lives the player has (0: not counted)." },
    { id = "target", type = "int", min = 0, default = 5, by_level = true, group = "Winning", label = "Score to win (0: none)", help = "The score that wins (0: no score to reach)." },
})

local DEFAULT_BANDS = {
    { y = 240, kind = "small", score = 1, speed = 120, every_ms = 1400 },
    { y = 340, kind = "middling", score = 2, speed = 160, every_ms = 1900, from = "right" },
    { y = 440, kind = "large", score = 3, speed = 200, every_ms = 2600 },
}

local function catch_expand(o)
    local a = R.area
    local wb = type(o.water) == "table" and o.water or {}
    local wx, wy = num(wb[1] or wb.x, 0), num(wb[2] or wb.y, 200)
    local ww, wh = num(wb[3] or wb.w, a.w), num(wb[4] or wb.h, a.h - 220)
    local bands = type(o.bands) == "table" and #o.bands > 0 and o.bands or DEFAULT_BANDS
    local rod, hook = copy(o.rod), copy(o.hook)
    rod.id, rod.control, rod.follow = "rod", "pointer", "x"
    rod.w, rod.h, rod.color = num(rod.w, 16), num(rod.h, 40), rod.color or "wood"
    rod.x, rod.y = num(rod.x, a.w / 2 - rod.w / 2), num(rod.y, wy - rod.h - 60)
    hook.id, hook.control = "hook", "runner"
    hook.w, hook.h, hook.color = num(hook.w, 18), num(hook.h, 18), hook.color or "silver"
    hook.x, hook.y = rod.x + (rod.w - hook.w) / 2, rod.y + rod.h
    hook.values = { open = 0 }
    local spawners, hits = {}, {}
    for i, b in ipairs(bands) do
        local w, h = num(b.w, 70), num(b.h, 40)
        local from = b.from or "left"
        local x = from == "right" and (wx + ww) or (wx - w)
        spawners[#spawners + 1] = { id = "band" .. i, actor = { w = w, h = h, kind = b.kind or ("band" .. i), groups = { "catch" },
            color = b.color or "sea", label = b.label, picture = b.picture, looks = b.looks }, at = { { x, num(b.y, wy) } },
            aim = from == "right" and "left" or "right", speed = num(b.speed, 120), every_ms = num(b.every_ms, 1500),
            jitter_ms = b.jitter_ms, first_ms = num(b.first_ms, 200 + i * 150), max_alive = o.max_alive }
        hits[#hits + 1] = { a = "hook & value:open=1", b = "band" .. i .. ":*", score = num(b.score, 1), remove = "b",
            steps = { { emit = "hooked", part = "hook" } } }
    end
    local parts = {
        { id = "water", x = wx, y = wy, w = ww, h = wh, color = { 40, 80, 120, 90 },
          takes = { "press", { take = "key", keys = { [o.drop_key] = "press" } } } },
        { id = "line", x = 0, y = 0, w = 1, h = 1, look_kind = "line", ends = { "rod", "hook" }, line_color = o.line_color,
          line_width = 2 },
    }
    return base(o, { parts = parts, actors = { rod, hook }, spawners = spawners, hits = hits },
        { drop_to = o.drop_to, drop_speed = o.drop_speed, reel_speed = o.reel_speed, bottom = wy + wh, miss_lives = o.miss_lives })
end

-- The answer, for the solver, found by playing (R.solver.play_out): while the line is up, the thing in the water
-- that the hook can reach first is picked; a click in the water where it will be as the hook gets down to it drops
-- the hook (at its depth, where the hook goes down to the point clicked); then a wait until the line is up again.
local function catch_answer(p)
    if not (R.solver and R.solver.play_out and K.arcade) then return nil end
    local function decide(pp)
        local d, g = D(pp), pp.def.dexterity
        local st = pp.kit and pp.kit.arcade and pp.kit.arcade.list[1]
        local water = pp.by_id and pp.by_id.water
        if not (d and g and st and water) then return nil end
        if d.line ~= "up" then return { "wait 50" } end
        local rod, hook = K.arcade.actor(pp, "rod"), K.arcade.actor(pp, "hook")
        if not (rod and hook) then return nil end
        local top = rod.y + rod.h
        local best, bt, bx, by
        for _, a in ipairs(st.actors) do
            local groups = type(a.def.groups) == "table" and a.def.groups or {}
            local caught = false
            for _, gname in ipairs(groups) do if gname == "catch" then caught = true end end
            if caught then
                local cy = a.y + a.h / 2
                local t = math.max(0, (cy - top) / math.max(1, g.drop_speed or 600))
                local cx = a.x + a.w / 2 + (a.vx or 0) * (t + 0.1)
                if cx > water.x + 10 and cx < water.x + water.w - 10 and (not bt or t < bt) then best, bt, bx, by = a, t, cx, cy end
            end
        end
        if not best then return { "wait 100" } end
        local y = g.drop_to == "pointer" and by or (water.y + water.h / 2)
        return { string.format("click %d %d", math.floor(R.area.x + bx + 0.5), math.floor(R.area.y + y + 0.5)),
            "wait " .. math.floor(bt * 1000 + 150) }
    end
    return R.solver.play_out(p, decide, 400)
end

K.preset("catch", {
    solve = function(p) return catch_answer(p) end,
    about = "A line or tool dropped to catch moving things in bands, then reeled in.",
    player = "Drops the line as a fish passes, and reels it in.",
    examples = { "fishing from a pier", "a claw dropped on a prize", "a net swept at the right time" },
    start = { title = "Fishing", target = 2, lives = 0, bands = { { y = 300, h = 60, w = 200, kind = "trout", score = 2, speed = 300, every_ms = 5000, first_ms = 100 } } },
    schema = CATCH_SCHEMA,
    expand = catch_expand,
    enter = function(p)
        local g = p.def.dexterity
        if not g then return end
        p.kit.dexterity = { line = "up" }
        K.on(p, "press", function(pp, _, id)
            local d = D(pp)
            if id ~= "water" or not d or d.line ~= "up" then return end
            local hook = K.arcade.actor(pp, "hook")
            if not hook then return end
            local depth = g.bottom
            if g.drop_to == "pointer" and pp.pointer and pp.pointer.inside then depth = math.min(g.bottom, pp.pointer.y) end
            d.line, d.depth, d.caught = "down", depth, false
            K.set(pp, "hook", "open", 1)
        end)
        K.on(p, "hooked", function(pp)
            local d = D(pp)
            if d and d.line == "down" then
                d.line, d.caught = "back", true
                K.set(pp, "hook", "open", 0)
            end
        end)
    end,
    tick = function(p, ms)
        local d, g = D(p), p.def.dexterity
        if not d or not g or not K.arcade then return end
        local rod, hook = K.arcade.actor(p, "rod"), K.arcade.actor(p, "hook")
        if not rod or not hook then return end
        local hx = rod.x + (rod.w - hook.w) / 2
        local top = rod.y + rod.h
        local y = tonumber(K.get(p, "hook", "y")) or hook.y
        if d.line == "up" then
            y = top
        elseif d.line == "down" then
            y = y + g.drop_speed * ms / 1000
            if y + hook.h / 2 >= d.depth then
                y = d.depth - hook.h / 2
                d.line = "back"
                K.set(p, "hook", "open", 0)
                if not d.caught then miss(p) end
            end
        else
            y = y - g.reel_speed * ms / 1000
            if y <= top then y, d.line = top, "up" end
        end
        K.set(p, "hook", "x", math.floor(hx + 0.5))
        K.set(p, "hook", "y", math.floor(y + 0.5))
    end,
    reset = function(p)
        local d = D(p)
        if d then d.line, d.caught = "up", false end
    end,
})

-- ── throw ───────────────────────────────────────────────────────────────────
-- Held down on the board, a throw charges (its power, by `curve`) while the aim wobbles about the pointer; let go,
-- the shot flies from `from` to where it lands: the aim, put off by the power (`power_error`: points high or low
-- for each point of power away from `sweet_power`, within `power_tolerance`). The first target it lands in scores
-- (`targets` in order: { id, x, y, w, h, shape = "circle", score, color, label, and an actor's motion: control,
-- route, path, rule, speed, velocity, at_edge }); an obstacle it meets on the way stops it. `scoring` "sum" adds
-- (win at `target`), "countdown" takes away from `start_score` (win at exactly zero; below it a bust puts the
-- round's score back and ends the round). `throws` a round, `rounds` (0: no end); out of throws, the puzzle is lost.
-- With `kinds` ({ kind, label, throws, target, score, shot = { w, h, color... }, x, y }), each kind of shot is
-- chosen by its part `kind:K` (value `left`, its throws left) and counted apart: a hit adds 1 to `hits:K` (and the
-- kind's `score`, else the target's, to the score); won when every kind with a `target` has that many hits (else
-- by the score); out of every kind's throws, lost.
local THROW_SCHEMA = schema_of({
    { id = "targets", type = "list", group = "Targets", label = "Targets (id, x, y, w, h, shape, score, motion)", help = "The targets in order, the first a shot lands in scoring: { id, x, y, w, h, shape, score, color, and a motion }." },
    { id = "obstacles", type = "list", group = "Targets", label = "Obstacles (id, x, y, w, h, shape, motion)", help = "Things that stop a shot on its way: { id, x, y, w, h, shape, and a motion }." },
    { id = "board", type = "list", group = "Throwing", label = "Where the throw is held (x, y, w, h); none: the stage", help = "The box where the throw is aimed (x, y, w, h); none: the whole stage." },
    { id = "from", type = "list", group = "Throwing", label = "Where the shot flies from (x, y)", help = "The point the shot flies from (x, y)." },
    { id = "flight_ms", type = "int", min = 0, default = 400, group = "Throwing", label = "A throw flies so long (ms)", help = "How long a shot takes to fly." },
    { id = "shot", type = "list", default = {}, group = "Throwing", label = "The shot (w, h, color...)", help = "How the shot looks: its size and color." },
    { id = "charge_ms", type = "int", min = 1, default = 1000, by_level = true, group = "Throwing", label = "From no power to full (ms)", help = "How long the power takes to go from none to full while held." },
    { id = "curve", type = "choice", choices = { "linear", "ease_in", "ease_out", "pingpong" }, default = "pingpong", group = "Throwing", label = "How the power rises", help = "linear, ease_in or ease_out to full; pingpong: up and down again while held." },
    { id = "wobble", type = "number", min = 0, default = 0, by_level = true, group = "Throwing", label = "Wobble (points)", help = "How far the aim wobbles (points)." },
    { id = "wobble_ms", type = "int", min = 1, default = 1500, group = "Throwing", label = "A wobble's round (ms)", help = "How long one wobble takes, round and back." },
    { id = "sweet_power", type = "number", min = 0, max = 100, default = 100, by_level = true, group = "Throwing", label = "The best power (0 to 100)", help = "A throw at this power lands where it is aimed; away from it, off by power_error." },
    { id = "power_tolerance", type = "number", min = 0, default = 10, by_level = true, group = "Throwing", label = "Power off the best that still lands true", help = "How far the power may be from the best and still land where aimed." },
    { id = "power_error", type = "number", default = 0, by_level = true, group = "Throwing",
      label = "Points off (down, for too little) a point of power away (0: power does not count)", help = "How many points a shot lands off (lower, for too little) for each point of power away from the best (0: power does not count)." },
    { id = "scoring", type = "choice", choices = { "sum", "countdown" }, default = "sum", group = "Scoring", label = "Scored by", help = "sum: added up to the score to win; countdown: taken from the starting score, won at exactly zero." },
    { id = "start_score", type = "int", min = 1, default = 301, by_level = true, group = "Scoring", label = "Counted down from", help = "The score counted down from (countdown)." },
    { id = "throws", type = "int", min = 1, default = 3, by_level = true, group = "Rounds", label = "Throws a round", help = "How many throws a round." },
    { id = "rounds", type = "int", min = 0, default = 3, by_level = true, group = "Rounds", label = "Rounds (0: no end)", help = "How many rounds (0: no end)." },
    { id = "lives", type = "int", min = 0, default = 0, by_level = true, group = "Lives", label = "Lives (0: not counted)", help = "How many lives the player has (0: not counted)." },
    { id = "miss_lives", type = "int", min = 0, default = 0, by_level = true, group = "Lives", label = "Lives lost by a miss", help = "How many lives a miss costs." },
    { id = "target", type = "int", min = 0, default = 50, by_level = true, group = "Winning", label = "Score to win (sum)", help = "The score that wins (sum)." },
    { id = "kinds", type = "list", by_level = true, group = "Shots", label = "Kinds of shot (kind, label, throws, target, score, shot, x, y)",
      help = "Shots of several kinds, each chosen by its part kind:K and counted apart (hits:K): its throws, the hits it needs (target), what a hit scores, its look." },
})

local DEFAULT_TARGETS = {
    { id = "target:bull", x = 590, y = 190, w = 40, h = 40, shape = "circle", score = 50, color = "red" },
    { id = "target:inner", x = 550, y = 150, w = 120, h = 120, shape = "circle", score = 20, color = "green" },
    { id = "target:outer", x = 500, y = 100, w = 220, h = 220, shape = "circle", score = 5, color = "cream" },
}

local MOTION_KEYS = { "control", "route", "path", "loop", "rule", "target", "speed", "velocity", "at_edge", "radius",
    "otherwise", "turn_ms", "wait_ms" }

local function throw_actor(t, i, prefix, group, color)
    local out = copy(t)
    out.id = t.id or (prefix .. ":" .. i)
    out.w, out.h = num(t.w, 80), num(t.h, 80)
    out.groups = { group }
    out.color = t.color or color
    if t.score ~= nil then out.values = { score = t.score } end
    out.score = nil
    return out
end

local function throw_expand(o)
    local a = R.area
    local list = type(o.targets) == "table" and #o.targets > 0 and o.targets or DEFAULT_TARGETS
    local actors, order = {}, {}
    for i, t in ipairs(list) do
        local act = throw_actor(t, i, "target", "target", "cream")
        actors[#actors + 1] = act
        order[#order + 1] = act.id
    end
    local hits = {}
    for i, t in ipairs(type(o.obstacles) == "table" and o.obstacles or {}) do
        actors[#actors + 1] = throw_actor(t, i, "obstacle", "obstacle", "stone")
    end
    if type(o.obstacles) == "table" and #o.obstacles > 0 then
        hits[#hits + 1] = { a = "group:shot", b = "group:obstacle", remove = "a", steps = { { emit = "blocked", part = "$a" } } }
    end
    -- (The targets are drawn smallest last, so that the inner rings show over the outer.)
    local drawn = {}
    for i = #actors, 1, -1 do drawn[#drawn + 1] = actors[i] end
    local bd = type(o.board) == "table" and o.board or {}
    local fr = type(o.from) == "table" and o.from or {}
    local parts = {
        { id = "board", x = num(bd[1] or bd.x, 0), y = num(bd[2] or bd.y, 50), w = num(bd[3] or bd.w, a.w),
          h = num(bd[4] or bd.h, a.h - 130), color = { 0, 0, 0, 1 }, label = false,
          takes = { { take = "aim", charge_ms = o.charge_ms, curve = o.curve, wobble = o.wobble, wobble_ms = o.wobble_ms } } },
        { id = "throws", x = 20, y = a.h - 60, w = 140, h = 40, color = R.theme.veil, text_color = R.theme.veil_text,
          value = o.throws, show = "value" },
    }
    local goals
    if o.scoring == "countdown" then goals = { { kind = "values", parts = { ["stage:score"] = 0 } } } end
    local kinds
    if type(o.kinds) == "table" and #o.kinds > 0 then
        kinds = {}
        local wanted = {}
        for i, k in ipairs(o.kinds) do
            local t = type(k) == "table" and copy(k) or { kind = tostring(k) }
            t.kind = tostring(t.kind or ("shot" .. i))
            t.throws = num(t.throws, o.throws)
            kinds[#kinds + 1] = t
            local kx, ky = num(t.x, a.w - 160), num(t.y, 60 + (i - 1) * 56)
            parts[#parts + 1] = { id = "kind:" .. t.kind, x = kx, y = ky, w = 140, h = 44, label = t.label or t.kind,
                color = type(t.shot) == "table" and t.shot.color or nil, look_kind = "button_face", values = { left = t.throws },
                looks = { by_chosen = { ["true"] = { edge_color = R.theme.mark } } }, takes = { "press" } }
            parts[#parts + 1] = { id = "hits:" .. t.kind, x = kx - 70, y = ky, w = 60, h = 44, value = 0, show = "value",
                color = R.theme.veil, text_color = R.theme.veil_text }
            if t.target then wanted[#wanted + 1] = { kind = "compare", part = "hits:" .. t.kind, at_least = t.target } end
        end
        if #wanted > 0 then goals = wanted end
        parts[2].value, parts[2].show = nil, nil
        parts[2].w, parts[2].h, parts[2].color = 1, 1, { 0, 0, 0, 0 }
    end
    local m = base(o, { parts = parts, actors = drawn, hits = hits, goals = goals,
        score = o.scoring == "countdown" and o.start_score or nil }, {
        targets = order, from = { num(fr[1] or fr.x, a.w / 2), num(fr[2] or fr.y, a.h - 40) }, flight_ms = o.flight_ms,
        shot = o.shot, sweet = o.sweet_power, tolerance = o.power_tolerance, error = o.power_error, scoring = o.scoring,
        throws = o.throws, rounds = o.rounds or 0, start_score = o.start_score, kinds = kinds })
    m.structures[1].rounds = nil
    return m
end

local function inside_actor(p, id, x, y)
    local act = K.arcade.actor(p, id)
    if not act then return false end
    if (K.part(p, id) or {}).shape == "circle" then
        local r = math.min(act.w, act.h) / 2
        return (x - act.x - act.w / 2) ^ 2 + (y - act.y - act.h / 2) ^ 2 <= r * r
    end
    return x >= act.x and x <= act.x + act.w and y >= act.y and y <= act.y + act.h
end

-- (A throw used: the next round as the round's throws run out; out of rounds, the puzzle is lost. With kinds, the
-- kind's throws go down; out of every kind's, the puzzle is lost.)
local function throw_used(p)
    local d, g = D(p), p.def.dexterity
    if g.kinds then
        local k = d.thrown
        if k then
            local left = math.max(0, (tonumber(K.get(p, "kind:" .. k, "left")) or 0) - 1)
            K.set(p, "kind:" .. k, "left", left)
        end
        for _, t in ipairs(g.kinds) do
            if (tonumber(K.get(p, "kind:" .. t.kind, "left")) or 0) > 0 then return end
        end
        K.lose(p)
        return
    end
    d.left = d.left - 1
    if d.left <= 0 then
        d.round = d.round + 1
        if g.rounds > 0 and d.round > g.rounds then
            K.set(p, "throws", "value", 0)
            K.lose(p)
            return
        end
        d.left = g.throws
        d.round_score = K.arcade.score(p)
    end
    K.set(p, "throws", "value", d.left)
end

local function landed(p, x, y)
    local d, g = D(p), p.def.dexterity
    if not d then return end
    d.flying = nil
    local got
    for _, id in ipairs(g.targets) do
        if inside_actor(p, id, x, y) then got = id break end
    end
    K.emit(p, "landed", got, { x = x, y = y })
    if R.puzzle ~= p then return end
    if got and g.kinds and d.thrown then
        local kind
        for _, t in ipairs(g.kinds) do if t.kind == d.thrown then kind = t end end
        local hid = "hits:" .. d.thrown
        K.set(p, hid, "value", (tonumber(K.get(p, hid, "value")) or 0) + 1)
        K.arcade.add_score(p, num(kind and kind.score, tonumber(K.get(p, got, "score")) or 0))
        hit_sound(p)
    elseif got then
        local n = tonumber(K.get(p, got, "score")) or 0
        if g.scoring == "countdown" then
            local left = K.arcade.score(p) - n
            if left < 0 then
                K.arcade.add_score(p, d.round_score - K.arcade.score(p))
                if g.miss_sound then neo.sound(g.miss_sound) end
                d.left = 1
            else
                K.arcade.add_score(p, -n, nil)
                hit_sound(p)
            end
        else
            K.arcade.add_score(p, n)
            hit_sound(p)
        end
    else
        miss(p)
    end
    if R.puzzle ~= p or p.solving then return end
    throw_used(p)
end

local function throw_start(p)
    local g = p.def.dexterity
    p.kit.dexterity = { left = g.throws, round = 1, round_score = g.scoring == "countdown" and g.start_score or 0 }
    if g.kinds then
        for _, t in ipairs(g.kinds) do
            K.set(p, "kind:" .. t.kind, "left", t.throws)
            K.set(p, "hits:" .. t.kind, "value", 0)
        end
        p.kit.dexterity.kind = g.kinds[1].kind
        for _, t in ipairs(g.kinds) do K.set(p, "kind:" .. t.kind, "chosen", t.kind == g.kinds[1].kind) end
        return
    end
    K.set(p, "throws", "value", g.throws)
end

-- (A kind of shot chosen, while it has throws left.)
local function choose_kind(p, k)
    local d, g = D(p), p.def.dexterity
    if not (d and g.kinds) or d.flying then return end
    if (tonumber(K.get(p, "kind:" .. k, "left")) or 0) <= 0 then return end
    d.kind = k
    for _, t in ipairs(g.kinds) do K.set(p, "kind:" .. t.kind, "chosen", t.kind == k) end
end

-- The answer, for the solver: each throw still wanted held on the board at a point of a target that lands there
-- (inside it and in no target before it in the order), as long as the power takes to reach the best power, then let
-- go and its flight waited out. The targets aimed at: the highest scoring (sum), the highest that does not go below
-- zero (countdown), or any (kinds, each kind chosen and thrown until its hits are reached). A power curve that
-- eases, or no target to land in: none.
local function throw_answer(p)
    local g, d = p.def.dexterity, D(p)
    if not (g and d) then return nil end
    local board
    for _, t in ipairs(type(p.make.parts) == "table" and p.make.parts or {}) do
        if type(t) == "table" and t.id == "board" then board = t end
    end
    local aim = board and type(board.takes) == "table" and type(board.takes[1]) == "table" and board.takes[1] or {}
    local curve = aim.curve or "pingpong"
    if curve ~= "linear" and curve ~= "pingpong" then return nil end
    local hold = math.floor((tonumber(aim.charge_ms) or 1000) * (tonumber(g.sweet) or 100) / 100 + 0.5)
    local boxes = {}
    for _, id in ipairs(g.targets or {}) do
        local act = K.arcade.actor(p, id)
        if act then boxes[#boxes + 1] = { id = id, x = act.x, y = act.y, w = act.w, h = act.h, score = tonumber(K.get(p, id, "score")) or 0 } end
    end
    local function point_for(i)
        local b = boxes[i]
        for _, f in ipairs({ 0, 0.35, 0.6, 0.8 }) do
            for _, dir in ipairs({ { 0, 1 }, { 0, -1 }, { 1, 0 }, { -1, 0 } }) do
                local x, y = b.x + b.w / 2 + dir[1] * f * b.w / 2, b.y + b.h / 2 + dir[2] * f * b.h / 2
                local before = false
                for k = 1, i - 1 do
                    if inside_actor(p, boxes[k].id, x, y) then before = true end
                end
                if not before and inside_actor(p, b.id, x, y) then return math.floor(x + 0.5), math.floor(y + 0.5) end
            end
        end
        return nil
    end
    local out = {}
    local function throw_at(i)
        local x, y = point_for(i)
        if not x then return false end
        local sx, sy = R.area.x + x, R.area.y + y
        out[#out + 1] = string.format("down %d %d", sx, sy)
        out[#out + 1] = "wait " .. hold
        out[#out + 1] = "up"
        out[#out + 1] = "wait " .. ((tonumber(g.flight_ms) or 400) + 400)
        return true
    end
    if #boxes == 0 then return nil end
    if g.kinds then
        for _, t in ipairs(g.kinds) do
            local need = (tonumber(t.target) or 0) - (tonumber(K.get(p, "hits:" .. t.kind, "value")) or 0)
            if need > 0 then
                out[#out + 1] = "click puzzle:kind:" .. t.kind
                for _ = 1, need do if not throw_at(1) then return nil end end
            end
        end
        return #out > 0 and out or nil
    end
    local score = K.arcade.score(p) or 0
    if g.scoring == "countdown" then
        local left = score
        for _ = 1, 50 do
            if left <= 0 then break end
            local best
            for i, b in ipairs(boxes) do
                if b.score > 0 and b.score <= left and (not best or b.score > boxes[best].score) and point_for(i) then best = i end
            end
            if not best then return nil end
            throw_at(best)
            left = left - boxes[best].score
        end
    else
        local want = 0
        for _, gl in ipairs(type(p.make.goals) == "table" and p.make.goals or {}) do
            if type(gl) == "table" and gl.kind == "score" then want = math.max(want, tonumber(gl.at_least) or 0) end
        end
        local best
        for i, b in ipairs(boxes) do
            if b.score > 0 and (not best or b.score > boxes[best].score) and point_for(i) then best = i end
        end
        if not best then return nil end
        for _ = 1, 50 do
            if score >= want then break end
            throw_at(best)
            score = score + boxes[best].score
        end
    end
    return #out > 0 and out or nil
end

K.preset("throw", {
    solve = function(p) return throw_answer(p) end,
    about = "A throw or shot aimed with a wobble and charged; targets, obstacles, kinds of shot counted apart, rounds, scoring by sum or count down to zero.",
    player = "Aims, charges and throws at the targets.",
    examples = { "darts at a board", "a ball thrown at cans", "a horseshoe toss", "pebbles thrown at a window" },
    start = { title = "Darts", board = { 340, 100, 600, 400 }, target = 50, throws = 3, rounds = 1, targets = { { id = "target:bull", x = 610, y = 270, w = 60, h = 60, shape = "circle", score = 50, color = "red" }, { id = "target:ring", x = 540, y = 200, w = 200, h = 200, shape = "circle", score = 10, color = "cream" } } },
    schema = THROW_SCHEMA,
    expand = throw_expand,
    enter = function(p)
        local g = p.def.dexterity
        if not g then return end
        throw_start(p)
        K.on(p, "press", function(pp, _, id)
            local k = tostring(id or ""):match("^kind:(.+)$")
            if k then choose_kind(pp, k) end
        end)
        K.on(p, "aim", function(pp, _, id, data)
            local d = D(pp)
            if id ~= "board" or not d or d.flying then return end
            local shot = copy(g.shot)
            if g.kinds then
                if not d.kind or (tonumber(K.get(pp, "kind:" .. d.kind, "left")) or 0) <= 0 then return end
                d.thrown = d.kind
                for _, t in ipairs(g.kinds) do
                    if t.kind == d.kind then
                        for k2, v in pairs(type(t.shot) == "table" and t.shot or {}) do shot[k2] = v end
                    end
                end
            end
            local power = data.power or 0
            local off = power - g.sweet
            if math.abs(off) <= g.tolerance then off = 0 end
            local lx, ly = data.x, data.y - off * g.error
            local w, h = num(shot.w, 16), num(shot.h, 16)
            shot.id, shot.control, shot.loop, shot.shape = "shot", "path", "once", shot.shape or "circle"
            shot.w, shot.h, shot.color, shot.groups = w, h, shot.color or "yellow", { "shot" }
            shot.path = { { g.from[1] - w / 2, g.from[2] - h / 2, 0 }, { lx - w / 2, ly - h / 2, math.max(1, g.flight_ms) } }
            if K.arcade.actor(pp, "shot") then K.arcade.remove(pp, "shot") end
            K.arcade.add_actor(pp, shot)
            d.flying = { x = lx, y = ly }
            K.emit(pp, "thrown", "shot", { power = power, x = lx, y = ly })
        end)
        K.on(p, "arrived", function(pp, _, id)
            local d = D(pp)
            if id ~= "shot" or not (d and d.flying) then return end
            local at = d.flying
            K.arcade.remove(pp, "shot")
            landed(pp, at.x, at.y)
        end)
        K.on(p, "blocked", function(pp, _, id)
            local d = D(pp)
            if id ~= "shot" or not (d and d.flying) then return end
            d.flying = nil
            miss(pp)
            if R.puzzle == pp and not pp.solving then throw_used(pp) end
        end)
    end,
    reset = function(p) if p.def.dexterity then throw_start(p) end end,
})

-- ── orders ──────────────────────────────────────────────────────────────────
-- Orders come one at a time on the ticket. Ingredients are taken from their bins (sources) into the hand and put on
-- the plate's places or at stations; a station works what is put there over time (`times`: the ms at which it
-- reaches each further state of `states`, under / well / over done by default; `makes` = { KIND = KIND } turns one
-- thing into another once its first time is reached). Serve gives the plate: right (each item there, kinds and
-- states; in order with `ordered`) scores the order's tip and the next comes; wrong or too late (`order_ms`) is a
-- miss. The ticket shows the items, or with `show_items = false` the order's `clue`. Won when every order is served
-- (or at `target`, if given); lost with no lives left.
local ORDERS_SCHEMA = schema_of({
    { id = "orders", type = "list", by_level = true, group = "Orders",
      label = "Orders (items = { KIND or KIND:STATE }, clue, tip, right, wrong)", help = "The orders: { items = { KIND or KIND:STATE }, clue, tip, right, wrong }." },
    { id = "order", type = "choice", choices = { "list", "random" }, default = "list", group = "Orders", label = "Orders come", help = "list: in the order given; random: by chance." },
    { id = "show_items", type = "bool", default = true, by_level = true, group = "Orders", label = "The ticket shows the items (else the clue)", help = "The ticket shows the items wanted; without, it shows the order's clue." },
    { id = "ordered", type = "bool", default = false, group = "Orders", label = "Items in the plate's order", help = "The items must be on the plate in the order given." },
    { id = "order_ms", type = "int", min = 0, default = 0, by_level = true, group = "Orders", label = "Each order's time (0: no clock)", help = "Each order must be served within so long (0: no clock)." },
    { id = "tip", type = "int", min = 0, default = 1, group = "Orders", label = "Tip when an order gives none", help = "The tip for an order that names none." },
    { id = "tip_by_time", type = "bool", default = false, group = "Orders", label = "The tip shrinks with the time gone", help = "The tip grows smaller as the order's time goes by." },
    { id = "ingredients", type = "list", group = "Kitchen", label = "Ingredients (kind, label, color, picture, count, x, y, w, h)", help = "The ingredients: { kind, label, color, picture, count, x, y, w, h }." },
    { id = "stations", type = "list", group = "Kitchen", label = "Stations (id, label, accepts, times, states, makes, x, y, w, h)", help = "Stations that work what is put there over time: { id, label, accepts, times, states, makes, x, y, w, h }." },
    { id = "states", type = "list", default = { "under", "well", "over" }, group = "Kitchen", label = "Cooking states, in order", help = "The cooking states a station takes things through, in order." },
    { id = "state_colors", type = "list", default = { well = "brown", over = "ink" }, group = "Kitchen", label = "Each cooking state's color ({ STATE = color })", help = "The color a thing shows in each cooking state." },
    { id = "plate_size", type = "int", min = 1, default = 4, by_level = true, group = "Kitchen", label = "Items a plate holds", help = "How many items the plate holds." },
    { id = "trash", type = "bool", default = true, group = "Kitchen", label = "A trash can for what is held", help = "A trash can takes what is held." },
    { id = "clear_on_wrong", type = "bool", default = true, group = "Kitchen", label = "A wrong plate is thrown out", help = "A wrong plate is thrown out." },
    { id = "lives", type = "int", min = 0, default = 3, by_level = true, group = "Lives", label = "Misses allowed (0: no end)", help = "How many misses are allowed (0: no end)." },
    { id = "target", type = "int", min = 0, default = 0, by_level = true, group = "Winning",
      label = "Tips to win (0: every order served)", help = "The tips that win (0: every order served)." },
})

local DEFAULT_INGREDIENTS = {
    { kind = "bun", label = "Bun", color = "sand" },
    { kind = "patty", label = "Patty", color = "rose" },
    { kind = "lettuce", label = "Lettuce", color = "green" },
}
local DEFAULT_STATIONS = { { id = "grill", label = "Grill", accepts = { "patty" }, times = { 2000, 4000 } } }
local DEFAULT_ORDERS = { { items = { "bun", "patty:well" }, clue = "Something hot in a bun.", tip = 2 } }

local function orders_expand(o)
    local a = R.area
    local ingredients = type(o.ingredients) == "table" and #o.ingredients > 0 and o.ingredients or DEFAULT_INGREDIENTS
    local stations = type(o.stations) == "table" and o.stations or DEFAULT_STATIONS
    local orders = type(o.orders) == "table" and #o.orders > 0 and o.orders or DEFAULT_ORDERS
    local sources = {}
    for i, ing in ipairs(ingredients) do
        sources[#sources + 1] = { id = "bin:" .. ing.kind, kind = ing.kind, count = ing.count, x = num(ing.x, 40 + (i - 1) * 100),
            y = num(ing.y, 70), w = num(ing.w, 80), h = num(ing.h, 60), color = ing.color, label = ing.label,
            piece = { kind = ing.kind, label = ing.label, color = ing.color, picture = ing.picture, w = 60, h = 44 } }
    end
    local places = {}
    for i, s in ipairs(stations) do
        places[#places + 1] = { id = s.id or ("station" .. i), x = num(s.x, 40 + (i - 1) * 140), y = num(s.y, 200),
            w = num(s.w, 120), h = num(s.h, 90), accepts = s.accepts }
    end
    local plate_w = o.plate_size * 88 - 8
    local plate_x = math.floor((a.w - plate_w - 130) / 2)
    local structures = {
        { kind = "slots", id = "plate", prefix = "plate", count = o.plate_size, x = plate_x, y = a.h - 190,
          w = 80, h = 60, gap = 8, ordered = o.ordered, sources = sources },
    }
    if #places > 0 then
        structures[#structures + 1] = { kind = "slots", id = "stations", prefix = "station", places = places }
    end
    local parts = {
        { id = "ticket", x = a.w - 330, y = 60, w = 310, h = 110, color = "paper", text_color = "ink", size = R.theme.text_body },
        { id = "feedback", x = a.w - 330, y = 180, w = 310, h = 40, color = { 0, 0, 0, 0 }, text_color = R.theme.scene_text, label = "" },
        { id = "serve", x = plate_x + plate_w + 20, y = a.h - 190, w = 110, h = 60, look_kind = "button_face", label = text("serve"),
          takes = { "press" } },
        { id = "served", x = 20, y = a.h - 60, w = 100, h = 40, color = R.theme.veil, text_color = R.theme.veil_text, value = 0,
          show = "value" },
    }
    if o.trash then
        parts[#parts + 1] = { id = "trash", x = 20, y = a.h - 200, w = 90, h = 90, color = "gray", label = text("trash"),
            takes = { "press" } }
    end
    local runners = {}
    if (o.order_ms or 0) > 0 then
        runners[#runners + 1] = { kind = "clock", id = "order", ms = o.order_ms, start = "never", on_end = "none",
            display = o.clock }
    end
    local goals
    if (o.target or 0) <= 0 then goals = { { kind = "values", parts = { served = #orders } } } end
    local glue_orders = {}
    for i, ord in ipairs(orders) do glue_orders[i] = ord end
    local stations_glue = {}
    for i, s in ipairs(stations) do
        stations_glue["station:" .. (s.id or ("station" .. i))] = { times = s.times or { 2000, 4000 },
            states = s.states or o.states, makes = s.makes }
    end
    local m = base(o, { parts = parts, structures = structures, runners = runners, goals = goals,
        takes = { { take = "pick", parts = "bin:*", from = "source" }, { take = "pick", parts = "piece:*" },
            { take = "drop", parts = "plate:*" }, { take = "drop", parts = "station:*" } } }, {
        orders = glue_orders, order = o.order, show_items = o.show_items, ordered = o.ordered, order_ms = o.order_ms,
        tip = o.tip, tip_by_time = o.tip_by_time, states = o.states, state_colors = o.state_colors,
        stations = stations_glue, clear_on_wrong = o.clear_on_wrong, plate_size = o.plate_size })
    m.structures[1].hud = o.hud or (o.lives > 0 and { "score", "lives" } or { "score" })
    return m
end

local function item_of(it)
    if type(it) == "table" then return it.kind, it.state end
    local kind, state = tostring(it):match("^([^:]+):(.+)$")
    if kind then return kind, state end
    return tostring(it), nil
end

local function item_text(g, it)
    local kind, state = item_of(it)
    return state and (state .. " " .. kind) or kind
end

local function plate_pieces(p, g)
    local out = {}
    for i = 1, g.plate_size do
        for _, piece in ipairs(K.contents(p, "plate:" .. i) or {}) do out[#out + 1] = piece end
    end
    return out
end

local function piece_fits(p, g, piece, it)
    local kind, state = item_of(it)
    if tostring(K.get(p, piece, "kind")) ~= kind then return false end
    if state == nil then return true end
    local have = K.get(p, piece, "cook") or (g.states and g.states[1])
    return tostring(have) == state
end

local function plate_right(p, g, order)
    local items = type(order.items) == "table" and order.items or {}
    local pieces = plate_pieces(p, g)
    if #pieces ~= #items then return false end
    if g.ordered then
        for i, it in ipairs(items) do if not piece_fits(p, g, pieces[i], it) then return false end end
        return true
    end
    local used = {}
    for _, it in ipairs(items) do
        local found = false
        for j, piece in ipairs(pieces) do
            if not used[j] and piece_fits(p, g, piece, it) then used[j], found = true, true break end
        end
        if not found then return false end
    end
    return true
end

local function clear_plate(p, g)
    for _, piece in ipairs(plate_pieces(p, g)) do K.remove(p, piece) end
end

local function show_order(p)
    local d, g = D(p), p.def.dexterity
    local order = d.list[d.at]
    if not order then
        K.set(p, "ticket", "label", text("order_done"))
        if K.runner_stop then K.runner_stop(p, "order") end
        return
    end
    local label
    if g.show_items or not order.clue then
        local names = {}
        for _, it in ipairs(type(order.items) == "table" and order.items or {}) do names[#names + 1] = item_text(g, it) end
        label = text("order_ticket", { items = table.concat(names, ", "), clue = order.clue or "" })
    else
        label = order.clue
    end
    K.set(p, "ticket", "label", label)
    if (g.order_ms or 0) > 0 and K.runner_start then K.runner_start(p, "order") end
end

local function next_order(p)
    local d = D(p)
    d.at = d.at + 1
    show_order(p)
end

local function orders_start(p)
    local g = p.def.dexterity
    local list = {}
    for i, ord in ipairs(g.orders) do list[i] = ord end
    if g.order == "random" then K.shuffle(list) end
    p.kit.dexterity = { list = list, at = 1, cook = {} }
    K.set(p, "feedback", "label", "")
    show_order(p)
end

local function served_wrong(p, why)
    local d, g = D(p), p.def.dexterity
    local order = d.list[d.at] or {}
    K.set(p, "feedback", "label", why == "late" and (order.late or text("order_late")) or (order.wrong or text("order_wrong")))
    if g.clear_on_wrong or why == "late" then clear_plate(p, g) end
    miss(p)
    if R.puzzle ~= p then return end
    if why == "late" then next_order(p) end
end

local function serve(p)
    local d, g = D(p), p.def.dexterity
    local order = d.list[d.at]
    if not order then return end
    if not plate_right(p, g, order) then
        served_wrong(p, "wrong")
        return
    end
    local tip = num(order.tip, g.tip)
    if g.tip_by_time and (g.order_ms or 0) > 0 then
        local left = tonumber(K.get(p, "clock:order", "value")) or 0
        tip = math.max(0, math.ceil(tip * math.min(1, left * 1000 / g.order_ms)))
    end
    clear_plate(p, g)
    K.set(p, "feedback", "label", order.right or text("order_right"))
    K.set(p, "served", "value", (tonumber(K.get(p, "served", "value")) or 0) + 1)
    K.emit(p, "served", nil, { order = d.at, tip = tip })
    if tip > 0 then K.arcade.add_score(p, tip) end
    hit_sound(p)
    if R.puzzle ~= p or p.solving then return end
    next_order(p)
end

-- (What is at a station is worked: its time there, its state, and what it turns into.)
local function cook(p, ms)
    local d, g = D(p), p.def.dexterity
    for place, s in pairs(g.stations) do
        for _, piece in ipairs(K.contents(p, place) or {}) do
            local t = (d.cook[piece] or 0) + ms
            d.cook[piece] = t
            local states = s.states or g.states or {}
            local n = 1
            for i, at in ipairs(s.times or {}) do if t >= at then n = i + 1 end end
            local state = states[math.min(n, #states)]
            if state and K.get(p, piece, "cook") ~= state then
                K.set(p, piece, "cook", state)
                local color = type(g.state_colors) == "table" and g.state_colors[state]
                if color then K.set(p, piece, "color", color) end
            end
            local into = type(s.makes) == "table" and s.makes[tostring(K.get(p, piece, "kind"))]
            if into and n >= 2 then
                K.set(p, piece, "kind", into)
                K.set(p, piece, "label", into)
            end
        end
    end
end

-- The answer, for the solver: every order still to come, in the order they come, made up and served. An item a
-- station makes, or one wanted in a state, is taken from its bin to the station that makes it (or takes it), waited
-- for until it reaches that state (and no further), then put on the plate; the rest go from their bins straight to
-- the plate; then Serve. An item that no bin or station gives: none.
local function orders_answer(p)
    local d, g = D(p), p.def.dexterity
    local st = p.kit and p.kit.struct
    if not (d and g and st) then return nil end
    local bins = {}
    for _, t in ipairs(type(p.make.structures) == "table" and p.make.structures or {}) do
        for _, src in ipairs(type(t) == "table" and type(t.sources) == "table" and t.sources or {}) do bins[tostring(src.kind)] = true end
    end
    local n = st.next_piece or 0
    local out = {}
    for k = d.at, #d.list do
        local cooked, direct = {}, {}
        for j, it in ipairs(type(d.list[k].items) == "table" and d.list[k].items or {}) do
            local kind, state = item_of(it)
            local plan
            for sid, s in pairs(g.stations or {}) do
                local states = s.states or g.states or {}
                local from
                for src, into in pairs(type(s.makes) == "table" and s.makes or {}) do
                    if tostring(into) == kind and bins[tostring(src)] then from = tostring(src) end
                end
                if not from and state and bins[kind] then from = kind end
                if from then
                    local at = 1
                    if state then
                        at = nil
                        for i, name in ipairs(states) do if tostring(name) == state then at = i end end
                    elseif from ~= kind then
                        at = 2
                    end
                    if at then
                        local times = s.times or {}
                        local start = at > 1 and (tonumber(times[at - 1]) or 0) or 0
                        local stop = tonumber(times[at])
                        -- (With no next state, it is taken as soon as it is ready: a click lands some frames after it is
                        -- given, so the wait ends a little before, and an order's time is not spent waiting.)
                        local wait = stop and math.floor((start + stop) / 2) or math.max(0, start - 30)
                        plan = { from = from, station = sid, wait = wait, plate = j }
                    end
                end
            end
            if plan then cooked[#cooked + 1] = plan
            elseif bins[kind] and state == nil then direct[#direct + 1] = { from = kind, plate = j }
            else return nil end
        end
        local longest = 0
        for _, c in ipairs(cooked) do
            out[#out + 1] = "click puzzle:bin:" .. c.from
            out[#out + 1] = "click puzzle:" .. c.station
            n = n + 1
            c.piece = "piece:" .. n
            longest = math.max(longest, c.wait)
        end
        for _, c in ipairs(direct) do
            out[#out + 1] = "click puzzle:bin:" .. c.from
            out[#out + 1] = "click puzzle:plate:" .. c.plate
            n = n + 1
        end
        if longest > 0 then out[#out + 1] = "wait " .. longest end
        for _, c in ipairs(cooked) do
            out[#out + 1] = "click puzzle:" .. c.piece
            out[#out + 1] = "click puzzle:plate:" .. c.plate
        end
        out[#out + 1] = "click puzzle:serve"
        out[#out + 1] = "wait 200"
    end
    return #out > 0 and out or nil
end

K.preset("orders", {
    solve = function(p) return orders_answer(p) end,
    about = "Orders made up from parts and processors, by time or by recipe; cooking states; orders deduced from clues.",
    player = "Makes each order from the parts before its time runs out.",
    examples = { "meals served at a diner", "drinks mixed to order", "sandwiches made from clues" },
    start = { title = "The grill", lives = 2, orders = { { items = { "bun", "patty:well" }, tip = 3 }, { items = { "lettuce" }, tip = 1 } } },
    schema = ORDERS_SCHEMA,
    expand = orders_expand,
    enter = function(p)
        local g = p.def.dexterity
        if not g then return end
        orders_start(p)
        K.on(p, "press", function(pp, _, id)
            if not D(pp) then return end
            if id == "serve" then serve(pp)
            elseif id == "trash" then
                local held = K.held(pp)
                if held then K.send_back(pp, held) end
            end
        end)
        K.on(p, "timeout", function(pp, _, id)
            if id == "clock:order" and D(pp) then served_wrong(pp, "late") end
        end)
    end,
    tick = function(p, ms) if D(p) and p.def.dexterity then cook(p, ms) end end,
    reset = function(p) if p.def.dexterity then orders_start(p) end end,
})
end
