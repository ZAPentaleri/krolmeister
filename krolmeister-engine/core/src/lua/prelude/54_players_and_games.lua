-- Part of the Krolmeister Project (2019-2026).
-- ── players and their games ───────────────────────────────────────────────
-- The players there are: every name a game has been saved or begun under, kept as a list of its own (the
-- original looks through its folder of saved games instead; the list comes to the same and needs nothing of the
-- platform). A name that is no player's (the cheat dialog's game, the arcade's) is not listed. A player removed
-- is struck from the list and their saved game emptied, which reads as no game at all.
KrolPlayers = {}
function KrolPlayers.special(name)
    name = tostring(name)
    -- (The first Dossier game lists the cheat dialog's own game among the players' rows once it exists, as it lists
    -- every saved game.)
    return (name == "_HICheatSave" and not krol.feature.cheatSaveListed) or string.sub(name, 1, 2) == "__"
end
function KrolPlayers.names()
    local list = readBack(krol.save_read("players"))
    list = type(list) == "table" and list or {}
    -- (A save folder without the list names only the player who played last, under "last-player".)
    local last = readBack(krol.save_read("last-player"))
    local out, seen = {}, {}
    for _, name in ipairs(list) do
        if type(name) == "string" and not seen[name] and (krol.save_read("player-" .. name) or "") ~= "" then
            out[#out + 1] = name
            seen[name] = true
        end
    end
    if type(last) == "string" and not seen[last] and not KrolPlayers.special(last) and (krol.save_read("player-" .. last) or "") ~= "" then out[#out + 1] = last end
    -- (The first Dossier game: newest saved first, at most ten.)
    if krol.feature.playersNewestFirst then
        local when = readBack(krol.save_read("players-saved"))
        when = type(when) == "table" and when or {}
        table.sort(out, function(a, b)
            local wa, wb = tonumber(when[a]) or 0, tonumber(when[b]) or 0
            if wa ~= wb then return wa > wb end
            return string.lower(a) < string.lower(b)
        end)
        while #out > 10 do table.remove(out) end
        return out
    end
    -- (In the order of their names, as files in a folder are found; capitals are not told from small letters.)
    table.sort(out, function(a, b)
        local la, lb = string.lower(a), string.lower(b)
        if la ~= lb then return la < lb end
        return a < b
    end)
    return out
end
-- (The player who played last is made the one playing again.)
function KrolPlayers.back()
    local last = readBack(krol.save_read("last-player"))
    if type(last) == "string" and last ~= "" and loadGame(last, false) then
        loadedBefore = last
        Message:Send("enable", "CurrentPlayerName")
    else
        kept.CurrentPlayerName = nil
    end
end
-- (The first Dossier game: a player's game saved now, for the order newest first.)
function KrolPlayers.saved(name)
    local when = readBack(krol.save_read("players-saved"))
    when = type(when) == "table" and when or {}
    local most = 0
    for _, v in pairs(when) do most = math.max(most, tonumber(v) or 0) end
    when[name] = most + 1
    krol.save_write("players-saved", "return " .. written(when))
end
function KrolPlayers.note(name)
    local list = KrolPlayers.names()
    for _, known in ipairs(list) do
        if known == name then return end
    end
    list[#list + 1] = name
    krol.save_write("players", "return " .. written(list))
end
function KrolPlayers.remove(name)
    local list, left = KrolPlayers.names(), {}
    for _, known in ipairs(list) do
        if known ~= name then left[#left + 1] = known end
    end
    krol.save_write("player-" .. name, "")
    krol.save_write("players", "return " .. written(left))
    local last = readBack(krol.save_read("last-player"))
    if last == name then krol.save_write("last-player", left[1] and ("return " .. written(left[1])) or "") end
end

saveGame = function(name, unlisted)
    -- (Games 21 to 25, 01R and the second Dossier game: a game saved under a name already saved with other capitals
    -- goes over that saved game, keeping its name, as Windows writes over the original's file: see
    -- `KrolBoot.savedSpelling`.)
    if krol.feature.savedNamesNoCase and KrolBoot.savedSpelling then name = KrolBoot.savedSpelling(name) or name end
    -- Records that keep something of their own are asked to put it by first. (Games 22 to 25 and 01R: those of every
    -- stream, the managers' among them; the timer manager keeps its timers so.)
    -- (Games 26 to 32: only Overrides are told, every living one of every stream, the
    -- interface's too, active or not, in the order they were made, each told the saved game's name.)
    local every = krol.feature.saveAsksEveryStream or KrolBoot.forFramework ~= nil
    local told = {}
    for k = 1, (every and #streams or 1) do
        local st = every and streams[k] or mainStream
        -- (Not a stream about to be made afresh by a load: its records still hold the sitting's state, and would
        -- write it over the loaded game's. The scene's own end, saving the game as the load moves on, comes first.)
        for i = 1, (st.skipSave and 0 or #st.records) do
            local r = krol.backing(st.records[i])
            if type(r.OnSave) == "function" and (KrolBoot.forFramework == nil or r.kind == "Override") then
                told[#told + 1] = { u = st.records[i], r = r, st = st, made = r.madeOrder or 0, at = #told }
            end
        end
    end
    if KrolBoot.forFramework ~= nil then
        table.sort(told, function(a, b) if a.made ~= b.made then return a.made < b.made end return a.at < b.at end)
    end
    for _, t in ipairs(told) do
        local was = sceneGlobals
        sceneGlobals = t.st.globals or was
        -- (Games 22 to 25 and 01R, as the original does: told the saved game's name.)
        local ok, why = pcall(t.r.OnSave, t.u, (krol.feature.onSaveToldName or KrolBoot.forFramework ~= nil) and name or nil)
        sceneGlobals = was
        if not ok then note("a record's saving stopped: " .. tostring(why)) end
    end
    -- (The items in the order they lie in the action bar, so that they come back in it.)
    local items = KrolBoot.heldInOrder()
    local flags, vars = {}, {}
    for k, v in pairs(Flags) do flags[k] = v end
    -- (What the game wrote to the bonus flags, kept apart.)
    for k, v in pairs(KrolBoot.bonusWritten) do flags[k] = v end
    for k, v in pairs(KrolBoot.storeOf(VarTable)) do vars[k] = v end
    local strs = {}
    for k, v in pairs(StrTable) do strs[k] = v end  -- (the texts too: a scene's way back is kept in one)
    -- (Games 22 to 25 and 01R: the player being played and the streams running, each with its scene, so that a load
    -- goes on from there. The original keeps every record's state as well; here records are made afresh and keep what
    -- their own `OnSave` put by. Which streams come back: games 22 to 25 and 01R, every scripted stream but the
    -- original's own UIStream and those begun with `isUI` (`KrolBoot.systemStream`), and game 21's and the second
    -- Dossier game's the same; game 20's every stream of its list running, the area's among them: its save walks every
    -- stream its begin adds to the list, with no test, and its load makes each saved one anew (a running one is put at
    -- its saved scene). Game 20's interface stream is held apart from that list, so it is not saved.)
    local running, who, ui = nil, nil, nil
    local saveEveryListed = krol.feature.saveEveryListedStream
    -- (And which parts of the interface show and can be used: the original's interface keeps that with a game. Each
    -- thing is kept by name, a panel by its background's. Games 22 to 25, 01R and D01: only the panels whose `save` is
    -- not false (it is true unless the script says otherwise), and in D01 only whether each thing shows. Games 22 to 25
    -- and 01R first hide the save screen and folds its list, so a game saved from there does not come back with it
    -- open. The second Dossier game as games 22 to 25 and 01R.) (Games 19, 20 and 21 as games 22 to 25 and 01R.)
    if krol.feature.saveKeepsInterface then
        local read = krol.feature.panelSaveSwitch
        if krol.feature.saveFoldsSaveDialog and widgets["savedialog"] and widgets["savedialog"].panel.visible then
            Message:Send("hide", "SaveDialog")
            if widgets["savelist"] then Message:Send("collapse", "SaveList") end
        end
        ui = {}
        for name, w in pairs(widgets) do
            local p = w.panel
            if not (read and p and type(p.config) == "table" and p.config.save == false) then
                if w.kind == "Bg" then
                    ui[name] = { shown = p.visible == true, enabled = p.enabled ~= false }
                else
                    ui[name] = { shown = not w.hidden, enabled = w.enabled ~= false }
                end
                if krol.feature.saveInterfaceShownOnly then ui[name].enabled = nil end
            end
        end
    end
    if krol.feature.saveRunningStreams then
        running, who = {}, rawget(Player, "name")
        -- (Game 20: in the order of its list, see `KrolBoot.workOrder`.)
        local listed = saveEveryListed and KrolBoot.workOrder() or nil
        for i = 1, #streams do
            local st = streams[listed and listed[i] or i]
            if not st.ended and st.scene ~= "" and ((saveEveryListed and st.name ~= "UIStream") or not KrolBoot.systemStream(st.name)) and not (krol.feature.saveSkipsUIStreams and st.isUI) then
                running[#running + 1] = { name = st.name, scene = st.scene, frame = st.frame or 0, holds = st.holdsMain == true,
                                          withScene = st.withScene == true, paused = st.paused == true }
            end
        end
        -- (Game 20: the save writes the streams in the order of a number each is given as it is begun: 0 for one that
        -- does not take the input, and for one that does the highest number then held, plus one. So those that do not
        -- take the input come first, in the order of the list, and those that do after them, in the order begun.)
        if saveEveryListed then
            local order = {}
            for i, s in ipairs(running) do order[i] = { s = s, i = i } end
            table.sort(order, function(a, b)
                local x, y = a.s.holds and 1 or 0, b.s.holds and 1 or 0
                if x ~= y then return x < y end
                return a.i < b.i
            end)
            for i, e in ipairs(order) do running[i] = e.s end
        end
    end
    local text = written({ flags = flags, vars = vars, strs = strs, kept = kept, items = items, flow = flow, streams = running, player = who, ui = ui,
                           allStreams = krol.feature.saveSkipsUIStreams or nil })
    if text then
        local wrote = krol.save_write("player-" .. name, "return " .. text)
        -- (Games 26 to 32: a save that cannot be written ends the game with its message, see framework/43_game_save_load_leave.lua.)
        if wrote == false and KrolBoot.saveFailed then return KrolBoot.saveFailed() end
        if krol.feature.playersNewestFirst then KrolPlayers.saved(name) end
        -- (Games 20 to 25, 01R and the second Dossier game: each screenshot kept by the game, a phone photo or an avatar, is kept beside the
        -- saved game as its points, so that it can be drawn after a load. The original keeps its screenshots in the
        -- saved game too, in its "LOADSAVE" tree, held by name and put back on a load.)
        if krol.feature.savedScreenshots then
            for shot, v in pairs(kept) do
                if type(v) == "table" and v.krolScreenshot then
                    local w, h, bytes = krol.capture_bytes(shot)
                    if w then krol.save_write("shot-" .. name .. "-" .. shot, w .. "," .. h .. "," .. bytes) end
                end
            end
        end
        if not unlisted and not KrolPlayers.special(name) then
            -- (First: the list is made up from the player who played last, if it is not yet kept.)
            KrolPlayers.note(name)
            krol.save_write("last-player", "return " .. written(name))
        end
    end
end

-- A game's own tables emptied: Flags, VarTable, StrTable and the kept things, but the names in `marks` among those
-- (a load's, below; games 26 to 32's new game, see `KrolBoot.startNewGame` in framework/42_new_game.lua, keeps none).
function KrolBoot.clearGameTables(marks)
    for k in pairs(Flags) do Flags[k] = nil end
    for k in pairs(KrolBoot.bonusWritten) do KrolBoot.bonusWritten[k] = nil end
    local vars = KrolBoot.storeOf(VarTable)
    for k in pairs(vars) do vars[k] = nil end
    for k in pairs(StrTable) do StrTable[k] = nil end
    local met = {}
    for _, mark in ipairs(marks or {}) do
        if kept[mark] ~= nil then met[mark] = kept[mark] end
    end
    for k in pairs(kept) do kept[k] = nil end
    for mark, value in pairs(met) do kept[mark] = value end
end

-- Makes a player the one playing: with their saved game if there is one; otherwise, if asked, with a new game.
loadGame = function(name, orNew, unlisted)
    -- (Games 21 to 25, 01R and the second Dossier game: found whatever its capitals, as saveGame keeps it.)
    if krol.feature.savedNamesNoCase and KrolBoot.savedSpelling then name = KrolBoot.savedSpelling(name) or name end
    local data = readBack(krol.save_read("player-" .. name))
    if type(data) ~= "table" and not orNew then return false end
    data = type(data) == "table" and data or {}
    -- (Games 22 to 25 and 01R, and games 21 and D02, whose load is the same: a load or a new game lets the scene side
    -- go on.)
    if not krol.feature.loadKeepsPause then KrolBoot.scenePaused, KrolBoot.rootPaused = false, false end
    KrolBoot.gameLoaded = true  -- (a game loaded or begun: the first Dossier game's state 3)
    -- (Games 22 to 25 and 01R: the scenes of the game being left are ended first, while its own flags and kept things
    -- are still in place, as on any change of scene. A conversation takes its replies down so: it looks itself up in
    -- the kept list of running conversations, which the loaded game's would replace. Ended after, game 24's accusation,
    -- loaded again from its second chance, showed every reply twice. Games 22 to 25 and 01R's load ends every stream
    -- before its flags are cleared; game 21 and the second Dossier game the same, their load being game 22's; game
    -- 20 the same.)
    if krol.feature.loadEndsStreamsFirst and KrolBoot.clearStream then
        for i = 1, #streams do
            local st = streams[i]
            if (st == mainStream or not KrolBoot.systemStream(st.name)) and st.scene and st.scene ~= "" and #st.records > 0 then
                -- (Games 22 to 25 and 01R, as the original does: each record is first told OnSave and OnDie, what it
                -- puts by being dropped as the kept things are cleared next; games 21 and D02 the same.)
                st.skipSave = not krol.feature.loadTellsOnSave
                KrolBoot.clearStream(st)
                -- (Its scene is gone until the loaded game's is made: asked meanwhile, the stream's scene is the
                -- empty name, as for a stream not running.)
                st.sceneGone = true
            end
        end
    end
    -- The marks the mini-games leave when first met (the boot script lists them) outlast a load: as in the original,
    -- whose clearing of a game's kept things before a load passes over those names and the player's name. So a
    -- mini-game one player has met stays met for whatever game is loaded next in the sitting, the arcade's among them,
    -- and is saved with it. (Only the first Dossier game has such marks: games 19 and 20 neither name `puzzlesUnlocked`
    -- nor list one in a script. The first Dossier game: the clearing passes over the six names at
    -- every load and every new game (a new game is the loading of its start, here too), and clears them only as the
    -- loader is made.)
    local marks = type(KrolBoot.saving) == "table" and type(KrolBoot.saving.puzzlesUnlocked) == "table" and KrolBoot.saving.puzzlesUnlocked or {}
    -- (Not in games 22 to 25 and 01R: it clears every kept thing, with no exception. Nor in game 21 or the second
    -- Dossier game, whose load and what it calls are game 22's.)
    if krol.feature.loadClearsEveryKept then marks = {} end
    KrolBoot.clearGameTables(marks)
    for k, v in pairs(type(data.flags) == "table" and data.flags or {}) do Flags[k] = v end
    -- (The first Dossier game: VarTable's load empties its values (above), puts in the saved ones and then
    -- sends every bound variable again (bindings are kept through a load; a variable the save lacks is sent as 0).)
    -- (Games 22 to 25 and 01R: a load sends no variable to the controls bound to it.)
    for k, v in pairs(type(data.vars) == "table" and data.vars or {}) do
        if krol.feature.varNamesCaseless then rawset(VarTable, k, v) else KrolBoot.storeOf(VarTable)[k] = v end
    end
    if krol.feature.loadResendsVars then KrolBoot.resendVars() end
    for k, v in pairs(type(data.strs) == "table" and data.strs or {}) do StrTable[k] = v end
    for k, v in pairs(type(data.kept) == "table" and data.kept or {}) do kept[k] = v end
    local was = type(data.flow) == "table" and data.flow or {}
    flow.day, flow.minutes, flow.senior = tonumber(was.day) or 0, tonumber(was.minutes) or 0, was.senior == true
    -- (Games 22 to 25 and 01R: the play time and the clock's next step come back with the clock, as the original saves
    -- them.)
    flow.playMs, flow.nextTickMs = tonumber(was.playMs), tonumber(was.nextTickMs)
    -- (A game kept under a name that is no player's, as the cheat dialog's is, comes back as the player's it was.)
    local own = KrolPlayers.special(name) and type(data.kept) == "table" and data.kept.CurrentPlayerName or nil
    kept.CurrentPlayerName = own or name
    local carried = {}
    for item in pairs(held) do carried[#carried + 1] = item end
    for i = 1, #carried do Player:RemoveInventoryItem(Inventory[carried[i]]) end
    KrolBoot.remakeItems(type(data.items) == "table" and data.items or {})
    if krol.feature.savedScreenshots then
        -- (The screenshots kept with the game are put back: see `saveGame`.)
        for shot, v in pairs(kept) do
            if type(v) == "table" and v.krolScreenshot then
                local raw = krol.save_read("shot-" .. name .. "-" .. shot)
                local w, h, at = nil, nil, nil
                if raw then w, h, at = string.match(raw, "^(%d+),(%d+),()") end
                if w then krol.capture_put(shot, tonumber(w), tonumber(h), string.sub(raw, at)) end
            end
        end
    end
    if krol.feature.saveRunningStreams and type(data.streams) == "table" then
        KrolBoot.allStreamsSaved = data.allStreams == true
        KrolBoot.resume(data.streams, data.player)
        KrolBoot.allStreamsSaved = nil
    end
    -- (Games 22 to 25, 01R and D01: each thing kept is shown or hidden again (and in games 22 to 25 and 01R enabled or
    -- not) as an action, so its script is told, in the order of their names; a panel whose `save` is false is left as
    -- it is. The second Dossier game as games 22 to 25 and 01R; what its panels do with the actions (its set differs
    -- from 22's) is open.)
    KrolBoot.uiRestored = nil
    -- (Games 19, 20 and 21 the same as games 22 to 25 and 01R: their interface's savable and its load are those of
    -- games 22 to 25 and 01R.)
    if krol.feature.loadRestoresInterface and type(data.ui) == "table" then
        local names = {}
        for name, state in pairs(data.ui) do
            local w = widgets[name]
            if w and type(state) == "table" and not (w.panel and type(w.panel.config) == "table" and w.panel.config.save == false) then
                names[#names + 1] = { key = name, name = tostring(w.c and w.c.name or name), state = state }
            end
        end
        table.sort(names, function(a, b) return a.name < b.name end)
        for _, e in ipairs(names) do
            Message:Send(e.state.shown == true and "show" or "hide", e.name)
            if krol.feature.loadRestoresEnabled then Message:Send(e.state.enabled ~= false and "enable" or "disable", e.name) end
        end
        KrolBoot.uiRestored = true
    end
    if not unlisted and not KrolPlayers.special(name) then
        KrolPlayers.note(name)
        krol.save_write("last-player", "return " .. written(name))
    end
    return true
end

