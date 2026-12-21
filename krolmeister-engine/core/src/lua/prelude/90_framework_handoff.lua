-- Part of the Krolmeister Project (2019-2026).
-- ── what the framework is given (games 26 to 32) ──────────────────────────────
-- (The manager framework of games 26 to 32 is in src/lua/framework/, run after the prelude for those engines. It reaches the
-- streams, the scenes' globals and the records' methods through `KrolBoot.forFramework`, and is told, by the four
-- functions it sets, of a record made (`afterMake`), a game about to be saved (`beforeSave`) and a game loaded
-- (`afterLoad`). Nothing here runs for the other engines.)
if krol.feature.managerFramework then
    KrolBoot.forFramework = {
        streams = streams, mainStream = mainStream, streamNamed = streamNamed, Methods = Methods, note = note, kept = kept,
        enter = function(st, name, again) enterStream(st, name, again) end,
        clear = function(st) clearStream(st) end,
        current = function() return records, sceneGlobals end,
        setCurrent = function(list, globals) records, sceneGlobals = list, globals end,
        RecordMeta = RecordMeta, volumes = volumes, work = work, draw = draw, scenePointer = scenePointer,
        channelOwner = channelOwner, make = function(kind, config) return record(kind, config) end,
        -- (Krolmeister's own saved games, which the games' own Game:Save and Game:Load use: a slot by name, and
        -- whether a slot was kept as the game's own, its continue save.)
        save = function(name) return saveGame(name, true) end,
        load = function(name) return loadGame(name, false, true) end,
        savedOwn = function(name) return saveOrder().own[name] == true end,
        -- (A place's shape test, in the record's own figures; and a text's width in the face of a font number, as the
        -- text's drawing lays it.)
        onPlace = onPlace,
        textWidth = function(s, fontNum)
            if s == nil or s == "" then return 0 end
            local f = (fontNum ~= nil and fonts[fontNum]) or fontNamed("UIFont") or fonts[1] or {}
            local _, w = krol.text_measure(s, faceKind(f, false), KrolBoot.fontSize(f), 100000, false)
            return w or 0
        end,
    }
    local rawRecord, rawSave, rawLoad = record, saveGame, loadGame
    record = function(kind, config)
        local u = rawRecord(kind, config)
        if KrolBoot.afterMake then KrolBoot.afterMake(u) end
        return u
    end
    saveGame = function(...)
        if KrolBoot.beforeSave then KrolBoot.beforeSave() end
        return rawSave(...)
    end
    loadGame = function(...)
        local ok = rawLoad(...)
        if ok and KrolBoot.afterLoad then KrolBoot.afterLoad() end
        return ok
    end
end
