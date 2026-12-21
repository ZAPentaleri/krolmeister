-- Part of the Krolmeister Project (2019-2026).
-- ── a record's fields ─────────────────────────────────────────────────────
local RecordMeta = {}
RecordMeta.__index = function(u, k)
    local r = krol.backing(u)
    -- (A record that is done is no longer active, whatever its test says, as in the original, where "active" answers
    -- "not done, and active". A caption that asks whether its voice line is active goes when the line ends.)
    if k == "active" then
        -- A record asked this before its test has ever been put to it answers that it is: a mini-game counts its
        -- newly made cups by whether they are active, in the frame it makes them; and a room that reads another
        -- record's state while it is being made (by a slip in its script) must be told "active" or it sends the
        -- player into its bonus round again and again. (The answer is a plain yes, not the test's own answer
        -- asked early.)
        -- (A record made with a plain false is not active from the first: there is no test to ask. Game 23's
        -- sound system makes its empty sound buffers so, and reads them at once.)
        if not r.tested then return r.test ~= false and not r.done end
        return r.krolActive and not r.done
    end
    -- (Games 20 to 25, 01R and the second Dossier game: a transformer's transform is where its steps stand now, read at once, not as its last
    -- frame left it: the mosaic sets a piece's place and at once asks where its corner is, to snap it to the board.
    -- From the scripts' use.)
    if krol.feature.transformerMatrixLive and r.kind == "Transformer" and (k == "transform" or k == "blendedTransform") then
        -- (Games 22 to 25 and 01R: `blendedTransform` is the product of the record's own steps each at the value its
        -- blend will end at.)
        if krol.feature.blendedTransformAtBlendEnd and k == "blendedTransform" then
            local m = Matrix.identity
            for i = 1, #(r.steps or {}) do
                local st = r.steps[i]
                m = m * stepMatrix({ kind = st.kind, value = st.blend and st.blend.to or st.value })
            end
            return m
        end
        return transformerMatrix(r)
    end
    -- (Games 22 to 25 and 01R: a summary's `frame` is the facing its node is shown at, as the original's summary
    -- answers;
    -- Game 1R's rooms place things by it. Game 19 the same: its summary answers `frame` with the facing it shows, which
    -- follows its stream's; there it is read only, see the setter below. Games 26 to 32 as game 19.)
    if krol.feature.summaryFrameIsFacing and r.kind == "Summary" and k == "frame" then
        return r.krolStream and (r.krolStream.frame or 0) or 0
    end
    -- (`started`: games 22 to 25, 01R and D01, games 19 to 21 and the second Dossier game set it, see `workStream`. The
    -- other engines answer: once the kind has begun its work, or an Override its first frame.)
    -- (Games 26 to 32 have no such field: what a script set is read back.)
    if k == "started" and not krol.feature.startedFieldSet
       and KrolBoot.forFramework == nil then return (r.started or r.kindBegun) and true or false end
    -- (Game 19: a strip's first frame reads 1 and its last its count where none is given, or -1 and -2 are; see
    -- `KrolBoot.stripStepFirstToLast`. The second Dossier game answers the two so too.)
    if (krol.feature.stripStepsFirstToLast or krol.feature.stripSpanAnswered) and r.kind == "AnimOverlay" and (k == "firstFrame" or k == "lastFrame") then
        local first, last = KrolBoot.stripSpan(r, type(r.sources) == "table" and #r.sources or 0)
        return k == "firstFrame" and first or last
    end
    -- (The second Dossier game: a sound record keeps the names of its sounds in capitals, and so gives them back,
    -- one name alone or a new list of them.)
    if krol.feature.soundNamesUpper and k == "sounds" and r.kind == "Sound" then
        local v = r.sounds
        if type(v) == "string" then return string.upper(v) end
        if type(v) == "table" then
            local out = {}
            for i, name in ipairs(v) do out[i] = type(name) == "string" and string.upper(name) or name end
            return out
        end
        return v
    end
    local v = r[k]
    if v ~= nil then return v end
    -- (Games 26 to 32: a text's laid-out bounds, see `KrolBoot.textBounds` in framework/12_bitmap_text.lua.)
    if k == "bounds" and r.kind == "Text" and KrolBoot.textBounds then return KrolBoot.textBounds(r) end
    -- (A transformer's step is read by its name: its value now.)
    if r.stepNamed and r.stepNamed[k] then
        local sv = r.stepNamed[k].value
        -- (Games 26 to 28: a translation's or scale's value has w 1.)
        if type(sv) == "table" and krol.feature.vectorMadeWOne then return Vector:New(sv.x, sv.y, 0, 1) end
        if type(sv) == "table" then return Vector:New(sv.x, sv.y) end
        return sv
    end
    -- A movie's last frame (or, games 22 to 25 and 01R, its number of frames) is asked for before it has played: it is
    -- opened to learn how long it is.
    if (k == "lastFrame" or k == "frames") and r.kind == "Movie" and r.movie and not r.movieId and not r.kindBegun then
        r.kindBegun = true
        r.filmVolume = KrolBoot.filmVolume(r)
        r.movieId, r.frames, r.frameMs, r.krolFilmWidth, r.krolFilmHeight, r.filmRateNum, r.filmRateDen = krol.movie_open(r.movie, r.filmVolume)
        KrolBoot.filmSize(r)
        r.at = 0
        if r.movieId then
            KrolBoot.movieSpan(r)
            if k == "lastFrame" and r.lastFrame ~= nil then return r.lastFrame end
            return k == "frames" and r.frames or r.frames - 1
        end
        krol.log("no movie named " .. tostring(r.movie))
        r.done = true
        return 0
    end
    if k == "lastFrame" and r.kind == "Movie" and r.frames then return r.frames - 1 end
    if k == "frames" and r.kind == "Movie" then return 0 end
    -- (A timer's progress, from 0 to 1, and its time run: see `work.Timer`.)
    if r.kind == "Timer" and k == "t" then return KrolBoot.timerProgress(r) end
    if k == "firstFrame" and r.kind == "Movie" then return 0 end
    -- (A movie or a strip of frames not yet begun is at its first frame: the later games' scripts compare it with
    -- numbers from the start.)
    if k == "frame" and r.kind == "Movie" then return tonumber(r.firstFrame) or 0 end
    if k == "frame" and r.kind == "AnimOverlay" then
        -- (Games 26 to 32: counted from one, the first frame -1 being 1; see `krol.stepAnimOverlay`.)
        local first = tonumber(r.firstFrame)
        if KrolBoot.forFramework ~= nil and (first == nil or first == -1) then return 1 end
        if krol.feature.stripStepsFirstToLast then return (KrolBoot.stripSpan(r, 0)) end
        return first or (krol.feature.stripFrameDefaultOne and 1 or 0)
    end
    -- (A strip's number of pictures, and its rate where it was given none: game 22 times its mice and
    -- dogs by them. The names are the original's; the rate's default is the one `work.AnimOverlay` plays at.)
    if k == "frames" and r.kind == "AnimOverlay" then return type(r.sources) == "table" and #r.sources or 0 end
    if k == "fps" and r.kind == "AnimOverlay" then return 15 end
    if k == "timeMultiplier" and r.kind == "Transformer" then return 1 end
    -- (Games 22 to 25 and 01R: only movies and strips of frames have Pause and Play.)
    if krol.feature.pauseOnlyFilms and (k == "Pause" or k == "Play") and r.kind ~= "Movie" and r.kind ~= "AnimOverlay" then return nil end
    return Methods[k]
end
RecordMeta.__newindex = function(u, k, v)
    local r = krol.backing(u)
    -- (A transformer's step is set by its name, at once.)
    if r.stepNamed and r.stepNamed[k] then
        local st = r.stepNamed[k]
        -- (Games 22 to 25 and 01R: a step being blended cannot be set by its name, an error.)
        if krol.feature.blendingStepLocked and st.blend then error("a transformer's step cannot be set while it blends", 2) end
        st.value = transformerValue(st.kind, v)
        st.blend = nil
        -- (Games 26 to 28: the record's stage fields are written at once.)
        if krol.feature.stageFieldsWritten then KrolBoot.writeStageFields(u, r) end
        return
    end
    -- (Games 22 to 25 and 01R: setting a summary's `frame` turns its node to that facing, as the original does, if the
    -- film has that frame. Game 19's summary has no such field to set: what a script gives is kept as any other field,
    -- and `frame` still reads the facing.)
    if krol.feature.summaryFrameSettable and r.kind == "Summary" and k == "frame" then
        local n, f = tonumber(r.bgFrames) or 0, tonumber(v)
        if r.krolStream and f and (n == 0 or (f >= 0 and f < n)) then r.krolStream.frame = math.floor(f) end
        return
    end
    -- (Games 20 to 25, 01R and the second Dossier game, as the original does: a plain yes or no given as "active" is the record's answer at
    -- once, read back so in the same moment; only a test function waits for the record's next asking. The original
    -- keeps the answer in the field such a value sets. Game 25's password grid toggles its buttons' lights so and
    -- counts them on the spot.
    -- The change is told as an activation or deactivation at the next asking.)
    if k == "active" and krol.feature.activeBooleanAtOnce and type(v) == "boolean" and r.tested then
        if r.wasActive == nil then r.wasActive = r.krolActive end
        r.krolActive = v
    end
    if k == "active" then r.test = v else r[k] = v end
end
-- (The plain reading and writing of a record's fields is done by the engine itself, for speed; the two functions
-- above are kept for "active" and for a field the record does not have. Games 26 to 32 put their own in front of
-- them, see framework/16_record_field_access.lua.)
KrolBoot.recordReader, KrolBoot.recordWriter = RecordMeta.__index, RecordMeta.__newindex
krol.record_meta(RecordMeta, RecordMeta.__index, RecordMeta.__newindex, nil, krol.feature.soundNamesUpper and { sounds = true } or nil)

