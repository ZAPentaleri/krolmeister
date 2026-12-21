-- Part of the Krolmeister Project (2019-2026).
-- ── key names ─────────────────────────────────────────────────────────────
-- The keys by name, as the scripts compare what they are told with them: the engine's own key numbers, which are
-- Windows' (letters and digits are their capitals' character codes). (No Lua game, 19 to 32 or the Dossier games,
-- names "done" or "enter" among its keys: Enter is "return".)
Key = { left = 0x25, up = 0x26, right = 0x27, down = 0x28, space = 0x20, backspace = 0x08, delete = 0x2E,
        escape = 0x1B, tab = 0x09,
        -- (The rest of games 22 to 25 and 01R's key names, as the original's table has them, found whatever their
        -- capitals.)
        ["end"] = 0x23, home = 0x24, pgup = 0x21, pgdown = 0x22, insert = 0x2D, ["return"] = 0x0D, shift = 0x10,
        control = 0x11, ctrl = 0x11, esc = 0x1B }
for i = 0, 9 do Key["numpad" .. i] = 0x60 + i end
-- (Games 20, 21 and D02 have games 22 to 25 and 01R's table, and so do games 26 to 32, games 30 to 32 with "backtick"
-- (0xC0) after "backspace". Games 19 and D01 have a shorter one: no "backspace", "pgup", "pgdown" or the number pad's.)
if krol.feature.keyBacktick then Key.backtick = 0xC0 end
-- (Games 26 to 32's tables go on after the number pad with F1 to F12, Windows' 0x70 to 0x7B: game 32's cheat script
-- tests Key.F10 at every key going down. Game 22's table, and so 20's, 21's and D02's, ends with the number pad.)
if krol.feature.keyFunctionKeys then
    for i = 1, 12 do Key["f" .. i] = 0x6F + i end
end
if krol.feature.keyShortTable then
    Key.backspace, Key.pgup, Key.pgdown = nil, nil, nil
    for i = 0, 9 do Key["numpad" .. i] = nil end
end
-- (Games 26 to 32: a name the table lacks is an error, in the game's words (packager rule "key-errors"); where a
-- package lacks the rule, nothing, as the other engines answer.)
setmetatable(Key, { __index = function(t, k)
    if type(k) == "string" then
        local v = rawget(t, string.lower(k))
        if v == nil and KrolBoot.forFramework ~= nil then
            local w = krol.program_text("key-errors", "missing")
            if w ~= nil and w ~= "" then error((string.gsub(w, "%%s", function() return k end, 1)), 2) end
        end
        return v
    end
end })

