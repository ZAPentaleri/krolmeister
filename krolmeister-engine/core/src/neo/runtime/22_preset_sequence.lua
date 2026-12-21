-- Part of the Krolmeister Project (2019-2026).
-- ── presets: order and sequence ──────────────────────────────────────────────
-- The stock `sequence` widened (rolling and any-order checks, several answers, order slots with partial-right marks,
-- controls set to states, a floor of stones, chords, step and whole time limits, a score, layers printed in order, a
-- Show part, losing), `simon` (a growing sequence played back) and `rhythm` (presses on the beat, pads or dance
-- steps on a grid). All three expand into the base: parts with takes, a `sequence` goal, a `show` runner, `lose`.
do
local K = R.kit

local TEXTS = {
    show = "Show",
    play = "Play",
    score = "Score: {score}",
    round = "{round} / {length}",
    missed = "Too many beats missed.",
    right_places = "{n} in the right place",
    stage = "Stage {stage} / {stages}",
    play_back = "Play back",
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

local function list_of(v)
    if v == nil then return {} end
    if type(v) == "table" then return v end
    return { v }
end

local function id_of(b) return type(b) == "table" and tostring(b.id or b.label or "") or tostring(b) end
local function label_of(b) return type(b) == "table" and (b.label or b.id) or tostring(b) end

-- The fields of a button given as a table that its part takes over.
local PART_FIELDS = { "picture", "frame", "warp", "shape", "press", "release_ms", "sounds", "looks", "pressed_look", "layer",
    "kind", "groups", "x", "y", "w", "h", "size", "text_color" }

-- ── a round pad's look ──────────────────────────────────────────────────────
-- A disc of the part's color, bright while lit or pressed, its label under it.
K.register("look", "pad_round", {
    draw = function(p, part, look, on, x, y, w, h)
        local color = look.color or "steel"
        local bright = on.lit or on.pressed
        local r = math.max(4, math.min(w, h) / 2 - 4)
        neo.draw.circle(x + w / 2, y + h / 2, r, bright and R.shade(color, 1.6) or R.shade(color, 0.6), true)
        neo.draw.circle(x + w / 2, y + h / 2, r, on.wrong and R.theme.danger or (on.correct and R.theme.success or R.theme.scene_text), false)
        if look.label and look.label ~= "" then
            neo.draw.text(tostring(look.label), x, y + h + 4, w, 20, R.theme.text_small, look.text_color or R.theme.scene_text, 0, false)
        end
    end,
})

-- ── the print laid in order and the time bar ───────────────────────────────
-- A print layer (`print_step` N): the Nth step placed, its button's `print` picture, else its color; nothing before.
K.register("look", "sequence_print", {
    draw = function(p, part, look, on, x, y, w, h)
        local s = p.state.seq
        local tok = s and s.placed[part.print_step or 0]
        if not tok then return end
        local o = p.state.o or p.def
        local btn
        for _, b in ipairs(type(o.buttons) == "table" and o.buttons or {}) do
            if (type(b) == "table" and tostring(b.id or b.label or "") or tostring(b)) == tok then btn = b end
        end
        local pic = type(btn) == "table" and btn.print
        if not (pic and neo.draw.picture(pic, x, y, w, h, {})) then
            neo.draw.fill(x, y, w, h, (type(btn) == "table" and btn.color) or tok)
        end
    end,
})

-- The whole order's time left (`time_ms`), shown while it runs.
K.register("look", "sequence_timebar", {
    draw = function(p, part, look, on, x, y, w, h)
        local s = p.state.seq
        if not (s and s.timing == true and not neo.relaxed()) then return end
        local share = math.max(0, 1 - (p.clock - s.began) / math.max(1, part.time_ms or 1))
        neo.draw.fill(x, y, w, h, R.theme.veil)
        neo.draw.fill(x, y, math.floor(w * share), h, look.color or (share > 0.25 and R.theme.veil_text or R.theme.danger))
    end,
})

-- A row of round pads, centered across the puzzle at height y (the middle when none is given).
local function pad_row(list, prefix, y, size_max, takes)
    local a = R.area
    local n = #list
    local bw = math.min(size_max or 110, math.floor((a.w - 60) / math.max(1, n)) - 12)
    local total = n * bw + (n - 1) * 12
    local x0, y0 = math.floor((a.w - total) / 2), y or (math.floor(a.h / 2) - bw / 2)
    local out = {}
    for i, b in ipairs(list) do
        local id = id_of(b)
        local t = { id = prefix .. ":" .. id, x = x0 + (i - 1) * (bw + 12), y = y0, w = bw, h = bw, label = label_of(b),
            color = type(b) == "table" and b.color or id, look_kind = "pad_round", takes = takes }
        if type(b) == "table" then
            for _, f in ipairs(PART_FIELDS) do if b[f] ~= nil then t[f] = b[f] end end
        end
        out[#out + 1] = t
    end
    return out, bw
end

-- ── sequence, widened ───────────────────────────────────────────────────────
-- Every step the player takes is raised as the event `sequence_step` ({ value = the step }) and judged by a
-- `sequence` goal over those values. A step is a button's id; a control's "ID=VALUE"; a stone's label (else
-- "R:C"); a chord's ids sorted and joined by "+".
K.add_event("sequence_step")
K.add_event("sequence_full")
K.add_event("sequence_stage")

local function wrong_mode(o)
    local w = o.on_wrong_press or "restart"
    if w == "restart" or w == "flash" or w == "fail" then return w end
    return "restart"
end

local function chord_of(ids)
    local t = {}
    for _, x in ipairs(ids) do t[#t + 1] = tostring(x) end
    table.sort(t)
    return table.concat(t, "+")
end

-- A step as written in `steps` or an answer, made the same form as the steps the player takes. A step with a range
-- is a table { step = ..., min_ms, max_ms, part, name, min, max, value, when }.
local function step_token(s, o)
    if type(s) == "table" and s.step ~= nil then return step_token(s.step, o) end
    if type(s) == "table" then return chord_of(s) end
    s = tostring(s)
    if o.floor then s = s:gsub("^cell:", "") end
    if o.chords and s:find("+", 1, true) then
        local ids = {}
        for x in s:gmatch("[^+]+") do ids[#ids + 1] = x end
        return chord_of(ids)
    end
    return s
end

-- The whole order: `steps`, or with `stages` every stage's steps in turn.
local function stage_steps(o, k)
    local st = o.stages[k]
    return list_of(type(st) == "table" and (st.steps or st) or st)
end

local function order_of(o)
    if type(o.stages) ~= "table" or #o.stages == 0 then return o.steps end
    local out = {}
    for k = 1, #o.stages do
        for _, x in ipairs(stage_steps(o, k)) do out[#out + 1] = x end
    end
    return out
end

-- Where each stage ends in the whole order (a count of steps).
local function stage_ends(o)
    local out, n = {}, 0
    for k = 1, #(type(o.stages) == "table" and o.stages or {}) do
        n = n + #stage_steps(o, k)
        out[k] = n
    end
    return out
end

local function tokens_of(steps, o, length)
    local out = {}
    for i, s in ipairs(list_of(steps)) do
        if length and i > length then break end
        out[#out + 1] = step_token(s, o)
    end
    return out
end

-- The part a step shows on in a demonstration (a chord: every key of it).
local function shown_parts(tok, o)
    if o.floor then
        local labels = o.floor.labels
        if labels then
            local cols = o.floor.cols or 3
            for i, l in ipairs(labels) do
                if tostring(l) == tok then return "cell:" .. (math.floor((i - 1) / cols) + 1) .. ":" .. ((i - 1) % cols + 1) end
            end
        end
        return "cell:" .. tok
    end
    local id, v = tok:match("^([^=]+)=(.*)$")
    if id and o.controls then return "control:" .. id end
    if o.chords and tok:find("+", 1, true) then
        local ids = {}
        for x in tok:gmatch("[^+]+") do ids[#ids + 1] = "button:" .. x end
        return ids
    end
    return "button:" .. tok
end

local SEQUENCE_SCHEMA = {
    -- (Today's options, where the preset does not list them already.)
    { id = "buttons", type = "list", group = "sequence", label = "Buttons", help = "The buttons: colors, or pieces with an id and part fields (and their own needs or when)." },
    { id = "steps", type = "answer", group = "sequence", label = "Steps, in order", help = "The order to take: buttons' ids, a control's ID=VALUE, a stone's label or R:C, a chord as a list; a step may be a table with a range ({ step, min_ms, max_ms, part, min, max, when })." },
    { id = "show", type = "bool", group = "sequence", label = "Show the order first", help = "The order is shown (a demonstration) as the puzzle opens and after each wrong try." },
    { id = "show_ms", type = "int", min = 1, group = "sequence", label = "Show: time a step (ms)", by_level = true, help = "How long each step is shown in the demonstration." },
    { id = "time_ms", type = "int", min = 0, group = "sequence", label = "Time for the whole order (ms)", by_level = true, help = "The whole order must be taken within so long from the end of the demonstration." },
    { id = "late_text", type = "text", group = "sequence", label = "Said when too late", help = "What is said when a step or the order comes too late." },
    { id = "on_wrong_press", type = "choice", choices = { "restart", "flash", "fail" }, group = "sequence",
        label = "On a wrong step", help = "restart: said wrong, and shown or begun again; flash: the parts flash; fail: the puzzle is left." },
    { id = "tolerance", type = "int", min = 0, group = "sequence", label = "Wrong steps let pass", by_level = true, help = "How many wrong steps are let pass before one counts." },
    { id = "length", type = "int", min = 1, group = "sequence", label = "Steps asked (the first n)", by_level = true, help = "Only so many of the first steps are asked for." },
    -- (The widened options.)
    { id = "mode", type = "choice", choices = { "strict", "rolling", "any_order" }, default = "strict", group = "check",
        label = "Order checked as", help = "strict: the next step must fit; rolling: the last steps taken must be the order, nothing is wrong; any_order: the steps in any order." },
    { id = "answers", type = "list", group = "answers", label = "More orders ({ id, steps, light, outcome })", help = "Other orders, each found beside the main one with its own outcome." },
    { id = "answers_needed", type = "int", min = 0, group = "answers", label = "Orders found to solve (0: all)", help = "So many orders found solve the puzzle (0: every one when there are no steps; with steps, the answers are extras)." },
    { id = "slots", type = "bool", group = "slots", label = "Steps placed into order slots, judged when full", help = "Each step fills the next slot part; when all are full, the order is judged." },
    { id = "partial", type = "choice", choices = { "places", "count", "none" }, default = "places", group = "slots",
        label = "After a wrong order: right places marked, or a count", help = "After a wrong order: places (each slot shown right or wrong), count (the part partial holds how many are right), none." },
    { id = "controls", type = "list", group = "controls", label = "Controls ({ id, take = toggle|cycle, values })", help = "Switches and dials whose changes are steps: { id, take = toggle or cycle, values, label, color, x, y, w, h }." },
    { id = "floor", type = "grid", group = "floor", label = "Floor of stones ({ rows, cols, cell_size, x, y, labels, start })", help = "A grid of stones stepped on: { rows, cols, cell_size, gap, x, y, labels, start, walls, holes, mask }." },
    { id = "adjacent", type = "choice", choices = { "none", "4", "8" }, default = "none", group = "floor",
        label = "Only stones beside the last", help = "4 or 8: only a stone beside the last one stepped on is taken; none: any stone." },
    { id = "chords", type = "bool", group = "chords", label = "Keys held together, then Play", help = "Keys stay down when clicked, and the Play part takes the keys down as one step." },
    { id = "play_label", type = "text", group = "chords", label = "Play part's label", help = "The Play part's label (chords)." },
    { id = "step_ms", type = "int", min = 0, group = "time", label = "Time a step (ms)", by_level = true, help = "A step slower than this after the last one is wrong." },
    { id = "score", type = "bool", group = "score", label = "Score shown (right steps)", help = "The part score holds the right steps taken." },
    { id = "print", type = "list", group = "print", label = "Print box ({ x, y, w, h }): buttons' `print` laid in order", help = "A box where each step's button's print (a picture, else its color) is laid on in order." },
    { id = "show_button", type = "bool", group = "show", label = "A Show part plays the order again", help = "A Show part plays the demonstration again." },
    { id = "show_label", type = "text", group = "show", label = "Show part's label", help = "The Show part's label." },
    { id = "lose", type = "list", group = "losing", label = "Losing ({ tries, errors, moves, time_ms, outcome })", help = "When the puzzle is lost (after so many tries, moves, errors or ms, or when a condition holds) and the outcome then; without an outcome it resets." },
    { id = "needs", type = "text", group = "gates", label = "Every button needs held (item:ID, tool:KIND, or a part)",
        help = "What must be held for a button to take a press; a button's own `needs` or `when` (a condition) gates it alone." },
    { id = "stages", type = "list", group = "stages", label = "Stages in turn ({ steps, light, outcome })",
        help = "Orders played one after another; a wrong step begins the stage again (or the first, with stage_wrong). Each stage done lights its `light` and runs its `outcome`." },
    { id = "stage_wrong", type = "choice", choices = { "stage", "first" }, default = "stage", group = "stages",
        label = "A wrong step begins again", help = "stage: the stage it is in; first: the first stage." },
    { id = "stage_shown", type = "bool", default = true, group = "stages", label = "Stage shown (part `stage`)", help = "The part stage holds and shows the stage reached." },
    { id = "goals", type = "list", group = "rules", label = "Goals in place of one order",
        help = "With no `steps`: rules the steps must meet (as the rules' goals), judged when the slots are full (with slots) or as they change. Each slot part holds the step placed there as its value." },
    { id = "slot_count", type = "int", min = 1, group = "rules", label = "Slots (with goals and no steps)", help = "How many slots, when goals stand in place of the steps." },
    { id = "check", type = "text", group = "rules", label = "Judged (with goals; default on:sequence_full with slots, else every_change)", help = "When the goals are judged: on:sequence_full (as the last slot fills, with slots), every_change, try, or on:EVENT." },
    { id = "playback", type = "bool", group = "playback", label = "A part plays back the steps as set",
        help = "The part `playback` plays the steps taken so far (or the slots' last order) back in turn, each button lit and sounding its `note`." },
    { id = "playback_label", type = "text", group = "playback", label = "Playback part's label", help = "The Playback part's label." },
    { id = "playback_ms", type = "int", min = 1, default = 500, group = "playback", label = "Playback: time a step (ms)", help = "The time between steps as they are played back." },
}

-- A step's range: the time since the step before (or since the order began), a part's value, a condition.
local function in_range(p, s, e, part)
    if type(e) ~= "table" then return true end
    local since = p.clock - (s.last_step or s.began or p.clock)
    if e.min_ms and since < e.min_ms then return false end
    if e.max_ms and since > e.max_ms then return false end
    if e.part then
        local raw = K.get(p, e.part, e.name or "value")
        local v = tonumber(raw)
        if (e.min and not (v and v >= e.min)) or (e.max and not (v and v <= e.max)) then return false end
        if e.value ~= nil and tostring(raw) ~= tostring(e.value) then return false end
    end
    if e.when ~= nil and not K.holds(p, e.when, part) then return false end
    return true
end

local function has_needs(o)
    if o.needs ~= nil and o.needs ~= "" then return true end
    for _, b in ipairs(list_of(o.buttons)) do
        if type(b) == "table" and (b.needs ~= nil or b.when ~= nil) then return true end
    end
    return false
end

local function has_ranges(o)
    for _, x in ipairs(list_of(order_of(o))) do
        if type(x) == "table" and x.step ~= nil then return true end
    end
    return false
end

local function sequence_takes_over(o)
    if o.mode ~= nil and o.mode ~= "strict" then return true end
    if o.adjacent ~= nil and o.adjacent ~= "none" then return true end
    if has_needs(o) or has_ranges(o) then return true end
    if type(o.goals) == "table" and o.steps == nil then return true end
    for _, k in ipairs({ "answers", "slots", "controls", "floor", "chords", "step_ms", "score", "print", "show_button", "lose",
        "stages", "playback" }) do
        local v = o[k]
        if v ~= nil and v ~= false and v ~= 0 then return true end
    end
    return false
end

-- A button's own fields by id (its color, label and print).
local function button_by_id(o, id)
    for _, b in ipairs(list_of(o.buttons)) do
        if id_of(b) == id then return b end
    end
    return nil
end

local function sequence_expand(o)
    local a = R.area
    local tokens = tokens_of(order_of(o), o, o.length)
    local m = { parts = {}, takes = {}, structures = {}, runners = {} }
    local buttons = list_of(o.buttons)
    local controls = list_of(o.controls)
    local y_mid
    if #buttons > 0 then
        local parts = pad_row(buttons, "button", nil, 110, nil)
        local gated = has_needs(o)
        for i, t in ipairs(parts) do
            if o.chords then t.press = "sticky" end
            if gated then
                local b = type(buttons[i]) == "table" and buttons[i] or {}
                t.takes = { { take = "press", needs = b.needs or o.needs, when = b.when } }
            end
            m.parts[#m.parts + 1] = t
        end
        y_mid = parts[1].y
        if not gated then m.takes[#m.takes + 1] = { take = "press", parts = "button:*" } end
    end
    if #controls > 0 then
        local y = y_mid and (y_mid + 150) or nil
        local parts = pad_row(controls, "control", y, 90, nil)
        for i, t in ipairs(parts) do
            local c = controls[i]
            local values = type(c) == "table" and c.values or { "off", "on" }
            t.look_kind, t.color = nil, type(c) == "table" and c.color or "steel"
            t.value, t.allowed, t.show = values[1], values, "value"
            local take = type(c) == "table" and c.take or "toggle"
            if take == "cycle" then
                t.takes = { { take = "cycle", values = values } }
            else
                t.takes = { { take = "toggle", states = { values[1], values[2] }, show = "lit" } }
            end
            m.parts[#m.parts + 1] = t
        end
    end
    if o.floor then
        local f = o.floor
        local g = { kind = "grid", id = "floor", rows = f.rows or 3, cols = f.cols or 3, cell_size = f.cell_size or 80,
            gap = f.gap, x = f.x, y = f.y, walls = f.walls, holes = f.holes, mask = f.mask }
        m.structures[#m.structures + 1] = g
        m.layout = m.layout or {}
        if type(f.labels) == "table" then
            for i, l in ipairs(f.labels) do
                local r, c = math.floor((i - 1) / g.cols) + 1, (i - 1) % g.cols + 1
                m.layout["cell:" .. r .. ":" .. c] = { label = tostring(l) }
            end
        end
        m.takes[#m.takes + 1] = { take = "press", parts = "cell:*" }
    end
    if o.chords then
        m.parts[#m.parts + 1] = { id = "play", x = math.floor(a.w / 2) - 60, y = a.h - 96, w = 120, h = 34,
            label = o.play_label or text("play"), look_kind = "button_face", takes = { "press" } }
    end
    local n_slots = o.slots and (#tokens > 0 and #tokens or (o.slot_count or 0)) or 0
    if n_slots > 0 then
        local sw = math.min(70, math.floor((a.w - 60) / n_slots) - 8)
        local total = n_slots * sw + (n_slots - 1) * 8
        for i = 1, n_slots do
            m.parts[#m.parts + 1] = { id = "slot:" .. i, x = math.floor((a.w - total) / 2) + (i - 1) * (sw + 8), y = 100,
                w = sw, h = sw, color = "slate", label = "" }
        end
    end
    if type(o.print) == "table" then
        local b = o.print
        local x, y, w, h = b.x or b[1] or math.floor(a.w / 2) - 100, b.y or b[2] or 90, b.w or b[3] or 200, b.h or b[4] or 140
        m.parts[#m.parts + 1] = { id = "print", x = x, y = y, w = w, h = h, color = b.color or { 230, 225, 210 } }
        -- (Each step laid on the print in turn: the button's `print` picture, else its color, a little inside the last.)
        for i = 1, math.max(1, #tokens) do
            local n = i
            m.parts[#m.parts + 1] = { id = "print:" .. n, x = x + 4 * n, y = y + 4 * n, w = w - 8 * n, h = h - 8 * n,
                look_kind = "sequence_print", print_step = n }
        end
    end
    if o.slots and o.partial == "count" then
        m.parts[#m.parts + 1] = { id = "partial", x = 20, y = 56, w = 200, h = 26, value = 0, label = "" }
    end
    if o.score then
        m.parts[#m.parts + 1] = { id = "score", x = a.w - 200, y = 56, w = 180, h = 26, value = 0, label = text("score", { score = 0 }) }
    end
    if o.time_ms and o.time_ms > 0 then
        m.parts[#m.parts + 1] = { id = "timebar", x = 60, y = a.h - 60, w = a.w - 120, h = 14,
            look_kind = "sequence_timebar", time_ms = o.time_ms }
    end
    -- The demonstration: a show runner, again after a wrong try (unless the order is not shown), and on Show.
    local shown = {}
    for _, tok in ipairs(tokens) do shown[#shown + 1] = { part = shown_parts(tok, o) } end
    local start_on = {}
    if o.show ~= false and wrong_mode(o) ~= "fail" then start_on[#start_on + 1] = { event = "wrong" } end
    if o.show_button then
        start_on[#start_on + 1] = { event = "press", part = "show" }
        m.parts[#m.parts + 1] = { id = "show", x = 20, y = a.h - 96, w = 120, h = 34, label = o.show_label or text("show"),
            look_kind = "button_face", takes = { "press" } }
    end
    local staged = type(o.stages) == "table" and #o.stages > 0
    if staged then
        if o.show ~= false or o.show_button then
            for k = 1, #o.stages do
                local steps = {}
                for _, tok in ipairs(tokens_of(stage_steps(o, k), o)) do steps[#steps + 1] = { part = shown_parts(tok, o) } end
                m.runners[#m.runners + 1] = { kind = "show", id = "show:" .. k, steps = steps, step_ms = o.show_ms or 700,
                    start = "never" }
            end
        end
        if o.stage_shown ~= false then
            m.parts[#m.parts + 1] = { id = "stage", x = 20, y = 56, w = 180, h = 26, value = 1,
                label = text("stage", { stage = 1, stages = #o.stages }) }
        end
    elseif #tokens > 0 and (o.show ~= false or o.show_button) then
        m.runners[#m.runners + 1] = { kind = "show", id = "show", steps = shown, step_ms = o.show_ms or 700,
            start = o.show == false and "never" or "open", start_on = #start_on > 0 and start_on or nil }
    end
    if o.playback then
        local notes = {}
        for _, b in ipairs(buttons) do
            if type(b) == "table" and b.note then notes["button:" .. id_of(b)] = b.note end
        end
        m.parts[#m.parts + 1] = { id = "playback", x = a.w - 160, y = a.h - 96, w = 140, h = 34,
            label = o.playback_label or text("play_back"), look_kind = "button_face", takes = { "press" }, values = { played = "" } }
        m.runners[#m.runners + 1] = { kind = "show", id = "playback", start = "event", start_on = { event = "press", part = "playback" },
            step_ms = o.playback_ms or 500, play = { list = { part = "playback", name = "played" }, sounds = notes } }
    end
    -- The goal: the main order (it solves), and more orders as answers.
    local function goal(list)
        return { kind = "sequence", list = list, event = "sequence_step", match = "data", mode = o.mode or "strict",
            on_wrong = wrong_mode(o), tolerance = o.tolerance }
    end
    if #tokens > 0 then m.goals = { goal(tokens) }
    elseif type(o.goals) == "table" then m.goals = o.goals end
    if type(o.answers) == "table" and #o.answers > 0 then
        m.answers = {}
        for i, ans in ipairs(o.answers) do
            m.answers[#m.answers + 1] = { id = ans.id or tostring(i), goals = { goal(tokens_of(ans.steps, o)) },
                outcome = ans.outcome or "none", light = ans.light, steps = ans.steps }
        end
    end
    if type(o.goals) == "table" and #tokens == 0 then
        m.check = o.check or (n_slots > 0 and "on:sequence_full" or "every_change")
    else
        m.check = o.slots and "full" or "every_change"
    end
    m.lose = o.lose
    return m
end

-- The sequence goals' event logs.
local function sequence_goals(p)
    local out = {}
    for _, g in ipairs(type(p.make.goals) == "table" and p.make.goals or {}) do out[#out + 1] = g end
    for _, a in ipairs(type(p.make.answers) == "table" and p.make.answers or {}) do
        for _, g in ipairs(a.goals or {}) do out[#out + 1] = g end
    end
    return out
end

local function main_log(p)
    local g = type(p.make.goals) == "table" and p.make.goals[1]
    if not g then return {} end
    return K.goal_state(p, g).log or {}
end

local function clear_logs(p)
    for _, g in ipairs(sequence_goals(p)) do
        local st = K.goal_state(p, g)
        st.log, st.forgiven = {}, 0
    end
end

-- A step outside the range its place in the order asks for is marked so that it fits no step (a wrong step).
local function ranged(p, part, token)
    local o, s = p.state.o, p.state.seq
    if not s.ranges then return token end
    local raw = list_of(order_of(o))
    if (o.mode or "strict") == "any_order" then
        local any = false
        for i, x in ipairs(raw) do
            if (not o.length or i <= o.length) and step_token(x, o) == token then
                if type(x) ~= "table" or x.step == nil or in_range(p, s, x, part) then return token end
                any = true
            end
        end
        return any and (token .. "\0out") or token
    end
    local x = raw[#main_log(p) + 1]
    if type(x) == "table" and x.step ~= nil and step_token(x, o) == token and not in_range(p, s, x, part) then
        return token .. "\0out"
    end
    return token
end

local function take_step(p, part, token)
    local s = p.state.seq
    token = ranged(p, part, token)
    s.last_step = p.clock
    s.in_step = true
    K.emit(p, "sequence_step", part, { value = token })
    s.in_step, s.wrong_now = nil, nil
end

-- A step's token without the mark a step out of its range carries.
local function plain(tok)
    tok = tostring(tok)
    local cut = tok:find("\0", 1, true)
    if cut then tok = tok:sub(1, cut - 1) end
    return tok
end

local function is_staged(o) return type(o.stages) == "table" and #o.stages > 0 end
local function goals_mode(o) return type(o.goals) == "table" and #tokens_of(order_of(o), o, o.length) == 0 end
local function slot_total(o)
    local n = #tokens_of(order_of(o), o, o.length)
    if n == 0 then n = o.slot_count or 0 end
    return o.slots and n or 0
end

-- Whether a demonstration plays (with stages: the stage's own).
local function showing(p)
    if not K.runner_running then return false end
    local s = p.state.seq
    return K.runner_running(p, "show") or (s and s.stage and K.runner_running(p, "show:" .. s.stage)) or false
end

local function is_show(name) return name == "show" or (type(name) == "string" and name:match("^show:%d+$") ~= nil) end

-- With stages: the stages done so far stand after a wrong step (unless a wrong step begins at the first stage).
local function stage_prefix(p)
    local o, s = p.state.o, p.state.seq
    local ends = stage_ends(o)
    local n = (o.stage_wrong == "first") and 0 or (ends[(s.stage or 1) - 1] or 0)
    local tokens = tokens_of(order_of(o), o, o.length)
    local out = {}
    for i = 1, n do out[i] = tokens[i] end
    return out, tokens
end

local function restore_stage(p, item)
    local o, s = p.state.o, p.state.seq
    if not is_staged(o) then return end
    local g = type(p.make.goals) == "table" and p.make.goals[1]
    if not g then return end
    local log, tokens = stage_prefix(p)
    if item ~= nil and tokens[#log + 1] == item then log[#log + 1] = item end
    K.goal_state(p, g).log = log
    s.last_log, s.placed = copy(log), copy(log)
end

local function show_stage(p)
    local o, s = p.state.o, p.state.seq
    if is_staged(o) and K.runner_start then K.runner_start(p, "show:" .. s.stage) end
end

local function sequence_enter(p)
    p.state.o = K.with_defaults(K.presets.sequence and K.presets.sequence.schema or SEQUENCE_SCHEMA, p.def)
    local o = p.state.o
    local s = { placed = {}, marks = {}, right = 0, misses = 0, began = p.clock, timing = o.show == false,
        last_stone = nil, last_log = {}, ranges = has_ranges(o), stage = 1, own = {} }
    p.state.seq = s
    local by_goals = goals_mode(o)
    local n_slots = slot_total(o)
    local f = o.floor
    local labels = f and type(f.labels) == "table" and f.labels or nil
    local start = f and f.start
    K.on(p, "press", function(pp, _, id)
        local s = pp.state.seq
        if not id then return end
        if id:match("^button:") then
            if not o.chords then take_step(pp, id, id:sub(8)) end
        elseif id == "play" then
            local down = {}
            for _, b in ipairs(list_of(o.buttons)) do
                local bid = "button:" .. id_of(b)
                if pp.is_down(bid) then down[#down + 1] = id_of(b) end
            end
            if #down == 0 then return end
            for _, x in ipairs(down) do pp.release("button:" .. x) end
            take_step(pp, id, chord_of(down))
        elseif id:match("^cell:") then
            local rc = id:sub(6)
            local ok = true
            if s.last_stone and o.adjacent and o.adjacent ~= "none" then
                ok = false
                for _, n in ipairs(K.neighbors(pp, s.last_stone, o.adjacent)) do if n == id then ok = true end end
            elseif not s.last_stone and start and start ~= "any" then
                ok = false
                for _, sel in ipairs(list_of(start)) do
                    if K.matches(pp, (tostring(sel):match("^%d+:%d+$") and ("cell:" .. sel) or sel), id) then ok = true end
                end
            end
            if not ok then
                pp.release(id)
                return
            end
            s.last_stone = id
            local tok = rc
            if labels then
                local r, c = rc:match("^(%d+):(%d+)$")
                local l = r and labels[(tonumber(r) - 1) * (f.cols or 3) + tonumber(c)]
                if l ~= nil then tok = tostring(l) end
            end
            take_step(pp, id, tok)
        end
    end)
    -- (A control's change is a step only when the state it reaches is one an order names.)
    local named = {}
    for _, tok in ipairs(tokens_of(order_of(o), o, o.length)) do named[tok] = true end
    for _, ans in ipairs(type(o.answers) == "table" and o.answers or {}) do
        for _, tok in ipairs(tokens_of(ans.steps, o)) do named[tok] = true end
    end
    local function control_step(pp, id, value)
        local s = pp.state.seq
        if not (id and id:match("^control:") and value ~= nil) then return end
        local tok = id:sub(9) .. "=" .. tostring(value)
        if named[tok] then take_step(pp, id, tok) end
    end
    K.on(p, "toggle", function(pp, _, id, data) control_step(pp, id, data and data.value) end)
    K.on(p, "step", function(pp, _, id, data) control_step(pp, id, data and data.to) end)
    if is_staged(o) then
        if o.show ~= false then show_stage(p) end
        K.on(p, "press", function(pp, _, id) if id == "show" then show_stage(pp) end end)
    end
    -- (After the goals have taken a step: the score and what the slots and print show.)
    K.on(p, "sequence_step", function(pp, _, id, data)
        local s = pp.state.seq
        if by_goals then
            -- (Goals in place of an order: the steps are kept here; full slots are judged.)
            if n_slots > 0 and #s.own >= n_slots then return end
            local tok = data and data.value
            s.own[#s.own + 1] = tok
            s.placed, s.last_log = copy(s.own), copy(s.own)
            s.marks, s.timing = {}, true
            s.right = s.right + 1
            if n_slots > 0 then
                K.set(pp, "slot:" .. #s.own, "value", tok)
                if #s.own >= n_slots then s.full_due = true end
            end
            return
        end
        if s.wrong_now and is_staged(o) then restore_stage(pp, data and data.value) end
        local log = main_log(pp)
        if s.wrong_now then
            -- (A wrong step that begins the order again stands as its first step.)
            s.misses = s.misses + 1
            if #log > 0 and id and id:match("^cell:") then
                s.last_stone = id
                pp.press(id)
            end
        elseif #log > #s.last_log or o.mode == "rolling" or o.mode == "any_order" and #log > 0 then
            s.right = s.right + 1
        else
            s.misses = s.misses + 1
        end
        s.wrong_now = nil
        s.last_log = copy(log)
        if not o.slots or #log > 0 then s.placed = copy(log) end
        if #log > 0 then s.marks = {} end
        s.timing = true
        -- (Stages: each one done is lit and has its outcome; the next is shown.)
        if is_staged(o) then
            local ends = stage_ends(o)
            while s.stage <= #o.stages and #log >= ends[s.stage] do
                local st = o.stages[s.stage]
                if type(st) == "table" and st.light then R.part_state(pp, st.light).lit = true end
                K.emit(pp, "sequence_stage", id, { stage = s.stage })
                if type(st) == "table" and st.outcome ~= nil then K.run_outcome(pp, st.outcome) end
                if R.puzzle ~= pp then return end
                s.stage = s.stage + 1
                if s.stage <= #o.stages and o.show ~= false then show_stage(pp) end
            end
        end
    end)
    K.on(p, "wrong", function(pp)
        local s = pp.state.seq
        if s.in_step then s.wrong_now = true end
        local tokens = tokens_of(order_of(o), o, o.length)
        s.played_last = copy(s.last_log)
        if by_goals then
            for i = 1, n_slots do K.set(pp, "slot:" .. i, "value", nil) end
            s.own = {}
        end
        if is_staged(o) then
            if o.stage_wrong == "first" then
                for k = 1, s.stage - 1 do
                    local st = o.stages[k]
                    if type(st) == "table" and st.light then R.part_state(pp, st.light).lit = nil end
                end
                s.stage = 1
            end
            if o.show ~= false and wrong_mode(o) ~= "fail" then show_stage(pp) end
        end
        s.marks = {}
        if o.slots then
            local n = 0
            for i, tok in ipairs(s.last_log) do
                if tokens[i] == tok then
                    n = n + 1
                    if (o.partial or "places") == "places" then s.marks[i] = "correct" end
                elseif (o.partial or "places") == "places" then
                    s.marks[i] = "wrong"
                end
            end
            s.right_places = n
            s.shown_log = s.last_log
        end
        s.last_log, s.placed, s.last_stone = {}, {}, nil
        s.began, s.last_step = pp.clock, nil
        s.timing = o.show == false
    end)
    K.on(p, "finished", function(pp, _, _, data)
        local s = pp.state.seq
        if data and is_show(data.runner) then
            s.began, s.timing = pp.clock, true
        end
    end)
    K.on(p, "started", function(pp, _, _, data)
        local s = pp.state.seq
        if data and is_show(data.runner) then s.timing = false end
    end)
end

local function sequence_tick(p, ms)
    local o, s = p.state.o or p.def, p.state.seq
    if not s or R.puzzle ~= p or p.solving then return end
    -- (Time limits stand still while words are shown.)
    if R.caption then
        s.began = s.began + ms
        if s.last_step then s.last_step = s.last_step + ms end
    end
    local shown_now = showing(p)
    if shown_now then s.began = p.clock end
    if not shown_now and o.time_ms and o.time_ms > 0 and s.timing and not neo.relaxed() and p.clock - s.began >= o.time_ms then
        K.error(p)
        clear_logs(p)
        K.wrong(p, o.late_text or R.say_text("time_up"))
        if R.puzzle == p then restore_stage(p) end
        return
    end
    if not shown_now and o.step_ms and o.step_ms > 0 and s.last_step and #main_log(p) > 0 and not neo.relaxed()
        and p.clock - s.last_step >= o.step_ms then
        K.error(p)
        clear_logs(p)
        K.wrong(p, o.late_text or R.say_text("time_up"))
        if R.puzzle == p then restore_stage(p) end
        return
    end
    -- (Full slots are judged as an event of their own, once the step that filled them has ended.)
    if s.full_due then
        s.full_due = nil
        K.emit(p, "sequence_full", nil, { steps = copy(s.own) })
        if R.puzzle ~= p or p.solving then return end
    end
    if is_staged(o) and o.stage_shown ~= false then
        local k = math.min(s.stage, #o.stages)
        K.set(p, "stage", "value", k)
        K.set(p, "stage", "label", text("stage", { stage = k, stages = #o.stages }))
    end
    if o.playback then
        local list = (#s.placed > 0 and s.placed) or s.shown_log or s.played_last or {}
        local ids = {}
        for _, tok in ipairs(list) do
            local at = shown_parts(plain(tok), o)
            ids[#ids + 1] = type(at) == "table" and table.concat(at, "+") or at
        end
        K.set(p, "playback", "played", table.concat(ids, ","))
    end
    -- (Slots: each shows the step placed there, marked after a wrong order until the next step.)
    if o.slots then
        local shown = (#s.placed == 0 and s.shown_log) or s.placed
        for i = 1, slot_total(o) do
            local id = "slot:" .. i
            local tok = shown[i]
            local b = tok and button_by_id(o, tok)
            K.set(p, id, "label", tok and tostring(b and label_of(b) or tok) or "")
            K.set(p, id, "color", tok and (b and type(b) == "table" and b.color or tok) or "slate")
            local ps = R.part_state(p, id)
            if #s.placed == 0 and s.marks[i] == "wrong" then ps.wrong_until = p.clock + 50 end
            ps.lit = (#s.placed == 0 and s.marks[i] == "correct") or nil
        end
        if #s.placed > 0 then s.shown_log = nil end
    end
    if o.slots and o.partial == "count" then
        K.set(p, "partial", "value", s.right_places or 0)
        K.set(p, "partial", "label", s.right_places and text("right_places", { n = s.right_places }) or "")
    end
    if o.score then
        K.set(p, "score", "value", s.right)
        K.set(p, "score", "label", text("score", { score = s.right }))
    end
    -- (More orders: each found lights its part; enough found solve the puzzle.)
    local r = p.kit.rules
    if r and type(o.answers) == "table" and #o.answers > 0 then
        local found = 0
        for i, ans in ipairs(o.answers) do
            local aid = ans.id or tostring(i)
            if r.found[aid] then
                found = found + 1
                if ans.light then R.part_state(p, ans.light).lit = true end
            end
        end
        local need = o.answers_needed or 0
        if need == 0 and #tokens_of(order_of(o), o, o.length) == 0 then need = #o.answers end
        if need > 0 and found >= need then K.solve(p) end
    end
end

local function sequence_reset(p)
    local s = p.state.seq
    if not s then return end
    s.placed, s.marks, s.last_log, s.last_stone, s.shown_log = {}, {}, {}, nil, nil
    s.right, s.misses, s.began, s.last_step = 0, 0, p.clock, nil
    s.own, s.played_last = {}, nil
    s.timing = (p.state.o or p.def).show == false
    local o = p.state.o or p.def
    if is_staged(o) then
        for k = 1, #o.stages do
            local st = o.stages[k]
            if type(st) == "table" and st.light then R.part_state(p, st.light).lit = nil end
        end
        s.stage = 1
        if o.show ~= false then show_stage(p) end
    end
    for i, ans in ipairs(type((p.state.o or p.def).answers) == "table" and (p.state.o or p.def).answers or {}) do
        if ans.light then R.part_state(p, ans.light).lit = nil end
    end
end

K.extend_preset("sequence", { id = "sequence_steps", schema = SEQUENCE_SCHEMA, takes_over = sequence_takes_over,
    expand = sequence_expand, enter = sequence_enter, tick = sequence_tick, reset = sequence_reset })

-- ── simon: a growing sequence played back ───────────────────────────────────
-- Pads; the puzzle shows the first `start_length` steps, the player repeats them, and each round shows one step more
-- (`grow`) until `length` steps are repeated. `stages`: so many runs in turn, each a new order. The order is
-- `sequence` when given, else drawn by the kit's random numbers. A wrong pad: `on_wrong` "replay" (the round shown
-- again), "restart" (from the first round) or "new" (a new order from the first round). Speed: `step_ms`, less
-- `speedup_ms` a round, never under `min_step_ms`.
local SIMON_SCHEMA = {
    { id = "pads", type = "list", default = { "red", "green", "blue", "yellow" }, group = "pads", label = "Pads", help = "The pads: colors, or pieces with an id and part fields." },
    { id = "sequence", type = "answer", group = "order", label = "The order (else drawn by chance)", help = "The order the pads light in; none: drawn by chance (by the game's seed)." },
    { id = "length", type = "int", default = 5, min = 1, group = "order", label = "Steps to repeat to win", by_level = true, help = "How many steps must be repeated to win." },
    { id = "start_length", type = "int", default = 1, min = 1, group = "order", label = "Steps in the first round", help = "How many steps the first round shows." },
    { id = "grow", type = "int", default = 1, min = 1, group = "order", label = "Steps more each round", help = "How many steps more each round shows." },
    { id = "stages", type = "int", default = 1, min = 1, group = "order", label = "Stages (a new order each)", by_level = true, help = "So many runs in turn, each with a new order." },
    { id = "step_ms", type = "int", default = 700, min = 50, group = "speed", label = "Time a step is shown (ms)", by_level = true, help = "How long each step is lit as a round is shown." },
    { id = "speedup_ms", type = "int", default = 0, min = 0, group = "speed", label = "Faster each round by (ms)", by_level = true, help = "Each round's steps are shown this much faster." },
    { id = "min_step_ms", type = "int", default = 250, min = 50, group = "speed", label = "Fastest step (ms)", help = "Steps are never shown faster than this." },
    { id = "between_ms", type = "int", default = 800, min = 0, group = "speed", label = "Pause before each round (ms)", help = "The pause before each round is shown." },
    { id = "on_wrong", type = "choice", choices = { "replay", "restart", "new" }, default = "replay", group = "wrong",
        label = "On a wrong pad", help = "replay: the round is shown again; restart: from the first round; new: a new order from the first round." },
    { id = "wrong_text", type = "text", group = "wrong", label = "Said on a wrong pad", help = "What is said on a wrong pad." },
    { id = "round_shown", type = "bool", default = true, group = "pads", label = "Round shown (part `round`)", help = "The part round holds and shows the round reached." },
    { id = "lose", type = "list", group = "losing", label = "Losing ({ tries, errors, time_ms, outcome })", help = "When the puzzle is lost (after so many tries, moves, errors or ms, or when a condition holds) and the outcome then; without an outcome it resets." },
}

local function simon_order(p)
    local o, st = p.state.o, p.state.simon
    local pads = list_of(o.pads)
    local order = {}
    if type(o.sequence) == "table" and #o.sequence > 0 then
        for i, x in ipairs(o.sequence) do order[i] = tostring(x) end
    else
        for i = 1, o.length do order[i] = id_of(pads[K.random(#pads)]) end
    end
    st.order = order
    st.length = math.min(o.length, #order)
end

local function simon_round(p, fresh)
    local o, st = p.state.o, p.state.simon
    if fresh then simon_order(p) end
    st.round = math.min(st.length, fresh and o.start_length or st.round)
    st.at, st.phase, st.clock, st.shown = 0, "pause", 0, 0
end

local function simon_ms(p)
    local o, st = p.state.o, p.state.simon
    return math.max(o.min_step_ms, o.step_ms - o.speedup_ms * math.max(0, st.round - o.start_length))
end

local function simon_press(p, pad)
    local o, st = p.state.o, p.state.simon
    if st.phase ~= "play" or p.solving then return end
    if st.order[st.at + 1] == pad then
        st.at = st.at + 1
        if st.at >= st.round then
            if st.round >= st.length then
                if st.stage >= o.stages then
                    K.solve(p)
                    return
                end
                st.stage = st.stage + 1
                simon_round(p, true)
            else
                st.round = math.min(st.length, st.round + o.grow)
                st.at, st.phase, st.clock, st.shown = 0, "pause", 0, 0
            end
        end
    else
        K.error(p)
        K.wrong(p, o.wrong_text)
        if R.puzzle ~= p then return end
        if o.on_wrong == "restart" then
            st.round = o.start_length
            simon_round(p, false)
        elseif o.on_wrong == "new" then
            simon_round(p, true)
        else
            st.at, st.phase, st.clock, st.shown = 0, "pause", 0, 0
        end
    end
end

K.preset("simon", {
    about = "Pads that light a sequence growing a step each round, played back by the player; levels and speed.",
    player = "Watches the pads light, then presses them in the same order.",
    examples = { "a memory game of colored pads", "notes repeated back on a music box", "lights copied on a control panel" },
    start = { title = "Simon", sequence = { "red", "green", "blue" }, length = 3, step_ms = 400, between_ms = 300 },
    schema = SIMON_SCHEMA,
    expand = function(o)
        local a = R.area
        local pads = list_of(o.pads)
        local m = { parts = {}, takes = {}, lose = o.lose }
        local n = #pads
        local cols = (n == 4) and 2 or n
        local rows = math.ceil(n / cols)
        local size = math.min(140, math.floor((a.w - 80) / cols) - 16, math.floor((a.h - 200) / rows) - 16)
        local x0 = math.floor((a.w - (cols * size + (cols - 1) * 16)) / 2)
        local y0 = math.floor((a.h - (rows * size + (rows - 1) * 16)) / 2)
        for i, b in ipairs(pads) do
            local id = id_of(b)
            local c, r = (i - 1) % cols, math.floor((i - 1) / cols)
            local t = { id = "pad:" .. id, x = x0 + c * (size + 16), y = y0 + r * (size + 16), w = size, h = size,
                label = type(b) == "table" and b.label or "", color = type(b) == "table" and b.color or id,
                look_kind = "pad_round" }
            if type(b) == "table" then
                for _, f in ipairs(PART_FIELDS) do if b[f] ~= nil then t[f] = b[f] end end
            end
            m.parts[#m.parts + 1] = t
        end
        m.takes[1] = { take = "press", parts = "pad:*" }
        if o.round_shown then
            m.parts[#m.parts + 1] = { id = "round", x = 20, y = 56, w = 160, h = 26, value = 0, label = "" }
        end
        return m
    end,
    enter = function(p)
        p.state.o = K.with_defaults(SIMON_SCHEMA, p.def)
        p.state.simon = { stage = 1 }
        simon_round(p, true)
        K.on(p, "press", function(pp, _, id)
            if id and id:match("^pad:") then simon_press(pp, id:sub(5)) end
        end)
    end,
    tick = function(p, ms)
        local o, st = p.state.o, p.state.simon
        if not st or p.solving then return end
        if not R.caption then st.clock = st.clock + ms end
        if st.phase == "pause" and st.clock >= o.between_ms then
            st.phase, st.clock, st.shown = "show", 0, 0
        end
        if st.phase == "show" then
            local step = simon_ms(p)
            while st.phase == "show" and st.clock >= 0 do
                if st.shown >= st.round then
                    st.phase, st.at = "play", 0
                    break
                end
                st.shown = st.shown + 1
                p.light("pad:" .. st.order[st.shown], math.floor(step * 0.7))
                st.clock = st.clock - step
            end
        end
        -- (The pads take clicks only while the player repeats the order.)
        for _, b in ipairs(list_of(o.pads)) do p.disable("pad:" .. id_of(b), st.phase ~= "play") end
        if o.round_shown then
            K.set(p, "round", "value", st.round)
            K.set(p, "round", "label", text("round", { round = st.round, length = st.length }))
            K.set(p, "round", "order", table.concat(st.order, ","))
        end
    end,
    reset = function(p)
        local st = p.state.simon
        if not st then return end
        st.stage = 1
        simon_round(p, false)
        st.round = p.state.o.start_length
    end,
})

-- ── rhythm: presses on the beat ─────────────────────────────────────────────
-- A beat track: `beats` (each a pad's id, a step { at_ms, pad }, or "-" for a rest), one every `beat_ms` after a
-- count-in. A press of the beat's pad within `window_ms` of it is a hit; a beat let pass is a miss; a press with no
-- beat near is a miss with `extra = "miss"`. Each cue lights its pad `lead_ms` before its beat, and the track part
-- shows the beats coming. Keys may press pads (`keys = { KEY = PAD }`). With `grid`, the pads are the four ways and
-- each beat a way (or "*": any way): a dancer steps across the grid's cells (by the pads, the arrow keys or a click
-- on a cell beside it), never onto a cell it stood on in this routine (`no_revisit`). When the track ends with no
-- more than `misses` missed, the puzzle is solved; else it is a wrong try and the track begins again.
local RHYTHM_SCHEMA = {
    { id = "pads", type = "list", group = "pads", label = "Pads (default 1 to 4; with a grid: up, down, left, right)", help = "The pads (1 to 4 by default; with a grid, the four ways up, down, left and right)." },
    { id = "beats", type = "answer", default = {}, group = "track", label = "Beats (pad ids, { at_ms, pad }, \"-\" a rest)", help = "The track: each beat a pad's id, a step { at_ms, pad }, or - for a rest (with a grid, a way or * for any)." },
    { id = "beat_ms", type = "int", default = 800, min = 100, group = "track", label = "Time between beats (ms)", by_level = true, help = "The time from one beat to the next." },
    { id = "count_in_ms", type = "int", default = 1000, min = 0, group = "track", label = "Count-in (ms)", help = "The time before the first beat." },
    { id = "window_ms", type = "int", default = 250, min = 10, group = "track", label = "A hit within (ms)", by_level = true, help = "A press of the beat's pad within so long of the beat is a hit." },
    { id = "lead_ms", type = "int", min = 0, group = "track", label = "Cue shown before a beat (ms; default the beat's time)", help = "How long before its beat a cue lights its pad (none: a beat's time)." },
    { id = "misses", type = "int", default = 0, min = 0, group = "judging", label = "Misses allowed", by_level = true, help = "How many misses the track may have and still be solved; with more, it begins again." },
    { id = "extra", type = "choice", choices = { "ignore", "miss" }, default = "ignore", group = "judging",
        label = "A press with no beat near", help = "A press with no beat near: ignore, or count it a miss." },
    { id = "keys", type = "list", group = "pads", label = "Keys pressing pads ({ KEY = PAD })", help = "Keys that press pads: { KEY = PAD }." },
    { id = "grid", type = "grid", group = "dance", label = "Dance grid ({ rows, cols, cell_size, x, y })", help = "A dance grid: the pads are the four ways and a dancer steps from cell to cell." },
    { id = "start", type = "text", group = "dance", label = "Dancer's first cell (R:C)", help = "The cell the dancer starts on." },
    { id = "no_revisit", type = "bool", default = true, group = "dance", label = "Never a cell twice in one routine", help = "The dancer may never step on a cell it stood on in this routine." },
    { id = "fail_text", type = "text", group = "judging", label = "Said when too many are missed", help = "What is said when the track ends with too many misses." },
    { id = "score_shown", type = "bool", default = true, group = "judging", label = "Score shown (part `score`)", help = "The part score holds and shows the hits." },
    { id = "track_shown", type = "bool", default = true, group = "track", label = "Track shown (part `track`)", help = "The part track shows the beats coming." },
    { id = "lose", type = "list", group = "losing", label = "Losing ({ tries, outcome })", help = "When the puzzle is lost (after so many tries, moves, errors or ms, or when a condition holds) and the outcome then; without an outcome it resets." },
}

local DIRS = { up = true, down = true, left = true, right = true }
local DIR_CHARS = { U = "up", D = "down", L = "left", R = "right", ["*"] = "*" }

local function rhythm_beats(o)
    local out = {}
    local at = 0
    for i, b in ipairs(list_of(o.beats)) do
        local pad, t
        if type(b) == "table" then
            pad, t = b.pad or b[2], b.at_ms or b[1]
        else
            pad = tostring(b)
        end
        if o.grid and DIR_CHARS[pad] then pad = DIR_CHARS[pad] end
        if t then at = t else at = (i - 1) * o.beat_ms end
        if pad ~= "-" and pad ~= "" and pad ~= nil then out[#out + 1] = { at = at, pad = tostring(pad) } end
    end
    return out
end

local function rhythm_begin(p)
    local o, st = p.state.o, p.state.rhythm
    st.t0 = p.clock + o.count_in_ms
    st.beats = rhythm_beats(o)
    st.hits, st.missed, st.done, st.visited = 0, 0, false, {}
    if o.grid then
        local home = "cell:" .. (o.start or "1:1")
        if K.where(p, "dancer") ~= home then K.put(p, "dancer", home, { force = true, quiet = true }) end
        for _, id in ipairs(K.places(p, "dance")) do R.part_state(p, id).lit = nil end
        st.visited[home] = true
        R.part_state(p, home).lit = true
    end
end

local function rhythm_mark(p, pad, hit)
    local id = "pad:" .. pad
    local ps = R.part_state(p, id)
    if hit then ps.lit_until = p.clock + 200 else ps.wrong_until = p.clock + 300 end
end

local function rhythm_miss(p)
    local st = p.state.rhythm
    st.missed = st.missed + 1
    K.error(p)
end

-- A press (or a dance step) at the puzzle's time now: the nearest beat of that pad within the window is hit.
local function rhythm_press(p, pad, moved)
    local o, st = p.state.o, p.state.rhythm
    if not st.beats or st.done or p.solving then return end
    local now = p.clock - st.t0
    local best, dist
    for _, b in ipairs(st.beats) do
        if not b.judged then
            local d = math.abs(now - b.at)
            if d <= o.window_ms and (b.pad == pad or b.pad == "*") and (not dist or d < dist) then best, dist = b, d end
        end
    end
    if best and moved ~= false then
        best.judged, best.hit = true, true
        st.hits = st.hits + 1
        rhythm_mark(p, pad, true)
    elseif best then
        best.judged = true
        rhythm_miss(p)
        rhythm_mark(p, pad, false)
    elseif o.extra == "miss" then
        rhythm_miss(p)
        rhythm_mark(p, pad, false)
    end
end

-- A dancer's step one way: refused at an edge, a wall or (no_revisit) a cell already danced on.
local function dance_step(p, dir)
    local o, st = p.state.o, p.state.rhythm
    local at = K.where(p, "dancer")
    local to = at and K.step(p, at, dir)
    if not to or (o.no_revisit and st.visited[to]) then return false end
    K.put(p, "dancer", to, { force = true })
    st.visited[to] = true
    R.part_state(p, to).lit = true
    return true
end

K.register("look", "rhythm_track", {
    draw = function(p, part, look, on, x, y, w, h)
        local st = p.state.rhythm
        neo.draw.fill(x, y, w, h, look.color or R.theme.veil)
        neo.draw.fill(x + 30, y, 3, h, R.theme.veil_text)
        if not st or not st.beats then return end
        local now = p.clock - st.t0
        local span = (p.state.o.lead_ms or p.state.o.beat_ms) * 4
        for _, b in ipairs(st.beats) do
            local ahead = b.at - now
            if ahead > -p.state.o.window_ms and ahead < span then
                local bx = x + 30 + math.floor((w - 40) * ahead / span)
                local color = b.hit and R.theme.success or (b.judged and R.theme.danger or R.theme.mark)
                neo.draw.fill(bx - 6, y + 4, 12, h - 8, color)
                neo.draw.text(b.pad == "*" and "*" or tostring(b.pad):sub(1, 1):upper(), bx - 10, y - 18, 20, 16, R.theme.text_small, R.theme.scene_text, 0, false)
            end
        end
    end,
})

K.preset("rhythm", {
    about = "A beat track: each beat's pad lights as its cue and is pressed on the beat; or dance steps on a grid. Hits are scored.",
    player = "Presses each pad (or its key) as its beat reaches the line.",
    examples = { "a drum beat kept in time", "a dance routine stepped out", "a song played on the beat" },
    start = { title = "Rhythm", beats = { "1", "2", "3", "4", "4", "3", "2", "1" }, beat_ms = 1000, window_ms = 300, keys = { a = "1", s = "2", d = "3", f = "4" } },
    schema = RHYTHM_SCHEMA,
    expand = function(o)
        local a = R.area
        local m = { parts = {}, takes = {}, structures = {}, lose = o.lose }
        local pads = o.pads and list_of(o.pads) or (o.grid and { "up", "down", "left", "right" } or { "1", "2", "3", "4" })
        local keys_of = {}
        for k, pad in pairs(type(o.keys) == "table" and o.keys or {}) do
            keys_of[tostring(pad)] = keys_of[tostring(pad)] or {}
            keys_of[tostring(pad)][k] = "press"
        end
        if o.grid then
            for _, d in ipairs({ "up", "down", "left", "right" }) do
                keys_of[d] = keys_of[d] or {}
                keys_of[d][d] = "press"
            end
        end
        local parts = pad_row(pads, "pad", a.h - 190, 90, nil)
        for _, t in ipairs(parts) do
            local pid = t.id:sub(5)
            local takes = { "press" }
            if keys_of[pid] then takes[2] = { take = "key", keys = keys_of[pid] } end
            t.takes = takes
            if o.grid and DIRS[pid] then t.color = "steel" end
            m.parts[#m.parts + 1] = t
        end
        if o.grid then
            local g = o.grid
            m.structures[1] = { kind = "grid", id = "dance", rows = g.rows or 4, cols = g.cols or 4, cell_size = g.cell_size or 60,
                gap = g.gap, x = g.x, y = g.y or 90, walls = g.walls, holes = g.holes,
                pieces = { { id = "dancer", kind = "dancer", color = g.dancer_color or "rose", label = g.dancer_label or "",
                    at = "cell:" .. (o.start or "1:1") } } }
            m.takes[#m.takes + 1] = { take = "press", parts = "cell:*" }
        end
        if o.track_shown then
            m.parts[#m.parts + 1] = { id = "track", x = 60, y = a.h - 70, w = a.w - 120, h = 26, look_kind = "rhythm_track" }
        end
        if o.score_shown then
            m.parts[#m.parts + 1] = { id = "score", x = a.w - 200, y = 56, w = 180, h = 26, value = 0, label = text("score", { score = 0 }) }
        end
        return m
    end,
    enter = function(p)
        p.state.o = K.with_defaults(RHYTHM_SCHEMA, p.def)
        p.state.rhythm = {}
        rhythm_begin(p)
        K.on(p, "press", function(pp, _, id)
            if not id then return end
            local o = pp.state.o
            if id:match("^pad:") then
                local pad = id:sub(5)
                if o.grid and DIRS[pad] then
                    rhythm_press(pp, pad, dance_step(pp, pad))
                else
                    rhythm_press(pp, pad)
                end
            elseif o.grid and id:match("^cell:") then
                local at = K.where(pp, "dancer")
                for _, d in ipairs({ "up", "down", "left", "right" }) do
                    if at and K.step(pp, at, d) == id then
                        rhythm_press(pp, d, dance_step(pp, d))
                        return
                    end
                end
            end
        end)
    end,
    tick = function(p, ms)
        local o, st = p.state.o, p.state.rhythm
        if not st or not st.beats or p.solving then return end
        -- (After a failed track: it begins again, count-in first, once the words said are read.)
        if st.again then
            if R.caption then return end
            st.again = nil
            rhythm_begin(p)
        end
        local now = p.clock - st.t0
        local lead = o.lead_ms or o.beat_ms
        local left = 0
        for _, b in ipairs(st.beats) do
            if not b.judged then
                if now > b.at + o.window_ms then
                    b.judged = true
                    rhythm_miss(p)
                    if R.puzzle ~= p then return end
                else
                    left = left + 1
                    if now >= b.at - lead and now <= b.at and b.pad ~= "*" then
                        R.part_state(p, "pad:" .. b.pad).lit_until = p.clock + 30
                    end
                end
            end
        end
        if o.track_shown then K.set(p, "track", "value", math.floor(now / 100) * 100) end
        if o.score_shown then
            K.set(p, "score", "value", st.hits)
            K.set(p, "score", "label", text("score", { score = st.hits }))
        end
        if left == 0 and not st.done then
            st.done = true
            if st.missed <= o.misses then
                K.solve(p)
            else
                K.wrong(p, o.fail_text or text("missed"))
                if R.puzzle == p and not p.solving and p.state.rhythm == st then st.again = true end
            end
        end
    end,
    reset = function(p)
        if p.state.rhythm then rhythm_begin(p) end
    end,
})

-- ── answers, for the solver ─────────────────────────────────────────────────
-- The widened sequence: its order (or each order of its answers, where they solve it), each step taken as the
-- player takes it: a button or a stone clicked; a control clicked round to the value it names; a chord's keys
-- clicked down, then Play; a step with a range of time waited into it, and one with a range of a part's value
-- clicked round into it; after the demonstration where there is one. Goals in place of an order: each filling of
-- the slots by the buttons tried in turn, as played (R.solver.play_out). Nil where a button needs something held.
local function click_round(out, part, values, from, to)
    local n = #values
    local at, want
    for i, v in ipairs(values) do
        if tostring(v) == tostring(from) then at = i end
        if tostring(v) == tostring(to) then want = i end
    end
    if not want then return false end
    for _ = 1, ((want - (at or 1)) % n) do out[#out + 1] = "click puzzle:" .. part end
    return true
end

local function steps_answer(p, steps, o, out, now)
    for _, raw in ipairs(list_of(steps)) do
        local tok = step_token(raw, o)
        local range = type(raw) == "table" and raw.step ~= nil and raw or nil
        if range and range.min_ms then out[#out + 1] = "wait " .. (range.min_ms + 100) end
        if range and range.part then
            local def
            for _, pt in ipairs(list_of(o.parts)) do if type(pt) == "table" and pt.id == range.part then def = pt end end
            local allowed = def and (def.allowed or def.values) or nil
            if type(allowed) ~= "table" then return nil end
            local pick
            for _, v in ipairs(allowed) do
                local x = tonumber(v)
                if not pick and (range.value == nil or tostring(v) == tostring(range.value)) and
                    (not range.min or (x and x >= range.min)) and (not range.max or (x and x <= range.max)) then pick = v end
            end
            if pick == nil or not click_round(out, range.part, allowed, now[range.part] or K.get(p, range.part, range.name or "value"), pick) then return nil end
            now[range.part] = pick
        end
        local id, v = tok:match("^([^=]+)=(.*)$")
        if id and o.controls then
            local c
            for _, x in ipairs(list_of(o.controls)) do if id_of(x) == id then c = x end end
            local values = type(c) == "table" and c.values or { "off", "on" }
            local part = "control:" .. id
            if not click_round(out, part, values, now[part] or K.get(p, part), v) then return nil end
            now[part] = v
        else
            local parts = shown_parts(tok, o)
            if type(parts) ~= "table" then parts = { parts } end
            for _, x in ipairs(parts) do out[#out + 1] = "click puzzle:" .. x end
            -- (Keys held together are taken as one step by Play, a single key too.)
            if o.chords then out[#out + 1] = "click puzzle:play" end
        end
    end
    return out
end

local function sequence_answer(p)
    if p.def.kit_extension ~= "sequence_steps" then return nil end
    local o = p.state.o or p.def
    if has_needs(o) then return nil end
    local out = {}
    if showing(p) or (p.state.seq and not p.state.seq.timing and o.show ~= false) then
        local n = #tokens_of(order_of(o), o, o.length)
        out[#out + 1] = "wait " .. ((o.show_ms or 700) * (n + 1) + 400)
    end
    local now = {}
    if goals_mode(o) then
        if not (R.solver and R.solver.play_out) then return nil end
        local ids = {}
        for _, b in ipairs(list_of(o.buttons)) do ids[#ids + 1] = id_of(b) end
        local n = slot_total(o)
        if #ids == 0 or n < 1 or (#ids) ^ n > 4096 then return nil end
        local pick = {}
        for i = 1, n do pick[i] = 1 end
        while true do
            local lines = {}
            for i = 1, n do lines[#lines + 1] = "click puzzle:button:" .. ids[pick[i]] end
            lines[#lines + 1] = "wait 300"
            local rounds = 0
            local found = R.solver.play_out(p, function()
                rounds = rounds + 1
                if rounds == 1 then return lines end
                if rounds <= 4 then return { "wait 500" } end
                return nil
            end, 5)
            if found then return found end
            local k = n
            while k >= 1 do
                pick[k] = pick[k] + 1
                if pick[k] <= #ids then break end
                pick[k] = 1
                k = k - 1
            end
            if k < 1 then return nil end
        end
    end
    local orders = {}
    if o.steps ~= nil or (type(o.stages) == "table" and #o.stages > 0) then
        local list = {}
        for i, x in ipairs(list_of(order_of(o))) do if not o.length or i <= o.length then list[#list + 1] = x end end
        orders[1] = list
    else
        for _, a in ipairs(type(o.answers) == "table" and o.answers or {}) do orders[#orders + 1] = a.steps end
    end
    for _, steps in ipairs(orders) do
        if not steps_answer(p, steps, o, out, now) then return nil end
        out[#out + 1] = "wait 200"
    end
    return out
end

-- Simon, played: while the pads take clicks, the next pad of the order clicked; else waited for.
local function simon_answer(p)
    if not (R.solver and R.solver.play_out) then return nil end
    return R.solver.play_out(p, function(pp)
        local st = pp.state.simon
        if not st then return nil end
        if st.phase == "play" and st.order[st.at + 1] then return { "click puzzle:pad:" .. st.order[st.at + 1], "wait 50" } end
        return { "wait 100" }
    end, 400)
end

-- Rhythm, played: the next beat waited for until a click lands on it, then its pad clicked (a dance's "*": a way
-- the dancer may step); the track's time read from its own clock.
local function rhythm_answer(p)
    if not (R.solver and R.solver.play_out) then return nil end
    return R.solver.play_out(p, function(pp)
        local o, st = pp.state.o, pp.state.rhythm
        if not (st and st.beats) then return nil end
        if R.caption then return { "skip" } end
        local now = pp.clock - st.t0
        local next_beat
        for _, b in ipairs(st.beats) do
            if not b.judged and (not next_beat or b.at < next_beat.at) then next_beat = b end
        end
        if not next_beat then return { "wait 100" } end
        local ahead = next_beat.at - now
        if ahead > 120 then return { "wait " .. math.floor(math.min(ahead - 100, 500)) } end
        local pad = next_beat.pad
        if pad == "*" then
            pad = nil
            local at = K.where(pp, "dancer")
            for _, d in ipairs({ "up", "right", "down", "left" }) do
                local to = at and K.step(pp, at, d)
                if not pad and to and not (o.no_revisit and st.visited[to]) then pad = d end
            end
            if not pad then return nil end
        end
        return { "click puzzle:pad:" .. pad, "wait 30" }
    end, 600)
end

do
    local base = K.presets.sequence
    if base then
        local own = base.solve
        base.solve = function(p)
            local a = sequence_answer(p)
            if a then return a end
            if own then return own(p) end
            return nil
        end
    end
    if K.presets.simon then K.presets.simon.solve = simon_answer end
    if K.presets.rhythm then K.presets.rhythm.solve = rhythm_answer end
end
end
