-- Part of the Krolmeister Project (2019-2026).
-- ── the animator (games 29 to 32) ──────────────────────────────────────────────────────────────────────────
-- `ar.animator`: stages made by CreateStage, each with four tracks, alpha `a` (1), scale `s` (1), rotation `r` (0, in
-- radians) and translation `t` (0, 0). A track's blends are queued, each starting where the one before ends, and step
-- as the stages of games 26 to 28 do (`KrolBoot.eased`; Lerp evenly, Slerp eased); a delay holds the value the queue
-- will have reached. A stage's matrix is Scale(s) x Rotation(r) x Translation(t), the animator's the stages' in order,
-- its alpha the product of the stages' a held between 0 and 1: they are the record's localTransform and localAlpha
-- whenever they change. When a stage's last blend ends, or is stopped, its OnDone is called. A blend is (delay, duration, value) when,
-- for the translation and scale tracks, the second thing given is a number, and for the rotation and alpha tracks the
-- third; else (duration, value) (as in game 31). An animator starts with one stage; a stage's OnDone is
-- given the stage; a record's animator steps only while the record is not paused.
-- Game 32 adds a polar track `p`: a radius and an angle (`Set(r, angle)`, `Get()` giving both, blends of the two
-- values, its own two errors), whose point (r cos angle, r sin angle) is one more translation combined after the
-- translation track, so added to it (its color track is used by no script).
-- Game 32's scale track starts at (0, 0): `Get()` gives that and a blend starts from it, while the stage is drawn at
-- scale 1 until the track is first given a value (set, blended or finished) (`krol.feature.scaleTrackUnsetReadsZero`).
local trackNames = { a = "alpha", s = "scale", r = "rotation", t = "translation" }
local trackLetters = { "a", "s", "r", "t" }
-- (Each track's registered name, the original's.)
local trackTypes = {}
for letter, name in pairs({ a = "Alpha", s = "Scale", r = "Rotation", t = "Translation", p = "Polar" }) do
    trackTypes[letter] = KrolBoot.typeName(string.lower(name) .. "_track", "Animator" .. name .. "Track")
end
if krol.feature.animatorPolarTrack then
    trackNames.p = "polar"
    trackLetters[5] = "p"
end
local function animatorApply(an)
    local m, alpha = Matrix.identity, 1
    for _, stage in ipairs(an.stages) do
        local s, r, t = stage.tracks.s.value, stage.tracks.r.value, stage.tracks.t.value
        if stage.tracks.s.unset then s = 1 end
        local tx, ty = t.x, t.y
        local p = stage.tracks.p and stage.tracks.p.value
        if p then tx, ty = tx + p.r * math.cos(p.a), ty + p.r * math.sin(p.a) end
        local sm = type(s) == "number" and Matrix:Scale(s, s) or Matrix:Scale(s.x, s.y)
        m = m * (sm * Matrix:RotateAngle("z", r) * Matrix:Translation(tx, ty))
        alpha = alpha * (tonumber(stage.tracks.a.value) or 1)
    end
    local r = krol.backing(an.owner)
    r.localTransform, r.localAlpha = m, math.max(0, math.min(1, alpha))
    refresh(r)
end
local function trackError(track, name, ...)
    programError("animator", name, 4, ...)
end
local function newTrack(an, stage, letter, start)
    local tr = { value = start, queue = {}, letter = letter }
    local function last()
        local q = tr.queue
        return #q > 0 and q[#q].final or tr.value
    end
    local function add(sin, ...)
        local a, b, c, d = ...
        local delay, length, final
        if letter == "p" then
            -- (The polar track's blends take two values: (delay, duration, radius, angle) or (duration, radius,
            -- angle).)
            if select("#", ...) >= 4 then delay, length, final = a, b, { r = tonumber(c) or 0, a = tonumber(d) or 0 }
            else length, final = a, { r = tonumber(b) or 0, a = tonumber(c) or 0 } end
        else
            local delayed = (letter == "t" or letter == "s") and type(b) == "number" or (letter == "r" or letter == "a") and type(c) == "number"
            if delayed then delay, length, final = a, b, c else length, final = a, b end
        end
        if tonumber(delay) and tonumber(delay) > 0 then
            tr.queue[#tr.queue + 1] = { final = last(), length = math.max(0.001, tonumber(delay)), elapsed = 0, sin = false }
        end
        tr.queue[#tr.queue + 1] = { final = final, length = math.max(0.001, tonumber(length) or 0), elapsed = 0, sin = sin }
    end
    local methods = {
        Get = function()
            if letter == "p" then return tr.value.r, tr.value.a end
            return tr.value
        end,
        Set = function(_, v, angle)
            if letter == "p" then
                if #tr.queue > 0 then programError("animator", "polar_blending", 3, stage.number) end
                tr.value = { r = tonumber(v) or 0, a = tonumber(angle) or 0 }
                return animatorApply(an)
            end
            if #tr.queue > 0 then programError("animator", "set_while_blending", 3) end
            -- (The translation and scale tracks take their point as one value or as two numbers, x and y.)
            if (letter == "t" or letter == "s") and type(v) == "number" and type(angle) == "number" then
                v = Point:New(v, angle)
            end
            tr.value, tr.unset = v, nil
            animatorApply(an)
        end,
        AddBlendLerp = function(_, ...) add(false, ...) end,
        AddBlendSlerp = function(_, ...) add(true, ...) end,
        GetDuration = function()
            local sum = 0
            for _, b in ipairs(tr.queue) do sum = sum + b.length end
            return sum
        end,
        IsBlending = function() return #tr.queue > 0 end,
        -- (A track stopped while blending holds its value; its stage, then no longer blending, has ended.)
        StopBlending = function()
            if #tr.queue == 0 then return end
            tr.queue = {}
            if not stage.blending() then stage.ended() end
        end,
        FinishBlending = function()
            if #tr.queue > 0 then
                tr.value, tr.unset = tr.queue[#tr.queue].final, nil
                tr.queue = {}
                animatorApply(an)
            end
        end,
    }
    -- (Each animator object answers getmetatable with its type's name, in games 29 to 32.)
    tr.object = setmetatable({}, { __metatable = trackTypes[letter], __index = function(_, k)
        if methods[k] then return methods[k] end
        trackError(tr, "no_key_" .. trackNames[letter], tostring(k))
    end })
    function tr.step(dt)
        local b = tr.queue[1]
        if b == nil then return false end
        if b.start == nil then b.start = tr.value end
        tr.unset = nil
        b.elapsed = b.elapsed + dt
        if b.elapsed >= b.length then
            tr.value = b.final
            table.remove(tr.queue, 1)
        elseif letter == "p" then
            tr.value = { r = KrolBoot.eased(b.start.r, b.final.r, b.elapsed, b.length, b.sin),
                         a = KrolBoot.eased(b.start.a, b.final.a, b.elapsed, b.length, b.sin) }
        else
            tr.value = KrolBoot.eased(b.start, b.final, b.elapsed, b.length, b.sin)
        end
        return true
    end
    return tr
end
local function newStage(an, number)
    local stage = { number = number, tracks = {} }
    stage.tracks.a = newTrack(an, stage, "a", 1)
    -- (The scale track starts as a point, as the translation's does: (1, 1), or game 32's (0, 0) drawn as 1 until set.)
    if krol.feature.scaleTrackUnsetReadsZero then
        stage.tracks.s = newTrack(an, stage, "s", Point:New(0, 0))
        stage.tracks.s.unset = true
    else
        stage.tracks.s = newTrack(an, stage, "s", Point:New(1, 1))
    end
    stage.tracks.r = newTrack(an, stage, "r", 0)
    stage.tracks.t = newTrack(an, stage, "t", Point:New(0, 0))
    if trackNames.p then stage.tracks.p = newTrack(an, stage, "p", { r = 0, a = 0 }) end
    local function blending()
        for _, tr in pairs(stage.tracks) do if #tr.queue > 0 then return true end end
        return false
    end
    stage.blending = blending
    -- (A stage whose last blend has ended, or been stopped. Game 29: the record's own "Stage<n>Done" (n the stage's
    -- number) is called with the record; a stage has no OnDone there. Games 30 to 32: the stage's OnDone.)
    function stage.ended()
        if krol.feature.animatorStageDoneByName then
            local r = krol.backing(an.owner)
            local f = r and r["Stage" .. tostring(number) .. "Done"]
            if type(f) == "function" then KrolBoot.callRecordScript(an.owner, r, f) end
        else
            local done = stage.own and stage.own.OnDone
            if type(done) == "function" then
                local ok, why = pcall(done, stage.object)
                if not ok then krol.log("an animator stage's OnDone stopped: " .. tostring(why)) end
            end
        end
    end
    local methods = {
        GetDuration = function()
            local most = 0
            for _, tr in pairs(stage.tracks) do most = math.max(most, tr.object.GetDuration()) end
            return most
        end,
        IsBlending = function() return blending() end,
        StopBlending = function() for _, letter in ipairs(trackLetters) do stage.tracks[letter].object.StopBlending() end end,
        FinishBlending = function() for _, tr in pairs(stage.tracks) do tr.object.FinishBlending() end end,
    }
    stage.object = setmetatable({}, {
        __metatable = KrolBoot.typeName("animator_stage", "AnimatorStage"),
        __index = function(_, k)
            if stage.tracks[k] then return stage.tracks[k].object end
            if methods[k] then return methods[k] end
            return stage.own and stage.own[k]
        end,
        __newindex = function(_, k, v)
            local tr = stage.tracks[k]
            if tr then
                if #tr.queue > 0 then programError("animator", trackNames[k] .. "_blending", 3, number) end
                tr.value, tr.unset = v, nil
                animatorApply(an)
                return
            end
            stage.own = stage.own or {}
            stage.own[k] = v
        end,
    })
    function stage.step(dt)
        local was = blending()
        local moved = false
        for _, letter in ipairs(trackLetters) do
            if stage.tracks[letter].step(dt) then moved = true end
        end
        if was and not blending() then stage.ended() end
        return moved
    end
    return stage
end
local function animatorOf(u, r)
    if r.krolAnimator then return r.krolAnimator.object end
    local an = { owner = u, stages = {} }
    local methods = {
        CreateStage = function() an.stages[#an.stages + 1] = newStage(an, #an.stages + 1) end,
        RemoveAllStages = function()
            an.stages = {}
            animatorApply(an)
        end,
        GetDuration = function()
            local most = 0
            for _, st in ipairs(an.stages) do most = math.max(most, st.object.GetDuration()) end
            return most
        end,
        IsBlending = function()
            for _, st in ipairs(an.stages) do if st.object.IsBlending() then return true end end
            return false
        end,
        StopBlending = function() for _, st in ipairs(an.stages) do st.object.StopBlending() end end,
        FinishBlending = function() for _, st in ipairs(an.stages) do st.object.FinishBlending() end end,
    }
    an.object = setmetatable({}, { __metatable = KrolBoot.typeName("animator", "Animator"), __index = function(_, k)
        if type(k) == "number" then
            local st = an.stages[k]
            if st == nil then programError("animator", "no_stage", 3, k) end
            return st.object
        end
        if methods[k] then return methods[k] end
        programError("animator", "no_function", 3, tostring(k))
    end })
    -- (An animator starts with one stage, as its maker makes it.)
    an.stages[1] = newStage(an, 1)
    r.krolAnimator = an
    return an.object
end
local function animatorStep(r, dt)
    local an = r.krolAnimator
    if an == nil or r.krolPaused then return end
    local moved = false
    for _, st in ipairs(an.stages) do if st.step(dt) then moved = true end end
    if moved then animatorApply(an) end
end

