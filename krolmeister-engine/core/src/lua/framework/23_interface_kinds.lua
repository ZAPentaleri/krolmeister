-- Part of the Krolmeister Project (2019-2026).
-- ── the interface kinds ──────────────────────────────────────────────────────────────────────────────────────
-- Every maker needs a table. AR:Hotspot is the prelude's NavLogic (game 26 registers one maker under both names).
for _, kind in ipairs({ "Summary", "Movie", "Sound", "NavLogic", "Overlay", "Override", "Text", "AnimOverlay", "Particle",
                        "Xsheet", "Transformer", "Timer" }) do
    local f = rawget(AR, kind)
    if f then
        AR[kind] = function(self, t)
            if type(t) ~= "table" then programError("ar-fields", "table_expected", 3) end
            return f(self, t)
        end
    end
end
local function owned(child, holder)
    local cr = child and krol.backing(child)
    if cr then cr.krolHolder = holder end
end
-- (A hotspot works only through the pointer's step below, not as the prelude's place.)
inner.work.NavLogic = function() end
-- (Whether the pointer is inside a rectangle given in a record's own space.)
local function pointerIn(r, rect, x, y)
    if type(rect) ~= "userdata" then return false end
    local m = isMatrix(r.invTransform) and r.invTransform or Matrix.identity
    local px, py = x * m.a + y * m.c + m.tx, x * m.b + y * m.d + m.ty
    return px >= rect.left and px < rect.right and py >= rect.top and py < rect.bottom
end
