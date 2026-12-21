-- Part of the Krolmeister Project (2019-2026).
-- ── a new game ─────────────────────────────────────────────────────────────────────────────────────────────
-- `Game:New()` asks for a new game unless a new game, a load or an exit is already asked for; it answers nothing. At
-- the next frame's first step: every stream ended (the main one too) and every sound stopped; Flags, VarTable, StrTable
-- and the game's kept things emptied (not the attic); the inventory, the brain, the hub's names and the pointer's and
-- keys' state cleared (the keys held too); restarts one more, and in games 29 to 32 the seconds played and their
-- fraction 0; then the start-up again, as at the original's start. A load asked for by Game:Load takes the same step
-- with the loaded game in place of the emptying (restarts left, the seconds from the save, their fraction 0); an exit
-- asked for by Game:Exit tears down and leaves.
KrolBoot.pending = {}
function KrolBoot.pendingBusy()
    local p = KrolBoot.pending
    return (p.new or p.load or p.exit) and true or false
end
rawset(Game, "New", function()
    if not KrolBoot.pendingBusy() then KrolBoot.pending.new = true end
end)
function KrolBoot.tearDown()
    -- (The nodes let go as the original's new game lets them go, see `Hub.take`.)
    Hub.allGone()
    for i = #streams, 2, -1 do
        inner.clear(streams[i])
        table.remove(streams, i)
    end
    inner.clear(mainStream)
    mainStream.transform = nil  -- (its node let go with the rest, see `Streams:SetTransform`)
    -- (Game 32: the viewport's layer enabled again, after the streams are ended; see Scene:Lock.)
    KrolBoot.viewportLocked = nil
    -- (The current place emptied: see `KrolBoot.sceneBegun` in prelude/65_place_music.lua.)
    mainStream.sceneEnvironment = ""
    krol.sound_stop_all()
    KrolBoot.clearGameTables({})
    local inv = KrolBoot.inventory
    inv.known, inv.order, inv.held, inv.inHand, inv.onFace = {}, {}, {}, "", ""
    inv.currentChangeCount, inv.inHandChangeCount, inv.onFaceChangeCount = 0, 0, 0
    brain.elements, brain.order = {}, {}
    for name, h in pairs(Hub.aliases) do
        if not h.message then Hub.aliases[name] = nil end
    end
    ui.mouse.over, ui.mouse.focused, ui.mouse.moved = nil, nil, false
    ui.keys.focus = nil
    for code in pairs(krol.keyState.held) do krol.keyState.held[code] = nil end
    if KrolBoot.achievementsReset then KrolBoot.achievementsReset() end
end
function KrolBoot.startNewGame()
    KrolBoot.pending.new = nil
    KrolBoot.tearDown()
    local clock = KrolBoot.gameClock
    clock.restarts = clock.restarts + 1
    if krol.feature.gameClock then clock.time, clock.fraction = 0, 0 end
    KrolBoot.runStartup("new")
end
function KrolBoot.loadSavedGame()
    local name = KrolBoot.pending.load
    KrolBoot.pending.load = nil
    KrolBoot.tearDown()
    KrolBoot.loadInProgress = true
    local ok, why = pcall(inner.load, name)
    KrolBoot.loadInProgress = nil
    if not ok then krol.log("a load stopped: " .. tostring(why)) end
    -- (A save that is there and cannot be read ends the original with its message.)
    if ok and why == false then
        krol.end_program(word("game-save", "load_corrupt", "a saved game could not be read"), word("game-save", "load_file_where", ""))
        return
    end
    if krol.feature.gameClock then KrolBoot.gameClock.fraction = 0 end
    KrolBoot.runStartup("load")
end
function KrolBoot.exitGame()
    KrolBoot.pending.exit = nil
    KrolBoot.tearDown()
    krol.quit()
end

