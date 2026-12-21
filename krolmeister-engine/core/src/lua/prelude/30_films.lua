-- Part of the Krolmeister Project (2019-2026).
-- ── films ─────────────────────────────────────────────────────────────────
-- (Games 22 to 25 and 01R, as games 22 and 24 do: as a film is opened, the first and last frames its script
-- names are fitted to the film: -1 is its first picture, -2 its last, any other number below zero its first, and a
-- number past its end its last. They read back so, and the film counts only to that last frame.)
KrolBoot.kindStart = {}  -- (a kind's own start on its record's first active frame, where it has one)
function KrolBoot.movieFrame(v, frames, default)
    v = tonumber(v)
    if v == nil then return default end
    v = math.floor(v)
    if v == -2 then return frames - 1 end
    if v < 0 then return 0 end
    return math.min(v, frames - 1)
end
function KrolBoot.movieSpan(r)
    if not krol.feature.movieSpanFitted or not r.frames or r.frames < 1 then return end
    r.firstFrame = KrolBoot.movieFrame(r.firstFrame, r.frames, 0)
    r.lastFrame = KrolBoot.movieFrame(r.lastFrame, r.frames, r.frames - 1)
end

-- (The film's own size, kept for games 26 to 32 only, whose film takes it in place of an empty onScreen: see
-- draw.Movie.)
function KrolBoot.filmSize(r)
    if not krol.feature.filmOwnSize then r.krolFilmWidth, r.krolFilmHeight = nil, nil end
    -- (Games 30 to 32: a Bink 2 film keeps its place on the screen at the end of its file; see draw.Movie.)
    r.krolFilmPlace = nil
    if krol.feature.filmPlaceAtEnd and r.movieId and type(r.movie) == "string" then
        local left, top, right, bottom = krol.film_place(r.movie)
        if left then r.krolFilmPlace = { left, top, right, bottom } end
    end
end

-- `KrolBoot.closeFilm(r)`: the film a movie record has open (from an earlier start) closed, its sound track with it.
function KrolBoot.closeFilm(r)
    if r.movieId then krol.movies_close(r.movieId) end
    r.movieId = nil
end
-- A movie's own start, on its first active frame: it is opened, the film of an earlier start (a restart) closed first.
-- (Games 22 to 25 and 01R do it before the record's script `RunOnce`: see `workStream`.)
function KrolBoot.kindStart.Movie(u, r)
    r.kindBegun = true
    r.startedNow = true
    r.filmVolume = KrolBoot.filmVolume(r)
    KrolBoot.closeFilm(r)
    r.movieId, r.frames, r.frameMs, r.krolFilmWidth, r.krolFilmHeight, r.filmRateNum, r.filmRateDen = krol.movie_open(r.movie, r.filmVolume)
    KrolBoot.filmSize(r)
    r.at = 0
    if r.movieId then
        KrolBoot.movieSpan(r)
        return
    end
    krol.log("no movie named " .. tostring(r.movie))
    r.done = true
    if krol.feature.missingMovieTellsDone and type(r.OnDone) == "function" and not r.toldDone then
        r.toldDone = true
        r.OnDone(u)
    end
end

function work.Movie(u, r, dt)
    if not KrolBoot.works(r) then return end
    if not r.kindBegun then KrolBoot.kindStart.Movie(u, r) end
    local stepped = 0
    if r.startedNow then
        r.startedNow = nil
    elseif not r.done and not r.paused then
        stepped = KrolBoot.clockStep(r.at, dt)  -- (games 26 and 27: the first step 0.016 s)
        r.at = r.at + stepped
    end
    if not r.movieId then return end
    local first = r.firstFrame or 0
    local last = tonumber(r.lastFrame) or (r.frames - 1)
    -- (Games 22 to 25 and 01R: a frame the script names after the film was opened is fitted to the film the same way:
    -- see `KrolBoot.movieSpan`.)
    if krol.feature.movieSpanFitted then
        first = KrolBoot.movieFrame(first, r.frames, 0)
        last = KrolBoot.movieFrame(last, r.frames, r.frames - 1)
    end
    -- (Games 20 to 25, 01R and the second Dossier game: a frame a script writes is gone to, and the movie goes on from there, or is held there
    -- while paused. Game 23's lively people and its robot cat stand still between their moves so: the movie is reset,
    -- told its last frame and paused. Without this the cat jumped back to its first frame each time it stood.)
    if krol.feature.movieFrameWritable and tonumber(r.frame) and r.frame ~= r.shownFrame then
        r.at = (math.max(first, math.min(last, tonumber(r.frame))) - first) * r.frameMs
    end
    -- (Games 26 and 27 step a film by their Bink library's clock: see `KrolBoot.filmBinkStep`.)
    local frame = first + (KrolBoot.filmBinkStep and KrolBoot.filmBinkStep(r, stepped) or math.floor(r.at / r.frameMs))
    local told = false
    if frame > last then
        if r.loop then
            r.at = 0
            frame = first
        elseif r.pauseOnLastFrame then
            -- (Held on its last frame it is paused and not done, as an animated picture is: the scripts read
            -- "paused" of such movies to know they have played through.)
            -- (Its frame is set before its OnPause is told, which may restart it.)
            frame = last
            r.frame, r.shownFrame = frame, frame
            told = true
            KrolBoot.holdSelf(u, r)
        else
            frame = last  -- it stays on its last frame, and says it is done
            r.frame, r.shownFrame = frame, frame
            told = true
            KrolBoot.endSelf(u, r)
        end
    end
    if not told then
        r.frame = frame
        r.shownFrame = frame
    end
    -- (A film with its own sound track (`KrolBoot.filmVolume`): the track sounds while the film plays, paused with it,
    -- and is moved to the film's place at every seek, rewind and loop, as Bink keeps it with the film in games 28 and
    -- the second Dossier game.)
    if r.filmVolume then
        local jumped = r.krolTrackAt == nil or r.at ~= r.krolTrackAt + stepped
        krol.movie_track(r.movieId, not r.done and not r.paused, jumped and (first * r.frameMs + r.at) or nil)
        r.krolTrackAt = r.at
    end
    -- (Games 19 to 25, 01R and the second Dossier game: its own OnDone is then called, once, as a sound's is: game 23's haunting in the baths
    -- sets its flag so, and game 19's printing press its print rolled and dried. The first Dossier game too: a movie at its end, not held on its last frame, is made done and
    -- told so.)
    if r.done and krol.feature.movieTellsDone and type(r.OnDone) == "function" and not r.toldDone then
        r.toldDone = true
        r.OnDone(u)
    end
end

