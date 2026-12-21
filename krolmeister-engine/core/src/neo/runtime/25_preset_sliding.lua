-- Part of the Krolmeister Project (2019-2026).
-- ── presets: sliding and moving (slide, push, pegs, shift_rows, letter_strip) ──
-- Boards are text rows, one character a cell. Each preset expands into a grid (14_kit_structures.lua) whose pieces
-- are the board's characters, takes (15) and effects (16), and goals (17). The moves the base does not have are
-- effect kinds of this file, so a detached puzzle plays the same:
--   cycle_places   a press moves what lies along a list of places one place on (a ring turned, a row shifted)
--   tilt           a press tips the board: every piece slides that way until stopped, and leaves through exits
--   walk_push      a figure walks one place (to a place clicked beside it, or as an arrow points), pushing what is
--                  ahead; on ice it slides on; chasers step toward it after each move
--   peg_jump       a peg chosen, then a place two away across another peg: the peg jumps, the one under it goes
--   swap_places    a piece chosen, then another: they change places (within a row, a column or anywhere)
--   slide_shuffle  as the puzzle opens and resets, pieces moved into empty places at random (always solvable)
--   undo_moves     a press puts the pieces back as they were before the last move (or as the stage began)
--   piston         a press pushes the first piece along a line from its start, and the pieces ahead of it
--   stages         boards reached in turn; each reached is kept, so an undo can go back to it
--   lock_right     a piece that comes onto the place the board wanted names for it locks there
--   fall_wrong     a piece put on a place the board wanted names for another falls (home, or off the board)
--   carry_block    a block lifted, turned, and set down on a cell where it fits
-- and the goal kinds:
--   board_reads    the grid reads as text rows (a character a cell; "?" any, "." empty), or each row or column
--                  holds one kind
--   pieces_left    so many pieces are left on the board (of some kinds; the last one on a given place)
--   stages_done    so many stages reached
--   covers         a part's box covers a point
--   passed         the floor symbols passed over
-- A walking figure (walk_push) and a piston push with the base push (R.kit.push), along any structure's own ways: up, down, left and right on a
-- square grid, e, w, ne, nw, se and sw on a hex grid, the links of a graph. Floor symbols act as a figure passes over
-- them or comes to rest on them (stop, turn, open or close doors, lose), and doors are pieces that stand closed until
-- opened.
do
local K = R.kit

for _, e in ipairs({ "stage", "lock", "fall", "floor", "door" }) do K.add_event(e) end

local function area() return R.area or { w = 800, h = 520 } end

local function as_list(v)
    if v == nil then return {} end
    if type(v) == "table" then return v end
    return { v }
end

local function in_list(list, v)
    for _, x in ipairs(as_list(list)) do
        if tostring(x) == tostring(v) then return true end
    end
    return false
end

-- A board's rows: a list of texts, or one text with a line a row.
local function rows_of(b)
    if type(b) == "string" then
        local out = {}
        for line in (b .. "\n"):gmatch("([^\n]*)\n") do out[#out + 1] = line end
        return out
    end
    local out = {}
    for i, r in ipairs(type(b) == "table" and b or {}) do out[i] = tostring(r) end
    return out
end

local function size_of(rows)
    local w = 0
    for _, r in ipairs(rows) do w = math.max(w, #r) end
    return #rows, w
end

local function char_at(rows, r, c)
    local ch = (rows[r] or ""):sub(c, c)
    if ch == "" then return " " end
    return ch
end

local function cell(prefix, r, c) return (prefix or "cell") .. ":" .. r .. ":" .. c end

local function rc_of(text)
    if type(text) ~= "string" then return nil end
    local r, c = text:match("(%d+):(%d+)$")
    return tonumber(r), tonumber(c)
end

-- ── the state of this file's moves (p.kit.sliding) ──────────────────────────
-- selected: the piece chosen (jump, swap_places, carry_block); history: the boards before each move (undo);
-- shufflers: run again as the puzzle resets; tickers: run each frame; stage: stages reached; stage_snap and start:
-- the board as the last stage was reached, and as the puzzle began; used: floor symbols that act once, spent.
local function SL(p)
    local s = p.kit.sliding
    if not s then
        s = { selected = nil, history = {}, undos = 0, shufflers = {}, tickers = {}, watch = false, stage = 0, used = {} }
        p.kit.sliding = s
    end
    return s
end

-- Every piece on the board and where it lies (the hand left out).
local function board_pieces(p, sid)
    local out = {}
    for _, place in ipairs(K.places(p, sid)) do
        local info = K.place(p, place)
        if info and info.kind ~= "hand" then
            for _, piece in ipairs(K.contents(p, place)) do out[#out + 1] = { piece, place } end
        end
    end
    return out
end

-- A part as the puzzle's definition gives it, and as the layout places it (both nil when it has no such part).
local function placed_part(p, id)
    for _, raw in ipairs(p.make and type(p.make.parts) == "table" and p.make.parts or {}) do
        if raw.id == id then return raw, R.resolve_part(p, raw) end
    end
end

-- Where a free part (one placed by its x and y, not on a structure) lies now: x, y, w, h (turned when its value
-- `turned` is true).
local function free_box(p, id)
    local part = p.by_id and p.by_id[id]
    if not part or not part.w then return nil end
    local _, placed = placed_part(p, id)
    local w, h = placed and placed.w or part.w, placed and placed.h or part.h
    if placed and K.get(p, id, "turned") == true then w, h = h, w end
    return K.get(p, id, "x") or part.x, K.get(p, id, "y") or part.y, w, h
end

-- The board as it stands: where each piece lies, a key to tell boards apart, and the pieces locked. Free parts
-- named by the sliding state's `free` (a selector) are kept as { x, y, w, h, turned }. Nil while a free part has
-- not been drawn yet.
local function snapshot(p)
    local t = p.kit.struct
    local snap, keys, locks = {}, {}, {}
    for _, id in ipairs(t and t.piece_order or {}) do
        local at = K.where(p, id)
        snap[id] = at or false
        keys[#keys + 1] = id .. "=" .. tostring(at)
        if K.get(p, id, "locked") == true then locks[id] = true end
    end
    local s = p.kit.sliding
    if s and s.free then
        for _, id in ipairs(K.select(p, s.free)) do
            local x, y, w, h = free_box(p, id)
            if not x then return snap, nil, locks end
            local turned = K.get(p, id, "turned") == true
            snap[id] = { x = x, y = y, w = w, h = h, turned = turned }
            keys[#keys + 1] = id .. "=" .. x .. "," .. y .. (turned and "t" or "")
        end
    end
    return snap, table.concat(keys, ";"), locks
end

local function restore(p, snap, locks)
    for id, at in pairs(snap) do
        if type(at) == "table" then
            if (K.get(p, id, "turned") == true) ~= at.turned then K.set(p, id, "turned", at.turned) end
            if K.slide_to then K.slide_to(p, id, at.x, at.y, at.w, at.h) end
        elseif at then
            if K.where(p, id) ~= at then K.put(p, id, at, { force = true }) end
        elseif K.where(p, id) then
            K.remove(p, id)
        end
    end
    if locks then
        for id in pairs(snap) do
            local want = locks[id] == true
            if (K.get(p, id, "locked") == true) ~= want then K.set(p, id, "locked", want or nil) end
        end
    end
end

local function keep_board(p)
    local snap, key, locks = snapshot(p)
    return { snap, key, locks }
end

K.base_hook("sliding", {
    enter = function(p, m)
        local lose = type(m.lose) == "table" and m.lose or {}
        if not in_list(type(lose.moves_on) == "table" and lose.moves_on or {}, "slid") then return end
        local s = SL(p)
        K.on(p, "move", function(pp, _, id)
            if pp.kit.depth == 1 and id then s.slid = s.slid or id end
        end)
    end,
    parts = function(p, m, out)
        local s = p.kit.sliding
        if not s or not s.turning then return end
        for _, part in ipairs(out) do
            if part.id and part.w and part.h and K.get(p, part.id, "turned") == true then part.w, part.h = part.h, part.w end
        end
    end,
    dress = function(p, m, out)
        local s = p.kit.sliding
        if not s then return end
        for _, part in ipairs(out) do
            if part.id == s.selected then part.selected = true end
            if s.marks_shown and part.id then
                if K.get(p, part.id, "locked") == true then part.correct = true end
                if K.get(p, part.id, "visited") == true then part.lit = true end
            end
        end
    end,
    tick = function(p)
        local s = p.kit.sliding
        if not s then return end
        if s.watch then
            local snap, key, locks = snapshot(p)
            if key ~= nil then
                if s.key ~= nil and key ~= s.key then s.history[#s.history + 1] = { s.snap, s.locks } end
                s.snap, s.key, s.locks = snap, key, locks
            end
        end
        if s.want_start and not (s.start and s.start[2]) then s.start = keep_board(p) end
        for _, f in ipairs(s.tickers) do f() end
        if s.slid then
            local id = s.slid
            s.slid = nil
            K.emit(p, "slid", id)
        end
    end,
    reset = function(p)
        local s = p.kit.sliding
        if not s then return end
        s.selected, s.history, s.undos, s.stage, s.stage_snap, s.used = nil, {}, 0, 0, nil, {}
        for _, f in ipairs(s.shufflers) do f() end
        s.snap, s.key, s.locks = snapshot(p)
        if s.want_start then s.start = keep_board(p) end
    end,
})

-- ── shared by the effects ───────────────────────────────────────────────────
local TRIGGER = {
    { id = "on", type = "list", default = { "press" }, label = "When (events)", group = "Trigger",
        help = "The events that set the effect off (press, step, move...)." },
    { id = "from", type = "selector", label = "Parts it hears (none: any)", group = "Trigger",
        help = "The parts whose events it hears (a selector); none: any part." },
}
local function schema(list)
    local out = {}
    for _, o in ipairs(TRIGGER) do out[#out + 1] = o end
    for _, o in ipairs(list) do out[#out + 1] = o end
    return out
end

local function listen(p, spec, fn)
    local busy = false
    for _, e in ipairs(as_list(spec.on)) do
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

local DIR_WORDS = { up = "up", n = "up", north = "up", right = "right", e = "right", east = "right",
    down = "down", s = "down", south = "down", left = "left", w = "left", west = "left" }
local ORDER = { "up", "right", "down", "left" }
local function dir_of(v)
    if type(v) == "number" then return ORDER[(math.floor(v / 90 + 0.5) % 4) + 1] end
    if type(v) == "string" then return DIR_WORDS[v:lower()] end
end

local function kind_of(p, piece) return K.get(p, piece, "kind") end

-- The place a part stands for: a place itself, or the place a piece lies in.
local function place_of(p, id)
    if id == nil then return nil end
    if K.place(p, id) then return id end
    return K.where(p, id)
end

local function locked(p, piece) return piece ~= nil and K.get(p, piece, "locked") == true end

-- A way out of a place: one of the place's own ways (e, ne... on a hex grid), else up, down, left or right from a
-- word or an angle.
local function way_at(p, at, v)
    if type(v) == "string" then
        local info = K.place(p, at)
        for _, e in ipairs(info and info.adj or {}) do if e.dir == v then return v end end
    end
    return dir_of(v)
end

-- The way from a place to a place next to it (across corners only with `diagonal`).
local function way_to(p, at, there, diagonal)
    local info = K.place(p, at)
    for _, e in ipairs(info and info.adj or {}) do
        if e.to == there and e.dir and (diagonal or not e.diag) then return e.dir end
    end
end

-- A way turned: left or right (a quarter on a square grid, a sixth on a hex grid), back, or a way of its own.
local WAY_RINGS = { { "up", "right", "down", "left" }, { "e", "se", "sw", "w", "nw", "ne" } }
local function turned(p, at, d, how)
    if how == "left" or how == "right" or how == "back" then
        for _, ring in ipairs(WAY_RINGS) do
            for i, w in ipairs(ring) do
                if w == d then
                    local by = (how == "right" and 1) or (how == "left" and -1) or #ring / 2
                    return ring[((i - 1 + by) % #ring) + 1]
                end
            end
        end
        return d
    end
    return way_at(p, at, how) or d
end

-- Doors: pieces of the kinds `doors` names ({ [CH] = { open } }), standing closed on the board; open, they are off
-- it, and closing puts one back on its own place when that is empty.
local function set_doors(p, spec, chars, how)
    if type(spec.doors) ~= "table" then return end
    chars = tostring(chars)
    local t = p.kit.struct
    for _, id in ipairs(t and t.piece_order or {}) do
        local k = kind_of(p, id)
        if k ~= nil and spec.doors[k] ~= nil and chars:find(tostring(k), 1, true) then
            local shut = K.where(p, id) ~= nil
            if shut and how ~= "close" then
                K.remove(p, id)
            elseif not shut and how ~= "open" then
                local home = K.home(p, id)
                if home and #K.contents(p, home) == 0 then K.put(p, id, home, { force = true }) end
            end
        end
    end
end

local function doors_at_start(p, spec)
    if type(spec.doors) ~= "table" then return end
    SL(p).door_close = {}
    local chars = {}
    for ch, d in pairs(spec.doors) do
        if type(d) == "table" and d.open then chars[#chars + 1] = tostring(ch) end
    end
    table.sort(chars)
    if #chars > 0 then set_doors(p, spec, table.concat(chars), "open") end
end

-- Doors that open for the figure: a door kind with `opens_for` ({ name = value or { values } }; a name not given,
-- or the value "*", takes any) stands open while the figure's values match, and with `near` only while the figure
-- is also on its place or beside it. When that no longer holds it closes, `close_ms` later (0: at once), and only
-- once its place is empty.
local function value_fits(want, v)
    if want == nil or want == "*" then return true end
    if type(want) == "table" then
        for _, w in ipairs(want) do if w == "*" or w == v then return true end end
        return false
    end
    return want == v
end

local function door_wants(p, d, mover, home)
    for name, want in pairs(d.opens_for) do
        if not value_fits(want, K.get(p, mover, name)) then return false end
    end
    if d.near then
        local at = K.where(p, mover)
        if not at or not home then return false end
        return at == home or way_to(p, at, home, false) ~= nil
    end
    return true
end

local function match_doors(p, spec, mover)
    if type(spec.doors) ~= "table" or not mover then return end
    local s = SL(p)
    s.door_close = s.door_close or {}
    local t = p.kit.struct
    for _, id in ipairs(t and t.piece_order or {}) do
        local d = spec.doors[kind_of(p, id)]
        if type(d) == "table" and type(d.opens_for) == "table" then
            local home = K.home(p, id)
            local shut = K.where(p, id) ~= nil
            if door_wants(p, d, mover, home) then
                s.door_close[id] = nil
                if shut then
                    K.remove(p, id)
                    K.emit(p, "door", id, { open = true })
                end
            elseif not shut then
                local due = s.door_close[id] or (p.clock or 0) + (tonumber(d.close_ms) or 0)
                s.door_close[id] = due
                if (p.clock or 0) >= due and home and #K.contents(p, home) == 0 then
                    K.put(p, id, home, { force = true })
                    s.door_close[id] = nil
                    K.emit(p, "door", id, { open = false })
                end
            end
        end
    end
end

-- A floor symbol where a figure comes (`symbols`: { [place] = CH }; `floor`: { [CH] = { on, stop, turn, toggle,
-- open, close, lose, once } }). Passing over marks the place `visited`. It acts as the figure passes (`on = "pass"`,
-- the default) or as it comes to rest there (`on = "stop"`). Gives the way on (nil: it stops), and true when lost.
local function floor_act(p, spec, place, d, phase, mover)
    local ch = place and type(spec.symbols) == "table" and spec.symbols[place]
    local act = ch and type(spec.floor) == "table" and spec.floor[ch]
    if type(act) ~= "table" then return d end
    if phase == "pass" and K.get(p, place, "visited") ~= true then K.set(p, place, "visited", true) end
    if (act.on or "pass") ~= phase then return d end
    local s = SL(p)
    if act.once then
        if s.used[place] then return d end
        s.used[place] = true
    end
    if act.toggle then set_doors(p, spec, act.toggle, "toggle") end
    if act.open then set_doors(p, spec, act.open, "open") end
    if act.close then set_doors(p, spec, act.close, "close") end
    if type(act.set) == "table" and mover then
        local s = SL(p)
        s.figure_set = s.figure_set or {}
        for name, v in pairs(act.set) do
            s.figure_set[name] = true
            K.set(p, mover, name, v)
        end
    end
    K.emit(p, "floor", place, { symbol = ch })
    if act.lose then
        K.lose(p)
        return nil, true
    end
    if act.stop then return nil end
    if act.turn then return turned(p, place, d, act.turn) end
    return d
end

-- ── cycle_places: what lies along places moved one place on ─────────────────
K.register("effect", "cycle_places", {
    schema = schema({
        { id = "places", type = "list", default = {}, label = "Places, in order", help = "The places the pieces move round, in order." },
        { id = "by", type = "int", default = 1, label = "Places moved (negative: back)", help = "How many places each event moves them (negative: back)." },
        { id = "wrap", type = "bool", default = true, label = "Off one end, on at the other", help = "On: off one end, a piece comes on at the other." },
        { id = "of", type = "choice", choices = { "pieces", "values" }, default = "pieces", label = "What moves", help = "pieces: the pieces move; values: the places' values move." },
        { id = "name", type = "text", default = "value", label = "Value moved (with of = values)", help = "The value moved, with of = values." },
    }),
    bind = function(p, spec)
        listen(p, spec, function()
            local places = as_list(spec.places)
            local n = #places
            if n < 2 or spec.by == 0 then return end
            local now = {}
            for i, place in ipairs(places) do
                if spec.of == "values" then now[i] = K.get(p, place, spec.name) else now[i] = K.top(p, place) end
                if spec.of ~= "values" and locked(p, now[i]) then return end
            end
            local to = {}
            for i = 1, n do
                local j = i + spec.by
                if spec.wrap then j = (j - 1) % n + 1 end
                if j < 1 or j > n then
                    if now[i] ~= nil then return end
                else
                    to[i] = j
                end
            end
            for i = 1, n do
                if now[i] ~= nil and to[i] then
                    if spec.of == "values" then K.set(p, places[to[i]], spec.name, now[i]) else
                        K.put(p, now[i], places[to[i]], { force = true })
                    end
                end
            end
            if spec.of == "values" then
                for i = 1, n do
                    local filled = false
                    for k = 1, n do if to[k] == i and now[k] ~= nil then filled = true end end
                    if not filled then K.set(p, places[i], spec.name, nil) end
                end
            end
        end)
    end,
})

-- ── tilt: the board tipped one way ──────────────────────────────────────────
-- The way is the event's `dir`, else the pressed part's `dir` value, else the effect's. Pieces nearest that edge go
-- first; each slides until an edge, a wall or another piece stops it (at most `steps` places; 0: no limit). A piece
-- of `fixed` kinds stays. A piece that comes onto an exit leaves the board (of `exit_kinds`, when given).
K.register("effect", "tilt", {
    schema = schema({
        { id = "dir", type = "choice", choices = { "up", "down", "left", "right" }, label = "Way (unless the event or part says)", help = "The way the board tips when neither the event nor the part says." },
        { id = "grid", type = "text", label = "Structure (none: every grid)", help = "The structure tipped; none: every grid." },
        { id = "fixed", type = "list", default = { "#" }, label = "Piece kinds that stay", help = "Kinds of piece that never move." },
        { id = "exits", type = "list", default = {}, label = "Places pieces leave through", help = "Places a piece leaves the board through." },
        { id = "exit_kinds", type = "list", label = "Kinds that may leave (none: any)", help = "Kinds of piece that may leave through an exit; none: any." },
        { id = "steps", type = "int", default = 0, min = 0, by_level = true, label = "Most places a tilt moves a piece (0: no limit)", help = "The most places one tip moves a piece; 0: until it is stopped." },
    }),
    bind = function(p, spec)
        listen(p, spec, function(_, id, data)
            local d = dir_of(data.dir or (id and K.get(p, id, "dir")) or spec.dir)
            if not d then return end
            local list = {}
            for _, e in ipairs(board_pieces(p, spec.grid)) do
                local info = K.place(p, e[2])
                if (spec.grid or info.kind == "grid") and not in_list(spec.fixed, kind_of(p, e[1])) and not locked(p, e[1]) then
                    local key = (d == "down" and -info.row) or (d == "up" and info.row) or (d == "right" and -info.col) or info.col
                    list[#list + 1] = { e[1], e[2], key or 0 }
                end
            end
            table.sort(list, function(a, b) return a[3] < b[3] end)
            for _, e in ipairs(list) do
                local piece, at, n = e[1], e[2], 0
                while spec.steps == 0 or n < spec.steps do
                    local nxt = K.step(p, at, d)
                    if not nxt or not K.can_put(p, piece, nxt) then break end
                    K.put(p, piece, nxt)
                    at, n = nxt, n + 1
                    if in_list(spec.exits, at) and (spec.exit_kinds == nil or in_list(spec.exit_kinds, kind_of(p, piece))) then
                        K.remove(p, piece)
                        break
                    end
                end
            end
        end)
    end,
})

-- ── walk_push: a figure walks, pushing what is ahead ─────────────────────────────
local function chase(p, spec, mover)
    local goal = K.where(p, mover)
    if not goal or not spec.chasers then return end
    for _, ch in ipairs(K.select(p, spec.chasers)) do
        local at = K.where(p, ch)
        for _ = 1, spec.chase_steps do
            if not at then break end
            local path = K.path(p, at, goal, { free = true })
            if not path or #path < 2 then break end
            if path[2] == goal then
                if spec.catch == "lose" then K.lose(p) end
                return
            end
            K.put(p, ch, path[2])
            at = path[2]
        end
    end
end

K.register("effect", "walk_push", {
    schema = schema({
        { id = "mover", type = "selector", default = "piece:me", label = "The figure", help = "The figure walked (a piece)." },
        { id = "dir", type = "text", label = "Way (unless the event or part says): up, down, left, right; e, w, ne, nw, se, sw on hexes", help = "The way it walks when neither the event nor the part says." },
        { id = "chain", type = "int", default = 1, min = 0, by_level = true, label = "Most things pushed at once", help = "The most pieces ahead of it it pushes at once." },
        { id = "walls", type = "list", default = { "#" }, label = "Piece kinds that never move", help = "Kinds of piece that never move and stop it." },
        { id = "grid", type = "text", label = "Structure (none: every grid)", help = "The structure it walks on; none: every grid." },
        { id = "ice", type = "bool", default = false, label = "Slides on until stopped", help = "On: it slides on until it is stopped." },
        { id = "chasers", type = "selector", label = "Chasers (step toward the figure after each move)", help = "Pieces that step toward the figure after each of its moves." },
        { id = "chase_steps", type = "int", default = 1, min = 0, by_level = true, label = "Chasers' steps a move", help = "How many steps the chasers take for each move." },
        { id = "catch", type = "choice", choices = { "lose", "none" }, default = "lose", label = "A chaser reaching the figure", help = "What a chaser reaching the figure does: lose the puzzle, or nothing." },
        { id = "diagonal", type = "bool", default = false, label = "A click across a corner moves it that way (square grids)", help = "On: on a square grid, a click across a corner moves it that way." },
        { id = "symbols", type = "list", label = "Floor symbols: { [place] = CH }", help = "The floor symbols on the board: { [place] = CH }." },
        { id = "floor", type = "list", label = "What each symbol does: { [CH] = { on, stop, turn, toggle, open, close, lose, once } }", help = "What each floor symbol does as the figure comes on it: { [CH] = { on, stop, turn, toggle, open, close, lose, once, set } }." },
        { id = "doors", type = "list", label = "Door kinds: { [CH] = { open, opens_for, near, close_ms } } (closed doors stop the figure)",
            help = "open: open at the start; opens_for: { name = value or { values } } the figure's values a door opens for (a name not given, or *: any); near: only while the figure is on it or beside it; close_ms: closes so long after (0: at once)." },
        { id = "figure_values", type = "list", label = "The figure's values at the start: { name = value }",
            help = "Set on the figure as the puzzle begins and again as it resets; floor symbols' set changes them, doors' opens_for reads them." },
        { id = "hold_ms", type = "int", default = 0, min = 0, label = "Held on an arrow, moves again so often (ms; 0: once a press)",
            help = "While the pointer holds one of the parts the moves come from that has a way (an arrow), the figure moves again every so long." },
    }),
    bind = function(p, spec)
        local walls = {}
        for _, w in ipairs(as_list(spec.walls)) do walls[#walls + 1] = w end
        if type(spec.doors) == "table" then
            local chars = {}
            for ch in pairs(spec.doors) do chars[#chars + 1] = tostring(ch) end
            table.sort(chars)
            for _, ch in ipairs(chars) do walls[#walls + 1] = ch end
            doors_at_start(p, spec)
            local s = SL(p)
            s.shufflers[#s.shufflers + 1] = function() doors_at_start(p, spec) end
        end
        if spec.symbols then SL(p).marks_shown = true end
        local push = { of = "pieces", chain = spec.chain, walls = walls }
        local function figure() return K.select(p, spec.mover)[1] end
        local s = SL(p)
        local function start_values()
            local me = figure()
            if not me then return end
            for name in pairs(s.figure_set or {}) do K.set(p, me, name, nil) end
            s.figure_set = {}
            for name, v in pairs(type(spec.figure_values) == "table" and spec.figure_values or {}) do K.set(p, me, name, v) end
        end
        if type(spec.figure_values) == "table" or type(spec.floor) == "table" then
            start_values()
            s.shufflers[#s.shufflers + 1] = start_values
        end
        local matching = false
        for _, d in pairs(type(spec.doors) == "table" and spec.doors or {}) do
            if type(d) == "table" and type(d.opens_for) == "table" then matching = true end
        end
        if matching or (spec.hold_ms or 0) > 0 then
            local held = {}
            s.tickers[#s.tickers + 1] = function()
                if matching then match_doors(p, spec, figure()) end
                if (spec.hold_ms or 0) <= 0 then return end
                local key = p.pointer and p.pointer.down and p.held_key
                local id = type(key) == "string" and key:match("^puzzle:(.+)$")
                if not id or K.get(p, id, "dir") == nil or not K.matches(p, spec.from, id) then
                    held.at = nil
                    return
                end
                if held.id ~= id or not held.at then
                    held.id, held.at = id, (p.clock or 0) + spec.hold_ms
                elseif (p.clock or 0) >= held.at then
                    held.at = held.at + spec.hold_ms
                    K.emit(p, as_list(spec.on)[1] or "press", id, { dir = K.get(p, id, "dir"), held = true })
                end
            end
        end
        listen(p, spec, function(_, id, data)
            local mover = figure()
            local at = mover and K.where(p, mover)
            if not at then return end
            local d = way_at(p, at, data.dir or (id and K.get(p, id, "dir")))
            if not d then
                local there = place_of(p, id)
                if there and there ~= at then d = way_to(p, at, there, spec.diagonal) end
            end
            d = d or way_at(p, at, spec.dir)
            if not d then return end
            if not K.push(p, push, at, d) then return end
            local lost
            d, lost = floor_act(p, spec, K.where(p, mover), d, "pass", mover)
            if lost then return end
            if matching then match_doors(p, spec, mover) end
            if spec.ice then
                for _ = 1, 64 do
                    local here = K.where(p, mover)
                    if not d or not here or not K.push(p, push, here, d) then break end
                    d, lost = floor_act(p, spec, K.where(p, mover), d, "pass", mover)
                    if lost then return end
                    if matching then match_doors(p, spec, mover) end
                end
            end
            local _, lost2 = floor_act(p, spec, K.where(p, mover), d, "stop", mover)
            if lost2 then return end
            if matching then match_doors(p, spec, mover) end
            chase(p, spec, mover)
        end)
    end,
})

-- ── peg_jump: peg solitaire's move ──────────────────────────────────────────────
-- A click on a peg chooses it (again: no longer). A click on an empty place two away, in a line across another peg,
-- jumps the peg there and takes the one between off the board. Lines are the grid's ways (`diagonal`: corners too),
-- and `lines`, triples of places { from, over, to } (either way) for any board. With `stuck = "lose"`, a board with
-- no jump left is lost.
local SQUARE = { "up", "down", "left", "right" }
local DIAG = { "up_left", "up_right", "down_left", "down_right" }

local function full_id(spec, x)
    x = tostring(x)
    if x:match("^%d+:%d+$") then return (spec.prefix or "cell") .. ":" .. x end
    return x
end

local function jumps_from(p, spec, at)
    local out = {}
    local ways = {}
    for _, d in ipairs(SQUARE) do ways[#ways + 1] = d end
    if spec.diagonal then for _, d in ipairs(DIAG) do ways[#ways + 1] = d end end
    for _, d in ipairs(ways) do
        local over = K.step(p, at, d)
        local to = over and K.step(p, over, d)
        if to then out[#out + 1] = { over, to } end
    end
    for _, l in ipairs(as_list(spec.lines)) do
        local a, o, b = full_id(spec, l[1] or l.from), full_id(spec, l[2] or l.over), full_id(spec, l[3] or l.to)
        if a == at then out[#out + 1] = { o, b } elseif b == at then out[#out + 1] = { o, a } end
    end
    return out
end

local function is_peg(p, spec, id) return id ~= nil and K.where(p, id) ~= nil and K.matches(p, spec.pegs, id) end

local function peg_on(p, spec, place)
    for _, x in ipairs(K.contents(p, place)) do if K.matches(p, spec.pegs, x) then return x end end
end

local function any_jump(p, spec)
    for _, e in ipairs(board_pieces(p, spec.grid)) do
        if K.matches(p, spec.pegs, e[1]) then
            for _, j in ipairs(jumps_from(p, spec, e[2])) do
                if peg_on(p, spec, j[1]) and #K.contents(p, j[2]) == 0 then return true end
            end
        end
    end
    return false
end

K.register("effect", "peg_jump", {
    schema = schema({
        { id = "pegs", type = "selector", default = "peg:*", label = "The pegs", help = "The pegs (a selector)." },
        { id = "grid", type = "text", label = "Structure (none: every grid)", help = "The structure the pegs stand on; none: every grid." },
        { id = "prefix", type = "text", default = "cell", label = "Cell ids in lines given as R:C", help = "What cell ids begin with in lines given as R:C." },
        { id = "diagonal", type = "bool", default = false, label = "Jumps across corners too", help = "On: a peg may jump across a corner too." },
        { id = "lines", type = "list", label = "More lines: { from, over, to }", help = "More lines a peg may jump along: { from, over, to }." },
        { id = "stuck", type = "choice", choices = { "none", "lose" }, default = "none", label = "No jump left", help = "When no jump is left: lose the puzzle, or nothing." },
    }),
    bind = function(p, spec)
        listen(p, spec, function(_, id)
            local s = SL(p)
            if is_peg(p, spec, id) then
                s.selected = s.selected ~= id and id or nil
                return
            end
            local sel = s.selected
            local to = place_of(p, id)
            if not sel or not to or #K.contents(p, to) > 0 then return end
            local from = K.where(p, sel)
            for _, j in ipairs(jumps_from(p, spec, from)) do
                local over = j[2] == to and peg_on(p, spec, j[1])
                if over then
                    s.selected = nil
                    K.put(p, sel, to, { force = true })
                    K.remove(p, over)
                    if spec.stuck == "lose" and not any_jump(p, spec) then K.lose(p) end
                    return
                end
            end
        end)
    end,
})

-- ── swap_places: two pieces change places ───────────────────────────────────
K.register("effect", "swap_places", {
    schema = schema({
        { id = "pieces", type = "selector", default = "piece:*", label = "Pieces that swap", help = "The pieces that may swap places (a selector)." },
        { id = "within", type = "choice", choices = { "any", "row", "col" }, default = "any", label = "Only within", help = "Swaps only within a row or a column, or anywhere." },
        { id = "empty", type = "bool", default = true, label = "A chosen piece may move to an empty place", help = "On: a chosen piece may also move to an empty place." },
    }),
    bind = function(p, spec)
        local function fits(a, b)
            if spec.within == "any" then return true end
            local A, B = K.place(p, a), K.place(p, b)
            if not (A and B) then return false end
            if spec.within == "row" then return A.row ~= nil and A.row == B.row end
            return A.col ~= nil and A.col == B.col
        end
        listen(p, spec, function(_, id)
            local s = SL(p)
            local piece = id and K.where(p, id) and K.matches(p, spec.pieces, id) and id
            local sel = s.selected
            if not sel then
                s.selected = piece or nil
                return
            end
            if piece == sel then s.selected = nil return end
            local a = K.where(p, sel)
            local b = place_of(p, id)
            if not (a and b) or not fits(a, b) then
                s.selected = piece or nil
                return
            end
            if piece then
                s.selected = nil
                K.put(p, sel, b, { force = true })
                K.put(p, piece, a, { force = true })
            elseif spec.empty and #K.contents(p, b) == 0 then
                s.selected = nil
                K.put(p, sel, b)
            end
        end)
    end,
})

-- ── slide_shuffle: a solvable start ───────────────────────────────────────────────
-- `moves` times, a piece beside an empty place (not the one just moved back) goes into it, by the kit's random
-- numbers; quietly, as the puzzle opens and again as it resets. Pieces of `fixed` kinds stay.
K.register("effect", "slide_shuffle", {
    schema = {
        { id = "moves", type = "int", default = 30, min = 0, by_level = true, label = "Random moves", help = "How many moves by chance shuffle the board as it opens." },
        { id = "grid", type = "text", label = "Structure (none: every grid)", help = "The structure shuffled; none: every grid." },
        { id = "pieces", type = "selector", default = "piece:*", label = "Pieces that move", help = "The pieces that move in the shuffle (a selector)." },
        { id = "fixed", type = "list", default = { "#" }, label = "Piece kinds that stay", help = "Kinds of piece the shuffle never moves." },
    },
    bind = function(p, spec)
        local function run()
            local last
            for _ = 1, spec.moves do
                local choices = {}
                for _, place in ipairs(K.places(p, spec.grid)) do
                    local info = K.place(p, place)
                    if info.kind ~= "hand" and (spec.grid or info.kind == "grid") and #K.contents(p, place) == 0 then
                        for _, d in ipairs(SQUARE) do
                            local from = K.step(p, place, d)
                            local piece = from and K.top(p, from)
                            if piece and piece ~= last and K.matches(p, spec.pieces, piece)
                                and not in_list(spec.fixed, kind_of(p, piece)) then
                                choices[#choices + 1] = { piece, place }
                            end
                        end
                    end
                end
                if #choices == 0 then break end
                local c = choices[K.random(#choices)]
                K.put(p, c[1], c[2], { force = true, quiet = true })
                last = c[1]
            end
        end
        run()
        local s = SL(p)
        s.shufflers[#s.shufflers + 1] = run
    end,
})

-- ── undo_moves: back a move, or back to the stage ─────────────────────────────────
-- `to = "move"`: the board as it was before the last move; `to = "stage"`: as it was when the last stage was reached
-- (as it began, before the first). `free`: parts placed by their x and y (blocks slid or carried) whose places and
-- turns are kept and put back too.
K.register("effect", "undo_moves", {
    schema = schema({
        { id = "limit", type = "int", default = -1, min = -1, by_level = true, label = "Moves that may be taken back (-1: any)", help = "How many moves may be taken back; -1: any number." },
        { id = "to", type = "choice", choices = { "move", "stage" }, default = "move", label = "Back a move, or back to the last stage", help = "move: each undo takes back one move; stage: it goes back to the last stage reached." },
        { id = "free", type = "selector", label = "Free parts kept too (a selector)",
            help = "Parts placed by their x and y rather than on a structure (blocks); their places and turns are put back too." },
    }),
    bind = function(p, spec)
        local s = SL(p)
        s.watch = true
        if spec.free ~= nil then s.free = spec.free end
        if spec.to == "stage" then s.want_start = true end
        listen(p, spec, function()
            if spec.limit >= 0 and s.undos >= spec.limit then return end
            local back
            if spec.to == "stage" then
                back = s.stage_snap or s.start
                if not back or back[2] == select(2, snapshot(p)) then return end
                back = { back[1], back[3] }
                s.history = {}
            else
                back = table.remove(s.history)
            end
            if not back then return end
            s.undos = s.undos + 1
            s.selected = nil
            restore(p, back[1], back[2])
            s.snap, s.key, s.locks = snapshot(p)
        end)
    end,
})

-- ── follow_pointer: a piece drawn along open cells ───────────────────────────
-- While a piece of `pieces` is held down, it steps into the cell under the pointer whenever that cell is beside its
-- own (one of the board's ways; across a wall never), empty and allowed, so that it follows the pointer through the
-- open cells as a metal piece follows a magnet. `needs` (item:ID, tool:KIND, or a part held) must be held for it to
-- move. Each step raises `move`.
K.register("effect", "follow_pointer", {
    schema = {
        { id = "pieces", type = "selector", default = "piece:*", label = "The pieces that follow", help = "The pieces that follow the pointer while held (a selector)." },
        { id = "grid", type = "text", default = "board", label = "The board (a structure's id)", help = "The board they move on." },
        { id = "needs", type = "text", label = "Needs held (item:ID, tool:KIND, or a part)",
            help = "What the player must hold for a piece to follow (a magnet in hand); none: nothing." },
        { id = "diagonal", type = "bool", default = false, label = "Diagonal steps too (square boards)", help = "On: on a square board they may step across a corner too." },
    },
    bind = function(p, spec)
        local s = SL(p)
        local gate = { needs = spec.needs }
        s.tickers[#s.tickers + 1] = function()
            local d = K.take_down and K.take_down(p)
            local ptr = p.pointer or {}
            if not d or not ptr.down or not K.matches(p, spec.pieces, d.id) then return end
            if K.take_gate and not K.take_gate(p, d.id, gate) then return end
            local at = K.where(p, d.id)
            local to = at and K.place_at(p, ptr.x, ptr.y)
            if not to or to == at then return end
            local info = K.place(p, to)
            if not info or info.structure ~= spec.grid then return end
            local beside = false
            for _, e in ipairs((K.place(p, at) or {}).adj or {}) do
                if e.to == to and not e.wall and (spec.diagonal or not e.diag) then beside = true end
            end
            if beside and K.can_put(p, d.id, to) then K.put(p, d.id, to) end
        end
    end,
})

-- ── piston: a line pushed from its end ─────────────────────────────────────────────
-- A press pushes from `start` (else the pressed part's `start` value) along `dir` (else its `dir` value): the first
-- piece met within `reach` places (0: any) moves one place on, with up to `chain` pieces ahead of it, if there is
-- room; a piece of a kind in `walls` or a locked one stops it. `slide`: the pushed pieces slide on until stopped.
K.register("effect", "piston", {
    schema = schema({
        { id = "start", type = "text", label = "The place it pushes from (unless the part says)", help = "The place the piston pushes from, when the part says none." },
        { id = "dir", type = "text", label = "The way it pushes (unless the part says)", help = "The way the piston pushes, when the part says none." },
        { id = "reach", type = "int", default = 0, min = 0, label = "Places it reaches (0: to the far end)", help = "How many places the piston reaches; 0: to the far end." },
        { id = "chain", type = "int", default = 8, min = 0, label = "Most pieces pushed ahead of the first", help = "The most pieces it pushes ahead of the first." },
        { id = "walls", type = "list", default = { "#" }, label = "Piece kinds that never move", help = "Kinds of piece that never move." },
        { id = "slide", type = "bool", default = false, label = "Pushed pieces slide on until stopped", help = "On: pushed pieces slide on until they are stopped." },
    }),
    bind = function(p, spec)
        local push = { of = "pieces", chain = spec.chain, walls = spec.walls }
        listen(p, spec, function(_, id, data)
            local start = data.start or (id and K.get(p, id, "start")) or spec.start
            if not start or not K.place(p, start) then return end
            local d = way_at(p, start, data.dir or (id and K.get(p, id, "dir")) or spec.dir)
            if not d then return end
            local at, n = start, 0
            while at do
                n = n + 1
                local top = K.top(p, at)
                if top then
                    if in_list(spec.walls, kind_of(p, top)) or locked(p, top) then return end
                    break
                end
                if spec.reach > 0 and n >= spec.reach then return end
                at = K.step(p, at, d)
            end
            if not at then return end
            local first = K.top(p, at)
            if not K.push(p, push, at, d) then return end
            if spec.slide then
                for _ = 1, 64 do
                    local here = K.where(p, first)
                    if not here or not K.push(p, push, here, d) then break end
                end
            end
        end)
    end,
})

-- ── goal: board_reads ─────────────────────────────────────────────────────────────
-- `rows`: text rows over the cells PREFIX:R:C ("?" any, `empty` (".") an empty cell; any other character: what is
-- there reads as it). `line`: one text over the places of `structure` in order. What a cell reads as is its top
-- piece's value `read` (default `value`), else its kind, else the cell's own value. `same = "cols"` or `"rows"`:
-- every line holds pieces that read the same.
local function reads(p, place, name)
    local top = K.top(p, place)
    if top then
        local v = K.get(p, top, name)
        if v == nil then v = K.get(p, top, "kind") end
        return v
    end
    return K.get(p, place, name)
end

K.register("goal", "board_reads", {
    schema = {
        { id = "rows", type = "grid", group = "goal", label = "The board wanted", help = "The board wanted, in text rows (one character a cell)." },
        { id = "line", type = "text", group = "goal", label = "Or: the places in order", help = "Or the places' values wanted in order, along the structure's places." },
        { id = "structure", type = "text", group = "goal", label = "Structure (for line)", help = "The structure whose places line is read along." },
        { id = "prefix", type = "text", default = "cell", group = "goal", label = "Cell ids", help = "What the board's cell ids begin with." },
        { id = "read", type = "text", default = "value", group = "goal", label = "Value read", help = "The value of each place that is read (else the kind of the piece in it)." },
        { id = "any", type = "text", default = "?", group = "goal", label = "Any character", help = "The character in rows that any cell matches." },
        { id = "empty", type = "text", default = ".", group = "goal", label = "Empty character", help = "The character in rows for an empty cell." },
        { id = "same", type = "choice", choices = { "none", "rows", "cols" }, default = "none", group = "goal", label = "Each line one kind", help = "rows or cols: each row (or column) must hold one kind, whichever it is; none: as rows say." },
    },
    check = function(p, spec)
        local name, any, empty = spec.read or "value", spec.any or "?", spec.empty or "."
        local n, total = 0, 0
        local function test(place, ch)
            if ch == any or ch == " " or not K.place(p, place) then return end
            total = total + 1
            local v = reads(p, place, name)
            if ch == empty then
                if v == nil then n = n + 1 end
            elseif v ~= nil and tostring(v) == ch then
                n = n + 1
            end
        end
        for r, row in ipairs(rows_of(spec.rows)) do
            for c = 1, #row do test(cell(spec.prefix, r, c), row:sub(c, c)) end
        end
        if type(spec.line) == "string" then
            local places = K.places(p, spec.structure)
            for i = 1, #spec.line do if places[i] then test(places[i], spec.line:sub(i, i)) end end
        end
        if spec.same == "rows" or spec.same == "cols" then
            local lines = {}
            for _, place in ipairs(K.places(p, spec.structure)) do
                local info = K.place(p, place)
                local key = spec.same == "rows" and info.row or info.col
                local v = key and reads(p, place, name)
                if v ~= nil then
                    local l = lines[key] or {}
                    l[#l + 1] = tostring(v)
                    lines[key] = l
                end
            end
            for _, l in pairs(lines) do
                total = total + 1
                local ok = true
                for i = 2, #l do if l[i] ~= l[1] then ok = false end end
                if ok then n = n + 1 end
            end
        end
        return total > 0 and n == total, total > 0 and n / total or 0
    end,
})

-- ── goal: pieces_left ──────────────────────────────────────────────────────────────
-- So many pieces left on the board (`count`, default 1), of `kinds` (none: any); with `at`, the last one there.
K.register("goal", "pieces_left", {
    schema = {
        { id = "count", type = "int", default = 1, min = 0, group = "goal", label = "Pieces left", help = "How many pieces must be left." },
        { id = "kinds", type = "list", group = "goal", label = "Of kinds (none: any)", help = "Only pieces of these kinds count; none: any." },
        { id = "pieces", type = "selector", group = "goal", label = "Of pieces (none: any)", help = "Only these pieces count (a selector); none: any." },
        { id = "at", type = "text", group = "goal", label = "The last one on (a place)", help = "The place the last piece must be on." },
        { id = "structure", type = "text", group = "goal", label = "Structure (none: all)", help = "The structure whose pieces are counted; none: all." },
    },
    check = function(p, spec)
        local want = spec.count or 1
        local n, last = 0, nil
        for _, e in ipairs(board_pieces(p, spec.structure)) do
            if (spec.kinds == nil or in_list(spec.kinds, kind_of(p, e[1])))
                and (spec.pieces == nil or K.matches(p, spec.pieces, e[1])) then
                n = n + 1
                last = e[2]
            end
        end
        local ok = n == want and (spec.at == nil or want ~= 1 or last == full_id({}, spec.at))
        return ok, n <= want and 1 or want / n
    end,
})

-- ── goals: stages_done, covers, passed, on_place ───────────────────────────────────
K.register("goal", "stages_done", {
    schema = {
        { id = "count", type = "int", default = 1, min = 1, group = "goal", label = "Stages to reach", help = "How many stages must be reached." },
    },
    check = function(p, spec)
        local s = p.kit.sliding
        local n, want = s and s.stage or 0, spec.count or 1
        return n >= want, math.min(1, n / want)
    end,
})

-- A part's box (where it lies now) covers the point `x`, `y`.
local function part_box(p, id)
    local part = p.by_id and p.by_id[id]
    if not part or not part.w then return nil end
    return K.get(p, id, "x") or part.x, K.get(p, id, "y") or part.y, part.w, part.h
end

K.register("goal", "covers", {
    schema = {
        { id = "part", type = "part", group = "goal", label = "The part", help = "The part that must cover the point." },
        { id = "x", type = "number", default = 0, group = "goal", label = "The point's x", help = "The point's x, in the scene's points." },
        { id = "y", type = "number", default = 0, group = "goal", label = "The point's y", help = "The point's y, in the scene's points." },
    },
    check = function(p, spec)
        local x, y, w, h = part_box(p, spec.part)
        local ok = x ~= nil and spec.x >= x and spec.y >= y and spec.x < x + w and spec.y < y + h
        return ok, ok and 1 or 0
    end,
})

-- ── slid: a move a slide ─────────────────────────────────────────────────────
-- In a puzzle whose `lose.moves_on` names `slid`, every piece moved by a player's one action (a slide over several
-- cells, a line pushed) raises one `slid` on the next frame, so that a move limit counts slides, not cells.
K.add_event("slid")

-- Every place of `symbols` ({ [place] = CH }) whose symbol is among `chars` (none: any) passed over.
K.register("goal", "passed", {
    schema = {
        { id = "symbols", type = "list", group = "goal", label = "Floor symbols: { [place] = CH }", help = "The floor symbols on the board: { [place] = CH }." },
        { id = "chars", type = "list", group = "goal", label = "Symbols that must all be passed over (none: all)", help = "The symbols that must all be passed over; none: every symbol." },
    },
    check = function(p, spec)
        local n, total = 0, 0
        for place, ch in pairs(type(spec.symbols) == "table" and spec.symbols or {}) do
            if spec.chars == nil or in_list(spec.chars, ch) then
                total = total + 1
                if K.get(p, place, "visited") == true then n = n + 1 end
            end
        end
        return total > 0 and n == total, total > 0 and n / total or 0
    end,
})

-- Pieces (of `pieces`) on any of `places`: at least `count` of them (default 1).
K.register("goal", "on_place", {
    schema = {
        { id = "pieces", type = "selector", default = "piece:me", group = "goal", label = "The pieces", help = "The pieces that must be on the places (a selector)." },
        { id = "places", type = "list", default = {}, group = "goal", label = "The places", help = "The places they must be on (a selector)." },
        { id = "count", type = "int", default = 1, min = 1, group = "goal", label = "How many must be there", help = "How many of the pieces must be there; none: all of them." },
    },
    check = function(p, spec)
        local n = 0
        for _, place in ipairs(as_list(spec.places)) do
            for _, x in ipairs(K.contents(p, place)) do
                if K.matches(p, spec.pieces, x) then n = n + 1 end
            end
        end
        local want = spec.count or 1
        return n >= want, math.min(1, n / want)
    end,
})

-- ── stages, lock_right, fall_wrong: boards wanted ───────────────────────────────────
-- The places a board wanted names a piece for: { place, CH } in reading order ("?", "." and spaces left out).
local function wanted(spec)
    local out = {}
    local any, empty = spec.any or "?", spec.empty or "."
    for r, row in ipairs(rows_of(spec.rows)) do
        for c = 1, #row do
            local ch = row:sub(c, c)
            if ch ~= any and ch ~= empty and ch ~= " " then out[#out + 1] = { cell(spec.prefix, r, c), ch } end
        end
    end
    return out
end

local function reads_as(p, piece, name)
    local v = K.get(p, piece, name or "value")
    if v == nil then v = K.get(p, piece, "kind") end
    return v
end

local BOARD_KEYS = {
    { id = "prefix", type = "text", default = "cell", label = "Cell ids", help = "What the board's cell ids begin with." },
    { id = "read", type = "text", default = "value", label = "Value read", help = "The value of each place that is read (else the kind of the piece in it)." },
    { id = "any", type = "text", default = "?", label = "Any character", help = "The character in the rows that any cell matches." },
    { id = "empty", type = "text", default = ".", label = "Empty character", help = "The character in the rows for an empty cell." },
}
local function board_schema(list, trigger)
    local out = {}
    for _, o in ipairs(trigger or {}) do out[#out + 1] = o end
    for _, o in ipairs(list) do out[#out + 1] = o end
    for _, o in ipairs(BOARD_KEYS) do out[#out + 1] = o end
    return out
end

-- stages: `stages` boards (each text rows, or { rows, lock }) reached in turn. As one is reached, the board is kept
-- (an undo with `to = "stage"` goes back to it), `show` (a part) takes the number reached as its value, `stage` is
-- raised, and with `lock` the pieces on the places that board names lock there.
K.register("effect", "stages", {
    schema = board_schema({
        { id = "stages", type = "list", default = {}, label = "Boards reached in turn: text rows, or { rows, lock }", help = "The boards reached in turn, each text rows or { rows, lock } (lock: the pieces that stay once it is reached)." },
        { id = "show", type = "part", default = "stage", label = "Part whose value is the stage reached", help = "A part whose value shows the stage reached." },
    }),
    bind = function(p, spec)
        local s = SL(p)
        s.want_start = true
        local list = {}
        for i, st in ipairs(as_list(spec.stages)) do
            local rows = type(st) == "table" and (st.rows or st.goal) or st
            local lock = type(st) == "table" and st.lock or false
            list[i] = { rows = rows, lock = lock,
                goal = { rows = rows, prefix = spec.prefix, read = spec.read, any = spec.any, empty = spec.empty } }
        end
        s.tickers[#s.tickers + 1] = function()
            local st = list[s.stage + 1]
            if not st or not K.goal_kinds.board_reads.check(p, st.goal) then return end
            s.stage = s.stage + 1
            if st.lock then
                for _, w in ipairs(wanted({ rows = st.rows, prefix = spec.prefix, any = spec.any, empty = spec.empty })) do
                    local top = K.top(p, w[1])
                    if top and not locked(p, top) then
                        K.set(p, top, "locked", true)
                        K.emit(p, "lock", top, { place = w[1] })
                    end
                end
            end
            s.stage_snap = keep_board(p)
            s.history = {}
            s.marks_shown = true
            if spec.show then K.set(p, spec.show, "value", s.stage) end
            K.emit(p, "stage", spec.show, { stage = s.stage })
        end
    end,
})

-- lock_right: a piece (of `pieces`) on a place where the board wanted (`rows`) names what it reads as locks there:
-- it shows correct, its value `locked` is true, and no take, tilt, ring or piston moves it again.
K.register("effect", "lock_right", {
    schema = board_schema({
        { id = "rows", type = "grid", label = "The board wanted", help = "The board wanted, in text rows: a piece on its right place locks there." },
        { id = "pieces", type = "selector", default = "piece:*", label = "Pieces that lock", help = "The pieces that may lock (a selector)." },
    }),
    bind = function(p, spec)
        local s = SL(p)
        s.marks_shown = true
        local want = wanted(spec)
        s.tickers[#s.tickers + 1] = function()
            for _, w in ipairs(want) do
                local top = K.top(p, w[1])
                if top and not locked(p, top) and K.matches(p, spec.pieces, top) and tostring(reads_as(p, top, spec.read)) == w[2] then
                    K.set(p, top, "locked", true)
                    K.emit(p, "lock", top, { place = w[1] })
                end
            end
        end
    end,
})

-- fall_wrong: a piece (of `pieces`) put on a place where the board wanted (`rows`) names another falls: back to its
-- own place (`to = "home"`), or off the board (`off`). Raises `fall`; with `wrong`, it counts a wrong try.
local FALL_TRIGGER = {
    { id = "on", type = "list", default = { "move" }, label = "When (events)", group = "Trigger",
        help = "The events after which a piece may fall (move by default)." },
    { id = "from", type = "selector", label = "Parts it hears (none: any)", group = "Trigger",
        help = "The parts whose events it hears (a selector); none: any part." },
}
K.register("effect", "fall_wrong", {
    schema = board_schema({
        { id = "rows", type = "grid", label = "The board wanted", help = "The board wanted, in text rows: a piece put on a wrong place falls." },
        { id = "pieces", type = "selector", default = "piece:*", label = "Pieces that fall", help = "The pieces that may fall (a selector)." },
        { id = "to", type = "choice", choices = { "home", "off" }, default = "home", label = "Where a piece falls to", help = "Where a fallen piece goes: home (where it began) or off the board." },
        { id = "wrong", type = "bool", default = false, label = "A fall counts a wrong try", help = "On: each fall counts as a wrong try." },
    }, FALL_TRIGGER),
    bind = function(p, spec)
        local want = {}
        for _, w in ipairs(wanted(spec)) do want[w[1]] = w[2] end
        listen(p, spec, function(_, id, data)
            local to = data.to
            if not (id and to and want[to] and K.where(p, id) == to and K.matches(p, spec.pieces, id)) then return end
            if tostring(reads_as(p, id, spec.read)) == want[to] then return end
            local home = K.home(p, id)
            if spec.to == "home" and home and home ~= to and #K.contents(p, home) == 0 then
                K.put(p, id, home, { force = true })
            else
                K.remove(p, id)
            end
            K.emit(p, "fall", id, { place = to })
            if spec.wrong then K.wrong(p) end
        end)
    end,
})

-- ── carry_block: a block lifted, turned and set down ──────────────────────────────
-- A click on a block of a kind in `carry` ("*": any) lifts it (shown selected); a click on it again turns it a
-- quarter where it lies (`turn`; else it is set down), if it fits; a click on a cell (`cells`:R:C) sets it down
-- with its top left there (`x`, `y`: cell 1:1's top left; `pitch` between cells; `margin` inside a cell), if it fits.
-- A block's value `turned` is true while it stands the other way. Turning raises `rotate`; setting down, `move`.
K.register("effect", "carry_block", {
    schema = schema({
        { id = "blocks", type = "selector", default = "block:*", label = "The blocks", help = "The blocks that may be lifted and turned (a selector)." },
        { id = "carry", type = "list", default = { "*" }, label = "Kinds that may be lifted (*: any)", help = "The kinds of block that may be lifted (* any)." },
        { id = "turn", type = "bool", default = true, label = "A lifted block clicked again turns", help = "On: a click on a lifted block turns it a quarter where it lies, if it fits." },
        { id = "cells", type = "text", default = "cell", label = "The board's cells (PREFIX:R:C)", help = "What the board's cell ids begin with (PREFIX:R:C)." },
        { id = "x", type = "number", default = 0, label = "Cell 1:1's left", help = "The left of cell 1:1, in points." },
        { id = "y", type = "number", default = 0, label = "Cell 1:1's top", help = "The top of cell 1:1, in points." },
        { id = "pitch", type = "number", default = 64, label = "From a cell to the next", help = "The distance from one cell to the next, in points." },
        { id = "margin", type = "number", default = 3, label = "A block's margin inside its cells", help = "How far inside its cells a block is drawn, in points." },
    }),
    bind = function(p, spec)
        local s = SL(p)
        s.turning = true
        listen(p, spec, function(_, id)
            if not id then return end
            if K.matches(p, spec.blocks, id) then
                local liftable = in_list(spec.carry, "*") or in_list(spec.carry, K.get(p, id, "kind"))
                if not liftable then
                    s.selected = nil
                elseif s.selected ~= id then
                    s.selected = id
                elseif spec.turn then
                    local x, y, w, h = part_box(p, id)
                    if x and K.slide_fits and K.slide_fits(p, id, { x, y, h, w }) then
                        local was = K.get(p, id, "turned") == true
                        K.set(p, id, "turned", not was)
                        K.emit(p, "rotate", id, { from = was and 90 or 0, to = was and 0 or 90 })
                    end
                else
                    s.selected = nil
                end
                return
            end
            local sel = s.selected
            local r, c = rc_of(id)
            if not sel or not r or id ~= cell(spec.cells, r, c) or not K.slide_to then return end
            local x, y = spec.x + (c - 1) * spec.pitch + spec.margin, spec.y + (r - 1) * spec.pitch + spec.margin
            if K.slide_to(p, sel, x, y) then s.selected = nil end
        end)
    end,
})

-- ── what the presets share ──────────────────────────────────────────────────
-- The board's top left: the layout's entry `board` ({ x, y }: the whole board moved, its goals and bounds with it),
-- else the options x and y, else the middle of the scene.
local function board_corner(o, w, h, room)
    local a = area()
    local placed = type(o.layout) == "table" and type(o.layout.board) == "table" and o.layout.board or {}
    return tonumber(placed.x) or o.x or math.floor((a.w - w) / 2),
        tonumber(placed.y) or o.y or (math.floor((a.h - h) / 2) + (room or 20))
end

-- Where the board lies: cell size, spacing, and its top left.
local function geometry(o, rows, cols, room)
    local cs = o.cell_size or 60
    local gap = o.spacing or 4
    local pitch = cs + gap
    local w, h = cols * pitch - gap, rows * pitch - gap
    local x0, y0 = board_corner(o, w, h, room)
    return { cs = cs, gap = gap, pitch = pitch, w = w, h = h, x = x0, y = y0, rows = rows, cols = cols,
        cx = function(c) return x0 + (c - 1) * pitch end, cy = function(r) return y0 + (r - 1) * pitch end }
end

-- A piece from a board's character: its kind and value are the character, its label too (unless `key` says
-- otherwise: { [CH] = { kind, label, color, picture, frame, looks, angle, w, h } }).
local function piece_spec(o, ch, id, at, color)
    local s = { id = id, kind = ch, value = ch, label = ch, at = at, color = color }
    local k = type(o.key) == "table" and o.key[ch]
    if type(k) == "table" then
        for f, v in pairs(k) do s[f] = v end
        if k.label == nil and (k.picture or k.frame) then s.label = nil end
    end
    if s.label == false then s.label = nil end
    return s
end

local function is_alnum(ch) return ch:match("^%w$") ~= nil end

-- The board's pieces: characters not in `skip` (a set), each `piece:CH` when it is a letter or digit found once,
-- else `piece:pN` (N counted in reading order).
local function board_pieces_of(o, rows, skip, prefix)
    local count = {}
    for _, row in ipairs(rows) do
        for c = 1, #row do
            local ch = row:sub(c, c)
            count[ch] = (count[ch] or 0) + 1
        end
    end
    local out, k = {}, 0
    for r, row in ipairs(rows) do
        for c = 1, #row do
            local ch = row:sub(c, c)
            if not skip[ch] then
                k = k + 1
                local id = (is_alnum(ch) and count[ch] == 1) and ("piece:" .. ch) or ("piece:p" .. k)
                out[#out + 1] = piece_spec(o, ch, id, cell(prefix, r, c))
            end
        end
    end
    return out
end

local function holes_of(rows, cols, hole)
    local out = {}
    for r = 1, #rows do
        for c = 1, cols do
            if char_at(rows, r, c) == hole then out[#out + 1] = r .. ":" .. c end
        end
    end
    return out
end

local function grid_of(g, holes, more)
    local s = { kind = "grid", id = "board", rows = g.rows, cols = g.cols, cell_size = g.cs, gap = g.gap, x = g.x, y = g.y,
        holes = holes }
    for k, v in pairs(more or {}) do s[k] = v end
    return s
end

local function button(id, label, x, y, w, h, more)
    local b = { id = id, label = label, x = math.floor(x), y = math.floor(y), w = w, h = h, look_kind = "button_face" }
    for k, v in pairs(more or {}) do b[k] = v end
    return b
end

-- Arrows round the board (tilt, push): arrow:up, arrow:down, arrow:left, arrow:right, each with its `dir` value;
-- `keys`: the keyboard's arrows press them.
local ARROW_LABELS = { up = "^", down = "v", left = "<", right = ">" }
local function arrows(g, prefix, keys, hold_ms)
    local s = 40
    local out = {}
    local spots = {
        up = { g.x + g.w / 2 - s / 2, g.y - s - 8 }, down = { g.x + g.w / 2 - s / 2, g.y + g.h + 8 },
        left = { g.x - s - 8, g.y + g.h / 2 - s / 2 }, right = { g.x + g.w + 8, g.y + g.h / 2 - s / 2 },
    }
    for _, d in ipairs(ORDER) do
        local takes = { "press" }
        if keys then takes[#takes + 1] = { take = "key", keys = { [d] = "press" }, hold_ms = hold_ms } end
        out[#out + 1] = button(prefix .. ":" .. d, ARROW_LABELS[d], spots[d][1], spots[d][2], s, s,
            { values = { dir = d }, takes = takes })
    end
    return out
end

-- A move limit counts a slide as one move (`slid`, in place of each piece's `move`), unless `count_moves` is "cell".
local function lose_of(o)
    local lose
    if (o.moves or 0) > 0 then
        lose = { moves = o.moves }
        if o.count_moves ~= "cell" then
            lose.moves_on = { "slid" }
            local counted = {}
            for _, f in ipairs(K.rules_schema and K.rules_schema.lose or {}) do
                if f.id == "moves_on" then counted = f.default end
            end
            for _, e in ipairs(counted) do
                if e ~= "move" then lose.moves_on[#lose.moves_on + 1] = e end
            end
        end
    end
    if (o.tries or 0) > 0 then
        lose = lose or {}
        lose.tries = o.tries
    end
    return lose
end

local function undo_parts(o, g, m, free)
    if (o.undo or 0) == 0 then return end
    m.parts[#m.parts + 1] = button("undo", o.undo_label, g.x + g.w - 90, g.y + g.h + 56, 90, 36, { takes = { "press" } })
    local fx = { kind = "undo_moves", from = "undo", limit = o.undo, free = free }
    if o.undo_to == "stage" then fx.to = "stage" end
    m.effects[#m.effects + 1] = fx
end

local SIZE = {
    { id = "cell_size", type = "int", default = 60, min = 8, group = "board", label = "Cell size" },
    { id = "spacing", type = "int", default = 4, min = 0, group = "board", label = "Space between cells" },
    { id = "x", type = "number", group = "board", label = "Board left (none: centered)" },
    { id = "y", type = "number", group = "board", label = "Board top (none: centered)" },
    { id = "key", type = "list", group = "board", label = "Characters' pieces: { CH = { kind, label, color, picture, frame } }" },
}
local LOSE = {
    { id = "moves", type = "int", default = 0, min = 0, by_level = true, group = "rules", label = "Moves allowed (0: any)" },
    { id = "count_moves", type = "choice", choices = { "slide", "cell" }, default = "slide", group = "rules", label = "A move is a slide, or each cell a piece passes",
        help = "slide: a piece sliding over several cells (or a line pushed) is one move; cell: every cell a piece moves counts." },
    { id = "tries", type = "int", default = 0, min = 0, by_level = true, group = "rules", label = "Wrong tries allowed (a fall that counts one; 0: any)" },
    { id = "undo", type = "int", default = 0, min = -1, by_level = true, group = "rules", label = "Moves that may be undone (-1: any; 0: no Undo)" },
    { id = "undo_label", type = "text", default = "Undo", group = "rules", label = "Undo's label" },
    { id = "undo_to", type = "choice", choices = { "move", "stage" }, default = "move", group = "rules", label = "Undo goes back a move, or back to the last stage reached" },
}
-- Floor symbols and doors, for a figure that walks or slides (push; slide's figure mode).
local FLOOR = {
    { id = "doors", type = "list", group = "floor", label = "Door characters: { [CH] = { open, opens_for, near, close_ms } } (a closed door stops the figure)",
        help = "open: open at the start. opens_for: { name = value or { values } }, the figure's values the door opens for (a name left out, or *, takes any); near: it opens only while the figure is on it or beside it; close_ms: it closes so long after that stops holding (0: at once)." },
    { id = "floor", type = "list", group = "floor", label = "Floor symbols: { [CH] = { on (pass, stop), stop, turn (left, right, back, a way), toggle, open, close (door characters), set, lose, once } }",
        help = "What a symbol does as the figure passes over it or stops on it; set = { name = value } gives the figure that value (a creature, a color), which doors with opens_for read." },
    { id = "figure_values", type = "list", group = "floor", label = "The figure's values at the start: { name = value }",
        help = "Values the figure carries (a creature, a color...), changed by floor symbols' set and read by doors' opens_for; shown by the figure's looks by value." },
    { id = "hold_ms", type = "int", default = 0, min = 0, group = "floor", label = "Held, an arrow or key moves again so often (ms; 0: once a press)",
        help = "With an arrow button held, or an arrow key held, the figure steps again every so long." },
    { id = "visit", type = "list", group = "floor", label = "Floor symbols the figure must pass over, every one (none: no such goal)" },
}
local function with(...)
    local out = {}
    for _, list in ipairs({ ... }) do
        for _, o in ipairs(list) do out[#out + 1] = o end
    end
    return out
end

-- Every option's help line: its own, else its label.
local function helped(schema)
    for _, o in ipairs(schema) do o.help = o.help or o.label end
    return schema
end

-- Floor and door characters are not pieces of the board.
local function floor_skip(o, skip)
    for _, t in ipairs({ o.floor, o.doors }) do
        if type(t) == "table" then for ch in pairs(t) do skip[tostring(ch)] = true end end
    end
end

-- The floor symbols' places ({ [place] = CH }, shown by their look in `key`, else teal) and the door pieces
-- (`door:N`, of the door's character).
local function floor_of(o, rows, m)
    local symbols, doors = nil, {}
    for r = 1, #rows do
        for c = 1, #rows[r] do
            local ch = rows[r]:sub(c, c)
            local place = cell(nil, r, c)
            if type(o.floor) == "table" and o.floor[ch] ~= nil then
                symbols = symbols or {}
                symbols[place] = ch
                local k = type(o.key) == "table" and type(o.key[ch]) == "table" and o.key[ch] or {}
                m.layout[place] = { label = k.label or ch, color = k.color or "teal" }
            elseif type(o.doors) == "table" and o.doors[ch] ~= nil then
                doors[#doors + 1] = piece_spec(o, ch, "door:" .. (#doors + 1), place, "brass")
            end
        end
    end
    return symbols, doors
end

local function floor_goal(o, symbols, goals)
    if type(o.visit) == "table" and #o.visit > 0 and symbols then
        goals[#goals + 1] = { kind = "passed", symbols = symbols, chars = o.visit }
    end
end

-- A hex board (rows 2, 4... shifted half a cell right): where it lies.
local function hex_geometry(o, rows, cols)
    local cs, gap = o.cell_size or 60, o.spacing or 4
    local sx, sy = cs + gap, cs * 0.75 + gap
    local w, h = cols * sx + cs / 2, (rows - 1) * sy + cs
    local x0, y0 = board_corner(o, w, h)
    return { cs = cs, gap = gap, pitch = sx, w = w, h = h, x = x0, y = y0, rows = rows, cols = cols, hex = true }
end

-- The six arrows round a hex board (arrow:nw, arrow:ne, arrow:w, arrow:e, arrow:sw, arrow:se, each with its `dir`
-- value); `keys`: Q, E, A, D, Z and C press them (and the left and right arrows, w and e).
local HEX_KEYS = { nw = { "q" }, ne = { "e" }, w = { "a", "left" }, e = { "d", "right" }, sw = { "z" }, se = { "c" } }
local function hex_arrows(g, prefix, keys, hold_ms)
    local s = 40
    local mx = g.x + g.w / 2
    local spots = { nw = { mx - s - 4, g.y - s - 8 }, ne = { mx + 4, g.y - s - 8 }, w = { g.x - s - 8, g.y + g.h / 2 - s / 2 },
        e = { g.x + g.w + 8, g.y + g.h / 2 - s / 2 }, sw = { mx - s - 4, g.y + g.h + 8 }, se = { mx + 4, g.y + g.h + 8 } }
    local out = {}
    for _, d in ipairs({ "nw", "ne", "w", "e", "sw", "se" }) do
        local takes = { "press" }
        if keys then
            local k = {}
            for _, name in ipairs(HEX_KEYS[d]) do k[name] = "press" end
            takes[#takes + 1] = { take = "key", keys = k, hold_ms = hold_ms }
        end
        out[#out + 1] = button(prefix .. ":" .. d, d:upper(), spots[d][1], spots[d][2], s, s, { values = { dir = d }, takes = takes })
    end
    return out
end

-- Pistons at the ends of lines: `piston_lines` ("row:R:left", "row:R:right", "col:C:top", "col:C:bottom"), else
-- every row's or column's two ends (`pistons`). Each is a part `piston:LINE` with its `start` and `dir` values.
local function piston_parts(o, g, R_, C_, m)
    local lines = {}
    if type(o.piston_lines) == "table" and #o.piston_lines > 0 then
        lines = o.piston_lines
    else
        if o.pistons == "rows" or o.pistons == "both" then
            for r = 1, R_ do lines[#lines + 1] = "row:" .. r .. ":left"; lines[#lines + 1] = "row:" .. r .. ":right" end
        end
        if o.pistons == "cols" or o.pistons == "both" then
            for c = 1, C_ do lines[#lines + 1] = "col:" .. c .. ":top"; lines[#lines + 1] = "col:" .. c .. ":bottom" end
        end
    end
    local s = math.min(40, g.cs)
    local made = 0
    for _, l in ipairs(lines) do
        local kind, n, side = tostring(l):match("^(%a+):(%d+):(%a+)$")
        n = tonumber(n)
        local start, dir, x, y, label
        if kind == "row" and n and n <= R_ then
            y = g.cy(n) + (g.cs - s) / 2
            if side == "left" then start, dir, x, label = cell(nil, n, 1), "right", g.x - s - 6, ">"
            elseif side == "right" then start, dir, x, label = cell(nil, n, C_), "left", g.x + g.w + 6, "<" end
        elseif kind == "col" and n and n <= C_ then
            x = g.cx(n) + (g.cs - s) / 2
            if side == "top" then start, dir, y, label = cell(nil, 1, n), "down", g.y - s - 6, "v"
            elseif side == "bottom" then start, dir, y, label = cell(nil, R_, n), "up", g.y + g.h + 6, "^" end
        end
        if start then
            made = made + 1
            m.parts[#m.parts + 1] = button("piston:" .. l, label, x, y, s, s, { values = { start = start, dir = dir }, takes = { "press" } })
        end
    end
    if made > 0 then
        m.effects[#m.effects + 1] = { kind = "piston", from = "piston:*", reach = o.piston_reach, chain = o.piston_chain,
            slide = o.piston_slide, walls = { "#" } }
    end
end

-- A take may not act on a locked piece.
local NOT_LOCKED = { none = { { part = "self", name = "locked", value = true } } }

-- ── slide ───────────────────────────────────────────────────────────────────
-- mode tiles: a sliding-tile board; a click (or a drag) moves a tile next to the gap into it; `line`: a tile in line
-- with the gap moves the tiles between too. ice: a dragged piece slides until a wall, an edge or another piece stops
-- it. tilt: arrows tip the board (every piece slides), pieces leave through exits. figure: one figure (`figure`)
-- moved by the arrows, the keys or a click beside it slides until stopped, over floor symbols and through doors.
-- place: pieces dragged to any empty cell. pushed: pieces move only by the pistons at the lines' ends. blocks:
-- blocks of cells (rush hour) slide along their length by dragging or clicking until `target` reaches `exit`; with
-- `carry`, blocks of those kinds are lifted, turned and set down. rings: tiles round overlapping rings; a ring's
-- buttons turn it one place. On every grid mode: `stages` (boards reached in turn), `lock` (a piece locks once on
-- its place in `goal`), `fall` (a piece put where `goal` wants another falls), `spin` (pieces turned by a click),
-- pistons, and `flow` (a path joined through the pieces).
local SLIDE_SCHEMA = with({
    { id = "mode", type = "choice", choices = { "tiles", "ice", "tilt", "figure", "place", "pushed", "blocks", "rings" }, default = "tiles", group = "slide", label = "Kind of slider" },
    { id = "board", type = "grid", default = { "123", "456", "78." }, by_level = true, group = "slide", label = "The board" },
    { id = "goal", type = "grid", by_level = true, group = "slide", label = "The board wanted (none: as given, with a shuffle)" },
    { id = "shuffle", type = "int", default = 0, min = 0, by_level = true, group = "slide", label = "Random moves at the start (tiles)" },
    { id = "line", type = "bool", default = false, group = "slide", label = "A whole line slides toward the gap (tiles)" },
    { id = "empty", type = "text", default = ".", group = "slide", label = "Empty cell character" },
    { id = "hole", type = "text", default = " ", group = "slide", label = "No cell character" },
    { id = "wall", type = "text", default = "#", group = "slide", label = "Wall character" },
    { id = "exit", type = "text", default = "O", group = "slide", label = "Exit character (tilt), or the exit cell R:C (blocks)" },
    { id = "out", type = "list", group = "slide", label = "Kinds that must leave (tilt; none: all, when there are exits)" },
    { id = "steps", type = "int", default = 0, min = 0, by_level = true, group = "slide", label = "Most places a tilt moves a piece (0: no limit)" },
    { id = "keys", type = "bool", default = true, group = "slide", label = "Keyboard arrows tilt (tilt) or move the figure (figure)" },
    { id = "target", type = "text", default = "A", group = "slide", label = "The block that must get out (blocks)" },
    { id = "rings", type = "list", group = "slide", label = "Rings: { cx, cy, r, count, start_angle } (rings)" },
    { id = "figure", type = "text", default = "@", group = "slide", label = "The figure's character (figure; its piece is piece:me)" },
    { id = "carry", type = "list", group = "blocks", label = "Blocks that may be lifted and set down elsewhere (their characters; * any) (blocks)" },
    { id = "carry_turn", type = "bool", default = true, group = "blocks", label = "A lifted block clicked again turns a quarter (blocks)" },
    { id = "stages", type = "list", by_level = true, group = "stages", label = "Boards reached in turn: text rows, or { rows, lock } (grid modes)" },
    { id = "lock", type = "choice", choices = { "none", "right" }, default = "none", group = "stages", label = "A piece on its place in the board wanted locks there" },
    { id = "fall", type = "choice", choices = { "none", "wrong", "loose" }, default = "none", group = "fall", label = "Pieces that fall: put where the board wanted has another (wrong), or with nothing under them (loose)" },
    { id = "fall_to", type = "choice", choices = { "home", "off" }, default = "home", group = "fall", label = "A wrong piece falls back to its place, or off the board" },
    { id = "fall_wrong", type = "bool", default = false, group = "fall", label = "A fall counts a wrong try" },
    { id = "spin", type = "list", group = "spin", label = "Pieces that turn a quarter (their characters; * any)" },
    { id = "spin_by", type = "choice", choices = { "click", "right_click" }, default = "click", group = "spin", label = "They turn by" },
    { id = "pistons", type = "choice", choices = { "none", "rows", "cols", "both" }, default = "none", group = "pistons", label = "Pistons at both ends of every row, column or both" },
    { id = "piston_lines", type = "list", group = "pistons", label = "Or pistons at these ends only: row:R:left, row:R:right, col:C:top, col:C:bottom" },
    { id = "piston_reach", type = "int", default = 0, min = 0, group = "pistons", label = "Places a piston reaches (0: the whole line)" },
    { id = "piston_chain", type = "int", default = 8, min = 0, group = "pistons", label = "Most pieces pushed ahead of the first" },
    { id = "piston_slide", type = "bool", default = false, group = "pistons", label = "Pushed pieces slide on until stopped" },
    { id = "walls", type = "grid", by_level = true, group = "board", label = "Walls between cells (pairs, R:C:side, or text rows as a grid's walls) (grid modes)",
        help = "Walls between two cells, as the grid structure's walls: nothing slides or steps across them; drawn as lines." },
    { id = "follow", type = "bool", default = false, group = "slide", label = "A held piece follows the pointer through open cells (tiles, ice)",
        help = "In place of sliding: a piece held down steps into the cell under the pointer when it is beside it, empty and not across a wall." },
    { id = "needs", type = "text", default = "", group = "slide", label = "Pieces move only while this is held (item:ID, tool:KIND, a part)",
        help = "A magnet in hand: the pieces move only while the player holds it (none: always)." },
    { id = "flow", type = "bool", default = false, group = "flow", label = "A path joined through the pieces' pipe kinds is wanted" },
    { id = "sources", type = "selector", group = "flow", label = "Where the path begins (flow)" },
    { id = "targets", type = "selector", group = "flow", label = "Where it must reach (flow)" },
}, FLOOR, SIZE, LOSE)

local function slide_rings(o, m)
    local cs = o.cell_size or 60
    local cells, cycles = {}, {}
    local function cell_near(x, y)
        for i, c in ipairs(cells) do
            if (c.x - x) ^ 2 + (c.y - y) ^ 2 <= (cs / 2) ^ 2 then return i end
        end
        cells[#cells + 1] = { x = math.floor(x + 0.5), y = math.floor(y + 0.5) }
        return #cells
    end
    for i, ring in ipairs(as_list(o.rings)) do
        local n = ring.count or 8
        local start = math.rad(ring.start_angle or -90)
        local cyc = {}
        for k = 0, n - 1 do
            local a = start + k * 2 * math.pi / n
            cyc[#cyc + 1] = "cell:" .. cell_near(ring.cx + ring.r * math.cos(a), ring.cy + ring.r * math.sin(a))
        end
        cycles[i] = cyc
        m.parts[#m.parts + 1] = button("ring:" .. i .. ":cw", ">", ring.cx + 2, ring.cy - 18, 36, 36, { takes = { "press" } })
        m.parts[#m.parts + 1] = button("ring:" .. i .. ":ccw", "<", ring.cx - 38, ring.cy - 18, 36, 36, { takes = { "press" } })
        m.effects[#m.effects + 1] = { kind = "cycle_places", from = "ring:" .. i .. ":cw", places = cyc, by = 1 }
        m.effects[#m.effects + 1] = { kind = "cycle_places", from = "ring:" .. i .. ":ccw", places = cyc, by = -1 }
    end
    local line = rows_of(o.board)[1] or ""
    local pieces = {}
    for i = 1, #cells do
        local ch = line:sub(i, i)
        if ch ~= "" and ch ~= o.empty then pieces[#pieces + 1] = piece_spec(o, ch, "piece:p" .. i, "cell:" .. i) end
    end
    m.structures = { { kind = "grid", id = "board", shape = "free", cell_size = cs, cells = cells, pieces = pieces } }
    local goal = rows_of(o.goal)[1]
    if goal then m.goals = { { kind = "board_reads", line = goal, structure = "board", empty = o.empty } } end
end

local function slide_blocks(o, m)
    local rows = rows_of(o.board)
    local R_, C_ = size_of(rows)
    local g = geometry(o, R_, C_)
    local margin = 3
    local carry = type(o.carry) == "table" and #o.carry > 0
    m.decor = {}
    for r = 1, R_ do
        for c = 1, C_ do
            if char_at(rows, r, c) ~= o.hole then
                if carry then
                    m.parts[#m.parts + 1] = { id = cell(nil, r, c), x = g.cx(c), y = g.cy(r), w = g.cs, h = g.cs, color = "night", takes = { "press" } }
                else
                    m.decor[#m.decor + 1] = { color = "night", x = g.cx(c), y = g.cy(r), w = g.cs, h = g.cs }
                end
            end
        end
    end
    local cells, order = {}, {}
    local walls = 0
    for r = 1, R_ do
        for c = 1, C_ do
            local ch = char_at(rows, r, c)
            if ch == o.wall then
                walls = walls + 1
                m.parts[#m.parts + 1] = { id = "wall:" .. walls, x = g.cx(c), y = g.cy(r), w = g.cs, h = g.cs, color = "ink" }
            elseif ch ~= o.empty and ch ~= o.hole then
                if not cells[ch] then
                    cells[ch] = {}
                    order[#order + 1] = ch
                end
                local l = cells[ch]
                l[#l + 1] = { r, c }
            end
        end
    end
    local bounds = { g.x, g.y, g.w, g.h }
    for _, ch in ipairs(order) do
        local l = cells[ch]
        local r1, c1, r2, c2 = l[1][1], l[1][2], l[1][1], l[1][2]
        for _, x in ipairs(l) do
            r1, c1, r2, c2 = math.min(r1, x[1]), math.min(c1, x[2]), math.max(r2, x[1]), math.max(c2, x[2])
        end
        local axis = (r1 == r2 and c1 ~= c2) and "x" or ((c1 == c2 and r1 ~= r2) and "y" or "xy")
        if (r2 - r1 + 1) * (c2 - c1 + 1) ~= #l then R.log("kit: slide: block " .. ch .. " is not a straight block") end
        local spec = piece_spec(o, ch, "block:" .. ch, nil, ch == o.target and "red" or "brass")
        spec.at, spec.kind = nil, nil
        spec.x, spec.y = g.cx(c1) + margin, g.cy(r1) + margin
        spec.w, spec.h = (c2 - c1 + 1) * g.pitch - g.gap - 2 * margin, (r2 - r1 + 1) * g.pitch - g.gap - 2 * margin
        spec.values = { kind = ch, len = math.max(r2 - r1, c2 - c1) + 1 }
        spec.value = nil
        spec.takes = { { take = "slide", axis = carry and "long" or axis, distance = "drag", step = g.pitch, bounds = bounds,
            blocks = "wall:*" } }
        if carry then
            spec.takes[1].click = false
            spec.takes[2] = "press"
        end
        m.parts[#m.parts + 1] = spec
        if ch == o.target then
            local er, ec = rc_of(o.exit)
            if carry then
                if axis == "y" then er, ec = er or R_, ec or c1 else er, ec = er or r1, ec or C_ end
                m.goals = { { kind = "covers", part = "block:" .. ch, x = g.cx(ec) + g.cs / 2, y = g.cy(er) + g.cs / 2 } }
            elseif axis == "y" then
                er = er or R_
                m.goals = { { kind = "values", parts = { ["block:" .. ch] = g.cy(er - (r2 - r1)) + margin }, name = "y" } }
            else
                er, ec = er or r1, ec or C_
                local want = { kind = "values", parts = { ["block:" .. ch] = g.cx(ec - (c2 - c1)) + margin }, name = "x" }
                m.goals = { want }
                if axis == "xy" then
                    m.goals[2] = { kind = "values", parts = { ["block:" .. ch] = g.cy(er) + margin }, name = "y" }
                end
            end
        end
    end
    if carry then
        m.effects[#m.effects + 1] = { kind = "carry_block", from = { "block:*", "cell:*" }, blocks = "block:*", carry = o.carry,
            turn = o.carry_turn, x = g.x, y = g.y, pitch = g.pitch, margin = margin }
    end
    undo_parts(o, g, m, "block:*")
end

-- The rows of the board wanted, with walls, holes and exits as "?" (any).
local function wanted_rows(o, goal)
    local out = {}
    for r, row in ipairs(goal) do
        local line = {}
        for c = 1, #row do
            local ch = row:sub(c, c)
            if ch == o.wall or ch == o.hole or (o.mode == "tilt" and ch == o.exit) then ch = "?" end
            line[c] = ch
        end
        out[r] = table.concat(line)
    end
    return out
end

local function has_stage_lock(o)
    for _, st in ipairs(as_list(o.stages)) do
        if type(st) == "table" and st.lock then return true end
    end
    return false
end

-- For the solver (slide's solve_state): what lies where on the board (each piece's place, turn, value and kind), the
-- parts' own values, the piece chosen, the stage reached, the floor symbols spent and the moves, tries and errors
-- counted; the boards before each move (kept for undo) left out.
local function slide_state(p)
    local out = {}
    for _, e in ipairs(board_pieces(p)) do
        local id = e[1]
        out[#out + 1] = table.concat({ tostring(id), tostring(e[2]), tostring(K.get(p, id, "angle")), tostring(K.get(p, id, "value")),
            tostring(K.get(p, id, "kind")) }, "/")
    end
    table.sort(out)
    -- (Every part's own values, and the moves, tries and errors counted so far.)
    local ids = {}
    for id in pairs(p.state.parts) do ids[#ids + 1] = tostring(id) end
    table.sort(ids)
    for _, id in ipairs(ids) do
        local ps = p.state.parts[id]
        local vals = {}
        for k, v in pairs(type(ps.values) == "table" and ps.values or {}) do
            if type(v) ~= "table" and type(v) ~= "function" then vals[#vals + 1] = tostring(k) .. "=" .. tostring(v) end
        end
        table.sort(vals)
        out[#out + 1] = id .. ":" .. table.concat(vals, ",") .. (ps.locked and "!" or "")
    end
    local r = p.kit.rules or {}
    local s = SL(p)
    local used = {}
    for k in pairs(s.used or {}) do used[#used + 1] = tostring(k) end
    table.sort(used)
    out[#out + 1] = table.concat({ tostring(s.selected), tostring(s.stage), table.concat(used, ","), tostring(r.moves), tostring(r.tries),
        tostring(r.errors), tostring(s.undos) }, "|")
    return table.concat(out, ";")
end

-- For the solver: with `follow_pointer`, each piece that follows drawn by the pointer to each cell it can reach (a
-- path through open cells, beside each other, across no wall), the pointer held down on the piece and moved from cell
-- middle to cell middle; first the item it needs taken in hand where it is carried and not held.
local function follow_moves(p)
    local out = {}
    for _, fx in ipairs(p.make and type(p.make.effects) == "table" and p.make.effects or {}) do
        if type(fx) == "table" and fx.kind == "follow_pointer" then
            local first = {}
            local item = type(fx.needs) == "string" and fx.needs:match("^item:(.+)$")
            if item and S.hand ~= item then
                for _, t in ipairs(R.targets or {}) do
                    if t.key == "item:" .. item then first[1] = "click item:" .. item end
                end
            end
            for _, id in ipairs(K.select(p, fx.pieces or "piece:*") or {}) do
                local at = K.where(p, id)
                if at and K.place(p, at) and K.solve_target(id) then
                    local prev, queue, head = { [at] = false }, { at }, 1
                    while queue[head] do
                        local c = queue[head]
                        head = head + 1
                        for _, e in ipairs((K.place(p, c) or {}).adj or {}) do
                            local to = e.to
                            if prev[to] == nil and not e.wall and (fx.diagonal or not e.diag) and K.can_put(p, id, to) then
                                local info = K.place(p, to)
                                if info and info.structure == (fx.grid or "board") then
                                    prev[to] = c
                                    queue[#queue + 1] = to
                                end
                            end
                        end
                    end
                    for _, cell in ipairs(queue) do
                        if cell ~= at then
                            local path = {}
                            local c = cell
                            while c and c ~= at do
                                table.insert(path, 1, c)
                                c = prev[c]
                            end
                            local mv = {}
                            for _, l in ipairs(first) do mv[#mv + 1] = l end
                            mv[#mv + 1] = "down puzzle:" .. id
                            for _, step in ipairs(path) do
                                local x, y = K.solve_place_middle(p, step)
                                if x then
                                    mv[#mv + 1] = string.format("move %d %d", x, y)
                                    mv[#mv + 1] = "wait 50"
                                end
                            end
                            mv[#mv + 1] = "up"
                            out[#out + 1] = mv
                        end
                    end
                end
            end
        end
    end
    return out
end

K.preset("slide", {
    solve_moves = function(p, targets)
        local out = K.solve_placing(p, targets, { drags = { "drag", "slide" }, click_pieces = true, click_places = true,
            more_places = { "cell:" } })
        for _, mv in ipairs(follow_moves(p)) do out[#out + 1] = mv end
        return out
    end,
    solve_state = slide_state,
    solve_replay = true,
    about = "Pieces on a board moved into the arrangement wanted: tiles slid into a gap, pieces slid until stopped, a board tipped, one figure slid over floor symbols and through doors, blocks slid out of the way (and lifted and turned), pieces placed or pushed by pistons, tiles turned round rings; with stages, locking, falling and turning pieces.",
    player = "Clicks or drags pieces (or presses arrows and pistons) until the board reads as wanted.",
    examples = { "a sliding tile picture", "blocks slid to free one that must get out", "a figure sliding on ice to the exit",
        "a box opened panel by panel, stage by stage", "a combination of tiles on a track that lock once right",
        "bridge pieces pushed by pistons and turned to make a crossing", "tiles turned round overlapping discs" },
    start = { title = "Sliding tiles", board = { "12", "3." }, shuffle = 6 },
    schema = helped(SLIDE_SCHEMA),
    expand = function(o)
        local m = { parts = {}, effects = {}, takes = {}, lose = lose_of(o) }
        if o.mode == "rings" then
            slide_rings(o, m)
            undo_parts(o, { x = 20, y = 380, w = 200, h = 0 }, m)
            return m
        end
        if o.mode == "blocks" then
            slide_blocks(o, m)
            return m
        end
        local rows = rows_of(o.board)
        local R_, C_ = size_of(rows)
        local g = geometry(o, R_, C_)
        local skip = { [o.empty] = true, [o.hole] = true, [o.wall] = true, [" "] = true }
        if o.mode == "tilt" then skip[o.exit] = true end
        floor_skip(o, skip)
        m.layout = {}
        local pieces = board_pieces_of(o, rows, skip)
        if o.mode == "figure" then
            for _, pc in ipairs(pieces) do
                if pc.value == o.figure then
                    pc.id = "piece:me"
                    break
                end
            end
        end
        local spinning = {}
        if type(o.spin) == "table" then
            for _, pc in ipairs(pieces) do
                if in_list(o.spin, "*") or in_list(o.spin, pc.value) then spinning[#spinning + 1] = pc.id end
            end
        end
        local symbols, doors = floor_of(o, rows, m)
        for _, d in ipairs(doors) do pieces[#pieces + 1] = d end
        local walls, exits = 0, {}
        for r = 1, R_ do
            for c = 1, C_ do
                local ch = char_at(rows, r, c)
                if ch == o.wall then
                    walls = walls + 1
                    pieces[#pieces + 1] = { id = "wall:" .. walls, kind = "#", at = cell(nil, r, c), color = "ink" }
                elseif ch == o.exit and o.mode == "tilt" then
                    exits[#exits + 1] = cell(nil, r, c)
                    m.layout[cell(nil, r, c)] = { color = "ink", label = "O" }
                end
            end
        end
        m.structures = { grid_of(g, holes_of(rows, C_, o.hole), { pieces = pieces, walls = o.walls }) }
        local stages = type(o.stages) == "table" and #o.stages > 0 and o.stages or nil
        local when = (o.lock ~= "none" or has_stage_lock(o)) and NOT_LOCKED or nil
        local needs = o.needs ~= "" and o.needs or nil
        if o.follow and (o.mode == "tiles" or o.mode == "ice") then
            m.takes[#m.takes + 1] = { take = "press", parts = "piece:*", when = when }
            m.effects[#m.effects + 1] = { kind = "follow_pointer", pieces = "piece:*", grid = "board", needs = needs }
            if o.mode == "tiles" and o.shuffle > 0 then m.effects[#m.effects + 1] = { kind = "slide_shuffle", moves = o.shuffle, grid = "board" } end
        elseif o.mode == "tiles" then
            m.takes[#m.takes + 1] = { take = "slide", parts = "piece:*", pushes = o.line, when = when, needs = needs }
            if o.shuffle > 0 then m.effects[#m.effects + 1] = { kind = "slide_shuffle", moves = o.shuffle, grid = "board" } end
        elseif o.mode == "ice" then
            m.takes[#m.takes + 1] = { take = "slide", parts = "piece:*", distance = "until_stopped", when = when, needs = needs }
        elseif o.mode == "place" then
            m.takes[#m.takes + 1] = { take = "drag", parts = "piece:*", snap_to = "places", ["return"] = "last", when = when, needs = needs }
        elseif o.mode == "figure" then
            for _, b in ipairs(arrows(g, "arrow", o.keys, o.hold_ms)) do m.parts[#m.parts + 1] = b end
            m.takes[#m.takes + 1] = { take = "press", parts = "cell:*" }
            m.effects[#m.effects + 1] = { kind = "walk_push", from = { "arrow:*", "cell:*" }, mover = "piece:me", chain = 0,
                walls = { "#" }, grid = "board", ice = true, symbols = symbols, floor = o.floor, doors = o.doors, hold_ms = o.hold_ms,
            figure_values = o.figure_values }
        elseif o.mode == "tilt" then
            for _, b in ipairs(arrows(g, "arrow", o.keys)) do m.parts[#m.parts + 1] = b end
            m.effects[#m.effects + 1] = { kind = "tilt", from = "arrow:*", grid = "board", exits = exits, steps = o.steps,
                exit_kinds = o.out }
        end
        if #spinning > 0 then m.takes[#m.takes + 1] = { take = "rotate", parts = spinning, by = o.spin_by, when = when } end
        piston_parts(o, g, R_, C_, m)
        local goal = o.goal and rows_of(o.goal)
        if goal == nil and o.mode == "tiles" and not stages then goal = rows end
        local goals = {}
        local want = goal and wanted_rows(o, goal)
        if want then goals[#goals + 1] = { kind = "board_reads", rows = want, empty = o.empty } end
        if o.mode == "tilt" and #exits > 0 and (o.out or not goal) then
            goals[#goals + 1] = { kind = "pieces_left", count = 0, kinds = o.out, pieces = "piece:*", structure = "board" }
        end
        local last = want or (stages and wanted_rows(o, rows_of(type(stages[#stages]) == "table" and (stages[#stages].rows or stages[#stages].goal) or stages[#stages])))
        if o.lock == "right" and last then
            m.effects[#m.effects + 1] = { kind = "lock_right", rows = last, empty = o.empty, pieces = "piece:*" }
        end
        if o.fall == "wrong" and last then
            m.effects[#m.effects + 1] = { kind = "fall_wrong", rows = last, empty = o.empty, pieces = "piece:*", to = o.fall_to,
                wrong = o.fall_wrong }
        elseif o.fall == "loose" then
            m.effects[#m.effects + 1] = { kind = "gravity", of = "pieces", grid = "board", fixed = { "#" } }
        end
        if stages then
            local list = {}
            for i, st in ipairs(stages) do
                if type(st) == "table" and (st.rows or st.goal) then
                    list[i] = { rows = wanted_rows(o, rows_of(st.rows or st.goal)), lock = st.lock }
                else
                    list[i] = wanted_rows(o, rows_of(st))
                end
            end
            m.parts[#m.parts + 1] = { id = "stage", x = g.x, y = g.y + g.h + 100, w = 80, h = 30, color = R.theme.raised, text_color = R.theme.text, show = "value", value = 0 }
            m.effects[#m.effects + 1] = { kind = "stages", stages = list, show = "stage", empty = o.empty }
            goals[#goals + 1] = { kind = "stages_done", count = #list }
        end
        if o.flow then
            m.effects[#m.effects + 1] = { kind = "flow", grid = "board", sources = o.sources, targets = o.targets }
            goals[#goals + 1] = { kind = "connected", sources = o.sources, targets = o.targets }
        end
        floor_goal(o, symbols, goals)
        if #goals > 0 then m.goals = goals end
        undo_parts(o, g, m)
        return m
    end,
})

-- ── push ────────────────────────────────────────────────────────────────────
-- A figure walks the board pushing boxes onto goals. The board in the usual signs: `#` wall, `@` the figure, `$` a
-- box, `.` a goal, `*` a box on a goal, `+` the figure on a goal, a space or `-` floor; `chaser` (none by default) a
-- chaser that steps toward the figure after each move. The figure moves by the arrows, the keyboard, or a click on
-- a place beside it. `shape = "hex"`: hexagons (rows 2, 4... shifted half a cell right), six ways and six arrows.
-- Floor symbols and doors as in slide's figure mode.
K.preset("push", {
    about = "A figure walks a board pushing boxes onto goals, on square cells or hexagons; it may slide on ice, race chasers that step toward it, pass doors opened by floor switches, and be steered by floor symbols.",
    player = "Moves the figure with the arrows, the keys or a click beside it, pushing boxes until every goal holds one.",
    examples = { "boxes pushed onto marks in a warehouse", "a figure sliding across an icy floor of hexagons",
        "an escape across ice before the guards catch up", "a maze of doors opened by stepping on switches" },
    start = { title = "Boxes", board = { "#######", "#@ $ .#", "#######" } },
    schema = helped(with({
        { id = "board", type = "grid", by_level = true, group = "push", label = "The board",
            default = { "#######", "#@ $ .#", "#######" } },
        { id = "shape", type = "choice", choices = { "square", "hex" }, default = "square", group = "push", label = "Cells: squares, or hexagons (rows 2, 4... shifted half a cell right)" },
        { id = "chain", type = "int", default = 1, min = 0, by_level = true, group = "push", label = "Most boxes pushed at once" },
        { id = "ice", type = "bool", default = false, group = "push", label = "The figure slides until stopped" },
        { id = "chaser", type = "text", default = "", group = "push", label = "Chaser character" },
        { id = "chase_steps", type = "int", default = 1, min = 0, by_level = true, group = "push", label = "Chasers' steps a move" },
        { id = "keys", type = "bool", default = true, group = "push", label = "Keyboard arrows move the figure (hexagons: Q, E, A, D, Z, C)" },
        { id = "goal_color", type = "text", default = "teal", group = "push", label = "Goal cells' color" },
        { id = "exit", type = "text", default = "", group = "push", label = "Exit character: the figure must reach an exit (none: no exits)" },
    }, FLOOR, SIZE, LOSE)),
    expand = function(o)
        local rows = rows_of(o.board)
        local R_, C_ = size_of(rows)
        local hex = o.shape == "hex"
        local g = hex and hex_geometry(o, R_, C_) or geometry(o, R_, C_)
        local m = { parts = {}, effects = {}, takes = {}, layout = {}, lose = lose_of(o) }
        local pieces, wanted, exits, goals_on = {}, {}, {}, 0
        local n = { wall = 0, box = 0, chaser = 0 }
        local function add(fam, kind, r, c, color, label)
            n[fam] = n[fam] + 1
            pieces[#pieces + 1] = { id = fam .. ":" .. n[fam], kind = kind, at = cell(nil, r, c), color = color, label = label }
        end
        for r = 1, R_ do
            local want = {}
            for c = 1, C_ do
                local ch = char_at(rows, r, c)
                local goal = ch == "." or ch == "*" or ch == "+"
                if ch == "#" then add("wall", "#", r, c, "ink")
                elseif ch == "$" or ch == "*" then add("box", "$", r, c, "wood")
                elseif ch == "@" or ch == "+" then
                    pieces[#pieces + 1] = { id = "piece:me", kind = "@", at = cell(nil, r, c), color = "red", label = "@" }
                elseif o.chaser ~= "" and ch == o.chaser then add("chaser", ch, r, c, "plum", ch) end
                if goal then
                    m.layout[cell(nil, r, c)] = { color = o.goal_color }
                    goals_on = goals_on + 1
                end
                if o.exit ~= "" and ch == o.exit then
                    exits[#exits + 1] = cell(nil, r, c)
                    m.layout[cell(nil, r, c)] = { color = "ink", label = ch }
                end
                want[c] = goal and "$" or "?"
            end
            wanted[r] = table.concat(want)
        end
        local symbols, doors = floor_of(o, rows, m)
        for _, d in ipairs(doors) do pieces[#pieces + 1] = d end
        m.structures = { grid_of(g, nil, { pieces = pieces, shape = hex and "hex" or nil }) }
        for _, b in ipairs(hex and hex_arrows(g, "arrow", o.keys, o.hold_ms) or arrows(g, "arrow", o.keys, o.hold_ms)) do m.parts[#m.parts + 1] = b end
        m.takes[#m.takes + 1] = { take = "press", parts = { "cell:*", "box:*" } }
        m.effects[#m.effects + 1] = { kind = "walk_push", from = { "arrow:*", "cell:*", "box:*" }, mover = "piece:me", chain = o.chain,
            walls = { "#" }, grid = "board", ice = o.ice, chasers = o.chaser ~= "" and "chaser:*" or nil,
            chase_steps = o.chase_steps, symbols = symbols, floor = o.floor, doors = o.doors, hold_ms = o.hold_ms,
            figure_values = o.figure_values }
        m.goals = {}
        if goals_on > 0 or #exits == 0 then m.goals[1] = { kind = "board_reads", rows = wanted, read = "kind" } end
        if #exits > 0 then m.goals[#m.goals + 1] = { kind = "on_place", pieces = "piece:me", places = exits } end
        floor_goal(o, symbols, m.goals)
        undo_parts(o, g, m)
        return m
    end,
})

-- ── pegs ────────────────────────────────────────────────────────────────────
-- Peg solitaire: `o` a peg, `.` an empty hole, a space no hole. A click on a peg, then on an empty hole two away
-- across a peg, jumps it. Solved when `left` pegs are left (the last on `at`, when given).
K.preset("pegs", {
    about = "Peg solitaire on any board: a peg jumps over another into an empty hole, and the one jumped is taken off.",
    player = "Clicks a peg, then an empty hole two away across another peg, until the pegs wanted are left.",
    examples = { "the classic cross-shaped peg board", "a triangle of pegs to one left", "tokens jumped across a carved board" },
    start = { title = "Pegs", board = { "oo." }, left = 1 },
    schema = helped(with({
        { id = "board", type = "grid", by_level = true, group = "pegs", label = "The board",
            default = { "  ooo  ", "  ooo  ", "ooooooo", "ooo.ooo", "ooooooo", "  ooo  ", "  ooo  " } },
        { id = "peg", type = "text", default = "o", group = "pegs", label = "Peg character" },
        { id = "empty", type = "text", default = ".", group = "pegs", label = "Empty hole character" },
        { id = "left", type = "int", default = 1, min = 0, by_level = true, group = "pegs", label = "Pegs to be left" },
        { id = "at", type = "text", group = "pegs", label = "The last peg's hole (R:C; none: any)" },
        { id = "diagonal", type = "bool", default = false, group = "pegs", label = "Jumps across corners too" },
        { id = "lines", type = "list", group = "pegs", label = "More lines: { from, over, to } (R:C)" },
        { id = "stuck", type = "choice", choices = { "none", "lose" }, default = "none", group = "pegs", label = "No jump left" },
    }, SIZE, LOSE)),
    expand = function(o)
        local rows = rows_of(o.board)
        local R_, C_ = size_of(rows)
        local g = geometry(o, R_, C_)
        local m = { parts = {}, effects = {}, takes = {}, lose = lose_of(o) }
        local pieces, holes = {}, {}
        for r = 1, R_ do
            for c = 1, C_ do
                local ch = char_at(rows, r, c)
                if ch == o.peg then
                    pieces[#pieces + 1] = { id = "peg:" .. (#pieces + 1), kind = "peg", at = cell(nil, r, c), color = "brass" }
                elseif ch ~= o.empty then
                    holes[#holes + 1] = r .. ":" .. c
                end
            end
        end
        m.structures = { grid_of(g, holes, { pieces = pieces, margin = math.floor(g.cs / 5) }) }
        m.takes[#m.takes + 1] = { take = "press", parts = { "peg:*", "cell:*" } }
        m.effects[#m.effects + 1] = { kind = "peg_jump", from = { "peg:*", "cell:*" }, pegs = "peg:*", grid = "board",
            diagonal = o.diagonal, lines = o.lines, stuck = o.stuck }
        m.goals = { { kind = "pieces_left", count = o.left, kinds = { "peg" }, at = o.at, structure = "board" } }
        undo_parts(o, g, m)
        return m
    end,
})

-- ── shift_rows and letter_strip ─────────────────────────────────────────────
-- A board whose rows, columns or both shift one place at a press of the arrows at their ends, wrapping round (or,
-- with `side`, through one spare place beside the board: the piece pushed off goes there, the spare comes in).
-- Goals: the board wanted (`goal`), each column (or row) of one kind (`same`), and with `flow`, a path joined from
-- `sources` to `targets` through the pieces' pipe kinds (16_kit_effects.lua's flow). letter_strip is the same over
-- letters, with `words` the rows (or columns, `spell`) must read, and `swap`: two letters change places within a
-- column (or row, or anywhere) instead of, or beside, shifting.
local SHIFT_SCHEMA = {
    { id = "board", type = "grid", by_level = true, group = "shift", label = "The board", default = { "ABC", "BCA", "CAB" } },
    { id = "goal", type = "grid", by_level = true, group = "shift", label = "The board wanted" },
    { id = "shift", type = "choice", choices = { "rows", "cols", "both", "none" }, default = "rows", group = "shift", label = "Lines that shift" },
    { id = "wrap", type = "bool", default = true, group = "shift", label = "Wraps round (else only into an empty end)" },
    { id = "side", type = "bool", default = false, group = "shift", label = "Through a spare place beside the board" },
    { id = "side_piece", type = "text", default = "", group = "shift", label = "The spare place's piece (a character)" },
    { id = "same", type = "choice", choices = { "none", "rows", "cols" }, default = "none", group = "shift", label = "Each line one kind" },
    { id = "flow", type = "bool", default = false, group = "shift", label = "A path joined through the pieces" },
    { id = "sources", type = "selector", group = "shift", label = "Where the path begins (flow)" },
    { id = "targets", type = "selector", group = "shift", label = "Where it must reach (flow)" },
    { id = "empty", type = "text", default = ".", group = "shift", label = "Empty cell character" },
    { id = "hole", type = "text", default = " ", group = "shift", label = "No cell character" },
}
local WORDS_SCHEMA = {
    { id = "words", type = "list", by_level = true, group = "words", label = "Words the lines must read (\"\": any)" },
    { id = "spell", type = "choice", choices = { "rows", "cols" }, default = "rows", group = "words", label = "Lines that spell" },
    { id = "swap", type = "choice", choices = { "none", "col", "row", "any" }, default = "none", group = "words", label = "Letters swap within" },
}

local function shifter(o)
    local rows = rows_of(o.board)
    local R_, C_ = size_of(rows)
    local g = geometry(o, R_, C_)
    local m = { parts = {}, effects = {}, takes = {}, lose = lose_of(o) }
    local skip = { [o.empty] = true, [o.hole] = true, [" "] = true }
    local pieces = board_pieces_of(o, rows, skip)
    local structures = { grid_of(g, holes_of(rows, C_, o.hole), { pieces = pieces }) }
    local side
    if o.side then
        side = "side:1"
        local sp = {}
        if o.side_piece ~= "" then sp[1] = piece_spec(o, o.side_piece, "piece:side", side) end
        structures[#structures + 1] = { kind = "slots", id = "side", prefix = "side", count = 1, w = g.cs, h = g.cs,
            x = g.x + g.w + 64, y = g.y, pieces = sp }
    end
    m.structures = structures
    local bs = math.min(40, g.cs)
    local function line(places, back_id, on_id, bx, by, ox, oy, lb, lo)
        if side then table.insert(places, 1, side) end
        m.parts[#m.parts + 1] = button(back_id, lb, bx, by, bs, bs, { takes = { "press" } })
        m.parts[#m.parts + 1] = button(on_id, lo, ox, oy, bs, bs, { takes = { "press" } })
        local wrap = o.wrap or side ~= nil
        m.effects[#m.effects + 1] = { kind = "cycle_places", from = back_id, places = places, by = -1, wrap = wrap }
        m.effects[#m.effects + 1] = { kind = "cycle_places", from = on_id, places = places, by = 1, wrap = wrap }
    end
    if o.shift == "rows" or o.shift == "both" then
        for r = 1, R_ do
            local places = {}
            for c = 1, C_ do if char_at(rows, r, c) ~= o.hole then places[#places + 1] = cell(nil, r, c) end end
            local y = g.cy(r) + (g.cs - bs) / 2
            line(places, "shift:row:" .. r .. ":left", "shift:row:" .. r .. ":right", g.x - bs - 6, y, g.x + g.w + 6, y, "<", ">")
        end
    end
    if o.shift == "cols" or o.shift == "both" then
        for c = 1, C_ do
            local places = {}
            for r = 1, R_ do if char_at(rows, r, c) ~= o.hole then places[#places + 1] = cell(nil, r, c) end end
            local x = g.cx(c) + (g.cs - bs) / 2
            line(places, "shift:col:" .. c .. ":up", "shift:col:" .. c .. ":down", x, g.y - bs - 6, x, g.y + g.h + 6, "^", "v")
        end
    end
    if o.swap and o.swap ~= "none" then
        m.takes[#m.takes + 1] = { take = "press", parts = { "piece:*", "cell:*" } }
        m.effects[#m.effects + 1] = { kind = "swap_places", from = { "piece:*", "cell:*" }, pieces = "piece:*", within = o.swap }
    end
    local goals = {}
    local goal = o.goal and rows_of(o.goal)
    if o.words then
        local words = as_list(o.words)
        goal = {}
        for r = 1, R_ do
            local row = {}
            for c = 1, C_ do
                local w, k = words[r], c
                if o.spell == "cols" then w, k = words[c], r end
                local ch = (type(w) == "string" and w ~= "") and w:sub(k, k) or "?"
                row[c] = ch ~= "" and ch or "?"
            end
            goal[r] = table.concat(row)
        end
    end
    if goal then goals[#goals + 1] = { kind = "board_reads", rows = goal, empty = o.empty, structure = "board" } end
    if o.same and o.same ~= "none" then goals[#goals + 1] = { kind = "board_reads", same = o.same, structure = "board" } end
    if o.flow then
        m.effects[#m.effects + 1] = { kind = "flow", grid = "board", sources = o.sources, targets = o.targets }
        goals[#goals + 1] = { kind = "connected", sources = o.sources, targets = o.targets }
    end
    if #goals > 0 then m.goals = goals end
    undo_parts(o, g, m)
    return m
end

K.preset("shift_rows", {
    about = "A board whose rows, columns or both shift one place at a press of the buttons at their ends, round and round or through a spare place, until it reads as wanted.",
    player = "Presses the arrows at the ends of the rows and columns.",
    examples = { "a lock of carved rows lined up into a picture", "colored tiles shifted until each column is one color",
        "pipe pieces shifted until water can flow through" },
    start = { title = "Shifting rows", board = { "ABC", "BCA", "CAB" }, same = "cols" },
    schema = helped(with(SHIFT_SCHEMA, SIZE, LOSE)),
    expand = shifter,
})

local STRIP_SCHEMA = with(SHIFT_SCHEMA, WORDS_SCHEMA, SIZE, LOSE)
for _, opt in ipairs(STRIP_SCHEMA) do
    if opt.id == "shift" or opt.id == "board" then
        local c = {}
        for k, v in pairs(opt) do c[k] = v end
        if opt.id == "shift" then c.default = "cols" else c.default = { "CAD", "AOT", "TGG" } end
        for i, x in ipairs(STRIP_SCHEMA) do if x == opt then STRIP_SCHEMA[i] = c end end
    end
end

K.preset("letter_strip", {
    about = "Letters on strips shifted (or swapped within a column or row) until the lines spell the words wanted.",
    player = "Shifts the columns or rows, or swaps two letters, until the words read.",
    examples = { "a drop quote", "a cylinder lock of letter rings", "rows of glyphs slid until a column spells a name" },
    start = { title = "Letter strips", words = { "CAT" } },
    schema = helped(STRIP_SCHEMA),
    expand = shifter,
})
end
