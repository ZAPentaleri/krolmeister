-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: interactions (press, toggle, cycle, rotate, drag, drop, pick, slide, connect, type...) ───
-- A take is what the player does to a part: press, toggle, cycle, rotate, drag, drop, pick, slide, connect,
-- draw_path, type, hold, hover, key, pan, aim (trace is added by 44_kit_trace.lua). A part takes them from its own
-- `takes = { "press", { take = "rotate", steps = 8 } }` (a layout entry may give them too), or from the puzzle's
-- `takes = { { take = "drag", parts = "piece:*", ... } }`, `parts` being a selector. Each take has options (its
-- schema) and raises events; every take is gated by `only_when` (a state the part must be in), `when` (a condition)
-- and `needs` (what must be held: "item:ID" from the inventory, else a part's id or kind in the puzzle's hand).
--
-- A condition (`when`) is a function of the puzzle, or data: { flag = "x" }, { flag = "x", is = false },
-- { var = "n", is = 3 }, { var = "n", min = 1, max = 4 }, { item = "key" } (carried), { solved = "id" },
-- { part = "id", state = "lit" }, { part = "id", value = 3, name = "value" }, { all = {...} }, { any = {...} },
-- { none = {...} }.
do
local K = R.kit

for _, e in ipairs({ "long_press", "hold", "hover", "key", "aim", "path", "code" }) do K.add_event(e) end

-- ── shared pieces ───────────────────────────────────────────────────────────
-- The take state of an open kit puzzle (p.kit.takes): which parts took which takes last frame, the pointer's press,
-- the drawn links and paths, the field typed into, slots' contents, parts moved off their homes.
local function TS(p)
    local t = p.kit.takes
    if not t then
        t = { live = {}, handlers = {}, by_key = {}, cache = setmetatable({}, { __mode = "k" }), named = {},
            links = {}, paths = {}, slots = {}, slot_of = {}, at = {}, float = {}, gone = {}, hold = {}, hover = {},
            last_key = {}, last_angle = {}, was_down = {}, logged = {}, swallow = -1, press_at = {} }
        p.kit.takes = t
    end
    return t
end

local function key_of(part) return "puzzle:" .. (part.key or part.id) end

-- A part as drawn last (its layout joined), and its box as drawn (a part moved off its home included).
local function drawn(p, id) return p.by_id and p.by_id[id] end

local function box(p, id)
    local part = drawn(p, id)
    if not part then return nil end
    if part.poly then
        local x1, y1, x2, y2 = math.huge, math.huge, -math.huge, -math.huge
        for i = 1, #part.poly, 2 do
            x1, x2 = math.min(x1, part.poly[i]), math.max(x2, part.poly[i])
            y1, y2 = math.min(y1, part.poly[i + 1]), math.max(y2, part.poly[i + 1])
        end
        return x1, y1, x2 - x1, y2 - y1
    end
    return part.x, part.y, part.w, part.h
end

local function center(p, id)
    local x, y, w, h = box(p, id)
    if not x then return nil end
    return x + w / 2, y + h / 2
end

local function inside(p, id, px, py)
    local x, y, w, h = box(p, id)
    return x ~= nil and px >= x and py >= y and px < x + w and py < y + h
end

-- A part drawn and clicked at x, y (its top left, in the scene's points) whatever its layout says: moved by its look's
-- offset, its click area the box there.
function K.place_drawn(p, raw, x, y)
    local r = R.resolve_part(p, raw)
    raw.offset = { x - r.x, y - r.y }
    raw.poly = { x, y, x + r.w, y, x + r.w, y + r.h, x, y + r.h }
end

-- A line drawn from one point to another, or between two parts' middles (`ends = { id, id }`): a raw part with the
-- look kind `line` (color, width), drawn only.
function K.line_part(id, a, b, color, width)
    local part = { id = id, x = 0, y = 0, w = 1, h = 1, look_kind = "line", line_color = color, line_width = width }
    if type(a) == "string" then part.ends = { a, b } else part.pts = { a[1], a[2], b[1], b[2] } end
    return part
end

K.register("look", "line", {
    draw = function(p, part, look, on, x, y, w, h)
        local x1, y1, x2, y2
        if part.ends then
            x1, y1 = center(p, part.ends[1])
            x2, y2 = center(p, part.ends[2])
            if part.ends[2] == "pointer" then x2, y2 = p.pointer.x, p.pointer.y end
        elseif part.pts then
            x1, y1, x2, y2 = part.pts[1], part.pts[2], part.pts[3], part.pts[4]
        end
        if x1 and x2 then neo.draw.line(x1, y1, x2, y2, look.color or part.line_color or R.theme.mark, part.line_width or 4) end
    end,
})

-- Whether a condition holds (see the top of this file).
function K.holds(p, c, from)
    if c == nil then return true end
    if type(c) == "function" then return R.run(c, p, from) and true or false end
    if type(c) ~= "table" then return c and true or false end
    if c.all then
        for _, x in ipairs(c.all) do if not K.holds(p, x, from) then return false end end
        return true
    end
    if c.any then
        for _, x in ipairs(c.any) do if K.holds(p, x, from) then return true end end
        return false
    end
    if c.none then
        for _, x in ipairs(c.none) do if K.holds(p, x, from) then return false end end
        return true
    end
    local ok = true
    if c.flag then ok = ok and ((S.flags[c.flag] and true or false) == (c.is ~= false)) end
    if c.var then
        local v = S.vars[c.var]
        if c.is ~= nil then ok = ok and v == c.is end
        if c.min then ok = ok and type(v) == "number" and v >= c.min end
        if c.max then ok = ok and type(v) == "number" and v <= c.max end
    end
    if c.item then ok = ok and neo.has(c.item) end
    if c.solved then ok = ok and S.flags["solved." .. c.solved] == true end
    if c.part then
        local id = c.part == "self" and from or c.part
        if c.state then
            local part = drawn(p, id)
            local st = "normal"
            if part then
                local _, on = R.part_look(p, part)
                if c.state ~= "normal" then ok = ok and on[c.state] and true or false else
                    for _, s in ipairs(R.part_states) do if on[s] then st = s end end
                    ok = ok and st == "normal"
                end
            else
                ok = false
            end
        end
        if c.value ~= nil then ok = ok and tostring(K.get(p, id, c.name)) == tostring(c.value) end
    end
    return ok
end

-- What the puzzle's hand holds: the structures' hand when there is one, else the takes' own.
local function held(p)
    if K.held then
        local h = K.held(p)
        if h then return h end
    end
    return TS(p).hand
end

local function kind_of(p, id)
    local k = K.get(p, id, "kind")
    if k == nil then
        local part = drawn(p, id)
        k = part and part.kind
    end
    return k
end

-- Whether a take may act on a part now: not while a show keeps the player's hands off, and as its `only_when`,
-- `when` and `needs` say.
local function gate(p, id, o)
    if K.input_blocked and K.input_blocked(p) then return false end
    if o.only_when and o.only_when ~= "any" and not K.holds(p, { part = id, state = o.only_when }, id) then return false end
    if o.when ~= nil and not K.holds(p, o.when, id) then return false end
    local need = o.needs
    if need and need ~= "" then
        local item = need:match("^item:(.+)$")
        if item then return S.hand == item end
        local want = need:match("^tool:(.+)$") or need
        local h = held(p)
        return h ~= nil and (h == want or kind_of(p, h) == want)
    end
    return true
end
K.take_gate = gate

local function take(name, entry)
    entry.schema = K.take_common(entry.schema)
    return K.register("take", name, entry)
end

-- A take's options with its schema's defaults, kept while the definition is the same table.
local function options(p, entry, spec)
    local tk = TS(p)
    if type(spec) ~= "table" then
        local o = tk.named[entry.name]
        if not o then
            o = K.with_defaults(entry.schema, { take = entry.name })
            tk.named[entry.name] = o
        end
        return o
    end
    local o = tk.cache[spec]
    if not o then
        o = K.with_defaults(entry.schema, spec)
        tk.cache[spec] = o
        for _, line in ipairs(K.check_options(entry.schema, spec)) do
            local said = "kit: take " .. entry.name .. ": " .. line
            if not tk.logged[said] then
                tk.logged[said] = true
                R.log(said)
            end
        end
    end
    return o
end

-- What a click (or a right click) on a part does, added as takes attach: fn(p, part, down, button) after the gates;
-- one that gives "stop" ends the click (`first`: before the part's others).
local function on_click(p, id, o, fn, button, first)
    local h = TS(p).next_handlers
    local list = h[id] or {}
    table.insert(list, first and 1 or #list + 1, { fn = fn, o = o, button = button or "left", owner = id })
    h[id] = list
end

local drop_click
K.take_click = function(p, id, o, fn, button) on_click(p, id, o, fn, button) end

-- The pointer's press on a part: { id, x, y, at, moved }, and once let go, `up` for that frame.
function K.take_down(p) return TS(p).down end
function K.take_up(p) return TS(p).up end

-- The parts that took a take last frame: a list of { id, o } (o: its options).
function K.take_parts(p, name) return TS(p).live[name] or {} end

-- A gesture taken by a take (a drag, a turn by dragging, a hold): the click it ends in does nothing more, and the
-- release goes nowhere else (not to the scene under it, if the gesture solved the puzzle).
local function swallow(p)
    TS(p).swallow = p.clock
    local input = R.input
    if input and input.released and TS(p).up then input.released = false end
end
K.take_swallow = swallow

-- ── the base hook ───────────────────────────────────────────────────────────
local function takes_of(p, m, part)
    local out = {}
    local own = R.resolve_part(p, part).takes
    if type(own) == "string" then own = { own } end
    for _, t in ipairs(type(own) == "table" and own or {}) do
        local name = type(t) == "string" and t or (type(t) == "table" and t.take)
        if name then out[#out + 1] = { name, t } end
    end
    local chosen = TS(p).chosen
    for i, t in ipairs(type(m.takes) == "table" and m.takes or {}) do
        if chosen and chosen[i] and chosen[i][part.id] then out[#out + 1] = { t.take, t } end
    end
    return out
end

-- The parts each of the puzzle's takes names, chosen once a frame from the parts drawn last (before the first frame
-- is drawn, from the parts being drawn now, so that the puzzle takes keys and clicks from its first frame).
local function choose(p, m, out)
    local tk = TS(p)
    tk.chosen = nil
    if not K.select then return end
    local first = not (p.by_id and next(p.by_id))
    local was = p.by_id
    if first then
        local by = {}
        for _, part in ipairs(out or {}) do by[part.id] = part end
        if not next(by) then return end
        p.by_id = by
    end
    local chosen = {}
    for i, t in ipairs(type(m.takes) == "table" and m.takes or {}) do
        local set = {}
        if type(t) == "table" and t.take and t.parts then
            for _, id in ipairs(K.select(p, t.parts)) do set[id] = true end
        end
        chosen[i] = set
    end
    if first then p.by_id = was end
    tk.chosen = chosen
end

local extra_parts = {}

K.base_hook("takes", {
    enter = function(p, m)
        p.kit.takes = nil
        local tk = TS(p)
        function p.links_drawn() return K.links_drawn(p) end
        function p.path_drawn(name) return K.path_drawn(p, name) end
        for _, t in ipairs(type(m.takes) == "table" and m.takes or {}) do
            if type(t) ~= "table" or not K.take_kinds[t.take or ""] then
                R.log("kit: puzzle " .. tostring(p.def.id or p.kind) .. ": no take kind " .. tostring(type(t) == "table" and t.take or t))
            end
        end
        K.on(p, "wrong", function(pp)
            local t = TS(pp)
            for _, l in ipairs(t.live.press or {}) do
                if l.o.durations and l.o.clear_on_wrong then
                    K.set(pp, l.id, "marks", "")
                    if l.o.decode ~= "none" then K.set(pp, l.id, l.o.text_name, "") end
                    t.press_at[l.id] = nil
                    if t.group_from then t.group_from[l.id] = nil end
                end
            end
            for i = #t.links, 1, -1 do
                local l = t.links[i]
                if not l.o.keep_on_wrong then
                    table.remove(t.links, i)
                    K.set(pp, l.a, "joined", nil)
                    K.set(pp, l.b, "joined", nil)
                end
            end
        end)
    end,
    parts = function(p, m, out)
        for _, l in pairs(extra_parts) do l.parts(p, m, out) end
    end,
    dress = function(p, m, out)
        local tk = TS(p)
        tk.next_handlers = {}
        choose(p, m, out)
        local live, by_key, by_id = {}, {}, {}
        for _, part in ipairs(out) do
            by_id[part.id] = part
            by_key[key_of(part)] = part.id
            for _, t in ipairs(takes_of(p, m, part)) do
                local entry = K.take_kinds[t[1]]
                if entry then
                    local o = options(p, entry, t[2])
                    local list = live[t[1]] or {}
                    list[#list + 1] = { id = part.id, o = o }
                    live[t[1]] = list
                    if entry.attach then entry.attach(p, part, o) end
                end
            end
        end
        -- (A click on a piece in a slot that takes drops, with another piece held: as a click on the slot.)
        local slots = {}
        for _, l in ipairs(live.drop or {}) do slots[l.id] = l.o end
        if next(slots) then
            for _, part in ipairs(out) do
                local at = tk.slot_of[part.id] or (K.where and K.where(p, part.id))
                local so = at and at ~= part.id and slots[at]
                if so then
                    local id = part.id
                    if not part.act then part.act = function() end end
                    on_click(p, id, {}, function(pp)
                        if held(pp) ~= id and drop_click(pp, at, so) then return "stop" end
                    end, "left", true)
                end
            end
        end
        for id, list in pairs(tk.next_handlers) do
            local part = by_id[id]
            if part then
                local own = part.act
                part.act = function(pp, rp, down)
                    if TS(pp).swallow == pp.clock then return end
                    for _, h in ipairs(list) do
                        if h.button == "left" and gate(pp, h.owner, h.o) and h.fn(pp, rp, down, "left") == "stop" then break end
                    end
                    if own then R.run(own, pp, rp, down) end
                end
            end
        end
        -- (Parts moved off their homes: a dragged part on top, where the pointer has it; a part in the hand takes no
        -- clicks, so that it is put where it is clicked.)
        local stay, placed, floating = {}, {}, {}
        for _, part in ipairs(out) do
            if (tk.hand == part.id and not tk.hand_copy) or part.in_hand then part.act = nil end
            local f = tk.float[part.id]
            local at = f or tk.at[part.id]
            if tk.gone[part.id] then part.hidden = true end
            if at and not (K.where and K.where(p, part.id) and not f) then K.place_drawn(p, part, at[1], at[2]) end
            local into = f and floating or (tk.slot_of[part.id] and placed or stay)
            into[#into + 1] = part
        end
        if #placed + #floating > 0 then
            for i = #out, 1, -1 do out[i] = nil end
            for _, list in ipairs({ stay, placed, floating }) do
                for _, part in ipairs(list) do out[#out + 1] = part end
            end
        end
        tk.handlers, tk.live, tk.by_key, tk.parts_now = tk.next_handlers, live, by_key, by_id
    end,
    tick = function(p, ms, m)
        local tk = TS(p)
        local ptr = p.pointer
        tk.up = nil
        if ptr.pressed and not (K.input_blocked and K.input_blocked(p)) then
            local id = p.held_key and tk.by_key[p.held_key]
            tk.down = id and { id = id, x = ptr.x, y = ptr.y, at = p.clock, moved = false } or nil
        elseif tk.down then
            local d = tk.down
            if math.abs(ptr.x - d.x) + math.abs(ptr.y - d.y) > 4 then d.moved = true end
            if ptr.released or not ptr.down then
                d.ms, d.x2, d.y2 = p.clock - d.at, ptr.x, ptr.y
                tk.up, tk.down = d, nil
            end
        end
        -- (A right click on a part: its takes' right-click handlers.)
        local input = R.input or {}
        if input.right_released and not R.caption then
            local t = R.target_at(input.x, input.y)
            local id = t and tk.by_key[t.key]
            for _, h in ipairs(id and tk.handlers[id] or {}) do
                if h.button == "right" and gate(p, h.owner, h.o) then h.fn(p, drawn(p, id), false, "right") end
            end
        end
        for name in pairs(tk.live) do
            local entry = K.take_kinds[name]
            if entry and entry.tick then entry.tick(p, ms) end
        end
    end,
    reset = function(p, m)
        local tk = TS(p)
        local keep = type(m.reset) == "table"
        local clear_parts = not keep
        if keep then for _, r in ipairs(m.reset) do if r == "parts" or r == "values" then clear_parts = true end end end
        if not clear_parts then return end
        tk.links, tk.paths, tk.slots, tk.slot_of, tk.at, tk.float, tk.gone, tk.hold = {}, {}, {}, {}, {}, {}, {}, {}
        tk.hand, tk.down, tk.focus, tk.pending, tk.move_chosen = nil, nil, nil, nil, nil
        tk.press_at, tk.group_from = {}, {}
    end,
})

-- ── press ───────────────────────────────────────────────────────────────────
-- A click on the part, with its press behavior (`press`: momentary, release_ms, sticky, latch). Raises `press`
-- ({ down, ms, long, mark }); a press held long_ms or more also raises `long_press`; with `durations`, each press adds
-- its mark ("." short, "-" long) to the part's value `marks`, and its length to `press_ms`. With `gap_ms`, a pause
-- that long closes a group of marks (a letter): `separator` goes after it in `marks`, and with `decode` (morse, or a
-- `table` of groups to characters) its character is added to the value `text_name` (an unknown group: `unknown`).
-- `max_marks` and `keep`: only the last so many marks, and characters, are kept. `clear_on_wrong`: a wrong try
-- clears them. A closed group raises `code` ({ code, char, text }). A part let up (sticky clicked up, release_ms
-- passed) raises `release`.
local MORSE = { [".-"] = "A", ["-..."] = "B", ["-.-."] = "C", ["-.."] = "D", ["."] = "E", ["..-."] = "F", ["--."] = "G",
    ["...."] = "H", [".."] = "I", [".---"] = "J", ["-.-"] = "K", [".-.."] = "L", ["--"] = "M", ["-."] = "N", ["---"] = "O",
    [".--."] = "P", ["--.-"] = "Q", [".-."] = "R", ["..."] = "S", ["-"] = "T", ["..-"] = "U", ["...-"] = "V", [".--"] = "W",
    ["-..-"] = "X", ["-.--"] = "Y", ["--.."] = "Z", ["-----"] = "0", [".----"] = "1", ["..---"] = "2", ["...--"] = "3",
    ["....-"] = "4", ["....."] = "5", ["-...."] = "6", ["--..."] = "7", ["---.."] = "8", ["----."] = "9" }

local function close_group(p, id, o)
    local marks = tostring(K.get(p, id, "marks") or "")
    local sep = o.separator or ""
    local group = marks
    if sep ~= "" then
        local last = 0
        local at = marks:find(sep, 1, true)
        while at do
            last = at + #sep - 1
            at = marks:find(sep, last + 1, true)
        end
        group = marks:sub(last + 1)
        if group ~= "" then
            marks = marks .. sep
            if o.max_marks > 0 and #marks > o.max_marks then marks = marks:sub(-o.max_marks) end
            K.set(p, id, "marks", marks)
        end
    else
        local tk = TS(p)
        tk.group_from = tk.group_from or {}
        group = marks:sub(math.min(#marks, tk.group_from[id] or 0) + 1)
        tk.group_from[id] = #marks
    end
    if group == "" then return end
    local char
    if o.decode == "morse" then char = MORSE[group]
    elseif o.decode == "table" and type(o.table) == "table" then char = o.table[group]
    end
    local text = tostring(K.get(p, id, o.text_name) or "")
    if o.decode ~= "none" then
        char = char ~= nil and tostring(char) or o.unknown
        text = text .. char
        if o.keep > 0 and #text > o.keep then text = text:sub(-o.keep) end
        K.set(p, id, o.text_name, text)
    end
    K.emit(p, "code", id, { code = group, char = char, text = text })
end

take("press", {
    schema = {
        { id = "press", type = "choice", choices = { "momentary", "release_ms", "sticky", "latch" }, group = "press", label = "Press behavior", help = "momentary: down only while held; release_ms: comes up by itself after that long; sticky: stays down until the puzzle is reset or tried; latch: each press puts it down or up." },
        { id = "release_ms", type = "int", min = 0, group = "press", label = "Release after (ms)", help = "With press = release_ms: how long the part stays down before it comes up by itself." },
        { id = "long_ms", type = "int", default = 0, min = 0, group = "press", label = "A long press from (ms; 0: none)", help = "A press held this long or longer is a long one (raises long_press, and counts as a dash in the marks); 0: no long presses." },
        { id = "durations", type = "bool", default = false, group = "press", label = "Short and long presses as marks", help = "On: each press adds a mark to the part's value marks, a dot for a short press and a dash for a long one." },
        { id = "gap_ms", type = "int", default = 0, min = 0, group = "press", label = "A pause that ends a letter (ms; 0: none)", help = "A pause this long between presses ends a letter (its marks read by decode); 0: letters never end by a pause." },
        { id = "separator", type = "text", default = " ", group = "press", label = "Put in the marks after a letter", help = "What is put in the marks after each letter ends." },
        { id = "decode", type = "choice", default = "none", choices = { "none", "morse", "table" }, group = "press", label = "Letters read from the marks", help = "none: the marks stay as they are; morse: each letter's marks read as Morse code; table: read by the table given." },
        { id = "table", type = "list", group = "press", label = "Marks to characters ({ [\".-\"] = \"A\" }; decode = table)", help = "With decode = table: each letter's marks and the character they read as." },
        { id = "text_name", type = "text", default = "text", group = "press", label = "Value the letters go into", help = "The value of the part the decoded letters are written into." },
        { id = "unknown", type = "text", default = "?", group = "press", label = "Character for marks that read as none", help = "The character written for marks that read as no letter." },
        { id = "max_marks", type = "int", default = 0, min = 0, group = "press", label = "Marks kept, the last so many (0: all)", help = "Only the last so many marks are kept; 0: all of them." },
        { id = "keep", type = "int", default = 0, min = 0, group = "press", label = "Letters kept, the last so many (0: all)", help = "Only the last so many letters are kept; 0: all of them." },
        { id = "clear_on_wrong", type = "bool", default = false, group = "press", label = "A wrong try clears the marks and letters", help = "On: a wrong try clears the marks and the letters." },
    },
    attach = function(p, part, o)
        if o.press and part.press == nil then part.press = o.press end
        if o.release_ms and part.release_ms == nil then part.release_ms = o.release_ms end
        on_click(p, part.id, o, function(pp, rp, down)
            local up = TS(pp).up
            local ms = up and up.id == rp.id and up.ms or 0
            local long = (o.long_ms or 0) > 0 and ms >= o.long_ms
            local mark = long and "-" or "."
            if o.durations then
                local marks = tostring(K.get(pp, rp.id, "marks") or "") .. mark
                if o.max_marks > 0 and #marks > o.max_marks then marks = marks:sub(-o.max_marks) end
                K.set(pp, rp.id, "marks", marks)
                K.set(pp, rp.id, "press_ms", ms)
                if o.gap_ms > 0 then TS(pp).press_at[rp.id] = pp.clock end
            end
            K.emit(pp, "press", rp.id, { down = down, ms = ms, long = long, mark = mark })
            if long then K.emit(pp, "long_press", rp.id, { ms = ms }) end
        end)
    end,
    tick = function(p)
        local tk = TS(p)
        for _, l in ipairs(tk.live.press or {}) do
            local ps = p.state.parts[l.id]
            local down = ps and ps.down == true
            if tk.was_down[l.id] and not down then K.emit(p, "release", l.id, nil) end
            tk.was_down[l.id] = down
            local at = tk.press_at[l.id]
            local held_now = p.pointer and p.pointer.down and p.held_key and tk.by_key[p.held_key] == l.id
            if at and (held_now or down or p.clock - at >= l.o.gap_ms) then
                tk.press_at[l.id] = nil
                if p.clock - at >= l.o.gap_ms then close_group(p, l.id, l.o) end
            end
        end
    end,
})

-- ── toggle ──────────────────────────────────────────────────────────────────
-- A click flips the part's value (`name`) between `states[1]` and `states[2]`; on (the second), it shows `show`
-- (lit, selected, pressed or none). `latch`: once on, it stays. Raises `toggle` ({ on, value }).
local function show_state(p, part, state, on)
    if state == "lit" then part.lit = on or nil
    elseif state == "selected" then part.selected = on or nil
    elseif state == "correct" then part.correct = on or nil
    elseif state == "pressed" then R.part_state(p, part.id).down = on
    end
end

take("toggle", {
    schema = {
        { id = "states", type = "list", default = { false, true }, group = "toggle", label = "Off and on values", help = "The two values a click flips between: the first is off, the second on." },
        { id = "name", type = "text", default = "value", group = "toggle", label = "Value", help = "The value of the part that is flipped." },
        { id = "show", type = "choice", default = "lit", choices = { "lit", "selected", "correct", "pressed", "none" }, group = "toggle", label = "Shown on as", help = "How the part shows while on: lit, selected, correct, pressed, or no change." },
        { id = "latch", type = "bool", default = false, group = "toggle", label = "Stays on", help = "On: once flipped on it stays on." },
    },
    attach = function(p, part, o)
        local now = K.get(p, part.id, o.name)
        local on = now ~= nil and tostring(now) == tostring(o.states[2])
        show_state(p, part, o.show, on)
        on_click(p, part.id, o, function(pp, rp)
            local v = K.get(pp, rp.id, o.name)
            local is_on = v ~= nil and tostring(v) == tostring(o.states[2])
            if is_on and o.latch then return end
            local to = o.states[2]
            if is_on then to = o.states[1] end
            K.set(pp, rp.id, o.name, to)
            K.emit(pp, "toggle", rp.id, { on = not is_on, value = to })
        end)
    end,
})

-- ── cycle ───────────────────────────────────────────────────────────────────
-- A click steps the part's value (`name`) through `values` (else the part's `allowed`), by `step`; `wrap` or stop
-- at the ends. `areas`: whole (each click steps), halves (top half on, bottom half back), halves_x (right half on,
-- left back), right_click (left click on, right click back). `target`: the part stepped is that one (a button that
-- steps a dial). `drag_to_turn`: a drag up or down steps it once every `drag_step` points. Raises `step`
-- ({ from, to, by }).
local function step_value(p, id, o, by)
    local from = K.get(p, id, o.name)
    local own = type(o.values) == "table" and #o.values > 0
    local list = own and o.values or (K.allowed and K.allowed(p, id, o.name))
    local to
    if not own and o.wrap and K.step_value then
        to = K.step_value(p, id, by, o.name)
    elseif type(list) == "table" and #list > 0 then
        local part = drawn(p, id)
        local at = 0
        for i, v in ipairs(list) do if tostring(v) == tostring(from) then at = i end end
        if at == 0 then at = by > 0 and 0 or #list + 1 end
        local i = at + by
        if o.wrap and not (part and part.wrap == false) then
            i = (i - 1) % #list + 1
        else
            i = math.max(1, math.min(#list, i))
        end
        to = list[i]
    else
        to = (tonumber(from) or 0) + by
        if o.name == "angle" then to = to % 360 end
    end
    K.set(p, id, o.name, to)
    if tostring(to) ~= tostring(from) then K.emit(p, "step", id, { from = from, to = to, by = by }) end
    return to
end

take("cycle", {
    schema = {
        { id = "values", type = "list", group = "cycle", label = "Values (else the part's allowed)", help = "The values a click steps through, in order; none: the part's own allowed values." },
        { id = "name", type = "text", default = "value", group = "cycle", label = "Value", help = "The value of the part that is stepped." },
        { id = "step", type = "int", default = 1, group = "cycle", label = "Step", help = "How many values one click moves on." },
        { id = "wrap", type = "bool", default = true, group = "cycle", label = "Wrap round", help = "On: past the last value comes the first again; off: it stops at the ends." },
        { id = "areas", type = "choice", default = "whole", choices = { "whole", "halves", "halves_x", "right_click" }, group = "cycle", label = "Click areas", help = "whole: every click steps on; halves: the top half on, the bottom back; halves_x: the right half on, the left back; right_click: a left click on, a right click back." },
        { id = "target", type = "selector", group = "cycle", label = "Steps another part", help = "Another part stepped in its place (a button that steps a dial); none: the part itself." },
        { id = "drag_to_turn", type = "bool", default = false, group = "cycle", label = "Drag to turn", help = "On: dragging up or down on the part also steps it." },
        { id = "drag_step", type = "int", default = 30, min = 1, group = "cycle", label = "Drag points a step", help = "With drag_to_turn: how far the pointer moves for one step, in points." },
    },
    attach = function(p, part, o)
        local target = o.target or part.id
        on_click(p, part.id, o, function(pp, rp)
            local by = o.step
            if o.areas == "halves" or o.areas == "halves_x" then
                local x, y, w, h = box(pp, rp.id)
                if x then
                    if o.areas == "halves" and pp.pointer.y >= y + h / 2 then by = -by end
                    if o.areas == "halves_x" and pp.pointer.x < x + w / 2 then by = -by end
                end
            end
            step_value(pp, target, o, by)
        end)
        if o.areas == "right_click" then
            on_click(p, part.id, o, function(pp) step_value(pp, target, o, -o.step) end, "right")
        end
    end,
    tick = function(p)
        local tk = TS(p)
        local d = tk.down or tk.up
        if not d then return end
        for _, l in ipairs(tk.live.cycle or {}) do
            if l.id == d.id and l.o.drag_to_turn and d.moved and gate(p, l.id, l.o) then
                local dy = d.y - (d.y2 or p.pointer.y)
                local steps = (dy > 0 and math.floor(dy / l.o.drag_step) or -math.floor(-dy / l.o.drag_step)) - (d.cycled or 0)
                for _ = 1, math.abs(steps) do step_value(p, l.o.target or l.id, l.o, steps > 0 and l.o.step or -l.o.step) end
                d.cycled = (d.cycled or 0) + steps
                swallow(p)
            end
        end
    end,
})

-- ── rotate ──────────────────────────────────────────────────────────────────
-- Turns the part: its value `angle` (degrees clockwise), in `steps` to a turn, or `free`; its picture turned with it
-- (`spin`). `by`: click (left on, right back), right_click (right only), drag (the angle follows the pointer round
-- the part's middle; `snap` to a step on letting go), knob (clicks and drags on the part `knob` turn it).
-- `turntable`: turned also as that part turns. Raises `rotate` ({ from, to }).
local function turn_to(p, id, to)
    local from = K.get(p, id, "angle") or 0
    to = to % 360
    if math.abs(to - from) < 1e-6 then return end
    K.set(p, id, "angle", to)
    K.emit(p, "rotate", id, { from = from, to = to })
end

local function turn_by(p, id, o, dir)
    local a = K.get(p, id, "angle") or 0
    local step = 360 / math.max(1, o.steps)
    turn_to(p, id, math.floor((a + dir * step) / step + 0.5) * step)
end

take("rotate", {
    schema = {
        { id = "steps", type = "int", default = 4, min = 1, group = "rotate", label = "Steps to a turn", help = "How many steps make a full turn (4: quarter turns)." },
        { id = "free", type = "bool", default = false, group = "rotate", label = "Any angle", help = "On: the part turns to any angle, not only by steps." },
        { id = "snap", type = "bool", default = true, group = "rotate", label = "Snap to a step on letting go", help = "With a drag: on letting go, the angle goes to the nearest step." },
        { id = "by", type = "choice", default = "click", choices = { "click", "right_click", "drag", "knob" }, group = "rotate", label = "Turned by", help = "click: a left click turns on, a right click back; right_click: right clicks only; drag: the angle follows the pointer round the part's middle; knob: clicks and drags on the knob part." },
        { id = "knob", type = "selector", group = "rotate", label = "Knob", help = "With by = knob: the part whose clicks and drags turn this one." },
        { id = "turntable", type = "selector", group = "rotate", label = "Turns with", help = "A part this one turns with, as if it lay on it." },
        { id = "spin", type = "bool", default = true, group = "rotate", label = "Picture turned by the angle", help = "On: the part's picture is drawn turned by its angle." },
    },
    attach = function(p, part, o)
        if o.spin and part.spin == nil then part.spin = true end
        if o.by == "drag" and not part.act then part.act = function() end end
        local handle = o.by == "knob" and o.knob or part.id
        if o.by == "click" or o.by == "knob" then
            on_click(p, handle, o, function(pp) turn_by(pp, part.id, o, 1) end)
            on_click(p, handle, o, function(pp) turn_by(pp, part.id, o, -1) end, "right")
        elseif o.by == "right_click" then
            on_click(p, handle, o, function(pp) turn_by(pp, part.id, o, 1) end, "right")
        end
    end,
    tick = function(p)
        local tk = TS(p)
        local d = tk.down or tk.up
        for _, l in ipairs(tk.live.rotate or {}) do
            local o = l.o
            if o.turntable then
                local a = K.get(p, o.turntable, "angle") or 0
                local was = tk.last_angle[l.id]
                if was and a ~= was then turn_to(p, l.id, (K.get(p, l.id, "angle") or 0) + a - was) end
                tk.last_angle[l.id] = a
            end
            local handle = o.by == "knob" and o.knob or l.id
            if d and d.id == handle and d.moved and (o.by == "drag" or o.by == "knob") and gate(p, l.id, o) then
                local cx, cy = center(p, l.id)
                if cx then
                    local x, y = d.x2 or p.pointer.x, d.y2 or p.pointer.y
                    local a0 = math.deg(math.atan2(d.y - cy, d.x - cx))
                    local a1 = math.deg(math.atan2(y - cy, x - cx))
                    d.base = d.base or (K.get(p, l.id, "angle") or 0)
                    local a = d.base + a1 - a0
                    local step = 360 / math.max(1, o.steps)
                    if not o.free or (d.x2 and o.snap) then a = math.floor(a / step + 0.5) * step end
                    turn_to(p, l.id, a)
                    swallow(p)
                end
            end
        end
    end,
})

-- ── drop ────────────────────────────────────────────────────────────────────
-- The part is a slot: a part dragged onto it, or the hand's piece clicked onto it, goes in if the slot `accepts` its
-- kind (a list of kinds, or a selector; none given: any) and has room (`capacity`). `swap`: a full slot gives its
-- piece back to where the new one came from. `copy`: the piece goes home and the slot keeps its kind (a source's
-- copies). `consume`: the piece is used up. A slot that is a structure's place takes pieces as the structure says.
-- The slot's values: `count` and `holds` (its pieces' ids, or kinds for copies, joined by commas); a piece's `pos` is
-- its slot. Raises `drop` ({ piece, slot, kind }).
local function accepts(p, slot, o, piece)
    if o.accepts == nil then return true end
    local k = kind_of(p, piece)
    if type(o.accepts) == "table" then
        for _, a in ipairs(o.accepts) do if a == k or a == piece then return true end end
        return false
    end
    return K.matches and K.matches(p, o.accepts, piece, slot) or (o.accepts == k)
end

local function slot_values(p, slot)
    local tk = TS(p)
    local list = tk.slots[slot] or {}
    K.set(p, slot, "count", #list)
    K.set(p, slot, "holds", table.concat(list, ","))
end

local function take_out(p, piece)
    local tk = TS(p)
    local slot = tk.slot_of[piece]
    if not slot then return nil end
    local list = tk.slots[slot] or {}
    for i = #list, 1, -1 do if list[i] == piece then table.remove(list, i) end end
    tk.slot_of[piece] = nil
    slot_values(p, slot)
    return slot
end

local function seat(p, piece, slot)
    local tk = TS(p)
    local list = tk.slots[slot] or {}
    tk.slots[slot] = list
    list[#list + 1] = piece
    tk.slot_of[piece] = slot
    local x, y, w, h = box(p, slot)
    local px, py, pw, ph = box(p, piece)
    if x and pw then tk.at[piece] = { x + (w - pw) / 2, y + (h - ph) / 2 } end
    K.set(p, piece, "pos", slot)
    slot_values(p, slot)
end

-- A piece put into a slot (from a drag or the hand): whether it went in.
local function drop_into(p, piece, slot, o, from_at)
    if piece == slot or not accepts(p, slot, o, piece) then return false end
    local tk = TS(p)
    local kind = kind_of(p, piece)
    if K.place and K.can_put and K.place(p, slot) and K.where and K.where(p, piece) ~= nil then
        if not K.can_put(p, piece, slot) then return false end
        K.put(p, piece, slot)
        tk.float[piece] = nil
        K.emit(p, "drop", slot, { piece = piece, slot = slot, kind = kind })
        return true
    end
    local list = tk.slots[slot] or {}
    if o.copy then
        if #list >= o.capacity then return false end
        list[#list + 1] = tostring(kind or piece)
        tk.slots[slot] = list
        slot_values(p, slot)
        tk.float[piece] = nil
        K.emit(p, "drop", slot, { piece = piece, slot = slot, kind = kind, copy = true })
        return true
    end
    if tk.slot_of[piece] == slot then
        tk.float[piece] = nil
        return true
    end
    if #list >= o.capacity then
        if not o.swap or #list == 0 then return false end
        local out = list[#list]
        local back = tk.slot_of[piece]
        take_out(p, out)
        if back then seat(p, out, back) else tk.at[out] = from_at end
        K.set(p, out, "pos", back or false)
    end
    take_out(p, piece)
    tk.float[piece] = nil
    if o.consume then
        list = tk.slots[slot] or {}
        tk.slots[slot] = list
        list[#list + 1] = piece
        slot_values(p, slot)
        tk.gone[piece] = true
        tk.at[piece] = nil
    else
        seat(p, piece, slot)
    end
    if TS(p).hand == piece then TS(p).hand = nil end
    K.emit(p, "drop", slot, { piece = piece, slot = slot, kind = kind })
    return true
end

-- The hand's piece clicked onto a slot: whether it went in.
drop_click = function(pp, slot, o)
    local h = held(pp)
    if h == nil or h == slot or not gate(pp, slot, o) then return false end
    local tk = TS(pp)
    local was = tk.at[h]
    if K.held and K.held(pp) ~= nil and K.place and K.place(pp, slot) then
        if not accepts(pp, slot, o, h) or not K.can_put(pp, h, slot) then return false end
        K.put(pp, h, slot)
        K.emit(pp, "drop", slot, { piece = h, slot = slot, kind = kind_of(pp, h) })
        return true
    end
    local copy, counted = tk.hand_copy, tk.hand_counted
    tk.hand, tk.hand_copy, tk.hand_counted = nil, nil, nil
    tk.float[h] = nil
    local how = copy and setmetatable({ copy = true }, { __index = o }) or o
    if drop_into(pp, h, slot, how, was) then return true end
    tk.hand, tk.hand_copy, tk.hand_counted = h, copy, counted
    return false
end

take("drop", {
    schema = {
        { id = "accepts", type = "list", group = "drop", label = "Accepts (kinds, or a selector)", help = "The kinds of piece the slot takes (a kind, a list, or a selector of parts); none: any." },
        { id = "capacity", type = "int", default = 1, min = 1, group = "drop", label = "Holds", help = "How many pieces the slot holds." },
        { id = "swap", type = "bool", default = false, group = "drop", label = "Swap when full", help = "On: a piece dropped on a full slot changes places with the one there." },
        { id = "copy", type = "bool", default = false, group = "drop", label = "Keeps a copy (the piece goes home)", help = "On: the slot keeps a copy and the piece itself goes back home." },
        { id = "consume", type = "bool", default = false, group = "drop", label = "Uses the piece up", help = "On: the piece is used up as it goes in." },
    },
    attach = function(p, part, o)
        on_click(p, part.id, o, function(pp, rp) drop_click(pp, rp.id, o) end)
    end,
})

-- The slot under a point, among the parts that take drops (topmost first), and its options.
local function slot_at(p, x, y, except)
    local list = TS(p).live.drop or {}
    for i = #list, 1, -1 do
        local l = list[i]
        if l.id ~= except and inside(p, l.id, x, y) and gate(p, l.id, l.o) then return l.id, l.o end
    end
    return nil
end

-- ── drag ────────────────────────────────────────────────────────────────────
-- Moves the part freely with the pointer, within `bounds` ({ x, y, w, h }; else the scene). Let go over a slot (a
-- part taking `drop`) it goes in; else `snap_to`: places (a structure's place near it), grid (`grid` = { x, y, w,
-- h }: the cell's top left), none. Else `return`: home, stay (where it was let go), last (where it last lay).
-- `carry_turn`: a right click while carried turns it a step (`turn_steps` to a turn). Where it lies off its home is
-- its values `x` and `y` (its top left; none at home). Raises `move` ({ from, to, x, y }).
local function snap_grid(g, x, y)
    local gx, gy, gw, gh = g[1] or g.x or 0, g[2] or g.y or 0, g[3] or g.w or 1, g[4] or g.h or 1
    return gx + math.floor((x - gx) / gw + 0.5) * gw, gy + math.floor((y - gy) / gh + 0.5) * gh
end

take("drag", {
    schema = {
        { id = "bounds", type = "list", group = "drag", label = "Bounds (x, y, w, h)", help = "The box the part may be dragged within, { x, y, w, h }; none: the whole scene." },
        { id = "snap_to", type = "choice", default = "none", choices = { "none", "places", "grid" }, group = "drag", label = "Snaps to", help = "Let go away from a slot: places: into a structure's place near it; grid: to the cell of grid it is over; none: no snapping." },
        { id = "grid", type = "list", group = "drag", label = "Grid (x, y, cell w, cell h)", help = "With snap_to = grid: the grid's top left and cell size, { x, y, w, h }." },
        { id = "within", type = "int", default = 60, min = 0, group = "drag", label = "Snaps within (points)", help = "How near a place must be for the part to snap into it, in points." },
        { id = "return", type = "choice", default = "stay", choices = { "home", "stay", "last" }, group = "drag", label = "Let go elsewhere", help = "Let go where it neither drops nor snaps: home (back where it began), stay (where it was let go), last (where it last lay)." },
        { id = "carry_turn", type = "bool", default = false, group = "drag", label = "Turned while carried", help = "On: a right click while the part is carried turns it a step." },
        { id = "turn_steps", type = "int", default = 4, min = 1, group = "drag", label = "Turn steps", help = "With carry_turn: how many steps make a full turn." },
    },
    attach = function(p, part, o)
        if not part.act then part.act = function() end end
        if o.carry_turn then
            on_click(p, part.id, o, function(pp) turn_by(pp, part.id, { steps = o.turn_steps }, 1) end, "right")
        end
    end,
    tick = function(p)
        local tk = TS(p)
        local d = tk.down or tk.up
        if not d or not d.moved then return end
        local l
        for _, x in ipairs(tk.live.drag or {}) do if x.id == d.id then l = x end end
        if not l or not gate(p, l.id, l.o) then return end
        local o, id = l.o, l.id
        local x, y, w, h = box(p, id)
        if not x then return end
        if not d.grab then
            d.grab = { d.x - x, d.y - y, w, h }
            d.from_at = tk.at[id]
            d.from_xy = { x, y }
        end
        local px, py = d.x2 or p.pointer.x, d.y2 or p.pointer.y
        local nx, ny = px - d.grab[1], py - d.grab[2]
        local b = o.bounds or { 0, 0, R.area.w, R.area.h }
        nx = math.max(b[1], math.min(b[1] + b[3] - d.grab[3], nx))
        ny = math.max(b[2], math.min(b[2] + b[4] - d.grab[4], ny))
        swallow(p)
        if not d.x2 then
            tk.float[id] = { nx, ny }
            R.part_state(p, id).float = { nx, ny }
            return
        end
        tk.float[id] = nil
        R.part_state(p, id).float = nil
        local slot, so = slot_at(p, px, py, id)
        if slot and drop_into(p, id, slot, so, d.from_at) then return end
        if K.where and K.where(p, id) ~= nil and o.snap_to ~= "grid" then
            local place = K.place_at and K.place_at(p, px, py)
            if (not place or not K.can_put(p, id, place)) and K.nearest then place = K.nearest(p, nx + d.grab[3] / 2, ny + d.grab[4] / 2, o.within, id) end
            if place and K.can_put(p, id, place) and place ~= K.where(p, id) then
                K.put(p, id, place)
                return
            end
            if o["return"] ~= "stay" then return end
        end
        local was_slot = take_out(p, id)
        if was_slot then K.set(p, id, "pos", false) end
        if o.snap_to == "grid" and type(o.grid) == "table" then nx, ny = snap_grid(o.grid, nx, ny) end
        if o["return"] == "home" then
            tk.at[id] = nil
        elseif o["return"] == "last" then
            tk.at[id] = d.from_at
        else
            tk.at[id] = { nx, ny }
        end
        local to = tk.at[id]
        K.set(p, id, "x", to and to[1])
        K.set(p, id, "y", to and to[2])
        K.emit(p, "move", id, { from = d.from_xy, to = to and { to[1], to[2] } or nil, x = to and to[1], y = to and to[2] })
    end,
})

-- ── pick ────────────────────────────────────────────────────────────────────
-- A click takes the part into the puzzle's hand (`from = "self"`), or a copy from it (`from = "source"`: a tray's
-- source; `count` copies, -1 endless). `one_at_a_time`: picking another puts the one held back. The piece held follows
-- the pointer; a right click puts it back. Raises `pick` ({ part, kind }).
local function put_back(p)
    local tk = TS(p)
    local h = tk.hand
    if h == nil then
        if K.held and K.held(p) ~= nil and K.send_back then K.send_back(p, held(p)) end
        return
    end
    if tk.hand_copy then
        local left = K.get(p, h, "count")
        if left ~= nil and tk.hand_counted then K.set(p, h, "count", left + 1) end
    end
    tk.hand, tk.hand_copy, tk.hand_counted, tk.float[h] = nil, nil, nil, nil
end

take("pick", {
    schema = {
        { id = "from", type = "choice", default = "self", choices = { "self", "source" }, group = "pick", label = "Picks", help = "self: a click takes the part itself into the hand; source: a copy from it, as from a tray's source." },
        { id = "count", type = "int", default = -1, min = -1, group = "pick", label = "Copies a source gives (-1: endless)", help = "With from = source: how many copies it gives; -1: endless." },
        { id = "one_at_a_time", type = "bool", default = true, group = "pick", label = "One at a time", help = "On: picking up another puts the one held back." },
    },
    attach = function(p, part, o)
        on_click(p, part.id, o, function(pp, rp)
            local tk = TS(pp)
            if held(pp) == rp.id then return end
            if held(pp) ~= nil then
                if not o.one_at_a_time then return end
                put_back(pp)
            end
            local id = rp.id
            if rp.source and K.issue then
                local copy = K.issue(pp, id)
                if copy then K.emit(pp, "pick", copy, { part = copy, kind = kind_of(pp, copy), source = id }) end
                return
            end
            if K.where and K.where(pp, id) ~= nil and K.hold then
                if K.hold(pp, id) then K.emit(pp, "pick", id, { part = id, kind = kind_of(pp, id) }) end
                return
            end
            if o.from == "source" then
                if o.count >= 0 then
                    local left = K.get(pp, id, "count")
                    if left == nil then left = o.count end
                    if left <= 0 then return end
                    K.set(pp, id, "count", left - 1)
                end
                tk.hand, tk.hand_copy, tk.hand_counted = id, true, o.count >= 0
                K.emit(pp, "pick", id, { part = id, kind = kind_of(pp, id), copy = true })
                return
            end
            take_out(pp, id)
            tk.hand = id
            K.emit(pp, "pick", id, { part = id, kind = kind_of(pp, id) })
        end)
    end,
    tick = function(p)
        local tk = TS(p)
        local h = tk.hand
        if h == nil then return end
        local _, _, w, hh = box(p, h)
        if w and not tk.hand_copy then tk.float[h] = { p.pointer.x - w / 2, p.pointer.y - hh / 2 } end
        if (R.input or {}).right_released then put_back(p) end
    end,
})

-- ── slide ───────────────────────────────────────────────────────────────────
-- Moves the part along a line: `axis` x, y or xy in steps of `step` points (else its own size) within `bounds`,
-- stopped by the other sliding parts (and `blocks`, a selector); or along a structure (a piece on a grid, track or
-- ring: its places). `distance`: one (a step), until_stopped, drag (as far as dragged, by whole steps). A click
-- slides it one way it can go; a drag, the way dragged. `pushes`: it moves what it meets, if they can go. `wrap`:
-- off one end, on at the other; a part pushed must be one its take may move now (its gates). `axis = "long"`: along
-- its longer side (both ways when square), so a part turned to stand the other way slides the other way. `click =
-- false`: a click does not slide it (a drag still does). In a plane, where it lies is its values `x` and `y` (its top
-- left); on a structure, its `pos`. Raises `move` ({ from, to, dir }). R.kit.slide_fits(p, id, box) tells whether a
-- box ({ x, y, w, h }) would be free for a sliding part, and R.kit.slide_to(p, id, x, y, w, h) puts it there if so.
local DIRS = { right = { 1, 0 }, left = { -1, 0 }, down = { 0, 1 }, up = { 0, -1 } }
local DIR_ORDER = { "right", "left", "down", "up" }

local function axis_of(p, id, o)
    if o.axis ~= "long" then return o.axis end
    local _, _, w, h = box(p, id)
    if not w or math.abs(w - h) < 0.5 then return "xy" end
    return w > h and "x" or "y"
end

local function axis_allows(axis, dir)
    if axis == "x" then return dir == "left" or dir == "right" end
    if axis == "y" then return dir == "up" or dir == "down" end
    return true
end

local function overlaps(a, b)
    return a[1] < b[1] + b[3] - 0.5 and b[1] < a[1] + a[3] - 0.5 and a[2] < b[2] + b[4] - 0.5 and b[2] < a[2] + a[4] - 0.5
end

-- Where a sliding part lies now: its own placing, else its box.
local function slide_box(p, id)
    local x, y, w, h = box(p, id)
    if not x then return nil end
    local at = TS(p).at[id]
    if at then x, y = at[1], at[2] end
    return { x, y, w, h }
end

local function blockers(p, id, o)
    local out = {}
    for _, l in ipairs(TS(p).live.slide or {}) do
        if l.id ~= id and not TS(p).gone[l.id] then out[#out + 1] = l.id end
    end
    if o.blocks and K.select then
        for _, b in ipairs(K.select(p, o.blocks, id)) do if b ~= id then out[#out + 1] = b end end
    end
    return out
end

-- One step of a part in a plane: whether it went (pushing what it meets, if it may).
local function plane_step(p, id, o, dir, depth)
    local bx = slide_box(p, id)
    if not bx then return false end
    local v = DIRS[dir]
    local sx = o.step > 0 and o.step or bx[3]
    local sy = o.step > 0 and o.step or bx[4]
    local nb = { bx[1] + v[1] * sx, bx[2] + v[2] * sy, bx[3], bx[4] }
    local b = o.bounds or { 0, 0, R.area.w, R.area.h }
    if nb[1] < b[1] - 0.5 or nb[2] < b[2] - 0.5 or nb[1] + nb[3] > b[1] + b[3] + 0.5 or nb[2] + nb[4] > b[2] + b[4] + 0.5 then
        if not o.wrap then return false end
        if nb[1] < b[1] - 0.5 then nb[1] = b[1] + b[3] - nb[3] elseif nb[1] + nb[3] > b[1] + b[3] + 0.5 then nb[1] = b[1] end
        if nb[2] < b[2] - 0.5 then nb[2] = b[2] + b[4] - nb[4] elseif nb[2] + nb[4] > b[2] + b[4] + 0.5 then nb[2] = b[2] end
    end
    for _, other in ipairs(blockers(p, id, o)) do
        local ob = slide_box(p, other)
        if ob and overlaps(nb, ob) then
            if not (o.pushes and (depth or 0) < 8 and gate(p, other, o) and plane_step(p, other, o, dir, (depth or 0) + 1)) then return false end
        end
    end
    TS(p).at[id] = { nb[1], nb[2] }
    K.set(p, id, "x", nb[1])
    K.set(p, id, "y", nb[2])
    K.emit(p, "move", id, { from = { bx[1], bx[2] }, to = { nb[1], nb[2] }, dir = dir })
    return true
end

-- One step of a structure's piece: to the place beside its own that way, if it can go there.
local function place_step(p, id, o, dir, depth)
    local at = K.where(p, id)
    local to = at and K.step(p, at, dir, 1, { wrap = o.wrap })
    if not to then return false end
    local there = K.top and K.top(p, to)
    if there and there ~= id and not K.can_put(p, id, to) then
        if not (o.pushes and (depth or 0) < 8 and gate(p, there, o) and place_step(p, there, o, dir, (depth or 0) + 1)) then return false end
    end
    if not K.can_put(p, id, to) then return false end
    K.put(p, id, to)
    return true
end

local function slide(p, id, o, dir)
    if not axis_allows(axis_of(p, id, o), dir) and not (o.axis == "track" or o.axis == "ring") then return false end
    local on_places = K.where and K.where(p, id) ~= nil and K.step
    if o.axis == "track" or o.axis == "ring" then
        if not on_places then return false end
        dir = (dir == "right" or dir == "down") and "next" or "back"
    end
    local one = on_places and place_step or plane_step
    if not one(p, id, o, dir) then return false end
    if o.distance == "until_stopped" then
        for _ = 1, 64 do if not one(p, id, o, dir) then break end end
    end
    return true
end
K.slide = function(p, id, dir)
    for _, l in ipairs(TS(p).live.slide or {}) do
        if l.id == id then return slide(p, id, l.o, dir) end
    end
    return false
end

local function slide_opts(p, id)
    for _, l in ipairs(TS(p).live.slide or {}) do if l.id == id then return l.o end end
end

function K.slide_fits(p, id, bx)
    local o = slide_opts(p, id)
    if not o then return false end
    local b = o.bounds or { 0, 0, R.area.w, R.area.h }
    if bx[1] < b[1] - 0.5 or bx[2] < b[2] - 0.5 or bx[1] + bx[3] > b[1] + b[3] + 0.5 or bx[2] + bx[4] > b[2] + b[4] + 0.5 then
        return false
    end
    for _, other in ipairs(blockers(p, id, o)) do
        local ob = slide_box(p, other)
        if ob and overlaps(bx, ob) then return false end
    end
    return true
end

function K.slide_to(p, id, x, y, w, h)
    local was = slide_box(p, id)
    if not was then return false end
    if not K.slide_fits(p, id, { x, y, w or was[3], h or was[4] }) then return false end
    if math.abs(was[1] - x) < 0.5 and math.abs(was[2] - y) < 0.5 then return true end
    TS(p).at[id] = { x, y }
    K.set(p, id, "x", x)
    K.set(p, id, "y", y)
    K.emit(p, "move", id, { from = { was[1], was[2] }, to = { x, y } })
    return true
end

take("slide", {
    schema = {
        { id = "axis", type = "choice", default = "xy", choices = { "x", "y", "xy", "long", "track", "ring" }, group = "slide", label = "Along", help = "x: across; y: up and down; xy: either; long: along its longer side; track or ring: along a structure's places." },
        { id = "distance", type = "choice", default = "one", choices = { "one", "until_stopped", "drag" }, group = "slide", label = "How far", help = "one: a step a click; until_stopped: on until it meets something; drag: as far as it is dragged, by steps." },
        { id = "step", type = "int", default = 0, min = 0, group = "slide", label = "Step (points; 0: its size)", help = "How far one step is, in points; 0: the part's own width or height." },
        { id = "bounds", type = "list", group = "slide", label = "Bounds (x, y, w, h)", help = "The box it slides within, { x, y, w, h }; none: the whole scene." },
        { id = "blocks", type = "selector", group = "slide", label = "Also stopped by (a selector)", help = "More parts that stop it, besides other sliding parts (a selector)." },
        { id = "pushes", type = "bool", default = false, group = "slide", label = "Pushes what it meets", help = "On: it pushes what it meets along with it, if there is room." },
        { id = "wrap", type = "bool", default = false, group = "slide", label = "Wraps round", help = "On: sliding off one side brings it in at the other." },
        { id = "click", type = "bool", default = true, group = "slide", label = "A click slides it (else only a drag)", help = "On: a click slides it a step (toward the click); off: it moves only by dragging." },
    },
    attach = function(p, part, o)
        if not o.click then
            if not part.act then part.act = function() end end
            return
        end
        on_click(p, part.id, o, function(pp, rp)
            local axis = axis_of(pp, rp.id, o)
            for _, dir in ipairs(DIR_ORDER) do
                if axis_allows((axis == "track" or axis == "ring") and "x" or axis, dir) and slide(pp, rp.id, o, dir) then return end
            end
        end)
    end,
    tick = function(p)
        local tk = TS(p)
        local d = tk.up
        if not d or not d.moved then return end
        for _, l in ipairs(tk.live.slide or {}) do
            if l.id == d.id and gate(p, l.id, l.o) then
                swallow(p)
                local dx, dy = d.x2 - d.x, d.y2 - d.y
                local dir
                if math.abs(dx) >= math.abs(dy) then dir = dx > 0 and "right" or "left" else dir = dy > 0 and "down" or "up" end
                if l.o.distance == "drag" then
                    local bx = slide_box(p, l.id)
                    local size = l.o.step > 0 and l.o.step or ((dir == "left" or dir == "right") and bx[3] or bx[4])
                    local n = math.floor(math.max(math.abs(dx), math.abs(dy)) / math.max(1, size) + 0.5)
                    for _ = 1, n do if not slide(p, l.id, l.o, dir) then break end end
                else
                    slide(p, l.id, l.o, dir)
                end
            end
        end
    end,
})

-- ── connect ─────────────────────────────────────────────────────────────────
-- Joins two parts with a line: a click on a `from` part then on a `to` part (selectors; either may come first), or a
-- drag from one to the other. `one_to_one`: a part is in one link at most (a new one replaces it); else `many`.
-- A link clicked again (its two ends) comes apart. `cross = false`: a link that would cross another is refused.
-- `keep_on_wrong = false`: links come apart on a wrong try. Each part's value `joined` lists its partners. Raises
-- `connect` ({ from, to, removed }).
local function seg_cross(a, b, c, d)
    local function orient(p1, p2, p3) return (p2[1] - p1[1]) * (p3[2] - p1[2]) - (p2[2] - p1[2]) * (p3[1] - p1[1]) end
    if (a[1] == c[1] and a[2] == c[2]) or (a[1] == d[1] and a[2] == d[2]) or (b[1] == c[1] and b[2] == c[2]) or (b[1] == d[1] and b[2] == d[2]) then return false end
    local d1, d2, d3, d4 = orient(c, d, a), orient(c, d, b), orient(a, b, c), orient(a, b, d)
    return ((d1 > 0 and d2 < 0) or (d1 < 0 and d2 > 0)) and ((d3 > 0 and d4 < 0) or (d3 < 0 and d4 > 0))
end

local function joined_values(p, id)
    local out = {}
    for _, l in ipairs(TS(p).links) do
        if l.a == id then out[#out + 1] = l.b elseif l.b == id then out[#out + 1] = l.a end
    end
    table.sort(out)
    K.set(p, id, "joined", table.concat(out, ","))
end

local function link(p, a, b, o)
    local tk = TS(p)
    if a == b then return end
    local ok_ab = K.matches(p, o.from, a) and K.matches(p, o.to, b)
    local ok_ba = K.matches(p, o.from, b) and K.matches(p, o.to, a)
    if not (ok_ab or ok_ba) then return end
    if ok_ba and not ok_ab then a, b = b, a end
    for i, l in ipairs(tk.links) do
        if (l.a == a and l.b == b) or (l.a == b and l.b == a) then
            table.remove(tk.links, i)
            joined_values(p, a)
            joined_values(p, b)
            K.emit(p, "connect", a, { from = a, to = b, removed = true })
            return
        end
    end
    if not o.cross then
        local pa, pb = { center(p, a) }, { center(p, b) }
        for _, l in ipairs(tk.links) do
            local pc, pd = { center(p, l.a) }, { center(p, l.b) }
            if pa[1] and pc[1] and seg_cross(pa, pb, pc, pd) then return end
        end
    end
    if o.mode == "one_to_one" then
        for i = #tk.links, 1, -1 do
            local l = tk.links[i]
            if l.a == a or l.b == a or l.a == b or l.b == b then
                table.remove(tk.links, i)
                joined_values(p, l.a)
                joined_values(p, l.b)
                K.emit(p, "connect", l.a, { from = l.a, to = l.b, removed = true })
            end
        end
    end
    tk.links[#tk.links + 1] = { a = a, b = b, o = o }
    joined_values(p, a)
    joined_values(p, b)
    K.emit(p, "connect", a, { from = a, to = b })
end

-- The links drawn so far: a list of { a, b } (from, to).
function K.links_drawn(p)
    local out = {}
    for _, l in ipairs(TS(p).links) do out[#out + 1] = { a = l.a, b = l.b } end
    return out
end

take("connect", {
    schema = {
        { id = "from", type = "selector", default = "all", group = "connect", label = "From (a selector)", help = "The parts a link may start at (a selector; all: any part with this take)." },
        { id = "to", type = "selector", default = "all", group = "connect", label = "To (a selector)", help = "The parts a link may end at (a selector; all: any part with this take)." },
        { id = "mode", type = "choice", default = "one_to_one", choices = { "one_to_one", "many" }, group = "connect", label = "Links a part may have", help = "one_to_one: a part has at most one link, a new one replacing it; many: a part may have any number." },
        { id = "line_color", type = "text", group = "line", label = "Line color", help = "The line's color; none given: the theme's mark." },
        { id = "line_width", type = "int", default = 4, min = 1, group = "line", label = "Line width", help = "How thick a link is drawn, in points." },
        { id = "cross", type = "bool", default = true, group = "connect", label = "Links may cross", help = "Off: a link that would cross one already drawn is refused." },
        { id = "keep_on_wrong", type = "bool", default = true, group = "connect", label = "Kept on a wrong try", help = "Off: a wrong try clears every link drawn." },
    },
    attach = function(p, part, o)
        local tk = TS(p)
        if tk.pending == part.id then part.selected = true end
        on_click(p, part.id, o, function(pp, rp)
            local t = TS(pp)
            if t.pending == nil then
                t.pending = rp.id
            elseif t.pending == rp.id then
                t.pending = nil
            else
                local a = t.pending
                t.pending = nil
                link(pp, a, rp.id, o)
            end
        end)
    end,
    tick = function(p)
        local tk = TS(p)
        local d = tk.up
        if not d or not d.moved then return end
        local from, o
        for _, l in ipairs(tk.live.connect or {}) do if l.id == d.id then from, o = l.id, l.o end end
        if not from or not gate(p, from, o) then return end
        swallow(p)
        tk.pending = nil
        for _, l in ipairs(tk.live.connect or {}) do
            if l.id ~= from and inside(p, l.id, d.x2, d.y2) then link(p, from, l.id, o) return end
        end
    end,
})

-- ── draw_path ───────────────────────────────────────────────────────────────
-- Draws a route from node to node along links: `nodes` (a selector), `links` (pairs of ids; else the structures'
-- links, else each node's `links`). A click (or a drag over them) on a node linked to the last one adds it; on the
-- one before the last, takes the last back (`undo`: how many times; -1 no limit). `retrace`: a link may be used
-- again. `start`: the node it must begin on (else any). Nodes on the route are selected. Raises `path` ({ path,
-- node, undo }).
local function linked(p, o, a, b)
    if type(o.links) == "table" then
        for _, l in ipairs(o.links) do
            if (l[1] == a and l[2] == b) or (l[1] == b and l[2] == a) then return true end
        end
        return false
    end
    if K.open_between then
        local ok = K.open_between(p, a, b)
        if ok ~= nil then return ok and true or false end
    end
    return K.matches and (K.matches(p, "linked:" .. a, b) or K.matches(p, "linked:" .. b, a)) or false
end

local function path_state(p, o)
    local tk = TS(p)
    local name = o.id or "path"
    local st = tk.paths[name]
    if not st then
        st = { nodes = {}, undone = 0 }
        tk.paths[name] = st
    end
    return st
end

-- The route drawn by a draw_path take (`id`, else "path"): a list of node ids.
function K.path_drawn(p, name)
    local st = TS(p).paths[name or "path"]
    local out = {}
    for _, n in ipairs(st and st.nodes or {}) do out[#out + 1] = n end
    return out
end

local function path_add(p, o, node)
    local st = path_state(p, o)
    local list = st.nodes
    local n = #list
    if not K.matches(p, o.nodes, node) then return end
    if n == 0 then
        if o.start and o.start ~= "any" and o.start ~= node then return end
        list[1] = node
    elseif list[n] == node then
        return
    elseif n >= 2 and list[n - 1] == node then
        if o.undo >= 0 and st.undone >= o.undo then return end
        st.undone = st.undone + 1
        table.remove(list)
        K.emit(p, "path", node, { path = K.path_drawn(p, o.id), node = node, undo = true })
        return
    else
        if not linked(p, o, list[n], node) then return end
        if not o.retrace then
            for i = 1, n - 1 do
                if (list[i] == list[n] and list[i + 1] == node) or (list[i] == node and list[i + 1] == list[n]) then return end
            end
        end
        list[n + 1] = node
    end
    K.emit(p, "path", node, { path = K.path_drawn(p, o.id), node = node })
end

take("draw_path", {
    schema = {
        { id = "id", type = "text", default = "path", group = "path", label = "Route's name", help = "The route's name, which goals and effects read it by." },
        { id = "nodes", type = "selector", default = "node:*", group = "path", label = "Nodes (a selector)", help = "The parts the route is drawn through (a selector)." },
        { id = "links", type = "list", group = "path", label = "Links (pairs; else the structure's)", help = "The pairs of nodes a step may go between; none: the structure's own links." },
        { id = "undo", type = "int", default = -1, min = -1, group = "path", label = "Steps back allowed (-1: any)", help = "How many steps back a click on the route's last node but one may take; -1: any number, 0: none." },
        { id = "retrace", type = "bool", default = false, group = "path", label = "A link used again", help = "On: a link already on the route may be used again." },
        { id = "start", type = "part", default = "any", group = "path", label = "Starts on", help = "Where the route must begin: a node's id, or any." },
        { id = "line_color", type = "text", group = "line", label = "Line color", help = "The line's color; none given: the theme's mark." },
        { id = "line_width", type = "int", default = 4, min = 1, group = "line", label = "Line width", help = "How thick the route is drawn, in points." },
    },
    attach = function(p, part, o)
        local st = path_state(p, o)
        for _, n in ipairs(st.nodes) do if n == part.id then part.selected = true end end
        on_click(p, part.id, o, function(pp, rp) path_add(pp, o, rp.id) end)
    end,
    tick = function(p)
        local tk = TS(p)
        local d = tk.down or tk.up
        if not d or not d.moved then return end
        local px, py = d.x2 or p.pointer.x, d.y2 or p.pointer.y
        local started = false
        for _, l in ipairs(tk.live.draw_path or {}) do
            if l.id == d.id then started = true end
        end
        if not started then return end
        swallow(p)
        for _, l in ipairs(tk.live.draw_path or {}) do
            if gate(p, l.id, l.o) then
                local st = path_state(p, l.o)
                if #st.nodes == 0 and l.id == d.id then path_add(p, l.o, l.id) end
                if inside(p, l.id, px, py) then path_add(p, l.o, l.id) end
            end
        end
    end,
})

-- ── step_to ─────────────────────────────────────────────────────────────────
-- The part is a place (or a piece on one) of any structure (a grid of any shape, a graph, a track): a click on it
-- moves `piece` there (a selector: its first match), if the place can be reached from where the piece lies:
-- `reach` linked (a place next to it: a neighbor across a side, or along a link), path (any place along a way of
-- free places, at most `steps` links; 0: any) or any. `diagonal`: across corners too; `walls`: through walls too;
-- `free`: only to an empty place. `choose`: a click on one of `piece`'s matches chooses it (shown selected), and the
-- next click on a place moves that one. The move raises `move` ({ from, to }).
local function step_to(p, id, o)
    local tk = TS(p)
    if o.choose and K.matches(p, o.piece, id) and K.where(p, id) then
        tk.move_chosen = tk.move_chosen ~= id and id or nil
        return
    end
    local there = (K.place(p, id) and id) or K.where(p, id)
    if not there then return end
    local mover = o.choose and tk.move_chosen or nil
    if not mover then
        local list = K.select(p, o.piece)
        if not o.choose or #list == 1 then mover = list[1] end
    end
    local at = mover and K.where(p, mover)
    if not at or at == there then return end
    if o.free and #K.contents(p, there) > 0 then return end
    if not K.can_put(p, mover, there) then return end
    local how = { diagonal = o.diagonal, walls = o.walls }
    local ok = o.reach == "any"
    if o.reach == "linked" then
        for _, n in ipairs(K.neighbors(p, at, how)) do if n == there then ok = true end end
    elseif o.reach == "path" then
        how.free = true
        local way = K.path(p, at, there, how)
        ok = way ~= nil and (o.steps == 0 or #way - 1 <= o.steps)
    end
    if not ok then return end
    K.put(p, mover, there)
    if o.choose then tk.move_chosen = nil end
end

take("step_to", {
    schema = {
        { id = "piece", type = "selector", default = "piece:me", group = "step_to", label = "The piece moved (or the pieces chosen from)", help = "The piece moved by a click on a place (a part, or a selector of pieces to choose from)." },
        { id = "choose", type = "bool", default = false, group = "step_to", label = "A click on one of them chooses it first", help = "On: a click on one of the pieces chooses it first, then a click on a place moves it." },
        { id = "reach", type = "choice", default = "linked", choices = { "linked", "path", "any" }, group = "step_to", label = "Places it may go to", help = "linked: only to a neighbor; path: along links through empty places; any: to any place." },
        { id = "steps", type = "int", default = 0, min = 0, group = "step_to", label = "Most links along the way (path; 0: any)", help = "With reach = path: the most links along the way; 0: any number." },
        { id = "diagonal", type = "bool", default = false, group = "step_to", label = "Across corners too (square grids)", help = "On: on a square grid, places across a corner count as linked too." },
        { id = "walls", type = "bool", default = false, group = "step_to", label = "Through walls too", help = "On: walls between places do not stop it." },
        { id = "free", type = "bool", default = true, group = "step_to", label = "Only to an empty place", help = "On: it moves only to an empty place." },
    },
    attach = function(p, part, o)
        if TS(p).move_chosen == part.id then part.selected = true end
        on_click(p, part.id, o, function(pp, rp) step_to(pp, rp.id, o) end)
    end,
})

-- ── type ────────────────────────────────────────────────────────────────────
-- The part is a field typed into: `length` (0: any), `mask` (any, digits, letters, alnum, or a character class such
-- as "[0-9A-F]"), `case` (keep, upper, lower). `keyboard`: physical, or onscreen (keys `typekey:N` of the characters
-- in `keys`, with `typekey:back` and `typekey:enter`, placed under the field and moved by the layout like any part).
-- `enter`: key (the Enter key, or the on-screen one) or auto (at the length). A click on a field puts the typing there
-- (the first field has it at first). Its value (`name`) is the text. Raises `type` ({ text, char }), and on entering
-- ({ text, done = true }).
local MASKS = { digits = "%d", letters = "%a", alnum = "%w" }

local function fields(p) return TS(p).live.type or {} end

local function focused(p)
    local tk = TS(p)
    for _, l in ipairs(fields(p)) do if l.id == tk.focus then return l end end
    local first = fields(p)[1]
    if first then tk.focus = first.id end
    return first
end

local function type_char(p, l, ch)
    local o = l.o
    local text = tostring(K.get(p, l.id, o.name) or "")
    if ch == "\b" then
        if #text == 0 then return end
        text = text:sub(1, -2)
        K.set(p, l.id, o.name, text)
        K.emit(p, "type", l.id, { text = text, char = ch })
        return
    end
    if ch == "\n" then
        K.emit(p, "type", l.id, { text = text, done = true })
        return
    end
    if o.mask ~= "any" then
        local class = MASKS[o.mask] or o.mask
        if not ch:match("^" .. class .. "$") then return end
    elseif not ch:match("^[%w%p ]$") then
        return
    end
    if o.case == "upper" then ch = ch:upper() elseif o.case == "lower" then ch = ch:lower() end
    if o.length > 0 and #text >= o.length then return end
    text = text .. ch
    K.set(p, l.id, o.name, text)
    K.emit(p, "type", l.id, { text = text, char = ch })
    if o.enter == "auto" and o.length > 0 and #text >= o.length then
        K.emit(p, "type", l.id, { text = text, done = true })
    end
end

take("type", {
    schema = {
        { id = "name", type = "text", default = "value", group = "field", label = "Value", help = "The value of the part the typed text is written into." },
        { id = "length", type = "int", default = 0, min = 0, group = "field", label = "Length (0: any)", help = "How many characters it holds; 0: any number." },
        { id = "mask", type = "text", default = "any", group = "field", label = "Characters (any, digits, letters, alnum, or a class)", help = "The characters it takes: any, digits, letters, alnum, or a character class of your own." },
        { id = "case", type = "choice", default = "keep", choices = { "keep", "upper", "lower" }, group = "field", label = "Case", help = "keep: as typed; upper or lower: changed to that case." },
        { id = "keyboard", type = "choice", default = "physical", choices = { "physical", "onscreen" }, group = "keyboard", label = "Keyboard", help = "physical: typed on the player's own keyboard; onscreen: keys drawn on the screen as well." },
        { id = "keys", type = "text", default = "ABCDEFGHIJKLMNOPQRSTUVWXYZ", group = "keyboard", label = "On-screen keys", help = "The keys drawn on the screen, in order." },
        { id = "per_row", type = "int", default = 10, min = 1, group = "keyboard", label = "Keys to a row", help = "How many on-screen keys are in a row." },
        { id = "key_size", type = "int", default = 36, min = 8, group = "keyboard", label = "Key size", help = "An on-screen key's width and height, in points." },
        { id = "enter", type = "choice", default = "key", choices = { "key", "auto" }, group = "field", label = "Entered by", help = "key: the text is entered by Enter (or an Enter key); auto: as soon as it is full." },
    },
    attach = function(p, part, o)
        local tk = TS(p)
        if tk.focus == part.id then part.selected = true end
        on_click(p, part.id, o, function(pp, rp) TS(pp).focus = rp.id end)
    end,
    tick = function(p)
        local l = focused(p)
        if not l or not gate(p, l.id, l.o) then return end
        local input = R.input or {}
        if l.o.keyboard == "physical" then
            for ch in tostring(input.typed or ""):gmatch(".") do type_char(p, l, ch) end
        end
        for _, key in ipairs(input.keys or {}) do
            if key == 8 then type_char(p, l, "\b") elseif key == 13 and l.o.enter == "key" and not R.caption then type_char(p, l, "\n") end
        end
    end,
})

-- The on-screen keys, under the field that has the typing.
extra_parts.typekeys = {
    parts = function(p, m, out)
        local tk = TS(p)
        local l
        for _, x in ipairs(tk.live.type or {}) do
            if x.o.keyboard == "onscreen" and (l == nil or x.id == tk.focus) then l = x end
        end
        if not l then return end
        local fx, fy, fw, fh = box(p, l.id)
        if not fx then return end
        local o = l.o
        local size, per = o.key_size, o.per_row
        local chars = {}
        for ch in tostring(o.keys):gmatch(".") do chars[#chars + 1] = ch end
        local x0 = math.max(0, fx + fw / 2 - per * (size + 4) / 2)
        local y0 = fy + fh + 8
        local function add(id, i, label, ch)
            local r, c = math.floor((i - 1) / per), (i - 1) % per
            out[#out + 1] = { id = id, x = x0 + c * (size + 4), y = y0 + r * (size + 4), w = size, h = size, label = label,
                color = "stone", act = function(pp) type_char(pp, l, ch) end }
        end
        for i, ch in ipairs(chars) do add("typekey:" .. i, i, ch, ch) end
        add("typekey:back", #chars + 1, "<", "\b")
        if o.enter == "key" then add("typekey:enter", #chars + 2, ">", "\n") end
    end,
}

-- ── hold ────────────────────────────────────────────────────────────────────
-- Held down, the part's value (`name`) fills by `rate` a second up to `max`; let go, it keeps it, or drains by
-- `drain` a second down to `min` (`release`). Raises `hold` ({ value }) when let go.
take("hold", {
    schema = {
        { id = "name", type = "text", default = "value", group = "hold", label = "Value", help = "The value of the part that fills while it is held." },
        { id = "rate", type = "number", default = 50, group = "hold", label = "Fills a second", help = "How much the value fills each second it is held." },
        { id = "min", type = "number", default = 0, group = "hold", label = "Least", help = "The lowest the value goes." },
        { id = "max", type = "number", default = 100, group = "hold", label = "Most", help = "The highest the value goes." },
        { id = "release", type = "choice", default = "keep", choices = { "keep", "drain" }, group = "hold", label = "Let go", help = "Let go: keep holds the value where it is; drain lets it fall back." },
        { id = "drain", type = "number", default = 50, min = 0, group = "hold", label = "Drains a second", help = "With release = drain: how much the value falls each second." },
    },
    attach = function(p, part, o)
        if not part.act then part.act = function() end end
    end,
    tick = function(p, ms)
        local tk = TS(p)
        for _, l in ipairs(tk.live.hold or {}) do
            local o = l.o
            local v = tk.hold[l.id]
            if v == nil then v = tonumber(K.get(p, l.id, o.name)) or o.min end
            local holding = tk.down and tk.down.id == l.id and gate(p, l.id, o)
            if holding then
                v = math.min(o.max, v + o.rate * ms / 1000)
            elseif o.release == "drain" then
                v = math.max(o.min, v - o.drain * ms / 1000)
            end
            tk.hold[l.id] = v
            K.set(p, l.id, o.name, math.floor(v + 0.5))
            if tk.up and tk.up.id == l.id then
                swallow(p)
                K.emit(p, "hold", l.id, { value = math.floor(v + 0.5) })
            end
        end
    end,
})

-- ── hover ───────────────────────────────────────────────────────────────────
-- The pointer over the part (`radius` 0), or within `radius` points of its middle: its value `near` (0 to 100, the
-- closer the more), `inside` (true or false); within, it shows `show` (lit, selected, correct or none) and plays
-- `sound` as the pointer comes in. Raises `hover` ({ near, inside }) as the pointer comes in and goes out.
take("hover", {
    schema = {
        { id = "radius", type = "int", default = 0, min = 0, group = "hover", label = "Radius (0: over the part)", help = "How near the pointer must be to the part's middle, in points; 0: over the part itself." },
        { id = "show", type = "choice", default = "lit", choices = { "lit", "selected", "correct", "none" }, group = "hover", label = "Shown within as", help = "How the part shows while the pointer is within: lit, selected, correct, or no change." },
        { id = "sound", type = "sound", group = "hover", label = "Sound coming in", help = "A sound played as the pointer comes within." },
    },
    attach = function(p, part, o)
        if TS(p).hover[part.id] then show_state(p, part, o.show, true) end
    end,
    tick = function(p)
        local tk = TS(p)
        local ptr = p.pointer
        for _, l in ipairs(tk.live.hover or {}) do
            local o = l.o
            local near, within = 0, false
            if ptr.inside and gate(p, l.id, o) then
                if o.radius > 0 then
                    local cx, cy = center(p, l.id)
                    if cx then
                        local dist = math.sqrt((ptr.x - cx) ^ 2 + (ptr.y - cy) ^ 2)
                        within = dist <= o.radius
                        near = within and math.floor((1 - dist / o.radius) * 100 + 0.5) or 0
                    end
                else
                    within = inside(p, l.id, ptr.x, ptr.y)
                    near = within and 100 or 0
                end
            end
            K.set(p, l.id, "near", near)
            if within ~= (tk.hover[l.id] == true) then
                tk.hover[l.id] = within or nil
                K.set(p, l.id, "inside", within)
                if within and o.sound then neo.sound(o.sound) end
                K.emit(p, "hover", l.id, { near = near, inside = within })
            end
        end
    end,
})

-- ── key ─────────────────────────────────────────────────────────────────────
-- Keyboard keys act on the part: `keys = { left = "prev", space = "press", ["65"] = "step" }` (a key's name or code to
-- what it does): press (as a click), next or prev (its cycle or rotate on or back), left, right, up or down (its
-- slide that way), or an event's name (raised on the part). `repeat_ms`: a key held (its repeats) acts at most once
-- in so long. `hold_ms`: a key held acts again every so long (the system's repeats then left out), where the host
-- reports keys let go. Raises `key` ({ key, does }).
local key_code = R.key_code

-- The step toward a point (tx, ty) from (x, y) at `speed` points a second over `ms` (speed 0 or less: all the way),
-- none when nearer than `near`: dx, dy. Shared by the parts that follow the pointer (the steer take, G1's actors).
function K.toward(x, y, tx, ty, speed, ms, near)
    local ex, ey = tx - x, ty - y
    local d = math.sqrt(ex * ex + ey * ey)
    if d <= (near or 0) then return 0, 0 end
    local go = (speed and speed > 0) and math.min(d, speed * ms / 1000) or d
    return ex / d * go, ey / d * go
end

local function key_does(p, id, does)
    local part = drawn(p, id)
    if does == "press" then
        if part then R.press_part(p, part) end
    elseif does == "next" or does == "prev" then
        local by = does == "next" and 1 or -1
        for _, l in ipairs(TS(p).live.cycle or {}) do
            if l.id == id then step_value(p, l.o.target or id, l.o, by * l.o.step) return end
        end
        for _, l in ipairs(TS(p).live.rotate or {}) do
            if l.id == id then turn_by(p, id, l.o, by) return end
        end
    elseif DIRS[does] then
        K.slide(p, id, does)
    elseif type(does) == "string" then
        K.emit(p, does, id, nil)
    end
end

take("key", {
    schema = {
        { id = "keys", type = "list", default = {}, group = "key", label = "Keys and what they do", help = "The keys this take answers and what each does: a way to move (up, down, left, right), a value step, or an event raised on the part." },
        { id = "repeat_ms", type = "int", default = 0, min = 0, group = "key", label = "Least time between repeats (ms)", help = "The least time between two actions of a key held down and repeating, in milliseconds." },
        { id = "hold_ms", type = "int", default = 0, min = 0, group = "key", label = "Acts again so often while held (ms; 0: by the system's repeats)",
            help = "While a key is held down it acts again every so long, smoothly whatever the system's key repeat; 0 leaves it to the system's repeats." },
    },
    tick = function(p)
        local tk = TS(p)
        if R.caption then return end
        local any = #((R.input or {}).keys or {}) > 0 or next(R.keys_held) ~= nil
        if not any then return end
        for _, l in ipairs(tk.live.key or {}) do
            if gate(p, l.id, l.o) then
                for name, does in pairs(l.o.keys) do
                    local code = key_code(name)
                    if code and R.key_fires(tk.last_key, l.id .. "/" .. code, code, p.clock, l.o.hold_ms, l.o.repeat_ms) then
                        K.emit(p, "key", l.id, { key = code, does = does })
                        key_does(p, l.id, does)
                    end
                end
            end
        end
    end,
})

-- ── pan ─────────────────────────────────────────────────────────────────────
-- The part is a view of a picture larger than it (`picture`, `size` = { w, h }, else the picture's own): a drag
-- moves the view (its values `x`, `y`: the view's top left in the picture; `zoom`); the wheel zooms between
-- `zoom_min` and `zoom_max`. `parallax = { { layer = ID, factor = 0.5 }, ... }`: the puzzle's layers moved with the
-- view, by so much. Raises `move` ({ x, y, zoom }).
local function pan_size(o)
    if type(o.size) == "table" then return o.size[1] or o.size.w, o.size[2] or o.size.h end
    if o.picture and host.picture_size then return host.picture_size(o.picture) end
    return nil
end

local function pan_to(p, l, x, y, zoom)
    local o = l.o
    local _, _, w, h = box(p, l.id)
    if not w then return end
    local pw, ph = pan_size(o)
    pw, ph = pw or w, ph or h
    zoom = math.max(o.zoom_min, math.min(o.zoom_max, zoom))
    local vw, vh = w / zoom, h / zoom
    x = math.floor(math.max(0, math.min(pw - vw, x)) + 0.5)
    y = math.floor(math.max(0, math.min(ph - vh, y)) + 0.5)
    local was_x, was_y, was_z = K.get(p, l.id, "x"), K.get(p, l.id, "y"), K.get(p, l.id, "zoom")
    if was_x == x and was_y == y and was_z == zoom then return end
    K.set(p, l.id, "x", x)
    K.set(p, l.id, "y", y)
    K.set(p, l.id, "zoom", zoom)
    for _, px in ipairs(type(o.parallax) == "table" and o.parallax or {}) do
        if px.layer then neo.layer(px.layer, "puzzle:" .. (p.def.id or p.kind)):set({ offset = { -x * (px.factor or 1), -y * (px.factor or 1) } }) end
    end
    K.emit(p, "move", l.id, { x = x, y = y, zoom = zoom })
end

K.register("look", "pan_view", {
    draw = function(p, part, look, on, x, y, w, h)
        local zoom = K.get(p, part.id, "zoom") or 1
        local vx, vy = K.get(p, part.id, "x") or 0, K.get(p, part.id, "y") or 0
        local sx, sy = R.scene_point(x, y)
        if not (part.pan_picture and R.picture(part.pan_picture, sx, sy, w, h, { src = { vx, vy, w / zoom, h / zoom } })) then
            R.sketch.shape("panel", sx, sy, w, h, look.color or "stone", look.label and tostring(look.label), false)
        end
    end,
})

take("pan", {
    schema = {
        { id = "picture", type = "picture", group = "pan", label = "Picture", help = "The picture panned over (and zoomed into)." },
        { id = "size", type = "list", group = "pan", label = "Picture size (w, h)", help = "The picture's size, { w, h }, when it is larger than the part." },
        { id = "zoom_min", type = "number", default = 1, min = 0.1, group = "pan", label = "Least zoom", help = "The least the picture can be zoomed (1: its own size)." },
        { id = "zoom_max", type = "number", default = 1, min = 0.1, group = "pan", label = "Most zoom", help = "The most the picture can be zoomed with the wheel." },
        { id = "parallax", type = "list", group = "pan", label = "Layers moved with it", help = "More pictures moved with it at their own rates, as layers, each { picture, rate }." },
    },
    attach = function(p, part, o)
        if not part.act then part.act = function() end end
        part.look_kind = part.look_kind or "pan_view"
        part.pan_picture = o.picture
    end,
    tick = function(p)
        local tk = TS(p)
        local d = tk.down or tk.up
        local input = R.input or {}
        for _, l in ipairs(tk.live.pan or {}) do
            local zoom = K.get(p, l.id, "zoom") or 1
            if d and d.id == l.id and d.moved and gate(p, l.id, l.o) then
                d.view = d.view or { K.get(p, l.id, "x") or 0, K.get(p, l.id, "y") or 0 }
                local px, py = d.x2 or p.pointer.x, d.y2 or p.pointer.y
                pan_to(p, l, d.view[1] - (px - d.x) / zoom, d.view[2] - (py - d.y) / zoom, zoom)
                swallow(p)
            end
            if (input.wheel or 0) ~= 0 and inside(p, l.id, p.pointer.x, p.pointer.y) and gate(p, l.id, l.o) then
                pan_to(p, l, K.get(p, l.id, "x") or 0, K.get(p, l.id, "y") or 0, zoom * (input.wheel > 0 and 1.25 or 0.8))
            end
        end
    end,
})

-- ── aim ─────────────────────────────────────────────────────────────────────
-- Held down on the part, a throw charges over `charge_ms` (its value `power`, 0 to 100, by `curve`: linear, ease_in,
-- ease_out, or pingpong: up and down again while held); the aim (`aim_x`, `aim_y`: the pointer, moved by a wobble of
-- `wobble` points every `wobble_ms`). Let go, it raises `aim` ({ power, x, y }).
local function charge(o, t)
    local u = t / math.max(1, o.charge_ms)
    if o.curve == "pingpong" then
        u = u % 2
        if u > 1 then u = 2 - u end
    else
        u = math.min(1, u)
        if o.curve == "ease_in" then u = u * u elseif o.curve == "ease_out" then u = 1 - (1 - u) * (1 - u) end
    end
    return math.floor(u * 100 + 0.5)
end

take("aim", {
    schema = {
        { id = "charge_ms", type = "int", default = 1000, min = 1, group = "aim", label = "Time to full power (ms)", help = "How long the part takes to charge to full power while held, in milliseconds." },
        { id = "curve", type = "choice", default = "linear", choices = { "linear", "ease_in", "ease_out", "pingpong" }, group = "aim", label = "Power curve", help = "How power rises while held: linear, ease_in (slow, then fast), ease_out (fast, then slow), pingpong (up and down again)." },
        { id = "wobble", type = "number", default = 0, min = 0, group = "aim", label = "Wobble (points)", help = "How far the aim strays from the pointer, in points." },
        { id = "wobble_ms", type = "int", default = 1000, min = 1, group = "aim", label = "Wobble time (ms)", help = "How long one wobble of the aim takes, in milliseconds." },
    },
    attach = function(p, part, o)
        if not part.act then part.act = function() end end
    end,
    tick = function(p)
        local tk = TS(p)
        for _, l in ipairs(tk.live.aim or {}) do
            local o = l.o
            local d = (tk.down and tk.down.id == l.id and tk.down) or (tk.up and tk.up.id == l.id and tk.up)
            local phase = 2 * math.pi * p.clock / o.wobble_ms
            local ax = math.floor(p.pointer.x + o.wobble * math.sin(phase) + 0.5)
            local ay = math.floor(p.pointer.y + o.wobble * math.cos(phase * 0.7) + 0.5)
            K.set(p, l.id, "aim_x", ax)
            K.set(p, l.id, "aim_y", ay)
            if d and gate(p, l.id, o) then
                local power = charge(o, p.clock - d.at)
                K.set(p, l.id, "power", power)
                if d == tk.up then
                    swallow(p)
                    K.emit(p, "aim", l.id, { power = power, x = ax, y = ay })
                end
            end
        end
    end,
})

-- ── links and routes drawn ──────────────────────────────────────────────────
-- Lines under the parts: each link joined (connect), the link waiting for its second end (to the pointer), and each
-- route drawn (draw_path).
extra_parts.lines = {
    parts = function(p, m, out)
        local tk = TS(p)
        local lines = {}
        for _, l in ipairs(tk.links) do
            lines[#lines + 1] = K.line_part("link:" .. l.a .. ">" .. l.b, l.a, l.b, l.o.line_color, l.o.line_width)
        end
        if tk.pending then
            local o
            for _, x in ipairs(tk.live.connect or {}) do if x.id == tk.pending then o = x.o end end
            if o then lines[#lines + 1] = K.line_part("link:pending", tk.pending, "pointer", o.line_color, 2) end
        end
        for _, x in ipairs(tk.live.draw_path or {}) do
            local st = tk.paths[x.o.id or "path"]
            if st and not st.drawn_by then
                st.drawn_by = x.o
            end
        end
        for name, st in pairs(tk.paths) do
            local o = st.drawn_by or {}
            for i = 2, #st.nodes do
                lines[#lines + 1] = K.line_part("route:" .. name .. ":" .. (i - 1), st.nodes[i - 1], st.nodes[i], o.line_color, o.line_width)
            end
        end
        for i = #lines, 1, -1 do table.insert(out, 1, lines[i]) end
    end,
}

-- ── for the solver: each take's own inputs toward a part's wanted values ────
-- Each take kind answers, for the authoring solver (nothing here runs while a game is played):
--   solve(p, l, want)        the commands that bring the part this take acts on toward `want` (its wanted values by
--                            name; R.kit.NONE stands for no value), by the take's own inputs; nil when it can do
--                            nothing toward them
--   solve_moves(p, l)        the moves (each a list of commands) the take offers on its part, for a search
--   solve_state(p, l, vals)  of the part's values `vals`, the ones that tell its states apart (a value that only
--                            follows the pointer is left out)
-- `l` is the take as it took the part last frame, { id, o } (o: its options); the part a take acts on is its own,
-- or its `target` (cycle). The commands are the test tool's (click, right, drag, hold, move, key, keydown, keyup,
-- wheel, type, wait), on targets ("puzzle:ID") or on the screen's points.
K.NONE = K.NONE or setmetatable({}, { __tostring = function() return "none" end })
local NONE = K.NONE

local function tkey(id) return "puzzle:" .. tostring(id) end

local function screen(x, y) return math.floor(R.area.x + x + 0.5), math.floor(R.area.y + y + 0.5) end

local function screen_mid(p, id)
    local cx, cy = center(p, id)
    if not cx then return nil end
    return screen(cx, cy)
end

-- A drag from the part's middle by dx, dy (in the scene's points).
local function drag_by(p, id, dx, dy)
    local x, y = screen_mid(p, id)
    if not x then return nil end
    return string.format("drag %d %d %d %d", x, y, math.floor(x + dx + 0.5), math.floor(y + dy + 0.5))
end

local function is(want, now)
    if want == NONE then return now == nil end
    return want == now or (want ~= nil and now ~= nil and tostring(want) == tostring(now))
end

local function given(v) return v ~= nil and v ~= NONE end

local function hook(name, fields)
    local e = K.take_kinds[name]
    if e then for k, v in pairs(fields) do e[k] = v end end
end

local function without(vals, ...)
    local out = {}
    for k, v in pairs(vals or {}) do out[k] = v end
    for _, k in ipairs({ ... }) do out[k] = nil end
    return out
end

-- (A piece brought to a place by the puzzle's own inputs: picked and put, dragged, or the maker's clicks on the
-- piece and then on the place.)
local function live_has(p, name, id)
    for _, l in ipairs(TS(p).live[name] or {}) do if l.id == id then return l end end
    return nil
end

local function place_point(p, place)
    local x, y = screen_mid(p, place)
    if x then return x, y end
    if K.solve_place_middle then return K.solve_place_middle(p, place) end
    return nil
end

local function clickable(key) return K.solve_target == nil or K.solve_target(key) end

function K.solve_bring(p, piece, place)
    if piece == place then return nil end
    local key = tkey(piece)
    if live_has(p, "pick", piece) or (drawn(p, piece) and drawn(p, piece).source) or held(p) == piece then
        local out = {}
        if held(p) ~= piece then out[#out + 1] = "click " .. key end
        if clickable(place) then out[#out + 1] = "click " .. tkey(place)
        else
            local x, y = place_point(p, place)
            if not x then return nil end
            out[#out + 1] = string.format("click %d %d", x, y)
        end
        return out
    end
    if live_has(p, "drag", piece) then
        if clickable(place) then return { "drag " .. key .. " " .. tkey(place) } end
        local x, y = place_point(p, place)
        if not x then return nil end
        return { string.format("drag %s %d %d", key, x, y) }
    end
    if clickable(piece) and clickable(place) then return { "click " .. key, "click " .. tkey(place) } end
    return nil
end

-- (The pieces a place may be given: parts that are picked or dragged, sources, and the structures' pieces.)
local function movable(p)
    local out, seen = {}, {}
    local function add(id) if id and not seen[id] then seen[id] = true out[#out + 1] = id end end
    for _, name in ipairs({ "pick", "drag" }) do
        for _, l in ipairs(TS(p).live[name] or {}) do add(l.id) end
    end
    local t = p.kit and p.kit.struct
    for _, id in ipairs(t and t.piece_order or {}) do add(id) end
    for _, id in ipairs(t and t.source_order or {}) do add(id) end
    return out
end
K.solve_movable = movable

-- (The places a piece may be brought to: the parts that take drops and the structures' places.)
local function places_for(p)
    local out, seen = {}, {}
    for _, l in ipairs(TS(p).live.drop or {}) do
        if not seen[l.id] then seen[l.id] = true out[#out + 1] = l.id end
    end
    for _, id in ipairs(K.places and K.places(p) or {}) do
        if not seen[id] then seen[id] = true out[#out + 1] = id end
    end
    return out
end
K.solve_places = places_for

local function where_now(p, piece)
    return TS(p).slot_of[piece] or (K.where and K.where(p, piece))
end

-- ── press ──
local function marks_of(o, ch)
    if o.decode == "morse" then
        for m, c in pairs(MORSE) do if c == ch then return m end end
    elseif o.decode == "table" and type(o.table) == "table" then
        for m, c in pairs(o.table) do if tostring(c) == ch then return m end end
    end
    return nil
end

hook("press", {
    solve = function(p, l, want)
        local o, key = l.o, tkey(l.id)
        local out = {}
        local function press(mark)
            if mark == "-" and o.long_ms > 0 then out[#out + 1] = "hold " .. key .. " " .. (o.long_ms + 100)
            elseif mark == "." then out[#out + 1] = "click " .. key
            elseif o.gap_ms > 0 then out[#out + 1] = "wait " .. (o.gap_ms + 100)
            end
        end
        local text = want[o.text_name]
        if given(text) and o.durations and o.decode ~= "none" and o.gap_ms > 0 then
            text = tostring(text)
            local have = tostring(K.get(p, l.id, o.text_name) or "")
            if have == text then return nil end
            local from = 0
            for k = math.min(#have, #text - 1), 1, -1 do
                if have:sub(#have - k + 1) == text:sub(1, k) then from = k break end
            end
            if from == 0 and have ~= "" and o.keep == 0 then return nil end
            for i = from + 1, #text do
                local m = marks_of(o, text:sub(i, i))
                if not m then return nil end
                for c in m:gmatch(".") do press(c) end
                out[#out + 1] = "wait " .. (o.gap_ms + 100)
            end
            return #out > 0 and out or nil
        end
        local marks = want.marks
        if given(marks) and o.durations then
            marks = tostring(marks)
            local have = tostring(K.get(p, l.id, "marks") or "")
            if #have >= #marks or marks:sub(1, #have) ~= have then return nil end
            for i = #have + 1, #marks do press(marks:sub(i, i)) end
            return #out > 0 and out or nil
        end
        return nil
    end,
    solve_moves = function(p, l)
        local o, key = l.o, tkey(l.id)
        local out = { { "click " .. key } }
        if o.long_ms > 0 then out[#out + 1] = { "hold " .. key .. " " .. (o.long_ms + 100) } end
        if o.gap_ms > 0 then out[#out + 1] = { "wait " .. (o.gap_ms + 100) } end
        return out
    end,
    solve_state = function(p, l, vals) return without(vals, "press_ms") end,
})

-- ── toggle ──
hook("toggle", {
    solve = function(p, l, want)
        local o = l.o
        local w = want[o.name]
        if w == nil then return nil end
        local now = K.get(p, l.id, o.name)
        if is(w, now) then return nil end
        local on = now ~= nil and tostring(now) == tostring(o.states[2])
        if on and o.latch then return nil end
        local click = "click " .. tkey(l.id)
        if is(w, o.states[2]) then return { click } end
        if is(w, o.states[1]) then return on and { click } or { click, click } end
        return nil
    end,
    solve_moves = function(p, l) return { { "click " .. tkey(l.id) } } end,
})

-- ── cycle ──
-- (The click that steps it on (by > 0) or back, as its click areas take it; nil where it cannot go back.)
local function cycle_click(p, l, by)
    local o = l.o
    local x, y, w, h = box(p, l.id)
    local function at(fx, fy)
        local sx, sy = screen(x + w * fx, y + h * fy)
        return string.format("click %d %d", sx, sy)
    end
    if by > 0 then
        if o.areas == "halves" and x then return at(0.5, 0.25) end
        if o.areas == "halves_x" and x then return at(0.75, 0.5) end
        return "click " .. tkey(l.id)
    end
    if o.areas == "right_click" then return "right " .. tkey(l.id) end
    if o.areas == "halves" and x then return at(0.5, 0.75) end
    if o.areas == "halves_x" and x then return at(0.25, 0.5) end
    return nil
end

hook("cycle", {
    solve = function(p, l, want)
        local o = l.o
        local id = o.target or l.id
        local w = want[o.name]
        if not given(w) then return nil end
        local from = K.get(p, id, o.name)
        if is(w, from) then return nil end
        local own = type(o.values) == "table" and #o.values > 0
        local list = own and o.values or (K.allowed and K.allowed(p, id, o.name))
        local part = K.part and K.part(p, id)
        local wraps = o.wrap and not (part and part.wrap == false)
        local s = math.max(1, math.abs(o.step))
        local on, back
        if type(list) == "table" and #list > 0 then
            local a, b = 0, nil
            for i, v in ipairs(list) do
                if is(v, from) then a = i end
                if is(w, v) and not b then b = i end
            end
            if not b then return nil end
            local n = #list
            if wraps then
                on = a == 0 and b or (b - a) % n
                back = a == 0 and (n - b + 1) or (a - b) % n
            else
                if a == 0 then on = b else on, back = b - a, a - b end
            end
            if on and (on < 0 or on % s ~= 0) then on = nil elseif on then on = on / s end
            if back and (back < 0 or back % s ~= 0) then back = nil elseif back then back = back / s end
        else
            local d = (tonumber(w) or 0) - (tonumber(from) or 0)
            if not tonumber(w) or d % o.step ~= 0 then return nil end
            if d / o.step > 0 then on = d / o.step else back = -d / o.step end
        end
        local back_click = cycle_click(p, l, -1)
        local cmd, count
        if on and (not back or not back_click or on <= back) then cmd, count = cycle_click(p, l, 1), on
        elseif back and back_click then cmd, count = back_click, back
        end
        if not cmd or count == 0 or count > 64 then return nil end
        local out = {}
        for _ = 1, count do out[#out + 1] = cmd end
        return out
    end,
    solve_moves = function(p, l)
        local out = { { cycle_click(p, l, 1) } }
        local b = cycle_click(p, l, -1)
        if b then out[#out + 1] = { b } end
        if l.o.drag_to_turn then
            local one = l.o.drag_step + math.floor(l.o.drag_step / 2)
            local up, down = drag_by(p, l.id, 0, -one), drag_by(p, l.id, 0, one)
            if up then out[#out + 1] = { up } end
            if down then out[#out + 1] = { down } end
        end
        return out
    end,
})

-- ── rotate ──
hook("rotate", {
    solve = function(p, l, want)
        local o = l.o
        local w = tonumber(want.angle)
        if not w then return nil end
        local now = tonumber(K.get(p, l.id, "angle")) or 0
        local d = (w - now) % 360
        if d < 1e-6 or 360 - d < 1e-6 then return nil end
        if o.by == "drag" then return K.solve_turn and K.solve_turn(l.id, 0, d <= 180 and d or d - 360) end
        local stepd = 360 / math.max(1, o.steps)
        local handle = tkey(o.by == "knob" and o.knob or l.id)
        local n = math.floor(d / stepd + 0.5)
        local back = o.steps - n
        local out = {}
        if o.by == "right_click" then
            for _ = 1, n do out[#out + 1] = "right " .. handle end
        elseif n <= back then
            for _ = 1, n do out[#out + 1] = "click " .. handle end
        else
            for _ = 1, back do out[#out + 1] = "right " .. handle end
        end
        return #out > 0 and out or nil
    end,
    solve_moves = function(p, l)
        local o = l.o
        if o.by == "drag" then
            local stepd = 360 / math.max(1, o.steps)
            local out = {}
            for _, by in ipairs({ stepd, -stepd }) do
                local list = K.solve_turn and K.solve_turn(l.id, 0, by)
                if list then out[#out + 1] = list end
            end
            return out
        end
        local handle = tkey(o.by == "knob" and o.knob or l.id)
        if o.by == "right_click" then return { { "right " .. handle } } end
        return { { "click " .. handle }, { "right " .. handle } }
    end,
})

-- ── drag ──
-- (A point the part may be let go over where nothing takes it: no slot under the pointer.)
local function free_drop(p, id)
    local x, y, w, h = box(p, id)
    if not x then return nil end
    for _, off in ipairs({ { 0, 60 }, { 60, 0 }, { 0, -60 }, { -60, 0 }, { 120, 120 } }) do
        local px, py = x + w / 2 + off[1], y + h / 2 + off[2]
        if px > 0 and py > 0 and px < R.area.w and py < R.area.h and not slot_at(p, px, py, id) then return off[1], off[2] end
    end
    return nil
end

hook("drag", {
    solve = function(p, l, want)
        local o, id = l.o, l.id
        local x, y = box(p, id)
        if not x then return nil end
        if given(want.pos) then
            if tostring(where_now(p, id)) == tostring(want.pos) then return nil end
            return K.solve_bring(p, id, tostring(want.pos))
        end
        local wx, wy = want.x, want.y
        if wx == nil and wy == nil then return nil end
        local vx, vy = K.get(p, id, "x"), K.get(p, id, "y")
        if wx == NONE or wy == NONE then
            if (vx == nil and vy == nil) or o["return"] ~= "home" then return nil end
            local dx, dy = free_drop(p, id)
            if not dx then return nil end
            return { drag_by(p, id, dx, dy) }
        end
        local nx, ny = tonumber(wx) or x, tonumber(wy) or y
        if (wx == nil or is(wx, vx)) and (wy == nil or is(wy, vy)) then return nil end
        if math.abs(nx - x) < 0.5 and math.abs(ny - y) < 0.5 then
            -- (Where it is wanted already, but not yet put there: away and back.)
            local dx, dy = free_drop(p, id)
            if not dx then return nil end
            local sx, sy = screen_mid(p, id)
            return { drag_by(p, id, dx, dy), string.format("drag %d %d %d %d", sx + dx, sy + dy, sx, sy) }
        end
        return { drag_by(p, id, nx - x, ny - y) }
    end,
    solve_moves = function(p, l)
        local out = {}
        local at = where_now(p, l.id)
        for _, place in ipairs(places_for(p)) do
            if place ~= l.id and place ~= at and #out < 40 then
                local list = K.solve_bring(p, l.id, place)
                if list then out[#out + 1] = list end
            end
        end
        return out
    end,
})

-- ── drop ──
-- (The commands that bring one more of what the slot wants into it: a part by its id, else one of that kind (a
-- source's copy first), else, for a count, any piece the slot accepts.)
local function bring_one(p, slot, o, what)
    local list = {}
    for _, id in ipairs(movable(p)) do
        if id ~= slot and where_now(p, id) ~= slot and (what == nil or id == what or tostring(kind_of(p, id)) == what) and
            (what ~= nil or accepts(p, slot, o, id)) then
            local d = drawn(p, id)
            local first = (what ~= nil and id == what) or (d and d.source) or live_has(p, "pick", id) and live_has(p, "pick", id).o.from == "source"
            table.insert(list, first and 1 or #list + 1, id)
        end
    end
    for _, id in ipairs(list) do
        local cmds = K.solve_bring(p, id, slot)
        if cmds then return cmds end
    end
    return nil
end

hook("drop", {
    solve = function(p, l, want)
        local slot = l.id
        local have = {}
        for _, x in ipairs(TS(p).slots[slot] or (K.contents and K.contents(p, slot)) or {}) do
            local k = tostring(x)
            have[k] = (have[k] or 0) + 1
        end
        if given(want.holds) then
            for s in tostring(want.holds):gmatch("[^,]+") do
                if (have[s] or 0) > 0 then have[s] = have[s] - 1 else return bring_one(p, slot, l.o, s) end
            end
            return nil
        end
        local n = tonumber(want.count)
        if n then
            local now = (K.place and K.place(p, slot)) and #K.contents(p, slot) or tonumber(K.get(p, slot, "count")) or #(TS(p).slots[slot] or {})
            if now < n then return bring_one(p, slot, l.o, nil) end
        end
        return nil
    end,
    solve_moves = function(p, l)
        local out = {}
        for _, id in ipairs(movable(p)) do
            if id ~= l.id and where_now(p, id) ~= l.id and accepts(p, l.id, l.o, id) and #out < 40 then
                local list = K.solve_bring(p, id, l.id)
                if list then out[#out + 1] = list end
            end
        end
        return out
    end,
})

-- ── pick ──
hook("pick", {
    solve = function(p, l, want)
        if not given(want.pos) or tostring(where_now(p, l.id)) == tostring(want.pos) then return nil end
        return K.solve_bring(p, l.id, tostring(want.pos))
    end,
    solve_moves = function(p, l)
        local out = {}
        local at = where_now(p, l.id)
        for _, place in ipairs(places_for(p)) do
            if place ~= l.id and place ~= at and #out < 40 then
                local list = K.solve_bring(p, l.id, place)
                if list then out[#out + 1] = list end
            end
        end
        return out
    end,
})

-- ── slide ──
-- (A drag that slides the part `dir`: by `n` steps where it slides as far as dragged, else a short one that way.)
local function slide_drag(p, id, o, dir, n)
    local v = DIRS[dir]
    local bx = slide_box(p, id)
    if not bx then return nil end
    local size = o.step > 0 and o.step or ((dir == "left" or dir == "right") and bx[3] or bx[4])
    local far = o.distance == "drag" and math.max(1, n or 1) * size or 30
    local x, y = screen_mid(p, id)
    if not x then return nil end
    return string.format("drag %s %d %d", tkey(id), x + v[1] * far, y + v[2] * far)
end

local function slide_dirs(p, id, o)
    local axis = axis_of(p, id, o)
    local out = {}
    for _, dir in ipairs(DIR_ORDER) do
        if axis == "track" or axis == "ring" then
            if dir == "right" or dir == "left" then out[#out + 1] = dir end
        elseif axis_allows(axis, dir) then
            out[#out + 1] = dir
        end
    end
    return out
end

hook("slide", {
    solve = function(p, l, want)
        local o, id = l.o, l.id
        local at = K.where and K.where(p, id)
        if given(want.pos) and at then
            local to = tostring(want.pos)
            if at == to then return nil end
            local way = K.path and K.path(p, at, to, {})
            local next_place = way and way[2]
            if not next_place then return nil end
            for _, dir in ipairs(slide_dirs(p, id, o)) do
                local step = (o.axis == "track" or o.axis == "ring") and ((dir == "right") and "next" or "back") or dir
                if K.step(p, at, step, 1, { wrap = o.wrap }) == next_place then return { slide_drag(p, id, o, dir) } end
            end
            return nil
        end
        local bx = slide_box(p, id)
        if not bx then return nil end
        local wx, wy = tonumber(want.x), tonumber(want.y)
        local dir, delta
        if wx and math.abs(wx - bx[1]) > 0.5 then dir, delta = wx > bx[1] and "right" or "left", math.abs(wx - bx[1])
        elseif wy and math.abs(wy - bx[2]) > 0.5 then dir, delta = wy > bx[2] and "down" or "up", math.abs(wy - bx[2])
        end
        if dir then
            local size = o.step > 0 and o.step or ((dir == "left" or dir == "right") and bx[3] or bx[4])
            return { slide_drag(p, id, o, dir, math.floor(delta / math.max(1, size) + 0.5)) }
        end
        -- (Where it is wanted already, but not yet moved there: away one step and back.)
        if (wx and K.get(p, id, "x") == nil) or (wy and K.get(p, id, "y") == nil) then
            local sx, sy = screen_mid(p, id)
            for _, d in ipairs(slide_dirs(p, id, o)) do
                if (wx and (d == "left" or d == "right")) or (wy and (d == "up" or d == "down")) then
                    return { slide_drag(p, id, o, d, 1), string.format("drag %s %d %d", tkey(id), sx, sy) }
                end
            end
        end
        return nil
    end,
    solve_moves = function(p, l)
        local out = {}
        for _, dir in ipairs(slide_dirs(p, l.id, l.o)) do
            local cmd = slide_drag(p, l.id, l.o, dir, 1)
            if cmd then out[#out + 1] = { cmd } end
        end
        return out
    end,
})

-- ── connect ──
hook("connect", {
    solve = function(p, l, want)
        local w = want.joined
        if w == nil then return nil end
        local have = {}
        for s in tostring(K.get(p, l.id, "joined") or ""):gmatch("[^,]+") do have[s] = true end
        for s in tostring(w == NONE and "" or w):gmatch("[^,]+") do
            if not have[s] and live_has(p, "connect", s) then return { "click " .. tkey(l.id), "click " .. tkey(s) } end
        end
        return nil
    end,
    solve_moves = function(p, l)
        local out = {}
        if TS(p).pending ~= nil then return out end
        for _, x in ipairs(TS(p).live.connect or {}) do
            if x.id ~= l.id and K.matches(p, l.o.from, l.id) and K.matches(p, l.o.to, x.id) and #out < 40 then
                out[#out + 1] = { "click " .. tkey(l.id), "click " .. tkey(x.id) }
            end
        end
        return out
    end,
})

-- ── draw_path ──
hook("draw_path", {
    solve_moves = function(p, l) return { { "click " .. tkey(l.id) } } end,
})

-- ── step_to ──
hook("step_to", {
    solve = function(p, l, want)
        local o, piece = l.o, l.id
        if not given(want.pos) or not (K.matches(p, o.piece, piece) and K.where(p, piece)) then return nil end
        local to = tostring(want.pos)
        local at = K.where(p, piece)
        if at == to then return nil end
        local dest = to
        if o.reach ~= "any" then
            local way = K.path(p, at, to, { diagonal = o.diagonal, walls = o.walls, free = true })
            if not way then return nil end
            local most = o.reach == "linked" and 1 or (o.steps > 0 and o.steps or #way)
            dest = way[math.min(#way, most + 1)]
        end
        local out = {}
        if o.choose and TS(p).move_chosen ~= piece then out[#out + 1] = "click " .. tkey(piece) end
        out[#out + 1] = "click " .. tkey(dest)
        return out
    end,
    solve_moves = function(p, l)
        local o = l.o
        if K.place(p, l.id) then
            if o.choose then return {} end
            return { { "click " .. tkey(l.id) } }
        end
        if not (o.choose and K.matches(p, o.piece, l.id) and K.where(p, l.id)) then return {} end
        local out = {}
        local at = K.where(p, l.id)
        for _, place in ipairs(K.places(p)) do
            if place ~= at and live_has(p, "step_to", place) and #out < 40 then
                out[#out + 1] = { "click " .. tkey(l.id), "click " .. tkey(place) }
            end
        end
        return out
    end,
})

-- ── type ──
hook("type", {
    solve = function(p, l, want)
        local o = l.o
        local w = want[o.name]
        if w == nil then return nil end
        w = w == NONE and "" or tostring(w)
        local have = tostring(K.get(p, l.id, o.name) or "")
        if have == w then return nil end
        local out = { "click " .. tkey(l.id) }
        local keep = w:sub(1, #have) == have and #have or 0
        local rest = w:sub(keep + 1)
        if o.keyboard == "onscreen" then
            local chars = {}
            for ch in tostring(o.keys):gmatch(".") do chars[#chars + 1] = ch end
            for _ = keep + 1, #have do out[#out + 1] = "click puzzle:typekey:back" end
            for ch in rest:gmatch(".") do
                local found
                for i, c in ipairs(chars) do
                    local t = c
                    if o.case == "upper" then t = c:upper() elseif o.case == "lower" then t = c:lower() end
                    if t == ch then found = i break end
                end
                if not found then return nil end
                out[#out + 1] = "click puzzle:typekey:" .. found
            end
        else
            for _ = keep + 1, #have do out[#out + 1] = "key 8" end
            if rest ~= "" then out[#out + 1] = "type " .. rest end
        end
        return out
    end,
    solve_moves = function(p, l) return { { "click " .. tkey(l.id) } } end,
})

-- ── hold ──
hook("hold", {
    solve = function(p, l, want)
        local o = l.o
        local w = tonumber(want[o.name])
        if not w then return nil end
        local now = tonumber(K.get(p, l.id, o.name)) or o.min
        if math.abs(w - now) < 0.5 then return nil end
        if w > now and o.rate > 0 then
            local ms = (math.min(w, o.max) - now) / o.rate * 1000
            if w >= o.max then ms = ms + 200 end
            return { "hold " .. tkey(l.id) .. " " .. math.ceil(ms) }
        end
        if w < now and o.release == "drain" and o.drain > 0 then
            local ms = (now - math.max(w, o.min)) / o.drain * 1000
            if w <= o.min then ms = ms + 200 end
            return { "wait " .. math.ceil(ms) }
        end
        return nil
    end,
    solve_moves = function(p, l)
        local key = tkey(l.id)
        local full = l.o.rate > 0 and math.ceil((l.o.max - l.o.min) / l.o.rate * 1000) + 200 or 1000
        return { { "hold " .. key .. " " .. math.ceil(full / 2) }, { "hold " .. key .. " " .. full } }
    end,
})

-- ── hover ──
-- (The pointer moved over the part's middle: the part may take no clicks, so the point is its own.)
local function over_mid(p, id)
    local x, y = screen_mid(p, id)
    return x and string.format("move %d %d", x, y) or nil
end

-- (A point of the scene far from the part's middle, on the screen.)
local function away_from(p, id)
    local cx, cy = center(p, id)
    if not cx then return nil end
    local best, bx, by = -1, 2, 2
    for _, c in ipairs({ { 2, 2 }, { R.area.w - 3, 2 }, { 2, R.area.h - 3 }, { R.area.w - 3, R.area.h - 3 } }) do
        local d = (c[1] - cx) ^ 2 + (c[2] - cy) ^ 2
        if d > best then best, bx, by = d, c[1], c[2] end
    end
    return screen(bx, by)
end

hook("hover", {
    solve = function(p, l, want)
        local w = want.inside
        if w == nil and tonumber(want.near) then w = tonumber(want.near) > 0 end
        if w == nil then return nil end
        local on = w ~= NONE and w ~= false
        if on == (TS(p).hover[l.id] == true) then return nil end
        if on then
            local cmd = over_mid(p, l.id)
            return cmd and { cmd } or nil
        end
        local x, y = away_from(p, l.id)
        return x and { string.format("move %d %d", x, y) } or nil
    end,
    solve_moves = function(p, l)
        local out = {}
        local cmd = over_mid(p, l.id)
        if cmd then out[#out + 1] = { cmd } end
        local x, y = away_from(p, l.id)
        if x then out[#out + 1] = { string.format("move %d %d", x, y) } end
        return out
    end,
    solve_state = function(p, l, vals) return without(vals, "near") end,
})

-- ── key ──
hook("key", {
    solve_moves = function(p, l)
        local names = {}
        for name in pairs(type(l.o.keys) == "table" and l.o.keys or {}) do names[#names + 1] = tostring(name) end
        table.sort(names)
        local out = {}
        for _, name in ipairs(names) do
            local code = key_code(name)
            if code then
                out[#out + 1] = { "key " .. code }
                if l.o.hold_ms > 0 then
                    for k = 1, 3 do
                        out[#out + 1] = { "keydown " .. code, "wait " .. math.floor(l.o.hold_ms * k + l.o.hold_ms / 2), "keyup " .. code }
                    end
                end
            end
        end
        return out
    end,
})

-- ── pan ──
hook("pan", {
    solve = function(p, l, want)
        local o = l.o
        local zoom = K.get(p, l.id, "zoom") or 1
        local z = tonumber(want.zoom)
        if z and math.abs(z - zoom) > 1e-6 then
            -- (The wheel's turns that reach it, fewest first: each up by 1.25, down by 0.8, within the zoom's bounds.)
            local function clamp(v) return math.max(o.zoom_min, math.min(o.zoom_max, v)) end
            local level, seen = { { zoom, {} } }, {}
            for _ = 1, 8 do
                local next_level = {}
                for _, n in ipairs(level) do
                    for _, turn in ipairs({ 1, -1 }) do
                        local v = clamp(n[1] * (turn > 0 and 1.25 or 0.8))
                        local list = { unpack(n[2]) }
                        list[#list + 1] = turn
                        if math.abs(v - z) < 1e-6 then
                            local out = { "move " .. tkey(l.id) }
                            for _, t in ipairs(list) do out[#out + 1] = "wheel " .. t end
                            return out
                        end
                        local k = string.format("%.6f", v)
                        if not seen[k] then
                            seen[k] = true
                            next_level[#next_level + 1] = { v, list }
                        end
                    end
                end
                level = next_level
            end
            return nil
        end
        local wx, wy = tonumber(want.x), tonumber(want.y)
        if not (wx or wy) then return nil end
        local vx, vy = K.get(p, l.id, "x") or 0, K.get(p, l.id, "y") or 0
        local dx, dy = (wx or vx) - vx, (wy or vy) - vy
        if math.abs(dx) < 0.5 and math.abs(dy) < 0.5 then return nil end
        return { drag_by(p, l.id, -dx * zoom, -dy * zoom) }
    end,
    solve_moves = function(p, l)
        local key = tkey(l.id)
        local out = { { "move " .. key, "wheel 1" }, { "move " .. key, "wheel -1" } }
        for _, d in ipairs({ { 40, 0 }, { -40, 0 }, { 0, 40 }, { 0, -40 } }) do
            local cmd = drag_by(p, l.id, d[1], d[2])
            if cmd then out[#out + 1] = { cmd } end
        end
        return out
    end,
})

-- ── aim ──
hook("aim", {
    solve = function(p, l, want)
        local o = l.o
        local w = tonumber(want.power)
        if not w then return nil end
        local now = tonumber(K.get(p, l.id, "power"))
        if now and math.abs(now - w) < 0.5 then return nil end
        local u = math.max(0, math.min(1, w / 100))
        if o.curve == "ease_in" then u = math.sqrt(u) elseif o.curve == "ease_out" then u = 1 - math.sqrt(1 - u) end
        local ms = u * o.charge_ms
        if w >= 100 and o.curve ~= "pingpong" then ms = ms + 150 end
        return { "hold " .. tkey(l.id) .. " " .. math.ceil(ms) }
    end,
    solve_moves = function(p, l)
        local key = tkey(l.id)
        return { { "hold " .. key .. " " .. (l.o.charge_ms + 150) }, { "hold " .. key .. " " .. math.ceil(l.o.charge_ms / 2) } }
    end,
    solve_state = function(p, l, vals) return without(vals, "aim_x", "aim_y") end,
})

-- R.kit.solve_take_state(p): what of the takes' own state tells a puzzle's states apart, for the solver: the links
-- and routes drawn, the slots' pieces, pieces moved off their homes or used up, the values held, what the pointer is
-- over, the hand, the field typed into, the link begun, the piece chosen, and the letters still waiting for their
-- pause (whether each waits, not since when).
function K.solve_take_state(p)
    local tk = TS(p)
    local links, paths, hold, waiting = {}, {}, {}, {}
    for i, l in ipairs(tk.links) do links[i] = { l.a, l.b } end
    for name, st in pairs(tk.paths) do paths[name] = { st.nodes, st.undone } end
    for id, v in pairs(tk.hold) do hold[id] = math.floor(v + 0.5) end
    for id in pairs(tk.press_at) do waiting[id] = true end
    return { links = links, paths = paths, slots = tk.slots, slot_of = tk.slot_of, at = tk.at, gone = tk.gone, hold = hold,
        hover = tk.hover, hand = tk.hand, copy = tk.hand_copy, focus = tk.focus, pending = tk.pending, chosen = tk.move_chosen,
        groups = tk.group_from, waiting = waiting }
end
end
