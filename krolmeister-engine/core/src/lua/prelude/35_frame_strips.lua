-- Part of the Krolmeister Project (2019-2026).
-- ── strips of frames ──────────────────────────────────────────────────────
-- A picture that is a strip of frames: its parts one after another.
-- (In games 20 to 25, 01R and the second Dossier game the frames are counted from one: a readout of ten digit pictures shows a digit d as frame
-- d + 1.
-- A frame a script writes is gone to, and held there while the strip is paused: so the readouts show their digits.
-- Games 26 to 32 count them from one too, and run a strip as games 22 to 25 and 01R do: see `krol.stepAnimOverlay`.)
local stripBase = krol.feature.stripFramesFromOne and 1 or 0
-- (Games 22 to 25 and 01R's strip, as the original runs one: its frames are counted from one, from `firstFrame` (one if
-- not given) to `lastFrame` (its last picture if not given), at `fps` a second (15 if not given); `loop` is how many
-- times it plays: true for ever, false or not given once, a number that many times. Each play runs from the first frame
-- to the last; at the end of the last play it is paused if `pauseOnLastFrame`, else done. A frame a script writes is
-- rounded, kept within the range, and the play goes on from there; paused, it is held there.)
-- (Games 22 to 25 and 01R: the strip's timing starts in its own start, on its first active frame before
-- the record's script `RunOnce`; see `workStream`.)
-- (Games 26 to 32, as games 26 and 32 do it: the same strip. The first frame -1 is 1 and the last -2 the
-- strip's count; the share of the play goes on by the frame's time x fps / count, held to 0..1; the frame is the first
-- plus the share x count cut toward zero, held to first..last; a play is over once the run's time reaches its end time
-- less 0.001 s (`KrolBoot.stripEnd`); `loop` is how many plays (0 or true for ever); after the last, a strip with
-- `pauseOnLastFrame` is held and told OnPause, any other done by the base Done (`KrolBoot.holdSelf`,
-- `KrolBoot.endSelf`).)
function KrolBoot.kindStart.AnimOverlay(u, r)
    r.kindBegun = true
    r.progress, r.plays = 0, 0
    r.krolEndTime = nil
end
function KrolBoot.stripSpan(r, frames)
    local first = tonumber(r.firstFrame)
    if not first or first == -1 then first = 1 end
    local last = tonumber(r.lastFrame)
    if not last or last == -2 then last = frames end
    return first, last, math.max(last - first + 1, 1), tonumber(r.fps) or 15
end
-- (Games 26 to 32, as games 26 and 32 do it: a strip's play ends by an end time, the run's time (every
-- frame's step added up since the game's start, the same steps the strips go on by: `KrolBoot.runSeconds`) plus
-- what is left of the play at its rate, count / fps x (1 - share). It is worked out at the strip's first unpaused step,
-- at each new play, and at once when a script sets its `frame` or `fps`; nothing else moves it, so the run's time goes
-- on past it while the strip is paused, and a strip paused in a play ends that play at its next unpaused step. The end
-- is tested after the frame's share is added, so a play from its start ends the step after the share reaches 1.)
function KrolBoot.stripEnd(r, frames)
    local _, _, count, fps = KrolBoot.stripSpan(r, frames)
    r.krolEndTime = (KrolBoot.runSeconds or 0) + count / fps * (1 - (r.progress or 0))
end
-- (A script's `frame` or `fps` set on a strip, at once as the original's setter does: the frame made whole and held to
-- first..last, the share from it, and the end time again.)
function KrolBoot.stripSet(r, k)
    local frames = type(r.sources) == "table" and #r.sources or 0
    if frames == 0 or not r.kindBegun or r.progress == nil then return end
    if k == "frame" and tonumber(r.frame) then
        local first, last, count = KrolBoot.stripSpan(r, frames)
        local f = math.max(first, math.min(last, krol.whole.nearest(tonumber(r.frame))))
        r.progress = math.max(0, math.min(1, (f - first) / count))
        r.frame, r.shownFrame = f, f
    end
    if r.krolEndTime ~= nil then KrolBoot.stripEnd(r, frames) end
end
function KrolBoot.stripStep(u, r, dt, frames)
    local first, last, count, fps = KrolBoot.stripSpan(r, frames)
    if not r.kindBegun or r.progress == nil then KrolBoot.kindStart.AnimOverlay(u, r) end
    if tonumber(r.frame) and r.frame ~= r.shownFrame then
        local f = math.max(first, math.min(last, krol.whole.nearest(tonumber(r.frame))))
        r.progress = math.max(0, math.min(1, (f - first) / count))
        r.frame, r.shownFrame = f, f
        if r.krolEndTime ~= nil then KrolBoot.stripEnd(r, frames) end
    elseif not tonumber(r.frame) then
        r.frame = math.min(last, first + math.floor(count * r.progress))
        r.shownFrame = r.frame
    end
    local times = r.loop == true and 0 or (r.loop == false or r.loop == nil) and 1 or math.floor(tonumber(r.loop) or 1)
    if not r.done and not r.paused then
        if r.krolEndTime == nil then KrolBoot.stripEnd(r, frames) end
        r.progress = math.max(0, math.min(1, r.progress + fps * (dt / 1000) / count))
        r.frame = math.min(last, first + math.floor(count * r.progress))
        r.shownFrame = r.frame
        if (KrolBoot.runSeconds or 0) >= r.krolEndTime - 0.001 then
            r.plays = r.plays + 1
            if times ~= 0 and r.plays >= times then
                if r.pauseOnLastFrame then
                    KrolBoot.holdSelf(u, r)
                    return
                end
                if KrolBoot.endSelf(u, r) then return end
            else
                r.progress = 0
                r.frame, r.shownFrame = first, first
                KrolBoot.stripEnd(r, frames)
            end
        end
    end
    if r.done and r.OnDone and not r.toldDone then
        r.toldDone = true
        r.OnDone(u)
    end
end
function krol.stepAnimOverlay(u, r, dt, frames)
    if krol.feature.stripNodeStep then return KrolBoot.stripStep(u, r, dt, frames) end
    local first = tonumber(r.firstFrame)
    if not first or first == -1 then first = 1 end
    local last = tonumber(r.lastFrame)
    if not last or last == -2 then last = frames end
    local count = math.max(last - first + 1, 1)
    local fps = tonumber(r.fps) or 15
    if not r.kindBegun or r.progress == nil then KrolBoot.kindStart.AnimOverlay(u, r) end
    if tonumber(r.frame) and r.frame ~= r.shownFrame then
        local f = math.max(first, math.min(last, krol.whole.nearest(tonumber(r.frame))))
        r.progress = math.max(0, math.min(1, (f - first) / count))
    elseif not r.done and not r.paused then
        r.progress = math.min(1, r.progress + fps * (dt / 1000) / count)
    end
    local times = r.loop == true and 0 or (r.loop == false or r.loop == nil) and 1 or math.floor(tonumber(r.loop) or 1)
    if r.progress >= 1 and not r.done and not r.paused then
        r.plays = r.plays + 1
        if times ~= 0 and r.plays >= times then
            -- (Its frame is set before its OnPause or OnDone is told, which may restart it.)
            r.frame = math.min(last, first + math.floor(count * r.progress))
            r.shownFrame = r.frame
            if r.pauseOnLastFrame then
                KrolBoot.holdSelf(u, r)
                return
            end
            if KrolBoot.endSelf(u, r) then return end
        else
            r.progress = 0
        end
    end
    r.frame = math.min(last, first + math.floor(count * r.progress))
    r.shownFrame = r.frame
    if r.done and r.OnDone and not r.toldDone then
        r.toldDone = true
        r.OnDone(u)
    end
end
-- (Game 19's strip: its frames counted from one, from its first frame (1 when not given or -1) to its last (its count
-- when not given or -2); a play's steps are the last less the first. Its share of the play goes on by the time x fps /
-- steps, held to 0..1, and the frame is the first plus the share x steps cut down, held to first..last; a play is over
-- once its time has gone past steps / fps (the share gone past 1); `loop` is how many plays (true for ever, false or
-- not given once); after the last, a strip with `pauseOnLastFrame` is held on its last frame, any other done. A frame
-- a script writes is made whole and held to first..last, the share from it.)
function KrolBoot.stripStepFirstToLast(u, r, dt, frames)
    local first, last, _, fps = KrolBoot.stripSpan(r, frames)
    local steps = last - first
    if not r.kindBegun or r.progress == nil then
        -- (Begun again: back at its first frame.)
        if r.shownFrame ~= nil and r.frame == r.shownFrame then r.frame, r.shownFrame = nil, nil end
        KrolBoot.kindStart.AnimOverlay(u, r)
    end
    local function show()
        local f = math.max(first, math.min(last, first + math.floor(steps * r.progress)))
        r.frame, r.shownFrame = f, f
    end
    if tonumber(r.frame) and r.frame ~= r.shownFrame then
        local f = math.max(first, math.min(last, krol.whole.nearest(tonumber(r.frame))))
        r.progress = steps > 0 and math.max(0, math.min(1, (f - first) / steps)) or 0
        r.frame, r.shownFrame = f, f
    elseif not tonumber(r.frame) then
        show()
    end
    local times = r.loop == true and 0 or (r.loop == false or r.loop == nil) and 1 or math.floor(tonumber(r.loop) or 1)
    if not r.done and not r.paused then
        local share = r.progress + (steps > 0 and fps * (dt / 1000) / steps or math.huge)
        r.progress = math.max(0, math.min(1, share))
        show()
        if share > 1 then
            r.plays = r.plays + 1
            if times ~= 0 and r.plays >= times then
                if r.pauseOnLastFrame then
                    KrolBoot.holdSelf(u, r)
                    return
                end
                KrolBoot.endSelf(u, r)
            else
                r.progress = 0
                r.frame, r.shownFrame = first, first
            end
        end
    end
    if r.done and r.OnDone and not r.toldDone then
        r.toldDone = true
        r.OnDone(u)
    end
end
function work.AnimOverlay(u, r, dt)
    if not KrolBoot.works(r) then return end
    local frames = type(r.sources) == "table" and #r.sources or 0
    if frames == 0 then return end
    if krol.feature.stripStepsFirstToLast then return KrolBoot.stripStepFirstToLast(u, r, dt, frames) end
    if krol.feature.stripPlaysCounted then return krol.stepAnimOverlay(u, r, dt, frames) end
    local step = 1000 / (tonumber(r.fps) or 15)
    -- (A strip marked begun without its time has its time start here.)
    if not r.kindBegun or r.at == nil then
        r.kindBegun = true
        r.at = 0
    elseif not r.done and not r.paused then
        r.at = r.at + dt
    end
    if stripBase == 1 and tonumber(r.frame) and r.frame ~= r.shownFrame then
        r.at = (tonumber(r.frame) - stripBase) * step
    end
    -- (A strip of frames given no fps runs fifteen frames a second outside games 22 to 25 and 01R: so in games 19, 20,
    -- 21 and the Dossier games, whose strip's making sets 15 as games 22 to 25 and 01R's.)
    local frame = math.floor(r.at / step)
    if frame >= frames then
        if r.loop then
            r.at = 0
            frame = 0
        elseif r.pauseOnLastFrame then
            -- (Held on its last frame it is paused, not done: so the scripts read it. The glass over a chosen thing
            -- shows the thing's close-up only while its turning-in "is active and is paused", as in the original;
            -- marked done, it would never be, and the glass would stay empty.)
            -- (Its frame is set before its OnPause is told, which may restart it.)
            r.frame = frames - 1 + stripBase
            r.shownFrame = r.frame
            KrolBoot.holdSelf(u, r)
            return
        else
            frame = frames - 1
            r.frame = frame + stripBase
            r.shownFrame = r.frame
            if KrolBoot.endSelf(u, r) then return end
        end
    end
    r.frame = frame + stripBase
    r.shownFrame = r.frame
    if r.done and r.OnDone and not r.toldDone then
        r.toldDone = true
        r.OnDone(u)
    end
end

