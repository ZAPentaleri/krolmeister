-- Part of the Krolmeister Project (2019-2026).
-- ── making records ────────────────────────────────────────────────────────
-- A record is active unless it has a test of its own that says otherwise; which record made it has nothing to
-- do with it. (As the original does: a record starts active, and each frame its "active" function is
-- asked if it has one. What clears a room's tutorial's screen-wide place is that a place is done
-- once it is clicked: one left over takes a single click and is gone.)
-- An overlay's default rectangles for what it shows (left, top, right, bottom of its source, then of its onScreen): see
-- krol.image_default_rects; games 30 to 32's Bink 2 film, its own place kept at the end of its file and its source that
-- place's size from the frame's top left.
function KrolBoot.defaultRects(name)
    if krol.feature.filmPlaceAtEnd then
        local left, top, right, bottom = krol.film_place(name)
        if left then return { 0, 0, right - left, bottom - top, left, top, right, bottom } end
    end
    return { krol.image_default_rects(name) }
end
local function record(kind, config)
    -- (`krolActive`, the record's last answer to its test, is this project's own field and named so that no script's
    -- field takes its place: game 21's starburst puzzle keeps a table of its own as `isActive` on its record, which
    -- the original keeps among the script's fields.)
    local r = { kind = kind, done = false, krolActive = false, started = false, ranOnce = false }
    -- (Games 26 to 32: no record has a `started` field.)
    if KrolBoot.forFramework ~= nil then r.started = nil end
    for k, v in pairs(config or {}) do
        if k == "active" then
            r.test = v
        else
            r[k] = v
        end
    end
    r.madeWith = {}
    for k, v in pairs(config or {}) do r.madeWith[k] = v end
    if r.test == nil then r.test = true end
    if r.z == nil then r.z = Z ~= nil and Z.middle or 0 end
    -- (Not a transformer of games 20 to 25, 01R or the second Dossier game: its transform is worked out from its steps whenever read (see `RecordMeta`), and
    -- a field kept on the record would be found first; game 25's map reads its camera's so as it is made.)
    if r.transform == nil and not (krol.feature.transformerMatrixLive and kind == "Transformer") then r.transform = Matrix.identity end
    if kind == "Particle" then
        r.count = 0
        r.particles = {}
        r.owed = 0
        -- (Games 20 to 25, 01R and the second Dossier game's brush reads its step before it has run: see the specks' stages.)
        if krol.feature.particleTimestepPreset and r.timestep == nil then r.timestep = 1 / 30 end
        -- (Game 22's stages come as a list in the record's making: see `KrolBoot.stagesFromList`.)
        if krol.feature.particleStagesList and type(r.stages) == "table" then KrolBoot.stagesFromList(r) end
    end
    if kind == "Timer" then KrolBoot.timerStart(r) end
    -- (Games 20 and 21: a sound record's `endTime` is 0 as it is made, and as it starts the scene's time plus its
    -- sound's length (0 for none); game 20's theme manager's faders and game 21's gossip faders read it.)
    if kind == "Sound" and krol.feature.soundEndTime then r.endTime = 0 end
    -- (Games 22 to 25 and 01R: a sound made without a channel is an error as it is made. Games 19, 20 and 21 and the
    -- two Dossier games the same: the making reads `channel` by Lua's own check of the channel's type; none of them
    -- reads a `channelType`. The field is pushed and checked at the stack's top, so the Lua library's argument error
    -- names place -1, one less for the method call AR:Sound, the maker's name and the channel's registered type name
    -- (packager "types").)
    if kind == "Sound" and krol.feature.soundNeedsChannel
       and not (type(r.channel) == "table" and r.channel.kind == "channel") then
        local v = r.channel
        error(string.format("bad argument #%d to '%s' (%s expected, got %s)", -2, kind,
                            KrolBoot.typeName("sound_channel", "SoundChannel"), isValue(v) and "userdata" or type(v)), 3)
    end
    -- (Games 31 and 32: an overlay made without a source or an onScreen takes its picture's own for each one missing:
    -- a picture's whole source and the place its entry keeps, a film's whole frame at the origin; see DefaultRects.)
    if kind == "Overlay" and krol.feature.overlayRectsFromPicture and type(r.ovl) == "string" and r.ovl ~= ""
       and (r.source == nil or r.onScreen == nil) then
        local v = KrolBoot.defaultRects(r.ovl)
        if r.source == nil then r.source = Rect:New(v[1] or 0, v[2] or 0, v[3] or 0, v[4] or 0) end
        if r.onScreen == nil then r.onScreen = Rect:New(v[5] or 0, v[6] or 0, v[7] or 0, v[8] or 0) end
    end
    KrolBoot.madeCount = (KrolBoot.madeCount or 0) + 1
    r.madeOrder = KrolBoot.madeCount  -- (the order records were made in, across every stream)
    local u = krol.object(r, RecordMeta)
    records[#records + 1] = u
    return u
end

