-- Part of the Krolmeister Project (2019-2026).
-- ── the book of awards ────────────────────────────────────────────────────
-- The title's book of awards (game/awards.h; DD-037). Games 22 to 27 and the remastered game 1 keep their awards in the
-- script MetaAwardsData_SC, a table `metaAwardsData` of {award, flag, active}, and their MetaAwardsManager_SC gives an
-- award (sets its flag) on the frame its `active` first answers yes, the only place that asks it. So each `active` is
-- watched as the table is made: a yes also records the award, under the table's own `award` (the answer is passed on
-- unchanged; nothing else in the game changes).
KrolBoot.awardTests = setmetatable({}, { __mode = "k" })
function KrolBoot.watchAwards(env)
    local data = (env or _G).metaAwardsData
    if type(data) ~= "table" then return end
    for _, entry in pairs(data) do
        if type(entry) == "table" and type(entry.active) == "function" and not KrolBoot.awardTests[entry.active] then
            local test, id = entry.active, tostring(entry.award or entry.flag)
            local watched = function(...)
                local yes = test(...)
                if yes then krol.award(id, id) end
                return yes
            end
            KrolBoot.awardTests[watched] = true
            entry.active = watched
        end
    end
end
-- (Game 19 has no award table and no manager: its scripts set each award's flag where it is won, and its awards
-- screen (scene 6316, the same twelve on the credits' scene 6457) shows a mark for each award whose overlay's `active`
-- answers yes, nine of them flags, three a count or a puzzle's flag. So that screen's own tests are the awards: its
-- script is run once, apart, its records only noted (none made), and each test that has one is watched every frame
-- until it first answers yes, then recorded under the name of the flag or number it reads, the game's own.)
if krol.feature.awardsFromScreenTests then
    function KrolBoot.watchAwardScreen()
        local list = KrolBoot.awardScreenTests
        if list == nil then
            list, KrolBoot.awardScreenTests = {}, {}
            local found, reads = {}, {}
            local env = setmetatable({}, { __index = _G })
            env.AR = setmetatable({}, { __index = function()
                return function(_, config)
                    if type(config) == "table" then found[#found + 1] = config end
                    return config
                end
            end })
            env.Flags = setmetatable({}, { __index = function(_, k) reads[#reads + 1] = tostring(k); return false end })
            env.VarTable = setmetatable({}, { __index = function(_, k) reads[#reads + 1] = tostring(k); return 0 end })
            krol.include("s6316", "", env)
            for _, config in ipairs(found) do
                if type(config.active) == "function" then
                    for k = #reads, 1, -1 do reads[k] = nil end
                    pcall(config.active)
                    if reads[1] then list[#list + 1] = { id = reads[1], test = config.active } end
                end
            end
            env.AR, env.Flags, env.VarTable = nil, nil, nil
            KrolBoot.awardScreenTests = list
        end
        for i = #list, 1, -1 do
            local ok, yes = pcall(list[i].test)
            if ok and yes then
                krol.award(list[i].id, list[i].id)
                table.remove(list, i)
            end
        end
    end
end
function Scene:Include(name)
    local key = string.lower(tostring(name))
    -- (Games 22 to 25 and 01R: a script is included at most once in a scene, its name noted before it runs and never
    -- forgotten while the scene lasts.)
    if krol.feature.includeOncePerScene and sceneGlobals then
        local done = rawget(sceneGlobals, "__krolIncluded")
        if not done then
            done = {}
            rawset(sceneGlobals, "__krolIncluded", done)
        end
        if done[key] then return end
        done[key] = true
        if not krol.include(name, archive, sceneGlobals) then krol.fallback("lua.scene.include_missing", tostring(name)) end
        if key == "metaawardsdata_sc" then KrolBoot.watchAwards(sceneGlobals) end
        return
    end
    -- (includeIntoCallersScene: the script goes into the scene of the script that asks for it, as an interface
    -- button's handler of the interface's own scene asks.)
    -- (KrolBoot.includeCallerEnv: the asking script's environment, when the call comes through a wrapper.)
    local into = sceneGlobals
    local callerEnv = KrolBoot.includeCallerEnv
    KrolBoot.includeCallerEnv = nil
    if krol.feature.includeIntoCallersScene then
        local env = callerEnv or getfenv(2)
        if type(env) == "table" then into = env end
    end
    if including[key] then return end
    including[key] = true
    if not krol.include(name, archive, into) then krol.fallback("lua.scene.include_missing", tostring(name)) end
    including[key] = nil
    if key == "metaawardsdata_sc" then KrolBoot.watchAwards(into) end
end

