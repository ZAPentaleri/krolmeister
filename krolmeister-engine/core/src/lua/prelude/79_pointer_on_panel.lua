-- Part of the Krolmeister Project (2019-2026).
-- ── the first Dossier game's pointer ──────────────────────────────────────
-- (The first Dossier game: whether the pointer is in a shown panel's rectangle, as its interface tells the
-- engine on entering and leaving one.)
function KrolBoot.pointerOnPanel(ix, iy)
    for i = #panels, 1, -1 do
        local p = panels[i]
        if p.visible then
            local area = p.bg and (p.bg.at or p.bg.c.onScreen)
            if inRect(area, ix, iy) then return true end
        end
    end
    return false
end
-- (The first Dossier game: a script told of the pointer in the pointer step, which comes after every stream's work,
-- reads `Scene` as its own scene stands: that scene's time, name, stream name, step and frame, with its stream's
-- globals; the fields before are given back by `KrolBoot.leaveStreamScene`. So a script setting a timer by Scene.time
-- as it is told of a press sets it on its own scene's clock, whichever stream worked last.)
function KrolBoot.enterStreamScene(st)
    local was = { sceneGlobals, Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame }
    sceneGlobals = st.globals or sceneGlobals
    Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = st.time, st.scene, st.name, st.elapsed or 0, st.frame or 0
    return was
end
function KrolBoot.leaveStreamScene(was)
    sceneGlobals = was[1]
    Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = was[2], was[3], was[4], was[5], was[6]
end
-- (The first Dossier game: every pointer pass walks the records of all streams as one list, from the nearest back by
-- their own depth, of equal depths the later added first; only those active and not done.
-- `keep` picks the records the walk is over.)
function KrolBoot.nearestFirst(keep)
    local walk = {}
    for k = 1, #streams do
        local st = streams[k]
        if not (st.paused or st.held) then
            for i = 1, #st.records do
                local u = st.records[i]
                local r = u and krol.backing(u)
                -- (A record its scene has not yet added, made since that scene's last update, is in no list: not
                -- walked.)
                if r and r.krolAdded and r.krolActive and not r.done and keep(r) then
                    walk[#walk + 1] = { u = u, r = r, st = st, z = KrolBoot.ownDepth(r) + KrolBoot.streamShare(k), made = r.madeOrder or 0 }
                end
            end
        end
    end
    table.sort(walk, function(a, b)
        if a.z ~= b.z then return a.z > b.z end
        return a.made > b.made
    end)
    return walk
end
-- (The first Dossier game's click walk, left or right: a record with the script (OnLeftClick or
-- OnRightClick) answers by the script's return; a place answers by its own routine, taking the click when the pointer
-- is on it (a right click only a place made to take one); the first yes ends the walk.)
function KrolBoot.clickWalk(x, y, byRight)
    local script = byRight and "OnRightClick" or "OnLeftClick"
    if not byRight then KrolBoot.clickWalked = true end
    local walk = KrolBoot.nearestFirst(function(r)
        return type(r[script]) == "function" or (r.kind == "NavLogic" and placed(r) and (r.rightClick == true) == (byRight == true))
    end)
    if not byRight then clickFor, clickForZ = nil, nil end
    for _, e in ipairs(walk) do
        local r = e.r
        if type(r[script]) == "function" then
            local was = KrolBoot.enterStreamScene(e.st)
            local took = call(script, r[script], e.u, mouseAt, mouseIn)
            KrolBoot.leaveStreamScene(was)
            if took == true then
                if not byRight then clickFor, clickForZ = false, e.z end
                break
            end
        else
            local px, py = KrolBoot.throughStream(e.st, x, y)
            local m = r.transform
            if getmetatable(m) == Matrix and not (m.a == 1 and m.b == 0 and m.c == 0 and m.d == 1 and m.tx == 0 and m.ty == 0) then
                local inv = m:Inverse()
                px, py = x * inv.a + y * inv.c + inv.tx, x * inv.b + y * inv.d + inv.ty
            end
            if onPlace(r, px, py) then
                if not byRight then clickFor, clickForZ = r, e.z end
                KrolBoot.takePlace(e)
                break
            end
        end
    end
    -- (Nothing took it: no place made or let go on later in the frame takes it either.)
    if not byRight and clickFor == nil then clickFor = false end
end
-- (The flashlight's mask for what is drawn next, as the original makes it: one that follows the pointer has the part of
-- its picture it names centered at the pointer; one that does not lays that part into its own place through its own
-- transform, as a picture is drawn.)
function KrolBoot.beamHole(beam, x, y)
    local part = beam.source
    local at = beam.onScreen
    if not beam.followMouse and isValue(at) and at.right > at.left and at.bottom > at.top then
        local m = getmetatable(beam.transform) == Matrix and beam.transform or Matrix.identity
        local sl, st, sr, sb = 0, 0, 0, 0
        if isValue(part) then sl, st, sr, sb = part.left, part.top, part.right, part.bottom end
        krol.hole_placed(beam.ovl, sl, st, sr, sb, at.left, at.top, at.right, at.bottom, m.a, m.b, m.c, m.d, m.tx, m.ty)
        return
    end
    if isValue(part) then krol.hole(x, y, beam.ovl, part.left, part.top, part.right, part.bottom) else krol.hole(x, y, beam.ovl) end
end
-- (The first Dossier game: a place taken in the pointer step, with its own stream's scene as the current one; a scene
-- it asks for is its stream's next.)
function KrolBoot.takePlace(e)
    local wasName, wasGlobals = Scene.streamName, sceneGlobals
    Scene.streamName, sceneGlobals, KrolBoot.workingStream = e.st.name, e.st.globals or wasGlobals, e.st
    nextScene, nextFrame = nil, nil
    KrolBoot.placeDone(e.u, e.r)
    if nextScene then e.st.pending, e.st.pendingFrame = nextScene, nextFrame end
    nextScene, nextFrame = nil, nil
    Scene.streamName, sceneGlobals = wasName, wasGlobals
end

