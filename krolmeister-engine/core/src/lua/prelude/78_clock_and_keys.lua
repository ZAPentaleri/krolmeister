-- Part of the Krolmeister Project (2019-2026).
-- ── the clock and the keys ────────────────────────────────────────────────
-- The time the game has run, in thousandths of a second, as the frames have counted it. The scripts' own
-- clock (os.clock) reads it, so that a game gone again from the same clicks runs the same: the real clock
-- would differ from one run to the next. (No script of any Lua game names `os`, every compiled chunk searched: nothing
-- depends on which clock it is.)
local clockMs = 0
os.clock = function() return clockMs / 1000 end

-- (The keys are told to the records as each engine tells them, below; games 26 to 32 by their own key
-- passes, see `KrolBoot.keyPass`.)
-- (Games 22 to 25 and 01R's keys, as game 22 tells them. A key going down is told as `OnKeyDown` to every record, only
-- as it first goes down, and then as `OnKey`, again on each repeat while it is held, to the records from the front to
-- the back by depth (of equal depth, the later made first) until one answers yes; a key coming up, if it reached the
-- records as it went down, is told to every record as `OnKeyUp` (F2, F5 to F8, F10, Ctrl+Shift+Tab and the Esc that
-- shuts the cheat dialog never do: see `KrolBoot.cheatKeysFirst`). The second Dossier game tells keys the same way. A
-- key the original's table names is given as its number, which `Key` names (backspace, tab, return, shift, control,
-- escape, space, the page and arrow keys, home, end, insert, delete and the number pad's figures); any other as the one
-- character its number makes, so a letter as its capital and a figure as itself.)
krol.keyState = { held = {} }
krol.keyState.named = { [8] = true, [9] = true, [13] = true, [16] = true, [17] = true, [27] = true, [45] = true, [46] = true }
for c = 0x20, 0x28 do krol.keyState.named[c] = true end
for c = 0x60, 0x69 do krol.keyState.named[c] = true end
-- (Games 26 to 32: a key going down is given as its number whenever the game's Key table holds that number, so the
-- F keys and, in games 30 to 32, the backtick too; any other key as its one character.)
if krol.feature.keyTableNamesKeys then
    for _, v in pairs(Key) do
        if type(v) == "number" then krol.keyState.named[v] = true end
    end
end

-- (Games 22 to 25 and 01R: only an Override's key scripts are told; other kinds take keys by their own work, as the
-- original runs them. Games 19, 20 and 21 and the second Dossier game the same. Games 26 to 32 never come here: their
-- keys go through `KrolBoot.keyPass` (as games 26 to 29 and 31 do: only the Override's key scripts, and game 32's
-- hotspot keys). The first Dossier game, the one engine left, tells any record's.)
function krol.keyState.script(r) return not krol.feature.keyScriptsOverrideOnly or r.kind == "Override" end
-- (Games 22 to 25 and 01R's key path, as game 22 has it; the second Dossier game and game 21 have the same. Games 19
-- and 20 take the first Dossier game's key path, their two key handlers being its own.)
krol.keyState.repeatPath = krol.feature.keyRepeatPath
-- (`withPaused`: games 22 to 25 and 01R's letting go of a key is told to the records of a paused stream too, see
-- `deliverKeys`.)
function krol.keyState.frontToBack(withPaused)
    local list = {}
    for k = 1, #streams do
        local st = streams[k]
        if not ((st.paused and not withPaused) or st.held) then
            for i = 1, #st.records do
                local u = st.records[i]
                local r = krol.backing(u)
                -- (Games 26 to 32: keys go by the record's `keyZ`, see framework/27_record_keys.lua.)
                local own = KrolBoot.keyDepth and KrolBoot.keyDepth(r) or KrolBoot.ownDepth(r)
                list[#list + 1] = { u = u, r = r, z = own + KrolBoot.streamShare(k), paused = st.paused == true,
                                    made = (krol.feature.keysTieByMadeOrder or krol.keyState.repeatPath) and (r.madeOrder or 0) or k * 1e5 + i,
                                    path = KrolBoot.drawOrderKey and KrolBoot.drawOrderKey(r, KrolBoot.streamShare(k), true) or nil }
            end
        end
    end
    -- (Games 26 to 32: by the tree from the nearest, each level by keyZ; see `KrolBoot.treeOrder` in framework/18_draw_order.lua.)
    if KrolBoot.drawOrderKey then
        table.sort(list, function(a, b) return KrolBoot.farther(b.path, a.path) end)
    else
        table.sort(list, function(a, b)
            if a.z ~= b.z then return a.z > b.z end
            return a.made > b.made
        end)
    end
    -- (Games 26 to 32: a sink taking keys keeps them from every record behind it.)
    if KrolBoot.sinkCutsKeys then list = KrolBoot.sinkCutsKeys(list) end
    return list
end
local function deliverKeys(keys)
    -- (Games 26 to 32, as games 26 and 31 do it: the keys go through the scene's key passes by keyZ, the
    -- same walk from the front, see `KrolBoot.keyPass` in framework/27_record_keys.lua.)
    if KrolBoot.keyPass then return KrolBoot.keyPass(keys) end
    local took = false  -- (whether an OnKey answered yes)
    for _, code in ipairs(keys or {}) do
        local down = code > 0
        local number = math.abs(code)
        local key = krol.keyState.named[number] and number or string.char(number % 256)
        -- (A node's left and right arrow keys: see the node's turning in `krol_tick`.)
        if number == 0x25 or number == 0x27 then
            local side = number == 0x25 and "left" or "right"
            if down then KrolBoot.nodeKey = side elseif KrolBoot.nodeKey == side then KrolBoot.nodeKey = nil end
        end
        -- (Games 22 to 25 and 01R, as game 22 does (and the second Dossier game, the same): a record whose paused mark
        -- is set hears no OnKeyDown or OnKey but still hears OnKeyUp; that mark is the interface's own, set while the
        -- record or any handler above it (its stream) is paused. Only a key held, which reached the records as it went
        -- down, is told as it comes up (see `KrolBoot.cheatKeysFirst`). Any answer of OnKey but nil or false is a yes.)
        local repeatPath = krol.keyState.repeatPath
        local list = krol.keyState.frontToBack(repeatPath and not down)
        local function hears(e)
            local r = e.r
            return r.krolActive and not r.done and not (repeatPath and down and (r.paused or e.paused))
        end
        if down then
            if not krol.keyState.held[number] then
                krol.keyState.held[number] = true
                for _, e in ipairs(list) do
                    local r = e.r
                    if hears(e) and krol.feature.recordsMarkStarted then r.started = true end
                    if hears(e) and krol.keyState.script(r) and type(r.OnKeyDown) == "function" then call("OnKeyDown", r.OnKeyDown, e.u, key) end
                end
            end
            for _, e in ipairs(list) do
                local r = e.r
                if hears(e) and krol.feature.recordsMarkStarted then r.started = true end
                if hears(e) and krol.keyState.script(r) and type(r.OnKey) == "function" then
                    local ok, answer = pcall(r.OnKey, e.u, key)
                    if not ok then note("OnKey stopped: " .. tostring(answer))
                    elseif answer == true or (repeatPath and answer ~= nil and answer ~= false) then took = true break end
                end
            end
        elseif not repeatPath or krol.keyState.held[number] then
            krol.keyState.held[number] = nil
            for _, e in ipairs(list) do
                local r = e.r
                if hears(e) and krol.feature.recordsMarkStarted then r.started = true end
                if hears(e) and krol.keyState.script(r) and type(r.OnKeyUp) == "function" then call("OnKeyUp", r.OnKeyUp, e.u, key) end
            end
        end
    end
    return took
end
-- (The first Dossier game's keys: F2, F5, F6, F7, F8 and F10 are the game's own and never reach the records, and Esc
-- reaches them only while the cheat dialog is shut; any other key going down is told as OnKeyDown on a fresh press and
-- then as OnKey, a held key's repeats as OnKey alone, from the nearest record back; only a key no OnKey took is tried
-- as a cheat key. Every key that went down is marked so before anything else, the game's own keys and Esc included, and
-- the letting go of any key so marked is told as OnKeyUp. Ctrl+Shift+Tab flips the cheat mode and goes no further; Tab
-- alone, Shift and Ctrl go on to the records. Gives the keys left for the cheat keys.)
KrolBoot.gameOwnKeys = { [113] = true, [116] = true, [117] = true, [118] = true, [119] = true, [121] = true }
-- (Games 22 to 25 and 01R's keys, as game 22 takes them, and the second Dossier game's, the same: a key going down that
-- is Esc while the cheat dialog is up (it shuts it), F2, F5 to F8 or F10 (the game's own), or Tab with Shift and Ctrl
-- down (it flips the cheat mode) goes no further; any other first meets the cheat keys, which act whatever the records
-- then do with it, and then the records, unless the cheat dialog was up or the scene side is paused. A key coming up
-- meets the cheat keys, and then the records if it reached them going down (see `deliverKeys`), whether the cheat
-- dialog is up or the scene side paused: the key-up handler tests neither. (Whether the original's window gets the
-- key-up while its cheat dialog has the keyboard is the platform's matter: the keys are told as delivered.)
function KrolBoot.cheatKeysFirst(keys)
    -- (Games 23, 24, 25 and 01R: a key their interface took reaches no record; see `KrolBoot.focusKeysMarked`.)
    local tookUi = krol.feature.interfaceTakesKeys and KrolBoot.keysTaken or {}
    for i, code in ipairs(keys or {}) do
        local number = math.abs(code)
        local reach = (code < 0 or (not cheat.open and not KrolBoot.scenePaused)) and not tookUi[i]
        if code > 0 and (KrolBoot.gameOwnKeys[number] or (number == 9 and cheat.shift and cheat.ctrl)) then reach = false end
        cheat.keys({ code })
        if reach then deliverKeys({ code }) end
    end
end
KrolBoot.keysDown = {}
function KrolBoot.keysRecordsFirst(keys)
    local left = {}
    for _, code in ipairs(keys or {}) do
        local number = math.abs(code)
        local took = false
        if code > 0 then
            KrolBoot.keysDown[number] = true
            if number == 16 then KrolBoot.shiftDown = true elseif number == 17 then KrolBoot.ctrlDown = true end
            local flip = number == 9 and KrolBoot.shiftDown and KrolBoot.ctrlDown
            -- (Game 20: while its root handler is paused a key going down reaches no record;
            -- its coming up does, as at any time.)
            local rootPauseBlocks = krol.feature.rootPauseBlocksKeyDown and KrolBoot.rootPaused == true
            if not KrolBoot.gameOwnKeys[number] and not (number == 27 and cheat.open) and not flip and not rootPauseBlocks then took = deliverKeys({ code }) end
        else
            if number == 16 then KrolBoot.shiftDown = false elseif number == 17 then KrolBoot.ctrlDown = false end
            if KrolBoot.keysDown[number] then
                KrolBoot.keysDown[number] = nil
                deliverKeys({ code })
            end
        end
        if not (took and code > 0) then left[#left + 1] = code end
    end
    return left
end

