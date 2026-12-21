-- Part of the Krolmeister Project (2019-2026).
-- ── saving the streams and the brain ────────────────────────────────────────────────────────────────────────
-- Every stream whose save is set is kept under the key "stream<NAME>" (z, name, inVP, permanent, scene, frame) and the
-- list of their names under "SceneManager", among the game's kept things; the brain under "Brains".
local function streamKey(name) return string.format(word("streams", "stream_key", "krol-stream-%s"), name) end
local function listKey() return word("streams", "save_key", "krol-streams") end
function KrolBoot.beforeSave()
    local names = {}
    for i = 1, #streams do
        local st = streams[i]
        if not st.ended and st.krolSaved and st.scene ~= "" then
            names[#names + 1] = st.name
            Save:Data(streamKey(st.name), { z = st.krolZ or 0, name = st.name, inVP = st.inVP ~= false, permanent = st.permanent == true,
                                            scene = st.scene, frame = st.frame or 0 })
        end
    end
    Save:Data(listKey(), names)
    if krol.feature.brainFlags then Save:Data(brainKey(), brainSaved()) end
    -- (The inventory, as the original keeps it with the game, under this project's key.)
    local inv = KrolBoot.inventory
    Save:Data("krol-inventory", { held = inv.held, inHand = inv.inHand, onFace = inv.onFace })
    -- (Games 29 to 32: the whole seconds played, under this project's key; see `Game.time`.)
    if krol.feature.gameClock then Save:Data("krol-seconds-played", KrolBoot.gameClock.time) end
end
-- A load: the brain is made again and given its kept values; then every stream but the main one is ended and each saved
-- stream is begun again from its kept place (saved again from then on), in the saved order, at once, the main stream
-- going to its saved scene at the frame's end. (At Krolmeister's own start, which loads the last player before the
-- first scene, only the brain is restored: the game starts at its first scene. A Game:Load does all of it in its own
-- start-up, see `KrolBoot.runStartup`.)
local function restoreKept(remake)
    if remake then makeBrain() end
    brainRestore(inner.kept[brainKey()])
    local held = inner.kept["krol-inventory"]
    if type(held) == "table" then
        local inv = KrolBoot.inventory
        inv.held = {}
        for i, key in ipairs(type(held.held) == "table" and held.held or {}) do inv.held[i] = key end
        inv.inHand, inv.onFace = tostring(held.inHand or ""), tostring(held.onFace or "")
    end
    if krol.feature.gameClock and tonumber(inner.kept["krol-seconds-played"]) then
        KrolBoot.gameClock.time, KrolBoot.gameClock.fraction = tonumber(inner.kept["krol-seconds-played"]), 0
    end
end
-- (The saved streams begun again, in the saved order: `now`, the main stream entered at once too, else at the frame's
-- end; `skip`, names already begun by the start-up.)
local function beginSaved(now, skip)
    local names = inner.kept[listKey()]
    if type(names) ~= "table" then return false end
    for _, name in ipairs(names) do
        local s = inner.kept[streamKey(name)]
        if type(s) == "table" and not (skip and skip[string.upper(tostring(s.name))]) then
            if s.name == mainStream.name then
                mainStream.pending, mainStream.pendingFrame = s.scene, tonumber(s.frame)
                if now then enterNow(mainStream, s.scene) end
            else
                local st = begin(s.name, s.scene, tonumber(s.z) or 0, s.inVP ~= false, s.permanent == true, true, tonumber(s.frame))
                if st then enterNow(st, s.scene) else krol.fallback("lua.save.stream_begin_failed", tostring(s.name) .. " " .. tostring(s.scene)) end
            end
        end
    end
    return true
end
function KrolBoot.afterLoad()
    if KrolBoot.loadInProgress then return end
    restoreKept(true)
    if KrolBoot.starting then return end
    if type(inner.kept[listKey()]) ~= "table" then return end
    for i = #streams, 2, -1 do
        KrolBoot.streamGone(streams[i])
        inner.clear(streams[i])
        table.remove(streams, i)
    end
    beginSaved(false)
end

