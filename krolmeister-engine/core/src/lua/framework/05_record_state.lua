-- Part of the Krolmeister Project (2019-2026).
-- (No kind keeps a `paused` or an `alpha` of its own: the names are the record's alone, and setting either is the
-- record's error.)
local function isMatrix(m) return rawmeta(m) == Matrix end
local function refresh(r, depth)
    local p = r.attachedTo and krol.backing(r.attachedTo)
    local lt = isMatrix(r.localTransform) and r.localTransform or Matrix.identity
    -- (A record attached to none has its stream's node as its parent, so the stream's own transform
    -- (`Scene:SetStreamTransform`) comes after its own, as in games 26 and 32.)
    local own = p == nil and r.krolStreamMadeIn or nil
    if p then
        r.transform = isMatrix(p.transform) and lt * p.transform or lt
    else
        r.transform = (own and isMatrix(own.transform)) and lt * own.transform or lt
    end
    r.invTransform = r.transform:Inverse()
    r.localInvTransform = lt:Inverse()
    r.alpha = (tonumber(r.localAlpha) or 1) * (p and tonumber(p.alpha) or 1)
    -- (A record attached to none has its stream as its parent: a stream disabled or paused is so for every record in
    -- it.)
    local s = p == nil and r.krolStreamMadeIn or nil
    -- (Game 32: a stream in the viewport has the viewport's layer as its parent, which Scene:Lock disables.)
    r.enabled = r.localEnabled ~= false and (p == nil or p.enabled ~= false) and not (s and s.krolLayerEnabled == false)
        and not (s and KrolBoot.viewportLocked and s.inVP ~= false)
    r.visible = r.localVisible ~= false and (p == nil or p.visible ~= false)
    r.krolPaused = r.localPaused == true or (p ~= nil and p.krolPaused == true) or (s ~= nil and s.paused == true)
    r.paused = r.krolPaused
    depth = depth or 0
    if depth > 32 then return end
    for _, c in ipairs(r.attached or {}) do
        local cr = krol.backing(c)
        if cr and cr.attachedTo ~= nil and krol.backing(cr.attachedTo) == r then refresh(cr, depth + 1) end
    end
end
KrolBoot.refresh = refresh
-- (A stream's transform set: every record of the stream attached to none is worked again, and with it its children.)
function KrolBoot.streamTransform(st)
    for _, u in ipairs(st.records or {}) do
        local r = krol.backing(u)
        if r and r.attachedTo == nil then refresh(r) end
    end
end
-- (A local field set, and with it what the record and its children show.)
local function setLocal(u, k, v)
    local r = krol.backing(u)
    r[k] = v
    refresh(r)
end
-- The original's one "set active" step: localEnabled = localVisible = on, localPaused = not on; used by the button's,
-- check box's and radio button's overlays, by Reset, ResetInactive and the going (`KrolBoot.recordDone`), and by
-- `active` (set, and its kept function's answer each frame, see prelude/76_mouse_and_stream_frame.lua's record step). It leaves `done` as it was
-- (games 26 and 32: three local fields, nothing more; the byte the other users clear after it in 26 to 31 is the kept
-- `active` function's mark, not done), so a hotspot that has gone stays done while its kept `active` function goes on
-- answering yes.
function KrolBoot.setActive(r, on)
    on = on and true or false
    r.localEnabled, r.localVisible, r.localPaused = on, on, not on
    refresh(r)
end
local setActive = KrolBoot.setActive
-- (The record's first fields, before its making table is set on it (`KrolBoot.checkMadeFields`): a `visible` or
-- `paused` given there is the setter's error, not a local field. sinLerp is kept apart, as it cannot be read.)
local function firstFields(r)
    if r.localAlpha == nil then r.localAlpha = 1 end
    if r.localEnabled == nil then r.localEnabled = true end
    if r.localVisible == nil then r.localVisible = true end
    if r.localPaused == nil then r.localPaused = false end
    if not isMatrix(r.localTransform) then r.localTransform = Matrix.identity end
    if r.keyZ == nil then r.keyZ = r.z end
    if krol.feature.recordStages then
        r.krolSinLerp = r.sinLerp ~= false
        r.sinLerp = nil
        if not isMatrix(r.blendedTransform) then r.blendedTransform = Matrix.identity end
    end
    refresh(r)
end
-- Games 26 to 28: the stages' product is the record's localTransform, and an alpha stage's value its localAlpha (the
-- last one pushed writing last). `blendedTransform` is the product of the record's own stages each at the value its
-- blend will end at (its present value when not blending), without the parents'.
local function stageMatrix(kind, v)
    if kind == "translation" then return Matrix:Translation(v.x, v.y) end
    if kind == "scale" then return Matrix:Scale(v.x, v.y) end
    return Matrix:RotateAngle("z", v)
end
function KrolBoot.writeStageFields(u, r)
    local m, ends = Matrix.identity, Matrix.identity
    local alpha = nil
    for i = 1, #(r.steps or {}) do
        local st = r.steps[i]
        if st.kind == "alpha" then
            alpha = tonumber(st.value) or 0
        else
            m = m * stageMatrix(st.kind, st.value)
            ends = ends * stageMatrix(st.kind, st.blend and st.blend.to or st.value)
        end
    end
    r.localTransform = m
    r.blendedTransform = ends
    if alpha ~= nil then r.localAlpha = alpha end
    refresh(r)
end
-- The value of a blend `elapsed` seconds into its `length`: evenly, or eased 0.5 + 0.5 sin((t - 0.5) pi). (Shared by
-- the stages of games 26 to 28 and the animator's tracks of games 29 to 32; numbers and points alike.)
function KrolBoot.eased(from, to, elapsed, length, sin)
    local t = math.max(0, math.min(1, elapsed / length))
    if sin then t = 0.5 + 0.5 * math.sin((t - 0.5) * math.pi) end
    if type(from) == "table" or type(from) == "userdata" then
        local x = from.x + (to.x - from.x) * t
        local y = from.y + (to.y - from.y) * t
        if type(from) == "table" then return { x = x, y = y } end
        return Point:New(x, y)
    end
    return from + (to - from) * t
end
-- Whether a record is on: enabled, visible and not paused, by its parents too (OnActivation and OnDeactivation follow
-- it). `active` read is its local fields' answer alone.
function KrolBoot.isOn(r)
    return r.enabled ~= false and r.visible ~= false and r.krolPaused ~= true
end
function KrolBoot.keyDepth(r) return tonumber(r.keyZ) or tonumber(r.z) or 0 end

