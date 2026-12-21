-- Part of the Krolmeister Project (2019-2026).
-- ── the transformer (games 22 to 25 and 01R) ───────────────────────────────────────────
-- A named stack of steps (a move, a turn, a scaling), applied in the order pushed, whose product moves whatever is
-- attached to it: pictures, places to click (their clicks are tested where they are moved to) and other transformers,
-- whose own steps come first. A step is read and set by its name; a blend takes it to a new value over some seconds,
-- and the function named for the step and "Done", if the record has one, is called when it arrives. Games 22 to 25 and
-- 01R: the easing, the shortest blend, `blendedTransform` (see below). The other engines: blends go evenly;
-- a turn is in radians; "transform" and "blendedTransform" both give where the attached things are now, the parents'
-- steps included. (Games 26 to 28: every record, of whatever kind, has these stages, and a
-- fourth kind, the alpha stage, whose value is written to the record's `localAlpha` and which moves nothing. A name
-- pushed twice and a blend of a name not pushed are errors; a blend lasts a thousandth of a second at the least; it is
-- eased 0.5 + 0.5 sin((t - 0.5) pi) while the record's sinLerp (set only as it is made) is true, and runs evenly
-- otherwise;
-- there is no "AffectLerp" and no `timeMultiplier`. The stages' product, in the order pushed, is the record's
-- `localTransform`, and `blendedTransform` the product of the record's own stages at their blends' ends. See
-- framework/05_record_state.lua for the fields they write.)
local function transformerValue(kind, a, b)
    if kind == "rotation" or kind == "alpha" then
        if type(a) == "number" then return a end
        return tonumber(a) or 0
    end
    if type(a) == "table" or isValue(a) then return { x = tonumber(a.x) or 0, y = tonumber(a.y) or 0 } end
    if kind == "scale" then
        local x = tonumber(a) or 1
        return { x = x, y = tonumber(b) or x }
    end
    return { x = tonumber(a) or 0, y = tonumber(b) or 0 }
end
local function stepMatrix(st)
    local v = st.value
    if st.kind == "alpha" then return Matrix.identity end
    if st.kind == "translation" then return Matrix:Translation(v.x, v.y) end
    if st.kind == "scale" then return Matrix:Scale(v.x, v.y) end
    return Matrix:RotateAngle("z", v)
end
local function transformerMatrix(r, depth)
    local m = Matrix.identity
    for i = 1, #(r.steps or {}) do m = m * stepMatrix(r.steps[i]) end
    depth = depth or 0
    if r.attachedTo and depth < 16 then m = m * transformerMatrix(krol.backing(r.attachedTo), depth + 1) end
    return m
end
local function stepArrived(u, r, st)
    st.blend = nil
    -- (Games 26 to 28: the stage's end value is written, an alpha stage's to `localAlpha`, before its Done is called.)
    if krol.feature.stageFieldsWritten then KrolBoot.writeStageFields(u, r) end
    local f = st.name and r[st.name .. "Done"]
    if type(f) == "function" then
        local ok, why = pcall(f, u)
        if not ok then krol.log("a transformer's blend end stopped: " .. tostring(why)) end
    end
end
local function pushStep(u, kind, name, a, b)
    local r = krol.backing(u)
    r.steps = r.steps or {}
    r.stepNamed = r.stepNamed or {}
    if krol.feature.stageNamesChecked and name ~= nil and r.stepNamed[name] then KrolBoot.programError("ar-fields", "stage_twice", 4, tostring(name)) end
    local st = { name = name, kind = kind, value = transformerValue(kind, a, b) }
    r.steps[#r.steps + 1] = st
    if name ~= nil then r.stepNamed[name] = st end
    if krol.feature.stageFieldsWritten then KrolBoot.writeStageFields(u, r) end
end

function Methods:PushTranslation(name, a, b) pushStep(self, "translation", name, a, b) end
function Methods:PushScale(name, a, b) pushStep(self, "scale", name, a, b) end
function Methods:PushRotation(name, a) pushStep(self, "rotation", name, a) end
if krol.feature.stageAlpha then function Methods:PushAlpha(name, a) pushStep(self, "alpha", name, a) end end
-- (game 24 on, as the original does: every step is taken away, blending or not, and the transform is
-- then none at all. The recyclers clear a transformer so before handing it out again.)
function Methods:RemoveAllStages()
    local r = krol.backing(self)
    r.steps, r.stepNamed = {}, {}
    if krol.feature.stageFieldsWritten then KrolBoot.writeStageFields(self, r) end
end
function Methods:Blend(name, seconds, a, b)
    local r = krol.backing(self)
    local st = r.stepNamed and r.stepNamed[name]
    if not st and krol.feature.stageNamesChecked then KrolBoot.programError("ar-fields", "stage_unknown", 3, tostring(name)) end
    if not st then return end
    local to = transformerValue(st.kind, a, b)
    seconds = tonumber(seconds) or 0
    if krol.feature.stageBlendMinLength then
        st.blend = { from = st.value, to = to, time = 0, length = math.max(0.001, seconds) }
        if krol.feature.stageFieldsWritten then KrolBoot.writeStageFields(self, r) end
        return
    end
    -- (Games 22 to 25 and 01R: a blend lasts a thousandth of a second at the least and does nothing at once; one of no
    -- length arrives, and calls its Done, at the next frame's step.)
    if krol.feature.blendMinLength then
        st.blend = { from = st.value, to = to, time = 0, length = math.max(0.001, seconds) }
        return
    end
    if seconds <= 0 then
        st.value = to
        stepArrived(self, r, st)
        return
    end
    st.blend = { from = st.value, to = to, time = 0, length = seconds }
end
function Methods:IsBlending(name)
    local r = krol.backing(self)
    -- (Games 22 to 25 and 01R: the step must be named.)
    if krol.feature.blendTestNeedsName and name == nil then error("IsBlending needs the name of a step", 2) end
    for i = 1, #(r.steps or {}) do
        local st = r.steps[i]
        if st.blend and (name == nil or st.name == name) then return true end
    end
    return false
end
function Methods:FinishBlend(name)
    local r = krol.backing(self)
    for i = 1, #(r.steps or {}) do
        local st = r.steps[i]
        if st.blend and (name == nil or st.name == name) then
            st.value = st.blend.to
            stepArrived(self, r, st)
        end
    end
end
function Methods:Attach(...)
    local r = krol.backing(self)
    r.attached = r.attached or {}
    -- (Games 26 to 32: a child already attached here is left as it is, and one attached elsewhere is taken off that
    -- parent's list before it joins the end of this one's.)
    local one = krol.feature.managerFramework
    for _, a in ipairs({ ... }) do
        if a ~= nil and a ~= self then
            local ar = krol.backing(a)
            if ar and one and ar.attachedTo ~= nil and krol.backing(ar.attachedTo) == r then
                ar = nil
            elseif ar and one and ar.attachedTo ~= nil then
                local old = krol.backing(ar.attachedTo)
                for i = #(old and old.attached or {}), 1, -1 do
                    if krol.backing(old.attached[i]) == ar then table.remove(old.attached, i) end
                end
            end
            if ar then
                r.attached[#r.attached + 1] = a
                ar.attachedTo = self
                if ar.kind ~= "Transformer" and ar.ownTransform == nil then
                    ar.ownTransform = getmetatable(ar.transform) == Matrix and ar.transform or Matrix.identity
                    ar.krolCarried = ar.transform or false  -- (see work.Transformer: a later transform is the record's)
                end
            end
        end
    end
end

-- (A record can be kept from being drawn while it goes on working: the original's "visible".)
function Methods:SetVisible(v) krol.backing(self).visible = v and true or false end
-- (Not a name in games 22 to 25, 01R or the first Dossier game: the scripts that call it call it on
-- transformers whose own script gave them one, and on a record without one it is an error, as there.)
if krol.feature.noSetVisible then Methods.SetVisible = nil end

-- A record can be given a name that messages reach it by.
function Methods:SetMessagingName(name) krol.backing(self).messagingName = name end
-- "Do this now": the record is reset and is then simply on, whatever its own test would say, until it is
-- given a new one. The other way round, it is reset and off.
function Methods:Restart(config)
    -- (Games 22 to 25 and 01R, as the original does: made active first, then reset. Made active as a script's plain
    -- `active = true` makes it: the record's answer at once, so its `active` reads yes in the same moment; see
    -- `RecordMeta.__newindex`. Game 23's phone listens for a message's reply only when its sound reads active just
    -- after its Restart.)
    if krol.feature.restartActiveFirst then
        local r = krol.backing(self)
        r.test = true
        if krol.feature.activeBooleanAtOnce and r.tested then
            if r.wasActive == nil then r.wasActive = r.krolActive end
            r.krolActive = true
        end
    end
    Methods.Reset(self, config)
    krol.backing(self).test = true
    if krol.feature.soundPicksAtMaking and krol.backing(self).kind == "Sound" then KrolBoot.soundPick(krol.backing(self), true) end
end
function Methods:ResetInactive()
    Methods.Reset(self)
    krol.backing(self).test = false
end
-- (Not in games 22 to 25 and 01R nor the first Dossier game: it first appears in game 26.)
if krol.feature.noResetInactive then Methods.ResetInactive = nil end
-- (Games 29 to 32: a sound record's PlayInstance, see framework/32_sound_groups.lua.)
-- (Games 22 to 25 and 01R, as the original does: cleaning a record drops what its script gave it, its test and its
-- scripts;
-- its "active" is then the plain answer its test last gave, until it is given another. Game 24's
-- recyclers clean a record before handing it out again. Games 24 and 25: a record's fields are its kind's own names
-- (and active, started, done, z); every other field lives in the script's table, functions and data alike, and
-- cleaning drops that table. The kinds' names below are those of games 24 and 25. The summary's list is the one of a
-- kind of the same fields (frame, enableUturn), and that a field given at the making the kind does not know goes to
-- the script's table is taken so; the kinds without a list keep their data fields.)
KrolBoot.cleanNative = {
    Timer = "duration minDuration maxDuration firstFrame lastFrame maxPlays fps paused elapsed frame plays t",
    AnimOverlay = "onScreen sources source ovl transform modColor paused pauseOnLastFrame visible frame endTime firstFrame lastFrame frames fps loop",
    Movie = "source onScreen paused pauseOnLastFrame visible movie frame firstFrame lastFrame frames transform modColor volume loop",
    NavLogic = "scene stream cursor frame onScreen transform mouseOver down ref refColor source rightClick flags",
    Overlay = "onScreen source ovl tree transform modColor",
    Particle = "transform frequency timestep paused count",
    Sound = "channel channelType volume loop useCC endTime preempted duration sounds",
    Summary = "frame onScreen transform modColor enableRotate enableUturn",
    Text = "onScreen text yOffset yVelocity useAutotext transform",
    Transformer = "transform blendedTransform timeMultiplier",
    Xsheet = "paused frame lastFrame xsheet",
    Physics = "transform timeStep iterationCount bounds OnContact",
}
function Methods:Clean()
    local r = krol.backing(self)
    local list = krol.feature.cleanDropsScriptFields and KrolBoot.cleanNative[r.kind] or nil
    if list then
        local native = { active = true, started = true, done = true, z = true }
        for name in string.gmatch(list, "%S+") do native[name] = true end
        local given = r.krolScriptSet or {}
        local drop = {}
        for k, v in pairs(r) do
            if type(k) == "string" and not native[k] and (type(v) == "function" or given[k] or (r.madeWith and r.madeWith[k] ~= nil)) then
                drop[#drop + 1] = k
            end
        end
        for i = 1, #drop do r[drop[i]] = nil end
        r.krolScriptSet = nil
    else
        for k, v in pairs(r) do
            if type(v) == "function" then r[k] = nil end
        end
    end
    r.test = r.krolActive and true or false
end

