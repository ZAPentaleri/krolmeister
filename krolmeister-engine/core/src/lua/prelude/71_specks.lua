-- Part of the Krolmeister Project (2019-2026).
-- ── specks ────────────────────────────────────────────────────────────────
-- Specks of a picture thrown out at a rate (so many a second) while the record is active. The record's own
-- Emit gives each speck its place, its speed, a turn, a size, a color, its part of the picture and when it
-- dies; the record's stages then work on every speck each frame. As the original does: a force pushes
-- it; drag slows it by its speed times the first number and its speed squared times the second; fade takes its
-- color from the one it was born with to that color plus the stage's four numbers (opacity, red, green,
-- blue) over its life; and scale takes its size from the one it was born with to that size times the stage's
-- number, over its life.
-- Games 22 to 25 and 01R's specks are made otherwise: a record with stages added by name (`AddVelocity`, `AddPath` and
-- so on), each read and set by that name afterward (`ps.pathStage.position = ...`). As the scripts use them (the
-- calligraphy brush and the closing snow):
-- - the record: `ovl`, `frequency` (specks a second), `life` (seconds), `paused` (time stands still but for
--   `FastForward`), `fastForward` (seconds run at once when it starts), `perspective` (a perspective matrix:
--   the specks are then in a space seen through it), and `timestep`, read by the brush;
-- - stages made as a speck is made (or, in games 22 to 25 and 01R given `init`, on the room's slots):
--   Velocity {minSpeed, maxSpeed, direction,
--   azimuthVariance, inclinationVariance}, Angle {min, max}, Scale {min, max}, Sources {rects...}, Color {base},
--   PositionPerspective {min, max, fovy, aspectRatio, zN, zF}; Path {position, alpha, scale} makes specks where its
--   position is, along the way from where it was at the last step;
-- - the others act every step: Force {vector}, Drag {factor}, Turbulence {factor}, Fade {start, duration, alpha1,
--   alpha2}.
-- Besides: a step is a thirtieth of a second (`timestep`); the brush sets its frequency to so many specks over one
-- step and runs one step, so the specks of a step are laid evenly along the path's way; Fade's start and duration are
-- shares of a speck's life; Drag takes its factor off the speed once a step; Turbulence nudges the speed by up to its
-- factor of itself, at random; a perspective space has the eye at its origin looking along z, with y upward, and
-- PositionPerspective's x and y are shares of the view's half width and height at the depth, its z (outside games 22 to
-- 25 and 01R, whose depth is settled: see stageOn) a share of the way from the near plane to the far one; game 22 gives
-- its stages as a list in the record's making (see `KrolBoot.stagesFromList`); a speck's size is its picture's at its
-- scale, seen at its depth. Outside games 22 to 25 and 01R and games 26 to 32 at most 2,500 specks are kept: where a
-- system would keep more, an even share of those it makes is made. Games 22 to 25 and 01R and
-- games 26 to 32: no limit, the room doubled as needed, and the stages' work as the originals do it (see `takesInit`).
do
local stageKinds = { "Velocity", "Angle", "Scale", "Sources", "PositionPerspective", "Position", "Color", "Fade", "Drag", "Force", "Turbulence", "Path" }
-- (Games 26 to 32: one particle system, game 32's (see `KrolBoot.stagesAtMaking` below); games 26 to 31 share one, the
-- same in its making, step, Fade, Color and drawing as game 32's, without game 32's five stages more.)
-- (Game 32: five stages more, Rotate, RadialPosition, RadialVelocity, RadialForce and ScaleFade; see
-- `KrolBoot.stagesAtMaking` below.)
if krol.feature.radialSpeckStages then
    for _, kind in ipairs({ "Rotate", "RadialPosition", "RadialVelocity", "RadialForce", "ScaleFade" }) do stageKinds[#stageKinds + 1] = kind end
end
for _, kind in ipairs(stageKinds) do
    Methods["Add" .. kind] = function(self, name, cfg)
        local r = krol.backing(self)
        local st = {}
        for k, v in pairs(type(cfg) == "table" and cfg or {}) do st[k] = v end
        st.krolKind = kind
        r.stageList = r.stageList or {}
        r.stageList[#r.stageList + 1] = st
        if kind == "Path" then st.from = st.position end
        if type(name) == "string" then r[name] = st end
        -- (Games 22 to 25 and 01R and games 26 to 32: a stage given `init` acts on every slot as it is added; see
        -- `takesInit` below.)
        local slots = KrolBoot.speckSlots
        if krol.feature.stageInitOnAdd and slots and slots.takesInit[kind] and (st.init == true or (st.init == "true" and krol.feature.stageInitText)) then
            -- (The first room made works every init stage already added, this one among them.)
            if r.slots == nil or #r.slots == 0 then slots.grow(r, 1) else slots.init(r, st, 1, #r.slots) end
        end
        return st
    end
end
-- (Games 22 to 25 and 01R, as games 24 and 25 do: a stage's `init` is taken only when it is a boolean, so the
-- text "true" (their Snow_SC) leaves it unset and the stage acts as each speck is made.)
local function stageInit(st) return st.init == true or (st.init == "true" and krol.feature.stageInitText) end
-- (As the original does: a Position stage puts a speck at a point picked between its `min` and `max`, each of x, y
-- and z on its own. Games 22 to 25 and 01R and games 26 to 32 so (see `takesInit` below). The other branch, which
-- places a speck again every step, serves no packaged title: no script of games 19, 20 and 21 or the Dossier games adds
-- a Position stage.)
function KrolBoot.speckPlace(p, st, rnd)
    local mn, mx = st.min or Vector.origin, st.max or Vector.origin
    p.x, p.y, p.z = rnd(mn.x or 0, mx.x or 0), rnd(mn.y or 0, mx.y or 0), rnd(mn.z or 0, mx.z or 0)
end
-- (The specks' chance is their own, so that they take nothing from the scripts' `math.random`: games 22 to 25 and 01R
-- so; games 19 to 21 and the Dossier games so (game 21 with the generator of games 22 to 25 and 01R, the others drawing
-- none for specks). Games 26 to 32: the speck stages draw one word of the game's twister over 2^32; in games 26, 27, 28
-- and 32 nothing else draws on it (a source of their own), in games 29, 30 and 31 the sound records' volume and pitch
-- variances draw on the same one, so there the specks share `krol.uniform`.)
local seed = 1
local shareTwister = krol.feature.specksShareTwister
local function chance()
    if shareTwister then return krol.uniform() end
    seed = (seed * 1103515245 + 12345) % 2147483648
    return seed / 2147483648
end
local function rnd(a, b) return a + (b - a) * chance() end
local function seeAt(r, p)
    -- (Where a speck in a perspective space lies on the screen, and how much smaller its depth makes it.)
    local persp = r.perspective
    -- (Games 22 to 25 and 01R, as game 25 does: the specks are drawn through the perspective, then the screen's
    -- matrix made from the device's size (half the width and height, y downward, moved to the middle), then the
    -- record's own transform. The device's size is the width and height of the boot script's viewport
    -- `location`, in the scripts' own figures, with no move by its left and top (640 by 385 when none is given). In
    -- game 25 a speck is a quad of its frame's size times its scale, turned by its angle, then
    -- seen through the perspective: so it is the matrix's second diagonal times H/2 over the depth down, and its first
    -- diagonal times W/2 over the depth across (the last returned).)
    local m4 = krol.feature.specksThroughPerspective and isValue(persp) and krol.backing(persp).m4 or nil
    if m4 then
        local vl = (KrolBoot.viewportConfig or {}).location
        local W, H = 640, 385
        if isValue(vl) then W, H = (vl.right or 0) - (vl.left or 0), (vl.bottom or 0) - (vl.top or 0) end
        local x, y, z = p.x or 0, p.y or 0, p.z or 0
        local hx = x * m4[1] + y * m4[5] + z * m4[9] + m4[13]
        local hy = x * m4[2] + y * m4[6] + z * m4[10] + m4[14]
        local hw = x * m4[4] + y * m4[8] + z * m4[12] + m4[16]
        if math.abs(hw) < 1e-6 then hw = 1e-6 end
        local sx, sy = (hx / hw + 1) * W / 2, (1 - hy / hw) * H / 2
        local t = r.transform
        if getmetatable(t) == Matrix then sx, sy = sx * t.a + sy * t.c + t.tx, sx * t.b + sy * t.d + t.ty end
        return sx, sy, m4[6] * H / 2 / math.max(1e-3, hw), m4[1] * W / 2 / math.max(1e-3, hw)
    end
    local fovy = persp and tonumber(persp.fovy) or math.pi / 2
    local aspect = persp and tonumber(persp.aspect) or (Viewport.size.width / math.max(1, Viewport.size.height))
    local yScale = 1 / math.tan(fovy / 2)
    local z = math.max(1e-3, p.z or 1)
    local w, h = Viewport.size.width, Viewport.size.height
    local nx, ny = p.x * yScale / aspect / z, p.y * yScale / z
    local k = yScale * h / 2 / z
    return (nx + 1) / 2 * w, (1 - ny) / 2 * h, k, k
end
-- (Games 22 to 25 and 01R: the stages that take `init` (Position, Velocity, Angle, Scale, Color and
-- Sources) act in one of two ways. Given `init`, the stage acts once on every slot of the system's room for specks,
-- when it is added and on the slots added when the room grows, and a speck made in a slot keeps what that slot had, a
-- slot used before keeping what its last speck left; without `init`, it acts once on each speck as it is made. Only
-- Force, Drag, Turbulence, Fade and Path act every step. A step drops the specks whose time is up, works the stages
-- that act every step, moves the specks, and then makes the new ones. The room starts at 1024 slots and is doubled
-- whenever a speck would not fit, with no limit.)
local takesInit = { Position = true, Velocity = true, Angle = true, Scale = true, Color = true, Sources = true }
-- (Game 32: the same six, and RadialPosition and RadialVelocity, act only as a speck is made (or on the slots, given
-- `init`), never each step; Rotate acts as a speck is made and each step, and reads no `init`;
-- RadialForce, ScaleFade and Fade act each step, reading no `init` either. A step of game 32's system is 1/30 of a
-- second, its speeds kept per step (here per second, moved by the step's seconds: the same). Its system is
-- games 22 to 25 and 01R's: the slots a ring of room 1024 doubled as needed with no limit, the init stages worked on
-- the slots, a step dropping the specks whose time is up, setting every acceleration to zero, working the stages,
-- moving the specks (the speed gains the acceleration, the place the speed) and then making the new ones. Its own first
-- stage keeps each speck's share of its life, set to minus one step's share as the speck is made and moved on by one
-- step's share before the other stages each step, so a speck's first step reads 0.)
local stagesAtMaking = { made = { Position = true, Velocity = true, Angle = true, Scale = true, Color = true, Sources = true,
                            RadialPosition = true, RadialVelocity = true, Rotate = true } }
KrolBoot.stagesAtMaking = stagesAtMaking
if krol.feature.radialSpeckStages then takesInit.RadialPosition, takesInit.RadialVelocity = true, true end
-- (Games 26 to 32: PositionPerspective acts as Position does, given `init` on the slots as it is added and on the slots
-- the room grows by, otherwise once on each speck as it is made; never each step. The other stages that take `init`
-- there are the six above.)
if krol.feature.speckStagesAtMaking then
    takesInit.PositionPerspective = true
    stagesAtMaking.made.PositionPerspective = true
end
-- (As a speck is made. Rotate: its turning speed `angleV` picked between `min` and `max` (0 and 0 if not given).
-- RadialPosition: a point around `center` ((1, 1) if not given), at a distance between min.x and max.x and an angle
-- between min.y and max.y (0 if not given), the distance taken as min.x + (max.x - min.x) times the square root of a
-- random share of (max.x - min.x) / max.x, the angle at random between, and its depth 0. RadialVelocity: a speed
-- between `minSpeed` and `maxSpeed` (0 if not given) along the way from `center` ((0, 0) if not given) to the speck,
-- that way made of length 1 (none when the speck is on the center), its depth's speed 0.)
function stagesAtMaking.make(st, p, chance)
    local kind = st.krolKind
    if kind == "Rotate" then
        local lo, hi = tonumber(st.min) or 0, tonumber(st.max) or 0
        p.angleV = lo + (hi - lo) * chance()
    elseif kind == "RadialPosition" then
        local c, mn, mx = st.center, st.min, st.max
        local cx, cy = c and tonumber(c.x) or 1, c and tonumber(c.y) or 1
        local r0, a0 = mn and tonumber(mn.x) or 0, mn and tonumber(mn.y) or 0
        local r1, a1 = mx and tonumber(mx.x) or 0, mx and tonumber(mx.y) or 0
        local far = r0 + (r1 - r0) * math.sqrt(chance() * ((r1 - r0) / r1))
        local turn = a0 + (a1 - a0) * chance()
        p.x, p.y, p.z = cx + math.cos(turn) * far, cy + math.sin(turn) * far, 0
    elseif kind == "RadialVelocity" then
        local c = st.center
        local dx, dy = p.x - (c and tonumber(c.x) or 0), p.y - (c and tonumber(c.y) or 0)
        local len = math.sqrt(dx * dx + dy * dy)
        if len ~= 0 then dx, dy = dx / len, dy / len end
        local lo, hi = tonumber(st.minSpeed) or 0, tonumber(st.maxSpeed) or 0
        local speed = lo + (hi - lo) * chance()
        p.vx, p.vy, p.vz = dx * speed, dy * speed, 0
    end
end
-- (Each step, `lived` the speck's share of its life. Rotate: the angle moves on by `angleV`, then angleV becomes
-- angleV times `drag` plus or minus `turbulence` (the sign at random, even odds; 0 for any not given). RadialForce: the
-- speed gains `factor` a second squared along the way from `center` to the speck (made of length 1; none on the
-- center). ScaleFade: with s the share less `start` over `duration` (0 and 1 if not given), only while s lies within 0
-- and 1, the scale becomes scale1 + s (scale2 - scale1) (0 and 1 if not given). Fade: the same s, and the opacity
-- becomes alpha1 + s (alpha2 - alpha1) cut toward zero (0 and 255 if not given), not scaled by the speck's own.)
function stagesAtMaking.step(st, p, lived, seconds, chance)
    local kind = st.krolKind
    if kind == "Rotate" then
        local v = p.angleV or 0
        p.angle = (p.angle or 0) + v
        local nudge = tonumber(st.turbulence) or 0
        if chance() >= 0.5 then nudge = -nudge end
        p.angleV = v * (tonumber(st.drag) or 0) + nudge
    elseif kind == "RadialForce" then
        local c = st.center
        local dx, dy = p.x - (c and tonumber(c.x) or 0), p.y - (c and tonumber(c.y) or 0)
        local len = math.sqrt(dx * dx + dy * dy)
        if len ~= 0 then dx, dy = dx / len, dy / len end
        local f = (tonumber(st.factor) or 0) * seconds
        p.vx, p.vy = p.vx + dx * f, p.vy + dy * f
    elseif kind == "ScaleFade" or kind == "Fade" then
        local s = (lived - (tonumber(st.start) or 0)) / (tonumber(st.duration) or 1)
        if s >= 0 and s <= 1 then
            if kind == "ScaleFade" then
                local s1, s2 = tonumber(st.scale1) or 0, tonumber(st.scale2) or 1
                p.scale = s1 + s * (s2 - s1)
            else
                local a1, a2 = tonumber(st.alpha1) or 0, tonumber(st.alpha2) or 255
                local a = a1 + s * (a2 - a1)
                p.a = a >= 0 and math.floor(a) or math.ceil(a)
            end
        end
    end
end
local function freshSlot()
    return { x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0, scale = 1, angle = 0, a = 255, r = 255, g = 255, b = 255 }
end
local stageOn  -- (defined below: one stage's work on one speck as it is made, or on a slot)
local function initSlots(r, st, from, to)
    for i = from, to do stageOn(r, st, r.slots[i], 0) end
end
local function growSlots(r, want)
    r.slots = r.slots or {}
    local cap = #r.slots
    local newCap = cap == 0 and 1024 or cap
    while newCap < want do newCap = newCap * 2 end
    if newCap == cap then return end
    for i = cap + 1, newCap do r.slots[i] = freshSlot() end
    for _, st in ipairs(r.stageList or {}) do
        if takesInit[st.krolKind] and stageInit(st) then initSlots(r, st, cap + 1, newCap) end
    end
end
KrolBoot.speckSlots = { grow = growSlots, init = initSlots, takesInit = takesInit }
-- (The room grown for a ring of slots (see emitSpeck), as in games 22 to 25 and 01R: the room doubles while the specks
-- would not fit; only the live specks carry over, to the first slots in the order made; every slot after them, the old
-- dead ones included, is made fresh and worked by the init stages from the live count on.)
function KrolBoot.speckSlots.ringGrow(r, want)
    local cap = #(r.slots or {})
    local first = r.ringFirst or 0
    local live = #(r.particles or {})
    local newCap = cap == 0 and 1024 or cap
    while newCap < want do newCap = newCap * 2 end
    local slots = {}
    for i = 0, live - 1 do slots[i + 1] = r.slots[(first + i) % cap + 1] end
    for i = live + 1, newCap do slots[i] = freshSlot() end
    r.slots, r.ringFirst = slots, 0
    for _, st in ipairs(r.stageList or {}) do
        if takesInit[st.krolKind] and stageInit(st) then initSlots(r, st, live + 1, newCap) end
    end
end
-- (Game 22: a particle record has no AddX methods; it gives its stages as the list `stages` of `AR:Particle{...}`, each
-- entry naming its kind by `name` and holding its own fields, made in the list's order.
-- The kinds are those below; a name of no kind is an error as the record is made, its words the game's (not
-- placed by the packager, left). The planeCollision stage bounces the specks off its plane in game 22 (see
-- `KrolBoot.planeCollide`); the revolve and script stages are kept and do nothing, no script of game 22 naming
-- them; in games 23 to 01R the planeCollision's work is left.)
KrolBoot.stageKinds = { position = "Position", positionPerspective = "PositionPerspective", velocity = "Velocity",
    angle = "Angle", scale = "Scale", color = "Color", sources = "Sources", script = "Script", drag = "Drag",
    fade = "Fade", turbulence = "Turbulence", force = "Force", planeCollision = "PlaneCollision", revolve = "Revolve" }
-- (Game 22: a planeCollision stage has `position` (default the origin), `normal` (default (0, 1, 0), made of length 1),
-- `elasticity` (default 0.5) and `friction` (default 0), each of the last two held to 0..1. Each step, a speck below
-- the plane, (p - position) . normal < 0, is put back on it, and its speed keeps the part along the plane less
-- friction's share while the part across it is turned back, scaled by elasticity.)
function KrolBoot.planeCollide(p, st)
    local at, n = st.position or {}, st.normal or {}
    local nx, ny, nz = tonumber(n.x) or 0, tonumber(n.y) or 0, tonumber(n.z) or 0
    if st.normal == nil then nx, ny, nz = 0, 1, 0 end
    local len = math.sqrt(nx * nx + ny * ny + nz * nz)
    if len > 0 then nx, ny, nz = nx / len, ny / len, nz / len end
    local d = (p.x - (tonumber(at.x) or 0)) * nx + (p.y - (tonumber(at.y) or 0)) * ny + ((p.z or 0) - (tonumber(at.z) or 0)) * nz
    if d >= 0 then return end
    local e = math.max(0, math.min(1, tonumber(st.elasticity) or 0.5))
    local f = math.max(0, math.min(1, tonumber(st.friction) or 0))
    p.x, p.y, p.z = p.x - d * nx, p.y - d * ny, (p.z or 0) - d * nz
    local vz = p.vz or 0
    local vn = p.vx * nx + p.vy * ny + vz * nz
    local tx, ty, tz = p.vx - vn * nx, p.vy - vn * ny, vz - vn * nz
    p.vx, p.vy, p.vz = tx - f * tx - e * vn * nx, ty - f * ty - e * vn * ny, tz - f * tz - e * vn * nz
end
function KrolBoot.stagesFromList(r)
    r.stageList = {}
    for _, entry in ipairs(r.stages) do
        local given = type(entry) == "table" and entry or {}
        -- (The entry's name is compared with each kind's ignoring case.)
        local kind
        if type(given.name) == "string" then
            local low = given.name:lower()
            for name, k in pairs(KrolBoot.stageKinds) do
                if name:lower() == low then kind = k end
            end
        end
        -- (Game 22: a stage without a string name, and one whose name matches no stage, raise the game's words, from
        -- the package, as the Lua library raises an error: the place of the script that made the record before them
        -- (level 4 from here: this, the record's making, the maker's tail call, the script).)
        if not kind then
            if type(given.name) ~= "string" then
                local lead, rest = krol.program_text("particle-errors", "field_lead"), krol.program_text("particle-errors", "stage_string")
                if lead ~= "" and rest ~= "" then error(lead .. "name'" .. rest, 4) end
            else
                local words = krol.program_text("particle-errors", "unknown_stage")
                if words ~= "" then error(string.format(words, given.name), 4) end
            end
            error(tostring(given.name), 4)
        end
        local st = {}
        for k, v in pairs(given) do st[k] = v end
        st.krolKind = kind
        r.stageList[#r.stageList + 1] = st
    end
    -- (As the AddX stages given `init` do: the first room made works every init stage.)
    for _, st in ipairs(r.stageList) do
        if takesInit[st.krolKind] and stageInit(st) then
            growSlots(r, 1)
            break
        end
    end
end
local function emitSpeck(u, r, at)
    local ringWithForces = krol.feature.speckRingWithForces
    -- (Games 22 to 25 and 01R's ring of slots, games 26 to 32's too; see `stagesAtMaking`.)
    local ring = ringWithForces or krol.feature.speckStagesAtMaking
    local p
    if ring then
        -- (As game 25 does: the slots are a ring, the live specks from `ringFirst` on in the order made;
        -- a new speck takes the slot after the last live one, (first + count) mod the room, and only its age is set
        -- anew, every other field what that slot's last speck left.)
        local live = #r.particles
        if live + 1 > #(r.slots or {}) then KrolBoot.speckSlots.ringGrow(r, live + 1) end
        p = r.slots[((r.ringFirst or 0) + live) % #r.slots + 1]
        p.born, p.life = r.clock, tonumber(r.life) or 1
    else
        p = freshSlot()
        p.born, p.life = r.clock, tonumber(r.life) or 1
    end
    for _, st in ipairs(r.stageList) do
        local kind = st.krolKind
        if ringWithForces then
            if kind == "Path" or kind == "PositionPerspective" or (takesInit[kind] and not stageInit(st)) then stageOn(r, st, p, at) end
        elseif krol.feature.speckStagesAtMaking then
            -- (Rotate reads no `init`: it acts on every speck made.)
            if kind == "Path" or kind == "Rotate" or (stagesAtMaking.made[kind] and not stageInit(st)) then
                stageOn(r, st, p, at)
            end
        else
            if kind == "Path" or stageInit(st) or kind == "PositionPerspective" or kind == "Position" then stageOn(r, st, p, at) end
        end
    end
    p.a0 = p.a
    local list = r.particles
    if ring or #list < 2500 then list[#list + 1] = p end
end
function stageOn(r, st, p, at)
    local kind = st.krolKind
    do
        if kind == "Path" then
            local from, to = st.from or st.position, st.position
            if from and to then p.x, p.y = from.x + (to.x - from.x) * at, from.y + (to.y - from.y) * at end
            p.a = 255 * (tonumber(st.alpha) or 1)
            p.scale = tonumber(st.scale) or p.scale
        else
            if kind == "Rotate" or kind == "RadialPosition" or kind == "RadialVelocity" then
                stagesAtMaking.make(st, p, chance)
            elseif kind == "Position" then
                KrolBoot.speckPlace(p, st, rnd)
            elseif kind == "Velocity" then
                local d = st.direction or Vector:New(0, 1, 0)
                local len = math.sqrt((d.x or 0) ^ 2 + (d.y or 0) ^ 2 + (d.z or 0) ^ 2)
                local dx, dy, dz = 0, 1, 0
                if len > 0 then dx, dy, dz = d.x / len, d.y / len, (d.z or 0) / len end
                local az = (tonumber(st.azimuthVariance) or 0) * (chance() * 2 - 1)
                local inc = (tonumber(st.inclinationVariance) or 0) * (chance() * 2 - 1)
                dx, dz = dx * math.cos(az) - dz * math.sin(az), dx * math.sin(az) + dz * math.cos(az)
                dx, dy = dx * math.cos(inc) - dy * math.sin(inc), dx * math.sin(inc) + dy * math.cos(inc)
                local speed = rnd(tonumber(st.minSpeed) or 0, tonumber(st.maxSpeed) or tonumber(st.minSpeed) or 0)
                p.vx, p.vy, p.vz = dx * speed, dy * speed, dz * speed
            elseif kind == "Angle" then
                p.angle = rnd(tonumber(st.min) or 0, tonumber(st.max) or 0)
            elseif kind == "Scale" then
                p.scale = rnd(tonumber(st.min) or 1, tonumber(st.max) or tonumber(st.min) or 1)
            elseif kind == "Sources" then
                if #st > 0 then p.source = st[math.floor(chance() * #st) + 1] end
            elseif kind == "Color" and isValue(st.base) then
                p.r, p.g, p.b = st.base.r, st.base.g, st.base.b
                -- (Games 22 to 25 and 01R, as game 25 does: red, green and blue are the base's times a brightness
                -- picked between the stage's min and max, in whole 256ths (the stage's maker sets min and max to 1).
                -- Games 22, 23, 24 and 01R: the stage has no min or max, every speck takes the base as it is (game 24's
                -- snow, Snow_SC, base white: white specks). Game 32: as game 25's, the opacity the base's (its snow,
                -- Eddy_Snow_SC, gives min and max). In 25 and 32 a min or max not given replaces the maker's 1 with a
                -- stack local that is never filled: leftover memory, so by DD-031 the float
                -- sentinel, a quiet NaN (game/leftover.h's kFloat). The original's own conversion turns NaN x 255 into
                -- the integer indefinite, which its masks bring to 0 in every channel: black specks of the base's
                -- opacity. No script of 25 or 32 makes such a stage (25's copy of Snow_SC is never included).)
                local nan = 0 / 0
                local lo, hi = tonumber(st.min) or nan, tonumber(st.max) or nan
                if krol.feature.speckColorByChance then
                    local k = math.floor((lo + chance() * (hi - lo)) * 255)
                    if k ~= k then k = 0 end
                    p.r = math.floor((st.base.r or 0) * k / 256)
                    p.g = math.floor((st.base.g or 0) * k / 256)
                    p.b = math.floor((st.base.b or 0) * k / 256)
                end
                -- (Games 22 to 32 and 01R: set, as a slot may be used again; a fresh speck's opacity is whole, so it
                -- comes to the same.)
                if krol.feature.speckAlphaSet then p.a = st.base.a else p.a = p.a * st.base.a / 255 end
            elseif kind == "PositionPerspective" then
                local mn, mx = st.min or Vector.origin, st.max or Vector.origin
                local zN, zF = tonumber(st.zN) or 1, tonumber(st.zF) or 1000
                local z
                if not krol.feature.speckDepthSquareRoot then
                    z = zN + (zF - zN) * rnd(mn.z or 0, mx.z or 0)
                else
                    -- (Games 22 to 25 and 01R, as game 25 does: the depth between the near and far shares, n0 and f0,
                    -- is sqrt(n0^2 + (1 - u^2)(f0^2 - n0^2)) for one random u, not even between them.)
                    local n0, f0 = zN + (mn.z or 0) * (zF - zN), zN + (mx.z or 0) * (zF - zN)
                    local u = chance()
                    z = math.sqrt(math.max(0, n0 * n0 + (1 - u * u) * (f0 * f0 - n0 * n0)))
                end
                local yScale = 1 / math.tan((tonumber(st.fovy) or math.pi / 2) / 2)
                local aspect = tonumber(st.aspectRatio) or 1
                p.x = rnd(mn.x or 0, mx.x or 0) * z * aspect / yScale
                p.y = rnd(mn.y or 0, mx.y or 0) * z / yScale
                p.z = z
            end
        end
    end
end
local function emitOwed(u, r, seconds)
    if KrolBoot.works(r) or r.forced then
        r.owed = (r.owed or 0) + (tonumber(r.frequency) or 0) * seconds
        local n = math.floor(r.owed)
        r.owed = r.owed - n
        for i = 1, n do emitSpeck(u, r, i / n) end
    end
end
local function stepSpecks(u, r, seconds)
    r.clock = (r.clock or 0) + seconds
    -- (Games 22 to 25 and 01R: the new specks are made after the step's move; see above.)
    local ringWithForces = krol.feature.speckRingWithForces
    -- (Games 26 to 32's system is games 22 to 25 and 01R's: see `stagesAtMaking`.)
    local ring = ringWithForces or krol.feature.speckStagesAtMaking
    if (r.krolActive or r.forced) and not ring then
        r.owed = (r.owed or 0) + (tonumber(r.frequency) or 0) * seconds
        local n = math.floor(r.owed)
        r.owed = r.owed - n
        -- (Where more would live at once than are kept, a share of them is made, evenly: the snow asks for 18,000.)
        -- (Only a system that runs on by itself: a paused one, as the brush is, makes its specks when run on by its
        -- script, a few at a time, and keeps them for good.)
        local share = r.paused and 1 or math.min(1, 2500 / math.max(1, (tonumber(r.frequency) or 0) * (tonumber(r.life) or 1)))
        for i = 1, n do
            if share >= 1 or chance() < share then emitSpeck(u, r, i / n) end
        end
    end
    if not ring then
        for _, st in ipairs(r.stageList) do
            if st.krolKind == "Path" then st.from = st.position end
        end
    end
    -- What each stage does to a living speck this step, settled once for the step, as the first living speck is
    -- met: the stages and their numbers stay as they are while the specks are worked. Each entry is a kind of work
    -- and its stage's numbers, in the stages' order.
    local work, works = nil, 0
    local function settleWork()
        work = {}
        local atMaking = krol.feature.speckStagesAtMaking
        for _, st in ipairs(r.stageList) do
            local kind = st.krolKind
            local entry
            if ring and takesInit[kind] then
                -- (these act only as a speck is made, or on the slots: see above)
            elseif atMaking and (kind == "Rotate" or kind == "RadialForce" or kind == "ScaleFade" or kind == "Fade") then
                entry = { "made", st }
            elseif atMaking and stagesAtMaking.made[kind] then
                -- (games 26 to 32: these act only as a speck is made: see `stagesAtMaking`)
            elseif not stageInit(st) then
                if kind == "Force" and st.vector and ringWithForces then
                    entry = { "pull", st.vector.x * seconds, st.vector.y * seconds, (st.vector.z or 0) * seconds }
                elseif kind == "Force" and st.vector then
                    entry = { "push", st.vector.x * seconds, st.vector.y * seconds, (st.vector.z or 0) * seconds }
                elseif kind == "Force" and ringWithForces then
                    -- (Games 22 to 25 and 01R, as game 22 does: a force given no vector adds (0, -1, 0) to the speck's
                    -- acceleration each step, not scaled as a vector given is (by one over 900, a thirtieth of a
                    -- second squared): so -900 a second squared here.)
                    entry = { "fall", 900 * seconds }
                elseif kind == "Position" then
                    entry = { "place", st }
                elseif kind == "PlaneCollision" and krol.feature.speckPlaneCollision then
                    entry = { "plane", st }
                elseif kind == "Drag" then
                    entry = { "drag", tonumber(st.factor) or 1 }
                elseif kind == "Turbulence" then
                    entry = { "stir", (tonumber(st.factor) or 0) * seconds }
                elseif kind == "Fade" then
                    if krol.feature.speckFadeUnscaled then
                        -- (Game 22: its Fade holds only `in`, `start` (0) and `duration` (1).
                        -- With s the speck's share of its life less `start`, over `duration`, and only while s lies
                        -- within 0 to 1, the alpha is set to 255 s rounded with `in`, else 255 - 255 s rounded: not
                        -- scaled by the alpha the speck was made with; outside 0 to 1 it is left as it is.)
                        entry = { "fadeWhole", tonumber(st.start) or 0, tonumber(st.duration) or 1, st["in"] == true or st["in"] == "true" }
                    else
                        entry = { "fade", tonumber(st.start) or 0, math.max(1e-6, tonumber(st.duration) or 1), tonumber(st.alpha1) or 255,
                                  tonumber(st.alpha2) or 0 }
                    end
                end
            end
            if entry then
                works = works + 1
                work[works] = entry
            end
        end
    end
    local max, min, floor = math.max, math.min, math.floor
    local clock, systemLife = r.clock, tonumber(r.life)
    local stepBehind = krol.feature.speckLifeStepBehind
    local planeCollide, speckPlace, stepMade = KrolBoot.planeCollide, KrolBoot.speckPlace, stagesAtMaking.step
    -- (The list the step before left behind is filled again, so that a step makes no new list.)
    local kept, keptCount = r.krolSpareSpecks or {}, 0
    -- (Games 22 to 25 and 01R, as game 25 does: specks go first in, first out: while the oldest are past the
    -- system's life they are dropped and the ring's first slot moves on; a speck behind a living one stays.)
    local dropping, dropped = ring, 0
    local list = r.particles
    for i = 1, #list do
        local p = list[i]
        local lived = (clock - p.born) / max(1e-6, p.life)
        -- (Games 26 to 32: the share its own first stage keeps, one step behind; see `stagesAtMaking`.)
        if stepBehind then lived = (clock - p.born - seconds) / max(1e-6, p.life) end
        if dropping and clock - p.born >= (systemLife or p.life) then
            dropped = dropped + 1
            lived = nil
        else
            dropping = false
        end
        if lived then
            -- (Games 22 to 25 and 01R, as game 25 does: a stage of the system's own, before the script's, sets every
            -- speck's acceleration to zero each step; a Force adds to it, and the move adds it to the speed.)
            if ring then p.ax, p.ay, p.az = 0, 0, 0 end
            if not work then settleWork() end
            for j = 1, works do
                local w = work[j]
                local what = w[1]
                if what == "fade" then
                    local k = max(0, min(1, (lived - w[2]) / w[3]))
                    local a1 = w[4]
                    p.a = p.a0 * (a1 + (w[5] - a1) * k) / 255
                elseif what == "stir" then
                    local f = w[2]
                    p.vx, p.vy, p.vz = p.vx * (1 + f * (chance() * 2 - 1)), p.vy * (1 + f * (chance() * 2 - 1)), p.vz * (1 + f * (chance() * 2 - 1))
                elseif what == "drag" then
                    local f = w[2]
                    p.vx, p.vy, p.vz = p.vx * f, p.vy * f, p.vz * f
                elseif what == "pull" then
                    p.ax, p.ay, p.az = p.ax + w[2], p.ay + w[3], p.az + w[4]
                elseif what == "push" then
                    p.vx, p.vy, p.vz = p.vx + w[2], p.vy + w[3], p.vz + w[4]
                elseif what == "fall" then
                    p.ay = p.ay - w[2]
                elseif what == "made" then
                    stepMade(w[2], p, lived, seconds, chance)
                elseif what == "place" then
                    speckPlace(p, w[2], rnd)
                elseif what == "plane" then
                    planeCollide(p, w[2])
                elseif what == "fadeWhole" then
                    local s = (lived - w[2]) / w[3]
                    if s >= 0 and s <= 1 then p.a = floor((w[4] and 255 * s or 255 - 255 * s) + 0.5) end
                end
            end
            if ring then p.vx, p.vy, p.vz = p.vx + p.ax, p.vy + p.ay, p.vz + p.az end
            p.x, p.y, p.z = p.x + p.vx * seconds, p.y + p.vy * seconds, p.z + p.vz * seconds
            -- (Games 22 to 25, 32 and 01R: a speck lives out its life whatever its opacity, game 32's own Fade setting
            -- that from 0.)
            if ring or (lived < 1 and p.a > 0) then
                keptCount = keptCount + 1
                kept[keptCount] = p
            end
        end
    end
    for i = #kept, keptCount + 1, -1 do kept[i] = nil end
    r.krolSpareSpecks = list
    if ring then
        -- (The slots of the specks gone stay where they are in the ring, with what those specks left.)
        local cap = #(r.slots or {})
        if cap > 0 then r.ringFirst = ((r.ringFirst or 0) + dropped) % cap end
        r.particles = kept
        emitOwed(u, r, seconds)
        for _, st in ipairs(r.stageList) do
            if st.krolKind == "Path" then st.from = st.position end
        end
        return
    end
    r.particles = kept
end
local function placeSpecks(r)
    -- (The fields draw.Particle reads: where on the screen, how big, of what color. What does not change from speck to
    -- speck is read once.)
    local s = r.particles
    -- (Games 22 to 25 and 01R, as games 25 and 22 do: each speck is turned by its angle (the AddAngle stage's
    -- angleMat) in the vertex fill, whether or not it has a perspective, y upward. With no perspective the turn is
    -- taken the same way, the screen's matrix then being left. Games 26 to 32: each
    -- speck's quad, centered on it, is sized, scaled, turned by its angle on the screen with y downward (so the
    -- other way from games 22 to 25 and 01R's here) and moved to it.)
    local yDown, yUp = krol.feature.speckAngleYDown, krol.feature.speckAngleYUp
    local persp = r.perspective
    -- (Seen through the perspective matrix: see seeAt, whose work this is, done here for every speck at once.)
    local m4 = persp and krol.feature.specksThroughPerspective and isValue(persp) and krol.backing(persp).m4 or nil
    local W, H, m1, m2, m4w, m5, m6, m8, m9, m10, m12, m13, m14, m16
    local moved, ta, tb, tc, td, ttx, tty
    if m4 then
        local vl = (KrolBoot.viewportConfig or {}).location
        W, H = 640, 385
        if isValue(vl) then W, H = (vl.right or 0) - (vl.left or 0), (vl.bottom or 0) - (vl.top or 0) end
        m1, m2, m4w, m5, m6, m8, m9, m10, m12, m13, m14, m16 = m4[1], m4[2], m4[4], m4[5], m4[6], m4[8], m4[9], m4[10], m4[12], m4[13], m4[14], m4[16]
        local t = r.transform
        moved = getmetatable(t) == Matrix
        if moved then ta, tb, tc, td, ttx, tty = t.a, t.b, t.c, t.d, t.tx, t.ty end
    end
    local abs, max = math.abs, math.max
    for i = 1, #s do
        local p = s[i]
        if m4 then
            local x, y, z = p.x or 0, p.y or 0, p.z or 0
            local hx = x * m1 + y * m5 + z * m9 + m13
            local hy = x * m2 + y * m6 + z * m10 + m14
            local hw = x * m4w + y * m8 + z * m12 + m16
            if abs(hw) < 1e-6 then hw = 1e-6 end
            local sx, sy = (hx / hw + 1) * W / 2, (1 - hy / hw) * H / 2
            if moved then sx, sy = sx * ta + sy * tc + ttx, sx * tb + sy * td + tty end
            local scale = p.scale
            p.drawX, p.drawY, p.drawSize, p.drawSizeX = sx, sy, scale * (m6 * H / 2 / max(1e-3, hw)), scale * (m1 * W / 2 / max(1e-3, hw))
        elseif persp then
            local sx, sy, k, kx = seeAt(r, p)
            p.drawX, p.drawY, p.drawSize, p.drawSizeX = sx, sy, p.scale * k, p.scale * kx
        else
            p.drawX, p.drawY, p.drawSize, p.drawSizeX = p.x, p.y, p.scale, p.scale
        end
        if yDown then
            p.drawAngle = -(tonumber(p.angle) or 0)
        else
            p.drawAngle = yUp and tonumber(p.angle) or 0
        end
    end
    r.count = #s
end
local function runSteps(u, r, seconds)
    local step = tonumber(r.timestep) or (1 / 30)
    if step <= 0 then step = 1 / 30 end
    r.stepOwed = (r.stepOwed or 0) + seconds
    while r.stepOwed >= step do
        r.stepOwed = r.stepOwed - step
        stepSpecks(u, r, step)
    end
end
local stagedParticles = {}
function stagedParticles.start(u, r)
    if r.krolSpecksBegan then return end
    r.krolSpecksBegan = true
    r.timestep = tonumber(r.timestep) or (1 / 30)
    local ahead = tonumber(r.fastForward) or 0
    if ahead > 0 then
        r.forced = true
        runSteps(u, r, ahead)
        r.forced = nil
    end
end
function stagedParticles.fastForward(u, r, seconds)
    stagedParticles.start(u, r)
    r.forced = true
    local step = tonumber(r.timestep) or (1 / 30)
    for _ = 1, math.max(1, math.floor(seconds / step + 0.5)) do stepSpecks(u, r, step) end
    r.forced = nil
    placeSpecks(r)
end

-- (Games 23, 24, 25 and 01R: the specks' own start, on the record's first active frame before its script `RunOnce`,
-- runs them on by their `fastForward` time when it is above zero and they are not paused; see `workStream`. Game 22's
-- start is empty.)
function KrolBoot.kindStart.Particle(u, r)
    r.kindBegun = true
    if r.krolSpecksBegan or not krol.feature.specksRunOnAtStart then return end
    -- (Specks given their stages only after this, in `RunOnce`, have had their start already: none run on.)
    if r.paused or not r.stageList then
        r.krolSpecksBegan = true
        r.timestep = tonumber(r.timestep) or (1 / 30)
        return
    end
    stagedParticles.start(u, r)
end
work.particleFastForward = stagedParticles.fastForward
function work.stagedParticles(u, r, dt)
    stagedParticles.start(u, r)
    if not r.paused then runSteps(u, r, dt / 1000) end
    placeSpecks(r)
end
end

function work.Particle(u, r, dt)
    if r.stageList then return work.stagedParticles(u, r, dt) end
    local seconds = dt / 1000
    local list = r.particles
    if r.krolActive and type(r.Emit) == "function" and (tonumber(r.frequency) or 0) > 0 then
        r.owed = r.owed + r.frequency * seconds
        while r.owed >= 1 do
            r.owed = r.owed - 1
            local pos, speed, turn, size, color, source, dies = r.Emit(u, Scene.time)
            if pos and #list < 400 then
                local q = { x = pos.x, y = pos.y, vx = speed and speed.x or 0, vy = speed and speed.y or 0, size = tonumber(size) or 1,
                            a = color and color.a or 255, r = color and color.r or 255, g = color and color.g or 255,
                            b = color and color.b or 255, source = source, born = Scene.time, dies = tonumber(dies) or (Scene.time + 1) }
                q.size0, q.a0, q.r0, q.g0, q.b0 = q.size, q.a, q.r, q.g, q.b
                list[#list + 1] = q
            end
        end
    else
        r.owed = 0
    end
    local stages = type(r.stages) == "table" and r.stages or {}
    local kept = {}
    for i = 1, #list do
        local p = list[i]
        -- (How far through its life the speck is, from zero to one.)
        local lived = p.dies > p.born and math.max(0, math.min(1, (Scene.time - p.born) / (p.dies - p.born))) or 1
        for j = 1, #stages do
            local st = stages[j]
            if st.name == "force" and st.force then
                p.vx = p.vx + st.force.x * seconds
                p.vy = p.vy + st.force.y * seconds
            elseif st.name == "drag" then
                local v = math.sqrt(p.vx * p.vx + p.vy * p.vy)
                local slow = math.max(0, 1 - ((st.c0 or 0) + (st.c1 or 0) * v) * seconds)
                p.vx, p.vy = p.vx * slow, p.vy * slow
            elseif st.name == "fade" and st.color then
                p.a = p.a0 + st.color.x * lived
                p.r = p.r0 + st.color.y * lived
                p.g = p.g0 + st.color.z * lived
                p.b = p.b0 + st.color.w * lived
            elseif st.name == "scale" then
                p.size = math.max(0, p.size0 * (tonumber(st.size) or 1) * lived + (1 - lived) * p.size0)
            end
        end
        p.x = p.x + p.vx * seconds
        p.y = p.y + p.vy * seconds
        if Scene.time < p.dies and p.a > 0 and p.size > 0 then kept[#kept + 1] = p end
    end
    r.particles = kept
    r.count = #kept
end

