-- Part of the Krolmeister Project (2019-2026).
-- ── the save and load dialogs ─────────────────────────────────────────────
-- Games 22 to 25 and 01R's save and load dialogs, its three questions and its asking before a game is left, emulating
-- the original's handling of the "Engine_Saver", "Engine_Loader", "Engine_GameWindow" and question messages.
--
-- The save dialog. "show" fills the save list (the saved games, newest first, without the game's own second
-- chances), puts the name last saved under in the name box, all of it chosen, shows the dialog, and puts a picture
-- of the game as it stands into it. "hide" puts the dialog away, empties its list, forgets the name and carries on
-- with whatever was waiting. "setText" takes a name, typed or chosen in the list, if a game may be saved under it,
-- and puts the name back in the box if not. "setValue" saves under the name, then carries on with whatever was
-- waiting: unless its number is below zero, a name already saved under first brings up the question whether to save
-- over it. "enable" and "disable" allow and forbid saving.
--
-- The load dialog. "show" goes through the asking below first; then it fills the load list (every saved game,
-- newest first, the second chances among them), lets the load button be pressed only if there is one, chooses the
-- first, and shows the dialog. Choosing a game ("setText") shows when it was saved and the picture saved with it.
-- (The first Dossier game: a save or a load clears the mark that the game has changed; a leaving that waits on a save
-- is done once the save is.)
if krol.feature.changedMarkClearedBySave then
    local rawSave, rawLoad = saveGame, loadGame
    saveGame = function(...)
        local a, b = rawSave(...)
        KrolBoot.sceneChangedSinceSave = false
        if KrolBoot.quitAfterSave then krol.quit() end
        return a, b
    end
    loadGame = function(...)
        KrolBoot.loadingGame = true
        local ok, a, b = pcall(rawLoad, ...)
        KrolBoot.loadingGame = false
        if not ok then error(a, 0) end
        KrolBoot.sceneChangedSinceSave = false
        KrolBoot.loadSceneOwed = true
        return a, b
    end
end
-- "hide" puts the dialog away. "setValue" loads the game chosen at the next update (see `loader`), or begins a new
-- game if the new-game name was chosen.
--
-- The asking. Leaving the game (the game window's "hide") and opening the load dialog wait, while something has
-- happened in the game since it was last saved or loaded, on a question: whether to save first, if
-- saving is allowed, or else whether to leave it unsaved. Yes to saving first opens the save dialog, and the waiting
-- thing is done once that dialog is done with; no does it at once; closing the question drops it. Yes to leaving
-- unsaved does it, no drops it. A waiting thing is done with its number below zero, which does it without asking.
do
local saveDialogState = { name = nil, last = "", allowed = true, shot = nil }
local waiting = nil      -- (what waits on a question: done by "carry on", dropped by "drop")
local played = false     -- (whether anything has happened in the game since it was last saved or loaded)
local function carryOn()
    local w = waiting
    waiting = nil
    if w then w() end
end
local function drop() waiting = nil end
-- Something that would end or replace the game under way: asked about first if the game has changed since it was
-- last saved or loaded. ("Changed" is any change of the main stream's scene; in games 22 to 25 and 01R, of any
-- stream's. Game 23 has no title menu: it opens on a game under way.)
local function asking(thing)
    -- (Games 22 to 25 and 01R: never asked unless the flag the boot names (savePromptFlag) stands as it says
    -- (savePromptFlagState), as before the opening film is done; then asked if anything has changed since the last save
    -- or load, or always if the boot says so (alwaysPromptOnExit).)
    if krol.feature.askingByPromptFlag then
        local s = type(KrolBoot.saving) == "table" and KrolBoot.saving or {}
        if type(s.savePromptFlag) == "string" and s.savePromptFlag ~= "" and Flags[s.savePromptFlag] ~= s.savePromptFlagState then
            return thing()
        end
        if not played and s.alwaysPromptOnExit ~= true then return thing() end
    elseif not played then
        return thing()
    end
    waiting = thing
    Message:Send("show", saveDialogState.allowed and "SaveQueryDialog" or "ExitQueryDialog")
end
function KrolBoot.markPlayed() played = true end
function KrolBoot.clearPlayed() played = false end

-- (In the order they were saved, newest first: the original lists its saved-game files by when each was last
-- written. The order is kept here as a count, the same on every platform, with when each was saved, for the load
-- dialog, and which names are the game's own saves, made by its scripts with `Save:Game` (its second chances).)
local function saveOrder()
    local order = readBack(krol.save_read("save-order"))
    order = type(order) == "table" and order or {}
    order.at = type(order.at) == "table" and order.at or {}
    order.own = type(order.own) == "table" and order.own or {}
    order.when = type(order.when) == "table" and order.when or {}
    return order
end
-- (The date and time a game was saved, written as the original's load dialog shows it: month/day/two-figure year,
-- then the hour of a twelve-hour clock, the minutes and AM or PM.)
local function whenText()
    if not krol.local_time then return "" end
    local month, day, year, hour, minute = krol.local_time()
    local h = hour % 12
    if h == 0 then h = 12 end
    return string.format("%d/%d/%02d %d:%02d %s", month, day, year % 100, h, minute, hour < 12 and "AM" or "PM")
end
-- (A saved game keeps a picture of the game as it was, for the load dialog: the one put into the save dialog when a
-- game is saved from it, and otherwise the scene as it stands. Games 22 to 25 and 01R; games 19, 20 and 21 and the two
-- Dossier games the same, their save's header writer being game 22's, so a second chance keeps the scene as it stands.)
local function scenePicture()
    local v = sceneView
    return krol.capture(v.x, v.y, v.x + 640 * v.s, v.y + 385 * v.s, 256, 154)
end
local function keepPicture(name, shot)
    local w, h, bytes = krol.capture_bytes(shot or "")
    if w then krol.save_write("loadsave-" .. name, w .. "," .. h .. "," .. bytes) end
end
function KrolBoot.noteSaved(name, own, shot)
    -- (Games 26 to 32 too: a save's header keeps whether it is the game's own (`isContinue`) and a 184 by 124 picture
    -- of the view's part of the screen.)
    local inFramework = KrolBoot.forFramework ~= nil
    -- (Games 19 to 25, 01R and the second Dossier game: the load dialog shows each save's date and picture.)
    if not (krol.feature.savesDatedWithPicture or inFramework) then return end
    local order = saveOrder()
    order.n = (tonumber(order.n) or 0) + 1
    order.at[name] = order.n
    order.own[name] = own and true or nil
    order.when[name] = whenText()
    krol.save_write("save-order", "return " .. written(order))
    if inFramework and not shot then
        local at = Viewport.location
        shot = krol.capture(view.x + at.left * view.s, view.y + at.top * view.s, view.x + at.right * view.s,
                            view.y + at.bottom * view.s, 184, 124)
        keepPicture(name, shot)
        if shot then krol.capture_drop(shot) end
        return
    end
    local taken = shot or scenePicture()
    keepPicture(name, taken)
    if not shot and taken then krol.capture_drop(taken) end
end
-- Every saved game there is, newest first; with `own`, the game's own second chances too (the load list has them,
-- the save list not, as in the original).
function KrolBoot.savedGames(own)
    local order, names = saveOrder(), {}
    for name, n in pairs(order.at) do
        if type(n) == "number" and Save:Exists(name) and string.sub(name, 1, 2) ~= "__" and (own or not order.own[name]) then
            names[#names + 1] = name
        end
    end
    table.sort(names, function(x, y) return order.at[x] > order.at[y] end)
    -- (Games with no place in the order come after, in the order of their names.)
    for _, name in ipairs(KrolPlayers.names()) do
        if order.at[name] == nil and string.sub(name, 1, 2) ~= "__" then names[#names + 1] = name end
    end
    return names
end
-- (A name a game may be saved under: none of the characters a file's name cannot have, and not the name that asks
-- for a new game, as in the original. The original also refuses a name whose file's whole path would be too long
-- for Windows; that limit belongs to the platform and is not kept here.)
local function goodSaveName(name)
    name = tostring(name or "")
    return not string.find(name, '[<>:%*%?"/\\|]') and string.lower(name) ~= "_startnewgame_"
end
local function saveDialog(verb, a, b)
    if verb == "show" then
        Message:Send("collapse", "SaveList")
        for _, name in ipairs(KrolBoot.savedGames(false)) do Message:Send("addText", "SaveList", 0, name) end
        saveDialogState.name = saveDialogState.last
        Message:Send("setText", "SaveName", 1, saveDialogState.name, false)
        Message:Send("show", "SaveDialog")
        -- (The picture: the scene's part of the screen, at the dialog picture's size, 256 by 154, which is the scene's
        -- own shape: the scene alone, not the whole screen.)
        if saveDialogState.shot then krol.capture_drop(saveDialogState.shot) end
        saveDialogState.shot = scenePicture()
        if saveDialogState.shot then Message:Send("setImage", "SaveScreenshot", Rect:New(0, 0, 256, 154), saveDialogState.shot) end
    elseif verb == "hide" then
        Message:Send("hide", "SaveDialog")
        Message:Send("collapse", "SaveList")
        saveDialogState.name = nil
        carryOn()
    elseif verb == "enable" and not krol.feature.saveDialogBare then
        saveDialogState.allowed = true
    elseif verb == "disable" and not krol.feature.saveDialogBare then
        saveDialogState.allowed = false
    elseif verb == "setText" then
        if goodSaveName(b) then
            saveDialogState.name = tostring(b or "")
        else
            Message:Send("setText", "SaveName", 1, saveDialogState.name or "", false)
        end
    elseif verb == "setValue" then
        local name = saveDialogState.name
        if name == nil or name == "" then return true end
        Message:Send("hide", "SaveDialog")
        Message:Send("collapse", "SaveList")
        -- (Game 19: its save dialog is games 22 to 25 and 01R's but for two steps it lacks: it asks nothing
        -- before saving over a game, and carries on with nothing waiting after the save; nor has it enable and
        -- disable.)
        local bareDialog = krol.feature.saveDialogBare
        if not bareDialog and (tonumber(a) or 0) >= 0 and Save:Exists(name) then
            Message:Send("show", "SaveOverwriteDialog")
            return true
        end
        saveGame(name)
        KrolBoot.noteSaved(name, false, saveDialogState.shot)
        saveDialogState.last, saveDialogState.name = name, nil
        played = false
        if not bareDialog then carryOn() end
    end
    return true
end
KrolBoot.saveDialog = saveDialog
-- (For the modern view's own menu: a game saved under a name, as the save dialog saves it, with the scene as its
-- picture; and whether anything has happened since the game was last saved or loaded, and whether saving is allowed.)
function KrolBoot.saveNamed(name)
    name = tostring(name or "")
    if name == "" or not goodSaveName(name) or not saveDialogState.allowed then return false end
    saveGame(name)
    KrolBoot.noteSaved(name, false)
    saveDialogState.last = name
    played = false
    return true
end
function KrolBoot.playedSinceSave() return played end
function KrolBoot.saveAllowed() return saveDialogState.allowed end
-- (Games 23 to 25 and 01R: a new game makes the boot's `defaultSaveName` the name the save dialog offers and tells the
-- "SaveName" control so. Games 19, 20, 21, 22 and the second Dossier game the same: their new game's reset calls the
-- loader's step that does it. The first Dossier game's loader keeps the name and never uses it; no game uses
-- `cheatSavePrefix`.)
function KrolBoot.saveNameNew()
    if not krol.feature.newGameOffersSaveName then return end
    local name = type(KrolBoot.saving) == "table" and KrolBoot.saving.defaultSaveName
    if type(name) ~= "string" then return end
    saveDialogState.last = name
    Message:Send("setText", "SaveName", 1, name, false)
end

-- The Save methods of a saved game's name: games 22 to 25 and 01R and the second Dossier game have the six below, game
-- 21 the first three (SetAutosaveName, CheckSaveName, DeleteGame); games 19 and 20 none. As the second Dossier
-- game does it, games 21 and 22 the same:
-- - the name must be a string and the last value, when given, a yes or no, as the Lua library checks a value's type;
-- - unless that last value is given as no, the name is a name in the game's text table, and its text is the saved
--   game's name; a name the table lacks is an error, in the game's words;
-- - a name no game may be saved under (the save dialog's test) is an error, in the game's words;
-- - `CheckSaveName(name)` only answers whether a game may be saved under the name as given, no error;
-- - `SetAutosaveName(name)` sets the name the game is saved under when it saves itself (see `KrolBoot.autoSave`);
-- - `CheckSaveExists(name)` answers whether there is a saved game of the name; `DeleteGame(name)` removes it and
--   answers whether there was one; `RenameGame(old, new)` moves the saved game to the new name and answers whether
--   it could (not with none under the old name, nor with one under the new already, as a file's renaming fails);
-- - `CanSave()` answers whether saving is allowed (the saver's "enable" and "disable").
-- The saved games are files in the original, and Windows finds a file whatever its name's capitals: so a saved game
-- is found here so too (`KrolBoot.savedSpelling`).
function KrolBoot.savedSpelling(name)
    if Save:Exists(name) then return name end
    local lower, order = string.lower(name), saveOrder()
    for known in pairs(order.at) do
        if string.lower(known) == lower and Save:Exists(known) then return known end
    end
    for _, known in ipairs(KrolPlayers.names()) do
        if string.lower(known) == lower then return known end
    end
    return nil
end
function KrolBoot.saveNameArgs(method, count, ...)
    local n, args = select("#", ...), { ... }
    for i = 1, count do
        if type(args[i]) ~= "string" then
            local got = i > n and "no value" or type(args[i])
            error(string.format("bad argument #%d to '%s' (string expected, got %s)", i, method, got), 3)
        end
    end
    local literal = false
    if n > count then
        local flag = args[count + 1]
        if type(flag) ~= "boolean" then
            error(string.format("bad argument #%d to '%s' (boolean expected, got %s)", count + 1, method, type(flag)), 3)
        end
        literal = flag == false
    end
    return literal, args
end
function KrolBoot.saveName(literal, name, which, fallbackText, fallbackName)
    if not literal then
        local text = Autotext[name]
        if text == nil then
            local w = krol.program_text("save-name-errors", which .. "_text")
            error(string.format((w ~= nil and w ~= "") and w or fallbackText, name), 3)
        end
        name = tostring(text)
    end
    if not goodSaveName(name) then
        local w = krol.program_text("save-name-errors", which .. "_name")
        error(string.format((w ~= nil and w ~= "") and w or fallbackName, name), 3)
    end
    return name
end
-- (A saved game taken away, with all that is kept beside it here.)
function KrolBoot.dropSaved(name)
    local data = readBack(krol.save_read("player-" .. name))
    for shot, v in pairs(type(data) == "table" and type(data.kept) == "table" and data.kept or {}) do
        if type(v) == "table" and v.krolScreenshot then krol.save_write("shot-" .. name .. "-" .. tostring(shot), "") end
    end
    KrolPlayers.remove(name)
    krol.save_write("loadsave-" .. name, "")
    local order = saveOrder()
    order.at[name], order.own[name], order.when[name] = nil, nil, nil
    krol.save_write("save-order", "return " .. written(order))
end
if krol.feature.saveNameMethods then
    function Save:SetAutosaveName(...)
        local literal, args = KrolBoot.saveNameArgs("SetAutosaveName", 1, ...)
        KrolBoot.autoSaveName = KrolBoot.saveName(literal, args[1], "autosave", "no text is named %s", "%s is not a name a game may be saved under")
    end
    function Save:CheckSaveName(...)
        local _, args = KrolBoot.saveNameArgs("CheckSaveName", 1, ...)
        return goodSaveName(args[1])
    end
    function Save:DeleteGame(...)
        local literal, args = KrolBoot.saveNameArgs("DeleteGame", 1, ...)
        local name = KrolBoot.savedSpelling(KrolBoot.saveName(literal, args[1], "delete", "no text is named %s", "%s is not a name a game may be saved under"))
        if name == nil then return false end
        KrolBoot.dropSaved(name)
        return true
    end
end
if krol.feature.saveRenameMethods then
    function Save:CheckSaveExists(...)
        local literal, args = KrolBoot.saveNameArgs("CheckSaveExists", 1, ...)
        return KrolBoot.savedSpelling(KrolBoot.saveName(literal, args[1], "exists", "no text is named %s", "%s is not a name a game may be saved under")) ~= nil
    end
    function Save:RenameGame(...)
        local literal, args = KrolBoot.saveNameArgs("RenameGame", 2, ...)
        local old = KrolBoot.saveName(literal, args[1], "rename", "no text is named %s", "%s is not a name a game may be saved under")
        local new = KrolBoot.saveName(literal, args[2], "rename", "no text is named %s", "%s is not a name a game may be saved under")
        local from, taken = KrolBoot.savedSpelling(old), KrolBoot.savedSpelling(new)
        if from == nil or (taken ~= nil and taken ~= from) then return false end
        local text, order = krol.save_read("player-" .. from), saveOrder()
        local at, own, when = order.at[from], order.own[from], order.when[from]
        local picture = krol.save_read("loadsave-" .. from) or ""
        local data, shots = readBack(text), {}
        for shot, v in pairs(type(data) == "table" and type(data.kept) == "table" and data.kept or {}) do
            if type(v) == "table" and v.krolScreenshot then shots[tostring(shot)] = krol.save_read("shot-" .. from .. "-" .. tostring(shot)) or "" end
        end
        KrolBoot.dropSaved(from)
        krol.save_write("player-" .. new, text)
        for shot, bytes in pairs(shots) do krol.save_write("shot-" .. new .. "-" .. shot, bytes) end
        if picture ~= "" then krol.save_write("loadsave-" .. new, picture) end
        order = saveOrder()
        order.at[new], order.own[new], order.when[new] = at, own, when
        krol.save_write("save-order", "return " .. written(order))
        if not KrolPlayers.special(new) then KrolPlayers.note(new) end
        return true
    end
    function Save:CanSave() return saveDialogState.allowed == true end
end
-- (The game saving itself, as the second Dossier game does it, games 21 and 22 the same: any stream's change of scene
-- marks a save owed (`KrolBoot.autoSaveOwed`); at the end of a frame, while saving is allowed and the game's AutoSave
-- setting is on, the owed save is made, under the name SetAutosaveName gave, or before any the boot's `autoSaveName`,
-- as the scripts' `Save:Game` saves: kept apart from the save dialog's list, shown in the load dialog's. While saving
-- is not allowed the save stays owed. The setting is read from the game's settings file, on unless it says otherwise:
-- the second Dossier game's file, as shipped, does not name it; those of games 21 to 25 and 01R, as shipped, set it
-- off.)
KrolBoot.autoSaveOn = krol.feature.autoSaveOnAtStart
function KrolBoot.autoSave()
    if not (KrolBoot.autoSaveOwed and saveDialogState.allowed and KrolBoot.autoSaveOn) then return end
    KrolBoot.autoSaveOwed = nil
    local name = KrolBoot.autoSaveName
    if name == nil and type(KrolBoot.saving) == "table" then name = KrolBoot.saving.autoSaveName end
    if type(name) ~= "string" or not goodSaveName(name) then return end
    saveGame(name, true)
    KrolBoot.noteSaved(name, true)
end

-- The load dialog (see above).
local function loaderShow()
    Message:Send("collapse", "LoadList")
    local names = KrolBoot.savedGames(true)
    for _, name in ipairs(names) do Message:Send("addText", "LoadList", 0, name) end
    Message:Send(#names > 0 and "enable" or "disable", "LoadButton")
    Message:Send("setValue", "LoadList", 0)
    Message:Send("show", "LoadDialog")
end
function KrolBoot.loadDialog(verb, a, b)
    if verb == "show" then
        if (tonumber(a) or 0) < 0 then loaderShow() else asking(function() loaderShow() end) end
        return true
    elseif verb == "hide" then
        Message:Send("hide", "LoadDialog")
        Message:Send("collapse", "LoadList")
        loaderName = nil  -- (the name chosen is forgotten)
        return true
    elseif verb == "setText" and string.lower(tostring(b)) ~= "_startnewgame_" then
        -- (When it was saved, and its picture.)
        local name = tostring(b or "")
        Message:Send("setText", "LoadGameDetails", 0, saveOrder().when[name] or "", false)
        local raw = krol.save_read("loadsave-" .. name) or ""
        local w, h, bytes = string.match(raw, "^(%d+),(%d+),(.*)$")
        if w then krol.capture_put("KrolLoadPicture", tonumber(w), tonumber(h), bytes) end
        Message:Send("setImage", "LoadScreenshot", Rect:New(0, 0, 256, 154), w and "KrolLoadPicture" or "")
    end
    return nil  -- (the rest as `loader` takes it)
end

-- The game window: told to hide, the game is left, after the asking unless the number is below zero.
-- (The first Dossier game: asked to leave with a number below zero, it leaves at once;
-- otherwise, when a scene has begun since the game was last saved or loaded and the flag its boot names
-- (savePromptFlag) stands as the boot says (savePromptFlagState), it shows "SaveQueryDialog" and leaves after the
-- next save; else it leaves at once.)
function KrolBoot.quitOfferingSave(a)
    if (tonumber(a) or 0) < 0 then return krol.quit() end
    local b = type(KrolBoot.boot) == "table" and KrolBoot.boot or {}
    local holds = type(b.savePromptFlag) == "string" and b.savePromptFlag ~= "" and Flags[b.savePromptFlag] == b.savePromptFlagState
    if KrolBoot.sceneChangedSinceSave and holds then
        KrolBoot.quitAfterSave = true
        Message:Send("show", "SaveQueryDialog")
    else
        krol.quit()
    end
end
function KrolBoot.quitAskingFirst(a)
    if (tonumber(a) or 0) < 0 then krol.quit() else asking(function() krol.quit() end) end
end

-- The three questions. Leaving unsaved: yes "enable" carries on, no "disable" drops. Saving first: yes "show" opens
-- the save dialog, no "hide" carries on, closed "disable" drops. Saving over a game: yes "enable" saves over it, no or
-- closed "disable" shows the save dialog again. Each puts its panel away first.
local function engineQuestion(name, verb)
    local panel = name == "Engine_ExitQuery" and "ExitQueryDialog" or name == "Engine_SaveQuery" and "SaveQueryDialog"
                  or "SaveOverwriteDialog"
    Message:Send("hide", panel)
    if name == "Engine_ExitQuery" then
        if verb == "enable" then carryOn() elseif verb == "disable" then drop() end
    elseif name == "Engine_SaveQuery" then
        if verb == "show" then saveDialog("show") elseif verb == "hide" then carryOn() elseif verb == "disable" then drop() end
    else
        if verb == "enable" then saveDialog("setValue", -1) else saveDialog("show") end
    end
    return true
end
KrolBoot.engineQuestion = engineQuestion
end

-- (Games 22 to 25 and 01R's new game, asked for by name, "_StartNewGame_", from the load screen, a lost game's "no" and
-- the end of the credits. As the original does: its reset pauses and resets the clock, resets the managers, begins
-- `ManagerMain_SC` afresh in the managers' stream and the main stream at scene 0 (the logos); no boot script is run
-- again and the player is left as they are, the game's own scenes switching to Nancy later. Here everything kept is
-- cleared as a load of a game with nothing in it, which stands for the managers' resets.)
function KrolBoot.loadNamed(name)
    -- (Games 22 to 25 and 01R: `Game.loadName` names the game being loaded while it loads.)
    if not krol.feature.gameLoadName then return loadGame(name, false, true) end
    rawset(Game, "loadName", name)
    local ok, result = pcall(loadGame, name, false, true)
    rawset(Game, "loadName", nil)
    if not ok then error(result, 0) end
    return result
end
function KrolBoot.newGame()
    loadGame("_StartNewGame_", true, true)
    kept.CurrentPlayerName = nil
    -- (Games 22 to 25 and 01R, as the original begins a new game: the difficulty back to junior, cheat mode and fast
    -- conversations off, the hand emptied, and the play time, the minute and the day from zero, the clock running.)
    -- (The second Dossier game: a new game sets the difficulty back to junior and the cheat mode off.)
    if krol.feature.newGameResetsDifficulty then KrolBoot.difficulty, cheat.mode = "junior", false end
    if not krol.feature.newGameRestartsManagers then KrolBoot.saveNameNew() end
    if krol.feature.newGameRestartsManagers then
        rawset(Game, "difficulty", "junior")
        rawset(Game, "cheatMode", false)
        rawset(Game, "fastConvo", false)
        KrolBoot.heldName, heldItem = nil, nil
        flow.playMs, flow.nextTickMs, flow.day, flow.minutes = 0, nil, 0, 0
        KrolBoot.saveNameNew()
        -- (Every stream ends; the managers' stream is begun anew at frame 0 and the main one at its first scene, and
        -- the player playing is switched to again, which begins the player's own streams.)
        local begun = {}
        if KrolBoot.managerScene then begun[1] = { name = "ManagerStream", scene = KrolBoot.managerScene, frame = 0 } end
        begun[#begun + 1] = { name = mainStream.name, scene = 0 }
        KrolBoot.resume(begun, nil)  -- (which begins the player's own streams: none is listed)
        return
    end
    KrolBoot.resume({ { name = mainStream.name, scene = 0 } }, nil, true)
end

function fontNamed(name)
    for _, f in pairs(fonts) do
        if f.ndName == name then return f end
    end
    return nil
end

function faceKind(f, bold)
    f = f or {}
    local name = string.lower(f.winName or "")
    local kind = "verdana"
    for _, family in ipairs({ "courier", "tahoma", "arial", "lucida handwriting" }) do
        if string.find(name, family, 1, true) then kind = family end
    end
    bold = f.weight == "bold" or bold or string.find(name, "bold", 1, true)
    local italic = string.find(name, "italic", 1, true) or string.find(name, "oblique", 1, true)
    if bold and italic then kind = kind .. "-bolditalic" elseif bold then kind = kind .. "-bold" elseif italic then kind = kind .. "-italic" end
    return kind
end

