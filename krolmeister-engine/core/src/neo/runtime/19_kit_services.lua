-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: services (boards by level, second chance, replay, scores, rewards, the arcade menu) ───
-- Services are kinds of R.kit.service_kinds, named in a puzzle's `services = { name = spec, ... }`. The maker's own
-- `services` are read beside a preset's, so every preset takes them without options of its own; `repeatable` (the
-- replay service), `second_chance` (also inside `lose`) and `reward` are the same services given at the top.
-- Boards by level are the puzzle's `levels` table: a level's entry replaces whole keys (a grid, parts, answers,
-- services) as the puzzle opens, so each level may hold a board of its own.
do
local K = R.kit

-- Words the services show or say; the manifest's `texts` replace any of them.
local TEXTS = {
    second_chance = "Try again from where this puzzle began?",
    second_chance_yes = "Try again",
    second_chance_no = "Give up",
    score_said = "Score: {score}",
    best_said = "Best: {best}",
    reward_said = "You earn {amount} {currency}.",
    arcade_best = "best {best}",
    arcade_empty = "Nothing to play yet.",
    arcade = "Arcade",
}
local function text(key, fill)
    local texts = R.manifest.texts
    local s = (type(texts) == "table" and texts[key]) or TEXTS[key] or key
    for k, v in pairs(fill or {}) do s = s:gsub("{" .. k .. "}", (tostring(v):gsub("%%", "%%%%"))) end
    return s
end

-- The game's state put back as a text of it held it, in place (S itself stays the same table).
local function put_back(text_of_state)
    local saved = R.unserialize(text_of_state)
    if type(saved) ~= "table" then return end
    for k in pairs(S) do S[k] = nil end
    for k, v in pairs(saved) do S[k] = v end
end

local function puzzle_id(p) return p.def.id or p.kind end

-- ── puzzles kept by id: neo.puzzle.define(kind, def) and neo.puzzle.open(id) ──
-- A puzzle defined once (as the game's scripts load) can be opened by its id from anywhere, and replayed from the
-- arcade menu.
K.defined, K.defined_order = {}, {}
function neo.puzzle.define(kind, def)
    if type(kind) ~= "string" or type(def) ~= "table" or type(def.id) ~= "string" then
        error("neo.puzzle.define needs a kind and a definition with an id", 2)
    end
    if not K.defined[def.id] then K.defined_order[#K.defined_order + 1] = def.id end
    K.defined[def.id] = { kind = kind, def = def }
    return def
end
function neo.puzzle.open(id)
    local d = K.defined[id]
    if not d then
        R.log("kit: no puzzle defined as " .. tostring(id))
        return nil
    end
    local opener = neo.puzzle[d.kind]
    if type(opener) ~= "function" then
        R.log("kit: no puzzle kind " .. tostring(d.kind))
        return nil
    end
    return opener(d.def)
end

-- ── scores, kept with the player's options (apart from saved games) ─────────
local function score_store()
    if type(R.options.kit_scores) ~= "table" then R.options.kit_scores = {} end
    return R.options.kit_scores
end
local function store_scores() host.save_write("options", R.serialize(R.options)) end

-- The scores kept for a puzzle, best first.
function K.scores(id)
    local e = score_store()[id]
    return R.copy(e and e.list or {})
end
neo.puzzle.scores = K.scores
-- Forgets a puzzle's scores and that it was finished (every puzzle's, with no id).
function K.clear_scores(id)
    if id == nil then R.options.kit_scores = {} else score_store()[id] = nil end
    store_scores()
end
neo.puzzle.clear_scores = K.clear_scores
local function best_of(id)
    local e = score_store()[id]
    return e and e.list and e.list[1]
end
local function finished(id)
    local e = score_store()[id]
    return S.flags["solved." .. id] == true or (e ~= nil and e.finished == true)
end

-- A puzzle's score now, from what its replay service names: "time" (the puzzle's time, ms), "mistakes" (wrong
-- tries), "var:NAME" (a variable), "value:PART" or "value:PART:NAME" (a part's value), or a number.
local function score_now(p, from)
    if type(from) == "number" then return from end
    from = tostring(from or "time")
    if from == "time" then return p.clock end
    if from == "mistakes" then return p.state.mistakes or 0 end
    local var = from:match("^var:(.+)$")
    if var then return tonumber(S.vars[var]) end
    local part, name = from:match("^value:([^:]+):(.+)$")
    if not part then part = from:match("^value:(.+)$") end
    if part then return tonumber(K.get(p, part, name)) end
    return nil
end

local function shown_score(spec, v)
    if v == nil then return "-" end
    if spec.format == "time" then
        local s = math.floor(v / 1000)
        return string.format("%d:%02d", math.floor(s / 60), s % 60)
    end
    return tostring(v)
end

-- A score put in the puzzle's table (best first, `keep` of them), and the puzzle marked finished.
local function record(p, spec, mark_finished)
    local id = puzzle_id(p)
    local store = score_store()
    local e = store[id] or { list = {} }
    store[id] = e
    if mark_finished then e.finished = true end
    local v = not p.skipped and score_now(p, spec.score) or nil
    if v ~= nil then
        local list = e.list
        local low = spec.best == "low"
        local at = #list + 1
        for i, x in ipairs(list) do
            if (low and v < x) or (not low and v > x) then
                at = i
                break
            end
        end
        table.insert(list, at, v)
        while #list > (spec.keep or 5) do list[#list] = nil end
        if spec.say then
            neo.say(R.manifest.hint_voice or "narrator", text("score_said", { score = shown_score(spec, v) }) .. " "
                .. text("best_said", { best = shown_score(spec, list[1]) }))
        end
    end
    store_scores()
    return v
end

-- ── rewards in the game's own currency ──────────────────────────────────────
-- The manifest's `currency = { var = "NAME", name = "..." }` names the game's money: a variable and what it is
-- called. A reward adds `amount` (and `per_score` for each point of the replay score) to that variable.
local function currency_of(spec)
    local c = type(R.manifest.currency) == "table" and R.manifest.currency or {}
    return spec.var or c.var, spec.name or c.name
end

-- A reward given now for puzzle p (outcomes may call it too): the amount it came to, or nil.
function K.give_reward(p, spec, score)
    spec = K.with_defaults(K.service_kinds.reward.schema, spec)
    local var, name = currency_of(spec)
    if not var then
        R.log("kit: a reward with no currency variable (manifest currency.var or the reward's var)")
        return nil
    end
    local id = p and puzzle_id(p) or "?"
    local flag = "rewarded." .. id
    if spec.once and S.flags[flag] then return nil end
    if p and (p.skipped or (p.kit and p.kit.replay_run and not spec.replays)) then return nil end
    local amount = (spec.amount or 0) + math.floor((spec.per_score or 0) * (score or 0))
    if amount == 0 then return nil end
    S.vars[var] = (tonumber(S.vars[var]) or 0) + amount
    S.flags[flag] = true
    if p and p.kit and p.kit.replay_run then
        local earned = p.kit.replay_run.earned
        earned[#earned + 1] = { var = var, amount = amount, flag = flag }
    end
    if spec.say and name then neo.say(R.manifest.hint_voice or "narrator", text("reward_said", { amount = amount, currency = name })) end
    R.log("kit: reward " .. amount .. " " .. var)
    return amount
end

-- ── replays: a defined puzzle played again, the game left as it was ─────────
local replaying -- { id, state, back, earned } while a replay opens
local function replay_end(run)
    if run.ended then return end
    run.ended = true
    put_back(run.state)
    for _, e in ipairs(run.earned) do
        S.vars[e.var] = (tonumber(S.vars[e.var]) or 0) + e.amount
        S.flags[e.flag] = true
    end
    if run.back and K.defined[run.back] then neo.puzzle.open(run.back) end
end

-- Opens the defined puzzle `id` again as a replay: what it changes in the game is undone as it closes (its rewards
-- are kept), and its own on_solve, on_leave and solved_text do not run; with `back`, the defined puzzle of that id
-- (the arcade) opens again after.
function K.replay(id, back)
    local d = K.defined[id]
    if not d then
        R.log("kit: no puzzle defined as " .. tostring(id))
        return nil
    end
    local run = { id = id, state = R.serialize(S), back = back, earned = {} }
    local def = {}
    for k, v in pairs(d.def) do def[k] = v end
    def.on_solve, def.on_leave, def.solved_text = function() replay_end(run) end, function() replay_end(run) end, nil
    replaying = run
    R.log("kit: replay " .. id)
    local p = neo.puzzle[d.kind](def)
    replaying = nil
    return p
end
neo.puzzle.replay = K.replay

-- ── the services ────────────────────────────────────────────────────────────
-- The second chance: on losing, the puzzle offered again as it was when it opened (the game's state too), its wrong
-- tries, hints given and neo.keep carried over; or, giving up, the loss as it would be without it.
local function offer_off(p, sc)
    sc.offer = false
    for id in pairs(sc.locked or {}) do R.part_state(p, id).locked = nil end
    sc.locked = nil
end

local function take_chance(p, sc)
    offer_off(p, sc)
    sc.used = sc.used + 1
    local carry = { mistakes = p.state.mistakes, hint_steps = R.copy(S.hint_steps), hints_used = S.hints_used, keep = R.copy(S.keep) }
    put_back(sc.state_text)
    S.hint_steps, S.hints_used, S.keep = carry.hint_steps, carry.hints_used, carry.keep
    p.state = R.copy(sc.puzzle_state)
    p.state.mistakes = carry.mistakes
    -- (Answers found since it opened may be found again.)
    if p.kit.rules and type(p.kit.rules.found) == "table" then p.kit.rules.found = {} end
    p.reset_at = nil
    p.reset()
    R.log("kit: second chance " .. sc.used .. " for " .. puzzle_id(p))
end

local function give_up(p, sc)
    offer_off(p, sc)
    sc.gave_up = true
    local lose = p.make and p.make.lose
    local outcome = type(lose) == "table" and lose.outcome or nil
    if outcome ~= nil and outcome ~= "reset" and K.run_outcome then
        K.run_outcome(p, outcome)
    elseif type(outcome) == "function" then
        R.run(outcome, p)
    else
        p.reset()
    end
end

K.register("service", "second_chance", {
    schema = {
        { id = "chances", type = "int", default = 0, min = 0, label = "Chances (0: no limit)", group = "second chance", help = "How many times the player is offered a second chance after losing; 0 offers it every time." },
        { id = "ask", type = "bool", default = true, label = "Ask first (else taken at once)", group = "second chance", help = "The player is asked whether to take the second chance; without asking it is taken at once." },
        { id = "text", type = "text", label = "The question", group = "second chance", help = "The question asked before a second chance." },
    },
    enter = function(p, spec)
        local sc = { spec = spec, used = 0, state_text = R.serialize(S), puzzle_state = R.copy(p.state) }
        p.kit.second_chance = sc
        K.on(p, "lost", function()
            if sc.gave_up then return end
            if sc.offer then
                p.kit.loss_taken = true
                return
            end
            if spec.chances > 0 and sc.used >= spec.chances then return end
            p.kit.loss_taken = true
            if not spec.ask then return take_chance(p, sc) end
            sc.offer = true
            sc.locked = {}
            for id, part in pairs(p.by_id or {}) do
                local ps = R.part_state(p, id)
                if id ~= "leave" and not ps.locked and not tostring(id):match("^second_chance:") then
                    ps.locked = true
                    sc.locked[id] = true
                end
            end
        end)
    end,
    parts = function(p, spec, out)
        local sc = p.kit.second_chance
        if not (sc and sc.offer) then return end
        local a = R.area
        local w, h = math.min(380, a.w - 40), 140
        local x, y = math.floor((a.w - w) / 2), math.floor((a.h - h) / 2)
        out[#out + 1] = { id = "second_chance:panel", ui = true, x = x, y = y, w = w, h = h,
            label = spec.text or text("second_chance"),
            draw = function(look, on, px, py, pw, ph)
                local sx, sy = R.scene_point(px, py)
                local T = R.theme
                R.ui.box(sx, sy, pw, ph, T.radius_panel, T.surface, T.control_line, T.line_thick)
                R.text(look.label or "", sx + 16, sy + 14, pw - 32, 60, look.size or T.text_body, look.text_color or T.text, 0, -1, false, true)
            end }
        out[#out + 1] = { id = "second_chance:yes", ui = true, x = x + 20, y = y + h - 50, w = 150, h = 34,
            label = text("second_chance_yes"), draw = R.button_part_face, act = function() take_chance(p, sc) end }
        out[#out + 1] = { id = "second_chance:no", ui = true, x = x + w - 170, y = y + h - 50, w = 150, h = 34,
            label = text("second_chance_no"), draw = R.button_part_face, act = function() give_up(p, sc) end }
    end,
})

-- Replay for score: the puzzle's score (`score`, as score_now reads it) kept in a table of the best `keep`, high or
-- low first (`best`), as it is solved (or, with record = "end", lost too); `say` says the score and the best.
K.register("service", "replay", {
    schema = {
        { id = "score", type = "text", default = "time", label = "Score from (time, mistakes, var:NAME, value:PART)", group = "replay", help = "What the replay's score is: the time taken, the mistakes made, a game variable or a part's value." },
        { id = "best", type = "choice", choices = { "high", "low" }, label = "Best score (none: low for time and mistakes)", group = "replay", help = "Whether the higher or the lower score is the better one; none: lower for time and mistakes, else higher." },
        { id = "keep", type = "int", default = 5, min = 1, max = 100, label = "Scores kept", group = "replay", help = "How many best scores are kept for the scoreboard." },
        { id = "record", type = "choice", choices = { "solved", "end" }, default = "solved", label = "Scores counted", group = "replay", help = "solved: a score is recorded only when the puzzle is solved; end: also when it is lost or left." },
        { id = "say", type = "bool", default = false, label = "Say the score", group = "replay", help = "The score is said as the puzzle ends." },
        { id = "format", type = "choice", choices = { "number", "time" }, default = "number", label = "Shown as", group = "replay", help = "number: shown as it is; time: shown as minutes and seconds." },
        { id = "title", type = "text", label = "Name in the arcade", group = "replay", help = "The name the arcade menu lists the puzzle under (none: its title)." },
    },
    enter = function(p, spec)
        if spec.best == nil then
            local s = tostring(spec.score)
            spec.best = (s == "time" or s == "mistakes") and "low" or "high"
        end
        K.on(p, "solved", function() record(p, spec, true) end)
        if spec.record == "end" then K.on(p, "lost", function() record(p, spec, false) end) end
    end,
})

-- A reward in the game's currency as the puzzle is solved: `amount`, plus `per_score` for each point of its replay
-- score; `once` (the first time only), `replays` (on replays too), `say`.
K.register("service", "reward", {
    schema = {
        { id = "amount", type = "number", default = 0, label = "Amount", group = "reward", help = "How much of the game's currency is given." },
        { id = "per_score", type = "number", default = 0, label = "More for each point of score", group = "reward", help = "Added to the amount for each point of the puzzle's score." },
        { id = "var", type = "text", label = "Currency variable (none: the manifest's)", group = "reward", help = "The game variable that holds the currency (none: the one the manifest names)." },
        { id = "name", type = "text", label = "Currency name (none: the manifest's)", group = "reward", help = "The currency's name as it is said (none: the one the manifest names)." },
        { id = "once", type = "bool", default = false, label = "The first time only", group = "reward", help = "The reward is given only the first time the puzzle is solved." },
        { id = "replays", type = "bool", default = true, label = "On replays too", group = "reward", help = "The reward is given again on replays from the arcade." },
        { id = "say", type = "bool", default = true, label = "Say it", group = "reward", help = "The reward is said as it is given." },
    },
    enter = function(p, spec)
        K.on(p, "solved", function()
            local rs = p.kit.services and p.kit.services.replay
            K.give_reward(p, spec, rs and score_now(p, rs.score) or 0)
        end)
    end,
})

-- The arcade menu: a puzzle listing the defined puzzles that have the replay service and are finished (`entries`,
-- a list of ids, chooses and orders them; else every one in the order defined), each with its best score; a click
-- replays it, and the arcade opens again after (when it was itself defined, by its id).
local function replay_spec_of(def)
    local s = type(def.services) == "table" and def.services.replay or nil
    if s == nil then s = def.repeatable end
    if s == true then s = {} end
    return type(s) == "table" and s or nil
end

K.register("service", "arcade", {
    schema = {
        { id = "entries", type = "list", label = "Puzzles listed (ids; none: every repeatable one)", group = "arcade", help = "The puzzle ids listed, in order; none lists every repeatable puzzle of the game." },
        { id = "unfinished", type = "choice", choices = { "hide", "show" }, default = "hide", label = "Puzzles not yet finished", group = "arcade", help = "hide: puzzles not yet finished are left out; show: they are listed, but cannot be played yet." },
        { id = "x", type = "int", default = 60, label = "List left", group = "arcade", help = "The left edge of the list." },
        { id = "y", type = "int", default = 100, label = "List top", group = "arcade", help = "The top of the list." },
        { id = "w", type = "int", default = 0, label = "Entry width (0: the width less the margins)", group = "arcade", help = "Each entry's width; 0 takes the screen's width less the margins." },
        { id = "h", type = "int", default = 40, min = 8, label = "Entry height", group = "arcade", help = "Each entry's height." },
        { id = "gap", type = "int", default = 10, min = 0, label = "Gap", group = "arcade", help = "The space between entries." },
    },
    enter = function(p, spec) end,
    parts = function(p, spec, out)
        local ids = type(spec.entries) == "table" and spec.entries or K.defined_order
        local w = spec.w > 0 and spec.w or (R.area.w - 2 * spec.x)
        local y, any = spec.y, false
        for _, id in ipairs(ids) do
            local d = K.defined[id]
            local rs = d and replay_spec_of(d.def)
            if rs and id ~= puzzle_id(p) then
                local done = finished(id)
                if done or spec.unfinished == "show" then
                    rs = K.with_defaults(K.service_kinds.replay.schema, rs)
                    local best = best_of(id)
                    local label = rs.title or d.def.title or id
                    if best ~= nil then label = label .. "  (" .. text("arcade_best", { best = shown_score(rs, best) }) .. ")" end
                    out[#out + 1] = { id = "arcade:" .. id, x = spec.x, y = y, w = w, h = spec.h, label = label,
                        disabled = not done, draw = R.button_part_face,
                        act = function() K.replay(id, K.defined[puzzle_id(p)] and puzzle_id(p) or nil) end }
                    y = y + spec.h + spec.gap
                    any = true
                end
            end
        end
        if not any then
            out[#out + 1] = { id = "arcade:empty", x = spec.x, y = y, w = w, h = spec.h, label = text("arcade_empty"),
                draw = function(look, on, px, py, pw, ph)
                    local sx, sy = R.scene_point(px, py)
                    R.text(look.label or "", sx, sy, pw, ph, look.size or R.theme.text_body, look.text_color or R.theme.muted, 0, 0, false, true)
                end }
        end
    end,
})

-- The arcade in the game's menu: the manifest's `arcade` = true opens an arcade menu of every repeatable puzzle;
-- the id of a defined puzzle (an arcade_menu of the game's own) opens that. Not while a puzzle is open.
R.menu_extras[#R.menu_extras + 1] = function()
    local a = R.manifest.arcade
    if a == nil or a == false then return nil end
    return { "menu:arcade", text("arcade"), function()
        R.panel = nil
        if type(a) == "string" then neo.puzzle.open(a)
        else neo.puzzle.arcade_menu({ id = "arcade", title = text("arcade") }) end
    end, R.puzzle ~= nil or R.ending ~= nil }
end

-- The arcade as a preset of its own: neo.puzzle.arcade_menu{ title, entries, unfinished, ... }.
local ARCADE_SCHEMA = {}
for _, o in ipairs(K.service_kinds.arcade.schema) do ARCADE_SCHEMA[#ARCADE_SCHEMA + 1] = o end
K.preset("arcade_menu", {
    about = "A menu that lists the game's finished repeatable puzzles, each with its best score, to play again.",
    player = "Picks a puzzle to replay.",
    examples = { "an arcade cabinet of the games played so far", "a scoreboard of minigames" },
    start = { title = "Arcade", unfinished = "show" },
    schema = ARCADE_SCHEMA,
    expand = function(o)
        local spec = {}
        for _, opt in ipairs(ARCADE_SCHEMA) do spec[opt.id] = o[opt.id] end
        return { services = { arcade = spec } }
    end,
})

-- ── the base hook: the services a puzzle names, entered as it opens ─────────
-- The services of a puzzle: the preset's, then the maker's (`services`, and `repeatable`, `second_chance` (also in
-- `lose`) and `reward` at the top), each with its schema's defaults.
local function services_of(p, m)
    local out = {}
    local function add(name, spec)
        if spec == nil or spec == false then return end
        if spec == true then spec = {} end
        if type(spec) ~= "table" then
            R.log("kit: puzzle " .. tostring(puzzle_id(p)) .. ": the service " .. tostring(name) .. " is not a table")
            return
        end
        local was = out[name] or {}
        for k, v in pairs(spec) do was[k] = v end
        out[name] = was
    end
    for _, list in ipairs({ m.services, p.def.services ~= m.services and p.def.services or nil }) do
        if type(list) == "table" then
            for name, spec in pairs(list) do add(name, spec) end
        end
    end
    add("replay", p.def.repeatable)
    add("second_chance", p.def.second_chance)
    if type(m.lose) == "table" then add("second_chance", m.lose.second_chance) end
    add("reward", p.def.reward)
    return out
end

-- ── what the solver asks of kit puzzles ─────────────────────────────────────
-- R.kit.solve_pairs(targets, spec): the moves a solver searches with on a puzzle whose pieces are picked and then
-- put somewhere: each target whose key (less "puzzle:") begins with one of `spec.from` clicked, then each one of
-- `spec.to` (`drag = true`: dragged from one onto the other instead); each other target clicked alone (unless
-- `spec.singles` is false, or it begins with one of `spec.skip`); and a wait. Leave, Hint and Skip are never moved.
local NEVER = { leave = true, hint = true, skip = true }
local function begins(key, list)
    for _, s in ipairs(type(list) == "table" and list or { list }) do
        if type(s) == "string" and key:sub(1, #s) == s then return true end
    end
    return false
end

function K.solve_pairs(targets, spec)
    spec = spec or {}
    local from, to, alone = {}, {}, {}
    for _, t in ipairs(targets or {}) do
        local key = tostring(t.key or "")
        local own = key:match("^puzzle:(.+)$")
        if own and not NEVER[own] then
            local is_from, is_to = begins(own, spec.from), begins(own, spec.to)
            if is_from then from[#from + 1] = key end
            if is_to then to[#to + 1] = key end
            if not is_from and not is_to and spec.singles ~= false and not begins(own, spec.skip) then alone[#alone + 1] = key end
        end
    end
    local out = {}
    for _, a in ipairs(from) do
        for _, b in ipairs(to) do
            if a ~= b then
                out[#out + 1] = spec.drag and { "drag " .. a .. " " .. b } or { "click " .. a, "click " .. b }
            end
        end
    end
    for _, k in ipairs(alone) do out[#out + 1] = { "click " .. k } end
    out[#out + 1] = { "wait " .. tostring(spec.wait_ms or 500) }
    return out
end

-- R.kit.solve_target(key): whether the target "puzzle:KEY" can be clicked now (the solver's answers end with Try
-- only where there is one).
function K.solve_target(key)
    for _, t in ipairs(R.targets or {}) do
        if t.key == "puzzle:" .. tostring(key) then return true end
    end
    return false
end

-- R.kit.solve_try(out): `out` with a click on Try added where the puzzle has one, and a short wait.
function K.solve_try(out)
    if K.solve_target("try") then out[#out + 1] = "click puzzle:try" end
    out[#out + 1] = "wait 200"
    return out
end

-- R.kit.solve_box(key): the box (x, y, w, h, on the screen) of the target "puzzle:KEY" now (a polygon's bounds), or
-- nil.
function K.solve_box(key)
    for _, t in ipairs(R.targets or {}) do
        if t.key == "puzzle:" .. tostring(key) then
            if t.poly then
                local x1, y1, x2, y2 = 1e9, 1e9, -1e9, -1e9
                for i = 1, #t.poly - 1, 2 do
                    x1, x2 = math.min(x1, t.poly[i]), math.max(x2, t.poly[i])
                    y1, y2 = math.min(y1, t.poly[i + 1]), math.max(y2, t.poly[i + 1])
                end
                return x1, y1, x2 - x1, y2 - y1
            end
            return t.x, t.y, t.w, t.h
        end
    end
    return nil
end

-- R.kit.solve_turn(key, from, by, reach): drags round the middle of the target "puzzle:KEY" that turn what it holds
-- by `by` degrees (clockwise; less than 0 the other way), starting at the angle `from` (degrees clockwise from up),
-- at `reach` (0 to 1, default 0.8) of its half width out, in drags of at most 60 degrees each.
function K.solve_turn(key, from, by, reach)
    local x, y, w, h = K.solve_box(key)
    if not x then return nil end
    local cx, cy = x + w / 2, y + h / 2
    local r = math.min(w, h) / 2 * (reach or 0.8)
    local function at(deg)
        local rad = math.rad(deg)
        return math.floor(cx + r * math.sin(rad) + 0.5), math.floor(cy - r * math.cos(rad) + 0.5)
    end
    local out = {}
    local a, left = from or 0, by or 0
    while math.abs(left) > 0.01 do
        local d = math.max(-60, math.min(60, left))
        local x1, y1 = at(a)
        local x2, y2 = at(a + d)
        out[#out + 1] = string.format("drag %d %d %d %d", x1, y1, x2, y2)
        a, left = a + d, left - d
    end
    return out
end

-- R.kit.solve_timed_state(p, step_ms): what tells apart the states of a puzzle that plays on by itself, for the
-- solver: every part's values and the puzzle's time to `step_ms` (default 100), so that waiting is a move of its own.
function K.solve_timed_state(p, step_ms)
    local values = {}
    for id, ps in pairs(p.state and p.state.parts or {}) do
        if type(ps) == "table" and type(ps.values) == "table" then values[id] = ps.values end
    end
    return { values = values, t = math.floor((p.clock or 0) / (step_ms or 100)) }
end

-- R.kit.solve_live(p, targets, spec): the moves a solver searches with on a puzzle of things that come and go: each
-- live part of `spec.group` (a selector, as "group:target") that can be clicked, clicked (or held `spec.hold_ms`
-- where it is caught by holding); each text of `spec.typed` typed; and a wait of `spec.wait_ms` (default 100).
function K.solve_live(p, targets, spec)
    spec = spec or {}
    local live = {}
    for _, t in ipairs(targets or {}) do live[tostring(t.key or "")] = true end
    local out = {}
    for _, id in ipairs(spec.group and K.select(p, spec.group) or {}) do
        local key = "puzzle:" .. id
        if live[key] then
            if (spec.hold_ms or 0) > 0 then out[#out + 1] = { "hold " .. key .. " " .. math.floor(spec.hold_ms) }
            else out[#out + 1] = { "click " .. key } end
        end
    end
    for _, s in ipairs(spec.typed or {}) do out[#out + 1] = { "type " .. tostring(s) } end
    out[#out + 1] = { "wait " .. tostring(spec.wait_ms or 100) }
    return out
end

-- R.kit.solve_placing(p, targets, opts): the moves a solver searches with on a puzzle of pieces put in places, read
-- from the takes live now: each piece that takes `pick` (or a source's pick) clicked and then each place clicked,
-- each piece that only takes `drag` dragged onto each place (the places: every structure's places and the parts
-- that take `drop`, less the one the piece is in; a place that takes no click, at its middle); every other target
-- clicked alone (and the places, where no piece
-- can be picked or where they take a press of their own); and a wait. `opts.places`
-- (a list of target keys less "puzzle:", or prefixes) narrows the places, `opts.not_places` leaves some out;
-- `opts.drags` names the takes that drag (default { "drag" }); `opts.click_pieces` and `opts.click_places` click
-- the pieces and the places alone too; `opts.more_places` (prefixes) counts targets of those names as places;
-- `opts.singles = false` leaves the rest out; `opts.wait_ms` is the wait's length (500).
function K.solve_placing(p, targets, opts)
    opts = opts or {}
    local picks, drags, places = {}, {}, {}
    for _, l in ipairs(K.take_parts(p, "pick")) do picks[l.id] = true end
    for _, name in ipairs(opts.drags or { "drag" }) do
        for _, l in ipairs(K.take_parts(p, name)) do drags[l.id] = true end
    end
    for _, id in ipairs(K.places and K.places(p) or {}) do places[id] = true end
    for _, l in ipairs(K.take_parts(p, "drop")) do places[l.id] = true end
    local from, to, alone = {}, {}, {}
    for _, t in ipairs(targets or {}) do
        local key = tostring(t.key or "")
        local own = key:match("^puzzle:(.+)$")
        if own and not NEVER[own] then
            local is_to = (places[own] or (opts.more_places and begins(own, opts.more_places))) and (opts.places == nil or begins(own, opts.places)) and not begins(own, opts.not_places)
            if picks[own] or drags[own] then from[#from + 1] = own end
            if is_to then to[#to + 1] = own end
            if ((not (picks[own] or drags[own])) or opts.click_pieces) and not is_to and opts.singles ~= false then alone[#alone + 1] = key end
        end
    end
    -- (Places that take no click of their own are reached at their middles.)
    local listed, bare = {}, {}
    for _, b in ipairs(to) do listed[b] = true end
    if #from > 0 and K.solve_place_middle then
        for _, id in ipairs(K.places and K.places(p) or {}) do
            if not listed[id] and (opts.places == nil or begins(id, opts.places)) and not begins(id, opts.not_places) then
                local x, y = K.solve_place_middle(p, id)
                if x then bare[#bare + 1] = { id = id, x = x, y = y } end
            end
        end
    end
    local out = {}
    for _, a in ipairs(from) do
        local at = K.where and K.where(p, a)
        for _, b in ipairs(to) do
            if a ~= b and at ~= b then
                if picks[a] then out[#out + 1] = { "click puzzle:" .. a, "click puzzle:" .. b }
                else out[#out + 1] = { "drag puzzle:" .. a .. " puzzle:" .. b } end
            end
        end
        for _, b in ipairs(bare) do
            if at ~= b.id then
                if picks[a] then out[#out + 1] = { "click puzzle:" .. a, string.format("click %d %d", b.x, b.y) }
                else out[#out + 1] = { string.format("drag puzzle:%s %d %d", a, b.x, b.y) } end
            end
        end
    end
    -- (Places with nothing to be put in them, or that take a press of their own, are clicked alone too.)
    local pressed = {}
    for _, name in ipairs({ "press", "toggle", "cycle" }) do
        for _, l in ipairs(K.take_parts(p, name)) do pressed[l.id] = true end
    end
    for _, b in ipairs(to) do
        if #from == 0 or pressed[b] or opts.click_places then alone[#alone + 1] = "puzzle:" .. b end
    end
    for _, k in ipairs(alone) do out[#out + 1] = { "click " .. k } end
    out[#out + 1] = { "wait " .. tostring(opts.wait_ms or 500) }
    return out
end

-- (The kit's kinds that know their own answer, for the solver: an effect kind's `solve(p, spec)` serves as
-- R.solver.effect_solvers[kind] while a kit puzzle is open, and a structure kind's as below.)
local function lend_effect_solvers()
    if not (R.solver and type(R.solver.effect_solvers) == "table") then return end
    for name, kind in pairs(K.effect_kinds) do
        if type(kind.solve) == "function" then R.solver.effect_solvers[name] = kind.solve end
    end
    -- (A structure kind's `solve`, `solve_moves`, `solve_state` and `solve_near` serve as
    -- R.solver.structure_solvers[kind], unless the solver has its own.)
    if type(R.solver.structure_solvers) == "table" then
        for name, kind in pairs(K.structure_kinds) do
            if not R.solver.structure_solvers[name] and (kind.solve or kind.solve_moves or kind.solve_state or kind.solve_near) then
                R.solver.structure_solvers[name] = { solve = kind.solve, moves = kind.solve_moves, state = kind.solve_state,
                    near = kind.solve_near }
            end
        end
    end
end

K.base_hook("services", {
    enter = function(p, m)
        lend_effect_solvers()
        if replaying then
            p.kit.replay_run = replaying
            replaying = nil
        end
        if p.lose == nil then p.lose = function(run) K.lose(p, run) end end
        local list = services_of(p, m)
        local names = {}
        for name in pairs(list) do names[#names + 1] = name end
        table.sort(names)
        p.kit.services, p.kit.service_names = {}, {}
        for _, name in ipairs(names) do
            local kind = K.service_kinds[name]
            if not kind then
                R.log("kit: puzzle " .. tostring(puzzle_id(p)) .. ": no service " .. name)
            else
                local spec = K.with_defaults(kind.schema, list[name])
                for _, line in ipairs(K.check_options(kind.schema, spec)) do
                    R.log("kit: puzzle " .. tostring(puzzle_id(p)) .. ": " .. name .. ": " .. line)
                end
                p.kit.services[name] = spec
                p.kit.service_names[#p.kit.service_names + 1] = name
                if kind.enter then kind.enter(p, spec) end
            end
        end
    end,
    parts = function(p, m, out)
        for _, name in ipairs(p.kit.service_names or {}) do
            local kind = K.service_kinds[name]
            if kind.parts then kind.parts(p, p.kit.services[name], out) end
        end
    end,
})

-- ── answers by take and by structure kind, for the solver (k2/B) ─────────────
-- R.kit.solve_by_take[take kind](p) and R.kit.solve_by_structure[structure kind](p, spec): the commands that solve
-- an open puzzle made of that take or structure, worked out from its own tables, where its preset gives none (a
-- base puzzle's, or a preset's that is built on it). The solver asks them after the preset's own answer.
K.solve_by_take = K.solve_by_take or {}
K.solve_by_structure = K.solve_by_structure or {}

-- R.kit.solve_stroke(points, ox, oy, out): a stroke drawn through the points (each { x, y }, offset by ox, oy, in
-- the screen's points), pressed at the first, moved through the rest in steps of at most 20 points, and let go;
-- added to `out`, which is given back.
function K.solve_stroke(points, ox, oy, out)
    out = out or {}
    if #points == 0 then return out end
    local function at(x, y) return string.format("%d %d", math.floor(ox + x + 0.5), math.floor(oy + y + 0.5)) end
    out[#out + 1] = "down " .. at(points[1][1], points[1][2])
    for i = 2, #points do
        local a, b = points[i - 1], points[i]
        local n = math.max(1, math.ceil(math.sqrt((b[1] - a[1]) ^ 2 + (b[2] - a[2]) ^ 2) / 20))
        for k = 1, n do out[#out + 1] = "move " .. at(a[1] + (b[1] - a[1]) * k / n, a[2] + (b[2] - a[2]) * k / n) end
    end
    out[#out + 1] = "up"
    out[#out + 1] = "wait 100"
    return out
end

-- ── the solver's answers for drawn routes (k2/A) ────────────────────────────
-- R.kit.solve_path(p): for a puzzle judged by a `path` goal on the route a draw_path take draws: routes over that
-- take's nodes (from the goal's `from`, else from each node), each tried against the goal itself (its route held by a
-- stand-in part for the moment), a node not passed twice unless every link is to be used once; the first route that
-- holds is clicked node by node, then Try where there is one. Nil when there is no such goal or no route holds
-- within so many tries.
local PATH_TRIES = 60000
function K.solve_path(p)
    local goals = p.make and p.make.goals
    if type(goals) ~= "table" then return nil end
    if goals.kind then goals = { goals } end
    local goal
    for _, g in ipairs(goals) do
        if type(g) == "table" and g.kind == "path" and not g.part and not g.event then goal = g end
    end
    local kind = goal and K.goal_kinds.path
    if not kind then return nil end
    local nodes = {}
    for _, l in ipairs(K.take_parts(p, "draw_path")) do nodes[#nodes + 1] = l.id end
    table.sort(nodes)
    if #nodes == 0 then return nil end
    local probe = {}
    for k, v in pairs(goal) do probe[k] = v end
    probe.part = "solver:route"
    local holder = R.part_state(p, "solver:route")
    holder.values = { route = {} }
    local most = goal.every_link_once and math.min(#nodes * 3, 16) or #nodes
    local route, found, tries = {}, nil, 0
    local function walk()
        if found or tries > PATH_TRIES then return end
        if #route >= 2 then
            tries = tries + 1
            local copy = {}
            for i, id in ipairs(route) do copy[i] = id end
            holder.values.route = copy
            local ok, held = pcall(kind.check, p, probe)
            if ok and held then
                found = copy
                return
            end
        end
        if #route >= most then return end
        for _, id in ipairs(nodes) do
            local twice = false
            if not goal.every_link_once then
                for _, x in ipairs(route) do if x == id then twice = true end end
            end
            if id ~= route[#route] and not twice then
                route[#route + 1] = id
                walk()
                route[#route] = nil
                if found then return end
            end
        end
    end
    for _, first in ipairs(goal.from and { goal.from } or nodes) do
        route = { first }
        walk()
        if found then break end
    end
    p.state.parts["solver:route"] = nil
    if not found then return nil end
    local out = {}
    for _, id in ipairs(found) do out[#out + 1] = "click puzzle:" .. id end
    return K.solve_try(out)
end
-- R.kit.solve_homes(p): for a puzzle judged by a `placed` goal: each piece not home (its `homes` entry, else its
-- value `home`) moved there as its live takes let it (picked and put, dragged to the place's middle, or swapped with
-- what lies there; the page it lies on shown first, by its tab or by the buttons that turn the pages), and turned to
-- its home angle where the goal asks for turning: by right clicks (a turn of 360 / steps each, clockwise), or, where
-- it turns only on a turntable, moved onto the turntable, its knob clicked round, and then moved home; then Try
-- where there is one. Nil where a piece cannot be moved or turned so.
local function place_middle(p, id)
    local info = K.place and K.place(p, id)
    if not info then return nil end
    local x, y = info.x, info.y
    local lay = K.layout(p)[id]
    if type(lay) == "table" then x, y = lay.x or x, lay.y or y end
    return math.floor(R.area.x + x + info.w / 2), math.floor(R.area.y + y + info.h / 2)
end
K.solve_place_middle = place_middle

-- (The pages' own order, as their tabs list them: the page structures' tab ids.)
local function page_order(p)
    for _, st in ipairs(p.make and type(p.make.structures) == "table" and p.make.structures or {}) do
        if type(st) == "table" and st.kind == "pages" then
            local list = {}
            for _, t in ipairs(type(st.tabs) == "table" and st.tabs or {}) do list[#list + 1] = tostring(type(t) == "table" and t.id or t) end
            return list, st.id or "pages", st.show
        end
    end
    return nil
end

function K.solve_homes(p)
    local goals = p.make and p.make.goals
    if type(goals) ~= "table" then return nil end
    if goals.kind then goals = { goals } end
    local goal
    for _, g in ipairs(goals) do
        if type(g) == "table" and g.kind == "placed" and type(g.zones) ~= "table" then goal = g end
    end
    if not goal then return nil end
    local picks, drags, swaps, turns, knobs = {}, {}, {}, {}, {}
    for _, l in ipairs(K.take_parts(p, "pick")) do picks[l.id] = true end
    for _, l in ipairs(K.take_parts(p, "drag")) do drags[l.id] = true end
    for _, l in ipairs(K.take_parts(p, "piece_swap")) do swaps[l.id] = true end
    -- (Turns: right clicks where the piece lies; a knob where it turns only on one place, the place its `when` names.)
    local function rotations(list)
        for _, l in ipairs(list) do
            local by = l.o.by or "right_click"
            if by == "right_click" and not l.o.when then turns[l.id] = l.o.steps or 4
            elseif by == "knob" and l.o.knob and type(l.o.when) == "table" and l.o.when.name == "pos" then
                knobs[l.id] = { knob = l.o.knob, on = l.o.when.value, steps = l.o.steps or 4 }
            end
        end
    end
    rotations(K.take_parts(p, "rotate"))
    -- (A knob's take applies only while its piece lies there, so it is read from the puzzle's takes as made.)
    for _, t in ipairs(p.make and type(p.make.takes) == "table" and p.make.takes or {}) do
        if type(t) == "table" and t.take == "rotate" and t.by == "knob" and type(t.parts) == "string" and not knobs[t.parts] then
            rotations({ { id = t.parts, o = t } })
        end
    end
    local ids = {}
    if type(goal.homes) == "table" then
        for id in pairs(goal.homes) do ids[#ids + 1] = id end
    else
        for _, id in ipairs(K.select(p, goal.select or "piece:*") or {}) do ids[#ids + 1] = id end
    end
    table.sort(ids)
    local at, holds = {}, {}
    for _, id in ipairs(ids) do
        local pos = K.get(p, id, "pos")
        if pos == nil and K.where then pos = K.where(p, id) end
        at[id] = pos
        if pos ~= nil then holds[tostring(pos)] = id end
    end
    local out = {}
    local order, pages_id, by = page_order(p)
    local shown = K.page and K.page(p, pages_id or "pages")
    if shown == nil and order then shown = order[1] end
    local function show(page)
        if page == nil or tostring(page) == tostring(shown) then return true end
        if not order or (by ~= "turn" and K.solve_target("tab:" .. tostring(page))) then
            out[#out + 1] = "click puzzle:tab:" .. tostring(page)
        else
            local from, to
            for i, id in ipairs(order) do
                if id == tostring(shown) then from = i end
                if id == tostring(page) then to = i end
            end
            if not (from and to) then return false end
            for _ = 1, math.abs(to - from) do out[#out + 1] = "click puzzle:tab:" .. (to > from and "on" or "back") end
        end
        shown = page
        return true
    end
    -- (One piece moved to a place: swapped with what lies there, picked and put, or dragged.)
    local function move(id, dest)
        if at[id] == dest then return true end
        local info = K.place and K.place(p, dest)
        if info and not show(info.page) then return false end
        if swaps[id] then
            local other = holds[tostring(dest)]
            out[#out + 1] = "click puzzle:" .. id
            out[#out + 1] = "click puzzle:" .. (other or dest)
            if other then at[other], holds[tostring(at[id])] = at[id], other else holds[tostring(at[id])] = nil end
        elseif picks[id] then
            out[#out + 1] = "click puzzle:" .. id
            if K.solve_target(dest) then out[#out + 1] = "click puzzle:" .. dest
            else
                local x, y = place_middle(p, dest)
                if not x then return false end
                out[#out + 1] = string.format("click %d %d", x, y)
            end
            holds[tostring(at[id])] = nil
        elseif drags[id] then
            local x, y = place_middle(p, dest)
            if not x then return false end
            out[#out + 1] = string.format("drag puzzle:%s %d %d", id, x, y)
            holds[tostring(at[id])] = nil
        else
            return false
        end
        at[id], holds[tostring(dest)] = dest, id
        return true
    end
    for _, id in ipairs(ids) do
        local home = type(goal.homes) == "table" and goal.homes[id] or K.get(p, id, "home")
        if home == nil then return nil end
        local d = 0
        if goal.turn then
            local want = type(goal.angles) == "table" and goal.angles[id] or K.get(p, id, "home_angle") or 0
            local have = tonumber(K.get(p, id, "angle")) or 0
            d = (tonumber(want) - have) % 360
        end
        if d ~= 0 and not turns[id] and knobs[id] then
            local k = knobs[id]
            if not move(id, k.on) then return nil end
            for _ = 1, math.floor(d / (360 / k.steps) + 0.5) do out[#out + 1] = "click puzzle:" .. k.knob end
            d = 0
        end
        if not move(id, home) then return nil end
        if d ~= 0 then
            local steps = turns[id]
            if not steps then return nil end
            local each = 360 / steps
            for _ = 1, math.floor(d / each + 0.5) do out[#out + 1] = "right puzzle:" .. id end
        end
    end
    return K.solve_try(out)
end

end
