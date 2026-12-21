-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Escape Room at Larkmoor: the conditions of the achievements the manifest names that a flag alone cannot give.
local F, V = neo.flag, neo.var

neo.achievement("no_hints", { when = function() return F.a1_escaped and (V.a1_hints_used or 0) == 0 end })
neo.achievement("then_and_now", { when = function() return F.photoA_done and F.photoB_done end })
