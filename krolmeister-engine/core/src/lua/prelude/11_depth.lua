-- Part of the Krolmeister Project (2019-2026).
-- ── depth ─────────────────────────────────────────────────────────────────
-- Depth: a number, larger nearer the eye.
-- (Games 22 to 25 and 01R also names the nearest and farthest a record can be, `Z.max` and `Z.min`: its calligraphy
-- takes its screenshot from a record drawn at `Z.max`, after the ink. Every engine's own Z is set below; the plain
-- table here stands only until an engine's own is set.
-- They lie beyond the bands the engine gives each stream for taking clicks (a million apart), so that a record
-- sent to the very back or front goes behind or before other streams' too: game 21's shop puts its whole-screen
-- blocker, in a stream of its own, at `Z.min` while Pa's hand-over beneath in the main stream is to be clicked.)
Z = { middle = 0, back = -1000, front = 1000, max = 100000000, min = -100000000 }
-- (Games 22 to 25 and 01R: a record's depth is kept between -1 and 8.9, so the farthest and nearest are those.)
if krol.feature.depthRangeNarrow then Z.max, Z.min = 8.9, -1 end
-- (Games 22 to 25 and 01R and game 21 name only middle, max and min, and the first Dossier game and games 19 and 20 and
-- the second Dossier game middle alone (with Closer and Farther, below); any other name asked of Z is an error. Games
-- 26 to 29 (games 26 to 29) as the second Dossier game.)
if krol.feature.depthNamesStrict then
    if krol.feature.depthMiddleOnly then Z = { middle = 0 } else Z = { middle = 0, max = 8.9, min = -1 } end
    setmetatable(Z, { __index = function(_, k) error("Z has no field " .. tostring(k), 2) end })
end
-- (As the original does: the first number, with its sign dropped, is added to the second for "closer"
-- and taken from it for "farther"; the second is zero when it is not given.)
function Z:Closer(by, from)
    return (tonumber(from) or 0) + math.abs(tonumber(by) or 0)
end
function Z:Farther(by, from)
    return (tonumber(from) or 0) - math.abs(tonumber(by) or 0)
end
-- (Games 30 to 32: no global Z at all, so a script's `Z.middle` is Lua's error of indexing nil. The
-- prelude's own depth takes 0 there, see `record`.)
if krol.feature.noDepthGlobal then Z = nil end

