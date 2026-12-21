-- Part of the Krolmeister Project (2019-2026).
-- ── what the later Lua games ask of the engine (games 22 to 25 and 01R on) ───────
-- Where a call's working is not settled, its comment says so.

-- The attic: things kept for every player alike, beside each player's own game (the tracking manager keeps its
-- tally there). Kept by name in the engine's own folder of saves; nothing put there is a player's.
function Save:Attic(name, value)
    krol.save_write("attic-" .. tostring(name), value == nil and "" or ("return " .. written(value)))
end
function Load:Attic(name) return readBack(krol.save_read("attic-" .. tostring(name))) end

-- A game saved by the scripts under a name of their own (the second chances: kept before a danger, offered after it
-- through the loader), and loaded back by name. (Games 22 to 25 and 01R: kept out of the save dialog's list, and shown
-- in the load dialog's; see `KrolBoot.savedGames`.) (Games 19 to 25, 01R and the two Dossier games: the name must be a
-- string; it is a name in the game's text table, and its text is the saved game's name, a name the table lacks being an
-- error, and a name no game may be saved under an error too, each in the game's words. Games 22 to 25, 01R and the
-- second Dossier game also take a last value no, which keeps the name as given, as their other Save methods do; games
-- 19, 20 and 21 and the first Dossier game take no last value. Their Load tables have no Game: a second chance is
-- loaded through the loader, by the same text (see `Message:Send`).)
function Save:Game(...)
    if krol.feature.saveGameByTextName then
        local literal, args
        if krol.feature.saveNameKeepFlag then
            literal, args = KrolBoot.saveNameArgs("Game", 1, ...)
        else
            literal, args = KrolBoot.saveNameArgs("Game", 1, (...))
        end
        local name = KrolBoot.saveName(literal, args[1], "game", "no text is named %s", "%s is not a name a game may be saved under")
        if krol.feature.savedNamesNoCase then name = KrolBoot.savedSpelling(name) or name end
        saveGame(name, true)
        KrolBoot.noteSaved(name, true)
        return
    end
    local name = ...
    if name ~= nil then
        saveGame(tostring(name), true)
        KrolBoot.noteSaved(tostring(name), true)
    end
end
if not krol.feature.saveGameByTextName then
    function Load:Game(name) return name ~= nil and loadGame(tostring(name), false) or false end
end

-- How long a stream's scene has run, in seconds (zero for no such stream); the running streams' names, in the list's
-- order. (Games 26 to 32, as games 26 and 32 do it: the time is the clock of the named stream's scene,
-- 0 with no such stream or no scene; the names those of every stream in the list but one ending.)
function Streams:GetTime(name)
    local st = streamNamed(name or Scene.streamName)
    return st and not st.ended and st.time or 0
end
function Streams:GetStreams()
    local names = {}
    for i = 1, #streams do
        if not streams[i].ended then names[#names + 1] = streams[i].name end
    end
    return names
end
-- (Games 22 to 25 and 01R: a stream's depth in the whole, -1 for a plain one (the scene side's), 10k - 1 for the k-th
-- begun with captureInput (10, 20 and on, over the scene side's -1), 0 for no such stream. Game 21 reads the depth the
-- same way;
-- that it sets it by the same rule is taken. The other engines answer 0.)
-- (Games 26 to 32: the depth the stream was begun with (`z`, raised for captureInput; see `Scene:BeginStream` in
-- framework/09_streams.lua), 0 for no such stream.)
function Streams:GetZ(name)
    if KrolBoot.forFramework then
        local st = streamNamed(name)
        return st and not st.ended and (tonumber(st.krolZ) or 0) or 0
    end
    if not krol.feature.streamDepthByCapture then return 0 end
    local st = streamNamed(name)
    if not st or st.ended then return 0 end
    if not st.holdsMain then return -1 end
    local k = 0
    for i = 1, #streams do
        if streams[i].holdsMain and not streams[i].ended then k = k + 1 end
        if streams[i] == st then break end
    end
    return 10 * k - 1
end
-- (Games 26 to 32, as games 26 and 32 do it: a stream found by name has the matrix (the call's last
-- value, the Lua library's argument error for the game's matrix type otherwise) made its node's own transform, so
-- every record of it is drawn and pointed at through it (see `KrolBoot.streamTransform`, framework/05_record_state.lua); with no
-- such stream nothing is done. GetTransform answers that transform, the identity with no such stream. Games 19 and
-- 20 and the Dossier games: their Streams have none of GetZ, GetStreams, GetTransform and SetTransform (only
-- GetScene, mainName and environment), and no script of theirs calls these.)
function Streams:SetTransform(name, matrix)
    local st = streamNamed(name)
    if st and KrolBoot.forFramework then
        if st.ended then return end
        if debug.getmetatable(matrix) ~= Matrix then
            KrolBoot.typeError(3, -2, "SetStreamTransform", KrolBoot.typeName("matrix", "Matrix"), matrix, matrix ~= nil)
        end
        st.transform = matrix
        KrolBoot.streamTransform(st)
        return
    end
    if st then st.transform = matrix end
end
-- (Games 21 to 25 and 01R: the stream's matrix is copied and then written over with the identity, so the answer is
-- always the identity.)
function Streams:GetTransform(name)
    if krol.feature.streamTransformIdentity then return Matrix.identity end
    local st = streamNamed(name)
    return st and st.transform or Matrix.identity
end
-- (From game 25 on, as the original does, these are the scene's, by other names: `Scene:GetStreamScene`
-- and so on, the same lookups of a stream by its name.)
Scene.GetStreamScene = function(_, ...) return Streams:GetScene(...) end
-- (Games 26 to 32: the scene's name as it was looked up, in capitals, which the scripts compare with names written
-- so.)
if krol.feature.streamSceneUpper then
    Scene.GetStreamScene = function(_, ...)
        local name = Streams:GetScene(...)
        return type(name) == "string" and string.upper(name) or name
    end
end
Scene.GetStreamTime = function(_, ...) return Streams:GetTime(...) end
Scene.GetStreamFrame = function(_, ...) return Streams:GetFrame(...) end
Scene.GetStreamZ = function(_, ...) return Streams:GetZ(...) end
Scene.GetStreamTransform = function(_, ...) return Streams:GetTransform(...) end
Scene.SetStreamTransform = function(_, ...) return Streams:SetTransform(...) end
Scene.GetStreams = Scene.GetStreams or function(_, ...) return Streams:GetStreams(...) end
-- (The place the main stream is in, as the last of its scenes' summaries to name one names it: "LOB", "CUL" and so on.
-- Game 23's calls and some conversations have summaries naming no place; the theme manager stops if told of a place it
-- does not know, "" among them, so such a scene leaves the place as it was.)
-- (Games 22 to 25 and 01R: the place is the one the summary of the main stream's current scene names, empty
-- when it names none or there is no scene; the last place named is not kept.)
function KrolBoot.mainEnvironment()
    for i = 1, #(mainStream.records or {}) do
        local r = krol.backing(mainStream.records[i])
        if r.kind == "Summary" then return type(r.env) == "string" and r.env or "" end
    end
    return ""
end
-- (Games 21 and the second Dossier game the same: their `Streams.environment` is game 22's, the main stream's current
-- scene's summary's place.)
setmetatable(Streams, { __index = function(_, k)
    if k == "environment" and krol.feature.streamsPlaceFromSummary then
        return KrolBoot.mainEnvironment()
    end
    if k == "environment" then return mainStream.environment or "" end
end })

