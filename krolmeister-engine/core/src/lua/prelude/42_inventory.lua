-- Part of the Krolmeister Project (2019-2026).
-- ── the inventory ─────────────────────────────────────────────────────────
-- What the player carries: the game's table of items (each a part of one picture), and the items held. Each
-- item held is shown in the interface's panel that makes things on request (the action bar): the panel's own
-- script makes a button for it, which is then laid in its row and given the item's picture.
local itemPicture = nil
InventoryInit = {}
function InventoryInit:Create(config)
    for name, item in pairs(config or {}) do
        if name == "ovl" then
            itemPicture = item
        elseif type(item) == "table" then
            local known = Inventory[name]
            for k, v in pairs(item) do known[k] = v end
        end
    end
end

local held = {}
local itemsIn = nil  -- the panel that took the items (found when the first is given)
-- (The first Dossier game (a new game's player switch): the interface is torn down whole, every interface object
-- destroyed, and made again by the starting player's interface scripts as at the start (its boot, the interface's text,
-- the typefaces' and the interface's main script; see krol_start), so every panel, the six profile pop-ups among them,
-- stands as its script makes it. What the scripts make into the scene being filled is no record of the game's, as at
-- the start.)
-- (Before it: the root stream and every stream under it end, each cleared and removed; then a fresh root
-- stream with no scene is made, and VarTable's record sends each bound variable's value as a set value to each
-- control bound to it through Engine_Index (each one's controls in the order bound; the variables taken in byte order
-- of their names, `KrolBoot.resendVars`); nothing of the kept things (Save:Data) is sent. Only the cheat dialog's
-- variables page binds controls.)
-- (After it: the starting character's entry is applied, its inventory (every object on "InvDialog"
-- destroyed, then the character's items added) and its phone book (an entry made for each number); a new game resets
-- every character first, so the inventory is left empty and no entry is made. Then, as games 22 to 25 and 01R's switch
-- (see `KrolBoot.switchPlayer`): the starting character's "<switchToScene>_Stream" is begun with that scene when its
-- switchAwayScene is named; and when a player was loaded before in the sitting, the character then loaded (the same
-- one: the only switch is the default player to itself) has "<switchToScene>_Stream" ended and, when its
-- switchAwayScene is named, "<switchAwayScene>_Stream" begun with that scene.)
function KrolBoot.restartRootStream()
    local list = KrolBoot.interfaceScripts
    if type(list) ~= "table" then return end
    local leftBoot = type(KrolBoot.player) == "table" and KrolBoot.player or {}
    local under = { [mainStream.name] = true }
    local more = true
    while more do
        more = false
        for _, st in ipairs(streams) do
            if not under[st.name] and under[st.beganBy or ""] then under[st.name], more = true, true end
        end
    end
    -- (Each is marked ended and goes from the list at the streams' next step, the frame's walk of the list being left
    -- whole.)
    for i = 2, #streams do
        if under[streams[i].name] then streams[i].ended = true end
    end
    local oldRoot, oldGlobals = mainStream.records, mainStream.globals
    KrolBoot.clearStream(mainStream)
    mainStream.scene, mainStream.time, mainStream.frames, mainStream.frame, mainStream.elapsed = "", 0, 0, 0, 0
    mainStream.pending, mainStream.pendingFrame, mainStream.paused, mainStream.globals = nil, nil, false, nil
    if records == oldRoot then records = mainStream.records end
    if sceneGlobals == oldGlobals then sceneGlobals = nil end
    KrolBoot.resendVars()
    for k in pairs(widgets) do widgets[k] = nil end
    for i = #panels, 1, -1 do panels[i] = nil end
    itemsIn = nil
    KrolBoot.focusPressed = nil
    local wasRecords, wasGlobals, wasArchive = records, sceneGlobals, archive
    records, sceneGlobals = {}, nil
    for _, s in ipairs(list) do
        archive = s.archive
        if s.own then krol.include(s.name, archive, setmetatable({}, { __index = _G })) else krol.include(s.name, archive) end
    end
    records, sceneGlobals, archive = wasRecords, wasGlobals, wasArchive
    for _, p in ipairs(panels) do p.owner = nil end
    for item in pairs(held) do held[item] = nil end
    local player = type(KrolBoot.player) == "table" and KrolBoot.player or {}
    local function named(s) return type(s) == "string" and s ~= "" end
    if named(player.switchAwayScene) and named(player.switchToScene) then
        Scene:BeginStream({ stream = player.switchToScene .. "_Stream", scene = player.switchToScene, ends = "manual" })
    end
    if loadedBefore ~= nil and loadedBefore ~= "" then
        if named(leftBoot.switchToScene) then Scene:EndStream(leftBoot.switchToScene .. "_Stream") end
        if named(leftBoot.switchAwayScene) then
            Scene:BeginStream({ stream = leftBoot.switchAwayScene .. "_Stream", scene = leftBoot.switchAwayScene, ends = "manual" })
        end
    end
end

