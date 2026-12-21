-- Part of the Krolmeister Project (2019-2026).
-- ── physics (games 21 to 25 and 01R) ───────────────────────────────────────────────────
-- A physics world (AR:Physics: pachinko and the bento box), on the library the scripts' names belong to, Box2D
-- 2.0.1 (physics.cpp, DD-023). The world is a record; its bodies and their shapes are tables of their own, which
-- read and set a body's place and speed through the library. As the scripts use it:
-- - the world is made with `bounds` (a vector of four: left, bottom, right, top), `gravity` (a vector, or a
--   number for straight down), `inactiveSleep` and `OnStep(this, seconds)`, called after each step; its
--   `OnContact` and `OnContactResolved(this, shape1, shape2, point, impulse)` are set on it later;
-- - `CreateBody{position, linearDampening, inactiveSleep, fixedAngle, fastMoving}` and `DestroyBody`; a body
--   with no shape that has a density stays fixed in place; `body.position` and `body.velocity` are vectors;
-- - `body:CreateShape{restitution, friction, density, computeMass, center, radius}` for a circle, or with
--   `vertices` (three or more vectors) for a polygon, and `filter{category, mask, group}`, `sensor`; `shape.body`;
-- - `FastForward(seconds)` runs the world on at once (the bento box scatters its pieces so).
-- As the original does: a world steps 60 times a second with 10 iterations unless given `timeStep` (its
-- seconds; kept as so many a second) and `iterationCount`; each frame's time is added up and every whole step owed
-- is run, with no limit, then `OnStep(this, the step's seconds)`; `FastForward(seconds)` adds that time in the same
-- way; a shape's middle and corners are taken as given, in the body's own figures; the library's limits are its
-- own (no speed above 200 a second, no turning above 250); a touch begun is told to `OnContact(this, shape1,
-- shape2, point)`, and its result to `OnContactResolved(this, shape1, shape2, point, impulse)` with the normal and
-- tangent impulses added; nothing is told when a touch goes on or ends. The original tells them from inside the
-- library's step; here they are told just after it, before `OnStep` (the same for the two puzzles, which change
-- nothing in the world as they are told); a body's `fastMoving` is the library's "bullet", `fixedAngle` its fixed
-- rotation, `inactiveSleep` (the world's too) its leave to sleep, true unless given, and `asleep` its starting
-- asleep.
do  -- (the physics' own names kept to themselves)
local physicsShapes = setmetatable({}, { __mode = "v" })  -- shape tables by world and id, to tell touches by
local BodyMeta, ShapeMeta = {}, {}
local BodyMethods, ShapeMethods = {}, {}
BodyMeta.__index = function(b, k)
    local r = rawget(b, "_r")
    if k == "position" or k == "velocity" or k == "angle" or k == "angularVelocity" then
        if not r.world then return nil end
        local x, y, a, vx, vy, va = krol.phys_get(r.world, rawget(b, "_id"))
        if x == nil then return nil end
        if k == "position" then return Vector:New(x, y) end
        if k == "velocity" then return Vector:New(vx, vy) end
        if k == "angle" then return a end
        return va
    end
    return BodyMethods[k]
end
BodyMeta.__newindex = function(b, k, v)
    local r = rawget(b, "_r")
    if (k == "position" or k == "velocity") and (type(v) == "table" or type(v) == "userdata") then
        if r.world then krol.phys_set(r.world, rawget(b, "_id"), k, v.x or 0, v.y or 0) end
    elseif k == "angle" or k == "angularVelocity" then
        if r.world then krol.phys_set(r.world, rawget(b, "_id"), k, tonumber(v) or 0) end
    else
        rawset(b, k, v)
    end
end
ShapeMeta.__index = function(s, k)
    -- (Where the shape is: its body's place and its own middle; see `phys_shape_pos`.)
    if k == "position" then
        local r = rawget(s, "_r")
        if not r.world then return nil end
        local x, y = krol.phys_shape_pos(r.world, rawget(s, "_id"))
        return x and Vector:New(x, y) or nil
    end
    -- (A polygon's corners and a circle's radius, in its body's own figures, as it was made: game 25's
    -- stacking puzzle turns the corners by its pieces' bodies to know how high the stack stands.)
    if k == "vertices" then
        local vs = rawget(s, "_verts")
        if not vs then return nil end
        local out = {}
        for i, v in ipairs(vs) do out[i] = Vector:New(v[1], v[2]) end
        return out
    end
    if k == "radius" then return rawget(s, "_radius") end
    return ShapeMethods[k]
end

local function physicsVector(v, x, y)
    if type(v) == "number" then return x or 0, v end
    if type(v) == "table" or type(v) == "userdata" then return tonumber(v.x) or 0, tonumber(v.y) or 0 end
    return x or 0, y or 0
end

function BodyMethods:CreateShape(c)
    c = c or {}
    -- (shapeCornersVerticies: a polygon's corners are given as `verticies`.)
    local corners = c.vertices
    if krol.feature.shapeCornersVerticies then corners = c.verticies end
    local r = rawget(self, "_r")
    if not r.world then return nil end
    local id = rawget(self, "_id")
    local f = type(c.filter) == "table" and c.filter or {}
    local common = { tonumber(c.density) or 0, tonumber(c.friction) or 0.2, tonumber(c.restitution) or 0, c.sensor and true or false,
                     tonumber(f.category), tonumber(f.mask), tonumber(f.group) }
    local sid
    -- (In the order the original tries them: a radius makes a circle, then corners a polygon, then a `box` of
    -- `width` and `height` about its `center`, turned by `angle`; game 01R's barnacle game builds
    -- its walls and paddles so.)
    local box = type(c.box) == "table" and c.box or nil
    if box and type(corners) ~= "table" and c.radius == nil then
        local cx, cy = physicsVector(box.center)
        sid = krol.phys_box(r.world, id, tonumber(box.width) or 0, tonumber(box.height) or 0, cx, cy, tonumber(box.angle) or 0,
                            box.center ~= nil, unpack(common, 1, 7))
    elseif type(corners) == "table" then
        local flat = {}
        for _, v in ipairs(corners) do
            local x, y = physicsVector(v)
            flat[#flat + 1], flat[#flat + 2] = x, y
        end
        sid = krol.phys_polygon(r.world, id, flat, unpack(common, 1, 7))
    else
        local x, y = physicsVector(c.center)
        sid = krol.phys_circle(r.world, id, x, y, tonumber(c.radius) or 1, unpack(common, 1, 7))
    end
    if not sid then
        krol.log("a physics shape the library cannot take was not made")
        return nil
    end
    if c.computeMass then krol.phys_mass(r.world, id) end
    local s = setmetatable({ _r = r, _id = sid, body = self }, ShapeMeta)
    if box and type(corners) ~= "table" and c.radius == nil then
        local hw, hh = (tonumber(box.width) or 0) / 2, (tonumber(box.height) or 0) / 2
        local cx, cy = physicsVector(box.center)
        local a = box.center ~= nil and (tonumber(box.angle) or 0) or 0
        local ca, sa = math.cos(a), math.sin(a)
        local vs = {}
        for _, q in ipairs({ { -hw, -hh }, { hw, -hh }, { hw, hh }, { -hw, hh } }) do
            vs[#vs + 1] = { cx + q[1] * ca - q[2] * sa, cy + q[1] * sa + q[2] * ca }
        end
        rawset(s, "_verts", vs)
    elseif type(corners) == "table" then
        local vs = {}
        for _, v in ipairs(corners) do
            local x, y = physicsVector(v)
            vs[#vs + 1] = { x, y }
        end
        rawset(s, "_verts", vs)
    else
        rawset(s, "_radius", tonumber(c.radius) or 1)
    end
    r.shapesById[sid] = s
    return s
end
function BodyMethods:DestroyShape(s)
    local r = rawget(self, "_r")
    if type(s) ~= "table" or not r.world then return end
    krol.phys_shape_free(r.world, rawget(s, "_id"))
    r.shapesById[rawget(s, "_id")] = nil
end
function BodyMethods:ApplyForce(force, at)
    local r = rawget(self, "_r")
    if not r.world then return end
    local fx, fy = physicsVector(force)
    if at then
        local ax, ay = physicsVector(at)
        krol.phys_push(r.world, rawget(self, "_id"), false, fx, fy, ax, ay)
    else
        krol.phys_push(r.world, rawget(self, "_id"), false, fx, fy)
    end
end
function BodyMethods:ApplyImpulse(impulse, at)
    local r = rawget(self, "_r")
    if not r.world then return end
    local fx, fy = physicsVector(impulse)
    if at then
        local ax, ay = physicsVector(at)
        krol.phys_push(r.world, rawget(self, "_id"), true, fx, fy, ax, ay)
    else
        krol.phys_push(r.world, rawget(self, "_id"), true, fx, fy)
    end
end
function BodyMethods:ComputeMass()
    local r = rawget(self, "_r")
    if r.world then krol.phys_mass(r.world, rawget(self, "_id")) end
end

local function physicsWorld(r)
    if r.world or r.worldGone then return r.world end
    local b = r.bounds
    local l, bt, rt, t = -1000, 1000, 1000, -1000
    if type(b) == "table" or type(b) == "userdata" then
        l, bt, rt, t = tonumber(b.x) or l, tonumber(b.y) or bt, tonumber(b.z) or rt, tonumber(b.w) or t
    end
    local gx, gy = physicsVector(r.gravity, 0, 0)
    -- (Things at rest may sleep unless the world says not: as the original does, as for a body below.)
    r.world = krol.phys_world(l, t, rt, bt, gx, gy, r.inactiveSleep ~= false)
    r.shapesById = r.shapesById or {}
    r.owed = 0
    return r.world
end

function Methods:CreateBody(c)
    c = c or {}
    local r = krol.backing(self)
    local w = physicsWorld(r)
    if not w then return nil end
    local x, y = physicsVector(c.position)
    local id = krol.phys_body(w, x, y, tonumber(c.angle) or 0, tonumber(c.linearDampening or c.linearDamping) or 0,
                              tonumber(c.angularDampening or c.angularDamping) or 0, c.inactiveSleep ~= false,
                              c.fixedAngle and true or false, c.fastMoving and true or false)
    if not id then return nil end
    return setmetatable({ _r = r, _id = id }, BodyMeta)
end
function Methods:DestroyBody(b)
    local r = krol.backing(self)
    if type(b) ~= "table" or not r.world then return end
    local id = rawget(b, "_id")
    for sid, s in pairs(r.shapesById) do
        if s.body == b then r.shapesById[sid] = nil end
    end
    krol.phys_body_free(r.world, id)
end
-- (No script of game 23 makes a joint; the names are kept, and a joint asked for is noted in the log and does
-- nothing.)
-- (Game 21: a joint is a mouse joint, made from the library's definition with its own defaults
-- (5 a second, a damping of 0.7, no greatest force), given `target` (required), `frequency`, `maxForce`, `dampening`
-- (so spelled) where given, the world's time step, `collide` for its connected bodies' touching, and `bodies`
-- (required), whose first and second entries are the two bodies, a missing one standing for the world's ground body.
-- A missing field is an error of the game's words, from the package, naming CreateJoint and the field.
-- The joint's `SetTarget(vector)` moves its target; any other joint kind would refuse it, but none is made. Any other
-- field read is the game's not-a-field error, and setting a field its own error (words from the package).
-- `DestroyJoint(joint)` frees the joint; a later SetTarget on it raises the game's error for an invalid joint.)
local JointMeta = {}
JointMeta.__index = function(j, k)
    if k == "SetTarget" then
        return function(self, v)
            local r = rawget(self, "_r")
            if rawget(self, "_id") == nil then
                local words = krol.program_text("physics-errors", "joint_invalid")
                if words == nil or words == "" then words = "%s: the joint was destroyed" end
                error(string.format(words, "SetTarget"), 2)
            end
            local x, y = physicsVector(v)
            if r.world then krol.phys_joint_target(r.world, rawget(self, "_id"), x, y) end
        end
    end
    -- (Game 21: the first figure is the joint's registered type name, from the package.)
    local words = krol.program_text("field-errors", "no_field")
    if words == nil or words == "" then words = "%s has no field '%s'" end
    error(string.format(words, KrolBoot.jointTypeName(), tostring(k)), 2)
end
function KrolBoot.jointTypeName()
    local name = krol.program_text("physics-errors", "joint_type")
    return (name ~= nil and name ~= "") and name or "PhysicsJoint"
end
JointMeta.__newindex = function()
    local words = krol.program_text("physics-errors", "joint_no_fields")
    error((words ~= nil and words ~= "") and words or "a physics joint has no fields to set", 2)
end
function KrolBoot.jointError(name, a, b)
    local words = krol.program_text("physics-errors", name)
    if words == nil or words == "" then return "CreateJoint needs " .. tostring(b) end
    return (string.gsub(string.gsub(words, "%%s", tostring(a), 1), "%%s", tostring(b), 1))
end
function Methods:CreateJoint(c)
    if not krol.feature.physicsJoints then
        note("Physics:CreateJoint")
        return setmetatable({}, { __index = function() return function() end end })
    end
    local r = krol.backing(self)
    if type(c) ~= "table" or c.target == nil then error(KrolBoot.jointError("joint_needs_one_of", "CreateJoint", "target"), 2) end
    if type(c.bodies) ~= "table" then error(KrolBoot.jointError("joint_needs_field", "CreateJoint", "bodies"), 2) end
    local w = physicsWorld(r)
    if not w then return nil end
    local function bodyId(b) return type(b) == "table" and rawget(b, "_id") or 0 end
    local tx, ty = physicsVector(c.target)
    local step = tonumber(r.timeStep) or (1 / 60)
    if step <= 0 then step = 1 / 60 end
    local id = krol.phys_mouse_joint(w, bodyId(c.bodies[1]), bodyId(c.bodies[2]), tx, ty, tonumber(c.frequency), tonumber(c.dampening),
                                     tonumber(c.maxForce), step, c.collide and true or false)
    if not id then return nil end
    return setmetatable({ _r = r, _id = id }, JointMeta)
end
function Methods:DestroyJoint(j)
    if not krol.feature.physicsJoints then return end
    -- (Game 21: Lua's own check of the argument's type, with the joint's registered type name; the argument counted as
    -- Lua counts it in a method call.)
    if getmetatable(j) ~= JointMeta then
        error("bad argument #1 to 'DestroyJoint' (" .. KrolBoot.jointTypeName() .. " expected, got " .. (j == nil and "no value" or type(j)) .. ")", 2)
    end
    local r = krol.backing(self)
    local id = rawget(j, "_id")
    if r.world and id ~= nil then krol.phys_joint_free(r.world, id) end
    rawset(j, "_id", nil)
end

-- One step of a world: the library steps, then the scripts are told of the touches, then OnStep.
local function physicsStep(u, r, seconds)
    local hits = krol.phys_step(r.world, seconds, tonumber(r.iterationCount) or 10)
    for i = 1, #hits, 6 do
        local s1, s2 = r.shapesById[hits[i]], r.shapesById[hits[i + 1]]
        if s1 and s2 then
            local pt = Vector:New(hits[i + 2], hits[i + 3])
            if hits[i + 5] then
                if type(r.OnContact) == "function" then r.OnContact(u, s1, s2, pt) end
            elseif type(r.OnContactResolved) == "function" then
                r.OnContactResolved(u, s1, s2, pt, hits[i + 4])
            end
        end
    end
    if type(r.OnStep) == "function" then r.OnStep(u, seconds) end
end

local function physicsRun(u, r, ms)
    if not physicsWorld(r) then return end
    local step = tonumber(r.timeStep) or (1 / 60)
    if step <= 0 then step = 1 / 60 end
    r.owed = (r.owed or 0) + ms / 1000
    while r.owed >= step do
        r.owed = r.owed - step
        physicsStep(u, r, step)
    end
end

function work.Physics(u, r, dt)
    if not KrolBoot.works(r) then return end
    local gx, gy = physicsVector(r.gravity, 0, 0)
    if r.world and (gx ~= r.gravityX or gy ~= r.gravityY) then krol.phys_gravity(r.world, gx, gy) end
    r.gravityX, r.gravityY = gx, gy
    -- (Games 26 and 27: the world's clock's first step 0.016 s; see `KrolBoot.clockStep`.)
    local ms = KrolBoot.clockStep(r.clockRun, dt)
    r.clockRun = (r.clockRun or 0) + ms / 1000
    physicsRun(u, r, ms)
end

function Methods:FastForward(seconds)
    local r = krol.backing(self)
    seconds = tonumber(seconds) or 0
    if r.kind == "Physics" then
        physicsRun(self, r, seconds * 1000)
    elseif r.kind == "Particle" and r.stageList and work.particleFastForward then
        work.particleFastForward(self, r, seconds)
    elseif work.Particle then
        -- (A particle system is run on by its own frames' work, a sixtieth of a second at a time.)
        local ms = 1000 / 60
        for _ = 1, math.floor(seconds * 1000 / ms + 0.5) do work.Particle(self, r, ms) end
    end
end

end

