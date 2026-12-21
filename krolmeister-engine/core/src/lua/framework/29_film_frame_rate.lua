-- Part of the Krolmeister Project (2019-2026).
-- ── a film's frames a second (games 28 to 32) ──────────────────────────────────────────────────────────────
-- Games 28 to 32 alike: a film's frames are counted by the record's own frame clock at `framerate` frames a second (15
-- unless the making table gives a number; another kind is the original's field error), not at the film file's own rate;
-- the film is shown at the clock's frame. A setting (Lua's number check, its argument error for the value's place) and
-- the making both hold it to 0 at the least; a reading answers it. A change leaves the clock's frame and its time into
-- that frame as they are. At a rate of 0 the clock stands: the film stays at its frame, never done, while the rate is
-- 0.
function KrolBoot.filmRateMade(r)
    local v = rawget(r, "framerate")
    rawset(r, "framerate", nil)
    if v ~= nil and type(v) ~= "number" then KrolBoot.scriptError(word("game-save", "field_type", "a field is of the wrong kind")) end
    r.krolFps = math.max(v or 15, 0)
end
function KrolBoot.filmRateSet(r, v)
    local n = tonumber(v)
    if n == nil then
        local _, why = pcall(KrolBoot.typeError, -2, 3, "?", "number", v, true)
        KrolBoot.scriptError(why)
    end
    r.krolFps = math.max(n, 0)
end
-- (Each frame before the film's work: its frame time made the clock's, its time into the frame kept; at a rate of 0
-- the time the film's work is about to add taken back first, so that it stands.)
function KrolBoot.filmRateTick(r, dt)
    local fps = r.krolFps or 15
    if fps <= 0 then
        if KrolBoot.works(r) and r.at and not r.startedNow and not r.done and not r.paused then r.at = r.at - dt end
        return
    end
    if not r.frameMs then return end
    local ms = 1000 / fps
    if r.frameMs == ms then return end
    if r.at then
        local whole = math.floor(r.at / r.frameMs)
        r.at = whole * ms + (r.at - whole * r.frameMs)
    end
    r.frameMs = ms
end

