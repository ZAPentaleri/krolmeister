-- Part of the Krolmeister Project (2019-2026).
-- ── sound channels ────────────────────────────────────────────────────────
-- Names that stand for themselves: sound channels, pointer shapes.
-- (Told apart without regard to capitals: the scripts write one channel "NpcVoice" and "NPCVoice".)
local channelNames = {}  -- a channel's name by its number (for the makers' list of sounds, see the cheat keys)
-- (Games 22 to 25 and 01R: its sound channels by a fixed list of names and numbers, and the loudness kind of each by
-- its number:
-- 0 to 2 music, 3 to 25 effects, 26 on voices.)
function KrolBoot.channelNumberWithGlobals(key)
    key = string.upper(key)
    local fixed = { THEME = 0, UIMUSIC = 1, ENGINEMUSIC = 2, UIFX = 24, ENGINEFX = 25, NPCVOICE = 26, PLAYERVOICE = 27,
                    UIVOICE = 28, ENGINEVOICE = 29 }
    if fixed[key] then return fixed[key] end
    local n = tonumber(string.match(key, "^GLOBAL([1-5])$"))
    if n then return 2 + n end
    n = tonumber(string.match(key, "^AMBIENT([1-8])$"))
    if n then return 7 + n end
    n = tonumber(string.match(key, "^FX([1-8])$"))
    if n then return 15 + n end
    return nil
end
function KrolBoot.channelKindWithGlobals(number)
    if number <= 2 then return 1 end
    if number <= 25 then return 2 end
    return 0
end
-- (Games 19, 20 and 21: the scripts' SoundChannel is filled with upper-case names of fixed numbers, found whatever
-- their capitals; the loudness kind by the number: 0 to 5 music, 6 to 23 effects, 24 to 29 voices. The five ALL names
-- (33 to 37) are the game's groups of channels, and game 21's sixth, ALLEXCEPTTHEME, is -2; the stop and volume calls
-- take a group as each channel of its range: see `KrolBoot.channelGroupRange`.)
function KrolBoot.channelNumberWithGroups(key)
    key = string.upper(key)
    local fixed = { THEME = 0, UIMUSIC = 4, ENGINEMUSIC = 5, UIFX = 22, ENGINEFX = 23, NPCVOICE = 24, PLAYERVOICE = 25,
                    VOICE1 = 26, VOICE2 = 27, UIVOICE = 28, ENGINEVOICE = 29, ALL = 33, ALLMUSIC = 34, ALLFX = 35,
                    ALLAMBIENT = 36, ALLVOICE = 37 }
    if fixed[key] then return fixed[key] end
    if key == "ALLEXCEPTTHEME" and krol.feature.channelAllExceptTheme then return -2 end
    local n = tonumber(string.match(key, "^MUSIC([1-3])$"))
    if n then return n end
    n = tonumber(string.match(key, "^AMBIENT([1-8])$"))
    if n then return 5 + n end
    n = tonumber(string.match(key, "^FX([1-8])$"))
    if n then return 13 + n end
    return nil
end
-- (Games 19, 20 and 21: the stop and volume calls make the call on each channel from a group's first to its last: ALL
-- 0-29, ALLMUSIC 0-5, ALLFX 14-23, ALLAMBIENT 6-13, ALLVOICE 24-29, game 21's ALLEXCEPTTHEME 1-29; any other number is
-- itself alone.)
KrolBoot.channelGroupRanges = { [33] = { 0, 29 }, [34] = { 0, 5 }, [35] = { 14, 23 }, [36] = { 6, 13 }, [37] = { 24, 29 }, [-2] = { 1, 29 } }
function KrolBoot.channelGroupRange(number)
    local group = KrolBoot.channelGroupRanges[number]
    if group then return group[1], group[2] end
    return number, number
end
function KrolBoot.channelKindWithGroups(number)
    if number < 0 then return nil end
    if number <= 5 then return 1 end
    if number <= 23 then return 2 end
    if number <= 29 then return 0 end
    return nil
end
-- (Games 26 to 32: the channels are a fixed list of names, found whatever their capitals, numbered in order from 0; the
-- records' `channel` names them so. Game 26: the theme, two music channels, three global, eight ambient, eight effects,
-- the inventory's and the phone's, the interface's and the engine's effects, four voices (0 to 29). Games 27 and 28: no
-- global channels, four phone channels (0 to 29). Games 29 to 32: a medley after the theme, nine effects (0 to 31). The
-- channel groups, each a range of the list: in games 26 to 28 they are names of the same list, in 29 to 32 looked for
-- after it; the same answer.)
if krol.feature.channelsByNameList then
    local names = { "THEME" }
    local function add(...) for _, n in ipairs({ ... }) do names[#names + 1] = n end end
    local function run(stem, count) for i = 1, count do names[#names + 1] = stem .. i end end
    local groups
    if krol.layout.channelList == "medley" then
        add("MEDLEY", "UIMUSIC", "ENGINEMUSIC"); run("AMBIENT", 8); run("FX", 9)
        add("INVFX", "PHONEFX", "PHONEFX2", "PHONEFX3", "PHONEFX4")
        groups = { ALL = { 0, 31 }, ALLEXCEPTTHEME = { 2, 31 }, ALLMUSIC = { 0, 3 }, ALLAMBIENT = { 4, 11 },
                   ALLFX = { 12, 27 }, ALLVOICE = { 28, 31 } }
    elseif krol.layout.channelList == "globalChannels" then
        add("UIMUSIC", "ENGINEMUSIC"); run("GLOBAL", 3); run("AMBIENT", 8); run("FX", 8); add("INVFX", "PHONEFX")
        groups = { ALL = { 0, 29 }, ALLEXCEPTTHEME = { 1, 29 }, ALLMUSIC = { 0, 2 }, ALLFX = { 14, 25 },
                   ALLAMBIENT = { 6, 13 }, ALLVOICE = { 26, 29 }, ALLGLOBAL = { 3, 5 } }
    else
        add("UIMUSIC", "ENGINEMUSIC"); run("AMBIENT", 8); run("FX", 8)
        add("INVFX", "PHONEFX", "PHONEFX2", "PHONEFX3", "PHONEFX4")
        groups = { ALL = { 0, 29 }, ALLEXCEPTTHEME = { 1, 29 }, ALLMUSIC = { 0, 2 }, ALLFX = { 11, 25 },
                   ALLAMBIENT = { 3, 10 }, ALLVOICE = { 26, 29 } }
    end
    add("UIFX", "ENGINEFX", "NPCVOICE", "PLAYERVOICE", "UIVOICE", "ENGINEVOICE")
    local numbers = {}
    for i, n in ipairs(names) do numbers[n] = i - 1 end
    KrolBoot.channelList = { numbers = numbers, groups = groups }
end
-- (A sound record's channel number: games 26 to 32 name the channel by a text, the others give a channel. Games 29 to
-- 32: a record made with no `channel` keeps the making's own, number 12, until one is set; see `KrolBoot.soundMade`.)
function KrolBoot.channelOf(r)
    local c = r.channel
    if c == nil and r.krolChannel then return r.krolChannel end
    if type(c) == "string" and KrolBoot.channelList then c = SoundChannel[c] end
    if type(c) ~= "table" and c ~= nil then krol.fallback("lua.sound.channel_default", tostring(r.channel)) end
    return type(c) == "table" and c.number or 0
end
-- (Games 29 to 32: as a sound record is made, a `channel` given is taken and its `group` is passed over (kept only when
-- set later); with no `channel` its `group` is read, a text, and the record keeps the making's own channel, number 12.
-- Neither given is the game's error naming both; a `group` of another kind than a text is its field type error. Both
-- at the script's place. A record made with a `channel` reads its `group` as empty text until one is set: the
-- puzzles' views test `group ~= ""` to choose between playing an instance and restarting the channel's sound.)
function KrolBoot.soundMade(r)
    if r.channel ~= nil then
        r.krolGroupKept = false
        r.group = ""
        return
    end
    if type(r.group) ~= "string" then
        local which, group = "no_channel_or_group", "ar-fields"
        if r.group ~= nil then which, group = "field_type", "game-save" end
        local w = krol.program_text(group, which)
        KrolBoot.scriptError((w ~= nil and w ~= "") and w or "a sound record needs a channel or a group")
    end
    r.krolGroupKept = true
    r.krolChannel = 12
end
-- (Games 26 to 32: a channel's loudness kind (0 voices, 1 music, 2 effects) by its number, where its sound names none.
-- Games 26 to 28: 0 to 2 music, 3 to 25 effects, any other voices; games 29 to 32: 0 to 3 music, 28 to 31 voices, any
-- other effects.)
function KrolBoot.channelKindOfList(number)
    if krol.feature.channelKindsWithMedley then
        if number >= 0 and number <= 3 then return 1 end
        if number >= 28 and number <= 31 then return 0 end
        return 2
    end
    if number >= 0 and number <= 2 then return 1 end
    if number >= 3 and number <= 25 then return 2 end
    return 0
end
-- (Games 26 to 32: a sound record's loudness kind, taken again at each start of its sound, the channel being of that
-- kind from then on. Games 26 to 28 by its `channelType`: "EFFECTS" and "MUSIC" (any capitals) their kinds, anything
-- else or nothing the channel's own kind by its number. Games 29 to 32 by its `group`: "VOICE", "MUSIC" and "EFFECTS"
-- (any capitals) their kinds, anything else or nothing the channel's own. The words are the sound groups'
-- (`KrolBoot.soundGroupKind`, framework/32_sound_groups.lua). Games 29 to 32: a `group` given at the making beside a `channel` is not
-- kept (`KrolBoot.soundMade`).)
function KrolBoot.soundRecordKind(r, channel)
    local own = KrolBoot.channelKindOfList(channel)
    if not KrolBoot.soundGroupKind then return own end
    if krol.feature.soundKindByGroup then
        local kept = r.krolGroupKept ~= false
        local kind = kept and type(r.group) == "string" and KrolBoot.soundGroupKind(r.group) or nil
        return kind or own
    end
    if r.channelType == nil then return own end
    local kind = KrolBoot.soundGroupKind(tostring(r.channelType))
    return (kind ~= nil and kind ~= 0) and kind or own
end

local function named(kind)
    local next = 0
    local byName = {}
    return setmetatable({}, {
        __index = function(t, k)
            local key = string.lower(tostring(k))
            local v = byName[key]
            if not v then
                next = next + 1
                v = { kind = kind, name = k, number = next }
                -- (Games 22 to 25 and 01R: the channels are numbered by a fixed list, and their loudness kind follows
                -- the number;
                -- see `KrolBoot.channelNumberWithGlobals`. A name not in the list is given a number past it.)
                -- (Games 19, 20 and 21 the same, by their own list: see `KrolBoot.channelNumberWithGroups`.)
                -- (Games 26 to 32 the same, by their own list: see `KrolBoot.channelList`.)
                local fixed = kind == "channel" and (krol.feature.channelListWithGlobals and KrolBoot.channelNumberWithGlobals(key)
                                                     or krol.feature.channelListWithGroups and KrolBoot.channelNumberWithGroups(key)
                                                     or KrolBoot.channelList and KrolBoot.channelList.numbers[string.upper(key)])
                if fixed then
                    next = next - 1
                    v.number = fixed
                elseif kind == "channel" and (krol.feature.channelUnlistedPast100 or KrolBoot.channelList) then
                    v.number = 100 + next
                end
                -- (Games 22 to 25 and 01R: a pointer's own fields are found whatever their capitals, as its names are
                -- and as the original's flag lookup is: the scripts write a pointer's lit form `hot`, `Hot` and `HOT`
                -- (game 01R's library door, `Cursor.Manipulate.HOT`). Only for names not found as
                -- written.)
                if kind == "cursor" then
                    setmetatable(v, { __index = function(t, f)
                        if type(f) ~= "string" then return nil end
                        local want = string.lower(f)
                        -- (Games 22 to 25 and 01R, as game 01R does: `Regular` is the plain form, and a lit form's
                        -- `Hot` is itself.)
                        if krol.feature.cursorRegularHot and want == "regular" then return t.isHot and Cursor[t.name] or t end
                        if krol.feature.cursorRegularHot and want == "hot" and t.isHot then return t end
                        for name, value in pairs(t) do
                            if type(name) == "string" and string.lower(name) == want then return value end
                        end
                        return nil
                    end })
                end
                byName[key] = v
                local fixedKind = fixed and not KrolBoot.channelList
                                  and (krol.feature.channelListWithGlobals and KrolBoot.channelKindWithGlobals(fixed) or KrolBoot.channelKindWithGroups(fixed))
                if kind == "channel" and fixedKind then
                    channelNames[fixed] = k
                    krol.sound_kind(fixed, fixedKind)
                elseif kind == "channel" and KrolBoot.channelList then
                    -- (Games 26 to 32: the loudness kind by the number until a sound record names its own; see
                    -- `KrolBoot.channelKindOfList`, `KrolBoot.soundRecordKind`.)
                    channelNames[v.number] = k
                    krol.sound_kind(v.number, KrolBoot.channelKindOfList(v.number))
                elseif kind == "channel" then
                    channelNames[v.number] = k
                    -- Voices, music, or effects: by the channel's name, for the three loudness settings.
                    local sort = 2
                    if string.find(key, "voice", 1, true) then sort = 0
                    elseif string.find(key, "music", 1, true) or string.find(key, "theme", 1, true) then sort = 1 end
                    krol.sound_kind(v.number, sort)
                end
            end
            rawset(t, k, v)
            return v
        end,
    })
end
-- (Each channel's loudness kind as last set (0 voices, 1 music, 2 effects), kept for the captions' facts: a caption of
-- a sound on a channel of the voices is words said, on another a sound's; see KrolBoot.captions.)
KrolBoot.soundSorts = {}
do
    local set = krol.sound_kind
    krol.sound_kind = function(channel, sort)
        KrolBoot.soundSorts[channel] = sort
        return set(channel, sort)
    end
end
SoundChannel = named("channel")
Cursor = named("cursor")
Cursor.activePoint = Point:New(-1, -1)
-- (cursorMoveTo: Cursor:MoveTo(point) moves the pointer to a point of the scene.)
if krol.feature.cursorMoveTo then
    rawset(Cursor, "MoveTo", function(_, p) KrolBoot.pointerTo(tonumber(p.x) or 0, tonumber(p.y) or 0) end)
end

