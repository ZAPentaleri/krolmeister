-- Part of the Krolmeister Project (2019-2026).
-- ── scenes and their records ──────────────────────────────────────────────
Scene = { time = 0, name = "", streamName = "MainStream" }

-- Streams are scenes that run side by side: the game itself (the main stream), and beside it such things as
-- the background music, the scrapbook, the map and a cutscene's movie, each a scene of its own with its own
-- records and its own clock. A stream is begun with a scene, may hold the main stream still while it runs, and
-- is ended by name. Each frame every stream is worked in turn, the main one first, and drawn in that order, so
-- a later stream lies over an earlier one.
Streams = { mainName = "MainStream" }
local mainStream = { name = "MainStream", records = {}, time = 0, scene = "", paused = false }
local streams = { mainStream }
local records = mainStream.records  -- those of the stream being worked or filled
local nextScene = nil               -- a change of scene asked for by the stream being worked
local nextFrame = nil               -- and the frame its node is to be shown at (games 22 to 25 and 01R)
local enterStream                   -- (defined with the rest of the frame's work, below)
local sceneHelpers = {}
-- The later games' start-up gives the list of helper scripts; the rest of what it gives is not used yet.
BootInit = setmetatable({}, { __index = function(_, k)
    krol.fallback("lua.bootinit.unknown_method", tostring(k))
    return function() end
end })
function BootInit:Create(config)
    KrolBoot.boot = config
    if type(config) == "table" and type(config.includeFiles) == "table" then
        sceneHelpers = {}
        for _, name in ipairs(config.includeFiles) do sceneHelpers[#sceneHelpers + 1] = name end
    end
end

-- (Games 26 to 32: a stream is looked up by its name without case, the first in the list whose name matches so: the
-- name asked is upper-cased and compared exactly with the streams' names, kept upper-cased (the scripts ask "Main" of
-- the stream named "MAIN": the theme manager's step). Games 19 to 25, 01R and both Dossier games: by the name exactly,
-- case and all.)
local function streamNamed(name)
    if krol.feature.streamNamesNoCase and type(name) == "string" then
        local up = string.upper(name)
        for i = 1, #streams do
            if type(streams[i].name) == "string" and string.upper(streams[i].name) == up then return streams[i] end
        end
        return nil
    end
    for i = 1, #streams do
        if streams[i].name == name then return streams[i] end
    end
    return nil
end
-- (Game 19: `Scene.RenderAttachment` is each scene's own, set by its scripts and gone with the scene; see
-- `KrolBoot.drawRenderAttachments`.) (Games 19 to 25, 01R and both Dossier games: `Scene.ReceiveMessage` is each
-- scene's own too, and a running scene takes the messages sent to its name: see `KrolBoot.sceneTakes`.)
KrolBoot.sceneOwn = {}  -- (each such field of Scene, by the stream field it is kept in)
if krol.feature.sceneOwnRenderAttachment then KrolBoot.sceneOwn.RenderAttachment = "renderAttachment" end
if krol.feature.sceneOwnReceiveMessage then KrolBoot.sceneOwn.ReceiveMessage = "receiveMessage" end
if next(KrolBoot.sceneOwn) then
    setmetatable(Scene, {
        __index = function(_, k)
            local own = KrolBoot.sceneOwn[k]
            if not own then return nil end
            local st = streamNamed(Scene.streamName)
            return st and st[own] or nil
        end,
        __newindex = function(t, k, v)
            local own = KrolBoot.sceneOwn[k]
            if not own then rawset(t, k, v) return end
            local st = streamNamed(Scene.streamName)
            if st then st[own] = v end
        end,
    })
end

-- (Games 22 to 25 and 01R: `Log:AddManager(name, f)` keeps f, under the name as text, with the scene
-- whose script calls it, in the order added, and it goes with that scene. Called from no scene's script, it is the
-- game's error; a second name the same but for capitals is the game's error too; f not a function, the library's
-- argument error with the game's words. As the makers' cheat dialog opens, its Managers tab is filled: each running
-- stream's scene's managers are called, with nothing, for a text, and a line made for each in the tab, named
-- "<scene><join><manager>", in the byte order of those names, its words "<manager> = <text>"; a manager that stops
-- gives its error as its text (the original also logs it); one answering neither a text nor a number ends the game
-- with the game's error. The lines are unmade as the dialog shuts.)
if krol.feature.sceneManagers then
    KrolBoot.managers = setmetatable({}, { __mode = "k" })
    function Log.AddManager(...)
        local _, name, f = ...
        local env = getfenv(2)
        local kept = nil
        for i = 1, #streams do
            if streams[i].globals == env and not streams[i].ended then kept = KrolBoot.managers[env] or { names = {}, fns = {} } end
        end
        if not kept then error(krol.program_text("manager-texts", "non_scene") or "", 0) end
        name = tostring(name)
        for _, other in ipairs(kept.names) do
            if string.lower(other) == string.lower(name) then
                error(string.format(krol.program_text("manager-texts", "taken") or "%s", name), 0)
            end
        end
        if type(f) ~= "function" then
            local info = debug.getinfo(1, "n") or {}
            local at = info.namewhat == "method" and 2 or 3
            error(string.format("bad argument #%d to '%s' (%s)", at, info.name or "?", krol.program_text("manager-texts", "not_function") or ""), 0)
        end
        KrolBoot.managers[env] = kept
        kept.names[#kept.names + 1] = name
        kept.fns[name] = f
    end
    -- The Managers tab's lines as the dialog opens: {name, words} in the order made.
    function KrolBoot.managerLines()
        local join = krol.program_text("manager-texts", "join") or ""
        local equals = krol.program_text("manager-texts", "equals") or ""
        local byName, order = {}, {}
        for i = 1, #streams do
            local st = streams[i]
            local kept = not st.ended and st.globals and KrolBoot.managers[st.globals]
            if kept then
                for _, name in ipairs(kept.names) do
                    local ok, text = pcall(kept.fns[name])
                    if type(text) ~= "string" and type(text) ~= "number" then
                        local message = string.format(krol.program_text("manager-texts", "not_string") or "%s", name)
                        krol.end_program(message, krol.program_text("manager-texts", "not_string_title") or "")
                        return {}
                    end
                    local full = tostring(st.scene) .. join .. name
                    if byName[full] == nil then order[#order + 1] = full end
                    byName[full] = name .. equals .. tostring(text)
                end
            end
        end
        table.sort(order)
        local lines = {}
        for _, full in ipairs(order) do lines[#lines + 1] = { full, byName[full] } end
        return lines
    end
end

-- The archive a script is looked for in first: the interface's own while its scripts are run.
local archive = ""
-- Each scene has globals of its own: what a scene's scripts set is gone when the scene is left, and a stream's
-- scene does not see another's. (The scripts count on it: they make their helpers "if there is none yet", and a
-- helper left over from an earlier scene would belong to records that no longer exist.) What the engine and the
-- start-up scripts set is seen by all.
local sceneGlobals = nil  -- those of the scene being worked or filled; none while the start-up scripts run
-- (A script that is being run is not started again from inside itself: two of a later game's helper scripts
-- each include the other.)
local including = {}

