-- Part of the Krolmeister Project (2019-2026).
-- ── game 32: Matrix is the scale-turn-move kind ────────────────────────────────────────────────────────────
-- Each value seven singles, sx, sy, the angle (radians; -0 made 0), its sine and cosine, tx, ty. `Matrix:New(sx, sy,
-- angle, tx, ty)` (five numbers, each by Lua's number check) or `Matrix:New(m)` (a copy of one), any other count the
-- game's error naming it; `Matrix.identity` a new (1, 1, 0, 0, 0); `Matrix:Translate(tx, ty)`, `Matrix:Scale(sx, sy)`,
-- `Matrix:Rotate(angle)` the identity with those set. A point carried by one (the Point's TransformCoord): (sx (x cos -
-- y sin) + tx, sy (x sin + y cos) + ty), TransformNormal without tx, ty. `a * b`: the scales multiplied, the angles
-- added, (tx, ty) b's TransformCoord of a's (tx, ty). `==`: sx, sy, angle, tx, ty equal. `Inverse`: 1/sx, 1/sy, -angle,
-- then (tx, ty) less the new matrix's TransformNormal of the old ones. Drawn as the original draws one: scaling, then
-- turn about z, then move (row vectors): the value's flat parts a, b, c, d, tx, ty, which the prelude draws by (equal
-- to the TransformCoord above only when sx = sy; both are the original's). Its internal makers (Translation,
-- RotateAngle, which the original lacks) give the same kind for the prelude's own use. The type has no `__tostring`
-- (Lua's own form) and no field a script can read but Inverse; the pointer's hit carries the point by
-- `KrolBoot.srtCarry` (framework/25_hotspots_and_kinds.lua's `ui.hit`).
if krol.feature.matrixScaleTurnMove then
    local f = krol.single
    local function srt(sx, sy, angle, tx, ty)
        sx, sy, angle, tx, ty = f(sx), f(sy), f(angle), f(tx), f(ty)
        if angle == 0 then angle = 0 end
        local sn, cs = f(math.sin(angle)), f(math.cos(angle))
        local m = matrix(f(sx * cs), f(sx * sn), f(-sy * sn), f(sy * cs), tx, ty)
        krol.backing(m).krolSrt = { sx, sy, angle, sn, cs, tx, ty }
        return m
    end
    -- (A flat matrix the prelude made before this kind took over, read as one.)
    local function srtOf(m)
        local s = krol.backing(m).krolSrt
        if s then return s end
        local angle = math.atan2(m.b, m.a)
        return { math.sqrt(m.a * m.a + m.b * m.b), math.sqrt(m.c * m.c + m.d * m.d), angle, math.sin(angle),
                 math.cos(angle), m.tx, m.ty }
    end
    local function carry(s, x, y, moved)
        local nx = x * s[1] * s[5] - s[1] * y * s[4]
        local ny = y * s[2] * s[5] + x * s[2] * s[4]
        if moved then nx, ny = nx + s[6], ny + s[7] end
        return f(nx), f(ny)
    end
    function KrolBoot.srtCarry(m, x, y, moved) return carry(srtOf(m), x, y, moved) end
    function Matrix:New(...)
        local n = select("#", ...)
        if n == 5 then
            local v = { ... }
            for i = 1, 5 do
                if tonumber(v[i]) == nil then KrolBoot.typeError(2, i, "New", "number", v[i], true) end
                v[i] = tonumber(v[i])
            end
            return srt(v[1], v[2], v[3], v[4], v[5])
        end
        if n == 1 then
            local m = ...
            if debug.getmetatable(m) ~= Matrix then KrolBoot.typeError(2, 1, "New", KrolBoot.typeName("srt", "Matrix"), m, true) end
            local s = srtOf(m)
            return srt(s[1], s[2], s[3], s[6], s[7])
        end
        local w = krol.program_text("srt", "make_count")
        error(string.format((w ~= nil and w ~= "") and w or "a matrix is made of 5 numbers or 1 matrix, not %i", n), 2)
    end
    Matrix.identity = nil
    freshConstants(Matrix, { identity = function() return srt(1, 1, 0, 0, 0) end })
    -- (Whether the function `level` calls up from the one asking (2: the caller of the asker) is a script's, not the
    -- prelude's own code, whose chunks are named with "=".)
    local function fromScript(level)
        return string.sub(tostring((debug.getinfo(level + 1, "S") or {}).source), 1, 1) ~= "="
    end
    -- (Translate, Scale and Rotate: the helper first by Lua's type check (a call with a dot and no helper is Lua's
    -- argument error), then each number by Lua's number check (a text holding a number taken as it), no defaults.
    -- Counted as Lua counts a method's arguments.)
    local function helperType()
        local w = krol.program_text("srt", "helper_type")
        return (w ~= nil and w ~= "") and w or "a matrix helper"
    end
    local function srtArgs(name, n, ...)
        local method = (debug.getinfo(2, "n") or {}).namewhat == "method"
        local given = select("#", ...)
        local out = { ... }
        if out[1] ~= Matrix then KrolBoot.typeError(3, 1, name, helperType(), out[1], given >= 1) end
        for i = 2, n + 1 do
            local v = tonumber(out[i])
            if type(out[i]) ~= "number" and not (type(out[i]) == "string" and v ~= nil) then
                KrolBoot.typeError(3, method and i - 1 or i, name, "number", out[i], given >= i)
            end
            out[i] = v
        end
        return out[2], out[3]
    end
    function Matrix.Translate(...)
        local tx, ty = srtArgs("Translate", 2, ...)
        return srt(1, 1, 0, tx, ty)
    end
    function Matrix.Scale(...)
        local sx, sy = srtArgs("Scale", 2, ...)
        return srt(sx, sy, 0, 0, 0)
    end
    function Matrix.Rotate(...)
        local angle = srtArgs("Rotate", 1, ...)
        return srt(1, 1, angle, 0, 0)
    end
    -- (The prelude's own makers, which the original lacks, keep taking what they are given.)
    function Matrix:Translation(tx, ty) return srt(1, 1, 0, tonumber(tx) or 0, tonumber(ty) or 0) end
    function Matrix:RotateAngle(_, angle) return srt(1, 1, tonumber(angle) or 0, 0, 0) end
    -- (`*`: both operands by Lua's type check, a metamethod named '?' in its error; the prelude's own products keep
    -- their own way with a value that is not a matrix.)
    Matrix.__mul = function(a, b)
        local srtName = KrolBoot.typeName("srt", "Matrix")
        if debug.getmetatable(a) ~= Matrix and fromScript(2) then KrolBoot.typeError(2, 1, "?", srtName, a, true) end
        if debug.getmetatable(b) ~= Matrix and fromScript(2) then KrolBoot.typeError(2, 2, "?", srtName, b, true) end
        if debug.getmetatable(a) ~= Matrix then return b end
        if debug.getmetatable(b) ~= Matrix then return a end
        local p, q = srtOf(a), srtOf(b)
        local x, y = carry(q, p[6], p[7], true)
        return srt(p[1] * q[1], p[2] * q[2], p[3] + q[3], x, y)
    end
    Matrix.__eq = function(a, b)
        local p, q = srtOf(a), srtOf(b)
        return p[1] == q[1] and p[2] == q[2] and p[3] == q[3] and p[6] == q[6] and p[7] == q[7]
    end
    function Matrix:Inverse()
        local s = srtOf(self)
        local x, y = carry(srtOf(srt(1 / s[1], 1 / s[2], -s[3], 0, 0)), s[6], s[7], false)
        return srt(1 / s[1], 1 / s[2], -s[3], -x, -y)
    end
    -- (A value's fields: a script reads only what the type's metatable holds (Inverse and the three metamethods); any
    -- other key is the game's error at the script's place, by a text key, a number key or any other, naming the
    -- type. The prelude's own code reads the flat parts it draws by.)
    local valueIndex = Matrix.__index
    local readable = { Inverse = true, __index = true, __mul = true, __eq = true }
    Matrix.__index = function(m, k)
        if readable[k] or not fromScript(2) then return valueIndex(m, k) end
        local function w(name, standIn)
            local t = krol.program_text("srt", name)
            return (t ~= nil and t ~= "") and t or standIn
        end
        local srtName = KrolBoot.typeName("srt", "Matrix")
        if type(k) == "string" then error(string.format(w("no_field", "%s has no field '%s'"), srtName, k), 2) end
        if type(k) == "number" then error(string.format(w("no_field_number", "%s has no field %f"), srtName, k), 2) end
        error(string.format(w("no_field_other", "%s has no such field"), srtName), 2)
    end
end

