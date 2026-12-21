-- Part of the Krolmeister Project (2019-2026).
-- ── a point's rounding ─────────────────────────────────────────────────────────────────────────────────────
-- Games 27 to 32: `Rounded` (halves away from zero) and `Floored`, each a new point; games 31 and 32 `Normalized`, a
-- new point of length 1 the same way, a point of no length given back as it is, and `Dot`; each part single precision, as every
-- point is made (`KrolBoot.single`).
if krol.feature.pointRounded then
    Point.Rounded = function(p) return Point:New(roundAway(p.x), roundAway(p.y)) end
    Point.Floored = function(p) return Point:New(math.floor(p.x), math.floor(p.y)) end
end
if krol.feature.pointNormalized then
    Point.Normalized = function(p)
        local len = math.sqrt(p.x * p.x + p.y * p.y)
        if len == 0 then return Point:New(p.x, p.y) end
        return Point:New(p.x / len, p.y / len)
    end
    -- (Games 31 and 32: `Dot`, the two points' dot product, a single-precision number.)
    Point.Dot = function(a, b) return krol.single(a.y * b.y + a.x * b.x) end
end
-- Game 32: `Norm` and `Normalized` one function, the length a single, then each part times the single 1 / length;
-- `TransformCoord(m)` and `TransformNormal(m)`, m one of game 32's matrices (Lua's type check else), each a new point
-- (see `KrolBoot.srtCarry` in prelude/06_scale_turn_move_matrix.lua).
if krol.feature.pointSrtMath then
    Point.Normalized = function(p)
        local len = krol.single(math.sqrt(p.x * p.x + p.y * p.y))
        if len == 0 then return Point:New(p.x, p.y) end
        local r = krol.single(1 / len)
        return Point:New(p.x * r, p.y * r)
    end
    Point.Norm = Point.Normalized
    local function carried(p, moved, name, ...)
        local m = ...
        if rawmeta(m) ~= Matrix then
            local info = debug.getinfo(2, "n")
            KrolBoot.typeError(3, (info and info.namewhat == "method") and 1 or 2, name, KrolBoot.typeName("srt", "Matrix"), m,
                                 select("#", ...) > 0)
        end
        return Point:New(KrolBoot.srtCarry(m, p.x, p.y, moved))
    end
    -- (Not tail calls: the error's place and the argument's count look at the call's own frame.)
    Point.TransformCoord = function(p, ...)
        local out = carried(p, true, "TransformCoord", ...)
        return out
    end
    Point.TransformNormal = function(p, ...)
        local out = carried(p, false, "TransformNormal", ...)
        return out
    end
end

