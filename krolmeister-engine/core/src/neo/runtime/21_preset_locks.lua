-- Part of the Krolmeister Project (2019-2026).
-- ── presets: locks and codes ─────────────────────────────────────────────────
-- keypad, dials, safe_dial, clock and lever_lock: presets over the base kind `make`. Each expands into parts with
-- takes (B3), effects (B4) and rules (B5); what they add of their own is registered here as kinds: the goal
-- `lock_code` (an entry judged against an answer, a computed one too), the effects `lock_keypad` (keys typed into an
-- entry), `lock_judge` (an entry tried, with stages and a found list), `lock_pick`, `lock_face_sound`, `lock_safe`,
-- `lock_clock`, `lock_shuffle` and `lock_lit_steps`, and the looks their parts are drawn with.
do
local K = R.kit
local P = R.scene_point

-- ── shared pieces ───────────────────────────────────────────────────────────
local function chars(s)
    local out = {}
    for ch in tostring(s or ""):gmatch(".") do out[#out + 1] = ch end
    return out
end

-- A list of symbols from a text (a symbol a character) or a list.
local function symbols(v)
    if type(v) == "table" then
        local out = {}
        for i, x in ipairs(v) do out[i] = x end
        return out
    end
    if v == nil then return {} end
    return chars(v)
end

local function face_symbol(f)
    if type(f) == "table" then return tostring(f.symbol or f.value or f.label or f.id or "") end
    return tostring(f)
end

local function ctext(s, x, y, w, h, size, color)
    local sx, sy = P(x, y)
    R.text(tostring(s or ""), sx, sy, w, h, size or R.theme.text_title, color or R.theme.control_text, 0, 0, true, false)
end

local function plain_id(sel) return type(sel) == "string" and not sel:find("[%*:&!]") or false end

-- Whether a part id is among a selector's (a plain id is compared as it is, drawn or not).
local function among(p, sel, id)
    if sel == nil or sel == "all" then return true end
    if id == nil then return false end
    if sel == id then return true end
    if plain_id(sel) then return false end
    return K.matches(p, sel, id)
end

-- An effect's handler for its events from the parts `from` names; its own changes do not run it again.
local function listen(p, spec, fn)
    local busy = false
    local events = type(spec.on) == "table" and spec.on or { spec.on }
    for _, e in ipairs(events) do
        if type(e) == "string" then
            K.add_event(e)
            K.on(p, e, function(pp, event, id, data)
                if busy or R.puzzle ~= pp or pp.solving then return end
                if spec.from ~= nil and spec.from ~= "" and not among(pp, spec.from, id) then return end
                busy = true
                R.run(fn, pp, id, data or {}, event)
                busy = false
            end)
        end
    end
end

local TRIGGER = {
    { id = "on", type = "list", default = { "press" }, label = "When (events)", group = "Trigger", help = "The events that set it off (press by default)." },
    { id = "from", type = "selector", label = "Parts it hears (none: any)", group = "Trigger", help = "Only events from these parts count; none: from any part." },
}
local function effect_schema(on, from, list)
    local out = {}
    for _, o in ipairs(TRIGGER) do
        local c = {}
        for k, v in pairs(o) do c[k] = v end
        if o.id == "on" then c.default = on end
        if o.id == "from" then c.default = from end
        out[#out + 1] = c
    end
    for _, o in ipairs(list) do out[#out + 1] = o end
    return out
end

-- ── answers ─────────────────────────────────────────────────────────────────
-- An answer as data: a text, a number or a list; { from = "var:NAME" | "value:PART" | "value:PART:NAME" }; or a
-- formula { op = "sum"|"product"|"min"|"max"|"concat", of = { "var:a", "value:dial", 7, ... }, pad = n } (a number
-- written with at least n digits). Resolved each time it is judged, so the game's variables at that moment count.
local function source(p, ref)
    if type(ref) ~= "string" then return ref end
    local var = ref:match("^var:(.+)$")
    if var then return S.vars[var] end
    local part, name = ref:match("^value:([^:]+:?[^:]*):([%a_][%w_]*)$")
    if part and K.get(p, part, name) ~= nil then return K.get(p, part, name) end
    local whole = ref:match("^value:(.+)$")
    if whole then return K.get(p, whole) end
    return ref
end

local function resolve(p, a, depth)
    depth = depth or 0
    if depth > 8 or type(a) ~= "table" or a[1] ~= nil then return a end
    if a.from ~= nil then return resolve(p, source(p, a.from), depth + 1) end
    if a.op then
        local vals = {}
        for _, x in ipairs(type(a.of) == "table" and a.of or {}) do vals[#vals + 1] = resolve(p, source(p, x), depth + 1) end
        local out
        if a.op == "concat" then
            local t = {}
            for i, v in ipairs(vals) do t[i] = tostring(v == nil and "" or v) end
            out = table.concat(t)
        else
            for _, v in ipairs(vals) do
                local n = tonumber(v) or 0
                if out == nil then out = n
                elseif a.op == "sum" then out = out + n
                elseif a.op == "product" then out = out * n
                elseif a.op == "min" then out = math.min(out, n)
                elseif a.op == "max" then out = math.max(out, n)
                end
            end
            out = out or 0
            if out == math.floor(out) then out = math.floor(out) end
        end
        if tonumber(a.pad) and type(out) == "number" then out = string.format("%0" .. math.floor(a.pad) .. "d", out) end
        return out
    end
    return a
end

-- Minutes from "H:MM" (or a number of minutes).
local function minutes_of(v)
    if type(v) == "number" then return v end
    local h, m = tostring(v or ""):match("^%s*(%d+):(%d+)%s*$")
    if h then return tonumber(h) * 60 + tonumber(m) end
    return tonumber(v)
end

-- The answer's items for a reading: texts split into words where they have spaces or commas (stops, times),
-- else a list as it is.
local function items(v)
    if type(v) == "table" then return v end
    if v == nil then return {} end
    local out = {}
    for w in tostring(v):gmatch("[^%s,]+") do out[#out + 1] = w end
    return out
end

local function near(a, b, tol, period)
    if a == nil or b == nil then return false end
    local d = math.abs(a - b)
    if period and period > 0 then
        d = d % period
        d = math.min(d, period - d)
    end
    return d <= (tol or 0) + 1e-6
end

-- A dial's face distance from a wanted face, through its allowed faces.
local function face_near(p, id, have, want, tol)
    if have ~= nil and tostring(have) == tostring(want) then return true end
    if (tol or 0) <= 0 then return false end
    local list = K.allowed(p, id) or {}
    local i, j
    for k, v in ipairs(list) do
        if tostring(v) == tostring(have) then i = k end
        if tostring(v) == tostring(want) then j = k end
    end
    if not (i and j) then return false end
    local part = K.part(p, id)
    return near(i, j, tol, (part and part.wrap == false) and 0 or #list)
end

local function sorted(list)
    local t = {}
    for i, x in ipairs(list) do t[i] = tostring(x) end
    table.sort(t)
    return table.concat(t, "\n")
end

local function split_keys(v)
    local out = {}
    if v == nil or v == "" then return out end
    for k in (tostring(v) .. "\n"):gmatch("(.-)\n") do out[#out + 1] = k end
    return out
end

-- A safe dial's stops "R12,L30" as { { dir, n } }.
local function stops_of(v)
    local out = {}
    for w in tostring(v or ""):gmatch("[^%s,]+") do
        local d, n = w:match("^(%a*)(%-?%d+)$")
        if n then out[#out + 1] = { dir = d:upper(), n = tonumber(n) } end
    end
    return out
end

-- ── the goal: lock_code ─────────────────────────────────────────────────────
-- An entry judged against an answer. `read`: "typed" (the text the part `entry` holds), "set" (the keys `parts`
-- names whose value `on` is true, as a set of their symbols), "faces" (the values of the dials `parts` names, in
-- order), "angles" (their angles), "stops" (a safe dial's stops), "time" (the clocks' minutes). `answer` (data, as
-- above; a function of the entry text and list is taken too), `tolerance`, `period` (where values wrap), `stage` (it
-- holds only while the part `lock` is at that stage).
K.register("goal", "lock_code", {
    schema = {
        { id = "read", type = "choice", choices = { "typed", "set", "faces", "angles", "stops", "time" }, default = "typed",
            group = "goal", label = "Entry read from", help = "What the entry is: typed (the text the entry part holds), set (the keys that are on, in no order), faces (the dials' faces in order), angles (their angles), stops (a safe dial's stops), time (the clocks' times)." },
        { id = "answer", type = "answer", group = "goal", label = "Answer", help = "The right entry, as data of the form read gives; a function of the entry's text and list is taken too." },
        { id = "entry", type = "part", default = "lock", group = "goal", label = "Part holding the entry", help = "The part whose value holds what was typed (read typed)." },
        { id = "parts", type = "selector", group = "goal", label = "Keys, dials or clocks", help = "The keys, dials or clocks read (a selector)." },
        { id = "tolerance", type = "number", default = 0, min = 0, group = "goal", label = "Tolerance", help = "How far a value may be off and still count (faces, degrees, numbers or minutes, by what is read)." },
        { id = "period", type = "number", default = 0, min = 0, group = "goal", label = "Wraps at (0: from the parts)", help = "Where values wrap round, for the tolerance (0: worked out from the parts)." },
        { id = "directions", type = "bool", default = true, group = "goal", label = "Stops' directions count", help = "A safe dial's stops must also be reached turning the right way." },
        { id = "stage", type = "int", min = 1, group = "goal", label = "Only at stage", help = "The answer holds only while the lock part is at this stage." },
        { id = "lock", type = "part", default = "lock", group = "goal", label = "Part holding the stage", help = "The part whose value stage counts the stages reached." },
    },
    check = function(p, spec)
        if spec.stage and (tonumber(K.get(p, spec.lock or "lock", "stage")) or 1) ~= spec.stage then return false, 0 end
        local read = spec.read or "typed"
        local want = resolve(p, spec.answer)
        local entry = spec.entry or "lock"
        local tol = tonumber(spec.tolerance) or 0
        if read == "typed" or read == "set" then
            local list
            if read == "typed" then
                list = split_keys(K.get(p, entry, "keys"))
            else
                list = {}
                for _, id in ipairs(K.select(p, spec.parts or "key:*")) do
                    if K.get(p, id, "on") == true then list[#list + 1] = tostring(K.get(p, id, "value") or id) end
                end
            end
            local text = table.concat(list)
            if type(want) == "function" then
                local ok, r = pcall(want, text, list)
                if not ok then R.log("kit: lock_code answer: " .. tostring(r)) end
                return ok and r and true or false
            end
            if read == "set" then
                local w = symbols(want)
                return sorted(w) == sorted(list), 0
            end
            local w = type(want) == "table" and table.concat(symbols(want)) or tostring(want == nil and "" or want)
            local n = 0
            for i = 1, math.min(#w, #text) do
                if w:sub(i, i) == text:sub(i, i) then n = i else break end
            end
            return w ~= "" and text == w, #w > 0 and n / #w or 0
        end
        if read == "stops" then
            local have, w = stops_of(K.get(p, entry, "stops")), {}
            for _, x in ipairs(items(want)) do
                local s = stops_of(tostring(x))
                if s[1] then w[#w + 1] = s[1] end
            end
            local count = tonumber(K.get(p, entry, "count")) or 0
            local n = 0
            for i, s in ipairs(w) do
                local h = have[i]
                if h and (not spec.directions or s.dir == "" or s.dir == h.dir) and near(h.n, s.n, tol, count) then n = n + 1 else break end
            end
            return #w > 0 and #have == #w and n == #w, #w > 0 and n / #w or 0
        end
        local ids = K.select(p, spec.parts or (read == "time" and "clock:*" or "dial:*"))
        local w = read == "faces" and symbols(want) or items(want)
        local n = 0
        for i, x in ipairs(w) do
            local id = ids[i]
            local ok = false
            if id then
                if read == "faces" then
                    ok = face_near(p, id, K.get(p, id), x, tol)
                elseif read == "angles" then
                    ok = near(tonumber(K.get(p, id, "angle")) or 0, tonumber(x), tol, 360)
                elseif read == "time" then
                    local period = (tonumber(spec.period) or 0) > 0 and spec.period or (tonumber(K.get(p, id, "period")) or 720)
                    ok = near(tonumber(K.get(p, id)) or 0, minutes_of(x), tol, period)
                end
            end
            if ok then n = n + 1 end
        end
        return #w > 0 and n == #w, #w > 0 and n / #w or 0
    end,
})

-- ── judging an entry ────────────────────────────────────────────────────────
-- The goals tried (as a Try). An answer found: `stage:N` moves the part `lock` on to stage N+1 and marks the part
-- stage:N done; `found:N` marks the part found:N done, and the puzzle is tried again when every one is found. Then
-- the values `after_answer` (or, on a wrong try, `after_wrong`) lists are set: { part, name, value } each (part a
-- selector); the parts `release` names are let up, and those `untoggle` names are turned off (value `on`).
local function set_after(p, list)
    for _, s in ipairs(type(list) == "table" and list or {}) do
        if type(s) == "table" and s.part then
            local ids = plain_id(s.part) and { s.part } or K.select(p, s.part)
            for _, id in ipairs(ids) do K.set(p, id, s.name or "value", s.value) end
        end
    end
end

local function let_up(p, spec)
    if spec.release and spec.release ~= "" then
        for _, id in ipairs(K.select(p, spec.release)) do
            local ps = R.part_state(p, id)
            if not ps.locked then ps.down, ps.release_at = false, nil end
        end
    end
    if spec.untoggle and spec.untoggle ~= "" then
        for _, id in ipairs(K.select(p, spec.untoggle)) do
            if K.get(p, id, "on") == true then K.set(p, id, "on", false) end
        end
    end
end

-- Whether any answer not yet found holds now (for judging quietly, as an entry changes).
local function any_holds(p)
    local m = p.make
    if m.goals ~= nil and K.goal_holds(p, m.goals) then return true end
    local pid = p.def.id or p.kind
    for i, a in ipairs(type(m.answers) == "table" and m.answers or {}) do
        local id = a.id or tostring(i)
        if (a.again or not S.flags["answer." .. pid .. "." .. id]) and K.goal_holds(p, a.goals) then return true end
    end
    return false
end

local function judge(p, spec)
    if R.puzzle ~= p or p.solving then return end
    if spec.quiet and not any_holds(p) then return end
    local a = K.check(p)
    if R.puzzle ~= p or p.solving then return a end
    if a then
        local id = tostring(a.id)
        local stage = id:match("^stage:(%d+)$")
        if stage then
            K.set(p, spec.lock or "lock", "stage", tonumber(stage) + 1)
            K.set(p, id, "done", true)
        elseif id:match("^found:") then
            K.set(p, id, "done", true)
            if p.make.goals ~= nil and K.goal_holds(p, p.make.goals) then
                K.check(p)
                if R.puzzle ~= p or p.solving then return a end
            end
        end
        set_after(p, spec.after_answer)
    elseif spec.after_wrong then
        set_after(p, spec.after_wrong)
    end
    let_up(p, spec)
    return a
end

local AFTER = {
    { id = "lock", type = "part", default = "lock", group = "Judge", label = "Part holding the stage", help = "The part whose value stage counts the stages reached." },
    { id = "quiet", type = "bool", default = false, group = "Judge", label = "Tried only when an answer holds", help = "The entry is judged as it changes, and only an answer that holds is acted on; a wrong entry is not a wrong try." },
    { id = "after_answer", type = "list", group = "Judge", label = "Values set after an answer ({ part, name, value })", help = "Part values set once an answer holds: { part, name, value }." },
    { id = "after_wrong", type = "list", group = "Judge", label = "Values set after a wrong try", help = "Part values set after a wrong try: { part, name, value }." },
    { id = "release", type = "selector", group = "Judge", label = "Parts let up after a try", help = "Parts let up (out of pressed) after each try." },
    { id = "untoggle", type = "selector", group = "Judge", label = "Parts turned off after a try", help = "Parts turned off (value on false) after each try." },
}

-- lock_judge: the entry tried as the part `from` is pressed (or on the events `on`).
K.register("effect", "lock_judge", {
    schema = effect_schema({ "press" }, "enter", AFTER),
    bind = function(p, spec) listen(p, spec, function(pp) judge(pp, spec) end) end,
})

-- ── lock_keypad: keys typed into an entry ───────────────────────────────────
-- A press on a key adds its symbol (its value) to the entry part's `text` (and `keys`, the symbols one a line),
-- up to `length`; a sticky key let up takes its symbol back. `given`: the first symbols, kept. `auto`: tried as the
-- length is reached (a press raised on the part `enter`). `keyboard`: typing presses the keys of those symbols,
-- Enter presses `enter`, Backspace takes the last symbol back. `mode = "set"`: the keys toggle (the length counts
-- those on).
local function typed_set(p, entry, list)
    K.set(p, entry, "keys", table.concat(list, "\n"))
    K.set(p, entry, "text", table.concat(list))
    K.set(p, entry, "count", #list)
end

local function keys_on(p, spec)
    local n = 0
    for _, id in ipairs(K.select(p, spec.keys)) do if K.get(p, id, "on") == true then n = n + 1 end end
    return n
end

K.register("effect", "lock_keypad", {
    schema = effect_schema({ "press" }, nil, {
        { id = "keys", type = "selector", default = "key:*", group = "Keypad", label = "Keys", help = "The key parts that type (a selector)." },
        { id = "entry", type = "part", default = "lock", group = "Keypad", label = "Part holding the entry", help = "The part whose value text holds what is typed." },
        { id = "mode", type = "choice", choices = { "type", "set" }, default = "type", group = "Keypad", label = "Keys type or toggle", help = "type: each key adds its symbol; set: each key toggles on or off, and the entry is the set of those on." },
        { id = "length", type = "int", default = 0, min = 0, group = "Keypad", label = "Length (0: any)", help = "How many symbols may be typed (0: any number)." },
        { id = "auto", type = "bool", default = false, group = "Keypad", label = "Tried at the length", help = "The entry is tried as soon as it reaches the length." },
        { id = "given", type = "list", default = {}, group = "Keypad", label = "Symbols given", help = "How many symbols of the answer start typed and cannot be rubbed out." },
        { id = "keyboard", type = "bool", default = true, group = "Keypad", label = "Typed on the keyboard", help = "The keyboard types the keys' symbols too." },
        { id = "enter", type = "part", default = "enter", group = "Keypad", label = "Part that tries", help = "The part whose press tries the entry (Enter on the keyboard too)." },
        { id = "clear", type = "part", default = "clear", group = "Keypad", label = "Part that clears", help = "The part whose press rubs out the entry." },
    }),
    bind = function(p, spec)
        local given = symbols(spec.given)
        local function list_now() return split_keys(K.get(p, spec.entry, "keys")) end
        local function full(n) return (spec.length or 0) > 0 and n >= spec.length end
        local function tried() K.emit(p, "press", spec.enter, { down = false, auto = true }) end
        K.on(p, "press", function(pp, _, id, data)
            if R.puzzle ~= pp or pp.solving or id == nil then return end
            if id == spec.clear then
                typed_set(pp, spec.entry, given)
                for _, k in ipairs(K.select(pp, spec.keys)) do
                    local ps = R.part_state(pp, k)
                    if not ps.locked then ps.down = false end
                    if spec.mode == "set" and K.get(pp, k, "on") == true then K.set(pp, k, "on", false) end
                end
                return
            end
            if not among(pp, spec.keys, id) then return end
            if spec.mode == "set" then return end
            local sym = tostring(K.get(pp, id) or id)
            local list = list_now()
            local part = K.part(pp, id)
            if part and part.press == "sticky" and data.down == false then
                for i = #list, #given + 1, -1 do
                    if list[i] == sym then
                        table.remove(list, i)
                        break
                    end
                end
                typed_set(pp, spec.entry, list)
                return
            end
            if full(#list) then return end
            list[#list + 1] = sym
            typed_set(pp, spec.entry, list)
            if spec.auto and full(#list) then tried() end
        end)
        if spec.mode == "set" then
            K.on(p, "toggle", function(pp, _, id)
                if R.puzzle ~= pp or pp.solving or not among(pp, spec.keys, id) then return end
                if spec.auto and full(keys_on(pp, spec)) then tried() end
            end)
        end
        if spec.keyboard then
            K.on(p, "tick", function(pp)
                if R.puzzle ~= pp or pp.solving or R.caption then return end
                local input = R.input or {}
                for ch in tostring(input.typed or ""):gmatch(".") do
                    for _, k in ipairs(K.select(pp, spec.keys)) do
                        local part = pp.by_id[k]
                        if part and part.act and tostring(K.get(pp, k) or ""):lower() == ch:lower() then
                            R.press_part(pp, part)
                            break
                        end
                    end
                end
                for _, key in ipairs(input.keys or {}) do
                    if key == 8 and spec.mode ~= "set" then
                        local list = list_now()
                        if #list > #given then
                            table.remove(list)
                            typed_set(pp, spec.entry, list)
                        end
                    elseif key == 13 and pp.by_id[spec.enter] then
                        tried()
                    end
                end
            end)
        end
    end,
})

-- ── lock_pick: a pick per column ────────────────────────────────────────────
-- A press on a pick sets the part its value `dial` names to the pick's value (raising `step`, as a dial turned).
K.register("effect", "lock_pick", {
    schema = effect_schema({ "press" }, "pick:*", {}),
    bind = function(p, spec)
        listen(p, spec, function(pp, id)
            local dial, v = K.get(pp, id, "dial"), K.get(pp, id)
            if not dial then return end
            local from = K.get(pp, dial)
            if tostring(from) == tostring(v) then return end
            K.set(pp, dial, "value", v)
            K.emit(pp, "step", dial, { from = from, to = v, by = 1, picked = true })
        end)
    end,
})

-- ── lock_face_sound: a sound for each face ──────────────────────────────────
-- As a dial comes to a face, the sound `sounds` gives for that face (by the face, else by its place in the list).
K.register("effect", "lock_face_sound", {
    schema = effect_schema({ "step" }, "dial:*", {
        { id = "sounds", type = "list", default = {}, group = "Sounds", label = "A sound a face", help = "The sound for each face: by the face's symbol, or by its place in the list." },
        { id = "name", type = "text", default = "value", group = "Sounds", label = "Value read", help = "The dial's value read for its face." },
    }),
    bind = function(p, spec)
        listen(p, spec, function(pp, id)
            local v = K.get(pp, id, spec.name)
            local s = spec.sounds[tostring(v)] or spec.sounds[v]
            if s == nil then
                for i, x in ipairs(K.allowed(pp, id, spec.name) or {}) do
                    if tostring(x) == tostring(v) then s = spec.sounds[i] end
                end
            end
            if type(s) == "string" and s ~= "" then neo.sound(s) end
        end)
    end,
})

-- ── lock_safe: a safe's dial ────────────────────────────────────────────────
-- Each step of the dial (`from`) is a turn right (a step down: clockwise) or left; a stop is where the dial rests
-- before it turns the other way. The stops are kept as the dial's value `stops` ("R12,L30,R5"), its `angle` follows
-- its number. `keep` (0: any): with more stops than that, the oldest goes (`reset = "over"`). `click` is played each
-- step.
K.register("effect", "lock_safe", {
    schema = effect_schema({ "step" }, "dial", {
        { id = "count", type = "int", default = 40, min = 2, group = "Safe", label = "Numbers on the dial", help = "How many numbers go round the dial." },
        { id = "keep", type = "int", default = 0, min = 0, group = "Safe", label = "Stops kept (0: any)", help = "How many stops are kept; with more, the oldest goes (0: any number)." },
        { id = "right", type = "text", default = "R", group = "Safe", label = "A turn right is written", help = "The letter a turn to the right is written with in the stops." },
        { id = "left", type = "text", default = "L", group = "Safe", label = "A turn left is written", help = "The letter a turn to the left is written with in the stops." },
        { id = "click", type = "sound", group = "Safe", label = "Sound each step", help = "A sound played at each step of the dial." },
    }),
    bind = function(p, spec)
        listen(p, spec, function(pp, id, data)
            local v = tonumber(K.get(pp, id)) or 0
            K.set(pp, id, "angle", (-v * 360 / spec.count) % 360)
            local by = tonumber(data.by) or 0
            if by == 0 then return end
            local dir = by < 0 and spec.right:upper() or spec.left:upper()
            local list = stops_of(K.get(pp, id, "stops"))
            local last = list[#list]
            if last and last.dir == dir then last.n = v else list[#list + 1] = { dir = dir, n = v } end
            while spec.keep > 0 and #list > spec.keep do table.remove(list, 1) end
            local t = {}
            for i, s in ipairs(list) do t[i] = s.dir .. s.n end
            K.set(pp, id, "stops", table.concat(t, ","))
            if spec.click and spec.click ~= "" then neo.sound(spec.click) end
        end)
    end,
})

-- ── lock_clock: clocks whose hands move together ────────────────────────────
-- A clock's value is its minutes (kept within its value `period`: 720 or 1440). A step of a clock's buttons, or a
-- turn of its face dragged (the minute hand, or the hour hand: its value `drag`), moves it; `links` ({ from, to,
-- by }: clock numbers, by a factor) move others with it. `sets_clock`: as the puzzle is solved, the game clock is
-- set to the first clock's time (in a 12-hour clock, within the half of the day the game is in).
local function clock_change(p, spec, n, d, seen)
    local id = "clock:" .. n
    if seen[n] then return end
    seen[n] = true
    local period = tonumber(K.get(p, id, "period")) or 720
    if d ~= 0 then K.set(p, id, "value", ((tonumber(K.get(p, id)) or 0) + d) % period) end
    for _, l in ipairs(type(spec.links) == "table" and spec.links or {}) do
        if tonumber(l.from) == n and tonumber(l.to) then clock_change(p, spec, tonumber(l.to), d * (tonumber(l.by) or 1), seen) end
    end
end

K.register("effect", "lock_clock", {
    schema = effect_schema({ "step", "rotate" }, "clock:*", {
        { id = "links", type = "list", default = {}, group = "Clock", label = "Clocks moved together ({ from, to, by })", help = "Clocks moved together: when the from clock is set, the to clock moves by times as much." },
        { id = "sets_clock", type = "bool", default = false, group = "Clock", label = "Sets the game clock", help = "As it is solved, the game's clock is set to the first clock's time." },
    }),
    bind = function(p, spec)
        listen(p, spec, function(pp, id, data, event)
            local n = tonumber(tostring(id):match("^clock:(%d+)$"))
            if not n then return end
            local d = 0
            if event == "rotate" then
                local turn = ((tonumber(data.to) or 0) - (tonumber(data.from) or 0) + 540) % 360 - 180
                d = K.get(pp, id, "drag") == "hour" and turn * 2 or turn / 6
                d = math.floor(d + 0.5)
                clock_change(pp, spec, n, d, {})
                return
            end
            local period = tonumber(K.get(pp, id, "period")) or 720
            K.set(pp, id, "value", (tonumber(K.get(pp, id)) or 0) % period)
            d = tonumber(data.by) or 0
            local seen = { [n] = true }
            for _, l in ipairs(spec.links) do
                if tonumber(l.from) == n and tonumber(l.to) then clock_change(pp, spec, tonumber(l.to), d * (tonumber(l.by) or 1), seen) end
            end
        end)
        if spec.sets_clock then
            K.on(p, "solved", function(pp)
                local m = tonumber(K.get(pp, "clock:1")) or 0
                local period = tonumber(K.get(pp, "clock:1", "period")) or 720
                if period == 720 and S.clock and (S.clock.minute or 0) >= 720 then m = m + 720 end
                neo.clock.set(nil, neo.clock.time(m % 1440))
            end)
        end
    end,
})

-- ── lock_shuffle and lock_lit_steps: a lever lock's order ───────────────────
-- lock_shuffle: the steps of the sequence goal `goal` (its place in `goals`) put in a new order by the kit's random
-- numbers as the puzzle opens, and again on its events (`on`, none by default; "wrong": after each wrong try).
local function goal_at(p, n)
    local g = p.make.goals
    if type(g) ~= "table" then return nil end
    if g.kind then return g end
    return g[n or 1]
end

K.register("effect", "lock_shuffle", {
    schema = effect_schema({}, nil, {
        { id = "goal", type = "int", default = 1, min = 1, group = "Order", label = "The goal shuffled", help = "Which sequence goal's steps are put in a new order (its place in goals)." },
    }),
    bind = function(p, spec)
        local g = goal_at(p, spec.goal)
        if not (g and type(g.list) == "table") then return end
        local function again()
            local t = {}
            for i, x in ipairs(g.list) do t[i] = x end
            K.shuffle(t)
            for i, x in ipairs(t) do g.list[i] = x end
        end
        again()
        listen(p, spec, function() again() end)
    end,
})

-- lock_lit_steps: the parts the sequence goal `goal` has taken so far show lit; the others among `parts` do not.
K.register("effect", "lock_lit_steps", {
    schema = effect_schema({ "tick" }, nil, {
        { id = "goal", type = "int", default = 1, min = 1, group = "Order", label = "The goal shown", help = "Which sequence goal's progress is shown (its place in goals)." },
        { id = "parts", type = "selector", default = "lever:*", group = "Order", label = "Parts lit", help = "The parts lit as the goal takes them; the others among them are not." },
    }),
    bind = function(p, spec)
        K.on(p, "tick", function(pp)
            if R.puzzle ~= pp then return end
            local g = goal_at(pp, spec.goal)
            if not g then return end
            local log = K.goal_state(pp, g).log or {}
            local lit = {}
            for _, id in ipairs(log) do lit[tostring(id)] = true end
            for _, id in ipairs(K.select(pp, spec.parts)) do R.part_state(pp, id).lit = lit[id] or nil end
        end)
    end,
})

-- ── looks ───────────────────────────────────────────────────────────────────

K.register("look", "lock_key", {
    draw = function(p, part, look, on, x, y, w, h)
        local sink = on.pressed and 2 or 0
        local face, edge, ink, width = K.face(look, on)
        neo.draw.fill(x, y + sink, w, h - sink, face)
        neo.draw.frame(x, y + sink, w, h - sink, edge, width)
        ctext(look.label, x, y + sink, w, h - sink, look.size or R.theme.text_display, ink)
    end,
})

K.register("look", "lock_display", {
    draw = function(p, part, look, on, x, y, w, h)
        neo.draw.fill(x, y, w, h, look.color or { 20, 26, 22 })
        neo.draw.frame(x, y, w, h, R.theme.control_line, R.theme.line_thick)
        local text = tostring(K.get(p, part.entry or "lock", "text") or "")
        if part.mask and part.mask ~= "" then
            local n = tonumber(K.get(p, part.entry or "lock", "count")) or #text
            text = string.rep(tostring(part.mask), n)
        end
        ctext(text, x, y, w, h, look.size or 36, look.text_color or { 170, 230, 170 })
    end,
})

K.register("look", "lock_dial", {
    draw = function(p, part, look, on, x, y, w, h)
        local T = R.theme
        neo.draw.fill(x, y, w, h, look.color and R.color(look.color) or T.surface)
        neo.draw.frame(x, y, w, h, on.correct and T.success or (on.lit and T.mark or T.control_line), T.line_thick)
        ctext(look.label or "?", x, y, w, h, look.size or 40, look.text_color or T.text)
    end,
})

K.register("look", "lock_arrow", {
    draw = function(p, part, look, on, x, y, w, h)
        local c = look.color or ((on.hover or on.pressed) and R.theme.scene_title or R.theme.scene_text)
        if part.dir == "down" then
            neo.draw.poly({ x + 10, y + 4, x + w - 10, y + 4, x + w / 2, y + h - 4 }, c, true, 1)
        else
            neo.draw.poly({ x + w / 2, y + 4, x + w - 10, y + h - 4, x + 10, y + h - 4 }, c, true, 1)
        end
    end,
})

K.register("look", "lock_pick", {
    draw = function(p, part, look, on, x, y, w, h)
        local picked = tostring(K.get(p, tostring(K.get(p, part.id, "dial")))) == tostring(K.get(p, part.id))
        local face, edge, ink, width = K.face(look, { pressed = on.pressed, lit = on.lit, hover = on.hover, picked = picked })
        neo.draw.fill(x, y, w, h, face)
        neo.draw.frame(x, y, w, h, edge, picked and 3 or width)
        ctext(look.label, x, y, w, h, look.size or 22, ink)
    end,
})

local function around(cx, cy, r, deg)
    local a = math.rad(deg - 90)
    return cx + r * math.cos(a), cy + r * math.sin(a)
end

local function circle_poly(cx, cy, r, n)
    local pts = {}
    for i = 0, (n or 24) - 1 do
        local x, y = around(cx, cy, r, i * 360 / (n or 24))
        pts[#pts + 1] = math.floor(x + 0.5)
        pts[#pts + 1] = math.floor(y + 0.5)
    end
    return pts
end

-- A ring of faces round the middle of its box, the face now at the top under a mark; `inner` is the next ring's
-- radius (its faces sit between).
K.register("look", "lock_ring", {
    draw = function(p, part, look, on, x, y, w, h)
        local cx, cy, r = x + w / 2, y + h / 2, w / 2
        local T = R.theme
        neo.draw.circle(cx, cy, r, look.color and R.color(look.color) or (on.hover and T.raised or T.surface), true)
        neo.draw.circle(cx, cy, r, on.correct and T.success or T.control_line, false)
        local list = K.allowed(p, part.id) or {}
        local now = 1
        for i, v in ipairs(list) do if tostring(v) == tostring(K.get(p, part.id)) then now = i end end
        local mid = (r + (part.inner or 0)) / 2
        local size = math.max(12, math.floor((r - (part.inner or 0)) * 0.6))
        for i, v in ipairs(list) do
            local fx, fy = around(cx, cy, mid, (i - now) * 360 / #list)
            ctext(v, fx - size, fy - size / 2, size * 2, size, size, i == now and T.mark or (look.text_color or T.text))
        end
        neo.draw.poly({ cx - 6, y - 10, cx + 6, y - 10, cx, y - 1 }, T.mark, true, 1)
    end,
})

-- A dial turned to any angle: a knob with a pointer.
K.register("look", "lock_knob", {
    draw = function(p, part, look, on, x, y, w, h)
        local cx, cy, r = x + w / 2, y + h / 2, math.min(w, h) / 2
        local T = R.theme
        neo.draw.circle(cx, cy, r, look.color and R.color(look.color) or T.surface, true)
        neo.draw.circle(cx, cy, r, on.correct and T.success or T.control_line, false)
        local px, py = around(cx, cy, r - 6, tonumber(K.get(p, part.id, "angle")) or 0)
        neo.draw.line(cx, cy, px, py, look.text_color or T.mark, 4)
    end,
})

-- A safe's dial: its numbers round the edge, the number now at the top under the mark.
K.register("look", "lock_safe", {
    draw = function(p, part, look, on, x, y, w, h)
        local cx, cy, r = x + w / 2, y + h / 2, math.min(w, h) / 2
        local n = math.max(2, tonumber(part.count) or 40)
        local v = tonumber(K.get(p, part.id)) or 0
        local T = R.theme
        neo.draw.circle(cx, cy, r, look.color and R.color(look.color) or T.surface, true)
        neo.draw.circle(cx, cy, r, on.hover and T.accent or T.control_line, false)
        local every = tonumber(part.label_every) or (n > 20 and 5 or 1)
        for k = 0, n - 1 do
            local deg = (k - v) * 360 / n
            local ax, ay = around(cx, cy, r - 2, deg)
            local bx, by = around(cx, cy, r - (k % every == 0 and 14 or 8), deg)
            neo.draw.line(ax, ay, bx, by, T.muted, T.line_thin)
            if k % every == 0 then
                local tx, ty = around(cx, cy, r - 30, deg)
                ctext(k, tx - 20, ty - 10, 40, 20, look.size or T.text_body, look.text_color or T.text)
            end
        end
        neo.draw.circle(cx, cy, r * 0.35, T.raised, true)
        ctext(v, cx - 40, cy - 16, 80, 32, T.text_display, T.mark)
        neo.draw.poly({ cx - 8, y - 14, cx + 8, y - 14, cx, y - 2 }, T.mark, true, 1)
    end,
})

K.register("look", "lock_clock", {
    draw = function(p, part, look, on, x, y, w, h)
        local m = tonumber(K.get(p, part.id)) or 0
        local period = tonumber(K.get(p, part.id, "period")) or 720
        if part.digital then
            neo.draw.fill(x, y, w, h, look.color and R.color(look.color) or { 16, 20, 18 })
            neo.draw.frame(x, y, w, h, on.correct and R.theme.success or R.theme.control_line, R.theme.line_thick)
            local hh = math.floor(m / 60) % (period == 720 and 12 or 24)
            if period == 720 and hh == 0 then hh = 12 end
            ctext(string.format("%d:%02d", hh, m % 60), x, y, w, h, look.size or math.floor(h * 0.5), look.text_color or { 170, 230, 170 })
            return
        end
        local cx, cy, r = x + w / 2, y + h / 2, math.min(w, h) / 2
        neo.draw.circle(cx, cy, r, look.color and R.color(look.color) or { 230, 226, 210 }, true)
        neo.draw.circle(cx, cy, r, on.correct and R.theme.success or (on.hover and R.theme.accent or { 60, 50, 40 }), false)
        for k = 1, 12 do
            local ax, ay = around(cx, cy, r - 3, k * 30)
            local bx, by = around(cx, cy, r - (k % 3 == 0 and 14 or 8), k * 30)
            neo.draw.line(ax, ay, bx, by, { 60, 50, 40 }, 2)
            if k % 3 == 0 then
                local tx, ty = around(cx, cy, r - 28, k * 30)
                ctext(k, tx - 16, ty - 10, 32, 20, look.size or 18, look.text_color or { 40, 30, 20 })
            end
        end
        local hx, hy = around(cx, cy, r * 0.5, (m % 720) / 2)
        neo.draw.line(cx, cy, hx, hy, { 30, 24, 20 }, 6)
        local mx, my = around(cx, cy, r * 0.8, (m % 60) * 6)
        neo.draw.line(cx, cy, mx, my, { 30, 24, 20 }, 3)
        neo.draw.circle(cx, cy, 5, "red", true)
    end,
})

-- A lever in its slot: up, or pulled down while lit or pressed.
K.register("look", "lock_lever", {
    draw = function(p, part, look, on, x, y, w, h)
        local down = on.lit or on.pressed
        neo.draw.fill(x + w / 2 - 6, y + 10, 12, h - 20, { 20, 20, 24 })
        local ky = down and (y + h - 40) or (y + 4)
        neo.draw.fill(x + 6, ky, w - 12, 36, look.color and R.color(look.color) or (down and { 200, 170, 60 } or { 120, 124, 136 }))
        neo.draw.frame(x + 6, ky, w - 12, 36, on.hover and R.theme.accent or R.theme.control_line, R.theme.line_thin)
        if look.label and look.label ~= "" then ctext(look.label, x, y + h, w, 24, look.size or R.theme.text_body, look.text_color or R.theme.scene_text) end
    end,
})

-- ── shared by the presets ───────────────────────────────────────────────────
local function button(id, x, y, w, h, label)
    return { id = id, x = x, y = y, w = w, h = h, label = label, look_kind = "button_face", takes = { "press" } }
end

-- The answers and goals of a lock: `answer` (or `stages`, answered in turn; or `found`, each marked found), and
-- `answers` (more, each { answer, outcome, id, again }), as lock_code predicates `base` fills in.
local function lock_rules(o, base, m, lamp_at)
    local function code(answer, stage)
        local g = { kind = "lock_code", answer = answer, stage = stage }
        for k, v in pairs(base) do g[k] = v end
        return g
    end
    local answers = {}
    local stages = type(o.stages) == "table" and #o.stages > 0 and o.stages or nil
    local found = type(o.found) == "table" and #o.found > 0 and o.found or nil
    m.parts = m.parts or {}
    if stages then
        for k = 1, #stages - 1 do
            answers[#answers + 1] = { id = "stage:" .. k, goals = code(stages[k], k), outcome = "none" }
        end
        m.goals = code(stages[#stages], #stages)
        if #stages > 1 then
            for k = 1, #stages do
                local x, y = lamp_at(k, #stages)
                m.parts[#m.parts + 1] = { id = "stage:" .. k, x = x, y = y, w = 18, h = 18, color = R.theme.control,
                    values = { done = false }, looks = { by_done = { ["true"] = { color = R.theme.mark } } } }
            end
        end
    elseif found then
        for k, a in ipairs(found) do
            answers[#answers + 1] = { id = "found:" .. k, goals = code(a), outcome = "none", again = true }
            local x, y = lamp_at(k, #found)
            m.parts[#m.parts + 1] = { id = "found:" .. k, x = x - 30, y = y - 6, w = 78, h = 26, color = R.theme.control, label = "?",
                values = { done = false }, looks = { by_done = { ["true"] = { color = R.theme.success, label = (type(a) ~= "table" or a[1] ~= nil) and table.concat(symbols(a)) or "*" } } } }
        end
        m.goals = { kind = "values", select = "found:*", value = true, name = "done" }
    else
        m.goals = code(o.answer)
    end
    for i, a in ipairs(type(o.answers) == "table" and o.answers or {}) do
        if type(a) == "table" then
            answers[#answers + 1] = { id = a.id or ("more:" .. i), goals = code(a.answer), outcome = a.outcome or "none", again = a.again }
        end
    end
    m.answers = answers
    m.check, m.try = "try", false
    if (o.lose_tries or 0) > 0 then m.lose = { tries = o.lose_tries, outcome = o.lose_outcome or "reset" } end
end

local LOSE = {
    { id = "lose_tries", type = "int", default = 0, min = 0, by_level = true, group = "Losing", label = "Lost after wrong tries (0: never)", help = "So many wrong tries lose the puzzle (0: never)." },
    { id = "lose_outcome", type = "answer", default = "reset", group = "Losing", label = "Outcome on losing", help = "What happens as it is lost (an outcome; reset by default)." },
}

local ANSWERS = {
    { id = "answers", type = "list", default = {}, group = "Answers", label = "More answers ({ answer, outcome, id, again })", help = "Other answers, each with its own goals or answer and its own outcome (a flag, a reward, or the solve)." },
}

local function schema_of(...)
    local out = {}
    for _, list in ipairs({ ... }) do
        for _, o in ipairs(list) do out[#out + 1] = o end
    end
    return out
end

-- ── keypad ──────────────────────────────────────────────────────────────────
-- Keys in a grid (`keys`: symbols, or tables { symbol, label, picture, frame, color, x, y, w, h, press, sounds,
-- looks }), a display, Clear and Enter (or tried at the length), typed on the keyboard too. Answers: `answer`
-- (data; computed answers as above), `stages` (in turn), `found` (a found list), `answers` (more, with outcomes);
-- `toggle`: keys pressed together in no order, the answer a set.
-- The answer, for the solver: the codes still wanted (the stages from the one reached, the found list's codes not
-- yet found, or the answer), each pressed key by key (the key whose symbol it is; keys pressed together are set) and
-- entered where there is an Enter key. A computed answer: none.
local function keypad_answer(p)
    local d = p.def or {}
    local codes = {}
    if type(d.stages) == "table" and #d.stages > 0 then
        local at = tonumber(K.get(p, "lock", "stage")) or 1
        for k = at, #d.stages do codes[#codes + 1] = d.stages[k] end
    elseif type(d.found) == "table" and #d.found > 0 then
        for k, c in ipairs(d.found) do
            if K.get(p, "found:" .. k, "done") ~= true then codes[#codes + 1] = c end
        end
    else
        codes[1] = d.answer
    end
    local key_of = {}
    for k = 1, 400 do
        local v = K.get(p, "key:" .. k, "value")
        if v == nil then break end
        if key_of[tostring(v)] == nil then key_of[tostring(v)] = "key:" .. k end
    end
    local out = {}
    for _, c in ipairs(codes) do
        if type(c) == "table" and c[1] == nil then return nil end
        for _, sym in ipairs(symbols(c)) do
            local key = key_of[tostring(sym)]
            if not key then return nil end
            out[#out + 1] = "click puzzle:" .. key
        end
        if K.solve_target("enter") then out[#out + 1] = "click puzzle:enter" end
        out[#out + 1] = "wait 200"
    end
    return out
end

K.preset("keypad", {
    solve = function(p) return keypad_answer(p) end,
    about = "A keypad of any keys, laid out in a grid or placed anywhere, with a display, Clear and Enter (or checked at the code's length), several answers, stages and a mask.",
    player = "Presses keys to type a code, then Enter.",
    examples = { "a door code", "an alarm panel", "a phone dialed", "symbol tiles pressed on a wall", "keys pressed together as a chord" },
    start = { title = "Keypad", answer = "1234" },
    schema = schema_of({
        { id = "keys", type = "answer", default = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0" }, group = "Keys", label = "Keys (a text, a key a character; or a list)", help = "The keys, in order: a text (a key a character) or a list of symbols or tables { symbol, label, picture, color, x, y, w, h }." },
        { id = "columns", type = "int", default = 3, min = 1, group = "Keys", label = "Keys a row", help = "How many keys stand in a row." },
        { id = "key_w", type = "int", default = 64, min = 8, group = "Keys", label = "Key width", help = "A key's width." },
        { id = "key_h", type = "int", default = 64, min = 8, group = "Keys", label = "Key height", help = "A key's height." },
        { id = "gap", type = "int", default = 12, min = 0, group = "Keys", label = "Gap", help = "The space between keys." },
        { id = "x", type = "int", group = "Keys", label = "Left (none: in the middle)", help = "The keypad's left edge (none: centered)." },
        { id = "y", type = "int", group = "Keys", label = "Top (none: in the middle)", help = "The keypad's top (none: centered)." },
        { id = "toggle", type = "bool", default = false, group = "Keys", label = "Keys pressed together (a set)", help = "The keys toggle on and off instead of typing, and the answer is the set of keys on, in any order." },
        { id = "keyboard", type = "bool", default = true, group = "Keys", label = "Typed on the keyboard", help = "The keyboard types the keys' symbols too." },
        { id = "display", type = "bool", default = true, group = "Entry", label = "Display", help = "A display shows what has been typed." },
        { id = "mask", type = "text", default = "", group = "Entry", label = "Shown hidden as (a character)", help = "Each typed symbol is shown as this character." },
        { id = "length", type = "int", default = 0, min = 0, group = "Entry", label = "Length (0: the answer's)", help = "How many symbols may be typed (0: the answer's length)." },
        { id = "enter_key", type = "bool", default = true, group = "Entry", label = "Enter key", help = "An Enter key that tries what was typed." },
        { id = "clear_key", type = "bool", default = true, group = "Entry", label = "Clear key", help = "A Clear key that rubs out what was typed." },
        { id = "auto", type = "bool", group = "Entry", label = "Tried at the length (default: without Enter)", help = "It is tried as soon as the length is typed (by default, when there is no Enter key)." },
        { id = "given", type = "int", default = 0, min = 0, by_level = true, group = "Entry", label = "Symbols given", help = "How many symbols of the answer start typed and cannot be rubbed out." },
        { id = "enter_label", type = "text", group = "Entry", label = "Enter's label", help = "The Enter key's label." },
        { id = "clear_label", type = "text", group = "Entry", label = "Clear's label", help = "The Clear key's label." },
        { id = "answer", type = "answer", group = "Answers", label = "Answer", help = "The code: a text, a list, or a computed answer (from a variable, a formula)." },
        { id = "stages", type = "list", group = "Answers", label = "Stages (answers in turn)", help = "Codes typed one after the other; the puzzle is solved after the last." },
        { id = "found", type = "list", group = "Answers", label = "Answers to find (all)", help = "Codes found in any order; the puzzle is solved when all are found." },
    }, ANSWERS, LOSE),
    expand = function(o)
        local a = R.area
        local keys = symbols(o.keys)
        local first = (type(o.stages) == "table" and o.stages[1]) or (type(o.found) == "table" and o.found[1]) or o.answer
        local static = type(first) ~= "table" or first[1] ~= nil
        local length = o.length
        if (length or 0) == 0 and static and first ~= nil then length = #symbols(first) end
        local given = {}
        if static and first ~= nil then
            local s = symbols(first)
            for i = 1, math.min(#s, o.given or 0) do given[i] = tostring(s[i]) end
        end
        local cols = o.columns
        local kw, kh, gap = o.key_w, o.key_h, o.gap
        local rows = math.ceil(#keys / cols)
        local gw = cols * kw + (cols - 1) * gap
        local gh = rows * kh + (rows - 1) * gap
        local nbuttons = (o.clear_key and 1 or 0) + (o.enter_key and 1 or 0)
        local total = (o.display and 72 or 0) + gh + (nbuttons > 0 and 60 or 0)
        local x0 = o.x or math.floor((a.w - gw) / 2)
        local y = o.y or (math.floor((a.h - total) / 2) + 20)
        local parts = { { id = "lock", x = 0, y = 0, w = 0, h = 0,
            values = { text = table.concat(given), keys = table.concat(given, "\n"), count = #given, stage = 1 } } }
        if o.display then
            parts[#parts + 1] = { id = "display", x = x0, y = y, w = gw, h = 56, look_kind = "lock_display", mask = o.mask, entry = "lock" }
            y = y + 72
        end
        for k, key in ipairs(keys) do
            local sym = face_symbol(key)
            local col, row = (k - 1) % cols, math.floor((k - 1) / cols)
            local t = { id = "key:" .. k, x = x0 + col * (kw + gap), y = y + row * (kh + gap), w = kw, h = kh,
                look_kind = "lock_key", value = sym, label = sym }
            if type(key) == "table" then
                for f, v in pairs(key) do
                    if f ~= "symbol" and f ~= "value" and f ~= "id" then t[f] = v end
                end
            end
            t.label = t.label ~= nil and t.label or sym
            if o.toggle then
                t.values = { on = false }
                t.takes = { { take = "toggle", name = "on", show = "pressed" } }
            else
                t.takes = { "press" }
            end
            parts[#parts + 1] = t
        end
        y = y + gh + 16
        local bw = nbuttons == 2 and math.floor((gw - gap) / 2) or gw
        local bx = x0
        if o.clear_key then
            parts[#parts + 1] = button("clear", bx, y, bw, 44, o.clear_label or R.say_text("clear"))
            bx = bx + bw + gap
        end
        if o.enter_key then parts[#parts + 1] = button("enter", bx, y, bw, 44, o.enter_label or R.say_text("enter")) end
        local m = { parts = parts }
        local auto = o.auto
        if auto == nil then auto = not o.enter_key end
        local clear_entry = { { part = "lock", name = "text", value = table.concat(given) },
            { part = "lock", name = "keys", value = table.concat(given, "\n") }, { part = "lock", name = "count", value = #given } }
        m.effects = {
            { kind = "lock_keypad", keys = "key:*", entry = "lock", mode = o.toggle and "set" or "type", length = length or 0,
                auto = auto, given = given, keyboard = o.keyboard, enter = "enter", clear = "clear" },
            { kind = "lock_judge", from = "enter", lock = "lock", after_answer = clear_entry, after_wrong = clear_entry,
                release = "key:*", untoggle = o.toggle and "key:*" or nil },
        }
        lock_rules(o, { read = o.toggle and "set" or "typed", entry = "lock", parts = "key:*" }, m, function(k, n)
            return x0 + gw + 24, (o.y or 120) + (k - 1) * 30
        end)
        return m
    end,
})

-- ── dials ───────────────────────────────────────────────────────────────────
-- Dials of faces (`faces`: symbols, or tables { symbol, label, picture, frame, color, sound }; `dials`: a table a
-- dial with its own `faces`, `start`, `x`, `y`, `w`, `h`), turned by `turn`: arrows, face (a click on it), halves
-- (top on, bottom back), right_click, drag (up or down), free (any angle, dragged round), column (every face shown,
-- one picked), rings (concentric rings, turned by clicks, right click back). `links` ({ from, to, by }) turn others
-- with a dial. `rounds`: answers in turn. `given`, `tolerance`, and Try (`check = "try"`) or solved as soon as right
-- (`check = "auto"`).
-- Answers, for the solver, of the dials turned in ways a click on a dial's middle does not do: free angles (each
-- knob dragged round by the shortest way to its angle) and rings (each ring clicked on its band as often as its
-- face is steps away), then Try where there is one. Other ways: none (the solver searches).
local function dials_answer(p)
    local d = p.def or {}
    local turn = d.turn or "arrows"
    if turn ~= "free" and turn ~= "rings" then return nil end
    local want = d.answer
    if type(d.rounds) == "table" and #d.rounds > 0 then
        want = d.rounds[tonumber(K.get(p, "lock", "stage")) or 1]
    end
    if want == nil or (type(want) == "table" and want[1] == nil) then return nil end
    want = turn == "free" and items(want) or symbols(want)
    local out = {}
    local n = 0
    while K.get(p, "dial:" .. (n + 1), "value") ~= nil or K.get(p, "dial:" .. (n + 1), "angle") ~= nil do n = n + 1 end
    for i = 1, n do
        local id = "dial:" .. i
        if want[i] ~= nil then
            if turn == "free" then
                local cur = tonumber(K.get(p, id, "angle")) or 0
                local by = ((tonumber(want[i]) - cur + 540) % 360) - 180
                for _, c in ipairs(K.solve_turn(id, cur, by, 0.8) or {}) do out[#out + 1] = c end
            else
                local part = p.by_id and p.by_id[id] or {}
                local list = part.allowed
                if type(list) ~= "table" then return nil end
                local at, to
                for k, v in ipairs(list) do
                    if tostring(v) == tostring(K.get(p, id, "value")) then at = k end
                    if tostring(v) == tostring(want[i]) then to = k end
                end
                if not at or not to then return nil end
                local step = d.reverse and -1 or 1
                local fwd = ((to - at) * step) % #list
                local x, y, w = K.solve_box(id)
                if not x then return nil end
                local inner = tonumber(part.inner)
                local band = inner and (w / 2 - inner) or (w / 2) * 0.2
                local px, py = math.floor(x + w / 2 + 0.5), math.floor(y + band / 2 + 0.5)
                local back = #list - fwd
                for _ = 1, math.min(fwd, back) do out[#out + 1] = string.format("%s %d %d", fwd <= back and "click" or "right", px, py) end
            end
        end
    end
    return K.solve_try(out)
end

K.preset("dials", {
    solve = function(p) return dials_answer(p) end,
    about = "Dials of faces (symbols, pictures or sprite frames) stepped by arrows, halves, clicks or drags; free angles, linked dials, rounds, concentric rings and a start by chance.",
    player = "Turns each dial until the right faces line up.",
    examples = { "a combination lock", "a cryptex of letter rings", "rings of symbols on a wheel", "a box with picture dials" },
    start = { title = "Dials", answer = "372" },
    schema = schema_of({
        { id = "count", type = "int", default = 0, min = 0, group = "Dials", label = "Dials (0: the answer's length)", help = "How many dials (0: the answer's length)." },
        { id = "faces", type = "answer", default = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" }, group = "Dials", label = "Faces (a text, a face a character; or a list)", help = "The faces every dial shows, in order: a text (a face a character) or a list of symbols or tables { symbol, label, picture, frame, color, sound }." },
        { id = "dials", type = "list", group = "Dials", label = "Each dial ({ faces, start, x, y, w, h })", help = "Each dial on its own, with its own faces, start and place." },
        { id = "start", type = "answer", group = "Dials", label = "Faces they start at (a text or a list)", help = "The faces the dials start at." },
        { id = "random_start", type = "bool", default = false, group = "Dials", label = "Start at faces drawn by chance",
            help = "Each dial that is not given starts at a face drawn by the kit's random numbers (the same for the same seed); a reset puts them back to the faces drawn." },
        { id = "random_right", type = "bool", default = false, group = "Dials", label = "A chance start may already be right",
            help = "False: the faces are drawn again (up to 20 times) while every dial would start right." },
        { id = "turn", type = "choice", default = "arrows", choices = { "arrows", "face", "halves", "right_click", "drag", "free", "column", "rings" },
            group = "Dials", label = "Turned by", help = "arrows: arrows by each dial; face: a click on it; halves: top half on, bottom half back; right_click: back with the right button; drag: up or down; free: dragged round to any angle; column: every face shown, one picked; rings: concentric rings." },
        { id = "reverse", type = "bool", default = false, group = "Dials", label = "Up turns back", help = "Turning up (or on) steps a dial back instead." },
        { id = "wrap", type = "bool", default = true, group = "Dials", label = "Wrap round", help = "A dial goes round from its last face to its first." },
        { id = "drag_step", type = "int", default = 24, min = 1, group = "Dials", label = "Drag points a face", help = "How far a drag moves to step a dial by one face." },
        { id = "links", type = "list", default = {}, group = "Dials", label = "Linked dials ({ from, to, by })", help = "Dials turned together: turning the from dial turns the to dial by times as many faces." },
        { id = "face_sounds", type = "list", default = {}, group = "Dials", label = "A sound a face", help = "The sound for each face, played as a dial comes to it." },
        { id = "dial_w", type = "int", default = 64, min = 8, group = "Layout", label = "Dial width", help = "A dial's width." },
        { id = "dial_h", type = "int", default = 80, min = 8, group = "Layout", label = "Dial height", help = "A dial's height." },
        { id = "gap", type = "int", default = 14, min = 0, group = "Layout", label = "Gap", help = "The space between dials." },
        { id = "x", type = "int", group = "Layout", label = "Left (none: in the middle)", help = "The dials' left edge (none: centered)." },
        { id = "y", type = "int", group = "Layout", label = "Top (none: in the middle)", help = "The dials' top (none: centered)." },
        { id = "answer", type = "answer", group = "Answers", label = "Answer (faces, or angles)", help = "The faces wanted, in order (or the angles, turned free)." },
        { id = "rounds", type = "list", group = "Answers", label = "Rounds (answers in turn)", help = "Answers wanted one after the other; the puzzle is solved after the last." },
        { id = "round_reset", type = "bool", default = false, group = "Answers", label = "Dials go back after a round", help = "The dials go back to their start after each round." },
        { id = "given", type = "int", default = 0, min = 0, by_level = true, group = "Answers", label = "Dials given", help = "How many dials start set right and fixed, counted from the first." },
        { id = "tolerance", type = "number", default = 0, min = 0, by_level = true, group = "Answers", label = "Tolerance (faces, or degrees)", help = "How many faces (or degrees, turned free) a dial may be off and still count." },
        { id = "check", type = "choice", default = "try", choices = { "try", "auto" }, group = "Answers", label = "Judged", help = "try: judged when Try (or the handle) is pressed; auto: solved as soon as it is right." },
        { id = "try_label", type = "text", group = "Answers", label = "Try's label", help = "The Try button's label." },
    }, ANSWERS, LOSE),
    expand = function(o)
        local a = R.area
        local turn = o.turn
        local free = turn == "free"
        local first = (type(o.rounds) == "table" and o.rounds[1]) or o.answer
        local static = type(first) ~= "table" or first[1] ~= nil
        local want = static and items(type(first) == "table" and first or (first ~= nil and (free and first or symbols(first)) or nil)) or {}
        local per = type(o.dials) == "table" and o.dials or {}
        local n = o.count
        if n == 0 then n = math.max(#per, #want, (first == nil) and 4 or 0) end
        if n == 0 then n = 4 end
        local starts = symbols(o.start)
        local dw, dh, gap = o.dial_w, o.dial_h, o.gap
        local rings = turn == "rings"
        if rings or free then dw, dh = math.max(dw, 120), math.max(dh, 120) end
        local total = n * dw + (n - 1) * gap
        local x0 = o.x or math.floor((a.w - total) / 2)
        local y0 = o.y or (math.floor(a.h / 2) - 60)
        local parts, takes = {}, {}
        local face_sounds = {}
        local ring_r = rings and math.floor(math.min(a.w, a.h - 160) / 2) - 10 or 0
        local after_round = {}
        for i = 1, n do
            local d = type(per[i]) == "table" and per[i] or {}
            local faces = symbols(d.faces or o.faces)
            local list, looks = {}, { by_value = {} }
            for k, f in ipairs(faces) do
                local sym = face_symbol(f)
                list[k] = sym
                local l = { label = sym }
                if type(f) == "table" then
                    for kk, v in pairs(f) do
                        if kk == "picture" or kk == "frame" or kk == "color" or kk == "label" or kk == "text_color" or kk == "warp" then l[kk] = v end
                    end
                    if f.sound then face_sounds[sym] = f.sound end
                end
                looks.by_value[sym] = l
            end
            local id = "dial:" .. i
            local fixed = i <= (o.given or 0) and want[i] ~= nil
            local start = d.start ~= nil and tostring(d.start) or (starts[i] ~= nil and tostring(starts[i])) or list[1]
            if fixed then start = free and want[i] or tostring(want[i]) end
            local x = d.x or (x0 + (i - 1) * (dw + gap))
            local t = { id = id, x = x, y = d.y or (y0 + 40), w = d.w or dw, h = d.h or dh, look_kind = "lock_dial",
                looks = looks, correct = fixed or nil }
            if o.random_start and not fixed then
                t.chance_faces = free and "angle" or list
                t.chance_answer = want[i]
            end
            if not o.wrap then t.wrap = false end
            if free then
                t.look_kind, t.angle = "lock_knob", tonumber(start) or 0
                if not fixed then takes[#takes + 1] = { take = "rotate", parts = id, by = "drag", free = true, snap = false, spin = false } end
                after_round[#after_round + 1] = { part = id, name = "angle", value = t.angle }
            else
                t.value, t.allowed = start, list
                after_round[#after_round + 1] = { part = id, name = "value", value = start }
            end
            if rings then
                local r = ring_r - (i - 1) * math.floor(ring_r / (n + 1))
                local cx = o.x and (o.x + ring_r) or math.floor(a.w / 2)
                local cy = o.y and (o.y + ring_r) or (math.floor(a.h / 2) - 20)
                t.x, t.y, t.w, t.h = cx - r, cy - r, 2 * r, 2 * r
                t.inner = r - math.floor(ring_r / (n + 1))
                t.look_kind = "lock_ring"
                t.poly = circle_poly(cx, cy, r, 32)
            end
            parts[#parts + 1] = t
            if not fixed and not free then
                local step = o.reverse and -1 or 1
                if turn == "arrows" then
                    parts[#parts + 1] = { id = "up:" .. i, x = t.x, y = t.y - 40, w = t.w, h = 34, look_kind = "lock_arrow", dir = "up",
                        takes = { { take = "cycle", target = id, step = step, wrap = o.wrap } } }
                    parts[#parts + 1] = { id = "down:" .. i, x = t.x, y = t.y + t.h + 6, w = t.w, h = 34, look_kind = "lock_arrow", dir = "down",
                        takes = { { take = "cycle", target = id, step = -step, wrap = o.wrap } } }
                elseif turn == "face" then
                    t.takes = { { take = "cycle", step = step, wrap = o.wrap } }
                elseif turn == "halves" then
                    t.takes = { { take = "cycle", step = step, wrap = o.wrap, areas = "halves" } }
                elseif turn == "right_click" or turn == "rings" then
                    t.takes = { { take = "cycle", step = step, wrap = o.wrap, areas = "right_click" } }
                elseif turn == "drag" then
                    t.takes = { { take = "cycle", step = step, wrap = o.wrap, drag_to_turn = true, drag_step = o.drag_step } }
                elseif turn == "column" then
                    t.h = 0
                    t.look_kind = nil
                    for k, sym in ipairs(list) do
                        local l = looks.by_value[sym] or {}
                        parts[#parts + 1] = { id = "pick:" .. i .. ":" .. k, x = t.x, y = (d.y or y0) + (k - 1) * 40, w = t.w, h = 34,
                            look_kind = "lock_pick", label = l.label or sym, picture = l.picture, frame = l.frame,
                            values = { value = sym, dial = id }, takes = { "press" } }
                    end
                end
            end
        end
        local check_auto = o.check == "auto"
        if not check_auto then
            local cx = math.floor(a.w / 2)
            local ty = rings and (a.h - 150) or (turn == "column" and (y0 + 40 * 11) or (y0 + 40 + dh + 50))
            if turn == "column" then
                local most = 0
                for i = 1, n do most = math.max(most, #symbols((type(per[i]) == "table" and per[i].faces) or o.faces)) end
                ty = y0 + most * 40 + 16
            end
            parts[#parts + 1] = button("try", cx - 60, math.min(ty, a.h - 140), 120, 34, o.try_label or R.say_text("try"))
        end
        parts[#parts + 1] = { id = "lock", x = 0, y = 0, w = 0, h = 0, values = { stage = 1 } }
        local m = { parts = parts, takes = takes }
        m.effects = {}
        for _, l in ipairs(o.links) do
            if type(l) == "table" and tonumber(l.from) and tonumber(l.to) then
                m.effects[#m.effects + 1] = { kind = "step_targets", on = "step", from = "dial:" .. l.from, targets = "dial:" .. l.to,
                    by = tonumber(l.by) or 1, self = false }
            end
        end
        local sounds = {}
        for k, v in pairs(o.face_sounds) do sounds[k] = v end
        for k, v in pairs(face_sounds) do sounds[k] = v end
        if next(sounds) then m.effects[#m.effects + 1] = { kind = "lock_face_sound", on = "step", from = "dial:*", sounds = sounds } end
        if turn == "column" then m.effects[#m.effects + 1] = { kind = "lock_pick", from = "pick:*" } end
        m.effects[#m.effects + 1] = { kind = "lock_judge", on = check_auto and { free and "rotate" or "step" } or { "press" },
            from = check_auto and "dial:*" or "try", lock = "lock", quiet = check_auto,
            after_answer = o.round_reset and after_round or nil }
        local o2 = { answer = o.answer, stages = o.rounds, answers = o.answers, lose_tries = o.lose_tries, lose_outcome = o.lose_outcome }
        lock_rules(o2, { read = free and "angles" or "faces", parts = "dial:*", tolerance = o.tolerance }, m, function(k)
            return 20 + (k - 1) * 28, 56
        end)
        return m
    end,
    -- (A start by chance: drawn as the puzzle opens, after its seed is set; a reset puts the same faces back.)
    enter = function(p)
        local drawn = {}
        local list = {}
        for _, t in ipairs(type(p.make.parts) == "table" and p.make.parts or {}) do
            if type(t) == "table" and t.chance_faces then list[#list + 1] = t end
        end
        if #list == 0 then return end
        for _ = 1, 20 do
            local all_right = true
            for _, t in ipairs(list) do
                local v
                if t.chance_faces == "angle" then
                    v = (K.random(24) - 1) * 15
                    if not (tonumber(t.chance_answer) and math.abs(v - tonumber(t.chance_answer)) % 360 == 0) then all_right = false end
                else
                    v = t.chance_faces[K.random(#t.chance_faces)]
                    if t.chance_answer == nil or tostring(v) ~= tostring(t.chance_answer) then all_right = false end
                end
                drawn[t.id] = v
            end
            if not all_right or p.def.random_right then break end
        end
        local kept = {}
        for _, t in ipairs(list) do
            kept[#kept + 1] = { id = t.id, name = t.chance_faces == "angle" and "angle" or "value", value = drawn[t.id] }
            K.set(p, t.id, kept[#kept].name, drawn[t.id])
        end
        p.state.dials_drawn = kept
    end,
    reset = function(p)
        for _, d in ipairs(p.state.dials_drawn or {}) do K.set(p, d.id, d.name, d.value) end
    end,
})

-- ── safe_dial ───────────────────────────────────────────────────────────────
-- One dial of numbers turned either way: a click on its right half turns it right (clockwise), on its left half
-- left; or it is dragged up or down. The answer is its stops with their directions ("R12 L30 R5"); the handle tries
-- it (or it opens as it is right: `check = "auto"`). `reset`: "wrong" (a wrong try starts the stops again),
-- "over" (only the last stops count), "none".
-- The answer, for the solver: each stop of the answer (as "R7 L9 R6") reached by clicks on the dial's halves (the
-- right half turns it right) or the buttons (a click left, a right click right), a full turn where the dial is at
-- the number already, then the handle where there is one. A dial turned by dragging, or a computed answer: none.
local function safe_answer(p)
    local d = p.def or {}
    local turn = d.turn or "halves"
    if turn ~= "halves" and turn ~= "right_click" then return nil end
    if type(d.answer) == "table" and d.answer[1] == nil then return nil end
    local allowed = p.by_id and p.by_id.dial and p.by_id.dial.allowed
    local count = type(allowed) == "table" and #allowed or tonumber(d.numbers) or 40
    local x, y, w, h = K.solve_box("dial")
    if not x then return nil end
    local cx, cy = math.floor(x + w / 2 + 0.5), math.floor(y + h / 2 + 0.5)
    local v = tonumber(K.get(p, "dial", "value")) or 0
    local out = {}
    for _, stop in ipairs(items(d.answer)) do
        local dir, n = tostring(stop):upper():match("^([A-Z])(%d+)$")
        n = tonumber(n)
        if not dir or not n then return nil end
        local right = dir == "R"
        local steps = right and ((v - n) % count) or ((n - v) % count)
        if steps == 0 then steps = count end
        local cmd
        if turn == "halves" then
            cmd = string.format("click %d %d", right and math.floor(x + w * 0.75) or math.floor(x + w * 0.25), cy)
        else
            cmd = string.format("%s %d %d", right and "right" or "click", cx, cy)
        end
        for _ = 1, steps do out[#out + 1] = cmd end
        v = n
    end
    if K.solve_target("handle") then out[#out + 1] = "click puzzle:handle" end
    return K.solve_try(out)
end

K.preset("safe_dial", {
    solve = function(p) return safe_answer(p) end,
    about = "One safe dial turned either way: the code is a list of numbers each reached in a direction.",
    player = "Turns the wheel left and right to each number in turn, then the handle.",
    examples = { "a wall safe", "a vault door", "a strongbox's wheel" },
    start = { title = "Safe", numbers = 10, answer = "R7 L9 R6" },
    schema = schema_of({
        { id = "numbers", type = "int", default = 40, min = 2, by_level = true, group = "Dial", label = "Numbers on the dial", help = "How many numbers go round the dial." },
        { id = "start", type = "int", default = 0, min = 0, group = "Dial", label = "Number it starts at", help = "The number the dial starts at." },
        { id = "turn", type = "choice", default = "halves", choices = { "halves", "right_click", "drag" }, group = "Dial", label = "Turned by", help = "halves: a click on the right half turns it right, on the left half left; right_click: left with the right button; drag: dragged up or down." },
        { id = "drag_step", type = "int", default = 12, min = 1, group = "Dial", label = "Drag points a number", help = "How far a drag moves to turn the dial one number." },
        { id = "size", type = "int", default = 300, min = 40, group = "Dial", label = "Size", help = "The dial's size." },
        { id = "x", type = "int", group = "Dial", label = "Left (none: in the middle)", help = "The dial's left edge (none: centered)." },
        { id = "y", type = "int", group = "Dial", label = "Top (none: in the middle)", help = "The dial's top (none: centered)." },
        { id = "label_every", type = "int", default = 0, min = 0, group = "Dial", label = "A number written every (0: by the count)", help = "A number is written at every so many (0: worked out from how many there are)." },
        { id = "click", type = "sound", group = "Dial", label = "Sound each step", help = "A sound played at each step of the dial." },
        { id = "answer", type = "answer", group = "Answers", label = "Stops (R12 L30 R5)", help = "The stops, each a direction and a number, as R12 L30 R5." },
        { id = "directions", type = "bool", default = true, group = "Answers", label = "Directions count", help = "Each stop must also be reached turning the right way." },
        { id = "tolerance", type = "int", default = 0, min = 0, by_level = true, group = "Answers", label = "Tolerance (numbers)", help = "How many numbers a stop may be off and still count." },
        { id = "reset", type = "choice", default = "wrong", choices = { "wrong", "over", "none" }, group = "Answers", label = "Stops start again", help = "wrong: a wrong try starts the stops again; over: only the last stops count; none: never." },
        { id = "check", type = "choice", default = "try", choices = { "try", "auto" }, group = "Answers", label = "Judged", help = "try: judged when Try (or the handle) is pressed; auto: solved as soon as it is right." },
        { id = "handle_label", type = "text", default = "Open", group = "Answers", label = "Handle's label", help = "The handle's label." },
    }, ANSWERS, LOSE),
    expand = function(o)
        local a = R.area
        local size = o.size
        local x = o.x or math.floor((a.w - size) / 2)
        local y = o.y or math.max(60, math.floor((a.h - size) / 2) - 30)
        local numbers = {}
        for k = 0, o.numbers - 1 do numbers[#numbers + 1] = k end
        local take = { take = "cycle", step = -1 }
        if o.turn == "halves" then take.areas = "halves_x"
        elseif o.turn == "right_click" then take.areas, take.step = "right_click", 1
        else take.drag_to_turn, take.drag_step = true, o.drag_step end
        local start = o.start % o.numbers
        local keep = 0
        if o.reset == "over" then
            local w = items(o.answer)
            keep = type(o.answer) == "table" and not o.answer[1] and o.answer.from and 0 or #w
        end
        local parts = {
            { id = "dial", x = x, y = y, w = size, h = size, look_kind = "lock_safe", count = o.numbers,
                label_every = o.label_every > 0 and o.label_every or nil, value = start, allowed = numbers, spin = true,
                angle = (-start * 360 / o.numbers) % 360, values = { stops = "" }, takes = { take } },
            { id = "lock", x = 0, y = 0, w = 0, h = 0, values = { stage = 1 } },
        }
        if o.check ~= "auto" then
            parts[#parts + 1] = button("handle", math.floor(a.w / 2) - 60, math.min(y + size + 24, a.h - 140), 120, 36, o.handle_label)
        end
        local m = { parts = parts }
        local clear = o.reset == "wrong" and { { part = "dial", name = "stops", value = "" } } or nil
        m.effects = {
            { kind = "lock_safe", from = "dial", count = o.numbers, keep = keep, click = o.click },
            { kind = "lock_judge", on = o.check == "auto" and { "step" } or { "press" }, from = o.check == "auto" and "dial" or "handle",
                quiet = o.check == "auto", after_wrong = clear },
        }
        lock_rules(o, { read = "stops", entry = "dial", tolerance = o.tolerance, directions = o.directions }, m, function(k)
            return 20 + (k - 1) * 28, 56
        end)
        return m
    end,
})

-- ── clock ───────────────────────────────────────────────────────────────────
-- Clocks (`clocks`, or `list`: a table a clock with `x`, `y`, `size`, `start`, `digital`) set by buttons (hours and
-- minutes, `minute_step` at a time) or by dragging the face (`drag`: the minute or hour hand). `links` ({ from, to,
-- by }) move clocks together. The answer is a time a clock ("3:45"), or a list; `sets_clock` sets the game clock.
-- The answer, for the solver, of clocks set by dragging their minute hands (no buttons): each clock's minute hand
-- dragged round from where it points by the minutes still to go, the other clocks left to their links; then Try
-- where there is one. With buttons: none (the solver searches).
local function clock_answer(p)
    local d = p.def or {}
    if d.buttons ~= false or d.drag == "hour" or d.drag == "none" then return nil end
    local want = items(d.answer)
    if #want == 0 then return nil end
    local out = {}
    for i, w in ipairs(want) do
        local id = "clock:" .. i
        local goal = minutes_of(w)
        local cur = tonumber(K.get(p, id, "value"))
        if goal and cur then
            local period = tonumber(K.get(p, id, "period")) or 720
            local by = ((goal - cur) % period)
            if by > period / 2 then by = by - period end
            for _, c in ipairs(K.solve_turn(id, (cur % 60) * 6, by * 6, 0.7) or {}) do out[#out + 1] = c end
        end
    end
    return K.solve_try(out)
end

K.preset("clock", {
    solve = function(p) return clock_answer(p) end,
    about = "One or more clocks, analog or digital, whose hands are set by dragging or buttons; clocks whose hands move together; it can set the game's clock.",
    player = "Sets the hands to the time asked for and tries it.",
    examples = { "a grandfather clock set to a time to open it", "clocks in several cities set together", "a sundial's hour" },
    start = { title = "Clock", answer = "3:45", minute_step = 15 },
    schema = schema_of({
        { id = "clocks", type = "int", default = 1, min = 1, group = "Clocks", label = "Clocks", help = "How many clocks." },
        { id = "list", type = "list", group = "Clocks", label = "Each clock ({ x, y, size, start, digital })", help = "Each clock on its own: its place, size, start and whether it is digital." },
        { id = "style", type = "choice", default = "analog", choices = { "analog", "digital" }, group = "Clocks", label = "Face", help = "analog: hands on a face; digital: hours and minutes as numbers." },
        { id = "hours", type = "choice", default = 12, choices = { 12, 24 }, group = "Clocks", label = "Hours on the clock", help = "A 12 or a 24 hour clock." },
        { id = "start", type = "answer", default = "12:00", group = "Clocks", label = "Time they start at (one, or a list)", help = "The time the clocks start at: one for all, or a list." },
        { id = "buttons", type = "bool", default = true, group = "Clocks", label = "Hour and minute buttons", help = "Buttons that step the hours and minutes." },
        { id = "minute_step", type = "int", default = 5, min = 1, max = 60, by_level = true, group = "Clocks", label = "Minutes a step", help = "How many minutes a minute button steps." },
        { id = "drag", type = "choice", default = "minute", choices = { "minute", "hour", "none" }, group = "Clocks", label = "The face dragged turns", help = "Which hand a drag on the face turns (none: no dragging)." },
        { id = "size", type = "int", default = 200, min = 40, group = "Clocks", label = "Size", help = "A clock's size." },
        { id = "gap", type = "int", default = 40, min = 0, group = "Clocks", label = "Gap", help = "The space between clocks." },
        { id = "y", type = "int", group = "Clocks", label = "Top (none: in the middle)", help = "The clocks' top (none: centered)." },
        { id = "links", type = "list", default = {}, group = "Clocks", label = "Clocks moved together ({ from, to, by })", help = "Clocks moved together: setting the from clock moves the to clock by times as much." },
        { id = "sets_clock", type = "bool", default = false, group = "Clocks", label = "Sets the game clock as solved", help = "As it is solved, the game's clock is set to the first clock's time." },
        { id = "answer", type = "answer", group = "Answers", label = "Time (one a clock)", help = "The time wanted on each clock, as 3:45 (one, or a list)." },
        { id = "tolerance", type = "int", default = 0, min = 0, by_level = true, group = "Answers", label = "Tolerance (minutes)", help = "How many minutes a clock may be off and still count." },
        { id = "check", type = "choice", default = "try", choices = { "try", "auto" }, group = "Answers", label = "Judged", help = "try: judged when Try (or the handle) is pressed; auto: solved as soon as it is right." },
        { id = "try_label", type = "text", group = "Answers", label = "Try's label", help = "The Try button's label." },
    }, ANSWERS, LOSE),
    expand = function(o)
        local a = R.area
        local per = type(o.list) == "table" and o.list or {}
        local n = math.max(o.clocks, #per)
        local size = o.size
        local period = (tonumber(o.hours) == 24) and 1440 or 720
        local starts = type(o.start) == "table" and o.start[1] ~= nil and o.start or nil
        local total = n * size + (n - 1) * o.gap
        local x0 = math.floor((a.w - total) / 2)
        local y0 = o.y or math.max(60, math.floor((a.h - size) / 2) - 50)
        local parts, takes = {}, {}
        local bottom = y0
        for i = 1, n do
            local c = type(per[i]) == "table" and per[i] or {}
            local digital = c.digital
            if digital == nil then digital = o.style == "digital" end
            local s = c.size or size
            local x, y = c.x or (x0 + (i - 1) * (size + o.gap)), c.y or y0
            local w, h = s, digital and math.floor(s / 2) or s
            local start = (minutes_of(c.start or (starts and starts[i]) or (not starts and o.start) or 0) or 0) % period
            local id = "clock:" .. i
            local t = { id = id, x = x, y = y, w = w, h = h, look_kind = "lock_clock", digital = digital or nil, value = start,
                values = { period = period, drag = o.drag } }
            parts[#parts + 1] = t
            if not digital and o.drag ~= "none" then
                takes[#takes + 1] = { take = "rotate", parts = id, by = "drag", steps = o.drag == "hour" and 12 or math.floor(60 / o.minute_step),
                    spin = false }
            end
            if o.buttons then
                local bw = math.floor((w - 12) / 4)
                local by = y + h + 10
                local list = { { "hour", 1, "H-", -60 }, { "hour", 2, "H+", 60 }, { "minute", 1, "M-", -o.minute_step }, { "minute", 2, "M+", o.minute_step } }
                for k, b in ipairs(list) do
                    parts[#parts + 1] = { id = b[1] .. ":" .. i .. ":" .. (b[2] == 1 and "down" or "up"), x = x + (k - 1) * (bw + 4), y = by, w = bw, h = 32,
                        label = b[3], look_kind = "button_face", takes = { { take = "cycle", target = id, step = b[4], wrap = false } } }
                end
                bottom = math.max(bottom, by + 32)
            else
                bottom = math.max(bottom, y + h)
            end
        end
        parts[#parts + 1] = { id = "lock", x = 0, y = 0, w = 0, h = 0, values = { stage = 1 } }
        if o.check ~= "auto" then
            parts[#parts + 1] = button("try", math.floor(a.w / 2) - 60, math.min(bottom + 20, a.h - 140), 120, 34, o.try_label or R.say_text("try"))
        end
        local m = { parts = parts, takes = takes }
        m.effects = {
            { kind = "lock_clock", from = "clock:*", links = o.links, sets_clock = o.sets_clock },
            { kind = "lock_judge", on = o.check == "auto" and { "step", "rotate" } or { "press" }, from = o.check == "auto" and "clock:*" or "try",
                quiet = o.check == "auto" },
        }
        lock_rules(o, { read = "time", parts = "clock:*", tolerance = o.tolerance, period = period }, m, function(k)
            return 20 + (k - 1) * 28, 56
        end)
        return m
    end,
})

-- ── lever_lock ──────────────────────────────────────────────────────────────
-- Levers or buttons pressed in an order (`order`, fixed; or new as the puzzle opens, or after each wrong press:
-- `random`). Each right press stays lit; a wrong one puts every light out (`on_wrong`: flash, quietly; restart, said
-- wrong; reset). `time_ms`: the whole order must be pressed within so long, else the puzzle is lost (and, with no
-- outcome, begins again).
K.preset("lever_lock", {
    about = "Levers or buttons pulled in an order that is fixed or new each time; a wrong one can put every light out.",
    player = "Pulls the levers in the right order.",
    examples = { "a lever lock on a vault", "switches in a machine room", "a row of pull handles" },
    start = { title = "Levers", order = { 3, 1, 4, 2 } },
    schema = schema_of({
        { id = "levers", type = "int", default = 4, min = 1, group = "Levers", label = "Levers", help = "How many levers." },
        { id = "labels", type = "list", default = {}, group = "Levers", label = "Labels", help = "Each lever's label, in order." },
        { id = "style", type = "choice", default = "lever", choices = { "lever", "button" }, group = "Levers", label = "Drawn as", help = "lever: drawn as pull levers; button: drawn as buttons." },
        { id = "lever_w", type = "int", default = 70, min = 8, group = "Levers", label = "Width", help = "A lever's width." },
        { id = "lever_h", type = "int", default = 160, min = 8, group = "Levers", label = "Height", help = "A lever's height." },
        { id = "gap", type = "int", default = 30, min = 0, group = "Levers", label = "Gap", help = "The space between levers." },
        { id = "x", type = "int", group = "Levers", label = "Left (none: in the middle)", help = "The levers' left edge (none: centered)." },
        { id = "y", type = "int", group = "Levers", label = "Top (none: in the middle)", help = "The levers' top (none: centered)." },
        { id = "order", type = "list", group = "Order", label = "Order (lever numbers; none: 1 to n)", help = "The order to press, by lever numbers (none: 1 to the last)." },
        { id = "random", type = "choice", default = "fixed", choices = { "fixed", "open", "wrong" }, group = "Order", label = "A new order", help = "fixed: the order given; open: a new order by chance each time it opens; wrong: a new order after each wrong press." },
        { id = "on_wrong", type = "choice", default = "flash", choices = { "flash", "restart", "reset" }, group = "Order", label = "A wrong press", help = "A wrong press puts every light out: flash: quietly, the levers flash; restart: said wrong; reset: the puzzle resets." },
        { id = "time_ms", type = "int", default = 0, min = 0, by_level = true, group = "Order", label = "Time limit (ms; 0: none)", help = "The whole order must be pressed within so long, else it is lost (0: no limit)." },
        { id = "lose_errors", type = "int", default = 0, min = 0, by_level = true, group = "Losing", label = "Lost after wrong presses (0: never)", help = "So many wrong presses lose the puzzle (0: never)." },
        { id = "lose_outcome", type = "answer", default = "reset", group = "Losing", label = "Outcome on losing", help = "What happens as it is lost (an outcome; reset by default)." },
    }),
    expand = function(o)
        local a = R.area
        local n = o.levers
        local w, h, gap = o.lever_w, o.lever_h, o.gap
        local total = n * w + (n - 1) * gap
        local x0 = o.x or math.floor((a.w - total) / 2)
        local y0 = o.y or math.floor((a.h - h) / 2) - 30
        local parts = {}
        for i = 1, n do
            local label = o.labels[i] ~= nil and tostring(o.labels[i]) or tostring(i)
            local t = { id = "lever:" .. i, x = x0 + (i - 1) * (w + gap), y = y0, w = w, h = h, label = label, takes = { "press" } }
            if o.style == "lever" then t.look_kind = "lock_lever"
            else t.color, t.looks = R.theme.control, { lit = { color = R.theme.selected } } end
            parts[#parts + 1] = t
        end
        local order = {}
        for i, v in ipairs(type(o.order) == "table" and #o.order > 0 and o.order or {}) do order[i] = "lever:" .. tostring(v) end
        if #order == 0 then for i = 1, n do order[i] = "lever:" .. i end end
        local m = { parts = parts }
        m.goals = { kind = "sequence", list = order, among = "lever:*", on_wrong = o.on_wrong }
        m.effects = { { kind = "lock_lit_steps", parts = "lever:*" } }
        if o.random ~= "fixed" then
            m.effects[#m.effects + 1] = { kind = "lock_shuffle", on = o.random == "wrong" and { "wrong" } or {} }
        end
        if o.time_ms > 0 then
            m.runners = { { kind = "clock", id = "time", ms = o.time_ms, on_end = "none" } }
        end
        if o.lose_errors > 0 or o.time_ms > 0 then
            m.lose = { errors = o.lose_errors > 0 and o.lose_errors or nil, time_ms = o.time_ms > 0 and o.time_ms or nil,
                outcome = o.lose_outcome }
        end
        return m
    end,
})
end
