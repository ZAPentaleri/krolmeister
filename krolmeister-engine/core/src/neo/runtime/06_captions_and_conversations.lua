-- Part of the Krolmeister Project (2019-2026).
-- ── characters and their voices ─────────────────────────────────────────────
-- A character's name, caption color, voice (pitch, speed, timbre, variation, volume, and a custom timbre of its own)
-- and filter come from neo.character, else from the manifest's "characters" and "voices" (and "player" for the one
-- playing).
function R.character(id)
    id = id or "player"
    local def = R.D.characters[id] or {}
    local fromManifest = (type(R.manifest.characters) == "table" and R.manifest.characters[id]) or {}
    if id == "player" and type(R.manifest.player) == "table" then fromManifest = R.manifest.player end
    local voices = type(R.manifest.voices) == "table" and R.manifest.voices or {}
    local voice = def.voice or fromManifest.voice or voices[id]
    -- (The narrator, unless the game says otherwise, has no name and no voice: the engine's own lines.)
    if id == "narrator" and voice == nil then voice = false end
    return {
        id = id,
        name = def.name or fromManifest.name or ((id == "player" or id == "narrator") and "" or id),
        color = def.color or fromManifest.color or (id == "player" and "sky" or "cream"),
        voice = voice,
        filter = def.filter or fromManifest.filter,
        shape = def.shape or "person",
        picture = def.picture,
    }
end

-- A voice's babble settings, each with its default: pitch, speed, timbre, variation, volume, and the custom timbre's
-- settings (a table, or nil for the preset alone).
function R.voice_args(who, voice)
    voice = type(voice) == "table" and voice or {}
    return voice.pitch or (who == "player" and 230 or 170), voice.speed or 1, voice.timbre or "soft", voice.variation or 0.3,
        voice.volume or 90, type(voice.custom) == "table" and voice.custom or nil
end

-- A line's babble on a channel, in a speaker's voice, through a filter ("" for none); its length in milliseconds.
function R.babble(channel, text, who, voice, filter)
    local pitch, speed, timbre, variation, volume, custom = R.voice_args(who, voice)
    return host.babble(channel, text, pitch, speed, timbre, variation, filter or "", volume, custom) or 0
end

-- ── captions: lines said, one at a time, each heard in its speaker's babble ──
R.captions = {}
R.caption = nil

-- neo.say(who, text[, {filter=, id=, cues=}]) or neo.say(text) (said by the player); id (or line): the line's own id,
-- cues: the times of its cue marks in its recording (53_languages_and_voices.lua). With no text, a line's id says
-- that line.
function neo.say(...)
    local who, text, opts = ...
    -- (One text alone is the player's; a speaker with no text, as a Look function that says nothing gives, says nothing.)
    if select("#", ...) == 1 then who, text = "player", who end
    local id = type(opts) == "table" and (opts.id or opts.line) or nil
    if (text == nil or text == "") and id and R.line_text then text = R.line_text(id) end
    if text == nil or text == "" then return end
    R.captions[#R.captions + 1] = { who = who, text = tostring(text), filter = opts and opts.filter, id = id, cues = opts and opts.cues }
end
function neo.busy() return R.caption ~= nil or #R.captions > 0 or R.talk ~= nil or R.puzzle ~= nil end

function R.start_caption(c)
    local ch = R.character(c.who)
    local ms = 0
    local voice = ch.voice
    if voice ~= false and R.manifest.babble ~= false then
        ms = R.babble(1, c.text, c.who, voice, c.filter or ch.filter or "")
    end
    -- (The player's caption speed stretches the reading time; the voice is never cut short.)
    local reading = (900 + 45 * #c.text) * (tonumber(neo.option("caption_speed")) or 1)
    c.left = math.max(ms + 350, reading)
    c.character = ch
    R.caption = c
    R.log("caption: " .. (ch.name ~= "" and (ch.name .. ": ") or "") .. c.text)
end

function R.skip_caption()
    if not R.caption then return end
    host.stop(1)
    R.caption = nil
end

function R.advance_captions(ms)
    if R.caption then
        if R.manifest.captions_wait_for_click ~= true and not neo.option("caption_hold") then R.caption.left = R.caption.left - ms end
        if R.caption.left <= 0 then R.caption = nil end
    end
    if not R.caption and #R.captions > 0 then
        R.start_caption(table.remove(R.captions, 1))
        return
    end
    if not R.caption and #R.captions == 0 and R.talk and R.talk.after then
        local after = R.talk.after
        R.talk.after = nil
        after()
    end
end

function R.draw_caption()
    local c = R.caption
    if not c then return end
    local a = R.area
    local w = a.w - 40
    local name = c.character.name or ""
    local h = R.measure(c.text, w - 24, 16)
    local top = a.y + a.h - h - 30 - (name ~= "" and 18 or 0)
    local T = R.theme
    R.ui.veil(a.x + 20, top, w, a.y + a.h - 10 - top)
    local y = top + 8
    if name ~= "" then
        R.text(name, a.x + 32, y, w - 24, 18, T.text_reply, c.character.color, -1, -1, true, false)
        y = y + 18
    end
    R.text(c.text, a.x + 32, y, w - 24, h + 4, T.text_body, T.veil_text, -1, -1, false, true)
end

-- ── conversations ───────────────────────────────────────────────────────────
-- neo.conversation("id", { with = "character", start = "node", picture = ..., nodes = { name = {
--     say = { {"who", "text"}, "text said by `with`", ... }, set = {flag = value}, run = function() end,
--     replies = { { "what the player says", say = {...}, when = f, once = true, set = {...}, run = f,
--                   go = "node" | done = true }, ... },
--     go = "node" (after the lines, where there are no replies) } }, on_end = function() end })
R.talk = nil

function neo.talk(id, node)
    local conv = R.D.conversations[id]
    if not conv then
        R.log("no conversation named " .. tostring(id))
        return
    end
    S.hand = nil
    R.talk = { conv = conv, id = id }
    R.talk_enter(node or conv.start or "start")
end
function neo.talking() return R.talk and R.talk.id or nil end

function R.queue_lines(say, conv)
    if say == nil then return end
    if type(say) == "function" then say = say() end
    if type(say) == "string" then say = { say } end
    for _, line in ipairs(say) do
        if type(line) == "string" then
            neo.say(conv.with or "player", line)
        elseif type(line) == "table" then
            -- (A line with no speaker named is said by the one talked to, as a line given as text alone is.)
            local who = line[1] or line.who
            if who == nil or who == "" then who = conv.with or "player" end
            neo.say(who, line[2] or line.text, { filter = line.filter, id = line.id, cues = line.cues })
        end
    end
end

function R.talk_enter(name)
    local t = R.talk
    if not t then return end
    if name == nil or name == "end" then return R.talk_end() end
    local node = t.conv.nodes and t.conv.nodes[name]
    if not node then
        R.log("conversation " .. t.id .. " has no part named " .. tostring(name))
        return R.talk_end()
    end
    t.node, t.phase = name, "lines"
    R.set_flags(node.set)
    if node.run then R.run(node.run, node) end
    R.queue_lines(node.say, t.conv)
    t.after = function() R.talk_after_node() end
end

function R.visible_replies(node)
    local out = {}
    if type(node.replies) ~= "table" then return out end
    for i, r in ipairs(node.replies) do
        local key = R.talk.id .. "/" .. R.talk.node .. "/" .. i
        if (not r.when or R.value(r.when, r)) and not (r.once and S.said[key]) then out[#out + 1] = { index = i, reply = r, key = key } end
    end
    return out
end

function R.talk_after_node()
    local t = R.talk
    if not t then return end
    local node = t.conv.nodes[t.node]
    if #R.visible_replies(node) > 0 then
        t.phase = "replies"
    elseif node.go then
        R.talk_enter(node.go)
    else
        R.talk_end()
    end
end

function R.choose_reply(n)
    local t = R.talk
    if not t or t.phase ~= "replies" then return end
    local node = t.conv.nodes[t.node]
    local shown = R.visible_replies(node)[n]
    if not shown then return end
    local r = shown.reply
    S.said[shown.key] = true
    t.phase = "lines"
    R.log("reply: " .. tostring(r[1] or r.text))
    if not r.quiet then neo.say("player", r[1] or r.text, { id = r.id }) end
    R.set_flags(r.set)
    if r.run then R.run(r.run, r) end
    R.queue_lines(r.say, t.conv)
    t.after = function()
        if not R.talk then return end
        if r.done or r.go == "end" then
            R.talk_end()
        elseif r.go then
            R.talk_enter(r.go)
        else
            R.talk_after_node()
        end
    end
end

function R.talk_end()
    local t = R.talk
    R.talk = nil
    if t and t.conv.on_end then R.run(t.conv.on_end) end
end

-- The one being talked to, over the scene: the conversation's picture, else a sketch of them.
function R.draw_talk()
    local t = R.talk
    if not t then return end
    local a = R.area
    local pic = R.value(t.conv.picture)
    -- (Without a picture of its own, the one talked to is sketched over a sketch scene; a picture scene shows them.)
    local overPicture = R.current_view and R.current_view.picture and not R.scene_sketched
    if not (pic and R.picture(pic, a.x, a.y, a.w, a.h)) and t.conv.sketch ~= false and (t.conv.sketch or not overPicture) then
        R.fill(a.x, a.y, a.w, a.h, R.color(R.theme.scrim, math.floor(R.theme.scrim[4] * 0.7)))
        local ch = R.character(t.conv.with)
        if t.conv.with then
            local w, h = math.floor(a.w * 0.22), math.floor(a.h * 0.62)
            R.sketch.shape(ch.shape, a.x + math.floor((a.w - w) / 2), a.y + math.floor(a.h * 0.1), w, h, ch.color, ch.name, false)
        end
    end
end

function R.draw_replies()
    local t = R.talk
    if not t or t.phase ~= "replies" or R.caption then return end
    local a = R.area
    local list = R.visible_replies(t.conv.nodes[t.node])
    local w = a.w - 60
    local rows, total = {}, 0
    for i, shown in ipairs(list) do
        local h = math.max(22, R.measure(shown.reply[1] or shown.reply.text or "", w - 20, 15) + 8)
        rows[i] = h
        total = total + h + 4
    end
    local y = a.y + a.h - total - 16
    local T = R.theme
    R.ui.veil(a.x + 20, y - 8, a.w - 40, total + 16)
    local mx, my = R.input.x, R.input.y
    for i, shown in ipairs(list) do
        local h = rows[i]
        local key = "reply:" .. i
        local over = mx >= a.x + 30 and mx < a.x + 30 + w and my >= y and my < y + h
        if over or R.focused(key) then
            R.ui.box(a.x + 30, y, w, h, T.radius_control, T.selected)
            R.fill(a.x + 30, y + 2, 3, h - 4, T.accent)
        end
        R.text(shown.reply[1] or shown.reply.text or "", a.x + 40, y + 4, w - 20, h - 4, T.text_reply,
            (over or R.focused(key)) and T.text or T.veil_text, -1, -1, false, true)
        R.focusable(key, function() R.choose_reply(i) end)
        R.target({ key = key, x = a.x + 30, y = y, w = w, h = h, pointer = "talk", act = function() R.choose_reply(i) end })
        y = y + h + 4
    end
end
