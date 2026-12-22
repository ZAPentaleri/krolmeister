-- Part of the Krolmeister Project (2019-2026).
-- ── messages to the interface ─────────────────────────────────────────────
-- (A verb is known whatever its capitals: the later games' scripts send both "hide" and "Hide", "setText" and
-- "SetText", to the same things, and both must have worked.)
local verbSpelling = {}
-- (Every verb the interface knows, in game 22's interface, found whatever its capitals.)
for _, v in ipairs({ "disable", "enable", "getText", "getValue", "hide", "setImage", "setLocation", "setText", "setValue",
                     "show", "toggleHidden", "beginFlash", "endFlash", "collapse", "none", "expand", "toggleCollapsed",
                     "toggleDisabled", "addText", "showItem", "hideItem", "cycleFocus" }) do
    verbSpelling[string.lower(v)] = v
end
-- (The verbs each game's interface does not know though game 22's does: games 19, 20 and 21 and the Dossier games have
-- no beginFlash, endFlash or cycleFocus, and game 19 no setLocation either.)
KrolBoot.verbsLacking = {}
if krol.feature.noFlashOrFocusVerbs then
    for _, v in ipairs({ "beginflash", "endflash", "cyclefocus" }) do KrolBoot.verbsLacking[v] = true end
    if krol.feature.noSetLocationVerb then KrolBoot.verbsLacking.setlocation = true end
end
-- (The message table a record's ReceiveMessage is given, with its victim, sender and cause: see `Message:Send`.)
-- (Games 19 to 25, 01R and both Dossier games: as a stream begins a scene, the scene puts itself among the engine's
-- named takers under its own name (the same table the engine's own names and the records' messaging names are kept in,
-- so one of those of the same name keeps it), and takes itself out as it is left. A message whose victim is a running
-- scene's name goes to that scene and not on to the interface: its own `Scene.ReceiveMessage` is called with the
-- message table, as a record's is, and its answer, a yes or no, is the sender's; a scene without one answers no, and so
-- does one whose taking stops (the original logs "Error during Scene ReceiveMessage"). The original calls it in the
-- scene's own state; here the scene is made the one being worked for the call.)
function KrolBoot.sceneTakes(verb, name, a, b, sender)
    local st
    for k = 1, #streams do
        local s = streams[k].scene
        if s and s ~= "" and (krol.feature.takerNamesExactCase and s == tostring(name)
                              or not krol.feature.takerNamesExactCase and string.lower(s) == string.lower(tostring(name))) then
            st = streams[k]
            break
        end
    end
    if not st then return false end
    local f = st.receiveMessage
    if type(f) ~= "function" then return true, false end
    local told = { action = verb, text = b, value = a, name = name, victim = name, sender = sender, cause = "engineCommand" }
    if told.value == nil then told.value = 0 end
    if told.text == nil then told.text = "" end
    local was = { Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame, records, sceneGlobals }
    Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = st.time, st.scene, st.name, st.elapsed or 0, st.frame or 0
    records, sceneGlobals = st.records, st.globals
    local ok, answer = pcall(f, told)
    Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = was[1], was[2], was[3], was[4], was[5]
    records, sceneGlobals = was[6], was[7]
    if not ok then note("a scene's taking of a message stopped: " .. tostring(answer)) end
    return true, (ok and answer) and true or false
end
-- (Where the loader's name is looked up in the text table: see `Message:Send`.)
function Message:Send(verb, name, a, b, c)
    if type(verb) == "string" then verb = verbSpelling[string.lower(verb)] or verb end
    -- (Games 22 to 25 and 01R, and games 19, 20 and 21 and the Dossier games: a verb the interface does not know is an
    -- error, in the game's words (packager rule "message-errors").)
    local lower = string.lower(tostring(verb))
    if krol.feature.unknownVerbIsError
        and (not verbSpelling[lower] or KrolBoot.verbsLacking[lower]) then
        local w = krol.program_text("message-errors", "action_type")
        if w ~= nil and w ~= "" then error(string.format(w, tostring(verb)), 2) end
        error("no message is called " .. tostring(verb), 2)
    end
    -- (The first Dossier game: the sender is the name of the scene the sending script's Message belongs to (each scene
    -- has its own: see `enterStream`); the interface's is the control whose event is being handled, and with none the
    -- sending is a script error. The engine's own sending here names none. Games 19 to 25, 01R and the second Dossier
    -- game make the same message table the same way: the sender is given there too; the script error for an
    -- interface send outside a control's event stays the first Dossier game's here, not yet followed in the others.)
    local messageSender = ""
    if krol.feature.messageTableToTakers then
        local scene =type(self) == "table" and rawget(self, "krolScene") or nil
        if scene then messageSender = scene
        elseif cheat.sender then messageSender = cheat.sender
        -- (Game D01, the next branch: a script's call, not ours.)
        elseif krol.feature.interfaceSendNeedsControl and string.sub(tostring((debug.getinfo(2, "S") or {}).source), 1, 1) ~= "=" then
            -- (In the game's words, packager rule "message-errors"; this project's own where a package lacks it.)
            local w = krol.program_text("message-errors", "not_control")
            if w ~= nil and w ~= "" then error(w, 2) end
            error("a message from the interface's side with no control's event being handled", 2)
        end
    end
    -- (Games 22 to 25 and 01R: the game's settings answer "getValue" not by what the call returns but by sending
    -- "setValue" back to the sender, the control whose event is being handled (its "load" among them): a volume as its
    -- figure, the captions as 1 or 0, the window mode, text size and matte as 1 if the figure asked about is the one
    -- chosen, else 0. "Engine_Sound" does not answer.)
    if krol.feature.settingsAnswerBySetValue and verb == "getValue" then
        local lower = string.lower(tostring(name))
        local v, asked = nil, true
        if volumeKinds[lower] then v = volume(lower, verb, a, b)
        elseif name == "Engine_Font" then v = textSize(verb, a)
        elseif name == "Engine_ClosedCaption" then v = KrolBoot.closedCaption(verb, a)
        elseif name == "Engine_Matte" then v = KrolBoot.matte(verb, a)
        elseif name == "Engine_GameWindow" then v = (krol.window_mode and krol.window_mode() or 0) == (tonumber(a) or 0)
        else asked = false end
        if asked then
            if v == true then v = 1 elseif type(v) ~= "number" then v = 0 end
            if cheat.sender then Message:Send("setValue", cheat.sender, v) end
            return true
        end
    end
    if cheat.receivers[name] then return cheat.receivers[name](verb, a, b) end
    -- (Games 19 to 25, 01R and both Dossier games: a message's text is a name in the game's text table unless a last
    -- value no is given, and its text is what is sent; a non-empty name the table lacks is an error, in the game's
    -- words (packager rule "message-errors"). Built here for the loader, whose name is the saved game's: a second
    -- chance is loaded by its text, as Save:Game saved it. The first Dossier game's scripts send every loader name
    -- with the last value no. The other receivers look their texts up as they show them.)
    if name == "Engine_Loader" and verb == "setText" and c ~= false and type(b) == "string" and krol.feature.loaderNameIsTextName then
        local text = Autotext[b]
        if text ~= nil then
            b = tostring(text)
        elseif b ~= "" then
            local w = krol.program_text("message-errors", "autotext")
            error(string.format((w ~= nil and w ~= "") and w or "no text is named %s", b), 2)
        end
    end
    if name == "Engine_Loader" then return loader(verb, a, b) end
    if volumeKinds[string.lower(tostring(name))] then return volume(string.lower(tostring(name)), verb, a, b) end
    if krol.feature.textSizeSetting and name == "Engine_Font" then return textSize(verb, a) end
    -- (Games 19 to 25, 01R and the second Dossier game: games 22 to 25 and 01R's setting, shown or hidden and kept the
    -- same way; its answer to "getValue", sent
    -- back to the asking control as a setting, is that control's answer to "load" here, as for its volumes.)
    if krol.feature.captionSetting and name == "Engine_ClosedCaption" then return KrolBoot.closedCaption(verb, a) end
    if krol.feature.matteSetting and name == "Engine_Matte" then return KrolBoot.matte(verb, a) end
    -- (How the game's window is shown: there is one way here, the first, and nothing to change.)
    if name == "Engine_GameWindow" then
        -- (To hide the game's window is to leave the game: the quit menu's "yes" sends just that. Games 22 to 25 and
        -- 01R ask first.)
        if verb == "hide" then
            if krol.feature.quitAsksFirst then KrolBoot.quitAskingFirst(a)
            elseif krol.feature.quitOffersSave then KrolBoot.quitOfferingSave(a)
            else krol.quit() end
        end
        -- (Games 22 to 25 and 01R: "disable" pauses the whole scene side (the clock, the scenes' time, their
        -- records and the pointer's telling) and "enable" lets it go on; the scripts' modal dialog does so whenever it
        -- shows. A load or a new game lets it go on too.)
        if krol.feature.gameWindowPausesScene and (verb == "disable" or verb == "enable") then KrolBoot.scenePaused = verb == "disable" end
        -- (The first Dossier game: the same two hold the scene side's pointer and clock; its quit dialog's modal panel
        -- sends them as it shows and hides.)
        if krol.feature.gameWindowHoldsPointerAndClock and (verb == "disable" or verb == "enable") then KrolBoot.sceneHeld = verb == "disable" end
        -- (Games 20 and 21 and the second Dossier game: "disable" pauses the root handler and "enable" lets it go. In
        -- 21 and D02 that is the same pause of the scene side as in games 22 to 25 and 01R, the same call on the same
        -- object, and their frame step is the same too, so it holds the scene side as theirs does. Game 20's frame step
        -- leaves out, while it is paused, the streams' step, the clock and the scene's pointer step, and its passes of
        -- the keys going down to the records test it. Its pause outlasts a load and a new game. (The clock and the
        -- pointer: see `krol_tick`.)
        if krol.feature.gameWindowPausesRoot and (verb == "disable" or verb == "enable") then
            KrolBoot.rootPaused = verb == "disable"
            KrolBoot.scenePaused = KrolBoot.rootPaused
        end
        -- (Its mode, as the options choose it: asked with a mode's number whether it is the one, told a number to
        -- change to it. The platform carries the change out where it has such modes: see LuaGame::windowMode.)
        if verb == "getValue" then return (krol.window_mode and krol.window_mode() or 0) == (tonumber(a) or 0) end
        if verb == "setValue" and tonumber(a) and krol.window_mode_choose then krol.window_mode_choose(math.floor(tonumber(a))) end
        return true
    end
    if name == "Engine_Saver" then return saver(verb, a, b) end
    if krol.feature.engineQuestions and (name == "Engine_ExitQuery" or name == "Engine_SaveQuery" or name == "Engine_SaveOverwrite") then
        return KrolBoot.engineQuestion(name, verb)
    end
    if name == "Engine_Journal" and KrolBoot.journalMessage then return KrolBoot.journalMessage(verb, a, b) end
    if name == "Engine_Tasklist" then
        -- (Games 21 to 25, 01R and the first Dossier game: "hide" takes the task line's caption away if it is still
        -- the one shown; the line plays on.)
        -- (The second Dossier game's task list and journal are games 22 to 25 and 01R's.)
        if krol.feature.taskHideDropsCaption and verb == "hide" then
            if KrolBoot.taskCaption and caption.owner == KrolBoot.taskCaption then Autotext.RemoveCC(Autotext) end
            return true
        end
        if krol.feature.notesMadeAsWritten then return KrolBoot.notes.tasklist(verb, a) end
        if krol.feature.taskListOwnTicks then return KrolBoot.tasklistTicks(verb, a) end
        return true
    end
    -- (An item of the inventory chosen: the inventory's button tells the engine "setText" with the item's name. It is
    -- taken up; with an item in hand, any item chosen puts the one in hand back and takes nothing: games 22 to 25 and
    -- 01R, games 19, 20 and 21 and the Dossier games. See `KrolBoot.itemChosen`.)
    if name == "Engine_Inv" then return KrolBoot.itemChosen(verb, a, b) end
    -- (Games 19, 20 and 21: a running conversation listens as "Engine_Convo"; see `KrolBoot.convoChoose`. With more
    -- than one running, the last begun takes it.)
    if name == "Engine_Convo" and KrolBoot.convoListening and KrolBoot.convoListening() then return KrolBoot.convoChoose(verb, a) end
    -- A record of the scene's may take messages under a name of its own. (Games 22 to 25 and 01R: the name is matched
    -- as written, capitals and all.)
    for k = 1, #streams do
        local list = streams[k].records
        for i = 1, #list do
            local r = krol.backing(list[i])
            local same = r.messagingName ~= nil and (krol.feature.takerNamesExactCase and tostring(r.messagingName) == tostring(name)
                         or not krol.feature.takerNamesExactCase and string.lower(tostring(r.messagingName)) == string.lower(tostring(name)))
            if same and type(r.ReceiveMessage) == "function" then
                local told = { action = verb, text = b, value = a, name = name }
                -- (The first Dossier game: the message names its victim, its sender and its cause, the engine's
                -- command; a value not given is 0 and a text not given empty. Games 19 to 25, 01R and the second
                -- Dossier game the same: game 20's bat caves name their frequencies by the sending scene.)
                if krol.feature.messageTableToTakers then
                    told.victim, told.sender, told.cause = name, messageSender, "engineCommand"
                    if told.value == nil then told.value = 0 end
                    if told.text == nil then told.text = "" end
                end
                local ok, answer = pcall(r.ReceiveMessage, list[i], told)
                if not ok then note("a message's taking stopped: " .. tostring(answer)) end
                -- (The first Dossier game: the sender is given one yes or no, the taker's answer. Games 19 to 25, 01R
                -- and D02 the same.)
                if krol.feature.messageTableToTakers then return (ok and answer) and true or false end
                return ok and answer or nil
            end
        end
    end
    if krol.feature.scenesTakeMessages then
        local took, answer = KrolBoot.sceneTakes(verb, name, a, b, messageSender)
        if took then return answer end
    end
    local w = widgets[string.lower(tostring(name))]
    if not w then
        -- (As the original's interface does: a message is offered to each thing that takes messages in turn,
        -- and if none takes it the sender is simply told no. Nothing is said of it. The first Dossier game: the
        -- scripts are always given one yes or no, so a value or a text asked of nothing is no.)
        -- (Games 22 to 25, 01R and the first Dossier game the same: false, not nothing.)
        if (verb == "getValue" or verb == "getText") and not krol.feature.askOfThingAnswersNo then return nil end
        return false
    end
    if sending > 30 then return nil end
    sending = sending + 1
    local on = w.kind == "Bg" and w.panel or w
    local shown = function() if w.kind == "Bg" then return on.visible end return not on.hidden end
    local show = function(yes) if w.kind == "Bg" then on.visible = yes else on.hidden = not yes end end
    -- (Showing and hiding answer yes, which a script or two counts on; the rest answer nothing unless asked for a
    -- value.)
    local result = (verb == "show" or verb == "hide" or verb == "toggleHidden") and true or nil
    -- (Games 19 to 25, 01R and both Dossier games: a panel taking "enable", "disable", "setText" or "setImage" answers
    -- yes too. The modal dialog of games 19, 20 and 21 disables the panels behind it one by one, stopping at the first
    -- that does not answer yes.)
    if w.kind == "Bg" and krol.feature.messageTableToTakers
       and (verb == "enable" or verb == "disable" or verb == "setText" or verb == "setImage") then
        result = true
    end
    local heard = verb
    if verb == "show" then
        show(true)
    elseif verb == "hide" then
        show(false)
    elseif verb == "toggleHidden" then
        show(not shown())
        heard = shown() and "show" or "hide"
    elseif verb == "enable" then
        on.enabled = true
    elseif verb == "disable" then
        on.enabled = false
    elseif verb == "toggleDisabled" and krol.feature.toggleDisabledTaken then
        -- (A control's own taker, as in the interfaces of games 22 and D01.)
        on.enabled = not on.enabled
    elseif verb == "setImage" and krol.feature.panelImageNamesPointer and w.kind == "Bg" then
        -- (Games 22 to 25, 01R and D01: a panel's picture message names its pointer shape, an empty one giving the
        -- menu's; see `KrolBoot.shapeAt` and `KrolBoot.pointerShape`.)
        w.panel.pointerShape = (b ~= nil and tostring(b) ~= "") and tostring(b) or nil
    elseif verb == "cycleFocus" and krol.feature.cycleFocusTaken then
        result = KrolBoot.cycleFocus(w.panel)
    -- (The interfaces of games 19, 20 and 21 and the two Dossier games have no "cycleFocus" action, and no
    -- script of theirs sends it: it is any unknown action there.)
    elseif w.kind == "ListBox" and cheat.listTold(w, verb, a, b) then
        -- (a list's rows: see "a list box")
    elseif verb == "addText" and w.kind == "EditBox" and KrolBoot.edit and krol.feature.interfaceEditBox then
        -- (The interface's edit box (`krol.feature.interfaceEditBox`): added at the end, nothing chosen.)
        KrolBoot.edit.addText(w, b)
        w.allChosen = nil
    elseif verb == "setText" and krol.feature.readOutWritten and w.kind == "VarStatic" and (tonumber(a) == 1 or tonumber(a) == 2) then
        -- (Games 22 to 25 and 01R's read-out of a value: its first and second texts are the words before and after the
        -- value; see `KrolBoot.varStaticText`.)
        if tonumber(a) == 1 then w.preText = tostring(b or "") else w.postText = tostring(b or "") end
        KrolBoot.varStaticText(w)
    elseif verb == "setValue" and krol.feature.readOutWritten and w.kind == "VarStatic" then
        w.value = tonumber(a) or 0
        KrolBoot.varStaticText(w)
    elseif verb == "setText" then
        -- (which of its texts, the words or their name in the game's table, and whether it is such a name)
        w.text = b
        w.auto = c ~= false
        -- (A text box's whole text is chosen when the message's number is not zero. What is typed next then takes its
        -- place.)
        w.allChosen = w.kind == "EditBox" and (tonumber(a) or 0) ~= 0 or nil
        -- (The interface's edit box: its mark at the end, all chosen only with a number not 0; see `edit`.)
        if w.kind == "EditBox" and KrolBoot.edit and krol.feature.interfaceEditBox then
            KrolBoot.edit.setText(w, b, (tonumber(a) or 0) ~= 0)
        end
        if w.made or w.panel.scrolls then layPanel(w.panel) end
    elseif verb == "setValue" and krol.feature.settingSetSilently and (w.kind == "Slider" or w.kind == "CheckBox" or w.kind == "RadioButton") then
        -- (Games 22 to 25, 01R and D01: a setting given changes the control and tells its script nothing. A slider's
        -- number is cut to a whole one, -1 meaning its own first setting, and kept within its least and most; a
        -- checkbox is checked when the number is not 0; a button of a set is chosen when it is not 0, and the others of
        -- its group let go.)
        local n = tonumber(a) or 0
        if w.kind == "Slider" then
            n = n >= 0 and math.floor(n) or math.ceil(n)
            if n == -1 then n = tonumber(w.c.initialValue) or 0 end
            local low, high = tonumber(w.c.min) or 0, tonumber(w.c.max) or 100
            w.value = math.max(low, math.min(high, n))
        elseif w.kind == "CheckBox" then
            w.value = n ~= 0
        else
            w.value = n ~= 0
            if w.value then
                for _, other in ipairs(w.panel.list) do
                    if other ~= w and other.kind == "RadioButton" and other.c.groupName == w.c.groupName then other.value = false end
                end
            end
        end
    elseif verb == "setValue" then
        w.value = a
        -- (Told to a scrolling panel, as its bar's script does: how far down its contents it shows.)
        if w.kind == "Bg" and w.panel.scrolls and tonumber(a) then
            -- (The shared panel (`krol.feature.scrollInPixelSteps`: games 19 to 25, 01R and both Dossier games): the
            -- figure is in pixels, cut to a whole number and made the nearest whole step of scrollPixels, with no
            -- bound; told by another sender than the bar it names, the panel tells that bar the figure as its place too
            -- (see `KrolBoot.barTell`).)
            local to = tonumber(a)
            if krol.feature.scrollInPixelSteps then
                local p = w.panel
                local step = math.max(1, math.floor(tonumber(p.config.scrollPixels) or 6))
                local whole = to < 0 and math.ceil(to) or math.floor(to)
                local n = whole + math.floor(step / 2)
                n = n < 0 and -math.floor(-n / step) or math.floor(n / step)
                p.scrolled = n * step
                p.barShown = p.scrolled
                local barName = string.lower(tostring(p.config.scrollBarName or ""))
                local bar = widgets[barName]
                if bar and bar.kind == "ScrollBar" and string.lower(tostring(cheat.sender or "")) ~= barName then
                    bar.barAt = whole
                    KrolBoot.barTell(bar, p)
                end
            else
                w.panel.scrolled = math.max(0, math.min(w.panel.most or 0, to))
            end
        end
    elseif verb == "getValue" then
        result = w.value
        -- (The first Dossier game: no thing of the interface answers it, so the sender is told no. Games 22 to 25 and
        -- 01R the same.)
        if krol.feature.askOfThingAnswersNo then result = false end
    elseif verb == "getText" then
        result = w.text
        if krol.feature.askOfThingAnswersNo then result = false end
    elseif verb == "setImage" then
        -- (the part of the picture, then the picture)
        if b ~= nil then
            if w.item then w.foreground = { ovl = b, source = a } else w.overlay = { ovl = b, source = a } end
        end
    elseif verb == "setLocation" then
        if isValue(a) then w.at = a end
    elseif (verb == "beginFlash" or verb == "endFlash") and krol.feature.buttonsFlash then
        -- (Games 22 to 25 and 01R: a button flashes between its normal and its mouse-over looks the number of times
        -- given, cut to a whole one, without end for zero or less; "endFlash" stops it. See `KrolBoot.buttonFade`. In
        -- all five: a button not already flashing is set to start on its mouse-over look; one already
        -- flashing keeps its phase.)
        if (w.flashCount or 0) <= 0 then w.flashLit = true end
        if verb == "beginFlash" then
            local n = tonumber(a) or 0
            n = n >= 0 and math.floor(n) or math.ceil(n)
            w.flashCount = n <= 0 and math.huge or n
        else
            w.flashCount = 0
        end
        w.flashing = (w.flashCount or 0) > 0 or nil
    elseif verb == "beginFlash" or verb == "endFlash" then
        -- (A button drawing the eye: the inventory's in a tutorial, the phone's when a message comes, the
        -- number given then perhaps how many times. Kept and not drawn. No engine that sends through here reaches it:
        -- games 22 to 25 and 01R have their own branch above, and the interfaces of 19 to 21 and the Dossier games know
        -- neither verb.)
        w.flashing = verb == "beginFlash" and (a or true) or nil
    elseif verb == "collapse" then
        -- (A list box's rows are all taken away: see `cheat.listTold`, as in game 22's interface.)
        -- (Sent to the save list as the save and load dialogs come up. What it does is not known; nothing.)
    else
        note("message not built: " .. tostring(verb))
    end
    -- (Games 22 to 25 and 01R: a scrolling panel lays its things out again as one is shown or hidden; its interface
    -- does so as it draws.)
    if krol.feature.scrollPanelRelaysOnShow and w.kind ~= "Bg" and w.panel.scrolls and (verb == "show" or verb == "hide" or verb == "toggleHidden") then
        layPanel(w.panel)
    end
    -- (Every game's interface (all ten kinds): a panel shown has its first thing after its background, its default
    -- control, focused if that can be: in the six of games 19 to 22 and the Dossier games a control proper
    -- (`KrolBoot.focusable`); in that of games 23, 24, 25 and 01R any thing shown and usable, plain texts too.)
    if krol.feature.panelShowFocusesDefault and heard == "show" and w.kind == "Bg" then
        for _, x in ipairs(w.panel.list) do
            if x.kind ~= "Bg" then
                if KrolBoot.focusable(x) or (krol.feature.focusAnyUsableThing and not x.hidden and x.enabled ~= false) then
                    KrolBoot.focusOn(x)
                    x.allChosen = nil
                end
                break
            end
        end
    end
    -- (Games 23, 24, 25 and 01R: a control hidden or made unusable while focused lets the focus go.)
    if krol.feature.focusLeavesUnusable and w.kind ~= "Bg" and w == KrolBoot.focusPressed and (w.hidden or w.enabled == false) then KrolBoot.focusOut() end
    -- The thing is told afterward, so that what it does in answer (some hide themselves again) stands.
    if heard == "show" and w.kind == "Bg" then loadSettings(w.panel) end
    -- (Games 22 to 25, 01R and D01: a control's takers do their work and tell no script;
    -- only a panel tells its own, after the work, of show, hide, enable, disable and setLocation; and every message
    -- taken answers yes. A value or a text asked of a thing is not taken: see above.)
    local readTell = krol.feature.controlTakersTellNoScript
    if heard == "show" or heard == "hide" or verb == "enable" or verb == "disable" or verb == "setLocation" then
        if not readTell or w.kind == "Bg" then tell(w, heard, a, b) end
    end
    if readTell and verb ~= "getValue" and verb ~= "getText" and verb ~= "cycleFocus" then result = true end
    sending = sending - 1
    return result
end

