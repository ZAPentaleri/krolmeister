-- Part of the Krolmeister Project (2019-2026).
-- ── the message hub ────────────────────────────────────────────────────────────────────────────────────────
-- Every record has a unique alias at its making, in the original's form from one counter; a record registers more names
-- of its own; every stream answers to its own name. A message is delivered at once to the record or stream named, or to
-- nobody, silently.
local Hub = { aliases = {}, count = 0, free = {} }
KrolBoot.messageHub = Hub
-- The alias numbers, alike in all seven games: one counter numbers every node of the original's scene graph, the first
-- number 1; a node let go gives its number back to a stack, and a new node takes the number last given back before a
-- new one. The nodes: at the original's start (games 30 to 32) the sidecar, then (all) the root, the game's node, the
-- viewport's, the interface's, the overdraw and the pointer's; game 30 then its log's node under the sidecar; then
-- (games 28 to 32) `Message`'s. Each stream's node as it is begun, each scene's as it is made (after the scene before
-- has gone), each record's as it is made, then its own inner nodes: an edit box four (its input, output, selection
-- background and click), a summary whose background has more than one frame three (its turns left, right and about) as
-- it is made. A scene's end lets its records go in the order made, a record only once no record attached to it is left
-- (the list walked again while any is left), each record its inner nodes first (an edit box's input, output, click,
-- selection background; a summary's three in their order), then its own; then the scene's node; a stream's node after
-- its scene. A new game ends every stream's scene in the order the streams were begun, then lets their nodes go in that
-- order.
function Hub.take()
    local n = table.remove(Hub.free)
    if n == nil then
        Hub.count = Hub.count + 1
        n = Hub.count
    end
    return n
end
function Hub.give(n)
    if n ~= nil then Hub.free[#Hub.free + 1] = n end
end
function Hub.name(n)
    return string.format(word("hub", "unique_alias", "AR%06i"), n)
end
function Hub.unique()
    return Hub.name(Hub.take())
end
-- (The original's own nodes at its start: the root's alias is the key messages' sender, see `ui.keys`.)
if krol.feature.hubNodeBeforeRoot then Hub.take() end
Hub.root = Hub.name(Hub.take())
for _ = 1, 5 do Hub.take() end
if krol.feature.hubNodeAfterOwn then Hub.take() end
-- A record's nodes let go (its inner ones first), once.
function Hub.recordGone(r)
    if r.krolNode == nil then return end
    for _, n in ipairs(r.krolInnerNodes or {}) do Hub.give(n) end
    Hub.give(r.krolNode)
    r.krolNode, r.krolInnerNodes = nil, nil
end
-- A scene's end: its records (children before the records they are attached to), then the scene's node.
function KrolBoot.sceneGone(st)
    local left = {}
    for i = 1, #st.records do
        local r = krol.backing(st.records[i])
        if r and r.krolNode ~= nil then left[#left + 1] = r end
    end
    while #left > 0 do
        local i, gone = 1, false
        while i <= #left do
            local r, held = left[i], false
            for j = 1, #left do
                local c = left[j]
                if c ~= r and c.attachedTo ~= nil and krol.backing(c.attachedTo) == r then held = true break end
            end
            if held then
                i = i + 1
            else
                Hub.recordGone(r)
                table.remove(left, i)
                gone = true
            end
        end
        -- (A ring of records attached to one another, which the original would walk for ever: let go in order.)
        if not gone then
            for k = 1, #left do Hub.recordGone(left[k]) end
            left = {}
        end
    end
    if st.krolSceneNode ~= nil then
        Hub.give(st.krolSceneNode)
        st.krolSceneNode = nil
    end
end
-- A scene made: its node, after the scene before has gone.
function KrolBoot.sceneMade(st)
    st.krolSceneNode = Hub.take()
end
-- A stream gone: its scene's nodes, then its own.
function KrolBoot.streamGone(st)
    KrolBoot.sceneGone(st)
    if st.krolNode ~= nil then
        Hub.give(st.krolNode)
        st.krolNode = nil
    end
end
-- A stream begun: its node, in the order begun.
Hub.begun = 0
function Hub.streamBegun(st)
    if st == nil or st.krolNode ~= nil then return end
    st.krolNode = Hub.take()
    Hub.begun = Hub.begun + 1
    st.krolNodeOrder = Hub.begun
end
-- A new game's tear-down: every stream's scene in the order begun, then their nodes in that order.
function Hub.allGone()
    local all = {}
    for i = 1, #streams do all[#all + 1] = streams[i] end
    local hasMain = false
    for i = 1, #all do if all[i] == mainStream then hasMain = true end end
    if not hasMain then all[#all + 1] = mainStream end
    table.sort(all, function(a, b) return (a.krolNodeOrder or 0) < (b.krolNodeOrder or 0) end)
    for i = 1, #all do KrolBoot.sceneGone(all[i]) end
    for i = 1, #all do KrolBoot.streamGone(all[i]) end
end
-- (A record lives while its stream holds the list it was made into: a scene's end drops the list, and with it every
-- alias of its records, as the original's record dies with them.)
local function alive(r)
    local st = r.krolStreamMadeIn
    return st ~= nil and not st.ended and st.records == r.krolList
end
local function holderOf(name)
    local h = Hub.aliases[name]
    if h ~= nil then
        if h.message or alive(krol.backing(h.u)) then return h end
        Hub.aliases[name] = nil
    end
    local st = streamNamed(name)
    if st ~= nil and not st.ended then return { stream = st } end
    return nil
end
-- A record's localName: the one given is kept when it is a text, not empty, holds no "/" and no living child of the
-- same parent has it; else the parent's counter (the record it is attached to, or its scene) is raised by one and the
-- name is the original's form of it, again while that name is taken. The counter is the parent's for as long as it
-- lives and counts only the children it names (each held weakly: one gone keeps neither alive).
local childNames = setmetatable({}, { __mode = "k" })
function KrolBoot.nameChild(r)
    local parent = (r.attachedTo and krol.backing(r.attachedTo)) or r.krolList or streams
    local c = childNames[parent]
    if c == nil then
        c = { count = 0, taken = setmetatable({}, { __mode = "v" }) }
        childNames[parent] = c
    end
    local function free(name)
        local h = c.taken[name]
        return h == nil or h == r or not alive(h)
    end
    local name = r.localName
    if type(name) == "number" then name = tostring(name) end
    if type(name) ~= "string" or name == "" or string.find(name, "/", 1, true) or not free(name) then
        local given = name
        repeat
            c.count = c.count + 1
            -- (A package that does not place the form: a name of Krolmeister's own, so that the names still differ.)
            local form = word("hub", "child_name", "")
            name = form ~= "" and string.format(form, c.count) or ("krol-" .. c.count)
        until free(name)
        -- (A name given and not kept: the original's warning line, under its caption.)
        if type(given) == "string" and given ~= "" then
            KrolBoot.warnLine(word("ar-fields", "name_not_kept_where", ""),
                                string.format(word("ar-fields", "name_not_kept", "localName '%s' was asked for, '%s' given"), given, name))
        end
    end
    c.taken[name] = r
    r.localName = name
end
-- A record's path: every node of the original's scene graph keeps its parent's path, "/" and its own name, worked out
-- again as it is attached elsewhere. The root (the original's own record, made at its start) has none above it; under
-- it the game's node, under that the viewport's and the interface's, each stream's node under the viewport's when the
-- stream is in it, else under the interface's, named the stream's name; under a stream its scene's node, named the
-- scene's name; under that the scene's records, a record attached to another under that one, each by its localName. The
-- record's scripts' error and warning lines are captioned so.
-- (Games 26 to 32 caption these lines with this path: "/" and the root's, the game node's and the viewport's or
-- interface's names, then the stream's, the scene's and the records'. Krolmeister up to 0.11.79 captioned them
-- "table: 0x..." instead: the draw-order key, `KrolBoot.drawOrderKey`, then had this name too and, made later, took
-- its place.)
function KrolBoot.recordPath(r)
    local parts = {}
    local at, depth = r, 0
    while at ~= nil and depth < 64 do
        table.insert(parts, 1, tostring(at.localName or ""))
        at = at.attachedTo and krol.backing(at.attachedTo) or nil
        depth = depth + 1
    end
    local st = r.krolStreamMadeIn
    if st ~= nil then
        table.insert(parts, 1, tostring(st.scene or ""))
        table.insert(parts, 1, tostring(st.name or ""))
        table.insert(parts, 1, st.inVP ~= false and word("streams", "vp_node", "") or word("streams", "ui", ""))
    end
    table.insert(parts, 1, word("streams", "game_node", ""))
    table.insert(parts, 1, word("hub", "root_node", ""))
    return "/" .. table.concat(parts, "/")
end
-- A record made: its unique alias, and the stream and scene it belongs to.
function KrolBoot.afterMake(u)
    local r = krol.backing(u)
    local list = inner.current()
    for i = 1, #streams do
        if streams[i].records == list then r.krolStreamMadeIn = streams[i] end
    end
    r.krolList = list
    KrolBoot.nameChild(r)
    r.krolAliases = {}
    r.krolNode = Hub.take()
    r.uniqueAlias = Hub.name(r.krolNode)
    Hub.aliases[r.uniqueAlias] = { u = u }
    -- (An edit box's four inner nodes, made with it; given back input, output, click, selection background.)
    if r.kind == "EditBox" then
        local input, output, selection, click = Hub.take(), Hub.take(), Hub.take(), Hub.take()
        r.krolInnerNodes = { input, output, click, selection }
    end
    -- (A film's own volume, 0.85 unless its making table gives one, as in game 31.
    -- Game 28's films play their own sound track at it, scaled by the effects loudness (`KrolBoot.filmVolume`); the
    -- other games' films carry no track.)
    if r.kind == "Movie" and r.volume == nil then r.volume = 0.85 end
    -- (Games 29 to 32: a sound's channel or group, then its pick, its volume and pitch and its duration as it is made,
    -- `KrolBoot.soundMade` and `KrolBoot.soundPick` in prelude/09_sound_channels.lua and 34_sounds_and_captions.lua.)
    if krol.feature.soundMadeWithPick and r.kind == "Sound" then
        KrolBoot.soundMade(r)
        KrolBoot.soundPick(r)
    end
    -- (A text's letters drawn and their color, and games 28 to 32's film's frames a second, as its kind's maker reads
    -- them: `KrolBoot.textMade`, `KrolBoot.filmRateMade`.)
    if r.kind == "Text" and KrolBoot.textMade then KrolBoot.textMade(r) end
    if r.kind == "Movie" and krol.feature.filmFrameRate then KrolBoot.filmRateMade(r) end
    firstFields(r)
    KrolBoot.checkMadeFields(u)
    -- (A summary's background is opened as the summary is made; one of more than one frame gives it three inner nodes,
    -- its turns left, right and about, given back in that order.)
    if r.kind == "Summary" and KrolBoot.summaryOpen(r) and (tonumber(r.bgFrames) or 1) > 1 then
        r.krolInnerNodes = { Hub.take(), Hub.take(), Hub.take() }
        if krol.feature.nodeTurnSpots then KrolBoot.makeTurnSpots(u, r) end
    end
end

-- Values cross from one Lua state to another by copy: numbers, texts, yes-or-noes and nil as they are; tables deep,
-- without their metatables; the original's value types (Vector, Rect, Point, Color, Matrix) by value; functions,
-- records and other objects are not copied: such a value is dropped and the values after it move up one place. (Here
-- every scene shares one Lua state, so the copy is made at every message. A table's entry holding one is left out here;
-- the original's copy then pairs the wrong keys and values: left, no script doing it.)
local valueMetas = {}
for _, T in ipairs({ Point, Rect, Color, Matrix }) do valueMetas[T] = true end
local function copyable(v)
    local t = type(v)
    if t == "nil" or t == "number" or t == "string" or t == "boolean" or t == "table" then return true end
    return t == "userdata" and valueMetas[rawmeta(v)] == true
end
local function copy(v, seen)
    local t = type(v)
    if t == "nil" or t == "number" or t == "string" or t == "boolean" then return v end
    if t == "table" then
        if rawmeta(v) == Vector then
            local out = {}
            for k, x in pairs(v) do out[k] = x end
            return setmetatable(out, Vector)
        end
        seen = seen or {}
        if seen[v] then return seen[v] end
        local out = {}
        seen[v] = out
        for k, x in pairs(v) do
            local ck, cx = copy(k, seen), copy(x, seen)
            if ck ~= nil and cx ~= nil then out[ck] = cx end
        end
        return out
    end
    if t == "userdata" then
        local m = rawmeta(v)
        if valueMetas[m] then
            local b = krol.backing(v)
            local fields = {}
            for k, x in pairs(b or {}) do fields[k] = type(x) == "table" and copy(x) or x end
            return krol.object(fields, m)
        end
    end
    return nil
end
local function copyAll(n, ...)
    local out = { n = 0 }
    local given = { ... }
    for i = 1, n do
        if copyable(given[i]) then
            out.n = out.n + 1
            out[out.n] = copy(given[i])
        end
    end
    return out
end

-- (The scene a record belongs to is the one at work while its scripts are told a message: what they make is theirs.)
local function inStream(st, f, ...)
    local list, globals = inner.current()
    local was = { Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame }
    if st ~= nil then
        inner.setCurrent(st.records, st.globals)
        Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = st.time, st.scene, st.name, st.elapsed or 0, st.frame or 0
    end
    local out = { pcall(f, ...) }
    inner.setCurrent(list, globals)
    Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = was[1], was[2], was[3], was[4], was[5]
    return out
end

-- Built-in actions of each kind of record, matched without case (the Movie's from game 28 on, with case), done before
-- the record's own `Receive`. (Show and hide set `localVisible`, play and pause `localPaused`, enable and disable
-- `localEnabled`, each passed on to the record's children as any setting of them is (so for enable, disable, show and
-- hide; play and pause taken by the same pattern, left); a radio button's SELECT and DESELECT are its Select and
-- Deselect, as in game 26, see `AR:RadioButton`.)
local plainActions = { ENABLE = true, DISABLE = true, SHOW = true, HIDE = true }
local builtIn = { Button = plainActions, CheckBox = plainActions, Slider = plainActions,
                  RadioButton = { ENABLE = true, DISABLE = true, SHOW = true, HIDE = true, SELECT = true, DESELECT = true },
                  Transformer = { ENABLE = true, DISABLE = true, SHOW = true, HIDE = true, PLAY = true, PAUSE = true } }
local function doBuiltIn(r, action, u)
    if r.kind == "RadioButton" and (action == "SELECT" or action == "DESELECT") then
        if action == "SELECT" then KrolBoot.radioSelect(u, r) else KrolBoot.radioDeselect(u, r) end
        return
    end
    if action == "ENABLE" then r.localEnabled = true
    elseif action == "DISABLE" then r.localEnabled = false
    elseif action == "SHOW" then r.localVisible = true
    elseif action == "HIDE" then r.localVisible = false
    elseif action == "PLAY" then r.localPaused = false
    elseif action == "PAUSE" then r.localPaused = true end
    refresh(r)
end
local function toRecord(u, sender, action, args)
    local r = krol.backing(u)
    if type(action) == "string" then
        if r.kind == "Movie" and krol.feature.filmExactMessages then
            local exact = { Play = "PLAY", Pause = "PAUSE", Show = "SHOW", Hide = "HIDE" }
            if exact[action] then doBuiltIn(r, exact[action]) end
        else
            local up = string.upper(action)
            local known = builtIn[r.kind]
            if known and known[up] then doBuiltIn(r, up, u) end
        end
    end
    local receive = r.Receive
    if type(receive) ~= "function" then return nil end
    local out = inStream(r.krolStreamMadeIn, receive, u, sender, action, unpack(args, 1, args.n))
    if not out[1] then
        -- (The original's error line: the sender goes on, and the original ends at the next frame.)
        -- (Its caption the record's path.)
        errorLine(KrolBoot.recordPath(r), string.format(word("record-errors", "receive_override", "a record's Receive stopped: %s"), tostring(out[2])))
        return {}
    end
    table.remove(out, 1)
    return out
end
-- A stream's own actions, without case: enable, disable, play, pause, lock (paused and disabled), unlock, and ISPAUSED,
-- answered. The stream is the parent of its records: enable and disable set its own enabled, play and pause its own
-- paused, lock both (paused, disabled), unlock both back, each passed down to every record of it at once, as a record's
-- change is to its children; a record of a disabled stream reads `enabled` false and takes no input, and its
-- OnDeactivation follows at the activation step.
local streamLog = { ENABLE = "enable", DISABLE = "disable", PLAY = "play", PAUSE = "pause", LOCK = "lock", UNLOCK = "unlock" }
local function toStream(st, sender, action)
    local up = string.upper(tostring(action))
    if up == "ISPAUSED" then return { st.paused == true } end
    if up == "ENABLE" then st.krolLayerEnabled = true
    elseif up == "DISABLE" then st.krolLayerEnabled = false
    elseif up == "PLAY" then st.paused = false
    elseif up == "PAUSE" then st.paused = true
    elseif up == "LOCK" then st.paused, st.krolLayerEnabled = true, false
    elseif up == "UNLOCK" then st.paused, st.krolLayerEnabled = false, true end
    if streamLog[up] then
        for i = 1, #(st.records or {}) do
            local r = krol.backing(st.records[i])
            if r and r.attachedTo == nil then refresh(r) end
        end
    end
    -- (The original's debug log of it, in the run's log here.)
    local line = streamLog[up] and krol.program_text("stream-log", streamLog[up])
    if line ~= nil and line ~= "" then krol.log(string.format(line, tostring(sender), st.name)) end
    return {}
end
-- Game 32: under the game's root the viewport's layer holds every stream begun in the viewport
-- (inVP) and the interface's layer the others; Scene:Lock disables the viewport's layer and Scene:Unlock enables it,
-- passed down at once to every record of those streams (each reads `enabled` false and takes no input while locked),
-- the interface's streams untouched. Neither reads an argument or answers anything; a lock on a lock, or an unlock with
-- none, changes nothing. The tear-down of a new game or a load enables the layer again (`KrolBoot.tearDown`).
if krol.feature.viewportLock then
    local function viewportLock(locked)
        if (KrolBoot.viewportLocked == true) == locked then return end
        KrolBoot.viewportLocked = locked or nil
        for k = 1, #streams do
            local st = streams[k]
            if st.inVP ~= false then
                for i = 1, #(st.records or {}) do
                    local r = krol.backing(st.records[i])
                    if r and r.attachedTo == nil then refresh(r) end
                end
            end
        end
    end
    function Scene:Lock() viewportLock(true) end
    function Scene:Unlock() viewportLock(false) end
end
-- Delivery: the receiver is found by its name, exactly; nobody answering is no error. What the receiver answers comes
-- back, copied. With nobody of that name, or a record with no `Receive`, the extra values the sender gave come back to
-- it as the answers, left on the original's stack.
function Hub.deliver(sender, recipient, action, ...)
    if type(recipient) ~= "string" then return ... end
    local h = holderOf(recipient)
    if h == nil or h.message then return ... end
    local args = copyAll(select("#", ...), ...)
    local out
    if h.stream then out = toStream(h.stream, sender, action) else out = toRecord(h.u, sender, action, args) end
    if out == nil then return ... end
    local n = 0
    for k in pairs(out) do if type(k) == "number" and k > n then n = k end end
    local back = copyAll(n, unpack(out, 1, n))
    return unpack(back, 1, n)
end

-- The records' hub methods. A "slave" record has none of them (Clean, Send, TrySend, SendAsAlias, TrySendAsAlias,
-- RegisterAlias, DeregisterAlias, and from game 31 Detach: each read is the original's error), and its localEnabled,
-- localVisible, localPaused, z, keyZ and active cannot be set: every child named in the making table of a button, check
-- box and radio button (hs, the overlays, text; see `ui.made`), of a slider (hs, knobOvl, baseOvl) and of an edit box
-- (baseOvl) is a slave.
local slaveGets = { Clean = "slave_clean", Send = "slave_send", TrySend = "slave_try_send", SendAsAlias = "slave_send_as_alias",
                    TrySendAsAlias = "slave_try_send_as_alias", RegisterAlias = "slave_register_alias",
                    DeregisterAlias = "slave_deregister_alias" }
if krol.feature.recordDetach then slaveGets.Detach = "slave_detach" end
local slaveSets = { localEnabled = "slave_set_local_enabled", localVisible = "slave_set_local_visible",
                    localPaused = "slave_set_local_paused", z = "slave_set_z", keyZ = "slave_set_key_z",
                    active = "slave_set_active" }
function Methods:RegisterAlias(name)
    if type(name) ~= "string" or name == "" or string.find(name, "/", 1, true) then return false end
    if holderOf(name) ~= nil then return false end
    local r = krol.backing(self)
    Hub.aliases[name] = { u = self }
    if r.krolAliases then r.krolAliases[name] = true end
    return true
end
-- (It answers nothing.)
function Methods:DeregisterAlias(name)
    local r = krol.backing(self)
    if r.krolAliases and r.krolAliases[name] then
        r.krolAliases[name] = nil
        Hub.aliases[name] = nil
    end
end
function Methods:Send(recipient, action, ...)
    return Hub.deliver(krol.backing(self).uniqueAlias, recipient, action, ...)
end
Methods.TrySend = Methods.Send  -- (one function under two names)
function Methods:SendAsAlias(alias, recipient, action, ...)
    local r = krol.backing(self)
    if not (r.krolAliases and r.krolAliases[alias]) then return end
    return Hub.deliver(alias, recipient, action, ...)
end
Methods.TrySendAsAlias = Methods.SendAsAlias

-- `Message` (games 28 to 32): one sender for the whole of the original, made at start-up with a unique alias of its own
-- from the nodes' counter, after the original's own nodes (see `Hub.take`); each new game lets it go and makes it again
-- after the streams have gone, so it takes its own number back. `Message:Send(recipient, action, ...)` sends as it,
-- from any state. Games 26 and 27 have no `Message`.
if krol.feature.messageSender then
    local alias = Hub.unique()
    Hub.aliases[alias] = { message = true }
    Message = { Send = function(_, recipient, action, ...) return Hub.deliver(alias, recipient, action, ...) end }
else
    Message = nil
end

