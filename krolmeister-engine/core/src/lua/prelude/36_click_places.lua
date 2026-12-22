-- Part of the Krolmeister Project (2019-2026).
-- ── places that take a click, and the pointer's moves ─────────────────────
-- One click is taken by one place: the nearest of those under the pointer as the frame begins, and of places equally
-- near the last made (the one drawn over the others). (Without this a click on a button that makes the next button live
-- at the same spot went on to that one too, and round a ring of three. The nearest takes it, as the original does;
-- with the first made taking it whatever its depth, a box's button could not be pressed while an older box's
-- screen-wide place lay behind it, and that place makes itself anew each time it is clicked.)
-- Whether a point is on a click place. As the original does: with no picture named, the place's
-- rectangle; with a picture named ("ref"), the point of that picture under the pointer decides, taken from the
-- place's `source` corner on (the picture's own corner if no source is given) as the pointer is from the
-- rectangle's corner, and only within the rectangle; with neither a rectangle nor a source, the picture lies
-- over the whole screen and the point is the pointer's own. The place is there where the picture is not
-- see-through, or, if a color is given too ("refColor"), where the picture is just that color. (So places of
-- any shape share one picture, each its own color of it: the keys of a piano in one scene of the first
-- Dossier game.) A place with no picture and no rectangle is nowhere.
local function filled(o) return isValue(o) and o.right > o.left and o.bottom > o.top end
local function placed(r) return filled(r.onScreen) or (type(r.ref) == "string" and r.ref ~= "") end
-- (Games 26 to 32 give the picture's point apart, `rx` and `ry`: the pointer rounded, the place tested unrounded.)
local function onPlace(r, x, y, rx, ry)
    local o, s = r.onScreen, r.source
    local within = filled(o) and x >= o.left and x < o.right and y >= o.top and y < o.bottom
    if type(r.ref) ~= "string" or r.ref == "" then return within end
    local px, py = rx or x, ry or y
    if filled(o) or filled(s) then
        if not within then return false end
        px, py = px - o.left + (isValue(s) and s.left or 0), py - o.top + (isValue(s) and s.top or 0)
    end
    -- (The first Dossier game: a point outside the picture is taken at its nearest edge pixel.)
    if krol.feature.placeEdgePixel then
        local iw, ih = krol.image_size(r.ref)
        if iw and ih and iw > 0 and ih > 0 then
            px = math.max(0, math.min(iw - 1, math.floor(px)))
            py = math.max(0, math.min(ih - 1, math.floor(py)))
        end
    end
    -- (A place with a color is tested against the picture's own points, its key color kept: a place may be of the key
    -- color itself.)
    local c = r.refColor
    local a, red, green, blue = krol.image_pixel(r.ref, px, py, isValue(c))
    if a == nil then return false end
    if isValue(c) then return a == (c.a or 255) and red == c.r and green == c.g and blue == c.b end
    return a ~= 0
end
-- (Games 22 to 25 and 01R: a place's click is tested through the inverse of its whole chain, the transform of the
-- stream it lies in as well as its own.)
function KrolBoot.throughStream(st, x, y)
    local m = krol.feature.placeThroughStreamTransform and st and st.transform
    if getmetatable(m) == Matrix and not (m.a == 1 and m.b == 0 and m.c == 0 and m.d == 1 and m.tx == 0 and m.ty == 0) then
        local inv = m:Inverse()
        return x * inv.a + y * inv.c + inv.tx, x * inv.b + y * inv.d + inv.ty
    end
    return x, y
end
local clickTaken = false
local clickFor = nil
local clickForZ = nil  -- how near the place that takes this frame's click is (its depth, with its stream's share)
function work.NavLogic(u, r, dt)
    if r.done and (r.onScreen or r.went) then return end
    -- (A place shrunk to nothing is taken as no place at all, so it is done at once: the object-finding script does
    -- that to the place of an action-bar item when its button is pressed. Games 19 to 22 and the Dossier games: a place
    -- whose rectangle is empty and that has no picture acts at once in its update, game 19 testing the rectangle at
    -- every update.)
    if placed(r) then
        -- A place on the screen: done once it is clicked.
        if not r.krolActive then
            -- (Its `mouseOver` is left as the last move it heard left it: the original's move handler passes over a
            -- record that is not active. Games 26 to 32: the mouse hub alone sets it, see framework/26_mouse_hub.lua.)
            if not krol.feature.mouseOverKeptInactive then r.mouseOver = false end
            r.pushed = false
            return
        end
        local x, y, clicked, pressedNow, _, rightNow = scenePointer()
        -- (A place made with `rightClick` true is done by the right button and by no left click; every other
        -- place by the left button only. The field is among a place's own in the later games' notes, and
        -- Game 25's lock takes a pick back out by it, beside a left-click place on the same spot.)
        if r.rightClick == true then clicked, pressedNow = rightNow, false end
        if swallowed or clickTaken or (clickFor ~= nil and clickFor ~= r) then clicked, pressedNow = false, false end
        x, y = KrolBoot.throughStream(KrolBoot.workingStream, x, y)
        local m = r.transform
        if getmetatable(m) == Matrix and not (m.a == 1 and m.b == 0 and m.c == 0 and m.d == 1 and m.tx == 0 and m.ty == 0) then
            local inv = m:Inverse()
            x, y = x * inv.a + y * inv.c + inv.tx, x * inv.b + y * inv.d + inv.ty
        end
        local over = onPlace(r, x, y)
        -- (Game 19: a place works out whether the pointer is over it at each of its updates, so the pointer takes its shape
        -- while over it, as the knocker's hand on the castle door shows in the original.)
        if krol.feature.placeHoverInWork then r.mouseOver = over end
        -- (Games 20 to 25, 01R and the second Dossier game, as the original does: a place knows whether the pointer is over it (`mouseOver`),
        -- set as it is told of a pointer move (see `KrolBoot.pointerMove`, which also calls a held push button's `OnUp`
        -- and `OnDown` as it slides off and back on). One whose `mouseMode` is "OnDownAndUp" is a push button: pressed
        -- over it, its `OnDown` is called and it is held down; let go over it while held, it is done. Let go
        -- anywhere, it is no longer held. The other mode, "OnClick", is a click.)
        if krol.feature.pushButtonPlaces then
            if r.mouseMode == "OnDownAndUp" then
                if pressedNow and over then
                    r.pushed = true
                    clickTaken = true
                    if r.OnDown then r.OnDown(u) end
                end
                -- (A press and a letting go in one frame are taken in that order, as the original takes its events.)
                local _, _, released = krol.pointer()
                if not released then return end
                local fire = r.pushed and over
                r.pushed = false
                if not fire then return end
                clicked = true
            end
        end
        if not (clicked and over) then return end
        clickTaken = true
    elseif not r.krolActive then
        return
    end
    KrolBoot.placeDone(u, r)
end
-- (A place taken: done, its flags set, its scene asked for, its OnDone called.)
function KrolBoot.placeDone(u, r)
    r.done = true
    r.went = true
    r.toldDone = true
    -- (Games 26 to 32, as games 26 and 31 do it: a hotspot goes after its OnLeftUp or OnRightUp, from the
    -- pointer's step; it sets no flags, asks its stream (its own when it names none) for its scene at its frame, and
    -- then is done: see `KrolBoot.recordDone` in framework/25_hotspots_and_kinds.lua.)
    local inFramework = KrolBoot.recordDone ~= nil
    -- It may set flags, call the scene back, and name a scene to go to.
    if type(r.flags) == "table" and not inFramework then
        for name, value in pairs(r.flags) do Flags[name] = value end
    end
    -- (Games 22 to 25 and 01R: the change of scene is asked for first and OnDone called after, so a change OnDone asks
    -- for is dropped as the second in the frame.)
    if r.OnDone and not krol.feature.placeOnDoneAfterChange and not inFramework then r.OnDone(u) end
    if inFramework then
        if type(r.scene) == "string" and r.scene ~= "" then
            local st = (type(r.stream) == "string" and r.stream ~= "") and streamNamed(r.stream) or r.krolStreamMadeIn
            if st then st.pending, st.pendingFrame = r.scene, tonumber(r.frame) end
        end
        return KrolBoot.recordDone(u, r)
    end
    -- (Games 19 to 25, 01R and the second Dossier game: a place may name the stream whose scene it changes: the stones' closing film, in a
    -- stream of its own, sends the main stream back under the bridge so, and game 19's opened jetpack, in the item's
    -- stream, sends the main stream to its controls. Game 22 gives that stream the place's frame too.)
    -- (placeEmptySceneNoChange: a place whose scene is empty asks for no change.)
    if krol.feature.placeEmptySceneNoChange and r.scene == "" then
        -- (nothing asked)
    elseif r.scene and krol.feature.placeNamesStream and type(r.stream) == "string" and r.stream ~= Scene.streamName then
        local st = krol.feature.placeStreamTakesFrame and streamNamed(r.stream) or nil
        Scene:ChangeScene(r.stream, r.scene)
        if st and st.pending == r.scene and tonumber(r.frame) then st.pendingFrame = tonumber(r.frame) end
    elseif r.scene then
        -- (Games 19 to 25, 01R and the second Dossier game: a stream keeps the first change of scene asked for in a frame; a later one is
        -- dropped, as the original's stream manager does (see `KrolBoot.changeWaiting`). Game 21's basement door asks
        -- for the cellar's passage and, after it in the scene's list, for the hall beyond the closed door, both on the
        -- same click;
        -- keeping the later one, the basement could never be reached.)
        if not (krol.feature.changeWaitingKept and (KrolBoot.changeWaiting(streamNamed(Scene.streamName)) or string.lower(tostring(r.scene)) == "s32767")) then
            nextScene = r.scene
            -- (Games 22 to 25 and 01R: the frame of the node the scene shows, if the place names one.)
            nextFrame = tonumber(r.frame)
        end
    end
    if r.OnDone and krol.feature.placeOnDoneAfterChange then r.OnDone(u) end
end
-- (Game 22: a click, offered to the scene's records in a pass of its own before their work, as the original and its
-- interface offer it: from the front to the back by depth, those of equal depth the last made first. An Override that
-- is active and not done, as its last test left it, is asked through its `OnLeftClick`, and one that answers yes ends
-- the pass and keeps the click from every place; the nearest place under the pointer (`clickFor`) ends it too, and
-- takes the click in its own work. So a held piece set down by one square's script is not taken up again by the
-- square under the pointer, whose test still stands as the frame before left it.)
-- (Games 19 and 20 the same, over their layers: from the highest layer down, no lower than the highest taking the input (see
-- `KrolBoot.captureFrom`), each layer's records from the nearest back, those of equal depth the last to join the layer
-- first, whichever stream it is of (`krol.feature.clickTiesByMadeOrder`). Its right click is offered in a pass of the
-- same form to the Overrides' `OnRightClick` (`krol.feature.rightClickPass`, `byRight`); a place takes a right click
-- only if it is made to.)
function KrolBoot.clickPass(x, y, from, call, at, inView, byRight)
    local name = byRight and "OnRightClick" or "OnLeftClick"
    local stopAt = clickFor
    if byRight and not (clickFor and clickFor.rightClick == true) then stopAt = nil end
    local list = {}
    for k = 1, #streams do
        local st = streams[k]
        if KrolBoot.hears(k, from) and not (st.paused or st.held) then
            for i = 1, #st.records do
                local u = st.records[i]
                local r = krol.backing(u)
                if r.krolActive and not r.done and ((r.kind == "Override" and type(r[name]) == "function") or (stopAt and r == stopAt)) then
                    local made = krol.feature.clickTiesByMadeOrder and (r.madeOrder or 0) or k * 1e5 + i
                    list[#list + 1] = { u = u, r = r, z = KrolBoot.ownDepth(r) + KrolBoot.streamShare(k), made = made, st = st }
                end
            end
        end
    end
    table.sort(list, function(a, b)
        if a.z ~= b.z then return a.z > b.z end
        return a.made > b.made
    end)
    for _, e in ipairs(list) do
        if e.r == stopAt then return end
        local was = sceneGlobals
        sceneGlobals = e.st.globals or was
        local took = call(name, e.r[name], e.u, at, inView)
        sceneGlobals = was
        if took == true and krol.feature.clickTakenByYes then
            clickTaken = true
            return
        end
    end
end
-- (Games 22 to 25 and 01R: a pointer move, told to the records as the original tells them. As the original and its
-- interface do it: the game's window walks one list of every handler, from the back to the front by depth, those of
-- equal depth in the order they were made (the list is kept with a stable sort). Each record acts only if it is active
-- and the point, or whether it lies in the view, has changed since it last looked. One with a script for the move calls
-- its `OnMouseMove`; a place without one works out its own `mouseOver` (by its shape, carried by its transform), and,
-- held down as a push button, calls its `OnUp` on sliding off and its `OnDown` on sliding back on. So a script lying
-- behind the places it reads, or made before them, reads their hover as the last move left it. Before any record's
-- frame, as the original takes the window's messages before its update.)
function KrolBoot.pointerMove(x, y, inView, call)
    local list = {}
    -- (Games 22 to 25 and 01R: the point is the scene's cut toward zero; nothing behind the nearest stream begun with
    -- captureInput is told, nor any scene record while the scene side is paused.)
    -- (Games 19 and 20: every pass of the pointer but the button's letting go goes no lower than the highest layer
    -- taking the input; see `krol.feature.streamInputLayers`.)
    local from = krol.feature.streamInputLayers and KrolBoot.captureFrom(true) or nil
    -- (Games 21 and the second Dossier game: none while their scene side is paused, see Engine_GameWindow. Game 20:
    -- its scene's pointer step is passed over while paused, see `krol_tick`; the move told on coming onto a panel is
    -- not.)
    if krol.feature.pausedSceneHearsNoMove and KrolBoot.scenePaused then return end
    if krol.feature.pointerMoveCaptured then
        if KrolBoot.scenePaused then return end
        x, y = krol.whole.toward(x), krol.whole.toward(y)
        from = KrolBoot.captureFrom(true)
    end
    for k = 1, #streams do
        local st = streams[k]
        if KrolBoot.hears(k, from) and not (st.paused or st.held) then
            for i = 1, #st.records do
                local u = st.records[i]
                local r = krol.backing(u)
                -- (The first Dossier game: a record its scene has not yet added is not walked; see
                -- `KrolBoot.markRecordsAdded`.)
                if not krol.feature.recordsAddedAtUpdate or r.krolAdded then
                    list[#list + 1] = { u = u, r = r, z = KrolBoot.ownDepth(r) + KrolBoot.streamShare(k),
                                        made = krol.feature.moveOrderByMaking and (r.madeOrder or 0) or k * 1e5 + i, st = st }
                end
            end
        end
    end
    table.sort(list, function(a, b)
        if a.z ~= b.z then return a.z < b.z end
        return a.made < b.made
    end)
    for _, e in ipairs(list) do
        local r, u = e.r, e.u
        -- (The first Dossier game: the point alone, active, not done.)
        local same = r.moveX == x and r.moveY == y and (krol.feature.moveSeesPointOnly or r.moveIn == inView)
        if r.krolActive and not same and not (krol.feature.moveSeesPointOnly and r.done) then
            r.moveX, r.moveY, r.moveIn = x, y, inView
            if not r.done and krol.feature.startedFieldSet then r.started = true end
            if type(r.OnMouseMove) == "function" and (not krol.feature.onMouseMoveOverrideOnly or r.kind == "Override") then
                -- (The first Dossier game, its pointer step after every stream's work: the script reads `Scene` as
                -- its own scene stands, see `KrolBoot.enterStreamScene`.)
                if krol.feature.pointerStepAfterWork then
                    local was = KrolBoot.enterStreamScene(e.st)
                    call("OnMouseMove", r.OnMouseMove, u, Point:New(x, y), inView)
                    KrolBoot.leaveStreamScene(was)
                else
                    local was = sceneGlobals
                    sceneGlobals = e.st.globals or was
                    call("OnMouseMove", r.OnMouseMove, u, Point:New(x, y), inView)
                    sceneGlobals = was
                end
            elseif r.kind == "NavLogic" and placed(r) then
                local px, py = KrolBoot.throughStream(e.st, x, y)
                local m = r.transform
                if getmetatable(m) == Matrix and not (m.a == 1 and m.b == 0 and m.c == 0 and m.d == 1 and m.tx == 0 and m.ty == 0) then
                    local inv = m:Inverse()
                    px, py = x * inv.a + y * inv.c + inv.tx, x * inv.b + y * inv.d + inv.ty
                end
                local was = r.mouseOver
                r.mouseOver = onPlace(r, px, py)
                if r.mouseMode == "OnDownAndUp" and r.pushed then
                    if r.mouseOver and not was and r.OnDown then call("OnDown", r.OnDown, u) end
                    if was and not r.mouseOver and r.OnUp then call("OnUp", r.OnUp, u) end
                end
            end
        end
    end
end

