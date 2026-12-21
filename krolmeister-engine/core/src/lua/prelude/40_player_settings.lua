-- Part of the Krolmeister Project (2019-2026).
-- ── players and their settings ────────────────────────────────────────────
-- Messages to the part of the engine that keeps players and their saved games. A player is named to it
-- ("setText", the name) and then it is told to act ("setValue", 1): the loader then makes that player the one
-- playing, with their saved game if they have one and a new game if not; the saver writes the game of the player
-- named. (The first Dossier game's list and removal of players are built as the original has them, see the loader
-- below; games 20 to 25, 01R and the second Dossier game share one save and load dialog
-- instead, and game 19 has it too (its saver lacking two of the steps, see `saveDialog`).)
local loaderName, saverName = nil, nil

-- How loud effects, voices and music are (0 to 100), kept for all players. The options panel's sliders ask these
-- engine things for the figure and tell them a new one; told a sound's name, one plays it, as a sample of how loud.
local volumes = {}
local volumeKinds = { engine_voicevolume = 0, engine_musicvolume = 1, engine_fxvolume = 2 }
local function volume(name, verb, a, b)
    local kind = volumeKinds[name]
    if verb == "getValue" then return volumes[kind] end
    if verb == "setValue" and tonumber(a) then
        volumes[kind] = tonumber(a)
        krol.kind_volume(kind, volumes[kind])
        KrolBoot.writeSettings()
    elseif verb == "setText" and type(b) == "string" then
        local channel = kind == 0 and SoundChannel.EngineVoice or kind == 1 and SoundChannel.EngineMusic or SoundChannel.UIFX
        -- (Games 22 to 25 and 01R: the sample plays on the interface's own voice, music or effects channel, and not at
        -- all while that channel is busy.)
        if krol.feature.sampleOnInterfaceChannels then
            channel = kind == 0 and SoundChannel.UIVOICE or kind == 1 and SoundChannel.UIMUSIC or SoundChannel.UIFX
            if krol.sound_playing(channel.number) then return true end
        end
        krol.sound_play(channel.number, b, false, 1)
    end
    return true
end
-- Each kind of sound with no volume kept: the loudness the installed settings file gives for it, 50 when it gives none.
function KrolBoot.installedVolumes()
    local keys = { [0] = "VoiceMasterVolume", [1] = "MusicMasterVolume", [2] = "SpecialEffectsMasterVolume" }
    for kind = 0, 2 do
        if volumes[kind] == nil then
            volumes[kind] = math.max(krol.installed_setting(keys[kind]) or 50, 0)
            krol.kind_volume(kind, volumes[kind])
        end
    end
end
-- (The settings kept for all players: the three volumes, then the text size as a hundredth.)
function KrolBoot.writeSettings()
    krol.save_write("settings", "return {" .. (volumes[0] or "nil") .. "," .. (volumes[1] or "nil") .. "," .. (volumes[2] or "nil") .. ","
                    .. tostring(KrolBoot.textScale or 1) .. "," .. tostring(KrolBoot.captionsOn ~= false) .. ","
                    .. (KrolBoot.matteColor and string.format("{%d,%d,%d,%d}", KrolBoot.matteColor.a, KrolBoot.matteColor.r,
                                                               KrolBoot.matteColor.g, KrolBoot.matteColor.b) or "nil") .. "}")
end
-- (Games 22 to 25 and 01R's captions: the options' checkbox asks "Engine_ClosedCaption" for the setting and sets it 1
-- or 0. As the original does: setting it shows or hides the caption box, "CCText", and the setting is kept. On when
-- nothing is kept, as the checkbox's script has it.)
-- (Games 22 to 25 and 01R's matte: the screen outside the scene's part of it, under the interface. As the original
-- does: the options' two choices send "Engine_Matte" the number of one of the game's text colors (4, black, or 5,
-- teal), and the matte takes that color's normal one, which is kept as `BackgroundColor`; opaque black when none is
-- kept. A choice asks with its number whether the matte is its color. The scene is never seen outside its part: the
-- original shows the bands above and below it in the matte's color from its very first screen.)
function KrolBoot.matte(verb, a)
    local c = colors[tonumber(a) or -1]
    c = c and c.normal
    if verb == "getValue" then
        local m = KrolBoot.matteColor or Color:New(255, 0, 0, 0)
        return isValue(c) and c == m
    end
    if verb == "setValue" and isValue(c) then
        KrolBoot.matteColor = Color:New(c.a, c.r, c.g, c.b)
        KrolBoot.writeSettings()
    end
    return true
end
function KrolBoot.matteDraw(v)
    local vp = Viewport.size
    local l, t = v.x, v.y
    local r, b = l + (vp.right - vp.left) * v.s, t + (vp.bottom - vp.top) * v.s
    local m = KrolBoot.matteColor or Color:New(255, 0, 0, 0)
    useView(plainView)
    krol.clip()
    for _, band in ipairs({ { 0, 0, 800, t }, { 0, b, 800, 600 }, { 0, t, l, b }, { r, t, 800, b } }) do
        if band[3] > band[1] and band[4] > band[2] then
            krol.fill(band[1], band[2], band[3], band[4], m.r, m.g, m.b, m.a)
        end
    end
end
function KrolBoot.closedCaption(verb, a)
    if verb == "getValue" then return KrolBoot.captionsOn ~= false end
    if verb == "setValue" then
        KrolBoot.captionsOn = (tonumber(a) or 0) ~= 0
        Message:Send(KrolBoot.captionsOn and "show" or "hide", "CCText")
        KrolBoot.writeSettings()
    end
    return true
end
-- (Games 22 to 25 and 01R's text size: the options' two choices send "Engine_Font" 100 or 127 when chosen, and ask it
-- with their own number whether they are the one chosen. As the original does: it keeps the choice as `FontScale`. See
-- `KrolBoot.fontSize`.)
local function textSize(verb, a)
    if verb == "getValue" then return math.floor((KrolBoot.textScale or 1) * 100 + 0.5) == tonumber(a) end
    if verb == "setValue" and tonumber(a) then
        KrolBoot.textScale = tonumber(a) / 100
        KrolBoot.writeSettings()
    end
    return true
end
-- The list of players in the players' panel is the original's doing: told to show itself, the loader gives each of the
-- panel's ten rows a player's name, in the order of the names, lets the row of the player now playing stand as chosen
-- (a row is shown chosen by being disabled) and the others be clicked, and lets the button for a new player be pressed
-- only while there are fewer than ten. Asked for the text of a row by number, it makes that row's player the one
-- playing. Told to "collapse", it removes the player it was last named. (Only the first Dossier game's panel has these
-- rows (ProfileName0 to 9, checked in the packages of games 19 to 25, 01R and the Dossier games; games 26 to 32 send
-- the loader nothing; the second Dossier game's profile pop-ups go to games 22 to 25 and 01R's loader), and its rows
-- and removal are, below; the other branches serve no packaged title.)
local loadedBefore = nil
-- (The first Dossier game: the rows are its saved games, newest first; with nobody playing, the newest row stands
-- chosen and its name is given to the player's name on the menu; otherwise the row of the game loaded last stands
-- chosen (capitals not told apart). With no saved game at all the player's name is only enabled.)
local function loaderRows()
    local names = KrolPlayers.names()
    local now = kept.CurrentPlayerName
    local nobody = krol.feature.loaderRowsSavedGames and now == nil
    for i = 0, 9 do
        local row = "ProfileName" .. i
        if widgets[string.lower(row)] then
            if names[i + 1] then
                Message:Send("setText", row, 0, names[i + 1], false)
                local chosen
                if krol.feature.loaderRowsSavedGames then
                    chosen =(nobody and i == 0) or (loadedBefore ~= nil and string.lower(names[i + 1]) == string.lower(tostring(loadedBefore)))
                else
                    chosen = names[i + 1] == now
                end
                Message:Send(chosen and "disable" or "enable", row)
            else
                Message:Send("setText", row, 0, "UI_EMPTY", true)
                Message:Send("disable", row)
            end
        end
    end
    if krol.feature.loaderRowsSavedGames then
        if #names == 0 then
            Message:Send("enable", "CurrentPlayerName")
        elseif nobody then
            Message:Send("setText", "CurrentPlayerName", 0, names[1], false)
        end
    end
    if widgets.profilepopupnew then Message:Send(#names < 10 and "enable" or "disable", "ProfilePopupNew") end
    return names
end
-- After a load, as the original carries a load out: a name with no saved game begins a new game, which is saved under
-- the name at once; and if a game had been loaded before in this sitting, and it was not the arcade's, the menu's
-- record of the player's name is told to show, with zero if the game now loaded is the arcade's and with another number
-- if not. The menu's script answers zero by starting the arcade and anything else by bringing the players' panel up
-- again. So after a player is made or chosen the players' panel is up, with its rows as they now stand; at the first
-- naming of a sitting it is not. (The first Dossier game: a load from a file does not make the interface again; every
-- panel keeps its present state, the saved panels' things taking their saved shown states. Games 22 to 25 and 01R and
-- games 19, 20 and 21 restore the kept interface (see `loadGame`) and have no profile pop-ups. The second Dossier
-- game's load is games 22 to 25 and 01R's (its loader the same): its six profile pop-ups, which it never saves, are
-- left as they stand, as the first Dossier game's; only the pop-ups' own scripts hide them.)
local function loaderDone(name)
    Message:Send("enable", "CurrentPlayerName")
    local arcade = type(KrolBoot.saving) == "table" and KrolBoot.saving.arcadeSave or nil
    local before = loadedBefore
    loadedBefore = name
    if before ~= nil and before ~= "" and before ~= arcade then
        Message:Send("show", "CurrentPlayerName", name == arcade and 0 or 1)
    end
end
-- (The first Dossier game's load step: the arcade's own game is loaded and the menu told so;
-- any other name is loaded if it has a saved game, or begun as a new game and saved under the name at once.)
function KrolBoot.loadStep(name)
    if type(KrolBoot.saving) == "table" and name == KrolBoot.saving.arcadeSave then
        loadGame(name, true)
        local before = loadedBefore
        loadedBefore = name
        if before ~= nil and before ~= "" and before ~= name then Message:Send("show", "CurrentPlayerName", 0) end
        return
    end
    local fresh = not KrolPlayers.special(name) and not Save:Exists(name)
    loadGame(name, true)
    -- (A new game: its switch to the first player ends the streams and makes the interface again on a fresh
    -- root stream (see `KrolBoot.restartRootStream`); then the root stream goes to the scene the saving's settings
    -- name as `loadToScene` (LoadSaveInit), and the game is saved.)
    if fresh then
        KrolBoot.restartRootStream()
        local to = type(KrolBoot.saving) == "table" and KrolBoot.saving.loadToScene or nil
        mainStream.pending, mainStream.pendingFrame = to ~= nil and to or 0, nil
        saveGame(name)
    end
    loaderDone(name)
end
local function loader(verb, a, b)
    -- (Games 19 to 25, 01R and the second Dossier game: the load dialog of games 22 to 25 and 01R; game 19's the same
    -- but for its objects' layout.)
    if krol.feature.loadDialogLoader then
        local done = KrolBoot.loadDialog(verb, a, b)
        if done ~= nil then return done end
    end
    if verb == "show" then
        -- (With the number minus one, as the menu's scene sends it at its start when nobody is playing: the
        -- player who played last is made the one playing, as the original does on leaving the arcade and at its
        -- start; only its listing of the players is settled, the rest still open.)
        -- (The first Dossier game: "show" only fills the rows, whatever its number.)
        if not krol.feature.loaderShowOnlyFillsRows and tonumber(a) == -1 and kept.CurrentPlayerName == nil then KrolPlayers.back() end
        loaderRows()
    elseif verb == "hide" then
        loaderName = nil
    elseif verb == "getText" then
        local name = KrolPlayers.names()[math.floor(tonumber(a) or -1) + 1]
        if name and krol.feature.loadsByLoadStep then
            KrolBoot.loadStep(name)
        elseif name then
            loadGame(name, false)
            loaderDone(name)
        end
    elseif verb == "collapse" and krol.feature.removalLeavesNobodyPlaying then
        -- (The player's saved game is removed, and then nobody is playing, whoever was removed.)
        if loaderName ~= nil then
            KrolPlayers.remove(tostring(loaderName))
            kept.CurrentPlayerName = nil
        end
        loaderName = nil
    elseif verb == "collapse" then
        if loaderName ~= nil and not KrolPlayers.special(loaderName) then
            local gone = tostring(loaderName)
            KrolPlayers.remove(gone)
            if kept.CurrentPlayerName == gone then kept.CurrentPlayerName = nil end
        end
        loaderName = nil
    elseif verb == "setText" then
        loaderName = b
    elseif krol.feature.loadDialogLoader and verb == "setValue" and loaderName ~= nil then
        -- (Games 22 to 25 and 01R lists saved games, not players. As the original does: the name sent with "setText" is
        -- kept, and "setValue", whatever its number, marks a load that is carried out at the next update, where the
        -- name is compared with "_StartNewGame_" to begin a new game instead. A game loaded so is not made a player of
        -- the menu's list.)
        KrolBoot.loadOwed = tostring(loaderName)
    elseif verb == "setValue" and krol.feature.loadsByLoadStep and loaderName ~= nil then
        KrolBoot.loadStep(tostring(loaderName))  -- (whatever its number)
    elseif verb == "setValue" and a == 1 and loaderName ~= nil then
        local name = tostring(loaderName)
        -- The arcade's own game (the boot script gives its name): once it is loaded the menu's record of the
        -- player's name is told to show, with zero, and its script starts the arcade (as the original does:
        -- see "After a load", above).
        if type(KrolBoot.saving) == "table" and name == KrolBoot.saving.arcadeSave then
            loadGame(name, true)
            local before = loadedBefore
            loadedBefore = name
            if before ~= nil and before ~= "" and before ~= name then Message:Send("show", "CurrentPlayerName", 0) end
            return true
        end
        local fresh = not KrolPlayers.special(name) and not Save:Exists(name)
        loadGame(name, true)
        -- (A player just made is saved at once: as the original does.)
        if fresh then saveGame(name) end
        loaderDone(name)
    end
    return true
end
local function saver(verb, a, b)
    if krol.feature.saveDialogSaver then return KrolBoot.saveDialog(verb, a, b) end
    if verb == "setText" then
        saverName = b
    elseif verb == "setValue" and a == 1 and saverName ~= nil then
        saveGame(tostring(saverName))
    end
    return true
end

