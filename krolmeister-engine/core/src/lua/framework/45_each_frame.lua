-- Part of the Krolmeister Project (2019-2026).
-- ── each frame (games 26 to 32) ────────────────────────────────────────────────────────────────────────────
-- Before the records' work, as the original takes its window's messages before its update: a new game asked for, Game's
-- clock and the inventory's update (games 29 to 32), the key focus, game 32's hotspot keys, the characters typed and
-- the pointer's passes (see above).
do
    local rawTick = krol_tick
    local function before(dt)
        local p = KrolBoot.pending
        -- (An error line written since the last frame (`KrolBoot.errorLine`): the tear-down, then the original leaves
        -- with no message shown. With DebugOutput on: the lines written since the frame's update shown after the
        -- tear-down, and the window idle instead (`KrolBoot.stopped`); with no platform box, the stub: the
        -- game ends with the box.)
        if p.failed then
            -- (The tear-down runs with the error flag still up, so no record is told OnDie; it is lowered after.)
            KrolBoot.tearDown()
            p.failed = nil
            if KrolBoot.boxesShown() then
                KrolBoot.boxAtFrameEnd()
                KrolBoot.stopped = true
                return
            end
            p.ended = true
            krol.end_program(KrolBoot.errorBox())
            return
        end
        if p.new then KrolBoot.startNewGame() elseif p.load then KrolBoot.loadSavedGame() elseif p.exit then KrolBoot.exitGame() end
        if KrolBoot.gameClockTick then KrolBoot.gameClockTick(dt) end
        KrolBoot.inventoryTick()
        KrolBoot.newFrame()
        ui.keyFocusPass()
        if krol.feature.windowJustActivated then
            -- (Game 32's "window just activated": each frame the window's activation as its window procedure last set
            -- it is taken, the frame before's kept; true for the first frame after the window gains activation. The
            -- platform tells the activation (krol.window_active, on unless told). At the original's start the frame
            -- before's is on, the original's first value, so the first frame is not a "just activated" one.)
            if KrolBoot.windowActiveBefore == nil then KrolBoot.windowActiveBefore = true end
            local active = not krol.window_active or krol.window_active() == true
            KrolBoot.windowJustActivated = active and not KrolBoot.windowActiveBefore
            KrolBoot.windowActiveBefore = active
            countKeys()
            ui.keyStep()
        end
        ui.typedTick()
        ui.pointerTick()
    end
    function krol_tick(dt)
        -- (An error line written during a start-up step (`KrolBoot.errorLine`): the game's frames no longer run;
        -- Escape or F10 going down asks an exit, the tear-down and the original's leaving. Nothing is drawn meanwhile:
        -- the window keeps the last frame shown, black when none was (the first start-up). The same idle follows an
        -- error line's tear-down with DebugOutput on: nothing drawn, the sounds stopped by the tear-down, and the
        -- window's close leaving at once too (`krol_leave` below).)
        if KrolBoot.stopped then
            -- (With DebugOutput on, the box of the kept lines; with no platform box, the original then ending: the
            -- stub's way, see errorLine.)
            if #KrolBoot.keptLines > 0 and KrolBoot.boxAtFrameEnd() then
                KrolBoot.stopped = nil
                krol.end_program(KrolBoot.errorBox())
                return
            end
            krol.hold_frame()
            for _, code in ipairs(krol.keys() or {}) do
                if code == 0x1b or code == 0x79 then
                    KrolBoot.stopped = nil
                    KrolBoot.exitGame()
                    return
                end
            end
            return
        end
        if not KrolBoot.modernMenu then
            KrolBoot.keysTick = (KrolBoot.keysTick or 0) + 1
            local ok, why = pcall(before, dt)
            if not ok then krol.log("the frame's input step stopped: " .. tostring(why)) end
            if KrolBoot.pending.ended then return end
            -- (A new game's or a load's start-up stopped by an error line in this frame: nothing more is drawn.)
            if KrolBoot.stopped then
                krol.hold_frame()
                return
            end
        end
        -- (The kept lines' box at the end of the frame's update; see errorLine.)
        return (function(...)
            KrolBoot.boxAtFrameEnd()
            return ...
        end)(rawTick(dt))
    end
    -- (The window's close while idle leaves at once; in play it is told to the Overrides at the next frame
    -- (`KrolBoot.newFrame`).)
    function krol_leave()
        if KrolBoot.stopped then
            KrolBoot.stopped = nil
            KrolBoot.exitGame()
            return
        end
        KrolBoot.exitAsked = true
    end
end
