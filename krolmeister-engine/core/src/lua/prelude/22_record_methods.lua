-- Part of the Krolmeister Project (2019-2026).
-- ── records' methods ──────────────────────────────────────────────────────
-- A record is an object of the engine's (the scripts test that it is one) with its fields in a table of
-- its own. Its "active" is two things: what a script gives it is the test, a function or a plain yes or
-- no; what a script reads from it is whether the test held at the last asking.
local Methods = {}
function Methods:Reset(config)
    local r = krol.backing(self)
    -- (Games 22 to 25 and 01R, as the original resets a record: an overlay, a transformer, a particle or a summary
    -- record cannot be reset, an error; a text record puts back the rectangle, yOffset and yVelocity it was made with,
    -- its scrolling starting over; a sound picks again among its sounds (as it begins anew); only an Override is told
    -- `OnReset`, with itself alone.) (Games 19, 20 and 21 and the second Dossier game: no kind puts back what it was
    -- made with; a text puts back its rectangle and offsets; a summary, an overlay and a conversation cannot be reset,
    -- an error, and in game 21 a particle record too.)
    local noReset = nil
    if krol.feature.resetRefusesTransformer then noReset = { Overlay = true, Transformer = true, Particle = true, Summary = true }
    elseif krol.feature.resetRefusesConvo then noReset = { Summary = true, Overlay = true, Convo = true }
    elseif krol.feature.resetRefusesConvoAndParticle then noReset = { Summary = true, Overlay = true, Convo = true, Particle = true } end
    if noReset then
        if noReset[r.kind] then error(KrolBoot.programWord("reset-errors", "refused", "this record cannot be reset"), 2) end
        if r.kind == "Text" and r.madeWith then
            for _, k in ipairs({ "onScreen", "yOffset", "yVelocity" }) do r[k] = r.madeWith[k] end
        end
    end
    -- (Not in games 26 to 32: each kind's reset clears its own marks and begins its work again, then the base reset
    -- (the start mark cleared, the record made active, OnReset); no kind gives back what it was made with.) (Not in
    -- games 22 to 25 and 01R: its scripts set a record's fields and then restart it, a talking sheet's name and a
    -- voice's sound so in every conversation, and count on the new ones standing.) (Nor in the first Dossier game: no
    -- kind puts back what it was made with, a text only its rectangle and offsets; a summary, a flashlight, a
    -- conversation and an overlay cannot be reset, an error. Which of the original's kinds are those four follows from
    -- what each kind's reset does.)
    if krol.feature.resetRefusesFlashlight then
        if r.kind == "Summary" or r.kind == "Flashlight" or r.kind == "Convo" or r.kind == "Overlay" then error(KrolBoot.programWord("reset-errors", "refused", "this record cannot be reset"), 2) end
        if r.kind == "Text" and r.madeWith then
            for _, k in ipairs({ "onScreen", "yOffset", "yVelocity" }) do r[k] = r.madeWith[k] end
        end
    end
    if r.madeWith and krol.feature.resetRestoresMaking and KrolBoot.forFramework == nil then
        for k, v in pairs(r.madeWith) do
            if k == "active" then r.test = v else r[k] = v end
        end
    end
    r.done = false
    -- (The second Dossier game: a reset leaves a record held or going on as it was; only its own Pause and Play, and a
    -- film's stop at its last frame, change that.)
    if not krol.feature.resetKeepsPaused then r.paused = false end
    r.toldDone = false
    r.went = false
    r.clockRun = 0  -- (its clock's time run, at 0 again: see `KrolBoot.clockStep`)
    -- (Games 20 to 25, 01R and the second Dossier game: a movie reset is at its first frame again, unless a script then names another; see
    -- `work.Movie`.)
    if krol.feature.movieResetToFirstFrame and r.kind == "Movie" then r.frame, r.shownFrame = nil, nil end
    -- (Games 19 to 21: a sound reset has its `endTime` 0 again.)
    if krol.feature.soundEndTime and r.kind == "Sound" then r.endTime = 0 end
    -- (The record's script may want to know: the sparkle's sound starts the sparkles so.)
    if type(r.OnReset) == "function" and (not krol.feature.onResetOverrideOnly or r.kind == "Override") then r.OnReset(self) end
    if KrolBoot.forFramework == nil then r.started = false end  -- (games 26 to 32: no such field, line 355)
    r.kindBegun = false
    r.krolUnplayed, r.krolUnplayedHeld, r.krolEndsAtStart = nil, nil, nil
    r.ranOnce = false
    if r.kind == "Timer" then KrolBoot.timerReset(self, config) end
    -- (Games 26 to 32: a talking sheet's reset loads the sheet it names at once, at its first frame; one held straight
    -- after, as a conversation's fidget holds its first picture between lines, shows that frame.)
    if r.kind == "Xsheet" and krol.feature.sheetLoadsAtReset then KrolBoot.loadSheet(r) end
end

-- A movie or a strip of frames can be held where it is and let go on again. (The game's scrolling script holds
-- every background that can be held.)
function Methods:Pause() krol.backing(self).paused = true end
function Methods:Play() krol.backing(self).paused = false end

-- A scripted record says it has finished by calling this (the game's panel script does so when its time is up).
function Methods:Done()
    local r = krol.backing(self)
    r.done = true
    -- (Its own OnDone is then called, once: the close-up is closed so.)
    if type(r.OnDone) == "function" and not r.toldDone then
        r.toldDone = true
        r.OnDone(self)
    end
    return true
end

