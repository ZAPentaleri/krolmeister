-- Part of the Krolmeister Project (2019-2026).
-- ── saved games ───────────────────────────────────────────────────────────
-- A saved game is a player's flags, numbers, kept values and items, written as text that Lua itself can read
-- back (and that is read back with nothing of the engine within its reach). One file for each player, and one
-- that names the player who played last.
local function written(v, depth)
    local t = type(v)
    if t == "number" then return string.format("%.17g", v) end
    if t == "boolean" then return v and "true" or "false" end
    if t == "string" then return string.format("%q", v) end
    if t == "table" and (depth or 0) < 12 then
        local parts = {}
        for k, x in pairs(v) do
            local key = (type(k) == "number" or type(k) == "string") and written(k, 12) or nil
            local value = written(x, (depth or 0) + 1)
            if key and value then parts[#parts + 1] = "[" .. key .. "]=" .. value end
        end
        return "{" .. table.concat(parts, ",") .. "}"
    end
    return nil  -- (anything else is the original's own and cannot be kept)
end
local function readBack(text)
    if type(text) ~= "string" or text == "" then return nil end
    local f = loadstring(text)
    if not f then return nil end
    setfenv(f, {})
    local ok, v = pcall(f)
    return ok and v or nil
end

