-- Part of the Krolmeister Project (2019-2026).
-- ── sounds and their captions ─────────────────────────────────────────────
-- Which record's sound each channel is playing: a channel plays one sound at a time, so a record whose
-- channel has been taken by another is done.
local channelOwner = {}
-- (Games 22 to 25 and 01R: the caption of a sound. As the original does: a sound record that begins its sound, unless
-- it says `useCC = false`, looks the sound's name up in the game's text table, and when it is there puts the text in
-- the interface's caption box ("CCText") and takes the caption's number, one more than the last. When the record's
-- sound stops, ends, or the record goes, the box is emptied, but only if no later caption has replaced it.
-- Conversations caption themselves, in a box of their own, and make their voices so.)
local caption = { count = 0 }
-- (Games 26 to 32 send their sound records' captions to the interface's caption handler instead; see
-- KrolBoot.soundCaption in framework/43_game_save_load_leave.lua.) (Game 19: games 22 to 25 and 01R's captions, the same start, end, numbering
-- and clearing at the main stream's change of scene; its caption box "CCText" is a line of the lower strip's caption
-- dialog. The first Dossier game: the same, but its "CCText" is the top band's panel itself, so the words go to the
-- panel's own title, which its interface draws only for a panel whose title bar is turned on, and none is: nothing
-- shows. Its scripts' `ARx.CCSound` writes the band's words ("CCTextText") itself; so here its sound records put up
-- nothing.)
function caption.begin(r, name)
    if r.useCC == false then return end
    if KrolBoot.soundCaption then
        r.krolCaptioned = true
        KrolBoot.soundCaption(r, "SetIfExists", name)
        return
    end
    if not krol.feature.soundCaptions then return end
    local text = Autotext[name]
    if type(text) ~= "string" then return end
    caption.count = caption.count + 1
    caption.owner, r.captionNumber = r, caption.count
    Message:Send("setText", "CCText", 0, text, false)
end
function caption.finish(r)
    -- (Games 26 to 32: the record's stop, its sound's end and its going each send "Clear" when its `useCC` is not false
    -- then, whether or not its start sent a caption; the handler clears only what its sender put up.)
    if KrolBoot.soundCaption then
        r.krolCaptioned = nil
        if r.useCC ~= false then KrolBoot.soundCaption(r, "Clear") end
        return
    end
    -- (The emptying counts one more, as a new caption does: the same setting of the box, as in games 22 and 19.)
    if caption.owner == r and r.captionNumber == caption.count then
        caption.owner = nil
        caption.count = caption.count + 1
        Message:Send("setText", "CCText", 0, "", false)
    end
end
-- (Games 22 to 25 and 01R, as the original does: a script may show a caption itself, `Autotext:ShowCC(name, lookUp)`.
-- The name is looked up in the text table, or, when a second thing is given and it is false, is itself the text; the
-- text goes into the caption box and the caption's number, one more than the last, is given back, or -1 when there is
-- no text (no name, or a name not in the table). `Autotext:RemoveCC(number)` empties the box only if the number is the
-- last given (with no number, at once), counts one more as a new caption does, and answers whether it emptied it. The
-- caption stays until taken away or replaced. Game 21's night storm captions the weather radio's alert so, the sound
-- itself made with `useCC = false`.)
function Autotext.ShowCC(_, name, ...)
    if not krol.feature.scriptCaptions then return nil end
    local text
    if select("#", ...) >= 1 and not (...) then
        text = name
    elseif name == "" then
        text = ""
    elseif name ~= nil then
        text = Autotext[name]
    end
    if type(text) ~= "string" then return -1 end
    caption.count = caption.count + 1
    caption.owner = { script = true, captionNumber = caption.count }
    Message:Send("setText", "CCText", 0, text, false)
    return caption.count
end
function Autotext.RemoveCC(_, ...)
    if select("#", ...) >= 1 and (tonumber((...)) or 0) ~= caption.count then return false end
    caption.count = caption.count + 1
    caption.owner = nil
    Message:Send("setText", "CCText", 0, "", false)
    return true
end
-- (A caption whose sound has stopped by any way, its record gone with its scene among them, is taken away.)
function KrolBoot.captionCheck()
    local r = caption.owner
    if not r or r.script then return end
    local channel = KrolBoot.channelOf(r)
    if r.done or channelOwner[channel] ~= r or not krol.sound_playing(channel) then caption.finish(r) end
end
-- (Games 29 to 32: a sound record picks which of its `sounds` it plays as it is made, and again at each Restart, and
-- its `duration` is from then on that sound's length in seconds, at least 0.00001, whether or not it plays. Each pick
-- first draws its volume, `volume` + `volumeVariance` x (2u - 1) held to 0..1, then its pitch, `pitch` +
-- `pitchVariance` x (2u - 1) at least 0.01 (`volume` and `pitch` 1 and the variances 0 unless given), then the sound,
-- the C library's rand() modulo the count (krol.rand here, the generator the scripts' math.random shares). Game 32
-- draws each u on rand() too (over 32767); games 29 to 31 on their own twister, SFMT19937 (krol.uniform). The record
-- plays at the volume and pitch drawn; setting `volume` or `pitch` sets the one it plays at too: see
-- `KrolBoot.soundSet`.)
-- (A `sounds` table holding nothing: at the making the game's error, before any draw; at a Restart (the list set
-- empty since) the original divides by the count of none and dies, so the game ends here with no message.)
function KrolBoot.soundU()
    if krol.feature.soundDrawsOnRand then return (krol.rand() % 32768) / 32767 end
    return krol.uniform()
end
function KrolBoot.soundVolumeDrawn(r)
    local base, spread = tonumber(r.volume) or 1, tonumber(r.volumeVariance) or 0
    return math.max(0, math.min(1, base + spread * (2 * KrolBoot.soundU() - 1)))
end
function KrolBoot.soundPitchDrawn(r)
    local base, spread = tonumber(r.pitch) or 1, tonumber(r.pitchVariance) or 0
    return math.max(0.01, base + spread * (2 * KrolBoot.soundU() - 1))
end
function KrolBoot.soundPick(r, restart)
    local name = r.sounds
    if type(name) == "table" and next(name) == nil then
        if not restart then
            local w = krol.program_text("ar-fields", "sounds_empty")
            KrolBoot.scriptError((w ~= nil and w ~= "") and w or "a sound record's 'sounds' table is empty")
        end
        KrolBoot.soundU()
        KrolBoot.soundU()
        krol.log("a sound record restarted with an empty 'sounds' table")
        krol.end_program("", "")
        return
    end
    r.krolDrawn = { volume = KrolBoot.soundVolumeDrawn(r) }
    r.krolDrawn.pitch = KrolBoot.soundPitchDrawn(r)
    local draw = krol.rand()
    if type(name) == "table" then name = name[draw % math.max(#name, 1) + 1] end
    r.krolPicked = name
    r.duration = math.max(1e-5, type(name) == "string" and (tonumber(krol.sound_length(name)) or 0) or 0)
end
-- (Games 29 to 32: a sound record's `volume` or `pitch` set is both the base later draws start from and the value it
-- plays at, whatever it was before; and while the record's sound is the one on its channel, that sound takes it at
-- once, the volume times its kind's loudness, the pitch as its rate (a pitch of 0 or less is refused by the sound
-- library there and changes nothing).)
function KrolBoot.soundSet(r, k, v)
    local drawn, n = r.krolDrawn, tonumber(v)
    if drawn == nil or n == nil then return end
    drawn[k] = n
    local channel = KrolBoot.channelOf(r)
    if channelOwner[channel] ~= r or r.krolSoundName == nil then return end
    if k == "volume" then
        krol.sound_volume(channel, n)
    elseif n > 0 then
        krol.sound_pitch(channel, r.krolSoundName, n)
    end
end
-- A sound's own start, on its first active frame: one of its sounds is begun on its channel. (Games 22 to 25 and 01R do
-- it before the record's script `RunOnce`: see `workStream`.)
function KrolBoot.kindStart.Sound(u, r)
    -- (Games 22 to 25 and 01R, as game 24 does: a sound always has a channel (one made without is an error as it is
    -- made); its `channelType` names its loudness kind, and with none the kind follows the channel's number.)
    -- (Games 29 to 32: a record made without a channel has the making's own; see `KrolBoot.soundMade`.)
    if krol.feature.soundChannelTypeKind and not r.kindBegun and r.channel and r.channel.number then
        local kinds = { VOICE = 0, MUSIC = 1, EFFECTS = 2 }
        local typed = kinds[string.upper(tostring(r.channelType or ""))]
        krol.sound_kind(r.channel.number, typed or KrolBoot.channelKindWithGlobals(r.channel.number))
    end
    -- (Games 26 to 28: a record made without a channel, or naming one not in the list, keeps the number of a name not
    -- in the list, and its play takes that number, unchecked, as a place in the original's table of 32 channels, far
    -- past its end. What lies there is leftover memory, so by DD-031 it takes a typed invalid
    -- default: a place naming a channel, the index sentinel (game/leftover.h's kIndex, 0x7FFFFFFF), used unchecked, so
    -- the play is refused: nothing sounds, and the log says why; the game goes on. No script of the three games makes
    -- such a record.)
    if KrolBoot.channelList and krol.feature.unlistedChannelRefused then
        local c = r.channel
        local name = type(c) == "table" and c.name or c
        if name == nil or KrolBoot.channelList.numbers[string.upper(tostring(name))] == nil then
            r.kindBegun = true
            krol.log("a sound record's channel " .. tostring(name or "(none)") .. " is not among the game's channels: nothing is played")
            return
        end
    end
    local channel = KrolBoot.channelOf(r)
    do
        r.kindBegun = true
        r.startedNow = true
        local name = r.sounds
        -- (Games 29 to 32: the sound picked as the record was made or restarted; see `KrolBoot.soundPick`.)
        if r.krolPicked ~= nil then
            name, r.krolPicked = r.krolPicked, nil
        elseif type(name) == "table" then
            name = name[math.random(math.max(#name, 1))]
        end
        -- (Game 19: the name through the medley lookup before it is played and captioned; see `KrolBoot.medleyPiece`.)
        if krol.feature.soundMedley then name = KrolBoot.medleyPiece(name) end
        -- (Games 26 to 28: the record's volume at play cut toward zero to whole hundredths, then held to 0..1 by
        -- krol.sound_play; a later change of `volume` reaches no playing sound.)
        local volume = r.volume or 1
        if krol.feature.soundVolumeHundredths then
            local n = (tonumber(volume) or 1) * 100
            volume = (n >= 0 and math.floor(n) or math.ceil(n)) / 100
        end
        -- (Games 29 to 32: the volume and pitch drawn at the pick, or set since; see `KrolBoot.soundPick`,
        -- `KrolBoot.soundSet`.)
        local pitch = nil
        local drawn = r.krolDrawn
        if drawn ~= nil then volume, pitch = drawn.volume, drawn.pitch end
        -- (Games 26 to 32: the channel takes the record's loudness kind as its sound starts; see
        -- `KrolBoot.soundRecordKind`.)
        if KrolBoot.channelList then krol.sound_kind(channel, KrolBoot.soundRecordKind(r, channel)) end
        r.krolSoundName = name
        -- (Game 19: the sound manager takes "silence", in any capitals, as the stopping of whatever its channel plays,
        -- with nothing begun; the record ends.)
        if krol.feature.soundSilenceStops and type(name) == "string" and string.lower(name) == "silence" then
            krol.sound_stop(channel)
            r.done = true
        elseif not name or not krol.sound_play(channel, name, r.loop and true or false, volume, pitch) then
            -- (An empty name is no sound, and nothing is missing: the later games' music manager makes its record so,
            -- before it has chosen a song.) (Nor is "silence", the one name game 23 gives without a kind's ending: its
            -- phone's reply sound before a reply is chosen. In the sound loading of games 22 and 23 the name "silence",
            -- whatever its capitals, loads nothing and plays nothing, the load answering yes; the game's "silence_sfx"
            -- is not looked for.)
            if name ~= "" and name ~= "silence" then krol.log("no sound named " .. tostring(name)) end
            -- (Games 26 to 28: nothing plays, a named sound first stopping the channel's own, but the record holds the
            -- channel, so its update ends it as it ends any sound whose channel is not playing it: done, then its
            -- OnDone. Games 29 to 32: the channel is stopped and let go, and the record holds none: it is not done and
            -- its update never ends it. Games 22 to 25 and 01R: a named sound first stops the channel's own and the
            -- record holds the channel; its end is the time it started, its sound having no length, so unless it
            -- loops its work in that same frame ends it: done, then its OnDone. A looping one ends only when another
            -- sound takes its channel or it is stopped.)
            if krol.feature.soundUnplayedEndsAtStart then
                if name and name ~= "" then krol.sound_stop(channel) end
                channelOwner[channel] = r
                if r.loop then r.krolUnplayedHeld = true else r.krolEndsAtStart = true end
            elseif krol.feature.soundUnplayedEndsByUpdate then
                if name and name ~= "" then krol.sound_stop(channel) end
                channelOwner[channel] = r
            elseif krol.feature.soundUnplayedRunsOn then
                krol.sound_stop(channel)
                channelOwner[channel] = nil
                r.krolUnplayed = true
            else
                r.done = true
            end
        else
            channelOwner[channel] = r
            -- (Games 20 and 21: its end, the scene's time plus the sound's length; see `record`.)
            if krol.feature.soundEndTime then r.endTime = (tonumber(Scene.time) or 0) + krol.sound_length(name) end
            caption.begin(r, name)
        end
    end
end
function work.Sound(u, r, dt)
    if not KrolBoot.works(r) or r.done then return end
    if not r.kindBegun then KrolBoot.kindStart.Sound(u, r) end
    local channel = KrolBoot.channelOf(r)
    if r.startedNow then
        r.startedNow = nil
        if r.krolEndsAtStart then
            r.krolEndsAtStart = nil
            r.done = true
        end
    elseif r.krolUnplayed then
        return
    elseif r.krolUnplayedHeld then
        if channelOwner[channel] == r then return end
        r.done = true
    elseif channelOwner[channel] ~= r or not krol.sound_playing(channel) then
        -- (It has ended, or another sound has taken its channel.)
        r.done = true
    end
    if r.done then caption.finish(r) end
    -- (Games 26 to 32: the sound's update, at its end, marks it done and calls the base Done, as a film's does: see
    -- `KrolBoot.endSelfByDone`.)
    if r.done and krol.feature.doneKindsUntested and KrolBoot.endSelfByDone(u, r) then return end
    if r.done and r.OnDone and not r.toldDone then
        r.toldDone = true
        r.OnDone(u)
    end
end

-- (Games 22 to 25 and 01R: a sound record stops its channel if the channel is playing its sound; a text record shows
-- one more of its characters, answering whether there was one.)
function Methods:StopIfPlaying()
    local r = krol.backing(self)
    local channel = KrolBoot.channelOf(r)
    if channelOwner[channel] == r and krol.sound_playing(channel) then krol.sound_stop(channel) end
    if r.kindBegun then r.done = true end
    caption.finish(r)
end

