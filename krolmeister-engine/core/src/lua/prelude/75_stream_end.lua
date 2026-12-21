-- Part of the Krolmeister Project (2019-2026).
-- ── a stream's end and records let go ─────────────────────────────────────
-- A stream leaves its scene: its movies are closed and its records dropped.
local function clearStream(st)
    -- (Each record is told it dies first, in the order made: the later games' conversations take their panels down so,
    -- and their puzzles keep their state. A callback the original names.)
    -- (They are told with the scene still theirs: a conversation looks itself up by the scene's name.)
    if st.scene and st.scene ~= "" then
        Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = st.time, st.scene, st.name, st.elapsed or 0, st.frame or 0
    end
    -- (Games 19 to 25, 01R and the second Dossier game, as games 19, 22 and 24 do: the scene's teardown first has the stream's part ask each
    -- of its records, in the order made, to put its state by as for a saved game, with no name (nil), then tells
    -- each it dies; the overlapped Sudoku keeps the digits of one of its grids for the next only so.)
    if krol.feature.teardownSavesRecords and not st.skipSave then
        for i = 1, #st.records do
            local r = krol.backing(st.records[i])
            if type(r.OnSave) == "function" then
                local ok, why = pcall(r.OnSave, st.records[i])
                if not ok then note("a record's saving stopped: " .. tostring(why)) end
            end
        end
    end
    st.skipSave = nil
    for i = 1, #st.records do
        local r = krol.backing(st.records[i])
        -- (Games 26 to 32: told as the original tells it, see `KrolBoot.tellOnDie` in framework/25_hotspots_and_kinds.lua.)
        if KrolBoot.tellOnDie then
            KrolBoot.tellOnDie(st.records[i], r)
        elseif type(r.OnDie) == "function" then
            local ok, why = pcall(r.OnDie, st.records[i])
            if not ok then note("OnDie stopped: " .. tostring(why)) end
        end
    end
    for i = 1, #st.records do KrolBoot.letGo(krol.backing(st.records[i])) end
    KrolBoot.dropPanels(st.records)
    -- (Games 26 to 32: the scene's nodes given back, see `KrolBoot.sceneGone` in framework/08_message_hub.lua.)
    if KrolBoot.sceneGone then KrolBoot.sceneGone(st) end
    st.records = {}
    st.renderAttachment = nil  -- (game 19: the scene's own, gone with it)
    st.receiveMessage = nil      -- (games 19 to 25, 01R, D01, D02: the same; see `KrolBoot.sceneTakes`)
end
KrolBoot.clearStream = clearStream
-- A record let go: what it holds open is closed.
function KrolBoot.letGo(r)
    if r.movieId then krol.movies_close(r.movieId) end
    if r.bgMovie then krol.movies_close(r.bgMovie) end
    if r.sheetIds then closeSheet(r) end
    -- (Games 19 to 21: a conversation leaves the running set and destroys its replies' controls.)
    if r.kind == "Convo" and KrolBoot.convoGone then KrolBoot.convoGone(r) end
end

-- (Games 22 to 25 and 01R: a record made with `scriptOwns` set belongs to the scripts. Each scene's
-- Lua collector is stopped but for one full pass after each frame of a stream not paused; each script value that held a
-- record is counted on it, and a record so owned whose last such value the pass frees is let go: taken out of its
-- scene's records and freed, so neither worked, drawn nor told it dies at the scene's end. Games 24 and 25 tell it
-- OnDie as it is let go (and their teardown passes over a record so told); games 22, 23 and 01R tell it nothing. Here
-- the pass is Lua's own over the one state every scene shares, with the engine's own lists of records held apart from
-- it for the moment, so what the scripts still reach decides.)
function KrolBoot.holdRecordsApart(st, shown)
    local held, backs = nil, nil
    local list = st.records
    for i = 1, #list do
        local r = krol.backing(list[i])
        if r.scriptOwns == true then
            held, backs = held or setmetatable({}, { __mode = "v" }), backs or {}
            held[i], backs[i], list[i] = list[i], r, false
        end
    end
    if held then
        for k = 1, #shown do
            if shown[k].r.scriptOwns == true then shown[k].u = nil end
        end
    end
    return held, backs
end
function KrolBoot.putRecordsBack(st, shown, held, backs)
    local list, n, total, freed, back = st.records, 0, #st.records, {}, {}
    for i = 1, total do
        local u = list[i]
        if u == false then
            u = held[i]
            if u == nil then freed[#freed + 1] = backs[i] else back[backs[i]] = u end
        end
        if u then
            n = n + 1
            list[n] = u
        end
    end
    for i = total, n + 1, -1 do list[i] = nil end
    local m = 0
    for k = 1, #shown do
        local e = shown[k]
        if e.u == nil then e.u = back[e.r] end
        if e.u ~= nil then
            m = m + 1
            shown[m] = e
        end
    end
    for k = #shown, m + 1, -1 do shown[k] = nil end
    for _, r in ipairs(freed) do
        if krol.feature.ownedRecordsToldOnDie and type(r.OnDie) == "function" then
            local ok, why = pcall(r.OnDie, krol.object(r, RecordMeta))
            if not ok then note("OnDie stopped: " .. tostring(why)) end
        end
        KrolBoot.letGo(r)
    end
end
function KrolBoot.collectDropped(st, shown)
    local held, backs = KrolBoot.holdRecordsApart(st, shown)
    if not held then return end
    collectgarbage("collect")
    KrolBoot.putRecordsBack(st, shown, held, backs)
end

enterStream = function(st, name, again)
    local script = sceneScript(name)
    -- (As the main stream leaves a scene the game's own script for that is run, with the scene still the one
    -- being left: it tidies the interface and has the game saved. Not when a scene is only made afresh.)
    -- (The first Dossier game: not for a stream that is being ended; a load or a new game ends every stream, the main
    -- one too, before the game's streams are made again, so the loaded game's first scene is entered with no OnSceneEnd
    -- for the one left.)
    local sceneEndSkipped = krol.feature.sceneEndSkippedWhileLoading and (KrolBoot.loadingGame or KrolBoot.loadSceneOwed)
    if st == mainStream and st.scene ~= "" and not again and not sceneEndSkipped and krol.has("OnSceneEnd") then
        records = st.records
        Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = st.time, st.scene, st.name, st.elapsed or 0, st.frame or 0
        krol.include("OnSceneEnd", "", st.globals)
    end
    krol.log((st == mainStream and "scene " or ("stream " .. st.name .. ": scene ")) .. script)
    -- (The first Dossier game: a scene begun marks the game changed, unless a load is under way.)
    -- (The main scene a load goes to is part of the load.)
    if krol.feature.sceneBegunMarksChanged then
        if KrolBoot.loadingGame or KrolBoot.loadSceneOwed then
            if st == mainStream then KrolBoot.loadSceneOwed = nil end
        else
            KrolBoot.sceneChangedSinceSave = true
        end
    end
    -- (Games 22 to 25 and 01R: any stream's change of scene marks the game as changed.)
    if (st == mainStream or krol.feature.anySceneChangeMarksPlayed) and KrolBoot.markPlayed then KrolBoot.markPlayed() end
    -- (And any stream's change of scene owes the game's own save: see `KrolBoot.autoSave`.)
    if KrolBoot.autoSaveOn then KrolBoot.autoSaveOwed = true end
    clearStream(st)
    if KrolBoot.sceneMade then KrolBoot.sceneMade(st) end
    st.time = 0
    st.frames = 0
    st.scene, st.sceneGone = script, nil
    records = st.records
    -- (Game 22's scenes have no loadstring.)
    if krol.feature.scenesLackLoadstring then
        st.globals = setmetatable({}, { __index = function(_, k)
            if k == "loadstring" then return nil end
            return _G[k]
        end })
    else
        st.globals = setmetatable({}, { __index = _G })
    end
    -- (A scene's scripts reach their own globals through `_G` as well, as in the original a plain global and `_G`'s
    -- field of that name are one: game 24's card game finds its players' makers by `_G["Make" .. kind]`.)
    st.globals._G = st.globals
    -- (The first Dossier game: each scene's scripts have a Message of their own, which names the scene as the sender of
    -- what they send. Games 19 to 25, 01R and D02 the same.)
    if krol.feature.sceneOwnMessage then st.globals.Message = setmetatable({ krolScene = script }, { __index = Message }) end
    sceneGlobals = st.globals
    -- (A scene being made has had no frame yet, so the time since its last frame is nothing: game 22's
    -- driving camera tests `Scene.elapsedTime == 0` as it is made, to start still.)
    st.elapsed = 0
    Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime = 0, script, st.name, 0
    -- (A later game's start-up names helper scripts that every scene gets before its own.)
    for _, helper in ipairs(sceneHelpers) do krol.include(helper, "", sceneGlobals) end
    -- (A stream whose scripts are a player's part's, games 22 to 25 and 01R's interface, is made from that archive
    -- first.)
    local was = archive
    if st.archive then archive = st.archive end
    -- (While the scene's script has its first run the stream is still changing to it, or being begun: see
    -- `krol.feature.changeRefusedWhileScriptRuns`.)
    st.scriptRunning, st.scriptRunningFirst = script, st.everEntered ~= true
    if not krol.include(script, st.archive or "", sceneGlobals) then krol.log("no script for scene " .. script) end
    st.scriptRunning, st.scriptRunningFirst, st.everEntered = nil, nil, true
    archive = was
    KrolBoot.sceneBegun(st)
end

