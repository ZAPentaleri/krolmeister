-- Part of the Krolmeister Project (2019-2026).
-- ── test aids: the general puzzle test, reaching, judging and playing ─────
PuzzleAid = PuzzleAid or {}
;(function()
local A = PuzzleAid
local backing, field = A.backing, A.field

-- ── the game's stores of state ──
-- The tables the scripts keep the state of play in, by name: Flags, and Brain where the games keep one (games 27 to
-- 32). Each is looked for among the engine's globals, then the scene's.
local STORES = { "Flags", "Brain", "VarTable", "StrTable" }
function A.stores()
    local env = A.env and A.env() or nil
    local out = {}
    for _, name in ipairs(STORES) do
        local t = rawget(_G, name)
        if t == nil and type(env) == "table" then t = env[name] end
        if type(t) == "table" then out[#out + 1] = { name = name, t = t } end
    end
    return out
end
-- (What is set true in each store now, as "STORE.NAME" -> true. The brain's names are its elements': a writable or
-- kept one by its value, one worked out each time it is read only where its name says it marks a solve.)
local SOLVEDISH = { "SOLVED", "WON", "_WIN", "COMPLETE", "FINISH", "BEAT" }
function A.storeSet()
    local out = {}
    for _, s in ipairs(A.stores()) do
        if s.name == "Brain" and KrolBoot.brain and next(KrolBoot.brain.elements) then
            for key, el in pairs(KrolBoot.brain.elements) do
                local on = el.value == 1
                if not el.writable and not el.cached then
                    on = false
                    for _, w in ipairs(SOLVEDISH) do
                        if key:find(w, 1, true) then
                            local ok, v = pcall(function() return s.t[key] end)
                            on = ok and v == true
                            break
                        end
                    end
                end
                if on then out["Brain." .. key] = true end
            end
        else
            pcall(function() for k, v in pairs(s.t) do if v == true then out[s.name .. "." .. tostring(k)] = true end end end)
        end
    end
    return out
end
-- (A name of the brain made true for a puzzle's set-up: a writable or kept one given the value, one worked out each
-- time made to answer true until the next puzzle begins.)
A.brainForced = A.brainForced or {}
function A.brainSet(name)
    local el = KrolBoot.brain and KrolBoot.brain.elements[string.upper(name)]
    if not el then return false end
    if el.writable or el.cached then
        el.value = 1
    else
        A.brainForced[el] = A.brainForced[el] or el.f
        el.f = function() return true end
    end
    return true
end
function A.brainUnforce()
    for el, f in pairs(A.brainForced) do el.f = f end
    A.brainForced = {}
end

-- A compiled script (Lua 5.1's form) read for the globals it sets (SETGLOBAL) and, for each store, the names it reads
-- and sets (GETTABLE or SETTABLE on a register last loaded with the store's global, the key a constant), in its main
-- function and every function within it.
local KEEPS = { [7] = true, [8] = true, [9] = true, [22] = true, [23] = true, [24] = true, [25] = true, [26] = true, [30] = true, [34] = true, [35] = true }
local isStore = {}
for _, n in ipairs(STORES) do isStore[n] = true end
local chunks = {}
-- (A number constant of a compiled script: eight bytes, the double's, low byte first.)
function A.double(code, at)
    local b = { code:byte(at, at + 7) }
    local sign = b[8] >= 128 and -1 or 1
    local e = (b[8] % 128) * 16 + math.floor(b[7] / 16)
    local m = b[7] % 16
    for i = 6, 1, -1 do m = m * 256 + b[i] end
    if e == 0 then return sign * m * 2 ^ -1074 end
    if e == 2047 then return nil end
    return sign * (1 + m / 2 ^ 52) * 2 ^ (e - 1023)
end
function A.readChunk(code)
    if chunks[code] then return chunks[code] end
    local pos, intSize, sizeT, numSize = 13, code:byte(8), code:byte(9), code:byte(11)
    local function uint(n)
        local v = 0
        for i = n, 1, -1 do v = v * 256 + code:byte(pos + i - 1) end
        pos = pos + n
        return v
    end
    local function str()
        local n = uint(sizeT)
        local v = n > 0 and code:sub(pos, pos + n - 2) or nil
        pos = pos + n
        return v
    end
    local globals, reads, sets, values, compares, fields, methods = {}, {}, {}, {}, {}, {}, {}
    local function fn()
        str()
        uint(intSize) uint(intSize)
        pos = pos + 4
        local ins = {}
        for i = 1, uint(intSize) do ins[i] = uint(4) end
        local k = {}
        for i = 1, uint(intSize) do
            local t = code:byte(pos)
            pos = pos + 1
            if t == 1 then pos = pos + 1
            elseif t == 3 then
                if numSize == 8 then k[i - 1] = A.double(code, pos) end
                pos = pos + numSize
            elseif t == 4 then k[i - 1] = str() end
        end
        local reg, kreg, sreg, randomAt = {}, {}, {}, {}
        -- (An operand: a constant, or a register last loaded with one.)
        local function rk(n) if n >= 256 then return k[n - 256] end return kreg[n] end
        for _, x in ipairs(ins) do
            local op, a = x % 64, math.floor(x / 64) % 256
            local c, b = math.floor(x / 16384) % 512, math.floor(x / 8388608) % 512
            local bx = math.floor(x / 16384)
            if op == 5 then reg[a] = k[bx] kreg[a] = nil sreg[a] = nil
            elseif op == 1 then reg[a] = nil kreg[a] = k[bx] sreg[a] = nil
            elseif op == 23 or op == 24 or op == 25 then
                -- (A store's entry compared with a constant: the values the scripts look for in it.)
                local function side(n) if n < 256 then return sreg[n] end return nil end
                local entry, other = side(b), rk(c)
                if not entry then entry, other = side(c), rk(b) end
                if entry and (type(other) == "string" or type(other) == "number") then
                    compares[entry.key] = compares[entry.key] or { store = entry.store }
                    table.insert(compares[entry.key], other)
                end
            elseif op == 7 then
                if k[bx] then globals[k[bx]] = true end
            elseif op == 28 and randomAt[a] then
                -- (A number drawn at random between constants: the least it can be stands for it.)
                local least = kreg[a + 1]
                reg[a], kreg[a], sreg[a], randomAt[a] = nil, type(least) == "number" and least or nil, nil, nil
            elseif op == 6 then
                local key = rk(c)
                local from = reg[b]
                reg[a], kreg[a], sreg[a] = nil, nil, nil
                randomAt[a] = key == "random" or nil
                if isStore[from] and type(key) == "string" then
                    reads[key] = from
                    sreg[a] = { store = from, key = key }
                end
            elseif op == 11 then
                local key = rk(c)
                if type(key) == "string" then methods[key] = true end
                reg[a], kreg[a], sreg[a] = nil, nil, nil
                if a + 1 < 256 then reg[a + 1], kreg[a + 1], sreg[a + 1] = nil, nil, nil end
            elseif op == 9 then
                local key = rk(b)
                if type(key) == "string" then fields[key] = true end
                if isStore[reg[a]] and type(key) == "string" then
                    sets[key] = reg[a]
                    local v = rk(c)
                    if type(v) == "number" then
                        values[key] = values[key] or {}
                        table.insert(values[key], v)
                    end
                end
            elseif not KEEPS[op] then reg[a], kreg[a], sreg[a] = nil, nil, nil end
        end
        for _ = 1, uint(intSize) do fn() end
        for _ = 1, uint(intSize) do uint(intSize) end
        for _ = 1, uint(intSize) do str() uint(intSize) uint(intSize) end
        for _ = 1, uint(intSize) do str() end
    end
    local ok = code:byte(5) == 0x51 and pcall(fn)
    local got = ok and { globals = globals, reads = reads, sets = sets, values = values, compares = compares, fields = fields,
                         methods = methods }
                or { globals = {}, reads = {}, sets = {}, values = {}, compares = {}, fields = {}, methods = {} }
    chunks[code] = got
    return got
end
-- (The names a script reads and sets in the stores, each name to its store's.)
A.storeOf = A.storeOf or {}
function A.scriptFlags(name)
    local ok, code = pcall(krol.data, name)
    if not ok or type(code) ~= "string" or code:sub(1, 4) ~= "\27Lua" then return {}, {} end
    local got = A.readChunk(code)
    local reads, sets = {}, {}
    for f, store in pairs(got.reads) do reads[f] = true A.storeOf[f] = store end
    for f, store in pairs(got.sets) do sets[f] = true A.storeOf[f] = store end
    return reads, sets
end

-- (The numbers the game's scripts set each entry of the variable table to, from every script: the counts a route
-- brings, a level among them.)
function A.counts()
    if A.countValues then return A.countValues end
    local out = {}
    local names = {}
    local ok, list = pcall(krol.archive_names, "ciftree", 3)
    if ok and type(list) == "table" then for _, n in ipairs(list) do names[#names + 1] = n end end
    local ok2, loose = pcall(krol.archive_names)
    if ok2 and type(loose) == "table" then
        for _, f in ipairs(loose) do local stem = f:match("^(.*)%.[Cc][Ii][Ff]$") if stem then names[#names + 1] = stem end end
    end
    for _, n in ipairs(names) do
        local okd, code = pcall(krol.data, n)
        if okd and type(code) == "string" and code:sub(1, 4) == "\27Lua" then
            local got = A.readChunk(code)
            for key, vs in pairs(got.values or {}) do
                if got.sets[key] == "VarTable" then
                    out[key] = out[key] or {}
                    for _, v in ipairs(vs) do table.insert(out[key], v) end
                end
            end
        end
    end
    A.countValues = out
    return out
end
-- (An entry of the variable table that the puzzle's scripts read but never set, still 0 or unset as the game began:
-- given the least of the whole numbers above 0 the game's scripts set it to, as a route would bring it.)
function A.setCounts(scene, kind)
    if type(VarTable) ~= "table" then return end
    local reads, sets = {}, {}
    for _, name in ipairs({ scene, kind }) do
        if name then
            local r, w = A.scriptFlags(name)
            for f in pairs(r) do if A.storeOf[f] == "VarTable" then reads[f] = true end end
            for f in pairs(w) do sets[f] = true end
        end
    end
    -- (An entry of the variable or text table that the puzzle's scripts compare with a constant, holding none of the
    -- constants it is compared with: given the first, as the route that the condition looks for would leave it.)
    for _, name in ipairs({ scene, kind }) do
        local ok, code = pcall(krol.data, name or "")
        if ok and type(code) == "string" and code:sub(1, 4) == "\27Lua" then
            for key, list in pairs(A.readChunk(code).compares or {}) do
                local store = rawget(_G, list.store) or (A.env and A.env() or {})[list.store]
                if (list.store == "VarTable" or list.store == "StrTable") and type(store) == "table" and not sets[key] then
                    local okv, now = pcall(function() return store[key] end)
                    local held = false
                    for _, v in ipairs(list) do if okv and now == v then held = true end end
                    local first = list[1]
                    if not held and ((list.store == "VarTable" and type(first) == "number") or (list.store == "StrTable" and type(first) == "string")) then
                        pcall(function() store[key] = first end)
                    end
                end
            end
        end
    end
    -- (An entry the puzzle's scripts only step on from what it holds (a level counted up) is given its first value
    -- too; one they set to a number of their own is left to them.)
    local setsNumber = {}
    for _, name in ipairs({ scene, kind }) do
        local ok, code = pcall(krol.data, name or "")
        if ok and type(code) == "string" and code:byte(1) == 27 then
            for key in pairs(A.readChunk(code).values or {}) do setsNumber[key] = true end
        end
    end
    local all = nil
    for f in pairs(reads) do
        local ok, v = pcall(function() return VarTable[f] end)
        if not setsNumber[f] and ok and (v == nil or v == 0) then
            all = all or A.counts()
            local least
            for _, x in ipairs(all[f] or {}) do
                if x > 0 and x == math.floor(x) and (least == nil or x < least) then least = x end
            end
            if least then pcall(function() VarTable[f] = least end) end
        end
    end
    -- (And the entries the scene's table names by text, read through a name it holds: given the same.)
    local okc, code = pcall(krol.data, scene or "")
    if okc and type(code) == "string" then
        all = all or A.counts()
        local done = {}
        for w in code:gmatch("[%a_][%w_]+") do
            if all[w] and not done[w] and not setsNumber[w] and not reads[w] then
                done[w] = true
                local ok, v = pcall(function() return VarTable[w] end)
                if ok and (v == nil or v == 0) then
                    local least
                    for _, x in ipairs(all[w]) do
                        if x > 0 and x == math.floor(x) and (least == nil or x < least) then least = x end
                    end
                    if least then pcall(function() VarTable[w] = least end) end
                end
            end
        end
    end
end
-- (Each puzzle begins from the stores as they were when the first began; the names its scripts ask for set in their
-- own store.)
local beginStores = krol_puzzle_begin
function krol_puzzle_begin(scene, flags, maker, kind, wide)
    A.brainUnforce()
    if KrolBoot.brain and next(KrolBoot.brain.elements) then
        if not A.firstBrain then
            A.firstBrain = {}
            for key, el in pairs(KrolBoot.brain.elements) do A.firstBrain[key] = el.value end
        else
            for key, el in pairs(KrolBoot.brain.elements) do if A.firstBrain[key] ~= nil then el.value = A.firstBrain[key] end end
        end
    end
    for _, s in ipairs(A.stores()) do
        if s.name ~= "Flags" and s.name ~= "Brain" then
            A.firstStores = A.firstStores or {}
            local first = A.firstStores[s.name]
            if not first then
                first = {}
                for k, v in pairs(s.t) do first[k] = v end
                A.firstStores[s.name] = first
            else
                local extra = {}
                for k in pairs(s.t) do if first[k] == nil then extra[#extra + 1] = k end end
                for _, k in ipairs(extra) do s.t[k] = nil end
                for k, v in pairs(first) do s.t[k] = v end
            end
        end
    end
    A.setCounts(scene, kind)
    local said = beginStores(scene, flags, maker, kind, wide)
    for _, s in ipairs(A.stores()) do
        if s.name ~= "Flags" then
            for name in string.gmatch(said:match("set (.*)$") or "", "[^,]+") do
                if A.storeOf[name] == s.name then
                    if s.name == "Brain" then A.brainSet(name) else s.t[name] = true end
                    if type(Flags) == "table" then rawset(Flags, name, nil) end
                end
            end
        end
    end
    return said
end

-- Whether the game reports the puzzle solved: a name set true in a store since the answer began that says so (solved,
-- won, complete, finished), or the puzzle's own record of it (won, solved, isSolved, puzzleSolved, its state "won" or
-- "solved"; and for the kinds that mark it so, see A.wins). "solved HOW" or "unsolved".
local SOLVED_WORDS = { "solved", "won", "_win", "complete", "finish", "beat" }
-- (The names the puzzle's own table gives for the flags it reports with: a field naming a flag whose name says it is
-- the one set on a solve or a find (solvedFlag, winFlag, gotFlag and the like), not a try or a slip.)
local REPORTS = { "solve", "won", "win", "got", "found", "done", "complete", "finish", "open", "unlock" }
local NOT_REPORTS = { "tried", "try", "fail", "wrong", "lose", "lost", "reset", "first", "hint" }
function A.reportFlags(c)
    local out = {}
    local t = c and backing(c.input)
    if type(t) ~= "table" then return out end
    for k, v in next, t do
        if type(k) == "string" and type(v) == "string" and k:lower():find("flag", 1, true) then
            local low, yes = k:lower(), false
            for _, w in ipairs(REPORTS) do if low:find(w, 1, true) then yes = true end end
            for _, w in ipairs(NOT_REPORTS) do if low:find(w, 1, true) then yes = false end end
            if yes then out[#out + 1] = { key = k, name = v } end
        end
    end
    return out
end
-- (And the scenes it names for going on: a field naming a scene whose name says it is the one gone to on a solve
-- (nextScene, winScene and the like), not on a slip (a death or fail scene) or a way back.)
local ON = { "next", "win", "won", "solve", "success", "done", "complete", "finish", "open" }
local NOT_ON = { "death", "dead", "fail", "lose", "lost", "wrong", "back", "exit", "prev", "cancel", "quit" }
function A.reportScenes(c)
    local out = {}
    local t = c and backing(c.input)
    if type(t) ~= "table" then return out end
    for k, v in next, t do
        if type(k) == "string" and type(v) == "string" and k:lower():find("scene", 1, true) then
            local low, yes = k:lower(), false
            for _, w in ipairs(ON) do if low:find(w, 1, true) then yes = true end end
            for _, w in ipairs(NOT_ON) do if low:find(w, 1, true) then yes = false end end
            if yes and v:upper() ~= tostring(A.scene):upper() then out[#out + 1] = { key = k, name = v } end
        end
    end
    return out
end
function krol_puzzle_judge()
    local now, said = A.storeSet(), {}
    for k in pairs(now) do
        if not (A.before or {})[k] then
            local low = string.lower(k)
            for _, w in ipairs(SOLVED_WORDS) do
                if low:find(w, 1, true) then said[#said + 1] = k break end
            end
        end
    end
    local note = A.searchNote and ("; " .. A.searchNote) or ""
    if #said > 0 then return "solved flag " .. table.concat(A.order(said), ",") .. note end
    if A.wentOn then return "solved went on to " .. A.wentOn .. " once the script's answer was given" .. note end
    local c = A.current()
    local here = string.upper(tostring(Scene and Scene.name or ""))
    for _, f in ipairs(A.reportScenes(c)) do
        if here == f.name:upper() then return "solved went on to " .. f.name .. " (the puzzle's " .. f.key .. ")" .. note end
    end
    for _, f in ipairs(A.reportFlags(c)) do
        for k in pairs(now) do
            if not (A.before or {})[k] and k:match("%.(.*)$"):upper() == f.name:upper() then
                return "solved flag " .. k .. " (the puzzle's " .. f.key .. ")" .. note
            end
        end
    end
    local kind = c and A.kindOf and A.kindOf(c)
    if kind and kind.won then
        local yes, how = kind.won(c)
        if yes then return "solved " .. how .. note end
    end
    local won = c and A.wins[c.maker]
    if won then
        local yes, how = won(c)
        if yes then return "solved " .. how .. note end
    end
    if c then
        local st = field(c.made, "state")
        if st == "won" or st == "solved" or st == "win" then return "solved puzzle.state " .. st .. note end
        for _, f in ipairs({ "won", "win", "solved", "isSolved", "puzzleSolved", "Won", "Solved" }) do
            if field(c.made, f) == true then return "solved puzzle." .. f .. note end
        end
        if field(c.made, "done") == true and not A.doneBefore then return "solved puzzle done" .. note end
        if field(c.input, "done") == true and not A.inputDoneBefore then return "solved puzzle done (its table)" .. note end
    end
    -- (A puzzle its maker gave no table for, played by its scene's own actors: one of the scene's that has gone to a
    -- state of being won.)
    if c and (c.made == nil or c.made == c.input or c.whole) and A.globals and string.upper(tostring(Scene and Scene.name or "")) == string.upper(tostring(A.scene)) then
        for name, v in pairs(A.globals() or {}) do
            if type(v) == "table" then
                local ok, st = pcall(function() return v.state end)
                if ok and (st == "won" or st == "solved" or st == "win") then return "solved " .. tostring(name) .. ".state " .. st .. note end
            end
        end
    end
    local fresh = {}
    for k in pairs(now) do if not (A.before or {})[k] then fresh[#fresh + 1] = k end end
    return "unsolved; set since: " .. (#fresh > 0 and table.concat(A.order(fresh), ",") or "none")
end
-- ── holding the rest of the game still ──
-- While a puzzle is tried, every stream but the puzzle's own and the interface's is held, so that no clock of the
-- game's (a dive's air, a countdown of another stream) moves the scene on by itself.
-- (The puzzle's stream: the one whose records hold the puzzle, or one of the records it holds; else the main one.)
function A.streamOf(made)
    local b = backing(made)
    if type(b) ~= "table" then return nil end
    local parts = { [b] = true }
    for _, x in next, b do
        local xb = backing(x)
        if type(xb) == "table" then
            parts[xb] = true
            for _, y in next, xb do if type(y) == "userdata" or type(y) == "table" then parts[backing(y)] = true end end
        end
    end
    local list = A.streamList and A.streamList() or {}
    for k, st in ipairs(list) do
        for _, rec in ipairs(st.records or {}) do
            if parts[backing(rec)] then return k, st end
        end
    end
    return 1, list[1]
end
function A.freeze(c)
    local k = A.streamOf(c.made)
    if not k then return "" end
    local held = {}
    for i, st in ipairs(A.streamList()) do
        if i ~= k and i ~= 1 and not st.paused and tostring(st.name) ~= "UIStream" then
            st.paused = true
            held[#held + 1] = tostring(st.name)
            A.pausedByAid = A.pausedByAid or {}
            A.pausedByAid[#A.pausedByAid + 1] = st
        end
    end
    A.frozen = k
    return table.concat(held, ",")
end
-- krol_puzzle_unfreeze(): the streams held still for the puzzle let run again, as play has them once the puzzle is
-- over (for the test of leaving it); their names.
function krol_puzzle_unfreeze()
    local names = {}
    for _, st in ipairs(A.pausedByAid or {}) do
        st.paused = false
        names[#names + 1] = tostring(st.name)
    end
    A.pausedByAid = nil
    return table.concat(names, ",")
end
local found = krol_puzzle_found
function krol_puzzle_found()
    local said = found()
    if said:sub(1, 4) == "made" and not A.frozen then
        local c = A.current()
        if c then A.freeze(c) end
    end
    return said
end
local begin = krol_puzzle_begin
function krol_puzzle_begin(...)
    A.frozen, A.kind, A.wentOn = nil, select(4, ...), nil
    return begin(...)
end

-- ── which way a puzzle is played ──
-- By search first; by a solver of its kind (the registry A.solvers, by maker, and A.shapes, by what the puzzle's table
-- holds) where the search finds no solve. A puzzle whose scripts report no solve is not played.
function krol_puzzle_covers(maker) return "yes" end
function krol_puzzle_step()
    if not A.play then
        local c = A.current()
        if not c then return "stuck the puzzle was not made" end
        local own = A.kindOf and A.kindOf(c)
        if not (own and own.won) and not A.reportsSolve(A.scene, A.kind) and #A.reportFlags(c) == 0 and #A.reportScenes(c) == 0 then
            return "uncovered its scripts report no solve: no flag set for it and no field that marks it won, solved or done"
        end
        A.doneBefore = field(c.made, "done") == true
        A.before = A.storeSet()
        A.inputDoneBefore = field(c.input, "done") == true
        A.searchNote = nil
        A.play = coroutine.create(function()
            local kind = A.kindOf and A.kindOf(c)
            local kindWhy
            if kind then
                A.searchNote = "by the solver of " .. kind.name
                -- (The scenes the puzzle's places lead back to, as it opens.)
                local back = {}
                for _, cl in ipairs(A.clickables()) do
                    if cl.r.scene ~= nil then back[string.upper(tostring(cl.r.scene))] = true end
                end
                -- (The kind's solver played step by step; a step that gives up ends it, and the search goes on.)
                local said
                local inner = coroutine.create(function() return kind.solve(c) end)
                while true do
                    local ok, step = coroutine.resume(inner)
                    if not ok then said = "solver error: " .. tostring(step) break end
                    if coroutine.status(inner) == "dead" then said = step break end
                    if type(step) == "string" and step:sub(1, 6) == "stuck " then said = step break end
                    coroutine.yield(step)
                end
                -- (A scene the puzzle's own script names, gone on to once the answer its script checks was given, and
                -- not one of its ways back: the game's report of the solve.)
                if said == nil then
                    A.until_(function() return string.upper(tostring(Scene.name)) ~= string.upper(tostring(A.scene)) end, 4000)
                    local now = string.upper(tostring(Scene.name))
                    if now ~= string.upper(tostring(A.scene)) and not back[now] then
                        local w = A.words(A.scene or "")
                        for name in pairs(w) do
                            if string.upper(name) == now then A.wentOn = Scene.name break end
                        end
                    end
                end
                if type(said) == "string" and said:sub(1, 9) == "uncovered" then return said end
                if said == nil then
                    -- (Played: judged once the game has had a moment; where it is not solved, the search goes on.)
                    A.until_(function() return krol_puzzle_judge():sub(1, 6) == "solved" end, 4000)
                    if krol_puzzle_judge():sub(1, 6) == "solved" then return nil end
                    said = "its answer was played and the game did not report it solved"
                end
                kindWhy = kind.name .. ": " .. tostring(said):gsub("^stuck ", "")
                A.searchNote = nil
            end
            local why = A.search(c)
            if why ~= nil and kindWhy then why = why .. " (the solver of " .. kindWhy .. ")" end
            if why == nil then return nil end
            local solve = A.solvers[c.maker]
            if not solve then
                for _, shape in ipairs(A.shapes) do
                    local ok, fits = pcall(shape.fits, c)
                    if ok and fits then solve = shape.solve break end
                end
            end
            if not solve then return why end
            A.searchNote = "by its kind's solver after: " .. why
            return solve(c)
        end)
    end
    if coroutine.status(A.play) == "dead" then return "played" end
    local ok, what = coroutine.resume(A.play)
    if not ok then return "stuck solver error: " .. tostring(what) end
    if coroutine.status(A.play) == "dead" then
        if type(what) == "string" then return what end
        return "played"
    end
    return what
end

-- ── whether the game reports a solve at all ──
-- The puzzle's scripts (its scene's and its kind's) are read for a way the game could report it solved: a flag set
-- whose name says so, a name the judge reads (won, win, solved, done and the like) among their words or set as a
-- field, or the puzzle's own Done called by its kind's script. A puzzle whose scripts have none has no solve to judge.
local MARKS = { "won", "win", "Won", "Win", "solved", "Solved", "isSolved", "puzzleSolved", "done", "complete", "Complete", "finished" }
local WORDS = { "won", "win", "Won", "Win", "solved", "Solved", "isSolved", "puzzleSolved", "Done", "done", "complete", "Complete", "finished" }
function A.reportsSolve(scene, kind)
    for i, name in ipairs({ scene, kind }) do
        -- (A name the judge reads among the script's words.)
        local w = A.words(name or "")
        for _, m in ipairs(WORDS) do if w[m] then return true end end
        local ok, code = pcall(krol.data, name or "")
        if ok and type(code) == "string" and code:byte(1) == 27 and code:sub(2, 4) == "Lua" then
            local got = A.readChunk(code)
            for _, m in ipairs(MARKS) do if got.fields[m] then return true end end
            if i == 2 and got.methods.Done then return true end
        end
        local _, sets = A.scriptFlags(name or "")
        for f in pairs(sets) do
            local low = f:lower()
            for _, s in ipairs({ "solved", "won", "_win", "complete", "finish", "beat" }) do
                if low:find(s, 1, true) then return true end
            end
        end
    end
    return false
end

-- ── a puzzle that is its whole scene ──
-- A scene whose maker has not run though the scene is there (its puzzle is the scene's own work, the included script
-- a helper of it, or the maker runs only as the scene is played): the scene itself is the puzzle, its globals the
-- puzzle's table. "made" or "none".
function krol_puzzle_whole_scene()
    local list = A.streamList and A.streamList() or {}
    local main = list[1]
    if not main or string.upper(tostring(main.scene)) ~= string.upper(tostring(A.scene)) or not main.globals then return "none" end
    A.made[#A.made + 1] = { maker = A.maker, input = {}, made = main.globals, scene = A.scene, whole = true }
    A.frozen = nil
    return "made " .. tostring(A.maker) .. " (the whole scene)"
end
local streamOf = A.streamOf
function A.streamOf(made)
    local c = A.current()
    if c and c.whole and c.made == made then return 1, A.streamList()[1] end
    return streamOf(made)
end

-- ── finding the puzzles: the scenes that call a maker their included scripts set ──
-- A puzzle is a scene (a script that makes its scene's summary) that includes another script of the package and
-- calls a maker ("Make...") that script sets, where the maker is named for a puzzle or the script works with a
-- "puzzle" of its own. Where a scene includes several such scripts, the kind is the one the fewest scripts include
-- (the puzzle's own script, not a library of the game's). One line per puzzle: "SCRIPT<tab>KIND<tab>MAKER", parted by
-- the unit separator.
local function allScripts()
    local names, seen = {}, {}
    local function add(n)
        local key = string.upper(n)
        if not seen[key] then seen[key] = true names[#names + 1] = n end
    end
    local found, list = pcall(krol.archive_names, "ciftree", 3)
    if found and type(list) == "table" then for _, n in ipairs(list) do add(n) end end
    local ok, loose = pcall(krol.archive_names)
    if ok and type(loose) == "table" then
        for _, f in ipairs(loose) do
            local stem = f:match("^(.*)%.[Cc][Ii][Ff]$")
            if stem then add(stem) end
        end
    end
    return names
end
function A.scanByMakersSet()
    local scripts = allScripts()
    local words, upper, byUp, makers, users = {}, {}, {}, {}, {}
    for _, n in ipairs(scripts) do
        local ok, code = pcall(krol.data, n)
        if ok and type(code) == "string" and code:sub(1, 4) == "\27Lua" then
            local w, u = {}, {}
            for x in code:gmatch("[%a_][%w_]+") do w[x] = true u[string.upper(x)] = true end
            words[n], upper[n] = w, u
            local list = {}
            for g in pairs(code:byte(5) == 0x51 and A.readChunk(code).globals or {}) do
                if g:match("^Make%u") then list[#list + 1] = g end
            end
            makers[n] = list
        end
        byUp[string.upper(n)] = n
    end
    for _, n in ipairs(scripts) do
        if upper[n] then
            for x in pairs(upper[n]) do
                local p = byUp[x]
                if p and p ~= n then users[p] = (users[p] or 0) + 1 end
            end
        end
    end
    A.scriptsByUpper, A.scriptUsers = byUp, users
    local out = {}
    for _, s in ipairs(scripts) do
        local w, u = words[s], upper[s]
        if w and w.Summary then
            local best, bestMaker, bestUsers
            for x in pairs(u) do
                local p = byUp[x]
                if p and p ~= s and makers[p] then
                    for _, m in ipairs(makers[p]) do
                        if w[m] and (m:find("Puz", 1, true) or words[p].puzzle) then
                            local n = users[p] or 0
                            if best == nil or n < bestUsers or (n == bestUsers and m:find("Puz", 1, true) and not bestMaker:find("Puz", 1, true)) then
                                best, bestMaker, bestUsers = p, m, n
                            end
                        end
                    end
                end
            end
            if best then out[#out + 1] = s .. "\t" .. best .. "\t" .. bestMaker end
        end
    end
    return out
end
-- Both readings together: the scenes found by either, leaving out a script that is the kind of another puzzle.
function krol_puzzle_scan()
    local rows, seen, kinds, list = {}, {}, {}, {}
    for row in string.gmatch(A.scanByInclude() or "", "[^\31]+") do list[#list + 1] = row end
    for _, row in ipairs(A.scanByMakersSet()) do list[#list + 1] = row end
    for _, row in ipairs(list) do
        local kind = row:match("^[^\t]*\t([^\t]*)")
        if kind then kinds[string.upper(kind)] = true end
    end
    for _, row in ipairs(list) do
        local key = string.upper(row:match("^([^\t]*)") or "")
        if key ~= "" and not seen[key] and not kinds[key] then
            seen[key] = true
            rows[#rows + 1] = row
        end
    end
    return table.concat(A.order(rows), "\31")
end

-- ── a quicker run ──
-- krol_puzzle_fast(): from now on the frames are worked but not drawn (the engine's drawing calls do nothing), which
-- makes a frame many times quicker; the state of play is the same. For the puzzle test's run only.
function krol_puzzle_fast()
    for _, name in ipairs({ "fill", "scene_begin", "scene_end", "movie_draw", "movie_draw_part", "image_draw", "image_draw_moved", "text_draw" }) do
        if type(krol[name]) == "function" then krol[name] = function() return 0, 0 end end
    end
    return "fast"
end
end)()
