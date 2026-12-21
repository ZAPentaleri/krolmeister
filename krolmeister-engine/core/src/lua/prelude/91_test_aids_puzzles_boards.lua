-- Part of the Krolmeister Project (2019-2026).
-- ── test aids: the general puzzle test, the solvers of board kinds ────────
-- One solver per kind of board, shared by every game and every puzzle of that kind. Each knows its kind by what the
-- puzzle's own tables hold (a grid of the game's shape and what its tiles keep, the parts it lists, the rules it
-- checks by), reads the board and its state from them, works out a solve under the rule the script checks, and plays
-- it as the puzzle's own inputs through the same actions the search uses (clicks on its places, clicks on points of
-- its board, keys). The script's own test judges the result. A kind's solver is tried before the search; where it
-- finds the puzzle is not of its kind after all, or gives up, the search goes on as ever.
PuzzleAid = PuzzleAid or {}
;(function()
local A = PuzzleAid
local backing, field = A.backing, A.field
A.kinds = {}

-- ── reading a puzzle's tables ──
-- (Each value reached from a table and the functions it holds, to a depth: fields, then the values those functions
-- hold as their own; `visit(value, path)` for each, stopping where it gives true.)
function A.reach(root, most, visit)
    local seen = {}
    local function walk(x, depth)
        x = backing(x)
        local t = type(x)
        if (t ~= "table" and t ~= "function") or seen[x] or (A.fixed or {})[x] then return end
        seen[x] = true
        if visit(x) then return true end
        if depth >= most then return end
        if t == "table" then
            for _, v in next, x do
                if (type(v) == "table" or type(v) == "function" or type(v) == "userdata") and walk(v, depth + 1) then return true end
            end
        elseif A.scriptFunction(x) then
            for i = 1, 255 do
                local name, v = debug.getupvalue(x, i)
                if name == nil then break end
                if (type(v) == "table" or type(v) == "function" or type(v) == "userdata") and walk(v, depth + 1) then return true end
            end
        end
    end
    walk(root, 0)
end

-- (Whether a table is a grid of the games' shape: tiles kept by row, a size, an origin and a tile spacing, and its
-- own Retrieve and Tile2Area.)
function A.isGrid(t)
    return type(t) == "table" and type(rawget(t, "tiles")) == "table" and type(rawget(t, "Retrieve")) == "function"
        and type(rawget(t, "Tile2Area")) == "function" and rawget(t, "size") ~= nil and rawget(t, "origin") ~= nil
end
-- The puzzle's grid: the first of the games' grids reached from the puzzle's table and its functions.
function A.gridOf(p, most)
    local found
    A.reach(p, most or 3, function(x) if A.isGrid(x) then found = x return true end end)
    return found
end
-- (Each tile of a grid: its x, y and what it keeps.)
function A.tiles(g)
    local out = {}
    local sx, sy = g.size.x, g.size.y
    for y = 1, sy do
        for x = 1, sx do
            local ok, v = pcall(g.Retrieve, g, x, y)
            out[#out + 1] = { x = x, y = y, v = ok and v or nil }
        end
    end
    return out
end
-- (A tile's middle, in the grid's figures.)
function A.tileMiddle(g, x, y)
    local r = g:Tile2Area(x, y)
    return (r.left + r.right) / 2, (r.top + r.bottom) / 2
end

-- ── points of a record's board on the screen ──
-- A click on a point of a record's board (`right` for the right button).
function A.clickOn(rec, x, y, right)
    local sx, sy = A.toScreen(rec, x, y)
    coroutine.yield(string.format("%s %d %d", right and "rclick" or "click", sx, sy))
end
-- (The game given a moment, inside a long working-out, so no frame runs on without end.)
local work = 0
function A.breathe(every)
    work = work + 1
    if work % (every or 5000) == 0 then A.wait(1) end
end

-- (A list put in order by a test of its own; the games' scripts give table.sort a form of their own.)
function A.sortBy(list, less)
    for i = 2, #list do
        local v, j = list[i], i - 1
        while j >= 1 and less(v, list[j]) do list[j + 1] = list[j] j = j - 1 end
        list[j + 1] = v
    end
    return list
end
-- (A list of the puzzle's parts: a list of tables each with a field of a given kind.)
local function listOf(t, test)
    if type(t) ~= "table" or #t < 2 then return false end
    for _, x in ipairs(t) do if not test(backing(x)) then return false end end
    return true
end
A.listOf = listOf

-- ── a chain of numbers on a grid (Hidato) ──
-- The puzzle lists its numbers (each with its number `idx`, its state and the tile it is on) and keeps a grid whose
-- tiles hold the number on them, the fixed ones marked so. The script's test: each number and the next are on
-- neighboring tiles (the grid's own AreNeighbors). The open tiles are filled by a search for such a path through the
-- fixed numbers, and each number is placed by its own controls: taken from the tray (its hotspot) and let go on its
-- tile.
local function chainBoard(c)
    local p = backing(c.made)
    if type(p) ~= "table" then return nil end
    local list = rawget(p, "numList")
    if not listOf(list, function(n) return type(n) == "table" and type(n.idx) == "number" and n.state ~= nil end) then return nil end
    local g = A.gridOf(p, 3)
    if not g or type(g.AreNeighbors) ~= "function" then return nil end
    local open, fixedAt = {}, {}
    for _, t in ipairs(A.tiles(g)) do
        if type(t.v) == "table" then
            if t.v.fixed and t.v.num then fixedAt[backing(t.v.num).idx] = t else open[#open + 1] = t end
        end
    end
    if not next(fixedAt) then return nil end
    return p, list, g, open, fixedAt
end
function A.chainPath(g, n, open, fixedAt)
    local all = {}
    for _, t in ipairs(open) do all[#all + 1] = t end
    for _, t in pairs(fixedAt) do all[#all + 1] = t end
    local near = {}
    for i, a in ipairs(all) do
        near[a] = {}
        for j, b in ipairs(all) do
            if i ~= j and g:AreNeighbors(Point:New(a.x, a.y), Point:New(b.x, b.y)) then near[a][#near[a] + 1] = b end
        end
    end
    -- (Steps between tiles, for leaving out a path that cannot reach the next fixed number in time.)
    local dist = {}
    for _, a in ipairs(all) do
        local d, queue, head = { [a] = 0 }, { a }, 1
        while queue[head] do
            local x = queue[head] head = head + 1
            for _, y in ipairs(near[x]) do if d[y] == nil then d[y] = d[x] + 1 queue[#queue + 1] = y end end
        end
        dist[a] = d
        A.breathe(50)
    end
    local nextFixed, isFixed = {}, {}
    for _, t in pairs(fixedAt) do isFixed[t] = true end
    local after = nil
    for k = n, 1, -1 do nextFixed[k] = after if fixedAt[k] then after = k end end
    local at, used = {}, {}
    local tries = 0
    local function go(k)
        tries = tries + 1
        A.breathe(2000)
        if tries > 3000000 then return false end
        if k > n then return true end
        local prev = at[k - 1]
        local f = fixedAt[k]
        if f then
            if prev and dist[prev][f] ~= 1 then return false end
            at[k] = f
            if go(k + 1) then return true end
            at[k] = nil
            return false
        end
        local nf = nextFixed[k]
        for _, t in ipairs(prev and near[prev] or open) do
            if not used[t] and not isFixed[t] then
                local d = nf and dist[t][fixedAt[nf]]
                if not nf or (d ~= nil and d <= nf - k) then
                    used[t], at[k] = true, t
                    if go(k + 1) then return true end
                    used[t], at[k] = nil, nil
                end
            end
        end
        return false
    end
    if go(1) then return at end
    return nil
end
A.kinds[#A.kinds + 1] = {
    name = "a chain of numbers on a grid",
    fits = function(c) return chainBoard(c) ~= nil end,
    solve = function(c)
        local p, list, g, open, fixedAt = chainBoard(c)
        local at = A.chainPath(g, #list, open, fixedAt)
        if not at then return "stuck no path through the fixed numbers" end
        for _ = 1, #list * 4 do
            local held, trayed
            for _, num in ipairs(list) do
                local b = backing(num)
                if b.state == "held" then held = b end
                if b.state == "trayed" and (not trayed or b.idx < trayed.idx) then trayed = b end
            end
            if held then
                local t = at[held.idx]
                local x, y = A.tileMiddle(g, t.x, t.y)
                A.clickOn(c.made, x, y)
                A.wait(300)
            elseif trayed then
                A.press(trayed.hs, "number " .. trayed.idx)
                A.wait(300)
            else
                break
            end
        end
        A.wait(500)
    end,
}

-- ── a picture painted on a grid to the script's answer (nonogram) ──
-- The puzzle keeps a grid of one letter per tile, and its table gives the answer as rows of letters of the grid's
-- size; the script compares tile by tile. Each tile that differs is clicked (and, where a left click does not give
-- the answer's letter, clicked with the right button) on the board, until it reads as the answer does.
local function answerRows(input, g)
    local found
    A.reach(input, 2, function(x)
        if type(x) == "table" and #x == g.size.y and #x > 0 then
            for _, row in ipairs(x) do if type(row) ~= "string" or #row ~= g.size.x then return false end end
            found = x
            return true
        end
    end)
    return found
end
local function paintBoard(c)
    local p = backing(c.made)
    if type(p) ~= "table" then return nil end
    local g = A.gridOf(p, 2)
    if not g then return nil end
    for _, t in ipairs(A.tiles(g)) do if t.v ~= nil and type(t.v) ~= "string" then return nil end end
    local rows = answerRows(c.input, g)
    if not rows then return nil end
    return p, g, rows
end
A.kinds[#A.kinds + 1] = {
    name = "a picture painted on a grid",
    fits = function(c) return paintBoard(c) ~= nil end,
    solve = function(c)
        local _, g, rows = paintBoard(c)
        for y = 1, g.size.y do
            for x = 1, g.size.x do
                local want = rows[y]:sub(x, x)
                for try = 1, 4 do
                    local now = g:Retrieve(x, y)
                    if now == want or (now == nil and want == " ") then break end
                    local mx, my = A.tileMiddle(g, x, y)
                    A.clickOn(c.made, mx, my, try % 2 == 0)
                    A.wait(100)
                end
            end
        end
        A.wait(500)
    end,
}

-- ── a grid of values with regions each holding every value once (sudoku) ──
-- The puzzle lists its regions (each a start and a finish tile), keeps a grid whose tiles each hold their mode (the
-- value set on them, by its name) and a hotspot, and has a hotspot for each mode; its test is that each region holds
-- each value once. The grid is filled by a search under that rule from the fixed tiles, and each open tile given its
-- value by its own controls: the value's mode chosen, then the tile clicked.
local function regionBoard(c)
    local p = backing(c.made)
    if type(p) ~= "table" then return nil end
    local regions, modes = rawget(p, "regions"), rawget(p, "modes")
    if not listOf(regions, function(r) return type(r) == "table" and r.start ~= nil and r.finish ~= nil end) then return nil end
    if type(modes) ~= "table" then return nil end
    local g = A.gridOf(p, 3)
    if not g then return nil end
    local values = {}
    for name, m in pairs(modes) do
        if type(m) == "table" and not m.isErase and m.hs then values[#values + 1] = name end
    end
    A.sortBy(values, function(a, b) return tostring(a) < tostring(b) end)
    if #values < 2 then return nil end
    return p, regions, modes, g, values
end
function A.fillRegions(cells, regions, values)
    -- cells: list of { x, y, v (value or nil), fixed }; each region a list of cells.
    local inRegions = {}
    for _, c in ipairs(cells) do inRegions[c] = {} end
    for _, r in ipairs(regions) do for _, c in ipairs(r) do table.insert(inRegions[c], r) end end
    local function allowed(c, v)
        for _, r in ipairs(inRegions[c]) do
            for _, o in ipairs(r) do if o ~= c and o.v == v then return false end end
        end
        return true
    end
    local tries = 0
    local function go()
        tries = tries + 1
        A.breathe(2000)
        if tries > 2000000 then return false end
        -- (The open cell with the fewest values left first.)
        local best, bestList
        for _, c in ipairs(cells) do
            if c.v == nil and #inRegions[c] > 0 then
                local list = {}
                for _, v in ipairs(values) do if allowed(c, v) then list[#list + 1] = v end end
                if not best or #list < #bestList then best, bestList = c, list end
                if #list == 0 then return false end
            end
        end
        if not best then return true end
        for _, v in ipairs(bestList) do
            best.v = v
            if go() then return true end
        end
        best.v = nil
        return false
    end
    return go()
end
A.kinds[#A.kinds + 1] = {
    name = "regions each holding every value once",
    fits = function(c) return regionBoard(c) ~= nil end,
    solve = function(c)
        local p, regions, modes, g, values = regionBoard(c)
        local cells, byXY = {}, {}
        for _, t in ipairs(A.tiles(g)) do
            if type(t.v) == "table" then
                local m = t.v.mode
                local cell = { x = t.x, y = t.y, tile = t.v, fixed = t.v.fixed, v = (t.v.fixed and m) and m.name or nil }
                cells[#cells + 1] = cell
                byXY[t.x .. "," .. t.y] = cell
            end
        end
        local list = {}
        for _, r in ipairs(regions) do
            local one = {}
            for y = r.start.y, r.finish.y do
                for x = r.start.x, r.finish.x do
                    local cell = byXY[x .. "," .. y]
                    if cell then one[#one + 1] = cell end
                end
            end
            list[#list + 1] = one
        end
        if not A.fillRegions(cells, list, values) then return "stuck the fixed values have no filling under the regions' rule" end
        for _, v in ipairs(values) do
            local m = modes[v]
            local chosen = false
            for _, cell in ipairs(cells) do
                local now = cell.tile.mode
                if not cell.fixed and cell.v == v and not (now and now.name == v) then
                    if not chosen and not (m.highlightOvl and m.highlightOvl.active) then
                        A.press(m.hs, "value " .. tostring(v))
                        A.wait(250)
                    end
                    chosen = true
                    A.press(cell.tile.hs, "tile " .. cell.x .. "," .. cell.y)
                    A.wait(250)
                end
            end
        end
        A.wait(500)
    end,
}

-- ── a board game of captures against the computer (Landrush) ──
-- The puzzle keeps the player taking the turn (one of its players marked as the computer by `ai`), the move the
-- script has worked out as the best for that turn (`bestMove`, as it plays for the computer) and a grid whose tiles
-- each have a hotspot. No answer is fixed, so it is played by the game's own scoring: on each of the player's turns
-- the tile of the script's best move is clicked, to the end of the game, which the script scores.
local function captureBoard(c)
    local p = backing(c.made)
    if type(p) ~= "table" or type(rawget(p, "curPlayer")) ~= "table" or type(rawget(p, "TakeTurn")) ~= "function" then return nil end
    local ai = false
    for _, pl in ipairs(rawget(p, "players") or {}) do if type(pl) == "table" and pl.ai then ai = true end end
    if not ai then return nil end
    local g = A.gridOf(p, 2)
    if not g then return nil end
    return p, g
end
-- (The move to make, under the script's rule: a move takes every free tile of one color joined to the tiles of that
-- color next to the player's own (at the first move, those joined to a tile on the edge). Each move is tried with the
-- rest of the game played out as the computer plays, each side taking the most; the move that leaves the player the
-- most over the computer is chosen, the larger take first among equals. Gives a tile of it, or nil.)
function A.captureChoice(g, me, other)
    local W, H = g.size.x, g.size.y
    local owner, color = {}, {}
    for y = 1, H do
        for x = 1, W do
            local d = g:Retrieve(x, y)
            owner[y * 1000 + x] = d and d.player
            color[y * 1000 + x] = d and d.baseColor
        end
    end
    local function free(k) return owner[k] == nil and color[k] ~= nil end
    local function near(k)
        local x, y = k % 1000, math.floor(k / 1000)
        local out = {}
        if x > 1 then out[#out + 1] = k - 1 end
        if x < W then out[#out + 1] = k + 1 end
        if y > 1 then out[#out + 1] = k - 1000 end
        if y < H then out[#out + 1] = k + 1000 end
        return out
    end
    local function moves(P)
        local hot, list = {}, {}
        for k, o in pairs(owner) do
            if o == P then
                for _, n in ipairs(near(k)) do
                    if free(n) then
                        local c = color[n]
                        if not hot[c] then hot[c] = {} list[#list + 1] = c end
                        table.insert(hot[c], n)
                    end
                end
            end
        end
        local out = {}
        for _, c in ipairs(list) do out[#out + 1] = hot[c] end
        if #out == 0 then
            for k in pairs(owner) do
                local x, y = k % 1000, math.floor(k / 1000)
                if free(k) and (x == 1 or y == 1 or x == W or y == H) then out[#out + 1] = { k } end
            end
        end
        return out
    end
    local function take(P, starts)
        local got, queue = {}, {}
        for _, k in ipairs(starts) do if free(k) then owner[k] = P got[#got + 1] = k queue[#queue + 1] = k end end
        local c = color[starts[1]]
        local i = 1
        while queue[i] do
            for _, n in ipairs(near(queue[i])) do
                if free(n) and color[n] == c then owner[n] = P got[#got + 1] = n queue[#queue + 1] = n end
            end
            i = i + 1
        end
        return got
    end
    local function undo(got) for _, k in ipairs(got) do owner[k] = nil end end
    -- (The rest of the game played out from a move, each side taking the move that takes the most, as the
    -- computer plays: what the player gains over it.)
    local function greedy(P)
        local bestM, bestN
        for _, m in ipairs(moves(P)) do
            local g2 = take(P, m)
            if not bestN or #g2 > bestN then bestM, bestN = m, #g2 end
            undo(g2)
        end
        return bestM
    end
    local function playOut()
        local done, margin, turn = {}, 0, other
        for _ = 1, W * H do
            A.breathe(500)
            local m = greedy(turn)
            if not m then
                turn = turn == me and other or me
                m = greedy(turn)
                if not m then break end
            end
            local g2 = take(turn, m)
            done[#done + 1] = g2
            margin = margin + (turn == me and #g2 or -#g2)
            turn = turn == me and other or me
        end
        for i = #done, 1, -1 do undo(done[i]) end
        return margin
    end
    local best, bestScore, bestTake
    for _, m in ipairs(moves(me)) do
        local got = take(me, m)
        local rest = playOut()
        undo(got)
        local score = #got + rest
        if not best or score > bestScore or (score == bestScore and #got > bestTake) then best, bestScore, bestTake = m[1], score, #got end
    end
    if not best then return nil end
    return Point:New(best % 1000, math.floor(best / 1000))
end
A.kinds[#A.kinds + 1] = {
    name = "a board game of captures against the computer",
    fits = function(c) return captureBoard(c) ~= nil end,
    solve = function(c)
        local p, g = captureBoard(c)
        local turns = 0
        while not p.over and turns < 400 do
            if not A.until_(function() return p.over or (not p.curPlayer.ai and p.bestMove ~= nil) end, 20000) then break end
            if p.over then break end
            local at = A.captureChoice(g, p.curPlayer, p.nextPlayer) or p.bestMove
            local data = g:Retrieve(at)
            if not data or not data.hs then return "stuck the best move has no place to click" end
            local before = p.curPlayer
            A.press(data.hs, "tile")
            A.wait(300)
            A.until_(function() return p.over or p.curPlayer ~= before end, 5000)
            turns = turns + 1
        end
        A.until_(function() return p.win ~= nil or p.lose ~= nil end, 20000)
        A.wait(1000)
        if p.win ~= true and p.lose then return "uncovered played to the end by the game's own scoring (each move tried with the rest of the game played out as the computer plays), and the computer won" end
    end,
}

-- ── pairs of cards turned over (memory) ──
-- The puzzle lists its cards, each a hotspot keeping the number of its picture; each number is on two cards, wherever
-- the deal has put them. Once the cards are dealt and may be turned (each takes a click), each pair's two cards are
-- clicked in turn; the script counts the pairs found.
local function pairCards(c)
    local p = backing(c.made)
    if type(p) ~= "table" then return nil end
    local best
    for k, list in next, p do
        if type(k) == "string" and type(list) == "table" and #list >= 4 then
            local cards = {}
            for _, x in ipairs(list) do cards[#cards + 1] = backing(x) end
            if #cards == #list and type(cards[1]) == "table" then
                for f, v in next, cards[1] do
                    if type(f) == "string" and type(v) == "number" then
                        local count, ok = {}, true
                        for _, card in ipairs(cards) do
                            local n = card[f]
                            if type(n) ~= "number" or not card.onScreen then ok = false break end
                            count[n] = (count[n] or 0) + 1
                        end
                        if ok then for _, n in pairs(count) do if n ~= 2 then ok = false end end end
                        if ok and next(count) then best = { list = list, cards = cards, f = f } break end
                    end
                end
            end
        end
        if best then break end
    end
    if not best then return nil end
    return p, best
end
A.kinds[#A.kinds + 1] = {
    name = "pairs of cards turned over",
    fits = function(c) return pairCards(c) ~= nil end,
    solve = function(c)
        local p, set = pairCards(c)
        local function clickable(card)
            for _, cl in ipairs(A.clickables()) do if cl.r == card then return true end end
            return false
        end
        -- (The deal: until every card takes a click.)
        if not A.until_(function()
            for _, card in ipairs(set.cards) do if not clickable(card) then return false end end
            return true
        end, 30000) then return "stuck the cards never all took a click" end
        local byN, order = {}, {}
        for i, card in ipairs(set.cards) do
            local n = card[set.f]
            if not byN[n] then byN[n] = {} order[#order + 1] = n end
            table.insert(byN[n], set.list[i])
        end
        for _, n in ipairs(order) do
            local pair = byN[n]
            A.until_(function() return clickable(backing(pair[1])) end, 8000)
            A.press(pair[1], "card " .. tostring(n))
            A.until_(function() return clickable(backing(pair[2])) end, 8000)
            A.press(pair[2], "its pair")
            A.wait(300)
        end
        A.wait(1500)
    end,
}

-- ── blocks slid on a grid (sliding blocks) ──
-- The puzzle lists its blocks, each keeping its top left tile and its tiles and sliding a tile at a time by its own
-- TrySlide, on a grid that holds each block on its tiles; its own IsSolved says when the board is solved. The moves
-- are found by a search over the board as the script's own TrySlide moves it and its IsSolved judges it (the board put
-- back as it was after), then played as drags of each block a tile at a time.
local function slideBoard(c)
    local p = backing(c.made)
    if type(p) ~= "table" or type(rawget(p, "IsSolved")) ~= "function" then return nil end
    local blocks = {}
    for name, b in next, rawget(p, "cars") or rawget(p, "blocks") or rawget(p, "pieces") or {} do
        if type(b) == "table" and type(b.TrySlide) == "function" and b.tileLT and b.tiles then blocks[#blocks + 1] = b end
    end
    if #blocks < 2 then return nil end
    A.sortBy(blocks, function(a, b) return tostring(a.name) < tostring(b.name) end)
    local g = A.gridOf(p, 3)
    if not g then return nil end
    return p, blocks, g
end
local STEPS4 = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }
function A.slidePlan(p, blocks)
    local function key()
        local parts = {}
        for i, b in ipairs(blocks) do parts[i] = b.inGrid and (b.tileLT.x .. "," .. b.tileLT.y) or "-" end
        return table.concat(parts, ";")
    end
    local function slide(b, dx, dy) return b:TrySlide(Point:New(dx, dy)) end
    local start = key()
    local seen, queue, head = { [start] = { prev = nil } }, { { key = start, path = {} } }, 1
    local found
    local current = {}  -- (the path of moves the board stands at now)
    local function goTo(path)
        -- (Back to the start along the moves made, then on along the path.)
        for i = #current, 1, -1 do local m = current[i] slide(m.b, -m.dx, -m.dy) end
        current = {}
        for _, m in ipairs(path) do slide(m.b, m.dx, m.dy) current[#current + 1] = m end
    end
    local LIMIT = 60000
    while queue[head] and not found and head < LIMIT do
        local node = queue[head]
        head = head + 1
        goTo(node.path)
        for _, b in ipairs(blocks) do
            for _, d in ipairs(STEPS4) do
                A.breathe(500)
                if b.inGrid and slide(b, d[1], d[2]) then
                    local k = key()
                    if not seen[k] then
                        seen[k] = true
                        local path = {}
                        for i, m in ipairs(node.path) do path[i] = m end
                        path[#path + 1] = { b = b, dx = d[1], dy = d[2] }
                        local ok, solved = pcall(p.IsSolved, p)
                        if ok and solved then found = path end
                        queue[#queue + 1] = { key = k, path = path }
                    end
                    slide(b, -d[1], -d[2])
                    if found then break end
                end
            end
            if found then break end
        end
    end
    goTo({})
    return found
end
A.kinds[#A.kinds + 1] = {
    name = "blocks slid on a grid",
    fits = function(c) return slideBoard(c) ~= nil end,
    solve = function(c)
        local p, blocks, g = slideBoard(c)
        A.until_(function() return not p.blockedAtStart end, 15000)
        local path = A.slidePlan(p, blocks)
        if not path then return "stuck no moves of the blocks reach a solve" end
        for _, m in ipairs(path) do
            local t
            for _, tile in ipairs(m.b.tiles) do t = t or tile end
            if type(m.b.tiles.Iter) == "function" then for _, tile in m.b.tiles:Iter() do t = tile break end end
            local x, y = A.tileMiddle(g, t.x, t.y)
            local x2, y2 = A.tileMiddle(g, t.x + m.dx, t.y + m.dy)
            local sx, sy = A.toScreen(c.made, x, y)
            local tx, ty = A.toScreen(c.made, x2, y2)
            coroutine.yield(string.format("drag %d %d %d %d", sx, sy, tx, ty))
            A.wait(200)
        end
        A.wait(500)
    end,
}

-- ── pairs of endpoints joined by paths on a grid (wires) ──
-- The puzzle's state keeps a path for each color, each joining the color's two endpoints on a grid of tiles that each
-- hold one color at most, and its own IsSolved says every color's path joins its endpoints. The paths are found by a
-- search that lays one color at a time, cell by cell, leaving out any step after which some color left can no longer
-- reach its other endpoint; each path is then drawn as the player draws it, from one endpoint along its tiles to the
-- other with the button held.
local function wireBoard(c)
    local found
    -- (The puzzle and what the makers it is made with gave, as the scene made them.)
    local roots = { c.made }
    for _, e in ipairs(A.made or {}) do if e ~= c and e.scene == c.scene then roots[#roots + 1] = e.made end end
    A.reach(roots, 4, function(x)
        if type(x) == "table" and type(rawget(x, "Endpoints")) == "function" and type(rawget(x, "AddToPath")) == "function"
           and type(rawget(x, "IsSolved")) == "function" and type(rawget(x, "PathHeadOf")) == "function" then
            found = x
            return true
        end
    end)
    if not found then return nil end
    local g
    A.reach(found, 3, function(x) if A.isGrid(x) then g = x return true end end)
    if not g then return nil end
    local ends = {}
    local ok = pcall(function()
        for color, tile in found:Endpoints() do
            ends[color] = ends[color] or {}
            table.insert(ends[color], { x = tile.x, y = tile.y })
        end
    end)
    if not ok or not next(ends) then return nil end
    return found, g, ends
end
function A.wirePaths(g, ends)
    local W, H = g.size.x, g.size.y
    local owner = {}
    local function id(x, y) return (y - 1) * W + x end
    local colors = {}
    for color, list in pairs(ends) do
        if #list == 2 then
            colors[#colors + 1] = color
            owner[id(list[1].x, list[1].y)] = color
            owner[id(list[2].x, list[2].y)] = color
        end
    end
    A.sortBy(colors, function(a, b)
        local da = math.abs(ends[a][1].x - ends[a][2].x) + math.abs(ends[a][1].y - ends[a][2].y)
        local db = math.abs(ends[b][1].x - ends[b][2].x) + math.abs(ends[b][1].y - ends[b][2].y)
        if da ~= db then return da < db end
        return tostring(a) < tostring(b)
    end)
    local dirs = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }
    local function reachable(color, fx, fy)
        local tx, ty = ends[color][2].x, ends[color][2].y
        local seen, queue, head = { [id(fx, fy)] = true }, { { fx, fy } }, 1
        while queue[head] do
            local q = queue[head] head = head + 1
            for _, d in ipairs(dirs) do
                local nx, ny = q[1] + d[1], q[2] + d[2]
                if nx >= 1 and ny >= 1 and nx <= W and ny <= H and not seen[id(nx, ny)] then
                    if nx == tx and ny == ty then return true end
                    if owner[id(nx, ny)] == nil then seen[id(nx, ny)] = true queue[#queue + 1] = { nx, ny } end
                end
            end
        end
        return false
    end
    local paths, tries = {}, 0
    local function go(ci, x, y, path)
        tries = tries + 1
        A.breathe(1000)
        if tries > 2000000 then return false end
        local color = colors[ci]
        if not color then return true end
        local tx, ty = ends[color][2].x, ends[color][2].y
        for _, d in ipairs(dirs) do
            local nx, ny = x + d[1], y + d[2]
            if nx >= 1 and ny >= 1 and nx <= W and ny <= H then
                if nx == tx and ny == ty then
                    path[#path + 1] = { x = nx, y = ny }
                    paths[color] = path
                    local nextColor = colors[ci + 1]
                    if not nextColor or go(ci + 1, ends[nextColor][1].x, ends[nextColor][1].y, { { x = ends[nextColor][1].x, y = ends[nextColor][1].y } }) then return true end
                    paths[color] = nil
                    path[#path] = nil
                elseif owner[id(nx, ny)] == nil then
                    owner[id(nx, ny)] = color
                    path[#path + 1] = { x = nx, y = ny }
                    local fine = reachable(color, nx, ny)
                    for k = ci + 1, #colors do
                        if not fine then break end
                        local o = colors[k]
                        fine = reachable(o, ends[o][1].x, ends[o][1].y)
                    end
                    if fine and go(ci, nx, ny, path) then return true end
                    path[#path] = nil
                    owner[id(nx, ny)] = nil
                end
            end
        end
        return false
    end
    if #colors == 0 then return nil end
    local first = colors[1]
    if go(1, ends[first][1].x, ends[first][1].y, { { x = ends[first][1].x, y = ends[first][1].y } }) then return paths, colors end
    return nil
end
A.kinds[#A.kinds + 1] = {
    name = "pairs of endpoints joined by paths on a grid",
    fits = function(c) return wireBoard(c) ~= nil end,
    won = function(c)
        local gs = wireBoard(c)
        local ok, yes = pcall(gs.IsSolved, gs)
        return ok and yes == true, "its own IsSolved"
    end,
    solve = function(c)
        local gs, g, ends = wireBoard(c)
        A.until_(function() return backing(c.made).state ~= "waitingToStart" end, 15000)
        local paths, colors = A.wirePaths(g, ends)
        if not paths then return "stuck no paths join every pair of endpoints" end
        for _, color in ipairs(colors) do
            local pts = {}
            for _, t in ipairs(paths[color]) do
                local x, y = A.tileMiddle(g, t.x, t.y)
                local sx, sy = A.toScreen(c.made, x, y)
                pts[#pts + 1] = sx .. " " .. sy
            end
            coroutine.yield("path " .. table.concat(pts, " "))
            A.wait(400)
        end
        A.wait(500)
    end,
}

-- ── keys on the screen named by what they type (an on-screen keyboard) ──
-- The puzzle keeps its keys by the letter each types, each with a hotspot, and its table gives its answers as texts
-- and names its keys that enter (and those that add a mark to the next letter, as shift does, with the mark each
-- adds). The script compares what was keyed with its answers once an enter key is pressed. The answer is keyed letter
-- by letter, each mark it carries by its own key first, then entered.
local function screenKeys(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" then return nil end
    local keys = rawget(p, "keys")
    if type(keys) ~= "table" then return nil end
    local single = 0
    for name, k in pairs(keys) do
        if type(name) == "string" and #name == 1 and type(k) == "table" and k.hs then single = single + 1 end
    end
    if single < 10 then return nil end
    local fk = input.functionKeys
    if type(fk) ~= "table" or type(fk.enterKeys) ~= "table" or type(fk.enterKeys.index) ~= "table" then return nil end
    local sols = input.solutions
    if type(sols) ~= "table" or type(sols[1]) ~= "string" then return nil end
    return p, keys, fk, sols
end
A.kinds[#A.kinds + 1] = {
    name = "keys on the screen named by what they type",
    fits = function(c) return screenKeys(c) ~= nil end,
    solve = function(c)
        local p, keys, fk, sols = screenKeys(c)
        local marks = {}
        for cmd, text in pairs(rawget(p, "commandStrings") or {}) do
            local held = fk[string.lower(cmd) .. "Keys"]
            if type(held) == "table" and type(held.index) == "table" and held.index[1] then marks[text] = held.index[1] end
        end
        local answer = sols[1]
        local i = 1
        while i <= #answer do
            local ch = answer:sub(i, i)
            i = i + 1
            local before = {}
            while answer:sub(i, i) == "|" do
                local close = answer:find("|", i + 1, true)
                if not close then break end
                local mark = answer:sub(i, close)
                if not marks[mark] then break end
                before[#before + 1] = marks[mark]
                i = close + 1
            end
            for _, m in ipairs(before) do
                A.press(keys[m].hs, "mark " .. m)
                A.wait(200)
            end
            local k = keys[ch] or keys[ch:lower()]
            if not k then return "stuck the answer has a letter no key types: " .. ch end
            A.press(k.hs, "key " .. ch)
            A.wait(250)
        end
        local enter = keys[fk.enterKeys.index[1]]
        if not enter then return "stuck no enter key" end
        A.press(enter.hs, "enter")
        A.wait(800)
    end,
}

-- ── a player of recordings (a tape player) ──
-- The puzzle lists its tracks, each chosen by a hotspot of its own and holding its parts, each part naming the flags
-- the script sets as it is begun and as it ends; its Play control plays the chosen track. Its goal, as the game judges
-- it, is that every track there is to play has been heard: the flags its parts name set. Each track is chosen and
-- played to its end.
-- (A name's value in the game's stores: the brain's element of that name, else the first store that has it set.)
local function storeValue(name)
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
-- (Whether a store's value is set: true, or a number other than 0, as the brain keeps them.)
function A.isSet(v) return v == true or (type(v) == "number" and v ~= 0) end
local function playerTracks(c)
    local p = backing(c.made)
    if type(p) ~= "table" then return nil end
    local tracks, controls = rawget(p, "tracks"), rawget(p, "controls")
    if type(tracks) ~= "table" or type(controls) ~= "table" or not controls.Play then return nil end
    local list = {}
    for id, t in ipairs(tracks) do
        if type(t) == "table" and t.selectHS and type(t.library) == "table" then
            local flags = {}
            for _, part in ipairs(t.library) do
                for _, f in ipairs({ part.beginFlag, part.endFlag }) do
                    if type(f) == "string" and f ~= "" then flags[#flags + 1] = f end
                end
            end
            list[#list + 1] = { id = id, track = t, flags = flags }
        end
    end
    local named = 0
    for _, t in ipairs(list) do named = named + #t.flags end
    if #list == 0 or named == 0 then return nil end
    return p, list, controls
end
A.kinds[#A.kinds + 1] = {
    name = "a player of recordings",
    fits = function(c) return playerTracks(c) ~= nil end,
    won = function(c)
        local _, list = playerTracks(c)
        if not list then return false end
        for _, t in ipairs(list) do
            for _, f in ipairs(t.flags) do if not A.isSet(storeValue(f)) then return false end end
        end
        return true, "every track heard (the flags its parts name set)"
    end,
    solve = function(c)
        local p, list, controls = playerTracks(c)
        for _, t in ipairs(list) do
            if p.curTrack ~= t.id then
                A.press(t.track.selectHS, "track " .. t.id)
                A.wait(400)
            end
            -- (A track that is playing already is left to play: Play again would begin it again.)
            if not (p.curTrack == t.id and p.activeControl ~= nil and p.activeControl == controls.Play) then
                A.press(controls.Play.hotspot or controls.Play, "play")
            end
            local function heard()
                for _, f in ipairs(t.flags) do if not A.isSet(storeValue(f)) then return false end end
                return true
            end
            local total = (t.track.TotalTime or 60) * 1000 + 5000
            A.until_(heard, math.min(total, 600000))
            A.wait(500)
        end
        A.wait(500)
    end,
}

-- ── pieces put together where they lie in the picture (jigsaw) ──
-- The puzzle lists its pieces, each taken up by one hotspot and put down by another, turned a quarter at a time while
-- held, and moved by a transformer that keeps where it lies (translate), how it is turned (rotate, in quarters
-- rotationScalar) and where it was taken (mouseFocus); each piece's place in the whole picture is its source's
-- middle, and the script joins two pieces turned alike that lie as they do in the picture. Each piece is taken up,
-- turned upright and put down at its place in the picture, moved as a whole to the middle of the puzzle's area.
local function jigsawPieces(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" then return nil end
    local pieces = rawget(p, "pieces")
    if not listOf(pieces, function(x) return type(x) == "table" and x.pickPiece and x.putPiece and x.transformer ~= nil and x.rotationScalar ~= nil end) then return nil end
    local area = input.puzzleArea
    if not area or not area.left then return nil end
    return p, pieces, area
end
A.kinds[#A.kinds + 1] = {
    name = "pieces put together where they lie in the picture",
    fits = function(c) return jigsawPieces(c) ~= nil end,
    solve = function(c)
        local p, pieces, area = jigsawPieces(c)
        local l, t, r, b
        for _, pc in ipairs(pieces) do
            if pc.active ~= false then
                local s = backing(pc.pickPiece).source
                l, t = math.min(l or s.left, s.left), math.min(t or s.top, s.top)
                r, b = math.max(r or s.right, s.right), math.max(b or s.bottom, s.bottom)
            end
        end
        if not l then return "stuck no pieces to place" end
        local dx = (area.left + area.right) / 2 - (l + r) / 2
        local dy = (area.top + area.bottom) / 2 - (t + b) / 2
        for i, pc in ipairs(pieces) do
            if pc.active ~= false then
                A.until_(function() return (p.selectedPiece or 0) == 0 end, 5000)
                A.press(pc.pickPiece, "piece " .. i)
                A.until_(function() return p.selectedPiece == i end, 3000)
                if p.selectedPiece ~= i then return "stuck piece " .. i .. " was not taken up" end
                local tr = pc.transformer
                local holdX, holdY = A.toScreen(p, tr.translate.x, tr.translate.y)
                for _ = 1, 4 do
                    if (pc.rotationScalar or 0) % 4 == 0 then break end
                    coroutine.yield(string.format("rclick %d %d", holdX, holdY))
                    A.wait(200)
                end
                local s = backing(pc.pickPiece).source
                local tx, ty = (s.left + s.right) / 2 + dx, (s.top + s.bottom) / 2 + dy
                local f = tr.mouseFocus
                local fx, fy = f and f.x or 0, f and f.y or 0
                local sx, sy = A.toScreen(p, tx - fx, ty - fy)
                coroutine.yield(string.format("click %d %d", sx, sy))
                A.wait(400)
            end
        end
        A.wait(1000)
    end,
}

-- ── the solvers of the first part, known by their tables ──
-- (Each solver the first part keeps for a kind is tried first too, where the puzzle's tables are of the shape it
-- reads: tiles of nine kinds in bins on a grid of rows given as text; tumblers each with an up arrow, turned to an
-- answer's order; keys on the screen pressed in the order of an answer the puzzle keeps; an item used on a place.)
local S = A.solvers
A.kinds[#A.kinds + 1] = {
    name = "tiles of nine kinds placed on a grid of rows",
    fits = function(c)
        local p, input = backing(c.made), c.input
        return type(p) == "table" and type(input.grid) == "table" and type(input.grid.initial) == "table"
            and type(rawget(p, "slots")) == "table" and type(rawget(p, "bins")) == "table" and #p.bins == 9
    end,
    solve = function(c) return S.MakeSudokuPuzzle(c) end,
}
A.kinds[#A.kinds + 1] = {
    name = "tumblers turned to an answer's order",
    fits = function(c)
        local p = backing(c.made)
        return type(p) == "table" and type(rawget(p, "tumblers")) == "table" and type(c.input.solutions) == "table"
            and type(p.tumblers[1]) == "table" and p.tumblers[1].upArrow ~= nil
    end,
    solve = function(c) return S.MakeTumblerPuzzle(c) end,
}
A.kinds[#A.kinds + 1] = {
    name = "keys pressed in the order of an answer the puzzle keeps",
    fits = function(c)
        local p = backing(c.made)
        return type(p) == "table" and type(rawget(p, "answers")) == "table" and type(p.answers[1]) == "table"
            and type(rawget(p, "keys")) == "table" and type(c.input.keys) == "table"
    end,
    solve = function(c) return S.MakeComboLockPuzzle(c) end,
}
A.kinds[#A.kinds + 1] = {
    name = "a square of labeled lights, one a row and column",
    fits = function(c)
        local cols, p = c.input.buttons, backing(c.made)
        return type(cols) == "table" and type(cols[1]) == "table" and type(cols[1][1]) == "table" and cols[1][1].label ~= nil
            and type(p) == "table" and type(rawget(p, "buttons")) == "table"
    end,
    solve = function(c) return A.lightsCoveringLabels(c) end,
}
A.kinds[#A.kinds + 1] = {
    name = "an item used on a place",
    fits = function(c) return c.input.key ~= nil and c.input.hotzone ~= nil end,
    solve = function(c) return S.MakeKeyInPuzzle(c) end,
}

-- ── the wider state: names a scene's table gives for what makes its parts there ──
-- (Played with the wider state, a puzzle is also given the entries of the game's stores that its scene's script
-- names among its constants (read by a name its table holds, as a track's flag) whose name says they make a part
-- there to be played: ready, active, available, unlocked, shown, enabled.)
local MAKES = { "READY", "ACTIVE", "AVAIL", "UNLOCK", "SHOW", "ENABLE" }
local learned = A.learned
function A.learned(scene, kind, wide)
    local out = learned(scene, kind, wide)
    if not wide then return out end
    local have = {}
    for _, f in ipairs(out) do have[f] = true end
    local ok, code = pcall(krol.data, scene or "")
    if not ok or type(code) ~= "string" then return out end
    local brain = KrolBoot.brain and KrolBoot.brain.elements or {}
    for w in code:gmatch("[%a_][%w_]+") do
        local up = string.upper(w)
        local named = false
        for _, m in ipairs(MAKES) do if up:find(m, 1, true) then named = true end end
        if named and not have[w] then
            if brain[up] then
                have[w] = true
                A.storeOf[w] = "Brain"
                out[#out + 1] = w
            elseif type(Flags) == "table" and w:match("_FL$") then
                have[w] = true
                out[#out + 1] = w
            end
        end
    end
    return out
end

-- ── the order in which a puzzle is played ──
-- A kind's solver first, where one knows the puzzle for its own; the search where none does or it gives up.
local known = setmetatable({}, { __mode = "k" })
function A.kindOf(c)
    if c and known[c] ~= nil then return known[c] or nil end
    local k = A.findKind(c)
    if c then known[c] = k or false end
    return k
end
function A.findKind(c)
    for _, k in ipairs(A.kinds) do
        local ok, fits = pcall(k.fits, c)
        if ok and fits then return k end
    end
    -- (And the solvers of kinds known by the shape of their tables, in the first part.)
    for _, k in ipairs(A.shapes or {}) do
        local ok, fits = pcall(k.fits, c)
        if ok and fits then return k end
    end
end
end)()
