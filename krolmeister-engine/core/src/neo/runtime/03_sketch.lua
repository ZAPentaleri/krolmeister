-- Part of the Krolmeister Project (2019-2026).
-- ── sketches: scenes and items drawn by the engine itself ───────────────────────
-- A scene without a picture is drawn as a sketch: a plain backdrop in a palette color, its description as a
-- caption-styled block, and each click place as a flat shape of its kind (door, window, desk, person, item...) with
-- its label. An item without a picture is a flat icon of its kind with its name. The same drawing serves a maker as
-- a graybox while the game's pictures are not made yet.
R.sketch = {}

-- The shapes' own colors, where a place names none.
R.sketch.colors = {
    door = "wood", window = "sky", desk = "wood", table = "wood", counter = "wood", person = "rose", item = "gold",
    shelf = "wood", bookcase = "wood", chair = "wood", box = "sand", chest = "wood", safe = "steel", picture = "brass",
    painting = "brass", lamp = "yellow", plant = "moss", phone = "ink", computer = "steel", bed = "plum", sign = "paper",
    note = "paper", stairs = "stone", exit = "cream", panel = "steel", keypad = "steel", clock = "brass", cabinet = "wood",
    machine = "steel", water = "sea", car = "red", train = "brick", luggage = "brick", mailbag = "sand", crate = "sand",
}

function R.sketch.backdrop(a, color)
    local c = R.color(color or "slate")
    R.fill(a.x, a.y, a.w, a.h, c)
    -- (A floor: the lower part a little darker, and the line where it meets the wall.)
    local floorY = a.y + math.floor(a.h * 0.68)
    R.fill(a.x, floorY, a.w, a.y + a.h - floorY, R.shade(c, 0.78))
    R.line(a.x, floorY, a.x + a.w, floorY, 2, R.shade(c, 0.6))
end

-- The description, as a caption is shown, at the top of the scene's part; below the countdown while one shows there.
function R.sketch.description(text, a)
    if not text or text == "" then return end
    local w = a.w - 40
    local h = R.measure(text, w - 20, 15)
    h = math.max(h, 18)
    local top = a.y + 10
    if R.countdown_shown and R.countdown_shown() and not R.puzzle then top = a.y + 6 + R.countdown_h + 6 end
    R.ui.veil(a.x + 20, top, w, h + 14)
    R.text(text, a.x + 30, top + 7, w - 20, h, 15, R.theme.veil_text, -1, -1, false, true)
end

local function label_tag(label, cx, bottom, hovered)
    if not label or label == "" then return end
    local _, widest = R.measure(label, 400, 13, true)
    local w = math.min(math.floor((widest or 40) + 14), 220)
    local x = math.floor(cx - w / 2)
    R.ui.label(label, x, bottom - 20, w, 18, hovered)
end

-- A click place of a kind, in a box of the screen.
function R.sketch.shape(kind, x, y, w, h, color, label, hovered)
    kind = kind or "panel"
    local c = R.color(color or R.sketch.colors[kind] or "stone")
    local dark, light = R.shade(c, 0.6), R.shade(c, 1.25)
    local edge = hovered and R.theme.mark or R.shade(c, 0.45)
    local cx, cy = x + w / 2, y + h / 2
    if kind == "door" or kind == "exit" then
        R.fill(x, y, w, h, c)
        R.frame(x, y, w, h, 3, edge)
        R.frame(x + w * 0.15, y + h * 0.08, w * 0.7, h * 0.36, 1, dark)
        R.frame(x + w * 0.15, y + h * 0.5, w * 0.7, h * 0.4, 1, dark)
        R.ellipse(x + w * 0.82, cy, math.max(2, w * 0.06), math.max(2, w * 0.06), true, 1, "brass")
    elseif kind == "window" then
        R.fill(x, y, w, h, c)
        R.frame(x, y, w, h, 4, R.color("cream"))
        R.line(cx, y, cx, y + h, 3, R.color("cream"))
        R.line(x, cy, x + w, cy, 3, R.color("cream"))
        if hovered then R.frame(x - 2, y - 2, w + 4, h + 4, 2, edge) end
    elseif kind == "desk" or kind == "table" or kind == "counter" then
        local top = math.max(6, math.floor(h * 0.22))
        R.fill(x, y, w, top, light)
        R.fill(x + 4, y + top, math.max(4, w * 0.08), h - top, dark)
        R.fill(x + w - 4 - math.max(4, w * 0.08), y + top, math.max(4, w * 0.08), h - top, dark)
        if kind ~= "table" then R.fill(x + w * 0.12, y + top, w * 0.76, (h - top) * 0.55, c) end
        R.frame(x, y, w, top, 2, edge)
    elseif kind == "person" then
        local r = math.min(w, h) * 0.2
        R.poly({ x + w * 0.18, y + h, x + w * 0.3, y + h * 0.42, x + w * 0.7, y + h * 0.42, x + w * 0.82, y + h }, true, 1, c)
        R.ellipse(cx, y + h * 0.24, r, r, true, 1, R.color("cream"))
        R.ellipse(cx, y + h * 0.24, r, r, false, 2, edge)
        R.poly({ x + w * 0.18, y + h, x + w * 0.3, y + h * 0.42, x + w * 0.7, y + h * 0.42, x + w * 0.82, y + h }, false, 2, edge)
    elseif kind == "shelf" or kind == "bookcase" or kind == "cabinet" then
        R.fill(x, y, w, h, dark)
        R.frame(x, y, w, h, 3, edge)
        local rows = math.max(2, math.floor(h / 40))
        for i = 1, rows - 1 do R.line(x, y + h * i / rows, x + w, y + h * i / rows, 3, c) end
        if kind == "bookcase" then
            for i = 0, rows - 1 do
                local by = y + h * i / rows
                for k = 0, math.floor(w / 12) - 1 do
                    local tint = ({ "red", "blue", "green", "gold", "plum" })[(i * 7 + k) % 5 + 1]
                    R.fill(x + 6 + k * 12, by + 6, 8, h / rows - 8, R.shade(tint, 0.8))
                end
            end
        end
    elseif kind == "chair" then
        R.fill(x + w * 0.15, y, w * 0.12, h, dark)
        R.fill(x + w * 0.15, y + h * 0.5, w * 0.7, h * 0.14, c)
        R.fill(x + w * 0.73, y + h * 0.5, w * 0.12, h * 0.5, dark)
        R.fill(x + w * 0.15, y + h * 0.5, w * 0.12, h * 0.5, dark)
    elseif kind == "box" or kind == "chest" or kind == "crate" or kind == "luggage" or kind == "mailbag" then
        R.fill(x, y + h * 0.25, w, h * 0.75, c)
        R.fill(x, y, w, h * 0.28, light)
        R.frame(x, y, w, h, 2, edge)
        R.line(x, y + h * 0.28, x + w, y + h * 0.28, 2, dark)
        if kind == "chest" or kind == "luggage" then R.fill(cx - 5, y + h * 0.22, 10, 12, "brass") end
    elseif kind == "safe" or kind == "machine" or kind == "panel" or kind == "keypad" then
        R.fill(x, y, w, h, c)
        R.frame(x, y, w, h, 3, edge)
        if kind == "safe" then
            local r = math.min(w, h) * 0.18
            R.ellipse(cx, cy, r, r, true, 1, light)
            R.ellipse(cx, cy, r, r, false, 2, dark)
            R.line(cx, cy, cx, cy - r, 2, dark)
        elseif kind == "keypad" then
            for row = 0, 3 do
                for col = 0, 2 do
                    R.fill(x + w * (0.15 + col * 0.25), y + h * (0.12 + row * 0.21), w * 0.18, h * 0.15, light)
                end
            end
        else
            R.fill(x + w * 0.1, y + h * 0.1, w * 0.8, h * 0.3, dark)
        end
    elseif kind == "picture" or kind == "painting" then
        R.fill(x, y, w, h, c)
        R.fill(x + w * 0.1, y + h * 0.1, w * 0.8, h * 0.8, "sky")
        R.poly({ x + w * 0.1, y + h * 0.9, x + w * 0.4, y + h * 0.45, x + w * 0.6, y + h * 0.7, x + w * 0.9, y + h * 0.4, x + w * 0.9, y + h * 0.9 },
            true, 1, "moss")
        R.frame(x, y, w, h, 2, edge)
    elseif kind == "lamp" then
        R.poly({ x + w * 0.2, y + h * 0.4, x + w * 0.35, y, x + w * 0.65, y, x + w * 0.8, y + h * 0.4 }, true, 1, c)
        R.fill(cx - 2, y + h * 0.4, 4, h * 0.5, dark)
        R.fill(x + w * 0.25, y + h * 0.9, w * 0.5, h * 0.1, dark)
    elseif kind == "plant" then
        R.fill(x + w * 0.3, y + h * 0.65, w * 0.4, h * 0.35, "brick")
        R.ellipse(cx, y + h * 0.35, w * 0.45, h * 0.35, true, 1, c)
        R.ellipse(cx - w * 0.2, y + h * 0.45, w * 0.22, h * 0.2, true, 1, light)
    elseif kind == "phone" then
        R.fill(x, y + h * 0.4, w, h * 0.6, c)
        R.fill(x - w * 0.05, y + h * 0.15, w * 1.1, h * 0.22, c)
        R.ellipse(cx, y + h * 0.7, w * 0.2, h * 0.15, false, 2, "silver")
    elseif kind == "computer" then
        R.fill(x, y, w, h * 0.72, c)
        R.fill(x + w * 0.07, y + h * 0.07, w * 0.86, h * 0.56, { 40, 80, 60 })
        R.fill(cx - w * 0.08, y + h * 0.72, w * 0.16, h * 0.15, dark)
        R.fill(x + w * 0.2, y + h * 0.87, w * 0.6, h * 0.13, dark)
    elseif kind == "bed" then
        R.fill(x, y + h * 0.45, w, h * 0.4, c)
        R.fill(x, y + h * 0.3, w * 0.25, h * 0.2, "paper")
        R.fill(x, y, w * 0.06, h, dark)
        R.fill(x + w * 0.94, y + h * 0.3, w * 0.06, h * 0.7, dark)
    elseif kind == "sign" or kind == "note" then
        R.fill(x, y, w, h, c)
        R.frame(x, y, w, h, 2, edge)
        for i = 1, 3 do R.line(x + w * 0.15, y + h * i / 4.5, x + w * 0.85, y + h * i / 4.5, 2, { 120, 110, 100 }) end
    elseif kind == "stairs" then
        local steps = 5
        for i = 0, steps - 1 do
            R.fill(x + w * i / steps, y + h * i / steps, w - w * i / steps, h / steps, i % 2 == 0 and c or light)
        end
        R.frame(x, y, w, h, 2, edge)
    elseif kind == "clock" then
        local r = math.min(w, h) / 2
        R.ellipse(cx, cy, r, r, true, 1, "cream")
        R.ellipse(cx, cy, r, r, false, 3, c)
        R.line(cx, cy, cx, cy - r * 0.7, 2, "ink")
        R.line(cx, cy, cx + r * 0.5, cy, 2, "ink")
    elseif kind == "item" then
        R.ellipse(cx, cy, w / 2, h / 2, true, 1, c)
        R.ellipse(cx, cy, w / 2, h / 2, false, 2, edge)
    elseif kind == "water" then
        R.fill(x, y, w, h, c)
        for i = 1, 3 do R.line(x + w * 0.1, y + h * i / 4, x + w * 0.9, y + h * i / 4, 2, light) end
    else
        R.fill(x, y, w, h, R.color(c, 160))
        R.frame(x, y, w, h, 2, edge)
    end
    if hovered then R.frame(x - 3, y - 3, w + 6, h + 6, 1, { 255, 240, 170, 200 }) end
    label_tag(label, cx, y + h, hovered)
end

-- A click place given as a polygon, in the screen's points.
function R.sketch.polygon(points, color, label, hovered)
    local c = R.color(color or "stone")
    R.poly(points, true, 1, R.color(c, 170))
    R.poly(points, false, 2, hovered and R.theme.mark or R.shade(c, 0.5))
    local sx, sy, n, bottom = 0, 0, #points / 2, -1e9
    for i = 1, n do
        sx, sy = sx + points[i * 2 - 1], sy + points[i * 2]
        bottom = math.max(bottom, points[i * 2])
    end
    label_tag(label, sx / n, bottom, hovered)
end

-- An item's icon of a kind, in a square of the screen.
function R.sketch.icon(kind, x, y, size, color, name)
    kind = kind or "item"
    local c = R.color(color or "gold")
    local dark = R.shade(c, 0.55)
    local cx, cy, s = x + size / 2, y + size / 2, size
    if kind == "key" then
        R.ellipse(x + s * 0.3, cy, s * 0.16, s * 0.16, false, 4, c)
        R.fill(x + s * 0.44, cy - 3, s * 0.46, 6, c)
        R.fill(x + s * 0.74, cy, 5, s * 0.16, c)
        R.fill(x + s * 0.84, cy, 5, s * 0.12, c)
    elseif kind == "note" or kind == "letter" or kind == "paper" or kind == "ticket" then
        R.fill(x + s * 0.18, y + s * 0.12, s * 0.64, s * 0.76, kind == "ticket" and c or "paper")
        R.frame(x + s * 0.18, y + s * 0.12, s * 0.64, s * 0.76, 1, dark)
        for i = 1, 4 do R.line(x + s * 0.26, y + s * (0.12 + i * 0.14), x + s * 0.74, y + s * (0.12 + i * 0.14), 1, { 120, 110, 100 }) end
        if kind == "letter" then R.poly({ x + s * 0.18, y + s * 0.12, cx, y + s * 0.4, x + s * 0.82, y + s * 0.12 }, false, 1, dark) end
    elseif kind == "book" then
        R.fill(x + s * 0.2, y + s * 0.15, s * 0.6, s * 0.7, c)
        R.fill(x + s * 0.2, y + s * 0.15, s * 0.1, s * 0.7, dark)
        R.fill(x + s * 0.72, y + s * 0.18, s * 0.06, s * 0.64, "paper")
    elseif kind == "coin" or kind == "ring" then
        R.ellipse(cx, cy, s * 0.3, s * 0.3, kind == "coin", 4, c)
        if kind == "coin" then R.ellipse(cx, cy, s * 0.2, s * 0.2, false, 1, dark) end
    elseif kind == "card" or kind == "photo" then
        R.fill(x + s * 0.12, y + s * 0.25, s * 0.76, s * 0.5, kind == "photo" and "paper" or c)
        if kind == "photo" then R.fill(x + s * 0.18, y + s * 0.3, s * 0.64, s * 0.4, "sky") end
        R.frame(x + s * 0.12, y + s * 0.25, s * 0.76, s * 0.5, 1, dark)
    elseif kind == "phone" then
        R.fill(x + s * 0.32, y + s * 0.12, s * 0.36, s * 0.76, "ink")
        R.fill(x + s * 0.36, y + s * 0.2, s * 0.28, s * 0.52, "sky")
    elseif kind == "bottle" then
        R.fill(x + s * 0.44, y + s * 0.12, s * 0.12, s * 0.2, c)
        R.fill(x + s * 0.32, y + s * 0.32, s * 0.36, s * 0.56, c)
    elseif kind == "tool" then
        R.fill(x + s * 0.45, y + s * 0.3, s * 0.1, s * 0.6, "wood")
        R.fill(x + s * 0.25, y + s * 0.15, s * 0.5, s * 0.18, c)
    elseif kind == "box" then
        R.fill(x + s * 0.18, y + s * 0.3, s * 0.64, s * 0.5, c)
        R.frame(x + s * 0.18, y + s * 0.3, s * 0.64, s * 0.5, 2, dark)
    else
        R.ellipse(cx, cy, s * 0.34, s * 0.34, true, 1, c)
        R.ellipse(cx, cy, s * 0.34, s * 0.34, false, 2, dark)
        if name and name ~= "" then R.text(name:sub(1, 1):upper(), x, y, s, s, s * 0.4, "ink", 0, 0, true, false) end
    end
end

-- ── pictures: a part of one, warped, from a sprite sheet; and sketch only ─────────────────
-- Every picture the runtime draws goes through R.picture. With sketch only on (the manifest's `sketch_only`, or the
-- client's switch), no picture is drawn, and whatever has one falls back to its sketch.
function R.sketch_only() return R.manifest.sketch_only == true or host.sketch_only == true end

-- Sprite sheets by name (the manifest's `sprites`, and neo.sprite): `picture`, `frame_w`, `frame_h` (the frames in
-- rows, left to right, as many to a row as fit), `frames`, `ms` (each frame's time) and `loop` (false: stops on the
-- last). A sprite's name serves wherever a picture is named.
R.sprites = {}
if type(R.manifest.sprites) == "table" then
    for name, def in pairs(R.manifest.sprites) do R.sprites[name] = def end
end
function neo.sprite(name, def) R.sprites[name] = def end

-- The frame a sprite shows: frame n (from 1), or with none (or {ms = t}), the one at that time of its animation,
-- by default the time played.
function R.sprite_frame(sp, frame)
    local n = math.max(1, sp.frames or 1)
    if type(frame) == "number" then return math.max(1, math.min(n, math.floor(frame))) end
    local t = type(frame) == "table" and frame.ms or neo.playtime()
    local k = math.floor(t / math.max(1, sp.ms or 100))
    if sp.loop == false then return math.min(n, k + 1) end
    return k % n + 1
end

-- The part of a sprite's picture its frame takes: {x, y, w, h}; nil without the picture.
function R.sprite_part(sp, frame)
    local pw, ph = host.picture_size(sp.picture or "")
    if not pw then return nil end
    local fw, fh = sp.frame_w or pw, sp.frame_h or ph
    local per_row = math.max(1, math.floor(pw / fw))
    local i = R.sprite_frame(sp, frame) - 1
    return { (i % per_row) * fw, math.floor(i / per_row) * fh, fw, fh }
end

-- A picture's size (a sprite's: a frame's); nothing when it is missing.
function R.picture_size(name)
    local sp = R.sprites[name]
    if sp then
        local part = R.sprite_part(sp, 1)
        if part then return part[3], part[4] end
        return nil
    end
    return host.picture_size(name)
end

local function corner_list(x, y, w, h) return { x, y, x + w, y, x + w, y + h, x, y + h } end

-- Where a box's four corners (top left, top right, bottom right, bottom left) land under a warp: `sx`, `sy` (squash
-- or stretch each way), `skew = {x, y}` (degrees), `rotate` (degrees, clockwise), each about the box's middle or
-- `origin = {x, y}` (points from the box's top left); or `quad`, the four corners given (in points offset by ox, oy
-- to the screen's); then `flip` ("x", "y" or "xy") turns the picture over within them. Nil when nothing moves.
function R.warp_corners(x, y, w, h, o, ox, oy)
    if type(o) ~= "table" then return nil end
    local q
    if type(o.quad) == "table" and #o.quad >= 8 then
        q = {}
        for i = 1, 8 do q[i] = o.quad[i] + ((i % 2 == 1) and (ox or 0) or (oy or 0)) end
    elseif o.sx or o.sy or o.rotate or o.skew then
        q = corner_list(x, y, w, h)
        local cx, cy = x + w / 2, y + h / 2
        if type(o.origin) == "table" then cx, cy = x + (o.origin[1] or 0), y + (o.origin[2] or 0) end
        local kx = type(o.skew) == "table" and math.tan(math.rad(o.skew[1] or o.skew.x or 0)) or 0
        local ky = type(o.skew) == "table" and math.tan(math.rad(o.skew[2] or o.skew.y or 0)) or 0
        local turn = math.rad(o.rotate or 0)
        local c, s = math.cos(turn), math.sin(turn)
        for i = 1, 8, 2 do
            local dx, dy = (q[i] - cx) * (o.sx or 1), (q[i + 1] - cy) * (o.sy or 1)
            dx, dy = dx + kx * dy, dy + ky * dx
            q[i], q[i + 1] = cx + dx * c - dy * s, cy + dx * s + dy * c
        end
    elseif o.flip then
        q = corner_list(x, y, w, h)
    else
        return nil
    end
    local flip = o.flip
    if flip == "x" or flip == "xy" then q = { q[3], q[4], q[1], q[2], q[7], q[8], q[5], q[6] } end
    if flip == "y" or flip == "xy" then q = { q[7], q[8], q[5], q[6], q[3], q[4], q[1], q[2] } end
    return q
end

-- Draws a picture (or a sprite's frame) at x, y on the screen, fitted to w, h (its own size without them), with the
-- options `src = {x, y, w, h}` (a part of it), `frame` (a sprite's), a warp (R.warp_corners; `quad` in points offset
-- by ox, oy), `alpha` (0 to 1) or `opacity` (0 to 255), and `blend` (a blend mode). Gives whether it was drawn.
function R.picture(name, x, y, w, h, o, ox, oy)
    if type(name) ~= "string" or R.sketch_only() then return false end
    local sp = R.sprites[name]
    local file, part = name, type(o) == "table" and o.src or nil
    if sp then
        file = sp.picture
        part = R.sprite_part(sp, type(o) == "table" and o.frame or nil)
        if not part then return false end
    end
    local opacity = type(o) == "table" and (o.opacity or (o.alpha and math.floor(o.alpha * 255 + 0.5))) or nil
    local blend = type(o) == "table" and o.blend or nil
    if not part and (blend == nil or blend == "normal") and not R.warp_corners(0, 0, 1, 1, o) then
        return host.picture(file, x, y, w, h, opacity)
    end
    if not part then
        local pw, ph = host.picture_size(file)
        if not pw then return false end
        part = { 0, 0, pw, ph }
    end
    w, h = w or part[3], h or part[4]
    local corners = R.warp_corners(x, y, w, h, o, ox, oy) or corner_list(x, y, w, h)
    if opacity and opacity <= 0 then return true end
    return host.picture_quad(file, part[1], part[2], part[3], part[4], corners, opacity or 255, blend or "normal")
end
