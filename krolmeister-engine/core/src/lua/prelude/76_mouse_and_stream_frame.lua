-- Part of the Krolmeister Project (2019-2026).
-- ── the mouse and each stream's frame ─────────────────────────────────────
-- The mouse this frame, for the records: where it is (as a point), whether it has moved since the last frame,
-- and whether its right button was let go. A record that asks to be told when the pointer moves is one a
-- platform without a mouse may want a slider for: `krol_slide_wanted` says whether any such record is active.
local mouseAt, mouseMoved, rightClicked = nil, false, false
-- (Whether the pointer is over the scene's part of the screen: games 22 to 25 and 01R's scripts are told it with the
-- point, and a brush begins a stroke only so. In games 22 to 25 and 01R the point is tested against
-- the viewport's rectangle; see where it is set.)
local mouseIn = false
-- (Games 20 to 25, 01R and the second Dossier game: `Cursor.inViewport` is that same answer, true or false, not a
-- pointer of that name; game 23's and 25's number puzzles pass it on as their records' own pointer moves are told.)
if krol.feature.pointerMovePass then
    local cursorIndex = getmetatable(Cursor).__index
    getmetatable(Cursor).__index = function(t, k)
        if k == "inViewport" then return mouseIn end
        return cursorIndex(t, k)
    end
end
local lastX, lastY = nil, nil
-- `krol_slide_left` and `krol_slide_right` say how much of the picture's width the movement matters over: the
-- record's own place on screen, or failing that the place of the part of it that it calls its active display
-- (the row a piece is moved along); neither known, they are nil and the whole width stands.
krol_slide_wanted = false
local slideSeen, slideLeft, slideRight = false, nil, nil

local function call(what, f, ...)
    local ok, why = pcall(f, ...)
    if not ok then note(what .. " stopped: " .. tostring(why)) end
    return ok and why
end

-- One frame: every record's test is asked, in the order the scene made them; the mouse's button is told to
-- those that want it; each record does its work; and what shows is drawn from the farthest to the nearest.
local beamForced = false  -- (a test aid: every flashlight counts as on)
local jumpTo = nil          -- (a test aid: the scene the main stream is sent to next, whatever the game asks)

-- One stream's frame: its records' tests, the mouse, their work; what shows is added to the list to draw.
local upOwed = {}  -- this frame's scripts for the button's letting go, with their records
-- (The first Dossier game: the records of a stream not yet added, numbered in the order made, after every record added
-- before; see workStream.)
function KrolBoot.markRecordsAdded(list)
    local fresh = {}
    for i = 1, #list do
        local r = krol.backing(list[i])
        if r and not r.krolAdded then fresh[#fresh + 1] = r end
    end
    table.sort(fresh, function(a, b) return (a.madeOrder or 0) < (b.madeOrder or 0) end)
    for _, r in ipairs(fresh) do
        KrolBoot.madeCount = (KrolBoot.madeCount or 0) + 1
        r.madeOrder = KrolBoot.madeCount
        r.krolAdded = true
    end
end
-- (Games 26 to 32: the kinds that keep a done mark of their own; see `doneKindsUntested` in the walk below. Games 30
-- to 32's Process keeps one as the Override does.)
KrolBoot.doneKinds = {
    NavLogic = true, Sound = true, Movie = true, AnimOverlay = true, Timer = true, Override = true, Process = true,
}
local function workStream(st, dt, clicked, pressed, shown)
    KrolBoot.workingStream = st
    records = st.records
    sceneGlobals = st.globals
    -- (Games 26 and 27: the scene's clock's first step 0.016 s, and that its frame time; see `KrolBoot.clockStep`.)
    local stepped = KrolBoot.clockStep(st.time, dt) / 1000
    st.time = st.time + stepped
    st.elapsed = stepped
    if dt > 0 then st.frames = (st.frames or 0) + 1 end
    Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = st.time, st.scene, st.name, st.elapsed or 0, st.frame or 0
    local list = st.records
    -- (The first Dossier game: the streams update in the order they were made, and each one's scene, as it updates,
    -- adds the records made since its last update to the lists, in the order made. So "the order added" is by stream
    -- first, then by making; a record is numbered again here as its stream's work begins. Until then it is in no list:
    -- neither drawn nor walked.)
    if krol.feature.recordsAddedAtStreamWork then KrolBoot.markRecordsAdded(list) end
    -- (Game 19: the records made since the stream's last work join its scene's list, which Scene:ARs walks, before
    -- any record works, paused or held stream or not.)
    if krol.feature.recordsWalkJoined then
        for i = 1, #list do
            local r = krol.backing(list[i])
            if r then r.krolJoined = true end
        end
    end
    -- (The first Dossier game: a stream's records are kept in order of depth, nearest last, those of one depth in the
    -- order made; the sort keeps that order.)
    if krol.feature.streamRecordsByDepth then
        for a = 2, #list do
            local u = list[a]
            local z = tonumber(krol.backing(u).z) or 0
            local b = a - 1
            while b >= 1 and (tonumber(krol.backing(list[b]).z) or 0) > z do
                list[b + 1] = list[b]
                b = b - 1
            end
            list[b + 1] = u
        end
    end
    local count = (dt > 0 or not st.held) and #list or 0
    if st.paused or (st.held and not krol.feature.heldStreamRecordsWork) then count = 0 end
    -- (Games 26 to 32: once an error line is written, each stream reached after it in the frame has its clock moved on
    -- but its records' work passed over; see `KrolBoot.errorLine`.)
    if KrolBoot.errorRaised and KrolBoot.errorRaised() then count = 0 end
    -- Each record in turn, in the order made: its test is asked, it is told of the mouse, and it does its work,
    -- before the next is looked at. (A later record's test may count on what an earlier one's work has just set up.)
    -- (Games 22 to 25 and 01R: a record made during the frame is worked in that frame, after the others.)
    local i = 0
    while i < ((krol.feature.recordsMadeInFrameWorked and count > 0) and #list or count) do
        i = i + 1
        local u = list[i]
        local r = krol.backing(u)
        repeat
        -- (Games 26 to 32: in the update given again as a stream enters a scene, a record already updated in this frame
        -- does only its kind's own work, with no time passing; its test, activation and start are not asked again.
        -- See `KrolBoot.updateAgain`.)
        if KrolBoot.updatingAgain and r.krolUpdatedFrame == KrolBoot.frameCount then
            if KrolBoot.recordFrame then call("a record's frame", KrolBoot.recordFrame, u, r, 0) end
            local w = work[r.kind]
            if w then call(r.kind, w, u, r, 0) end
            break
        end
        r.krolUpdatedFrame = KrolBoot.frameCount
        -- (The first Dossier game: a done record is passed over entirely.)
        if r.done and krol.feature.doneRecordsPassedOver then break end
        local was = r.krolActive
        if r.wasActive ~= nil then
            was = r.wasActive
            r.wasActive = nil
        end
        r.tested = true
        -- (Games 22 to 25 and 01R: a done record is not active, and neither its test nor its activation scripts are
        -- asked.)
        if r.done and krol.feature.doneRecordsInactive then
            r.krolActive = false
        elseif r.done and krol.feature.doneRecordsUnasked then
            -- (The second Dossier game: a done record's test is not asked and it is told neither OnActivation nor
            -- OnDeactivation; its active mark stays as it last was, so it reads not active while done.)
        elseif r.done and krol.feature.doneKindsUntested and KrolBoot.doneKinds[r.kind] then
            -- (Games 26 to 32: the kinds that come to an end of their own (a hotspot gone, a sound, a film or a strip
            -- played out, a timer's time up) and the Override (and games 30 to 32's Process) ended by its Done ask
            -- their test only while not done, so one ended stays as its Done left it, not enabled, not visible and
            -- paused, and is told neither OnActivation nor OnDeactivation, until a reset; a script's test that would
            -- still answer yes does not bring it back.)
            r.krolActive = KrolBoot.isOn ~= nil and KrolBoot.isOn(r) or false
        else
            local t = r.test
            if type(t) == "function" then
                local ok, v = pcall(t, u)
                if not ok then note("a test stopped: " .. tostring(v)) end
                r.krolActive = ok and v and true or false
                -- (Games 26 to 32, as games 26 and 31 do it: the answer sets the record's localEnabled,
                -- localVisible and localPaused, see `KrolBoot.setActive` in framework/05_record_state.lua.)
                if ok and KrolBoot.setActive then KrolBoot.setActive(r, r.krolActive) end
            else
                r.krolActive = t and true or false
            end
            -- (Games 26 to 32: a record is on only while enabled and visible and not paused, by its parents too; see
            -- framework/05_record_state.lua.)
            if r.krolActive and KrolBoot.isOn then r.krolActive = KrolBoot.isOn(r) end
            -- (Games 22 to 25, 01R and D01, games 22 and the first Dossier game: only an Override is told
            -- OnActivation and OnDeactivation; every other kind's step for them does nothing, so a script's handler on
            -- an overlay or a place, as the first Dossier game's buttons set on their pictures, is never called.)
            local tells = r.kind == "Override" or not krol.feature.activationToldOverrideOnly
            if tells and r.krolActive and not was and r.OnActivation then call("OnActivation", r.OnActivation, u) end
            if tells and was and not r.krolActive and r.OnDeactivation then call("OnDeactivation", r.OnDeactivation, u) end
        end
        -- (Games 22 to 25, 01R and D01: `started`, a field every record has, is set on each frame the record is active
        -- and not done, before its kind's start and RunOnce, and as an input event is handed to it so; only being made
        -- and a reset clear it. Games 19, 20 and 21 and the second Dossier game the same.)
        if krol.feature.recordsMarkStarted and r.krolActive and not r.done then r.started = true end
        -- (Games 22 to 25 and 01R, as game 22 does: a movie or a strip held by its Pause takes no pointer until it is
        -- let go on. Its time stands still in its own work; a frame a script writes is still gone to there.)
        local pausedFilm = krol.feature.pausedMovieTakesNoPointer and r.paused == true and (r.kind == "Movie" or r.kind == "AnimOverlay")
        if r.krolActive and not pausedFilm then
            -- (Games 22 to 25 and 01R: only an Override's pointer scripts are asked; other kinds keep theirs
            -- unasked.)
            -- (Games 26 to 32, as games 26 and 31 do it: the interface kinds hear the pointer only through
            -- the scene's handler lists, see `KrolBoot.handlerListKinds` (framework/26_mouse_hub.lua).)
            local asks = (not krol.feature.pointerScriptsOverrideOnly or r.kind == "Override") and not (KrolBoot.handlerListKinds and KrolBoot.handlerListKinds[r.kind])
            -- (Each is told where the pointer is, as a point.)
            if r.OnMouseMove then
                local o = r.onScreen
                if not isValue(o) then
                    local ok, part = pcall(function() return r.activeDis.onScreen end)
                    o = ok and part or nil
                end
                local placed = isValue(o) and o.right > o.left
                -- (Games 20 to 25, 01R and the second Dossier game: only a record with a place of its own, a width the pointer's movement
                -- matters over, asks for the slider. Game 23's shared helper for people and animals at rest listens to
                -- every pointer move to know whether the pointer is on them; it has no place, and asking would put the
                -- slider over the touchpad in nearly every scene, needed nowhere.)
                if placed or not krol.feature.slideOnlyForPlaced then slideSeen = true end
                if placed then slideLeft, slideRight = o.left, o.right end
                -- (Games 22 to 25 and 01R tell of the move in its own pass, in the original's order: see
                -- `KrolBoot.pointerMove`.)
                -- (The first Dossier game too, before the records' work: see `krol_tick`.)
                if mouseMoved and asks and krol.feature.mouseMoveToldInWork then call("OnMouseMove", r.OnMouseMove, u, mouseAt, mouseIn) end
            end
            if pressed and asks and r.OnLeftDown then call("OnLeftDown", r.OnLeftDown, u, mouseAt, mouseIn) end
            -- (Games 19, 20, 21 and the second Dossier game: the right button's going down and up told to the records
            -- as games 22 to 25 and 01R's are, by the button's state against the last frame's.)
            if (krol.feature.rightButtonToldOverrides and r.kind == "Override") or (krol.feature.rightButtonToldRecords and asks) then
                if KrolBoot.rightPressedNow and r.OnRightDown then call("OnRightDown", r.OnRightDown, u, mouseAt, mouseIn) end
                if KrolBoot.rightReleasedNow and r.OnRightUp then KrolBoot.rightUpOwed[#KrolBoot.rightUpOwed + 1] = { r.OnRightUp, u } end
            end
            -- (The button's letting go is told after the click has been dealt with by every stream: so the
            -- original does, a click first and the button's change after. See `krol_tick`.)
            if (krol.feature.leftUpByButtonState and KrolBoot.releasedNow or not krol.feature.leftUpByButtonState and (clicked or KrolBoot.pausedLetGo)) and asks and r.OnLeftUp then
                upOwed[#upOwed + 1] = { r.OnLeftUp, u }
            end
            -- A record's own script for a click. As the original does: the click is offered to the records
            -- from the nearest back, and the first to take it ends the matter; a record with such a script is
            -- asked through it. So a script lying behind the place that takes the click is never called. (The
            -- one such script in the first Dossier game answers nothing, which is "not taken", so nothing behind
            -- it is kept from the click.) Games 22 to 25 and 01R: a script that answers yes has taken the click, and no
            -- place worked after it in the frame takes it too: the mosaic's board answers yes as it sets a held piece
            -- down, and the piece's own place, made ready again by that, lies under the pointer. (In the other engines
            -- a yes is not yet made to keep the click from the rest.)
            -- (The first Dossier game: offered already, in the click's walk; see `KrolBoot.clickWalk`.)
            if clicked and asks and r.OnLeftClick and not KrolBoot.clickWalked and not krol.feature.clickPassBeforeWork and not (clickForZ and KrolBoot.ownDepth(r) + (st.zShare or 0) < clickForZ) then
                local took = call("OnLeftClick", r.OnLeftClick, u, mouseAt, mouseIn)
                if took == true and krol.feature.clickTakenByYes then clickTaken = true end
            end
            -- (The first Dossier game: in the pointer step, after the records' work; see `KrolBoot.pointerStep`. Game 19:
            -- in its own pass before the records' work; see `KrolBoot.clickPass`.)
            if rightClicked and not swallowed and asks and r.OnRightClick and not krol.feature.pointerStepAfterWork and not krol.feature.rightClickPass then call("OnRightClick", r.OnRightClick, u, mouseAt, mouseIn) end
        end
        -- (Games 22 to 25 and 01R, as the original runs a record (games 22 and 23): any record's script `RunOnce` is
        -- run on its first active frame; only an Override's script `Run` is run each frame, other kinds doing their own
        -- work instead. The kind's own start comes first (a movie opened, a sound begun), then `RunOnce`, then the
        -- frame's work. In games 22, 23, 24, 25 and 01R, the kinds with a start of their own are the movie, the sound,
        -- the summary (its film opened), the strip of frames (its timing), the sheet (loaded) and, in 23, 24, 25 and
        -- 01R, the specks (run on); the others' start is empty.
        -- Games 20 and 21 the same order, as their achievement's start shows (their other kinds keep their own ways).
        -- Game 19 the same: every record the scene holds, a conversation among them, runs its `RunOnce` on its first
        -- active frame; only an Override's `Run` is run.)
        if r.krolActive and r.kind ~= "Override" and krol.feature.runOnceInRecordWork then
            local start = KrolBoot.kindStart[r.kind]
            local starts = krol.feature.kindStartBeforeRunOnce or (krol.feature.achievementStartBeforeRunOnce and r.kind == "Achievement")
            if starts and start and not r.kindBegun and not r.done then call(r.kind, start, u, r) end
            if r.RunOnce and not r.ranOnce then
                r.ranOnce = true
                call("RunOnce", r.RunOnce, u)
            end
            -- (A timer's Run is told its own time, by its work. Games 20 and 21 run only an Override's Run, as
            -- games 22 to 25 and 01R, and so does the second Dossier game. This block is only for those engines, so the
            -- call below is reached by none: games 26 to 32 run their records by `work.*` and the base step below (as
            -- games 26 to 29 and 31 do: only the Override's and the Timer's Run, and games 30 to 32's Process
            -- record's), and the first Dossier game not by this block.)
            if not krol.feature.runToldOverrideOnly and r.Run and r.kind ~= "Timer" then call("Run", r.Run, u, Scene.time, dt / 1000) end
        end
        -- (Games 26 to 32: the base step every kind's step calls, after the record's OnActivation or OnDeactivation:
        -- while the record is not done and not paused (by itself, its parents or its stream; enabled and visible are
        -- not asked) and its start mark is not set, the mark is set, the kind's own start is run, then the script's
        -- `RunOnce`. The mark is cleared only as the record is made and by Reset and ResetInactive, so a record
        -- deactivated and activated again does not start again. The Override's `RunOnce` stays in its own work,
        -- `work.Override`.)
        if KrolBoot.forFramework ~= nil and r.kind ~= "Override" and not r.done and r.krolPaused ~= true and not r.ranOnce then
            r.ranOnce = true
            local start = KrolBoot.kindStart[r.kind]
            if start and not r.kindBegun then call(r.kind, start, u, r) end
            if type(r.RunOnce) == "function" then call("RunOnce", r.RunOnce, u) end
        end
        -- (Games 26 to 32: what every record does each frame besides its kind's work: stages, animator, the interface
        -- kinds; see framework/31_record_frame.lua.)
        if KrolBoot.recordFrame then call("a record's frame", KrolBoot.recordFrame, u, r, dt) end
        local w = work[r.kind]
        if w then call(r.kind, w, u, r, dt) end
        until true
    end
    local first = #shown
    KrolBoot.shownOf(st, shown)
    return first
end
-- (A stream's records that show, added to the list to draw. Games 31 and 32: an overlay holding copies is drawn whether
-- or not it is active or visible, its copies then alone; see framework/20_overlay_copies.lua. Games 26 to 32, as game
-- 32 does it (the scene's render callbacks, the overlay's and the override's among them, test the node's visible
-- byte, the override's its done too): a record shows while visible, by itself and its parents, whether
-- or not it is enabled or paused; an override that is done does not.)
function KrolBoot.shownOf(st, shown)
    local list = st.records
    local late = KrolBoot.forFramework ~= nil
    for i = 1, #list do
        local r = krol.backing(list[i])
        local on = r.krolActive
        if late then on = not (r.kind == "Override" and r.done) end
        if ((on or (r.kind == "Particle" and r.count > 0)) and draw[r.kind] and r.visible ~= false)
           or (r.krolCopies ~= nil and r.krolCopies.live > 0) then
            shown[#shown + 1] = { z = r.kind == "Summary" and -1e9 or (tonumber(r.z) or 0), n = i, r = r, u = list[i], st = st }
        end
    end
end

-- One frame: the interface takes the click if it is on it; every stream is worked, the main one first; each
-- stream's records that show are drawn from the farthest to the nearest, stream after stream; the interface
-- is drawn over all; and streams that asked for another scene, or were ended, are seen to.
local function interfaceDraw(x, y, down)
    interfaceDrawAll(x, y, down)
    krol.clip()
    cheat.figuresDraw(x, y)
end

