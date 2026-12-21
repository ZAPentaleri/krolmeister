-- Part of the Krolmeister Project (2019-2026).
-- ── games 26 to 31: TransformCoord and TransformNormal ───────────────────────────────────────────────────────
-- The same in games 26 to 30 (games 26 to 31): `v:TransformCoord(m)` and `v:TransformNormal(m)` of a vector,
-- `m:TransformCoord(p)` and `m:TransformNormal(p)` of a matrix (p two numbers, or anything with x and y fields, its z
-- 0), each x, y and z carried through the matrix as the original's Vec3TransformCoord (moved) and Vec3TransformNormal
-- (not moved) carry them, the answer a new vector, its w 1 (coord) or 0 (normal). The prelude's matrices are flat, so z
-- comes through as it was. Neither engine has a vector's `Transform`. A vector's method given anything but a matrix:
-- the Lua library's argument error, as the game's type check raises it: the matrix's registered name wanted, Lua's type
-- name of the value given ("userdata" for any of the game's values, Lua's word for none when none), counted as Lua
-- counts a method's arguments (`KrolBoot.typeError`).
function KrolBoot.transformPoint(m, x, y, z, coord)
    local nx, ny = x * m.a + y * m.c, x * m.b + y * m.d
    if coord then nx, ny = nx + m.tx, ny + m.ty end
    return Vector:New(nx, ny, z, coord and 1 or 0)
end
-- (A matrix's point: two numbers, or anything with x and y; else either error of the game's, from the package.)
function KrolBoot.pointArg(a, b)
    if type(a) == "number" and type(b) == "number" then return a, b end
    if type(a) ~= "table" and type(a) ~= "userdata" then
        local w = krol.program_text("point-reader", "not_table")
        error((w ~= nil and w ~= "") and w or "a table was expected", 3)
    end
    local x, y = a.x, a.y
    if x == nil or y == nil then
        local w = krol.program_text("point-reader", "no_xy")
        error((w ~= nil and w ~= "") and w or "the table needs x and y", 3)
    end
    return x, y
end
if krol.feature.transformCoordNormal then
    Vector.Transform = nil
    local function byMatrix(v, coord, name, ...)
        local m = ...
        if debug.getmetatable(m) ~= Matrix then
            local info = debug.getinfo(2, "n")
            KrolBoot.typeError(3, (info and info.namewhat == "method") and 1 or 2, name, KrolBoot.typeName("matrix", "Matrix"),
                                 m, select("#", ...) > 0)
        end
        return KrolBoot.transformPoint(m, v.x, v.y, v.z or 0, coord)
    end
    -- (Not tail calls: the error's place and the argument's count look at the call's own frame.)
    function Vector:TransformCoord(...)
        local out = byMatrix(self, true, "TransformCoord", ...)
        return out
    end
    function Vector:TransformNormal(...)
        local out = byMatrix(self, false, "TransformNormal", ...)
        return out
    end
    function Matrix:TransformCoord(a, b)
        local x, y = KrolBoot.pointArg(a, b)
        return KrolBoot.transformPoint(self, x, y, 0, true)
    end
    function Matrix:TransformNormal(a, b)
        local x, y = KrolBoot.pointArg(a, b)
        return KrolBoot.transformPoint(self, x, y, 0, false)
    end
    -- (A rectangle carried by a matrix: the left-top and right-bottom of the box around its four carried corners, as
    -- vectors whose z and w are 0. The box starts from the largest single for its left-top and from the smallest
    -- single above zero for its right-bottom, so a right-bottom part below that smallest single is that single.)
    local boxCorners = Rect.Transform
    local least = 2 ^ -126
    function Rect:Transform(...)
        local lt, rb = boxCorners(self, ...)
        if debug.getmetatable((...)) ~= Matrix then return lt, rb end
        return Vector:New(lt.x, lt.y, 0, 0), Vector:New(math.max(least, rb.x), math.max(least, rb.y), 0, 0)
    end
end

