-- Part of the Krolmeister Project (2019-2026).
-- ── quaternions (the second Dossier game) ─────────────────────────────────
-- The global `Quaternion` is a helper object (its type named by the game) that makes quaternions, each a value of four
-- numbers x, y, z, w (a userdata: the puzzles' transform blends tell a quaternion from a plain angle by that). Its
-- errors' words and the two types' names are the game's, from the package. The four parts are kept as single-precision
-- floats, as the original works in them. (Game 20 has the same quaternions, Matrix:RotateQuaternion included.)
if krol.feature.quaternions then
    KrolBoot.quatMeta, KrolBoot.quatHelperMeta = {}, {}
    local Q, H = KrolBoot.quatMeta, KrolBoot.quatHelperMeta
    local function words(name, fallback)
        local w = krol.program_text("quaternion-errors", name)
        return (w ~= nil and w ~= "") and w or fallback
    end
    function KrolBoot.quatTypeName() return words("type", "Quaternion") end
    function KrolBoot.quatHelperTypeName() return words("helper_type", "QuaternionHelper") end
    local single = krol.single
    local function make(x, y, z, w) return krol.object({ x = single(x), y = single(y), z = single(z), w = single(w) }, Q) end
    -- (A field neither type has is the game's error, its first figure the type's registered name; a string key is
    -- written as it is, a number key by "%f", any other key by the third form.)
    local function noField(typeName, k)
        if type(k) == "number" then error(string.format(words("number_no_field", "%s has no field %f"), typeName, k), 3) end
        if type(k) ~= "string" then error(string.format(words("key_no_field", "%s has no such field"), typeName), 3) end
        error(string.format(words("helper_no_field", "%s has no field '%s'"), typeName, k), 3)
    end
    -- (Each of the helper's functions first checks that its first argument is the helper, by Lua's own check of a
    -- value's type, so a call made with a dot and no helper is Lua's argument error.)
    local function helperSelf(h, fname)
        if getmetatable(h) ~= H then
            error(string.format("bad argument #1 to '%s' (%s expected, got %s)", fname, KrolBoot.quatHelperTypeName(),
                                h == nil and "no value" or type(h)), 3)
        end
    end
    local function number(v, at, fname)
        local n = tonumber(v)
        if n == nil then error(string.format("bad argument #%d to '%s' (number expected, got %s)", at, fname, v == nil and "no value" or type(v)), 3) end
        return n
    end
    -- (The original's turn about an axis: the axis made of length one, half the angle h; x, y, z the axis times sin h,
    -- w cos h.)
    local function aboutAxis(ax, ay, az, angle)
        local l = math.sqrt(ax * ax + ay * ay + az * az)
        if l > 0 then ax, ay, az = ax / l, ay / l, az / l end
        local h = angle * 0.5
        local s = math.sin(h)
        return make(ax * s, ay * s, az * s, math.cos(h))
    end
    local methods = {}
    -- (Slerp as the original works it: d the four parts' dot product, the second taken negated when d is below 0; a = 1
    -- - t and b = t, unless 1 - d is above the float's smallest step (1.1920929e-07), where with th = atan2(sqrt(1 -
    -- d^2), d) a = sin(a th) / sin th and b = sin(t th) / sin th; the answer a q1 + b q2, not made of length one.)
    function methods.Slerp(self, q2, t)
        t = number(t, 2, "Slerp")
        local p, q = krol.backing(self), krol.backing(q2)
        local d = p.x * q.x + p.y * q.y + p.z * q.z + p.w * q.w
        local s = 1
        if d < 0 then s, d = -1, -d end
        local a, b = 1 - t, t
        if 1 - d > 1.1920929e-07 then
            local th = math.atan2(math.sqrt(1 - d * d), d)
            a, b = math.sin(a * th) / math.sin(th), math.sin(t * th) / math.sin(th)
        end
        b = b * s
        return make(a * p.x + b * q.x, a * p.y + b * q.y, a * p.z + b * q.z, a * p.w + b * q.w)
    end
    -- (Normalize: each part over the length of all four; at no length all four not numbers.)
    function methods.Normalize(self)
        local p = krol.backing(self)
        local k = 1 / math.sqrt(p.x * p.x + p.y * p.y + p.z * p.z + p.w * p.w)
        if k == math.huge then local nan = 0 / 0 return make(nan, nan, nan, nan) end
        return make(p.x * k, p.y * k, p.z * k, p.w * k)
    end
    Q.__index = function(u, k)
        local p = krol.backing(u)
        if k == "x" or k == "y" or k == "z" or k == "w" then return p[k] end
        if k == "length" or k == "len" then return math.sqrt(p.x * p.x + p.y * p.y + p.z * p.z + p.w * p.w) end
        if methods[k] then return methods[k] end
        noField(KrolBoot.quatTypeName(), k)
    end
    Q.__newindex = function(u, k, v)
        if k == "x" or k == "y" or k == "z" or k == "w" then
            krol.backing(u)[k] = single(number(v, 3, "__newindex"))
            return
        end
        error(string.format(words("no_field", "a quaternion has no field %s"), tostring(k)), 2)
    end
    -- (The original's product of two (the turn of the first, then the second's).)
    Q.__mul = function(a, b)
        local p, q = krol.backing(a), krol.backing(b)
        return make(q.w * p.x + q.x * p.w + q.y * p.z - q.z * p.y,
                    q.w * p.y - q.x * p.z + q.y * p.w + q.z * p.x,
                    q.w * p.z + q.x * p.y - q.y * p.x + q.z * p.w,
                    q.w * p.w - q.x * p.x - q.y * p.y - q.z * p.z)
    end
    Q.__eq = function(a, b)
        local p, q = krol.backing(a), krol.backing(b)
        return p.x == q.x and p.y == q.y and p.z == q.z and p.w == q.w
    end
    Q.__unm = function(a)
        local p = krol.backing(a)
        return make(-p.x, -p.y, -p.z, p.w)
    end
    local helper = {}
    function helper.New(h, q)
        helperSelf(h, "New")
        if getmetatable(q) ~= Q then
            error(string.format("bad argument #1 to 'New' (%s expected, got %s)", KrolBoot.quatTypeName(), q == nil and "no value" or type(q)), 2)
        end
        local p = krol.backing(q)
        return make(p.x, p.y, p.z, p.w)
    end
    function helper.RotateZ(h, angle)
        helperSelf(h, "RotateZ")
        return aboutAxis(0, 0, 1, number(angle, 1, "RotateZ"))
    end
    function helper.RotateAxis(h, v, angle)
        helperSelf(h, "RotateAxis")
        if getmetatable(v) ~= Vector or rawget(v, "krolParts") ~= 3 then
            error(string.format("bad argument #1 to 'RotateAxis' (%s)", words("axis_3d", "the axis must be a vector of three parts")), 2)
        end
        return aboutAxis(v.x, v.y, v.z, number(angle, 2, "RotateAxis"))
    end
    -- (From a matrix, as the original works it out, on the engine's flat matrix: m11 a, m12 b, m21 c, m22 d, m33 1, the
    -- rest 0.)
    function helper.RotateMatrix(h, m)
        helperSelf(h, "RotateMatrix")
        local m11, m12, m21, m22, m33 = m.a, m.b, m.c, m.d, 1
        local trace = m11 + m22 + m33 + 1
        if trace > 1 then
            local s = 2 * math.sqrt(trace)
            return make(0, 0, (m12 - m21) / s, 0.25 * s)
        end
        if m11 >= m22 and m11 >= m33 then
            local s = 2 * math.sqrt(1 + m11 - m22 - m33)
            return make(0.25 * s, (m12 + m21) / s, 0, 0)
        elseif m22 >= m33 then
            local s = 2 * math.sqrt(1 + m22 - m11 - m33)
            return make((m12 + m21) / s, 0.25 * s, 0, 0)
        end
        local s = 2 * math.sqrt(1 + m33 - m11 - m22)
        return make(0, 0, 0.25 * s, (m12 - m21) / s)
    end
    helper.RotationZ, helper.RotationAxis, helper.RotationMatrix = helper.RotateZ, helper.RotateAxis, helper.RotateMatrix
    H.__index = function(_, k)
        if k == "identity" then return make(0, 0, 0, 1) end
        if helper[k] then return helper[k] end
        noField(KrolBoot.quatHelperTypeName(), k)
    end
    Quaternion = krol.object({}, H)
    -- (A quaternion's turn as a flat matrix, the original's unnormalized one: a = 1 - 2(y^2 + z^2), b = 2(xy + zw),
    -- c = 2(xy - zw), d = 1 - 2(x^2 + z^2), no move.)
    function Matrix:RotateQuaternion(q)
        local p = krol.backing(q) or q
        local x, y, z, w = p.x, p.y, p.z, p.w
        return matrix(1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 0, 0)
    end
    Matrix.RotationQuaternion = Matrix.RotateQuaternion
end

