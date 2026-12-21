-- Part of the Krolmeister Project (2019-2026).
-- ── the timer (games 22 to 25 and 01R: game 24 on) ──────────────────────────
-- As the original does: a timer made with `duration` runs that many seconds; one made with `minDuration` and
-- `maxDuration` runs a time picked between them each time it starts; one with no time at all is done at once. One made
-- with `lastFrame` counts frames instead, from `firstFrame` at `fps` (15 if not given), `maxPlays` times round. While
-- active it counts on, `Run(this, elapsed, frameTime)` is called each frame, and it is done when its time is up. Its
-- `t` is how far it has gone, from 0 to 1. (Games 22 to 32 and 01R, at `KrolBoot.timerWork`. Games 19, 20, 21 and
-- the Dossier games have no timer kind at all, and no script of theirs makes one.) (Games 26 to 32: the timer of games 22 to
-- 25 and 01R, game 24's in games 26 to 31 and in game 32 by its texts and fields; the rules below serve them all
-- through `krol.feature.timerPlayRules`.)
function KrolBoot.timerStart(r)
    r.elapsed, r.plays, r.clockRun = 0, 0, 0
    -- (Games 22 to 32 and 01R, as game 24 does: plays are counted from one.)
    if krol.feature.timerPlayRules then r.plays, r.playTime = 1, 0 end
    if r.lastFrame ~= nil then
        r.firstFrame = tonumber(r.firstFrame) or 0
        r.frame = r.firstFrame
        r.fps = tonumber(r.fps) or 15
        r.span = nil
        return
    end
    local lo = tonumber(r.duration or r.minDuration) or 0
    local hi = tonumber(r.duration or r.maxDuration) or lo
    r.span = lo + (hi - lo) * math.random(0, 32767) / 32767
    -- (Games 26 to 32: a timer of a time is one play of one frame at one over that time a second, which a later
    -- count of frames goes on from.)
    if krol.feature.timerRestartKeepsPlays then
        r.maxPlays = 1
        if r.span ~= 0 then r.fps = 1 / r.span end
    end
    -- (Games 22 to 25 and 01R: not done until its first frame's work; see `work.Timer`.)
    if r.span <= 0 and not krol.feature.timerNoTimeDoneByWork then r.done = true end
end
function KrolBoot.timerProgress(r)
    if r.span == nil and r.lastFrame == nil then KrolBoot.timerStart(r) end
    -- (Games 22 to 32 and 01R, as game 24 does: a frame-counting timer's `t` is how far its present play has gone, its
    -- frames counted with the fraction of the frame now showing, plus its first frame (added, as the original does),
    -- over the frames of one play; 0 for one that counts without end.)
    if krol.feature.timerPlayRules and r.lastFrame ~= nil and not r.span then
        local last = tonumber(r.lastFrame) or 0
        if last == -1 then return 0 end
        local first = tonumber(r.firstFrame) or 0
        local length = last - first + 1
        if length <= 0 then return 1 end
        return math.max(0, math.min(1, (KrolBoot.timerCount(r) + first) / length))
    end
    if r.span then
        if r.span <= 0 then return 1 end
        return math.min(1, (r.elapsed or 0) / r.span)
    end
    local len = (tonumber(r.lastFrame) or 0) - (r.firstFrame or 0)
    if len <= 0 then return 1 end
    return math.max(0, math.min(1, ((r.frame or 0) - (r.firstFrame or 0)) / len))
end
-- (A timer reset or restarted may be given its new times: the recyclers reset theirs to no time at all.)
function KrolBoot.timerReset(u, config)
    local r = krol.backing(u)
    if type(config) == "table" then
        -- (Games 26 to 32: the new times are read from the table given, a time first, then a time between two, then
        -- a count of frames; a count of frames begins at play 1 and keeps the timer's rate and number of plays where
        -- the table gives none. Games 29 to 32: and from frame 0 where it gives no first frame.)
        if krol.feature.timerRestartKeepsPlays then
            if config.duration ~= nil or config.minDuration ~= nil then
                r.lastFrame = nil
            elseif config.lastFrame ~= nil and krol.feature.timerRestartFromZero and config.firstFrame == nil then
                r.firstFrame = 0
            end
        end
        for k, v in pairs(config) do
            if k == "active" then r.test = v else r[k] = v end
        end
    end
    r.span = nil
    KrolBoot.timerStart(r)
end

