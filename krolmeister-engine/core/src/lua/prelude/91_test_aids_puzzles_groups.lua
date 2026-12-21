-- Part of the Krolmeister Project (2019-2026).
-- ── test aids: the general puzzle test, groups of puzzles judged together and apps with no goal ─────
PuzzleAid = PuzzleAid or {}
;(function()
local A = PuzzleAid
local backing, field = A.backing, A.field

-- ── a phone app with no goal of its own ──
-- A scene that includes the phone's globals is an app of the phone. Where neither its script nor its kind's holds a
-- word that marks a win or a solve (other than the OnDone of its timers and controls) and neither sets a flag whose
-- name says so, the app (a camera, a call, messages, hints, a diary, a gallery, an alarm) has no goal to judge.
local GOAL_WORDS = { "won", "win", "Won", "Win", "WIN", "solved", "Solved", "isSolved", "puzzleSolved", "complete", "Complete",
                     "finished", "Finished" }
local SOLVE_NAMES = { "solved", "won", "_win", "complete", "finish", "beat" }
function A.phoneApp(scene, kind)
    local w = A.words(scene or "")
    local phone = false
    for name in pairs(w) do
        if name:match("^Phone[Gg]lobals") then phone = true break end
    end
    if not phone then return false end
    for _, name in ipairs({ scene, kind }) do
        local words = A.words(name or "")
        for _, m in ipairs(GOAL_WORDS) do if words[m] then return false end end
        -- (A name that holds a win as a part of it, as a scene gone to on a win is named, is a goal too; a window is not.)
        for word in pairs(words) do
            local s = word .. "_"
            if s:find("Win[^a-z]") or s:find("WIN[^A-Z]") or s:find("Won[^a-z]") then return false end
        end
        local _, sets = A.scriptFlags(name or "")
        for f in pairs(sets) do
            local low = f:lower()
            for _, s in ipairs(SOLVE_NAMES) do if low:find(s, 1, true) then return false end end
        end
    end
    return true
end
-- ── the text constants of each function of a compiled script ──
-- (Lua 5.1's form: one set for each function within, of the names it reads from a table by a constant key.)
function A.functionStrings(code)
    local out = {}
    if type(code) ~= "string" or code:sub(1, 4) ~= "\27Lua" or code:byte(5) ~= 0x51 then return out end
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
    local function fn()
        str()
        uint(intSize) uint(intSize)
        pos = pos + 4
        local nIns = uint(intSize)
        local insAt = pos
        pos = pos + 4 * nIns
        local k = {}
        for i = 1, uint(intSize) do
            if i % 500 == 0 and coroutine.running() then coroutine.yield() end
            local t = code:byte(pos)
            pos = pos + 1
            if t == 1 then pos = pos + 1
            elseif t == 3 then pos = pos + numSize
            elseif t == 4 then k[i - 1] = str() end
        end
        -- (The names read from a table by a constant key: GETTABLE with its key a constant.)
        local set = {}
        for i = 0, nIns - 1 do
            if i % 2000 == 1999 and coroutine.running() then coroutine.yield() end
            local at = insAt + 4 * i
            local b1, b2, b3, b4 = code:byte(at, at + 3)
            if b1 % 64 == 6 then
                local cc = math.floor(b2 / 64) + b3 * 4 + (b4 % 2) * 1024
                cc = cc % 512
                if cc >= 256 and type(k[cc - 256]) == "string" then set[k[cc - 256]] = true end
            end
        end
        out[#out + 1] = set
        for _ = 1, uint(intSize) do fn() end
        local nLines = uint(intSize)
        pos = pos + intSize * nLines
        for _ = 1, uint(intSize) do str() uint(intSize) uint(intSize) end
        for _ = 1, uint(intSize) do str() end
    end
    -- (Worked in steps, the game given a frame between them, where it is asked from within a solver's play.)
    local co = coroutine.create(fn)
    while true do
        local ok, why = coroutine.resume(co)
        if not ok then A.parseError = why end
        if not ok or coroutine.status(co) == "dead" then break end
        if coroutine.running() then A.wait(1) end
    end
    return out
end
-- (Every function of the scripts of the package whose bytes hold the text given, as the sets of strings each holds,
-- with its script's name.)
function A.allFunctionStrings(holding)
    A.funcStrings = A.funcStrings or {}
    if A.funcStrings[holding] then return A.funcStrings[holding] end
    local out, seen = {}, {}
    local names = {}
    local ok, list = pcall(krol.archive_names, "ciftree", 3)
    if ok and type(list) == "table" then for _, n in ipairs(list) do names[#names + 1] = n end end
    local ok2, loose = pcall(krol.archive_names)
    if ok2 and type(loose) == "table" then
        for _, f in ipairs(loose) do local stem = f:match("^(.*)%.[Cc][Ii][Ff]$") if stem then names[#names + 1] = stem end end
    end
    for i, n in ipairs(names) do
        if i % 100 == 0 and coroutine.running() then A.wait(1) end
        local key = string.upper(n)
        if not seen[key] then
            seen[key] = true
            local okd, code = pcall(krol.data, n)
            if okd and type(code) == "string" and code:find(holding, 1, true) then
                for _, set in ipairs(A.functionStrings(code)) do out[#out + 1] = { script = key, set = set } end
            end
        end
    end
    A.funcStrings[holding] = out
    return out
end

-- ── a player of recordings: judged only where the game reads what was heard as a completion ──
-- A player's goal is that its tracks be heard, the flags its parts name set. That is the game's own report of a
-- completion only where a function of the game's scripts, other than the player's scene's and its kind's, reads those
-- flags together, with others of their kind (what is heard counted as one): the flags of the player that such a
-- function reads, the most of them that any one reads, are its goal. A player whose flags no script reads together
-- has no goal of its own to judge.
-- (The flags the player's tracks name, in the table it was made with and in what it made: a track not yet there to be
-- played has its parts only in the first.)
local function playerFlags(c)
    local p = backing(c and c.made)
    if type(p) ~= "table" or type(rawget(p, "tracks")) ~= "table" or type(rawget(p, "controls")) ~= "table" then return nil end
    local flags, have = {}, {}
    for _, from in ipairs({ backing(c.input), p }) do
        local tracks = type(from) == "table" and from.tracks
        for _, t in ipairs(type(tracks) == "table" and tracks or {}) do
            t = backing(t)
            if type(t) == "table" and type(t.library) == "table" then
                for _, part in ipairs(t.library) do
                    for _, f in ipairs({ part.beginFlag, part.endFlag }) do
                        if type(f) == "string" and f ~= "" and not have[f] then have[f] = true flags[#flags + 1] = f end
                    end
                end
            end
        end
    end
    return #flags > 0 and flags or nil
end
function A.heardReadTogether(c)
    local flags = playerFlags(c)
    if not flags then return nil end
    local own = { [string.upper(tostring(A.scene))] = true, [string.upper(tostring(A.kind))] = true }
    local best
    local scanned = {}
    for _, f in ipairs(flags) do
        for _, fs in ipairs(A.allFunctionStrings(f)) do
            if not own[fs.script] and not scanned[fs.set] then
                scanned[fs.set] = true
                local read = {}
                for _, g in ipairs(flags) do if fs.set[g] then read[#read + 1] = g end end
                local kin = 0
                for s in pairs(fs.set) do if s:find("Done", 1, true) or s:find("DONE", 1, true) then kin = kin + 1 end end
                if kin >= 2 and #read >= math.min(2, #flags) and (not best or #read > #best) then
                    best = read
                end
            end
        end
    end
    return best
end
local function playerKind()
    for _, k in ipairs(A.kinds or {}) do if k.name == "a player of recordings" then return k end end
end
A.heardTogether = A.heardTogether or setmetatable({}, { __mode = "k" })
local pk = playerKind()
if pk and not pk.groupsChecked then
    pk.groupsChecked = true
    pk.won = function(c)
        local goal = A.heardTogether[c]
        if not goal then return false end
        for _, f in ipairs(goal) do if not A.isSet(A.storeValueOf(f)) then return false end end
        return true, "every track the game counts as heard (" .. table.concat(goal, ",") .. " set; the game reads them together)"
    end
    local solve = pk.solve
    pk.solve = function(c)
        A.heardTogether[c] = A.heardReadTogether(c)
        if not A.heardTogether[c] then
            return "uncovered a player of recordings with no goal of its own: no script of the game reads the flags its tracks set together as a completion"
        end
        -- (A track the game counts that is not there to be played in this state: played again with the wider state.)
        local made = {}
        for _, tr in ipairs(backing(c.made).tracks or {}) do
            for _, part in ipairs(type(tr) == "table" and tr.library or {}) do
                if part.beginFlag then made[part.beginFlag] = true end
                if part.endFlag then made[part.endFlag] = true end
            end
        end
        for _, f in ipairs(A.heardTogether[c]) do
            if not made[f] then return "stuck a track the game counts was not made in this state (" .. f .. ")" end
        end
        return solve(c)
    end
end
-- (A name's value in the game's stores: the brain's element of that name, else the first store that has it set.)
function A.storeValueOf(name)
    local el = KrolBoot.brain and KrolBoot.brain.elements[string.upper(name)]
    if el then
        local ok, v = pcall(function() return Brain[name] end)
        if ok and v ~= nil then return v end
        return el.value
    end
    local found
    for _, s in ipairs(A.stores and A.stores() or {}) do
        local ok, v = pcall(function() return s.t[name] end)
        if ok and A.isSet(v) then return v end
        if ok and v ~= nil then found = v end
    end
    return found
end

-- ── buttons that each turn over a listed set of parts, then a control that tests them ──
-- The table the puzzle was made with lists its buttons, each with a list of the numbers of the parts it turns over;
-- what it made keeps the parts (each with a value of two, true or false) and a button of its own for each, with its
-- place. The script tests the parts once another control of its own sets things going (a bar run along them, a
-- lever). The presses that bring every part to one value are worked out over two values (each button pressed once
-- or not at all); each is pressed, then each other control of the puzzle's is tried in turn and the game run on until
-- it reports the solve or is still again, first for every part false, then for every part true.
local function recordOf(x)
    x = backing(x)
    if type(x) ~= "table" then return nil end
    if (rawget(x, "kind") == "NavLogic" or rawget(x, "kind") == "Hotspot") and x.onScreen then return x end
    for _, v in next, x do
        local b = backing(v)
        if type(b) == "table" and (rawget(b, "kind") == "NavLogic" or rawget(b, "kind") == "Hotspot") and b.onScreen then return b end
    end
end
local function toggleBoard(c)
    local input, made = backing(c.input), backing(c.made)
    if type(input) ~= "table" or type(made) ~= "table" then return nil end
    -- (The parts: a list of the made table's whose entries share a field that is true or false.)
    local parts, flag
    for _, v in next, made do
        v = backing(v)
        if type(v) == "table" and #v >= 3 and type(backing(v[1])) == "table" then
            for name, x in next, backing(v[1]) do
                if type(name) == "string" and type(x) == "boolean" then
                    local all = true
                    for _, e in ipairs(v) do if type(backing(e)[name]) ~= "boolean" then all = false break end end
                    if all then parts, flag = v, name break end
                end
            end
        end
        if parts then break end
    end
    if not parts then return nil end
    -- (The buttons: a list of the input's whose entries each hold a list of part numbers (a number with no part turns
    -- nothing over), and a list of the made
    -- table's as long, each entry with a place to press.)
    local lists, field_
    for _, v in next, input do
        v = backing(v)
        if type(v) == "table" and #v >= 2 and type(backing(v[1])) == "table" then
            for name, x in next, backing(v[1]) do
                if type(name) == "string" and type(x) == "table" and #x >= 1 and type(x[1]) == "number" then
                    local all = true
                    for _, e in ipairs(v) do
                        local l = backing(e)[name]
                        if type(l) ~= "table" then all = false break end
                        for _, n in ipairs(l) do if type(n) ~= "number" or n < 1 or n ~= math.floor(n) then all = false end end
                    end
                    if all then lists, field_ = v, name break end
                end
            end
        end
        if lists then break end
    end
    if not lists or #lists > 20 then return nil end
    local presses
    for _, v in next, made do
        v = backing(v)
        if type(v) == "table" and v ~= parts and #v == #lists then
            local all = true
            for _, e in ipairs(v) do if not recordOf(e) then all = false break end end
            if all then presses = v break end
        end
    end
    if not presses then return nil end
    return parts, flag, lists, field_, presses
end
-- (The buttons to press, each once, that bring every part to `want`: by trying each choice of buttons, fewest first.)
local function toggleChoice(parts, flag, lists, field_, want)
    local n = #lists
    local best
    for mask = 0, 2 ^ n - 1 do
        local now = {}
        for i, p in ipairs(parts) do now[i] = backing(p)[flag] end
        local count, m = 0, mask
        for b = 1, n do
            if m % 2 == 1 then
                count = count + 1
                for _, k in ipairs(backing(lists[b])[field_]) do if k <= #parts then now[k] = not now[k] end end
            end
            m = math.floor(m / 2)
        end
        local ok = true
        for i = 1, #parts do if now[i] ~= want then ok = false break end end
        if ok and (not best or count < best.count) then best = { mask = mask, count = count } end
        if mask % 512 == 511 then A.breathe(1) end
    end
    return best
end
-- (A rectangle's sides, or nil.)
local function sides(r)
    if type(r) ~= "table" and type(r) ~= "userdata" then return nil end
    local ok, l, tp, rt, b = pcall(function() return r.left, r.top, r.right, r.bottom end)
    if ok and type(l) == "number" and type(rt) == "number" and rt > l and b > tp then return l, tp, rt, b end
end
-- (A part's place: the rectangle among its fields that is smallest, as a hit area within its picture's.)
local function partRect(p)
    local best, area
    for _, v in next, backing(p) do
        local l, t, r, b = sides(v)
        if l and (not area or (r - l) * (b - t) < area) then best, area = { l, t, r, b }, (r - l) * (b - t) end
    end
    return best
end
-- (A piece of the puzzle that moves across the parts: a table of the made one's holding a rectangle (its size) and
-- a transformer whose move places it.)
local function moverOf(made)
    for _, v in next, backing(made) do
        v = backing(v)
        if type(v) == "table" and not rawget(v, "kind") then
            local tr = v.transformer
            local l = sides(v.rect)
            local ok, at = pcall(function() return tr.translate.x end)
            if l and ok and type(at) == "number" then return v, tr end
        end
    end
end
-- (The choices of buttons, each as the value every part has after it: all of them, from the parts as they are now.)
local function toggleStates(parts, flag, lists, field_)
    local out = {}
    for mask = 0, 2 ^ #lists - 1 do
        local now, m = {}, mask
        for i, p in ipairs(parts) do now[i] = backing(p)[flag] end
        for b = 1, #lists do
            if m % 2 == 1 then
                for _, k in ipairs(backing(lists[b])[field_]) do if k <= #parts then now[k] = not now[k] end end
            end
            m = math.floor(m / 2)
        end
        out[mask] = now
    end
    return out
end
-- The piece set going and steered past the parts: while it moves, the parts in its way (those its rectangle, carried
-- on a little in the way it is moving, meets) are each brought to `want` by the fewest presses from the buttons'
-- presses so far, until the game reports the solve or the piece stops.
local function steer(c, parts, flag, lists, field_, presses, mover, tr, want, go)
    local base = toggleStates(parts, flag, lists, field_)
    local pressed = 0
    local rects = {}
    for i, p in ipairs(parts) do rects[i] = partRect(p) end
    local l, t, r, b = sides(mover.rect)
    local w, h = r - l, b - t
    local lastX, lastY = tr.translate.x, tr.translate.y
    local vx, vy = 0, 0
    local function inWay(x0, y0, x1, y1)
        local out = {}
        for i, pr in ipairs(rects) do
            if pr and pr[1] < x1 and pr[3] > x0 and pr[2] < y1 and pr[4] > y0 then out[#out + 1] = i end
        end
        return out
    end
    local function bring(way)
        local best, cost
        for mask, state in pairs(base) do
            local ok = true
            for _, i in ipairs(way) do if state[i] ~= want then ok = false break end end
            if ok then
                local d, x, y = 0, mask, pressed
                for _ = 1, #lists do if x % 2 ~= y % 2 then d = d + 1 end x, y = math.floor(x / 2), math.floor(y / 2) end
                if not cost or d < cost then best, cost = mask, d end
            end
        end
        if not best then return false end
        local x, y = best, pressed
        for i = 1, #lists do
            if x % 2 ~= y % 2 then A.press(recordOf(presses[i]), "button " .. i) A.wait(120) end
            x, y = math.floor(x / 2), math.floor(y / 2)
        end
        pressed = best
        return true
    end
    -- (Before it moves: what lies about it, as far as its own size again either way.)
    local cx, cy = tr.translate.x, tr.translate.y
    bring(inWay(cx - w, cy - h / 2, cx + w, cy + h / 2))
    A.press(go.rec, "the control that sets the piece going")
    local still, waited = 0, 0
    while waited < 300000 do
        A.wait(100)
        waited = waited + 100
        if krol_puzzle_judge():sub(1, 6) == "solved" then return true end
        local x, y = tr.translate.x, tr.translate.y
        local dx, dy = x - lastX, y - lastY
        if dx ~= 0 or dy ~= 0 then vx, vy, still = dx, dy, 0 else still = still + 1 end
        lastX, lastY = x, y
        if still > 30 and waited > 3000 then return false end
        local ax, ay = x + vx * 6, y + vy * 6
        local x0, x1 = math.min(x, ax) - w / 2, math.max(x, ax) + w / 2
        local y0, y1 = math.min(y, ay) - h / 2, math.max(y, ay) + h / 2
        bring(inWay(x0, y0, x1, y1))
    end
    return false
end

table.insert(A.kinds, 1, {
    name = "buttons that each turn over a listed set of parts, then a control that tests them",
    fits = function(c) return toggleBoard(c) ~= nil end,
    solve = function(c)
        local parts, flag, lists, field_, presses = toggleBoard(c)
        local own = {}
        for _, e in ipairs(presses) do own[recordOf(e)] = true end
        -- (A piece that moves across the parts: steered past them, for each value of the parts in turn.)
        local mover, tr = moverOf(c.made)
        if mover then
            local k = A.streamOf(c.made)
            for _, want in ipairs({ false, true }) do
                A.until_(function()
                    for _, cl in ipairs(A.clickables()) do
                        if cl.stream == k and not own[cl.r] and not A.wayOut(cl.r) then return true end
                    end
                end, 20000)
                local go
                for _, cl in ipairs(A.clickables()) do
                    if cl.stream == k and not own[cl.r] and not A.wayOut(cl.r) then go = cl break end
                end
                if not go then return "stuck no control to set the piece going" end
                if steer(c, parts, flag, lists, field_, presses, mover, tr, want, go) then return end
                A.until_(function() return false end, 8000)
            end
            return "stuck the piece was not steered past the parts"
        end
        for _, want in ipairs({ false, true }) do
            local choice = toggleChoice(parts, flag, lists, field_, want)
            if choice then
                local m = choice.mask
                for b = 1, #lists do
                    if m % 2 == 1 then
                        A.press(recordOf(presses[b]), "button " .. b)
                        A.wait(400)
                    end
                    m = math.floor(m / 2)
                end
                -- (Each other control of the puzzle's own stream, tried in turn, the game run on a long while.)
                local k = A.streamOf(c.made)
                local tried = {}
                for _ = 1, 6 do
                    local go
                    for _, cl in ipairs(A.clickables()) do
                        if cl.stream == k and not own[cl.r] and not tried[cl.r] and not A.wayOut(cl.r) then go = cl break end
                    end
                    if not go then break end
                    tried[go.r] = true
                    A.press(go.rec, "the control that tests the parts")
                    if A.until_(function() return krol_puzzle_judge():sub(1, 6) == "solved" end, 180000) then return end
                end
                -- (Not solved so: the parts brought back to how they were for the other value.)
                m = choice.mask
                for b = 1, #lists do
                    if m % 2 == 1 then A.press(recordOf(presses[b]), "button " .. b) A.wait(400) end
                    m = math.floor(m / 2)
                end
            end
        end
        return "stuck no choice of buttons and control brought the solve"
    end,
})

-- ── the order things are tried in ──
-- The places of the puzzle's own records (reached from what its maker made, through its tables and the values its
-- functions hold) are tried first, in the order the records were made, so that a solve of one action is met before
-- the other actions have been tried; the rest follow as they were.
local ownRecords = setmetatable({}, { __mode = "k" })
local function ownOf(c)
    if ownRecords[c] then return ownRecords[c] end
    -- (Breadth first, so each table is reached by its shortest way: tables' values and the values functions hold.)
    local set, seen, queue, head = {}, {}, { { backing(c.made), 0 } }, 1
    while queue[head] do
        local x, d = queue[head][1], queue[head][2]
        head = head + 1
        if not seen[x] then
            seen[x] = true
            local function add(v)
                v = backing(v)
                if (type(v) == "table" or type(v) == "function") and not seen[v] then queue[#queue + 1] = { v, d + 1 } end
            end
            if type(x) == "table" then
                local ok, k = pcall(function() return x.kind end)
                if ok and (k == "NavLogic" or k == "Hotspot") then set[x] = true end
                if d < 6 then for _, v in next, x do add(v) end end
            elseif d < 6 and A.scriptFunction(x) then
                for i = 1, 255 do
                    local name, v = debug.getupvalue(x, i)
                    if name == nil then break end
                    add(v)
                end
            end
        end
        if head % 2000 == 0 and coroutine.running() then A.wait(1) end
        if head > 40000 then break end
    end
    ownRecords[c] = set
    return set
end
local actions = A.actions
function A.actions(c)
    local list = actions(c)
    if not c or not c.made then return list end
    local own = ownOf(c)
    -- (A place not among them made since they were found: found again.)
    for _, cl in ipairs(A.clickables()) do
        if not own[cl.r] and not (A.notOwn or {})[cl.r] then
            ownRecords[c] = nil
            own = ownOf(c)
            A.notOwn = A.notOwn or setmetatable({}, { __mode = "k" })
            for _, d in ipairs(A.clickables()) do if not own[d.r] then A.notOwn[d.r] = true end end
            break
        end
    end
    local at = {}
    local places = A.clickables()
    for _, cl in ipairs(places) do
        if own[cl.r] then
            local x, y = A.uncovered(places, cl)
            at[x .. "," .. y] = at[x .. "," .. y] or cl.made or 0
        end
    end
    local first, rest = {}, {}
    for _, a in ipairs(list) do
        local m = not a.key and not a.x2 and not a.item and at[a.x .. "," .. a.y]
        if m then first[#first + 1] = { a = a, m = m } else rest[#rest + 1] = a end
    end
    A.sortBy(first, function(p, q) return p.m < q.m end)
    local out = {}
    for _, f in ipairs(first) do out[#out + 1] = f.a end
    for _, a in ipairs(rest) do out[#out + 1] = a end
    return out
end

-- ── clocks set one by one in their own scenes, then run free together to twelve ──
-- The kind's script keeps a list of its clocks (`clockData`: each one's save key and the speed it runs free at). Each
-- clock is set in a scene of its own (a clock made with places that move it forward and back, five minutes a press,
-- its time saved under its key); a scene with a lever (its table's `buttonData`) runs every clock free to twelve,
-- each at its speed, and is won where all of them come to twelve at once: where (720 - minutes) / speed is the same
-- for every clock. A whole number of seconds is chosen that every clock can run for from a time on its dial; each clock
-- is gone to and set to its time by its own places, then the scene with the lever is gone to and its lever pulled. The
-- things the clocks' scenes look for that a route brings on the way (an item placed, an item got) are given first.
local function scriptsIncluding(kind)
    local names, out, seen = {}, {}, {}
    local ok, list = pcall(krol.archive_names, "ciftree", 3)
    if ok and type(list) == "table" then for _, n in ipairs(list) do names[#names + 1] = n end end
    for i, n in ipairs(names) do
        if i % 200 == 0 and coroutine.running() then A.wait(1) end
        local key = string.upper(n)
        if not seen[key] then
            seen[key] = true
            local okd, code = pcall(krol.data, n)
            if okd and type(code) == "string" and code:sub(1, 4) == "\27Lua" and code:upper():find(string.upper(kind), 1, true) then
                out[#out + 1] = n
            end
        end
    end
    return out
end
local function clockList()
    local g = A.globals and A.globals() or {}
    local list = rawget(g, "clockData") or rawget(_G, "clockData")
    if type(list) ~= "table" or #list < 2 then return nil end
    for _, d in ipairs(list) do
        if type(d) ~= "table" or type(d.saveKey) ~= "string" or type(d.freeRunSpeed) ~= "number" then return nil end
    end
    return list
end
-- (The minutes each clock is set to: for the largest whole number of seconds T that each clock can run for, 720 less
-- its speed times T, a multiple of five from 0 up.)
local function clockTargets(list)
    for T = 720, 1, -1 do
        local ok, out = true, {}
        for _, d in ipairs(list) do
            local m = 720 - d.freeRunSpeed * T
            if m < 0 or m % 5 ~= 0 then ok = false break end
            out[d.saveKey] = m % 720
        end
        if ok then return out, T end
    end
end
local function madeIn(maker, scene)
    for i = #A.made, 1, -1 do
        local e = A.made[i]
        if e.maker == maker and string.upper(tostring(e.scene)) == string.upper(scene) then return e end
    end
end
local function goTo(scene)
    krol_debug_scene(scene, "")
    A.until_(function() return string.upper(tostring(Scene and Scene.name)) == string.upper(scene) end, 5000)
    A.wait(1500)
end
-- (A name of the brain worked out from others brought true by what a route brings on the way: its working-out run,
-- the names it reads noted, and the first of them that is an item got or placed, kept and not yet so, made so, until
-- it answers true or nothing more can be brought.)
function A.bringBrain(name)
    local el = KrolBoot.brain and KrolBoot.brain.elements[string.upper(name)]
    if not el or el.writable or type(el.f) ~= "function" then return false end
    local mt = debug.getmetatable(Brain)
    local index = mt and mt.__index
    if type(index) ~= "function" then return false end
    for _ = 1, 12 do
        local reads = {}
        mt.__index = function(t, k) reads[#reads + 1] = k return index(t, k) end
        local ok, yes = pcall(el.f)
        mt.__index = index
        if ok and yes then
            if el.cached then el.value = 2 end
            return true
        end
        local brought = false
        for _, k in ipairs(reads) do
            local r = type(k) == "string" and KrolBoot.brain.elements[string.upper(k)]
            if r and r.writable and r.value ~= 1 and (k:match("^Placed_") or k:match("^Got_")) then
                r.value = 1
                brought = true
                break
            end
        end
        if not brought then return false end
    end
    return false
end

table.insert(A.kinds, 1, {
    name = "clocks set one by one in their own scenes, then run free together to twelve",
    fits = function(c)
        local g = A.globals and A.globals() or {}
        return clockList() ~= nil and type(rawget(g, "MakeClock")) == "function" and type(rawget(g, "MakeTime")) == "function"
    end,
    solve = function(c)
        local list = clockList()
        local targets, T = clockTargets(list)
        if not targets then return "stuck no time every clock can run for" end
        local scenes = scriptsIncluding("MakeClock")
        for _, s in ipairs(scriptsIncluding("MakeTime")) do scenes[#scenes + 1] = s end
        local clocks, levers = {}, {}
        for _, s in ipairs(scenes) do
            local w = A.words(s)
            if w.Summary and w.AdvanceHotspot and w.MakeClock then clocks[#clocks + 1] = s end
            if w.Summary and w.buttonData and w.MakeTime then levers[#levers + 1] = s end
        end
        -- (What the route brings on the way to the clocks: the items placed and got that their scenes read.)
        for _, s in ipairs(clocks) do
            local reads = A.scriptFlags(s)
            for f in pairs(reads) do
                if A.storeOf[f] == "Brain" and (f:match("^Placed_") or f:match("^Got_")) then A.brainSet(f) end
            end
            for f in pairs(reads) do
                if A.storeOf[f] == "Brain" then A.bringBrain(f) end
            end
        end
        for _, s in ipairs(levers) do
            local reads = A.scriptFlags(s)
            for f in pairs(reads) do
                if A.storeOf[f] == "Brain" and f:match("^Placed_") then A.brainSet(f) end
            end
        end
        local set = {}
        for _, s in ipairs(clocks) do
            goTo(s)
            local e = madeIn("MakeClock", s)
            local clock, input = e and backing(e.made), e and backing(e.input)
            if clock and input and targets[input.saveKey] and not set[input.saveKey] then
                local want = targets[input.saveKey]
                local fore, back = input.AdvanceHotspot, input.RecedeHotspot
                for _ = 1, 160 do
                    local now = (clock.minutes or 0) % 720
                    if now == want then break end
                    local ahead = (want - now) % 720
                    local r = (ahead <= 360 or not back) and fore or back
                    if not r then break end
                    A.click((r.left + r.right) / 2, (r.top + r.bottom) / 2)
                    A.wait(250)
                end
                if (clock.minutes or 0) % 720 == want then set[input.saveKey] = true end
            end
        end
        for _, d in ipairs(list) do
            if not set[d.saveKey] then return "stuck clock " .. d.saveKey .. " was not set by its scene" end
        end
        for _, s in ipairs(levers) do
            goTo(s)
            local e = madeIn("MakeTime", s)
            local p, input = e and backing(e.made), e and backing(e.input)
            if p and input and input.CanStartRunning and p.startBUTTON then
                A.until_(function() return backing(p.startBUTTON).active ~= false end, 20000)
                local b = backing(p.startBUTTON)
                A.press(b.hs or b.hotspot or p.startBUTTON, "the lever")
                if A.until_(function() return krol_puzzle_judge():sub(1, 6) == "solved" end, (T + 30) * 1000) then return end
            end
        end
        return "stuck the clocks ran free and the game did not report the solve"
    end,
})

-- ── a stencil chosen, then the point of the grid it is laid on ──
-- The table the puzzle was made with gives its solution as the number of a stencil and a tile of the grid (a point);
-- what it made keeps a grid of the games' shape and a list of buttons, one a stencil, each with its place. The stencil's
-- button is pressed, then the solution's tile is clicked on the grid.
local function stencilBoard(c)
    local input, made = backing(c.input), backing(c.made)
    if type(input) ~= "table" or type(made) ~= "table" then return nil end
    local sol = backing(input.solution)
    if type(sol) ~= "table" then return nil end
    local n, dot
    for _, v in next, sol do
        if type(v) == "number" then n = v
        elseif type(v) == "table" or type(v) == "userdata" then
            local ok, x, y = pcall(function() return v.x, v.y end)
            if ok and type(x) == "number" and type(y) == "number" then dot = v end
        end
    end
    if not n or not dot then return nil end
    local g = rawget(made, "grid")
    if not A.isGrid(backing(g)) then return nil end
    local buttons = rawget(made, "buttons")
    if type(buttons) ~= "table" or not buttons[n] or not recordOf(buttons[n]) then return nil end
    return made, backing(g), recordOf(buttons[n]), dot
end
table.insert(A.kinds, 1, {
    name = "a stencil chosen, then the point of the grid it is laid on",
    fits = function(c) return stencilBoard(c) ~= nil end,
    solve = function(c)
        local made, g, button, dot = stencilBoard(c)
        A.press(button, "the stencil")
        A.wait(600)
        local x, y = A.tileMiddle(g, dot.x, dot.y)
        A.clickOn(c.made, x, y)
        A.wait(2000)
    end,
})

-- ── a store's entry the way in sets from another ──
-- (Of each compiled script: the entries of the variable table it sets to the value of another of its entries
-- (`VarTable.a = VarTable.b`), and the entries it compares with a constant for less or less-or-equal.)
local function copiesOf(code, copies, limits)
    if type(code) ~= "string" or code:sub(1, 4) ~= "\27Lua" or code:byte(5) ~= 0x51 then return end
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
    local function fn()
        str()
        uint(intSize) uint(intSize)
        pos = pos + 4
        local nIns = uint(intSize)
        local insAt = pos
        pos = pos + 4 * nIns
        local k = {}
        for i = 1, uint(intSize) do
            local ty = code:byte(pos)
            pos = pos + 1
            if ty == 1 then pos = pos + 1
            elseif ty == 3 then pos = pos + numSize
            elseif ty == 4 then k[i - 1] = str() end
        end
        local store, from = {}, {}
        for i = 0, nIns - 1 do
            local at = insAt + 4 * i
            local b1, b2, b3, b4 = code:byte(at, at + 3)
            local x = b1 + b2 * 256 + b3 * 65536 + b4 * 16777216
            local op, a = x % 64, math.floor(x / 64) % 256
            local cc, bb = math.floor(x / 16384) % 512, math.floor(x / 8388608) % 512
            local bx = math.floor(x / 16384)
            local function key(n) if n >= 256 then return k[n - 256] end end
            if op == 5 then
                store[a], from[a] = k[bx] == "VarTable", nil
            elseif op == 6 then
                local name = key(cc)
                local got = store[bb] and type(name) == "string" and name or nil
                store[a], from[a] = false, got
            elseif op == 9 then
                local name = key(bb)
                if store[a] and type(name) == "string" and cc < 256 and from[cc] and from[cc] ~= name then
                    copies[name] = copies[name] or from[cc]
                end
            elseif op == 24 or op == 25 then
                local l, r = bb < 256 and from[bb], cc < 256 and from[cc]
                if l and cc >= 256 then limits[l] = true end
                if r and bb >= 256 then limits[r] = true end
            elseif op ~= 23 and op ~= 26 and op ~= 27 and op ~= 22 and op ~= 30 and op ~= 31 then
                store[a], from[a] = nil, nil
            end
        end
        for _ = 1, uint(intSize) do fn() end
        local nLines = uint(intSize)
        pos = pos + intSize * nLines
        for _ = 1, uint(intSize) do str() uint(intSize) uint(intSize) end
        for _ = 1, uint(intSize) do str() end
    end
    pcall(fn)
end
function A.storeCopies()
    if A.copies then return A.copies, A.limits end
    local copies, limits = {}, {}
    local ok, list = pcall(krol.archive_names, "ciftree", 3)
    if ok and type(list) == "table" then
        for _, n in ipairs(list) do
            local okd, code = pcall(krol.data, n)
            if okd and type(code) == "string" and code:find("VarTable", 1, true) then copiesOf(code, copies, limits) end
        end
    end
    A.copies, A.limits = copies, limits
    return copies, limits
end
-- (At a jump-in, an entry of the variable table that the game's scripts test against a limit (an amount that runs
-- down, as air), still 0 or unset, while the way in sets it from another entry that holds more: given that one's
-- value, as the way in would.)
local beginCopies = krol_puzzle_begin
function krol_puzzle_begin(...)
    if type(VarTable) == "table" then
        local copies, limits = A.storeCopies()
        for name, src in pairs(copies) do
            if limits[name] then
                local ok, now = pcall(function() return VarTable[name] end)
                local ok2, v = pcall(function() return VarTable[src] end)
                if ok and ok2 and (now == nil or now == 0) and type(v) == "number" and v > 0 then
                    pcall(function() VarTable[name] = v end)
                end
            end
        end
    end
    return beginCopies(...)
end

-- ── a puzzle that waits on another of its kind ──
-- (A puzzle whose table lists the conditions it is solved under (`flags`), one of them not yet met, where that is a
-- flag its scene reads that another scene's puzzle of the same maker sets as it is won: that scene is gone to and its
-- puzzle played by the same kind's solver first, then the puzzle's own scene gone to again. The puzzle as made
-- again there, or nil.)
function A.earlierPhase(c, k)
    local input = backing(c.input)
    local conds = type(input) == "table" and rawget(input, "flags")
    if type(conds) ~= "table" then return nil end
    local blocked = false
    for _, v in pairs(conds) do if not v then blocked = true end end
    if not blocked or type(Flags) ~= "table" then return nil end
    local reads = A.scriptFlags(A.scene or "")
    local want = {}
    for f in pairs(reads) do if A.storeOf[f] == "Flags" and Flags[f] ~= true then want[f] = true end end
    local home = A.scene
    for _, other in ipairs(scriptsIncluding(c.maker)) do
        if string.upper(other) ~= string.upper(home) and A.words(other).Summary then
            local _, sets = A.scriptFlags(other)
            local gives
            for f in pairs(sets) do if want[f] then gives = f end end
            if gives then
                goTo(other)
                local e = madeIn(c.maker, other)
                if e then
                    local co = coroutine.create(function() return k.solve(e) end)
                    while coroutine.status(co) ~= "dead" do
                        local ok, step = coroutine.resume(co)
                        if not ok or coroutine.status(co) == "dead" then break end
                        coroutine.yield(step)
                    end
                    A.until_(function() return Flags[gives] == true end, 5000)
                end
                if Flags[gives] == true then
                    goTo(home)
                    return A.current()
                end
            end
        end
    end
    goTo(home)
    return A.current()
end

-- ── a kind's solver waits for the puzzle's opening ──
-- (A scene that holds its input a while as it opens (a line spoken, a picture brought in) is waited for, as the search
-- waits, until it gives something to do and is still, before a kind's solver plays.)
local OPENING_MS = 15000
local wrapped = setmetatable({}, { __mode = "k" })
local kindOf = A.kindOf
function A.kindOf(c)
    local k = kindOf(c)
    if not k then return k end
    if not wrapped[k] then
        local w = setmetatable({}, { __index = k })
        w.solve = function(c2)
            local waited = 0
            while #A.actions(c2) == 0 and waited < OPENING_MS do
                A.wait(250)
                waited = waited + 250
            end
            A.wait(500)
            c2 = A.earlierPhase(c2, k) or c2
            return k.solve(c2)
        end
        wrapped[k] = w
    end
    return wrapped[k]
end

local step = krol_puzzle_step
function krol_puzzle_step()
    if not A.play and A.phoneApp(A.scene, A.kind) then
        return "uncovered a phone app with no goal of its own: its scripts hold no win or solve and set no flag for one"
    end
    return step()
end
end)()
