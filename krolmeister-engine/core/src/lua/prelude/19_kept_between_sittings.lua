-- Part of the Krolmeister Project (2019-2026).
-- ── what is kept between sittings ─────────────────────────────────────────
-- What the game keeps between sittings, by name: part of a player's saved game (see saveGame, below).
local kept = {}
-- The game's day, its time of day in minutes, and whether the harder of two levels is chosen: three numbers the
-- original keeps with a game and saves with it. No script of the first Dossier game reads them; the makers' cheat
-- dialog shows them and sets them, and the makers' figures on the screen show the day and the time. (The time goes on
-- by one for every 1.2 seconds, which is the boot script's "playerTimeScale" (1.2 in this game) taken as the seconds
-- one of the game's minutes lasts; it goes on at the menu too once a player is there. A day is 24 hours of it, and it
-- stands still while the cheat dialog is up.)
local flow = { day = 0, minutes = 0, senior = false }
local saveGame, loadGame  -- (defined once what the player carries is, below)
-- (A kept table as a copy, nested tables copied in turn.)
function KrolBoot.keptCopy(v, depth)
    if type(v) ~= "table" or depth > 32 then return v end
    local out = {}
    for k, x in pairs(v) do out[KrolBoot.keptCopy(k, depth + 1)] = KrolBoot.keptCopy(x, depth + 1) end
    return out
end
Load = {}
function Load:Data(name)
    -- (loadDataCopied: a kept table is handed back as a copy, so a change to it changes nothing kept.)
    local v = kept[name]
    if krol.feature.loadDataCopied and type(v) == "table" and not v.krolScreenshot then return KrolBoot.keptCopy(v, 0) end
    return v
end
Save = {}
function Save:Data(name, value)
    -- (The arcade is played as a game of its own, loaded in the player's stead; its scene ends by saying that
    -- nobody is playing. The menu's scene, made afresh as the arcade's stream ends, then asks the loader for
    -- the player who played last: see `Scene:BeginStream` and the loader's "show".)
    -- (A screenshot is let go with its name: game 23's photo manager deletes a picture so.)
    local was = kept[name]
    if value == nil and type(was) == "table" and was.krolScreenshot then krol.capture_drop(name) end
    -- (Games 22 to 25 and 01R, as the original keeps it: the value as it is at the call, a copy, so a later change to
    -- the script's table changes nothing kept.)
    if krol.feature.saveDataCopied and type(value) == "table" and not value.krolScreenshot then
        value = KrolBoot.keptCopy(value, 0)
    end
    kept[name] = value
end

