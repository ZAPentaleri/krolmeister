-- Part of the Krolmeister Project (2019-2026).
-- ── sound groups ───────────────────────────────────────────────────────────────────────────────────────────
-- `Sound:GetGroupVolume(name)` and `SetGroupVolume(name, v)`: the voice, music and effects groups (the prelude's
-- volume kinds 0, 1, 2), named without case, any other name the voice; kept in hundredths, cut toward zero. With no
-- setting kept they start at the original's own 85, 68 and 85. No group reaches the films, which have their own volume.
-- Games 29 to 32: any other name is no group, Set doing nothing and Get answering 0; the value held to 0..1 and kept as
-- given, not cut to hundredths, and so the mixer takes it (a sound's gain by each game's law, set in luagame.cpp).
local volumes = inner.volumes
local firstVolumes = { [0] = 85, [1] = 68, [2] = 85 }
KrolBoot.groupValuesSet = {}  -- (games 29 to 32: each group's value as set, beside its hundredths in `volumes`)
local function groupOf(name)
    local up = string.upper(tostring(name))
    if up == string.upper(word("sound-groups", "music", "music")) then return 1 end
    if up == string.upper(word("sound-groups", "effects", "effects")) then return 2 end
    if krol.feature.soundGroupsNamedOnly and up ~= string.upper(word("sound-groups", "voice", "voice")) then return nil end
    return 0
end
KrolBoot.soundGroupKind = groupOf  -- (also a sound record's own loudness kind, prelude/09_sound_channels.lua's `KrolBoot.soundRecordKind`)
function Sound:GetGroupVolume(name)
    local k = groupOf(name)
    if k == nil then return 0 end
    if krol.feature.soundGroupVolumeExact and KrolBoot.groupValuesSet[k] ~= nil and KrolBoot.groupValuesSet[k] * 100 == volumes[k] then
        return KrolBoot.groupValuesSet[k]
    end
    if krol.feature.soundGroupVolumeExact then return (tonumber(volumes[k]) or firstVolumes[k]) / 100 end
    return math.floor(tonumber(volumes[k]) or firstVolumes[k]) / 100
end
function Sound:SetGroupVolume(name, v)
    local k = groupOf(name)
    if k == nil then return end
    local n = tonumber(v) or 0
    if krol.feature.soundGroupVolumeExact then
        KrolBoot.groupValuesSet[k] = math.max(0, math.min(1, n))
        n = KrolBoot.groupValuesSet[k] * 100
    else
        n = n >= 0 and math.floor(n * 100) or math.ceil(n * 100)
    end
    volumes[k] = n
    krol.kind_volume(k, n)
end
function KrolBoot.firstVolumes()
    for k = 0, 2 do
        if volumes[k] == nil then
            volumes[k] = firstVolumes[k]
            krol.kind_volume(k, firstVolumes[k])
        end
    end
end
-- Games 29 to 32: a sound record's `PlayInstance()`, alike in all four games: one of the record's sounds, chosen at
-- random, is played once on a voice of its own, apart from the record: the record's own sound, its done and its channel
-- are left as they are, and instances may overlap. A sound the game lacks plays nothing; otherwise a group the record's
-- `group` does not name is the original's error. The voice is of that group's loudness. The sound is picked by the C
-- library's rand() modulo the count (krol.rand here); then, once its voice is made, its volume and pitch are drawn from
-- the record's `volume` and `pitch` and their variances as the record's own pick draws them
-- (`KrolBoot.soundVolumeDrawn`, `KrolBoot.soundPitchDrawn` in prelude/34_sounds_and_captions.lua).
if krol.feature.soundPlayInstance then
    local instances = {}
    function Methods:PlayInstance()
        local r = krol.backing(self)
        local name = r.sounds
        local draw = krol.rand()
        if type(name) == "table" then name = name[draw % math.max(#name, 1) + 1] end
        if type(name) ~= "string" or name == "" or krol.sound_length(name) <= 0 then return end
        local kind = groupOf(r.group)
        if kind == nil then programError("ar-fields", "instance_group", 3) end
        local ch = nil
        for i = 1, #instances do
            if not krol.sound_playing(instances[i].number) then
                ch = instances[i]
                break
            end
        end
        if ch == nil then
            ch = SoundChannel["krolmeister instance " .. (#instances + 1)]
            instances[#instances + 1] = ch
        end
        krol.sound_kind(ch.number, kind)
        local volume = KrolBoot.soundVolumeDrawn(r)
        krol.sound_play(ch.number, name, false, volume, KrolBoot.soundPitchDrawn(r))
    end
end
-- Games 27 to 32: `PauseAbandoned` and `UnpauseAbandoned`, for the sounds on the 32 channels whose record has gone,
-- each a true pause (the sound kept where it is, silent). Games 27 and 28: Pause pauses each one playing and stops each
-- one paused already; Unpause resumes each one paused from its place, at its own volume. Games 29 to 32: Pause pauses
-- each one playing and leaves one paused already as it is (nothing stopped);
-- Unpause resumes nothing, as in the originals (their test for a playing channel and their step for a paused one never
-- meet: a sound so paused holds its channel until something stops it).
if krol.feature.soundAbandonedPause then
    local function abandoned(ch)
        local owner = inner.channelOwner[ch]
        return krol.sound_playing(ch) and (owner == nil or not alive(owner))
    end
    function Sound:PauseAbandoned()
        for ch = 0, 31 do
            if abandoned(ch) then
                if not krol.sound_paused(ch) then
                    krol.sound_pause(ch, true)
                elseif krol.feature.soundAbandonedStopsPaused then
                    krol.sound_stop(ch)
                end
            end
        end
    end
    function Sound:UnpauseAbandoned()
        if krol.feature.soundAbandonedNoUnpause then return end
        for ch = 0, 31 do
            if abandoned(ch) and krol.sound_paused(ch) then krol.sound_pause(ch, false) end
        end
    end
end

