-- Part of the Krolmeister Project (2019-2026).
-- ── the captions for the modern view (DD-036) ──
-- Every word the game shows is reported in the one form every engine shares (the chunk engine's Engine::captionFacts,
-- docs/modern-ui-interface.md, "Captions"): kind, text, speaker, ink, shown, gated, until, ms, place and action, each
-- the game's own: its caption box's words while its box holds them, its conversation box's line, the replies on offer.
-- - The caption box ("CCText", D01's "CCTextText"; games 26 to 32 the frame's CC handler): sorted by its words first
--   (KrolBoot.captionSortOfWords, as Engine::captionSortOfWords: words wholly between double stars a sound's, "sound";
--   any words outside them said, "spoken"), and where the words tell nothing by the caption's sound: words said when it
--   plays on a channel of the voices, a sound's on another; a script's own caption "spoken" (games 22 to 25 and 01R's
--   ShowCC, the task line's), and in games 26 to 32 a script's own line on the handler a "note" (whatever its words).
--   Gated by the game's captions setting where its options have one (the caption box's show and hide; games 26 to 32's
--   options have none). Up while its sound plays ("sound", taken down as it ends: ms 0), else "kept".
-- - The conversation's line ("ConvoCCText"; games 26 to 32 the conversation handler's): "conversation", or "phone"
--   while the game's phone is up; not gated (the setting shows and hides the caption box only); "kept".
-- - The replies: "reply", each with its place in the order as its action (choose), "pick".
-- - place: "strip" (a caption box along the lower strip), "top" (one along the screen's top), "frame" (the frame's
--   caption line, games 26 to 32), "conversation" (the conversation's box); speaker "" (no script game writes a name
--   apart from the words: nothing in those games has a speaker's field). (The
--   kinds' sorting is the modern view's.)
-- A caption's sort by its words alone, as the chunk engines' Engine::captionSortOfWords: 1 a sound's (every letter
-- between a pair of double stars), 0 words said (a letter outside them), -1 neither (no letters). The game's own marks
-- (<...>) are passed over.
function KrolBoot.captionSortOfWords(text)
    if type(text) ~= "string" then return -1 end
    local inside, starred, i, n = false, false, 1, #text
    while i <= n do
        local c = string.sub(text, i, i)
        if c == "<" then
            local close = string.find(text, ">", i, true)
            if not close then break end
            i = close
        elseif c == "*" and string.sub(text, i + 1, i + 1) == "*" then
            inside = not inside
            i = i + 1
        elseif string.find(c, "^%w") then
            if not inside then return 0 end
            starred = true
        end
        i = i + 1
    end
    return starred and 1 or -1
end
function KrolBoot.captions()
    local out = {}
    local function add(kind, text, inkText, gated, untilWhat, ms, place, action)
        if text == nil or text == "" then return end
        out[#out + 1] = string.format('{"kind":%s,"text":%s,"speaker":"","ink":%s,"shown":true,"gated":%s,"until":%s,"ms":%d,"place":%s,"action":%d}',
                                      q(kind), q(text), inkText or '""', tostring(gated == true), q(untilWhat), ms or -1, q(place), action or -1)
    end
    -- (Whose caption shows: a sound record's, by its channel's kind; else a script's. Its words decide first, but for a
    -- note.)
    local function ownerKind(r, none, text)
        local byWords = KrolBoot.captionSortOfWords(text)
        local function sorted(kind)
            if kind == "note" or byWords < 0 then return kind end
            return byWords == 1 and "sound" or "spoken"
        end
        if type(r) ~= "table" or r.script then return sorted(none), "kept", -1 end
        local channel = KrolBoot.channelOf(r)
        if channel == 0 and r.channel == nil then return sorted(none), "kept", -1 end
        local sort = KrolBoot.soundSorts[channel]
        return sorted((sort == 1 or sort == 2) and "sound" or "spoken"), "sound", 0
    end
    local phoneUp = KrolBoot.phoneUp and KrolBoot.phoneUp() or false
    if not KrolBoot.phoneUp then
        for _, e in ipairs(KrolBoot.uiDialogs()) do phoneUp = phoneUp or (e.role == "phone" and e.open) end
    end
    local talkKind = phoneUp and "phone" or "conversation"
    local box = widgets["cctexttext"] or widgets["cctext"]
    if box then
        local text, mark = words(box.text, box.auto)
        local r = box.panel and box.panel.bg and widgetRect(box.panel.bg) or widgetRect(box)
        local place = (r and r.bottom <= 300) and "top" or "strip"
        local kind, untilWhat, ms = ownerKind(caption.owner, "spoken", text)
        add(kind, text, lineInk(box, mark), true, untilWhat, ms, place)
    elseif KrolBoot.captionText then
        local text = KrolBoot.captionText()
        if text then
            local plain = words(text, false)
            local owned = KrolBoot.captionOwner ~= nil and type(KrolBoot.captionWords) == "string" and KrolBoot.captionWords ~= ""
                          and string.sub(text, -#KrolBoot.captionWords) == KrolBoot.captionWords
            local kind, untilWhat, ms = ownerKind(owned and KrolBoot.captionOwner or nil, "note", plain)
            add(kind, plain, '""', false, untilWhat, ms, "frame")
        end
    end
    local convo = widgets["convodialog"]
    local line = widgets["convocctext"]
    if convo and convo.panel.visible and line and not line.hidden then
        local text, mark = words(line.text, line.auto)
        add(talkKind, text, lineInk(line, mark), false, "kept", -1, "conversation")
    elseif convo and convo.panel.visible and not line then
        -- (A conversation box with no line of its own (the Dossier games'): the conversation's script makes a text in
        -- it for each line said; the last one made is the line now. The replies on offer are the shown answers of the
        -- script's record that takes the conversation's messages ("ConvoPuzzle", the second game's "ConvoPuzzleAR").)
        local last
        for _, w in ipairs(convo.panel.list) do
            if w.made and not w.hidden and w.c and (last == nil or (tonumber(w.madePlace) or 0) > (tonumber(last.madePlace) or 0)) then
                local text = words(w.text, w.auto)
                if text and string.find(text, "%S") then last = w end
            end
        end
        if last then
            local text, mark = words(last.text, last.auto)
            add(talkKind, text, lineInk(last, mark), false, "kept", -1, "conversation")
        end
        for _, u in ipairs(mainStream.records) do
            local r = krol.backing(u)
            if (r.messagingName == "ConvoPuzzle" or r.messagingName == "ConvoPuzzleAR") and r.krolActive and type(r.answers) == "table" then
                for _, a in ipairs(r.answers) do
                    local t = isValue(a) and krol.backing(a) or a
                    if type(t) == "table" and t.krolActive and not t.done and t.onScreen then
                        local text = words(KrolBoot.recordText(t), t.useAutotext ~= false)
                        add("reply", text, '""', false, "pick", -1, "conversation", -1)
                    end
                end
            end
        end
    elseif KrolBoot.conversationNow then
        local said, answers = KrolBoot.conversationNow()
        if said then
            add(talkKind, (words(said, false)), '""', false, "kept", -1, "conversation")
            for _, t in ipairs(answers) do add("reply", (words(t, false)), '""', false, "pick", -1, "conversation", -1) end
        end
    end
    for i, w in ipairs((replies())) do
        local text, m = words(w.text, w.auto)
        add("reply", text, lineInk(w, m), false, "pick", -1, "conversation", i - 1)
    end
    return out
end

