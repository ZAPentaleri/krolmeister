-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: physics for puzzle parts ────────────────────────────────────────
-- The structure kind `physics`: a world of bodies (each a part of the puzzle) that fall, roll, bounce and stack, with
-- joints between them, stepped at a fixed rate (host.phys_*, Box2D). Places are in the scene's points, angles in
-- degrees clockwise, times in milliseconds; the world runs in meters (`scale` points to a meter).
--   { kind = "physics", gravity = {x, y} (points per second, each second), scale, rate (steps a second),
--     iterations, sleep, walls = {"left", "right", "top", "bottom"} (round `bounds`, else the puzzle's area),
--     wall (thickness), rest_speed (points a second), rest_spin (degrees a second),
--     bodies = { { id, x, y (its middle), angle, static, shape = "box" | "circle" | "polygon", w, h, r, points,
--                  shapes (more shapes on it), density, friction, restitution, sensor, category, mask, group,
--                  fixed_rotation, bullet, linear_damping, angular_damping, sleep, velocity = {x, y}, turning, drag,
--                  drag_force, and the part's own look: color, label, picture, looks, layer, sounds... } },
--     joints = { { id, kind = "revolute" | "prismatic" | "distance" | "mouse", a, b (part ids; none: the ground),
--                  at = {x, y}, at_b = {x, y}, axis = {x, y}, limits = {low, high}, motor = {speed, torque | force},
--                  frequency, damping, collide } } }
-- Each body's part holds the values x, y and angle (whole points and degrees) and resting (moving slower than the
-- rest speeds, or asleep). Setting x, y or angle from elsewhere moves the body there. Touches raise `contact` and
-- `contact_end` on both parts ({ with, x, y, impulse }); a dragged body raises `pick` and `release`.
-- The goal `still`: the parts named have rested for `for_ms` together (and lie inside `inside`, if given).
do
local K = R.kit
local host = host
local DEG = math.pi / 180

local function num(v, d) return type(v) == "number" and v or d end
local function round(v) return math.floor(v + 0.5) end

local BODY_KEYS = { id = true, x = true, y = true, angle = true, static = true, shape = true, w = true, h = true, r = true,
    points = true, shapes = true, density = true, friction = true, restitution = true, sensor = true, category = true,
    mask = true, group = true, fixed_rotation = true, bullet = true, linear_damping = true, angular_damping = true,
    sleep = true, velocity = true, turning = true, drag = true, drag_force = true }

-- The world of a physics structure in an open puzzle (made as it is first asked for, and again after a reset).
local function W(p, spec)
    p.kit.physics = p.kit.physics or {}
    return p.kit.physics[spec]
end

local function shape_def(t, scale, body)
    local d = { density = num(t.density, body.static and 0 or num(body.density, 1)), friction = num(t.friction, num(body.friction, 0.3)),
        restitution = num(t.restitution, num(body.restitution, 0)), sensor = t.sensor or body.sensor,
        category = t.category or body.category, mask = t.mask or body.mask, group = t.group or body.group }
    if body.static then d.density = 0 end
    d.x, d.y = num(t.dx, 0) / scale, num(t.dy, 0) / scale
    d.angle = num(t.turn, 0) * DEG
    return d
end

-- A shape put on a body: t is the body itself or one of its `shapes` ({ shape, w, h, r, points, dx, dy, turn }).
local function add_shape(w, id, t, body)
    local s = w.scale
    local d = shape_def(t, s, body)
    local kind = t.shape or "box"
    if kind == "circle" then
        d.r = num(t.r, math.min(num(t.w, 0), num(t.h, 0)) / 2) / s
        return host.phys_circle(w.world, id, d)
    elseif kind == "polygon" then
        local pts = {}
        for i, v in ipairs(type(t.points) == "table" and t.points or {}) do
            pts[i] = (v + (i % 2 == 1 and num(t.dx, 0) or num(t.dy, 0))) / s
        end
        d.points = pts
        return host.phys_polygon(w.world, id, d)
    end
    d.w, d.h = num(t.w, 0) / s, num(t.h, 0) / s
    return host.phys_box(w.world, id, d)
end

-- How large a body is drawn (unturned, about its middle) and its outline as the world turns it.
local function extent(b)
    if b.shape == "circle" then
        local r = num(b.r, math.min(num(b.w, 0), num(b.h, 0)) / 2)
        return 2 * r, 2 * r
    elseif b.shape == "polygon" then
        local mx, my = 0, 0
        for i, v in ipairs(type(b.points) == "table" and b.points or {}) do
            if i % 2 == 1 then mx = math.max(mx, math.abs(v)) else my = math.max(my, math.abs(v)) end
        end
        return 2 * mx, 2 * my
    end
    return num(b.w, 0), num(b.h, 0)
end

local function outline(b, cx, cy, deg)
    local pts
    if b.shape == "circle" then return nil end
    if b.shape == "polygon" then
        pts = {}
        for i, v in ipairs(type(b.points) == "table" and b.points or {}) do pts[i] = v end
    else
        local hw, hh = num(b.w, 0) / 2, num(b.h, 0) / 2
        pts = { -hw, -hh, hw, -hh, hw, hh, -hw, hh }
    end
    local c, s = math.cos(deg * DEG), math.sin(deg * DEG)
    local out = {}
    for i = 1, #pts, 2 do
        out[i], out[i + 1] = cx + pts[i] * c - pts[i + 1] * s, cy + pts[i] * s + pts[i + 1] * c
    end
    return out
end

local function wall_bodies(spec)
    local out = {}
    local a = R.area
    local bx, by, bw, bh = 0, 0, a.w, a.h
    if type(spec.bounds) == "table" then
        bx, by, bw, bh = num(spec.bounds[1], 0), num(spec.bounds[2], 0), num(spec.bounds[3], a.w), num(spec.bounds[4], a.h)
    end
    local t = num(spec.wall, 40)
    local where = {
        left = { bx - t / 2, by + bh / 2, t, bh + 2 * t }, right = { bx + bw + t / 2, by + bh / 2, t, bh + 2 * t },
        top = { bx + bw / 2, by - t / 2, bw + 2 * t, t }, bottom = { bx + bw / 2, by + bh + t / 2, bw + 2 * t, t },
    }
    for _, side in ipairs(type(spec.walls) == "table" and spec.walls or {}) do
        local g = where[side]
        if g then
            out[#out + 1] = { id = "wall:" .. side, x = g[1], y = g[2], w = g[3], h = g[4], static = true,
                friction = num(spec.wall_friction, 0.3), restitution = num(spec.wall_restitution, 0), wall = true }
        end
    end
    return out
end

local function make_world(p, spec)
    local s = num(spec.scale, 50)
    local g = type(spec.gravity) == "table" and spec.gravity or { 0, 600 }
    local w = { spec = spec, scale = s, step_ms = 1000 / num(spec.rate, 60), iterations = num(spec.iterations, 10), left = 0,
        bodies = {}, order = {}, of_id = {}, joints = {}, written = {}, still_since = {}, drag = nil }
    w.world = host.phys_world(num(g[1] or g.x, 0) / s, num(g[2] or g.y, 0) / s, spec.sleep ~= false, num(spec.half, 1000))
    local list = wall_bodies(spec)
    for i, b in ipairs(type(spec.bodies) == "table" and spec.bodies or {}) do
        if type(b) == "table" then
            local own = {}
            for k, v in pairs(b) do own[k] = v end
            own.id = b.id or ((spec.prefix or "body") .. ":" .. i)
            list[#list + 1] = own
        end
    end
    for _, b in ipairs(list) do
        local id = host.phys_body(w.world, { x = num(b.x, 0) / s, y = num(b.y, 0) / s, angle = num(b.angle, 0) * DEG,
            linear_damping = b.linear_damping, angular_damping = b.angular_damping, sleep = b.sleep,
            fixed_rotation = b.fixed_rotation, bullet = b.bullet })
        add_shape(w, id, b, b)
        for _, more in ipairs(type(b.shapes) == "table" and b.shapes or {}) do
            if type(more) == "table" then add_shape(w, id, more, b) end
        end
        if not b.static then host.phys_mass(w.world, id) end
        if type(b.velocity) == "table" then
            host.phys_set(w.world, id, "velocity", num(b.velocity[1] or b.velocity.x, 0) / s, num(b.velocity[2] or b.velocity.y, 0) / s)
        end
        if b.turning then host.phys_set(w.world, id, "spin", num(b.turning, 0) * DEG) end
        local bw, bh = extent(b)
        local entry = { id = b.id, body = id, def = b, w = bw, h = bh, x = num(b.x, 0), y = num(b.y, 0), angle = num(b.angle, 0),
            vx = 0, vy = 0, spin = 0, asleep = false }
        w.bodies[b.id] = entry
        w.of_id[id] = b.id
        w.order[#w.order + 1] = entry
    end
    for i, j in ipairs(type(spec.joints) == "table" and spec.joints or {}) do
        if type(j) == "table" then
            local a, b = w.bodies[j.a or ""], w.bodies[j.b or ""]
            local at = type(j.at) == "table" and j.at or {}
            local o = { x = num(at[1] or at.x, a and a.x or 0) / s, y = num(at[2] or at.y, a and a.y or 0) / s,
                frequency = j.frequency, damping = j.damping, collide = j.collide }
            if j.kind == "distance" then
                local at_b = type(j.at_b) == "table" and j.at_b or {}
                o.x1, o.y1 = o.x, o.y
                o.x2, o.y2 = num(at_b[1] or at_b.x, b and b.x or 0) / s, num(at_b[2] or at_b.y, b and b.y or 0) / s
            end
            local lim = type(j.limits) == "table" and j.limits or nil
            local per = j.kind == "prismatic" and (1 / s) or DEG
            if lim then o.limit, o.lower, o.upper = true, num(lim[1], 0) * per, num(lim[2], 0) * per end
            local m = type(j.motor) == "table" and j.motor or nil
            if m then o.motor, o.speed, o.torque, o.force = true, num(m.speed or m[1], 0) * per, num(m.torque, 0), num(m.force, 0) end
            if j.axis then o.ax, o.ay = num(j.axis[1] or j.axis.x, 1), num(j.axis[2] or j.axis.y, 0) end
            if j.kind == "mouse" then o.force = num(j.force, 1000) end
            local jid = host.phys_joint(w.world, j.kind or "revolute", a and a.body or nil, b and b.body or nil, o)
            if jid then w.joints[j.id or ("joint:" .. i)] = { id = jid, def = j } end
        end
    end
    p.kit.physics = p.kit.physics or {}
    p.kit.physics[spec] = w
    return w
end

local function world_of(p, spec)
    return W(p, spec) or make_world(p, spec)
end

-- The bodies' places read from the world into their parts' values (a value set from elsewhere moves its body first).
local function moved_elsewhere(p, w)
    local s = w.scale
    for _, e in ipairs(w.order) do
        local last = w.written[e.id]
        if last and not e.def.wall then
            local x, y, a = K.get(p, e.id, "x"), K.get(p, e.id, "y"), K.get(p, e.id, "angle")
            if (x ~= nil and x ~= last.x) or (y ~= nil and y ~= last.y) then
                host.phys_set(w.world, e.body, "position", num(x, last.x) / s, num(y, last.y) / s)
                host.phys_set(w.world, e.body, "velocity", 0, 0)
            end
            if a ~= nil and a ~= last.angle then host.phys_set(w.world, e.body, "angle", num(a, 0) * DEG) end
        end
    end
end

local function read_back(p, w)
    local s = w.scale
    local list = host.phys_bodies(w.world)
    for i = 1, #list, 8 do
        local id = w.of_id[list[i]]
        local e = id and w.bodies[id]
        if e then
            e.x, e.y, e.angle = list[i + 1] * s, list[i + 2] * s, list[i + 3] / DEG
            e.vx, e.vy, e.spin, e.asleep = list[i + 4] * s, list[i + 5] * s, list[i + 6] / DEG, list[i + 7]
        end
    end
    local rs, rt = num(w.spec.rest_speed, 5), num(w.spec.rest_spin, 5)
    for _, e in ipairs(w.order) do
        if not e.def.wall then
            local resting = e.asleep or (math.sqrt(e.vx * e.vx + e.vy * e.vy) < rs and math.abs(e.spin) < rt)
            if resting then
                w.still_since[e.id] = w.still_since[e.id] or p.clock
            else
                w.still_since[e.id] = nil
            end
            local t = { x = round(e.x), y = round(e.y), angle = round(e.angle) }
            w.written[e.id] = t
            K.set(p, e.id, "x", t.x)
            K.set(p, e.id, "y", t.y)
            K.set(p, e.id, "angle", t.angle)
            K.set(p, e.id, "resting", resting)
        end
    end
end

local function touches(p, w, list)
    for i = 1, #list, 6 do
        local a, b = w.of_id[list[i]] or "ground", w.of_id[list[i + 1]] or "ground"
        local data = { x = list[i + 2] * w.scale, y = list[i + 3] * w.scale, impulse = list[i + 4] }
        local event = list[i + 5] > 0 and "contact" or "contact_end"
        local da, db = {}, {}
        for k, v in pairs(data) do da[k], db[k] = v, v end
        da.with, db.with = b, a
        K.emit(p, event, a, da)
        K.emit(p, event, b, db)
    end
end

-- A body dragged by the pointer: held by a mouse joint to the pointer while the button is down on its part.
local function dragging(p, w)
    local ptr = p.pointer or {}
    local s = w.scale
    if w.drag then
        if ptr.down then
            host.phys_joint_target(w.world, w.drag.joint, ptr.x / s, ptr.y / s)
            return
        end
        host.phys_joint_free(w.world, w.drag.joint)
        local id = w.drag.id
        w.drag = nil
        K.emit(p, "release", id, { x = ptr.x, y = ptr.y })
        return
    end
    if not ptr.down or not p.held_key then return end
    for _, e in ipairs(w.order) do
        if e.def.drag and p.held_key == "puzzle:" .. e.id then
            local jid = host.phys_joint(w.world, "mouse", nil, e.body, { x = ptr.x / s, y = ptr.y / s, force = num(e.def.drag_force, 1000) })
            if jid then
                w.drag = { id = e.id, joint = jid }
                K.emit(p, "pick", e.id, { x = ptr.x, y = ptr.y })
            end
            return
        end
    end
end

local function tick(p, ms, spec)
    local w = world_of(p, spec)
    moved_elsewhere(p, w)
    dragging(p, w)
    w.left = w.left + ms
    local n = 0
    while w.left >= w.step_ms and n < 8 do
        w.left = w.left - w.step_ms
        n = n + 1
        local list = host.phys_step(w.world, w.step_ms / 1000, w.iterations)
        if #list > 0 then
            read_back(p, w)
            touches(p, w, list)
        end
    end
    if w.left >= w.step_ms then w.left = 0 end
    read_back(p, w)
end

-- The parts: each body's box about its middle (unturned) and its outline turned as the world turns it.
local function build(p, spec)
    local w = world_of(p, spec)
    if not w.read then
        w.read = true
        read_back(p, w)
    end
    local out = {}
    for _, e in ipairs(w.order) do
        if not e.def.wall or spec.show_walls then
            local t = {}
            for k, v in pairs(e.def) do if not BODY_KEYS[k] then t[k] = v end end
            t.id = e.id
            t.x, t.y, t.w, t.h = e.x - e.w / 2, e.y - e.h / 2, e.w, e.h
            t.poly = outline(e.def, e.x, e.y, e.angle)
            t.body = e.def
            t.look_kind = t.look_kind or "body"
            t.spin = true
            t.color = t.color or (e.def.static and "stone" or "sand")
            if e.def.drag and not t.act then t.act = function() end end
            out[#out + 1] = t
        end
    end
    return out
end

local function reset(p, spec)
    if p.kit.physics then p.kit.physics[spec] = nil end
end

-- ── what other parts of the kit and the maker's own parts may ask ───────────
local function each_world(p, fn)
    for _, w in pairs(p.kit and p.kit.physics or {}) do
        if fn(w) then return true end
    end
end

local function find(p, id)
    local found
    each_world(p, function(w)
        if w.bodies[id] then found = { w, w.bodies[id] } return true end
    end)
    if found then return found[1], found[2] end
end

K.physics = {}

-- An impulse (or a force, with impulse false) on a body, in the world's newtons scaled to points.
function K.physics.push(p, id, x, y, impulse)
    local w, e = find(p, id)
    if not w then return end
    host.phys_push(w.world, e.body, impulse ~= false, num(x, 0) / w.scale, num(y, 0) / w.scale)
end

-- A body's speed (points a second) set.
function K.physics.velocity(p, id, x, y)
    local w, e = find(p, id)
    if w then host.phys_set(w.world, e.body, "velocity", num(x, 0) / w.scale, num(y, 0) / w.scale) end
end

-- A joint's motor speed set (degrees a second, or points a second for a prismatic joint).
function K.physics.motor(p, joint, speed)
    each_world(p, function(w)
        local j = w.joints[joint]
        if not j then return false end
        local per = j.def.kind == "prismatic" and (1 / w.scale) or DEG
        host.phys_joint_motor(w.world, j.id, num(speed, 0) * per)
        return true
    end)
end

-- The bodies a selector names (all that move, for "all" or none given).
local function bodies_named(p, sel)
    local out = {}
    if type(sel) == "table" and #sel == 1 and sel[1] == "all" then sel = "all" end
    if sel == nil or sel == "all" then
        each_world(p, function(w)
            for _, e in ipairs(w.order) do
                if not e.def.static then out[#out + 1] = e.id end
            end
        end)
        return out
    end
    local ids = (type(sel) == "table" and not K.select) and sel or (K.select and K.select(p, sel)) or { sel }
    for _, id in ipairs(ids) do
        if find(p, id) then out[#out + 1] = id end
    end
    return out
end

-- Whether the bodies named have rested together for so long (and lie inside the box, if given), and the share of
-- that time gone by.
function K.physics.still(p, sel, for_ms, inside)
    local ids = bodies_named(p, sel)
    if #ids == 0 then return false, 0 end
    local need = num(for_ms, 2000)
    local least = math.huge
    for _, id in ipairs(ids) do
        local w, e = find(p, id)
        local since = w.still_since[id]
        if not since then return false, 0 end
        if type(inside) == "table" then
            local x, y, bw, bh = num(inside[1], 0), num(inside[2], 0), num(inside[3], 0), num(inside[4], 0)
            if e.x < x or e.y < y or e.x > x + bw or e.y > y + bh then return false, 0 end
        end
        least = math.min(least, p.clock - since)
    end
    if need <= 0 then return true, 1 end
    return least >= need, math.min(1, least / need)
end

-- The options of each of a physics structure's bodies and joints (its `bodies` and `joints` lists' `items`).
local BODY_SCHEMA = {
    { id = "id", type = "text" }, { id = "x", type = "number" }, { id = "y", type = "number" },
    { id = "angle", type = "number", default = 0 }, { id = "static", type = "bool", default = false },
    { id = "shape", type = "choice", choices = { "box", "circle", "polygon" }, default = "box" },
    { id = "w", type = "number" }, { id = "h", type = "number" }, { id = "r", type = "number" },
    { id = "points", type = "list" }, { id = "shapes", type = "list" },
    { id = "density", type = "number", default = 1, min = 0 }, { id = "friction", type = "number", default = 0.3, min = 0 },
    { id = "restitution", type = "number", default = 0, min = 0 }, { id = "sensor", type = "bool", default = false },
    { id = "category", type = "int", default = 1 }, { id = "mask", type = "int", default = 65535 },
    { id = "group", type = "int", default = 0 }, { id = "fixed_rotation", type = "bool", default = false },
    { id = "bullet", type = "bool", default = false }, { id = "linear_damping", type = "number", default = 0, min = 0 },
    { id = "angular_damping", type = "number", default = 0, min = 0 }, { id = "sleep", type = "bool", default = true },
    { id = "velocity", type = "list" }, { id = "turning", type = "number", default = 0 },
    { id = "drag", type = "bool", default = false }, { id = "drag_force", type = "number", default = 1000, min = 0 },
}
local JOINT_SCHEMA = {
    { id = "id", type = "text" },
    { id = "kind", type = "choice", choices = { "revolute", "prismatic", "distance", "mouse" }, default = "revolute" },
    { id = "a", type = "part" }, { id = "b", type = "part" }, { id = "at", type = "list" }, { id = "at_b", type = "list" },
    { id = "axis", type = "list" }, { id = "limits", type = "list" }, { id = "motor", type = "list" },
    { id = "frequency", type = "number", default = 0, min = 0 }, { id = "damping", type = "number", default = 0, min = 0 },
    { id = "force", type = "number", default = 1000, min = 0 }, { id = "collide", type = "bool", default = false },
}

K.register("structure", "physics", {
    prefix = "body",
    schema = {
        { id = "gravity", type = "list", default = { 0, 600 }, group = "world", label = "Gravity (points a second, each second)", help = "How fast things fall faster, in points a second each second." },
        { id = "scale", type = "number", default = 50, min = 1, group = "world", label = "Points to a meter", help = "How many points make a meter, for the physics." },
        { id = "rate", type = "int", default = 60, min = 10, max = 240, group = "world", label = "Steps a second", help = "How many physics steps are worked out a second." },
        { id = "iterations", type = "int", default = 10, min = 1, max = 50, group = "world", help = "How many times each step's contacts are worked over (more: steadier stacks, slower)." },
        { id = "sleep", type = "bool", default = true, group = "world", label = "Bodies at rest sleep", help = "On: bodies at rest stop being worked out until something touches them." },
        { id = "walls", type = "list", default = {}, group = "world", label = "Walls (left, right, top, bottom)", help = "Which edges have walls: left, right, top, bottom." },
        { id = "bounds", type = "list", group = "world", label = "Walls round (x, y, w, h)", help = "The box the walls stand round, { x, y, w, h }; none: the puzzle." },
        { id = "wall", type = "number", default = 40, min = 1, group = "world", label = "Wall thickness", help = "How thick a wall is, in points." },
        { id = "wall_friction", type = "number", default = 0.3, min = 0, group = "world", help = "How much the walls grip what slides on them (0: ice)." },
        { id = "wall_restitution", type = "number", default = 0, min = 0, group = "world", help = "How much things bounce off the walls (0: none, 1: as hard as they came)." },
        { id = "show_walls", type = "bool", default = false, group = "world", help = "On: the walls are drawn." },
        { id = "rest_speed", type = "number", default = 5, min = 0, group = "rest", label = "At rest below (points a second)", help = "A body slower than this, in points a second, counts as at rest." },
        { id = "rest_spin", type = "number", default = 5, min = 0, group = "rest", label = "At rest below (degrees a second)", help = "A body turning slower than this, in degrees a second, counts as at rest." },
        { id = "half", type = "number", default = 1000, min = 1, group = "world", label = "World's reach (meters each way)", help = "How far the physics world reaches from its middle, in meters each way." },
        { id = "bodies", type = "list", default = {}, group = "bodies", items = BODY_SCHEMA, help = "The bodies: parts that fall, roll and collide (shape, mass, friction, bounce, fixed...)." },
        { id = "joints", type = "list", default = {}, group = "joints", items = JOINT_SCHEMA, help = "Joints holding bodies together: hinges, ropes, springs, sliders." },
    },
    build = build,
    tick = tick,
    reset = reset,
})

K.register("goal", "still", {
    schema = {
        { id = "parts", type = "list", default = { "all" }, label = "Parts (a selector; all that move if none)", help = "The parts that must be at rest (a selector); none: every part that moves." },
        { id = "for_ms", type = "int", default = 2000, min = 0, label = "At rest for (ms)", help = "How long they must stay at rest, in milliseconds." },
        { id = "inside", type = "list", label = "Inside (x, y, w, h)", help = "A box { x, y, w, h } they must be at rest inside." },
    },
    check = function(p, spec) return K.physics.still(p, spec.parts, spec.for_ms, spec.inside) end,
})

-- A body's look: its outline (or circle) in its color, turned as the body is, its label in its middle.
K.register("look", "body", {
    draw = function(p, part, look, on, x, y, w, h)
        local cx, cy = x + w / 2, y + h / 2
        local deg = num(K.get(p, part.id, "angle"), 0)
        local color = look.color or "sand"
        local edge = (on.hover or on.pressed) and R.theme.mark or { 20, 20, 24 }
        local b = part.body or {}
        if b.shape == "circle" then
            local r = math.min(w, h) / 2
            neo.draw.circle(cx, cy, r, color, true)
            neo.draw.circle(cx, cy, r, edge, false)
            neo.draw.line(cx, cy, cx + r * math.cos(deg * DEG), cy + r * math.sin(deg * DEG), edge, 2)
        else
            local pts = outline(b, cx, cy, deg)
            if pts then
                neo.draw.poly(pts, color, true)
                neo.draw.poly(pts, edge, false, 2)
            end
        end
        if look.label and look.label ~= "" then
            neo.draw.text(tostring(look.label), x, y, w, h, look.size or R.theme.text_body, look.text_color or "white", 0, true)
        end
    end,
})

K.add_event("contact")
K.add_event("contact_end")

-- The puzzle's own calls for the maker's parts: p.physics.still, push, velocity and motor.
K.base_hook("physics", {
    enter = function(p)
        p.physics = {
            still = function(sel, ms, inside) return (K.physics.still(p, sel, ms, inside)) end,
            push = function(id, x, y, impulse) K.physics.push(p, id, x, y, impulse) end,
            velocity = function(id, x, y) K.physics.velocity(p, id, x, y) end,
            motor = function(joint, speed) K.physics.motor(p, joint, speed) end,
        }
    end,
})

-- ── the effect `scatter`: places or parts tumbled into a box by physics ─────
-- As the puzzle opens (and again on a reset, with `again`), the places or parts `parts` names are dropped as bodies
-- of their own size into `area` (walls at its left, right and bottom; none: the puzzle's area): from above it, one
-- over another at a place along it the kit's chance picks (`from = "above"`), or thrown from where they lie
-- (`from = "where"`), each given a sideways speed up to `spread` by the kit's chance. They fall and come to rest,
-- each frame moving where it is drawn (a place carries what lies on it); once all rest (or `most_ms` has passed) the
-- world is gone and each stays where it came to rest, as the layout of the puzzle's own. While they fall no take
-- acts (`hold`); as they come to rest the event `scattered` is raised.
K.add_event("scattered")
K.register("effect", "scatter", {
    schema = {
        { id = "parts", type = "text", default = "loose:*", label = "Places or parts scattered (selector)",
            help = "The places (each with what lies on it) or parts tumbled into the box as the puzzle opens." },
        { id = "area", type = "list", label = "The box they land in (x, y, w, h)",
            help = "Where they come to rest, with walls at its left, right and bottom; none: the puzzle's area." },
        { id = "from", type = "choice", choices = { "above", "where" }, default = "above", label = "Dropped from",
            help = "above: dropped into the box from above it, one over another, each at a place along it by chance; where: thrown from where they lie." },
        { id = "spread", type = "number", default = 240, min = 0, label = "Most sideways speed (points a second)",
            help = "Each is given a sideways speed up to this, by the kit's chance, as it is dropped." },
        { id = "gravity", type = "number", default = 900, min = 1, label = "Gravity (points a second, each second)",
            help = "How fast they fall faster." },
        { id = "bounce", type = "number", default = 0.2, min = 0, max = 1, label = "Bounce",
            help = "How much they bounce off each other and the walls (0: none, 1: as hard as they came)." },
        { id = "friction", type = "number", default = 0.5, min = 0, label = "Friction",
            help = "How much they grip each other and the box as they slide (0: ice)." },
        { id = "most_ms", type = "int", default = 5000, min = 100, label = "Longest fall (ms)",
            help = "However they lie by then, the scatter ends after so long." },
        { id = "hold", type = "bool", default = true, label = "No clicks while they fall",
            help = "On: no take acts until they have come to rest." },
        { id = "again", type = "bool", default = true, label = "Scattered again on a reset",
            help = "On: a reset of the puzzle tumbles them again (from where they lie, or from above)." },
    },
    bind = function(p, spec)
        local fx = p.kit.fx
        local sc = { state = "waiting", waited = 0 }
        p.kit.scatters = p.kit.scatters or {}
        p.kit.scatters[#p.kit.scatters + 1] = sc
        if spec.hold ~= false then K.hold_input(p, function() return sc.state ~= "done" end) end
        local s = 50
        local function box_of(id)
            local pl = K.place and K.place(p, id)
            local lay = K.layout(p)[id]
            if pl then
                local x, y = pl.x, pl.y
                if type(lay) == "table" then x, y = num(lay.x, x), num(lay.y, y) end
                return x, y, pl.w, pl.h
            end
            local part = p.by_id and p.by_id[id]
            if part then return part.x, part.y, part.w or 0, part.h or 0 end
            return nil
        end
        local function finish()
            sc.state, sc.world, sc.bodies = "done", nil, nil
            if p.kit.physics and sc.made_physics and next(p.kit.physics) == nil then p.kit.physics = nil end
            K.emit(p, "scattered", nil, {})
        end
        local function begin()
            local ids = K.select(p, spec.parts) or {}
            if #ids == 0 then
                sc.waited = sc.waited + 1
                if sc.waited > 10 then finish() end
                return
            end
            local a = R.area
            local ax, ay, aw, ah = 0, 0, a.w, a.h
            if type(spec.area) == "table" then
                ax, ay, aw, ah = num(spec.area[1] or spec.area.x, 0), num(spec.area[2] or spec.area.y, 0),
                    num(spec.area[3] or spec.area.w, a.w), num(spec.area[4] or spec.area.h, a.h)
            end
            local world = host.phys_world(0, num(spec.gravity, 900) / s, true, 1000)
            local t = 40
            for _, wall in ipairs({ { ax - t / 2, ay + ah / 2 - ah, t, ah * 3 }, { ax + aw + t / 2, ay + ah / 2 - ah, t, ah * 3 },
                { ax + aw / 2, ay + ah + t / 2, aw + 2 * t, t } }) do
                local id = host.phys_body(world, { x = wall[1] / s, y = wall[2] / s, angle = 0 })
                host.phys_box(world, id, { w = wall[3] / s, h = wall[4] / s, x = 0, y = 0, angle = 0, density = 0,
                    friction = num(spec.friction, 0.5), restitution = num(spec.bounce, 0.2) })
            end
            sc.bodies = {}
            local above = ay
            for _, id in ipairs(ids) do
                local x, y, w, h = box_of(id)
                if x and w > 0 and h > 0 then
                    local cx, cy
                    if spec.from == "where" then
                        cx, cy = x + w / 2, y + h / 2
                    else
                        cx = ax + w / 2 + K.random() * math.max(0, aw - w)
                        above = above - h * 1.2
                        cy = above
                    end
                    local body = host.phys_body(world, { x = cx / s, y = cy / s, angle = 0, fixed_rotation = true })
                    host.phys_box(world, body, { w = w / s, h = h / s, x = 0, y = 0, angle = 0, density = 1,
                        friction = num(spec.friction, 0.5), restitution = num(spec.bounce, 0.2) })
                    host.phys_mass(world, body)
                    local push = num(spec.spread, 240)
                    host.phys_set(world, body, "velocity", (K.random() * 2 - 1) * push / s, 0)
                    sc.bodies[body] = { id = id, w = w, h = h }
                end
            end
            sc.world, sc.state, sc.clock, sc.left, sc.still = world, "falling", 0, 0, 0
            -- (While they fall the puzzle holds a world of physics: snapshots cannot keep it.)
            if not p.kit.physics then
                p.kit.physics = {}
                sc.made_physics = true
            end
        end
        local function fall(ms)
            sc.clock, sc.left = sc.clock + ms, sc.left + ms
            local step = 1000 / 60
            local n = 0
            while sc.left >= step and n < 8 do
                sc.left, n = sc.left - step, n + 1
                host.phys_step(sc.world, step / 1000, 10)
            end
            if sc.left >= step then sc.left = 0 end
            local list = host.phys_bodies(sc.world)
            local layout = K.own_layout(p)
            local moving = false
            for i = 1, #list, 8 do
                local b = sc.bodies[list[i]]
                if b then
                    local cx, cy = list[i + 1] * s, list[i + 2] * s
                    local e = layout[b.id]
                    if type(e) ~= "table" then
                        e = {}
                        layout[b.id] = e
                    end
                    e.x, e.y = round(cx - b.w / 2), round(cy - b.h / 2)
                    local speed = math.sqrt((list[i + 4] * s) ^ 2 + (list[i + 5] * s) ^ 2)
                    if not (list[i + 7] or speed < 5) then moving = true end
                end
            end
            sc.still = moving and 0 or sc.still + ms
            if sc.still >= 300 or sc.clock >= num(spec.most_ms, 5000) then finish() end
        end
        fx.tickers[#fx.tickers + 1] = function(ms)
            if sc.state == "waiting" then begin()
            elseif sc.state == "falling" then fall(ms) end
        end
        fx.resets[#fx.resets + 1] = function()
            if spec.again ~= false then sc.state, sc.waited, sc.world, sc.bodies = "waiting", 0, nil, nil end
        end
    end,
})
end
