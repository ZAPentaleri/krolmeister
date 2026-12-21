-- Part of the Krolmeister Project (2019-2026).
-- ── achievements (games 20 and 21) ────────────────────────────────────────
-- The achievement of games 20 and 21: `AR:Achievement{id = ..., clear = ...}` is a record (of the game's Steam kind)
-- that on its first active frame, before its script's `RunOnce`, sets the achievement of its id, or in game 21 with
-- `clear` true takes it back (game 20's record has no `clear`). One made with an empty id is an error as it is made.
-- The originals do both through Steam, and nothing when Steam is not running; here the ids set are kept in the attic,
-- as games 28 to 32's achievements are, and recorded in the title's book of awards
-- (game/awards.h), a cleared one taken back from it.
if krol.feature.achievementRecords then
    local clears = krol.feature.achievementClear
    local attic = "achievements" .. tostring(krol.game)
    AR.Achievement = function(self, config)
        local id = type(config) == "table" and config.id or nil
        if id == nil or tostring(id) == "" then
            local words = krol.program_text("achievement-errors", "no_id")
            error((words ~= nil and words ~= "") and words or "an achievement must be given an id", 2)
        end
        return record("Achievement", config)
    end
    function KrolBoot.kindStart.Achievement(u, r)
        r.kindBegun = true
        local kept = Load:Attic(attic)
        if type(kept) ~= "table" then kept = {} end
        local cleared = clears and r.clear == true
        kept[tostring(r.id)] = (not cleared) or nil
        Save:Attic(attic, kept)
        if cleared then krol.award_withdraw(tostring(r.id)) else krol.award(tostring(r.id), tostring(r.id)) end
    end
end

