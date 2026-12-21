-- Part of the Krolmeister Project (2019-2026).
-- ── the puzzle kit ──────────────────────────────────────────────────────────
-- A puzzle takes the scene's part until it is solved or left. Every kind takes:
--   title, prompt (a line under it), picture (a backdrop; else a plain one in `color`), on_solve, on_leave,
--   leave = false (no leaving until solved), solved_text (said once solved), hints (a list of steps the Hint button
--   gives while it is open).
-- Kinds (08_puzzle_kinds.lua): code (dials of symbols, or a keypad), order (pieces put in order), match (pairs
-- joined), sequence (buttons pressed in an order), and custom (the maker's own, in Lua).
-- Coordinates given to a puzzle are the scene's own points.
-- Settings by level and for the player's easier_puzzles option: a puzzle's `levels = { level_id = { setting = value,
-- ... } }` and `easier = { setting = value, ... }` replace its own settings as it opens (easier last); a `layout`
-- among them is joined with the puzzle's own part by part. Stock settings every kind takes: hint_at_once (its first
-- hint step said as it opens), skip_after (after so many wrong tries, a Skip button solves it, p.skipped set).
--
-- Parts: everything a puzzle draws is a part with an id (`dial:1`, `up:1`, `key:7`, `display`, `slot:3`, `left:2`,
-- `button:red`, `try`, `leave`, `title`...), a box in the scene's points and a look. The puzzle's `layout = { [id] =
-- {...} }` changes any part (its place, look, layer, states and behavior); `layout["key:*"]` changes every part whose
-- id begins "key:". `decor` adds parts drawn only, `spots` and `parts` parts that take clicks with the maker's own
-- action. A part's states (disabled, solved, wrong, pressed, lit, selected, correct, hover; else normal) each may
-- have a look of their own (`looks`); a part's `press` says how it stays down when clicked (momentary, release_ms,
-- sticky, latch); the puzzle's `on_solve_parts`, `on_wrong_parts` and `reset_after_ms` say what happens to its
-- parts as it is solved or tried wrong; `sounds` are played as parts change.
neo.puzzle = {}
R.puzzle = nil

-- A layout joined with another, part by part (the other's fields over the first's).
local function joined_layout(base, over)
    local out = {}
    for id, fields in pairs(type(base) == "table" and base or {}) do
        local f = {}
        for k, v in pairs(fields) do f[k] = v end
        out[id] = f
    end
    for id, fields in pairs(type(over) == "table" and over or {}) do
        local f = out[id] or {}
        for k, v in pairs(type(fields) == "table" and fields or {}) do f[k] = v end
        out[id] = f
    end
    return out
end

-- A puzzle's settings as they hold now: its own, then its level's, then its easier ones.
local function settled(def)
    local per = type(def.levels) == "table" and def.levels[neo.difficulty() or ""] or nil
    local easier = neo.option("easier_puzzles") and type(def.easier) == "table" and def.easier or nil
    if type(per) ~= "table" and not easier then return def end
    local out = {}
    for k, v in pairs(def) do out[k] = v end
    for _, t in ipairs({ type(per) == "table" and per or {}, easier or {} }) do
        for k, v in pairs(t) do
            if k == "layout" then out.layout = joined_layout(out.layout, v) else out[k] = v end
        end
    end
    return out
end

-- A part's own state as the puzzle goes: down (pressed), release_at, lit, lit_until, wrong_until, locked, disabled.
function R.part_state(p, id)
    local ps = p.state.parts[id]
    if not ps then
        ps = {}
        p.state.parts[id] = ps
    end
    return ps
end

-- A sound for a change of a part or of the puzzle: the part's own (`sounds = { press, release, wrong, solved }`),
-- else the puzzle's.
function R.puzzle_sound(p, which, part)
    local s = part and type(part.sounds) == "table" and part.sounds[which] or nil
    if not s and type(p.def.sounds) == "table" then s = p.def.sounds[which] end
    if s then neo.sound(s) end
end

-- What happens to every part as the puzzle is solved or tried wrong: "keep" (as they are), "release" (all up),
-- "lock" (none takes clicks any more), "light" (all lit), "flash" (all show their wrong look a moment).
function R.parts_outcome(p, what)
    if what == nil or what == "keep" then return end
    local ids = {}
    for id in pairs(p.by_id or {}) do ids[id] = true end
    for id in pairs(p.state.parts) do ids[id] = true end
    for id in pairs(ids) do
        local ps = R.part_state(p, id)
        if what == "release" then
            if not ps.locked then ps.down, ps.release_at = false, nil end
        elseif what == "lock" then
            ps.locked = true
        elseif what == "light" then
            ps.lit = true
        elseif what == "flash" then
            ps.wrong_until = p.clock + (p.def.flash_ms or 600)
        end
    end
end

local function open_puzzle(kind, def)
    S.hand = nil
    def = settled(def)
    local p = { kind = kind, def = def, state = { parts = {} }, level = neo.difficulty(), easier = neo.option("easier_puzzles") == true,
        pointer = { x = -1, y = -1, inside = false, down = false, pressed = false, released = false }, clock = 0, by_id = {} }
    -- (Solving: with `solved_ms`, the puzzle stays shown so long, its parts as on_solve_parts leaves them, first.)
    function p.solve()
        if R.puzzle ~= p or p.solving then return end
        p.solving = true
        R.parts_outcome(p, def.on_solve_parts)
        R.puzzle_sound(p, "solved", p.last_part)
        if (def.solved_ms or 0) > 0 then
            p.finish_at = p.clock + def.solved_ms
            return
        end
        p.finish()
    end
    function p.finish()
        if R.puzzle ~= p then return end
        R.puzzle = nil
        R.closed_while_held()
        R.log("puzzle solved: " .. (def.id or def.title or kind))
        if def.id then S.flags["solved." .. def.id] = true end
        if def.solved_text then neo.say("player", def.solved_text) end
        if def.on_solve then R.run(def.on_solve, p) end
    end
    function p.leave()
        if R.puzzle ~= p then return end
        R.puzzle = nil
        R.closed_while_held()
        if def.on_leave then R.run(def.on_leave, p) end
    end
    -- (A wrong try: said, unless quiet; the parts as on_wrong_parts says; reset after reset_after_ms, if given.)
    function p.wrong(text, quiet)
        p.state.mistakes = (p.state.mistakes or 0) + 1
        if not quiet then neo.say("player", text or def.wrong_text or R.say_text("wrong")) end
        R.parts_outcome(p, def.on_wrong_parts)
        R.puzzle_sound(p, "wrong", p.last_part)
        if def.reset_after_ms then p.reset_at = p.clock + def.reset_after_ms end
        if def.on_wrong then R.run(def.on_wrong, p) end
    end
    -- (A reset: every part not locked released and unlit; the kind's own state as it began.)
    function p.reset()
        for _, ps in pairs(p.state.parts) do
            if not ps.locked then ps.down, ps.release_at, ps.lit, ps.lit_until = false, nil, nil, nil end
        end
        if R.puzzle_kinds[kind].reset then R.puzzle_kinds[kind].reset(p) end
    end
    -- (Skipping: solved, as the player asked after enough wrong tries.)
    function p.skip()
        p.skipped = true
        p.solve()
    end
    -- (The maker's hands on parts: pressed down, released, lit for a time or until put out, locked, disabled.)
    function p.press(id) R.part_state(p, id).down = true end
    function p.release(id) R.part_state(p, id).down = false end
    function p.light(id, ms)
        local ps = R.part_state(p, id)
        if ms then ps.lit_until = p.clock + ms else ps.lit = true end
    end
    function p.unlight(id)
        local ps = R.part_state(p, id)
        ps.lit, ps.lit_until = nil, nil
    end
    function p.lock(id, on) R.part_state(p, id).locked = on ~= false end
    function p.disable(id, on) R.part_state(p, id).disabled = on ~= false end
    function p.is_down(id) return R.part_state(p, id).down == true end
    function p.part(id) return p.by_id[id] end
    R.puzzle = p
    if R.puzzle_kinds[kind].enter then R.puzzle_kinds[kind].enter(p) end
    if def.enter then R.run(def.enter, p) end
    if def.hint_at_once and type(def.hints) == "table" and #def.hints > 0 then
        local id = "puzzle:" .. (def.id or kind)
        S.hint_steps = S.hint_steps or {}
        S.hint_steps[id] = math.max(S.hint_steps[id] or 0, 1)
        neo.say(R.manifest.hint_voice or "narrator", R.value(def.hints[1]))
    end
    return p
end
R.open_puzzle = open_puzzle
function neo.puzzle.close()
    R.puzzle = nil
end

-- A puzzle closed while the pointer's button is held (a hold or a drag that solved it): the release that follows
-- goes nowhere, not to the scene under the pointer.
function R.closed_while_held()
    if R.input and R.input.down and not R.input.released then R.release_taken = true end
end
function neo.puzzle.open_now() return R.puzzle and (R.puzzle.def.id or R.puzzle.kind) or nil end

R.puzzle_kinds = {}
for _, kind in ipairs({ "code", "order", "match", "sequence", "custom" }) do
    neo.puzzle[kind] = function(def) return open_puzzle(kind, def or {}) end
end

-- Drawing for a puzzle, in the scene's own points (a custom puzzle's `draw` is handed this).
local function P(x, y) return R.area.x + x, R.area.y + y end
R.scene_point = P
neo.draw = {}
function neo.draw.fill(x, y, w, h, color) local sx, sy = P(x, y) R.fill(sx, sy, w, h, color) end
function neo.draw.frame(x, y, w, h, color, t) local sx, sy = P(x, y) R.frame(sx, sy, w, h, t or 2, color) end
function neo.draw.line(x1, y1, x2, y2, color, t)
    local a, b = P(x1, y1)
    local c, d = P(x2, y2)
    R.line(a, b, c, d, t or 2, color)
end
function neo.draw.circle(x, y, r, color, filled) local sx, sy = P(x, y) R.ellipse(sx, sy, r, r, filled ~= false, 2, color) end
function neo.draw.text(s, x, y, w, h, size, color, align, bold)
    local sx, sy = P(x, y)
    return R.text(s, sx, sy, w, h, size or R.theme.text_body, color or R.theme.scene_text, align or -1, -1, bold, true)
end
-- A polygon from a list of points {x1, y1, x2, y2, ...}: filled, unless filled is false (then its outline, t thick).
function neo.draw.poly(points, color, filled, t)
    local pts = {}
    for i = 1, #points, 2 do pts[i], pts[i + 1] = P(points[i], points[i + 1]) end
    R.poly(pts, filled ~= false, t or 2, color)
end
-- A picture (or a sprite's frame) with R.picture's options: src, frame, sx, sy, rotate, origin, skew, flip, quad (in
-- the scene's points), alpha, blend.
function neo.draw.picture(name, x, y, w, h, opts)
    local sx, sy = P(x, y)
    return R.picture(name, sx, sy, w, h, opts, R.area.x, R.area.y)
end
-- A sprite's frame: a number (from 1), or nil for the frame its animation shows now (or {ms = t}: at that time).
function neo.draw.sprite(name, frame, x, y, w, h, opts)
    local o = {}
    for k, v in pairs(type(opts) == "table" and opts or {}) do o[k] = v end
    o.frame = frame
    return neo.draw.picture(name, x, y, w, h, o)
end
function neo.draw.shape(kind, x, y, w, h, color, label) local sx, sy = P(x, y) R.sketch.shape(kind, sx, sy, w, h, color, label, false) end
function neo.draw.icon(kind, x, y, size, color) local sx, sy = P(x, y) R.sketch.icon(kind, sx, sy, size, color) end
-- A button that takes a click (key names it for tests): drawn, and `act` called when it is clicked.
function neo.draw.button(key, x, y, w, h, label, act)
    local sx, sy = P(x, y)
    R.panel_button("puzzle:" .. key, sx, sy, w, h, label, act)
    if R.puzzle then R.puzzle.marks[#R.puzzle.marks + 1] = { id = key, x = x, y = y, w = w, h = h } end
end
-- A place that takes a click, drawn by the maker: `act` called when it is clicked.
function neo.draw.spot(key, x, y, w, h, act, pointer)
    local sx, sy = P(x, y)
    R.target({ key = "puzzle:" .. key, x = sx, y = sy, w = w, h = h, pointer = pointer or "use", act = act })
    if R.puzzle then R.puzzle.marks[#R.puzzle.marks + 1] = { id = key, x = x, y = y, w = w, h = h } end
end

-- ── parts ───────────────────────────────────────────────────────────────────
-- The states a part's look is chosen by, the first that holds and has a look winning; none: its own look.
R.part_states = { "disabled", "solved", "wrong", "pressed", "lit", "selected", "correct", "hover" }
local LOOK_FIELDS = { "picture", "frame", "warp", "color", "shape", "label", "offset", "text_color", "size" }

-- Looks by state joined into a part, state by state; `pressed_look` is the pressed look and, unless given, the lit one.
local function add_looks(out, t)
    if type(t.looks) == "table" then
        local looks = {}
        for name, l in pairs(type(out.looks) == "table" and out.looks or {}) do looks[name] = l end
        for name, l in pairs(t.looks) do
            local joined = {}
            for k, v in pairs(type(looks[name]) == "table" and looks[name] or {}) do joined[k] = v end
            for k, v in pairs(type(l) == "table" and l or {}) do joined[k] = v end
            looks[name] = joined
        end
        out.looks = looks
    end
    if type(t.pressed_look) == "table" then
        local looks = {}
        for name, l in pairs(type(out.looks) == "table" and out.looks or {}) do looks[name] = l end
        looks.pressed = t.pressed_look
        if not (type(t.looks) == "table" and t.looks.lit) then looks.lit = t.pressed_look end
        out.looks = looks
    end
end

local function over(out, t)
    if type(t) ~= "table" then return end
    for k, v in pairs(t) do
        if k ~= "looks" and k ~= "pressed_look" then out[k] = v end
    end
    add_looks(out, t)
end

-- A part as it is drawn this frame: the kit's fields, then (for the kind's own parts, not the title, prompt, Leave
-- and Skip) the puzzle's defaults for its parts (`press`, `release_ms`, `sounds`, `looks`, `pressed_look`), then the
-- layout's for its family ("key:*"), for the ids it names in `also` (an order piece's look), and for its own id.
function R.resolve_part(p, raw)
    local def = p.def
    local out = {}
    for k, v in pairs(raw) do
        if k ~= "looks" and k ~= "pressed_look" then out[k] = v end
    end
    if not raw.ui then
        for _, k in ipairs({ "press", "release_ms", "sounds" }) do
            if out[k] == nil and def[k] ~= nil then out[k] = def[k] end
        end
        add_looks(out, { looks = def.looks, pressed_look = def.pressed_look })
    end
    add_looks(out, raw)
    local layout = p.layout or (type(def.layout) == "table" and def.layout) or {}
    local family = tostring(raw.id):match("^([^:]+):")
    if family then over(out, layout[family .. ":*"]) end
    for _, id in ipairs(raw.also or {}) do over(out, layout[id]) end
    over(out, layout[raw.id])
    return out
end

local function offset_xy(o)
    if type(o) ~= "table" then return 0, 0 end
    return o[1] or o.x or 0, o[2] or o.y or 0
end

-- A part's look now, and which of its states hold. A state's look's `offset` adds to the part's own (where it was
-- placed), so a pressed look that moves it a little moves it from where it stands.
function R.part_look(p, part)
    local ps = p.state.parts[part.id] or {}
    local key = "puzzle:" .. (part.key or part.id)
    local on = {
        disabled = part.disabled or ps.disabled,
        solved = p.solving,
        wrong = (ps.wrong_until or -1) > p.clock,
        pressed = ps.down or (p.held_key == key and R.input.down),
        lit = part.lit or ps.lit or (ps.lit_until or -1) > p.clock,
        selected = part.selected,
        correct = part.correct,
        hover = R.hovered_key == key,
    }
    local look = {}
    for _, k in ipairs(LOOK_FIELDS) do look[k] = part[k] end
    if type(part.looks) == "table" then
        for _, name in ipairs(R.part_states) do
            local l = part.looks[name]
            if on[name] and type(l) == "table" then
                for k, v in pairs(l) do look[k] = v end
                if type(l.offset) == "table" and type(part.offset) == "table" then
                    local ax, ay = offset_xy(part.offset)
                    local bx, by = offset_xy(l.offset)
                    look.offset = { ax + bx, ay + by }
                end
                look.state = name
                break
            end
        end
    end
    return look, on
end

-- A click on a part, as its `press` says: "momentary" (up again as the pointer lets go), "release_ms" (up after
-- release_ms), "sticky" (each click puts it down or up) or "latch" (down until the puzzle releases or resets it; a
-- click on it while down does nothing). Then the part's action, with whether it is down.
function R.press_part(p, part)
    if R.puzzle ~= p or p.solving then return end
    local ps = R.part_state(p, part.id)
    if ps.locked or ps.disabled then return end
    local press, was = part.press or "momentary", ps.down
    if press == "latch" then
        if ps.down then return end
        ps.down = true
    elseif press == "sticky" then
        ps.down = not ps.down
    elseif press == "release_ms" then
        ps.down, ps.release_at = true, p.clock + (part.release_ms or 300)
    end
    R.puzzle_sound(p, (press == "sticky" and was) and "release" or "press", part)
    p.last_part = part
    if part.act then R.run(part.act, p, part, ps.down == true) end
    if part.on_press then R.run(part.on_press, p, part, ps.down == true) end
end

-- Where a part's picture lands when its warp moves it: its quadrilateral in the scene's points, else nil.
local function part_corners(part, look)
    if not look.picture or type(look.warp) ~= "table" then return nil end
    return R.warp_corners(part.x, part.y, part.w, part.h, look.warp, 0, 0)
end

-- Draws a part and lists it as a target if it takes clicks. A look with a `picture` (or a sprite and `frame`) or a
-- `shape` is drawn as that, its label over it (unless `label = false`); else the kit's own drawing; else a fill in
-- its color. The kit's marks of its states (a frame round a picked piece) follow, unless a look of the maker's shows
-- the state or `marks = false`.
function R.draw_part(p, part)
    local look, on = R.part_look(p, part)
    local ox, oy = 0, 0
    if type(look.offset) == "table" then ox, oy = look.offset[1] or look.offset.x or 0, look.offset[2] or look.offset.y or 0 end
    local x, y, w, h = part.x + ox, part.y + oy, part.w, part.h
    local drawn = false
    if look.picture then
        local o = {}
        for k, v in pairs(type(look.warp) == "table" and look.warp or {}) do o[k] = v end
        if o.quad then
            local q = {}
            for i = 1, #o.quad do q[i] = o.quad[i] + ((i % 2 == 1) and ox or oy) end
            o.quad = q
        end
        o.frame = look.frame
        drawn = neo.draw.picture(look.picture, x, y, w, h, o)
        if not drawn and not look.shape then
            -- (A picture not drawn (sketch only, or missing): its sketch, where the picture would lie.)
            local q = R.warp_corners(x, y, w, h, o, 0, 0)
            local label = look.label ~= false and look.label or nil
            if q then
                local pts = {}
                for i = 1, 8, 2 do pts[i], pts[i + 1] = P(q[i], q[i + 1]) end
                R.sketch.polygon(pts, look.color or "stone", label and tostring(label), on.hover or on.pressed)
            else
                local sx, sy = P(x, y)
                R.sketch.shape("panel", sx, sy, w, h, look.color or "stone", label and tostring(label), on.hover or on.pressed)
            end
            if on.pressed or on.lit then
                local sx, sy = P(x, y)
                R.frame(sx, sy, w, h, R.theme.line_thick, R.theme.mark)
            end
            drawn = "sketch"
        end
    end
    if not drawn and look.shape then
        neo.draw.shape(look.shape, x, y, w, h, look.color, nil)
        drawn = true
    end
    if drawn == "sketch" then
        drawn = true
    elseif drawn then
        if look.label and look.label ~= "" then
            local sx, sy = P(x, y)
            R.text(look.label, sx, sy, w, h, look.size or R.theme.text_body, look.text_color or R.theme.scene_text, 0, 0, true, false)
        end
    elseif part.draw then
        part.draw(look, on, x, y, w, h)
    elseif look.color then
        neo.draw.fill(x, y, w, h, look.color)
        if look.label and look.label ~= "" then
            local sx, sy = P(x, y)
            -- (On a light fill with no text color of its own: dark ink.)
            local ink = look.text_color
            if ink == nil then
                local c = R.color(look.color) or {}
                ink = 0.299 * (c[1] or 0) + 0.587 * (c[2] or 0) + 0.114 * (c[3] or 0) > 115 and R.color("ink") or R.theme.scene_text
            end
            R.text(look.label, sx, sy, w, h, look.size or R.theme.text_body, ink, 0, 0, true, false)
        end
    end
    if type(part.marks) == "function" and not look.state then part.marks(look, on, x, y, w, h) end
    local ps = p.state.parts[part.id] or {}
    if part.act and not ps.locked and not on.disabled and not p.solving then
        local t = { key = "puzzle:" .. (part.key or part.id), pointer = part.pointer or "use", act = function() R.press_part(p, part) end }
        local poly = part.poly or part_corners(part, look)
        if poly then
            t.poly = {}
            for i = 1, #poly, 2 do t.poly[i], t.poly[i + 1] = P(poly[i], poly[i + 1]) end
        else
            t.x, t.y = P(part.x, part.y)
            t.w, t.h = part.w, part.h
        end
        R.target(t)
    end
    p.drawn[#p.drawn + 1] = { id = part.id, x = part.x, y = part.y, w = part.w, h = part.h, poly = part.poly or part_corners(part, look) }
end

-- A button's face for a part (Try, Leave, Clear...).
function R.button_part_face(look, on, x, y, w, h)
    local sx, sy = P(x, y)
    R.button_box(sx, sy, w, h, look.label or "", on.hover or on.pressed, on.disabled, look.size)
end

-- The maker's own parts (`parts`, `spots`: they take clicks, with `act(p, part, down)`) and decorations (`decor`:
-- drawn only; `over = true` above the kit's parts), each live while its `when(p)` holds.
local function maker_parts(p, list, prefix, clicked, under)
    local out = {}
    for i, d in ipairs(type(list) == "table" and list or {}) do
        local keep = type(d) == "table" and (d.when == nil or R.value(d.when, p))
        if keep and under ~= nil then keep = (d.over == true) ~= under end
        if keep then
            local t = {}
            for k, v in pairs(d) do t[k] = v end
            t.id = d.id or (prefix .. ":" .. i)
            t.x, t.y, t.w, t.h = d.x or (d.rect and d.rect[1]) or 0, d.y or (d.rect and d.rect[2]) or 0, d.w or (d.rect and d.rect[3]) or 0,
                d.h or (d.rect and d.rect[4]) or 0
            if not clicked then t.act = nil end
            t.when, t.over = nil, nil
            out[#out + 1] = t
        end
    end
    return out
end

-- Every part of the puzzle open, in drawing order, as drawn this frame.
function R.puzzle_parts(p)
    local def, a = p.def, R.area
    local raw = {}
    local function add_all(list) for _, t in ipairs(list) do raw[#raw + 1] = t end end
    if def.title then
        -- (The title keeps clear of the countdown's corner on both sides, so that it stays in the middle.)
        local m = R.countdown_shown() and (R.countdown_w + 20) or 0
        raw[#raw + 1] = { id = "title", ui = true, first = true, x = m, y = 12, w = a.w - 2 * m, h = 30, label = def.title,
            draw = function(look, on, x, y, w, h)
                local sx, sy = P(x, y)
                R.text(look.label, sx, sy, w, h, look.size or R.theme.text_title + 2, look.text_color or R.theme.scene_title, 0, -1, true, false)
            end }
    end
    if def.prompt then
        raw[#raw + 1] = { id = "prompt", ui = true, first = true, x = 40, y = 42, w = a.w - 80, h = 40, label = def.prompt,
            draw = function(look, on, x, y, w, h)
                local sx, sy = P(x, y)
                R.text(look.label, sx, sy, w, h, look.size or R.theme.text_reply, look.text_color or R.theme.scene_text, 0, -1, false, true)
            end }
    end
    add_all(maker_parts(p, def.decor, "decor", false, true))
    local kind = R.puzzle_kinds[p.kind]
    if kind.parts then add_all(kind.parts(p)) end
    add_all(maker_parts(p, def.spots, "spot", true))
    if not (p.kit and p.kit.parts_taken) then add_all(maker_parts(p, def.parts, "part", true)) end
    add_all(maker_parts(p, def.decor, "decor", false, false))
    if def.skip_after and (p.state.mistakes or 0) >= def.skip_after then
        raw[#raw + 1] = { id = "skip", ui = true, x = 10, y = a.h - 42, w = 96, h = 32, label = R.say_text("skip"), draw = R.button_part_face,
            act = function() p.skip() end }
    end
    if def.leave ~= false then
        raw[#raw + 1] = { id = "leave", ui = true, x = a.w - 106, y = a.h - 42, w = 96, h = 32, label = R.say_text("leave"),
            draw = R.button_part_face, act = function() p.leave() end }
    end
    local out, by = {}, {}
    for _, r in ipairs(raw) do
        local part = R.resolve_part(p, r)
        if not part.hidden then out[#out + 1] = part end
        by[part.id] = part
    end
    p.by_id = by
    return out
end

-- Draws the puzzle open as its stack of layers (`backdrop`, `parts`, and its own `layers`); a part goes on the layer
-- its `layer` names, else on `parts`.
function R.draw_puzzle()
    local p = R.puzzle
    if not p then return end
    local a = R.area
    R.blocker("puzzle", a.x, a.y, a.w, a.h)
    local kind = R.puzzle_kinds[p.kind]
    local parts = R.puzzle_parts(p)
    p.drawn, p.marks = {}, {}
    local owner = "puzzle:" .. (p.def.id or p.kind)
    for _, L in ipairs(R.layer_stack(p.def.layers, { "backdrop", "parts" })) do
        R.draw_layer(owner, L, function(layer)
            if layer.id == "backdrop" then
                local pic = R.value(p.def.picture)
                if not (pic and R.picture(pic, a.x, a.y, a.w, a.h)) then R.fill(a.x, a.y, a.w, a.h, p.def.color or R.theme.ground) end
            end
            R.layer_own(layer)
            local here = layer.id
            for _, part in ipairs(parts) do
                if part.first and (part.layer or "parts") == here then R.draw_part(p, part) end
            end
            if here == "parts" and kind.under then kind.under(p, p.by_id) end
            for _, part in ipairs(parts) do
                if not part.first and (part.layer or "parts") == here and R.puzzle == p then R.draw_part(p, part) end
            end
        end)
    end
    -- (A graybox: every part and spot outlined, with its id.)
    if R.graybox() then
        local function outline(m)
            local color = R.theme.graybox
            if m.poly then
                local pts = {}
                for i = 1, #m.poly, 2 do pts[i], pts[i + 1] = P(m.poly[i], m.poly[i + 1]) end
                R.poly(pts, false, 1, color)
            else
                local sx, sy = P(m.x, m.y)
                R.frame(sx, sy, m.w, m.h, 1, color)
            end
            local sx, sy = P(m.x, m.y)
            local _, widest = R.measure(m.id, 300, 11)
            R.fill(sx + 1, sy + 1, math.floor((widest or 30) + 6), 14, R.theme.veil)
            R.text(m.id, sx + 4, sy + 1, 300, 14, 11, color, -1, -1, false, false)
        end
        for _, m in ipairs(p.drawn) do outline(m) end
        for _, m in ipairs(p.marks) do outline(m) end
    end
end

-- The puzzle's own time goes on (parts released after release_ms, a reset, a solved puzzle closing after
-- solved_ms); its kind's tick waits while a caption shows, unless it says `tick_during_captions = true`.
function R.advance_puzzle(ms)
    local p = R.puzzle
    if not p then return end
    p.clock = p.clock + ms
    for id, ps in pairs(p.state.parts) do
        if ps.release_at and ps.release_at <= p.clock then
            ps.release_at = nil
            if ps.down and not ps.locked then
                ps.down = false
                R.puzzle_sound(p, "release", p.by_id[id])
            end
        end
    end
    if p.reset_at and p.reset_at <= p.clock then
        p.reset_at = nil
        p.reset()
    end
    if p.finish_at then
        if p.finish_at <= p.clock then
            p.finish_at = nil
            p.finish()
        end
        return
    end
    if R.puzzle_kinds[p.kind].tick and (not R.caption or p.def.tick_during_captions) then R.puzzle_kinds[p.kind].tick(p, ms) end
end

-- The pointer as a puzzle sees it, in the scene's own points (p.pointer): x, y, inside (over the scene's part),
-- down (the button held), pressed and released (this frame), and while held, from_x and from_y (where it was
-- pressed) for dragging. The part pressed on is held down (a momentary part shows pressed) while the button is.
function R.update_puzzle_pointer(input)
    local p = R.puzzle
    if not p then return end
    local a = R.area
    local x, y = (input.x or -1) - a.x, (input.y or -1) - a.y
    local was = p.pointer or {}
    local now = { x = x, y = y, inside = x >= 0 and y >= 0 and x < a.w and y < a.h,
        down = input.down and true or false, pressed = input.pressed and true or false, released = input.released and true or false }
    if now.pressed then
        now.from_x, now.from_y = x, y
        local t = R.target_at(input.x, input.y)
        p.held_key = t and t.key or nil
    elseif now.down or now.released then
        now.from_x, now.from_y = was.from_x, was.from_y
    end
    if not now.down and not now.pressed then p.held_key = nil end
    p.pointer = now
end
