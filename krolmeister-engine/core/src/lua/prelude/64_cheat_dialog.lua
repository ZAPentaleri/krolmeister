-- Part of the Krolmeister Project (2019-2026).
-- ── the hidden cheat dialog ───────────────────────────────────────────────
-- The game was shipped with its makers' cheat dialog in it. As the original does: with Shift and Ctrl held,
-- Tab turns a cheat mode on and off; with it on, C opens the dialog while a game is being played, and Esc shuts
-- it. The dialog's panels are the game's own scripts; the engine fills their lists and acts on what they send
-- to names of its own. While the dialog is up the game stands still, and what is changed in it is only noted:
-- "OK" carries the changes out and shuts it, "Cancel" shuts it, "Save" carries them out and saves the game
-- under a name of the dialog's own, and "Load" shuts it and loads that game.
--   Scenes: the streams that are running; choosing one shows its scene in the text box, and a scene's name
--     typed there (an "s" is put before a name that begins with a figure) is where that stream goes.
--   Flags: every flag, "X " before one that is true and three spaces before one that is not; a double click
--     changes one; the two checkboxes say whether true ones and false ones are listed; text in the search box
--     chooses the first flag whose name begins with it.
--   Inventory: every item, marked the same way for one that is held; a double click gives or takes it.
--   Variables: every number with its value; the text box sets the chosen one's.
-- (The texts beside the inventory and stream lists and the page of day, hour, minute and difficulty are built for
-- games 19 to 25, 01R and the two Dossier games alike: the item's text is the same in all of them; the stream's is
-- that of games 22 to 25 and 01R in 21 and D02 and the first Dossier game's in 19 and 20; the page is filled and
-- carried out the same way in all of them. So is what "a game is being played" is for C, D and the rest (see the cheat
-- keys below). In every one of these games the two checkboxes list the flags afresh at once.)
do
    local saveName = "_HICheatSave"
    -- The dialog's own wording is the original's, taken from the player's packaged copy of it (the package says where
    -- each piece lies): the marks before a row, the patterns a number is written by, the labels beside a
    -- list. A package made before the pieces were placed has none; then the engine's own stand-ins are used,
    -- which are not the original's wording.
    local piece = KrolBoot.programWord
    local markOn, markOff = piece("cheat-lists", "mark_on", "+ "), piece("cheat-lists", "mark_off", "  ")
    local function lines(text) return (string.gsub(text or "", "<n>", "\n")) end
    local function row(mark, name) return (mark and markOn or markOff) .. name end
    local function named(text)
        text = tostring(text or "")
        if string.sub(text, 1, #markOn) == markOn then return string.sub(text, #markOn + 1) end
        if string.sub(text, 1, #markOff) == markOff then return string.sub(text, #markOff + 1) end
        return text
    end
    -- What is told of the item chosen: its kind, and what goes with the kind (as in the original: an item is kept in
    -- the hand, or can be looked at in a scene, or has a number in a table, or runs a scene; every item of the first
    -- Dossier game is of the first kind).
    local function itemLabels(item)
        local labels = piece("item-details", "type_label", "")
        if type(item) == "table" and item.isViewable then labels = labels .. piece("item-details", "scene_label", "") end
        return lines(labels)
    end
    local function itemValues(item)
        if type(item) == "table" and item.isViewable then
            return lines(string.format(piece("item-details", "viewable", "%s"), tostring(item.scene or "")))
        end
        return lines(piece("item-details", "keep_in_hand", ""))
    end
    -- What is told of the stream chosen: how many frames its scene has run, the scene's background, the
    -- scene's time, and what began the stream (as the original does; the last is taken here as the stream
    -- that was being run when this one was begun, which may not be what the original means by it).
    -- (The first Dossier game: the number the scene was begun with, and the scene the beginning stream was running when
    -- this one was begun.)
    local function streamValues(st)
        local summary = st and st.themeSummary
        local frame = st and st.themeSummary and st.themeSummary.bgMovie and st.themeSummary.bgFrame or 0
        local creator = st and st.beganBy or ""
        -- (Games 19 and 20 the same, as the first Dossier game.)
        if krol.feature.streamDetailsOwnFrame then frame, creator = st and st.frame or 0, st and st.creatorScene or "" end
        -- (Games 22 to 25 and 01R: the creator is the scene the beginning stream was running when this one was made,
        -- empty for a stream nobody began. Games 21 and D02 the same, as games 22 to 25 and 01R.)
        if krol.feature.streamDetailsCreatorScene then creator = st and st.creatorScene or "" end
        return lines(string.format(piece("stream-details", "values", ""), frame,
                                   tostring(summary and summary.bg or ""), st and st.time or 0, tostring(creator)))
    end
    local function sorted(t, keep)
        local names = {}
        for name, value in pairs(t) do
            if type(name) == "string" and (keep == nil or keep(name, value)) then names[#names + 1] = name end
        end
        table.sort(names)
        return names
    end
    -- (A message to a thing the dialog's scripts did not make is not sent: the original sends one or two such.)
    local function send(verb, name, a, b, c)
        if widgets[string.lower(name)] then return Message:Send(verb, name, a, b, c) end
    end
    local function numberRow(name) return string.format(piece("cheat-lists", "number_row", ""), name, cheat.vars[name] or 0) end

    local function listFlags()
        send("collapse", "CheatFlagList")
        local at, found = 0, false
        local search = tostring(cheat.search or "")
        local count = 0
        -- (The original lists the flags' names in capitals and in the order of those.)
        local shown = {}
        cheat.flagNamed = {}
        for name in pairs(cheat.flags) do
            local capitals = string.upper(name)
            shown[#shown + 1] = capitals
            cheat.flagNamed[capitals] = name
        end
        table.sort(shown)
        search = string.upper(search)
        for _, capitals in ipairs(shown) do
            local name = cheat.flagNamed[capitals]
            local on = cheat.flags[name]
            if (on and cheat.allowTrue) or (not on and cheat.allowFalse) then
                send("addText", "CheatFlagList", nil, row(on, capitals))
                -- (The row to choose: the first whose name's beginning is not before the text searched for.)
                if not found then
                    if string.sub(capitals, 1, #search) < search then at = at + 1 else found = true end
                end
                count = count + 1
            end
        end
        if count > 0 then send("setValue", "CheatFlagList", math.min(at, count - 1)) end
    end

    local function fill()
        cheat.scenes, cheat.stream = {}, nil
        send("collapse", "StreamList")
        for k = 1, #streams do send("addText", "StreamList", nil, streams[k].name) end
        send("setValue", "StreamList", 0)

        cheat.inv, cheat.invNow = {}, nil
        send("collapse", "CheatInvList")
        local seen = {}
        local items = sorted(Inventory, function(name, item)
            -- (An item the game's own table describes; a name the scripts merely mention is not one.)
            if type(item) ~= "table" or item.kind ~= "item" or seen[item] or item.name ~= name then return false end
            local described = false
            for k in pairs(item) do
                if k ~= "kind" and k ~= "name" and k ~= "number" then described = true end
            end
            seen[item] = described
            return described
        end)
        for _, name in ipairs(items) do
            cheat.inv[name] = held[name] == true
            send("addText", "CheatInvList", nil, row(cheat.inv[name], name))
        end
        send("setValue", "CheatInvList", 0)

        cheat.flags, cheat.flagNow, cheat.search, cheat.allowTrue, cheat.allowFalse = {}, nil, "", true, true
        for name in pairs(declared[Flags] or {}) do cheat.flags[name] = false end
        for _, name in ipairs(sorted(Flags)) do cheat.flags[name] = rawget(Flags, name) == true end
        send("setValue", "CheatFlagTrueCheckbox", 1)
        send("setValue", "CheatFlagFalseCheckbox", 1)
        listFlags()

        cheat.day, cheat.hour, cheat.minute = flow.day, math.floor(flow.minutes / 60), math.floor(flow.minutes % 60)
        cheat.senior, cheat.timeSet, cheat.seniorSet = flow.senior, false, false
        cheat.daySet, cheat.hourSet, cheat.minuteSet = false, false, false
        local whole = piece("cheat-lists", "whole_number", "%i")
        send("setText", "CheatPlayerDayEditBox", nil, string.format(whole, cheat.day), false)
        send("setText", "CheatPlayerHourEditBox", nil, string.format(whole, cheat.hour), false)
        send("setText", "CheatPlayerMinuteEditBox", nil, string.format(whole, cheat.minute), false)
        send("setValue", "CheatPlayerDiffCheck", cheat.senior and 1 or 0)

        cheat.vars, cheat.varNow = {}, nil
        send("collapse", "CheatVarList")
        for name in pairs(declared[VarTable] or {}) do cheat.vars[name] = 0 end
        for name, value in pairs(KrolBoot.storeOf(VarTable)) do
            if type(name) == "string" and type(value) == "number" then cheat.vars[name] = value end
        end
        for _, name in ipairs(sorted(cheat.vars)) do send("addText", "CheatVarList", nil, numberRow(name)) end
        send("setValue", "CheatVarList", 0)
    end

    local function open()
        if cheat.open or not widgets.cheatdialog then return end
        cheat.open = true
        -- (Games 22 to 25 and 01R: the Managers tab's lines first, see `KrolBoot.managerLines`.)
        if KrolBoot.managerLines then
            cheat.managerLines = {}
            local template = krol.program_text("manager-texts", "template") or ""
            for _, line in ipairs(KrolBoot.managerLines()) do
                UI:CreateObject("CheatManagerTab", line[1], template, "", false)
                Message:Send("setText", line[1], 0, line[2])
                cheat.managerLines[#cheat.managerLines + 1] = line[1]
            end
        end
        Message:Send("show", "CheatDialog")
        fill()
    end
    local function shut()
        if not cheat.open then return end
        for _, name in ipairs(cheat.managerLines or {}) do UI:DestroyObject(name) end
        cheat.managerLines = nil
        for _, list in ipairs({ "StreamList", "CheatInvList", "CheatFlagList", "CheatVarList" }) do send("collapse", list) end
        send("setText", "CheatFlagSearch", nil, "", false)
        Message:Send("hide", "CheatDialog")
        cheat.open, cheat.typingInto = false, nil
    end
    local function carryOut()
        if not cheat.open then return end
        for name, want in pairs(cheat.inv) do
            if want ~= (held[name] == true) then
                if want then Player:AddInventoryItem(Inventory[name]) else Player:RemoveInventoryItem(Inventory[name]) end
            end
        end
        for name, want in pairs(cheat.flags) do
            if want ~= (rawget(Flags, name) == true) then Flags[name] = want end
        end
        for name, want in pairs(cheat.vars) do
            if want ~= rawget(KrolBoot.storeOf(VarTable), name) then VarTable[name] = want end
        end
        for stream, scene in pairs(cheat.scenes) do
            local st = streamNamed(stream)
            if st and not st.ended and scene ~= "" then
                st.pending = scene
                -- (The first Dossier game: entered at the stream's own frame.)
                if krol.feature.cheatSceneKeepsFrame then st.pendingFrame = st.frame end
            end
        end
        cheat.scenes = {}
        -- (In all six games, the first Dossier game too: any of the three boxes typed into sets one mark,
        -- and then the day and the minutes, hour times 60 and minute, are all set from the three.)
        if cheat.timeSet then flow.day, flow.minutes = cheat.day, cheat.hour * 60 + cheat.minute end
        if cheat.seniorSet then flow.senior = cheat.senior end
    end

    cheat.receivers.Engine_Cheat = function(verb)
        if verb == "show" then open()
        elseif verb == "hide" then shut()
        elseif verb == "setValue" then carryOut()
        elseif verb == "collapse" then
            carryOut()
            Message:Send("setText", "Engine_Saver", nil, saveName)
            Message:Send("setValue", "Engine_Saver", 1)
        elseif verb == "expand" then
            shut()
            Message:Send("setText", "Engine_Loader", nil, saveName, false)
            Message:Send("setValue", "Engine_Loader", 1)
        end
        return true
    end
    cheat.receivers.Engine_Scene = function(verb, a, b)
        if not cheat.open then return true end
        if verb == "setText" then
            local name = tostring(b or "")
            if string.find(name, "^%d") then name = "s" .. name end
            cheat.scenes[cheat.stream or mainStream.name] = name
        end
        return true
    end
    cheat.receivers.Engine_Stream = function(verb, a, b)
        if not cheat.open then return true end
        if verb == "setText" then
            cheat.stream = tostring(b or "")
            local st = streamNamed(cheat.stream)
            send("setText", "StreamDetailHeaders", nil, lines(piece("stream-details", "labels", "")), false)
            send("setText", "StreamDetails", nil, streamValues(st), false)
            -- (The original sets this one with the number one, so that its text is chosen.)
            send("setText", "SceneName", 1, cheat.scenes[cheat.stream] or (st and st.scene) or "", false)
        end
        return true
    end
    cheat.receivers.Engine_Inv = function(verb, a, b)
        -- (Other messages to this name, with the dialog shut, are the game's own: an item of the inventory chosen.)
        if not cheat.open then return KrolBoot.itemChosen(verb, a, b) end
        if verb == "setText" then
            cheat.invNow, cheat.invAt = named(b), tonumber(a)
            send("setText", "CheatInvDetailHeaders", nil, itemLabels(rawget(Inventory, cheat.invNow)), false)
            send("setText", "CheatInvDetails", nil, itemValues(rawget(Inventory, cheat.invNow)), false)
            send("setValue", "CheatInvCheckbox", cheat.inv[cheat.invNow] and 1 or 0)
        elseif (verb == "toggleHidden" or verb == "show" or verb == "hide") and cheat.invNow and cheat.inv[cheat.invNow] ~= nil then
            cheat.inv[cheat.invNow] = not cheat.inv[cheat.invNow]
            send("setValue", "CheatInvCheckbox", cheat.inv[cheat.invNow] and 1 or 0)
            if cheat.invAt then send("setText", "CheatInvList", cheat.invAt, row(cheat.inv[cheat.invNow], cheat.invNow)) end
        end
        return true
    end
    cheat.receivers.Engine_Flags = function(verb, a, b)
        if not cheat.open then return true end
        if verb == "setText" then
            cheat.flagNow, cheat.flagAt = named(b), tonumber(a)
            cheat.flagNow = cheat.flagNamed and cheat.flagNamed[cheat.flagNow] or cheat.flagNow
        elseif verb == "toggleHidden" and cheat.flagNow and cheat.flags[cheat.flagNow] ~= nil then
            cheat.flags[cheat.flagNow] = not cheat.flags[cheat.flagNow]
            if cheat.flagAt then send("setText", "CheatFlagList", cheat.flagAt, row(cheat.flags[cheat.flagNow], string.upper(cheat.flagNow))) end
        end
        return true
    end
    cheat.receivers.Engine_FlagSearch = function(verb, a, b)
        if not cheat.open then return true end
        if verb == "setText" then cheat.search = tostring(b or "")
        elseif verb == "show" then cheat.allowTrue = true
        elseif verb == "hide" then cheat.allowTrue = false
        elseif verb == "enable" then cheat.allowFalse = true
        elseif verb == "disable" then cheat.allowFalse = false
        else return true end
        listFlags()
        return true
    end
    cheat.receivers.Engine_Index = function(verb, a, b)
        -- (The first Dossier game: Engine_Index is VarTable's listener. A text set binds the sender to the variable the
        -- text names and at once sends that variable's value (made 0 when missing) to every control bound to it, the
        -- sender last as just bound; a set value, with no test of any dialog, sets that variable to the value made
        -- whole (and so sends it); a disable drops the sender's bindings. Game 22's listener is the same. Games 23 to
        -- 25 and 01R: the name is taken in capitals; a variable never declared is only noted, and the binding's sending
        -- makes it, at 0; the set value is kept as given (the setter's, see `caseless`), a variable never declared made
        -- by it; 23 to 25 bind a control to a variable only once, 01R as often as told.)
        if krol.feature.varListenerBinds and cheat.sender ~= nil and KrolBoot.varBinds then
            local var = tostring(b or "")
            local key = KrolBoot.varKey(var)
            local upper = krol.feature.varNamesCaseless
            if upper and (verb == "setText" or verb == "setValue") and not (KrolBoot.varCanon or {})[key] then
                note("Engine_Index named a variable not declared: " .. var)
                if KrolBoot.varCanon then KrolBoot.varCanon[key] = var end
                rawset(VarTable, var, 0)
            end
            if verb == "setText" then
                local bound = KrolBoot.varBinds[key] or {}
                KrolBoot.varBinds[key] = bound
                local once = upper and not krol.feature.varBindRepeats
                local already = false
                for _, control in ipairs(bound) do
                    if control == cheat.sender then already = true end
                end
                if not (once and already) then table.insert(bound, cheat.sender) end
                if KrolBoot.varStore then KrolBoot.varStore[var] = KrolBoot.varStore[var] or 0 end
                KrolBoot.sendVar(var)
            elseif verb == "setValue" then
                VarTable[var] = tonumber(a) or 0
            elseif verb == "disable" then
                for _, bound in pairs(KrolBoot.varBinds) do
                    for i = #bound, 1, -1 do
                        if bound[i] == cheat.sender then table.remove(bound, i) end
                    end
                end
            end
        end
        if not cheat.open or verb ~= "setText" then return true end
        if cheat.sender == "CheatVarList" then
            cheat.varNow, cheat.varAt = string.match(tostring(b or ""), "^(.-) [^ ]*$") or tostring(b or ""), tonumber(a)
            send("setText", "CheatVarValEditBox", nil, string.format(piece("cheat-lists", "number", "%f"), cheat.vars[cheat.varNow] or 0), false)
        elseif cheat.sender == "CheatVarValEditBox" and cheat.varNow and cheat.vars[cheat.varNow] ~= nil then
            cheat.vars[cheat.varNow] = tonumber(b) or 0
            if cheat.varAt then send("setText", "CheatVarList", cheat.varAt, numberRow(cheat.varNow)) end
        end
        return true
    end
    -- The last page: the day, the hour and the minute, each in a text box, and a checkbox for the harder level, as in
    -- the original. What is typed is noted and carried out with the rest.
    cheat.receivers.Engine_Time = function(verb, a, b)
        if not cheat.open or verb ~= "setText" then return true end
        local number = math.floor(tonumber(b) or 0)
        if cheat.sender == "CheatPlayerDayEditBox" then cheat.day, cheat.daySet = number, true
        elseif cheat.sender == "CheatPlayerHourEditBox" then cheat.hour, cheat.hourSet = number, true
        elseif cheat.sender == "CheatPlayerMinuteEditBox" then cheat.minute, cheat.minuteSet = number, true
        else return true end
        cheat.timeSet = true
        return true
    end
    cheat.receivers.Engine_PlayerDiff = function(verb, a)
        if not cheat.open or verb ~= "setValue" then return true end
        cheat.senior, cheat.seniorSet = tonumber(a) == 1 or a == true, true
        return true
    end

    -- ── the makers' figures and the other cheat keys ──
    -- As the original does with its keys and its figures. With the cheat mode on: D shows and hides some lines of
    -- figures at the top left of the screen, in the game's "Diagnostic" font and its third text color, each line under
    -- the last from six down and six in: the main stream's scene and name; the time the game has run and the frames a
    -- second; where the pointer is on the screen; the game's day and time, and where the pointer is in the scene. While
    -- the figures show, M adds a line for every movie running (its name, its frame, whether it is held, and a mark if
    -- its name does not begin as the place's does) and S a line for every channel sounding (its name, the sound, how
    -- loud in hundredths); these two need only the figures, not the mode. F turns the figures on and flips a switch,
    -- and V flips another: nothing in the original is known to use either switch, nor to change by it. The key left of
    -- 1 (and two others that have its number) shows and hides an interface panel for typed commands, and W one for
    -- watching values: the game's scripts make neither panel, so nothing shows, there or here. F5 sets the pointer's
    -- shape afresh, F2 flips a switch nothing reads, F10 leaves the game, and Esc shuts the cheat dialog. (P, which
    -- saves a picture of the screen to a file, and F6, F7 and F8, which change how the game's window is shown, do
    -- nothing here, for want of anything to act on.) The wording of the lines is the game's, from the package;
    -- without it plain figures are shown.
    cheat.ran, cheat.rate = 0, 0
    function cheat.passed(dt)
        cheat.ran = cheat.ran + dt
        if dt > 0 then cheat.rate = cheat.rate > 0 and cheat.rate * 0.9 + 100 / dt or 1000 / dt end
    end
    -- (The original's patterns mark some numbers as short ones, which Lua's formatter does not know.)
    local function pattern(name, standIn)
        return (string.gsub(piece("figures", name, standIn), "(%%[%-%d%.]*)h([di])", "%1%2"))
    end
    function cheat.figuresDraw(x, y)
        if not cheat.fig then return end
        local face = fontNamed("Diagnostic") or fontNamed("UIFont") or {}
        local inkNumber = 3
        -- (Games 22 to 25 and 01R: the figures are in the typeface the boot script's `diagFontNum`
        -- numbers (2 when not given) and the text color its `diagFontColor` numbers (3 when not given). Every one of
        -- their boots names typeface 2, which each game's typeface list calls "Diagnostic". Games 19, 20, 21 and the
        -- two Dossier games: the typeface likewise; the color always 3 but in the second Dossier game, which takes
        -- `diagFontColor` as game 22 does (its boot gives 1).)
        if krol.feature.figuresFaceFromBoot then
            local boot = type(KrolBoot.boot) == "table" and KrolBoot.boot or {}
            face = fonts[math.floor(tonumber(boot.diagFontNum) or 2)] or face
            if krol.feature.figuresColorFromBoot then inkNumber = math.floor(tonumber(boot.diagFontColor) or 3) end
        end
        local ink = colors[inkNumber] and colors[inkNumber].normal or nil
        local top = 6
        local function line(text)
            if top + 50 >= 600 then return end
            local tall = krol.text_measure(text, faceKind(face, false), KrolBoot.fontSize(face, 12), 4000, false)
            textIn(text, face, false, ink, Rect:New(6, top, 606, top + 50), { wrap = false }, 255)
            top = top + tall
        end
        local scene = mainStream.scene
        if scene == nil or scene == "" then
            scene = piece("figures", "starting", "")
        elseif krol.feature.figuresSceneFacing then
            -- (Game 21's scene line is game 22's.) (Games 22 to 25 and 01R, and the first Dossier game: after the
            -- scene's name, the facing it is shown at, when its summary's background film has more than one frame.
            -- Which of the first Dossier game's things the original tests here is taken to be the summary, as games 22
            -- to 25 and 01R's.)
            local s = mainStream.themeSummary
            if s and s.krolStream == mainStream and (tonumber(s.bgFrames) or 0) > 1 then
                scene = tostring(scene) .. string.format(pattern("part", ".%d"), math.floor(Streams:GetFrame(mainStream.name) or 0))
            end
        end
        -- (The original joins such entries with a comma and trims the end; only the main stream is ever listed.)
        local sceneLine = tostring(scene) .. piece("figures", "of", ":") .. tostring(mainStream.name)
        local ran = math.floor(cheat.ran)
        local function cut(v) return v >= 0 and math.floor(v) or math.ceil(v) end
        -- (Games 21 and 22: four lines of their own: the program file's version (the low half of its fixed version, the
        -- third and fourth numbers of the version resource's FileVersion) before the scene line; the clock and rate;
        -- the interface's pointer and the viewport's (the pointer less the viewport location's left and top, cut toward
        -- zero); the day's clock and the Fast Convo mark while that switch is on. Games 23, 24, 25 and 01R the same;
        -- but game 25's first line puts the name of the person being played (its player list's current entry, as
        -- Player:Switch sets it) before the scene line in place of the version.)
        if krol.feature.figuresVersionLines then
            local v = {}
            for n in string.gmatch(tostring(krol.program_text("figures", "file_version") or ""), "%d+") do v[#v + 1] = tonumber(n) end
            if krol.feature.figuresPlayerName then line(string.format(pattern("name_scene", "%s %s"), tostring(rawget(Player, "name") or ""), sceneLine))
            else line(string.format(pattern("version_scene", "%d %s"), (v[3] or 0) * 65536 + (v[4] or 0), sceneLine)) end
            line(string.format(pattern("clock_and_rate", "%02d:%02d:%02d %.1f"), math.floor(ran / 3600000), math.floor(ran / 60000) % 60, math.floor(ran / 1000) % 60, cheat.rate))
            local vl = (KrolBoot.viewportConfig or {}).location
            local lx, ly = 0, 0
            if isValue(vl) then lx, ly = vl.left or 0, vl.top or 0 end
            line(string.format(pattern("pointers", "%d %d, %d, %d"), math.floor(x), math.floor(y), cut(x - lx), cut(y - ly)))
            local fast = (krol.feature.figuresFastFromSwitch and KrolBoot.fastConvo) or (krol.feature.figuresFastFromForced and cheat.forced)
            local minutes = math.floor(flow.minutes)
            line(string.format(pattern("day_clock", "%02d:%02d:%02d %s"), flow.day, math.floor(minutes / 60), minutes % 60,
                               fast and piece("figures", "fast_convo", " +") or ""))
        else
        line(sceneLine)
        line(string.format(pattern("clock_and_rate", "%02d:%02d:%02d %.1f"), math.floor(ran / 3600000), math.floor(ran / 60000) % 60, math.floor(ran / 1000) % 60, cheat.rate))
        line(string.format(pattern("pair", "%d %d"), math.floor(x), math.floor(y)))
        -- (Where the pointer is in the view. Games 19 and 20 and the Dossier games: the pointer's place less the left
        -- and top of the viewport's `location` as the boot script gave it, cut toward zero. The plain shift below is
        -- reached by no packaged game: every other engine with this prelude takes the four lines above.)
        local sx, sy = 0, 0
        if krol.feature.figuresViewportShift then
            local vl = (KrolBoot.viewportConfig or {}).location
            if isValue(vl) then sx, sy = vl.left or 0, vl.top or 0 end
        else
            local shift = mainStream.themeSummary and mainStream.themeSummary.transform
            if getmetatable(shift) == Matrix and type(shift[4]) == "table" then sx, sy = tonumber(shift[4][1]) or 0, tonumber(shift[4][2]) or 0 end
        end
        local minutes = math.floor(flow.minutes)
        line(string.format(pattern("clock_and_frames", "%02d:%02d:%02d %d %d %s"), flow.day, math.floor(minutes / 60), minutes % 60, cut(x - sx), cut(y - sy), ""))
        end
        if cheat.figMovies then
            local place = string.lower(tostring(mainStream.themeSummary and mainStream.themeSummary.env or ""))
            local function movie(name, frame, held)
                local text = tostring(name) .. piece("figures", "frame", " ") .. tostring(math.floor(frame or 0))
                if held then text = text .. piece("figures", "paused", "") end
                if string.lower(string.sub(tostring(name), 1, 3)) ~= place then text = text .. piece("figures", "out_of_place", "") end
                line(text)
            end
            for k = 1, #streams do
                local list = streams[k].records
                for i = 1, #list do
                    local r = krol.backing(list[i])
                    if r.kind == "Movie" and r.movieId and not r.done then
                        movie(r.movie, (r.at or 0) / math.max(tonumber(r.frameMs) or 1, 1), r.paused)
                    elseif r.kind == "Summary" and r.bgMovie then
                        movie(r.bg, r.bgFrame, r.paused)
                    end
                end
            end
        end
        if cheat.figSounds then
            local numbers = {}
            for number in pairs(soundNow) do numbers[#numbers + 1] = number end
            table.sort(numbers)
            for _, number in ipairs(numbers) do
                local s = soundNow[number]
                if krol.sound_playing(number) then
                    line(string.format(pattern("sound", "%s %s %d"), tostring(channelNames[number] or number), tostring(s.name), math.floor(s.volume * 100 + 0.5)))
                end
            end
        end
    end

    -- The keys, by the numbers Windows gives them: 16 Shift, 17 Ctrl, 9 Tab, 27 Esc, the letters by their
    -- capitals' numbers, 112 and on the function keys, 192 the key left of 1.
    function cheat.keys(list)
        for i = 1, #list do
            local code, down = math.abs(list[i]), list[i] > 0
            if code == 16 then cheat.shift = down
            elseif code == 17 then cheat.ctrl = down
            elseif not down then  -- (nothing else acts on a key's letting go)
            elseif code == 27 then
                if cheat.open then shut() end
            elseif code == 9 then
                if cheat.shift and cheat.ctrl then cheat.mode = not cheat.mode end
            -- (The first Dossier game: M and S need only the figures, whether or not the dialog is up; C, D, F, V, W
            -- and the console key need a game loaded and the dialog down. Games 22 to 25 and 01R: M and S need the
            -- figures and the scene side not paused, which the dialog's modal panel pauses.)
            elseif code == 77 and (krol.feature.cheatFigureKeysAlways or not (cheat.open or (KrolBoot.cheatKeysFirst and KrolBoot.sceneOrRootPaused()))) then
                if cheat.fig then cheat.figMovies = not cheat.figMovies end
            elseif code == 83 and (krol.feature.cheatFigureKeysAlways or not (cheat.open or (KrolBoot.cheatKeysFirst and KrolBoot.sceneOrRootPaused()))) then
                if cheat.fig then cheat.figSounds = not cheat.figSounds end
            -- (While the dialog is up its text box has the letters. Games 22 to 25 and 01R and the first Dossier game:
            -- a key going down reaches the cheat keys even while the dialog's text box takes it (games 22 to 25 and 01R
            -- tell the cheat keys first; the first Dossier game's window passes a key going down on after the interface
            -- has taken it); the letters do nothing then (games 22 to 25 and 01R: the scene side is paused; the first
            -- Dossier game: no game state for them), but F2 and F10 act in the cheat mode.)
            elseif cheat.open and not ((KrolBoot.cheatKeysFirst or krol.feature.cheatKeysPassDialog) and (code == 113 or code == 121)) then
            elseif not cheat.mode then
            elseif krol.feature.cheatKeysNeedGame and not KrolBoot.gameLoaded and (code == 67 or code == 68 or code == 70 or code == 86
                    or code == 87 or code == 192 or code == 96 or code == 126) then
            -- (Games 19 and 20: C, D, F and V need a game loaded or begun (the game state the loading of a game sets,
            -- left while the cheat dialog is up); game 20's also need its scene side not paused
            -- (`KrolBoot.rootPaused`). Neither has W or the console key.)
            elseif krol.feature.cheatNoWatchOrConsole and (code == 87 or code == 192 or code == 96 or code == 126) then
            elseif krol.feature.cheatKeysNeedLoaded and (not KrolBoot.gameLoaded or (krol.feature.cheatKeysNeedRootRunning and KrolBoot.rootPaused))
                    and (code == 67 or code == 68 or code == 70 or code == 86) then
            -- (Games 22 to 25 and 01R, and games 21 and D02, whose key handling is exactly theirs: C, D, F, V, W, the
            -- console key and L need the scene side not paused and a game being played; P and Backspace need the scene
            -- side not paused, and act on nothing here (the picture of the screen is not saved; no console's lines are
            -- kept).)
            elseif KrolBoot.cheatKeysFirst and (KrolBoot.sceneOrRootPaused() or not KrolBoot.gameLoaded) and (code == 67 or code == 68
                    or code == 70 or code == 86 or code == 87 or code == 192 or code == 96 or code == 126 or code == 76) then
            elseif KrolBoot.cheatKeysFirst and code == 76 then
                -- (L loads the cheat dialog's own saved game, unless the main stream is at its first scene.)
                local at = string.lower(tostring(mainStream.scene or ""))
                if at ~= "s0" and at ~= "0" then
                    Message:Send("setText", "Engine_Loader", nil, saveName, false)
                    Message:Send("setValue", "Engine_Loader", 0)
                end
            elseif code == 67 then open()
            elseif code == 68 then cheat.fig = not cheat.fig
            -- (Games 20 and 21: F flips Fast Convo, with a game being played. A further test the original makes first
            -- is left out.)
            elseif code == 70 and krol.feature.cheatKeyFlipsFastConvo then
                if KrolBoot.gameLoaded then KrolBoot.fastConvo = not KrolBoot.fastConvo end
            elseif code == 70 then
                cheat.forced = not cheat.forced
                if cheat.forced then cheat.fig = true end
            elseif code == 86 then cheat.switchV = not cheat.switchV
            elseif code == 113 then cheat.switchF2 = not cheat.switchF2
            elseif code == 87 then
                cheat.watch = not cheat.watch
                Message:Send(cheat.watch and "show" or "hide", "WatchDialog")
            elseif code == 192 or code == 96 or code == 126 then
                cheat.console = not cheat.console
                Message:Send(cheat.console and "show" or "hide", "ConsoleDialog")
            elseif code == 121 then krol.quit()
            end
        end
    end
end

