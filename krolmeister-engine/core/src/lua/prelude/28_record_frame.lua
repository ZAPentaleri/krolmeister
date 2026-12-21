-- Part of the Krolmeister Project (2019-2026).
-- ── each record's frame ───────────────────────────────────────────────────
local swallowed = false  -- this frame's click was on the interface, so the scene is not told of it
local work = {}

-- (Games 26 and 27: a clock whose time run is still 0, on its first step and the first after a Reset or Restart, is
-- moved by a fixed 0.016 s, and by the frame's time only once it has begun; one shared rule moves eight clocks so: the
-- Timer's (its Run told that amount), the Xsheet's, the Sound's, the Movie's, the EditBox's (its caret's, while it has
-- the keys), the Physics world's (the amount handed to its step), the stream's and its running scene's (the amount is
-- the scene's frame time). Games 22 to 25 and 28 to 32 move every clock by the frame's time. Given the clock's time run
-- and the frame's milliseconds, the milliseconds to move it by. The Sound's clock is not one kept here: Krolmeister's
-- sounds play by the mixer's own count.)
function KrolBoot.clockStep(run, ms)
    if krol.feature.clockFirstStepFixed and ms > 0 and (run or 0) == 0 then return 16 end
    return ms
end

-- Whether a record's kind does its frame's work (its clock, film, sound, sheet, world, script's Run). Games 26 to 32
-- (as games 31 and 32 do it: each kind's update, the Timer's, the Override's and the others', testing the node's pause
-- byte): while not paused, by itself, its parents or its stream; enabled and visible are not asked, so a record of a
-- stream disabled by a lock (game 32's Scene:Lock) or hidden still runs. The other engines: while active.
function KrolBoot.works(r)
    if KrolBoot.forFramework ~= nil then return r.krolPaused ~= true end
    return r.krolActive
end

-- A record holding itself (a film or a strip held on its last frame, a sheet at its end). Games 26 to 32: the kind's
-- update, at the end, sets the record's localPaused (the setter the scripts' `localPaused` uses) and then tells its
-- OnPause (see `KrolBoot.holdSelf`); no kind keeps a `paused` of its own. So `paused` and `localPaused` read true (game
-- 32's conversations wait on their sheet's localPaused) and the hold passes to its children; a Restart or Play lets it
-- go. The other engines: the kind's own `paused`.
function KrolBoot.pauseSelf(r)
    if KrolBoot.forFramework ~= nil then
        r.localPaused = true
        KrolBoot.refresh(r)
    else
        r.paused = true
    end
end

-- A film or a strip held on its last frame, or a sheet at its end: held (`KrolBoot.pauseSelf`), then, in games 26 to
-- 32, its OnPause told, as each of the three kinds' updates does there. (holdTellsOnPause: a film or a strip held so
-- becomes paused, and a record becoming paused tells its OnPause; one already paused is not told again.)
function KrolBoot.holdSelf(u, r)
    local wasPaused = r.paused == true
    KrolBoot.pauseSelf(r)
    if type(r.OnPause) ~= "function" then return end
    if KrolBoot.forFramework ~= nil then
        KrolBoot.callRecordScript(u, r, r.OnPause)
    elseif krol.feature.holdTellsOnPause and not wasPaused then
        local ok, why = pcall(r.OnPause, u)
        if not ok then krol.log("a held record's OnPause stopped: " .. tostring(why)) end
    end
end

-- A kind come to its end by itself: a film or a strip played out and not held on its last frame, a timer's time up.
-- Games 26 to 32, as games 26 and 32 do it: the kind's update marks it done and calls the base Done (not
-- enabled, not visible, paused, then its OnDone: `KrolBoot.recordDone`), once. The other engines: done; the kind tells
-- its OnDone as it does. True when the end has been told (games 26 to 32). (`endSelfByDone`: the same for a record
-- already marked done by its kind, nothing done outside games 26 to 32.)
function KrolBoot.endSelfByDone(u, r)
    if KrolBoot.forFramework == nil then return false end
    if not r.toldDone then
        r.toldDone = true
        KrolBoot.recordDone(u, r)
    end
    return true
end
function KrolBoot.endSelf(u, r)
    if KrolBoot.endSelfByDone(u, r) then return true end
    r.done = true
    return false
end

