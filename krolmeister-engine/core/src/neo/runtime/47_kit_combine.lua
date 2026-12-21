-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: combination tables ──────────────────────────────────────────────
-- An effect `combine` puts together the kinds of the pieces in its input places: a table names the kind they give.
-- The result is made as a piece (in the output place, else on the shelf), and the kinds found are kept: on the
-- puzzle's own shelf, where a click gives a copy, and (with keep = "game") in a variable, so they last after the
-- puzzle is left. The goals `found` (kinds found, or how many) and `combinations` (how many made, tried or missed)
-- judge them. The event `combine` is raised on each try: { kinds, gives, new } or { kinds, miss = true }. The preset
-- `combine` lays out the slots, the effect and the goal from a few options.
do
local K = R.kit

local function C(p) return p.kit and p.kit.combine end

local function as_list(v)
    if v == nil then return {} end
    if type(v) == "table" then return v end
    return { v }
end

local function key_of(kinds, ordered)
    local list = {}
    for i, k in ipairs(kinds) do list[i] = tostring(k) end
    if not ordered then table.sort(list) end
    return table.concat(list, "+")
end

local function var_of(p, spec)
    if type(spec.var) == "string" and spec.var ~= "" then return spec.var end
    return "found." .. tostring(p.def.id or p.kind) .. (spec.id ~= "combine" and ("." .. spec.id) or "")
end

-- ── what is found ───────────────────────────────────────────────────────────
local function add_found(st, kind)
    kind = tostring(kind)
    if st.has[kind] then return false end
    st.has[kind] = true
    st.found[#st.found + 1] = kind
    return true
end

local function save_found(p, st)
    if st.spec.keep == "game" then S.vars[var_of(p, st.spec)] = table.concat(st.found, ",") end
end

local function load_found(p, st)
    st.found, st.has = {}, {}
    if st.spec.keep ~= "game" then return end
    local text = S.vars[var_of(p, st.spec)]
    if type(text) ~= "string" then return end
    for k in text:gmatch("[^,]+") do add_found(st, k) end
end

-- The kinds on the shelf: those it starts with, then those found, each once.
local function shelf_kinds(st)
    local out, seen = {}, {}
    for _, k in ipairs(as_list(st.spec.start)) do
        k = tostring(k)
        if not seen[k] then seen[k], out[#out + 1] = true, k end
    end
    for _, k in ipairs(st.found) do
        if not seen[k] then seen[k], out[#out + 1] = true, k end
    end
    return out
end

-- A new piece's fields for a kind: its look from `kinds`, its label the kind's name when none is given.
local function piece_of(st, kind, id)
    local look = type(st.spec.kinds) == "table" and st.spec.kinds[kind] or nil
    local s = {}
    for k, v in pairs(type(look) == "table" and look or {}) do s[k] = v end
    s.kind, s.id = kind, id
    if s.label == nil then s.label = kind end
    return s
end

-- ── putting together ────────────────────────────────────────────────────────
local function inputs_of(p, st)
    return K.select(p, st.spec.inputs)
end

local function recipe_for(st, kinds)
    local want = key_of(kinds, st.spec.ordered)
    for _, r in ipairs(as_list(st.spec.table)) do
        if type(r) == "table" then
            local of = as_list(r.of)
            if #of == #kinds and key_of(of, st.spec.ordered) == want then return r end
        end
    end
    return nil
end

local function try_combine(p, st, by_event)
    local spec = st.spec
    local inputs = inputs_of(p, st)
    local pieces, kinds, empty = {}, {}, 0
    for _, place in ipairs(inputs) do
        local top = K.top(p, place)
        if top then
            pieces[#pieces + 1] = top
            kinds[#kinds + 1] = tostring(K.get(p, top, "kind") or "")
        else
            empty = empty + 1
        end
    end
    if #inputs == 0 or #pieces == 0 then return end
    if spec.full and empty > 0 then return end
    if not spec.full and #pieces < spec.least then
        if by_event and spec.miss == "wrong" then K.wrong(p, spec.miss_text) end
        return
    end
    st.tries = st.tries + 1
    local r = recipe_for(st, kinds)
    if not r or r.gives == nil then
        st.misses = st.misses + 1
        if spec.miss ~= "keep" then
            for _, piece in ipairs(pieces) do K.send_back(p, piece) end
        end
        K.emit(p, "combine", spec.output, { kinds = kinds, miss = true })
        if spec.miss == "wrong" then K.wrong(p, spec.miss_text) end
        return
    end
    local gives = tostring(r.gives)
    st.made = st.made + 1
    if spec.consume then
        for _, piece in ipairs(pieces) do K.remove(p, piece) end
    end
    local new = add_found(st, gives)
    if new then save_found(p, st) end
    local to = spec.output
    if to == nil and not spec.show_shelf then to = spec.consume and inputs[1] or nil end
    if to ~= nil then
        for _, piece in ipairs(K.contents(p, to)) do K.remove(p, piece) end
        K.add_piece(p, piece_of(st, gives, "made:" .. gives), to)
    end
    K.emit(p, "combine", to, { kinds = kinds, gives = gives, new = new })
    if new and r.outcome ~= nil then K.run_outcome(p, r.outcome) end
end

-- A copy of a shelf's kind, put in the first input place that takes it (else the hand).
local function take_copy(p, st, kind)
    if R.puzzle ~= p or p.solving then return end
    if K.input_blocked and K.input_blocked(p) then return end
    local s = piece_of(st, kind, "copy:" .. kind)
    s.from_source = "found:" .. kind
    local id = K.add_piece(p, s)
    if not id then return end
    if st.spec.shelf_to == "input" then
        for _, place in ipairs(inputs_of(p, st)) do
            if #K.contents(p, place) == 0 and K.can_put(p, id, place) then
                K.put(p, id, place)
                return
            end
        end
    end
    local held = K.held(p)
    if held then K.send_back(p, held) end
    if not K.hold(p, id) then K.send_back(p, id) end
end

-- ── the effect ──────────────────────────────────────────────────────────────
K.add_event("combine")

local SCHEMA = {
    { id = "id", type = "text", default = "combine", group = "Combine", label = "Name",
        help = "The name the goals `found` and `combinations` give in `of`." },
    { id = "inputs", type = "selector", default = "slot:*", group = "Combine", label = "Input places",
        help = "The places whose pieces are put together (a selector of places)." },
    { id = "output", type = "part", group = "Combine", label = "Output place",
        help = "Where the result is made as a piece; none: it goes on the shelf only." },
    { id = "table", type = "list", default = {}, group = "Combine", label = "Combination table",
        help = "Entries { of = { kinds }, gives = kind, outcome }: the kinds put together and the kind they give; outcome runs the first time it is made." },
    { id = "ordered", type = "bool", default = false, group = "Combine", label = "Order counts",
        help = "Whether the kinds must be in the input places' order." },
    { id = "full", type = "bool", default = true, group = "Combine", label = "Needs every input",
        help = "True: put together as soon as every input holds a piece. False: put together on the events in `on` with what the inputs hold." },
    { id = "least", type = "int", default = 2, min = 1, group = "Combine", label = "Fewest pieces",
        help = "With full = false, the fewest pieces put together." },
    { id = "on", type = "list", default = { "move", "drop" }, group = "Trigger", label = "When (events)",
        help = "The events that put the inputs together (a Mix part's press, with full = false)." },
    { id = "from", type = "text", group = "Trigger", label = "Parts it hears (selector; none: any)",
        help = "Only events on these parts count." },
    { id = "consume", type = "bool", default = true, group = "Combine", label = "Uses the pieces up",
        help = "Whether the pieces put together are used up when they give a result." },
    { id = "miss", type = "choice", choices = { "back", "keep", "wrong" }, default = "back", group = "Combine",
        label = "When nothing is given",
        help = "back: the pieces go back; keep: they stay; wrong: they go back and it is a wrong try." },
    { id = "miss_text", type = "text", group = "Combine", label = "Words for a wrong try",
        help = "Said on a wrong try; none: the game's words for a wrong try." },
    { id = "kinds", type = "list", group = "Looks", label = "Looks by kind",
        help = "{ KIND = { color, label, picture, frame, looks } }: how a piece of each kind is drawn (its label is the kind without one)." },
    { id = "start", type = "list", default = {}, group = "Shelf", label = "Kinds at the start",
        help = "The kinds the shelf has before anything is found." },
    { id = "show_shelf", type = "bool", default = true, group = "Shelf", label = "A shelf",
        help = "Whether the kinds at the start and those found are shown: a part found:KIND each, a click gives a copy." },
    { id = "shelf", type = "list", default = {}, group = "Shelf", label = "Shelf (x, y, size, gap, per_row)",
        help = "Where the shelf is drawn: its top left, each kind's size, the gap, and how many to a row." },
    { id = "shelf_to", type = "choice", choices = { "input", "hand" }, default = "input", group = "Shelf",
        label = "A shelf copy goes",
        help = "input: into the first empty input place; hand: into the puzzle's hand." },
    { id = "click_out", type = "bool", default = true, group = "Shelf", label = "Click takes a piece out",
        help = "A click on a piece in an input place sends it back." },
    { id = "keep", type = "choice", choices = { "game", "open", "none" }, default = "game", group = "Found",
        label = "Found kinds kept",
        help = "game: in the variable `var`, after leaving too; open: while the puzzle is open, through resets; none: a reset clears them." },
    { id = "var", type = "text", group = "Found", label = "Variable",
        help = "The variable that keeps the kinds found (default found.PUZZLE), joined by commas." },
}

local combine_answer
K.register("effect", "combine", {
    schema = SCHEMA,
    solve = function(p, spec) return combine_answer(p, spec) end,
    bind = function(p, spec)
        local c = C(p)
        if not c then
            c = { list = {}, by = {} }
            p.kit.combine = c
        end
        if type(spec.on) == "string" then spec.on = { spec.on } end
        local st = { spec = spec, made = 0, tries = 0, misses = 0 }
        load_found(p, st)
        c.list[#c.list + 1] = st
        if not c.by[spec.id] then c.by[spec.id] = st end
        local busy = false
        for _, e in ipairs(as_list(spec.on)) do
            if type(e) == "string" then
                K.add_event(e)
                K.on(p, e, function(pp, event, id)
                    if busy then return end
                    if spec.from ~= nil and spec.from ~= "all" and not (id and K.matches(pp, spec.from, id)) then return end
                    busy = true
                    R.run(try_combine, pp, st, not spec.full)
                    busy = false
                end)
            end
        end
    end,
})

-- ── its answer, for the solver ──────────────────────────────────────────────
-- From the kinds there are now, the recipes that make each kind the goals name (planned back from them, each once),
-- then, while the goals count more kinds found or more made, other recipes whose kinds are had, new kinds first;
-- each made by clicking its kinds on the shelf, in the table's order, and the Mix part (`from`) where it is pressed.
local function goal_list(goals)
    if type(goals) ~= "table" then return {} end
    if goals.kind then return { goals } end
    return goals
end

function combine_answer(p, spec)
    local id = tostring(spec.id or "combine")
    local st
    for _, s in ipairs(C(p) and C(p).list or {}) do if s.spec.id == id then st = s break end end
    local recipes = type(spec.table) == "table" and spec.table or {}
    local have = {}
    for _, k in ipairs(as_list(spec.start)) do have[tostring(k)] = true end
    for _, k in ipairs(st and st.found or {}) do have[tostring(k)] = true end
    local want, more_found, more_made = {}, 0, 0
    for _, g in ipairs(goal_list(p.make and p.make.goals)) do
        if type(g) == "table" and (g.of == nil or tostring(g.of) == id) then
            if g.kind == "found" then
                for _, k in ipairs(as_list(g.kinds)) do want[#want + 1] = tostring(k) end
                if g.count then more_found = math.max(more_found, g.count - #(st and st.found or {})) end
            elseif g.kind == "combinations" and (g.count or "made") == "made" and g.at_least then
                more_made = math.max(more_made, g.at_least - (st and st.made or 0))
            end
        end
    end
    local order, planned = {}, {}
    local function need(kind, depth)
        if have[kind] or planned[kind] then return true end
        if depth > 30 then return false end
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
    local function had(r)
        for _, k in ipairs(r.of) do if not (have[tostring(k)] or planned[tostring(k)]) then return false end end
        return true
    end
    local used = {}
    for _, r in ipairs(order) do used[r] = true end
    local made_new = 0
    for _, r in ipairs(order) do if not have[tostring(r.gives)] then made_new = made_new + 1 end end
    for _ = 1, #recipes do
        if made_new >= more_found and #order >= more_made then break end
        local pick
        for _, r in ipairs(recipes) do
            if not used[r] and type(r.of) == "table" and had(r) and not (have[tostring(r.gives)] or planned[tostring(r.gives)]) then
                pick = r
                break
            end
        end
        if not pick and #order < more_made then
            for _, r in ipairs(recipes) do
                if type(r.of) == "table" and had(r) then pick = r break end
            end
        end
        if not pick then break end
        used[pick] = true
        if not (have[tostring(pick.gives)] or planned[tostring(pick.gives)]) then made_new = made_new + 1 end
        planned[tostring(pick.gives)] = true
        order[#order + 1] = pick
    end
    if #order == 0 then return nil end
    local mix = spec.full == false and type(spec.from) == "string" and not spec.from:find("[*:]") and spec.from or nil
    local out = {}
    for _, r in ipairs(order) do
        for _, k in ipairs(r.of) do out[#out + 1] = "click puzzle:found:" .. tostring(k) end
        if mix then out[#out + 1] = "click puzzle:" .. mix end
        out[#out + 1] = "wait 100"
    end
    return out
end

-- ── the shelf and the input places ──────────────────────────────────────────
local function shelf_parts(p, st, out)
    if not st.spec.show_shelf then return end
    local sh = type(st.spec.shelf) == "table" and st.spec.shelf or {}
    local size = tonumber(sh.size) or 56
    local gap = tonumber(sh.gap) or 8
    local per_row = math.max(1, math.floor(tonumber(sh.per_row) or 8))
    local x0 = tonumber(sh.x or sh[1]) or 40
    local y0 = tonumber(sh.y or sh[2]) or ((R.area and R.area.h or 520) - size - 60)
    for i, kind in ipairs(shelf_kinds(st)) do
        local s = piece_of(st, kind)
        local k = i - 1
        local part = { id = "found:" .. kind, x = x0 + (k % per_row) * (size + gap),
            y = y0 + math.floor(k / per_row) * (size + gap), w = size, h = size, kind = kind }
        for f, v in pairs(s) do if f ~= "id" and f ~= "kind" then part[f] = v end end
        part.color = part.color or "brass"
        part.act = function(pp) take_copy(pp, st, kind) end
        out[#out + 1] = part
    end
end

K.base_hook("combine", {
    parts = function(p, m, out)
        local c = C(p)
        if not c then return end
        for _, st in ipairs(c.list) do shelf_parts(p, st, out) end
    end,
    dress = function(p, m, out)
        local c = C(p)
        if not c or not p.by_id or next(p.by_id) == nil then return end
        local inputs = {}
        for _, st in ipairs(c.list) do
            if st.spec.click_out then
                for _, place in ipairs(inputs_of(p, st)) do inputs[place] = true end
            end
        end
        for _, part in ipairs(out) do
            if part.piece and part.pos and inputs[part.pos] and part.act == nil and not part.in_hand then
                local id = part.id
                part.act = function(pp) K.send_back(pp, id) end
            end
        end
    end,
    reset = function(p, m)
        local c = C(p)
        if not c then return end
        for _, st in ipairs(c.list) do
            st.made, st.tries, st.misses = 0, 0, 0
            if st.spec.keep == "none" then st.found, st.has = {}, {} end
        end
    end,
})

-- ── goals ───────────────────────────────────────────────────────────────────
local function state_of(p, of)
    local c = C(p)
    if not c then return nil end
    if of ~= nil then return c.by[tostring(of)] end
    return c.list[1]
end

K.register("goal", "found", {
    schema = {
        { id = "of", type = "text", group = "goal", label = "Combination (its name)",
            help = "The `combine` effect's name; none: the first." },
        { id = "kinds", type = "list", group = "goal", label = "Kinds found",
            help = "Every kind listed has been made." },
        { id = "count", type = "int", min = 1, group = "goal", label = "How many found",
            help = "At least this many kinds have been made." },
    },
    check = function(p, spec)
        local st = state_of(p, spec.of)
        if not st then return false, 0 end
        local kinds = as_list(spec.kinds)
        local n, total = 0, 0
        for _, k in ipairs(kinds) do
            total = total + 1
            if st.has[tostring(k)] then n = n + 1 end
        end
        if spec.count then
            total = total + spec.count
            n = n + math.min(spec.count, #st.found)
        end
        if total == 0 then return false, 0 end
        return n == total, n / total
    end,
    count = function(p, spec)
        local st = state_of(p, spec.of)
        local n = 0
        if st then
            for _, k in ipairs(as_list(spec.kinds)) do if st.has[tostring(k)] then n = n + 1 end end
            if spec.count then n = n + math.min(spec.count, #st.found) end
        end
        return n, #as_list(spec.kinds) + (spec.count or 0)
    end,
})

K.register("goal", "combinations", {
    schema = {
        { id = "of", type = "text", group = "goal", label = "Combination (its name)",
            help = "The `combine` effect's name; none: the first." },
        { id = "count", type = "choice", choices = { "made", "tries", "misses" }, default = "made", group = "goal",
            label = "Counted", help = "made: results given; tries: every putting together; misses: those that gave nothing." },
        { id = "at_least", type = "int", min = 0, group = "goal", label = "At least", help = "The count must be at least this." },
        { id = "at_most", type = "int", min = 0, group = "goal", label = "At most", help = "The count must be at most this." },
    },
    check = function(p, spec)
        local st = state_of(p, spec.of)
        if not st then return false, 0 end
        local n = st[spec.count or "made"] or 0
        local ok = (spec.at_least == nil or n >= spec.at_least) and (spec.at_most == nil or n <= spec.at_most)
        local share = ok and 1 or ((spec.at_least and spec.at_least > 0) and math.min(1, n / spec.at_least) or 0)
        return ok, share
    end,
})

-- ── the preset `combine` ────────────────────────────────────────────────────
-- Input slots in a row, the effect over them (its options passed on as they are), and the goal `found` over the
-- kinds wanted; a Mix part (`mix`) puts the slots together on a press instead of as they fill; `output` adds an
-- output place the result is made in.
local PASSED = { "table", "kinds", "start", "ordered", "consume", "miss", "miss_text", "keep", "var", "shelf",
    "shelf_to", "click_out", "show_shelf" }

local PRESET_SCHEMA = {
    { id = "slots", type = "int", default = 2, min = 1, max = 8, group = "Combine", label = "Input slots",
        help = "How many pieces are put together at once." },
    { id = "slot_size", type = "int", default = 70, min = 20, group = "Combine", label = "A slot's size", help = "Each slot's size." },
    { id = "y", type = "int", default = 150, group = "Combine", label = "The slots' row (top)", help = "The top of the row of slots." },
    { id = "mix", type = "bool", default = false, group = "Combine", label = "A Mix part",
        help = "False: put together as soon as every slot holds a piece. True: put together when the Mix part is pressed, with what the slots hold." },
    { id = "mix_label", type = "text", group = "Combine", label = "The Mix part's label", help = "The Mix part's label." },
    { id = "least", type = "int", default = 2, min = 1, group = "Combine", label = "Fewest pieces (with Mix)", help = "With a Mix part, the fewest pieces in the slots that Mix will put together." },
    { id = "output", type = "bool", default = false, group = "Combine", label = "An output place",
        help = "The result is made as a piece in a place of its own (out:1), beside going on the shelf." },
    { id = "want", type = "list", group = "Goal", label = "Kinds to make",
        help = "The puzzle is solved once every kind listed has been made." },
    { id = "count", type = "int", min = 1, group = "Goal", label = "Or how many kinds to make",
        help = "Solved once this many kinds have been made (with want: both)." },
    { id = "goals", type = "list", group = "Goal", label = "Goals in place of the preset's",
        help = "Any goals (as the rules' goals, `found` and `combinations` among them) instead of want and count." },
    { id = "lose", type = "list", group = "Goal", label = "Losing (tries, moves, errors, time_ms, outcome)", help = "When the puzzle is lost (after so many tries, moves, errors or ms, or when a condition holds) and the outcome then; without an outcome it resets." },
}
for _, o in ipairs(SCHEMA) do
    for _, k in ipairs(PASSED) do
        if k == o.id then PRESET_SCHEMA[#PRESET_SCHEMA + 1] = o end
    end
end

K.preset("combine", {
    about = "Pieces put together in slots give new kinds by a combination table; each kind made is kept on a shelf to be used again.",
    player = "Takes kinds from the shelf into the slots (and presses Mix where there is one) until the kinds wanted are made.",
    examples = { "elements combined into new ones", "potions brewed from ingredients", "an alloy made from metals",
        "clues joined into a deduction", "a recipe found by trying pairs" },
    start = { table = { { of = { "fire", "water" }, gives = "steam" } }, start = { "fire", "water" }, want = { "steam" } },
    schema = PRESET_SCHEMA,
    expand = function(o)
        local W = (R.area and R.area.w) or 800
        local n, size = o.slots, o.slot_size
        local x = math.floor((W - (n * size + (n - 1) * 16)) / 2)
        local m = { structures = { { kind = "slots", id = "inputs", count = n, x = x, y = o.y, w = size, h = size, gap = 16 } },
            parts = {}, takes = {}, lose = o.lose }
        local fx = { kind = "combine", inputs = "slot:*" }
        for _, k in ipairs(PASSED) do fx[k] = o[k] end
        if o.output then
            m.structures[#m.structures + 1] = { kind = "slots", id = "output", prefix = "out", count = 1,
                x = math.floor((W - size) / 2), y = o.y + size + 40, w = size, h = size }
            fx.output = "out:1"
        end
        if o.mix then
            local texts = type(R.manifest.texts) == "table" and R.manifest.texts or {}
            m.parts[#m.parts + 1] = { id = "mix", x = x + n * (size + 16), y = o.y + math.floor((size - 40) / 2), w = 90, h = 40,
                look_kind = "button_face", label = o.mix_label or texts.mix or "Mix" }
            m.takes[#m.takes + 1] = { take = "press", parts = "mix" }
            fx.full, fx.on, fx.from, fx.least = false, { "press" }, "mix", o.least
        end
        m.effects = { fx }
        if type(o.goals) == "table" then
            m.goals = o.goals
        else
            m.goals = { { kind = "found", kinds = o.want, count = o.count } }
        end
        return m
    end,
})

-- What a maker's own Lua finds: the kinds found so far (a list, in the order found).
function K.found(p, of)
    local st = state_of(p, of)
    local out = {}
    for i, k in ipairs(st and st.found or {}) do out[i] = k end
    return out
end
end
