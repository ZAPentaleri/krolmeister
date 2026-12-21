-- Part of the Krolmeister Project (2019-2026).
-- ── a film's frame step (games 26 and 27) ─────────────────────────────────────────────────────────────────────
-- Games 26 and 27 with their Bink library: a film has no rate of its own record; each frame the film asks Bink whether
-- its next frame is due, and steps one frame at most if so. Bink's clock: from its start (set at the first asking, and
-- again after a seek, a rewind or a loop) the n-th frame is due n x 1000 x den / num whole milliseconds later, by the
-- file's own rate num / den; a film whose rate is 0 has every frame due. Game 27's library only: a frame found due more
-- than four frame times late (twice Bink's two-frame allowance, in whole milliseconds) starts the clock again at the
-- next asking, so a slow stretch is not caught up beyond that; game 26's (an older build) has no such restart and
-- catches up one frame a frame however late. (A film with a sound track keeps to its track instead; no film of 26 or 27
-- has one.) The clock runs only while the film plays (`r.at`). Answers the frame's place in the film's span; nil for
-- the other games.
function KrolBoot.filmBinkStep(r, stepped)
    if not krol.feature.filmBinkClock then return nil end
    local s = r.krolBinkClock
    if not s or r.at ~= s.at + stepped then
        s = { idx = math.floor(r.at / r.frameMs) }
        r.krolBinkClock = s
    end
    s.at = r.at
    if not s.start then s.start, s.n = r.at, 1 end
    if stepped <= 0 then return s.idx end
    local num, den = r.filmRateNum, r.filmRateDen
    local due, allowance
    if num == nil then
        due, allowance = s.n * r.frameMs, 2 * r.frameMs
    elseif num == 0 then
        due, allowance = 0, math.huge  -- (the clock is not read at all then)
    else
        due, allowance = math.floor(s.n * 1000 * den / num), math.floor(2000 * den / num)
    end
    local late = r.at - s.start - due
    if late < 0 then return s.idx end
    s.idx, s.n = s.idx + 1, s.n + 1
    if krol.feature.filmClockRestartsLate and late > 2 * allowance then s.start = nil end
    return s.idx
end

