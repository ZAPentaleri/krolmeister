-- Part of the Krolmeister Project (2019-2026).
-- ── a game's start ────────────────────────────────────────────────────────
-- (Games 22 to 25 and 01R, as game 22 starts: after the boot script, the game's text tables the boot names, in their
-- order; then the starting player's part (its archive, its boot script, the text table it names, the typefaces'
-- script, and the interface), and the player made the one playing; only then the managers' scene, in its stream.
-- After the typefaces' script the game begins the interface, once, as a stream of its own: `UIStream`, whose
-- scene is always `UI_Main_SC` (the players' list's `masterUIFile` is never read). That stream is kept apart: it is
-- worked after every other, never saved, and kept through a load (see `KrolBoot.workOrder`, `KrolBoot.systemStream`).
-- It is made at once, as the managers' scene is: the first scene's scripts send to the interface's panels as they
-- are made.)
-- (In game 22 the boot's text tables, the player's boot script and the text table it names each
-- run in a state of their own, closed at once, so that only what their Create calls register is kept.)
function KrolBoot.ownState() return setmetatable({}, { __index = _G }) end
function KrolBoot.runStartScripts(managers)
    local boot = type(KrolBoot.boot) == "table" and KrolBoot.boot or {}
    if type(boot.textFiles) == "table" then
        for _, name in ipairs(boot.textFiles) do krol.include(name, "", KrolBoot.ownState()) end
    end
    local players = type(KrolBoot.players) == "table" and KrolBoot.players or {}
    local who = type(players.characters) == "table" and players.characters[players.startingPlayer]
    if type(who) == "string" then
        archive = string.lower(who)
        krol.include(string.upper(who) .. "_BOOT_SC", archive, KrolBoot.ownState())
        local player = type(KrolBoot.player) == "table" and KrolBoot.player or {}
        if type(player.autotextFile) == "string" then krol.include(player.autotextFile, archive, KrolBoot.ownState()) end
        archive = ""
        krol.include("FONT_SC", "", setmetatable({}, { __index = _G }))
        if streamNamed("UIStream") == nil then
            local was = { records, sceneGlobals, Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame }
            Scene:BeginStream({ stream = "UIStream", scene = "UI_Main_SC", ends = "manual" })
            local ui = streamNamed("UIStream")
            ui.archive = string.lower(who)  -- (its scripts are the starting player's part's)
            ui.pending = nil
            enterStream(ui, "UI_Main_SC")
            records, sceneGlobals = was[1], was[2]
            Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = was[3], was[4], was[5], was[6], was[7]
        end
        if players.startingPlayer then rawset(Player, "name", tostring(players.startingPlayer)) end
        archive = ""
        -- (In game 22 the start-up makes the starting player current by the same switch: its becoming stream,
        -- "<scene>_Stream", is begun when its boot names a leaving scene. See `switchPlayer`.)
        local player = type(KrolBoot.player) == "table" and KrolBoot.player or {}
        local function named(s) return type(s) == "string" and s ~= "" end
        if named(player.switchAwayScene) and named(player.switchToScene) then
            Scene:BeginStream({ stream = player.switchToScene .. "_Stream", scene = player.switchToScene, ends = "manual" })
        end
        -- (Game 20: its boot begins the game as a new game does, the main stream after the player's own; see
        -- `KrolBoot.resume`.)
        if krol.feature.bootBeginsNewGame then KrolBoot.markBegun(mainStream) end
    else
        krol.include("FONT_SC", "", setmetatable({}, { __index = _G }))
    end
    archive = ""
    -- (Games 20 and 21: the same start, with no managers' scene, which they have not.)
    if managers == nil then return end
    KrolBoot.managerScene = managers
    Scene:BeginStream({ stream = "ManagerStream", scene = managers, ends = "manual" })
    -- (It is entered at once: the first scene's scripts call on the managers as they are made.)
    local st = streamNamed("ManagerStream")
    if st and st.pending then
        local to = st.pending
        st.pending = nil
        enterStream(st, to)
    end
end
function krol_start(scripts)
    local was = readBack(krol.save_read("settings"))
    if type(was) == "table" then
        for kind = 0, 2 do
            if tonumber(was[kind + 1]) then
                volumes[kind] = tonumber(was[kind + 1])
                krol.kind_volume(kind, volumes[kind])
            end
        end
        if tonumber(was[4]) then KrolBoot.textScale = tonumber(was[4]) end
        if was[5] == false then KrolBoot.captionsOn = false end
        if type(was[6]) == "table" then KrolBoot.matteColor = Color:New(was[6][1], was[6][2], was[6][3], was[6][4]) end
    end
    -- (The games whose fonts grow with the text size: with no size kept, it starts as the installed settings file's
    -- FontScale gives it, in thousandths (1270 in games 19 to 25 and 01R as installed), 1000 when it gives none.)
    if krol.feature.fontScaleBySize and not (type(was) == "table" and tonumber(was[4])) then
        local installed = tonumber((krol.installed_setting("FontScale")))
        KrolBoot.textScale = (installed and installed > 0 and installed or 1000) / 1000
    end
    -- (Games 19 to 25, 01R and both Dossier games: a kind of sound with no volume kept starts at the loudness the
    -- installed settings file gives, 50 when it gives none.)
    if krol.feature.volumesFromSettingsFile then KrolBoot.installedVolumes() end
    for i = 1, #scripts do
        local ours = string.sub(scripts[i], 1, 3) == "UI_" or string.sub(scripts[i], 1, 4) == "PUI_"
        archive = ours and "pui_default" or ""
        if krol.feature.interfaceStartsAtFontScript and scripts[i] == "FONT_SC" then
            -- (Games 20 and 21 and the second Dossier game: after the boot script, the boot's text files and the
            -- starting player's part, the typefaces and the interface in it, as games 22 to 25 and 01R begins them.
            -- Each of those runs in a fresh state of its own, closed after it.)
            KrolBoot.runStartScripts(nil)
        elseif krol.feature.fontScriptInPlayerPart and scripts[i] == "FONT_SC" then
            -- (Games 22 to 25 and 01R, as game 22 does: the typefaces' script is run in the starting player's part,
            -- below, not here.)
        elseif krol.feature.managersScriptStartsGame and (scripts[i] == "MANAGERMAIN_SC" or scripts[i] == "MANAGER_MAIN_SC") then
            KrolBoot.runStartScripts(scripts[i])
        elseif scripts[i] == "MANAGERMAIN_SC" or scripts[i] == "MANAGER_MAIN_SC" then
            -- (The managers' scene: it runs beside the game in a stream of its own.)
            archive = ""
            KrolBoot.managerScene = scripts[i]
            Scene:BeginStream({ stream = "ManagerStream", scene = scripts[i], ends = "manual" })
            -- (It is entered at once: the first scene's scripts call on the managers as they are made.)
            local st = streamNamed("ManagerStream")
            if st and st.pending then
                local to = st.pending
                st.pending = nil
                enterStream(st, to)
            end
            -- (Then the interface, as the boot script names it: the starting player's archive, its boot script,
            -- and the master interface script, run as the Dossier game's are.
            -- (Before them, the game's text tables the boot script names; after the player's boot script, the
            -- text table it names for the interface. No packaged title reaches this: games 22 to 25 and 01R take their
            -- own branch above, and games 19, 20, 21 and the Dossier games have no managers' scene and start in their
            -- own read orders (see LuaGame::start).)
            local boot = type(KrolBoot.boot) == "table" and KrolBoot.boot or {}
            if type(boot.textFiles) == "table" then
                for _, name in ipairs(boot.textFiles) do krol.include(name, "") end
            end
            local players = type(KrolBoot.players) == "table" and KrolBoot.players or {}
            local who = type(players.characters) == "table" and players.characters[players.startingPlayer]
            if type(who) == "string" then
                archive = string.lower(who)
                krol.include(string.upper(who) .. "_BOOT_SC", archive)
                local player = type(KrolBoot.player) == "table" and KrolBoot.player or {}
                if type(player.autotextFile) == "string" then krol.include(player.autotextFile, archive) end
                if type(players.masterUIFile) == "string" then krol.include(players.masterUIFile, archive) end
                -- (The starting player is the one playing; its becoming scene is run, as on a switch.)
                if players.startingPlayer then rawset(Player, "name", tostring(players.startingPlayer)) end
                archive = ""
                KrolBoot.playerScene("switchToScene", players.startingPlayer)
            end
        else
            -- (Games 22 to 25 and 01R and the first Dossier game: each start-up script runs in a state of its own,
            -- closed after it;
            -- only what its Init:Create calls keep stays, and no scene sees its globals. The interface's scripts share
            -- one state, as in the original. Games 19, 20 and 21 the same; in game 19 the player's boot and its text,
            -- PUI_DEFAULT_BOOT and UI_TEXT, also each in a state of its own, closed after it, and only UI_MAIN shared.)
            local ours = string.sub(scripts[i], 1, 3) == "UI_" or string.sub(scripts[i], 1, 4) == "PUI_"
            local bootOwnState = krol.feature.playerBootOwnState and (scripts[i] == "PUI_DEFAULT_BOOT" or scripts[i] == "UI_TEXT")
            local own = krol.feature.startupScriptsOwnState and (not ours or bootOwnState)
            if own then
                krol.include(scripts[i], archive, setmetatable({}, { __index = _G }))
            else
                krol.include(scripts[i], archive)
            end
            -- (The first Dossier game: the starting player's interface scripts kept, for a new game's player switch;
            -- see `KrolBoot.restartRootStream`. Game 19: the same, for its switch; see
            -- `KrolBoot.rerunInterfaceScripts`.)
            if krol.feature.interfaceScriptsKept and (ours or scripts[i] == "FONT") then
                KrolBoot.interfaceScripts = KrolBoot.interfaceScripts or {}
                table.insert(KrolBoot.interfaceScripts, { name = scripts[i], archive = archive, own = own })
            end
        end
    end
    archive = ""
    mainStream.records = {}  -- (the interface's scene makes a record of its own that is not the game's)
    records = mainStream.records
    -- (Games 22 to 25 and 01R: the interface made as the game starts belongs to no scene, whatever stream's records
    -- were at hand as it was made: the managers' stream's records are among them, and a load begins that stream
    -- afresh.)
    for _, p in ipairs(panels) do p.owner = nil end
    -- (No saved game is loaded at the start: the game begins at its boot scene with nobody playing, and a saved game
    -- is loaded only through the loader.)
    enterStream(mainStream, 0)
end

