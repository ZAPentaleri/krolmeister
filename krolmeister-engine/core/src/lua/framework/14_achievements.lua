-- Part of the Krolmeister Project (2019-2026).
-- ── Achievements (games 28 to 32) ──────────────────────────────────────────────────────────────────────────
-- InitIDs, Unlock, a name read as whether it is unlocked, GetIDs and ClearAll: the ids upper-cased; InitIDs once a run
-- (a second time the original's error), each id not unlocked, then those kept in the attic, for every player alike,
-- set; Unlock of a known id sets it and keeps the whole table in the attic, of an unknown one does nothing; an id read
-- is whether it is unlocked, an unknown one no; ClearAll sets every id not unlocked and keeps that. GetIDs gives the
-- ids in byte order. (The attic's key is this project's.)
-- An Unlock is also recorded in the title's book of awards, and ClearAll takes each back from it (game/awards.h).
if krol.feature.achievements then
    local ids, unlocked, loaded = {}, {}, false
    -- (The tear-down of a new game or a load lets InitIDs be called again, as in game 30: its tear-down
    -- empties the table and clears the mark; see `KrolBoot.tearDown`.)
    function KrolBoot.achievementsReset() ids, unlocked, loaded = {}, {}, false end
    local function keep() Save:Attic("krol-achievements-unlocked", unlocked) end
    local function up(id) return string.upper(tostring(id)) end
    local methods = {
        InitIDs = function(_, list)
            if loaded then raise("achievements", "already_loaded", "the achievement list was given already") end
            loaded = true
            ids, unlocked = {}, {}
            for _, id in ipairs(type(list) == "table" and list or {}) do
                local key = up(id)
                if unlocked[key] == nil then
                    ids[#ids + 1] = key
                    unlocked[key] = false
                end
            end
            local was = Load:Attic("krol-achievements-unlocked")
            for id, on in pairs(type(was) == "table" and was or {}) do
                local key = up(id)
                if unlocked[key] ~= nil and on == true then unlocked[key] = true end
            end
        end,
        Unlock = function(_, id)
            local key = up(id)
            if unlocked[key] == nil then return end
            unlocked[key] = true
            keep()
            -- (Also recorded in the title's book of awards, game/awards.h: the id as the game names it.)
            krol.award(key, tostring(id))
        end,
        GetIDs = function() return KrolBoot.byteOrder(ids) end,
        ClearAll = function()
            for key in pairs(unlocked) do
                unlocked[key] = false
                krol.award_withdraw(key)
            end
            keep()
        end,
    }
    Achievements = setmetatable({}, { __index = function(_, k)
        if methods[k] then return methods[k] end
        return unlocked[up(k)] == true
    end })
end

