-- Part of the Krolmeister Project (2019-2026).
-- ── the start-up scripts' names ──────────────────────────────────────────────────────────────────────────
-- (luagame.cpp hands `krol_start` the entries' names in the original's order: the ten start-up scripts, the four system
-- streams' scenes and the four shared scripts. Each is taken from the package's program text where it has it.)
local startupPlaces = {
    { "startup-scripts", "flags" }, { "startup-scripts", "vars" }, { "startup-scripts", "strs" }, { "brain", "script" },
    { "font-errors", "script" }, { "startup-scripts", "inventory_init" }, { "startup-scripts", "cursors" },
    { "startup-scripts", "envs" }, { "startup-scripts", "autotext_boot" }, { "startup-scripts", "build_number" },
    { "streams", "manager_scene" }, { "streams", "cheat_scene" }, { "streams", "main_scene" }, { "streams", "ui_scene" },
    { "startup-scripts", "math" }, { "startup-scripts", "fader" }, { "startup-scripts", "string" }, { "startup-scripts", "shortcuts" },
}
local function placedNames(given)
    local out = {}
    for i, place in ipairs(startupPlaces) do out[i] = word(place[1], place[2], given[i]) end
    return out
end
-- A state of its own for a start-up script, as games 22 to 25 and 01R run theirs: only what its Init calls keep stays,
-- the state closed after it.
local ownState = KrolBoot.ownState  -- (games 22 to 25 and 01R's, see prelude/88_game_start.lua)

