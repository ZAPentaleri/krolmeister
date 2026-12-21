-- Part of the Krolmeister Project (2019-2026).
-- ── the timer's frame ─────────────────────────────────────────────────────
-- A timer counts on while active and not held, its own script told each frame; see `KrolBoot.timerStart`.
-- (Games 22 to 25 and 01R, as game 24 does: a frame-counting timer counts the frames of its present play at its
-- rate, with the fraction of the frame now showing, kept just short of the frame after its last.)
function KrolBoot.timerCount(r)
    local pos = (r.playTime or 0) * (tonumber(r.fps) or 15)
    local last = tonumber(r.lastFrame) or 0
    if last == -1 then return pos end
    local inner = math.max(last - (tonumber(r.firstFrame) or 0), 0)
    return math.min(pos, inner + 1 - 1e-9)
end
-- (Games 22 to 25 and 01R, as game 24 does, a timer that counts frames: its `frame` is the whole frames of the
-- present play counted from its first frame, held at its last; a play is over once a whole frame past its last
-- would show, one frame after the count reaches its last; then, unless it has played `maxPlays` times (none
-- meaning without end), the next play begins from its first frame with the time left over carried into it. It is
-- done when its last play is over; its last frame -1 counts without end. `Run` is told the time of the present
-- play, and from the second play on that play's number times one play's length besides (the original multiplies
-- so). A timer given a duration is one frame of that length, done when the time is up.)
function KrolBoot.timerWork(u, r, secs)
    if r.lastFrame == nil then
        r.playTime = (r.playTime or 0) + secs
        r.elapsed = r.playTime
        if r.span and r.playTime >= r.span then r.done = true end
        return
    end
    local fps = tonumber(r.fps) or 15
    local first, last = tonumber(r.firstFrame) or 0, tonumber(r.lastFrame) or 0
    r.playTime = (r.playTime or 0) + secs
    if last == -1 then
        r.frame = first + math.floor(r.playTime * fps)
        r.elapsed = r.playTime
        return
    end
    local inner = math.max(last - first, 0)
    local playLength = (inner + 1) / (fps > 0 and fps or 15)
    local maxPlays = tonumber(r.maxPlays) or 0
    while math.floor(r.playTime * fps) > inner do
        if maxPlays ~= 0 and (r.plays or 1) >= maxPlays then
            r.done = true
            break
        end
        r.plays = (r.plays or 1) + 1
        r.playTime = r.playTime - playLength
    end
    r.frame = math.min(last, first + math.floor(math.min(r.playTime * fps, inner + 1 - 1e-9)))
    local plays = r.plays or 1
    r.elapsed = (plays >= 2 and plays * playLength or 0) + math.min(r.playTime, playLength)
end

function work.Timer(u, r, dt)
    if not KrolBoot.works(r) or r.paused then return end
    -- (A timer with no time at all has its OnDone called at its first frame, once the script that made it has gone
    -- on to set up what waits for it: game 24's puzzle library starts its stained-glass casket and its Monster
    -- tutorial so. Games 26 to 32: it is done as it starts, and told here. Games 22 to 25 and 01R: it is not done
    -- until this work finds its time up, after its Run, below; a done record is not active there, so it would never
    -- reach here.)
    if r.done then
        if KrolBoot.endSelfByDone(u, r) then return end
        if type(r.OnDone) == "function" and not r.toldDone then
            r.toldDone = true
            local ok, why = pcall(r.OnDone, u)
            if not ok then krol.log("script OnDone stopped: " .. tostring(why)) end
        end
        return
    end
    -- (Games 26 and 27: the clock's first step 0.016 s; see `KrolBoot.clockStep`.)
    local secs = KrolBoot.clockStep(r.clockRun, dt) / 1000
    r.clockRun = (r.clockRun or 0) + secs
    if krol.feature.timerPlayRules then
        KrolBoot.timerWork(u, r, secs)
    else
        r.elapsed = (r.elapsed or 0) + secs
    end
    if krol.feature.timerPlayRules then
    elseif r.lastFrame ~= nil then
        r.frame = (r.frame or 0) + secs * (tonumber(r.fps) or 15)
        local last = tonumber(r.lastFrame) or 0
        if r.frame > last then
            r.plays = (r.plays or 0) + 1
            if r.maxPlays and r.plays >= tonumber(r.maxPlays) then
                r.frame = last
                r.done = true
            else
                r.frame = (r.firstFrame or 0) + (r.frame - last - 1)
            end
        end
    elseif r.span and r.elapsed >= r.span then
        r.done = true
    end
    if type(r.Run) == "function" then
        local ok, why = pcall(r.Run, u, r.elapsed, secs)
        if not ok then krol.log("script Run stopped: " .. tostring(why)) end
    end
    if r.done and KrolBoot.endSelfByDone(u, r) then return end
    if r.done and type(r.OnDone) == "function" and not r.toldDone then
        r.toldDone = true
        local ok, why = pcall(r.OnDone, u)
        if not ok then krol.log("script OnDone stopped: " .. tostring(why)) end
    end
end

