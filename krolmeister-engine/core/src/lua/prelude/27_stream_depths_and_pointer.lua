-- Part of the Krolmeister Project (2019-2026).
-- ── the streams' depths and the pointer ───────────────────────────────────
-- How near a stream's records lie, as a share added to each record's own depth, and a record's own depth. The
-- other games: the k-th stream's records in a band of their own, a million apart. Games 22 to 25 and 01R: every stream
-- lies on the scene side at -1, a stream begun with captureInput 10 above the nearest such stream before it (10, 20 and
-- on);
-- each scene 1 above its stream, and a record's own depth kept between -1 and 8.9. So the records of the plain streams
-- lie among one another by their own depth, and those of a capturing stream above them all. The first Dossier game:
-- every stream it begins is given the same key in the stack's map, so the records of all its streams lie in one list
-- by their own depth, with no share for the stream. Games 19 and 20: each stream's records in its layer, a million
-- apart (layer 0 for every stream not taking the input; see `krol.feature.streamInputLayers`).
function KrolBoot.streamShare(k)
    if krol.feature.streamsShareOneDepth then return 0 end
    if krol.feature.streamInputLayers then return (streams[k] and streams[k].layer or 0) * 1e6 end
    if not krol.feature.captureStreamBands then return k * 1e6 end
    local st, band = streams[k], 0
    if not (st and st.holdsMain) then return 0 end
    for i = 1, k do
        if streams[i].holdsMain and not streams[i].ended then band = band + 10 end
    end
    return band
end
function KrolBoot.ownDepth(r)
    local z = tonumber(r.z) or 0
    if krol.feature.ownDepthClamped then return math.max(-1, math.min(8.9, z)) end
    return z
end
-- The nearest stream taking the input, below which no stream hears the pointer (nil when none takes it): games 21 to 25,
-- 01R and the second Dossier game, the last such in the list; games 19 and 20, the highest layer taking the input,
-- given as its share of depth (see `krol.feature.streamInputLayers`). `withPaused`: a paused one counts too.
function KrolBoot.captureFrom(withPaused)
    if not krol.feature.inputCapture then return nil end
    for k = #streams, 2, -1 do
        local st = streams[k]
        if st.holdsMain and not st.ended and st.scene ~= "" and (withPaused or not st.paused) then
            if not krol.feature.streamInputLayers then return k end
            local top = KrolBoot.streamShare(k)
            for j = k - 1, 2, -1 do
                local o = streams[j]
                if o.holdsMain and not o.ended and o.scene ~= "" and (withPaused or not o.paused) then
                    top = math.max(top, KrolBoot.streamShare(j))
                end
            end
            return top
        end
    end
    return nil
end
-- Whether the k-th stream hears the pointer, `from` given by `KrolBoot.captureFrom`.
function KrolBoot.hears(k, from)
    if from == nil then return true end
    if krol.feature.streamInputLayers then return KrolBoot.streamShare(k) >= from end
    return k >= from
end

AR = setmetatable({}, {
    __index = function(t, kind)
        -- A kind of record with nothing built behind it yet: it is kept, and tested, and does nothing.
        note("AR:" .. tostring(kind))
        local f = function(self, config) return record(kind, config) end
        rawset(t, kind, f)
        return f
    end,
})
for _, kind in ipairs({ "Summary", "Movie", "Sound", "NavLogic", "Overlay", "Override", "Text", "AnimOverlay", "Particle", "Flashlight", "Xsheet", "Transformer", "Physics", "Timer" }) do
    AR[kind] = function(self, config) return record(kind, config) end
end
-- (Games 22 to 25 and 01R: a text record given `useBackground` true whose words are not laid left and top on one
-- unwrapped line is refused as it is made, with the game's error (packager rule "text"; see `draw.Text`). Game 19 the
-- same: the same test of the text's laying out and error; games 20 and 21 and both Dossier games the same.
-- `krol.feature.textBackgroundAlignChecked`: the engines that read it.)
if krol.feature.textBackgroundAlignChecked then
    AR.Text = function(self, config)
        if type(config) == "table" and config.useBackground == true then
            local how = type(config.font) == "table" and config.font or {}
            if (how.horzAlign or "left") ~= "left" or (how.vertAlign or "top") ~= "top" or how.wrap ~= false then
                local w = krol.program_text("text", "background_align")
                -- (Raised from the original's own maker, so with no place in a script.)
                error((w ~= nil and w ~= "") and w or "a text with a background is laid left and top on one line", 0)
            end
        end
        return record("Text", config)
    end
end
-- (Games 30 to 32's Process record is built (see `KrolBoot.kindStart.Process`): its maker is made here, so that the
-- log does not name it among the kinds with nothing behind them.)
if krol.feature.processRecord then
    AR.Process = function(self, config) return record("Process", config) end
end
-- (Games 22 to 25 and 01R, as the original does: a record's field as its script gave it, not as it reads now: for
-- "active", the test itself rather than its last answer. Game 24 keeps a room's films' fields so, to give them
-- back later.)
function AR:GetActualField(u, field)
    local r = krol.backing(u)
    if field == "active" then return r.test end
    return r[field]
end

