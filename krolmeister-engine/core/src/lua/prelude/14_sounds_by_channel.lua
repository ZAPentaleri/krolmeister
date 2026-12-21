-- Part of the Krolmeister Project (2019-2026).
-- ── sounds by channel ─────────────────────────────────────────────────────
-- What was last begun on each channel, and how loud (kept for the makers' list of sounds).
local soundNow = {}
do
    local play, loudness = krol.sound_play, krol.sound_volume
    krol.sound_play = function(channel, name, loop, volume, pitch)
        local ok = play(channel, name, loop, volume, pitch)
        if ok then soundNow[channel] = { name = name, volume = tonumber(volume) or 1 } end
        return ok
    end
    krol.sound_volume = function(channel, volume)
        if soundNow[channel] then soundNow[channel].volume = tonumber(volume) or 1
        elseif krol.feature.volumeKeptUnplayed or KrolBoot.channelList then soundNow[channel] = { name = "", volume = tonumber(volume) or 1 } end
        return loudness(channel, volume)
    end
end

Sound = {}
function Sound:Stop(channel)
    -- (Games 26 to 32: the channel is given by its name; game 29's forced call stops "PhoneFX" so, found by the
    -- load check. The name, whatever its capitals, is looked for in the game's list of channels
    -- (`KrolBoot.channelList`), then among its channel groups, each of whose channels is stopped; a name in neither
    -- stops nothing in game 26 and is the game's error in 27 to 32, its words from the package. Game 26's scripts
    -- give the game's `SoundChannel` entries, which it takes by their names as the same text.)
    if type(channel) == "table" and channel.kind == "channel" and KrolBoot.channelList then channel = channel.name end
    if type(channel) == "string" and KrolBoot.channelList then
        local up = string.upper(channel)
        local number = KrolBoot.channelList.numbers[up]
        if number then krol.sound_stop(number) return end
        local group = KrolBoot.channelList.groups[up]
        if group then
            for n = group[1], group[2] do krol.sound_stop(n) end
            return
        end
        if krol.feature.unknownChannelIgnored then return end
        local words = krol.program_text("sound-errors", "no_channel")
        error(string.format((words ~= nil and words ~= "") and words or "there is no channel '%s'", channel), 2)
    end
    if krol.feature.channelGroupRanges and type(channel) == "table" and type(channel.number) == "number" then
        local first, last = KrolBoot.channelGroupRange(channel.number)
        for n = first, last do krol.sound_stop(n) end
        return
    end
    if channel == nil or channel.name == "All" or channel.name == "ALL" then
        krol.sound_stop_all()
    else
        krol.sound_stop(channel.number)
    end
end

-- (Games 22 to 25 and 01R: how long a sound lasts, in seconds, by its name. The metro's ride times its sounds by it.
-- From the scripts' use.)
function Sound:Duration(name) return krol.sound_length(tostring(name or "")) end
-- (Games 20 and 22; no other game of 19 to 32, 01R or the Dossier games has it: whether a sound plays on a channel.
-- Game 20 takes a channel group too, answering whether any of its channels plays; game 22 only a single channel, a
-- group being the game's error, its words from the package.)
if krol.feature.soundIsPlaying then
    function Sound:IsPlaying(channel)
        local first, last = nil, nil
        if krol.feature.isPlayingGroupError and type(channel) == "table" and KrolBoot.volumeGroups[string.upper(tostring(channel.name))] then
            local words = krol.program_text("sound-errors", "group_is_playing")
            error((words ~= nil and words ~= "") and words or "a channel group cannot be asked whether it plays", 2)
        end
        if type(channel) == "table" and type(channel.number) == "number" then
            first, last = channel.number, channel.number
            if krol.feature.channelGroupRanges then first, last = KrolBoot.channelGroupRange(channel.number) end
        end
        if first == nil then return false end
        for n = first, last do
            if krol.sound_playing(n) then return true end
        end
        return false
    end
end

-- (Games 26 to 32: the channel is given by its name, whatever its capitals (26's scripts give their `SoundChannel`
-- entries, taken by their names): a channel's loudness is set, or each of a group's channels'; a name that is neither
-- is the game's error in games 29 to 32. In 26 to 28 such a name is taken as the place before the first channel:
-- leftover memory, so by DD-031 a typed invalid default: a place naming a channel, so the index
-- sentinel (game/leftover.h's kIndex, 0x7FFFFFFF), which the original uses unchecked, so the use is refused: nothing is
-- set (GetVolume answers 0) and the log says why (`KrolBoot.logUnsetChannel`). No script of 26 to 28 asks it.)
function KrolBoot.logUnsetChannel(name, what)
    krol.log("Sound:" .. what .. " was given " .. tostring(name) .. ", neither a channel nor a group: the program would"
             .. " reach leftover memory before the channel table, so nothing is done")
end
function KrolBoot.namedChannel(channel)
    if type(channel) == "table" and channel.kind == "channel" then channel = channel.name end
    local up = string.upper(tostring(channel))
    return KrolBoot.channelList.numbers[up], KrolBoot.channelList.groups[up], tostring(channel)
end
function KrolBoot.noChannelError(name)
    local words = krol.program_text("sound-errors", "no_channel")
    error(string.format((words ~= nil and words ~= "") and words or "there is no channel '%s'", name), 3)
end
function Sound:SetVolume(channel, volume)
    if KrolBoot.channelList and channel ~= nil then
        local n, group, name = KrolBoot.namedChannel(channel)
        if n then krol.sound_volume(n, tonumber(volume) or 1)
        elseif group then for k = group[1], group[2] do krol.sound_volume(k, tonumber(volume) or 1) end
        elseif krol.feature.noChannelError then KrolBoot.noChannelError(name)
        else KrolBoot.logUnsetChannel(name, "SetVolume") end
        return
    end
    if krol.feature.channelGroupRanges and type(channel) == "table" and type(channel.number) == "number" then
        local first, last = KrolBoot.channelGroupRange(channel.number)
        for n = first, last do krol.sound_volume(n, tonumber(volume) or 1) end
        return
    end
    if type(channel) == "table" and channel.number then krol.sound_volume(channel.number, tonumber(volume) or 1) end
end
-- (Games 22 to 25 and 01R: how loud a channel is now, as last begun or set; the scripts' faders start from it. A
-- channel nothing has been begun on or set answers 0 (its channels are made zeroed). Games 22 to 25 and 01R: a channel
-- group (all, all but the theme, all music, all effects, all ambient, all voices, all global) is an error, its words
-- the game's own, from the package. Games 20 and 21 and the second Dossier game the same, games 26 to 32 the same zero
-- (their channels made zeroed too): 26 to 28 a group their error, 29 to 32 a name not a channel's (a group's among
-- them) the game's error naming it; the 26 to 28 name that is neither: see `Sound:SetVolume`. Game 19 and the first
-- Dossier game have no GetVolume (nor does any of their scripts ask it).)
KrolBoot.volumeGroups = { ALL = true, ALLEXCEPTTHEME = true, ALLMUSIC = true, ALLFX = true, ALLAMBIENT = true, ALLVOICE = true, ALLGLOBAL = true }
function Sound:GetVolume(channel)
    if KrolBoot.channelList then
        local n, group, name = KrolBoot.namedChannel(channel)
        if n == nil and krol.feature.noChannelError then KrolBoot.noChannelError(name) end
        if group then
            local words = krol.program_text("sound-errors", "group_volume")
            error((words ~= nil and words ~= "") and words or "a channel group cannot be asked its loudness", 2)
        end
        if n == nil then
            KrolBoot.logUnsetChannel(name, "GetVolume")
            return 0
        end
        local now = soundNow[n]
        return now and now.volume or 0
    end
    if krol.feature.volumeGroupError and type(channel) == "table" and KrolBoot.volumeGroups[string.upper(tostring(channel.name))] then
        local words = krol.program_text("sound-errors", "group_volume")
        error((words ~= nil and words ~= "") and words or "a channel group cannot be asked its loudness", 2)
    end
    local now = type(channel) == "table" and channel.number and soundNow[channel.number]
    return now and now.volume or 0
end
if krol.feature.noGetVolume then Sound.GetVolume = nil end

