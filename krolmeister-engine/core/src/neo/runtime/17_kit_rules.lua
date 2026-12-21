-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: goals, answers, losing and progress ─────────────────────────────
-- A `make` definition's rules:
--   goals      a list of predicates (all must hold; `join = "any"`: one is enough), the first answer, solving
--   answers    more answers: { id, goals, join, outcome }; an answer's outcome runs once as its goals hold
--   check      when goals are judged: "every_change" (also "auto"; the default), "try" (a Try part), "full" (once
--              every predicate has enough to be judged: a sequence's length reached, every part placed), "on:EVENT"
--              or "on:EVENT:PART" (as that event happens)
--   lose       { tries, moves, time_ms, errors, when = predicate, moves_on = events, outcome }
--   progress   { show = "count"|"lights"|"meter", of = "goals"|"placed"|"sequence", on = part or selector }
--   reset      what a reset clears: a list of "parts", "values", "hand", "counters"
--   wrong_on   events that count as a wrong try: "EVENT" or "EVENT:PART", or { event, part }
-- A predicate is { kind = NAME, ... } with NAME a goal kind (R.kit.goal_kinds); `all`, `any` and `not` join others.
-- A goal kind: { schema, check(p, spec) -> holds, share, and optionally bind(p, spec, st) (subscribes to events),
-- reset(p, spec, st), ready(p, spec, st) (enough is in place to be judged) }; st is the predicate's own state
-- (R.kit.goal_state(p, spec)).
do
local K = R.kit

-- ── parts named by data ─────────────────────────────────────────────────────
-- Every part id the puzzle knows: drawn this frame, or with a state of its own.
local function all_ids(p)
    local seen, out = {}, {}
    for id in pairs(p.by_id or {}) do
        if not seen[id] then seen[id] = true out[#out + 1] = id end
    end
    for id in pairs(p.state.parts) do
        if not seen[id] then seen[id] = true out[#out + 1] = id end
    end
    table.sort(out)
    return out
end

-- The ids a selector names: the part values' selectors when they are there, else an id, "FAMILY:*", "group:G" or
-- "all". A list is taken as ids (each a selector in turn).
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
    if K.select then return K.select(p, sel) end
    local out = {}
    if sel == "all" then return all_ids(p) end
    local family = sel:match("^(.-):%*$")
    local group = sel:match("^group:(.+)$")
    if family or group then
        for _, id in ipairs(all_ids(p)) do
            local part = p.by_id and p.by_id[id]
            if family and id:sub(1, #family + 1) == family .. ":" then
                out[#out + 1] = id
            elseif group and part and type(part.groups) == "table" then
                for _, g in ipairs(part.groups) do if g == group then out[#out + 1] = id break end end
            end
        end
        return out
    end
    return { sel }
end
K.rules_select = select

local value_of

-- A cell's value for a rule: the part's own, or with `read = "contents"` that of the piece on top of it.
local function cell_value(p, spec, id, name)
    if spec.read == "contents" then
        local piece = K.top and K.top(p, id)
        if piece == nil then return nil end
        return value_of(p, piece, name)
    end
    return value_of(p, id, name)
end

function value_of(p, id, name)
    local v = K.get(p, id, name)
    if v == nil and (name == nil or name == "value" or name == "label" or name == "kind") then
        local part = p.by_id and p.by_id[id]
        if part then
            if name == "label" then v = part.label elseif name == "kind" then v = part.kind else v = part.value end
        end
    end
    return v
end

-- The states that hold for a part now ("normal" when none does).
local function states_of(p, id)
    local part = p.by_id and p.by_id[id]
    local on
    if part then
        local _
        _, on = R.part_look(p, part)
    else
        local ps = p.state.parts[id] or {}
        on = { disabled = ps.disabled, solved = p.solving, pressed = ps.down, lit = ps.lit or (ps.lit_until or -1) > p.clock,
            wrong = (ps.wrong_until or -1) > p.clock }
    end
    return on
end

-- Whether a part is in the state wanted: a state's name, "normal" (none holds), "not:NAME", or a list (any of them).
local function in_state(p, id, want)
    if type(want) == "table" then
        for _, w in ipairs(want) do if in_state(p, id, w) then return true end end
        return false
    end
    local on = states_of(p, id)
    want = tostring(want)
    local negate = want:match("^not:(.+)$")
    if negate then return not in_state(p, id, negate) end
    if want == "normal" then
        for _, name in ipairs(R.part_states) do if on[name] then return false end end
        return true
    end
    if want == "down" then want = "pressed" end
    return on[want] and true or false
end

-- Whether two values are the same: numbers within `tolerance`, and with `wrap` (a period: 360, or a dial's faces)
-- the short way round.
local function same(a, b, tolerance, wrap)
    if type(a) == "number" and type(b) == "number" then
        local d = math.abs(a - b)
        if wrap and wrap > 0 then
            d = d % wrap
            d = math.min(d, wrap - d)
        end
        return d <= (tolerance or 0) + 1e-9
    end
    if a == nil or b == nil then return a == b end
    return tostring(a) == tostring(b)
end

-- A test of one part, as counts and patterns give them: { state = S } or { value = V, name = N } or { kind = K };
-- a bare value is { value = V }.
local function part_is(p, id, of, spec)
    if spec and spec.read == "contents" then
        id = K.top and K.top(p, id)
        if id == nil then return type(of) == "table" and of.filled == false end
    end
    if type(of) ~= "table" then return same(value_of(p, id), of) end
    if of.state ~= nil and not in_state(p, id, of.state) then return false end
    if of.kind ~= nil and not same(value_of(p, id, "kind"), of.kind) then return false end
    if of.value ~= nil and not same(value_of(p, id, of.name), of.value, of.tolerance, of.wrap) then return false end
    if of.filled ~= nil and ((value_of(p, id, of.name) ~= nil) ~= of.filled) then return false end
    return true
end

-- The grid's cells (ids "PREFIX:R:C"), as rows of ids, with its size.
local function grid_of(p, prefix)
    prefix = prefix or "cell"
    local cells, rows, cols = {}, 0, 0
    for _, id in ipairs(all_ids(p)) do
        local r, c = id:match("^" .. prefix:gsub("%p", "%%%0") .. ":(%d+):(%d+)$")
        if r then
            r, c = tonumber(r), tonumber(c)
            cells[r] = cells[r] or {}
            cells[r][c] = id
            if r > rows then rows = r end
            if c > cols then cols = c end
        end
    end
    return cells, rows, cols
end

local function cell_id(prefix, r, c) return (prefix or "cell") .. ":" .. r .. ":" .. c end

-- Groups of ids from a spec: `groups` (each a selector or list), and over the grid `rows`, `cols`, `boxes`
-- ({ height, width }) and `diagonals`. Each group is { ids, want } (`want`: the count or total given beside it).
local function groups_of(p, spec)
    local out = {}
    for _, g in ipairs(type(spec.groups) == "table" and spec.groups or {}) do
        if type(g) == "table" and (g.select or g.parts) then
            out[#out + 1] = { ids = select(p, g.select or g.parts), want = g.count or g.total }
        else
            out[#out + 1] = { ids = select(p, g) }
        end
    end
    local _, rows, cols = grid_of(p, spec.prefix)
    rows, cols = spec.grid_rows or rows, spec.grid_cols or cols
    local function line(list, want, ids)
        if want == false then return end
        out[#out + 1] = { ids = ids, want = type(want) ~= "boolean" and want or nil }
    end
    if spec.rows then
        for r = 1, rows do
            local ids = {}
            for c = 1, cols do ids[#ids + 1] = cell_id(spec.prefix, r, c) end
            line(spec.rows, type(spec.rows) == "table" and spec.rows[r] or true, ids)
        end
    end
    if spec.cols then
        for c = 1, cols do
            local ids = {}
            for r = 1, rows do ids[#ids + 1] = cell_id(spec.prefix, r, c) end
            line(spec.cols, type(spec.cols) == "table" and spec.cols[c] or true, ids)
        end
    end
    if type(spec.boxes) == "table" then
        local bh, bw = spec.boxes[1] or spec.boxes.height, spec.boxes[2] or spec.boxes.width
        for r0 = 1, rows, bh do
            for c0 = 1, cols, bw do
                local ids = {}
                for r = r0, r0 + bh - 1 do
                    for c = c0, c0 + bw - 1 do ids[#ids + 1] = cell_id(spec.prefix, r, c) end
                end
                out[#out + 1] = { ids = ids }
            end
        end
    end
    if spec.diagonals then
        local n = math.min(rows, cols)
        local a, b = {}, {}
        for i = 1, n do
            a[#a + 1] = cell_id(spec.prefix, i, i)
            b[#b + 1] = cell_id(spec.prefix, i, cols - i + 1)
        end
        out[#out + 1] = { ids = a }
        out[#out + 1] = { ids = b }
    end
    return out
end
K.goal_groups = groups_of

-- The graph's links as pairs of ids, each with its length third: the spec's own `links` ({ a, b, length }), else those
-- of the puzzle's graph structure. A node given as a number is "node:N".
local function node_id(n) return type(n) == "number" and ("node:" .. n) or tostring(n) end
local function links_of(p, spec)
    local list = spec.links
    local out = {}
    if not list and K.links then
        for _, l in ipairs(K.links(p, spec.graph)) do out[#out + 1] = { l.a, l.b, tonumber(l.length) or 1 } end
        return out
    end
    for _, l in ipairs(type(list) == "table" and list or {}) do
        if type(l) == "table" then
            out[#out + 1] = { node_id(l[1] or l.from or l.a), node_id(l[2] or l.to or l.b), tonumber(l.length or l[3]) or 1 }
        end
    end
    return out
end

local function center(p, id)
    local part = p.by_id and p.by_id[id]
    if not part then return nil end
    local x, y = tonumber(K.get(p, id, "x")) or part.x, tonumber(K.get(p, id, "y")) or part.y
    return x + part.w / 2, y + part.h / 2
end

-- Whether segments a-b and c-d cross (sharing an end is not crossing).
local function crosses(ax, ay, bx, by, cx, cy, dx, dy)
    local function side(px, py, qx, qy, rx, ry) return (qx - px) * (ry - py) - (qy - py) * (rx - px) end
    local d1, d2 = side(cx, cy, dx, dy, ax, ay), side(cx, cy, dx, dy, bx, by)
    local d3, d4 = side(ax, ay, bx, by, cx, cy), side(ax, ay, bx, by, dx, dy)
    return ((d1 > 0 and d2 < 0) or (d1 < 0 and d2 > 0)) and ((d3 > 0 and d4 < 0) or (d3 < 0 and d4 > 0))
end

local function segments_cross(p, segs)
    for i = 1, #segs do
        for j = i + 1, #segs do
            local a, b = segs[i], segs[j]
            if a[1] ~= b[1] and a[1] ~= b[2] and a[2] ~= b[1] and a[2] ~= b[2] then
                local ax, ay = center(p, a[1])
                local bx, by = center(p, a[2])
                local cx, cy = center(p, b[1])
                local dx, dy = center(p, b[2])
                if not (ax and bx and cx and dx) or crosses(ax, ay, bx, by, cx, cy, dx, dy) then return true end
            end
        end
    end
    return false
end

local sequence_step

-- ── the puzzle's rule state ─────────────────────────────────────────────────
local function rules(p) return p.kit and p.kit.rules end

-- A predicate's own state (an event log, a route), kept for the puzzle open.
function K.goal_state(p, spec)
    local r = rules(p)
    if not r then return {} end
    local st = r.goal_state[spec]
    if not st then
        st = {}
        r.goal_state[spec] = st
    end
    return st
end

-- A goals value as a list of predicates and how they join: a predicate, a list, or a list with `join`.
local function as_list(goals)
    if type(goals) ~= "table" then return {}, "all" end
    if goals.kind then return { goals }, "all" end
    return goals, goals.join == "any" and "any" or "all"
end

-- Every predicate under a goals value, nested ones too, in order.
local function each_predicate(goals, fn)
    local list = as_list(goals)
    for _, g in ipairs(list) do
        if type(g) == "table" then
            fn(g)
            if g.kind == "all" or g.kind == "any" or g.kind == "not" then each_predicate(g.of, fn) end
        end
    end
end

-- Whether a goals value holds, and the share of it done (0 to 1).
local function holds(p, goals)
    local list, join = as_list(goals)
    if #list == 0 then return false, 0 end
    local n, done = 0, 0
    for _, g in ipairs(list) do
        local kind = type(g) == "table" and K.goal_kinds[g.kind]
        local ok, share = false, 0
        if kind then
            ok, share = kind.check(p, g)
            ok = ok and true or false
            share = share or (ok and 1 or 0)
        elseif type(g) == "table" then
            R.log("kit: no goal kind " .. tostring(g.kind))
        end
        if ok then n = n + 1 end
        done = done + share
        if join == "any" and ok then return true, 1 end
    end
    if join == "any" then return false, done / #list end
    return n == #list, done / #list
end
K.goal_holds = holds

-- Whether a goals value has enough in place to be judged (every predicate's `ready`, where it has one).
local function ready(p, goals)
    local list = as_list(goals)
    for _, g in ipairs(list) do
        local kind = type(g) == "table" and K.goal_kinds[g.kind]
        if kind and kind.ready and not kind.ready(p, g, K.goal_state(p, g)) then return false end
    end
    return true
end

-- ── outcomes ────────────────────────────────────────────────────────────────
-- An outcome as data: "solve", "none", "wrong", "leave", "reset", "lose" (the puzzle lost), "game_over" (the game
-- lost), "flag:NAME"; or { solve, leave, reset, flag, flags = { NAME = value }, var = { NAME = value },
-- add = { NAME = n }, say (a line, or { who, text }), sound, parts ("keep", "release", "lock", "light", "flash"),
-- run (a handler's name) }.
local function run_outcome(p, o)
    if o == nil or o == "none" then return end
    if type(o) == "function" then return R.run(o, p) end
    if type(o) == "string" then
        local flag = o:match("^flag:(.+)$")
        if flag then S.flags[flag] = true
        elseif o == "solve" then K.solve(p)
        elseif o == "wrong" then K.wrong(p)
        elseif o == "leave" then p.leave()
        elseif o == "reset" then p.reset()
        elseif o == "lose" then K.lose(p)
        elseif o == "game_over" then p.leave() neo.lose()
        else R.handle(o, p) end
        return
    end
    if type(o) ~= "table" then return end
    if type(o.flag) == "string" then S.flags[o.flag] = true end
    if type(o.flags) == "table" then R.set_flags(o.flags) end
    if type(o.var) == "table" then for k, v in pairs(o.var) do S.vars[k] = v end end
    if type(o.add) == "table" then for k, v in pairs(o.add) do S.vars[k] = (tonumber(S.vars[k]) or 0) + v end end
    if o.sound then neo.sound(o.sound) end
    if o.say then
        if type(o.say) == "table" then neo.say(o.say.who or o.say[1] or "player", o.say.text or o.say[2])
        else neo.say("player", o.say) end
    end
    if o.parts then R.parts_outcome(p, o.parts) end
    if type(o.run) == "string" then R.handle(o.run, p) elseif type(o.run) == "function" then R.run(o.run, p) end
    if o.solve then K.solve(p)
    elseif o.leave then p.leave()
    elseif o.reset then p.reset()
    elseif o.lose then K.lose(p)
    end
end
K.run_outcome = run_outcome

-- ── judging ─────────────────────────────────────────────────────────────────
-- The answers in order: the definition's `goals` first (solving), then `answers` (the first of those solving too
-- when there are no goals).
local function answers_of(m)
    local out = {}
    if m.goals ~= nil then out[#out + 1] = { id = "goals", goals = m.goals, outcome = "solve" } end
    for i, a in ipairs(type(m.answers) == "table" and m.answers or {}) do
        if type(a) == "table" then
            local o = a.outcome
            if o == nil then o = (#out == 0) and "solve" or "none" end
            out[#out + 1] = { id = a.id or tostring(i), goals = a.goals, join = a.join, outcome = o, again = a.again }
        end
    end
    return out
end

-- The answers judged now: the first that holds (and was not found before, for an answer that does not solve) has
-- its outcome run. Returns the answer, or nil; with `judge`, none holding is a wrong try.
local function judge(p, judge_wrong)
    local r = rules(p)
    if not r or R.puzzle ~= p or p.solving then return nil end
    for _, a in ipairs(r.answers) do
        local goals = a.goals
        if a.join and type(goals) == "table" and not goals.kind then
            goals = { join = a.join }
            for i, g in ipairs(a.goals) do goals[i] = g end
        end
        if (a.again or not r.found[a.id]) and holds(p, goals) then
            r.found[a.id] = true
            local pid = p.def.id or p.kind
            if a.id ~= "goals" then S.flags["answer." .. pid .. "." .. a.id] = true end
            run_outcome(p, a.outcome)
            if R.puzzle == p and not p.solving and r.answer_clears then
                for _, g in ipairs(r.sequences) do
                    local st = K.goal_state(p, g)
                    st.log, st.at, st.forgiven = {}, 0, 0
                end
            end
            return a
        end
    end
    if judge_wrong then K.wrong(p) end
    return nil
end

-- The puzzle's goals judged now, as a Try does: an answer's outcome, else a wrong try.
function K.check(p) return judge(p, true) end

local function check_now(p, why)
    local r = rules(p)
    if not r or R.puzzle ~= p or p.solving then return end
    local mode = r.check
    if mode == "every_change" then
        judge(p, false)
    elseif mode == "full" then
        local first = r.answers[1]
        if first and ready(p, first.goals) then judge(p, true) end
    elseif why == "try" and mode == "try" then
        judge(p, true)
    elseif why == "on" then
        judge(p, true)
    end
end

-- ── losing ──────────────────────────────────────────────────────────────────
local MOVES_ON = { "press", "toggle", "step", "drop", "pick", "move", "rotate", "connect", "type" }

local function lose_now(p)
    local r = rules(p)
    local lose = r.lose
    r.tries, r.moves, r.errors, r.time = 0, 0, 0, 0
    local o = lose.outcome
    local run
    if o ~= nil and o ~= "reset" then run = function(pp) run_outcome(pp, o) end end
    K.lose(p, run)
end

local function lost_yet(p)
    local r = rules(p)
    local lose = r and r.lose
    if not lose or R.puzzle ~= p or p.solving then return false end
    if lose.tries and r.tries >= lose.tries then return true end
    if lose.moves and r.moves >= lose.moves then return true end
    if lose.errors and r.errors >= lose.errors then return true end
    if lose.time_ms and not neo.relaxed() and r.time >= lose.time_ms then return true end
    if lose.when and holds(p, lose.when) then return true end
    return false
end

-- How the puzzle stands: { tries, moves, errors, time_ms } since it opened or was last lost.
function K.rule_counts(p)
    local r = rules(p)
    if not r then return { tries = 0, moves = 0, errors = 0, time_ms = 0 } end
    return { tries = r.tries, moves = r.moves, errors = r.errors, time_ms = r.time }
end

-- An error more (a step out of order, a wrong_on event): counted toward `lose.errors`.
function K.error(p)
    local r = rules(p)
    if r then r.errors = r.errors + 1 r.lose_due = true end
end

-- Whether the puzzle's reset clears `what` ("parts", "values", "hand", "counters"; all four unless `reset` says).
function K.resets(p, what)
    local list = p.make and p.make.reset
    if list == nil then return true end
    if type(list) == "string" then list = { list } end
    for _, w in ipairs(type(list) == "table" and list or {}) do if w == what then return true end end
    return false
end

-- ── progress ────────────────────────────────────────────────────────────────
-- How far along the puzzle is: the count of predicates holding and their number, and the share done (0 to 1).
local function progress_of(p)
    local r = rules(p)
    local pr = r.progress
    local of = pr.of or "goals"
    local first = r.answers[1]
    if of == "goals" then
        local list = first and as_list(first.goals) or {}
        local n, share = 0, 0
        for _, g in ipairs(list) do
            local ok, s = holds(p, g)
            if ok then n = n + 1 end
            share = share + (s or 0)
        end
        return n, #list, #list > 0 and share / #list or 0
    end
    local found
    if first then each_predicate(first.goals, function(g) if not found and g.kind == of then found = g end end) end
    if not found then return 0, 0, 0 end
    local kind = K.goal_kinds[found.kind]
    local _, share = kind.check(p, found)
    share = share or 0
    if kind.count then
        local n, total = kind.count(p, found)
        return n, total, share
    end
    return math.floor(share * 100 + 0.5), 100, share
end

-- The progress shown: a value on a part (count, total, share), or the first `count` lights lit.
local function show_progress(p)
    local r = rules(p)
    local pr = r.progress
    if not pr then return end
    local n, total, share = progress_of(p)
    r.shown = { count = n, total = total, share = share }
    if pr.show == "lights" then
        local ids = select(p, pr.on or "light:*")
        if #ids == 0 then
            for i = 1, total do ids[i] = "light:" .. i end
        end
        for i, id in ipairs(ids) do
            local ps = R.part_state(p, id)
            ps.lit = i <= n or nil
        end
    else
        local id = pr.on or "progress"
        K.set(p, id, "count", n)
        K.set(p, id, "total", total)
        K.set(p, id, "share", math.floor(share * 1000 + 0.5) / 1000)
    end
end

-- The parts the rules add when the definition names none: a Try part (check = "try"), a progress readout, lights.
local function rule_parts(p, m, out)
    local r = rules(p)
    if not r then return end
    local a = R.area
    if r.check == "try" and m.try ~= false then
        out[#out + 1] = { id = "try", x = math.floor(a.w / 2) - 60, y = a.h - 96, w = 120, h = 34,
            label = p.def.try_label or R.say_text("try"), draw = R.button_part_face,
            act = function(pp) check_now(pp, "try") end }
    end
    local pr = r.progress
    if pr and not pr.on then
        if pr.show == "lights" then
            local shown = r.shown or { total = 0 }
            local total = shown.total or 0
            for i = 1, total do
                out[#out + 1] = { id = "light:" .. i, x = 20 + (i - 1) * 28, y = 56, w = 20, h = 20, color = R.theme.control,
                    looks = { lit = { color = R.theme.mark } } }
            end
        else
            local show = pr.show or "count"
            out[#out + 1] = { id = "progress", x = 20, y = 56, w = 160, h = 22,
                draw = function(look, on, x, y, w, h)
                    local s = r.shown or { count = 0, total = 0, share = 0 }
                    if show == "meter" then
                        neo.draw.fill(x, y, w, h, R.theme.veil)
                        neo.draw.fill(x, y, math.floor(w * (s.share or 0)), h, look.color or R.theme.success)
                    else
                        neo.draw.text(tostring(s.count) .. " / " .. tostring(s.total), x, y, w, h, look.size or R.theme.text_body,
                            look.text_color or R.theme.scene_text, -1, true)
                    end
                end }
        end
    end
end

-- ── the rules hook ──────────────────────────────────────────────────────────
-- Whether an event on a part matches "EVENT", "EVENT:PART" or { event, part } (PART a selector).
local function event_matches(p, want, event, part)
    local we, wp
    if type(want) == "table" then we, wp = want.event, want.part else
        we, wp = tostring(want):match("^([^:]+):(.+)$")
        if not we then we = tostring(want) end
    end
    if we ~= event then return false end
    if wp == nil then return true end
    if part == nil then return false end
    for _, id in ipairs(select(p, wp)) do if id == part then return true end end
    return false
end

local function bind_goals(p, goals, r)
    each_predicate(goals, function(g)
        local kind = K.goal_kinds[g.kind]
        if g.kind == "sequence" then r.sequences[#r.sequences + 1] = g end
        if kind and kind.bind then kind.bind(p, g, K.goal_state(p, g)) end
    end)
end

local function reset_goals(p, r)
    for spec, st in pairs(r.goal_state) do
        local kind = K.goal_kinds[spec.kind]
        if kind and kind.reset then kind.reset(p, spec, st) end
    end
end

K.base_hook("rules", {
    enter = function(p, m)
        local check = m.check or "every_change"
        if check == "auto" then check = "every_change" end
        local r = { goal_state = setmetatable({}, { __mode = "k" }), answers = answers_of(m), found = {}, sequences = {},
            check = check, lose = type(m.lose) == "table" and m.lose or nil, progress = type(m.progress) == "table" and m.progress or nil,
            tries = 0, moves = 0, errors = 0, time = 0 }
        local on_event, on_part = tostring(check):match("^on:([^:]+):?(.*)$")
        if on_event then
            r.check, r.on_event, r.on_part = "on", on_event, on_part ~= "" and on_part or nil
        end
        r.answer_clears = r.check ~= "every_change"
        p.kit.rules = r
        for _, a in ipairs(r.answers) do bind_goals(p, a.goals, r) end
        if r.lose and r.lose.when then bind_goals(p, r.lose.when, r) end
        local seq_events = {}
        for _, g in ipairs(r.sequences) do
            local e = g.event or "press"
            if not seq_events[e] then
                seq_events[e] = true
                K.on(p, e, sequence_step)
            end
        end
        local moves_on = {}
        for _, e in ipairs(r.lose and type(r.lose.moves_on) == "table" and r.lose.moves_on or MOVES_ON) do moves_on[e] = true end
        local wrong_on = m.wrong_on
        if type(wrong_on) == "string" or (type(wrong_on) == "table" and wrong_on.event) then wrong_on = { wrong_on } end
        K.on(p, "wrong", function(pp)
            r.tries = r.tries + 1
            r.lose_due = true
            if r.answer_clears then
                for _, g in ipairs(r.sequences) do
                    if g.clear_on_wrong ~= false then
                        local st = K.goal_state(pp, g)
                        st.log, st.at, st.forgiven = {}, 0, 0
                    end
                end
            end
        end)
        K.on(p, "*", function(pp, event, part, data)
            if event == "tick" or event == "wrong" or event == "solved" or event == "lost" then return end
            if pp.kit.depth == 1 and moves_on[event] then
                r.moves = r.moves + 1
                r.lose_due = true
            end
            for _, w in ipairs(type(wrong_on) == "table" and wrong_on or {}) do
                if event_matches(pp, w, event, part) then
                    K.error(pp)
                    K.wrong(pp)
                    return
                end
            end
            r.dirty = true
            if pp.kit.depth ~= 1 or event == "changed" then return end
            if r.check == "on" then
                if event == r.on_event and (not r.on_part or event_matches(pp, { event = event, part = r.on_part }, event, part)) then
                    check_now(pp, "on")
                end
            else
                check_now(pp, "change")
            end
            r.dirty = false
        end)
    end,
    parts = function(p, m, out) rule_parts(p, m, out) end,
    tick = function(p, ms, m)
        local r = rules(p)
        if not r then return end
        r.time = r.time + ms
        if r.check == "every_change" or (r.check == "full" and r.dirty) then check_now(p, "change") end
        r.dirty = false
        if r.progress and R.puzzle == p then show_progress(p) end
        if (r.lose_due or (r.lose and (r.lose.time_ms or r.lose.when))) and lost_yet(p) then lose_now(p) end
        r.lose_due = false
    end,
    reset = function(p, m)
        local r = rules(p)
        if not r then return end
        reset_goals(p, r)
        if K.resets(p, "counters") then r.moves, r.errors, r.time, r.tries = 0, 0, 0, 0 end
    end,
})

-- ── the goal kinds ──────────────────────────────────────────────────────────
local function reg(name, entry) return K.register("goal", name, entry) end

-- A share for a count of n right out of total.
local function share_of(n, total) return total > 0 and n / total or 0 end

local function joined_kind(join)
    return {
        schema = { { id = "of", type = "list", group = "goals", label = "Predicates", help = "The goals joined (each a goal of its own): all of them, or any one, must hold." } },
        check = function(p, spec)
            local goals = { join = join }
            for i, g in ipairs(type(spec.of) == "table" and (spec.of.kind and { spec.of } or spec.of) or {}) do goals[i] = g end
            return holds(p, goals)
        end,
        ready = function(p, spec) return ready(p, spec.of) end,
    }
end
reg("all", joined_kind("all"))
reg("any", joined_kind("any"))
reg("not", {
    schema = { { id = "of", type = "list", group = "goals", label = "Predicate", help = "The goal that must not hold." } },
    check = function(p, spec)
        local ok = holds(p, spec.of)
        return not ok, ok and 0 or 1
    end,
})

-- states: parts in states. `parts = { [ID] = STATE }`, or `select` with `state`, or `grid` (rows of text over the
-- cells, `chars` mapping a character to a state; "?" any) with `prefix`.
reg("states", {
    schema = {
        { id = "parts", type = "list", group = "goal", label = "Part states", help = "Each part and the state it must be in ({ [id] = state })." },
        { id = "select", type = "part", group = "goal", label = "Parts", help = "The parts that must all be in state (a selector)." },
        { id = "state", type = "text", default = "lit", group = "goal", label = "State", help = "The state the selected parts must be in (lit, selected, correct, pressed...)." },
        { id = "grid", type = "grid", group = "goal", label = "Pattern", help = "A pattern over the grid in text rows: each character says whether that cell must be in state." },
        { id = "chars", type = "list", group = "goal", label = "Pattern characters", help = "What the pattern's characters mean: the character for a cell in state, and the one for a cell not in it." },
        { id = "prefix", type = "text", default = "cell", group = "goal", label = "Cell ids", help = "What the grid's cell ids begin with." },
    },
    check = function(p, spec)
        local n, total = 0, 0
        local function test(id, want)
            total = total + 1
            if in_state(p, id, want) then n = n + 1 end
        end
        if type(spec.parts) == "table" then
            for id, want in pairs(spec.parts) do
                if type(id) == "number" then test(want, spec.state or "lit") else test(id, want) end
            end
        end
        if spec.select then
            for _, id in ipairs(select(p, spec.select)) do test(id, spec.state or "lit") end
        end
        if type(spec.grid) == "table" then
            local chars = type(spec.chars) == "table" and spec.chars or { ["#"] = "lit", ["."] = "normal" }
            for r, row in ipairs(spec.grid) do
                for c = 1, #row do
                    local ch = row:sub(c, c)
                    if ch ~= "?" and chars[ch] then test(cell_id(spec.prefix, r, c), chars[ch]) end
                end
            end
        end
        return total > 0 and n == total, share_of(n, total)
    end,
})

-- values: parts holding values. `parts = { [ID] = VALUE }`, or `select` with `value`; `name` (default "value"),
-- `tolerance`, `wrap` (a period).
reg("values", {
    schema = {
        { id = "parts", type = "list", group = "goal", label = "Part values", help = "Each part and the value it must hold ({ [id] = value })." },
        { id = "select", type = "part", group = "goal", label = "Parts", help = "The parts that must all hold value (a selector)." },
        { id = "value", type = "answer", group = "goal", label = "Value", help = "The value the selected parts must hold." },
        { id = "name", type = "text", default = "value", group = "goal", label = "Value name", help = "The value of each part that is read." },
        { id = "tolerance", type = "number", default = 0, min = 0, group = "goal", label = "Tolerance", help = "How far a number may be from the one wanted." },
        { id = "wrap", type = "number", min = 0, group = "goal", label = "Wraps at", help = "Numbers wrap round at this (360 for angles), so 359 is near 0." },
    },
    check = function(p, spec)
        local n, total = 0, 0
        local function test(id, want)
            total = total + 1
            if same(cell_value(p, spec, id, spec.name), want, spec.tolerance, spec.wrap) then n = n + 1 end
        end
        if type(spec.parts) == "table" then for id, want in pairs(spec.parts) do test(id, want) end end
        if spec.select then for _, id in ipairs(select(p, spec.select)) do test(id, spec.value) end end
        return total > 0 and n == total, share_of(n, total)
    end,
    ready = function(p, spec)
        local ids = {}
        if type(spec.parts) == "table" then for id in pairs(spec.parts) do ids[#ids + 1] = id end end
        if spec.select then for _, id in ipairs(select(p, spec.select)) do ids[#ids + 1] = id end end
        for _, id in ipairs(ids) do if cell_value(p, spec, id, spec.name) == nil then return false end end
        return true
    end,
})

-- equal: the values of parts in order equal a list (an order, a code). `parts` (a list of ids or a selector),
-- `list`, `name`, `tolerance`, `wrap`.
local function equal_ids(p, spec) return select(p, spec.parts or spec.select) end
reg("equal", {
    schema = {
        { id = "parts", type = "part", group = "goal", label = "Parts, in order", help = "The parts, in order, whose values are compared with list." },
        { id = "list", type = "answer", group = "goal", label = "Values", help = "The values the parts must hold, in the same order." },
        { id = "name", type = "text", default = "value", group = "goal", label = "Value name", help = "The value of each part that is read." },
        { id = "tolerance", type = "number", default = 0, min = 0, group = "goal", label = "Tolerance", help = "How far a number may be from the one wanted." },
        { id = "wrap", type = "number", min = 0, group = "goal", label = "Wraps at", help = "Numbers wrap round at this (360 for angles), so 359 is near 0." },
    },
    check = function(p, spec)
        local ids, list = equal_ids(p, spec), type(spec.list) == "table" and spec.list or {}
        local n = 0
        for i, want in ipairs(list) do
            if ids[i] and same(cell_value(p, spec, ids[i], spec.name), want, spec.tolerance, spec.wrap) then n = n + 1 end
        end
        return #list > 0 and #ids == #list and n == #list, share_of(n, #list)
    end,
    ready = function(p, spec)
        for _, id in ipairs(equal_ids(p, spec)) do if cell_value(p, spec, id, spec.name) == nil then return false end end
        return true
    end,
})

-- sequence: the events so far match a list. `list` (items: a part id, or what `match` reads), `event` (default
-- "press"), `match` ("id", "label", "value": what of the part, or "data": the event's own `value`), `among` (which
-- parts' events count; default the families of the list's ids), `mode` ("strict", "rolling", "any_order"),
-- `on_wrong` (strict and any_order: "restart" said wrong, begins again; "flash" no words, the parts flash, begins
-- again; "fail" said wrong, the puzzle left; "reset" the puzzle reset; "keep" an error counted, nothing more),
-- `tolerance` (wrong steps let pass), `clear_on_wrong` (a wrong try clears it; default true).
local function item_of(p, spec, part, data)
    local m = spec.match or "id"
    if m == "data" then return data and (data.value or data.text) end
    if m == "label" or m == "value" then return value_of(p, part, m) end
    return part
end

local function among_ok(p, spec, part)
    if part == nil then return false end
    if part == "try" then return false end
    if spec.among then
        for _, id in ipairs(select(p, spec.among)) do if id == part then return true end end
        return false
    end
    if (spec.match or "id") ~= "id" then return true end
    for _, it in ipairs(type(spec.list) == "table" and spec.list or {}) do
        local s = tostring(it)
        if s == part then return true end
        local fam = s:match("^([^:]+):")
        if fam and part:sub(1, #fam + 1) == fam .. ":" then return true end
    end
    return false
end

local function counts_of(list)
    local t = {}
    for _, x in ipairs(list) do t[tostring(x)] = (t[tostring(x)] or 0) + 1 end
    return t
end

-- Whether a step fits the sequence as it stands (strict: the next item; any_order: one still wanted).
local function step_fits(spec, st, item)
    local list = spec.list or {}
    if (spec.mode or "strict") == "any_order" then
        local want = counts_of(list)
        local have = counts_of(st.log)
        local k = tostring(item)
        return (want[k] or 0) > (have[k] or 0)
    end
    return same(list[#st.log + 1], item)
end

local function sequence_wrong(p, spec, st)
    local how = spec.on_wrong or "restart"
    st.log = {}
    K.error(p)
    if how == "keep" then return end
    if how == "reset" then p.reset() return end
    if how == "flash" then
        K.wrong(p, nil, true)
        R.parts_outcome(p, "flash")
    elseif how == "fail" then
        K.wrong(p)
        p.leave()
    else
        K.wrong(p)
    end
end

-- A step of every sequence counting this event: appended where it fits. Judged later (check "try" or "full"), a
-- step is only kept. Where it fits none, the first sequence missed reacts as its `on_wrong` says (after its
-- tolerance) and the others begin again quietly; where it fits one, those it does not fit begin again quietly.
sequence_step = function(p, event, part, data)
    local r = rules(p)
    if not r or p.solving or R.puzzle ~= p then return end
    local later = r.check == "try" or r.check == "full"
    local hit, misses = false, {}
    for _, g in ipairs(r.sequences) do
        if (g.event or "press") == event and among_ok(p, g, part) then
            local st = K.goal_state(p, g)
            st.log = st.log or {}
            local item = item_of(p, g, part, data)
            if item ~= nil then
                local mode = g.mode or "strict"
                if mode == "rolling" then
                    st.log[#st.log + 1] = item
                    while #st.log > #(g.list or {}) do table.remove(st.log, 1) end
                elseif later then
                    st.log[#st.log + 1] = item
                elseif step_fits(g, st, item) then
                    st.log[#st.log + 1] = item
                    hit = true
                else
                    misses[#misses + 1] = { g, st, item }
                end
            end
        end
    end
    for i, miss in ipairs(misses) do
        local g, st, item = miss[1], miss[2], miss[3]
        if hit or i > 1 then
            st.log = {}
            if step_fits(g, st, item) then st.log[1] = item end
        elseif (st.forgiven or 0) < (g.tolerance or 0) then
            st.forgiven = (st.forgiven or 0) + 1
        else
            st.forgiven = 0
            sequence_wrong(p, g, st)
            if g.on_wrong ~= "fail" and R.puzzle == p and step_fits(g, st, item) then st.log[1] = item end
        end
    end
end

reg("sequence", {
    schema = {
        { id = "list", type = "answer", group = "goal", label = "Steps", help = "The steps that must happen, in order (part ids, labels, values or data, as match says)." },
        { id = "event", type = "choice", choices = { "press", "release", "toggle", "step", "drop", "pick", "move", "rotate",
            "connect", "type" }, default = "press", group = "goal", label = "Counted event", help = "The event counted as a step." },
        { id = "match", type = "choice", choices = { "id", "label", "value", "data" }, default = "id", group = "goal",
            label = "Step read from", help = "What of each event is compared with a step: the part's id, its label, its value, or the event's data." },
        { id = "among", type = "part", group = "goal", label = "Parts counted", help = "Only events from these parts count (a selector); none: every part." },
        { id = "mode", type = "choice", choices = { "strict", "rolling", "any_order" }, default = "strict", group = "goal",
            label = "Mode", help = "strict: the steps from the start in order; rolling: the last steps made, in order; any_order: every step, in any order." },
        { id = "on_wrong", type = "choice", choices = { "restart", "flash", "fail", "reset", "keep" }, default = "restart",
            group = "goal", label = "On a wrong step", help = "A wrong step: restart (begin again from it), flash (shown wrong, then begin again), fail (a wrong try), reset (the puzzle reset), keep (ignored)." },
        { id = "tolerance", type = "int", default = 0, min = 0, group = "goal", label = "Wrong steps let pass", help = "How many wrong steps are let pass before on_wrong acts." },
        { id = "clear_on_wrong", type = "bool", default = true, group = "goal", label = "A wrong try clears it", help = "On: a wrong try clears the steps made so far." },
    },
    bind = function(p, spec, st) st.log, st.forgiven = {}, 0 end,
    reset = function(p, spec, st) st.log, st.forgiven = {}, 0 end,
    check = function(p, spec)
        local st = K.goal_state(p, spec)
        local log, list = st.log or {}, spec.list or {}
        if #list == 0 then return false, 0 end
        local mode = spec.mode or "strict"
        if mode == "any_order" then
            local want, have = counts_of(list), counts_of(log)
            local n = 0
            for k, c in pairs(want) do n = n + math.min(c, have[k] or 0) end
            return n == #list and #log == #list, share_of(n, #list)
        end
        if mode == "rolling" then
            local best = 0
            for k = math.min(#log, #list), 1, -1 do
                local ok = true
                for i = 1, k do
                    if not same(log[#log - k + i], list[i]) then ok = false break end
                end
                if ok then best = k break end
            end
            return best == #list, share_of(best, #list)
        end
        local n = 0
        for i = 1, math.min(#log, #list) do
            if same(log[i], list[i]) then n = n + 1 else break end
        end
        return n == #list and #log == #list, share_of(n, #list)
    end,
    count = function(p, spec)
        local st = K.goal_state(p, spec)
        return math.min(#(st.log or {}), #(spec.list or {})), #(spec.list or {})
    end,
    ready = function(p, spec, st) return #(st.log or {}) >= #(spec.list or {}) end,
})

-- placed: parts at home. `select` or `parts` (default every part with a `home` value), `homes` ({ [ID] = place },
-- else each part's value `home`), `turn` (the angle must be home too: `angles`, else the value `home_angle`, else
-- 0); or `zones = { [ZONE] = { [KIND] = count } }` (the parts whose `pos` is the zone, counted by `kind`).
local function placed_ids(p, spec)
    if spec.select or spec.parts then return select(p, spec.select or spec.parts) end
    if type(spec.homes) == "table" then
        local ids = {}
        for id in pairs(spec.homes) do ids[#ids + 1] = id end
        table.sort(ids)
        return ids
    end
    local ids = {}
    for _, id in ipairs(all_ids(p)) do if K.get(p, id, "home") ~= nil then ids[#ids + 1] = id end end
    return ids
end

local function placed_count(p, spec)
    if spec.zones == true then
        local n, total, exact = 0, 0, true
        for _, place in ipairs(K.places and K.places(p, spec.structure) or {}) do
            local info = K.place(p, place)
            if type(info) == "table" and type(info.zone) == "table" then
                local ok, share = K.zone_holds(p, place)
                total = total + 1
                n = n + (share or (ok and 1 or 0))
                if not ok then exact = false end
            end
        end
        return n, total, exact
    end
    if type(spec.zones) == "table" then
        local have = {}
        for _, id in ipairs(all_ids(p)) do
            local pos = K.get(p, id, "pos")
            if pos ~= nil then
                local z = tostring(pos)
                have[z] = have[z] or {}
                local k = tostring(value_of(p, id, "kind") or "")
                have[z][k] = (have[z][k] or 0) + 1
            end
        end
        local n, total, exact = 0, 0, true
        for zone, recipe in pairs(spec.zones) do
            local h = have[tostring(zone)] or {}
            local inzone = 0
            for _, c in pairs(h) do inzone = inzone + c end
            local want = 0
            for kind, c in pairs(recipe) do
                total = total + c
                want = want + c
                n = n + math.min(c, h[tostring(kind)] or 0)
                if (h[tostring(kind)] or 0) ~= c then exact = false end
            end
            if inzone ~= want then exact = false end
        end
        return n, total, exact
    end
    local ids = placed_ids(p, spec)
    local n = 0
    for _, id in ipairs(ids) do
        local home = type(spec.homes) == "table" and spec.homes[id]
        if home == nil then home = K.get(p, id, "home") end
        local pos = K.get(p, id, "pos")
        if pos == nil and K.where then pos = K.where(p, id) end
        local ok = home ~= nil and same(pos, home)
        if ok and spec.turn then
            local want = type(spec.angles) == "table" and spec.angles[id] or K.get(p, id, "home_angle") or 0
            ok = same(K.get(p, id, "angle") or 0, want, spec.tolerance, spec.wrap or 360)
        end
        if ok then n = n + 1 end
    end
    return n, #ids, n == #ids
end

reg("placed", {
    schema = {
        { id = "select", type = "part", group = "goal", label = "Parts", help = "The parts that must be home (a selector)." },
        { id = "homes", type = "list", group = "goal", label = "Homes", help = "Each part and the place it belongs in ({ [id] = place }); none: its own home value." },
        { id = "turn", type = "bool", default = false, group = "goal", label = "Turned right too", help = "On: a part must also be turned to its home angle." },
        { id = "angles", type = "list", group = "goal", label = "Home angles", help = "Each part's home angle ({ [id] = degrees }), with turn." },
        { id = "zones", type = "list", group = "goal", label = "Zone recipes", help = "Recipes for zones ({ [zone] = { kind = count } }): each must hold those kinds." },
        { id = "tolerance", type = "number", default = 0, min = 0, group = "goal", label = "Angle tolerance", help = "How many degrees a part's angle may be off its home angle." },
    },
    check = function(p, spec)
        local n, total, exact = placed_count(p, spec)
        return total > 0 and exact, share_of(n, total)
    end,
    count = function(p, spec)
        local n, total = placed_count(p, spec)
        return n, total
    end,
    ready = function(p, spec)
        if type(spec.zones) == "table" then return true end
        for _, id in ipairs(placed_ids(p, spec)) do
            if K.get(p, id, "pos") == nil and not (K.where and K.where(p, id)) then return false end
        end
        return true
    end,
})

-- path: the route drawn, node by node. The route is the path drawn by the draw_path take (`name`, default "path");
-- or the value `route` (a list of ids) of the part `part`; or, with `event`, the parts those events came from (an
-- event whose data says `undo` takes the last back). Rules:
-- `every_link_once`, `every_node_once`, `length` (a number or { min, max }: steps, or with `by = "length"` the sum of
-- the links' lengths passed along), `no_crossing`, `spells` (the letters passed: each node's `label`), `from`, `to`;
-- each step must be along a link when the puzzle has links.
local function route_of(p, spec)
    if spec.part then
        local v = K.get(p, spec.part, "route")
        return type(v) == "table" and v or {}
    end
    if not spec.event and K.path_drawn then return K.path_drawn(p, spec.name) end
    return K.goal_state(p, spec).route or {}
end

local function link_key(a, b) if a < b then return a .. "|" .. b end return b .. "|" .. a end

reg("path", {
    schema = {
        { id = "name", type = "text", default = "path", group = "goal", label = "Path drawn", help = "The name of the route drawn by a draw_path take." },
        { id = "part", type = "part", group = "goal", label = "Route held by", help = "A part whose value route (a list of ids) is the route, in place of a drawn one." },
        { id = "event", type = "choice", choices = { "step", "move", "press", "path" }, group = "goal",
            label = "Route from events", help = "The route is made of the parts these events come from, in order." },
        { id = "links", type = "graph", group = "goal", label = "Links", help = "The links a step may go along; none: the structure's own." },
        { id = "every_link_once", type = "bool", default = false, group = "goal", label = "Every link once", help = "On: the route must use every link exactly once." },
        { id = "every_node_once", type = "bool", default = false, group = "goal", label = "Every node once", help = "On: the route must pass every node exactly once." },
        { id = "length", type = "int", min = 0, group = "goal", label = "Length",
            help = "A number, or { min, max }: the steps taken, or with by = \"length\" the links' lengths added up." },
        { id = "by", type = "choice", choices = { "steps", "length" }, default = "steps", group = "goal",
            label = "Length counted in", help = "steps: one a step; length: each link's own length (a step off the links counts 1)." },
        { id = "no_crossing", type = "bool", default = false, group = "goal", label = "No crossing", help = "On: the route must not cross itself." },
        { id = "spells", type = "text", group = "goal", label = "Spells", help = "The word the letters along the route must spell (each node's label)." },
        { id = "from", type = "part", group = "goal", label = "Starts at", help = "The node the route must start at." },
        { id = "to", type = "part", group = "goal", label = "Ends at", help = "The node the route must end at." },
    },
    bind = function(p, spec, st)
        st.route = {}
        if spec.part or not spec.event then return end
        K.on(p, spec.event, function(pp, event, part, data)
            if type(data) == "table" and data.undo then
                table.remove(st.route)
            elseif part then
                st.route[#st.route + 1] = (type(data) == "table" and data.to) or part
            end
        end)
    end,
    reset = function(p, spec, st) st.route = {} end,
    check = function(p, spec)
        local route = route_of(p, spec)
        local n = #route
        if n == 0 then return false, 0 end
        local links = links_of(p, spec)
        local has = {}
        for _, l in ipairs(links) do has[link_key(l[1], l[2])] = l[3] or 1 end
        local used, ok = {}, true
        local steps, along = 0, 0
        for i = 2, n do
            local k = link_key(route[i - 1], route[i])
            if #links > 0 and not has[k] then ok = false end
            if spec.every_link_once and used[k] then ok = false end
            used[k] = true
            steps = steps + 1
            along = along + (has[k] or 1)
        end
        local share = 1
        if spec.every_link_once then
            local c = 0
            for _ in pairs(used) do c = c + 1 end
            if c ~= #links then ok = false end
            share = share_of(c, #links)
        end
        if spec.every_node_once then
            local seen, nodes, count = {}, {}, 0
            for _, l in ipairs(links) do nodes[l[1]], nodes[l[2]] = true, true end
            for _, id in ipairs(route) do
                if seen[id] then ok = false end
                seen[id] = true
            end
            for id in pairs(nodes) do
                count = count + 1
                if not seen[id] then ok = false end
            end
            local c = 0
            for _ in pairs(seen) do c = c + 1 end
            share = math.min(share, share_of(c, count))
        end
        if spec.length then
            local lo, hi = spec.length, spec.length
            if type(spec.length) == "table" then lo, hi = spec.length[1] or spec.length.min or 0, spec.length[2] or spec.length.max or math.huge end
            local got = spec.by == "length" and along or steps
            if got < lo or got > hi then ok = false end
        end
        if spec.from and route[1] ~= spec.from then ok = false end
        if spec.to and route[n] ~= spec.to then ok = false end
        if spec.spells then
            local letters = {}
            for i, id in ipairs(route) do
                local l = value_of(p, id, "label")
                local info = l == nil and K.place and K.place(p, id)
                if type(info) == "table" then l = info.letter end
                letters[i] = tostring(l or "")
            end
            local word = table.concat(letters)
            if word:upper() ~= tostring(spec.spells):upper() then ok = false end
            share = math.min(share, share_of(#word <= #spec.spells and #word or 0, #spec.spells))
        end
        if spec.no_crossing then
            local segs = {}
            for i = 2, n do segs[#segs + 1] = { route[i - 1], route[i] } end
            if segments_cross(p, segs) then ok = false end
        end
        return ok, ok and 1 or share
    end,
})

-- connected: sources reach every target. With `via = "lit"` (the default) every target is lit (as flow and beams
-- light what they reach); with `via = "links"`, through the links the connect take has drawn and the spec's own
-- `links`.
reg("connected", {
    schema = {
        { id = "sources", type = "part", group = "goal", label = "Sources", help = "The parts connections start from (a selector)." },
        { id = "targets", type = "part", group = "goal", label = "Targets", help = "The parts that must be reached from a source (a selector)." },
        { id = "via", type = "choice", choices = { "lit", "links" }, default = "lit", group = "goal", label = "Reached by", help = "lit: through parts that are lit; links: along links drawn (and fixed links)." },
        { id = "links", type = "graph", group = "goal", label = "Fixed links", help = "Links that are always there, beside those drawn." },
    },
    bind = function(p, spec, st)
        st.joined = {}
        if spec.via ~= "links" or K.links_drawn then return end
        K.on(p, "connect", function(pp, event, part, data)
            local to = type(data) == "table" and data.to
            if part and to then
                if data.removed or data.undo then
                    for i = #st.joined, 1, -1 do
                        local l = st.joined[i]
                        if (l[1] == part and l[2] == to) or (l[1] == to and l[2] == part) then table.remove(st.joined, i) end
                    end
                else
                    st.joined[#st.joined + 1] = { part, to }
                end
            end
        end)
    end,
    reset = function(p, spec, st) st.joined = {} end,
    check = function(p, spec)
        local targets = select(p, spec.targets)
        if #targets == 0 then return false, 0 end
        local n = 0
        if spec.via == "links" then
            local adj = {}
            local function add(a, b)
                adj[a] = adj[a] or {}
                adj[a][#adj[a] + 1] = b
            end
            for _, l in ipairs(links_of(p, { links = spec.links or {} })) do add(l[1], l[2]) add(l[2], l[1]) end
            for _, l in ipairs(K.goal_state(p, spec).joined or {}) do add(l[1], l[2]) add(l[2], l[1]) end
            for _, l in ipairs(K.links_drawn and K.links_drawn(p) or {}) do add(l.a, l.b) add(l.b, l.a) end
            local seen, queue = {}, {}
            for _, s in ipairs(select(p, spec.sources)) do seen[s] = true queue[#queue + 1] = s end
            local i = 1
            while queue[i] do
                for _, nb in ipairs(adj[queue[i]] or {}) do
                    if not seen[nb] then seen[nb] = true queue[#queue + 1] = nb end
                end
                i = i + 1
            end
            for _, t in ipairs(targets) do if seen[t] then n = n + 1 end end
        else
            for _, t in ipairs(targets) do if in_state(p, t, "lit") then n = n + 1 end end
        end
        return n == #targets, share_of(n, #targets)
    end,
})

-- counts: each group has its count of parts that are `of` ({ state }, { value, name }, { kind }). Groups from
-- `groups` ({ select, count }), and over the grid `rows` and `cols` (lists of counts), with `prefix`.
reg("counts", {
    schema = {
        { id = "of", type = "list", default = { state = "lit" }, group = "goal", label = "Counted when", help = "What a part must be to be counted: { state }, { value, name } or { kind }." },
        { id = "rows", type = "list", group = "goal", label = "Row counts", help = "How many parts each grid row must count, a number a row." },
        { id = "cols", type = "list", group = "goal", label = "Column counts", help = "How many parts each grid column must count, a number a column." },
        { id = "groups", type = "list", group = "goal", label = "Groups and counts", help = "Groups of parts and the count each must have: { select, count }." },
        { id = "prefix", type = "text", default = "cell", group = "goal", label = "Cell ids", help = "What the grid's cell ids begin with." },
    },
    check = function(p, spec)
        local of = spec.of or { state = "lit" }
        local n, total = 0, 0
        for _, g in ipairs(groups_of(p, spec)) do
            if g.want ~= nil then
                total = total + 1
                local c = 0
                for _, id in ipairs(g.ids) do if part_is(p, id, of, spec) then c = c + 1 end end
                if c == g.want then n = n + 1 end
            end
        end
        return total > 0 and n == total, share_of(n, total)
    end,
})

-- sums: each group's values add up to its total. `groups` ({ select, total }), `rows` and `cols` (lists of totals),
-- `name`.
reg("sums", {
    schema = {
        { id = "groups", type = "list", group = "goal", label = "Groups and totals", help = "Groups of parts and the total each must add up to: { select, total }." },
        { id = "rows", type = "list", group = "goal", label = "Row totals", help = "The total each grid row must add up to, a number a row." },
        { id = "cols", type = "list", group = "goal", label = "Column totals", help = "The total each grid column must add up to, a number a column." },
        { id = "name", type = "text", default = "value", group = "goal", label = "Value name", help = "The value of each part that is added up." },
        { id = "prefix", type = "text", default = "cell", group = "goal", label = "Cell ids", help = "What the grid's cell ids begin with." },
    },
    check = function(p, spec)
        local n, total = 0, 0
        for _, g in ipairs(groups_of(p, spec)) do
            if g.want ~= nil then
                total = total + 1
                local s = 0
                for _, id in ipairs(g.ids) do s = s + (tonumber(cell_value(p, spec, id, spec.name)) or 0) end
                if math.abs(s - g.want) < 1e-9 then n = n + 1 end
            end
        end
        return total > 0 and n == total, share_of(n, total)
    end,
})

-- distinct: no value repeats within each group (sudoku, queens). Groups from `groups`, and over the grid `rows`,
-- `cols`, `boxes` ({ height, width }), `diagonals`; `name`; blanks (nil, 0, "") never repeat; with `filled = true`
-- every part must hold a value too.
reg("distinct", {
    schema = {
        { id = "groups", type = "list", group = "goal", label = "Groups", help = "Groups of parts whose values must all differ (each a selector)." },
        { id = "rows", type = "bool", default = false, group = "goal", label = "Rows", help = "On: every grid row's values must differ." },
        { id = "cols", type = "bool", default = false, group = "goal", label = "Columns", help = "On: every grid column's values must differ." },
        { id = "boxes", type = "list", group = "goal", label = "Boxes (height, width)", help = "Boxes of the grid whose values must differ, as { height, width } (3, 3 for a sudoku)." },
        { id = "diagonals", type = "bool", default = false, group = "goal", label = "Diagonals", help = "On: both diagonals' values must differ too." },
        { id = "name", type = "text", default = "value", group = "goal", label = "Value name", help = "The value of each part that is read." },
        { id = "filled", type = "bool", default = true, group = "goal", label = "Every part filled", help = "On: every part must hold a value as well." },
        { id = "prefix", type = "text", default = "cell", group = "goal", label = "Cell ids", help = "What the grid's cell ids begin with." },
    },
    check = function(p, spec)
        local groups = groups_of(p, spec)
        local n = 0
        for _, g in ipairs(groups) do
            local seen, ok = {}, true
            for _, id in ipairs(g.ids) do
                local v = cell_value(p, spec, id, spec.name)
                if v == nil or v == 0 or v == "" then
                    if spec.filled ~= false then ok = false end
                else
                    local k = tostring(v)
                    if seen[k] then ok = false end
                    seen[k] = true
                end
            end
            if ok then n = n + 1 end
        end
        return #groups > 0 and n == #groups, share_of(n, #groups)
    end,
})

-- adjacent: each pair of neighbors meets a rule: "differ", "match" (equal values; with `edges`, the facing sides
-- of each part's `edges` list, top, right, bottom, left), "next" (numbers one apart). Pairs from `pairs`
-- ("grid4", "grid8", "links") or a list of id pairs; `name`; blanks are passed over unless `filled`.
local function pairs_of(p, spec)
    local kind = spec.pairs or "grid4"
    if type(kind) == "table" then
        local out = {}
        for _, pr in ipairs(kind) do out[#out + 1] = { pr[1], pr[2], "link" } end
        return out
    end
    if kind == "links" then
        local out = {}
        for _, l in ipairs(links_of(p, spec)) do out[#out + 1] = { l[1], l[2], "link" } end
        return out
    end
    local cells, rows, cols = grid_of(p, spec.prefix)
    local out = {}
    for r = 1, rows do
        for c = 1, cols do
            local a = cells[r] and cells[r][c]
            if a then
                local function add(rr, cc, dir)
                    local b = cells[rr] and cells[rr][cc]
                    if b then out[#out + 1] = { a, b, dir } end
                end
                add(r, c + 1, "right")
                add(r + 1, c, "down")
                if kind == "grid8" then
                    add(r + 1, c + 1, "diag")
                    add(r + 1, c - 1, "diag")
                end
            end
        end
    end
    return out
end

reg("adjacent", {
    schema = {
        { id = "rule", type = "choice", choices = { "differ", "match", "next" }, default = "differ", group = "goal", label = "Rule", help = "differ: neighbors' values must differ; match: they must be the same; next: they must follow one another." },
        { id = "pairs", type = "choice", choices = { "grid4", "grid8", "links" }, default = "grid4", group = "goal", label = "Neighbors", help = "Which parts are neighbors: grid4 (beside), grid8 (beside or across a corner), or links." },
        { id = "edges", type = "bool", default = false, group = "goal", label = "Match facing edges", help = "On: the facing edges of neighbors must match (each piece's edge values)." },
        { id = "name", type = "text", default = "value", group = "goal", label = "Value name", help = "The value of each part that is read." },
        { id = "filled", type = "bool", default = false, group = "goal", label = "Blanks fail", help = "On: a blank part fails the goal." },
        { id = "prefix", type = "text", default = "cell", group = "goal", label = "Cell ids", help = "What the grid's cell ids begin with." },
    },
    check = function(p, spec)
        local list = pairs_of(p, spec)
        local n = 0
        for _, pr in ipairs(list) do
            local a, b = cell_value(p, spec, pr[1], spec.edges and "edges" or spec.name), cell_value(p, spec, pr[2], spec.edges and "edges" or spec.name)
            local ok
            if a == nil or b == nil or a == "" or b == "" then
                ok = not spec.filled
            elseif spec.edges then
                if type(a) ~= "table" or type(b) ~= "table" then ok = false
                elseif pr[3] == "right" then ok = same(a[2], b[4])
                elseif pr[3] == "down" then ok = same(a[3], b[1])
                else ok = true end
            elseif (spec.rule or "differ") == "differ" then
                ok = not same(a, b)
            elseif spec.rule == "match" then
                ok = same(a, b)
            else
                ok = type(a) == "number" and type(b) == "number" and math.abs(a - b) == 1
            end
            if ok then n = n + 1 end
        end
        return #list > 0 and n == #list, share_of(n, #list)
    end,
})

-- facing: each pair's parts are turned to point at each other: a part's `name` value (degrees, clockwise from `zero`:
-- up or right) is within `tolerance` of the way from its middle to the other's (only the first of each pair with
-- `both` false). `pairs`: a list of { A, B }, or "links" or none (the graph's links, or `links`).
reg("facing", {
    schema = {
        { id = "pairs", type = "list", group = "goal", label = "Pairs ({ A, B }; none: links)",
          help = "The pairs that must face each other: a list of { A, B }; none (or links): a graph's links, or the goal's `links`." },
        { id = "links", type = "graph", group = "goal", label = "Links", help = "With pairs = links: these links in place of the graph's." },
        { id = "name", type = "text", default = "angle", group = "goal", label = "Value holding the angle", help = "The value of each part that holds its angle." },
        { id = "zero", type = "choice", choices = { "up", "right" }, default = "up", group = "goal", label = "Angle 0 points",
          help = "Which way an angle of 0 points; angles grow clockwise." },
        { id = "tolerance", type = "number", default = 1, min = 0, by_level = true, group = "goal", label = "Degrees off allowed", help = "How many degrees off a facing part may point." },
        { id = "both", type = "bool", default = true, group = "goal", label = "Both of a pair point at the other",
          help = "false: only the first of each pair must point at the second." },
    },
    check = function(p, spec)
        local list = pairs_of(p, { pairs = spec.pairs or "links", links = spec.links, graph = spec.graph })
        local function mid(id)
            local part = K.part(p, id)
            if not part or not part.x then return nil end
            return part.x + (part.w or 0) / 2, part.y + (part.h or 0) / 2
        end
        local function points(a, b)
            local ax, ay = mid(a)
            local bx, by = mid(b)
            if not ax or not bx then return false end
            local way = math.deg((math.atan2 or math.atan)(bx - ax, ay - by))
            if spec.zero == "right" then way = way - 90 end
            local v = tonumber(K.get(p, a, spec.name or "angle")) or 0
            local off = (v - way) % 360
            if off > 180 then off = 360 - off end
            return off <= (spec.tolerance or 1) + 1e-9
        end
        local n = 0
        for _, pr in ipairs(list) do
            if points(pr[1], pr[2]) and (spec.both == false or points(pr[2], pr[1])) then n = n + 1 end
        end
        return #list > 0 and n == #list, share_of(n, #list)
    end,
})

-- no_crossing: no two links cross, the links drawn between their parts' middles (untangle). `links`, else the
-- graph's.
reg("no_crossing", {
    schema = { { id = "links", type = "graph", group = "goal", label = "Links", help = "The links that must not cross; none: the graph's." } },
    check = function(p, spec)
        local links = links_of(p, spec)
        if #links == 0 then return false, 0 end
        local crossing = 0
        for i = 1, #links do
            for j = i + 1, #links do
                if segments_cross(p, { links[i], links[j] }) then crossing = crossing + 1 end
            end
        end
        return crossing == 0, crossing == 0 and 1 or 1 / (1 + crossing)
    end,
})

-- contains: the grid holds each pattern somewhere. `patterns` (each a list of text rows; "?" or "." any), a
-- character matching a value written the same, or as `chars` maps it ({ state } / { value } / a value);
-- `rotations` (turned patterns count too), `read` (contents: the piece lying in each cell), `name`, `prefix`.
local function rotated(rows)
    local h, w = #rows, 0
    for _, row in ipairs(rows) do w = math.max(w, #row) end
    local out = {}
    for c = 1, w do
        local line = {}
        for r = h, 1, -1 do line[#line + 1] = rows[r]:sub(c, c) ~= "" and rows[r]:sub(c, c) or "?" end
        out[c] = table.concat(line)
    end
    return out
end

local function pattern_at(p, spec, rows, r0, c0)
    local chars = type(spec.chars) == "table" and spec.chars or {}
    for r, row in ipairs(rows) do
        for c = 1, #row do
            local ch = row:sub(c, c)
            if ch ~= "?" and ch ~= "." then
                local id = cell_id(spec.prefix, r0 + r - 1, c0 + c - 1)
                local want = chars[ch]
                if want == nil then
                    if not same(cell_value(p, spec, id, spec.name), ch) then return false end
                elseif not part_is(p, id, want, spec) then
                    return false
                end
            end
        end
    end
    return true
end

reg("contains", {
    schema = {
        { id = "patterns", type = "list", group = "goal", label = "Patterns", help = "The patterns that must appear on the grid, each in text rows." },
        { id = "chars", type = "list", group = "goal", label = "Pattern characters", help = "What the patterns' characters mean: each character and the value a cell must hold for it (? any)." },
        { id = "rotations", type = "bool", default = false, group = "goal", label = "Turned patterns count", help = "On: a pattern turned a quarter, a half or three quarters counts too." },
        { id = "read", type = "choice", choices = { "self", "contents" }, default = "self", group = "goal", label = "Read from", help = "self: each cell's own value; contents: that of the piece lying in it." },
        { id = "name", type = "text", default = "value", group = "goal", label = "Value name", help = "The value of each cell that is read." },
        { id = "prefix", type = "text", default = "cell", group = "goal", label = "Cell ids", help = "What the grid's cell ids begin with." },
    },
    check = function(p, spec)
        local _, rows, cols = grid_of(p, spec.prefix)
        local list = type(spec.patterns) == "table" and spec.patterns or {}
        local n = 0
        for _, pat in ipairs(list) do
            local forms = { pat }
            if spec.rotations then
                for i = 2, 4 do forms[i] = rotated(forms[i - 1]) end
            end
            local found = false
            for _, f in ipairs(forms) do
                local w = 0
                for _, row in ipairs(f) do w = math.max(w, #row) end
                for r0 = 1, rows - #f + 1 do
                    for c0 = 1, cols - w + 1 do
                        if pattern_at(p, spec, f, r0, c0) then found = true break end
                    end
                    if found then break end
                end
                if found then break end
            end
            if found then n = n + 1 end
        end
        return #list > 0 and n == #list, share_of(n, #list)
    end,
})

-- var: a variable or flag meets a test: `var` or `flag` (a name), with `equals`, `at_least`, `at_most`, or none (set
-- and not false).
reg("var", {
    schema = {
        { id = "var", type = "text", group = "goal", label = "Variable", help = "The game variable read." },
        { id = "flag", type = "text", group = "goal", label = "Flag", help = "The game flag read; it must be set." },
        { id = "equals", type = "answer", group = "goal", label = "Equals", help = "The variable must hold this value." },
        { id = "at_least", type = "number", group = "goal", label = "At least", help = "The variable must be at least this." },
        { id = "at_most", type = "number", group = "goal", label = "At most", help = "The variable must be at most this." },
    },
    check = function(p, spec)
        local v
        if spec.flag then v = S.flags[spec.flag] else v = S.vars[spec.var or ""] end
        if spec.equals ~= nil then return same(v, spec.equals) end
        if spec.at_least ~= nil or spec.at_most ~= nil then
            local n = tonumber(v) or 0
            local ok = (spec.at_least == nil or n >= spec.at_least) and (spec.at_most == nil or n <= spec.at_most)
            local share = ok and 1 or (spec.at_least and spec.at_least > 0 and math.max(0, math.min(1, n / spec.at_least)) or 0)
            return ok, share
        end
        return v ~= nil and v ~= false
    end,
})

-- ── the rules' own options, for the editor ──────────────────────────────────
-- The forms the definition's rule keys take (goals and answers name the goal kinds above).
K.rules_schema = {
    check = { { id = "check", type = "text", default = "every_change", group = "rules",
        label = "Judged: every_change, try, full, on:EVENT or on:EVENT:PART", help = "When goals are judged: every_change (after every change), try (on the Try part), full (when every place is filled), on:EVENT or on:EVENT:PART." } },
    answer = {
        { id = "id", type = "text", group = "answer", label = "Name", help = "The answer's name, which flags and outcomes read it by." },
        { id = "goals", type = "list", group = "answer", label = "Goals", help = "The goals that make this answer." },
        { id = "join", type = "choice", choices = { "all", "any" }, default = "all", group = "answer", label = "Joined by", help = "all: every goal must hold; any: one is enough." },
        { id = "outcome", type = "function", form = "list", group = "answer", label = "Outcome", help = "What happens when this answer is found." },
        { id = "again", type = "bool", default = false, group = "answer", label = "Found more than once", help = "On: the answer can be found more than once." },
    },
    outcome = {
        { id = "solve", type = "bool", default = false, group = "outcome", label = "Solves", help = "On: the outcome solves the puzzle." },
        { id = "leave", type = "bool", default = false, group = "outcome", label = "Leaves", help = "On: the outcome closes the puzzle." },
        { id = "reset", type = "bool", default = false, group = "outcome", label = "Resets", help = "On: the outcome begins the puzzle again." },
        { id = "lose", type = "bool", default = false, group = "outcome", label = "Loses the puzzle", help = "On: the outcome loses the puzzle." },
        { id = "flag", type = "text", group = "outcome", label = "Sets the flag", help = "A game flag the outcome sets." },
        { id = "flags", type = "list", group = "outcome", label = "Sets flags", help = "More game flags the outcome sets." },
        { id = "var", type = "list", group = "outcome", label = "Sets variables", help = "Game variables the outcome sets ({ name = value })." },
        { id = "add", type = "list", group = "outcome", label = "Adds to variables", help = "Game variables the outcome adds to ({ name = amount })." },
        { id = "say", type = "text", group = "outcome", label = "Says", help = "What the outcome says, as a caption." },
        { id = "sound", type = "sound", group = "outcome", label = "Plays", help = "A sound the outcome plays." },
        { id = "parts", type = "choice", choices = { "keep", "release", "lock", "light", "flash" }, group = "outcome", label = "Parts", help = "What happens to the parts: keep, release (let go), lock, light or flash." },
        { id = "run", type = "function", form = "text", group = "outcome", label = "Runs the handler", help = "A handler of the game's own run as the outcome happens." },
    },
    lose = {
        { id = "tries", type = "int", min = 1, by_level = true, group = "lose", label = "Wrong tries", help = "Wrong tries allowed before the puzzle is lost." },
        { id = "moves", type = "int", min = 1, by_level = true, group = "lose", label = "Moves", help = "Moves allowed before the puzzle is lost." },
        { id = "time_ms", type = "int", min = 0, by_level = true, group = "lose", label = "Time (ms)", help = "Time allowed before the puzzle is lost, in milliseconds." },
        { id = "errors", type = "int", min = 1, by_level = true, group = "lose", label = "Errors", help = "Errors allowed before the puzzle is lost." },
        { id = "when", type = "list", group = "lose", label = "Lost when", help = "A condition that loses the puzzle when it holds." },
        { id = "moves_on", type = "list", default = MOVES_ON, group = "lose", label = "Events counted as moves", help = "The events counted as moves." },
        { id = "outcome", type = "function", form = "list", default = "reset", group = "lose", label = "Outcome", help = "What happens when the puzzle is lost (reset: begin again)." },
    },
    progress = {
        { id = "show", type = "choice", choices = { "count", "lights", "meter" }, default = "count", group = "progress", label = "Shown as", help = "How progress is shown: a count, lights, or a meter." },
        { id = "of", type = "text", default = "goals", group = "progress", label = "Of (goals or a goal kind)", help = "What progress counts: goals (each goal that holds) or a goal kind." },
        { id = "on", type = "part", group = "progress", label = "Shown on", help = "The part progress is shown on." },
    },
    reset = { { id = "reset", type = "list", default = { "parts", "values", "hand", "counters" }, group = "rules", label = "A reset clears", help = "What a reset clears: parts (their values and places), and the other things named." } },
    wrong_on = { { id = "wrong_on", type = "list", group = "rules", label = "Wrong tries on events", help = "Events that count as a wrong try (each an event name, or event:part)." } },
    try = { { id = "try", type = "bool", default = true, group = "rules", label = "A Try part (check = try)", help = "On: a Try part is drawn when goals are judged on a try." } },
}

-- The schemas the kit gives the editor, with the rule keys' forms as `rules`.
local schemas = K.schemas
function K.schemas()
    local out = schemas()
    out.rules = K.rules_schema
    return out
end
end
