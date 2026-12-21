-- Part of the Krolmeister Project (2019-2026).
-- ── conversations (games 19, 20 and 21) ───────────────────────────────────
-- A conversation is one record, `AR:VideoConvo` (a line played from its talking sheet, `xsheet`) or `AR:SoundConvo`
-- (lines played from `sounds`, one after another), with replies: `ConvoResponse:New{sounds, onFinished, active}` given
-- in its `responses` or added by its reply files (`responseFiles`) through `Convo:Add`, and a `default` place taken
-- when there are none. Its first frame shows the conversation box (unless another conversation runs), begins the line
-- on the conversation's channel, runs the reply files (each anew, `Convo` set only meanwhile), drops the replies whose
-- `active` says no, fills the box's caption with the lines' texts joined by "<n>" and makes a reply control in the box
-- for each reply left, named after its sound and given its text, shown at once. The player's choice comes as "setValue"
-- to "Engine_Convo", the reply's place among them counted from 0. Once the line has ended (a talking sheet held on its
-- last frame until a reply is chosen), the reply chosen is played on the reply channel and the other replies are
-- disabled; then both channels are stopped, the chosen reply's place (or the default) is woken and taken at once, and
-- the record is done (its OnDone). The reply controls are destroyed when the record goes with its scene. The errors are
-- the game's words, from the package (a package without them: this project's words). The line plays on the very
-- channel the scripts name `SoundChannel.NPCVoice` and the reply on `SoundChannel.PlayerVoice`'s (the original's 24 and
-- 25), as voices, at 0.85 (the original's 85), so that a script's sound there and the conversation's stop each other.
-- With more than one conversation running, the last begun takes the choice. A talking sheet that cannot be opened and a
-- choice out of range end the game with its words and title. (The archive's reason for the sheet is left.)
if krol.feature.convoMakers then
do
    local lineChannel, replyChannel = SoundChannel.NPCVoice.number, SoundChannel.PlayerVoice.number
    krol.sound_kind(lineChannel, 0)
    krol.sound_kind(replyChannel, 0)
    -- (Games 20 and 21: the switch the game shows as " Fast Convo" on its makers' line, off as the game ships; the F
    -- key flips it in cheat mode (see `cheat.keys`). A click while it is on, not taken from the scene, cuts the line or
    -- the reply short.)
    KrolBoot.fastConvo = false
    local fastKind = krol.feature.fastConvoSwitch
    local Reply = {}
    KrolBoot.convoReplyMeta = Reply
    local running = { scenes = {}, count = 0 }
    local listeners = {}
    local function said(name, standIn, field)
        local words = krol.program_text("convo-errors", name)
        if words == nil or words == "" then words = standIn end
        if field ~= nil then words = string.gsub(words, "%%s", (string.gsub(tostring(field), "%%", "%%%%")), 1) end
        return words
    end
    local function isNav(v)
        local r = (type(v) == "userdata" or type(v) == "table") and getmetatable(v) == RecordMeta and krol.backing(v) or nil
        return r ~= nil and r.kind == "NavLogic"
    end
    -- (A place taken by a conversation is made dormant: not active and its own test no longer asked, so the scene never
    -- takes it by itself.)
    local function dormant(v)
        local r = krol.backing(v)
        r.test, r.krolActive = false, false
    end
    -- (The Lua library's own check of the kind, in its own words (Lua 5.1's), as a reply's making raises it: the place
    -- counted as for a method. Games 19, 20 and 21: the conversations' maker checks its entries the same way, at the
    -- stack's last place inside the method, so its place is "#-2" to the method the script called.)
    local function wrongKind(what, v, place, level)
        if place then error(string.format("bad argument %s (%s expected, got %s)", place, what, type(v)), level or 3) end
        error(string.format("bad argument (%s expected, got %s)", what, type(v)), level or 3)
    end
    local function endWith(name, standIn, ...)
        local words = krol.program_text("convo-errors", name)
        if words == nil or words == "" then words = standIn end
        local title = krol.program_text("convo-errors", "no_sheet_title")
        krol.end_program(string.format(words, ...), title or "")
    end
    -- (One draw from the generator `math.random` draws on, the remainder by the count picking among them, taken even
    -- for one.)
    local function pick(values) return values[krol.rand() % #values + 1] end

    ConvoResponse = {}
    function ConvoResponse:New(t)
        if type(t) ~= "table" then error(said("not_table", "a reply is made from a table"), 2) end
        local reply = setmetatable({ answer = true, known = true }, Reply)
        local s = t.sounds
        if type(s) == "string" or type(s) == "number" then
            reply.sound = tostring(s)
        elseif type(s) == "table" then
            local values = {}
            for _, v in pairs(s) do values[#values + 1] = v end
            if #values == 0 then error(said("sounds_empty", "a reply's sounds are empty"), 2) end
            reply.sound = tostring(pick(values))
        else
            error(said("sounds_kind", "a reply's sounds are a name or a table"), 2)
        end
        local f = t.onFinished
        if type(f) == "table" and getmetatable(f) ~= RecordMeta then
            local values = {}
            for _, v in pairs(f) do
                if not isNav(v) then wrongKind(KrolBoot.typeName("nav_logic", "NavLogic"), v, "#-2 to 'New'") end
                dormant(v)
                values[#values + 1] = v
            end
            if #values == 0 then error(said("on_finished_empty", "a reply's places are empty"), 2) end
            reply.nav = pick(values)
        else
            if not isNav(f) then wrongKind(KrolBoot.typeName("nav_logic", "NavLogic"), f, "#-2 to 'New'") end
            dormant(f)
            reply.nav = f
        end
        if t.active ~= nil then
            if type(t.active) ~= "function" then error(said("active_kind", "a reply's active is a function"), 2) end
            reply.test, reply.known = t.active, false
        end
        return reply
    end
    -- (Asked once, with nothing given it, its first answer only; an error is logged and read as no.)
    local function replyActive(reply)
        if not reply.known then
            local ok, v = pcall(reply.test)
            if not ok then
                krol.log(said("active_error", "a reply's active stopped: %s", v))
                v = false
            end
            reply.answer, reply.known = v and true or false, true
        end
        return reply.answer
    end

    -- (The `Convo` of the reply files: present only while one runs.)
    local function adder(r)
        local c = {}
        function c.Add(self, reply)
            if self ~= c then error(string.format("bad argument #1 to 'Add' (%s expected)", KrolBoot.typeName("convo_object", "Convo")), 2) end
            if getmetatable(reply) ~= Reply then
                error(string.format("bad argument #1 to 'Add' (%s expected, got %s)", KrolBoot.typeName("convo_response", "ConvoResponse"),
                                    type(reply)), 2)
            end
            r.convoReplies[#r.convoReplies + 1] = reply
        end
        return c
    end

    local function maker(isVideo)
        return function(self, t)
            if type(t) == "table" then t.isVideo = isVideo end
            local u = AR.Convo(self, t)
            local r = krol.backing(u)
            r.convoReplies, r.convoFiles, r.convoLines = {}, {}, {}
            if type(t) ~= "table" then return u end
            local place = isVideo and "#-2 to 'VideoConvo'" or "#-2 to 'SoundConvo'"
            local function strings(field, v, into)
                if type(v) == "string" then into[#into + 1] = v
                elseif type(v) == "table" then
                    for _, x in pairs(v) do
                        if type(x) ~= "string" then wrongKind("string", x, place, 4) end
                        into[#into + 1] = x
                    end
                elseif v ~= nil then error(said("field_table_or_string", "", field), 3) end
            end
            if t.responses ~= nil then
                if type(t.responses) ~= "table" then error(said("field_table", "", "responses"), 2) end
                for _, reply in pairs(t.responses) do
                    if getmetatable(reply) ~= Reply then wrongKind(KrolBoot.typeName("convo_response", "ConvoResponse"), reply, place) end
                    r.convoReplies[#r.convoReplies + 1] = reply
                end
            end
            if isVideo then
                if type(t.xsheet) ~= "string" then error(said("field_string", "", "xsheet"), 2) end
                local line = t.xsheet
                -- (Games 20 and 21: the line's name, for its sound and its text, is the sheet's upper-cased with "_XS"
                -- made "_SFX"; the sheet is opened by the name made back.)
                if krol.feature.convoLinesNamedSfx then line = string.gsub(string.upper(line), "_XS", "_SFX") end
                r.convoLines[1] = line
            else
                -- (A sound conversation must name its sounds: a missing one is the wrong kind.)
                if t.sounds == nil then error(said("field_table_or_string", "", "sounds"), 2) end
                strings("sounds", t.sounds, r.convoLines)
            end
            strings("responseFiles", t.responseFiles, r.convoFiles)
            if t.OnDone ~= nil and type(t.OnDone) ~= "function" then error(said("field_function", "", "OnDone"), 2) end
            if t.default ~= nil then
                if not isNav(t.default) then wrongKind(KrolBoot.typeName("nav_logic", "NavLogic"), t.default, place) end
                dormant(t.default)
                r.convoDefault = t.default
            end
            r.convoState = 0
            r.convoAt = 1
            return u
        end
    end
    AR.VideoConvo = maker(true)
    AR.SoundConvo = maker(false)
    AR.Convo = function(self, config) return record("Convo", config) end

    local function silence(name) return string.lower(tostring(name)) == "silence" end
    local function textOf(name, missingName)
        local text = Autotext[name]
        if type(text) == "string" then return text end
        return said(missingName, "") .. tostring(name)
    end
    local function openLine(r)
        local name = r.convoLines[1]
        if r.isVideo and name ~= nil and not r.sheet then
            local keep = r.xsheet
            r.xsheet = krol.feature.convoLinesNamedSfx and (string.gsub(name, "_SFX", "_XS")) or name
            KrolBoot.loadSheet(r)
            local opened = r.xsheet
            r.xsheet = keep
            -- (A talking sheet that cannot be opened ends the game with no box, as game 19 does; every released
            -- sheet is present, so only altered data comes here; 20 and 21 as 19.)
            if not r.sheet then
                krol.log("could not open the talking sheet " .. tostring(opened))
                krol.end_program("", "")
            end
            r.convoMs = 0
        end
    end
    local function runOnce(u, r)
        r.convoBegun = true
        r.convoScene = Scene.name
        if running.scenes[r.convoScene] then
            r.OnDone = nil
            r.done = true
            return false
        end
        if running.count == 0 then Message:Send("show", "ConvoDialog") end
        krol.log("a conversation begins: " .. tostring(r.convoLines[1]))
        openLine(r)
        running.scenes[r.convoScene] = true
        running.count = running.count + 1
        r.convoStarted = true
        for _, name in ipairs(r.convoFiles) do
            rawset(_G, "Convo", adder(r))
            local ok, why = pcall(krol.include, name, "", sceneGlobals)
            rawset(_G, "Convo", nil)
            if not ok then note("a conversation's reply file stopped: " .. tostring(why))
            elseif not why then krol.log("no reply file named " .. tostring(name)) end
        end
        local left = {}
        for _, reply in ipairs(r.convoReplies) do
            if replyActive(reply) then left[#left + 1] = reply end
        end
        r.convoReplies = left
        if #left == 0 and r.convoDefault == nil then
            local message = krol.program_text("convo-errors", "no_responses")
            local title = krol.program_text("convo-errors", "no_responses_title")
            krol.end_program((message or "") .. table.concat(r.convoLines, ", "), title or "")
            r.done = true
            return false
        end
        local texts = {}
        for _, name in ipairs(r.convoLines) do texts[#texts + 1] = textOf(name, "missing_text") end
        Message:Send("setText", "ConvoCCText", 0, table.concat(texts, "<n>"), false)
        for _, reply in ipairs(left) do
            UI:CreateObject("ConvoDialog", reply.sound, "ConvoResponse")
            Message:Send("setText", reply.sound, 0, textOf(reply.sound, "missing_convo_text"), false)
        end
        listeners[#listeners + 1] = r
        local bg = widgets["convodialog"]
        if bg and bg.panel then layPanel(bg.panel) end
        return true
    end
    -- (The choice: the reply at that place, from 0; past the end, the game's report.)
    function KrolBoot.convoChoose(verb, value)
        if verb ~= "setValue" then return false end
        local r = listeners[#listeners]
        if not r then return false end
        local v = tonumber(value) or -1
        local n = v >= 0 and math.floor(v) or math.ceil(v)
        local reply = n >= 0 and r.convoReplies[n + 1] or nil
        if not reply then
            endWith("invalid_choice", "a reply out of range was chosen")
            return true
        end
        r.convoChosen = reply
        return true
    end
    function KrolBoot.convoListening() return #listeners > 0 end
    local function lineEnded(r)
        local chosen = r.convoChosen ~= nil
        if fastKind and ((KrolBoot.fastConvo and chosen) or (r.convoClick and r.convoDefault ~= nil and #r.convoReplies == 0)) then
            r.convoClick = nil
            krol.sound_stop(lineChannel)
            return true
        end
        local waits = #r.convoReplies > 0 and not chosen
        if r.isVideo then
            if r.sheet and (tonumber(r.frame) or 0) < (r.lastFrame or 0) then return false end
            return not waits
        end
        if krol.sound_playing(lineChannel) then return false end
        if r.convoAt < #r.convoLines then return true end
        return not waits
    end
    local function finish(u, r)
        krol.sound_stop(lineChannel)
        krol.sound_stop(replyChannel)
        local nav = r.convoChosen and r.convoChosen.nav or (r.convoChosen == nil and r.convoDefault) or nil
        if nav then
            local nr = krol.backing(nav)
            nr.test, nr.krolActive, nr.tested = true, true, true
            work.NavLogic(nav, nr, 0)
        end
        r.convoState = 7
        Methods.Done(u)
    end
    function work.Convo(u, r, dt)
        if not r.krolActive or r.done then return end
        if fastKind and KrolBoot.fastConvo then
            local _, _, clicked = scenePointer()
            if clicked and not swallowed then r.convoClick = true end
        end
        if not r.convoBegun and not runOnce(u, r) then return end
        if r.isVideo and r.sheet then
            -- (The sheet's frame: the time since the line began over a frame's time while the line plays, else the next
            -- frame each frame; held at its last.)
            local step = 1000 / r.sheet.fps
            if krol.sound_playing(lineChannel) then
                r.convoMs = (r.convoMs or 0) + dt
                r.frame = math.floor(r.convoMs / step)
            elseif r.convoState ~= 0 and r.convoState ~= 1 then
                r.frame = (tonumber(r.frame) or 0) + 1
            end
            r.frame = math.min(r.frame or 0, r.lastFrame or 0)
            r.shownFrame = r.frame
            if r.freeMs then r.freeMs = r.freeMs + dt end
        end
        local state = r.convoState
        if state == 0 then
            local name = r.convoLines[r.convoAt]
            if name == nil or silence(name) then
                r.convoState = 3
            else
                if not krol.sound_play(lineChannel, name, false, 0.85) then krol.log("no sound named " .. tostring(name)) end
                r.convoState = 1
            end
        elseif state == 1 then
            -- (A line whose sound is missing waits here, as in the original.)
            if krol.sound_playing(lineChannel) then
                r.convoMs = 0
                if r.isVideo then r.frame, r.freeMs = 0, 0 end
                r.convoState = 3
            end
        elseif state == 3 then
            if lineEnded(r) then
                if not r.isVideo and r.convoAt < #r.convoLines then
                    r.convoAt = r.convoAt + 1
                    r.convoState = 0
                else
                    r.convoState = 2
                end
            end
        elseif state == 2 then
            if not krol.sound_playing(lineChannel) then r.convoState = 4 end
        elseif state == 4 then
            local chosen = r.convoChosen
            if chosen == nil then return finish(u, r) end
            krol.log("a conversation's reply plays: " .. tostring(chosen.sound))
            for _, reply in ipairs(r.convoReplies) do
                if reply ~= chosen then Message:Send("disable", reply.sound) end
            end
            if silence(chosen.sound) then
                r.convoState = 6
            else
                if not krol.sound_play(replyChannel, chosen.sound, false, 0.85) then krol.log("no sound named " .. tostring(chosen.sound)) end
                r.convoState = 5
            end
        elseif state == 5 then
            if krol.sound_playing(replyChannel) then
                r.convoClick = nil
                r.convoState = 6
            end
        elseif state == 6 then
            if not krol.sound_playing(replyChannel) or (fastKind and r.convoClick) then
                r.convoClick = nil
                finish(u, r)
            end
        end
    end
    function draw.Convo(r)
        if r.isVideo then draw.Xsheet(r) end
    end
    -- (The record gone with its scene: if it had begun, its scene leaves the running set, and with none left running
    -- the listening ends and the box is hidden; every reply still held has its control destroyed by its name, begun or
    -- not.)
    function KrolBoot.convoGone(r)
        if r.convoStarted then
            r.convoStarted = nil
            if running.scenes[r.convoScene] then
                running.scenes[r.convoScene] = nil
                running.count = running.count - 1
            end
            if running.count == 0 then
                -- (The original holds one listener by the name, the last begun; it is let go only when none is left.)
                for i = #listeners, 1, -1 do table.remove(listeners, i) end
                Message:Send("hide", "ConvoDialog")
            end
        end
        for _, reply in ipairs(r.convoReplies or {}) do UI:DestroyObject(reply.sound) end
        r.convoReplies = {}
    end
end
end

