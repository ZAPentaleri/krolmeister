-- Part of the Krolmeister Project (2019-2026).
-- ── the cheat menu's script names (games 28 to 32) ─────────────────────────────────────────────────────────
-- Games 28 to 32 (28 the same as 31): the script list is made once, in 28 to 31 from the main archive's scripts
-- (entries of type 3), each name as the archive spells it: one ending "_DOC" (in any capitals) left out, one ending
-- "_SC" without that ending, any other without its first letter. Game 32's from every file of its Ciftree folder, each
-- name up to its first dot, in capitals: "_DOC" ones left out, "_SC" ones without that ending, any other without its
-- first letter and only if the rest is figures. Then put in order by a stable sort comparing without regard to
-- capitals. `Game:SetScriptNameFilter(text)` (a text, else Lua's argument error) empties the matches and the closest;
-- the text cut at its spaces into words, each made capitals: with no word nothing more; otherwise each name in the
-- list's order that holds every word (exactly as written, so in capitals) is a match, and the first match that does not
-- come before the whole text in capitals (compared without regard to capitals) is the closest.
-- `Game.closestFilteredMatch` is the closest's place among the matches counted from 1 (1 with none).
-- `Game:GetScriptNameRange(from, to)` (whole numbers by Lua's check) answers a table of the matches by their places,
-- from the greater of `from` and 1 up to the lesser of the matches' count and the greater of `from` and `to`.
KrolBoot.scriptFilter = { closest = 0, matches = {} }
if krol.feature.scriptNameFilter then
    local names = nil
    local function caseless(a, b)
        a, b = string.lower(a), string.lower(b)
        for i = 1, math.min(#a, #b) do
            local x, y = string.byte(a, i), string.byte(b, i)
            if x ~= y then return x < y and -1 or 1 end
        end
        return #a == #b and 0 or (#a < #b and -1 or 1)
    end
    local function scriptNames()
        if names ~= nil then return names end
        local list = {}
        if krol.feature.scriptNamesFromArchive then
            for _, n in ipairs(krol.archive_names and krol.archive_names() or {}) do
                n = string.upper(string.match(tostring(n), "^[^.]*"))
                if string.sub(n, -4) ~= "_DOC" then
                    if string.sub(n, -3) == "_SC" then list[#list + 1] = string.sub(n, 1, #n - 3)
                    elseif string.match(string.sub(n, 2), "^%d+$") then list[#list + 1] = string.sub(n, 2) end
                end
            end
        else
            for _, n in ipairs(krol.archive_names and krol.archive_names("ciftree", 3) or {}) do
                n = tostring(n)
                if caseless(string.sub(n, -4), "_DOC") ~= 0 then
                    if caseless(string.sub(n, -3), "_SC") == 0 then list[#list + 1] = string.sub(n, 1, #n - 3)
                    else list[#list + 1] = string.sub(n, 2) end
                end
            end
        end
        local order = {}
        for i = 1, #list do order[i] = i end
        table.sort(order, function(a, b)
            local c = caseless(list[a], list[b])
            if c ~= 0 then return c < 0 end
            return a < b
        end)
        names = {}
        for i, at in ipairs(order) do names[i] = list[at] end
        return names
    end
    rawset(Game, "SetScriptNameFilter", function(_, ...)
        local text = ...
        if type(text) ~= "string" then
            local _, why = pcall(KrolBoot.typeError, -2, 1, "SetScriptNameFilter", "string", text, select("#", ...) > 0)
            KrolBoot.scriptError(why)
        end
        local f = KrolBoot.scriptFilter
        f.closest, f.matches = 0, {}
        local words = {}
        for w in string.gmatch(text, "[^ ]+") do words[#words + 1] = string.upper(w) end
        if #words == 0 then return end
        local whole, found = string.upper(text), false
        for i, name in ipairs(scriptNames()) do
            local all = true
            for _, w in ipairs(words) do
                if not string.find(name, w, 1, true) then
                    all = false
                    break
                end
            end
            if all then
                f.matches[#f.matches + 1] = i
                if not found and caseless(name, whole) >= 0 then
                    f.closest, found = #f.matches - 1, true
                end
            end
        end
    end)
    rawset(Game, "GetScriptNameRange", function(_, ...)
        local n = select("#", ...)
        local a, b = ...
        local from = math.max(KrolBoot.luaInt(a, 1, "GetScriptNameRange", n >= 1), 1)
        local to = KrolBoot.luaInt(b, 2, "GetScriptNameRange", n >= 2)
        local f, list = KrolBoot.scriptFilter, scriptNames()
        to = math.min(#f.matches, math.max(from, to))
        local out = {}
        for i = from, to do out[i] = list[f.matches[i]] end
        return out
    end)
end

