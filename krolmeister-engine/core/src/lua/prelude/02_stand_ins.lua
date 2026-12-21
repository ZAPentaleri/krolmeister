-- Part of the Krolmeister Project (2019-2026).
-- ── a stand-in for what the engine does not have ──────────────────────────
-- Reading, calling or indexing one gives another, so a script runs on; each is noted once in the log.
-- (A global the engine does not have reads as nil, as in the original: the scripts make many of their
-- own tables only if they find none.)
local noted = {}
local Stub = {}
local function note(what)
    if not noted[what] then
        noted[what] = true
        krol.log("not built: " .. what)
    end
end
local function stub(name)
    return setmetatable({ __name = name }, Stub)
end
Stub.__index = function(t, k)
    local name = rawget(t, "__name") .. "." .. tostring(k)
    note(name)
    local s = stub(name)
    rawset(t, k, s)
    return s
end
Stub.__call = function(t, ...)
    note(rawget(t, "__name") .. "()")
    return stub(rawget(t, "__name") .. "()")
end
Stub.__add = function() return 0 end
Stub.__sub = function() return 0 end
Stub.__mul = function() return 0 end
Stub.__div = function() return 0 end
Stub.__unm = function() return 0 end
Stub.__concat = function() return "" end
Stub.__lt = function() return false end
Stub.__le = function() return false end

-- The objects known by name that the engine does not have. (No global `Font` or `Text`: the
-- originals of games 22, 24, 25 and 01R and the first Dossier game have neither, and no script reads them; there they
-- read as nil. The second Dossier game the same. Games 26 to 32: no "Font", so it reads as nil; nor is "Text" or
-- "Panel" a global of theirs (Text is the record maker's kind name, `AR:Text`; game 32's Panel a name of its window
-- ribbon), so both read as nil too. WindowInit stays: no script of theirs can reach it (its only caller is a doc
-- script, never loaded). The other engines keep the stand-ins.)
for _, name in ipairs({ "WindowInit", "Panel", "Font", "Text" }) do
    if not ((name == "Font" or name == "Text") and krol.feature.noFontTextGlobals)
       and not (name ~= "WindowInit" and krol.feature.noPanelFontTextGlobals) then _G[name] = stub(name) end
end
-- What the boot script tells four parts of the engine. The places (see "the music of a place", below) are
-- kept. The rest is taken and kept, and what of it matters is done elsewhere by its own names: the players and
-- their saved games (see KrolPlayers and the loader), and the interface's own scripts, which are run at
-- start-up. Not acted on: the scripts named for a change of the character played (this game has one character,
-- and the two scripts do nothing but end), the sounds named for a task done or not, and the flag that is to
-- make the game ask before saving.
KrolBoot = { places = {}, rightUpOwed = {} }
-- The original's own text by group and name (`krol.program_text`), or the stand-in given when the package has none.
function KrolBoot.programWord(group, name, standIn)
    local text = krol.program_text(group, name)
    if text == nil or text == "" then return standIn end
    return text
end
-- (Games 22 to 25 and 01R's hand, an ordinary item held out of the inventory's list, shared by games 19, 20 and 21 and
-- the Dossier games.)
-- (Games 22 to 25 and 01R's saving and loading of the streams, shared by game 21 and the second Dossier game: their
-- save of the streams and their load are game 22's.)
-- (Games 20 and 21 and the second Dossier game: their clock steps as games 22 to 25 and 01R's, see the clock in
-- `krol_tick`.)
-- (Games 22 to 25 and 01R's cheat keys, the same in game 21 and the second Dossier game; and the pause they test:
-- the scene side's in games 22 to 25 and 01R, the root handler's in 21 and D02.)
KrolBoot.cheatKeysFirst = krol.feature.cheatKeysOnPausedScene
function KrolBoot.sceneOrRootPaused() return KrolBoot.scenePaused == true or KrolBoot.rootPaused == true end
-- (Games 19 and 20: the scene side is drawn and hears the pointer in layers, which the order of the streams' list does
-- not decide (it decides only the order they are updated in). Each stream is given a layer as it is begun: every stream
-- not taking the input the one layer 0, and one taking it a layer of its own, one above the highest then held. A
-- layer's records are kept sorted by their own depth, those of equal depth in the order they joined it. The layers are
-- drawn from 0 up, and a click, a press or a move is offered from the highest down, the nearest first, those of equal
-- depth the last joined first, and goes no lower than the highest layer taking the input. The first Dossier game has
-- the same layers, but every stream it begins takes no input, so all lie in layer 0 (see `KrolBoot.streamShare`). See
-- `KrolBoot.streamShare`, `KrolBoot.hears`.)
-- (Games 22 to 25 and 01R's depths of the scene side, shared by game 21 and the second Dossier game: they begin a
-- stream taking the input and keep a record's own depth as game 22 does, and place a thing in depth as game 22 does.
-- See `KrolBoot.streamShare`.)
-- (Games 19, 20, 21 and 22 and the two Dossier games share one interface behavior for their scrolling panels, scroll
-- bars and wheel; games 23, 24, 25 and 01R have one of their own.)
-- (The interface's edit box (see `KrolBoot.edit`): games 22 to 25 and 01R's and the first Dossier game's; games 20, 21
-- and D02 have game 22's, game 19 the first Dossier game's.)
-- `KrolBoot.typeName(name, standIn)`: a type's registered name as the original registers it (the name the scripts are
-- told a value's metatable is), from the package's "types" group; a package without them:
-- `standIn`, this project's own word (the Lua side's kind name). `KrolBoot.isTypeName(m)`:
-- whether `m` is one of the names handed out so.
KrolBoot.typeNamesGiven = {}
function KrolBoot.typeName(name, standIn)
    local w = krol.program_text("types", name)
    if w == nil or w == "" then w = standIn end
    KrolBoot.typeNamesGiven[w] = true
    return w
end
function KrolBoot.isTypeName(m) return type(m) == "string" and KrolBoot.typeNamesGiven[m] == true end
-- (A Movie's own sound track plays at its `volume`, 0.85 unless its making table gives one, scaled by the effects
-- loudness, as in the second Dossier game and game 28: their films are opened with the track on. The other engines'
-- films stay silent: none of their films carries a track.)
function KrolBoot.filmVolume(r)
    if krol.feature.filmSoundTrack then return tonumber(r.volume) or 0.85 end
    return nil
end
EnvInit = { Create = function(_, config)
    for name, place in pairs(type(config) == "table" and config or {}) do
        if type(place) == "table" then KrolBoot.places[name] = place end
    end
end }
PlayersInit = { Create = function(_, config) KrolBoot.players = config end }
-- (Game 22: a player made without switchToScene or without switchAwayScene is an error, switchToScene tested first;
-- both raise the game's one text for it, which names switchToScene, from the package (a package made before the
-- packager placed it: this project's words).)
PlayerInit = { Create = function(_, config)
    if krol.feature.playerNeedsScenes then
        local given = type(config) == "table" and config or {}
        for _, field in ipairs({ "switchToScene", "switchAwayScene" }) do
            if given[field] == nil then
                local words = krol.program_text("player-errors", "missing_scene")
                error((words ~= nil and words ~= "") and words or "the player needs " .. field, 2)
            end
        end
    end
    KrolBoot.player = config
end }
LoadSaveInit = { Create = function(_, config) KrolBoot.saving = config end }

