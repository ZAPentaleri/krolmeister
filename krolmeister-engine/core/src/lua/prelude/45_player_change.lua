-- Part of the Krolmeister Project (2019-2026).
-- ── becoming another player ───────────────────────────────────────────────
-- Becoming another player (the later games: the tutorial's "Tutor" gives way to "Nancy" as the case begins). The player
-- left has its leaving scene run in a stream of its own; the new one's archive gives its boot script, which names its
-- scenes; its becoming scene is run so too. Those scenes begin and end the player's journal and task list streams and
-- end themselves. (Games 22 to 25 and 01R, and games 19, 20 and 21 and the two Dossier games, whose switches do the
-- same with the streams: the becoming scene runs in "<becoming scene>_Stream", begun only when the boot names a
-- leaving scene too, as `KrolBoot.switchPlayer` does; this is the same step where a new game or a game saved without
-- the player's streams begins them.)
local function playerScene(field, who)
    local scene = type(KrolBoot.player) == "table" and KrolBoot.player[field]
    if KrolBoot.cheatKeysFirst or KrolBoot.switchRemakes then
        local away = type(KrolBoot.player) == "table" and KrolBoot.player.switchAwayScene
        if field == "switchToScene" and type(scene) == "string" and scene ~= "" and type(away) == "string" and away ~= "" then
            Scene:BeginStream({ stream = scene .. "_Stream", scene = scene, ends = "manual" })
        end
        return
    end
    if type(scene) == "string" and scene ~= "" then
        Scene:BeginStream({ stream = "Player_" .. field .. "_" .. tostring(who), scene = scene, ends = "manual" })
    end
end
KrolBoot.playerScene = playerScene
-- (The items held, in the order they lie in the inventory: for saving, and for a player's own items on a switch.
-- Games 22 to 25 and 01R: the original's own list of items takes each new one at its front or its end by the same
-- setting its button's making is given, so it is the order the panel lays the buttons in (`KrolBoot.layOrder`).)
function KrolBoot.heldInOrder()
    local items, listed = {}, {}
    if itemsIn then
        local laid = KrolBoot.layOrder(itemsIn)
        for i = 1, #laid do
            local item = laid[i].item
            if item and held[item] and not listed[item] then
                items[#items + 1] = item
                listed[item] = true
            end
        end
    end
    local rest = {}
    for item in pairs(held) do
        if not listed[item] then rest[#rest + 1] = item end
    end
    table.sort(rest)
    for i = 1, #rest do items[#items + 1] = rest[i] end
    return items
end
-- (Game 20: the becoming player's part is opened and its boot script and the text table it names run, each in a state
-- of its own as at the start; then the interface is made again: the interface's own stream is ended, the interface
-- taken down whole (every panel and thing), the typefaces' script run again and the interface's stream begun anew at
-- its scene, `UI_Main_SC`, made at once as at the start (see `KrolBoot.runStartScripts`).
-- Its files are looked for in the becoming player's archive, then in the starting player's (the players' list's
-- `startingPlayer`, kept from the players' list as it is made), then in every archive: so the interface's scripts,
-- which only the starting player's archive holds, are that archive's where the main archive has a script of the same
-- name (Convo_SC, Inventory_SC).)
function KrolBoot.playerArchives(who)
    local players = type(KrolBoot.players) == "table" and KrolBoot.players or {}
    local first = type(players.characters) == "table" and players.startingPlayer ~= nil
                  and players.characters[tostring(players.startingPlayer)]
    local own = string.lower(who)
    if type(first) ~= "string" or string.lower(first) == own then return own end
    return own .. ";" .. string.lower(first)
end
function KrolBoot.restartInterfaceStream()
    local players = type(KrolBoot.players) == "table" and KrolBoot.players or {}
    local name = rawget(Player, "name") or players.startingPlayer
    local who = type(players.characters) == "table" and name ~= nil and players.characters[tostring(name)]
    if type(who) ~= "string" then return end
    local was = { records, sceneGlobals, archive, Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame }
    archive = KrolBoot.playerArchives(who)
    krol.include(string.upper(who) .. "_BOOT_SC", archive, KrolBoot.ownState())
    local player = type(KrolBoot.player) == "table" and KrolBoot.player or {}
    if type(player.autotextFile) == "string" then krol.include(player.autotextFile, archive, KrolBoot.ownState()) end
    archive = ""
    local ui = streamNamed("UIStream")
    if ui then
        ui.skipSave = true
        KrolBoot.clearStream(ui)
        for i = #streams, 2, -1 do
            if streams[i] == ui then table.remove(streams, i) end
        end
    end
    for k in pairs(widgets) do widgets[k] = nil end
    for i = #panels, 1, -1 do panels[i] = nil end
    itemsIn = nil
    KrolBoot.focusPressed = nil
    krol.include("FONT_SC", "", KrolBoot.ownState())
    Scene:BeginStream({ stream = "UIStream", scene = "UI_Main_SC", ends = "manual" })
    ui = streamNamed("UIStream")
    if ui then
        ui.archive = KrolBoot.playerArchives(who)
        ui.pending = nil
        enterStream(ui, "UI_Main_SC")
    end
    -- (Belonging to no scene that ends, as the interface made at the start.)
    for _, p in ipairs(panels) do p.owner = nil end
    records, sceneGlobals, archive = was[1], was[2], was[3]
    Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = was[4], was[5], was[6], was[7], was[8]
end
-- (A load's or a player switch's remaking of the player's item buttons: games 21 to 25, 01R and the two Dossier games
-- add the items again in the kept order, each button's making not asking to be put first (see `KrolBoot.panelAddItem`).
-- Games 19 and 20 walk the game's own list of items, in the byte order of their names, and add each one the player
-- holds with the same yes as any giving (game 19's always, game 20's the script's `InventoryInit.addToFront`), so with
-- a yes the buttons are laid in the reverse of that order.)
function KrolBoot.remakeItems(names)
    local list = {}
    for i = 1, #names do list[i] = names[i] end
    local walked = krol.feature.itemsRemadeByNameOrder
    if walked then table.sort(list) end
    KrolBoot.itemsRemade = not walked
    for _, item in ipairs(list) do Player:AddInventoryItem(Inventory[item]) end
    KrolBoot.itemsRemade = false
end
-- (Games 22 to 25 and 01R: each player carries their own items. On a switch the one leaving keeps theirs, and the one
-- coming finds what they carried before: game 25's friends hand things over only through the police station's box,
-- and say so. The items of those not playing are kept with the game's saved values. In game 22 each player has an
-- inventory of their own.)
local function swapItems(from, to, remake)
    kept.KrolInventories = type(kept.KrolInventories) == "table" and kept.KrolInventories or {}
    local bag = kept.KrolInventories
    -- (Games 22 to 25 and 01R: the player leaving first has the stream of the item they look at ended and that item
    -- given back to them, and the item in their hand put back into their inventory.)
    -- (Games 19 and 20 and the first Dossier game: the item looked at is ended and given back the same way; the item in
    -- hand is not put back but stays the leaving player's, in their own list of items, and the player coming has their
    -- own item in hand put in hand again when their buttons are made again.)
    if krol.feature.switchEndsViewedItem and from ~= nil then
        local viewed = Player.curViewableStream
        if viewed ~= "" then
            Scene:EndStream(viewed)
            Player.curViewableStream = ""
            local item = Inventory[string.sub(viewed, 8)]
            if type(item) == "table" then Player:AddInventoryItem(item) end
        end
        if KrolBoot.heldName and not krol.feature.handKeptAcrossSwitch then KrolBoot.putBackHeld() end
    end
    local hands = nil
    if krol.feature.handKeptAcrossSwitch then
        kept.KrolHands = type(kept.KrolHands) == "table" and kept.KrolHands or {}
        hands = kept.KrolHands
        if from ~= nil then hands[tostring(from)] = KrolBoot.heldName end
        KrolBoot.heldName, heldItem = nil, nil
    end
    if from ~= nil then bag[tostring(from)] = KrolBoot.heldInOrder() end
    local carried = {}
    for item in pairs(held) do carried[#carried + 1] = item end
    for i = 1, #carried do Player:RemoveInventoryItem(Inventory[carried[i]]) end
    -- (Game 20: the buttons are made again inside the interface's making again, which comes later in its switch.)
    local function arrive()
        KrolBoot.remakeItems(type(bag[tostring(to)]) == "table" and bag[tostring(to)] or {})
        bag[tostring(to)] = nil
        local hand = hands and hands[tostring(to)]
        if hands then hands[tostring(to)] = nil end
        if type(hand) == "string" and held[hand] then
            KrolBoot.panelRemoveItem(hand)
            KrolBoot.heldName, heldItem = hand, Cursor[hand]
        end
    end
    if remake then return arrive end
    arrive()
end
-- (Games 22 to 25 and 01R: the player is found by name (no switch, false, if there is none); the one leaving has their
-- inventory put by; the new one is made current and their boot script run (in a state of its own), then the text table
-- it names;
-- then, when their boot names a leaving scene, the stream "<becoming scene>_Stream" is begun with their becoming scene;
-- the journal and task list are made again; and only then is the old player's "<their becoming scene>_Stream" ended
-- and, when they name a leaving scene, "<that scene>_Stream" begun with it.) (Games 19 and 20 and the first Dossier
-- game: the same switch in what it does with the streams and in its order. The player leaving has the item they look at
-- ended and given back, and, when the phone's stream is on, the phone dialog hidden and enabled; the player coming has
-- their boot script and its text table run; games 19 and 20 then make their interface again
-- (`KrolBoot.rerunInterfaceScripts`, `KrolBoot.restartInterfaceStream`), in which the player's item buttons are made
-- again; the journal and task list are made again after the becoming stream is begun. Only the first Dossier game's new
-- game reaches its switch: none of its scripts asks for one.)
KrolBoot.switchRemakes = krol.feature.playerSwitchRemakes
-- (Game 19: a switch makes the interface again as game 20's does, in the same way: the interface's stream ended, every
-- interface object destroyed, the typefaces' script run again, the interface begun anew at the players' list's
-- `masterUIFile` (its `UI_Main`), and the values bound to controls sent again (none are bound in game 19). Krolmeister
-- runs game 19's interface at start-up among the start-up scripts, as game 19 does at its start, so it is made again by
-- those scripts: the typefaces' and the interface's main script.)
function KrolBoot.rerunInterfaceScripts()
    local list = KrolBoot.interfaceScripts
    if type(list) ~= "table" then return end
    for k in pairs(widgets) do widgets[k] = nil end
    for i = #panels, 1, -1 do panels[i] = nil end
    itemsIn = nil
    KrolBoot.focusPressed = nil
    local wasRecords, wasGlobals, wasArchive = records, sceneGlobals, archive
    records, sceneGlobals = {}, nil
    for _, s in ipairs(list) do
        if s.name == "FONT" or s.name == "UI_MAIN" then
            archive = s.archive
            if s.own then krol.include(s.name, archive, setmetatable({}, { __index = _G })) else krol.include(s.name, archive) end
        end
    end
    records, sceneGlobals, archive = wasRecords, wasGlobals, wasArchive
    for _, p in ipairs(panels) do p.owner = nil end
end
function KrolBoot.switchPlayer(name)
    local players = type(KrolBoot.players) == "table" and KrolBoot.players or {}
    local who = type(players.characters) == "table" and players.characters[name]
    if type(who) ~= "string" then return false end
    local left = rawget(Player, "name")
    local leftBoot = type(KrolBoot.player) == "table" and KrolBoot.player or {}
    local arrive = nil
    if not KrolBoot.resuming then arrive = swapItems(left, name, krol.feature.itemsRemadeInInterface) end
    if krol.feature.switchHidesPhone and left ~= nil and left ~= "" and streamNamed("CellPhoneStream") then
        Message:Send("hide", "CellPhoneDialog", 0)
        Message:Send("enable", "CellPhoneDialog", 0)
    end
    rawset(Player, "name", name)
    local player
    if krol.feature.switchRemakesInterfaceFirst then
        KrolBoot.restartInterfaceStream()
        player = type(KrolBoot.player) == "table" and KrolBoot.player or {}
        if arrive then arrive() end
    else
        krol.include(string.upper(who) .. "_BOOT_SC", string.lower(who), setmetatable({}, { __index = _G }))
        player = type(KrolBoot.player) == "table" and KrolBoot.player or {}
        if type(player.autotextFile) == "string" then krol.include(player.autotextFile, string.lower(who), setmetatable({}, { __index = _G })) end
        if not krol.feature.switchSkipsTypefaces then krol.include("FONT_SC", "", setmetatable({}, { __index = _G })) end
        if krol.feature.switchRemakesInterfaceAfterBoot then
            KrolBoot.rerunInterfaceScripts()
            if arrive then arrive() end
        end
    end
    local function named(s) return type(s) == "string" and s ~= "" end
    if named(player.switchAwayScene) and named(player.switchToScene) then
        Scene:BeginStream({ stream = player.switchToScene .. "_Stream", scene = player.switchToScene, ends = "manual" })
    end
    if krol.feature.switchRemakesTaskBoxes then
        showTasks()
    else
        KrolBoot.notes.of = nil
        KrolBoot.notes.tick()
    end
    if left ~= nil and left ~= "" and leftBoot ~= player then
        if named(leftBoot.switchToScene) then Scene:EndStream(leftBoot.switchToScene .. "_Stream") end
        if named(leftBoot.switchAwayScene) then
            Scene:BeginStream({ stream = leftBoot.switchAwayScene .. "_Stream", scene = leftBoot.switchAwayScene, ends = "manual" })
        end
    end
    return true
end
function Player:Switch(name)
    name = tostring(name)
    -- (Games 21 and D02 too: their switch is that of games 22 to 25 and 01R. Games 19 and 20 and the first Dossier game
    -- the same in what it does with the streams (see `KrolBoot.switchPlayer`); their Switch gives nothing back.)
    if krol.feature.switchAnswersNothing then
        if name == rawget(Player, "name") then return end
        KrolBoot.switchPlayer(name)
        return
    end
    if KrolBoot.cheatKeysFirst then
        if name == rawget(Player, "name") then return end
        return KrolBoot.switchPlayer(name)
    end
    if name == rawget(Player, "name") then return end
    -- (Not on resuming a saved game: the items it brings back are already the saved player's.)
    if krol.feature.itemsGoWithPlayer and not KrolBoot.resuming then swapItems(rawget(Player, "name"), name) end
    local players = type(KrolBoot.players) == "table" and KrolBoot.players or {}
    local who = type(players.characters) == "table" and players.characters[name]
    playerScene("switchAwayScene", rawget(Player, "name"))
    rawset(Player, "name", name)
    if type(who) == "string" then
        krol.include(string.upper(who) .. "_BOOT_SC", string.lower(who))
        -- (Games 22 to 25 and 01R: a switch runs the text table the player names and the typefaces' script again.)
        if krol.feature.switchRunsTextTableAndTypefaces then
            local player = type(KrolBoot.player) == "table" and KrolBoot.player or {}
            if type(player.autotextFile) == "string" then krol.include(player.autotextFile, string.lower(who)) end
            krol.include("FONT_SC", "", setmetatable({}, { __index = _G }))
        end
        playerScene("switchToScene", name)
    else
        krol.fallback("lua.player.switch_unknown", tostring(name))
    end
    if not krol.feature.switchLeavesTaskBoxes then showTasks() end
end

