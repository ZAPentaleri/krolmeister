-- Part of the Krolmeister Project (2019-2026).
-- ── the keys held ──────────────────────────────────────────────────────────────────────────────────────────
-- `Key:IsDown(k)`: k a key's value (Key.control and the like) or a one-letter text, that character's code as written (a
-- signed byte; any longer text is 0); whether that key is held now. (The keys held are counted here from the frame's
-- key events.)
-- (Counted once in each frame, by the frame's own count (`KrolBoot.keysTick`, raised as the frame begins), so that
-- the steps before the records' work, game 32's hotspot keys among them, see the keys of this frame: counted by the
-- main stream's frame number, which goes on only within the records' work, they saw the last frame's, and a key's
-- letting go reached a hotspot a frame late.)
local keysFrame = nil
local function countKeys()
    local f = KrolBoot.keysTick or 0
    if keysFrame == f then return end
    keysFrame = f
    for _, code in ipairs(krol.keys() or {}) do
        if code > 0 then krol.keyState.held[code] = true elseif code ~= -0x79 then krol.keyState.held[-code] = nil end
    end
end
rawset(Key, "IsDown", function(_, k)
    countKeys()
    return krol.keyState.held[KrolBoot.keyCode(k)] == true
end)

