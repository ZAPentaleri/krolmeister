-- Part of the Krolmeister Project (2019-2026).
-- ── panoramas and 3D models ─────────────────────────────────────────────────────
-- A scene's `panorama` makes it a view that turns all round (docs/spec/neo-package-format.md, "Panoramas"): a
-- picture that is a sphere's (equirectangular), a cylinder's strip or a cube's six faces, turned by dragging, by the
-- edges, by the keys and by the wheel's zoom, within its limits on pitch, yaw and field of view. Its click places
-- stand in the world by direction (`at` = { yaw, pitch, w, h } in degrees, or `dirs` = a polygon of yaw, pitch
-- pairs) and are drawn and clicked as the view projects them; a facing's rectangles and polygons stand where that
-- facing looks; the scene's own rectangles stay on the screen. A layer with `at` or `dirs` is laid on the sphere,
-- other layers over the screen, each with its opacity, blend, offset and warp. A scene's facings are directions in
-- it (`yaw`, `pitch`): turning to one is a turn of the view, and the facing now is the one nearest the view.
--
-- A model (`model` on a scene, an item's `inspect`, a puzzle part) is a 3D model in the game's files (OBJ with MTL
-- and PNG, glTF 2.0, GLB), drawn by the engine, turned by dragging and the keys, zoomed by the wheel; its `regions`
-- are click places on it (a part of the mesh, or a point and a radius on it, seen only from where they face), and
-- its `parts` can be hidden until shown. The kit's preset `turn_model` is a model to be turned to the right angle.
do
local P = {}
R.pano = P

local function wrap(a) return (a + 180) % 360 - 180 end
local function clamp(v, lo, hi) if v < lo then return lo elseif v > hi then return hi end return v end
local function num(v, d) return tonumber(v) or d end

-- ── the camera (the engine's panoramas.cpp sees the same) ─────────────────────
-- A view: { yaw, pitch, fov, x, y, w, h }. Directions are yaw (degrees, more to the right) and pitch (more upward).
local function camera(v)
    local cp, sp = math.cos(math.rad(v.pitch)), math.sin(math.rad(v.pitch))
    local ct, st = math.cos(math.rad(v.yaw)), math.sin(math.rad(v.yaw))
    return { cx = v.x + v.w / 2, cy = v.y + v.h / 2, f = (v.w / 2) / math.tan(math.rad(clamp(v.fov, 1, 170)) / 2),
        m = { ct, -st * sp, st * cp, 0, cp, sp, -st, -ct * sp, ct * cp } }
end
P.camera = camera

local function direction(yaw, pitch)
    local cp = math.cos(math.rad(pitch))
    return math.sin(math.rad(yaw)) * cp, math.sin(math.rad(pitch)), math.cos(math.rad(yaw)) * cp
end

-- A direction in the camera's own terms: across, up, ahead.
local function in_camera(c, yaw, pitch)
    local dx, dy, dz = direction(yaw, pitch)
    local m = c.m
    return m[1] * dx + m[4] * dy + m[7] * dz, m[2] * dx + m[5] * dy + m[8] * dz, m[3] * dx + m[6] * dy + m[9] * dz
end

-- Where a direction is on the screen; nil when it is behind the view.
function P.project(c, yaw, pitch)
    local sx, sy, sz = in_camera(c, yaw, pitch)
    if sz <= 1e-6 then return nil end
    return c.cx + c.f * sx / sz, c.cy - c.f * sy / sz
end

-- The direction of a point of the screen.
function P.unproject(c, px, py)
    local sx, sy, f = px - c.cx, c.cy - py, c.f
    local m = c.m
    local dx = m[1] * sx + m[2] * sy + m[3] * f
    local dy = m[4] * sx + m[5] * sy + m[6] * f
    local dz = m[7] * sx + m[8] * sy + m[9] * f
    return math.deg(math.atan2(dx, dz)), math.deg(math.atan2(dy, math.sqrt(dx * dx + dz * dz)))
end

-- A polygon of directions ({ yaw1, pitch1, ... }) as the screen shows it: its edges followed in steps of a few
-- degrees, cut where it goes behind the view. Nil when nothing of it is in front.
function P.outline(c, dirs, closed)
    local pts = {}
    local n = #dirs / 2
    if n < 2 then return nil end
    local last = closed == false and n - 1 or n
    for i = 1, last do
        local ay, ap = dirs[i * 2 - 1], dirs[i * 2]
        local j = i % n + 1
        local by, bp = dirs[j * 2 - 1], dirs[j * 2]
        by = ay + wrap(by - ay)
        local steps = math.max(1, math.ceil(math.max(math.abs(by - ay), math.abs(bp - ap)) / 3))
        for s = 0, steps - 1 do
            local k = s / steps
            local sx, sy, sz = in_camera(c, ay + (by - ay) * k, ap + (bp - ap) * k)
            pts[#pts + 1] = { sx, sy, sz }
        end
    end
    -- (Cut against a plane just ahead of the eye.)
    local near, out = 0.02, {}
    local m = #pts
    for i = 1, m do
        local a, b = pts[i], pts[i % m + 1]
        local ain, bin = a[3] > near, b[3] > near
        if ain then out[#out + 1] = a end
        if ain ~= bin then
            local k = (near - a[3]) / (b[3] - a[3])
            out[#out + 1] = { a[1] + (b[1] - a[1]) * k, a[2] + (b[2] - a[2]) * k, near }
        end
    end
    if #out < 3 then return nil end
    local poly = {}
    for _, p in ipairs(out) do
        poly[#poly + 1] = c.cx + c.f * p[1] / p[3]
        poly[#poly + 1] = c.cy - c.f * p[2] / p[3]
    end
    return poly
end

local function bounds(poly)
    local l, t, r, b = 1e9, 1e9, -1e9, -1e9
    for k = 1, #poly, 2 do
        l, r = math.min(l, poly[k]), math.max(r, poly[k])
        t, b = math.min(t, poly[k + 1]), math.max(b, poly[k + 1])
    end
    return l, t, r - l, b - t
end
P.bounds = bounds

-- ── a scene's panorama ──────────────────────────────────────────────────────
function P.def(def) return type(def) == "table" and type(def.panorama) == "table" and def.panorama or nil end

-- The kind a panorama's picture is: its `kind`, else by its shape (six squares side by side: a cube; twice as wide as
-- high: a sphere; else a cylinder), a cube with `faces`, a sphere with nothing to tell by.
function P.kind(pd)
    if pd.kind == "sphere" or pd.kind == "cylinder" or pd.kind == "cube" then return pd.kind end
    if type(pd.faces) == "table" then return "cube" end
    local w, h = R.picture_size(R.value(pd.picture) or "")
    if not w then return "sphere" end
    if w == h * 6 then return "cube" end
    if math.abs(w - 2 * h) <= 2 then return "sphere" end
    return "cylinder"
end

-- How far the view may look up and down, and its field of view's least and most (the zoom).
local function limits(pd, kind, a)
    local fov = num(pd.fov, 75)
    local zmin, zmax = fov, fov
    if type(pd.zoom) == "table" then
        zmin, zmax = num(pd.zoom.min or pd.zoom[1], fov * 0.5), num(pd.zoom.max or pd.zoom[2], fov)
    elseif pd.zoom == true then
        zmin, zmax = math.max(10, fov * 0.4), fov
    end
    local pmin, pmax = -85, 85
    if kind == "cylinder" then
        local w, h = R.picture_size(R.value(pd.picture) or "")
        local span = (type(pd.range) == "table" and pd.range.yaw_min and (num(pd.range.yaw_max, 180) - num(pd.range.yaw_min, -180))) or 360
        if w and h then
            local radius = w / math.rad(span)
            local top = math.deg(math.atan((h / 2) / radius))
            pmin, pmax = -top, top
        end
    elseif type(pd.range) == "table" then
        pmin, pmax = num(pd.range.pitch_min, -90), num(pd.range.pitch_max, 90)
    end
    if type(pd.pitch) == "table" then
        pmin, pmax = num(pd.pitch.min or pd.pitch[1], pmin), num(pd.pitch.max or pd.pitch[2], pmax)
    end
    local ymin, ymax
    if type(pd.yaw) == "table" then
        ymin, ymax = num(pd.yaw.min or pd.yaw[1], -180), num(pd.yaw.max or pd.yaw[2], 180)
    elseif type(pd.range) == "table" and pd.range.yaw_min then
        ymin, ymax = num(pd.range.yaw_min, -180) + num(pd.heading, 0), num(pd.range.yaw_max, 180) + num(pd.heading, 0)
    end
    return { zmin = math.min(zmin, zmax), zmax = math.max(zmin, zmax), pmin = pmin, pmax = pmax, ymin = ymin, ymax = ymax,
        aspect = a.h / a.w, picture_edges = kind == "cylinder" or (type(pd.range) == "table") }
end

-- The view kept within the limits: the pitch so that the view's top and bottom stay on the picture where it has an
-- edge, the yaw within a part view's range.
local function held_in(v, lim)
    v.fov = clamp(v.fov, lim.zmin, lim.zmax)
    local half_v = math.deg(math.atan(math.tan(math.rad(v.fov) / 2) * lim.aspect))
    local pmin, pmax = lim.pmin, lim.pmax
    if lim.picture_edges then pmin, pmax = pmin + half_v, pmax - half_v end
    if pmin > pmax then pmin, pmax = (pmin + pmax) / 2, (pmin + pmax) / 2 end
    v.pitch = clamp(v.pitch, pmin, pmax)
    if lim.ymin then
        local half_h = v.fov / 2
        local lo, hi = lim.ymin + (lim.picture_edges and half_h or 0), lim.ymax - (lim.picture_edges and half_h or 0)
        if lo > hi then lo, hi = (lo + hi) / 2, (lo + hi) / 2 end
        v.yaw = clamp(v.yaw, lo, hi)
    else
        v.yaw = wrap(v.yaw)
    end
    return v
end

-- A scene's facings as directions: each its own `yaw` (and `pitch`), else spread evenly round from the start.
function P.facing_dirs(def)
    local out = {}
    if type(def.facings) ~= "table" then return out end
    local n = #def.facings
    local pd = P.def(def) or {}
    local base = type(pd.start) == "table" and num(pd.start.yaw or pd.start[1], 0) or 0
    for i, f in ipairs(def.facings) do
        out[#out + 1] = { id = f.id, yaw = num(f.yaw, base + (i - 1) * 360 / math.max(1, n)), pitch = num(f.pitch, 0), def = f }
    end
    return out
end

local function facing_dir(def, id)
    for _, f in ipairs(P.facing_dirs(def)) do if f.id == id then return f end end
    return nil
end

-- The view a scene starts at as it is entered: its facing's direction, else its `start`.
local function start_view(def, pd)
    local fov = num(pd.fov, 75)
    local f = S.facing and facing_dir(def, S.facing)
    if f then return { yaw = f.yaw, pitch = f.pitch, fov = fov } end
    local st = type(pd.start) == "table" and pd.start or {}
    return { yaw = num(st.yaw or st[1], 0), pitch = num(st.pitch or st[2], 0), fov = num(st.fov, fov) }
end

-- The view state of the scene now, kept in saves (S.pano), and what goes on with it (R-only: a turn, a drag).
local live = { scene = nil, facing = nil, turn = nil, drag = nil, keys = {} }
P.live = live

function P.view_state(scene)
    S.pano = S.pano or {}
    return S.pano[scene or S.scene]
end

local function area_view(st, a)
    return { yaw = st.yaw, pitch = st.pitch, fov = st.fov, x = a.x, y = a.y, w = a.w, h = a.h }
end

-- (A scene entered: its view starts at the facing's direction or its start, unless it keeps its view.)
local base_enter = R.enter
function R.enter(scene, facing)
    -- (A turn asked for as the scene is entered, by its on_enter, is made from its start view.)
    live.entering, live.after_enter = true, nil
    local ok, why = pcall(base_enter, scene, facing)
    live.entering = false
    if not ok then error(why, 0) end
    local def = R.D.scenes[S.scene]
    local pd = def and P.def(def)
    if pd and S.scene == scene then
        S.pano = S.pano or {}
        if not (pd.keep_view and S.pano[scene]) then S.pano[scene] = start_view(def, pd) end
        live.scene, live.facing, live.turn, live.drag = scene, S.facing, nil, nil
        local t = live.after_enter
        if t then P.turn_to(t[1], t[2], t[3], t[4], t[5]) end
    end
    live.after_enter = nil
end

-- Whether the view is turning on its own just now (a turn to a direction or a facing).
function R.pano_turning()
    local t = live.turn
    return t ~= nil and t.scene == S.scene and not R.puzzle and R.scene_def() ~= nil and P.def(R.scene_def()) ~= nil
end

-- A turn of the view to a direction: over `ms` (0: at once) with an easing (R.ease's, when cutscenes are there).
local function turn_to(yaw, pitch, fov, ms, ease)
    if live.entering then
        live.after_enter = { yaw, pitch, fov, ms, ease }
        return true
    end
    local def = R.scene_def()
    local pd = def and P.def(def)
    if not pd then return false end
    local st = P.view_state()
    if not st then
        st = start_view(def, pd)
        S.pano[S.scene] = st
    end
    local to = { yaw = yaw or st.yaw, pitch = pitch or st.pitch, fov = fov or st.fov }
    local lim = limits(pd, P.kind(pd), R.area)
    held_in(to, lim)
    if not lim.ymin then to.yaw = st.yaw + wrap(to.yaw - st.yaw) end
    ms = ms or num(pd.turn_ms, 300)
    if ms <= 0 then
        st.yaw, st.pitch, st.fov = wrap(to.yaw), to.pitch, to.fov
        if lim.ymin then st.yaw = to.yaw end
        live.turn = nil
        return true
    end
    live.turn = { from = { yaw = st.yaw, pitch = st.pitch, fov = st.fov }, to = to, ms = ms, at = 0, ease = ease or "smooth", scene = S.scene }
    return true
end
P.turn_to = turn_to

-- ── the scripts' side ───────────────────────────────────────────────────────
-- neo.look(yaw, pitch[, { ms, ease, fov }]): the view turned to a direction (at once with ms = 0).
function neo.look(yaw, pitch, o)
    o = type(o) == "table" and o or {}
    return turn_to(tonumber(yaw), tonumber(pitch), tonumber(o.fov), tonumber(o.ms), o.ease)
end
-- neo.view(): the view now (yaw, pitch, field of view); nothing in a scene with no panorama.
function neo.view()
    local def = R.scene_def()
    if not (def and P.def(def)) then return nil end
    local st = P.view_state() or start_view(def, P.def(def))
    return st.yaw, st.pitch, st.fov
end

-- A place's directions: its `at` rectangle, its `dirs`, or (on a facing) its rectangle or polygon where that facing
-- looks; nil for a place that stays on the screen.
local function place_dirs(p, facing)
    if p.screen then return nil end
    if type(p.at) == "table" then
        local y, pt = num(p.at.yaw or p.at[1], 0), num(p.at.pitch or p.at[2], 0)
        local w, h = num(p.at.w or p.at[3], 10), num(p.at.h or p.at[4], 10)
        return { y - w / 2, pt + h / 2, y + w / 2, pt + h / 2, y + w / 2, pt - h / 2, y - w / 2, pt - h / 2 }, "rect"
    end
    if type(p.dirs) == "table" and #p.dirs >= 6 then return p.dirs, "poly" end
    if not facing then return nil end
    -- (A facing's place: its outline on the screen, followed in short steps, taken as directions from the facing's
    -- own view at the panorama's field of view.)
    local key = facing.yaw .. "/" .. facing.pitch .. "/" .. facing.fov
    if p._pano_key == key then return p._pano_dirs, "facing" end
    local a = R.area
    local c = camera({ yaw = facing.yaw, pitch = facing.pitch, fov = facing.fov, x = a.x, y = a.y, w = a.w, h = a.h })
    local pts
    if p.poly then
        pts = {}
        for i = 1, #p.poly, 2 do pts[#pts + 1] = p.poly[i] + a.x pts[#pts + 1] = p.poly[i + 1] + a.y end
    else
        local r = p.rect or { 0, 0, 0, 0 }
        pts = { r[1] + a.x, r[2] + a.y, r[1] + r[3] + a.x, r[2] + a.y, r[1] + r[3] + a.x, r[2] + r[4] + a.y, r[1] + a.x, r[2] + r[4] + a.y }
    end
    local dirs = {}
    local n = #pts / 2
    for i = 1, n do
        local ax, ay = pts[i * 2 - 1], pts[i * 2]
        local j = i % n + 1
        local bx, by = pts[j * 2 - 1], pts[j * 2]
        for s = 0, 5 do
            local yw, pt = P.unproject(c, ax + (bx - ax) * s / 6, ay + (by - ay) * s / 6)
            dirs[#dirs + 1] = yw
            dirs[#dirs + 1] = pt
        end
    end
    p._pano_key, p._pano_dirs = key, dirs
    return dirs, "facing"
end
P.place_dirs = place_dirs

-- The four corners (yaw, pitch: top left, top right, bottom right, bottom left) a picture is laid over on the sphere,
-- for a box of directions, under a warp given in degrees (R.warp_corners' options, the yaw across and the pitch up).
local function sphere_corners(dirs, warp)
    local ys, ps = {}, {}
    local y0 = dirs[1]
    local ylo, yhi, plo, phi = 1e9, -1e9, 1e9, -1e9
    for i = 1, #dirs, 2 do
        local y = y0 + wrap(dirs[i] - y0)
        ylo, yhi = math.min(ylo, y), math.max(yhi, y)
        plo, phi = math.min(plo, dirs[i + 1]), math.max(phi, dirs[i + 1])
    end
    local q = R.warp_corners(ylo, -phi, yhi - ylo, phi - plo, warp, ylo, -phi)
    if not q then return { ylo, phi, yhi, phi, yhi, plo, ylo, plo } end
    for i = 2, 8, 2 do q[i] = -q[i] end
    return q
end
P.sphere_corners = sphere_corners

-- A picture (or a sprite's frame) laid on the sphere over a box of directions.
local function patch(name, view, dirs, warp, opacity)
    if type(name) ~= "string" or R.sketch_only() then return false end
    local file, part = name, nil
    local sp = R.sprites[name]
    if sp then
        file = sp.picture
        part = R.sprite_part(sp, nil)
        if not part then return false end
    end
    local q = type(warp) == "table" and type(warp.quad) == "table" and #warp.quad >= 8 and warp.quad or sphere_corners(dirs, warp)
    return host.pano_patch(file, view, q, opacity or 255, part)
end
P.patch = patch

-- ── drawing a panorama scene ────────────────────────────────────────────────
-- A sketch room, where the panorama has no picture: a wall in the scene's color all round, a darker floor below the
-- horizon, the corners of the room every 90 degrees, and each facing's name where it looks.
local function sketch_room(c, a, color, def)
    local base = R.color(color or "slate")
    R.fill(a.x, a.y, a.w, a.h, base)
    -- (The horizon is a straight line across the view, where the pitch is 0.)
    local hy = c.cy + c.f * math.tan(math.rad(-((live.view and live.view.pitch) or 0)))
    local view = live.view
    if view then hy = c.cy + c.f * math.tan(math.rad(view.pitch)) end
    local top = clamp(math.floor(hy), a.y, a.y + a.h)
    if top < a.y + a.h then R.fill(a.x, top, a.w, a.y + a.h - top, R.shade(base, 0.78)) end
    if top > a.y and top < a.y + a.h then R.line(a.x, top, a.x + a.w, top, 2, R.shade(base, 0.6)) end
    -- (A ceiling line above, at 35 degrees up.)
    for _, k in ipairs({ 0, 90, 180, 270 }) do
        local yaw = 45 + k
        local x1, y1 = P.project(c, yaw, -40)
        local x2, y2 = P.project(c, yaw, 40)
        if x1 and x2 then R.line(x1, y1, x2, y2, 2, R.shade(base, 0.62)) end
    end
    for _, f in ipairs(P.facing_dirs(def)) do
        local x, y = P.project(c, f.yaw, f.pitch + 12)
        if x and x > a.x and x < a.x + a.w then
            R.ui.label(f.id, math.floor(x - 50), math.floor(y), 100, 20, f.id == S.facing, 13)
        end
    end
end

local function draw_world_places(places, view, c, sketch, facing_of)
    local hovered = R.hovered_key
    local a = R.area
    for _, p in ipairs(places) do
        local dirs, how = place_dirs(p, facing_of[p])
        if dirs and (not p.when or R.live(p)) and R.live(p) then
            local poly = P.outline(c, dirs)
            if poly then
                local x, y, w, h = bounds(poly)
                local onscreen = x < a.x + a.w and y < a.y + a.h and x + w > a.x and y + h > a.y
                local pic = R.value(p.picture, p)
                if p.decor then
                    if p.shape or p.draw or (pic and R.sketch_only()) then R.sketch.polygon(poly, p.color, nil, false) end
                    if pic then patch(pic, view, dirs, p.warp, p.opacity) end
                elseif onscreen then
                    local key = "place:" .. p.id
                    local box = { poly = poly, x = x, y = y, w = w, h = h }
                    box.key, box.pointer, box.label, box.place = key, R.place_pointer(p), p.label, p
                    box.act = function() R.click_place(p) end
                    box.right = function()
                        if S.hand then S.hand = nil elseif p.look then neo.say("player", R.value(p.look, p)) end
                    end
                    if sketch or p.draw or R.graybox() then
                        if how == "rect" and p.shape and not (R.graybox() and not sketch) then
                            R.sketch.shape(p.shape, x, y, w, h, p.color, p.label, hovered == key)
                        else
                            R.sketch.polygon(poly, p.color, p.label or (R.graybox() and p.id) or nil, hovered == key)
                        end
                    end
                    if pic then patch(pic, view, dirs, p.warp) end
                    R.target(box)
                end
            end
        end
    end
end

-- The panorama scene drawn: its stack of layers (backdrop, places, its own), its places as targets, its edges.
function P.draw_scene(v)
    local def = v.def
    local pd = P.def(def)
    local a = R.area
    local kind = P.kind(pd)
    if live.scene ~= S.scene then
        -- (A game loaded, or begun: the view as it was kept.)
        live.scene, live.facing, live.turn, live.drag = S.scene, S.facing, nil, nil
    end
    local st = P.view_state()
    if not st then
        st = start_view(def, pd)
        S.pano[S.scene] = st
    end
    local lim = limits(pd, kind, a)
    -- (A facing chosen by a script or an edge: the view turns to it.)
    if S.facing ~= live.facing then
        local f = S.facing and facing_dir(def, S.facing)
        live.facing = S.facing
        if f then turn_to(f.yaw, f.pitch, nil, nil, nil) end
    end
    P.steer(def, pd, st, lim)
    held_in(st, lim)
    local view = area_view(st, a)
    live.view = view
    local c = camera(view)
    P.track_facing(def, st)
    v.picture = (not R.sketch_only()) and R.value(pd.picture) or nil
    local pic = v.picture
    local sketch = true
    local spec = { kind = kind, picture = pic, faces = pd.faces, heading = num(pd.heading, 0), range = pd.range,
        yaw = st.yaw, pitch = st.pitch, fov = st.fov, x = a.x, y = a.y, w = a.w, h = a.h }
    if kind == "cube" and not pic and type(pd.faces) == "table" and not R.sketch_only() then sketch = false end
    if pic and R.picture_size(pic) then sketch = false end
    if sketch then v.picture = nil end
    R.scene_sketched = sketch
    R.current_view = v
    -- (The places: the scene's own, and each facing's, standing where that facing looks.)
    local world, screen, facing_of = {}, {}, {}
    local fov = num(pd.fov, 75)
    for _, p in ipairs(type(def.places) == "table" and def.places or {}) do
        if place_dirs(p, nil) then world[#world + 1] = p else screen[#screen + 1] = p end
    end
    for _, f in ipairs(P.facing_dirs(def)) do
        local fv = { yaw = f.yaw, pitch = f.pitch, fov = fov }
        for _, p in ipairs(type(f.def.places) == "table" and f.def.places or {}) do
            facing_of[p] = fv
            if p.screen then
                if f.id == S.facing then screen[#screen + 1] = p end
            else
                world[#world + 1] = p
            end
        end
    end
    local list = {}
    for _, L in ipairs(type(def.layers) == "table" and def.layers or {}) do list[#list + 1] = L end
    local fdef = v.facing
    for _, L in ipairs(fdef and type(fdef.layers) == "table" and fdef.layers or {}) do list[#list + 1] = L end
    local owner = S.scene
    for _, L in ipairs(R.layer_stack(list, { "backdrop", "places" })) do
        local own_dirs = (type(L.at) == "table" or type(L.dirs) == "table") and place_dirs(L, nil) or nil
        -- (A layer on the sphere: its warp warps its picture there, not the layer on the screen.)
        local drawn_as = L
        local kept_warp
        if own_dirs and (L.warp ~= nil or (S.layers and S.layers[owner] and S.layers[owner][L.id] and S.layers[owner][L.id].warp)) then
            drawn_as = {}
            for k, x in pairs(L) do drawn_as[k] = x end
            drawn_as.warp = nil
            local ls = S.layers and S.layers[owner] and S.layers[owner][L.id]
            kept_warp = ls and ls.warp
            if ls then ls.warp = nil end
        end
        R.draw_layer(owner, drawn_as, function(layer)
            if layer.id == "backdrop" then
                if sketch then sketch_room(c, a, v.color, def) else host.pano_draw(spec) end
            end
            local ld = layer == drawn_as and own_dirs or ((type(layer.at) == "table" or type(layer.dirs) == "table") and place_dirs(layer, nil) or nil)
            if ld then
                local lpic = R.value(layer.picture, layer)
                if lpic then patch(lpic, view, ld, layer == drawn_as and (kept_warp or L.warp) or layer.warp) end
                if layer.color then
                    local poly = P.outline(c, ld)
                    if poly then R.poly(poly, true, 1, R.value(layer.color, layer)) end
                end
                if type(layer.draw) == "function" then R.run(layer.draw, neo.draw, layer) end
            else
                R.layer_own(layer)
            end
            if layer.id == "places" then
                draw_world_places(world, view, c, sketch, facing_of)
                R.draw_places(screen, sketch)
            end
            if type(layer.places) == "table" then
                local lw, ls = {}, {}
                for _, p in ipairs(layer.places) do if place_dirs(p, nil) then lw[#lw + 1] = p else ls[#ls + 1] = p end end
                draw_world_places(lw, view, c, sketch, facing_of)
                R.draw_places(ls, sketch)
            end
        end)
        if kept_warp then S.layers[owner][L.id].warp = kept_warp end
    end
    if sketch then R.sketch.description(v.description, a) end
    -- (The edges: a turn by a step, or to the next facing; and back from a close-up.)
    if pd.edges ~= false and def.turn ~= false then
        local step = num(pd.step, 45)
        local function edge(dir)
            if type(def.facings) == "table" and #def.facings > 1 and pd.step == nil then
                neo.turn(dir)
            else
                local base = live.turn and live.turn.to or st
                turn_to(base.yaw + dir * step, base.pitch, nil, nil, nil)
            end
        end
        if not (lim.ymin and st.yaw <= lim.ymin + 0.01 + (lim.picture_edges and st.fov / 2 or 0)) then
            R.target({ key = "edge:left", x = a.x, y = a.y, w = 36, h = a.h, pointer = "turn-left", act = function() edge(-1) end })
        end
        if not (lim.ymax and st.yaw >= lim.ymax - 0.01 - (lim.picture_edges and st.fov / 2 or 0)) then
            R.target({ key = "edge:right", x = a.x + a.w - 36, y = a.y, w = 36, h = a.h, pointer = "turn-right", act = function() edge(1) end })
        end
    end
    if def.back ~= false and (#S.stack > 0 or type(def.back) == "string") then
        R.target({ key = "edge:back", x = a.x + 36, y = a.y + a.h - 34, w = a.w - 72, h = 34, pointer = "back",
            act = function()
                if type(def.back) == "string" then neo.go(def.back) else neo.pop() end
            end })
    end
end

-- Whether the player may turn the view just now (not in a panel, a conversation, a puzzle, a reading, a cutscene).
local function free_to_turn()
    return not (R.panel or R.talk or R.puzzle or R.ending or R.reading or R.overlay or R.choosing or R.cut)
end

-- The view turned by the player and by a turn going on: a drag, the keys (a press a step, held on and on), the wheel.
function P.steer(def, pd, st, lim)
    local input = R.input or {}
    local ms = input.ms or 0
    local a = R.area
    local t = live.turn
    if t then
        if t.scene ~= S.scene then
            live.turn = nil
        else
            t.at = t.at + ms
            local k = math.min(1, t.at / math.max(1, t.ms))
            local e = R.ease and R.ease(t.ease, k) or (k * k * (3 - 2 * k))
            st.yaw = t.from.yaw + (t.to.yaw - t.from.yaw) * e
            st.pitch = t.from.pitch + (t.to.pitch - t.from.pitch) * e
            st.fov = t.from.fov + (t.to.fov - t.from.fov) * e
            if k >= 1 then live.turn = nil end
        end
    end
    if not free_to_turn() then
        live.drag = nil
        return
    end
    local inside = input.x and input.x >= a.x and input.y >= a.y and input.x < a.x + a.w and input.y < a.y + a.h
    -- (A drag: the picture follows the pointer, a point of the screen a share of the field of view.)
    if pd.drag ~= false then
        local d = live.drag
        if input.pressed and inside then
            live.drag = { x = input.x, y = input.y, yaw = st.yaw, pitch = st.pitch, moved = false }
        elseif d and input.down then
            local dx, dy = input.x - d.x, input.y - d.y
            if not d.moved and math.abs(dx) + math.abs(dy) > 6 then d.moved = true end
            if d.moved then
                local per = st.fov / a.w * num(pd.drag_speed, 1)
                st.yaw = d.yaw - dx * per
                st.pitch = d.pitch + dy * per
                live.turn = nil
            end
        elseif d and not input.down then
            if d.moved and input.released then R.release_taken = true end
            live.drag = nil
        end
    end
    -- (Keys: left and right turn, up and down look up and down; a press turns a step, a key held turns on.)
    if pd.keys ~= false then
        local held_any = false
        local steps = { [37] = { -1, 0 }, [39] = { 1, 0 }, [38] = { 0, 1 }, [40] = { 0, -1 } }
        local pressed = {}
        for _, k in ipairs(input.keys or {}) do pressed[k] = true end
        local key_step, key_speed = num(pd.key_step, 15), num(pd.key_speed, 90)
        for code, s in pairs(steps) do
            if pressed[code] and not R.key_repeat(code) then
                local base = live.turn and live.turn.to or st
                turn_to(base.yaw + s[1] * key_step, base.pitch + s[2] * key_step, nil, math.floor(num(pd.turn_ms, 300) / 2), nil)
                live.keys[code] = 0
            elseif R.key_held(code) then
                live.keys[code] = (live.keys[code] or 0) + ms
                if live.keys[code] > 300 then
                    held_any = true
                    live.turn = nil
                    st.yaw = st.yaw + s[1] * key_speed * ms / 1000
                    st.pitch = st.pitch + s[2] * key_speed * ms / 1000
                end
            else
                live.keys[code] = nil
            end
        end
        -- (Home: back to the view the scene starts at.)
        if pressed[36] then
            local sv = start_view(def, pd)
            turn_to(sv.yaw, sv.pitch, sv.fov, 0, nil)
        end
        -- (Zoom: + and - on the keyboard and the keypad.)
        if lim.zmin < lim.zmax then
            for code, by in pairs({ [187] = 0.85, [107] = 0.85, [189] = 1 / 0.85, [109] = 1 / 0.85 }) do
                if pressed[code] then
                    local base = live.turn and live.turn.to or st
                    turn_to(base.yaw, base.pitch, base.fov * by, 120, nil)
                end
            end
        end
        local _ = held_any
    end
    if lim.zmin < lim.zmax and (input.wheel or 0) ~= 0 and inside then
        st.fov = clamp(st.fov * (0.85 ^ input.wheel), lim.zmin, lim.zmax)
    end
    -- (An edge the pointer rests on turns the view on, where the panorama asks for it.)
    if pd.edge_pan and inside and not input.down then
        local speed = num(pd.edge_speed, 60)
        if input.x < a.x + 36 then st.yaw = st.yaw - speed * ms / 1000
        elseif input.x >= a.x + a.w - 36 then st.yaw = st.yaw + speed * ms / 1000 end
    end
end

-- The facing now: the one nearest the view (once a turn to one has ended), its on_enter run as it is come to.
function P.track_facing(def, st)
    if live.turn then return end
    local best, gap
    for _, f in ipairs(P.facing_dirs(def)) do
        local d = math.abs(wrap(st.yaw - f.yaw))
        if not gap or d < gap then best, gap = f, d end
    end
    if best and best.id ~= S.facing then
        S.facing = best.id
        live.facing = best.id
        R.log("facing: " .. tostring(best.id))
        if best.def.on_enter then R.run(best.def.on_enter, best.def) end
    end
end

-- neo.look_at(place[, opts]): the view turned to a click place of the scene (its middle).
function neo.look_at(id, o)
    local def = R.scene_def()
    if not (def and P.def(def)) then return false end
    local function find(list, facing)
        for _, p in ipairs(type(list) == "table" and list or {}) do
            if p.id == id then
                local dirs = place_dirs(p, facing)
                if dirs then
                    local y0 = dirs[1]
                    local sy, sp, n = 0, 0, #dirs / 2
                    for i = 1, #dirs, 2 do sy, sp = sy + (y0 + wrap(dirs[i] - y0)), sp + dirs[i + 1] end
                    return sy / n, sp / n
                end
            end
        end
    end
    local yaw, pitch = find(def.places, nil)
    if not yaw then
        local fov = num(P.def(def).fov, 75)
        for _, f in ipairs(P.facing_dirs(def)) do
            yaw, pitch = find(f.def.places, { yaw = f.yaw, pitch = f.pitch, fov = fov })
            if yaw then break end
        end
    end
    if not yaw then return false end
    o = type(o) == "table" and o or {}
    return turn_to(yaw, pitch, tonumber(o.fov), tonumber(o.ms), o.ease)
end

-- ── models ──────────────────────────────────────────────────────────────────
local M = {}
R.models = M

-- A rotation as the engine turns a model (yaw about its up, then pitch about the across, then roll): the matrix's
-- rows, and a model direction turned by it.
local function rotation(yaw, pitch, roll)
    local cy, sy = math.cos(math.rad(yaw)), math.sin(math.rad(yaw))
    local cp, sp = math.cos(math.rad(pitch)), math.sin(math.rad(pitch))
    local cr, sr = math.cos(math.rad(roll or 0)), math.sin(math.rad(roll or 0))
    local Y = { cy, 0, sy, 0, 1, 0, -sy, 0, cy }
    local X = { 1, 0, 0, 0, cp, -sp, 0, sp, cp }
    local Z = { cr, -sr, 0, sr, cr, 0, 0, 0, 1 }
    local function mul(A, B)
        local out = {}
        for r = 0, 2 do
            for c = 0, 2 do out[r * 3 + c + 1] = A[r * 3 + 1] * B[c + 1] + A[r * 3 + 2] * B[c + 4] + A[r * 3 + 3] * B[c + 7] end
        end
        return out
    end
    return mul(Z, mul(X, Y))
end
local function turned(m, x, y, z) return m[1] * x + m[2] * y + m[3] * z, m[4] * x + m[5] * y + m[6] * z, m[7] * x + m[8] * y + m[9] * z end
M.rotation, M.turned = rotation, turned

-- How far (degrees) a model direction, turned, is from pointing at the eye (the eye looks along the model's -z
-- once turned: its +z faces the player).
function M.facing_angle(yaw, pitch, roll, dir)
    local m = rotation(yaw, pitch, roll)
    local x, y, z = turned(m, num(dir[1] or dir.x, 0), num(dir[2] or dir.y, 0), num(dir[3] or dir.z, 1))
    local len = math.sqrt(x * x + y * y + z * z)
    if len <= 0 then return 180 end
    return math.deg(math.acos(clamp(z / len, -1, 1)))
end
-- How far a model direction, turned, is from pointing up the screen.
function M.up_angle(yaw, pitch, roll, dir)
    local m = rotation(yaw, pitch, roll)
    local x, y, z = turned(m, num(dir[1] or dir.x, 0), num(dir[2] or dir.y, 1), num(dir[3] or dir.z, 0))
    local len = math.sqrt(x * x + y * y + z * z)
    if len <= 0 then return 180 end
    return math.deg(math.acos(clamp(y / len, -1, 1)))
end

-- The file a model definition names: `file`, or a text for itself.
function M.file_of(md)
    if type(md) == "string" then return md end
    if type(md) == "table" then return R.value(md.file) or md[1] end
    return nil
end

-- Its parts hidden now: each part whose `visible` is false (or a function giving false), as a script left them.
function M.hidden(md, key)
    local out = {}
    local kept = S.model_parts and S.model_parts[key] or {}
    for name, part in pairs(type(md.parts) == "table" and md.parts or {}) do
        local shown = true
        if type(part) == "table" then
            if part.visible ~= nil then shown = R.value(part.visible, part) and true or false end
        elseif part == false then
            shown = false
        end
        if kept[name] ~= nil then shown = kept[name] end
        if not shown then out[#out + 1] = name end
    end
    for name, shown in pairs(kept) do
        if shown == false and not (type(md.parts) == "table" and md.parts[name] ~= nil) then out[#out + 1] = name end
    end
    table.sort(out)
    return out
end

-- The turn and zoom of a model view, kept in saves (S.models), from its start the first time.
function M.state(key, md)
    S.models = S.models or {}
    local st = S.models[key]
    if not st then
        local s = type(md.start) == "table" and md.start or md
        st = { yaw = num(s.yaw, 0), pitch = num(s.pitch, 0), roll = num(s.roll, 0), zoom = num(s.zoom, 1) }
        S.models[key] = st
    end
    return st
end

-- neo.model(key): a handle on a model view (a scene's id, "item:" and an item's id, or a puzzle's part "puzzle:ID"):
-- :show(part), :hide(part), :turn(yaw, pitch[, roll]), :zoom(z), :view() -> yaw, pitch, roll, zoom.
function neo.model(key)
    local h = {}
    local function parts()
        S.model_parts = S.model_parts or {}
        S.model_parts[key] = S.model_parts[key] or {}
        return S.model_parts[key]
    end
    function h:show(part) parts()[part] = true return h end
    function h:hide(part) parts()[part] = false return h end
    function h:turn(yaw, pitch, roll)
        S.models = S.models or {}
        local st = S.models[key] or { yaw = 0, pitch = 0, roll = 0, zoom = 1 }
        st.yaw, st.pitch, st.roll = num(yaw, st.yaw), num(pitch, st.pitch), num(roll, st.roll)
        S.models[key] = st
        return h
    end
    function h:zoom(z)
        S.models = S.models or {}
        local st = S.models[key] or { yaw = 0, pitch = 0, roll = 0, zoom = 1 }
        st.zoom = num(z, st.zoom)
        S.models[key] = st
        return h
    end
    function h:view()
        local st = S.models and S.models[key]
        if not st then return nil end
        return st.yaw, st.pitch, st.roll, st.zoom
    end
    return h
end

-- A region on a model: which part it is, or a point (`at`, in the model's units) and a `radius`; seen only while
-- its `face` (a direction of the model) is turned within `face_within` degrees (80) of the player.
local function region_holds(rg, part, x, y, z)
    if rg.part and rg.part ~= part then return false end
    if type(rg.at) == "table" then
        if not x then return false end
        local ax, ay, az = num(rg.at[1] or rg.at.x, 0), num(rg.at[2] or rg.at.y, 0), num(rg.at[3] or rg.at.z, 0)
        local d = math.sqrt((x - ax) ^ 2 + (y - ay) ^ 2 + (z - az) ^ 2)
        return d <= num(rg.radius, 0.1)
    end
    return rg.part ~= nil
end

local function region_faces(rg, st)
    if type(rg.face) ~= "table" then return true end
    return M.facing_angle(st.yaw, st.pitch, st.roll, rg.face) <= num(rg.face_within, 80)
end

-- Draws a model view in a box of the screen and lists its regions as targets: `md` its definition, `key` where its
-- turn is kept, `slot` the engine's name for its picture. A drag turns it (unless `drag = false`), the keys turn it
-- by `key_step` degrees, the wheel zooms it within `zoom` = { min, max }.
function M.view(md, key, x, y, w, h, opts)
    opts = opts or {}
    local file = M.file_of(md)
    local st = M.state(key, md)
    local slot = "model:" .. key
    local input = R.input or {}
    local ms = input.ms or 0
    -- (Turned by the player.)
    local free = opts.free ~= false and not (R.panel or R.talk or R.ending or R.reading or R.overlay or R.choosing or R.cut)
    local inside = input.x and input.x >= x and input.y >= y and input.x < x + w and input.y < y + h
    M.drags = M.drags or {}
    local d = M.drags[key]
    local turned_now = false
    if free and md.drag ~= false then
        if input.pressed and inside then
            M.drags[key] = { x = input.x, y = input.y, yaw = st.yaw, pitch = st.pitch, moved = false }
        elseif d and input.down then
            local dx, dy = input.x - d.x, input.y - d.y
            if not d.moved and math.abs(dx) + math.abs(dy) > 6 then d.moved = true end
            if d.moved then
                local per = num(md.drag_speed, 0.5)
                local axes = md.axes or "both"
                if axes ~= "pitch" then st.yaw = d.yaw + dx * per end
                if axes ~= "yaw" then st.pitch = d.pitch + dy * per end
            end
        elseif d and not input.down then
            if d.moved and input.released then
                R.release_taken = true
                turned_now = true
            end
            M.drags[key] = nil
        end
    end
    if free and md.keys ~= false then
        local step = num(md.key_step, 15)
        for _, k in ipairs(input.keys or {}) do
            local axes = md.axes or "both"
            if k == 37 and axes ~= "pitch" then st.yaw = st.yaw - step turned_now = true
            elseif k == 39 and axes ~= "pitch" then st.yaw = st.yaw + step turned_now = true
            elseif k == 38 and axes ~= "yaw" then st.pitch = st.pitch - step turned_now = true
            elseif k == 40 and axes ~= "yaw" then st.pitch = st.pitch + step turned_now = true
            elseif k == 36 then
                -- (Home: turned back as it starts.)
                local s0 = type(md.start) == "table" and md.start or md
                st.yaw, st.pitch, st.roll, st.zoom = num(s0.yaw, 0), num(s0.pitch, 0), num(s0.roll, 0), num(s0.zoom, 1)
                turned_now = true
            end
        end
    end
    local zmin, zmax = 1, 1
    if type(md.zoom) == "table" then zmin, zmax = num(md.zoom.min or md.zoom[1], 0.6), num(md.zoom.max or md.zoom[2], 3)
    elseif md.zoom ~= false then zmin, zmax = 0.6, 3 end
    if free and (input.wheel or 0) ~= 0 and inside and zmin < zmax then st.zoom = clamp(st.zoom * (1.15 ^ input.wheel), zmin, zmax) end
    st.zoom = clamp(st.zoom, zmin, zmax)
    if type(md.pitch) == "table" then
        st.pitch = clamp(st.pitch, num(md.pitch.min or md.pitch[1], -90), num(md.pitch.max or md.pitch[2], 90))
    else
        st.pitch = wrap(st.pitch)
    end
    st.yaw = wrap(st.yaw)
    if opts.step and opts.step > 0 and turned_now then
        st.yaw = math.floor(st.yaw / opts.step + 0.5) * opts.step
        st.pitch = math.floor(st.pitch / opts.step + 0.5) * opts.step
    end
    -- (Drawn: the hovered region's part lit a little.)
    local hidden = M.hidden(md, key)
    local tint = {}
    for name, part in pairs(type(md.parts) == "table" and md.parts or {}) do
        if type(part) == "table" and part.tint then tint[name] = R.color(part.tint) end
    end
    local hovered = R.hovered_key
    for _, rg in ipairs(type(md.regions) == "table" and md.regions or {}) do
        if rg.part and hovered == "region:" .. rg.id and md.highlight ~= false then tint[rg.part] = R.color(md.highlight_color or R.theme.mark, 70) end
    end
    local o = { yaw = st.yaw, pitch = st.pitch, roll = st.roll, zoom = st.zoom, fov = md.fov, ambient = md.ambient, light = md.light,
        hidden = hidden, tint = tint, slot = slot, opacity = opts.opacity, plain = R.sketch_only() }
    local drawn = file and host.model_draw(file, x, y, w, h, o)
    if not drawn then
        R.sketch.shape("box", x + w * 0.3, y + h * 0.3, w * 0.4, h * 0.4, md.color or "sand", md.label or (file or "model"), false)
    end
    -- (Its regions, as click places on it.)
    local seen
    if drawn and not opts.no_regions then
        for _, rg in ipairs(type(md.regions) == "table" and md.regions or {}) do
            if R.live(rg) and region_faces(rg, st) then
                local tx, ty
                if type(rg.at) == "table" then
                    local sx, sy, seen = host.model_project(slot, num(rg.at[1] or rg.at.x, 0), num(rg.at[2] or rg.at.y, 0), num(rg.at[3] or rg.at.z, 0))
                    if sx and seen then tx, ty = sx, sy end
                elseif rg.part then
                    seen = seen or host.model_seen(slot) or {}
                    local e = seen[rg.part]
                    if e and e.count >= num(rg.least, 12) then tx, ty = e.px, e.py end
                end
                if tx then
                    local r = 6
                    local t = { key = "region:" .. rg.id, x = tx - r, y = ty - r, w = 2 * r, h = 2 * r, pointer = R.place_pointer(rg),
                        label = rg.label, place = rg }
                    t.hit = function(px, py)
                        local part, mx, my, mz = host.model_pick(slot, px, py)
                        return part ~= nil and region_holds(rg, part, mx, my, mz)
                    end
                    t.act = function() R.click_place(rg) end
                    t.right = function()
                        if S.hand then S.hand = nil elseif rg.look then neo.say("player", R.value(rg.look, rg)) end
                    end
                    if R.graybox() or rg.draw then R.ui.label(rg.label or rg.id, math.floor(tx - 50), math.floor(ty - 10), 100, 20, hovered == t.key, 13) end
                    R.target(t)
                end
            end
        end
    end
    return st, turned_now
end

-- A target's own test of a point, for the regions on a model.
do
    local hits = R.hits
    function R.hits(t, x, y)
        if t.hit then return t.hit(x, y) end
        return hits(t, x, y)
    end
end

-- ── a scene that shows a model, and an item looked at closely ───────────────
-- A scene's `model`: drawn over the scene's backdrop (its picture or color) in its `rect` (the scene's part by
-- default), turned and zoomed by the player; its regions are click places.
local flat_draw_scene = R.draw_scene
function R.draw_scene()
    local v = R.view()
    if v and P.def(v.def) then return P.draw_scene(v) end
    if v and v.def.model then
        local md = v.def.model
        local a = R.area
        local draw_model = function()
            local r = type(md.rect) == "table" and md.rect or { 0, 0, a.w, a.h }
            M.view(md, v.def.inspect_of and ("item:" .. v.def.inspect_of) or S.scene, a.x + r[1], a.y + r[2], r[3], r[4])
        end
        -- (The model is drawn on the places layer, under the places.)
        local places = v.def.places
        local layers = v.def.layers
        if not (type(layers) == "table" and #layers > 0) then
            v.def.layers = { { id = "backdrop" }, { id = "model", draw = function() draw_model() end }, { id = "places" } }
            flat_draw_scene()
            v.def.layers = layers
            return
        end
        local _ = places
        flat_draw_scene()
        draw_model()
        return
    end
    return flat_draw_scene()
end

-- neo.inspect(item): the item looked at closely, as a close-up of its own (its `inspect`: a model definition, or the
-- model's file), over the scene now; a back edge returns.
function neo.inspect(item)
    local def = R.D.items[item]
    local md = def and def.inspect
    if type(md) == "string" then md = { file = md } end
    if type(md) ~= "table" then return false end
    local id = "inspect:" .. item
    if not R.D.scenes[id] then
        R.D.scenes[id] = { id = id, title = def.name or item, color = md.color or "night", picture = md.backdrop,
            description = md.description, model = md, places = {}, inspect_of = item }
    end
    R.D.scenes[id].model = md
    neo.push(id)
    return true
end

-- ── for the solver (an authoring part, when it is there): turning a view or a model is a choice too ──────────
-- Where nothing goes on, the solver is offered: an item with `inspect` looked at closely (a right click on it in the
-- bar); in a panorama, each live place no facing's view shows, turned to with the keys from the start view (Home)
-- and clicked (or an item carried used on it); in a model view, each region seen from one side only, turned to from
-- the start (Home) with the keys until that side faces the player, and clicked. (The solver keeps the view out of
-- the game's state, so these are the same whichever way the view was turned before.)
local function key_presses(out, code, n)
    for _ = 1, n do out[#out + 1] = "key " .. code out[#out + 1] = "wait 200" end
end
local function with_clicks(out, turn, key, place)
    local cmd = {}
    for _, c in ipairs(turn) do cmd[#cmd + 1] = c end
    cmd[#cmd + 1] = "click " .. key
    out[#out + 1] = cmd
    for _, it in ipairs(S.items) do
        if (type(place.use) == "table" and place.use[it]) or place.on_item then
            local c2 = {}
            for _, c in ipairs(turn) do c2[#c2 + 1] = c end
            c2[#c2 + 1] = "click item:" .. it
            c2[#c2 + 1] = "click " .. key
            out[#out + 1] = c2
        end
    end
end
local function solver_choices()
    local out = {}
    if R.puzzle or R.talk then return out end
    local def = R.scene_def()
    if not def then return out end
    for _, it in ipairs(S.items) do
        local idef = R.D.items[it]
        if idef and idef.inspect and def.inspect_of ~= it then out[#out + 1] = { "right item:" .. it, "skip" } end
    end
    local pd = P.def(def)
    if pd and pd.keys ~= false then
        local st = P.view_state()
        local step = num(pd.key_step, 15)
        local fov = num(pd.fov, 75)
        -- (The views the edges come to, where they turn between facings: a place seen from one of them is reached
        -- by the edges, which the solver clicks anyway, a facing being part of the game's state. Turned by steps
        -- with no facings, the view alone changes, which is no progress: every place out of view is offered.)
        local a = R.area
        local views = {}
        local facings = P.facing_dirs(def)
        if def.turn ~= false and pd.edges ~= false and st and #facings > 1 and pd.step == nil then
            for _, f in ipairs(facings) do views[#views + 1] = { yaw = f.yaw, pitch = f.pitch, fov = st.fov } end
        end
        local function seen_from_an_edge(dirs)
            for _, v in ipairs(views) do
                local poly = P.outline(camera({ yaw = v.yaw, pitch = v.pitch, fov = v.fov, x = a.x, y = a.y, w = a.w, h = a.h }), dirs)
                if poly then
                    local x, y, w, h = bounds(poly)
                    if x + w / 2 > a.x + 40 and x + w / 2 < a.x + a.w - 40 and y + h / 2 > a.y and y + h / 2 < a.y + a.h then return true end
                end
            end
            return false
        end
        local function each(list, facing)
            for _, p in ipairs(type(list) == "table" and list or {}) do
                local dirs0 = not p.decor and R.live(p) and place_dirs(p, facing)
                if dirs0 and not seen_from_an_edge(dirs0) then
                    local dirs = place_dirs(p, facing)
                    local sv = start_view(def, pd)
                    if dirs then
                        local y0 = dirs[1]
                        local sy, sp, n = 0, 0, #dirs / 2
                        for i = 1, #dirs, 2 do sy, sp = sy + (y0 + wrap(dirs[i] - y0)), sp + dirs[i + 1] end
                        local dy, dp = wrap(sy / n - sv.yaw), sp / n - sv.pitch
                        local cmd = { "key 36", "wait 100" }
                        key_presses(cmd, dy > 0 and 39 or 37, math.floor(math.abs(dy) / step + 0.5))
                        key_presses(cmd, dp > 0 and 38 or 40, math.floor(math.abs(dp) / step + 0.5))
                        with_clicks(out, cmd, "place:" .. p.id, p)
                    end
                end
            end
        end
        each(def.places, nil)
        for _, f in ipairs(P.facing_dirs(def)) do each(f.def.places, { yaw = f.yaw, pitch = f.pitch, fov = fov }) end
    end
    local md = def.model
    if md and md.keys ~= false then
        local step = num(md.key_step, 15)
        for _, rg in ipairs(type(md.regions) == "table" and md.regions or {}) do
            if type(rg.face) == "table" and R.live(rg) then
                local s0 = type(md.start) == "table" and md.start or md
                local st = { yaw = num(s0.yaw, 0), pitch = num(s0.pitch, 0), roll = num(s0.roll, 0) }
                local best
                for py = -180, 180 - step, step do
                    for yw = -180, 180 - step, step do
                        local off = M.facing_angle(yw, py, st.roll, rg.face)
                        local moves = math.abs(wrap(yw - st.yaw)) + math.abs(wrap(py - st.pitch))
                        if not best or off < best[1] - 1e-6 or (math.abs(off - best[1]) < 1e-6 and moves < best[4]) then best = { off, yw, py, moves } end
                    end
                end
                if best then
                    local cmd = { "key 36", "wait 100" }
                    local dy, dp = wrap(best[2] - st.yaw), wrap(best[3] - st.pitch)
                    key_presses(cmd, dy > 0 and 39 or 37, math.floor(math.abs(dy) / step + 0.5))
                    key_presses(cmd, dp > 0 and 40 or 38, math.floor(math.abs(dp) / step + 0.5))
                    with_clicks(out, cmd, "region:" .. rg.id, rg)
                end
            end
        end
    end
    return out
end
local function hook_solver()
    if M.solver_hooked or not (R.solver and R.solver.more_choices) then return end
    M.solver_hooked = true
    local list = R.solver.more_choices
    list[#list + 1] = solver_choices
end

-- (An item with `inspect` is looked at closely on a right click in the bar, its look said too.)
local flat_draw_bar = R.draw_bar
function R.draw_bar()
    hook_solver()
    local first = #R.targets + 1
    flat_draw_bar()
    for i = first, #R.targets do
        local t = R.targets[i]
        local def = t.item and R.D.items[t.item]
        if def and def.inspect and t.right then
            local item = t.item
            t.right = function()
                if S.hand then S.hand = nil return end
                if def.look then neo.say("player", R.value(def.look)) end
                neo.inspect(item)
            end
        end
    end
end

-- ── the kit: a model as a puzzle's part ─────────────────────────────────────
-- Look kind `model_view`: the part's model (`model`: a definition or a file) drawn in its box, turned by its values
-- yaw, pitch, roll and zoom. Take `model_turn`: a drag turns it (`axes`: both, yaw or pitch; `speed`, degrees a
-- point), the arrow keys by `key_step`, the wheel zooms within `zoom_min`, `zoom_max`; `snap` (degrees) rounds the
-- turn as it is let go; raises `model_turned` ({ yaw, pitch }) as a drag is let go or a key turns it. Goal
-- `model_facing`: the part turned so that its `face` (a direction of the model) points at the player and, when
-- given, its `up` points up, each within `tolerance` degrees; or (with no face) its yaw and pitch within the
-- tolerance of `yaw`, `pitch`.
local K = R.kit
if K then
    K.add_event("model_turned")

    local function model_def(part) return type(part.model) == "table" and part.model or { file = part.model } end

    K.register("look", "model_view", {
        draw = function(p, part, look, on, x, y, w, h)
            local sx, sy = R.scene_point(x, y)
            local md = model_def(part)
            local key = "puzzle:" .. tostring(p.def.id or p.kind) .. ":" .. part.id
            local o = { yaw = num(K.get(p, part.id, "yaw"), 0), pitch = num(K.get(p, part.id, "pitch"), 0), roll = num(K.get(p, part.id, "roll"), 0),
                zoom = num(K.get(p, part.id, "zoom"), 1), fov = md.fov, ambient = md.ambient, light = md.light,
                hidden = M.hidden(md, key), slot = "model:" .. key, plain = R.sketch_only() }
            if on.hover and md.highlight ~= false then o.ambient = math.min(1, num(md.ambient, 0.38) + 0.08) end
            local file = M.file_of(md)
            if not (file and host.model_draw(file, sx, sy, w, h, o)) then
                R.sketch.shape("box", sx + w * 0.3, sy + h * 0.3, w * 0.4, h * 0.4, look.color or "sand", look.label or file or "model", on.hover)
            end
        end,
    })

    K.register("take", "model_turn", {
        schema = K.take_common({
            { id = "axes", type = "choice", default = "both", choices = { "both", "yaw", "pitch" }, group = "turn", label = "Turned about",
                help = "both: across and up and down; yaw: only round its up; pitch: only over, toward the player and away." },
            { id = "speed", type = "number", default = 0.5, min = 0.01, group = "turn", label = "Degrees a point dragged", help = "How far a drag of one point turns it." },
            { id = "key_step", type = "number", default = 15, min = 0, group = "turn", label = "Degrees a key turns (0: no keys)", help = "The arrow keys turn it by so many degrees a press." },
            { id = "snap", type = "number", default = 0, min = 0, group = "turn", label = "Snap to (degrees; 0: free)", help = "As a drag is let go, the turn is rounded to a whole number of so many degrees." },
            { id = "zoom_min", type = "number", default = 1, min = 0.1, group = "turn", label = "Least zoom", help = "The wheel zooms out no further than this." },
            { id = "zoom_max", type = "number", default = 1, min = 0.1, group = "turn", label = "Most zoom", help = "The wheel zooms in no further than this." },
        }),
        attach = function(p, part, o)
            part.look_kind = part.look_kind or "model_view"
            if not part.act then part.act = function() end end
            p.kit.model_turns = p.kit.model_turns or {}
            p.kit.model_turns[part.id] = o
        end,
        tick = function(p)
            local list = p.kit.model_turns or {}
            local ptr = p.pointer or {}
            local input = R.input or {}
            p.kit.model_drag = p.kit.model_drag
            for id, o in pairs(list) do
                local part = p.by_id and p.by_id[id]
                if part and K.take_gate(p, id, o) then
                    local inside = ptr.x and ptr.x >= part.x and ptr.y >= part.y and ptr.x < part.x + part.w and ptr.y < part.y + part.h
                    local d = p.kit.model_drag
                    local yaw, pitch = num(K.get(p, id, "yaw"), 0), num(K.get(p, id, "pitch"), 0)
                    local turned_now = false
                    if ptr.pressed and inside then
                        p.kit.model_drag = { id = id, x = ptr.x, y = ptr.y, yaw = yaw, pitch = pitch, moved = false }
                    elseif d and d.id == id and ptr.down then
                        local dx, dy = ptr.x - d.x, ptr.y - d.y
                        if not d.moved and math.abs(dx) + math.abs(dy) > 4 then d.moved = true end
                        if d.moved then
                            if o.axes ~= "pitch" then K.set(p, id, "yaw", wrap(d.yaw + dx * o.speed)) end
                            if o.axes ~= "yaw" then K.set(p, id, "pitch", wrap(d.pitch + dy * o.speed)) end
                            K.take_swallow(p)
                        end
                    elseif d and d.id == id and not ptr.down then
                        if d.moved then
                            K.take_swallow(p)
                            turned_now = true
                        end
                        p.kit.model_drag = nil
                    end
                    if (o.key_step or 0) > 0 and not R.caption then
                        for _, k in ipairs(input.keys or {}) do
                            local y2, p2 = num(K.get(p, id, "yaw"), 0), num(K.get(p, id, "pitch"), 0)
                            if k == 37 and o.axes ~= "pitch" then K.set(p, id, "yaw", wrap(y2 - o.key_step)) turned_now = true
                            elseif k == 39 and o.axes ~= "pitch" then K.set(p, id, "yaw", wrap(y2 + o.key_step)) turned_now = true
                            elseif k == 38 and o.axes ~= "yaw" then K.set(p, id, "pitch", wrap(p2 - o.key_step)) turned_now = true
                            elseif k == 40 and o.axes ~= "yaw" then K.set(p, id, "pitch", wrap(p2 + o.key_step)) turned_now = true end
                        end
                    end
                    if (input.wheel or 0) ~= 0 and inside and o.zoom_min < o.zoom_max then
                        K.set(p, id, "zoom", clamp(num(K.get(p, id, "zoom"), 1) * (1.15 ^ input.wheel), o.zoom_min, o.zoom_max))
                    end
                    if turned_now then
                        if (o.snap or 0) > 0 then
                            K.set(p, id, "yaw", wrap(math.floor(num(K.get(p, id, "yaw"), 0) / o.snap + 0.5) * o.snap))
                            K.set(p, id, "pitch", wrap(math.floor(num(K.get(p, id, "pitch"), 0) / o.snap + 0.5) * o.snap))
                        end
                        K.emit(p, "model_turned", id, { yaw = K.get(p, id, "yaw"), pitch = K.get(p, id, "pitch") })
                    end
                end
            end
        end,
    })

    K.register("goal", "model_facing", {
        schema = {
            { id = "part", type = "part", default = "model", group = "goal", label = "The model part", help = "The part whose turn is judged." },
            { id = "face", type = "list", group = "goal", label = "Side to the player ({ x, y, z })", help = "A direction of the model (its own x, y, z) that must point at the player; none: judged by yaw and pitch." },
            { id = "up", type = "list", group = "goal", label = "Side up ({ x, y, z })", help = "A direction of the model that must also point up (optional)." },
            { id = "yaw", type = "number", default = 0, group = "goal", label = "Yaw (with no side)", help = "The yaw wanted, in degrees, when no side is given." },
            { id = "pitch", type = "number", default = 0, group = "goal", label = "Pitch (with no side)", help = "The pitch wanted, in degrees, when no side is given." },
            { id = "tolerance", type = "number", default = 12, min = 0, group = "goal", label = "Tolerance (degrees)", help = "How far off it may be and still count." },
        },
        check = function(p, spec)
            local id = spec.part or "model"
            local yaw, pitch, roll = num(K.get(p, id, "yaw"), 0), num(K.get(p, id, "pitch"), 0), num(K.get(p, id, "roll"), 0)
            local tol = num(spec.tolerance, 12)
            if type(spec.face) == "table" then
                local off = M.facing_angle(yaw, pitch, roll, spec.face)
                local ok = off <= tol
                if ok and type(spec.up) == "table" then ok = M.up_angle(yaw, pitch, roll, spec.up) <= tol end
                return ok, math.max(0, 1 - off / 180)
            end
            local dy, dp = math.abs(wrap(yaw - num(spec.yaw, 0))), math.abs(wrap(pitch - num(spec.pitch, 0)))
            return dy <= tol and dp <= tol, math.max(0, 1 - (dy + dp) / 360)
        end,
    })

    -- The preset: one model to turn until the side asked for faces the player.
    K.preset("turn_model", {
        about = "A 3D model the player turns by dragging (or the arrow keys) until the right side faces them: a seal's face, a box's hidden mark, a lens lined up.",
        player = "Turns the object over in their hands until it shows the right way.",
        examples = { "turn a music box over to find its keyhole", "line up a lens with a mark", "turn a statuette to face the door", "show the right face of a carved die" },
        start = { title = "Turn it", model = "models/box.obj", face = { 0, -1, 0 }, yaw = 0, pitch = 0 },
        schema = {
            { id = "model", type = "text", group = "Model", label = "Model file (OBJ, glTF, GLB)", help = "The 3D model's file in the game." },
            { id = "parts", type = "list", group = "Model", label = "Its parts ({ part = { visible, tint } })", help = "Parts of the model hidden or tinted." },
            { id = "start_yaw", type = "number", default = 0, group = "Model", label = "Start yaw", help = "The turn it starts at, round its up." },
            { id = "start_pitch", type = "number", default = 0, group = "Model", label = "Start pitch", help = "The turn it starts at, over toward the player." },
            { id = "zoom", type = "number", default = 1, min = 0.1, group = "Model", label = "Start zoom", help = "1: fitted to its box." },
            { id = "rect", type = "list", group = "Layout", label = "Box ({ x, y, w, h })", help = "Where it is drawn (none: the middle of the scene's part)." },
            { id = "axes", type = "choice", default = "both", choices = { "both", "yaw", "pitch" }, group = "Turning", label = "Turned about", help = "both, or only round its up (yaw), or only over (pitch)." },
            { id = "speed", type = "number", default = 0.5, min = 0.01, group = "Turning", label = "Degrees a point dragged", help = "How far a drag of one point turns it." },
            { id = "key_step", type = "number", default = 15, min = 0, group = "Turning", label = "Degrees a key turns", help = "The arrow keys turn it by so many degrees (0: no keys)." },
            { id = "snap", type = "number", default = 0, min = 0, by_level = true, group = "Turning", label = "Snap to (degrees; 0: free)", help = "As a drag is let go, the turn is rounded to so many degrees." },
            { id = "zoom_min", type = "number", default = 0.7, min = 0.1, group = "Turning", label = "Least zoom", help = "The wheel zooms out no further." },
            { id = "zoom_max", type = "number", default = 2.5, min = 0.1, group = "Turning", label = "Most zoom", help = "The wheel zooms in no further." },
            { id = "face", type = "list", group = "Answer", label = "Side to the player ({ x, y, z })", help = "The direction of the model that must face the player; none: judged by yaw and pitch." },
            { id = "up", type = "list", group = "Answer", label = "Side up ({ x, y, z })", help = "The direction that must also point up (optional)." },
            { id = "yaw", type = "number", default = 0, group = "Answer", label = "Yaw wanted (with no side)", help = "The yaw wanted, in degrees." },
            { id = "pitch", type = "number", default = 0, group = "Answer", label = "Pitch wanted (with no side)", help = "The pitch wanted, in degrees." },
            { id = "tolerance", type = "number", default = 12, min = 0, by_level = true, group = "Answer", label = "Tolerance (degrees)", help = "How far off it may be and still count." },
            { id = "check", type = "choice", default = "release", choices = { "release", "try", "auto" }, group = "Answer", label = "Judged",
                help = "release: as a drag is let go or a key turns it; try: when Try is pressed; auto: as soon as it is right, even mid-drag." },
        },
        expand = function(o)
            local a = R.area
            local r = type(o.rect) == "table" and o.rect or { math.floor(a.w / 2) - 260, math.floor(a.h / 2) - 250, 520, 440 }
            local model = { file = o.model, parts = o.parts }
            local part = { id = "model", x = r[1], y = r[2], w = r[3], h = r[4], look_kind = "model_view", model = model,
                values = { yaw = o.start_yaw, pitch = o.start_pitch, roll = 0, zoom = o.zoom },
                takes = { { take = "model_turn", axes = o.axes, speed = o.speed, key_step = o.key_step, snap = o.snap,
                    zoom_min = o.zoom_min, zoom_max = o.zoom_max } } }
            local goal = { kind = "model_facing", part = "model", face = o.face, up = o.up, yaw = o.yaw, pitch = o.pitch, tolerance = o.tolerance }
            local m = { parts = { part }, goals = { goal } }
            if o.check == "try" then m.check = "try"
            elseif o.check == "auto" then m.check = "every_change"
            else m.check = "on:model_turned" end
            return m
        end,
        -- (For the solver: drags that turn it to the answer, then Try where it is judged so.)
        solve = function(p)
            local def = p.def
            local id = "model"
            local part = p.by_id and p.by_id[id]
            if not part then return nil end
            local yaw, pitch = num(K.get(p, id, "yaw"), 0), num(K.get(p, id, "pitch"), 0)
            local want_yaw, want_pitch = num(def.yaw, 0), num(def.pitch, 0)
            if type(def.face) == "table" then
                -- (A turn that brings the side asked for to the player, searched in steps of 5 degrees.)
                local best
                for py = -180, 175, 5 do
                    for yw = -180, 175, 5 do
                        local off = M.facing_angle(yw, py, 0, def.face)
                        if type(def.up) == "table" then off = off + M.up_angle(yw, py, 0, def.up) end
                        if not best or off < best[1] then best = { off, yw, py } end
                    end
                end
                want_yaw, want_pitch = best[2], best[3]
            end
            local speed = num(def.speed, 0.5)
            local cmds = {}
            local ax, ay = R.area.x + part.x + math.floor(part.w / 2), R.area.y + part.y + math.floor(part.h / 2)
            local dyaw, dpitch = wrap(want_yaw - yaw), wrap(want_pitch - pitch)
            local reach = math.floor(math.min(part.w, part.h) / 2) - 10
            local guard = 0
            while (math.abs(dyaw) > 0.01 or math.abs(dpitch) > 0.01) and guard < 40 do
                guard = guard + 1
                local mx = clamp(dyaw / speed, -reach, reach)
                local my = clamp(dpitch / speed, -reach, reach)
                if def.axes == "pitch" then mx = 0 end
                if def.axes == "yaw" then my = 0 end
                if math.abs(mx) < 7 and math.abs(my) < 7 then
                    -- (Too short a drag to count: through a point further first.)
                    local sx = mx >= 0 and 12 or -12
                    cmds[#cmds + 1] = "drag " .. ax .. " " .. ay .. " " .. (ax + sx) .. " " .. ay
                    dyaw = dyaw - sx * speed
                    mx = clamp(dyaw / speed, -reach, reach)
                end
                local tx, ty = math.floor(ax + mx + 0.5), math.floor(ay + my + 0.5)
                cmds[#cmds + 1] = "drag " .. ax .. " " .. ay .. " " .. tx .. " " .. ty
                dyaw, dpitch = dyaw - (tx - ax) * speed, dpitch - (ty - ay) * speed
                if def.axes == "pitch" then dyaw = 0 end
                if def.axes == "yaw" then dpitch = 0 end
            end
            if def.check == "try" then cmds[#cmds + 1] = "click puzzle:try" end
            return cmds
        end,
    })
end

-- ── test aids: the view and a model's turn ──────────────────────────────────
R.test_words = R.test_words or {}
-- "pano": the view now, as yaw pitch fov (whole degrees).
R.test_words.pano = function()
    local yaw, pitch, fov = neo.view()
    if not yaw then return "none" end
    return math.floor(wrap(yaw) + 0.5) .. " " .. math.floor(pitch + 0.5) .. " " .. math.floor(fov + 0.5)
end
-- "model KEY": a model view's turn, as yaw pitch zoom.
R.test_words.model = function(key)
    local st = S.models and S.models[key]
    if not st then return "none" end
    return math.floor(st.yaw + 0.5) .. " " .. math.floor(st.pitch + 0.5) .. " " .. string.format("%.2f", st.zoom)
end
end
