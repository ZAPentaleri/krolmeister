-- Part of the Krolmeister Project (2019-2026).
-- ── drawing with the record's alpha ────────────────────────────────────────────────────────────────────────
-- A record's color is drawn with its alpha scaled by the record's: floor(round(alpha x 255) x A / 256); the summary's
-- background takes round(alpha x 255) outright. (The specks keep their own colors and the override draws for itself.)
local function round(x) return math.floor(x + 0.5) end
local function alphaOf(r, a)
    return math.floor(round((tonumber(r.alpha) or 1) * 255) * (tonumber(a) or 255) / 256)
end
for kind, f in pairs(inner.draw) do
    if kind ~= "Particle" and kind ~= "Override" then
        inner.draw[kind] = function(r, u)
            local c = r.modColor
            local given = type(c) == "userdata"
            local a = kind == "Summary" and round((tonumber(r.alpha) or 1) * 255) or alphaOf(r, given and c.a or 255)
            r.modColor = Color:New(a, given and c.r or 255, given and c.g or 255, given and c.b or 255)
            local ok, why = pcall(f, r, u)
            r.modColor = c
            if not ok then error(why, 0) end
        end
    end
end
