-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: links and effects ───────────────────────────────────────────────
-- A `make` definition's `effects` is a list of effects, each { kind = <an effect kind>, on = <event or list>,
-- from = <selector>, ...its own options }. An effect runs when one of its events is raised on a part `from` names
-- (any part when it names none), and changes other parts: their values, their places, whether they show lit.
-- Effects that follow from the whole board (beams, flow, formulas, gears driven) are worked out again after any
-- change, before the parts are drawn; gravity settles on the frame after a change, so that parts changed together
-- fall together. Selectors are the kit's (13_kit_values.lua: "self" is the part the event came from).
--
-- Board effects (gravity, push, beam, flow) work on a structure's places (14_kit_structures.lua): `grid` names the
-- structure (else every grid's cells); a step between places is the structure's (walls stop it). What a place holds
-- is its own value, else the value of the piece in it: so a mirror or a pipe is a value of a cell, or a piece put
-- there. Directions are up, down, left, right.
do
local K = R.kit

-- ── shared pieces ───────────────────────────────────────────────────────────
local function number(v, default)
    v = tonumber(v)
    if v == nil then return default end
    return v
end

local function in_list(list, v)
    for _, x in ipairs(type(list) == "table" and list or {}) do
        if tostring(x) == tostring(v) then return true end
    end
    return false
end

local function same(a, b) return a ~= nil and b ~= nil and tostring(a) == tostring(b) end

local function as_set_of(list)
    local t = {}
    for _, x in ipairs(list) do t[x] = true end
    return t
end

local function select(p, sel, from) return K.select(p, sel, from) end

-- The middle of a part, or of the place its `pos` names.
local function middle(p, id)
    local at = K.get(p, id, "pos")
    local info = at ~= nil and K.place(p, tostring(at))
    if info then return info.cx, info.cy end
    local part = (at ~= nil and K.part(p, tostring(at))) or K.part(p, id)
    if not part then return nil end
    return (part.x or 0) + (part.w or 0) / 2, (part.y or 0) + (part.h or 0) / 2
end

local DIR_WORDS = { up = "up", n = "up", north = "up", right = "right", e = "right", east = "right",
    down = "down", s = "down", south = "down", left = "left", w = "left", west = "left" }
local ORDER = { "up", "right", "down", "left" }
local OPPOSITE = { up = "down", down = "up", left = "right", right = "left", e = "w", w = "e", ne = "sw", sw = "ne",
    nw = "se", se = "nw", cw = "ccw", ccw = "cw", ["in"] = "out", out = "in", next = "back", back = "next" }

-- A direction from a word or an angle (degrees clockwise from up).
local function dir_of(v)
    if type(v) == "number" then return ORDER[(math.floor(v / 90 + 0.5) % 4) + 1] end
    if type(v) == "string" then return DIR_WORDS[v:lower()] end
end

-- The ways of each kind of board, clockwise: square, hex (pointed at the top) and ring (out, cw, in, ccw stand
-- where up, right, down, left stand on a square board).
local HEX_WAYS = { "ne", "e", "se", "sw", "w", "nw" }
local RING_WAYS = { "out", "cw", "in", "ccw" }
local WAYS = { square = ORDER, hex = HEX_WAYS, ring = RING_WAYS }
local WAY_KIND = {}
for kind, list in pairs(WAYS) do for _, w in ipairs(list) do WAY_KIND[w] = kind end end
local RING_OF = { up = "out", right = "cw", down = "in", left = "ccw" }
local SQUARE_OF = { out = "up", cw = "right", ["in"] = "down", ccw = "left" }

-- The kind of board a place is on, from its own ways: "hex", "ring" or "square".
local function board_kind(p, id)
    local info = K.place(p, id)
    for _, e in ipairs(info and info.adj or {}) do
        local k = WAY_KIND[e.dir]
        if k == "hex" or k == "ring" then return k end
    end
    return "square"
end

-- One step from a place along a way, and the way taken: the way itself where the place has it; else, a square word
-- (or n, e, s, w, or an angle) read on the board: on a hex board right and left are e and w, and down and up the
-- neighbor below or above in the same column (se or sw, ne or nw by the row); on a ring, up, right, down and left
-- are out, cw, in and ccw.
local function go(p, id, way)
    if way == nil then return nil end
    if type(way) == "string" then
        local n = K.step(p, id, way)
        if n then return n, way end
    end
    local d = dir_of(way)
    if not d then return nil end
    local n = K.step(p, id, d)
    if n then return n, d end
    local kind = board_kind(p, id)
    if kind == "ring" then
        n = K.step(p, id, RING_OF[d])
        if n then return n, RING_OF[d] end
    elseif kind == "hex" then
        if d == "right" or d == "left" then
            local w = d == "right" and "e" or "w"
            n = K.step(p, id, w)
            if n then return n, w end
            return nil
        end
        local info = K.place(p, id)
        local pair = d == "down" and { "se", "sw" } or { "ne", "nw" }
        for _, w in ipairs(pair) do
            local m = K.step(p, id, w)
            local there = m and K.place(p, m)
            if there and info and there.col == info.col then return m, d end
        end
    end
    return nil
end

-- The places a board effect works on: those of the structure `grid` names, else every grid's cells.
local function cells_of(p, spec)
    local out = {}
    for _, id in ipairs(K.places(p, spec.grid)) do
        local info = K.place(p, id)
        if spec.grid or (info and info.kind == "grid") then out[#out + 1] = id end
    end
    return out
end

-- What a place holds under a value's name: its own value, else that of the piece on top in it.
local function held(p, place, name)
    local v = K.get(p, place, name)
    if v ~= nil then return v end
    local top = K.top(p, place)
    if top then return K.get(p, top, name) end
    return nil
end

-- ── binding ─────────────────────────────────────────────────────────────────
-- The handler of an effect's events, kept from running inside itself (its own changes raise events too).
local function listen(p, spec, fn)
    local busy = false
    local events = type(spec.on) == "table" and spec.on or { spec.on }
    for _, e in ipairs(events) do
        if type(e) == "string" then
            K.add_event(e)
            K.on(p, e, function(pp, event, id, data)
                if busy then return end
                if spec.from ~= nil and spec.from ~= "all" and not (id and K.matches(pp, spec.from, id)) then return end
                busy = true
                R.run(fn, pp, id, data or {}, event)
                busy = false
            end)
        end
    end
end

local TRIGGER = {
    { id = "on", type = "list", default = { "press" }, label = "When (events)", group = "Trigger", help = "The events that set the effect off (press, step, move...)." },
    { id = "from", type = "text", label = "Parts it hears (selector; none: any)", group = "Trigger", help = "The parts whose events it hears (a selector); none: any part." },
}
local function schema(trigger, list)
    local out = {}
    if trigger then
        for _, o in ipairs(TRIGGER) do
            local c = {}
            for k, v in pairs(o) do c[k] = v end
            if o.id == "on" and trigger ~= true then c.default = { trigger } end
            out[#out + 1] = c
        end
    end
    for _, o in ipairs(list) do out[#out + 1] = o end
    return out
end

-- ── toggle_targets: pressing one toggles others (lights-out) ────────────────
-- Each target's value (`name`) flips between `off` and `on_value`; with `light`, a part (of those `from` names, or
-- any) whose value is `on_value` shows lit.
K.register("effect", "toggle_targets", {
    schema = schema(true, {
        { id = "targets", type = "text", default = "linked:self", label = "Targets (selector)", help = "The parts toggled with the one pressed (a selector; linked:self: its linked parts or neighbors)." },
        { id = "self", type = "bool", default = true, label = "The part itself too", help = "On: the part the event came from is toggled too." },
        { id = "name", type = "text", default = "value", label = "Value toggled", help = "The value of each target that is toggled." },
        { id = "off", type = "answer", default = 0, label = "Value when off", help = "The value a target holds when off." },
        { id = "on_value", type = "answer", default = 1, label = "Value when on", help = "The value a target holds when on." },
        { id = "light", type = "bool", default = true, label = "Lit while on", help = "On: targets show lit while on." },
    }),
    bind = function(p, spec)
        local fx = p.kit.fx
        listen(p, spec, function(_, id)
            local done = {}
            local list = select(p, spec.targets, id)
            if spec.self and id then list[#list + 1] = id end
            for _, t in ipairs(list) do
                if not done[t] and (t ~= id or spec.self) then
                    done[t] = true
                    K.set(p, t, spec.name, same(K.get(p, t, spec.name), spec.on_value) and spec.off or spec.on_value)
                end
            end
        end)
        if spec.light then
            fx.lights[#fx.lights + 1] = function(lit)
                for _, id in ipairs(select(p, spec.from or "all")) do
                    if same(K.get(p, id, spec.name), spec.on_value) then lit[id] = true end
                end
            end
        end
    end,
})

-- ── step_targets: turning one steps others ──────────────────────────────────
-- Each target's value steps by `by` times the event's own step (its `by`, else 1): -1 turns partners the other way.
-- With `values` the value moves along that list; with `count`, it runs 0 to count-1; with `min` and `max`, between
-- them; `wrap` round or stop at the ends. With none of these, the part's own allowed values (its `allowed`, `wrap`).
-- `by_from` = { part, name }: the step is `by` times that part's value instead (a count of pulls turning a wheel so
-- many places; "self" the event's part), and `clear_from` sets that value back to 0 afterward.
local function stepped(spec, v, n)
    if type(spec.values) == "table" and #spec.values > 0 then
        local at = 0
        for i, x in ipairs(spec.values) do if same(x, v) then at = i end end
        if at == 0 then at = n > 0 and 0 or #spec.values + 1 end
        local m = #spec.values
        local i = at + n
        if spec.wrap then i = ((i - 1) % m) + 1 else i = math.max(1, math.min(m, i)) end
        return spec.values[i]
    end
    local x = number(v, 0) + n
    local lo, hi = spec.min, spec.max
    if spec.count then lo, hi = 0, spec.count - 1 end
    if lo and hi then
        if spec.wrap then x = lo + ((x - lo) % (hi - lo + 1)) else x = math.max(lo, math.min(hi, x)) end
    end
    return x
end

K.register("effect", "step_targets", {
    schema = schema("step", {
        { id = "targets", type = "text", default = "linked:self", label = "Targets (selector)", help = "The parts stepped with the one pressed (a selector; linked:self: its linked parts or neighbors)." },
        { id = "self", type = "bool", default = false, label = "The part itself too", help = "On: the part the event came from is stepped too." },
        { id = "by", type = "number", default = 1, label = "Steps per step (negative: the other way)", help = "How many values each target moves; a negative number steps the other way." },
        { id = "name", type = "text", default = "value", label = "Value stepped", help = "The value of each target that is stepped." },
        { id = "values", type = "list", label = "Values in order", help = "The values stepped through, in order; none: numbers from min to max, or 0 up to count." },
        { id = "count", type = "int", min = 1, label = "Number of values (0 up)", help = "With no values: how many numbers there are, 0 up (4: 0, 1, 2, 3)." },
        { id = "min", type = "number", help = "With no values: the lowest number." },
        { id = "max", type = "number", help = "With no values: the highest number." },
        { id = "wrap", type = "bool", default = true, label = "Wrap at the ends", help = "On: past the last value comes the first again; off: it stops at the ends." },
        { id = "by_from", type = "list", label = "Steps by a part's value ({ part, name })",
            help = "The number of steps is `by` times this part's value (its `name`, default value; part self: the event's part), in place of the event's own step." },
        { id = "clear_from", type = "bool", default = false, label = "That value set back to 0",
            help = "With by_from: the part's value is set back to 0 once the targets are stepped." },
    }),
    bind = function(p, spec)
        local own = (type(spec.values) == "table" and #spec.values > 0) or spec.count or (spec.min and spec.max)
        listen(p, spec, function(_, id, data)
            local n = spec.by * number(data.by, 1)
            local from = type(spec.by_from) == "table" and spec.by_from or nil
            local from_id = from and (from.part == "self" and id or from.part)
            if from then
                n = spec.by * number(from_id and K.get(p, from_id, from.name or "value"), 0)
            end
            local done = {}
            for _, t in ipairs(select(p, spec.targets, id)) do
                if not done[t] and (t ~= id or spec.self) then
                    done[t] = true
                    if n == 0 then
                    elseif own then K.set(p, t, spec.name, stepped(spec, K.get(p, t, spec.name), n))
                    else K.step_value(p, t, n, spec.name) end
                end
            end
            if from_id and spec.clear_from then K.set(p, from_id, from.name or "value", 0) end
        end)
    end,
})

-- ── charge: a press adds a count to cells around it, cascading ──────────────
-- `pattern` names the cells charged from the part pressed; a cell whose count passes `max` fires: it goes back to
-- 0 and charges on, by `cascade`: "pattern" (its own pattern), "direction" (the next place the way its `dir` value
-- points; with `line`, every place that way), or "none" (the count only goes round).
K.register("effect", "charge", {
    schema = schema(true, {
        { id = "pattern", type = "text", default = "self", label = "Cells charged (selector)", help = "The cells a press charges (a selector; self: the cell pressed)." },
        { id = "amount", type = "int", default = 1, help = "How much each press adds to a cell." },
        { id = "max", type = "int", default = 3, by_level = true, label = "Most a cell holds", help = "The most a cell holds; past it, the cell fires and is emptied." },
        { id = "cascade", type = "choice", choices = { "pattern", "direction", "none" }, default = "pattern", help = "pattern: a fired cell charges its own pattern; direction: the cell its dir value points to; none: firing goes no further." },
        { id = "line", type = "bool", default = false, label = "A fired cell charges its whole line", help = "On: a fired cell charges every cell along its line, not only the next." },
        { id = "name", type = "text", default = "count", label = "Value counted", help = "The value that holds a cell's charge." },
        { id = "limit", type = "int", default = 1000, min = 1, label = "Most firings for one press", help = "The most firings one press sets off, so a loop of cells ends." },
    }),
    bind = function(p, spec)
        listen(p, spec, function(_, id)
            local queue = select(p, spec.pattern, id)
            local fired, head = 0, 1
            while head <= #queue do
                local t = queue[head]
                head = head + 1
                local n = number(K.get(p, t, spec.name), 0) + spec.amount
                if n > spec.max then
                    K.set(p, t, spec.name, 0)
                    fired = fired + 1
                    if fired >= spec.limit then
                        R.log("kit: charge stopped after " .. spec.limit .. " firings")
                        break
                    end
                    if spec.cascade == "pattern" then
                        for _, x in ipairs(select(p, spec.pattern, t)) do queue[#queue + 1] = x end
                    elseif spec.cascade == "direction" then
                        local d = dir_of(K.get(p, t, "dir"))
                        local x = d and K.step(p, t, d)
                        while x do
                            queue[#queue + 1] = x
                            if not spec.line then break end
                            x = K.step(p, x, d)
                        end
                    end
                else
                    K.set(p, t, spec.name, n)
                end
            end
        end)
    end,
})

-- ── gears: turning a gear turns those meshed with it ────────────────────────
-- Two gears mesh when the distance between their middles is the sum of their radii (within `tolerance`). A gear's
-- middle is that of the place or part its `pos` value names (a peg), else its own; its radius is its `radius` value,
-- else half its width; its teeth its `teeth` value, else its radius. A meshed gear turns the other way, by the
-- ratio of teeth. A loop that disagrees jams: nothing turns.
-- Each gear holds `driven` (meshed through any chain with a gear `drivers` names, and not jammed), `jammed`, `dir`
-- (1 or -1, as the driver; 0 when not driven) and `angle`.
local function gear_net(p, spec)
    local g = {}
    for _, id in ipairs(select(p, spec.gears)) do
        local cx, cy = middle(p, id)
        if cx then
            local part = K.part(p, id) or {}
            local r = number(K.get(p, id, "radius"), (part.w or 0) / 2)
            g[#g + 1] = { id = id, x = cx, y = cy, r = r, teeth = number(K.get(p, id, "teeth"), r) }
        end
    end
    for _, a in ipairs(g) do
        a.mesh = {}
        for _, b in ipairs(g) do
            if a ~= b then
                local d = math.sqrt((a.x - b.x) ^ 2 + (a.y - b.y) ^ 2)
                if math.abs(d - (a.r + b.r)) <= spec.tolerance then a.mesh[#a.mesh + 1] = b end
            end
        end
    end
    return g
end

-- From one gear, every gear it turns with its rate (1 for the gear itself), and whether a loop disagrees.
local function gear_spread(from)
    local rate = { [from.id] = 1 }
    local queue, head, jam = { from }, 1, false
    while head <= #queue do
        local a = queue[head]
        head = head + 1
        for _, b in ipairs(a.mesh) do
            local r = -rate[a.id] * a.teeth / (b.teeth ~= 0 and b.teeth or 1)
            if rate[b.id] == nil then
                rate[b.id] = r
                queue[#queue + 1] = b
            elseif math.abs(rate[b.id] - r) > 1e-6 then
                jam = true
            end
        end
    end
    return rate, jam
end

K.register("effect", "gears", {
    schema = schema("rotate", {
        { id = "gears", type = "text", default = "group:gear", label = "The gears (selector)", help = "The gears that may mesh (a selector)." },
        { id = "drivers", type = "text", label = "Gears that drive the rest (selector)", help = "The gears turned by the player, which drive the gears meshed with them." },
        { id = "turn", type = "number", default = 90, label = "Degrees a turn, when the event gives none", help = "How far a driver turns when its event says no angle, in degrees." },
        { id = "tolerance", type = "number", default = 4, min = 0, label = "Meshing tolerance (points)", help = "How near two gears' rims must be to mesh, in points." },
    }),
    bind = function(p, spec)
        local fx = p.kit.fx
        listen(p, spec, function(_, id, data)
            local from
            for _, a in ipairs(gear_net(p, spec)) do if a.id == id then from = a end end
            if not from then return end
            local rate, jam = gear_spread(from)
            -- (A turn the event reports has turned the gear already; else the gear turns by `turn` too.)
            local by, turned = spec.turn, false
            if tonumber(data.from) and tonumber(data.to) then
                by, turned = (data.to - data.from + 180) % 360 - 180, true
            end
            if jam then
                if turned then K.set(p, id, "angle", data.from) end
                return
            end
            for gid, r in pairs(rate) do
                if not (gid == id and turned) then
                    K.set(p, gid, "angle", (number(K.get(p, gid, "angle"), 0) + by * r) % 360)
                end
            end
        end)
        fx.boards[#fx.boards + 1] = function()
            local g = gear_net(p, spec)
            local driven, dir, jammed = {}, {}, {}
            local drivers = as_set_of(spec.drivers and select(p, spec.drivers) or {})
            for _, a in ipairs(g) do
                if drivers[a.id] then
                    local rate, jam = gear_spread(a)
                    for gid, r in pairs(rate) do
                        if jam then jammed[gid] = true else driven[gid], dir[gid] = true, r > 0 and 1 or -1 end
                    end
                end
            end
            for _, a in ipairs(g) do
                local on = driven[a.id] == true and not jammed[a.id]
                K.set(p, a.id, "jammed", jammed[a.id] == true)
                K.set(p, a.id, "driven", on)
                K.set(p, a.id, "dir", on and dir[a.id] or 0)
            end
        end
    end,
})

-- ── gravity: after a change, things fall until blocked ──────────────────────
-- What lies in the places falls toward `dir`, keeping its order: the places' values (`name`), or with
-- `of = "pieces"`, the pieces in them. An edge, a wall, or a value or piece kind in `fixed` stops the fall. `when`:
-- "after_move" (after a move, drop, press, step or rotate), "after_clear" (after a place's value is emptied), or
-- "on" (the events in `on`). With `refill` (a list of values, or of kinds for pieces), the places left empty at the
-- far end are filled from it by the kit's random numbers.
local function blank(spec, v) return v == nil or (spec.empty ~= nil and same(v, spec.empty)) end

local function fall(p, spec)
    local d = spec.dir
    if not (type(d) == "string" and WAY_KIND[d]) then d = dir_of(d) or "down" end
    local back = OPPOSITE[d]
    local pieces = spec.of == "pieces"
    local starts = {}
    for _, id in ipairs(cells_of(p, spec)) do
        if not go(p, id, d) then starts[#starts + 1] = id end
    end
    for _, s in ipairs(starts) do
        local seg = {}
        local function settle()
            local things = {}
            for _, id in ipairs(seg) do
                if pieces then
                    local top = K.top(p, id)
                    if top then things[#things + 1] = top end
                else
                    local v = K.get(p, id, spec.name)
                    if not blank(spec, v) then things[#things + 1] = v end
                end
            end
            local refill = type(spec.refill) == "table" and #spec.refill > 0 and spec.refill or nil
            for i, id in ipairs(seg) do
                local t = things[i]
                if pieces then
                    if t then
                        if K.where(p, t) ~= id then K.put(p, t, id, { force = true }) end
                    elseif refill then
                        K.add_piece(p, { kind = refill[K.random(#refill)] }, id)
                    end
                else
                    if t == nil then t = refill and refill[K.random(#refill)] or spec.empty end
                    K.set(p, id, spec.name, t)
                end
            end
            seg = {}
        end
        local id = s
        while id do
            local v
            if pieces then
                local top = K.top(p, id)
                v = top and K.get(p, top, "kind")
            else
                v = K.get(p, id, spec.name)
            end
            if v ~= nil and in_list(spec.fixed, v) then settle() else seg[#seg + 1] = id end
            id = go(p, id, back)
        end
        settle()
    end
end

K.register("effect", "gravity", {
    schema = {
        { id = "dir", type = "choice", choices = { "down", "up", "left", "right", "e", "w", "ne", "nw", "se", "sw", "in", "out", "cw", "ccw" },
            default = "down", by_level = true, label = "Way things fall",
            help = "The way values or pieces fall: a square board's four; on a hex board e, w, ne, nw, se, sw, or down and up (straight down or up the column, se and sw in turn); on a ring in, out, cw or ccw." },
        { id = "of", type = "choice", choices = { "values", "pieces" }, default = "values", label = "What falls", help = "values: the places' values fall; pieces: the pieces in the places fall." },
        { id = "when", type = "choice", choices = { "after_move", "after_clear", "on" }, default = "after_move", help = "after_move: after each move, drop, press, step or turn; after_clear: when a place is emptied; on: on the events given." },
        { id = "on", type = "list", label = "Events (with when = on)", help = "With when = on: the events after which things fall." },
        { id = "grid", type = "text", label = "Structure (none: every grid)", help = "The structure whose places fall; none: every grid." },
        { id = "name", type = "text", default = "value", label = "Value that falls", help = "The value that falls (with of = values)." },
        { id = "empty", type = "answer", label = "Value of an empty place (none: no value)", help = "The value an empty place holds; none: no value at all." },
        { id = "fixed", type = "list", label = "Values (or piece kinds) that stay and block", help = "Values (or piece kinds) that never fall, and hold up what is above them." },
        { id = "refill", type = "list", label = "Values (or piece kinds) that refill emptied places", help = "Values (or piece kinds) chosen by chance to fill the places emptied at the top." },
    },
    bind = function(p, spec)
        local fx = p.kit.fx
        local function due() if not fx.falling then fx.falls[spec] = true end end
        if spec.when == "after_clear" then
            K.on(p, "changed", function(_, _, id, data)
                if data and data.name == spec.name and blank(spec, data.to) and K.place(p, id) then due() end
            end)
            K.on(p, "move", function(_, _, id, data)
                if spec.of == "pieces" and data and data.to == nil then due() end
            end)
        else
            local events = spec.when == "on" and (type(spec.on) == "table" and spec.on or { spec.on })
                or { "move", "drop", "press", "step", "rotate" }
            for _, e in ipairs(events) do
                if type(e) == "string" then
                    K.add_event(e)
                    K.on(p, e, due)
                end
            end
        end
        fx.fallers[#fx.fallers + 1] = { spec = spec, run = function() fall(p, spec) end }
    end,
})

-- ── push: a moved piece pushes what it meets ────────────────────────────────
-- On its event, the piece moves one place the way the event's part points (the event's `dir`, else the part's
-- `dir` value, else the effect's `dir`): the place whose value (`name`) is `piece`, or with `of = "pieces"`, the
-- pieces `piece` names (a selector). Up to `chain` things ahead of it are pushed along, if an empty place takes the
-- last; a value or piece kind in `walls`, a piece whose `locked` value is true, an edge or a wall stops the move.
-- Each value moved raises `move`. A way is one of the structure's own (up, down, left, right on a square grid; e,
-- w, ne, nw, se, sw on a hex grid; cw, ccw, in, out on a ring; next, back on a track), else up, down, left or right
-- from a word or an angle, else a place linked to the mover's: on a graph, the line goes on from each place along
-- the link that turns least (under 45 degrees).
-- R.kit.way(p, place, v) is the way v names out of a place (nil: none); R.kit.push(p, spec, place, way) pushes from
-- any place, and returns whether it moved.
function K.way(p, at, v)
    if type(v) == "string" then
        local info = K.place(p, at)
        for _, e in ipairs(info and info.adj or {}) do
            if e.dir == v or e.to == v then return v end
        end
    end
    local d = dir_of(v)
    if d then
        local info = K.place(p, at)
        for _, e in ipairs(info and info.adj or {}) do
            if e.dir == d then return d end
        end
    end
    return nil
end

-- The place after `x` along a way (`prev`: the place before x on the line, for a way that is a place).
local function ahead(p, x, way, prev)
    if not K.place(p, way) then return K.step(p, x, way) end
    if prev == nil then return K.open_between(p, x, way) and way or nil end
    local A, B = K.place(p, prev), K.place(p, x)
    local dx, dy = B.cx - A.cx, B.cy - A.cy
    local n = math.sqrt(dx * dx + dy * dy)
    if n == 0 then return nil end
    local best, best_cos
    for _, e in ipairs(B.adj) do
        local C = K.place(p, e.to)
        if C and not e.wall and e.to ~= prev then
            local ex, ey = C.cx - B.cx, C.cy - B.cy
            local m = math.sqrt(ex * ex + ey * ey)
            local c = m > 0 and (dx * ex + dy * ey) / (n * m) or -1
            if c > 0.7071 and (not best_cos or c > best_cos) then best, best_cos = e.to, c end
        end
    end
    return best
end

local function thing_at(p, spec, place)
    if spec.of == "pieces" then
        local top = K.top(p, place)
        return top, top and K.get(p, top, "kind")
    end
    local v = K.get(p, place, spec.name)
    return v, v
end

local function push(p, spec, from, way)
    local line = { from }
    local x = ahead(p, from, way)
    while true do
        if not x then return false end
        local t, kind = thing_at(p, spec, x)
        if kind ~= nil and in_list(spec.walls, kind) then return false end
        if spec.of == "pieces" and t ~= nil and K.get(p, t, "locked") == true then return false end
        line[#line + 1] = x
        if t == nil or (spec.of ~= "pieces" and blank(spec, t)) then break end
        if #line - 1 > spec.chain then return false end
        x = ahead(p, x, way, line[#line - 1])
    end
    for i = #line, 2, -1 do
        if spec.of == "pieces" then
            local t = K.top(p, line[i - 1])
            if t then K.put(p, t, line[i], { force = true }) end
        else
            local v = K.get(p, line[i - 1], spec.name)
            K.set(p, line[i], spec.name, v)
            K.set(p, line[i - 1], spec.name, spec.empty)
            K.emit(p, "move", line[i], { from = line[i - 1], to = line[i], value = v, dir = way })
        end
    end
    return true
end

function K.push(p, spec, place, way)
    local w = K.way(p, place, way)
    if not w then return false end
    return push(p, K.with_defaults(K.effect_kinds.push.schema, spec), place, w)
end

K.register("effect", "push", {
    schema = schema(true, {
        { id = "of", type = "choice", choices = { "values", "pieces" }, default = "values", label = "What moves", help = "values: the mover is a place's value; pieces: the mover is a piece." },
        { id = "piece", type = "text", default = "@", label = "The mover: its value (or a selector of pieces)", help = "The mover: the value it is (with of = values), or the pieces it is (a selector)." },
        { id = "dir", type = "choice", choices = { "up", "down", "left", "right", "e", "w", "ne", "nw", "se", "sw", "cw", "ccw", "in", "out", "next", "back" },
          label = "Way (unless the event or part says)", help = "The way it moves when neither the event nor the part says: a square board's four, a hex board's six, a ring's cw, ccw, in, out, a track's next and back." },
        { id = "chain", type = "int", default = 1, min = 0, by_level = true, label = "Most things pushed at once", help = "The most things ahead of the mover that it pushes along at once." },
        { id = "walls", type = "list", default = { "#" }, label = "Values (or piece kinds) that never move", help = "Values (or piece kinds) that never move and stop a push." },
        { id = "grid", type = "text", label = "Structure (none: every grid)", help = "The structure it moves on; none: every grid." },
        { id = "name", type = "text", default = "value", help = "The value of a place that holds what moves (with of = values)." },
        { id = "empty", type = "answer", label = "Value of an empty place (none: no value)", help = "The value an empty place holds; none: no value at all." },
    }),
    bind = function(p, spec)
        listen(p, spec, function(_, id, data)
            local v = data.dir or (id and K.get(p, id, "dir")) or spec.dir
            if v == nil then return end
            local at
            if spec.of == "pieces" then
                local mover = select(p, spec.piece, id)[1]
                at = mover and K.where(p, mover)
            else
                for _, c in ipairs(cells_of(p, spec)) do
                    if same(K.get(p, c, spec.name), spec.piece) then
                        at = c
                        break
                    end
                end
            end
            local way = at and K.way(p, at, v)
            if way then push(p, spec, at, way) end
        end)
    end,
})

-- ── beam: light from sources through places, turned by mirrors ──────────────
-- From each source, a beam leaves the way its `dir` value (else the effect's `dir`) points, in its `color` value
-- (else the effect's), and goes on straight along that way of the board (a square board's up, right, down, left; a
-- hex board's e, w, ne, nw, se, sw; a ring's in, out, cw, ccw). Through each place it reads what the place holds
-- (`name`): a mirror turns it; "split" and a mirror's name ("split/") turns a copy and lets the beam on; "filter:C"
-- turns its color to C; a value in `blockers` stops it. The mirrors "/" and "\" are a line from lower left to upper
-- right and from upper left to lower right: on a square board they turn a beam a quarter (up to right, right to
-- up...); on a hex board they lie along the ne-sw and nw-se ways, and "|" and "-" stand upright and level, each
-- turning a beam as a mirror along that line would (a beam along the mirror's line goes on; "/" sends e to nw and
-- nw to e, w to se and se to w; "\" sends e to sw and sw to e, w to ne and ne to w; "|" sends e to w, ne to nw, se
-- to sw and back; "-" sends ne to se, nw to sw and back, and lets e and w on); on a ring they turn as on a square
-- board with out, cw, in, ccw for up, right, down, left. A mirror may also be an `angle` (square: 45 or 225 "/", 135
-- or 315 "\"; hex: 60 or 240 "/", 120 or 300 "\"). `turns` declares more mirrors (or replaces these): each
-- { value = V, WAY_IN = WAY_OUT, ... } names, for a beam going a way into a place holding V, the way it goes on;
-- a way it leaves out goes on straight. An edge or a wall stops it. Every place passed holds `as` (the colors
-- there, sorted, joined by "+"; false where none) and shows lit; each target holds `hit`: whether a beam of its own
-- `color` value (any, when it has none) reaches it.
local TURN = {
    ["/"] = { up = "right", right = "up", down = "left", left = "down" },
    ["\\"] = { up = "left", left = "up", down = "right", right = "down" },
}
local HEX_TURN = {
    ["/"] = { e = "nw", nw = "e", w = "se", se = "w" },
    ["\\"] = { e = "sw", sw = "e", w = "ne", ne = "w" },
    ["|"] = { e = "w", w = "e", ne = "nw", nw = "ne", se = "sw", sw = "se" },
    ["-"] = { ne = "se", se = "ne", nw = "sw", sw = "nw" },
}

-- The way a beam going `d` goes on from a place holding the mirror `v` (nil: `v` is no mirror).
local function turned(spec, v, d)
    for _, t in ipairs(type(spec.turns) == "table" and spec.turns or {}) do
        if type(t) == "table" and same(t.value, v) then return t[d] or d end
    end
    local kind = WAY_KIND[d]
    if kind == "hex" then
        local t = HEX_TURN[v]
        return t and (t[d] or d)
    elseif kind == "ring" then
        local t = TURN[v]
        return t and RING_OF[t[SQUARE_OF[d]]]
    end
    local t = TURN[v]
    return t and t[d]
end

local function optic(p, spec, place, d)
    local v = held(p, place, spec.name)
    if v == nil then
        local a = tonumber(held(p, place, "angle"))
        if a then
            local m = math.floor(a + 0.5) % 180
            if WAY_KIND[d] == "hex" then
                if m == 60 then v = "/" elseif m == 120 then v = "\\" end
            elseif m == 45 then v = "/" elseif m == 135 then v = "\\" end
        end
    end
    return v
end

-- R.kit.trace_beam(p, spec, from, dir, color): the beams that leave a place (not counted itself) the way `dir`
-- points, by the mirror rules above and `spec`'s `name`, `blockers` and `turns`: a list of { color, places, colors }
-- in the order traced, places in the order passed (colors: the beam's color as it reaches each, a filter there not
-- yet counted). The first is the beam itself, straight on through splitters; each split's copy follows as one of its
-- own. A place crossed again the same way in the same color ends a beam.
function K.trace_beam(p, spec, from, dir, color)
    local name, blockers = spec.name or "value", spec.blockers or { "#" }
    local out, seen, queue = {}, {}, { { from, dir, color } }
    local steps, head = 0, 1
    while head <= #queue and steps < 10000 do
        local b = queue[head]
        head = head + 1
        local c = b[3]
        local beam = { color = c, places = {}, colors = {} }
        out[#out + 1] = beam
        local x, d = go(p, b[1], b[2])
        while x and steps < 10000 do
            steps = steps + 1
            local key = x .. ">" .. d .. ">" .. tostring(c)
            if seen[key] then break end
            seen[key] = true
            beam.places[#beam.places + 1] = x
            beam.colors[#beam.colors + 1] = c
            local v = optic(p, { name = name }, x, d)
            if v ~= nil and in_list(blockers, v) then break end
            if v ~= nil then
                local t = turned(spec, v, d)
                if t then
                    d = t
                elseif type(v) == "string" and v:sub(1, 5) == "split" then
                    local copy = turned(spec, v:sub(6), d)
                    if copy then queue[#queue + 1] = { x, copy, c } end
                elseif type(v) == "string" and v:sub(1, 7) == "filter:" then
                    c = v:sub(8)
                end
            end
            x, d = go(p, x, d)
        end
    end
    return out
end

local function beams(p, spec)
    local reached = {}
    for _, s in ipairs(select(p, spec.sources)) do
        local d = K.get(p, s, "dir") or spec.dir
        local at = K.place(p, s) and s or K.where(p, s)
        if d and at then
            for _, beam in ipairs(K.trace_beam(p, spec, at, d, K.get(p, s, "color") or spec.color)) do
                for i, x in ipairs(beam.places) do
                    reached[x] = reached[x] or {}
                    reached[x][tostring(beam.colors[i])] = true
                end
            end
        end
    end
    for _, id in ipairs(cells_of(p, spec)) do
        local list = {}
        for c in pairs(reached[id] or {}) do list[#list + 1] = c end
        table.sort(list)
        K.set(p, id, spec.as, #list > 0 and table.concat(list, "+") or false)
        if #list > 0 and spec.light then p.kit.fx.lit_now[id] = true end
    end
    for _, id in ipairs(spec.targets and select(p, spec.targets) or {}) do
        local at = K.place(p, id) and id or K.where(p, id)
        local here = at and reached[at]
        local want = K.get(p, id, "color")
        K.set(p, id, "hit", here ~= nil and (want == nil or here[tostring(want)] == true))
    end
end

K.register("effect", "beam", {
    schema = {
        { id = "sources", type = "text", default = "group:source", label = "Sources (selector)", help = "The parts beams come out of (a selector)." },
        { id = "targets", type = "text", default = "group:target", label = "Targets (selector)", help = "The parts a beam should reach; each holds hit, true when a beam of its color reaches it." },
        { id = "dir", type = "choice", choices = { "up", "down", "left", "right", "e", "w", "ne", "nw", "se", "sw", "in", "out", "cw", "ccw" },
            default = "right", label = "Way out (unless the source says)",
            help = "The way a beam leaves a source whose own `dir` value is not set: a square board's four, a hex board's six, or a ring's in, out, cw, ccw (right and left are e and w on a hex board)." },
        { id = "color", type = "text", default = "white", label = "Beam color (unless the source says)",
            help = "The color of a beam from a source with no `color` value of its own; targets with a color are hit only by a beam of it." },
        { id = "turns", type = "list", label = "More mirrors ({ value, WAY_IN = WAY_OUT ... })",
            help = "Mirrors of your own, or new turns for the stock ones: each names the value a place holds and, for each way a beam goes in, the way it goes on (a way not named goes on straight)." },
        { id = "blockers", type = "list", default = { "#" }, label = "Values that stop a beam", help = "Values of a place that stop a beam there." },
        { id = "grid", type = "text", label = "Structure (none: every grid)", help = "The structure the beams cross; none: every grid." },
        { id = "name", type = "text", default = "value", label = "Value read for mirrors", help = "The value of a place read for its mirror, splitter or filter." },
        { id = "as", type = "text", default = "beam", label = "Value set on places passed", help = "The value set on every place passed: the colors there joined by +, false where none." },
        { id = "light", type = "bool", default = true, label = "Places passed show lit", help = "On: places a beam passes show lit." },
    },
    bind = function(p, spec)
        local fx = p.kit.fx
        fx.boards[#fx.boards + 1] = function() beams(p, spec) end
    end,
})

-- ── flow: power or water spreads from sources along open edges ──────────────
-- On a grid, a place's open sides come from what it holds: a `mask` value, else a pipe kind (its `kind_name` value:
-- straight, corner, tee, cross, end; on a hex board also bend and wye; anything else is closed), turned by its
-- `angle` value (degrees clockwise) or `turn` value (steps: quarter turns on a square board or a ring, sixths on a
-- hex board). A mask is letters of "NESW" (on a ring N, E, S, W are out, cw, in, ccw), or the board's way names in a
-- list or a text ("up right", "e ne sw"; the only form on a hex board). A pipe is open, unturned: straight N and S
-- (hex: e and w), corner N and E (hex: e and se), bend (hex only: e and sw), tee N, E, S (hex: e, w, se), wye (hex
-- only: e, sw, nw), cross every way, end N (hex: e). Two places join where each is open toward the other, and no wall
-- stands between. With `over = "links"`, parts join along the structure's links and their
-- own `links`, through any part whose `open` value is neither false nor 0, and with `link_gate` never along a link
-- part whose value of that name is false or 0 (a string cut). Every place or part reached from a source holds `as`
-- (true, else false) and shows lit; so does each of `targets`.
local PIPES = { straight = "NS", corner = "NE", tee = "NES", cross = "NESW", ["end"] = "N" }
local HEX_PIPES = { straight = { "e", "w" }, corner = { "e", "se" }, bend = { "e", "sw" }, tee = { "e", "w", "se" },
    wye = { "e", "sw", "nw" }, cross = { "ne", "e", "se", "sw", "w", "nw" }, ["end"] = { "e" } }
local SIDE = { N = "up", E = "right", S = "down", W = "left" }
local SIDES = { "N", "E", "S", "W" }

local function rotate_way(list, w, turns)
    for i, x in ipairs(list) do
        if x == w then return list[((i - 1 + turns) % #list) + 1] end
    end
end

local function open_sides(p, spec, id)
    local kind = board_kind(p, id)
    local ways = WAYS[kind]
    local mask = held(p, id, "mask")
    local open = {}
    local function board_way(w) return WAY_KIND[w] == kind or (kind == "ring" and RING_OF[w] ~= nil) end
    local list
    if type(mask) == "table" then list = mask
    elseif type(mask) == "string" then
        local words, any = {}, kind == "hex"
        for w in mask:gmatch("[^%s,]+") do
            words[#words + 1] = w
            if board_way(w) then any = true end
        end
        if any then list = words end
    end
    if list then
        for _, w in ipairs(list) do
            w = tostring(w)
            if WAY_KIND[w] == kind then open[w] = true
            elseif kind == "ring" and RING_OF[w] then open[RING_OF[w]] = true end
        end
        return open
    end
    local turns = tonumber(held(p, id, "turn"))
    if turns == nil then turns = math.floor(number(held(p, id, "angle"), 0) / (360 / #ways) + 0.5) end
    if kind == "hex" then
        for _, w in ipairs(HEX_PIPES[tostring(held(p, id, spec.kind_name))] or {}) do
            local r = rotate_way(HEX_WAYS, w, turns)
            if r then open[r] = true end
        end
        return open
    end
    if type(mask) ~= "string" then
        mask = PIPES[tostring(held(p, id, spec.kind_name))] or ""
        local out = ""
        for ch in mask:gmatch(".") do
            for i, sd in ipairs(SIDES) do
                if sd == ch then out = out .. SIDES[((i - 1 + turns) % 4) + 1] end
            end
        end
        mask = out
    end
    for ch in mask:upper():gmatch(".") do
        local sd = SIDE[ch]
        if sd then open[kind == "ring" and RING_OF[sd] or sd] = true end
    end
    return open
end

-- The way from place `n` back to place `id` (nil: they are not neighbors).
local function way_back(p, n, id)
    local info = K.place(p, n)
    for _, e in ipairs(info and info.adj or {}) do
        if e.to == id then return e.dir end
    end
end

local function flows(p, spec)
    local reached, queue = {}, {}
    for _, s in ipairs(select(p, spec.sources)) do
        if not reached[s] then
            reached[s] = true
            queue[#queue + 1] = s
        end
    end
    local grid = spec.over ~= "links"
    local cut_links
    if not grid and spec.link_gate and K.links then
        cut_links = {}
        for _, l in ipairs(K.links(p)) do cut_links[l.a .. "\0" .. l.b] = l.id end
    end
    local head = 1
    while head <= #queue do
        local id = queue[head]
        head = head + 1
        if grid then
            local open = open_sides(p, spec, id)
            local info = K.place(p, id)
            for _, e in ipairs(info and info.adj or {}) do
                local n = e.to
                if open[e.dir] and not e.wall and not reached[n] then
                    local back = way_back(p, n, id)
                    if back and open_sides(p, spec, n)[back] then
                        reached[n] = true
                        queue[#queue + 1] = n
                    end
                end
            end
        else
            local next_ = K.neighbors(p, id)
            for _, n in ipairs(select(p, "linked:" .. id)) do next_[#next_ + 1] = n end
            for _, n in ipairs(next_) do
                local gate = K.get(p, n, "open")
                local shut = false
                if spec.link_gate and cut_links then
                    local lid = cut_links[id .. "\0" .. n] or cut_links[n .. "\0" .. id]
                    local v = lid and K.get(p, lid, spec.link_gate)
                    shut = v == false or v == 0
                end
                if not reached[n] and not shut and gate ~= false and gate ~= 0 then
                    reached[n] = true
                    queue[#queue + 1] = n
                end
            end
        end
    end
    local all = {}
    for _, id in ipairs(grid and cells_of(p, spec) or K.ids(p)) do all[id] = true end
    for _, id in ipairs(spec.targets and select(p, spec.targets) or {}) do all[id] = true end
    for id in pairs(reached) do all[id] = true end
    for id in pairs(all) do
        K.set(p, id, spec.as, reached[id] == true)
        if reached[id] and spec.light then p.kit.fx.lit_now[id] = true end
    end
end

K.register("effect", "flow", {
    schema = {
        { id = "sources", type = "text", default = "group:source", label = "Sources (selector)", help = "The parts the flow starts from (a selector)." },
        { id = "targets", type = "text", label = "Targets (selector)", help = "More parts that hold the value set, so a goal can read whether they are reached." },
        { id = "over", type = "choice", choices = { "grid", "links" }, default = "grid", help = "grid: through places open toward each other; links: along links, through parts whose open value is not false or 0." },
        { id = "grid", type = "text", label = "Structure (none: every grid)", help = "The structure the flow runs through; none: every grid." },
        { id = "kind_name", type = "text", default = "kind", label = "Value naming the pipe", help = "The value naming a place's pipe kind (straight, corner, tee, cross, end; on hexes also bend and wye)." },
        { id = "as", type = "text", default = "powered", label = "Value set on parts reached", help = "The value set on every part reached: true, else false." },
        { id = "light", type = "bool", default = true, label = "Parts reached show lit", help = "On: parts reached show lit." },
        { id = "link_gate", type = "text", label = "Value that shuts a link (links)",
            help = "Over links: a graph's link part (link:A:B) whose value of this name is false or 0 lets nothing through, as a cut string; none: every link is open." },
    },
    bind = function(p, spec)
        local fx = p.kit.fx
        fx.boards[#fx.boards + 1] = function() flows(p, spec) end
    end,
})

-- ── chain_turn: a turn passed on to the neighbors it meets ──────────────────
-- A part of `parts` whose value `name` changes (a quarter `turn`, or an `angle`) is turning for `turn_ms`; as it
-- stops, each grid neighbor it is open toward (its open sides as flow reads them: a `mask`, else a pipe kind turned),
-- which is open back toward it (with `mutual`), turns one step on too, and so on until no part is turning. A part
-- turning is not turned again until it stops; while a chain runs the player's clicks do nothing (`wait_for_chain`). The part `count` holds the tally: `spins` (every step since the
-- puzzle opened or was reset), `last` (the steps of the chain running or last ended), `clicks` (turns the player
-- made), `left` (charges left, with `charges`), `running` (true while a chain runs), and, as a chain ends, `ended`
-- (its steps) and `ended_total` (spins then); with `charges`, `spent` turns true as the chain of the last charge
-- ends. Each chain's end raises `chain_done` on the part that turned last ({ turns, total }).
K.register("effect", "chain_turn", {
    schema = {
        { id = "parts", type = "text", default = "cell:*", label = "Parts that turn (selector)",
            help = "The parts that pass a turn on: grid places (or pieces in them) holding pipes or masks." },
        { id = "name", type = "choice", choices = { "turn", "angle" }, default = "turn", label = "Value turned",
            help = "turn: quarter turns 0 to 3 (as connect's pipes); angle: degrees clockwise, a quarter a step." },
        { id = "kind_name", type = "text", default = "kind", label = "Value naming the pipe",
            help = "The value naming a part's pipe kind (straight, corner, tee, cross, end), read with its turn for its open sides." },
        { id = "turn_ms", type = "int", min = 0, default = 200, label = "Time a turn takes (ms)",
            help = "How long a part turns before it passes the turn on to its neighbors." },
        { id = "mutual", type = "bool", default = true, label = "Only where both sides meet",
            help = "On: a neighbor turns only where it is open back toward the part; off: wherever the part is open toward it." },
        { id = "back", type = "bool", default = false, label = "Passed on the other way",
            help = "On: a neighbor turns back a step (counterclockwise) instead of on." },
        { id = "count", type = "part", default = "chain", label = "Part holding the tally",
            help = "The part whose values spins, last, clicks, left, running, ended, ended_total and spent tell how the chains go (show one with show)." },
        { id = "charges", type = "int", min = 0, default = 0, label = "Charges (0: no limit)",
            help = "Turns the player may make; as the chain of the last one ends, the tally's spent turns true (a lose `when` reads it)." },
        { id = "wait_for_chain", type = "bool", default = true, label = "Clicks wait for the chain",
            help = "On: while a chain runs, the player's clicks do nothing (no charge spent); off: a turn clicked then joins the running chain." },
    },
    bind = function(p, spec)
        local fx = p.kit.fx
        local st = { busy = {}, order = {}, own = false, last_id = nil }
        if spec.wait_for_chain ~= false then K.hold_input(p, function() return next(st.busy) ~= nil end) end
        local function tally(name, v) K.set(p, spec.count, name, v) end
        local function add(name, n) tally(name, number(K.get(p, spec.count, name), 0) + n) end
        local function clear()
            st.busy, st.order = {}, {}
            tally("spins", 0) tally("last", 0) tally("clicks", 0) tally("running", false)
            tally("ended", 0) tally("ended_total", 0) tally("spent", false)
            if (spec.charges or 0) > 0 then tally("left", spec.charges) end
        end
        clear()
        local function turned_value(id)
            local v = number(held(p, id, spec.name), 0)
            local step = spec.back and -1 or 1
            if spec.name == "angle" then return (v + 90 * step) % 360 end
            return (v + step) % 4
        end
        K.on(p, "changed", function(pp, event, id, data)
            if pp ~= p or not id or type(data) ~= "table" or data.name ~= spec.name then return end
            if not K.matches(p, spec.parts, id) then return end
            if not st.own then
                if K.get(p, spec.count, "spent") == true then return end
                add("clicks", 1)
                if (spec.charges or 0) > 0 then tally("left", math.max(0, spec.charges - number(K.get(p, spec.count, "clicks"), 0))) end
                if next(st.busy) == nil then tally("last", 0) end
            end
            if st.busy[id] == nil then st.order[#st.order + 1] = id end
            st.busy[id] = spec.turn_ms or 0
            add("spins", 1)
            add("last", 1)
            tally("running", true)
            st.last_id = id
        end)
        fx.resets[#fx.resets + 1] = clear
        fx.tickers[#fx.tickers + 1] = function(ms)
            if next(st.busy) == nil then return end
            local done, keep = {}, {}
            for _, id in ipairs(st.order) do
                local left = st.busy[id]
                if left ~= nil then
                    left = left - ms
                    if left <= 0 then done[#done + 1] = id st.busy[id] = nil
                    else st.busy[id] = left keep[#keep + 1] = id end
                end
            end
            st.order = keep
            for _, id in ipairs(done) do
                for _, d in ipairs(ORDER) do
                    if open_sides(p, spec, id)[d] then
                        local n = K.step(p, id, d)
                        if n and st.busy[n] == nil and K.matches(p, spec.parts, n)
                            and (not spec.mutual or open_sides(p, spec, n)[OPPOSITE[d]]) then
                            st.own = true
                            K.set(p, n, spec.name, turned_value(n))
                            st.own = false
                        end
                    end
                end
            end
            if next(st.busy) == nil then
                local last, total = number(K.get(p, spec.count, "last"), 0), number(K.get(p, spec.count, "spins"), 0)
                tally("running", false)
                tally("ended", last)
                tally("ended_total", total)
                if (spec.charges or 0) > 0 and number(K.get(p, spec.count, "clicks"), 0) >= spec.charges then tally("spent", true) end
                K.emit(p, "chain_done", st.last_id, { turns = last, total = total })
            end
        end
    end,
})
K.add_event("chain_done")

-- ── counter: counts events ──────────────────────────────────────────────────
-- Each of its events adds `step` to the value `name` of `part` (a readout part, which shows it with
-- `show = "value"`, or any name of the puzzle's own).
K.register("effect", "counter", {
    schema = schema(true, {
        { id = "part", type = "part", default = "counter", label = "Part that holds the count", help = "The part whose value holds the count." },
        { id = "name", type = "text", default = "value", help = "The value of that part that is counted." },
        { id = "step", type = "number", default = 1, help = "How much each event adds (negative: takes away)." },
    }),
    bind = function(p, spec)
        listen(p, spec, function()
            K.set(p, spec.part, spec.name, number(K.get(p, spec.part, spec.name), 0) + spec.step)
        end)
    end,
})

-- ── formula: a part's value from others ─────────────────────────────────────
-- `op` over the values (`name`) of the parts `of` names (never `to` itself): sum, count (those equal to `equals`;
-- with none given, those neither false, 0 nor without a value), min, max, product; or weight (the sum over `left`
-- less the sum over `right`: a balance's tilt). The result is the value `as` of `to`.
K.register("effect", "formula", {
    schema = {
        { id = "op", type = "choice", choices = { "sum", "count", "min", "max", "product", "weight" }, default = "sum", help = "sum, count, min, max or product of the parts read; weight: the left side's weight against the right's." },
        { id = "of", type = "text", default = "all", label = "Parts read (selector)", help = "The parts whose values are read (a selector; all: every part)." },
        { id = "left", type = "text", label = "Left side (weight)", help = "With op = weight: the parts on the left side." },
        { id = "right", type = "text", label = "Right side (weight)", help = "With op = weight: the parts on the right side." },
        { id = "name", type = "text", default = "value", label = "Value read", help = "The value of each part that is read." },
        { id = "equals", type = "answer", label = "Counted value (count)", help = "With op = count: the value counted (how many parts hold it)." },
        { id = "to", type = "part", default = "readout", label = "Part that holds the result", help = "The part that holds the result." },
        { id = "as", type = "text", default = "value", label = "Value set", help = "The value of that part the result is set to." },
    },
    bind = function(p, spec)
        local fx = p.kit.fx
        local function sum(sel)
            local s = 0
            for _, id in ipairs(sel and select(p, sel) or {}) do
                if id ~= spec.to then s = s + number(K.get(p, id, spec.name), 0) end
            end
            return s
        end
        fx.boards[#fx.boards + 1] = function()
            local r
            if spec.op == "weight" then
                r = sum(spec.left) - sum(spec.right)
            else
                for _, id in ipairs(select(p, spec.of)) do
                    if id ~= spec.to then
                        local v = K.get(p, id, spec.name)
                        if spec.op == "count" then
                            local hit
                            if spec.equals ~= nil then hit = same(v, spec.equals) else hit = v ~= nil and v ~= false and v ~= 0 end
                            r = (r or 0) + (hit and 1 or 0)
                        else
                            local n = tonumber(v)
                            if n then
                                if r == nil then r = n
                                elseif spec.op == "sum" then r = r + n
                                elseif spec.op == "product" then r = r * n
                                elseif spec.op == "min" then r = math.min(r, n)
                                elseif spec.op == "max" then r = math.max(r, n) end
                            end
                        end
                    end
                end
                if r == nil and (spec.op == "sum" or spec.op == "count") then r = 0 end
            end
            K.set(p, spec.to, spec.as, r)
        end
    end,
})

-- ── move_to: a part goes to a place ─────────────────────────────────────────
-- On its event, the parts `parts` names (the event's own part when none) go to `to`: a piece is put in that place
-- (as the structure allows); any other part takes it as its value `name` (pos). R.kit.move_to(p, id, place, name)
-- does the same for runners and outcomes, raising `move`, and returns whether it moved.
function K.move_to(p, id, place, name)
    local key = name or "pos"
    if key == "pos" and K.where(p, id) ~= nil and K.place(p, place) then return K.put(p, id, place) == true end
    local was = K.get(p, id, key)
    if same(was, place) then return false end
    K.set(p, id, key, place)
    K.emit(p, "move", id, { from = was, to = place, name = key })
    return true
end

K.register("effect", "move_to", {
    schema = schema(true, {
        { id = "parts", type = "text", label = "Parts moved (selector; none: the event's part)", help = "The parts moved (a selector); none: the part the event came from." },
        { id = "to", type = "part", label = "Place", help = "The place they are moved to." },
        { id = "name", type = "text", default = "pos", help = "The value that holds where a part is." },
    }),
    bind = function(p, spec)
        listen(p, spec, function(_, id)
            local ids = spec.parts and select(p, spec.parts, id) or { id }
            for _, x in ipairs(ids) do
                if x and spec.to then K.move_to(p, x, spec.to, spec.name) end
            end
        end)
    end,
})

-- ── set_value: a value set on a part, which may be named by another part's value ──
-- On its event, the value `name` of each target is set: to `value`, or to the value `copy` names ({ part, name }),
-- or moved by `add`; `op` "max" or "min" keeps the higher or lower of the old and the new (a cut only goes deeper).
-- The targets are `to` (a selector; "self" the event's part), or with `at` = { part, name, prefix, suffix } the one
-- part whose id is prefix .. that part's value .. suffix (the place a carriage stands at). `only_if` (a condition, as
-- a take's `when`) must hold; `min` and `max` bound the result, or with `wrap` the value wraps round in min..max.
-- `add_change` = { part, name, scale } adds the change of that part's value since the effect last heard it (a bar
-- slid three places turns a ring three places), times `scale`; `split` = { at, below, above } sends it to the parts
-- `below` names while that part's value is under `at`, else to those `above` names (in place of `to`).
local function value_from(p, ref, self)
    if type(ref) ~= "table" then return nil end
    local id = ref.part == "self" and self or ref.part
    return id and K.get(p, id, ref.name or "value")
end

K.register("effect", "set_value", {
    schema = schema(true, {
        { id = "to", type = "text", default = "self", label = "Parts set (selector)",
            help = "The parts whose value is set; self: the part the event came from." },
        { id = "at", type = "list", label = "Part named by a value ({ part, name, prefix, suffix })",
            help = "In place of `to`: the part whose id is prefix, then the value `name` of `part`, then suffix." },
        { id = "name", type = "text", default = "value", label = "Value set", help = "The value of each target that is set." },
        { id = "value", type = "answer", label = "Set to", help = "The value set (with no `copy` and no `add`)." },
        { id = "copy", type = "list", label = "Copied from ({ part, name })", help = "The value is another part's value." },
        { id = "add", type = "number", label = "Added", help = "The value moves by this much instead." },
        { id = "add_change", type = "list", label = "Added: another value's change ({ part, name, scale })",
            help = "The value moves by how much that part's value changed since this effect last heard it, times scale." },
        { id = "split", type = "list", label = "Targets by that value ({ at, below, above })",
            help = "With add_change: below (a selector) while that part's value is under at, else above, in place of to." },
        { id = "wrap", type = "bool", default = false, label = "Wraps round in min..max",
            help = "A value past max comes round from min (a dial, a ring), in place of stopping there." },
        { id = "op", type = "choice", choices = { "set", "max", "min" }, default = "set", label = "Kept",
            help = "set: the new value; max or min: the higher or lower of the old and the new." },
        { id = "min", type = "number", label = "Lowest", help = "The lowest the value may be set to." },
        { id = "max", type = "number", label = "Highest", help = "The highest the value may be set to." },
        { id = "only_if", type = "list", label = "Only if (a condition)",
            help = "A condition as a take's `when` (a part's value, a flag...) that must hold." },
    }),
    bind = function(p, spec)
        local change = type(spec.add_change) == "table" and spec.add_change or nil
        local seen = {}
        local function source_of(id) return change and (change.part == "self" and id or change.part) end
        local function remember(pp, id)
            local src = source_of(id)
            if src then seen[src] = tonumber(K.get(pp, src, change.name or "value")) end
        end
        if change and change.part ~= "self" then
            remember(p, nil)
            p.kit.fx.resets[#p.kit.fx.resets + 1] = function(pp) remember(pp, nil) end
            K.on(p, "tick", function(pp) if seen[change.part] == nil then remember(pp, nil) end end)
        elseif change then
            p.kit.fx.resets[#p.kit.fx.resets + 1] = function() seen = {} end
        end
        listen(p, spec, function(_, id, data)
            if spec.only_if ~= nil and not K.holds(p, spec.only_if, id) then return end
            local delta
            if change then
                local src = source_of(id)
                local now = src and tonumber(K.get(p, src, change.name or "value"))
                if now == nil then return end
                local before = seen[src]
                if before == nil and src == id and type(data) == "table" then before = tonumber(data.from) end
                delta = (now - (before or now)) * (tonumber(change.scale) or 1)
                seen[src] = now
                if delta == 0 then return end
            end
            local ids
            if change and type(spec.split) == "table" then
                local src = source_of(id)
                local now = tonumber(K.get(p, src, change.name or "value")) or 0
                local which = now < (tonumber(spec.split.at) or 0) and spec.split.below or spec.split.above
                ids = which and select(p, which, id) or {}
            elseif type(spec.at) == "table" then
                local v = value_from(p, spec.at, id)
                if v == nil then return end
                ids = { tostring(spec.at.prefix or "") .. tostring(v) .. tostring(spec.at.suffix or "") }
            else
                ids = select(p, spec.to, id)
            end
            for _, x in ipairs(ids) do
                local old = K.get(p, x, spec.name)
                local new
                if delta then new = number(old, 0) + delta
                elseif spec.add ~= nil then new = number(old, 0) + spec.add
                elseif type(spec.copy) == "table" then new = value_from(p, spec.copy, id)
                else new = spec.value end
                if spec.op ~= "set" and tonumber(old) and tonumber(new) then
                    new = spec.op == "max" and math.max(tonumber(old), tonumber(new)) or math.min(tonumber(old), tonumber(new))
                end
                if tonumber(new) and spec.wrap and spec.min and spec.max and spec.max >= spec.min then
                    local span = spec.max - spec.min + 1
                    new = spec.min + ((tonumber(new) - spec.min) % span)
                elseif tonumber(new) then
                    if spec.min and tonumber(new) < spec.min then new = spec.min end
                    if spec.max and tonumber(new) > spec.max then new = spec.max end
                end
                K.set(p, x, spec.name, new)
            end
        end)
    end,
})

-- ── the base: the `effects` key ─────────────────────────────────────────────
-- p.kit.fx: lights (functions adding the parts lit by value), boards (functions working the board out), fallers,
-- falls (gravity due), lit_now (lit by the boards), lit_shown (lit last frame), dirty (the boards are due).
K.base_hook("effects", {
    enter = function(p, m)
        local fx = { lights = {}, boards = {}, fallers = {}, falls = {}, lit_now = {}, lit_shown = {}, dirty = true, resets = {}, tickers = {} }
        p.kit.fx = fx
        for i, e in ipairs(type(m.effects) == "table" and m.effects or {}) do
            local kind = type(e) == "table" and K.effect_kinds[e.kind]
            if not kind then
                R.log("kit: effect " .. i .. " has no known kind: " .. tostring(type(e) == "table" and e.kind or e))
            else
                local spec = K.with_defaults(kind.schema, e)
                if type(spec.on) == "string" then spec.on = { spec.on } end
                for _, line in ipairs(K.check_options(kind.schema, spec)) do R.log("kit: effect " .. e.kind .. ": " .. line) end
                kind.bind(p, spec)
            end
        end
        if #fx.boards > 0 then
            K.on(p, "*", function(pp, event) if event ~= "tick" then pp.kit.fx.dirty = true end end)
        end
    end,
    tick = function(p, ms, m)
        local fx = p.kit and p.kit.fx
        if not fx then return end
        for _, f in ipairs(fx.fallers) do
            if fx.falls[f.spec] then
                fx.falls[f.spec] = nil
                fx.falling = true
                f.run()
                fx.falling = false
            end
        end
        for _, f in ipairs(fx.tickers) do f(ms) end
    end,
    -- (Drawn parts are known from the second frame on: the boards wait for them.)
    dress = function(p, m, out)
        local fx = p.kit and p.kit.fx
        if not fx or not p.by_id or next(p.by_id) == nil then return end
        if fx.dirty and #fx.boards > 0 then
            fx.dirty = false
            fx.lit_now = {}
            for _, f in ipairs(fx.boards) do f() end
        end
        local lit = {}
        for id in pairs(fx.lit_now) do lit[id] = true end
        for _, f in ipairs(fx.lights) do f(lit) end
        for id in pairs(fx.lit_shown) do
            if not lit[id] and p.state.parts[id] then p.state.parts[id].lit = nil end
        end
        for id in pairs(lit) do R.part_state(p, id).lit = true end
        fx.lit_shown = lit
    end,
    reset = function(p, m)
        if p.kit and p.kit.fx then
            p.kit.fx.dirty = true
            for _, f in ipairs(p.kit.fx.resets) do f(p) end
        end
    end,
})
end
