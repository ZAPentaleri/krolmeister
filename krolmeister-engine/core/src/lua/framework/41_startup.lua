-- Part of the Krolmeister Project (2019-2026).
-- ── start-up ───────────────────────────────────────────────────────────────────────────────────────────────
-- Flags_SC, Vars_SC, Strs_SC, Brain_SC (game 27 on), Fonts_SC, InventoryInit_SC, Cursors_SC, Envs_SC, AutotextBoot_SC,
-- BuildNumber_SC, each in a state of its own; then the four system streams begun in order, each permanent and saved and
-- entered at once: MANAGER (its scene, z 10, in the viewport), CHEAT (z 10, not), the main stream (its first scene, z
-- 0, in the viewport), UI (z 0, not). No BOOT_SC. Brain_SC's place is the same in games 27 to 31.
-- `KrolBoot.runStartup` is this start-up, run at the original's start and again at each new game ("new") and load
-- ("load": the brain, the inventory and the time given back from the loaded game after their scripts have run, and the
-- saved streams begun from its list, the main one at its scene, where a new game begins it at its first). At the end of
-- every start-up the game's change mark (`Game.needsSave`) is cleared.
do
    local rawStart = krol_start
    function KrolBoot.runStartup(again)
        local names = KrolBoot.startNames
        KrolBoot.starting = true
        for i = 1, 10 do
            if i == 4 then
                if krol.feature.brainFlags and krol.has(names[i]) then
                    brainScript = names[i]
                    makeBrain()
                elseif krol.feature.brainFlags then
                    krol.fallback("lua.startup.brain_missing", tostring(names[i]))
                end
            elseif krol.has(names[i]) then
                if i == 5 then KrolBoot.fontList = {} end
                krol.include(names[i], "", ownState())
                if i == 5 then KrolBoot.loadFonts() end
            end
        end
        local uiName = word("streams", "ui", "UIStream")
        local st = begin(managerName, names[11], 10, true, true, true)
        if st then enterNow(st, names[11]) else krol.fallback("lua.startup.system_stream_failed", tostring(names[11])) end
        st = begin(cheatName, names[12], 10, false, true, true)
        if st then enterNow(st, names[12]) else krol.fallback("lua.startup.system_stream_failed", tostring(names[12])) end
        -- (The main stream's node, begun third.)
        Hub.streamBegun(mainStream)
        if again then
            mainStream.records, mainStream.scene, mainStream.pending, mainStream.pendingFrame = {}, "", nil, nil
            local loaded = false
            if again == "load" then
                restoreKept(false)
                local skip = { [string.upper(managerName)] = true, [string.upper(cheatName)] = true, [string.upper(uiName)] = true }
                beginSaved(true, skip)
                loaded = mainStream.scene ~= ""
            end
            -- (A new game, or a load naming no main scene: the main stream begun again at its first scene, at once.)
            if not loaded then enterNow(mainStream, 0) end
        else
            rawStart({})
            KrolBoot.firstVolumes()
        end
        if string.lower(mainStream.scene) == string.lower(names[13]) then mainStream.scene = names[13] end
        st = begin(uiName, names[14], 0, false, true, true)
        if st then enterNow(st, names[14]) end
        KrolBoot.starting = nil
        KrolBoot.needsSave = false
    end
    function krol_start(given)
        local names = placedNames(given or {})
        for i = 15, 18 do shared[#shared + 1] = names[i] end
        KrolBoot.startNames = names
        KrolBoot.runStartup(false)
    end
end

