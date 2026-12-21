-- Part of the Krolmeister Project (2019-2026).
-- ── streams ────────────────────────────────────────────────────────────────────────────────────────────────
-- A stream has inVP, permanent and save. `Scene:BeginStream{ scene = ..., captureInput, inVP, save, z }`: the scene is
-- required; captureInput false, inVP true, save true and z 0 when not given; a stream begun by a script is never
-- permanent. With captureInput, z is first raised to one above the highest z of the running streams with the same inVP,
-- the managers' and the cheats' aside, when that is not below the z asked. A stream that already runs is not begun
-- again (the original's log says so). A permanent stream cannot be ended.
local rawBegin, rawEnd = Scene.BeginStream, Scene.EndStream
local managerName = word("streams", "manager", "ManagerStream")
local cheatName = word("streams", "cheat", "CheatStream")
local function begin(name, scene, z, inVP, permanent, save, frame)
    rawBegin(Scene, { stream = name, scene = scene, ends = "manual", frame = frame })
    local st = streamNamed(name)
    -- (The stream list is part of the game's store: a change marks needsSave.)
    KrolBoot.needsSave = true
    if st then
        -- (A stream of that name ended in this frame and not yet gone is begun again in its place.)
        st.ended = false
        st.krolZ, st.inVP, st.permanent, st.krolSaved = z, inVP, permanent, save
        -- (A new node: its own transform the identity, see `Streams:SetTransform`.)
        st.transform = nil
        Hub.streamBegun(st)
    end
    return st
end
function Scene:BeginStream(t, ...)
    if type(t) ~= "table" then return rawBegin(self, t, ...) end
    if t.scene == nil then raise("streams", "no_scene_field", "a stream needs a scene") end
    local name = t.stream
    local st = name ~= nil and streamNamed(name) or nil
    if name == mainStream.name or (st ~= nil and not st.ended) then
        krol.log(string.format(word("streams", "start_error", "stream %s already runs"), tostring(name)))
        return
    end
    local inVP = t.inVP ~= false
    local z = tonumber(t.z) or 0
    if t.captureInput == true then
        local top = nil
        for i = 1, #streams do
            local o = streams[i]
            local up = string.upper(o.name)
            if not o.ended and (o.inVP ~= false) == inVP and up ~= string.upper(managerName) and up ~= string.upper(cheatName) then
                if top == nil or (o.krolZ or 0) > top then top = o.krolZ or 0 end
            end
        end
        if top ~= nil and top + 1 >= z then z = top + 1 end
    end
    begin(name, t.scene, z, inVP, false, t.save ~= false, tonumber(t.frame))
end
function Scene:EndStream(name)
    local st = streamNamed(name == nil and Scene.streamName or name)
    if st and st.permanent then
        krol.log(string.format(word("streams", "end_error", "stream %s cannot be ended"), tostring(st.name)))
        return
    end
    if st and not st.ended then KrolBoot.needsSave = true end
    return rawEnd(self, name)
end
-- (A scene change made on a stream kept with the game (its `save`) writes the stream list, which marks needsSave, as
-- in game 31. The change is made unless one is waiting on that stream.)
-- The change itself, as in game 26: `Scene:Change(scene [, frame])` is for the calling script's own stream (the stream
-- of the scene whose state runs it, `Scene.streamName` here), `Scene:Change(stream, scene [, frame])` for the stream
-- named, looked up without case; either way that stream keeps the change, made at its next update, whenever it is asked
-- (a button's script in the pointer's pass included, which here is no stream's work).
-- A stream that is not running (none of that name, or one ended), in games 26 to 32: no change, and
-- the original's log line under its place's name, both names in it upper-cased as the lookup has them (its plain log
-- writer: neither the error line nor the warning line, so nothing is kept for the DebugOutput box).
do
    function Scene:ChangeScene(a, b, c)
        local stream, name, frame
        if b == nil or (type(b) ~= "string" and c == nil) then
            stream, name, frame = Scene.streamName, a, b
        else
            stream, name, frame = a, b, c
        end
        local st = streamNamed(stream)
        if st == nil or st.ended then
            local where = word("scene-change", "not_active_where", "")
            local line = string.format(word("scene-change", "not_active", "(stream %s not running; scene %s)"),
                                       string.upper(tostring(stream)), string.upper(tostring(name)))
            krol.log((where ~= "" and where .. ": " or "") .. line)
            return
        end
        -- (Game 29: while the stream's scene script has its first run, the stream is still changing to that scene, or
        -- being begun: the change is refused with the original's log line.)
        if krol.feature.changeRefusedWhileScriptRuns and st.scriptRunning ~= nil then
            if st.scriptRunningFirst then
                krol.log(string.format(word("scene-change", "initializing", "(stream %s not changed: being begun)"),
                                       string.upper(tostring(stream))))
            else
                krol.log(string.format(word("scene-change", "already_changing",
                                            "(stream %s not changed to %s: already changing to %s)"),
                                       string.upper(tostring(stream)), string.upper(tostring(name)),
                                       string.upper(tostring(st.scriptRunning))))
            end
            return
        end
        -- (A stream already changing keeps that change; the new one is refused with the original's log line.)
        if krol.feature.changeWaitingKept and st.pending ~= nil then
            krol.log(string.format(word("scene-change", "already_changing",
                                        "(stream %s not changed to %s: already changing to %s)"),
                                   string.upper(tostring(stream)), string.upper(tostring(name)), string.upper(tostring(st.pending))))
            return
        end
        st.pending, st.pendingFrame = name, tonumber(frame)
        if st.krolSaved then KrolBoot.needsSave = true end
    end
    Scene.Change = Scene.ChangeScene
end
-- Streams lie so: each stream is a node of the viewport's layer (inVP) or of the interface's, the interface's layer
-- lying over the viewport's whatever the streams' z; within a layer by z, the nearer over the farther, streams of one z
-- in the order begun (each layer keeps its children by z, those of one z in the order they were added, and walks them
-- from the last). A stream's records lie within its band, by their own depth.
function KrolBoot.streamShare(k)
    local st = streams[k]
    local layer = (st and st.inVP == false) and 1e6 or 0
    return (layer + (st and st.krolZ or 0) * 1000 + k) * 1e6
end
mainStream.krolZ, mainStream.inVP, mainStream.permanent, mainStream.krolSaved = 0, true, true, true
function Scene:IsStreamRunning(name)
    local st = streamNamed(name)
    return st ~= nil and not st.ended
end
-- (Game 29 on, by the originals' name: whether a stream is in the viewport.)
if krol.feature.streamInViewport then
    function Scene:GetStreamInVP(name)
        local st = streamNamed(name)
        return st ~= nil and st.inVP ~= false
    end
end
-- A scene begun at once, outside the frame's own changes (the managers are needed before the first scene's scripts).
local function enterNow(st, scene)
    local list, globals = inner.current()
    local was = { Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame }
    st.pending = nil
    st.frame = st.pendingFrame or 0
    st.pendingFrame = nil
    inner.enter(st, scene)
    inner.setCurrent(list, globals)
    Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = was[1], was[2], was[3], was[4], was[5]
end

