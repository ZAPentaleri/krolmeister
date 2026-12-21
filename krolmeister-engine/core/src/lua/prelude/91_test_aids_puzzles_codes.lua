-- Part of the Krolmeister Project (2019-2026).
-- ── test aids: the general puzzle test, the solvers of code and switch kinds ──
-- One solver per kind of keypad, panel, sequence or switch board, shared by every game and every puzzle of that kind.
-- Each knows its kind by what the puzzle's own tables hold, reads the answer from them, and plays it as the puzzle's
-- own inputs; the script's own test judges the result.
PuzzleAid = PuzzleAid or {}
;(function()
local A = PuzzleAid
local backing, field = A.backing, A.field
A.kinds = A.kinds or {}

-- (Whether a record is there to take a click: active and not done.)
local function ready(rec)
    local b = backing(rec)
    return type(b) == "table" and b.krolActive and not b.done
end
A.ready = ready

-- (A solution's active test, as the script gives it: a value, or a function of the solution.)
local function liveSolution(sol)
    local a = sol.active
    if type(a) == "function" then
        local ok, yes = pcall(a, sol)
        return ok and yes and true or false
    end
    return a ~= false and a ~= nil
end
-- (Of a script's solutions, those active now, leaving out those named as an extra (an egg, a cheat) where the
-- script has others.)
local function activeSolutions(list)
    local main, extra, others = {}, {}, false
    for _, sol in ipairs(list) do
        if type(sol) == "table" then
            local name = string.lower(tostring(sol.name or ""))
            local isExtra = name:find("egg", 1, true) or name:find("cheat", 1, true)
            if not isExtra then others = true end
            if liveSolution(sol) then
                if isExtra then extra[#extra + 1] = sol else main[#main + 1] = sol end
            end
        end
    end
    if not others then return extra end
    return main
end
A.activeSolutions = activeSolutions

-- (A text of button names split into the names, the longest name that fits first.)
local function splitNames(text, names)
    local out, i = {}, 1
    while i <= #text do
        local best
        for n in pairs(names) do
            if type(n) == "string" and #n > 0 and text:sub(i, i + #n - 1) == n and (not best or #n > #best) then best = n end
        end
        if not best then return nil end
        out[#out + 1] = best
        i = i + #best
    end
    return out
end
A.splitNames = splitNames

-- ── buttons whose solutions are texts of their names ──
-- The puzzle's table names its buttons (each with its hotspot, or the rectangle its hotspot is made on) and lists its
-- solutions, each a text of the buttons' names in the order pressed (or texts of several stages, each played once the
-- one before is met: first, second, third), with a test of whether it counts now; the script adds each pressed
-- button's name to the text it keeps and compares it with the solution. Each button of the first solution that counts
-- is pressed in turn, once the buttons take clicks.
local STAGES = { "seq", "first", "second", "third", "fourth", "fifth" }
local function stageTexts(sol)
    local out = {}
    for _, k in ipairs(STAGES) do if type(sol[k]) == "string" then out[#out + 1] = sol[k] end end
    return out
end
local function namedButtons(c)
    local input = c.input
    if type(input) ~= "table" or type(input.solutions) ~= "table" or type(input.buttons) ~= "table" then return nil end
    local sol = input.solutions[1]
    if type(sol) ~= "table" or #stageTexts(sol) == 0 then return nil end
    local n = 0
    for id, b in pairs(input.buttons) do
        if type(b) ~= "table" or (b.hs == nil and b.dest == nil) then return nil end
        n = n + 1
    end
    if n < 2 then return nil end
    return input
end
-- (Whether a button takes clicks: its hotspot, or the place made on its rectangle, active.)
local function buttonReady(b)
    if b.hs ~= nil then return ready(b.hs) end
    for _, cl in ipairs(A.clickables()) do if A.sameRect(cl.r.onScreen, b.dest) then return true end end
    return false
end
local function pressButton(b, why)
    if b.hs ~= nil then return A.press(b.hs, why) end
    return A.pressRect(b.dest, why)
end
A.kinds[#A.kinds + 1] = {
    name = "buttons whose solutions are texts of their names",
    fits = function(c) return namedButtons(c) ~= nil end,
    solve = function(c)
        -- (The puzzle's scene may begin itself again as it opens: the puzzle last made is the one played.)
        local function now() return A.current() or c end
        if not A.until_(function()
            local input = namedButtons(now())
            for _, b in pairs(input.buttons) do if not buttonReady(b) then return false end end
            return true
        end, 60000) then return "stuck the buttons never took clicks" end
        local input = namedButtons(now())
        local sols = activeSolutions(input.solutions)
        if #sols == 0 then return "stuck no answer of the script's is active in this state" end
        for _, sol in ipairs(sols) do
            local all = {}
            for _, text in ipairs(stageTexts(sol)) do
                local ids = splitNames(text, input.buttons)
                if not ids then all = nil break end
                all[#all + 1] = ids
            end
            if all then
                for _, ids in ipairs(all) do
                    for _, id in ipairs(ids) do
                        A.until_(function() return buttonReady(input.buttons[id]) end, 8000)
                        pressButton(input.buttons[id], "button " .. id)
                        A.wait(math.floor((input.keyboardDownDuration or 0.15) * 1000) + 250)
                    end
                    A.wait(800)
                end
                A.wait(1000)
                return
            end
        end
        return "stuck no answer is a text of the buttons' names"
    end,
}

-- ── tiles marked by left and right clicks to a grid of weights ──
-- The puzzle's table gives its letters (each with the letter a left click and a right click turn a tile of it into,
-- and its weight), the grid with its fixed tiles (rows of letters), and its solutions, each a grid of the weights its
-- tiles must have. The open tiles begin blank. For each open tile, the shortest run of left and right clicks that
-- turns it into a letter of the weight wanted is worked out from the letters' table and clicked on the tile, once the
-- puzzle is enabled.
local function weightBoard(c)
    local input = c.input
    if type(input) ~= "table" or type(input.letters) ~= "table" or type(input.solutions) ~= "table" or type(input.grid) ~= "table" then return nil end
    local sol = input.solutions[1]
    if type(sol) ~= "table" or type(sol.grid) ~= "table" or type(sol.grid[1]) ~= "string" then return nil end
    local g = input.grid
    if not (g.size and g.origin and g.tileSize and g.tileSpacing) then return nil end
    local blank = input.letters[" "]
    if type(blank) ~= "table" or blank.weight == nil or blank.left == nil or blank.right == nil then return nil end
    return input, g
end
local function clicksTo(letters, from, weight)
    local seen, queue, head = { [from] = {} }, { from }, 1
    while queue[head] do
        local l = queue[head] head = head + 1
        if tostring(letters[l].weight) == tostring(weight) then return seen[l] end
        for _, side in ipairs({ "left", "right" }) do
            local n = letters[l][side]
            if n ~= nil and letters[n] and not seen[n] then
                local path = {}
                for i, s in ipairs(seen[l]) do path[i] = s end
                path[#path + 1] = side
                seen[n] = path
                queue[#queue + 1] = n
            end
        end
    end
    return nil
end
A.kinds[#A.kinds + 1] = {
    name = "tiles marked by left and right clicks to a grid of weights",
    fits = function(c) return weightBoard(c) ~= nil end,
    solve = function(c)
        local input, g = weightBoard(c)
        if type(input.Enabled) == "function" then
            if not A.until_(function() return input:Enabled() end, 30000) then return "stuck the puzzle was never enabled" end
        end
        A.wait(500)
        for _, sol in ipairs(activeSolutions(input.solutions)) do
            for y = 1, g.size.y do
                for x = 1, g.size.x do
                    local fixed = g.fixed and g.fixed[y] and g.fixed[y]:sub(x, x) or " "
                    if fixed == " " then
                        local want = sol.grid[y]:sub(x, x)
                        local path = clicksTo(input.letters, " ", want)
                        if not path then return "stuck no letter has the weight " .. want end
                        local mx = g.origin.x + (x - 1) * g.tileSpacing.x + g.tileSize.x / 2
                        local my = g.origin.y + (y - 1) * g.tileSpacing.y + g.tileSize.y / 2
                        for _, side in ipairs(path) do
                            A.clickOn(nil, mx, my, side == "right")
                            A.wait(150)
                        end
                    end
                end
            end
            A.wait(1000)
            return
        end
        return "stuck no answer of the script's is active in this state"
    end,
}

-- ── pairs of tiles set to a polarity, counted by row and column ──
-- The puzzle's table lays its grid out in pairs of tiles (a "-" pair lies across two tiles, a "|" pair down two; the
-- first tile of a run is the pair's first) and gives, for each column and each row, how many plus and minus tiles it
-- must hold. Each pair is set by clicks on it through its states: empty, plus then minus, minus then plus, blank. The
-- script counts it solved once every count is met and no tile of a set pair touches a tile of the same sign. A setting
-- of every pair that meets them is worked out by a search, then each pair is clicked to its state at its middle.
local function polarityBoard(c)
    local input = c.input
    if type(input) ~= "table" or type(input.grid) ~= "table" or type(input.grid.layout) ~= "table" or type(input.solutions) ~= "table" then return nil end
    local sol = input.solutions[1]
    if type(sol) ~= "table" or type(sol.values) ~= "table" or type(sol.values.horizontalValues) ~= "table" or type(sol.values.verticalValues) ~= "table" then return nil end
    local g = input.grid
    if not (g.size and g.origin and g.tileSize and g.tileSpacing) then return nil end
    return input, g, sol.values
end
-- (The pairs of the layout, each its two tiles {x, y}, laid as the script lays them.)
local function polarityPairs(g)
    local primary, pairs_ = {}, {}
    for y = 1, g.size.y do
        for x = 1, g.size.x do
            local ch = g.layout[y]:sub(x, x)
            local before
            if ch == "-" then before = x > 1 and { x - 1, y } or nil
            elseif ch == "|" then before = y > 1 and { x, y - 1 } or nil end
            local link = before and g.layout[before[2]]:sub(before[1], before[1]) == ch and primary[before[1] * 100 + before[2]]
            primary[x * 100 + y] = not link
            if not link and (ch == "-" or ch == "|") then
                pairs_[#pairs_ + 1] = { a = { x, y }, b = ch == "-" and { x + 1, y } or { x, y + 1 }, across = ch == "-" }
            end
        end
    end
    return pairs_
end
function A.polaritySolve(g, values, pairs_)
    local sx, sy = g.size.x, g.size.y
    local sign = {}
    local count = { col = {}, row = {} }
    local open = { col = {}, row = {} }
    for x = 1, sx do count.col[x] = { p = 0, n = 0 } open.col[x] = 0 end
    for y = 1, sy do count.row[y] = { p = 0, n = 0 } open.row[y] = 0 end
    for _, pr in ipairs(pairs_) do
        for _, t in ipairs({ pr.a, pr.b }) do open.col[t[1]] = open.col[t[1]] + 1 open.row[t[2]] = open.row[t[2]] + 1 end
    end
    local function want(kind, i) return kind == "col" and values.horizontalValues[i] or values.verticalValues[i] end
    local function feasible(t)
        for _, k in ipairs({ { "col", t[1] }, { "row", t[2] } }) do
            local w, c, o = want(k[1], k[2]), count[k[1]][k[2]], open[k[1]][k[2]]
            if c.p > w.positive or c.n > w.negative or c.p + o < w.positive or c.n + o < w.negative then return false end
        end
        return true
    end
    local function put(t, s, d)
        if d > 0 then sign[t[1] * 100 + t[2]] = s else sign[t[1] * 100 + t[2]] = nil end
        open.col[t[1]] = open.col[t[1]] - d
        open.row[t[2]] = open.row[t[2]] - d
        if s == "+" then count.col[t[1]].p = count.col[t[1]].p + d count.row[t[2]].p = count.row[t[2]].p + d end
        if s == "-" then count.col[t[1]].n = count.col[t[1]].n + d count.row[t[2]].n = count.row[t[2]].n + d end
    end
    local function touches(t, s)
        for _, d in ipairs({ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) do
            if sign[(t[1] + d[1]) * 100 + t[2] + d[2]] == s then return true end
        end
        return false
    end
    local choice, tries = {}, 0
    local function go(i)
        tries = tries + 1
        A.breathe(3000)
        if tries > 2000000 then return false end
        if i > #pairs_ then
            for x = 1, sx do local w, c = want("col", x), count.col[x] if c.p ~= w.positive or c.n ~= w.negative then return false end end
            for y = 1, sy do local w, c = want("row", y), count.row[y] if c.p ~= w.positive or c.n ~= w.negative then return false end end
            return true
        end
        local pr = pairs_[i]
        for _, opt in ipairs({ { "+", "-", 2 }, { "-", "+", 3 }, { nil, nil, 1 } }) do
            local sa, sb = opt[1], opt[2]
            if not sa or (not touches(pr.a, sa) and not touches(pr.b, sb)) then
                put(pr.a, sa, 1) put(pr.b, sb, 1)
                if feasible(pr.a) and feasible(pr.b) then
                    choice[i] = opt[3]
                    if go(i + 1) then return true end
                end
                put(pr.a, sa, -1) put(pr.b, sb, -1)
            end
        end
        return false
    end
    if go(1) then return choice end
    return nil
end
-- (Whether a place that takes a click lies over a point of the scene.)
function A.takesAt(x, y)
    for _, cl in ipairs(A.clickables()) do
        if x >= cl.x - cl.wide / 2 and x < cl.x + cl.wide / 2 and y >= cl.y - cl.tall / 2 and y < cl.y + cl.tall / 2 then return true end
    end
    return false
end
A.kinds[#A.kinds + 1] = {
    name = "pairs of tiles set to a polarity, counted by row and column",
    fits = function(c) return polarityBoard(c) ~= nil and #polarityPairs(c.input.grid) > 1 end,
    solve = function(c)
        local input, g, values = polarityBoard(c)
        local pairs_ = polarityPairs(g)
        local choice = A.polaritySolve(g, values, pairs_)
        if not choice then return "stuck no setting of the pairs meets every count" end
        A.wait(1000)
        for i, pr in ipairs(pairs_) do
            local cx = g.origin.x + (pr.a[1] - 1) * g.tileSpacing.x + g.tileSize.x / 2
            local cy = g.origin.y + (pr.a[2] - 1) * g.tileSpacing.y + g.tileSize.y / 2
            if pr.across then cx = cx + g.tileSpacing.x / 2 else cy = cy + g.tileSpacing.y / 2 end
            for _ = 2, choice[i] do
                A.until_(function() return A.takesAt(cx, cy) end, 8000)
                A.click(cx, cy)
                A.until_(function() return not A.takesAt(cx, cy) end, 1000)
            end
        end
        A.wait(1500)
    end,
}

-- ── sections of a picture swapped back to their own places ──
-- The puzzle's table draws its grid's sections as a map of letters (each tile's section at its place in the map, the
-- borders between them on the rows and columns between), and gives which section's piece of the picture each section
-- shows first (its table's initialMix, or the sections' own state where the mix is drawn at run time); a click on one section and then another swaps what they show. The script counts it solved
-- once every section shows its own piece. Each section not showing its own is swapped with the one that does, both
-- clicked at their middles once they take clicks.
-- (The objects of the scripts' own class kind (their metatable named so) that the records of the streams reach, which
-- pass a test of their fields.)
function A.classObjects(test)
    local out, seen = {}, {}
    for _, st in ipairs(A.streamList and A.streamList() or {}) do
        for _, rec in ipairs(st.records or {}) do
            A.reach(rec, 4, function(x)
                if type(x) == "table" and not seen[x] and getmetatable(x) == "ClassMetatable" then
                    seen[x] = true
                    local ok, yes = pcall(test, x)
                    if ok and yes then out[#out + 1] = x end
                end
            end)
        end
    end
    return out
end
local function sectionBoard(c)
    local input = c.input
    if type(input) ~= "table" or type(input.groupGrid) ~= "table" or type(input.grid) ~= "table" then return nil end
    local g = input.grid
    if not (g.size and g.origin and g.tileSize and g.tileSpacing) then return nil end
    if #input.groupGrid ~= 2 * g.size.y + 1 then return nil end
    return input, g
end
A.kinds[#A.kinds + 1] = {
    name = "sections of a picture swapped back to their own places",
    fits = function(c) return sectionBoard(c) ~= nil end,
    solve = function(c)
        local input, g = sectionBoard(c)
        local sumX, sumY, n = {}, {}, {}
        for y = 1, g.size.y do
            for x = 1, g.size.x do
                local id = input.groupGrid[2 * y]:sub(2 * x, 2 * x)
                sumX[id] = (sumX[id] or 0) + g.origin.x + (x - 1) * g.tileSpacing.x + g.tileSize.x / 2
                sumY[id] = (sumY[id] or 0) + g.origin.y + (y - 1) * g.tileSpacing.y + g.tileSize.y / 2
                n[id] = (n[id] or 0) + 1
            end
        end
        local shows, ids = {}, {}
        local live = A.classObjects(function(x) return x.id ~= nil and x.visible ~= nil and x.range ~= nil and type(x.Act) == "function" end)
        if #live > 1 then
            -- (The sections' own state: each with the range of tiles it covers, its middle clicked.)
            sumX, sumY, n = {}, {}, {}
            for _, sec in ipairs(live) do
                local r = sec.range
                sumX[sec.id] = g.origin.x + ((r.left + r.right) / 2 - 1) * g.tileSpacing.x + g.tileSize.x / 2
                sumY[sec.id] = g.origin.y + ((r.top + r.bottom) / 2 - 1) * g.tileSpacing.y + g.tileSize.y / 2
                n[sec.id] = 1
                shows[sec.id] = sec.visible
                ids[#ids + 1] = sec.id
            end
        else
            for id in pairs(n) do
                if input.initialMix then shows[id] = input.initialMix[id] end
                ids[#ids + 1] = id
            end
        end
        A.sortBy(ids, function(a, b) return tostring(a) < tostring(b) end)
        local function clickSection(id)
            local x, y = sumX[id] / n[id], sumY[id] / n[id]
            A.until_(function() return A.takesAt(x, y) end, 8000)
            A.click(x, y)
            A.wait(300)
        end
        A.wait(500)
        for _, id in ipairs(ids) do
            if shows[id] ~= id then
                local other
                for _, o in ipairs(ids) do if shows[o] == id then other = o end end
                if not other then return "stuck no section shows the piece of section " .. tostring(id) end
                clickSection(id)
                clickSection(other)
                shows[id], shows[other] = shows[other], shows[id]
                A.wait(500)
            end
        end
        A.wait(1000)
    end,
}

-- ── seeds moved from a bin onto trays of a beam until it balances ──
-- The puzzle's table gives the trays' places on the beam with each one's weight (a multiplier, below zero on one side),
-- how many seeds a tray holds at most, and the seeds in the bin. A click on the bin takes a seed and a click on a tray
-- puts the seed held there. The script counts it solved once every seed is on a tray and the beam's balance (each
-- tray's seeds times its multiplier) is zero. A share of the seeds that balances is worked out, then each seed is taken
-- from the bin and put on its tray by the hotspots the trays and the bin are clicked through, each found by the part
-- its handler works on.
local function seedBoard(c)
    local input = c.input
    if type(input) ~= "table" or type(input.trays) ~= "table" or type(input.bin) ~= "table" then return nil end
    local t = input.trays
    if type(t.multipliers) ~= "table" or type(t.locations) ~= "table" or type(t.seedOnScreens) ~= "table" then return nil end
    if type(input.bin.initialSeeds) ~= "number" then return nil end
    return input
end
-- (The records of the streams whose done handler holds a value under a name, by that value.)
function A.recordsHolding(name)
    local out = {}
    for _, st in ipairs(A.streamList and A.streamList() or {}) do
        for _, rec in ipairs(st.records or {}) do
            local r = backing(rec)
            local f = type(r) == "table" and rawget(r, "OnDone")
            if type(f) == "function" then
                for i = 1, 60 do
                    local n, v = debug.getupvalue(f, i)
                    if n == nil then break end
                    if n == name and v ~= nil then out[v] = rec end
                end
            end
        end
    end
    return out
end
local function safeGet(t, k)
    local ok, v = pcall(function() return t[k] end)
    if ok then return v end
end
A.kinds[#A.kinds + 1] = {
    name = "seeds moved from a bin onto trays of a beam until it balances",
    fits = function(c) return seedBoard(c) ~= nil end,
    solve = function(c)
        local input = seedBoard(c)
        local mult, cap, total = input.trays.multipliers, #input.trays.seedOnScreens, input.bin.initialSeeds
        local share, found = {}, nil
        local function go(i, left, balance)
            A.breathe(5000)
            if i > #mult then
                if left == 0 and balance == 0 then found = {} for k, v in ipairs(share) do found[k] = v end return true end
                return false
            end
            for n = math.min(cap, left), 0, -1 do
                share[i] = n
                if go(i + 1, left - n, balance + n * mult[i]) then return true end
            end
            return false
        end
        go(1, total, 0)
        if not found then return "stuck no share of the seeds balances the beam" end
        local vmOf = A.recordsHolding("viewModel")
        local vm, binRec
        for v, rec in pairs(vmOf) do
            if safeGet(v, "bin") ~= nil and safeGet(v, "trays") ~= nil then vm, binRec = v, rec end
        end
        if not vm then return "stuck the bin's hotspot was not found" end
        local trayRecs = A.recordsHolding("tray")
        for i, n in ipairs(found) do
            local tray = safeGet(vm.trays, i)
            local rec = tray and trayRecs[tray]
            if n > 0 and not rec then return "stuck tray " .. i .. " has no hotspot" end
            for _ = 1, n do
                A.until_(function() return safeGet(vm, "selectedSeeds") == 0 and not safeGet(vm, "isAnimating") and ready(binRec) end, 10000)
                A.press(binRec, "the bin")
                A.until_(function() return safeGet(vm, "selectedSeeds") == 1 end, 3000)
                A.until_(function() return ready(rec) end, 5000)
                A.press(rec, "tray " .. i)
                A.until_(function() return safeGet(vm, "selectedSeeds") == 0 end, 3000)
            end
        end
        A.wait(2000)
    end,
}

-- ── nodes charged by buttons, a full node sending charges along its paths ──
-- The puzzle's table draws its board as rows of letters (a node's letter, "*" a path, a space nothing), gives each
-- node's charge to begin with, the charge that fills a node, the buttons (one per node, each charging its node once)
-- (or, where it lists none, the node itself clicked on its grid) and how many presses there are. A node filled sends a charge each way along the paths from it; a charge stops at
-- the next node (charging it) or where the path ends, and passes over a node already full. The script counts it
-- solved once every node is full. The presses are searched for on a copy of the board, the charges followed a tile
-- at a time as the script moves them; each press is then given on its button once the board is still.
local function chargeBoard(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" or type(input.board) ~= "table" or type(input.initialState) ~= "table" then return nil end
    if type(input.fullCharge) ~= "number" or type(input.availableCharges) ~= "number" then return nil end
    local hasButtons = type(input.buttons) == "table" and type(input.buttons.dests) == "table"
    local g = input.grid
    if not hasButtons and not (type(g) == "table" and g.origin and g.tileSpacing and g.tileSize) then return nil end
    return p, input
end
local DIRS = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } }
-- (The board after a press on the node `key`: `charge` copied and changed.)
local function chargePress(board, at, full, charge, key)
    local ch = {}
    for k, v in pairs(charge) do ch[k] = v end
    local moving = {}
    local function hit(k)
        if ch[k] >= full then return "skip" end
        ch[k] = ch[k] + 1
        if ch[k] >= full then
            local t = at[k]
            for _, d in ipairs(DIRS) do moving[#moving + 1] = { x = t[1], y = t[2], dx = d[1], dy = d[2] } end
        end
        return "end"
    end
    hit(key)
    local steps = 0
    while #moving > 0 and steps < 10000 do
        steps = steps + 1
        local now = moving
        moving = {}
        for _, m in ipairs(now) do
            local going = true
            while going do
                m.x, m.y = m.x + m.dx, m.y + m.dy
                local row = board[m.y]
                local cell = row and row:sub(m.x, m.x) or ""
                if cell == "" or cell == " " then going = false
                elseif cell == "*" then moving[#moving + 1] = m going = false
                elseif ch[cell] ~= nil then
                    if hit(cell) == "end" then going = false end
                else going = false end
            end
        end
    end
    return ch
end
-- (Tried before the board kinds: its board's rows of letters also read as a picture to paint.)
table.insert(A.kinds, 1, {
    name = "nodes charged by buttons, a full node sending charges along its paths",
    fits = function(c) return chargeBoard(c) ~= nil end,
    solve = function(c)
        local p, input = chargeBoard(c)
        local board, full = input.board, input.fullCharge
        local at, charge, keys = {}, {}, {}
        for y, row in ipairs(board) do
            for x = 1, #row do
                local cell = row:sub(x, x)
                if input.initialState[cell] ~= nil then at[cell] = { x, y } end
            end
        end
        for k in pairs(input.initialState) do
            local node = type(rawget(p, "nodes")) == "table" and p.nodes[k]
            charge[k] = node and node.charge or input.initialState[k]
            keys[#keys + 1] = k
        end
        A.sortBy(keys, function(a, b) return tostring(a) < tostring(b) end)
        local presses = p.chargesRemaining or input.availableCharges
        if input.availableCharges == 0 then return "uncovered the board is given no presses: a view of it in a set state, with nothing to solve" end
        local dead, plan = {}, {}
        local function key(ch)
            local parts = {}
            for i, k in ipairs(keys) do parts[i] = tostring(ch[k]) end
            return table.concat(parts, ",")
        end
        local function go(ch, left)
            local done = true
            for _, k in ipairs(keys) do if ch[k] < full then done = false end end
            if done then return true end
            if left == 0 then return false end
            local id = key(ch) .. "/" .. left
            if dead[id] then return false end
            A.breathe(2000)
            for _, k in ipairs(keys) do
                if ch[k] < full and at[k] then
                    plan[#plan + 1] = k
                    if go(chargePress(board, at, full, ch, k), left - 1) then return true end
                    plan[#plan] = nil
                end
            end
            dead[id] = true
            return false
        end
        if not go(charge, presses) then return "stuck no presses fill every node" end
        -- (The board is busy while charges move: its own busy mark, or its state other than playing.)
        local function busy() return p.busy or p.locked or (type(p.state) == "string" and p.state ~= "playing") end
        local g = input.grid
        for _, k in ipairs(plan) do
            A.until_(function() return not busy() end, 20000)
            if type(input.buttons) == "table" and type(input.buttons.dests) == "table" then
                local r = input.buttons.dests[k]
                A.click((r.left + r.right) / 2, (r.top + r.bottom) / 2)
            else
                local t = at[k]
                A.click(g.origin.x + (t[1] - 1) * g.tileSpacing.x + g.tileSize.x / 2, g.origin.y + (t[2] - 1) * g.tileSpacing.y + g.tileSize.y / 2)
            end
            A.wait(500)
            A.until_(function() return not busy() end, 30000)
            A.wait(300)
        end
        A.until_(function() return p.won == true or p.state == "won" end, 10000)
    end,
})

-- ── a sequence of lights shown and repeated, a stage longer each time ──
-- The puzzle's state keeps the sequence it shows (drawn at random, read by stage through its own GetButtonAtStage) and
-- the stage reached; its buttons and its start button are hotspots its interface keeps. Once started, it shows the
-- sequence up to the stage, then takes the presses of it in order; a stage repeated leads to the next, and the last
-- to a win. The start button is pressed, then at each press it waits for the button of the stage now asked for, read
-- from the puzzle's own sequence, and presses it.
local seenWon = {}
local function lightSequence(c)
    local gm = backing(c.made)
    if type(gm) ~= "table" or type(gm.state) ~= "string" then return nil end
    local gs, ui, stageFn
    A.reach(gm, 8, function(x)
        if type(x) == "table" then
            if not gs and type(rawget(x, "GetButtonAtStage")) == "function" and type(rawget(x, "GetCurrentStage")) == "function" then gs = x end
            if not ui and type(rawget(x, "ColorButton")) == "table" and type(rawget(x, "StartButton")) ~= "nil" then ui = x end
        elseif type(x) == "function" and not stageFn then
            for i = 1, 60 do
                local n = debug.getupvalue(x, i)
                if n == nil then break end
                if n == "activeStage" then stageFn = { f = x, i = i } break end
            end
        end
        return gs and ui and stageFn and true or nil
    end)
    if not (gs and ui and stageFn) then return nil end
    return gm, gs, ui, stageFn
end
A.kinds[#A.kinds + 1] = {
    name = "a sequence of lights shown and repeated, a stage longer each time",
    fits = function(c) return lightSequence(c) ~= nil end,
    solve = function(c)
        local gm, gs, ui, stageFn = lightSequence(c)
        local function stage() local _, v = debug.getupvalue(stageFn.f, stageFn.i) return v end
        local function startHS() local b = backing(ui.StartButton) return b and (b.hs or b) end
        local lost, trace = 0, {}
        for _ = 1, 400 do
            if lost > 3 then return "stuck the sequence was lost " .. lost .. " times as it was repeated (" .. table.concat(trace, " ", math.max(1, #trace - 30)) .. ")" end
            if gm.state == "Won" or gm.state == "Done" then seenWon[A.scene or ""] = gm.state break end
            if gm.state == "WaitingForStart" then
                A.until_(function() return ready(startHS()) end, 5000)
                A.press(startHS(), "start")
                A.until_(function() return gm.state ~= "WaitingForStart" end, 3000)
            elseif gm.state == "InputNext" then
                local k = stage()
                local id = gs:GetButtonAtStage(k)
                local button = ui.ColorButton[id]
                local hs = button and backing(button.Button) and backing(button.Button).hs
                if not hs then return "stuck no button " .. tostring(id) end
                A.until_(function() return ready(hs) end, 15000)
                A.press(hs, "light " .. tostring(id))
                A.until_(function() return gm.state ~= "InputNext" or stage() ~= k end, 15000)
                trace[#trace + 1] = k .. ":" .. tostring(id) .. ">" .. tostring(gm.state)
                if gm.state == "Lost" then lost = lost + 1 end
            else
                A.wait(250)
            end
        end
        A.until_(function() return gm.state == "Won" or gm.state == "Done" end, 10000)
        if gm.state == "Won" or gm.state == "Done" then seenWon[A.scene or ""] = gm.state end
    end,
    -- (Its state of a win, seen as it was played: a scene that begins itself again for the next level makes a new
    -- puzzle once it is won.)
    won = function(c)
        local gm = backing(c.made)
        if type(gm) == "table" and (gm.state == "Won" or gm.state == "Done") then return true, "its state " .. gm.state end
        if seenWon[A.scene or ""] then return true, "its state " .. seenWon[A.scene or ""] .. " (the scene then began again)" end
        return false
    end,
}

-- ── shapes each turned to one side, the sides' lights counted by color ──
-- The puzzle's table lists its shapes, each with its sides (each side a button and the lights of their colors it
-- shows), the number of lights of each color there must be, and markers, each over a set of shapes whose shown sides
-- must hold no color twice. A click on a side's button shows that side of its shape. The script counts it solved once
-- every color has its number and every marker holds each color once at most. A side for every shape that meets them
-- is worked out by a search, then each side's button is pressed (the buttons kept in the order of the shapes and their
-- sides).
local function sideBoard(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" or type(input.shapes) ~= "table" or type(input.lightCount) ~= "table" then return nil end
    if type(input.maxAllowedLights) ~= "number" or type(input.adjacentMarkers) ~= "table" then return nil end
    local s1 = input.shapes[1]
    if type(s1) ~= "table" or type(s1[1]) ~= "table" or type(s1[1].lights) ~= "table" then return nil end
    if type(rawget(p, "buttons")) ~= "table" or type(rawget(p, "activeSides")) ~= "table" then return nil end
    return p, input
end
A.kinds[#A.kinds + 1] = {
    name = "shapes each turned to one side, the sides' lights counted by color",
    fits = function(c) return sideBoard(c) ~= nil end,
    solve = function(c)
        local p, input = sideBoard(c)
        local shapes, most = input.shapes, input.maxAllowedLights
        local markers = input.adjacentMarkers.markers or {}
        local count, pick = {}, {}
        for _, col in ipairs(input.lightCount) do count[col.color] = 0 end
        local function markerOk(m, full)
            local seen = {}
            for _, link in ipairs(m.links) do
                local side = pick[link]
                if not side then return not full end
                for _, l in ipairs(shapes[link][side].lights) do
                    if seen[l.light] then return false end
                    seen[l.light] = true
                end
            end
            return true
        end
        local function go(i)
            A.breathe(3000)
            if i > #shapes then
                for _, col in ipairs(input.lightCount) do if count[col.color] ~= most then return false end end
                for _, m in ipairs(markers) do if not markerOk(m, true) then return false end end
                return true
            end
            for side, data in ipairs(shapes[i]) do
                local over = false
                for _, l in ipairs(data.lights) do
                    count[l.light] = (count[l.light] or 0) + 1
                    if count[l.light] > most then over = true end
                end
                pick[i] = side
                local fine = not over
                if fine then for _, m in ipairs(markers) do if not markerOk(m, false) then fine = false break end end end
                if fine and go(i + 1) then return true end
                pick[i] = nil
                for _, l in ipairs(data.lights) do count[l.light] = count[l.light] - 1 end
            end
            return false
        end
        if not go(1) then return "stuck no side for every shape meets the counts and markers" end
        local n = 0
        for i, shape in ipairs(shapes) do
            for side in ipairs(shape) do
                n = n + 1
                if pick[i] == side and p.activeSides[i] ~= side then
                    local b = p.buttons[n]
                    if not b then return "stuck no button for side " .. side .. " of shape " .. i end
                    A.press(b.hotspot, "shape " .. i .. " side " .. side)
                    A.until_(function() return p.activeSides[i] == side end, 3000)
                end
            end
        end
        A.wait(1000)
    end,
}

-- ── a grid of lights, each press flipping a light and its four neighbors ──
-- The puzzle keeps its lights and their hotspots as rows of a grid (two lists of rows of the same size, the lights
-- shown or not); a press flips the light pressed and those beside it, above and below. The script counts it solved once
-- every light is out. The presses that put every light out are worked out over the two values (each press its own
-- unknown, by elimination), then each is pressed once.
local function flipGrid(c)
    local p = backing(c.made)
    if type(p) ~= "table" then return nil end
    local spots, lights
    for _, v in next, p do
        if type(v) == "table" and type(v[1]) == "table" and #v >= 2 and #v[1] >= 2 then
            local x = backing(v[1][1])
            if type(x) == "table" and x.kind then
                if x.kind == "NavLogic" or x.kind == "Hotspot" then spots = spots or v else lights = lights or v end
            end
        end
    end
    if not (spots and lights) or #spots ~= #lights or #spots[1] ~= #lights[1] then return nil end
    return p, spots, lights
end
-- (Whether a shown thing is shown now: its active value, or its active test asked.)
local function shown(rec)
    local b = backing(rec)
    if type(b) ~= "table" then return false end
    if type(b.krolActive) == "boolean" then return b.krolActive end
    local a = b.active
    if type(a) == "function" then local ok, v = pcall(a, rec) return ok and v and true or false end
    return a and true or false
end
A.kinds[#A.kinds + 1] = {
    name = "a grid of lights, each press flipping a light and its four neighbors",
    fits = function(c) return flipGrid(c) ~= nil end,
    solve = function(c)
        local p, spots, lights = flipGrid(c)
        A.wait(500)
        local rows, cols = #lights, #lights[1]
        local n = rows * cols
        local function idx(i, j) return (i - 1) * cols + j end
        -- (Rows of the system: for each light, the presses that flip it, and whether it is on now.)
        local m = {}
        for i = 1, rows do
            for j = 1, cols do
                local row = {}
                for k = 1, n + 1 do row[k] = 0 end
                for _, d in ipairs({ { 0, 0 }, { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) do
                    local a, b = i + d[1], j + d[2]
                    if a >= 1 and a <= rows and b >= 1 and b <= cols then row[idx(a, b)] = 1 end
                end
                row[n + 1] = shown(lights[i][j]) and 1 or 0
                m[#m + 1] = row
            end
        end
        local r = 1
        local pivots = {}
        for col = 1, n do
            local piv
            for k = r, n do if m[k][col] == 1 then piv = k break end end
            if piv then
                m[r], m[piv] = m[piv], m[r]
                for k = 1, n do
                    if k ~= r and m[k][col] == 1 then
                        for x = col, n + 1 do m[k][x] = (m[k][x] + m[r][x]) % 2 end
                    end
                end
                pivots[r] = col
                r = r + 1
            end
        end
        for k = r, n do if m[k][n + 1] == 1 then return "stuck no presses put every light out" end end
        local press = {}
        for k = 1, r - 1 do press[pivots[k]] = m[k][n + 1] end
        for i = 1, rows do
            for j = 1, cols do
                if press[idx(i, j)] == 1 then
                    A.press(spots[i][j], "light " .. i .. "," .. j)
                    A.wait(300)
                end
            end
        end
        A.wait(1000)
    end,
}

-- ── holes covered to a fingering, then sounded, for each note of a tune ──
-- The puzzle's table names its holes (each with its hotspot), its notes (each the holes covered for it), a control
-- that sounds the note the holes make (its bag), and its solutions, each a tune: the notes in order, with a test of
-- whether it counts now. A click on a hole covers or uncovers it; the script adds the note sounded to the tune it keeps
-- and compares it with the solution. For each note of the first tune that counts, each hole is clicked to the note's
-- fingering and the note sounded.
local function tuneBoard(c)
    local input = c.input
    if type(input) ~= "table" or type(input.holes) ~= "table" or type(input.notes) ~= "table" or type(input.solutions) ~= "table" then return nil end
    if type(input.bag) ~= "table" or input.bag.hs == nil then return nil end
    local sol = input.solutions[1]
    if type(sol) ~= "table" or type(sol.sequence) ~= "table" then return nil end
    for _, h in pairs(input.holes) do if type(h) ~= "table" or h.hs == nil then return nil end end
    return input
end
A.kinds[#A.kinds + 1] = {
    name = "holes covered to a fingering, then sounded, for each note of a tune",
    fits = function(c) return tuneBoard(c) ~= nil end,
    solve = function(c)
        local input = tuneBoard(c)
        local sols = activeSolutions(input.solutions)
        if #sols == 0 then return "stuck no answer of the script's is active in this state" end
        local live = A.classObjects(function(x) return x.id ~= nil and x.isClicked ~= nil and type(x.Toggle) == "function" end)
        local holes = {}
        for _, h in ipairs(live) do if input.holes[h.id] then holes[h.id] = h end end
        local mine = {}
        local function covered(id)
            if holes[id] then return holes[id].isClicked == true end
            return mine[id] == true
        end
        A.wait(500)
        for _, noteID in ipairs(sols[1].sequence) do
            local fingering = input.notes[noteID]
            if type(fingering) ~= "table" then return "stuck the tune has a note with no fingering: " .. tostring(noteID) end
            for id, h in pairs(input.holes) do
                local want = fingering[id] == true
                if covered(id) ~= want then
                    A.until_(function() return ready(h.hs) end, 5000)
                    A.press(h.hs, "hole " .. tostring(id))
                    mine[id] = want
                    A.until_(function() return covered(id) == want end, 2000)
                end
            end
            A.until_(function() return ready(input.bag.hs) end, 8000)
            A.press(input.bag.hs, "sound " .. tostring(noteID))
            A.wait(math.floor((input.bag.downTime or 0.3) * 1000) + 300)
        end
        A.wait(1500)
    end,
}

-- ── tumblers stepped up or down to the numbers of the script's solution ──
-- The puzzle lists its tumblers (each with the number it shows, a count of its faces, and hotspots that step it up and
-- down, going round), and its table gives the solution (a number per tumbler) and the flags that must be set for a
-- solve to count. The script compares each tumbler's number with the solution's after each step. Each tumbler is
-- stepped the shorter way round to its number. (The flags its table names for a solve to count are those play brings
-- on the way: those named for something come by (got, saw, found and the like) are set first, as the set-up sets the
-- names its scripts read.)
local LEARNED = { Got = true, Saw = true, Found = true, Heard = true, Read = true, Talked = true, Met = true, Know = true, Learned = true, Has = true }
local function tumblerBoard(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" then return nil end
    local list = rawget(p, "tumbler") or rawget(p, "tumblers")
    local sol = rawget(p, "solution") or input.solution
    if type(list) ~= "table" or type(sol) ~= "table" or #list < 2 or #sol ~= #list then return nil end
    for _, t in ipairs(list) do
        if type(t) ~= "table" or type(t.count) ~= "number" or t.upHotspot == nil or t.downHotspot == nil then return nil end
    end
    for _, n in ipairs(sol) do if type(n) ~= "number" then return nil end end
    local faces = {}
    for i, t in ipairs(input.tumbler or input.tumblers or {}) do faces[i] = type(t.src) == "table" and #t.src or nil end
    if #faces ~= #list then return nil end
    return p, list, sol, faces, input
end
A.kinds[#A.kinds + 1] = {
    name = "tumblers stepped up or down to the numbers of the script's solution",
    fits = function(c) return tumblerBoard(c) ~= nil end,
    solve = function(c)
        local p, list, sol, faces, input = tumblerBoard(c)
        for _, f in ipairs(type(input.canSolveFlags) == "table" and input.canSolveFlags or {}) do
            local head = type(f) == "string" and f:match("^(%a+)_")
            if head and LEARNED[head] and type(Flags) == "table" and not Flags[f] then Flags[f] = true end
        end
        A.wait(300)
        for i, t in ipairs(list) do
            local n = faces[i]
            local up = (sol[i] - t.count) % n
            local hs, steps = t.upHotspot, up
            if n - up < up then hs, steps = t.downHotspot, n - up end
            for _ = 1, steps do
                local before = t.count
                A.until_(function() return ready(hs) end, 3000)
                A.press(hs, "tumbler " .. i)
                A.until_(function() return t.count ~= before end, 2000)
            end
        end
        A.wait(1000)
    end,
}

-- ── blockers placed on a grid so that every camera's view is blocked ──
-- The puzzle's table gives the grid with its cameras (rows of letters, a space an empty tile) and how many blockers
-- there are; a click on an empty tile puts a blocker there. A camera is blocked by a blocker that lies along one of its
-- eight lines (across, down and the diagonals) before any other camera. The script counts it solved once every camera
-- is blocked. Tiles for the blockers that block every camera are worked out by a search, then each is clicked.
local function cameraBoard(c)
    local input = c.input
    if type(input) ~= "table" or type(input.initialGrid) ~= "table" or type(input.blockers) ~= "table" or type(input.blockers.count) ~= "number" then return nil end
    local g = input.grid
    if type(g) ~= "table" or not (g.size and g.origin and g.tileSize and g.tileSpacing) then return nil end
    if #input.initialGrid ~= g.size.y or type(input.initialGrid[1]) ~= "string" then return nil end
    if type(input.cameras) ~= "table" then return nil end
    return input, g
end
-- (A puzzle played in rounds: once a round is played, a puzzle its maker makes again in the scene (the next round,
-- brought on by the scene the win goes to) is played too, until none comes.)
function A.playRounds(c, play, most)
    local now = c
    for _ = 1, most or 10 do
        local why = play(now)
        if why ~= nil then return why end
        local nextOne
        A.until_(function()
            local cur = A.current()
            if cur and cur ~= now and string.upper(tostring(Scene.name)) == string.upper(tostring(A.scene)) then nextOne = cur return true end
            return krol_puzzle_judge():sub(1, 6) == "solved"
        end, 12000)
        if not nextOne then return nil end
        now = nextOne
        A.wait(1000)
    end
end
-- (Whether the puzzle's own Enabled test, where its table has one, passes within a while.)
function A.enabled(input, ms)
    if type(input.Enabled) ~= "function" then return true end
    return A.until_(function() return input:Enabled() end, ms or 30000)
end
local EIGHT = { { 0, -1 }, { 1, -1 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 } }
local function blockCameras(c)
        local input, g = cameraBoard(c)
        local sx, sy = g.size.x, g.size.y
        local function cell(x, y) return input.initialGrid[y]:sub(x, x) end
        local cams, empty = {}, {}
        for y = 1, sy do
            for x = 1, sx do
                if cell(x, y) ~= " " then cams[#cams + 1] = { x, y } else empty[#empty + 1] = { x, y } end
            end
        end
        -- (The cameras a blocker on each empty tile would block.)
        local covers = {}
        for i, e in ipairs(empty) do
            covers[i] = {}
            for k, cam in ipairs(cams) do
                for _, d in ipairs(EIGHT) do
                    local x, y = cam[1], cam[2]
                    local hit = false
                    for _ = 1, sx + 1 do
                        x, y = x + d[1], y + d[2]
                        if x < 1 or y < 1 or x > sx or y > sy or cell(x, y) ~= " " then break end
                        if x == e[1] and y == e[2] then hit = true break end
                    end
                    if hit then covers[i][k] = true break end
                end
            end
        end
        local chosen, blocked = {}, {}
        local function go(left)
            A.breathe(3000)
            local first
            for k = 1, #cams do if not blocked[k] then first = k break end end
            if not first then return true end
            if left == 0 then return false end
            for i = 1, #empty do
                if covers[i][first] then
                    local added = {}
                    for k in pairs(covers[i]) do if not blocked[k] then blocked[k] = true added[#added + 1] = k end end
                    chosen[#chosen + 1] = i
                    if go(left - 1) then return true end
                    chosen[#chosen] = nil
                    for _, k in ipairs(added) do blocked[k] = nil end
                end
            end
            return false
        end
        if not go(input.blockers.count) then return "stuck no placing of the blockers blocks every camera" end
        if not A.enabled(input) then return "stuck the puzzle was never enabled" end
        A.wait(500)
        for _, i in ipairs(chosen) do
            local e = empty[i]
            local x = g.origin.x + (e[1] - 1) * g.tileSpacing.x + g.tileSize.x / 2
            local y = g.origin.y + (e[2] - 1) * g.tileSpacing.y + g.tileSize.y / 2
            A.until_(function() return A.takesAt(x, y) end, 5000)
            A.click(x, y)
            A.wait(500)
        end
        A.wait(1000)
end
A.kinds[#A.kinds + 1] = {
    name = "blockers placed on a grid so that every camera's view is blocked",
    fits = function(c) return cameraBoard(c) ~= nil end,
    solve = function(c) return A.playRounds(c, blockCameras) end,
}

-- ── a search box whose solutions are texts of the game's text table ──
-- The puzzle's table lists its solutions by name, each naming an entry of the game's text table (its autotext) with a
-- test of whether it counts now; the script compares the text entered in its edit box, in any case, with each
-- solution's text once it is entered. The text of each solution that counts is typed into the edit box and entered.
local function searchBox(c)
    local input = c.input
    if type(input) ~= "table" or type(input.solutions) ~= "table" or input.searchBox == nil then return nil end
    local any = false
    for _, sol in pairs(input.solutions) do
        if type(sol) ~= "table" or type(sol.autotext) ~= "string" then return nil end
        any = true
    end
    if not any then return nil end
    return input
end
A.kinds[#A.kinds + 1] = {
    name = "a search box whose solutions are texts of the game's text table",
    fits = function(c) return searchBox(c) ~= nil end,
    solve = function(c)
        local input = searchBox(c)
        local names = {}
        for name in pairs(input.solutions) do names[#names + 1] = name end
        -- (Those named as an extra (an egg, a cheat) last.)
        local function extra(n) local low = string.lower(tostring(n)) return (low:find("egg", 1, true) or low:find("cheat", 1, true)) and 1 or 0 end
        A.sortBy(names, function(a, b)
            if extra(a) ~= extra(b) then return extra(a) < extra(b) end
            return tostring(a) < tostring(b)
        end)
        local tried = 0
        for _, name in ipairs(names) do
            local sol = input.solutions[name]
            local ok, live = pcall(sol.active, sol)
            if type(sol.active) ~= "function" then live = sol.active ~= false end
            local text = type(Autotext) == "table" and Autotext[sol.autotext]
            if live and type(text) == "string" and text ~= "" then
                if not A.until_(function() return #A.editBoxes() > 0 end, 15000) then return "stuck the search box never took typing" end
                local at = A.editBoxes()[1]
                coroutine.yield(string.format("click %d %d", at[1], at[2]))
                A.wait(200)
                A.type(text)
                A.wait(200)
                A.type("\n")
                -- (The text entered is checked and its result shown before the box takes typing again.)
                local p = backing(c.made)
                A.wait(1000)
                A.until_(function()
                    return krol_puzzle_judge():sub(1, 6) == "solved" or (type(p) == "table" and p.state == "waiting")
                end, 30000)
                tried = tried + 1
                if krol_puzzle_judge():sub(1, 6) == "solved" then return end
            end
        end
        if tried == 0 then return "stuck no answer of the script's is active in this state" end
        A.wait(2000)
    end,
}

-- ── a phone of numbers dialed (a landline) ──
-- The puzzle's table lists the numbers there are to dial, each with the conversation it begins, and the keys of the
-- dial. It is the game's telephone: dialing a number begins its conversation and nothing marks a puzzle won.
A.kinds[#A.kinds + 1] = {
    name = "a telephone of numbers to dial",
    fits = function(c)
        local input = c.input
        return type(input) == "table" and type(input.PhoneNumbers) == "table" and type(input.DialHotspots) == "table"
    end,
    solve = function(c)
        return "uncovered a telephone: each number its table lists begins a conversation, and it has no goal of its own to judge"
    end,
}

-- ── groups of like squares cleared from a board that falls down and to the left ──
-- The puzzle's table gives the board as rows of letters (a letter a square's color, a space none) and the grid it lies
-- on; a click on a square removes its group (the squares of its color joined to it side by side) where the group has
-- two or more, then the squares above fall down and empty columns close to the left. The script counts it solved once
-- every square is removed. A clearing order is worked out by a search over the board, then each group is clicked in
-- turn on the grid, once the board takes clicks again.
local function clearBoard(c)
    local input = c.input
    if type(input) ~= "table" or type(input.initialGrid) ~= "table" or type(input.grid) ~= "table" then return nil end
    local g = input.grid
    if not (g.size and g.origin and g.tileSpacing and g.tileSize) then return nil end
    local rows = input.initialGrid
    if #rows ~= g.size.y or type(rows[1]) ~= "string" or #rows[1] ~= g.size.x then return nil end
    return input, g, rows
end
-- (The board as columns from the bottom up, each a list of letters.)
local function boardColumns(rows, sx, sy)
    local cols = {}
    for x = 1, sx do
        local col = {}
        for y = sy, 1, -1 do
            local ch = rows[y]:sub(x, x)
            if ch ~= " " then col[#col + 1] = ch end
        end
        if #col > 0 then cols[#cols + 1] = col end
    end
    return cols
end
local function colsKey(cols)
    local parts = {}
    for i, col in ipairs(cols) do parts[i] = table.concat(col) end
    return table.concat(parts, "|")
end
-- (The groups of a board: each a list of {x, h}, with two or more squares.)
local SIDES = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }
local function colsGroups(cols)
    local seen, out = {}, {}
    for x, col in ipairs(cols) do
        for h = 1, #col do
            local key = x * 1000 + h
            if not seen[key] then
                local color, group, stack = col[h], {}, { { x, h } }
                seen[key] = true
                while #stack > 0 do
                    local t = table.remove(stack)
                    group[#group + 1] = t
                    for _, d in ipairs(SIDES) do
                        local nx, nh = t[1] + d[1], t[2] + d[2]
                        local ncol = cols[nx]
                        local nk = nx * 1000 + nh
                        if ncol and ncol[nh] == color and not seen[nk] then seen[nk] = true stack[#stack + 1] = { nx, nh } end
                    end
                end
                if #group > 1 then out[#out + 1] = group end
            end
        end
    end
    return out
end
local function colsRemove(cols, group)
    local gone = {}
    for _, t in ipairs(group) do gone[t[1] * 1000 + t[2]] = true end
    local out = {}
    for x, col in ipairs(cols) do
        local ncol = {}
        for h, ch in ipairs(col) do if not gone[x * 1000 + h] then ncol[#ncol + 1] = ch end end
        if #ncol > 0 then out[#out + 1] = ncol end
    end
    return out
end
-- (An order of groups, each by one of its squares, that clears the board; nil where none is found in `most` tries.)
function A.clearOrder(cols, most)
    local dead, tries = {}, 0
    local function go(b)
        if #b == 0 then return {} end
        local key = colsKey(b)
        if dead[key] then return nil end
        tries = tries + 1
        A.breathe(500)
        if tries > most then return nil end
        -- (A color with one square left can never be cleared.)
        local count = {}
        for _, col in ipairs(b) do for _, ch in ipairs(col) do count[ch] = (count[ch] or 0) + 1 end end
        for _, n in pairs(count) do if n == 1 then dead[key] = true return nil end end
        local groups = colsGroups(b)
        A.sortBy(groups, function(p, q) return #p < #q end)
        for _, group in ipairs(groups) do
            local rest = go(colsRemove(b, group))
            if rest then
                table.insert(rest, 1, group[1])
                return rest
            end
        end
        dead[key] = true
        return nil
    end
    return go(cols)
end
A.kinds[#A.kinds + 1] = {
    name = "groups of like squares cleared from a falling board",
    fits = function(c) return clearBoard(c) ~= nil end,
    solve = function(c)
        local input, g, rows = clearBoard(c)
        local cols = boardColumns(rows, g.size.x, g.size.y)
        local order = A.clearOrder(cols, 400000)
        if not order then return "stuck no order clears the whole board" end
        local function tilesTaking()
            local n = 0
            for _, cl in ipairs(A.clickables()) do
                if cl.wide == g.tileSize.x and cl.tall == g.tileSize.y then n = n + 1 end
            end
            return n
        end
        if not A.until_(function() return tilesTaking() > 0 end, 20000) then return "stuck the board never took clicks" end
        local left = 0
        for _, col in ipairs(cols) do left = left + #col end
        local b = cols
        for _, t in ipairs(order) do
            local group
            for _, gr in ipairs(colsGroups(b)) do
                for _, s in ipairs(gr) do if s[1] == t[1] and s[2] == t[2] then group = gr end end
            end
            b = colsRemove(b, group)
            local x = g.origin.x + (t[1] - 1) * g.tileSpacing.x + g.tileSize.x / 2
            local y = g.origin.y + (g.size.y - t[2]) * g.tileSpacing.y + g.tileSize.y / 2
            -- (Clicked again where the board did not take the click: the squares that take clicks are counted.)
            for _ = 1, 4 do
                A.until_(function() return tilesTaking() == left end, 5000)
                A.click(x, y)
                A.until_(function() return tilesTaking() == 0 or input.done end, 1500)
                A.until_(function() return tilesTaking() == left - #group or input.done end, 15000)
                if tilesTaking() ~= left or input.done then break end
            end
            left = left - #group
            if input.done then break end
        end
        A.until_(function() return input.done end, 15000)
    end,
}

-- ── numbered pieces placed so that each line of places sums to its number ──
-- The puzzle lists its pieces (each numbered by its place in the list, with a hotspot that takes it up) and its places
-- (each with a hotspot that puts the piece held there, and the piece on it); its table lists lines of places, each
-- with the sum the numbers on it must make. A piece taken up from a place while another is held leaves the held one
-- there. An assignment of the pieces to the places that makes every sum is worked out; each place is then given its
-- piece in turn, the one there swapped out to the place the wanted piece left.
local function sumBoard(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" or type(input.Connections) ~= "table" then return nil end
    local pieces, places = rawget(p, "NumberPiece"), rawget(p, "Place")
    if type(pieces) ~= "table" or type(places) ~= "table" or #pieces < 2 or #places < 2 then return nil end
    local l = input.Connections[1]
    if type(l) ~= "table" then return nil end
    if not ((type(l.links) == "table" and type(l.targetSum) == "number") or (type(l[1]) == "number" and type(input.targetSum) == "number")) then return nil end
    return p, pieces, places, input
end
A.kinds[#A.kinds + 1] = {
    name = "numbered pieces placed so that each line of places sums to its number",
    fits = function(c) return sumBoard(c) ~= nil end,
    solve = function(c)
        local p, pieces, places, input = sumBoard(c)
        local fixed = {}
        for id, pd in ipairs(input.NumberPieces or {}) do
            if pd.locked ~= nil then fixed[pd.initPos] = id end
        end
        local at, used = {}, {}
        for pl, id in pairs(fixed) do at[pl] = id used[id] = true end
        -- (Each line: its places, and the sum they must make, its own or the table's one for all.)
        local lines = {}
        for _, line in ipairs(input.Connections) do
            lines[#lines + 1] = { links = line.links or line, sum = line.targetSum or input.targetSum }
        end
        local function fits(full)
            for _, line in ipairs(lines) do
                local sum, open = 0, false
                for _, pl in ipairs(line.links) do
                    if at[pl] then sum = sum + at[pl] else open = true end
                end
                if (not open or full) and sum ~= line.sum then return false end
                if open and sum > line.sum then return false end
            end
            return true
        end
        local function go(pl)
            A.breathe(2000)
            if pl > #places then return fits(true) end
            if at[pl] then return go(pl + 1) end
            for id = 1, #pieces do
                if not used[id] then
                    at[pl], used[id] = id, true
                    if fits(false) and go(pl + 1) then return true end
                    at[pl], used[id] = nil, nil
                end
            end
            -- (A place left empty counts nothing toward its lines.)
            if #places > #pieces then
                at[pl] = 0
                if fits(false) and go(pl + 1) then return true end
                at[pl] = nil
            end
            return false
        end
        if not go(1) then return "stuck no placing of the pieces makes every line's sum" end
        local function placeOf(id) return backing(pieces[id]).curPlace end
        local tray = rawget(p, "Tray")
        for pl = 1, #places do
            local want = at[pl]
            local here = backing(places[pl]).curPiece
            if want == 0 and here and here > 0 and tray then
                A.press(backing(pieces[here]).hs, "piece " .. here)
                A.until_(function() return p.InHand == here end, 3000)
                A.press(tray, "the tray")
                A.until_(function() return p.InHand == 0 end, 3000)
            elseif want and want > 0 and here ~= want and not fixed[pl] then
                local from = placeOf(want)
                A.press(backing(pieces[want]).hs, "piece " .. want)
                A.until_(function() return p.InHand == want end, 3000)
                if here and here > 0 then
                    A.press(backing(pieces[here]).hs, "piece " .. here)
                    A.until_(function() return p.InHand == here end, 3000)
                    if from and from > 0 then
                        A.press(backing(places[from]).hs, "place " .. from)
                    elseif tray then
                        A.press(tray, "the tray")
                    else
                        return "stuck the piece swapped out has no place to go"
                    end
                else
                    A.press(backing(places[pl]).hs, "place " .. pl)
                end
                A.until_(function() return p.InHand == 0 end, 3000)
                A.wait(200)
            end
        end
        A.wait(500)
    end,
}

-- ── rectangles laid over each other on a grid to match a key ──
-- The puzzle's table lists its rectangles (each with its color tag and its place in the key: the tiles of its top left
-- and bottom right corners and its height in the stack) and the grid; the script compares the grid tile by tile with
-- the key, a rectangle laid later lying over those before it. Its rectangles wait in a tray, laid out side by side
-- along the tray's own axis; a click over one takes it in hand, a right click turns it a quarter, and a click over
-- the grid lays it with its middle at the point. Each rectangle is laid in the order of its height in the stack, turned
-- to the key's shape, at the middle of its place in the key.
local function stackBoard(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" or type(input.pieces) ~= "table" or type(input.solution) ~= "table" then return nil end
    local first = input.pieces[1]
    if type(first) ~= "table" or type(first.solKey) ~= "table" or not first.solKey.topLeftPos then return nil end
    if type(input.grid) ~= "table" or not input.grid.origin or type(input.tray) ~= "table" or not input.tray.positiveX then return nil end
    if type(rawget(p, "pieces")) ~= "table" then return nil end
    local tray
    A.reach(p, 6, function(x)
        if type(x) == "table" and type(rawget(x, "pieceRanges")) == "table" and rawget(x, "pieceWidths") then tray = x return true end
    end)
    if not tray then return nil end
    return p, input, tray
end
-- (The states of the actors reached from a table, by name.)
function A.actorStates(p)
    local out = {}
    A.reach(p, 6, function(x)
        if type(x) == "table" and type(x.GetName) == "function" and type(x.GetState) == "function" then
            local ok, n = pcall(x.GetName, x)
            local ok2, st = pcall(x.GetState, x)
            out[#out + 1] = tostring(ok and n) .. "=" .. tostring(ok2 and st)
        end
    end)
    return table.concat(out, ",")
end
A.kinds[#A.kinds + 1] = {
    name = "rectangles laid over each other on a grid to match a key",
    fits = function(c) return stackBoard(c) ~= nil end,
    won = function(c)
        local p = stackBoard(c)
        if p and p.IsSolved == true then return true, "puzzle.IsSolved" end
        return false
    end,
    solve = function(c)
        local p, input, tray = stackBoard(c)
        if not A.until_(function() return p.state == "playing" end, 20000) then return "stuck the puzzle never began to be played" end
        A.wait(500)
        local order = {}
        for idx, pd in ipairs(input.pieces) do
            if p.pieces[idx] then order[#order + 1] = idx end
        end
        A.sortBy(order, function(a, b) return input.pieces[a].solKey.z < input.pieces[b].solKey.z end)
        local g, t = input.grid, input.tray
        local function trayPoint(layoutIdx)
            local r = tray.pieceRanges[layoutIdx]
            local lx = (r.left + r.right) / 2
            local cx, cy = t.center.x, t.center.y
            return cx + lx * t.positiveX.x, cy + lx * t.positiveX.y
        end
        for _, idx in ipairs(order) do
            local piece = p.pieces[idx]
            if piece.container ~= "grid" then
                if piece.container ~= "tray" then return "stuck piece " .. idx .. " is not in the tray" end
                local tx, ty = trayPoint(piece.location)
                A.click(tx, ty)
                if not A.until_(function() return piece.container == "hand" end, 3000) then
                    A.click(tx, ty)
                    if not A.until_(function() return piece.container == "hand" end, 3000) then return "stuck piece " .. idx .. " was not taken up" end
                end
                local key = input.pieces[idx].solKey
                local w = key.bottomRightPos.x - key.topLeftPos.x + 1
                local h = key.bottomRightPos.y - key.topLeftPos.y + 1
                local x = g.origin.x + (key.topLeftPos.x - 1) * g.tileSpacing.x + g.tileSize.x * w / 2
                local y = g.origin.y + (key.topLeftPos.y - 1) * g.tileSpacing.y + g.tileSize.y * h / 2
                for _ = 1, 2 do
                    if piece.width == w and piece.height == h then break end
                    A.clickOn(nil, tx, ty, true)
                    A.wait(300)
                end
                if piece.width ~= w or piece.height ~= h then return "stuck piece " .. idx .. " has not the key's shape" end
                -- (Clicked again a little aside where the grid did not take it: the pointer's move is what makes the
                -- grid ready for it.)
                for k = 0, 3 do
                    A.click(x + k * 3, y + k * 3)
                    if A.until_(function() return piece.container == "grid" end, 1500) then break end
                end
                if not A.until_(function() return piece.container == "grid" end, 1000) then return "stuck piece " .. idx .. " was not laid on the grid (it is in the " .. tostring(piece.container) .. ", " .. piece.width .. "x" .. piece.height .. " for " .. w .. "x" .. h .. "; " .. A.actorStates(p) .. ")" end
                A.wait(300)
            end
        end
        A.until_(function() return p.IsSolved == true end, 5000)
    end,
}

-- ── places filled with the parts a final list names, then submitted ──
-- The puzzle's table gives its parts to choose (each with its rectangle), its places (each with its rectangle), the
-- final list (for each place, the number of the part it must hold) and a submit button. A click on a part chooses it;
-- a click on a place puts the chosen part there (or takes it away where it is there already). The script compares
-- each place with the final list once the answer is submitted. For each part in turn, it is chosen, and each place the
-- list names for it is clicked where it does not hold it already; then the answer is submitted. A puzzle played in
-- levels is played again for each level its scene brings.
local function finalBoard(c)
    local input = c.input
    local d = type(input) == "table" and input.data
    if type(d) ~= "table" or type(d.final) ~= "table" or type(d.seats) ~= "table" or type(d.attend) ~= "table" then return nil end
    if type(d.seats.dest) ~= "table" or type(d.attend.dest) ~= "table" or #d.final ~= #d.seats.dest or #d.final == 0 then return nil end
    if type(d.submitButton) ~= "table" or d.submitButton.dest == nil then return nil end
    for _, v in ipairs(d.final) do if type(v) ~= "number" or d.attend.dest[v] == nil then return nil end end
    return input, d
end
-- (The place of the puzzle's own model each final entry is compared with: the seats it keeps, each with contents.)
local function finalSeats(c)
    local found
    A.reach(c.made, 6, function(x)
        if type(x) == "table" and type(rawget(x, "seats")) == "table" and rawget(x, "selectedAttendee") ~= nil then found = x return true end
    end)
    return found
end
local function fillFinal(c)
    local input, d = finalBoard(c)
    if not input then return "stuck the puzzle's table is not of its kind" end
    if not A.enabled(input) then return "stuck the puzzle was never enabled" end
    local model = finalSeats(c)
    local function holds(i)
        if not model then return nil end
        local s = model.seats[i]
        return s and s.contents
    end
    A.until_(function() return model == nil or model.masterEnabled == true end, 20000)
    A.wait(500)
    for part = 1, #d.attend.dest do
        local any = false
        for i, v in ipairs(d.final) do if v == part and holds(i) ~= part then any = true end end
        if any then
            A.pressRect(d.attend.dest[part], "part " .. part)
            A.until_(function() return model == nil or model.selectedAttendee == part end, 3000)
            for i, v in ipairs(d.final) do
                if v == part and holds(i) ~= part then
                    A.until_(function() return model == nil or not model.isAnimating end, 3000)
                    A.pressRect(d.seats.dest[i], "place " .. i)
                    A.until_(function() return model == nil or holds(i) == part end, 2000)
                end
            end
        end
    end
    A.wait(300)
    A.pressRect(d.submitButton.dest, "submit")
    A.wait(1500)
end
A.kinds[#A.kinds + 1] = {
    name = "places filled with the parts a final list names, then submitted",
    fits = function(c) return finalBoard(c) ~= nil end,
    solve = function(c) return A.playRounds(c, fillFinal) end,
}

-- ── the heavy one of a bin's marbles put into the hole ──
-- The puzzle's table gives the bin's slots, the trays of a balance, the weighings there are (its charges) and a hole;
-- its model keeps each marble (one of them marked heavy, drawn at run time) and the marble each bin slot holds. A
-- click on a slot takes its marble, a click on the hole drops the marble held there; the script counts it won where the
-- marble dropped is the heavy one. The slot holding the marble the model marks heavy is clicked, then the hole.
local function heavyBoard(c)
    local input = c.input
    if type(input) ~= "table" or type(input.bin) ~= "table" or type(input.bin.slots) ~= "table" then return nil end
    if type(input.hole) ~= "table" or input.hole.hsDest == nil or type(input.trays) ~= "table" or type(input.charges) ~= "table" then return nil end
    return input
end
A.kinds[#A.kinds + 1] = {
    name = "the heavy one of a bin's marbles put into the hole",
    fits = function(c) return heavyBoard(c) ~= nil end,
    solve = function(c)
        local input = heavyBoard(c)
        if not A.enabled(input, 60000) then return "stuck the puzzle was never enabled" end
        local model = A.classObjects(function(x) return x.marbles ~= nil and x.bin ~= nil and x.inHand ~= nil end)[1]
        if not model then return "stuck the puzzle's model was not found" end
        local heavy
        for i = 1, #input.bin.slots do
            local m = model.marbles[i]
            if m and m.isHeavy then heavy = i end
        end
        if not heavy then return "stuck no marble is marked heavy" end
        local at
        for j = 1, #input.bin.slots do
            local s = model.bin.slots[j]
            if s and s.marble == heavy then at = j end
        end
        if not at then return "stuck the heavy marble is not in the bin" end
        A.until_(function() return model.masterEnabled and model.bin.slots[at].isEnabled end, 15000)
        A.wait(300)
        A.pressRect(input.bin.slots[at], "slot " .. at)
        A.until_(function() return model.inHand == heavy end, 3000)
        if model.inHand ~= heavy then return "stuck the heavy marble was not taken up" end
        A.pressRect(input.hole.hsDest, "the hole")
        A.wait(1500)
    end,
}

-- ── one line drawn through every node of a grid and back, along the segments the solution needs ──
-- The puzzle's table gives a grid of nodes, the directions a line may go (across and down only) and its solutions,
-- each a list of segments (pairs of nodes) the line must hold, with whether it counts now. The line is drawn in one
-- drag: pressed on a node, it follows the pointer from node to neighboring node; once every node is on it and the last
-- lies beside the first, it is closed and the script compares its segments with the solution's. A closed line through
-- every node holding every segment of the solution is worked out by a search, then dragged node by node.
local function cycleBoard(c)
    local input = c.input
    if type(input) ~= "table" or type(input.grid) ~= "table" or type(input.validDirections) ~= "table" then return nil end
    local g = input.grid
    if not (g.size and g.origin and g.tileSize and g.tileSpacing) then return nil end
    if type(input.solutions) ~= "table" or type(input.solutions[1]) ~= "table" or type(input.solutions[1].requiredSegments) ~= "table" then return nil end
    return input, g
end
function A.closedLine(w, h, needed)
    local function id(x, y) return (y - 1) * w + x end
    local need, needCount = {}, {}
    for _, seg in ipairs(needed) do
        local a, b = id(seg[1].x, seg[1].y), id(seg[2].x, seg[2].y)
        need[a] = need[a] or {} need[b] = need[b] or {}
        need[a][b], need[b][a] = true, true
    end
    for k, t in pairs(need) do local n = 0 for _ in pairs(t) do n = n + 1 end needCount[k] = n end
    local near = {}
    for y = 1, h do
        for x = 1, w do
            local list = {}
            for _, d in ipairs({ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) do
                local nx, ny = x + d[1], y + d[2]
                if nx >= 1 and ny >= 1 and nx <= w and ny <= h then list[#list + 1] = id(nx, ny) end
            end
            near[id(x, y)] = list
        end
    end
    local n = w * h
    local start = next(need) or 1
    local path, used, tries = { start }, { [start] = true }, 0
    -- (A node not on the line with fewer than two ways left to it, the line's end aside, cannot be passed through.)
    local function hopeless(at)
        for k = 1, n do
            if not used[k] then
                local ways = 0
                for _, m in ipairs(near[k]) do if not used[m] or m == at or m == start then ways = ways + 1 end end
                if ways < 2 then return true end
            end
        end
        return false
    end
    local function go(at)
        tries = tries + 1
        A.breathe(2000)
        if tries > 2000000 then return false end
        if #path == n then
            for _, m in ipairs(near[at]) do
                if m == start then
                    for a, t in pairs(need) do
                        for b in pairs(t) do
                            local ok = false
                            for i = 1, n do
                                local p, q = path[i], path[i % n + 1]
                                if (p == a and q == b) or (p == b and q == a) then ok = true break end
                            end
                            if not ok then return false end
                        end
                    end
                    return true
                end
            end
            return false
        end
        -- (Where a segment the solution needs leads from here to a node not yet on the line, the line goes by it; a
        -- node is joined only where each segment it needs to a node on the line already is the step taken.)
        local needLeft = false
        if need[at] then for m in pairs(need[at]) do if not used[m] then needLeft = true end end end
        for _, m in ipairs(near[at]) do
            if not used[m] and (not needLeft or need[at][m]) then
                local fine = true
                for other in pairs(need[m] or {}) do
                    if used[other] and other ~= at and not (other == start and #path == n - 1) then fine = false end
                end
                if fine then
                    used[m] = true
                    path[#path + 1] = m
                    if not hopeless(m) and go(m) then return true end
                    path[#path] = nil
                    used[m] = nil
                end
            end
        end
        return false
    end
    if not go(start) then return nil end
    local out = {}
    for i, k in ipairs(path) do out[i] = { x = (k - 1) % w + 1, y = math.floor((k - 1) / w) + 1 } end
    return out
end
A.kinds[#A.kinds + 1] = {
    name = "one line drawn through every node of a grid and back, along the segments the solution needs",
    fits = function(c) return cycleBoard(c) ~= nil end,
    solve = function(c)
        local input, g = cycleBoard(c)
        local sols = A.activeSolutions(input.solutions)
        if #sols == 0 then return "stuck no answer of the script's is active in this state" end
        local line = A.closedLine(g.size.x, g.size.y, sols[1].requiredSegments)
        if not line then return "stuck no closed line holds the solution's segments" end
        if not A.enabled(input, 60000) then return "stuck the puzzle was never enabled" end
        A.wait(1000)
        local pts = {}
        for _, t in ipairs(line) do
            local x = g.origin.x + (t.x - 1) * g.tileSpacing.x + g.tileSize.x / 2
            local y = g.origin.y + (t.y - 1) * g.tileSpacing.y + g.tileSize.y / 2
            local sx, sy = A.toScreen(nil, x, y)
            pts[#pts + 1] = sx .. " " .. sy
        end
        coroutine.yield("path " .. table.concat(pts, " "))
        A.wait(2000)
    end,
}

-- ── numbers in shuffled slots pressed in the order of a pattern, against the clock ──
-- The puzzle's table gives its slots (each a rectangle and its color in a picture of their shapes), a start button and
-- its patterns, each a list of numbers in order with a test of whether it counts now; the numbers are dealt to the
-- slots at random, and its slots' state keeps the number each slot shows. Once started, a click on a slot enters its
-- number; the script compares the numbers entered with the patterns, and a pattern met in time is the win. The start
-- button is pressed, then the slot of each number of the first pattern that counts (one not named as an extra first)
-- is clicked, at a point of its color in the shapes' picture, as quickly as the slots take clicks.
local function orderBoard(c)
    local input = c.input
    if type(input) ~= "table" or type(input.slots) ~= "table" or type(input.slots.refOvl) ~= "string" then return nil end
    if type(input.endgame) ~= "table" or type(input.endgame.patterns) ~= "table" or type(input.start) ~= "table" then return nil end
    if type(input.start.button) ~= "table" or input.start.button.onScreen == nil then return nil end
    local s1 = input.slots[1]
    if type(s1) ~= "table" or s1.onScreen == nil or s1.refColor == nil then return nil end
    return input
end
-- (A point of a rectangle where a picture is just the color given, the nearest such point to its middle.)
local function colorPoint(pic, rect, color)
    local mx, my = (rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2
    local best, bestD
    for y = rect.top, rect.bottom - 1, 2 do
        for x = rect.left, rect.right - 1, 2 do
            local a, r, g, b = krol.image_pixel(pic, x, y, true)
            if a == (color.a or 255) and r == color.r and g == color.g and b == color.b then
                local d = (x - mx) ^ 2 + (y - my) ^ 2
                if not bestD or d < bestD then best, bestD = { x, y }, d end
            end
        end
    end
    return best
end
A.kinds[#A.kinds + 1] = {
    name = "numbers in shuffled slots pressed in the order of a pattern, against the clock",
    fits = function(c) return orderBoard(c) ~= nil end,
    solve = function(c)
        local input = orderBoard(c)
        local gm = backing(c.made)
        local names = {}
        for name, pat in pairs(input.endgame.patterns) do
            local live = type(pat.active) ~= "function" or (pcall(pat.active) and pat.active())
            if live then names[#names + 1] = name end
        end
        local function extra(n) local low = string.lower(tostring(n)) return (low:find("egg", 1, true) or low:find("cheat", 1, true)) and 1 or 0 end
        A.sortBy(names, function(a, b)
            if extra(a) ~= extra(b) then return extra(a) < extra(b) end
            return tostring(a) < tostring(b)
        end)
        if #names == 0 then return "stuck no pattern of the script's counts in this state" end
        local pattern = input.endgame.patterns[names[1]]
        local slotsState
        local function isSlots(x)
            if type(x) == "table" and type(rawget(x, "colorLookup")) == "table" and type(rawget(x, "slots")) == "table" then slotsState = x return true end
        end
        A.reach(c.made, 10, isSlots)
        for _, st in ipairs(A.streamList and A.streamList() or {}) do
            for _, rec in ipairs(st.records or {}) do
                if not slotsState then A.reach(rec, 3, isSlots) end
            end
        end
        if not slotsState then return "stuck the slots' state was not found" end
        -- (The start button's place, whose transform carries the puzzle's figures to the screen.)
        local startRec
        if not A.until_(function()
            for _, cl in ipairs(A.clickables()) do
                if A.sameRect(cl.r.onScreen, input.start.button.onScreen) then startRec = cl.rec return true end
            end
        end, 30000) then return "stuck the start button never took a click" end
        A.press(startRec, "start")
        if type(gm) == "table" and gm.state ~= nil then
            if not A.until_(function() return gm.state == "playing" end, 30000) then return "stuck the game was never begun (" .. tostring(gm.state) .. ")" end
        end
        A.wait(200)
        local points = {}
        for i, s in ipairs(input.slots) do points[i] = colorPoint(input.slots.refOvl, s.onScreen, s.refColor) end
        for _, number in ipairs(pattern) do
            local at
            for i, s in ipairs(slotsState.slots) do if s.number == number then at = i end end
            if not at then return "stuck no slot shows the number " .. tostring(number) end
            local p = points[at]
            if not p then return "stuck slot " .. at .. " has no point of its color" end
            local sx, sy = A.toScreen(startRec, p[1], p[2])
            coroutine.yield(string.format("click %d %d", sx, sy))
        end
        A.wait(3000)
    end,
}

-- ── letters of words dragged along their rows to the solution's words ──
-- The puzzle's table gives its words (each its first letters as a text and the place of its first letter, the
-- letters spaced evenly along the row) and its solutions, each the words in order, with a test of whether it counts
-- now. A letter pressed is taken up; carried over another letter of its word, it moves there and the letters between
-- shift along; let go, it is put down. The script compares each word with the solution's once no letter is held. For
-- each word, each place in turn is given the letter the solution has there: the first letter of that kind not yet
-- placed is dragged to it over the letters between.
local function wordRows(c)
    local input = c.input
    if type(input) ~= "table" or type(input.words) ~= "table" or input.letterSpacing == nil or type(input.solutions) ~= "table" then return nil end
    local w1 = input.words[1]
    if type(w1) ~= "table" or type(w1.initial) ~= "string" or w1.leftLetterDest == nil then return nil end
    local s1 = input.solutions[1]
    if type(s1) ~= "table" or type(s1.words) ~= "table" or type(s1.words[1]) ~= "string" then return nil end
    if #s1.words[1] ~= #w1.initial then return nil end
    return input
end
A.kinds[#A.kinds + 1] = {
    name = "letters of words dragged along their rows to the solution's words",
    fits = function(c) return wordRows(c) ~= nil end,
    solve = function(c)
        local input = wordRows(c)
        local sols = A.activeSolutions(input.solutions)
        if #sols == 0 then return "stuck no answer of the script's is active in this state" end
        local want = sols[1].words
        if not A.enabled(input) then return "stuck the puzzle was never enabled" end
        -- (Each word's own state, where its letters stand now, known by its first letters.)
        local states = {}
        for _, st in ipairs(A.streamList and A.streamList() or {}) do
            for _, rec in ipairs(st.records or {}) do
                A.reach(rec, 5, function(x)
                    if type(x) == "table" then
                        local ok, yes = pcall(function() return type(x.original) == "string" and type(x.current) == "string" and x.isEditing ~= nil end)
                        if ok and yes then states[x] = true end
                    end
                end)
            end
        end
        -- (Or through the letters' places: each names its word, and its press handler holds the model of the words.)
        local byID = {}
        for _, st in ipairs(A.streamList and A.streamList() or {}) do
            for _, rec in ipairs(st.records or {}) do
                local r = backing(rec)
                local f = type(r) == "table" and rawget(r, "OnLeftDown")
                local id = type(r) == "table" and rawget(r, "wordID")
                if id ~= nil and type(f) == "function" then
                    local model = A.upvalue(f, "model")
                    local ok, w = pcall(function() return model.words[id] end)
                    if ok and w ~= nil then byID[id] = w end
                end
            end
        end
        local function stateOf(word, id)
            for s in pairs(states) do if s.original == word.initial then return s end end
            return byID[id]
        end
        -- (A point on a letter's place: its middle, in the puzzle's figures.)
        local function at(word, idx)
            local d = word.leftLetterDest
            return (d.left + d.right) / 2 + input.letterSpacing.x * (idx - 1), (d.top + d.bottom) / 2 + input.letterSpacing.y * (idx - 1)
        end
        A.wait(500)
        for id, word in ipairs(input.words) do
            local target = want[id]
            if type(target) ~= "string" or #target ~= #word.initial then return "stuck the solution has no word " .. id .. " of its length" end
            local st = stateOf(word, id)
            local now = st and st.current or word.initial
            for j = 1, #target do
                if now:sub(j, j) ~= target:sub(j, j) then
                    local from = now:find(target:sub(j, j), j + 1, true)
                    if not from then return "stuck word " .. id .. " has no letter " .. target:sub(j, j) .. " to move" end
                    -- (Carried straight from its place to the new one, then left until the letters have moved.)
                    local x0, y0 = at(word, from)
                    local x1, y1 = at(word, j)
                    local ax, ay = A.toScreen(nil, x0, y0)
                    local bx, by = A.toScreen(nil, x1, y1)
                    coroutine.yield(string.format("path %d %d %d %d", ax, ay, bx, by))
                    A.wait(math.floor((tonumber(input.animDuration) or 0.3) * 1000) + 400)
                    now = now:sub(1, j - 1) .. now:sub(from, from) .. now:sub(j, from - 1) .. now:sub(from + 1)
                    if st and st.current ~= now then return "stuck word " .. id .. " reads " .. tostring(st.current) .. " where " .. now .. " was meant" end
                end
            end
        end
        A.wait(1500)
    end,
}

end)()
