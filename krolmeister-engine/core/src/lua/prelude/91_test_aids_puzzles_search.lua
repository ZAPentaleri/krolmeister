-- Part of the Krolmeister Project (2019-2026).
-- ── test aids: the general puzzle test, solving by search ─────────────────
-- A puzzle solved by searching what its own script lets the player do, with the script as the judge: the game's state
-- is kept (every table the scenes, the streams and the flags reach, and the values the scripts' own functions hold),
-- each thing the player could do is tried from a kept state, the game is run on until it is still, and the state
-- reached is kept in turn unless it is one already seen. The answers the puzzle's script holds (the numbers, words and
-- lists it compares with) are tried first. After the first state's actions have each been tried once, what each one
-- changes gives the puzzle's parts: parts with a control each are set to an answer of the script's (in the parts'
-- order, or placed by the numbers in their paths), switches over parts of two values are solved by elimination, and
-- parts chosen by one press and moved by a second are put in the answer's order. The search ends when the game reports
-- the puzzle solved (krol_puzzle_judge) or its budget is spent.
PuzzleAid = PuzzleAid or {}
;(function()
local A = PuzzleAid
local backing, field = A.backing, A.field

-- ── keeping and putting back the game's state ──
-- (Tables never kept: the engine's and Lua's own, and the test aid's.)
local function fixedTables()
    local out = setmetatable({}, { __mode = "k" })
    for _, t in ipairs({ _G, krol, string, table, math, os, debug, coroutine, io or {}, package or {}, A, Autotext or {} }) do
        if type(t) == "table" then out[t] = true end
    end
    return out
end

-- (Whether a function is the game's own, as against the engine's: only the game's hold state of a puzzle as values of
-- their own.)
local function scriptFunction(f)
    local info = debug.getinfo(f, "S")
    return info and info.what ~= "C" and info.source ~= "=prelude"
end
A.scriptFunction = scriptFunction
-- (Whether a function is of the puzzle's own scripts, its scene's or its kind's: only theirs hold the puzzle's state
-- as values of their own.)
local ownSources = setmetatable({}, { __mode = "k" })
-- (The puzzle's own scripts: its scene's, its kind's and those they include that few other scripts do, upper-cased.)
local SHARED = 40
function A.findOwnScripts()
    local own, byUp, users = {}, A.scriptsByUpper or {}, A.scriptUsers or {}
    local function add(name, depth)
        local up = string.upper(tostring(name or ""))
        if up == "" or own[up] then return end
        own[up] = true
        if depth >= 2 then return end
        local ok, code = pcall(krol.data, byUp[up] or name)
        if not ok or type(code) ~= "string" then return end
        for w in code:gmatch("[%a_][%w_]+") do
            local p = byUp[string.upper(w)]
            if p and (users[p] or 0) <= SHARED then add(p, depth + 1) end
        end
    end
    add(A.scene, 0)
    add(A.kind, 0)
    A.ownScripts = own
    -- (The names the puzzle's own scripts use: the puzzle's value keeps only fields so named, leaving out the
    -- engine's own bookkeeping of its records.)
    local named = {}
    for up in pairs(own) do
        local ok, code = pcall(krol.data, byUp[up] or up)
        if ok and type(code) == "string" then for w in code:gmatch("[%a_][%w_]*") do named[w] = true end end
    end
    A.ownWords = named
    ownSources = setmetatable({}, { __mode = "k" })
end
function A.ownFunction(f)
    local yes = ownSources[f]
    if yes ~= nil then return yes end
    local info = debug.getinfo(f, "S")
    local src = info and info.what ~= "C" and string.upper(info.source or "") or ""
    yes = false
    local file = src:match("([^/\\]+)%.LUA$") or src
    for name in pairs(A.ownScripts or {}) do
        if file == name or file:gsub("_SC$", "") == name:gsub("_SC$", "") then yes = true break end
    end
    ownSources[f] = yes
    return yes
end

-- A kept state: each table reached, with a copy of its fields and its metatable; each value a game function holds.
-- Reached from the streams (their records and the scenes' globals), the flags, the scene and the player's tables.
local LIMIT = 400000
function A.keep(extra, onlyThese)
    local fixed = A.fixed or fixedTables()
    A.fixed = fixed
    local tables, ups, seen, count = {}, {}, {}, 0
    local stack = {}
    local function push(v)
        local t = type(v)
        if t == "userdata" then v = backing(v) t = type(v) end
        if (t == "table" or t == "function") and not seen[v] and not fixed[v] then
            seen[v] = true
            stack[#stack + 1] = v
        end
    end
    local own = A.current and A.current()
    local _, st = A.streamOf(own and own.made)
    local roots = onlyThese or { st or (A.streamList and A.streamList()), Flags, Scene, Player, Inventory, Cursor, VarTable, extra, KrolBoot }
    for _, s in ipairs(A.stores and A.stores() or {}) do roots[#roots + 1] = s.t end
    if KrolBoot.brain then roots[#roots + 1] = KrolBoot.brain.elements end
    for _, r in pairs(roots) do push(r) end
    while #stack > 0 do
        local v = stack[#stack]
        stack[#stack] = nil
        count = count + 1
        if count > LIMIT then return nil, "the game's state is larger than " .. LIMIT .. " tables" end
        if type(v) == "table" then
            local copy = {}
            local shallow = v == KrolBoot
            for k, x in next, v do
                copy[k] = x
                if not shallow then push(k) push(x) end
            end
            local mt = debug.getmetatable(v)
            if type(mt) == "table" then push(mt) end
            tables[#tables + 1] = { v, copy, mt }
        elseif scriptFunction(v) then
            for i = 1, 255 do
                local name, x = debug.getupvalue(v, i)
                if name == nil then break end
                ups[#ups + 1] = { v, i, x }
                push(x)
            end
        end
    end
    return { tables = tables, ups = ups, size = count }
end

function A.putBack(kept)
    for _, e in ipairs(kept.tables) do
        local t, copy = e[1], e[2]
        local drop = {}
        for k in next, t do if copy[k] == nil then drop[#drop + 1] = k end end
        for _, k in ipairs(drop) do rawset(t, k, nil) end
        for k, x in next, copy do if rawget(t, k) ~= x then rawset(t, k, x) end end
        if debug.getmetatable(t) ~= e[3] then debug.setmetatable(t, e[3]) end
    end
    for _, u in ipairs(kept.ups) do debug.setupvalue(u[1], u[2], u[3]) end
end

-- ── kept states after the first: only what has changed ──
-- The first state is kept whole (A.keepRoot). A later one keeps only the tables and the functions' values that differ
-- from the first by then (each look at them adds to the first's list of those that have changed), and the tables made
-- since, reached from those. Put back, each table that has changed since the first takes the later state's copy, or
-- the first's where the later state had not changed it.
local function restore(t, copy, mt)
    local drop = {}
    for k in next, t do if copy[k] == nil then drop[#drop + 1] = k end end
    for _, k in ipairs(drop) do rawset(t, k, nil) end
    for k, x in next, copy do if not rawequal(rawget(t, k), x) then rawset(t, k, x) end end
    if debug.getmetatable(t) ~= mt then debug.setmetatable(t, mt) end
end
function A.keepRoot(extra)
    local k, why = A.keep(extra)
    if not k then return nil, why end
    k.index, k.funcs, k.dirty, k.dirtyUps = {}, {}, {}, {}
    for _, e in ipairs(k.tables) do k.index[e[1]] = e end
    for _, u in ipairs(k.ups) do k.funcs[u[1]] = true end
    k.root = true
    return k
end
local function differs(e)
    local t, copy = e[1], e[2]
    if debug.getmetatable(t) ~= e[3] then return true end
    for k, x in next, t do if not rawequal(copy[k], x) then return true end end
    for k in next, copy do if rawget(t, k) == nil then return true end end
    return false
end
function A.scanDirty(root)
    for _, e in ipairs(root.tables) do
        if not root.dirty[e[1]] and differs(e) then root.dirty[e[1]] = e end
    end
    for i, u in ipairs(root.ups) do
        if not root.dirtyUps[i] then
            local _, x = debug.getupvalue(u[1], u[2])
            if not rawequal(x, u[3]) then root.dirtyUps[i] = u end
        end
    end
end
function A.keepNode(root)
    A.scanDirty(root)
    local fixed = A.fixed
    local tables, ups, seen, stack, count = {}, {}, {}, {}, 0
    local function push(v)
        local t = type(v)
        if t == "userdata" then v = backing(v) t = type(v) end
        if (t == "table" and not root.index[v] or t == "function" and not root.funcs[v]) and not seen[v] and not fixed[v] then
            seen[v] = true
            stack[#stack + 1] = v
        end
    end
    for t in pairs(root.dirty) do
        local copy = {}
        for k, x in next, t do copy[k] = x push(k) push(x) end
        local mt = debug.getmetatable(t)
        if type(mt) == "table" then push(mt) end
        tables[#tables + 1] = { t, copy, mt }
    end
    for i, u in pairs(root.dirtyUps) do
        local _, x = debug.getupvalue(u[1], u[2])
        ups[#ups + 1] = { u[1], u[2], x, i }
        push(x)
    end
    while #stack > 0 do
        local v = stack[#stack]
        stack[#stack] = nil
        count = count + 1
        if count > LIMIT then return nil end
        if type(v) == "table" then
            local copy = {}
            for k, x in next, v do copy[k] = x push(k) push(x) end
            local mt = debug.getmetatable(v)
            if type(mt) == "table" then push(mt) end
            tables[#tables + 1] = { v, copy, mt }
        elseif scriptFunction(v) then
            for i = 1, 255 do
                local name, x = debug.getupvalue(v, i)
                if name == nil then break end
                ups[#ups + 1] = { v, i, x }
                push(x)
            end
        end
    end
    return { tables = tables, ups = ups }
end
function A.backTo(root, node)
    if node == root and not root.known then
        A.putBack(root)
        return
    end
    -- (Once the first state's every action has been tried, the tables actions change are known: only those are put
    -- back, and the rest looked over again only as a state is kept.)
    if not root.known then A.scanDirty(root) end
    if node == root then node = { tables = {}, ups = {} } end
    local have = {}
    for _, e in ipairs(node.tables) do have[e[1]] = e end
    for t, e in pairs(root.dirty) do
        local src = have[t] or e
        restore(t, src[2], src[3])
    end
    for _, e in ipairs(node.tables) do
        if not root.dirty[e[1]] then restore(e[1], e[2], e[3]) end
    end
    local hu = {}
    for _, u in ipairs(node.ups) do if u[4] then hu[u[4]] = u end end
    for i, u in pairs(root.dirtyUps) do
        local src = hu[i] or u
        debug.setupvalue(u[1], u[2], src[3])
    end
    for _, u in ipairs(node.ups) do if not u[4] then debug.setupvalue(u[1], u[2], u[3]) end end
end

-- ── what the puzzle is, as a value ──
-- The puzzle's fields and those of everything it holds (its parts and their records), as text, each value under the
-- path of names it is reached by; functions and the engine's tables are left out. `noise` names the paths whose
-- values change while nothing is done (clocks and the like), which are left out too.
local function fmt(x)
    local t = type(x)
    if t == "number" then
        if x == math.floor(x) then return tostring(x) end
        return string.format("%.2f", x)
    end
    if t == "string" or t == "boolean" then return tostring(x) end
    return nil
end
local STATE_LIMIT = 6000
function A.values(root, noise)
    local fixed = A.fixed or fixedTables()
    local skip = A.skipTables or {}
    local out, seen, count = {}, {}, 0
    local queue, qi = { { root, "" } }, 1
    local function take(x, p)
        local s = fmt(x)
        if s then
            if not (noise and noise[p]) then out[p] = s end
        elseif type(x) == "table" or type(x) == "userdata" or (type(x) == "function" and scriptFunction(x)) then
            queue[#queue + 1] = { x, p }
        end
    end
    while qi <= #queue do
        local v, path = queue[qi][1], queue[qi][2]
        qi = qi + 1
        if type(v) == "userdata" then v = backing(v) end
        if (type(v) == "table" or type(v) == "function") and not seen[v] and not fixed[v] and not skip[v] then
            seen[v] = path
            count = count + 1
            if count > STATE_LIMIT then break end
            if type(v) == "function" then
                for i = 1, 255 do
                    local name, x = debug.getupvalue(v, i)
                    if name == nil then break end
                    -- (A script kept without its names gives its values by their places.)
                    take(x, path .. ".^" .. (name ~= "" and name or tostring(i)))
                end
            else
                local keys, names = {}, {}
                for k in next, v do
                    if type(k) == "string" or type(k) == "number" then
                        local n = tostring(k)
                        keys[#keys + 1] = n
                        names[n] = k
                    end
                end
                A.order(keys)
                local mt = debug.getmetatable(v)
                if type(mt) == "table" then take(mt, path .. ".#") end
                local named = A.ownWords
                for _, n in ipairs(keys) do
                    local k = names[n]
                    if type(k) == "number" or not named or path == "" or k:sub(1, 2) == "__" or (named[k] and k:sub(1, 4) ~= "krol" and k ~= "mouseOver") then
                        take(rawget(v, k), path .. "." .. n)
                    end
                end
            end
        end
    end
    return out
end
-- (A list of words put in order: the game's scripts have a sort of their own in place of Lua's.)
local function order(list)
    local n = #list
    if n < 2 then return list end
    local tmp, width = {}, 1
    local src, dst = list, tmp
    while width < n do
        local i = 1
        while i <= n do
            local mid, hi = math.min(i + width, n + 1), math.min(i + 2 * width, n + 1)
            local a, b, k = i, mid, i
            while a < mid and b < hi do
                if src[a] <= src[b] then dst[k] = src[a] a = a + 1 else dst[k] = src[b] b = b + 1 end
                k = k + 1
            end
            while a < mid do dst[k] = src[a] a = a + 1 k = k + 1 end
            while b < hi do dst[k] = src[b] b = b + 1 k = k + 1 end
            i = i + 2 * width
        end
        src, dst = dst, src
        width = width * 2
    end
    if src ~= list then for i = 1, n do list[i] = src[i] end end
    return list
end
A.order = order
-- (The values as one line, in the order of their paths.)
function A.line(values)
    local keys = {}
    for k in pairs(values) do keys[#keys + 1] = k end
    order(keys)
    local parts = {}
    for i, k in ipairs(keys) do parts[i] = k .. "=" .. values[k] end
    return table.concat(parts, ";")
end

-- ── what the player can do ──
-- The places that take a click now, leaving out the ways out of the scene (a place that goes to another scene, or has
-- the pointer for going back or turning away). Each is one thing to do; so is each item the puzzle's tables name,
-- taken in hand and used on each place; and, for a puzzle that drags its parts, each part dragged to each place.
local function wayOut(r)
    local cur = type(r.cursor) == "table" and r.cursor.name or r.cursor
    if r.scene ~= nil then return true end
    if type(cur) == "string" then
        local low = cur:lower()
        for _, w in ipairs({ "back", "exit", "turn", "forward", "leave", "nav" }) do
            if low:find(w, 1, true) then return true end
        end
    end
    return false
end
A.wayOut = wayOut

-- (The words of a compiled script that look like names.)
local function words(name)
    local ok, code = pcall(krol.data, name)
    local out = {}
    if ok and type(code) == "string" then for w in code:gmatch("[%a_][%w_]+") do out[w] = true end end
    return out
end
A.words = words

-- (The items a puzzle's tables name: values that are an item's pointer or the item itself.)
local function itemsNamed(c)
    local cursors, out, seen = {}, {}, {}
    for name, item in pairs(Inventory or {}) do
        if type(item) == "table" and Cursor[name] ~= nil then cursors[Cursor[name]] = true cursors[item] = Cursor[name] end
    end
    local function walk(t, depth, visited)
        t = backing(t)
        if type(t) ~= "table" or visited[t] or depth > 3 or A.fixed[t] then return end
        visited[t] = true
        for _, x in next, t do
            local cur = cursors[x] == true and x or cursors[x]
            if cur and cur ~= true and not seen[cur] then seen[cur] = true out[#out + 1] = cur
            elseif type(x) == "table" or type(x) == "userdata" then walk(x, depth + 1, visited) end
        end
    end
    walk(c.input, 0, {})
    return out
end

local function dragged(c)
    for _, field_ in ipairs({ "drag", "Drag", "dragging", "held", "grabbed", "OnDrag" }) do
        if A.kindWords[field_] then return true end
    end
    for w in pairs(A.kindWords) do
        if w:lower():find("drag", 1, true) then return true end
    end
    return false
end

function A.actions(c)
    local list, out, seen = A.clickables(), {}, {}
    local places = {}
    for _, cl in ipairs(list) do
        if not wayOut(cl.r) and not seen[cl.r] and not cl.spent then
            seen[cl.r] = true
            local x, y = A.uncovered(list, cl)
            places[#places + 1] = { x = x, y = y, r = cl.r }
            out[#out + 1] = { x = x, y = y }
        end
    end
    -- (And the places of the streams not held that are active, not done and take the click by being done (a
    -- hotspot), though the list of places that take a click leaves them out: their middle on the screen.)
    local v = A.sceneView and A.sceneView() or { x = 0, y = 0, s = 1 }
    for _, st in ipairs(A.streamList and A.streamList() or {}) do
        if not (st.paused or st.held) then
            for _, rec in ipairs(st.records or {}) do
                local r = backing(rec)
                local o = type(r) == "table" and r.onScreen
                if o and r.krolActive and not r.done and not seen[r] and (r.kind == "NavLogic" or r.kind == "Hotspot")
                   and not wayOut(r) and type(o.right) == "number" and o.right > o.left and o.bottom > o.top then
                    seen[r] = true
                    local x, y = A.toScreen(rec, (o.left + o.right) / 2, (o.top + o.bottom) / 2)
                    places[#places + 1] = { x = x, y = y, r = r }
                    out[#out + 1] = { x = x, y = y }
                end
            end
        end
    end
    -- (A puzzle that takes clicks anywhere and finds the part itself (a record with a click handler and no place of
    -- its own, or one the size of the screen): the middles of its stream's shown records, and of the rectangles in
    -- the table it was made with, are places to click; and, where it follows the pointer going down and moving, to
    -- drag from and to.)
    local anywhere, follows, anyRec = false, false, nil
    local sw, sh = krol.screen_width or 1024, krol.screen_height or 768
    for _, st in ipairs(A.streamList and A.streamList() or {}) do
        if not (st.paused or st.held) then
            for _, rec in ipairs(st.records or {}) do
                local r = backing(rec)
                if type(r) == "table" and r.krolActive and (r.OnLeftClick or r.OnLeftDown or r.OnLeftUp) then
                    local o = r.onScreen
                    if not (o and type(o.right) == "number") or (o.right - o.left) * v.s >= sw * 0.9 then
                        anywhere = true
                        anyRec = anyRec or rec
                        if r.OnLeftDown or r.OnMouseMove then follows = true end
                    end
                end
            end
        end
    end
    if anywhere then
        -- (Where such a record tells the pointer's shape by the point (its ChangeCursor), that is its own test of
        -- where a click does something: the places are kept to the points it answers a shape for, and a grid over the
        -- scene is tried by it too.)
        local tests = {}
        for _, st in ipairs(A.streamList and A.streamList() or {}) do
            if not (st.paused or st.held) then
                for _, rec in ipairs(st.records or {}) do
                    local r = backing(rec)
                    if type(r) == "table" and r.krolActive and (r.OnLeftClick or r.OnLeftDown or r.OnLeftUp) and type(r.ChangeCursor) == "function" then
                        tests[#tests + 1] = { rec = rec, f = r.ChangeCursor, move = r.OnMouseMove }
                    end
                end
            end
        end
        local function takes(x, y)
            if #tests == 0 then return true end
            for _, h in ipairs(tests) do
                -- (A test that reads where the pointer is, rather than the point it is given, is given it there.)
                local was = Cursor and Cursor.activePoint
                if Cursor then
                    local m = backing(h.rec).transform
                    local ok, q = pcall(KrolBoot.transformPoint, m, x, y, 0, true)
                    pcall(function() Cursor.activePoint = ok and q and Point:New(q.x, q.y) or Point:New(x, y) end)
                end
                -- (A test that reads what the pointer's last move found is told of the move first.)
                if type(h.move) == "function" then pcall(h.move, h.rec, Point:New(x, y), true) end
                local ok, cur = pcall(h.f, h.rec, Point:New(x, y), true)
                if Cursor then pcall(function() Cursor.activePoint = was end) end
                if ok and cur ~= nil and cur ~= false and not (Cursor and cur == Cursor.none) then return true end
            end
            return false
        end
        local points, at = {}, {}
        local MOST = #tests > 0 and 150 or 60
        local function add(x, y)
            local key = math.floor(x / 4) .. "," .. math.floor(y / 4)
            if at[key] or #points >= MOST then return end
            at[key] = true
            if takes(x, y) then
                local px, py = A.toScreen(tests[1] and tests[1].rec or anyRec, x, y)
                points[#points + 1] = { x = px, y = py }
            end
        end
        local function point(o)
            if type(o) ~= "table" and type(o) ~= "userdata" then return end
            local ok, l, t, r, b = pcall(function() return o.left, o.top, o.right, o.bottom end)
            if not ok or type(l) ~= "number" or type(r) ~= "number" or r <= l or b <= t then return end
            if (r - l) * v.s >= sw * 0.9 then return end
            add((l + r) / 2, (t + b) / 2)
        end
        local _, own = A.streamOf(c and c.made)
        local seenT = {}
        local function walk(t, depth, most)
            t = backing(t)
            if type(t) ~= "table" or seenT[t] or depth > most or (A.fixed or {})[t] then return end
            seenT[t] = true
            point(t)
            for _, x in next, t do if type(x) == "table" or type(x) == "userdata" then walk(x, depth + 1, most) end end
        end
        for _, rec in ipairs(own and own.records or {}) do
            local r = backing(rec)
            if type(r) == "table" and r.krolActive and r.visible ~= false then
                point(r.onScreen)
                if type(r.onScreen) == "table" then for _, o in next, r.onScreen do point(o) end end
            end
        end
        walk(c and c.input, 0, 5)
        -- (Nothing to aim at and no test of its own: a coarse grid over the scene.)
        if #points == 0 and #tests == 0 then
            local w, h = (krol.screen_width or 1024) / v.s, (krol.screen_height or 768) / v.s
            for y = 40, h - 1, 80 do
                for x = 40, w - 1, 80 do add(x, y) end
            end
        end
        if #tests > 0 then
            for _, rec in ipairs(own and own.records or {}) do walk(rec, 0, 3) end
            local w, h = (krol.screen_width or 1024) / v.s, (krol.screen_height or 768) / v.s
            for y = 12, h - 1, 24 do
                for x = 12, w - 1, 24 do add(x, y) end
            end
        end
        for _, pt in ipairs(points) do
            places[#places + 1] = pt
            out[#out + 1] = { x = pt.x, y = pt.y }
        end
        if follows then A.drags = true end
    end
    -- (A record of the puzzle's stream that hears keys (OnKeyDown, OnKey, OnChar): the arrow keys, Enter and the space
    -- bar are things to do.)
    local hearsKeys = false
    local _, ownStream = A.streamOf(c and c.made)
    for _, rec in ipairs(ownStream and ownStream.records or {}) do
        local r = backing(rec)
        if type(r) == "table" and r.krolActive and (type(r.OnKeyDown) == "function" or type(r.OnKey) == "function" or type(r.OnChar) == "function") then
            hearsKeys = true
        end
    end
    if hearsKeys then
        for _, code in ipairs({ 37, 38, 39, 40, 13, 32 }) do out[#out + 1] = { key = code, x = 0, y = 0 } end
    end
    for _, cur in ipairs(A.items or {}) do
        for _, pl in ipairs(places) do out[#out + 1] = { x = pl.x, y = pl.y, item = cur } end
    end
    if A.drags then
        local n = 0
        for _, from in ipairs(places) do
            for _, to in ipairs(places) do
                if from ~= to and n < 200 then
                    n = n + 1
                    out[#out + 1] = { x = from.x, y = from.y, x2 = to.x, y2 = to.y }
                end
            end
        end
    end
    return out
end

local function act(a)
    A.acted = (A.acted or 0) + 1
    if a.item then
        A.hold(a.item)
        A.wait(66)
    end
    if a.key then
        coroutine.yield("key " .. a.key)
    elseif a.x2 then
        coroutine.yield(string.format("drag %d %d %d %d", a.x, a.y, a.x2, a.y2))
    else
        coroutine.yield(string.format("click %d %d", a.x, a.y))
    end
end

-- (The streams and the scenes' globals: the puzzle's value leaves them out, as everything is reached from them.)
function A.streamTables()
    local out = setmetatable({}, { __mode = "k" })
    for _, st in ipairs(A.streamList and A.streamList() or {}) do
        out[st] = true
        if type(st.globals) == "table" then out[st.globals] = true end
    end
    return out
end

-- ── running the game on ──
-- (The game run on until the puzzle is still: its values the same over two looks, for at most `most` ms.)
local function still(p, noise, most)
    A.wait(150)
    local vals = A.values(p, noise)
    local last = A.line(vals)
    local waited = 150
    while waited < (most or 3000) do
        A.wait(150)
        waited = waited + 150
        local nowVals = A.values(p, noise)
        local now = A.line(nowVals)
        if now == last then return now, nowVals end
        last, vals = now, nowVals
    end
    return last, vals
end
A.still = still

-- (The paths whose values change while nothing is done.)
local function learnNoise(p)
    local noise = {}
    local a = A.values(p)
    for _ = 1, 3 do
        A.wait(300)
        local b = A.values(p)
        for k, v in pairs(b) do if a[k] ~= v then noise[k] = true end end
        for k in pairs(a) do if b[k] == nil then noise[k] = true end end
        a = b
    end
    return noise
end

local function solvedNow()
    local j = krol_puzzle_judge()
    return j:sub(1, 6) == "solved", j
end

-- ── the answers the script holds ──
-- Lists of numbers or words in the puzzle's tables (what it was made with, and what it made): each as an order of
-- parts to press, and each word as letters keyed or typed.
local function answerLists(c)
    local out, seen = {}, {}
    local function add(list)
        local key = table.concat(list, "\1")
        if #list > 0 and #list <= 40 and not seen[key] then seen[key] = true out[#out + 1] = list end
    end
    local function walk(t, depth, visited)
        t = backing(t)
        if type(t) ~= "table" or visited[t] or depth > 6 or A.fixed[t] then return end
        visited[t] = true
        if #t > 0 then
            local list, ok = {}, true
            for i = 1, #t do
                local x = t[i]
                if type(x) == "number" or type(x) == "string" then list[i] = x else ok = false break end
            end
            if ok then add(list) end
        end
        for _, x in next, t do
            if type(x) == "table" or type(x) == "userdata" then walk(x, depth + 1, visited) end
        end
    end
    walk(c.input, 0, {})
    walk(c.made, 0, {})
    return out
end
local function answerWords(c)
    local out, seen = {}, {}
    local function walk(t, depth, visited)
        t = backing(t)
        if type(t) ~= "table" or visited[t] or depth > 6 or A.fixed[t] then return end
        visited[t] = true
        for k, x in next, t do
            if type(x) == "string" and #x >= 2 and #x <= 24 and x:match("^[%w ]+$") and not seen[x] then
                seen[x] = true
                out[#out + 1] = x
            end
            if type(k) == "string" and #k >= 2 and #k <= 24 and k:match("^[%w ]+$") and x == true and not seen[k] then
                seen[k] = true
                out[#out + 1] = k
            end
            if type(x) == "table" or type(x) == "userdata" then walk(x, depth + 1, visited) end
        end
    end
    walk(c.input, 0, {})
    return out
end

-- (The parts that take a click, by what names them: a part's place in a list of the puzzle's (in what it was made
-- with or what it made), or its name, label, id or number; a part in a list of what it was made with is known by its
-- rectangle, the same as a place's that takes a click.)
local RECTS = { "onScreenHS", "hotspotOnScreen", "onScreen", "rect", "buttonDest", "dest", "hotspot" }
local function partIndex(c)
    local byRecord, byRect = {}, {}
    for _, cl in ipairs(A.clickables()) do
        if not wayOut(cl.r) then
            byRecord[cl.r] = cl
            local o = cl.r.onScreen
            if o and o.left then byRect[#byRect + 1] = { o, cl } end
        end
    end
    local function partOf(item)
        local b = backing(item)
        if type(b) ~= "table" then return nil end
        if byRecord[b] then return byRecord[b] end
        for _, f in ipairs({ "hotspot", "hs", "button", "record", "hotzone", "rec", "nav", "navLogic" }) do
            local x = backing(rawget(b, f))
            if type(x) == "table" and byRecord[x] then return byRecord[x] end
        end
        for _, f in ipairs(RECTS) do
            local r = rawget(b, f)
            if type(r) == "table" or type(r) == "userdata" then
                for _, e in ipairs(byRect) do if A.sameRect(e[1], r) then return e[2] end end
            end
        end
        return nil
    end
    local lists, named = {}, {}
    local function walk(t, depth, visited)
        t = backing(t)
        if type(t) ~= "table" or visited[t] or depth > 5 or A.fixed[t] then return end
        visited[t] = true
        local parts, any = {}, false
        for k, x in next, t do
            local part = partOf(x)
            if part then
                parts[k], any = part, true
                local b = backing(x)
                named[tostring(k)] = named[tostring(k)] or part
                for _, f in ipairs({ "id", "label", "name", "value", "number", "num", "symbol", "letter", "digit", "char", "key", "type", "color", "index" }) do
                    local v = rawget(b, f)
                    if (type(v) == "string" or type(v) == "number") and named[tostring(v)] == nil then named[tostring(v)] = part end
                end
            end
        end
        if any then lists[#lists + 1] = parts end
        for _, x in next, t do
            if type(x) == "table" or type(x) == "userdata" then walk(x, depth + 1, visited) end
        end
    end
    walk(c.input, 0, {})
    walk(c.made, 0, {})
    return lists, named
end
local function partsFor(answer, lists, named)
    local tries = {}
    -- (By place in each list of parts.)
    for _, l in ipairs(lists) do
        local parts, ok = {}, true
        for i, item in ipairs(answer) do
            parts[i] = l[item] or (type(item) == "string" and l[tonumber(item) or false])
            if not parts[i] then ok = false break end
        end
        if ok then tries[#tries + 1] = parts end
    end
    -- (By name.)
    local parts, ok = {}, true
    for i, item in ipairs(answer) do
        parts[i] = named[tostring(item)] or named[tostring(item):upper()] or named[tostring(item):lower()]
        if not parts[i] then ok = false break end
    end
    if ok then tries[#tries + 1] = parts end
    return tries
end

-- ── how near a state is to an answer ──
-- The puzzle's lists of values (fields numbered 1, 2, ...) that change as it is played are compared, place by place,
-- with the script's lists: the more places that agree, the nearer.
-- (Each path with a number in it stands for a place in a list: the path with that number left out names the list,
-- and the numbers found for it, in order, its first, second, ... places.)
local function arrays(values)
    local raw = {}
    for p, v in pairs(values) do
        local from = 1
        while true do
            local a, b, num = p:find("%.(%d+)", from)
            if not a then break end
            if p:sub(b + 1, b + 1) == "" or p:sub(b + 1, b + 1) == "." then
                local head = p:sub(1, a - 1) .. ".[]" .. p:sub(b + 1)
                local t = raw[head]
                if not t then t = {} raw[head] = t end
                t[tonumber(num)] = v
            end
            from = b + 1
        end
    end
    local out = {}
    for head, t in pairs(raw) do
        local idx = {}
        for n in pairs(t) do idx[#idx + 1] = n end
        if #idx >= 2 and #idx <= 64 then
            for i = 2, #idx do
                local x, j = idx[i], i - 1
                while j >= 1 and idx[j] > x do idx[j + 1] = idx[j] j = j - 1 end
                idx[j + 1] = x
            end
            local a = {}
            for r, n in ipairs(idx) do a[r] = t[n] end
            out[head] = a
        end
    end
    return out
end
local function nearness(values, root, consts)
    local score = 0
    local now, was = arrays(values), root.arrays
    for head, a in pairs(now) do
        local b = was[head]
        local changed = b == nil
        if b then for i, v in pairs(a) do if b[i] ~= v then changed = true break end end end
        if changed or A.moving[head] then
            A.moving[head] = true
            local best = 0
            for _, l in ipairs(consts) do
                local m = 0
                for i = 1, #l do
                    if a[i] == l[i] then m = m + 100
                    else
                        local x, y = tonumber(a[i]), tonumber(l[i])
                        if x and y then m = m + 50 - math.min(math.abs(x - y), 50) end
                    end
                end
                if m > best then best = m end
            end
            score = score + best
        end
    end
    return score
end

-- (A heap of states, the nearest first, then the soonest found.)
local function heapPush(h, item)
    h[#h + 1] = item
    local i = #h
    while i > 1 do
        local up = math.floor(i / 2)
        local a, b = h[up], h[i]
        if a.score > b.score or (a.score == b.score and a.n < b.n) then break end
        h[up], h[i] = b, a
        i = up
    end
end
local function heapPop(h)
    local top = h[1]
    local last = h[#h]
    h[#h] = nil
    if #h > 0 then
        h[1] = last
        local i = 1
        while true do
            local l, r, m = 2 * i, 2 * i + 1, i
            local function better(x, y) return x.score > y.score or (x.score == y.score and x.n < y.n) end
            if l <= #h and better(h[l], h[m]) then m = l end
            if r <= #h and better(h[r], h[m]) then m = r end
            if m == i then break end
            h[i], h[m] = h[m], h[i]
            i = m
        end
    end
    return top
end

-- ── the parts of the puzzle that the player's actions set ──
-- From the first state, each action is tried once and what it changes is noted. The values that change are the
-- puzzle's parts; a value that most actions change alike (the last action, a sound) is the puzzle's bookkeeping, not
-- a part. An action that changes one part only is that part's control; one that changes several, a switch over them.
local function partsOf(effects, nActs)
    local hits = {}
    for _, e in ipairs(effects) do
        for path in pairs(e.diff) do hits[path] = (hits[path] or 0) + 1 end
    end
    local common = {}
    if nActs >= 4 then
        for path, n in pairs(hits) do if n > nActs / 2 then common[path] = true end end
    end
    local parts, isPart = {}, {}
    for _, e in ipairs(effects) do
        e.parts = {}
        for path in pairs(e.diff) do
            if not common[path] then
                e.parts[#e.parts + 1] = path
                if not isPart[path] then isPart[path] = true parts[#parts + 1] = path end
            end
        end
        order(e.parts)
    end
    return parts, common
end

-- (Paths compared with the numbers in them as numbers, so that part 10 comes after part 9.)
local function pathLess(a, b)
    local i, j = 1, 1
    while i <= #a and j <= #b do
        local na, nb = a:match("^%d+", i), b:match("^%d+", j)
        if na and nb then
            if tonumber(na) ~= tonumber(nb) then return tonumber(na) < tonumber(nb) end
            i, j = i + #na, j + #nb
        else
            local ca, cb = a:sub(i, i), b:sub(j, j)
            if ca ~= cb then return ca < cb end
            i, j = i + 1, j + 1
        end
    end
    return #a - i < #b - j
end
local function sortWith(list, less)
    local n = #list
    local src, dst, width = list, {}, 1
    while width < n do
        local i = 1
        while i <= n do
            local mid, hi = math.min(i + width, n + 1), math.min(i + 2 * width, n + 1)
            local a, b, k = i, mid, i
            while a < mid and b < hi do
                if less(src[b], src[a]) then dst[k] = src[b] b = b + 1 else dst[k] = src[a] a = a + 1 end
                k = k + 1
            end
            while a < mid do dst[k] = src[a] a = a + 1 k = k + 1 end
            while b < hi do dst[k] = src[b] b = b + 1 k = k + 1 end
            i = i + 2 * width
        end
        src, dst = dst, src
        width = width * 2
    end
    if src ~= list then for i = 1, n do list[i] = src[i] end end
    return list
end

-- (Whether a part's value is the one an answer asks for: the same, the same number, or the answer's entry at the
-- value's place in a list of the script's that names the values (a value 3 standing for the third of its letters).)
local function matches(v, want, names)
    if v == nil then return false end
    if v == want then return true end
    local x, y = tonumber(v), tonumber(want)
    if x and y and x == y then return true end
    if names and x and names[x] ~= nil and tostring(names[x]) == want then return true end
    return false
end

-- Each part set to the answer's value by its own control, pressed until the part shows it (a control that comes
-- back round to where it began cannot give it). True when every part was set.
local ORBIT = 24
local function setParts(order_, answer, names, controls, read)
    local wants = {}
    for i, path in ipairs(order_) do
        local want = answer[i]
        wants[i] = function(v) return matches(v, want, names) end
    end
    return A.setPartsBy(order_, wants, controls, read)
end
-- (A value read by its path, as A.values names it: each step a field by name or number, "^name" a function's value
-- of that name, "#" a table's metatable.)
function A.atPath(root, path)
    local v = root
    for step in path:gmatch("%.([^%.]+)") do
        if type(v) == "userdata" then v = backing(v) end
        if v == nil then return nil end
        if step == "#" then
            if type(v) ~= "table" then return nil end
            v = debug.getmetatable(v)
        elseif step:sub(1, 1) == "^" then
            if type(v) ~= "function" then return nil end
            local want, found = step:sub(2), nil
            for i = 1, 255 do
                local name, x = debug.getupvalue(v, i)
                if name == nil then break end
                if name == want or (name == "" and tostring(i) == want) then found = x break end
            end
            v = found
        else
            if type(v) ~= "table" then return nil end
            local n = tonumber(step)
            local x = rawget(v, step)
            if x == nil and n then x = rawget(v, n) end
            v = x
        end
    end
    if type(v) == "number" then return fmt(v) end
    if type(v) == "string" or type(v) == "boolean" then return tostring(v) end
    return nil
end
-- (The same with a test of its own for each part's value.)
function A.setPartsBy(order_, wants, controls, read)
    for i, path in ipairs(order_) do
        local ok = wants[i]
        local now = read(path)
        if not ok(now) then
            local reached = false
            for _, a in ipairs(controls[path] or {}) do
                local start, n = now, 0
                while n < ORBIT do
                    a.press()
                    n = n + 1
                    local v = read(path)
                    if ok(v) then reached = true break end
                    if v == start then break end
                end
                if reached then break end
                now = read(path)
            end
            if not reached then return false, i end
        end
    end
    return true
end

-- (The script's answers laid out as the puzzle's parts are: a list of rows, each a text of one sign per place or a
-- list of values; each part found by the numbers in its own path, the last two its column and row or its row and
-- column, the last alone its place in a list.)
local function answerGrids(c)
    local out, seen = {}, {}
    local function walk(t, depth)
        t = backing(t)
        if type(t) ~= "table" or seen[t] or depth > 6 or A.fixed[t] then return end
        seen[t] = true
        local n = #t
        if n >= 2 then
            local rows, w = {}, nil
            for i = 1, n do
                local x = t[i]
                local row
                if type(x) == "string" and #x >= 2 then
                    row = {}
                    for ch in x:gmatch(".") do row[#row + 1] = ch end
                elseif type(x) == "table" and #x >= 2 then
                    row = {}
                    for j = 1, #x do
                        if type(x[j]) == "number" or type(x[j]) == "string" then row[j] = (type(x[j]) == "number" and fmt(x[j])) or tostring(x[j]) else row = nil break end
                    end
                end
                if not row or (w and #row ~= w) then rows = nil break end
                w = #row
                rows[i] = row
            end
            if rows then out[#out + 1] = rows end
        end
        for _, x in next, t do if type(x) == "table" or type(x) == "userdata" then walk(x, depth + 1) end end
    end
    walk(c.input, 0)
    walk(c.made, 0)
    return out
end
local function lastNumbers(path)
    local nums = {}
    for n in path:gmatch("%.(%d+)") do nums[#nums + 1] = tonumber(n) end
    return nums
end

-- Switches over several parts, each part taking two values: the presses that bring every part to one value, found
-- by elimination over two (a press twice is no press). Gives the actions to press, or nil.
local function solveTwo(effects, parts, now, target)
    local col = {}
    for i, p in ipairs(parts) do col[p] = i end
    local rows = {}
    -- (One equation per part: the sum of the presses that change it is whether it must change.)
    for i, p in ipairs(parts) do
        local r = { bits = {}, rhs = (now[p] ~= target) and 1 or 0 }
        for ai, e in ipairs(effects) do
            for _, q in ipairs(e.parts) do if q == p then r.bits[ai] = 1 end end
        end
        rows[i] = r
    end
    local n = #effects
    local pivots, row = {}, 1
    for ai = 1, n do
        local sel
        for r = row, #rows do if rows[r].bits[ai] == 1 then sel = r break end end
        if sel then
            rows[row], rows[sel] = rows[sel], rows[row]
            for r = 1, #rows do
                if r ~= row and rows[r].bits[ai] == 1 then
                    for k, v in pairs(rows[row].bits) do
                        local x = ((rows[r].bits[k] or 0) + v) % 2
                        rows[r].bits[k] = x == 1 and 1 or nil
                    end
                    rows[r].rhs = (rows[r].rhs + rows[row].rhs) % 2
                end
            end
            pivots[row] = ai
            row = row + 1
        end
    end
    for r = row, #rows do if rows[r].rhs == 1 then return nil end end
    local presses = {}
    for r = 1, row - 1 do if rows[r].rhs == 1 then presses[#presses + 1] = pivots[r] end end
    return presses
end

-- ── the search ──
-- (The search's budget is counted in things done, so that a run gives the same result however busy the machine;
-- the time, of this machine's, is a guard only.)
local TRIES = 300     -- (the most things done in one puzzle's search)
local NODES = 1500    -- (the most states kept)
local GUARD_S = 150   -- (the most time one puzzle's search may take)
local OPENING_MS = 15000  -- (the most game time a scene's opening is waited for)
local PART_TRIES = 700   -- (the most presses in setting the parts)
local PART_GUARD_S = 200  -- (the most time setting the parts may take)
function A.search(c)
    -- (A maker that gives nothing back: the table it was made with stands for the puzzle.)
    if c.made == nil and type(c.input) == "table" then c.made = c.input end
    if not c.made then return "stuck the puzzle was not made" end
    -- (The puzzle as a value: what its maker made, with the records of its stream, whose functions hold the parts
    -- of the puzzle's state the made table does not.)
    local _, st = A.streamOf(c.made)
    local p = { made = c.made, records = st and st.records }
    local started = os.time()
    A.fixed = fixedTables()
    A.skipTables = A.streamTables()
    A.findOwnScripts()
    A.kindWords = words(A.kind or "")
    A.items = itemsNamed(c)
    A.drags = dragged(c)
    A.moving = {}
    -- (A scene that holds its input a while as it opens (a line spoken, a picture brought in) is waited for, as a
    -- player waits, until it gives something to do.)
    local opening = 0
    while #A.actions(c) == 0 and opening < OPENING_MS do
        A.wait(250)
        opening = opening + 250
    end
    still(p, nil, 3000)
    local noise = learnNoise(p)
    local rootValues = A.values(p, noise)
    local root = A.keepRoot(c.input)
    if not root then return "stuck the game's state could not be kept" end
    local rootLine = A.line(rootValues)
    local ref = { arrays = arrays(rootValues) }
    local consts = {}
    for _, l in ipairs(answerLists(c)) do
        local s = {}
        for i, x in ipairs(l) do s[i] = (type(x) == "number" and fmt(x)) or tostring(x) end
        consts[#consts + 1] = s
    end
    local tried, inexact = 0, 0
    local budget = { n = 0 }
    local function spent() return budget.n >= TRIES or os.time() - started > GUARD_S end
    local function back(kept, line)
        A.backTo(root, kept)
        A.wait(66)
    end
    -- (The script's own answers first: as parts pressed in order, then as words keyed or typed.)
    local lists, named = partIndex(c)
    for _, answer in ipairs(answerLists(c)) do
        for _, parts in ipairs(partsFor(answer, lists, named)) do
            back(root)
            for _, part in ipairs(parts) do
                local x, y = A.uncovered(A.clickables(), part)
                act({ x = x, y = y })
                budget.n = budget.n + 1
                still(p, noise, 2000)
            end
            local yes = solvedNow()
            tried = tried + 1
            if yes then
                A.searchNote = "by the script's answer " .. table.concat(answer, ",")
                return nil
            end
            if spent() then break end
        end
    end
    local keyed = A.kindWords.KeyDown or A.kindWords.OnKeyDown or A.kindWords.OnKey or A.kindWords.keyboard or A.kindWords.OnKeyPress
    local boxes = #A.editBoxes() > 0
    if keyed or boxes then
        for _, word in ipairs(answerWords(c)) do
            if spent() then break end
            back(root)
            if boxes then
                local at = A.editBoxes()[1]
                coroutine.yield(string.format("click %d %d", at[1], at[2]))
                A.wait(200)
                A.type(word)
                A.wait(200)
                A.type("\n")
            else
                for ch in word:upper():gmatch(".") do A.key(string.byte(ch)) A.wait(100) end
                A.key(13)
            end
            budget.n = budget.n + 1
            still(p, noise, 2000)
            A.pressCheck(c.input)
            tried = tried + 1
            if solvedNow() then
                A.searchNote = "by the script's word " .. word
                return nil
            end
        end
    end
    -- (Then every state the player's actions reach, the nearest to an answer first. The first state's actions are
    -- noted as they are tried, for the parts they set.)
    local seen = { [rootLine] = true }
    local heap, count = {}, 0
    heapPush(heap, { kept = root, depth = 0, score = 0, n = 0, line = rootLine })
    local states, bestScore = 1, 0
    local effects, rootActs = {}, nil
    local structured = "not tried"
    while #heap > 0 and not spent() do
        local node = heapPop(heap)
        back(node.kept, node.line)
        local acts = A.actions(c)
        if node.kept == root then rootActs = acts end
        for ai = 1, #acts do
            if spent() then break end
            if ai > 1 then back(node.kept) end
            act(acts[ai])
            budget.n = budget.n + 1
            local line, now = still(p, noise, 2500)
            -- (An action after which there is nothing to do, the game busy with what it began: run on a while, as a
            -- player waits, for what it leads to.)
            local busy = 0
            local function ownPlaces()
                local k, n = A.streamOf(c.made), 0
                for _, cl in ipairs(A.clickables()) do if cl.stream == k and not wayOut(cl.r) then n = n + 1 end end
                return n
            end
            while busy < 4000 and not solvedNow() and ownPlaces() == 0 do
                A.wait(250)
                busy = busy + 250
            end
            if solvedNow() then
                A.searchNote = string.format("found by search: %d states, %d steps", states, node.depth + 1)
                return nil
            end
            local sceneNow = string.upper(tostring(Scene and Scene.name or ""))
            if node.kept == root and not acts[ai].x2 and not acts[ai].item then
                local diff = {}
                for k, v in pairs(now) do if rootValues[k] ~= v then diff[k] = v end end
                for k in pairs(rootValues) do if now[k] == nil then diff[k] = false end end
                effects[#effects + 1] = { act = acts[ai], diff = diff, index = ai }
            end
            if sceneNow == string.upper(tostring(A.scene)) and not seen[line] and states < NODES then
                seen[line] = true
                states = states + 1
                local kept = A.keepNode(root)
                if kept then
                    count = count + 1
                    local score = nearness(now, ref, consts)
                    if score > bestScore then bestScore = score end
                    heapPush(heap, { kept = kept, depth = node.depth + 1, line = line, n = count, score = score })
                end
            end
        end
        if node.kept == root then root.known = true end
        -- (Once the first state's actions are known: the parts they set, set to an answer of the script's, or, for
        -- switches over parts of two values, all to one value.)
        if node.kept == root then
            local partsBudget, partsStart = { n = 0 }, os.time()
            local function partsSpent() return partsBudget.n >= PART_TRIES or os.time() - partsStart > PART_GUARD_S end
            local why = A.structured(c, p, noise, root, rootValues, effects, rootActs or {}, consts, back, partsBudget, partsSpent)
            if why == nil then return nil end
            structured = why
        end
    end
    back(root)
    return string.format("stuck the search found no solve: %d things to do at first, %d states (%s), %d of the script's answers tried%s",
        #A.actions(c), states, spent() and (budget.n >= TRIES and "budget spent" or "time spent") or "every one reached", tried,
        inexact > 0 and (", " .. inexact .. " states not put back exactly") or "") .. ", nearest " .. bestScore .. "; parts: " .. structured
end

-- The structured try: nil when solved, else why not.
function A.structured(c, p, noise, root, rootValues, effects, acts, consts, back, budget, spent)
    local parts, common = partsOf(effects, #effects)
    if #parts == 0 then
        local why = A.swapTry(c, p, noise, root, rootValues, effects, common, consts, back, budget, spent)
        if why == nil then return nil end
        return "none set by an action; " .. why
    end
    -- (A part's value, once the game has had a moment after the last action: its own value, read by its path, the
    -- same over two looks.)
    local function read(path)
        local last = A.atPath(p, path)
        for _ = 1, 15 do
            A.wait(100)
            local now = A.atPath(p, path)
            if now == last then return now end
            last = now
        end
        return last
    end
    local controls, single = {}, true
    for _, e in ipairs(effects) do
        if #e.parts > 1 then single = false end
        local a = e.act
        e.press = function()
            act(a)
            budget.n = budget.n + 1
        end
        for _, path in ipairs(e.parts) do
            controls[path] = controls[path] or {}
            table.insert(controls[path], e)
        end
    end
    local others = {}
    for _, e in ipairs(effects) do if #e.parts == 0 then others[#others + 1] = e end end
    -- (After the parts are set: the game asked, and each action that sets no part (a button that tries the answer)
    -- pressed in turn.)
    local function finish(how)
        still(p, noise, 2500)
        if solvedNow() then A.searchNote = how return true end
        for _, e in ipairs(others) do
            if spent() then return false end
            e.press()
            still(p, noise, 2500)
            if solvedNow() then A.searchNote = how .. ", then the button at " .. e.act.x .. "," .. e.act.y return true end
        end
        return false
    end
    -- (The orders the parts may be meant in: as the puzzle holds them, and by where their controls are on the screen,
    -- by rows and by columns.)
    local function firstAct(path) return controls[path][1].act end
    local orders = {}
    local counted = false
    for _, l in ipairs(consts) do if #l == #parts then counted = true end end
    if counted then
    orders[1] = sortWith({ unpack(parts) }, pathLess)
    orders[2] = sortWith({ unpack(parts) }, function(a, b)
        local x, y = firstAct(a), firstAct(b)
        if math.abs(x.y - y.y) > 8 then return x.y < y.y end
        return x.x < y.x
    end)
    orders[3] = sortWith({ unpack(parts) }, function(a, b)
        local x, y = firstAct(a), firstAct(b)
        if math.abs(x.x - y.x) > 8 then return x.x < y.x end
        return x.y < y.y
    end)
    end
    local namings = { false }
    for _, l in ipairs(consts) do
        local words = true
        for _, x in ipairs(l) do if tonumber(x) then words = false break end end
        if words then namings[#namings + 1] = l end
    end
    local tried = 0
    if single then
        for _, answer in ipairs(consts) do
            if #answer == #parts then
                for _, names in ipairs(namings) do
                    -- (An answer the parts' values cannot show is passed over: each part's value must be one the
                    -- answer's list can be read in.)
                    local fits = true
                    for _, path in ipairs(parts) do
                        local v = rootValues[path]
                        if names then
                            if not (tonumber(v) and names[tonumber(v)] ~= nil) then fits = false break end
                        else
                            local numeric = tonumber(v) ~= nil
                            for _, w in ipairs(answer) do if (tonumber(w) ~= nil) ~= numeric then fits = false break end end
                            if not fits then break end
                        end
                    end
                    if fits then
                        for _, ord in ipairs(orders) do
                            if spent() then return "budget spent setting parts" end
                            back(root)
                            tried = tried + 1
                            local ok = setParts(ord, answer, names, controls, read)
                            if ok and finish("set by its parts to the script's answer " .. table.concat(answer, ",")) then return nil end
                        end
                    end
                end
            end
        end
    end
    -- (Answers placed by the parts' own numbers: a list by the last number of each part's path, a list of rows by the
    -- last two, either way round. Where the parts take two values and the answer has two signs, each sign may stand
    -- for either value.)
    do
        local partValues = {}
        for _, path in ipairs(parts) do
            local s = { [tostring(rootValues[path])] = true }
            for _, e in ipairs(effects) do if e.diff[path] ~= nil then s[tostring(e.diff[path])] = true end end
            partValues[path] = s
        end
        -- (The parts an answer places, with what it asks of each: none unless it places most of them.)
        local function placed(lookup)
            local paths, wants = {}, {}
            for _, path in ipairs(parts) do
                local w = lookup(lastNumbers(path))
                if w ~= nil then paths[#paths + 1] = path wants[#wants + 1] = tostring(w) end
            end
            if #paths < 2 or #paths * 2 < #parts then return nil end
            return wants, paths
        end
        local layouts = {}
        for _, l in ipairs(consts) do
            layouts[#layouts + 1] = function(nums) return nums[#nums] and l[nums[#nums]] end
        end
        for _, g in ipairs(answerGrids(c)) do
            layouts[#layouts + 1] = function(nums) local a, b = nums[#nums - 1], nums[#nums] return a and b and g[b] and g[b][a] end
            layouts[#layouts + 1] = function(nums) local a, b = nums[#nums - 1], nums[#nums] return a and b and g[a] and g[a][b] end
        end
        local valueSet, twoValued = {}, true
        for _, path in ipairs(parts) do
            local n = 0
            for v in pairs(partValues[path]) do valueSet[v] = true n = n + 1 end
            if n > 2 then twoValued = false end
        end
        local vals = {}
        for v in pairs(valueSet) do vals[#vals + 1] = v end
        order(vals)
        for _, lay in ipairs(layouts) do
            local raw, at = placed(lay)
            if raw then
                local signs, ns = {}, 0
                for _, w in ipairs(raw) do if not signs[w] then signs[w] = true ns = ns + 1 end end
                local readings = { false }
                if twoValued and #vals == 2 and ns <= 2 then
                    local s = {}
                    for w in pairs(signs) do s[#s + 1] = w end
                    order(s)
                    readings[#readings + 1] = { [s[1]] = vals[1], [s[2] or "?none"] = vals[2] }
                    readings[#readings + 1] = { [s[1]] = vals[2], [s[2] or "?none"] = vals[1] }
                end
                for _, reading in ipairs(readings) do
                    if spent() then return "budget spent setting parts" end
                    local wants = {}
                    for i, w in ipairs(raw) do
                        local want = reading and reading[w] or w
                        wants[i] = function(v) return matches(v, want, nil) end
                    end
                    back(root)
                    tried = tried + 1
                    local ok = A.setPartsBy(at, wants, controls, read)
                    if ok and finish("set by its parts to the script's answer as its parts are numbered") then return nil end
                end
            end
        end
    end
    -- (Parts of two values each: all of one field (the paths alike but for their numbers) brought to one value.)
    local fields = {}
    for _, path in ipairs(parts) do
        local shape = path:gsub("%.%d+", ".#")
        local g = fields[shape]
        if not g then g = { paths = {}, values = {}, two = true } fields[shape] = g end
        g.paths[#g.paths + 1] = path
        local seenV = { [tostring(rootValues[path])] = true }
        for _, e in ipairs(effects) do
            local v = e.diff[path]
            if v ~= nil then seenV[tostring(v)] = true end
        end
        local n = 0
        for v in pairs(seenV) do n = n + 1 g.values[v] = true end
        if n > 2 then g.two = false end
    end
    local shapes = {}
    for shape, g in pairs(fields) do if g.two and #g.paths >= 2 then shapes[#shapes + 1] = shape end end
    order(shapes)
    for _, shape in ipairs(shapes) do
        local g = fields[shape]
        local nowV = {}
        for _, path in ipairs(g.paths) do nowV[path] = tostring(rootValues[path]) end
        local targets = {}
        for v in pairs(g.values) do targets[#targets + 1] = v end
        order(targets)
        for _, target in ipairs(targets) do
            local presses = solveTwo(effects, g.paths, nowV, target)
            if presses and #presses > 0 and not spent() then
                back(root)
                tried = tried + 1
                for _, ai in ipairs(presses) do
                    effects[ai].press()
                    still(p, noise, 2500)
                end
                if finish("switches pressed to bring every part to " .. target) then return nil end
            end
        end
    end
    local swapWhy = A.swapTry(c, p, noise, root, rootValues, effects, common, consts, back, budget, spent)
    if swapWhy == nil then return nil end
    return string.format("%d parts, %s, %d tried; %s", #parts, single and "one control each" or "switches", tried, swapWhy)
end

-- ── parts that change places ──
-- A puzzle whose actions alone set no part, but one press marks a part (a value most actions change, each in its own
-- way: the part chosen) and a second moves it: the script's answer, laid out by the parts' own numbers, is a new order
-- of the values the parts hold now. Each place is matched to the action that chooses it by pressing a first place
-- and then each other in turn (what two presses change are the two places); then each place in turn is given the
-- value the answer asks for, from a place not yet set that holds it.
function A.swapTry(c, p, noise, root, rootValues, effects, common, consts, back, budget, spent)
    if not next(common or {}) then return "no part chosen by a press" end
    -- (One action for each choice: the actions whose chosen value differs.)
    local choosers, byChoice = {}, {}
    for _, e in ipairs(effects) do
        if #e.parts == 0 and not e.act.key then
            local keyParts = {}
            for path in pairs(common) do if e.diff[path] ~= nil then keyParts[#keyParts + 1] = path .. "=" .. tostring(e.diff[path]) end end
            order(keyParts)
            local key = table.concat(keyParts, ";")
            if key ~= "" and not byChoice[key] then
                byChoice[key] = true
                choosers[#choosers + 1] = e
            end
        end
    end
    if #choosers < 2 then return "fewer than two places to choose" end
    -- (The layouts the answer may take, each a test of which paths it places and what it wants there.)
    local layouts = {}
    for _, l in ipairs(consts) do
        layouts[#layouts + 1] = function(nums) return nums[#nums] and l[nums[#nums]] end
    end
    for _, g in ipairs(answerGrids(c)) do
        layouts[#layouts + 1] = function(nums) local a, b = nums[#nums - 1], nums[#nums] return a and b and g[b] and g[b][a] end
        layouts[#layouts + 1] = function(nums) local a, b = nums[#nums - 1], nums[#nums] return a and b and g[a] and g[a][b] end
    end
    -- (A layout fits a field of the parts (the paths alike but for their numbers) where the values it places there now
    -- are the ones it asks for, in another order.)
    local fitting = {}
    for _, lay in ipairs(layouts) do
        local groups = {}
        for path, v in pairs(rootValues) do
            if not common[path] then
                local w = lay(lastNumbers(path))
                if w ~= nil then
                    local shape = path:gsub("%.%d+", ".#")
                    local g = groups[shape]
                    if not g then g = { have = {}, want = {}, paths = {}, wants = {} } groups[shape] = g end
                    w = tostring(w)
                    g.have[v] = (g.have[v] or 0) + 1
                    g.want[w] = (g.want[w] or 0) + 1
                    g.paths[#g.paths + 1] = path
                    g.wants[path] = w
                end
            end
        end
        for _, g in pairs(groups) do
            local same, wrong = #g.paths >= 2, 0
            for v, n in pairs(g.have) do if g.want[v] ~= n then same = false end end
            for w, n in pairs(g.want) do if g.have[w] ~= n then same = false end end
            for _, path in ipairs(g.paths) do if rootValues[path] ~= g.wants[path] then wrong = wrong + 1 end end
            if same and wrong > 0 then fitting[#fitting + 1] = { paths = g.paths, wants = g.wants } end
        end
    end
    if #fitting == 0 then return "no answer is a new order of the parts' values" end
    local function press(e) act(e.act) budget.n = budget.n + 1 end
    -- (Which place each chooser chooses: the first chooser pressed, then each other; the paths the two presses change
    -- are their places, the first's the one found every time.)
    local placed = {}
    for _, f in ipairs(fitting) do for _, path in ipairs(f.paths) do placed[path] = true end end
    local function moved()
        local _, now = still(p, noise, 2500)
        local out = {}
        for path in pairs(placed) do if now[path] ~= rootValues[path] then out[#out + 1] = path end end
        return out
    end
    local first, seenWith, placeOf = choosers[1], {}, {}
    -- (Where the value chosen is the place's own numbers (its column and row), each chooser is matched to the place
    -- so numbered, with no presses.)
    local function sortedNums(list)
        local s = {}
        for _, n in ipairs(list) do s[#s + 1] = n end
        for i = 2, #s do
            local v, j = s[i], i - 1
            while j >= 1 and s[j] > v do s[j + 1] = s[j] j = j - 1 end
            s[j + 1] = v
        end
        return table.concat(s, ",")
    end
    -- (The chosen value's paths: those of the changes most presses make that take many whole numbers, in the order of
    -- their paths.)
    local choicePaths = {}
    for path in pairs(common) do
        local seenN, n = {}, 0
        for _, e in ipairs(choosers) do
            local v = tonumber(e.diff[path])
            if v and v == math.floor(v) and not seenN[v] then seenN[v] = true n = n + 1 end
        end
        if n >= 3 then choicePaths[#choicePaths + 1] = path end
    end
    sortWith(choicePaths, pathLess)
    local best, bestCount = {}, -1
    for _, flip in ipairs({ false, true }) do
        local byNums = {}
        for _, e in ipairs(choosers) do
            local nums = {}
            for _, path in ipairs(choicePaths) do nums[#nums + 1] = tonumber(e.diff[path]) or tonumber(rootValues[path]) end
            if #nums >= 1 and #nums <= 2 then
                if flip and #nums == 2 then nums[1], nums[2] = nums[2], nums[1] end
                byNums[table.concat(nums, ",")] = e
            end
        end
        local got, count = {}, 0
        for path in pairs(placed) do
            local nums = lastNumbers(path)
            local key = #choicePaths >= 2 and nums[#nums - 1] and (nums[#nums - 1] .. "," .. nums[#nums]) or tostring(nums[#nums])
            if byNums[key] then got[path] = byNums[key] count = count + 1 end
        end
        if count > bestCount then best, bestCount = got, count end
    end
    placeOf = best
    local matched = bestCount
    local need = 0
    for _ in pairs(placed) do need = need + 1 end
    if matched * 2 < need then
        placeOf = {}
    for i = 2, #choosers do
        if spent() then return "budget spent finding the places" end
        back(root)
        press(first)
        still(p, noise, 1000)
        press(choosers[i])
        if solvedNow() then A.searchNote = "found as places changed" return nil end
        seenWith[i] = moved()
    end
    local count = {}
    for _, list in pairs(seenWith) do for _, path in ipairs(list) do count[path] = (count[path] or 0) + 1 end end
    local firstPlace, most = nil, 0
    for path, n in pairs(count) do if n > most or (n == most and firstPlace and path < firstPlace) then firstPlace, most = path, n end end
    if not firstPlace or most < 2 then return "two presses change no two places" end
    placeOf[firstPlace] = first
    for i, list in pairs(seenWith) do
        if #list == 2 then
            local other = list[1] == firstPlace and list[2] or list[2] == firstPlace and list[1] or nil
            if other and not placeOf[other] then placeOf[other] = choosers[i] end
        end
    end
    end
    -- (Each place given its value: from a place not yet set that holds it, the nearer in its numbers first.)
    local function near(a, b)
        local x, y = lastNumbers(a), lastNumbers(b)
        local d = 0
        for k = 1, math.max(#x, #y) do d = d + math.abs((x[k] or 0) - (y[k] or 0)) end
        return d
    end
    -- (Places laid out in a grid with no chooser among the actions tried: their point on the screen worked out from
    -- the places whose chooser is known, column and row each a straight line of the place's two numbers.)
    local pts = {}
    for path, e in pairs(placeOf) do
        local nums = lastNumbers(path)
        if #nums >= 2 and e.act.x then pts[#pts + 1] = { nums[#nums - 1], nums[#nums], e.act.x, e.act.y } end
    end
    local function fit(ix, iv)
        local n, sx, sy, sxx, sxy = #pts, 0, 0, 0, 0
        for _, q in ipairs(pts) do sx, sy, sxx, sxy = sx + q[ix], sy + q[iv], sxx + q[ix] * q[ix], sxy + q[ix] * q[iv] end
        local den = n * sxx - sx * sx
        if den == 0 then return nil end
        local b = (n * sxy - sx * sy) / den
        local a = (sy - b * sx) / n
        local err = 0
        for _, q in ipairs(pts) do err = err + math.abs(a + b * q[ix] - q[iv]) end
        return a, b, err / n
    end
    if #pts >= 3 then
        local best
        for _, way in ipairs({ { 1, 2 }, { 2, 1 } }) do
            local ax, bx, ex = fit(way[1], 3)
            local ay, by, ey = fit(way[2], 4)
            if ax and ay and ex < 4 and ey < 4 and (not best or ex + ey < best.e) then
                best = { ax = ax, bx = bx, ay = ay, by = by, e = ex + ey, way = way }
            end
        end
        if best then
            for path in pairs(placed) do
                local nums = lastNumbers(path)
                if not placeOf[path] and #nums >= 2 then
                    local pair = { nums[#nums - 1], nums[#nums] }
                    local x = best.ax + best.bx * pair[best.way[1]]
                    local y = best.ay + best.by * pair[best.way[2]]
                    placeOf[path] = { act = { x = math.floor(x + 0.5), y = math.floor(y + 0.5) } }
                end
            end
        end
    end
    local known, report = 0, ""
    for _ in pairs(placeOf) do known = known + 1 end
    for _, f in ipairs(fitting) do
        if spent() then return "budget spent moving the places" end
        back(root)
        local now = {}
        for _, path in ipairs(f.paths) do now[path] = rootValues[path] end
        local fixed = {}
        local list = sortWith({ unpack(f.paths) }, pathLess)
        for pass = 1, 2 do
        for _, target in ipairs(list) do
            if spent() then return "budget spent moving the places" end
            if now[target] ~= f.wants[target] then
                local froms = {}
                for _, q in ipairs(list) do
                    if q ~= target and not fixed[q] and now[q] == f.wants[target] and placeOf[q] then froms[#froms + 1] = q end
                end
                sortWith(froms, function(a, b) return near(a, target) < near(b, target) end)
                local set = false
                for k, q in ipairs(froms) do
                    if not placeOf[target] or (pass == 1 and k > 4) then break end
                    press(placeOf[q])
                    still(p, noise, 1000)
                    press(placeOf[target])
                    local _, vals = still(p, noise, 2500)
                    for _, path in ipairs(f.paths) do now[path] = vals[path] end
                    if now[target] == f.wants[target] then set = true break end
                end
                -- (A place that could not be given its value is left, and the next tried.)
                if set then fixed[target] = true end
            else
                fixed[target] = true
            end
        end
        end
        still(p, noise, 2500)
        if solvedNow() then A.searchNote = "places changed to the script's answer as its parts are numbered" return nil end
        local wrongNow, wrongFirst = 0, 0
        for _, path in ipairs(f.paths) do
            if now[path] ~= f.wants[path] then wrongNow = wrongNow + 1 end
            if rootValues[path] ~= f.wants[path] then wrongFirst = wrongFirst + 1 end
        end
        report = report .. string.format("; %d of %d places wrong, from %d", wrongNow, #f.paths, wrongFirst)
    end
    return string.format("places changed: %d choosers, %d places known, no solve%s", #choosers, known, report)
end
end)()
