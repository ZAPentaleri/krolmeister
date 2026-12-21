-- Part of the Krolmeister Project (2019-2026).
-- ── Game.diags (games 27 to 32) ────────────────────────────────────────────────────────────────────────────
-- A plain yes or no, no at the start, set by the scripts; not saved.
-- Game's setter: only each original's settable names, each kept as a yes or no (game 26 fastConvo and cheatMode; 27
-- those and diags; 28 to 32 cheatMode and diags); any other name set is the original's error, with the script's place
-- before it. The settings games 22 to 25 and 01R start with (difficulty, hourFormat, loadName) are no fields of 26 to
-- 32's Game.
KrolBoot.gameFlags = {}
do
    local names = krol.feature.gameFastConvoNoDiags and { "fastConvo", "cheatMode" } or krol.feature.gameFastConvoAndDiags and { "fastConvo", "cheatMode", "diags" }
                  or { "cheatMode", "diags" }
    for _, k in ipairs(names) do
        KrolBoot.gameFlags[k] = rawget(Game, k) == true
    end
    for _, k in ipairs({ "fastConvo", "cheatMode", "diags", "difficulty", "hourFormat", "loadName" }) do rawset(Game, k, nil) end
end

