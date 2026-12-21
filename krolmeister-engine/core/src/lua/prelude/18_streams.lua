-- Part of the Krolmeister Project (2019-2026).
-- ── streams and their scenes ──────────────────────────────────────────────
-- The scene's records one after another, for a loop: in the order they were made, or the other way.
function Scene:ARs(way)
    -- (The first Dossier game: the way, "forward" or "backward" whatever its capitals, must be
    -- given, or it is an error; the scene's live list is walked, counted from zero.)
    if krol.feature.recordsWalkNeedsWay then
        local w = type(way) == "string" and string.lower(way) or nil
        if w ~= "forward" and w ~= "backward" then error("Scene:ARs's way must be forward or backward, not " .. tostring(way), 2) end
        local list = records
        local i = w == "forward" and -1 or nil
        return function()
            if w == "forward" then
                i = i + 1
                if i < #list then return i, list[i + 1] end
            else
                i = (i == nil) and (#list - 1) or (i - 1)
                if i >= 0 and i < #list then return i, list[i + 1] end
            end
        end
    end
    local list = {}
    -- (Game 19: a record is walked only once its scene has taken it in, as its stream's next work begins; see
    -- `workStream`. A map made while its scene is being made moves none of the records made with it.)
    if krol.feature.recordsWalkJoined then
        for i = 1, #records do
            local r = krol.backing(records[i])
            if r == nil or r.krolJoined then list[#list + 1] = records[i] end
        end
    else
        for i = 1, #records do list[i] = records[i] end
    end
    local i, step, stop = 0, 1, #list + 1
    if way == "backward" or way == "reverse" then i, step, stop = #list + 1, -1, 0 end
    return function()
        i = i + step
        if i ~= stop then return i, list[i] end
    end
end
function Scene:IsEmpty() return #records == 0 end

-- The scene a stream is in, or an empty name if no such stream is running: the scripts ask this to learn whether
-- one is, and every one of them tests the answer against the empty name.
function Streams:GetScene(stream)
    local st = streamNamed(stream)
    if st == nil or st.ended or st.sceneGone then return "" end
    return st.scene
end

-- (Games 22 to 25 and 01R, as the original does: the facing a stream's scene is shown at, or -1 if the stream has no
-- scene.
-- Game 24's rooms place things by it.)
function Streams:GetFrame(stream)
    local st = streamNamed(stream or Scene.streamName)
    if st == nil or st.ended or st.scene == nil then return -1 end
    return st.frame or 0
end

-- A change of scene names the stream it is for and then the scene.
-- (Games 19 to 25, 01R, the second Dossier game and 26 to 32: a stream keeps one waiting change of scene, and a change
-- asked for while one is waiting is dropped, whether a script asks it or a place naming a scene does (games 19 to 25,
-- 01R and the second Dossier game: a change to "s32767", no scene, is dropped too). So the first change asked for in a
-- frame is the one made: game 19's bog takes the way of the arrow clicked, whose place is the first of the four to
-- ask once the step's fade is done.)
function KrolBoot.changeWaiting(st)
    if not krol.feature.changeWaitingKept then return false end
    if st == nil then return nextScene ~= nil end
    if st.pending ~= nil then return true end
    return st.name == Scene.streamName and nextScene ~= nil
end
-- (Games 19 to 25, 01R and both Dossier games: a change naming a stream that is not running (none of that name, or one
-- ended) is the game's fatal error, its words naming the stream, and the game ends.)
-- A change of scene names the stream it is for and then the scene (see `KrolBoot.changeWaiting`,
-- `krol.feature.changeForStoppedStreamFatal`).
function Scene:ChangeScene(stream, name)
    if name == nil then name, stream = stream, nil end
    if krol.feature.changeToNoSceneDropped and string.lower(tostring(name)) == "s32767" then return end
    local st = stream and streamNamed(stream) or nil
    if krol.feature.changeForStoppedStreamFatal and stream ~= nil and (st == nil or st.ended) then
        local words = krol.program_text("scene-change", "not_running")
        if words == nil or words == "" then words = "(a change of scene for a stream not running: %s)" end
        krol.end_program(string.format(words, tostring(stream)), krol.program_text("scene-change", "not_running_title") or "")
        return
    end
    if st == nil and stream ~= nil then krol.fallback("lua.scene.change_unknown_stream", tostring(stream) .. " " .. tostring(name)) end
    if st == nil or st.name == Scene.streamName then
        -- (for the stream being worked (or the main one, if none is))
        if st == nil and Scene.streamName ~= mainStream.name then
            if not KrolBoot.changeWaiting(mainStream) then mainStream.pending = name end
        elseif not KrolBoot.changeWaiting(streamNamed(Scene.streamName)) then
            nextScene = name
        end
    elseif not KrolBoot.changeWaiting(st) then
        st.pending = name
    end
end

-- (The first Dossier game and game 19: `Scene:BeginStream(name, scene, number, how, captureInput, restartParent)`. The
-- number is the scene's own number, the facing it is shown at (as the later games' `frame`); the word is "manual",
-- "withScene" or "withStream", anything else an argument error; the first yes-or-no has the stream take the input from
-- those behind it; the last has the scene of the stream that began it made afresh, at its number, when it ends (unless
-- a change is already waiting there). A "withScene" stream ends as the stream that began it changes scene; a stream
-- ending ends those it began that are not "manual". See the streams' update.)
function Scene:BeginStream(name, scene, number, how, holdsMain, afresh)
    -- (The later games give one table: the stream, its scene, and how it ends.)
    local frame, isUI = nil, false
    if krol.feature.beginStreamPlainArgs and type(name) ~= "table" then
        frame = tonumber(number)
        -- (The original's argument error; its words here are this project's.)
        if how ~= "manual" and how ~= "withScene" and how ~= "withStream" then
            error("bad argument #4 to 'BeginStream' (a stream ends manual, withScene or withStream)", 2)
        end
    end
    if type(name) == "table" then
        local t = name
        name, scene, how, holdsMain, afresh = t.stream, t.scene, t.ends, t.captureInput, nil
        frame = tonumber(t.frame)  -- (as the original does: the node's frame the scene is shown at)
        -- (Games 22 to 25 and 01R: `restartParent` has the scene of the stream that began it made afresh when it ends.
        -- Game 21 and the second Dossier game the same: they read the table as game 22 does; the second Dossier game's
        -- profile pop-up counts on it to begin a new game.)
        if krol.feature.restartParentAfresh then afresh = t.restartParent == true end
        -- (Game 22: a stream begun with `isUI` hangs under the screen's handler, not the scene's view; see sceneOwned.)
        isUI = t.isUI == true
    end
    if name == nil or name == mainStream.name then return end
    local st = streamNamed(name)
    -- (Games 22 to 25 and 01R: a stream already running with a change waiting keeps that change; the new one is
    -- dropped.)
    if krol.feature.beginKeepsWaitingChange and st ~= nil and not st.ended and st.pending ~= nil then return end
    -- (beginRunningStreamIgnored: a stream of that name already running is left as it is; the begin does nothing.)
    if krol.feature.beginRunningStreamIgnored and st ~= nil and not st.ended then return end
    -- (Games 22 to 25 and 01R: streams are worked in the order begun; one begun again after it ended is a new stream at
    -- the end of that order. See `KrolBoot.workOrder`.)
    local fresh = st == nil or st.ended
    if st == nil then
        st = { name = name, records = {}, time = 0, scene = "", paused = false, beganBy = Scene.streamName }
        -- (The first Dossier game and games 22 to 25 and 01R: the stream keeps the scene its beginner was running.)
        local by = streamNamed(Scene.streamName)
        st.creatorScene = by and by.scene or ""
        streams[#streams + 1] = st
    end
    if fresh then KrolBoot.markBegun(st) end
    st.withScene = how == "withScene"
    st.ends = how
    st.holdsMain = holdsMain and true or false
    -- (Games 19 and 20: the layer a stream is given as it is begun, 0 for one not taking the input, and for one that
    -- does the highest layer held then, plus one. The main stream, always listed here, is in layer 0, so a stream
    -- taking the input never finds the layers empty; see `krol.feature.streamInputLayers`.)
    if krol.feature.streamInputLayers and (fresh or st.layer == nil) then
        local top = 0
        for _, o in ipairs(streams) do
            if o ~= st and not o.ended and (o.layer or 0) > top then top = o.layer end
        end
        st.layer = st.holdsMain and top + 1 or 0
    end
    st.afresh = afresh == true
    st.isUI = isUI
    st.pending = scene
    st.pendingFrame = frame
    -- (The first Dossier game: a stream with no scene yet is updated once as it is made, and that update makes and
    -- starts its first scene at once, inside this call; the records the scene makes are added at the stream's next
    -- update (see `KrolBoot.markRecordsAdded`). A change on a stream that has a scene waits for its update. The second
    -- Dossier game and game 20 the same: a stream's scene name is answered right after it is begun.)
    if krol.feature.streamFirstSceneAtOnce and (st.scene == nil or st.scene == "") and scene ~= nil then
        local was = { records, sceneGlobals, Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame }
        st.pending, st.pendingFrame = nil, nil
        st.frame = frame or 0
        enterStream(st, scene)
        records, sceneGlobals = was[1], was[2]
        Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = was[3], was[4], was[5], was[6], was[7]
    end
end
Scene.Change = Scene.ChangeScene  -- (one function under two names in the later games)
function Scene:EndStream(name)
    if name == nil then name = Scene.streamName end
    local st = streamNamed(name)
    if st == nil then krol.fallback("lua.stream.end_unknown", tostring(name)) end
    if st == nil or st == mainStream then return end
    st.ended = true
end
-- (Games 22 to 25 and 01R: every frame the streams are worked in the order they were begun, a new game beginning the
-- managers' stream before the main one, and a load beginning the saved streams again in their saved order. Each stream
-- gets the next number as it is begun.)
KrolBoot.begunCount = 0
function KrolBoot.markBegun(st)
    KrolBoot.begunCount = KrolBoot.begunCount + 1
    st.begunAt = KrolBoot.begunCount
end
-- (The streams' places in the list, in the order they are worked: for games 22 to 25 and 01R by when each was begun,
-- the main stream at its own place among them; otherwise the list's order, the main stream first. The list's order
-- itself, which gives each stream its band of depth, is left as it is.)
function KrolBoot.workOrder()
    local order = {}
    for i = 1, #streams do order[i] = i end
    if krol.feature.streamsWorkedByBegun then
        -- (The interface's own stream is not in the original's list: it is worked after all of them.)
        table.sort(order, function(a, b)
            local ua, ub = streams[a].name == "UIStream", streams[b].name == "UIStream"
            if ua ~= ub then return ub end
            local x, y = streams[a].begunAt or 0, streams[b].begunAt or 0
            if x ~= y then return x < y end
            return a < b
        end)
    elseif krol.feature.streamsWorkedUIFirst then
        -- (Game 20: the list is in the order the streams were begun, each one begun put at its
        -- end; a new game and a load empty it first, and the main stream is begun anew there, after the starting
        -- player's own stream or at its saved place. Here the main stream stays first in the list, at its place
        -- among the others by when it was begun. The interface's own stream, held apart from the list, has its clock
        -- moved on before every listed stream's: it is worked first.)
        table.sort(order, function(a, b)
            local ua, ub = streams[a].name == "UIStream", streams[b].name == "UIStream"
            if ua ~= ub then return ua end
            local x, y = streams[a].begunAt or 0, streams[b].begunAt or 0
            if x ~= y then return x < y end
            return a < b
        end)
    elseif krol.feature.streamsWorkedByNode then
        -- (Games 26 to 32: each node's update is pushed at the end of its parent's update list as the node is made, and
        -- the list is walked from its start, not by z. The viewport's node is made before the interface's, so the
        -- viewport's streams are worked first, then the interface's, each layer's in the order their nodes were made
        -- (`krolNodeOrder`, framework/08_message_hub.lua): at the start MANAGER, the main stream, then CHEAT, UI. A stream begun again
        -- has a new node, at its layer's end.)
        table.sort(order, function(a, b)
            local sa, sb = streams[a], streams[b]
            local la, lb = sa.inVP == false and 1 or 0, sb.inVP == false and 1 or 0
            if la ~= lb then return la < lb end
            local x, y = sa.krolNodeOrder or 0, sb.krolNodeOrder or 0
            if x ~= y then return x < y end
            return a < b
        end)
    end
    return order
end
-- (The interface's own streams, the clock's manager and the area's, which a saved game does not carry: so in the
-- other games. Games 22 to 25 and 01R: every scripted stream is saved, none being begun as an interface stream; only
-- the original's own UIStream is not. Game 21 and the second Dossier game the same; a stream begun with `isUI` is left
-- out where the streams are saved.)
function KrolBoot.systemStream(name)
    name = tostring(name)
    if krol.feature.onlyUIStreamUnsaved then return name == "UIStream" end
    return name == "ManagerStream" or name == "EnvStream" or name == "UIStream" or string.find(name, "^Journal_") ~= nil
        or string.find(name, "^Tasklist_") ~= nil
end
-- (Games 22 to 25 and 01R: a loaded game goes on from its streams: every other stream is ended, the main stream goes to
-- its scene, and the rest are begun again at theirs. See `saveGame`.)
function KrolBoot.resume(saved, who, fresh)
    Player.curViewableStream = ""
    for i = 2, #streams do
        if not KrolBoot.systemStream(streams[i].name) then streams[i].ended = true end
    end
    if krol.feature.loadResumesStreams then return KrolBoot.resumeStreams(saved, who) end
    -- (The managers' stream begun afresh, its records not asked to put their state by. No packaged title comes here
    -- with one: games 22 to 25 and 01R and game 21 and the second Dossier game resume by `KrolBoot.resumeStreams`;
    -- games 19 and 20 and the first Dossier game have no managers' scene (no MANAGERMAIN_SC or MANAGER_MAIN_SC in their
    -- packages), and games 26 to 32 load by their own tear-down (framework/43_game_save_load_leave.lua).)
    local managers = streamNamed("ManagerStream")
    if managers and managers.scene ~= "" then
        managers.skipSave = true
        managers.pending = managers.scene
    end
    -- (The player's own interface streams are begun as a switch to that player begins them, if they are not the
    -- ones running: from the menu, the default player's are.)
    if who ~= nil and (who ~= rawget(Player, "name") or not streamNamed("Journal_" .. tostring(who) .. "_Stream")) then
        for i = 1, #streams do
            local owner = string.match(streams[i].name, "^Journal_(.-)_Stream$")
            if owner and owner ~= who then rawset(Player, "name", owner) end
        end
        if rawget(Player, "name") == who then rawset(Player, "name", "") end
        KrolBoot.resuming = true
        Player:Switch(who)
        KrolBoot.resuming = false
    end
    -- (Game 20: its load first empties the list of streams, each ended and taken out, and only then makes each saved
    -- stream anew and adds it at the list's end, in the saved order. So every stream of the sitting but the main one is
    -- taken out here, its scene ended without its records putting their state by, which would write the sitting's over
    -- the loaded game's. The main stream is kept first in the list. The interface's own
        -- stream, UIStream, is not in the original's list: it is held apart, kept through a load and never saved; a new
        -- game
    -- ends it with the list, and the switch to the starting player begins it anew (see `KrolBoot.becomePlayer`).)
    if krol.feature.loadEmptiesStreamList then
        for i = #streams, 2, -1 do
            local old = streams[i]
            if old ~= mainStream and (fresh or old.name ~= "UIStream") then
                if old.scene and old.scene ~= "" and #old.records > 0 then
                    old.skipSave = true
                    KrolBoot.clearStream(old)
                end
                table.remove(streams, i)
            end
        end
        -- (A new game, as game 20 makes one: with the list empty, the starting player is switched to, the
        -- player becoming the one playing ending "<switchAwayScene>_Stream" and, when its boot names a becoming scene,
        -- beginning "<switchToScene>_Stream" with it; only then is the main stream begun. So the player's stream is
        -- first in the list and the main stream second. The original's boot begins its game the same way.)
        if fresh then KrolBoot.becomePlayer() end
    end
    for _, s in ipairs(saved) do
        if s.name == mainStream.name then
            mainStream.pending, mainStream.pendingFrame = s.scene, tonumber(s.frame)
            -- (Game 20: begun anew at its place in the saved order, see `KrolBoot.workOrder`.)
            if krol.feature.loadEmptiesStreamList then KrolBoot.markBegun(mainStream) end
        elseif not (krol.feature.uiStreamHeldApart and s.name == "UIStream") then  -- (game 20: kept as above; older saves list it)
            Scene:BeginStream({ stream = s.name, scene = s.scene, frame = s.frame, ends = s.withScene and "withScene" or "manual",
                                captureInput = s.holds })
            local st = streamNamed(s.name)
            if st then st.ended = false end
            -- (An item being looked at stays out of the inventory until its stream ends, as when it was saved.)
            if string.sub(s.name, 1, 7) == "INVSTR_" then Player.curViewableStream = s.name end
        end
    end
end
-- (Game 20: the switch's step for the player becoming the one playing, see `KrolBoot.resume`:
-- the player's boot script and the text table it names are run, the interface is made again (see
-- `KrolBoot.restartInterfaceStream`), and then the player's streams are ended and begun.)
function KrolBoot.becomePlayer()
    KrolBoot.restartInterfaceStream()
    local player = type(KrolBoot.player) == "table" and KrolBoot.player or {}
    local function named(s) return type(s) == "string" and s ~= "" end
    if named(player.switchAwayScene) then Scene:EndStream(player.switchAwayScene .. "_Stream") end
    if named(player.switchToScene) then
        Scene:BeginStream({ stream = player.switchToScene .. "_Stream", scene = player.switchToScene, ends = "manual" })
    end
end
-- (Games 22 to 25 and 01R: a load ends every stream and begins each saved one again, in the order they were begun, at
-- its saved scene and frame and with its pause; the managers' and the area's among them. The player saved is made the
-- one playing without the scenes of a switch. The main scene's place is then compared with none, so the area's change
-- it asks for is dropped behind the area stream's own, already waiting, or the area stream ended if the place has no
-- script.)
function KrolBoot.resumeStreams(saved, who)
    if who ~= nil and who ~= rawget(Player, "name") then
        rawset(Player, "name", tostring(who))
        local players = type(KrolBoot.players) == "table" and KrolBoot.players or {}
        local file = type(players.characters) == "table" and players.characters[tostring(who)]
        -- (In a state of its own, as game 22 does: see `KrolBoot.runStartScripts`.)
        if type(file) == "string" then krol.include(string.upper(file) .. "_BOOT_SC", string.lower(file), setmetatable({}, { __index = _G })) end
    end
    mainStream.sceneEnvironment = nil
    for _, s in ipairs(saved) do
        if s.name == mainStream.name then
            mainStream.pending, mainStream.pendingFrame = s.scene, tonumber(s.frame)
            mainStream.paused = s.paused == true
            KrolBoot.markBegun(mainStream)  -- (its place among the streams begun again, as saved)
        else
            local st = streamNamed(s.name)
            if st then
                -- (A stream of the same name still in the list from the sitting is taken out first: the saved one
                -- is begun anew in its place.)
                for i = #streams, 2, -1 do
                    if streams[i] == st then table.remove(streams, i) end
                end
            end
            Scene:BeginStream({ stream = s.name, scene = s.scene, frame = s.frame, ends = s.withScene and "withScene" or "manual",
                                captureInput = s.holds })
            st = streamNamed(s.name)
            if st then
                st.ended = false
                st.paused = s.paused == true
                -- (The managers' scene is made at once, before the main scene that calls on its managers, as the game's
                -- start makes it.)
                if s.name == "ManagerStream" and st.pending then
                    local to = st.pending
                    st.pending = nil
                    enterStream(st, to)
                end
            end
            if string.sub(s.name, 1, 7) == "INVSTR_" then Player.curViewableStream = s.name end
        end
    end
    -- (A new game, and a saved game that keeps neither the managers' stream nor the player's own: those are begun
    -- afresh. A game saved with every stream is restored as it was.)
    if KrolBoot.allStreamsSaved then return end
    local hasManagers, hasPlayer = false, false
    for _, s in ipairs(saved) do
        if s.name == "ManagerStream" then hasManagers = true end
        if string.find(tostring(s.name), "^Journal_") or string.find(tostring(s.name), "^Tasklist_") then hasPlayer = true end
    end
    if not hasManagers and KrolBoot.managerScene then
        local old = streamNamed("ManagerStream")
        for i = #streams, 2, -1 do
            if streams[i] == old then table.remove(streams, i) end
        end
        Scene:BeginStream({ stream = "ManagerStream", scene = KrolBoot.managerScene, ends = "manual" })
        local st = streamNamed("ManagerStream")
        if st and st.pending then
            local to = st.pending
            st.pending = nil
            enterStream(st, to)
        end
    end
    if not hasPlayer then KrolBoot.playerScene("switchToScene", rawget(Player, "name")) end
end
function Scene:PauseStream(name)
    local st = streamNamed(name or Scene.streamName)
    if st then st.paused = true else krol.fallback("lua.stream.pause_unknown", tostring(name)) end
end
function Scene:ResumeStream(name)
    local st = streamNamed(name or Scene.streamName)
    if st then st.paused = false else krol.fallback("lua.stream.resume_unknown", tostring(name)) end
end

