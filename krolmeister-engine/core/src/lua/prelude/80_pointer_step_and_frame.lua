-- Part of the Krolmeister Project (2019-2026).
-- ── the pointer step and each frame ───────────────────────────────────────
-- (The first Dossier game: the pointer step comes after every stream's records have done their
-- work. In order: the move, told back to front, a record acting only when the point differs from its last (see
-- `KrolBoot.pointerMove`); the click, walked from the nearest back (see `KrolBoot.clickWalk`); the right click; the
-- left button's going down and up; the right's; and the wheel with its notches. The whole step is passed over while the
-- scene side is held or the pointer is on a panel. The right click is walked as the left is (see
-- `KrolBoot.clickWalk`); the buttons' going down and up and the wheel go to every record active and not done, in the
-- same order from the nearest back, none ending it.)
function KrolBoot.pointerStep(x, y, s)
    if KrolBoot.sceneHeld or s.onPanel then return end
    KrolBoot.pointerMove(x, y, mouseIn, call)
    if s.clicked then KrolBoot.clickWalk(x, y) end
    local function each(name, ...)
        local walk = KrolBoot.nearestFirst(function(r) return type(r[name]) == "function" end)
        for _, e in ipairs(walk) do
            local r = e.r
            if r.krolActive and not r.done and type(r[name]) == "function" then
                r.started = true
                local was = KrolBoot.enterStreamScene(e.st)
                call(name, r[name], e.u, mouseAt, mouseIn, ...)
                KrolBoot.leaveStreamScene(was)
            end
        end
    end
    if s.right then KrolBoot.clickWalk(x, y, true) end
    if s.pressed then each("OnLeftDown") end
    if s.clicked then each("OnLeftUp") end
    if s.rightPressed then each("OnRightDown") end
    if s.rightReleased then each("OnRightUp") end
    if (s.wheel or 0) ~= 0 then each("OnMouseScroll", s.wheel) end
end
-- (The frame's start: the award screen watched, the clocks, the game's own save owed and a load owed.)
function KrolBoot.frameStart(dt)
    if KrolBoot.watchAwardScreen then KrolBoot.watchAwardScreen() end
    clockMs = clockMs + (dt or 0)
    KrolBoot.frameSeconds = (dt or 0) / 1000
    -- (The frame's number: a record updated in this frame keeps it; see `KrolBoot.updateAgain`.)
    KrolBoot.frameCount = (KrolBoot.frameCount or 0) + 1
    -- (Games 26 to 32: the run's time, each frame's step added before the records' work, as the originals' clock goes
    -- on (game 32's); a strip's play ends by it, see `KrolBoot.stripEnd`.)
    if krol.feature.runClockSeconds then KrolBoot.runSeconds = (KrolBoot.runSeconds or 0) + KrolBoot.frameSeconds end
    clickTaken = false
    -- (The game's own save owed by the last frame, at that frame's end: see `KrolBoot.autoSave`.)
    if KrolBoot.autoSaveOn and KrolBoot.autoSave then KrolBoot.autoSave() end
    -- (Games 22 to 25 and 01R: a load or new game asked of the loader in the last frame is carried out now. See
    -- `loader`.)
    if KrolBoot.loadOwed ~= nil then
        local name = KrolBoot.loadOwed
        KrolBoot.loadOwed = nil
        Message:Send("hide", "LoadDialog")
        Message:Send("collapse", "LoadList")
        if string.lower(name) == "_startnewgame_" then KrolBoot.newGame() else KrolBoot.loadNamed(name) end
        KrolBoot.clearPlayed()
    end
end
-- (The nearest place that takes this frame's click, set as `clickFor`.)
function KrolBoot.nearestClickPlace(x, y, clicked, pressed, right, pointerHeld, captureFrom)
    if (clicked or pressed or right) and not krol.feature.pointerStepAfterWork and not pointerHeld then
        local nearest, nearestMade = nil, nil
        -- (Which button: a right click is looked for only among places that take one; see `work.NavLogic`.)
        local byRight = right and not (clicked or pressed)
        for k = 1, #streams do
            local st = streams[k]
            if KrolBoot.hears(k, captureFrom) and not (st.paused or st.held) then
                for i = 1, #st.records do
                    local r = krol.backing(st.records[i])
                    if r.kind == "NavLogic" and r.krolActive and not r.done and placed(r) and (r.rightClick == true) == byRight then
                        local px, py = KrolBoot.throughStream(st, x, y)
                        local m = r.transform
                        if getmetatable(m) == Matrix and not (m.a == 1 and m.b == 0 and m.c == 0 and m.d == 1 and m.tx == 0 and m.ty == 0) then
                            local inv = m:Inverse()
                            px, py = x * inv.a + y * inv.c + inv.tx, x * inv.b + y * inv.d + inv.ty
                        end
                        if onPlace(r, px, py) then
                            local z = KrolBoot.ownDepth(r) + KrolBoot.streamShare(k)
                            -- (Of places equally near, the last made: it is the one drawn over the others. Games 19 and
                            -- 20: the last to join its layer, whichever stream it is of.)
                            local made = krol.feature.clickTiesByMadeOrder and (r.madeOrder or 0) or nil
                            if not nearest or z > nearest or (z == nearest and (made == nil or made >= nearestMade)) then
                                nearest, nearestMade, clickFor, clickForZ = z, made, r, z
                            end
                        end
                    -- (Games 26 to 32: a sink takes every click inside it, for nobody behind it; see framework/25_hotspots_and_kinds.lua.)
                    elseif r.kind == "Sink" and r.krolActive and KrolBoot.sinkTakes and KrolBoot.sinkTakes(r, x, y) then
                        local z = KrolBoot.ownDepth(r) + KrolBoot.streamShare(k)
                        if not nearest or z >= nearest then nearest, clickFor, clickForZ = z, false, z end
                    end
                end
            end
        end
    end
end
-- (The game's clock and play time, each frame.)
function KrolBoot.frameClock(dt)
    -- (Games 22 to 25 and 01R, as the original runs the clock (game 22): for whoever is played, the play time
    -- counts each frame's milliseconds, and once it reaches the next step (playerTimeScale seconds after the last, what
    -- the frame went past it dropped) the minute goes on by one, to the next day at 1440. It stands still while the
    -- root or the scene side is paused: "disable" sent to Engine_GameWindow pauses the scene side, and the scripts'
    -- modal dialog sends it whenever it shows, the cheat dialog's among them; the window's focus is the platform's.)
    -- (Games 21 and the second Dossier game: games 22 to 25 and 01R's clock step, word for word, held by their root
    -- handler's pause, which Engine_GameWindow's "disable" sets (see `KrolBoot.rootPaused`). Game 20: the same minutes
    -- and days, its next step set afresh whenever its root handler goes on after a pause and at a new game, as the
    -- first Dossier game's. In none of the four is the clock tied to who is played.
    -- The cheat dialog holds it here too, Krolmeister's own dialog standing in for the scripts' modal one.)
    if krol.feature.gameClockSteps then
        -- (The first Dossier game: the same steps, while a player is playing; the next step is set afresh on going on
        -- after a pause, the cheat dialog's among them.)
        local runs = not cheat.open and not KrolBoot.scenePaused and not KrolBoot.sceneHeld and not KrolBoot.rootPaused
                     and (not krol.feature.clockNeedsPlayer or kept.CurrentPlayerName ~= nil)
        if not runs then flow.pausedClock = true end
        if runs and flow.pausedClock and krol.feature.clockStepRestartsAfterPause then
            flow.pausedClock = nil
            local scale = type(KrolBoot.boot) == "table" and tonumber(KrolBoot.boot.playerTimeScale) or (krol.feature.clockStepOneSecond and 1 or 5)
            flow.nextTickMs = (flow.playMs or 0) + scale * 1000
        end
        if runs then
            local scale = type(KrolBoot.boot) == "table" and tonumber(KrolBoot.boot.playerTimeScale) or (krol.feature.clockStepOneSecond and 1 or 5)
            flow.playMs = (flow.playMs or 0) + (dt or 0)
            flow.nextTickMs = flow.nextTickMs or scale * 1000
            if flow.playMs >= flow.nextTickMs then
                flow.nextTickMs = flow.playMs + scale * 1000
                flow.minutes = math.floor(flow.minutes) + 1
                if flow.minutes >= 1440 then flow.day, flow.minutes = flow.day + 1, 0 end
            end
        end
    end
    -- (Games 19, 20 and 21: the play time `Game.time` answers counted as games 22 to 25 and 01R's, each frame's
    -- milliseconds, held while the cheat dialog is open as there. No script of the three reads it.)
    -- (Games 20 and 21: counted in the clock's step above.)
    if krol.feature.playTimeCountsFrames and not cheat.open then flow.playMs = (flow.playMs or 0) + (dt or 0) end
end
-- (The keys typed and pressed, each frame, and the cheat dialog's time.)
function KrolBoot.frameKeys(dt)
    interfaceKeys(krol.typed())
    KrolBoot.editKeys(krol.keys())
    -- (The keys the interface's focused control or its panels' focus moves take: see `KrolBoot.focusKeys`.)
    local keyList = KrolBoot.focusKeys(krol.keys())
    cheat.passed(dt or 0)
    if krol.feature.keysByOwnHandlers then cheat.keys(KrolBoot.keysRecordsFirst(keyList))
    -- (Games 26 to 32: once a game runs it keeps no key for itself, every one going to the scene's passes, see
    -- `KrolBoot.keyPass`.)
    elseif KrolBoot.keyPass then deliverKeys(keyList)
    elseif krol.keyState.repeatPath then KrolBoot.cheatKeysFirst(keyList)
    else cheat.keys(keyList) end
    if krol.feature.keysToRecordsAfterCheat and not krol.keyState.repeatPath and not cheat.open and not KrolBoot.scenePaused then deliverKeys(keyList) end
    if krol.feature.tasksTicked and KrolBoot.tickTasks then KrolBoot.tickTasks() end
end
-- (The node's turning, each frame; gives back the click and the button's going down as they stand after it.)
function KrolBoot.nodeTurning(x, y, clicked, pressed, down)
    -- Games 20 to 25, 01R and the second Dossier game's node (a background film whose frames are its facings), as the
    -- original does it (games 26 to 32 turn theirs by the summary's own hotspots and keys: `KrolBoot.makeTurnSpots`).
    -- The interface's start-up names three areas of the scene: a margin at each side and a strip along the bottom
    -- (`leftNodeHotspot`, `rightNodeHotspot`, `uturnNodeHotspot`). The pointer coming into a side margin, where the
    -- node can turn that way (always, unless the summary says `wrap = false`: then not past its last facing to the left
    -- or its first to the right), marks that side and the time; while marked, the pointer shows the interface's left or
    -- right node pointer, and the node turns a facing that way once the pointer has rested there half a second, or a
    -- fifth of a second with the button held; a click there turns it at once. The turning goes on while the pointer
    -- stays, the wait starting again after each facing. Over the bottom strip, where the summary allows it
    -- (`enableUturn`, on unless it says otherwise), the pointer is the turn-about one and a click turns the node half
    -- way round. The left and right arrow keys act as the pointer coming into the left or right margin, and letting go
    -- of one as leaving it, until the pointer next moves. The node is shown at once at the facing turned to, in the
    -- same frame. (A frame on is a turn to the left.) Game 19 the same (the same three areas, waits, click and arrow
    -- keys, the node pointers), but its summary has no `wrap`, `enableRotate` or `enableUturn`: it always turns both
    -- ways and about.
    nodeEdge = nil
    local bareDialog = krol.feature.nodeTurnsAlways
    -- (Games 26 to 32: every stream's node, by its summary's own hotspots and keys and its update; the facing turned
    -- to shown in the same frame. See `KrolBoot.makeTurnSpots`.)
    if krol.feature.nodeTurning and krol.feature.nodeTurnSpots then
        for k = 1, #streams do
            local st = streams[k]
            local s = st.themeSummary
            local n = (s and s.krolStream == st) and (tonumber(s.bgFrames) or 0) or 0
            if n > 1 and not st.held then
                local cur = (st.frame or 0) % n
                if s.nodeTarget == nil or s.nodeShown ~= cur then s.nodeTarget = cur end
                KrolBoot.turnSpotsTick(s)
                if s.nodeTarget ~= cur then st.frame = s.nodeTarget end
                s.nodeShown = st.frame
            end
        end
        return clicked, pressed
    end
    if krol.feature.nodeTurning then
        local s = mainStream.themeSummary
        local n = (s and s.krolStream == mainStream) and (tonumber(s.bgFrames) or 0) or 0
        if n > 1 and not mainStream.held then
            local now = clockMs / 1000
            -- (The areas are the viewport's, as the boot scripts give them.)
            local vc = KrolBoot.viewportConfig or {}
            local bc = KrolBoot.boot or {}
            local boot = {
                leftNodeHotspot = vc.leftNodeHotspot or bc.leftNodeHotspot,
                rightNodeHotspot = vc.rightNodeHotspot or bc.rightNodeHotspot,
                uturnNodeHotspot = vc.uturnNodeHotspot or bc.uturnNodeHotspot,
            }
            local function within(a, dx, dy, dr, db)
                if isValue(a) then return x >= a.left and x < a.right and y >= a.top and y < a.bottom end
                return x >= dx and x < dr and y >= dy and y < db
            end
            local view = not swallowed and mouseIn
            local cur = (mainStream.frame or 0) % n
            -- (A facing set otherwise, by a script, is the one to turn from.)
            if s.nodeTarget == nil or s.nodeShown ~= cur then s.nodeTarget = cur end
            local wraps = bareDialog or s.wrap ~= false
            if mouseMoved then KrolBoot.nodeKey = nil end
            local key = KrolBoot.nodeKey
            -- (From game 24 on, as the original does: a summary may stop turning to the sides, `enableRotate`,
            -- on unless it says otherwise, as `enableUturn` stops the turn about.)
            local rotates = bareDialog or s.enableRotate ~= false
            local inLeft = rotates and ((view and within(boot.leftNodeHotspot, 0, 0, 30, 365)) or key == "left")
            local inRight = rotates and not inLeft and ((view and within(boot.rightNodeHotspot, 610, 0, 640, 365)) or key == "right")
            if inLeft and (wraps or cur < n - 1) then
                if s.nodeSide ~= "left" then s.nodeSince = now end
                s.nodeSide = "left"
            elseif inRight and (wraps or cur > 0) then
                if s.nodeSide ~= "right" then s.nodeSince = now end
                s.nodeSide = "right"
            else
                s.nodeSide = nil
            end
            local uturn = (bareDialog or s.enableUturn ~= false) and view and within(boot.uturnNodeHotspot, 0, 365, 640, 385)
            if clicked and not clickFor then
                if (inLeft or inRight) and view then
                    s.nodeSince = now - 0.5
                    clicked, pressed = false, false
                elseif uturn then
                    s.nodeTarget = (s.nodeTarget + math.floor(n / 2)) % n
                    clicked, pressed = false, false
                end
            end
            if s.nodeSide and s.nodeSince and (now >= s.nodeSince + 0.5 or (down and now >= s.nodeSince + 0.2)) then
                s.nodeTarget = (cur + (s.nodeSide == "right" and n - 1 or 1)) % n
            end
            -- (Shown at once at the facing turned to; the wait starts again.)
            if s.nodeTarget ~= cur then
                mainStream.frame = s.nodeTarget
                s.nodeSince = now
            end
            s.nodeShown = mainStream.frame
            if s.nodeSide then nodeEdge = s.nodeSide .. "Node" elseif uturn then nodeEdge = "uturnNode" end
        end
    end
    return clicked, pressed
end
-- (Every stream's work, in the order they are updated, each stream's records drawn after its work.)
function KrolBoot.workAllStreams(dt, x, y, workOrder, captureFrom, wasSwallowed, allShown, clicked, pressed, released,
                                 rightPressed, rightReleased)
    -- (One stream's records that show, drawn from the farthest to the nearest.)
    local function drawStreamShown(st, shown)
        if KrolBoot.forFramework ~= nil then
            KrolBoot.treeOrder(st, shown)
        else
            table.sort(shown, function(a, b)
                if a.z ~= b.z then return a.z < b.z end
                return a.n < b.n
            end)
        end
        Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = st.time, st.scene, st.name, st.elapsed or 0, st.frame or 0
        -- The flashlight, as the original does it: a flashlight record that is active and on draws its mask picture,
        -- where it is (at the pointer), into a stencil and not onto the screen; a picture marked "masked" that is drawn
        -- after it in the frame is drawn only where the stencil was not written, so it has a hole in the mask picture's
        -- own shape. A masked picture drawn before the flashlight (it lies farther) is drawn whole, and a picture not
        -- marked is never cut. Nothing goes by depth otherwise. (The stencil is cleared every frame.)
        local beam, beamZ, beamN = nil, 0, 0
        for k = 1, #st.records do
            local r = krol.backing(st.records[k])
            if r.kind == "Flashlight" and r.krolActive and (r.on or beamForced) then
                beam, beamZ, beamN = r, tonumber(r.z) or 0, k
            end
        end
        for k = 1, #shown do
            local z, n = shown[k].z, shown[k].n
            if beam and shown[k].r.masked and (z > beamZ or (z == beamZ and n > beamN)) and type(beam.ovl) == "string" then
                KrolBoot.beamHole(beam, x, y)  -- (where the mask is: see there)
            else
                krol.hole()
            end
            -- (Games 26 to 32: held to the clips of the transformers above it, see `KrolBoot.drawClip`.)
            local clipped = KrolBoot.drawClip ~= nil and KrolBoot.drawClip(shown[k].r)
            call("drawing", draw[shown[k].r.kind], shown[k].r, shown[k].u)
            if clipped then KrolBoot.drawClip(nil) end
        end
        krol.hole()
    end
    local oi = 0
    while true do
        oi = oi + 1
        -- (The first Dossier game: the walk goes down the streams' list as it stands, so a stream begun during it, put
        -- at the list's end, is updated in the same frame.)
        if oi > #workOrder and krol.feature.streamsBegunInWalkWorked then
            for j = #workOrder + 1, #streams do workOrder[j] = j end
        end
        if oi > #workOrder then break end
        local i = workOrder[oi]
        local st = streams[i]
        -- (endedStreamPassedOver: a stream ended before its turn in the walk is taken away unworked and undrawn.)
        if not (krol.feature.endedStreamPassedOver and st.ended and st ~= mainStream) then
            -- (Games 21 to 25, 01R and the second Dossier game: a stream held by one that captures the input runs on, told of no click, as one
            -- behind it does:
            -- game 24's finale changes the main stream's scene from the relief's stream, and that scene ends the relief's
            -- stream, so the main stream must run while held. What is known of the original's item views is that they hold
            -- the input.) (Games 19 and 20: every stream is updated, whatever takes the input.)
            local stopped = st.paused or (st.held and not krol.feature.heldStreamRunsOn) or cheat.open or KrolBoot.scenePaused == true
            -- (A stream that is stopped is drawn as it stands; it is told of no click and its clock does not run. One
            -- behind a stream that captures the input runs on but is told of no click.)
            local deaf = not KrolBoot.hears(i, captureFrom) or (st.held and krol.feature.heldStreamRunsOn)
            swallowed = wasSwallowed or stopped or deaf
            -- (Games 22 to 25 and 01R: a record's letting go asks only that it is
            -- active and not done, so the records of a scene side paused still hear it; the right button's as the left's.)
            -- (Games 21 and the second Dossier game: the same, their records' passes testing the pause as games 22 to 25
            -- and 01R's do;
            -- their records are told the letting go as OnLeftUp, see `workStream`.)
            local letGoOnly = krol.feature.pausedSideHearsLetGo and KrolBoot.scenePaused == true
                               and not st.paused and not cheat.open
            KrolBoot.releasedNow = (not stopped or letGoOnly) and not deaf and released
            KrolBoot.pausedLetGo = letGoOnly and not krol.feature.leftUpByButtonState and KrolBoot.releasedNow
            KrolBoot.rightPressedNow = not stopped and not deaf and not swallowed and rightPressed
            -- (The right button's letting go the same, for 22, 21 and the second Dossier game: told while paused.)
            KrolBoot.rightReleasedNow = ((not stopped and not swallowed) or (letGoOnly and not wasSwallowed)) and not deaf and rightReleased
            local shown = {}
            workStream(st, stopped and 0 or dt, not stopped and not deaf and clicked, not stopped and not deaf and pressed, shown)
            -- (Games 22 to 25 and 01R: the records the scripts own and no longer hold let go, see
            -- `KrolBoot.collectDropped`.)
            if krol.feature.ownedRecordsCollected and not stopped then KrolBoot.collectDropped(st, shown) end
            if krol.feature.sceneDrawnAsOneList then
                -- (Drawn once every stream has run: see after this loop. Games 19 and 20: a stream's summary at the bottom
                -- of its own layer.)
                for k = 1, #shown do
                    local e = shown[k]
                    local back = krol.feature.summaryAtLayerBottom and -5e5 or -1e9
                    e.world = (e.r.kind == "Summary" and back or KrolBoot.ownDepth(e.r)) + (st.zShare or 0)
                    e.made = e.r.madeOrder or 0
                    allShown[#allShown + 1] = e
                end
                shown = {}
            end
            -- (The first Dossier game: drawn after the pointer step; see after this loop.)
            if krol.feature.pointerStepAfterWork then shown = {} end
            drawStreamShown(st, shown)
            if nextScene then
                -- (Games 20 to 25, 01R and the second Dossier game: not over a change another stream asked for this stream first.)
                if not (krol.feature.pendingSceneKept and st.pending ~= nil) then
                    st.pending = nextScene
                    st.pendingFrame = nextFrame
                end
                nextScene, nextFrame = nil, nil
            end
        end
    end
    swallowed = wasSwallowed
    KrolBoot.pausedLetGo = false
end
-- (The pointer step after the records' work, and the records that show gathered for drawing.)
function KrolBoot.pointerStepAndShown(x, y, pointerStepState, workOrder, allShown)
    -- (The first Dossier game: the pointer step after every stream's work, and then what shows
    -- is drawn, as it stands after the step, by one drawer for every stream: all streams' records as one list by their
    -- own depth from the lowest up, equal depths in the order made (the list the pointer walks from its end); the
    -- interface after them. Records made in one frame in two streams are added there in the order the scenes update,
    -- here the order made.)
    if pointerStepState then
        KrolBoot.pointerStep(x, y, pointerStepState)
        for oi = 1, #workOrder do
            local st = streams[workOrder[oi]]
            if st then
                local shown = {}
                KrolBoot.shownOf(st, shown)
                for k = 1, #shown do
                    local e = shown[k]
                    e.world, e.made = e.z, e.r.madeOrder or 0
                    -- (A record its scene has not yet added is not drawn: see `KrolBoot.markRecordsAdded`.)
                    if e.r.krolAdded then allShown[#allShown + 1] = e end
                end
            end
        end
    end
end
-- (Every stream's records that show, drawn as one list.)
function KrolBoot.drawAllShown(allShown, x, y)
    -- (Games 22 to 25 and 01R and the first Dossier game: the whole scene side is drawn as one list by depth, records
    -- of equal depth in the order they were made; each drawn with its own stream's scene as the current one.)
    if #allShown > 0 then
        table.sort(allShown, function(a, b)
            if a.world ~= b.world then return a.world < b.world end
            return a.made < b.made
        end)
        -- (The flashlight as above, over the whole list: a masked picture drawn after it is cut by its mask.)
        local beam, beamAt = nil, 0
        for k = 1, #allShown do
            local r = allShown[k].r
            if r.kind == "Flashlight" and r.krolActive and (r.on or beamForced) then beam, beamAt = r, k end
        end
        local last = Scene.streamName
        local base = view
        for k = 1, #allShown do
            local e = allShown[k]
            local st = e.st
            -- (A stream given a transform (Streams:SetTransform: the phone's camera zooms and pans the streams under
            -- its own so) has its records drawn through it. As the scripts give it, a move and an even scaling.
            -- Games 22 to 25 and 01R only; the other engines drawn here draw a stream with no transform.)
            local m = krol.feature.streamTransforms and st.transform or nil
            if getmetatable(m) == Matrix and not (m.a == 1 and m.d == 1 and m.tx == 0 and m.ty == 0) then
                useView({ x = base.x + m.tx * base.s, y = base.y + m.ty * base.s, s = base.s * m.a })
            else
                useView(base)
            end
            Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = st.time, st.scene, st.name, st.elapsed or 0, st.frame or 0
            -- (For tests: the streams in the order their records are drawn, see `krol_debug_layers`.)
            if KrolBoot.drawnWatch and KrolBoot.drawnWatch[#KrolBoot.drawnWatch] ~= st.name then
                KrolBoot.drawnWatch[#KrolBoot.drawnWatch + 1] = st.name
            end
            if beam and e.r.masked and k > beamAt and type(beam.ovl) == "string" then
                KrolBoot.beamHole(beam, x, y)
            else
                krol.hole()
            end
            call("drawing", draw[e.r.kind], e.r, e.u)
        end
        useView(base)
        krol.hole()
        local st = streamNamed(last) or streams[#streams]
        if st then Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = st.time, st.scene, st.name, st.elapsed or 0, st.frame or 0 end
    end
end
-- (The buttons' letting go owed, told to the records.)
function KrolBoot.tellLetGo(ix, iy)
    -- The button's letting go, told once the click has been dealt with, as the original does: each frame it tells a
    -- click first and the button's going down or up after. It is not told if the click has brought a panel of the
    -- interface up under the pointer. (So the Quit button stays in its pressed picture under the quit dialog, as in
    -- the original.)
    -- (Games 22 to 25 and 01R: the right button's letting go, after the left's.)
    local rightOwed = KrolBoot.rightUpOwed
    KrolBoot.rightUpOwed = {}
    if #upOwed > 0 then
        local owed = upOwed
        upOwed = {}
        -- (The first Dossier game: not told while the scene side is held, as the quit dialog's
        -- modal holds it in the frame of the click that brings it up.)
        if krol.feature.leftUpHeldByScenePause then
            if not KrolBoot.sceneHeld then
                for i = 1, #owed do call("OnLeftUp", owed[i][1], owed[i][2], mouseAt, mouseIn) end
            end
        elseif krol.feature.leftUpHeldByPanelTake then
            -- (Games 22 to 25 and 01R, as game 22 and its interface do: held back only when a panel's control
            -- took this frame's click or its letting go; see `interfaceMouse`.)
            if not KrolBoot.uiTook then
                for i = 1, #owed do call("OnLeftUp", owed[i][1], owed[i][2], mouseAt, mouseIn) end
            end
        elseif not interfaceCovers(ix, iy) then
            for i = 1, #owed do call("OnLeftUp", owed[i][1], owed[i][2], mouseAt, mouseIn) end
        end
    end
    for i = 1, #rightOwed do call("OnRightUp", rightOwed[i][1], rightOwed[i][2], mouseAt, mouseIn) end
end
-- (The wheel's notches, told to the records.)
function KrolBoot.tellWheel(wheel, captureFrom)
    -- (Games 22 to 25 and 01R, as game 22 does: the wheel last, told as OnMouseScroll, with the point, whether it is in
    -- the view and the notches, to every active Override not done, as the buttons' going down and up are. The records
    -- are told from the nearest back, and a scene side paused hears none: Krolmeister's choice.)
    if krol.feature.wheelToldToRecords and wheel ~= 0 and not KrolBoot.scenePaused then
        local list = {}
        for k = 1, #streams do
            local st = streams[k]
            if KrolBoot.hears(k, captureFrom) and not (st.paused or st.held) then
                for i = 1, #st.records do
                    local u = st.records[i]
                    local r = krol.backing(u)
                    if r.kind == "Override" and type(r.OnMouseScroll) == "function" then
                        list[#list + 1] = { u = u, r = r, st = st, z = KrolBoot.ownDepth(r) + KrolBoot.streamShare(k), made = r.madeOrder or 0 }
                    end
                end
            end
        end
        table.sort(list, function(a, b)
            if a.z ~= b.z then return a.z > b.z end
            return a.made > b.made
        end)
        for _, e in ipairs(list) do
            if e.r.krolActive and not e.r.done then
                e.r.started = true
                local was = sceneGlobals
                sceneGlobals = e.st.globals or was
                call("OnMouseScroll", e.r.OnMouseScroll, e.u, mouseAt, mouseIn, wheel)
                sceneGlobals = was
            end
        end
    end
end
-- (Games 26 to 32: the update given again, in the frame's changes of scene, as a stream enters a scene: every stream's
-- records in turn, with no time passing and no pointer news; the entered scene's records have their first update so,
-- RunOnce among it, and those already updated in the frame only their kind's own work (see `workStream`).)
function KrolBoot.updateAgain()
    local saved = { KrolBoot.releasedNow, KrolBoot.pausedLetGo, KrolBoot.rightPressedNow, KrolBoot.rightReleasedNow,
                    rightClicked, mouseMoved, swallowed }
    KrolBoot.releasedNow, KrolBoot.pausedLetGo, KrolBoot.rightPressedNow, KrolBoot.rightReleasedNow = false, false, false, false
    rightClicked, mouseMoved, swallowed = false, false, true
    KrolBoot.updatingAgain = true
    local k = 0
    while k < #streams do
        k = k + 1
        local st = streams[k]
        if not st.ended and st.scene ~= nil and st.scene ~= "" then workStream(st, 0, false, false, {}) end
    end
    KrolBoot.updatingAgain = nil
    KrolBoot.releasedNow, KrolBoot.pausedLetGo, KrolBoot.rightPressedNow, KrolBoot.rightReleasedNow = saved[1], saved[2], saved[3], saved[4]
    rightClicked, mouseMoved, swallowed = saved[5], saved[6], saved[7]
end
-- (The changes of scene owed, made; gives back whether the main stream changed scene.)
function KrolBoot.changeScenes()
    if jumpTo ~= nil then
        mainStream.pending = jumpTo
        jumpTo = nil
    end
    local mainChanged = false
    -- (Games 26 to 32: a stream begun while the streams are worked is begun as their work ends, its first scene made at
    -- once, before the frame is drawn. So a stream a scene made here begins (the place's own, begun as the main stream
    -- enters the place) has its first scene made in this same step; the place's fidgets of game 30's base find their
    -- masters so.)
    local listed, i = #streams, 0
    -- (Game 20: in the order of its list, as its streams are updated; see `KrolBoot.workOrder`.)
    local order = krol.feature.sceneChangesInWorkOrder and KrolBoot.workOrder() or nil
    while true do
        i = i + 1
        if i > (KrolBoot.forFramework ~= nil and #streams or listed) then break end
        local st = streams[order and order[i] or i]
        -- (Games 26 to 32: a stream's change of scene is made in its own update, which an error line written in the
        -- frame passes over; a stream begun in the frame still has its first scene made.)
        local passed = KrolBoot.errorRaised and KrolBoot.errorRaised() and st.scene ~= nil and st.scene ~= ""
        if st.pending ~= nil and not st.ended and not passed then
            local to = st.pending
            st.pending = nil
            if st == mainStream then mainChanged = true end
            -- (Games 22 to 25 and 01R and the first Dossier game: as a stream changes scene, the streams its scenes
            -- began to end with the scene are ended, whichever stream it is. Game 19 the same, its stream handling the
            -- first Dossier game's.)
            if krol.feature.streamsEndWithBeginner then
                for _, c in ipairs(streams) do
                    if c ~= st and c.beganBy == st.name and c.ends == "withScene" then c.ended = true end
                end
            end
            -- (A scene begins at the frame its node was named to be shown at, or the first.)
            st.frame = st.pendingFrame or 0
            st.pendingFrame = nil
            -- (The first Dossier game: a new stream's first scene is entered as it is begun, see `Scene:BeginStream`;
            -- its records, as every scene's, are added at the stream's next update.)
            enterStream(st, to)
            -- (Games 26 to 32: as the stream enters its scene every record is updated again (see
            -- `KrolBoot.updateAgain`); a change the stream is asked for meanwhile is made at once, with the original's
            -- log line, so a scene that only passes the stream on is left in the same step. At the tenth such change in
            -- a row the original's error line instead, the change left waiting for the next frame.)
            if krol.feature.housekeepingChanges then
                local where = KrolBoot.programWord("scene-change", "maintenance_where", "")
                local caption = where ~= "" and where .. ": " or ""
                local depth = 0
                while true do
                    KrolBoot.updateAgain()
                    if st.pending == nil or st.ended then break end
                    if depth >= 10 then
                        KrolBoot.errorLine(where, KrolBoot.programWord("scene-change", "housekeeping_loop",
                                                                      "(too many passing scenes in a row)"))
                        break
                    end
                    local line = KrolBoot.programWord("scene-change", "housekeeping", "(stream passed from %s to %s at once)")
                    krol.log(caption .. string.format(line, string.upper(tostring(st.scene)), string.upper(tostring(st.pending))))
                    depth = depth + 1
                    local next = st.pending
                    st.pending = nil
                    st.frame = st.pendingFrame or 0
                    st.pendingFrame = nil
                    enterStream(st, next)
                end
            end
        end
    end
    return mainChanged
end
-- (The streams ended with the streams that began them.)
function KrolBoot.cascadeStreamEnds()
    -- (Games 22 to 25 and 01R and the first Dossier game: a stream ending ends with it the streams it began that are
    -- not to be ended by hand, and theirs in turn. Game 19 the same.)
    if krol.feature.streamEndsCascade then
        local more = true
        while more do
            more = false
            for _, st in ipairs(streams) do
                if st.ended then
                    for _, c in ipairs(streams) do
                        if not c.ended and c ~= mainStream and c.beganBy == st.name and c.ends ~= nil and c.ends ~= "manual" then
                            c.ended, more = true, true
                        end
                    end
                end
            end
        end
    end
end
-- (The streams ended, taken away.)
function KrolBoot.removeEndedStreams(mainChanged)
    for i = #streams, 2, -1 do
        local st = streams[i]
        if st.ended or (not krol.feature.streamsEndWithBeginner and mainChanged and st.withScene and st.time > 0) then
            -- (No game but the first Dossier game names a script OnStreamEnd, and no script of games 19, 20, 21,
            -- D02 or 26 to 32 is so named: it is run, if the game has one, in the first Dossier game only.)
            if krol.feature.streamEndScript and krol.has("OnStreamEnd") and st.globals then
                sceneGlobals = st.globals
                krol.include("OnStreamEnd", "", st.globals)
            end
            clearStream(st)
            if KrolBoot.streamGone then KrolBoot.streamGone(st) end
            table.remove(streams, i)
            -- (The item looked at in this stream is given back: see `KrolBoot.itemChosen`.)
            if st.name == Player.curViewableStream then
                Player.curViewableStream = ""
                if Inventory[string.sub(st.name, 8)] == nil then krol.fallback("lua.stream.item_return_missing", st.name) end
                Player:AddInventoryItem(Inventory[string.sub(st.name, 8)])
            end
            -- (See `Scene:BeginStream`: the scene of the stream that began this one is made afresh.)
            if st.afresh then
                local from = streamNamed(st.beganBy or mainStream.name) or mainStream
                -- (Games 22 to 25 and 01R and the first Dossier game: a change to that scene at its frame is waiting
                -- for it, unless one already is. Game 19 the same.)
                if krol.feature.afreshSceneWaits then
                    if from.scene ~= "" and from.pending == nil then from.pending, from.pendingFrame = from.scene, from.frame end
                elseif from.scene ~= "" and from.pending == nil then
                    enterStream(from, from.scene, true)
                end
            end
        end
    end
end
function krol_tick(dt)
    -- (While the modern view's own menu is up the game stands still.)
    if KrolBoot.modernMenu then return end
    KrolBoot.frameStart(dt)
    local rx, ry, clicked, pressed, down, right, clickEvent, rightEvent, rightDown = krol.pointer()
    -- (Games 22 to 25 and 01R, as game 22 does: the right button's going down and up, by its state against the last
    -- frame's, are told to the scripted records as the left's are, after them.)
    local rightPressed, rightReleased = rightDown and not KrolBoot.rightWasDown, KrolBoot.rightWasDown and not rightDown
    KrolBoot.rightWasDown = rightDown
    -- (Games 22 to 25 and 01R, as game 22 does: the scene is told a click as the button's going down and up made it,
    -- however quick, and the button's going down or up by its state against the last frame's. The interface keeps
    -- the click by the button's state.)
    local uiClicked, released = clicked, clicked
    if krol.feature.clickByButtonEvents then clicked, right = clickEvent, rightEvent end
    -- (The pointer in the scene's figures, x and y, and in the interface's, ix and iy.)
    local x, y = inView(sceneView, rx, ry)
    local ix, iy = inView(uiView, rx, ry)
    -- (The first Dossier game: while the scene side is held, its pointer step is passed over entirely: no move, click,
    -- press or letting go reaches any record.)
    if krol.feature.scenePauseSkipsPointerStep and KrolBoot.sceneHeld then
        clicked, pressed, right, released = false, false, false, false
        x, y = lastX or x, lastY or y
    end
    -- (Games 19 and 20 and the first Dossier game: while the pointer is on a panel, the interface having named the
    -- panel's pointer to the engine, the scene's point stands where it was and the pointer is not in the scene's view,
    -- until it leaves them all; the scene's pointer step is passed over meanwhile. Coming onto a panel tells the
    -- records a move at the point standing, out of the view, and drops the clicks and the buttons' going down and up
    -- not yet told.) (Game 20: while its root handler is paused the scene's pointer step is passed over too, the
    -- scene's point standing where it was: no move, click, press or letting go reaches a record, and the scene's
    -- records are not asked for the pointer's shape.)
    local onPanel = krol.feature.panelHoldsScenePointer and KrolBoot.pointerOnPanel(ix, iy)
    local enteredPanel = onPanel and not KrolBoot.wasOnPanel
    KrolBoot.wasOnPanel = onPanel
    local pointerHeld = (onPanel or (krol.feature.rootPauseHoldsPointer and KrolBoot.rootPaused == true)) and not krol.feature.pointerStepAfterWork
    if onPanel or pointerHeld then x, y = lastX or x, lastY or y end
    if pointerHeld then clicked, right, released, rightPressed, rightReleased = false, false, false, false, false end
    clickFor, clickForZ = nil, nil
    for k = 1, #streams do streams[k].zShare = KrolBoot.streamShare(k) end
    -- (Games 22 to 25 and 01R: the nearest stream begun with `captureInput` takes the clicks; those behind it are told
    -- of none, as they are asked for no pointer shape (see `KrolBoot.shapeAt`). Game 24's scrambled note opens its
    -- puzzle over the note's own view, whose place for opening the puzzle lies under the letters: a click on a
    -- letter would go to that place too, and make the puzzle afresh.)
    -- (Games 19 and 20: no layer below the highest taking the input hears it; see `KrolBoot.captureFrom`.)
    local captureFrom = KrolBoot.captureFrom(false)
    KrolBoot.nearestClickPlace(x, y, clicked, pressed, right, pointerHeld, captureFrom)
    mouseAt, mouseMoved, rightClicked = Point:New(x, y), x ~= lastX or y ~= lastY, right and true or false
    local vp = Viewport.size
    -- (Games 22 to 25 and 01R: the scene point cut toward zero, tested inside the rectangle from 0, 0
    -- to the viewport's width and height.)
    local tx, ty = x, y
    if krol.feature.scenePointCutTowardZero then tx, ty = krol.whole.toward(x), krol.whole.toward(y) end
    if onPanel then mouseIn = false
    elseif not pointerHeld then mouseIn = tx >= 0 and ty >= 0 and tx < (vp.right - vp.left) and ty < (vp.bottom - vp.top) end
    -- (The move told on coming onto a panel, see above; the first Dossier game's records act only on a new point.)
    if enteredPanel and krol.feature.panelEntryToldAsMove then mouseMoved = true end
    lastX, lastY = x, y
    -- (Games 20 to 25, 01R and the second Dossier game: the pass runs every frame, each record acting only on a change.)
    if krol.feature.pointerMovePass and (mouseMoved or krol.feature.pointerMovePassEveryFrame) then KrolBoot.pointerMove(x, y, mouseIn, call) end
    -- (The first Dossier game: the pointer step comes after the records' work; see `KrolBoot.pointerStep`.)
    KrolBoot.clickWalked = false
    if krol.feature.captionsHiddenAtStart then
        if KrolBoot.captionsOn == false and not KrolBoot.captionsHidden then
            KrolBoot.captionsHidden = true
            Message:Send("hide", "CCText")
        end
    end
    -- (Game 19: its setting is read at the start but acts only through the options' check box (shown or hidden as it is
    -- set), so the box is not hidden at the start.)
    if krol.feature.captionCheckEachFrame then KrolBoot.captionCheck() end
    krol_slide_wanted, krol_slide_left, krol_slide_right = slideSeen, slideLeft, slideRight
    slideSeen, slideLeft, slideRight = false, nil, nil
    KrolBoot.frameClock(dt)
    KrolBoot.frameKeys(dt)
    layFlows()
    interfaceMouse(ix, iy, uiClicked, pressed, down)
    if swallowed then clicked, pressed, released = false, false, false end
    if pointerHeld then pressed = false end
    -- (The wheel: the interface's controls first; see `KrolBoot.interfaceWheel`.)
    local wheel = krol.wheel()
    if KrolBoot.interfaceWheel(ix, iy, wheel) then wheel = 0 end
    -- (Games 22 to 25, 01R and D01: the records are told the notches with a turn away from the player counted below
    -- zero, the window's turns being taken off what is owed.)
    wheel = -wheel
    -- (The first Dossier game: no place takes a click in the records' work; the pointer step walks it after.)
    local pointerStepState = nil
    if krol.feature.pointerStepAfterWork then
        clickFor = false
        local quiet = swallowed
        pointerStepState = { onPanel = onPanel, clicked = clicked, pressed = pressed, right = right and not quiet,
                    rightPressed = rightPressed and not quiet, rightReleased = rightReleased and not quiet, wheel = wheel }
        clicked, pressed = false, false
    end
    clicked, pressed = KrolBoot.nodeTurning(x, y, clicked, pressed, down)
    -- (Games 19 and 22: the click offered in its own pass before the records' work; game 19's right click too. See
    -- `KrolBoot.clickPass`.)
    if krol.feature.clickPassBeforeWork and clicked and not swallowed then KrolBoot.clickPass(x, y, captureFrom, call, mouseAt, mouseIn) end
    if krol.feature.rightClickPass and rightClicked and not swallowed then KrolBoot.clickPass(x, y, captureFrom, call, mouseAt, mouseIn, true) end
    -- (While the pointer is on the interface the scene is not told where it is: its last place in the scene stands, as
    -- in the original: the menu's Quit button stays lit under the quit dialog, the pointer having left it for the
    -- dialog.) (The second Dossier game's interface keeps presses and lettings go only, never a move: the scene is
    -- told where the pointer is over a panel too.)
    -- (Games 20 to 25, 01R and both Dossier games: the scripts' Cursor answers that point only while the pointer is in
    -- the scene's view, as `Cursor.inViewport` answers it; otherwise (-1, -1). In the first Dossier game and game 20 a
    -- panel under the pointer puts it out of the view, see `mouseIn` above.)
    if krol.feature.activePointNowhereOffView then
        if not swallowed or krol.feature.panelWindowsTakePointer then KrolBoot.viewPoint = Point:New(x, y) end
        Cursor.activePoint = (mouseIn and KrolBoot.viewPoint) or Point:New(-1, -1)
    elseif not swallowed or krol.feature.panelWindowsTakePointer then
        Cursor.activePoint = Point:New(x, y)
    end
    -- The main stream is held while a stream that holds it runs.
    local holder = false
    for i = 2, #streams do
        if streams[i].holdsMain and not streams[i].ended and streams[i].scene ~= "" then holder = true end
    end
    mainStream.held = holder
    local wasSwallowed = swallowed
    -- (Games 22 to 25 and 01R: the scene is drawn at its own size into a picture of its own, which is then laid on the
    -- screen enlarged smoothly, as the original's is: see `LuaGame::beginScene`. Its screenshots are of that picture.)
    local ownPicture = sceneView ~= plainView
    if ownPicture then
        krol.scene_begin(Viewport.size.right - Viewport.size.left, Viewport.size.bottom - Viewport.size.top)
        useView(plainView)
    else
        useView(sceneView)
    end
    local allShown = {}  -- (games 22 to 25 and 01R: every stream's records to draw, drawn together after the loop)
    local workOrder = KrolBoot.workOrder()
    KrolBoot.workAllStreams(dt, x, y, workOrder, captureFrom, wasSwallowed, allShown, clicked, pressed, released,
                            rightPressed, rightReleased)
    KrolBoot.pointerStepAndShown(x, y, pointerStepState, workOrder, allShown)
    KrolBoot.drawAllShown(allShown, x, y)
    KrolBoot.tellLetGo(ix, iy)
    KrolBoot.tellWheel(wheel, captureFrom)
    KrolBoot.music()
    if ownPicture then krol.scene_end(sceneView.x, sceneView.y, sceneView.s) end
    if sceneView ~= plainView then KrolBoot.matteDraw(sceneView) end
    useView(uiView)
    layFlows()
    interfaceDraw(ix, iy, down)
    useView(plainView)
    pointerDraw(rx, ry, x, y)
    -- Changes of scene and endings, after everything has had its frame.
    local mainChanged = KrolBoot.changeScenes()
    KrolBoot.cascadeStreamEnds()
    KrolBoot.removeEndedStreams(mainChanged)
    records = mainStream.records
    sceneGlobals = mainStream.globals
    Scene.time, Scene.name, Scene.streamName = mainStream.time, mainStream.scene, mainStream.name
end

-- Every record that is active and takes clicks, nearest first, with where it is (the modern view's places to
-- touch, and the test aids).
local function clickables(withSpent)
    local found = {}
    for k = 1, #streams do
        local st = streams[k]
        if not (st.paused or st.held) then
            for i = 1, #st.records do
                local rec = st.records[i]
                local r = krol.backing(rec)
                local o = r.onScreen
                -- (A place that is done takes no more clicks. It is still there to be seen as the box a button
                -- lies on, and is given for that alone, marked as spent, when asked for.)
                local spent = r.kind == "NavLogic" and r.done
                -- (A place that is a shape of a picture: a point of it is looked for once, and stands for it.)
                if type(r.ref) == "string" and r.ref ~= "" and r.aidAt == nil then
                    r.aidAt = false
                    local x0, y0, x1, y1 = 0, 0, krol.screen_width or 800, krol.screen_height or 600
                    if filled(o) then x0, y0, x1, y1 = o.left, o.top, o.right, o.bottom end
                    local sumX, sumY, count = 0, 0, 0
                    for py = y0, y1 - 1, 4 do
                        for px = x0, x1 - 1, 4 do
                            if onPlace(r, px, py) then sumX, sumY, count = sumX + px, sumY + py, count + 1 end
                        end
                    end
                    if count > 0 then
                        -- (The middle of the shape if that is on it, else any point of it.)
                        local mx, my = math.floor(sumX / count), math.floor(sumY / count)
                        if not onPlace(r, mx, my) then
                            for py = y0, y1 - 1, 4 do
                                for px = x0, x1 - 1, 4 do
                                    if onPlace(r, px, py) then mx, my = px, py end
                                end
                            end
                        end
                        r.aidAt = Rect:New(mx - 2, my - 2, mx + 2, my + 2)
                    end
                end
                if isValue(r.aidAt) then o = r.aidAt end
                -- (Games 22 to 25 and 01R: a place is given only as far as the scene's view reaches. Scripts give the
                -- strip along the bottom as 355 to 400 where the view ends at 385; below that a click is the
                -- interface's and never reaches the scene.) (Games 22 to 25 and 01R, as game 22 does, a click is not
                -- cut off there: a rectangular place takes it below the view too, unless the interface lies over it;
                -- only a place shaped by a picture needs the pointer within the view.)
                local cut = true
                if krol.feature.clickBelowViewKept and isValue(o) and isValue(Viewport.size) and (type(r.ref) ~= "string" or r.ref == "")
                   and o.bottom > Viewport.size.bottom then
                    local mx, my = (o.left + o.right) / 2, (math.max(o.top, Viewport.size.bottom) + o.bottom) / 2
                    local ux, uy = inView(uiView, sceneView.x + mx * sceneView.s, sceneView.y + my * sceneView.s)
                    cut = interfaceCovers(ux, uy)
                end
                if cut and krol.feature.placeCutToView and isValue(o) and isValue(Viewport.size) and getmetatable(r.transform) ~= Matrix then
                    local v = Viewport.size
                    o = Rect:New(math.max(o.left, v.left), math.max(o.top, v.top), math.min(o.right, v.right), math.min(o.bottom, v.bottom))
                    if o.bottom <= o.top then o = nil end
                end
                if r.krolActive and (withSpent or not spent) and (r.OnLeftClick or r.OnLeftUp or r.OnLeftDown or type(r.cursor) == "table") and isValue(o) and o.right > o.left then
                    local x, y = (o.left + o.right) / 2, (o.top + o.bottom) / 2
                    local m = r.transform
                    if getmetatable(m) == Matrix then x, y = x * m.a + y * m.c + m.tx, x * m.b + y * m.d + m.ty end
                    found[#found + 1] = { rec = rec, r = r, made = k * 1e5 + i, z = KrolBoot.ownDepth(r) + KrolBoot.streamShare(k), x = math.floor(x), y = math.floor(y),
                                          sx = math.floor(sceneView.x + x * sceneView.s), sy = math.floor(sceneView.y + y * sceneView.s), stream = k,
                                          wide = o.right - o.left, tall = o.bottom - o.top, spent = spent }
                end
            end
        end
    end
    -- (Nearest first; of things equally near, the last made first, as a click would find them.)
    table.sort(found, function(a, b)
        if a.z ~= b.z then return a.z > b.z end
        return a.made > b.made
    end)
    return found
end
