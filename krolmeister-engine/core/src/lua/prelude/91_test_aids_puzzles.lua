-- Part of the Krolmeister Project (2019-2026).
-- ── test aids: the general puzzle test ────────────────────────────────────
-- The scripts' puzzles found in the package, watched as their makers make them, played through the game's own input
-- by what each kind's script checks, and judged solved as the game reports it. Driven by tools/puzzle_check.py. The
-- parts: this one (finding, watching, the stores, playing helpers), _kinds (the solvers of kinds, by maker and by
-- table shape), _search (the general solver by search) and _play (reaching, judging and playing a puzzle).
PuzzleAid = PuzzleAid or { solvers = {}, wins = {}, made = {} }
;(function()
local A = PuzzleAid
A.wins = A.wins or {}
A.shapes, A.noShape = {}, {}
-- (The engine's own lists and views, as they stand at each call.)
-- The places that take a click: the engine's list, and the hotspots of the games that hit-test them in their own
-- work (active, not done, in a stream not held), each where its transform puts it.
A.engineClickables = clickables or A.engineClickables or A.clickables
if A.engineClickables then
    local engineList = A.engineClickables
    A.clickables = function(withSpent)
        local list = engineList(withSpent)
        local have = {}
        for _, c in ipairs(list) do have[c.r] = true end
        local v = A.sceneView and A.sceneView() or { x = 0, y = 0, s = 1 }
        for k, st in ipairs(A.streamList and A.streamList() or {}) do
            if not (st.paused or st.held) then
                for i, rec in ipairs(st.records or {}) do
                    local r = A.backing(rec)
                    local o = type(r) == "table" and r.onScreen
                    if o and not have[r] and r.krolActive and not r.done and (r.kind == "NavLogic" or r.kind == "Hotspot")
                       and type(o.right) == "number" and o.right > o.left and o.bottom > o.top then
                        have[r] = true
                        -- (A place that is a shape of a picture: a point of the shape, found once, stands for it.)
                        if type(r.ref) == "string" and r.ref ~= "" and A.onPlace then
                            if r.aidAt == nil then
                                r.aidAt = false
                                local sumX, sumY, n, any = 0, 0, 0, nil
                                for py = o.top, o.bottom - 1, 4 do
                                    for px = o.left, o.right - 1, 4 do
                                        if A.onPlace(r, px, py) then sumX, sumY, n, any = sumX + px, sumY + py, n + 1, any or { px, py } end
                                    end
                                end
                                if n > 0 then
                                    local mx, my = math.floor(sumX / n), math.floor(sumY / n)
                                    if not A.onPlace(r, mx, my) then mx, my = any[1], any[2] end
                                    r.aidAt = Rect:New(mx - 2, my - 2, mx + 2, my + 2)
                                end
                            end
                            if r.aidAt then o = r.aidAt end
                        end
                        local x, y = (o.left + o.right) / 2, (o.top + o.bottom) / 2
                        local ok, q = pcall(KrolBoot.transformPoint, r.transform, x, y, 0, true)
                        if ok and q then x, y = q.x, q.y end
                        local z = 0
                        pcall(function() z = KrolBoot.ownDepth(r) + KrolBoot.streamShare(k) end)
                        list[#list + 1] = { rec = rec, r = r, x = math.floor(x), y = math.floor(y), stream = k, z = z, made = k * 1e5 + i,
                                            sx = math.floor(v.x + x * v.s), sy = math.floor(v.y + y * v.s),
                                            wide = o.right - o.left, tall = o.bottom - o.top }
                    end
                end
            end
        end
        -- (Nearest first; of things equally near, the last made first, as a click would find them.)
        local function nearer(a, b)
            if (a.z or 0) ~= (b.z or 0) then return (a.z or 0) > (b.z or 0) end
            return (a.made or 0) > (b.made or 0)
        end
        for i = 2, #list do
            local v, j = list[i], i - 1
            while j >= 1 and nearer(v, list[j]) do list[j + 1] = list[j] j = j - 1 end
            list[j + 1] = v
        end
        return list
    end
end
if krol_debug_env then A.env = krol_debug_env end
local function view() return A.sceneView and A.sceneView() or { x = 0, y = 0, s = 1 } end
if sceneView then A.sceneView = function() return sceneView end end
if streams then A.streamList = function() return streams end end
if mainStream then A.globals = function() return sceneGlobals end end
if onPlace then A.onPlace = onPlace end
if panels then A.panelList = function() return panels end end
if widgetRect then A.widgetRect = widgetRect end
if panelView then A.panelView = panelView end

-- ── finding the puzzles ──
-- (The words of a compiled script that look like names: its constants, read from the script's bytes.)
local function scriptWords(name)
    local ok, code = pcall(krol.data, name)
    if not ok or type(code) ~= "string" or code:sub(1, 4) ~= "\27Lua" then return nil end
    local words = {}
    for w in code:gmatch("[%a_][%w_]+") do words[w] = true end
    return words
end

-- (Every script of the package's main archive, then the loose script files.)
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

local function sorted(list)
    for i = 2, #list do
        local v, j = list[i], i - 1
        while j >= 1 and list[j] > v do list[j + 1] = list[j] j = j - 1 end
        list[j + 1] = v
    end
    return list
end

-- A puzzle is a script that includes another script of the package and calls a maker ("Make...") that script holds,
-- keeping what it makes as its puzzle (the script names "puzzle", or the maker is named for a puzzle). Where a script
-- includes several such scripts, the kind is the one the fewest scripts include (the puzzle's own script, not a library
-- of the game's). A script that is itself the kind of another puzzle is not one. One line per puzzle:
-- "SCRIPT<tab>KIND<tab>MAKER", parted by the unit separator.
local LIBRARY = 8
function A.scanByInclude()
    local scripts = allScripts()
    local words, upper, byUp = {}, {}, {}
    for _, n in ipairs(scripts) do
        words[n] = scriptWords(n)
        byUp[string.upper(n)] = n
        if words[n] then
            local u = {}
            for x in pairs(words[n]) do u[string.upper(x)] = true end
            upper[n] = u
        end
    end
    local makers, users = {}, {}
    for _, n in ipairs(scripts) do
        if words[n] then
            local list = {}
            for w in pairs(words[n]) do if w:match("^Make%u") and not w:match("_SC$") then list[#list + 1] = w end end
            makers[n] = list
            for x in pairs(upper[n]) do
                local p = byUp[x]
                if p and p ~= n then users[p] = (users[p] or 0) + 1 end
            end
        end
    end
    -- (A maker is a puzzle's when it is named for a puzzle, or for its own script where that script is not one
    -- that many scripts include, as the game's libraries are.)
    local function puzzleMaker(p, m, n)
        if m:find("Puz", 1, true) then return true end
        local stem = string.upper(p):gsub("_SC$", ""):gsub("PUZZLE$", ""):gsub("PUZ$", ""):gsub("[^%u]", "")
        local own = string.upper(m):sub(5):gsub("[^%u]", "")
        local named = string.upper(p):find("PUZ", 1, true)
        return (named or n <= LIBRARY) and #stem >= 3 and (own:find(stem, 1, true) or stem:find(own, 1, true)) and true or false
    end
    local rows, isKind = {}, {}
    for _, s in ipairs(scripts) do
        local w, u = words[s], upper[s]
        if w then
            local best, bestMaker, bestUsers = nil, nil, nil
            for x in pairs(u) do
                local p = byUp[x]
                if p and p ~= s and makers[p] then
                    for _, m in ipairs(makers[p]) do
                        if w[m] and (m:find("Puz", 1, true) or w.puzzle and puzzleMaker(p, m, users[p] or 0)) then
                            local n = users[p] or 0
                            if best == nil or n < bestUsers or (n == bestUsers and m:find("Puz", 1, true) and not bestMaker:find("Puz", 1, true)) then
                                best, bestMaker, bestUsers = p, m, n
                            end
                        end
                    end
                end
            end
            if best then
                rows[#rows + 1] = { s, best, bestMaker }
                isKind[best] = true
            end
        end
    end
    local out = {}
    for _, r in ipairs(rows) do
        if not isKind[r[1]] then out[#out + 1] = r[1] .. "\t" .. r[2] .. "\t" .. r[3] end
    end
    return table.concat(sorted(out), "\31")
end

-- ── watching the makers ──
-- Each script included in a scene has its makers ("Make..." functions it leaves among the scene's globals) watched:
-- what each is given and what it gives back is kept in PuzzleAid.made, in the order made. The scripts run as ever.
local function watchMakers(env)
    if type(env) ~= "table" then return end
    for k, v in pairs(env) do
        if type(k) == "string" and type(v) == "function" and k:match("^Make%u") and not A.watched[v] then
            local inner = v
            local outer = function(...)
                local got = { inner(...) }
                local entry = { maker = k, input = (...), made = got[1], scene = Scene and Scene.name }
                A.made[#A.made + 1] = entry
                return unpack(got)
            end
            A.watched[outer] = true
            rawset(env, k, outer)
        end
    end
end

function krol_puzzle_watch()
    A.watched = A.watched or setmetatable({}, { __mode = "k" })
    if not A.rawInclude then
        A.rawInclude = Scene.Include
        Scene.Include = function(self, name, ...)
            -- (The include goes where the asking script's own call would put it, not where this wrapper lives.)
            KrolBoot.includeCallerEnv = getfenv(2)
            local r = { A.rawInclude(self, name, ...) }
            if A.globals then watchMakers(A.globals()) end
            if A.streamList then for _, st in ipairs(A.streamList()) do watchMakers(st.globals) end end
            return unpack(r)
        end
    end
    return "watching"
end

-- ── the game's state ──
local function backing(x)
    if type(x) == "userdata" then
        local ok, b = pcall(krol.backing, x)
        if ok and type(b) == "table" then return b end
    end
    return x
end
A.backing = backing

local function field(x, name)
    local b = backing(x)
    if type(b) == "table" then return b[name] end
    return nil
end
A.field = field

-- The puzzle being played: the last thing made by the maker named, in this scene.
-- (One made in the puzzle's own scene first: a scene the puzzle goes on to may make another of its kind.)
local function current()
    local any
    for i = #A.made, 1, -1 do
        local e = A.made[i]
        if e.maker == A.maker then
            if not A.scene or string.upper(tostring(e.scene)) == string.upper(A.scene) then return e end
            any = any or e
        end
    end
    return any
end
A.current = current

-- ── playing ──
-- A solver is a function run as a coroutine with the puzzle (`made`: maker, input, made); it hands back each action
-- with A.press(record), A.click(x, y) (the scene's figures), A.key(code), A.type(text) or A.wait(ms), and returns
-- nothing when it has played its answer, or "stuck: why".
function A.press(rec, why)
    local b = backing(rec)
    if b == nil then coroutine.yield("stuck no record to press" .. (why and (" (" .. why .. ")") or "")) return end
    -- (A place not taking clicks yet, as while a line is spoken or its stream is held, is waited for a while.)
    for _ = 1, 40 do
        local list = A.clickables()
        for _, c in ipairs(list) do
            if c.r == b or c.rec == rec then
                local x, y = A.uncovered(list, c)
                coroutine.yield(string.format("click %d %d", x, y))
                return true
            end
        end
        if not b.krolActive or b.done then break end
        -- (A hotspot of the games that hit-test their hotspots in their own work is not on the list; it takes the
        -- click at once where it is active.)
        if (b.kind == "NavLogic" or b.kind == "Hotspot") and b.onScreen then break end
        coroutine.yield("wait 250")
    end
    if A.streamList then
        for _, st in ipairs(A.streamList()) do
            if st.held and b.krolActive then
                coroutine.yield("stuck the puzzle's stream " .. tostring(st.name) .. " is held by another the test does not end")
                return
            end
        end
    end
    -- (Not among the places that take a click now: a point of it, as the engine tests a point on a place (a place that
    -- is a shape of a picture: a point of that shape, the middle of it where that is on it); else its own rectangle's
    -- middle, on the screen.)
    local o = b.onScreen
    if A.onPlace and type(b.ref) == "string" and b.ref ~= "" then
        local x0, y0, x1, y1 = 0, 0, krol.screen_width or 1024, krol.screen_height or 768
        if o and o.right and o.right > o.left then x0, y0, x1, y1 = o.left, o.top, o.right, o.bottom end
        local sx, sy, n, any = 0, 0, 0, nil
        for py = y0, y1 - 1, 4 do
            for px = x0, x1 - 1, 4 do
                if A.onPlace(b, px, py) then sx, sy, n, any = sx + px, sy + py, n + 1, any or { px, py } end
            end
        end
        if n > 0 then
            local mx, my = math.floor(sx / n), math.floor(sy / n)
            if not A.onPlace(b, mx, my) then mx, my = any[1], any[2] end
            local v = view()
            coroutine.yield(string.format("click %d %d", v.x + mx * v.s, v.y + my * v.s))
            return false
        end
    end
    if o and o.right then
        local x, y = A.toScreen(rec, (o.left + o.right) / 2, (o.top + o.bottom) / 2)
        coroutine.yield(string.format("click %d %d", x, y))
        return false
    end
    coroutine.yield("stuck record not clickable" .. (why and (" (" .. why .. ")") or ""))
end
-- (A point in a record's own figures carried to the scene's by the record's transform (its own and those of what it
-- is attached to), then to the screen by the scene's view.)
function A.toScreen(rec, x, y)
    local m
    pcall(function() m = rec.transform end)
    if m == nil then pcall(function() m = backing(rec).transform end) end
    local sx, sy = x, y
    if m ~= nil and KrolBoot and KrolBoot.transformPoint then
        local ok, v = pcall(KrolBoot.transformPoint, m, x, y, 0, true)
        if ok and v then sx, sy = v.x, v.y end
    end
    local v = view()
    return math.floor(v.x + sx * v.s + 0.5), math.floor(v.y + sy * v.s + 0.5)
end
-- (A point of a place that takes clicks where no nearer place lies over it, on the screen: its middle if that is
-- clear, else the first clear point of a grid over it.)
function A.uncovered(list, t)
    local function inside(c, x, y)
        -- (A place that is a shape of a picture lies over the point only where its shape does.)
        if type(c.r.ref) == "string" and c.r.ref ~= "" and A.onPlace then
            local ok, on = pcall(A.onPlace, c.r, math.floor(x), math.floor(y))
            if ok then return on and true or false end
        end
        return x >= c.x - c.wide / 2 and x < c.x + c.wide / 2 and y >= c.y - c.tall / 2 and y < c.y + c.tall / 2
    end
    local function clear(x, y)
        for _, c in ipairs(list) do
            if c == t then return true end
            if c.stream == t.stream and inside(c, x, y) then return false end
        end
        return true
    end
    local v = view()
    if clear(t.x, t.y) then return t.sx, t.sy end
    for i = 1, 5 do
        for j = 1, 5 do
            local x = t.x - t.wide / 2 + t.wide * (j - 0.5) / 5
            local y = t.y - t.tall / 2 + t.tall * (i - 0.5) / 5
            if clear(x, y) then return math.floor(v.x + x * v.s), math.floor(v.y + y * v.s) end
        end
    end
    return t.sx, t.sy
end
function A.click(x, y)
    local v = view()
    coroutine.yield(string.format("click %d %d", v.x + x * v.s, v.y + y * v.s))
end
-- (Whether two rectangles are the same place.)
local function sameRect(a, b)
    if a == b then return true end
    if type(a) ~= "table" and type(a) ~= "userdata" or type(b) ~= "table" and type(b) ~= "userdata" then return false end
    local ok, same = pcall(function() return a.left == b.left and a.top == b.top and a.right == b.right and a.bottom == b.bottom end)
    return ok and same and a.left ~= nil
end
A.sameRect = sameRect

-- The place that takes a click whose rectangle is the one given (a part the script made with that rectangle) is
-- clicked; failing that, the rectangle's middle.
function A.pressRect(rect, why)
    for _, c in ipairs(A.clickables()) do
        if sameRect(c.r.onScreen, rect) then
            coroutine.yield(string.format("click %d %d", c.sx, c.sy))
            return true
        end
    end
    if type(rect) == "table" or type(rect) == "userdata" then
        local ok, l, t, r, b = pcall(function() return rect.left, rect.top, rect.right, rect.bottom end)
        if ok and l then
            A.click((l + r) / 2, (t + b) / 2)
            return false
        end
    end
    coroutine.yield("stuck no place for " .. tostring(why))
end

-- (An item taken in hand, as the inventory gives it: the item whose pointer is `cursor`.)
function A.hold(cursor)
    for name, item in pairs(Inventory or {}) do
        if type(item) == "table" and Cursor[name] == cursor then
            pcall(Player.AddInventoryItem, Player, item, true)
            if Cursor.currentInv ~= cursor then pcall(function() Cursor.currentInv = cursor end) end
            return
        end
    end
    pcall(function() Cursor.currentInv = cursor end)
end
function A.key(code) coroutine.yield("key " .. tostring(code)) end
-- (Text typed; a new line is Enter, a backspace the key that rubs out, as the driver's "type" gives them.)
function A.type(text) coroutine.yield("type " .. (text:gsub("\n", "_"):gsub("\b", "~"))) end
function A.wait(ms) coroutine.yield("wait " .. tostring(ms or 300)) end


-- (The state play brings before a puzzle, as far as its scripts ask for it: of the flags that the puzzle's scene and
-- the script of its kind read but never set themselves (the state the puzzle looks for and leaves to the rest of the
-- game), those whose name says they are something learned or come by on the way (got, saw, met, heard, read and the
-- like) are set; with `wide`, every one of them, other puzzles solved and the time of day among them. Those that say
-- they are for a slip or an extra (failed, lost, reset, a cheat, an egg) are left either way.)
local LEFT = { "fail", "lost", "lose", "reset", "debug", "cheat", "egg", "wrong", "over" }
local LEARNED = { Got = true, Saw = true, Met = true, Heard = true, Said = true, Took = true, Photographed = true, Read = true,
                  Talked = true, Found = true, Know = true, Knows = true, Learned = true, Has = true, Have = true, Asked = true,
                  Seen = true, Looked = true, Received = true, Gave = true, Given = true }
function A.learned(scene, kind, wide)
    local reads, sets = {}, {}
    for _, name in ipairs({ scene, kind }) do
        if name then
            local r, w = A.scriptFlags(name)
            for f in pairs(r) do reads[f] = true end
            for f in pairs(w) do sets[f] = true end
        end
    end
    local out = {}
    for f in pairs(reads) do
        local low, left = string.lower(f), sets[f] or (A.storeOf and (A.storeOf[f] == "VarTable" or A.storeOf[f] == "StrTable"))
        for _, word in ipairs(LEFT) do if low:find(word, 1, true) then left = true end end
        if not wide then
            local heads = 0
            for head in f:gmatch("(%a+)_") do if LEARNED[head] then heads = heads + 1 end end
            if heads == 0 then left = true end
        end
        if not left and not (type(Flags) == "table" and rawget(Flags, f) == true) then out[#out + 1] = f end
    end
    return sorted(out)
end

-- krol_puzzle_begin(scene, flags, maker, kind, wide): the puzzle's scene gone to, with the flags named and those its
-- scripts ask for (A.learned); the maker to watch for named. Gives the flags set.
function krol_puzzle_begin(scene, flags, maker, kind, wide)
    krol_puzzle_watch()
    -- (Each puzzle begins from the flags the game had when the first began: none left by the puzzles before it.)
    if type(Flags) == "table" then
        if not A.firstFlags then
            A.firstFlags = {}
            for k, v in pairs(Flags) do A.firstFlags[k] = v end
        else
            pcall(function()
                local extra = {}
                for k in pairs(Flags) do if A.firstFlags[k] == nil then extra[#extra + 1] = k end end
                for _, k in ipairs(extra) do Flags[k] = nil end
                for k, v in pairs(A.firstFlags) do Flags[k] = v end
            end)
        end
    end
    A.made, A.maker, A.play, A.before, A.scene, A.tried = {}, maker, nil, nil, scene, {}
    local set = A.learned(scene, kind, wide)
    if flags and flags ~= "" then set[#set + 1] = flags end
    krol_debug_scene(scene, table.concat(set, ","))
    return "going; set " .. (#set > 0 and table.concat(set, ",") or "nothing")
end

-- A scene that makes its puzzle only on a click (a level chosen, a start button): its places are tried in turn,
-- nearest first, leaving out the ways out of the scene (a place that goes to another scene, or has the pointer
-- for going back). "click X Y" for the next one not yet tried, or "none".
-- (A place tried that took the game to another scene: the puzzle's scene is gone to again, and the places tried are
-- known by where they are, so the next is tried there.)
function krol_puzzle_starter()
    A.tried = A.tried or {}
    if A.scene and Scene and string.upper(tostring(Scene.name)) ~= string.upper(A.scene) and not A.reentered then
        A.reentered = true
        krol_debug_scene(A.scene, "")
        return "wait 1500"
    end
    A.reentered = nil
    for _, c in ipairs(A.clickables()) do
        local r = c.r
        local cur = type(r.cursor) == "table" and r.cursor.name or r.cursor
        local way = r.scene ~= nil or (type(cur) == "string" and cur:lower():find("back", 1, true))
        local key = c.sx .. "," .. c.sy .. "," .. tostring(c.wide) .. "," .. tostring(c.tall)
        if not way and not A.tried[key] then
            A.tried[key] = true
            return string.format("click %d %d", c.sx, c.sy)
        end
    end
    return "none"
end

-- What the puzzle is now: "made KIND", or "none" when its maker has not run.
function krol_puzzle_found()
    local c = current()
    if not c then
        local seen = {}
        for _, e in ipairs(A.made) do seen[#seen + 1] = e.maker end
        return "none made: " .. table.concat(seen, ",")
    end
    return "made " .. c.maker
end

end)()
