-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: seeded board generators ─────────────────────────────────────────
-- R.kit.generate(spec) makes a board of a kind (sudoku, nonogram, number_chain, minesweeper, slider, tiles,
-- toggles, bridges) from a seed: the same seed gives the same board. A spec without a seed takes one draw of the
-- kit's random numbers as its seed, so the board follows the manifest's seed; the board's own numbers come from a
-- private stream of the same kind, and the kit's stream is not touched further. Boards are plain data: grids are
-- rows of lists, [r][c] from 1, false for an empty cell. Logic boards are checked to have one solution only
-- (`unique`, default true) by a counting solver with a step budget; a check that runs out of steps counts as not
-- proven, so a clue is then kept.
do
local K = R.kit
local MOD = 2147483647

-- ── random streams ───────────────────────────────────────────────────────────
-- The kit's random numbers (12_kit_contract.lua) as a private stream: the same seed, the same numbers.
local function stream(seed)
    local s = math.floor(tonumber(seed) or 1) % MOD
    if s <= 0 then s = s + MOD - 1 end
    local g = { seed = s }
    function g.random(a, b)
        s = s * 16807 % MOD
        local r = (s - 1) / (MOD - 1)
        if a == nil then return r end
        if b == nil then a, b = 1, a end
        return a + math.floor(r * (b - a + 1))
    end
    function g.shuffle(list)
        for i = #list, 2, -1 do
            local j = g.random(i)
            list[i], list[j] = list[j], list[i]
        end
        return list
    end
    return g
end
K.gen_rng = stream

-- One of `values` by `weights` (a list beside it; none: even), leaving out those `skip` marks.
local function pick(rnd, values, weights, skip)
    local total, cand = 0, {}
    for i, v in ipairs(values) do
        if not (skip and skip[i]) then
            local w = type(weights) == "table" and tonumber(weights[i]) or 1
            if w > 0 then
                cand[#cand + 1] = i
                total = total + w
            end
        end
    end
    if #cand == 0 then return nil end
    local x = rnd() * total
    for _, i in ipairs(cand) do
        x = x - (type(weights) == "table" and tonumber(weights[i]) or 1)
        if x < 0 then return values[i], i end
    end
    return values[cand[#cand]], cand[#cand]
end

local function int(v, d, lo, hi)
    v = math.floor(tonumber(v) or d)
    if lo and v < lo then v = lo end
    if hi and v > hi then v = hi end
    return v
end

local function matrix(rows, cols, v)
    local m = {}
    for r = 1, rows do
        local row = {}
        for c = 1, cols do row[c] = v end
        m[r] = row
    end
    return m
end

local function copy2(m)
    local out = {}
    for r, row in ipairs(m) do
        local o = {}
        for c = 1, #row do o[c] = row[c] end
        out[r] = o
    end
    return out
end

local function rc(r, c) return r .. ":" .. c end

local function budget(spec) return { left = int(spec and spec.budget, 200000, 1) } end

function K.generate(spec)
    if type(spec) ~= "table" then return nil, "a generate spec is a table" end
    local entry = K.generator_kinds[spec.kind]
    if not entry then return nil, "no generator " .. tostring(spec.kind) end
    local opts = K.with_defaults(entry.schema, spec)
    for _, msg in ipairs(K.check_options(entry.schema, opts)) do R.log("kit: generate " .. spec.kind .. ": " .. msg) end
    local seed = spec.seed
    if seed == nil then seed = K.random(1, MOD - 2) end
    local g = stream(seed)
    local board, why = entry.make(opts, g)
    if not board then
        R.log("kit: generate " .. spec.kind .. ": " .. tostring(why))
        return nil, why
    end
    board.kind = spec.kind
    board.seed = g.seed
    return board
end

-- How many solutions a board's clues allow, counting up to `limit` (default 2); and the first found.
function K.count_solutions(board, limit, steps)
    local entry = type(board) == "table" and K.generator_kinds[board.kind]
    if not (entry and entry.count) then return nil end
    local b = { left = int(steps, 200000, 1) }
    local n, sol = entry.count(board, int(limit, 2, 1), b)
    return n, sol, b.left > 0
end

function K.solve_board(board)
    local n, sol = K.count_solutions(board, 1)
    if n and n >= 1 then return sol end
    return nil
end

-- ── sudoku ──────────────────────────────────────────────────────────────────
local BOXES = { [4] = { 2, 2 }, [6] = { 2, 3 }, [8] = { 2, 4 }, [9] = { 3, 3 }, [10] = { 2, 5 }, [12] = { 3, 4 }, [16] = { 4, 4 } }

-- Counts the fillings of `grid` (numbers or false) up to `limit`; with `g`, candidates are tried in a random order.
local function sudoku_search(grid, n, br, bc, limit, bud, g)
    local m = copy2(grid)
    local across = n / bc
    local row, col, box = {}, {}, {}
    for i = 1, n do row[i], col[i], box[i] = {}, {}, {} end
    local function bi(r, c) return math.floor((r - 1) / br) * across + math.floor((c - 1) / bc) + 1 end
    for r = 1, n do
        for c = 1, n do
            local v = m[r][c]
            if v then
                local b = bi(r, c)
                if row[r][v] or col[c][v] or box[b][v] then return 0 end
                row[r][v], col[c][v], box[b][v] = true, true, true
            end
        end
    end
    local found, first = 0, nil
    local function go()
        if bud.left <= 0 then return end
        bud.left = bud.left - 1
        local br_, bc_, best, bestn = nil, nil, nil, n + 1
        for r = 1, n do
            for c = 1, n do
                if not m[r][c] then
                    local b, cand = bi(r, c), {}
                    for v = 1, n do
                        if not (row[r][v] or col[c][v] or box[b][v]) then cand[#cand + 1] = v end
                    end
                    if #cand < bestn then br_, bc_, best, bestn = r, c, cand, #cand end
                    if bestn == 0 then return end
                end
            end
        end
        if not best then
            found = found + 1
            if not first then first = copy2(m) end
            return
        end
        if g then g.shuffle(best) end
        local b = bi(br_, bc_)
        for _, v in ipairs(best) do
            m[br_][bc_] = v
            row[br_][v], col[bc_][v], box[b][v] = true, true, true
            go()
            m[br_][bc_] = false
            row[br_][v], col[bc_][v], box[b][v] = nil, nil, nil
            if found >= limit or bud.left <= 0 then return end
        end
    end
    go()
    if bud.left <= 0 and found < limit then found = limit end
    return found, first
end

-- Clues taken away in a random order while the board keeps one solution, until `givens` are left (none: as few
-- as the order allows). `check(clues)` tells whether a board is still good.
local function thin(g, cells, target, shown, check, take, put)
    local order = {}
    for i, cell in ipairs(cells) do order[i] = cell end
    g.shuffle(order)
    for _, cell in ipairs(order) do
        if target and shown <= target then break end
        local keep = take(cell)
        if check() then shown = shown - 1 else put(cell, keep) end
    end
    return shown
end

K.register_generator("sudoku", {
    schema = {
        { id = "size", type = "int", default = 9, min = 4, max = 16, by_level = true, label = "Size (4, 6, 8, 9, 10, 12, 16)", help = "The grid's size (4, 6, 8, 9, 10, 12 or 16 a side)." },
        { id = "box_rows", type = "int", min = 1, label = "Box height (none: by size)", help = "A box's height; none: by the size." },
        { id = "box_cols", type = "int", min = 1, label = "Box width (none: by size)", help = "A box's width; none: by the size." },
        { id = "givens", type = "int", min = 0, by_level = true, label = "Numbers shown (none: as few as stay unique)", help = "How many numbers are shown; none: as few as keep one solution." },
        { id = "unique", type = "bool", default = true, label = "One solution only", help = "On: only a board with one solution is kept." },
        { id = "budget", type = "int", default = 200000, min = 1, label = "Solver steps a check", help = "How many steps the solver may take to check one board." },
        { id = "seed", type = "int", label = "Seed (none: from the kit's seed)", help = "The board's seed: the same seed gives the same board; none: from the kit's seed." },
    },
    make = function(spec, g)
        local n = int(spec.size, 9, 1)
        local dims = BOXES[n] or {}
        local br, bc = int(spec.box_rows, dims[1] or n, 1), int(spec.box_cols, dims[2] or 1, 1)
        if br * bc ~= n then return nil, "boxes of " .. br .. " by " .. bc .. " do not make " .. n end
        local _, solution = sudoku_search(matrix(n, n, false), n, br, bc, 1, { left = 1000000 }, g)
        if not solution then return nil, "no filling found" end
        local givens = copy2(solution)
        local cells = {}
        for r = 1, n do for c = 1, n do cells[#cells + 1] = { r, c } end end
        local target = spec.givens and int(spec.givens, 0, 0) or (not spec.unique and math.ceil(n * n / 2) or nil)
        local shown = thin(g, cells, target, n * n,
            function()
                if not spec.unique then return true end
                return (sudoku_search(givens, n, br, bc, 2, budget(spec))) == 1
            end,
            function(cell) local v = givens[cell[1]][cell[2]]; givens[cell[1]][cell[2]] = false; return v end,
            function(cell, v) givens[cell[1]][cell[2]] = v end)
        return { rows = n, cols = n, size = n, box_rows = br, box_cols = bc, solution = solution, givens = givens, given_count = shown }
    end,
    count = function(board, limit, bud)
        return sudoku_search(board.givens, board.size, board.box_rows, board.box_cols, limit, bud)
    end,
})

-- ── nonogram ────────────────────────────────────────────────────────────────
local function runs(line, len)
    local out, run = {}, 0
    for i = 1, len do
        if line[i] then run = run + 1 elseif run > 0 then out[#out + 1] = run; run = 0 end
    end
    if run > 0 then out[#out + 1] = run end
    return out
end

-- The cells a line's clues settle, given what is known (true, false or nil); nil when the line cannot be filled.
local function line_solve(len, clues, cells)
    local k = #clues
    local can_t, can_f, memo = {}, {}, {}
    local function go(i, j)
        local key = i * (k + 2) + j
        local m = memo[key]
        if m ~= nil then return m end
        local res = false
        if j > k then
            local ok = true
            for x = i, len do if cells[x] == true then ok = false; break end end
            if ok then
                for x = i, len do can_f[x] = true end
                res = true
            end
        else
            local run = clues[j]
            for s = i, len - run + 1 do
                local ok = true
                for x = s, s + run - 1 do if cells[x] == false then ok = false; break end end
                local nxt = s + run
                if ok and nxt <= len and cells[nxt] == true then ok = false end
                if ok and go(nxt <= len and nxt + 1 or len + 1, j + 1) then
                    for x = i, s - 1 do can_f[x] = true end
                    for x = s, s + run - 1 do can_t[x] = true end
                    if nxt <= len then can_f[nxt] = true end
                    res = true
                end
                if cells[s] == true then break end
            end
        end
        memo[key] = res
        return res
    end
    if not go(1, 1) then return nil end
    local out = {}
    for x = 1, len do
        if can_t[x] and not can_f[x] then out[x] = true
        elseif can_f[x] and not can_t[x] then out[x] = false end
    end
    return out
end

local function nonogram_search(rows, cols, rclues, cclues, limit, bud)
    local found, first = 0, nil
    local function go(m)
        if bud.left <= 0 then return end
        bud.left = bud.left - 1
        local changed = true
        while changed do
            changed = false
            for r = 1, rows do
                local got = line_solve(cols, rclues[r], m[r])
                if not got then return end
                for c = 1, cols do
                    if m[r][c] == nil and got[c] ~= nil then m[r][c] = got[c]; changed = true end
                end
            end
            for c = 1, cols do
                local line = {}
                for r = 1, rows do line[r] = m[r][c] end
                local got = line_solve(rows, cclues[c], line)
                if not got then return end
                for r = 1, rows do
                    if m[r][c] == nil and got[r] ~= nil then m[r][c] = got[r]; changed = true end
                end
            end
        end
        for r = 1, rows do
            for c = 1, cols do
                if m[r][c] == nil then
                    for _, v in ipairs({ true, false }) do
                        local n = {}
                        for rr = 1, rows do
                            local o = {}
                            for cc = 1, cols do o[cc] = m[rr][cc] end
                            n[rr] = o
                        end
                        n[r][c] = v
                        go(n)
                        if found >= limit or bud.left <= 0 then return end
                    end
                    return
                end
            end
        end
        found = found + 1
        if not first then first = m end
    end
    local start = {}
    for r = 1, rows do start[r] = {} end
    go(start)
    if bud.left <= 0 and found < limit then found = limit end
    return found, first
end

local function pattern_of(m, rows, cols, on, off)
    local out = {}
    for r = 1, rows do
        local t = {}
        for c = 1, cols do t[c] = m[r][c] and on or off end
        out[r] = table.concat(t)
    end
    return out
end

K.register_generator("nonogram", {
    schema = {
        { id = "rows", type = "int", default = 5, min = 1, max = 30, by_level = true, help = "How many rows the picture has." },
        { id = "cols", type = "int", default = 5, min = 1, max = 30, by_level = true, help = "How many columns the picture has." },
        { id = "density", type = "number", default = 0.55, min = 0, max = 1, by_level = true, label = "Share of cells filled", help = "The share of cells filled (0 to 1)." },
        { id = "unique", type = "bool", default = true, label = "One solution only", help = "On: only a picture the clues give in one way is kept." },
        { id = "tries", type = "int", default = 200, min = 1, label = "Boards tried for one with one solution", help = "How many pictures are tried for one with one solution." },
        { id = "budget", type = "int", default = 200000, min = 1, label = "Solver steps a check", help = "How many steps the solver may take to check one picture." },
        { id = "seed", type = "int", label = "Seed (none: from the kit's seed)", help = "The board's seed: the same seed gives the same board; none: from the kit's seed." },
    },
    make = function(spec, g)
        local rows, cols = int(spec.rows, 5, 1), int(spec.cols, 5, 1)
        local density = tonumber(spec.density) or 0.55
        for _ = 1, int(spec.tries, 200, 1) do
            local m = matrix(rows, cols, false)
            for r = 1, rows do for c = 1, cols do m[r][c] = g.random() < density end end
            local rcl, ccl = {}, {}
            for r = 1, rows do rcl[r] = runs(m[r], cols) end
            for c = 1, cols do
                local line = {}
                for r = 1, rows do line[r] = m[r][c] end
                ccl[c] = runs(line, rows)
            end
            if not spec.unique or nonogram_search(rows, cols, rcl, ccl, 2, budget(spec)) == 1 then
                return { rows = rows, cols = cols, solution = m, row_clues = rcl, col_clues = ccl,
                    pattern = pattern_of(m, rows, cols, "#", ".") }
            end
        end
        return nil, "no board with one solution in " .. int(spec.tries, 200, 1) .. " tries"
    end,
    count = function(board, limit, bud)
        return nonogram_search(board.rows, board.cols, board.row_clues, board.col_clues, limit, bud)
    end,
})

-- ── number chain ────────────────────────────────────────────────────────────
local D4 = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } }
local D8 = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 }, { -1, -1 }, { -1, 1 }, { 1, -1 }, { 1, 1 } }

local function grid_adj(rows, cols, diagonal)
    local dirs = diagonal and D8 or D4
    local adj = {}
    for r = 1, rows do
        for c = 1, cols do
            local list = {}
            for _, d in ipairs(dirs) do
                local rr, cc = r + d[1], c + d[2]
                if rr >= 1 and rr <= rows and cc >= 1 and cc <= cols then list[#list + 1] = (rr - 1) * cols + cc end
            end
            adj[(r - 1) * cols + c] = list
        end
    end
    return adj
end

local function chain_search(rows, cols, diagonal, givens, limit, bud)
    local n = rows * cols
    local adj = grid_adj(rows, cols, diagonal)
    local pos_of, at = {}, {}
    for r = 1, rows do
        for c = 1, cols do
            local v = givens[r][c]
            if v then
                local i = (r - 1) * cols + c
                if pos_of[v] then return 0 end
                pos_of[v], at[i] = i, v
            end
        end
    end
    local next_given = {}
    local ng = nil
    for k = n, 1, -1 do
        next_given[k] = ng
        if pos_of[k] then ng = k end
    end
    local function dist(a, b)
        local ar, ac = math.floor((a - 1) / cols), (a - 1) % cols
        local br_, bc_ = math.floor((b - 1) / cols), (b - 1) % cols
        local dr, dc = math.abs(ar - br_), math.abs(ac - bc_)
        if diagonal then return math.max(dr, dc) end
        return dr + dc
    end
    local function reach(cell, k)
        local t = next_given[k]
        if not t then return true end
        local d, steps = dist(cell, pos_of[t]), t - k
        if d > steps then return false end
        if not diagonal and (steps - d) % 2 == 1 then return false end
        return true
    end
    local value = {}
    local found, first = 0, nil
    local function go(k, cell)
        if bud.left <= 0 then return end
        bud.left = bud.left - 1
        if k == n then
            found = found + 1
            if not first then
                first = matrix(rows, cols, false)
                for i, v in pairs(value) do first[math.floor((i - 1) / cols) + 1][(i - 1) % cols + 1] = v end
            end
            return
        end
        local nk = k + 1
        local target = pos_of[nk]
        for _, nb in ipairs(adj[cell]) do
            if not value[nb] and (target == nb or (not target and not at[nb] and reach(nb, nk))) then
                value[nb] = nk
                go(nk, nb)
                value[nb] = nil
                if found >= limit or bud.left <= 0 then return end
            end
        end
    end
    if pos_of[1] then
        value[pos_of[1]] = 1
        go(1, pos_of[1])
    else
        for i = 1, n do
            if not at[i] and reach(i, 1) then
                value[i] = 1
                go(1, i)
                value[i] = nil
                if found >= limit or bud.left <= 0 then break end
            end
        end
    end
    if bud.left <= 0 and found < limit then found = limit end
    return found, first
end

K.register_generator("number_chain", {
    schema = {
        { id = "rows", type = "int", default = 5, min = 1, max = 20, by_level = true, help = "How many rows the board has." },
        { id = "cols", type = "int", default = 5, min = 1, max = 20, by_level = true, help = "How many columns the board has." },
        { id = "diagonal", type = "bool", default = false, label = "Steps along diagonals too", help = "On: the chain may step along diagonals too." },
        { id = "givens", type = "int", min = 0, by_level = true, label = "Numbers shown (none: as few as stay unique)", help = "How many numbers are shown; none: as few as keep one solution." },
        { id = "ends", type = "bool", default = true, label = "The first and last numbers always shown", help = "On: the first and last numbers are always shown." },
        { id = "unique", type = "bool", default = true, label = "One solution only", help = "On: only a board with one solution is kept." },
        { id = "moves", type = "int", min = 0, label = "Path changes from the plain path (none: 20 a cell)", help = "How many changes are made to the plain path to mix it; none: 20 a cell." },
        { id = "budget", type = "int", default = 200000, min = 1, label = "Solver steps a check", help = "How many steps the solver may take to check one board." },
        { id = "seed", type = "int", label = "Seed (none: from the kit's seed)", help = "The board's seed: the same seed gives the same board; none: from the kit's seed." },
    },
    make = function(spec, g)
        local rows, cols = int(spec.rows, 5, 1), int(spec.cols, 5, 1)
        local n = rows * cols
        local adj = grid_adj(rows, cols, spec.diagonal)
        local path, idx = {}, {}
        for r = 1, rows do
            for c = 1, cols do
                local cc = (r % 2 == 1) and c or (cols - c + 1)
                path[#path + 1] = (r - 1) * cols + cc
            end
        end
        local function reverse(a, b)
            while a < b do
                path[a], path[b] = path[b], path[a]
                a, b = a + 1, b - 1
            end
        end
        for i, cell in ipairs(path) do idx[cell] = i end
        for _ = 1, int(spec.moves, 20 * n, 0) do
            if n < 3 then break end
            if g.random(2) == 1 then
                reverse(1, n)
                for i, cell in ipairs(path) do idx[cell] = i end
            end
            local tail = path[n]
            local nbs = adj[tail]
            local nb = nbs[g.random(#nbs)]
            local i = idx[nb]
            if i ~= n - 1 then
                reverse(i + 1, n)
                for j = i + 1, n do idx[path[j]] = j end
            end
        end
        local solution = matrix(rows, cols, false)
        for i, cell in ipairs(path) do solution[math.floor((cell - 1) / cols) + 1][(cell - 1) % cols + 1] = i end
        local givens = copy2(solution)
        local cells = {}
        for r = 1, rows do
            for c = 1, cols do
                local v = solution[r][c]
                if not (spec.ends and (v == 1 or v == n)) then cells[#cells + 1] = { r, c } end
            end
        end
        local target = spec.givens and int(spec.givens, 0, 0) or (not spec.unique and math.ceil(n / 3) or nil)
        local shown = thin(g, cells, target, n,
            function()
                if not spec.unique then return true end
                return (chain_search(rows, cols, spec.diagonal, givens, 2, budget(spec))) == 1
            end,
            function(cell) local v = givens[cell[1]][cell[2]]; givens[cell[1]][cell[2]] = false; return v end,
            function(cell, v) givens[cell[1]][cell[2]] = v end)
        return { rows = rows, cols = cols, diagonal = spec.diagonal == true, solution = solution, givens = givens, given_count = shown }
    end,
    count = function(board, limit, bud)
        return chain_search(board.rows, board.cols, board.diagonal, board.givens, limit, bud)
    end,
})

-- ── minesweeper ─────────────────────────────────────────────────────────────
-- On a grid (8 neighbors) or on any graph (`nodes`, `links`): mines, each safe cell's count, the cells shown.
local function mine_graph(spec)
    if spec.nodes then
        local n = int(spec.nodes, 1, 1)
        local adj = {}
        for i = 1, n do adj[i] = {} end
        for _, l in ipairs(type(spec.links) == "table" and spec.links or {}) do
            local a, b = tonumber(l[1] or l.a), tonumber(l[2] or l.b)
            if a and b and adj[a] and adj[b] and a ~= b then
                adj[a][#adj[a] + 1] = b
                adj[b][#adj[b] + 1] = a
            end
        end
        local ids = {}
        for i = 1, n do ids[i] = i end
        return n, adj, ids
    end
    local rows, cols = int(spec.rows, 8, 1), int(spec.cols, 8, 1)
    local ids = {}
    for r = 1, rows do for c = 1, cols do ids[#ids + 1] = rc(r, c) end end
    return rows * cols, grid_adj(rows, cols, true), ids
end

-- Mine layouts that fit the counts of the shown cells and the number of mines.
local function mine_search(n, adj, shown, counts, mines, limit, bud)
    local unknown, cons = {}, {}
    for i = 1, n do if not shown[i] then unknown[#unknown + 1] = i end end
    local need, cur, rem = {}, {}, {}
    for i = 1, n do cons[i] = {} end
    for s = 1, n do
        if shown[s] then
            need[s], cur[s], rem[s] = counts[s] or 0, 0, 0
            for _, u in ipairs(adj[s]) do
                if not shown[u] then
                    rem[s] = rem[s] + 1
                    cons[u][#cons[u] + 1] = s
                end
            end
            if rem[s] < need[s] then return 0 end
        end
    end
    local mine = {}
    local placed, left = 0, #unknown
    local found, first = 0, nil
    local function go(k)
        if bud.left <= 0 then return end
        bud.left = bud.left - 1
        if placed > mines or placed + left < mines then return end
        if k > #unknown then
            found = found + 1
            if not first then
                first = {}
                for i = 1, n do first[i] = mine[i] == true end
            end
            return
        end
        local u = unknown[k]
        left = left - 1
        for _, v in ipairs({ true, false }) do
            local ok = true
            for _, s in ipairs(cons[u]) do
                rem[s] = rem[s] - 1
                if v then cur[s] = cur[s] + 1 end
            end
            for _, s in ipairs(cons[u]) do
                if cur[s] > need[s] or cur[s] + rem[s] < need[s] then ok = false end
            end
            if ok then
                mine[u] = v
                if v then placed = placed + 1 end
                go(k + 1)
                if v then placed = placed - 1 end
                mine[u] = nil
            end
            for _, s in ipairs(cons[u]) do
                rem[s] = rem[s] + 1
                if v then cur[s] = cur[s] - 1 end
            end
            if found >= limit or bud.left <= 0 then break end
        end
        left = left + 1
    end
    go(1)
    if bud.left <= 0 and found < limit then found = limit end
    return found, first
end

local function mine_board(spec, n, ids, flat_mines, flat_counts, flat_shown)
    if spec.nodes then
        return { nodes = n, links = spec.links, mines = flat_mines, counts = flat_counts, shown = flat_shown }
    end
    local rows, cols = int(spec.rows, 8, 1), int(spec.cols, 8, 1)
    local m, c_, s_ = matrix(rows, cols, false), matrix(rows, cols, false), matrix(rows, cols, false)
    for i = 1, n do
        local r, c = math.floor((i - 1) / cols) + 1, (i - 1) % cols + 1
        m[r][c], c_[r][c], s_[r][c] = flat_mines[i], flat_counts[i], flat_shown[i]
    end
    return { rows = rows, cols = cols, mines = m, counts = c_, shown = s_, pattern = pattern_of(m, rows, cols, "*", ".") }
end

local function flat(board, key, n)
    local v = board[key]
    if board.nodes then return v end
    local out = {}
    for i = 1, n do out[i] = v[math.floor((i - 1) / board.cols) + 1][(i - 1) % board.cols + 1] end
    return out
end

K.register_generator("minesweeper", {
    schema = {
        { id = "rows", type = "int", default = 8, min = 1, max = 40, by_level = true, help = "How many rows the board has." },
        { id = "cols", type = "int", default = 8, min = 1, max = 40, by_level = true, help = "How many columns the board has." },
        { id = "nodes", type = "int", min = 1, label = "Nodes of a graph (instead of rows and columns)", help = "Nodes of a graph to lay the mines on, in place of rows and columns." },
        { id = "links", type = "list", label = "The graph's links: pairs of node numbers", help = "The graph's links: pairs of node numbers." },
        { id = "mines", type = "int", min = 0, by_level = true, label = "Mines (none: one cell in six)", help = "How many mines; none: one cell in six." },
        { id = "safe", type = "text", label = "A cell kept clear (R:C, or a node number)", help = "A cell kept clear of mines (R:C, or a node number), where play begins." },
        { id = "safe_neighbors", type = "bool", default = true, label = "Its neighbors kept clear too", help = "On: the safe cell's neighbors are kept clear too." },
        { id = "reveal", type = "answer", default = "all", label = "Safe cells shown: all, or a count", help = "The safe cells shown at the start: all, or how many." },
        { id = "unique", type = "bool", default = true, label = "One layout only fits what is shown", help = "On: only a layout that is the one fitting what is shown is kept." },
        { id = "budget", type = "int", default = 200000, min = 1, label = "Solver steps a check", help = "How many steps the solver may take to check one board." },
        { id = "seed", type = "int", label = "Seed (none: from the kit's seed)", help = "The board's seed: the same seed gives the same board; none: from the kit's seed." },
    },
    make = function(spec, g)
        local n, adj, ids = mine_graph(spec)
        local safe = {}
        if spec.safe ~= nil then
            local s
            for i, id in ipairs(ids) do if tostring(id) == tostring(spec.safe) then s = i end end
            if s then
                safe[s] = true
                if spec.safe_neighbors ~= false then for _, nb in ipairs(adj[s]) do safe[nb] = true end end
            end
        end
        local cand = {}
        for i = 1, n do if not safe[i] then cand[#cand + 1] = i end end
        local count = int(spec.mines, math.floor(n / 6 + 0.5), 0)
        if count > #cand then return nil, "room for " .. #cand .. " mines only" end
        g.shuffle(cand)
        local mines, list = {}, {}
        for i = 1, n do mines[i] = false end
        for i = 1, count do mines[cand[i]] = true end
        for i = 1, n do if mines[i] then list[#list + 1] = ids[i] end end
        local counts, shown, safe_cells = {}, {}, {}
        for i = 1, n do
            if mines[i] then counts[i] = false else
                local k = 0
                for _, nb in ipairs(adj[i]) do if mines[nb] then k = k + 1 end end
                counts[i] = k
                safe_cells[#safe_cells + 1] = i
            end
            shown[i] = not mines[i]
        end
        if spec.reveal ~= "all" and tonumber(spec.reveal) then
            thin(g, safe_cells, int(spec.reveal, 0, 0), #safe_cells,
                function()
                    if not spec.unique then return true end
                    return (mine_search(n, adj, shown, counts, count, 2, budget(spec))) == 1
                end,
                function(i) shown[i] = false; return true end,
                function(i) shown[i] = true end)
        end
        local board = mine_board(spec, n, ids, mines, counts, shown)
        board.list, board.count = list, count
        return board
    end,
    count = function(board, limit, bud)
        local n, adj = mine_graph(board)
        local found, first = mine_search(n, adj, flat(board, "shown", n), flat(board, "counts", n), board.count or #board.list, limit, bud)
        if first and not board.nodes then
            local m = matrix(board.rows, board.cols, false)
            for i = 1, n do m[math.floor((i - 1) / board.cols) + 1][(i - 1) % board.cols + 1] = first[i] end
            first = m
        end
        return found, first
    end,
})

-- ── slider ──────────────────────────────────────────────────────────────────
-- A tile slider shuffled by legal moves of the gap from the solved board, so it can always be solved.
K.register_generator("slider", {
    schema = {
        { id = "rows", type = "int", default = 3, min = 1, max = 12, by_level = true, help = "How many rows the board has." },
        { id = "cols", type = "int", default = 3, min = 1, max = 12, by_level = true, help = "How many columns the board has." },
        { id = "moves", type = "int", min = 1, by_level = true, label = "Moves of the gap (none: 20 a cell)", help = "How many moves of the gap mix the board; none: 20 a cell." },
        { id = "gap", type = "text", default = "last", label = "The gap when solved: last, first or R:C", help = "Where the gap is when solved: last, first, or R:C." },
        { id = "seed", type = "int", label = "Seed (none: from the kit's seed)", help = "The board's seed: the same seed gives the same board; none: from the kit's seed." },
    },
    make = function(spec, g)
        local rows, cols = int(spec.rows, 3, 1), int(spec.cols, 3, 1)
        if rows * cols < 2 then return nil, "a slider needs two cells" end
        local gr, gc = rows, cols
        if spec.gap == "first" then gr, gc = 1, 1
        elseif type(spec.gap) == "string" and spec.gap:match("^%d+:%d+$") then
            gr, gc = spec.gap:match("^(%d+):(%d+)$")
            gr, gc = int(gr, rows, 1, rows), int(gc, cols, 1, cols)
        end
        local solved, k = matrix(rows, cols, 0), 0
        for r = 1, rows do
            for c = 1, cols do
                if not (r == gr and c == gc) then k = k + 1; solved[r][c] = k end
            end
        end
        local order = copy2(solved)
        local r, c, back = gr, gc, nil
        local moves = int(spec.moves, 20 * rows * cols, 1)
        local done = 0
        local function same()
            for rr = 1, rows do for cc = 1, cols do if order[rr][cc] ~= solved[rr][cc] then return false end end end
            return true
        end
        while done < moves or same() do
            local opts = {}
            for i, d in ipairs(D4) do
                local rr, cc = r + d[1], c + d[2]
                if rr >= 1 and rr <= rows and cc >= 1 and cc <= cols and i ~= back then opts[#opts + 1] = i end
            end
            if #opts == 0 then opts[1] = back end
            local i = opts[g.random(#opts)]
            local rr, cc = r + D4[i][1], c + D4[i][2]
            order[r][c], order[rr][cc] = order[rr][cc], 0
            r, c = rr, cc
            back = (i % 2 == 1) and i + 1 or i - 1
            done = done + 1
        end
        return { rows = rows, cols = cols, order = order, solved_order = solved, gap = rc(r, c), solved_gap = rc(gr, gc), moves = done }
    end,
})

-- ── tiles: boards and refills for tile games ────────────────────────────────
local function run_at(m, rows, cols, r, c, v, match)
    local function line(dr, dc)
        local n = 1
        local rr, cc = r + dr, c + dc
        while rr >= 1 and rr <= rows and cc >= 1 and cc <= cols and m[rr][cc] == v do n = n + 1; rr, cc = rr + dr, cc + dc end
        rr, cc = r - dr, c - dc
        while rr >= 1 and rr <= rows and cc >= 1 and cc <= cols and m[rr][cc] == v do n = n + 1; rr, cc = rr - dr, cc - dc end
        return n
    end
    return line(0, 1) >= match or line(1, 0) >= match
end

local function has_move(m, rows, cols, match)
    for r = 1, rows do
        for c = 1, cols do
            for _, d in ipairs({ { 0, 1 }, { 1, 0 } }) do
                local rr, cc = r + d[1], c + d[2]
                if rr <= rows and cc <= cols and m[r][c] ~= m[rr][cc] then
                    m[r][c], m[rr][cc] = m[rr][cc], m[r][c]
                    local hit = run_at(m, rows, cols, r, c, m[r][c], match) or run_at(m, rows, cols, rr, cc, m[rr][cc], match)
                    m[r][c], m[rr][cc] = m[rr][cc], m[r][c]
                    if hit then return true end
                end
            end
        end
    end
    return false
end

local DEFAULT_TILES = { 1, 2, 3, 4, 5 }

K.register_generator("tiles", {
    schema = {
        { id = "rows", type = "int", default = 8, min = 1, max = 40, by_level = true, help = "How many rows the board has." },
        { id = "cols", type = "int", default = 8, min = 1, max = 40, by_level = true, help = "How many columns the board has." },
        { id = "values", type = "list", default = DEFAULT_TILES, by_level = true, label = "Tile values (or piece kinds)", help = "The tile values (or piece kinds) laid out." },
        { id = "weights", type = "list", label = "How often each value comes (none: evenly)", help = "How often each value comes; none: all as often." },
        { id = "match", type = "int", default = 3, min = 2, label = "Tiles in a line that match", help = "How many tiles in a line make a match." },
        { id = "no_match", type = "bool", default = true, label = "No line matches at the start", help = "On: no line matches at the start." },
        { id = "has_move", type = "bool", default = true, label = "At least one swap makes a match", help = "On: at least one swap makes a match." },
        { id = "tries", type = "int", default = 50, min = 1, label = "Boards tried for one with a move", help = "How many boards are tried for one with a move." },
        { id = "seed", type = "int", label = "Seed (none: from the kit's seed)", help = "The board's seed: the same seed gives the same board; none: from the kit's seed." },
    },
    make = function(spec, g)
        local rows, cols = int(spec.rows, 8, 1), int(spec.cols, 8, 1)
        local values = type(spec.values) == "table" and #spec.values > 0 and spec.values or DEFAULT_TILES
        local match = int(spec.match, 3, 2)
        local m
        for _ = 1, int(spec.tries, 50, 1) do
            m = matrix(rows, cols, false)
            for r = 1, rows do
                for c = 1, cols do
                    local skip = nil
                    if spec.no_match ~= false then
                        skip = {}
                        for i, v in ipairs(values) do skip[i] = run_at(m, rows, cols, r, c, v, match) or nil end
                    end
                    m[r][c] = pick(g.random, values, spec.weights, skip) or pick(g.random, values, spec.weights)
                end
            end
            if spec.has_move == false or has_move(m, rows, cols, match) then
                return { rows = rows, cols = cols, values = m }
            end
        end
        return nil, "no board with a move in " .. int(spec.tries, 50, 1) .. " tries"
    end,
})

-- A value for an emptied place of a tile game: one of `values` (by `weights`) that makes no line of `match` with
-- the place's neighbors as they are now (when `no_match` is not false). The places' values are `name` (default
-- `value`), or with `of = "pieces"`, the kind of the piece on top. Uses the kit's random numbers.
function K.refill_value(p, spec, place)
    spec = spec or {}
    local values = type(spec.values) == "table" and #spec.values > 0 and spec.values or DEFAULT_TILES
    local match = int(spec.match, 3, 2)
    local function at(id)
        if not id then return nil end
        if spec.of == "pieces" then
            local top = K.top(p, id)
            return top and K.get(p, top, "kind")
        end
        return K.get(p, id, spec.name)
    end
    local skip = nil
    if spec.no_match ~= false then
        skip = {}
        for i, v in ipairs(values) do
            for _, axis in ipairs({ { "left", "right" }, { "up", "down" } }) do
                local n = 1
                for _, dir in ipairs(axis) do
                    local id = K.step(p, place, dir)
                    while id and at(id) == v do n = n + 1; id = K.step(p, id, dir) end
                end
                if n >= match then skip[i] = true end
            end
        end
    end
    return pick(K.random, values, spec.weights, skip) or pick(K.random, values, spec.weights)
end

-- ── toggles ─────────────────────────────────────────────────────────────────
-- A lights-out board made by presses from the solved board, so it can be solved: pressing each listed cell
-- `states - 1` more times clears it.
local PATTERNS = {
    plus = { { 0, 0 }, { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } },
    x = { { 0, 0 }, { -1, -1 }, { -1, 1 }, { 1, -1 }, { 1, 1 } },
    ring = { { -1, -1 }, { -1, 0 }, { -1, 1 }, { 0, -1 }, { 0, 1 }, { 1, -1 }, { 1, 0 }, { 1, 1 } },
    self = { { 0, 0 } },
}

K.register_generator("toggles", {
    schema = {
        { id = "rows", type = "int", default = 5, min = 1, max = 20, by_level = true, help = "How many rows the board has." },
        { id = "cols", type = "int", default = 5, min = 1, max = 20, by_level = true, help = "How many columns the board has." },
        { id = "presses", type = "int", min = 1, by_level = true, label = "Presses made (none: a third of the cells)", help = "How many presses by chance scramble the board from solved; none: a third of the cells." },
        { id = "states", type = "int", default = 2, min = 2, label = "States of a cell", help = "How many states a cell has (2: off and on)." },
        { id = "pattern", type = "choice", choices = { "plus", "x", "ring", "self" }, default = "plus", label = "What a press changes", help = "What a press changes: plus (itself and its four neighbors), x (itself and its four corners), ring (the eight round it), self." },
        { id = "seed", type = "int", label = "Seed (none: from the kit's seed)", help = "The board's seed: the same seed gives the same board; none: from the kit's seed." },
    },
    make = function(spec, g)
        local rows, cols = int(spec.rows, 5, 1), int(spec.cols, 5, 1)
        local states = int(spec.states, 2, 2)
        local pat = PATTERNS[spec.pattern] or PATTERNS.plus
        local cells = {}
        for r = 1, rows do for c = 1, cols do cells[#cells + 1] = { r, c } end end
        local count = int(spec.presses, math.max(1, math.floor(rows * cols / 3)), 1, #cells)
        for _ = 1, 50 do
            g.shuffle(cells)
            local state, presses, any = matrix(rows, cols, 0), {}, false
            for i = 1, count do
                local r, c = cells[i][1], cells[i][2]
                presses[#presses + 1] = rc(r, c)
                for _, d in ipairs(pat) do
                    local rr, cc = r + d[1], c + d[2]
                    if rr >= 1 and rr <= rows and cc >= 1 and cc <= cols then state[rr][cc] = (state[rr][cc] + 1) % states end
                end
            end
            for r = 1, rows do for c = 1, cols do if state[r][c] ~= 0 then any = true end end end
            if any then
                table.sort(presses)
                return { rows = rows, cols = cols, states = states, pattern = spec.pattern or "plus", presses = presses, state = state }
            end
        end
        return nil, "every set of presses left the board clear"
    end,
})

-- ── bridges ─────────────────────────────────────────────────────────────────
-- Islands on a grid joined by straight bridges (1 to `max` each), none crossing, all joined into one; each island
-- shows how many bridges meet it.
local function bridge_edges(islands)
    local at = {}
    for i, s in ipairs(islands) do at[rc(s.r, s.c)] = i end
    local edges = {}
    for i, s in ipairs(islands) do
        for _, d in ipairs({ { 0, 1 }, { 1, 0 } }) do
            local r, c = s.r + d[1], s.c + d[2]
            local hit = nil
            for _ = 1, 200 do
                if at[rc(r, c)] then hit = at[rc(r, c)]; break end
                r, c = r + d[1], c + d[2]
                if r > 200 or c > 200 then break end
            end
            if hit then edges[#edges + 1] = { a = i, b = hit, h = d[1] == 0 } end
        end
    end
    local function crosses(e, f)
        if e.h == f.h then return false end
        local h, v = e.h and e or f, e.h and f or e
        local hr, hc1, hc2 = islands[h.a].r, islands[h.a].c, islands[h.b].c
        local vc, vr1, vr2 = islands[v.a].c, islands[v.a].r, islands[v.b].r
        return vr1 < hr and hr < vr2 and hc1 < vc and vc < hc2
    end
    for _, e in ipairs(edges) do e.cross = {} end
    for i, e in ipairs(edges) do
        for j = i + 1, #edges do
            if crosses(e, edges[j]) then
                e.cross[#e.cross + 1] = j
                edges[j].cross[#edges[j].cross + 1] = i
            end
        end
    end
    return edges
end

local function bridge_search(islands, max, limit, bud)
    local edges = bridge_edges(islands)
    local ni = #islands
    local sum, cap = {}, {}
    for i = 1, ni do sum[i], cap[i] = 0, 0 end
    for _, e in ipairs(edges) do cap[e.a] = cap[e.a] + max; cap[e.b] = cap[e.b] + max end
    for i = 1, ni do if cap[i] < islands[i].n then return 0 end end
    local val = {}
    local found, first = 0, nil
    local function joined()
        local parent = {}
        for i = 1, ni do parent[i] = i end
        local function root(x) while parent[x] ~= x do x = parent[x] end return x end
        for k, e in ipairs(edges) do if val[k] > 0 then parent[root(e.a)] = root(e.b) end end
        local r = root(1)
        for i = 2, ni do if root(i) ~= r then return false end end
        return true
    end
    local function go(k)
        if bud.left <= 0 then return end
        bud.left = bud.left - 1
        if k > #edges then
            for i = 1, ni do if sum[i] ~= islands[i].n then return end end
            if not joined() then return end
            found = found + 1
            if not first then
                first = {}
                for j, e in ipairs(edges) do if val[j] > 0 then first[#first + 1] = { a = e.a, b = e.b, count = val[j] } end end
            end
            return
        end
        local e = edges[k]
        cap[e.a], cap[e.b] = cap[e.a] - max, cap[e.b] - max
        for v = 0, max do
            local ok = sum[e.a] + v <= islands[e.a].n and sum[e.b] + v <= islands[e.b].n
                and sum[e.a] + v + cap[e.a] >= islands[e.a].n and sum[e.b] + v + cap[e.b] >= islands[e.b].n
            if ok and v > 0 then
                for _, j in ipairs(e.cross) do if j < k and val[j] > 0 then ok = false end end
            end
            if ok then
                val[k] = v
                sum[e.a], sum[e.b] = sum[e.a] + v, sum[e.b] + v
                go(k + 1)
                sum[e.a], sum[e.b] = sum[e.a] - v, sum[e.b] - v
                val[k] = nil
            end
            if found >= limit or bud.left <= 0 then break end
        end
        cap[e.a], cap[e.b] = cap[e.a] + max, cap[e.b] + max
    end
    go(1)
    if bud.left <= 0 and found < limit then found = limit end
    return found, first
end

K.register_generator("bridges", {
    schema = {
        { id = "rows", type = "int", default = 7, min = 3, max = 30, by_level = true, help = "How many rows the board has." },
        { id = "cols", type = "int", default = 7, min = 3, max = 30, by_level = true, help = "How many columns the board has." },
        { id = "islands", type = "int", min = 2, by_level = true, label = "Islands (none: one cell in five)", help = "How many islands; none: one cell in five." },
        { id = "max", type = "int", default = 2, min = 1, max = 4, label = "Bridges between two islands at most", help = "The most bridges between two islands." },
        { id = "unique", type = "bool", default = true, label = "One solution only", help = "On: only a board with one solution is kept." },
        { id = "tries", type = "int", default = 100, min = 1, label = "Boards tried for one with one solution", help = "How many boards are tried for one with one solution." },
        { id = "budget", type = "int", default = 200000, min = 1, label = "Solver steps a check", help = "How many steps the solver may take to check one board." },
        { id = "seed", type = "int", label = "Seed (none: from the kit's seed)", help = "The board's seed: the same seed gives the same board; none: from the kit's seed." },
    },
    make = function(spec, g)
        local rows, cols = int(spec.rows, 7, 3), int(spec.cols, 7, 3)
        local want = int(spec.islands, math.max(2, math.floor(rows * cols / 5)), 2)
        local max = int(spec.max, 2, 1)
        for _ = 1, int(spec.tries, 100, 1) do
            local islands, links, used, at = {}, {}, {}, {}
            local function add(r, c) islands[#islands + 1] = { r = r, c = c, n = 0 }; at[rc(r, c)] = #islands end
            add(g.random(rows), g.random(cols))
            local function free(r, c)
                if r < 1 or r > rows or c < 1 or c > cols or at[rc(r, c)] or used[rc(r, c)] then return false end
                return true
            end
            local function lonely(r, c, from)
                for _, d in ipairs(D4) do
                    local id = at[rc(r + d[1], c + d[2])]
                    if id and id ~= from then return false end
                end
                return true
            end
            local attempts = 0
            while #islands < want and attempts < 2000 do
                attempts = attempts + 1
                local a = g.random(#islands)
                local d = D4[g.random(4)]
                local len = g.random(2, math.max(2, math.max(rows, cols) - 1))
                local r, c = islands[a].r, islands[a].c
                local ok = true
                for step = 1, len - 1 do
                    if not free(r + d[1] * step, c + d[2] * step) then ok = false; break end
                end
                local er, ec = r + d[1] * len, c + d[2] * len
                if ok and free(er, ec) and lonely(er, ec, a) then
                    for step = 1, len - 1 do used[rc(r + d[1] * step, c + d[2] * step)] = true end
                    add(er, ec)
                    local n = g.random(max)
                    links[#links + 1] = { a = a, b = #islands, count = n }
                    islands[a].n = islands[a].n + n
                    islands[#islands].n = n
                end
            end
            if #islands == want then
                local board = { rows = rows, cols = cols, max = max, islands = islands, links = links }
                if not spec.unique then return board end
                local n, sol = bridge_search(islands, max, 2, budget(spec))
                if n == 1 then
                    board.links = sol
                    return board
                end
            end
        end
        return nil, "no board with one solution in " .. int(spec.tries, 100, 1) .. " tries"
    end,
    count = function(board, limit, bud)
        return bridge_search(board.islands, board.max or 2, limit, bud)
    end,
})

-- ── for makers and the editor ───────────────────────────────────────────────
neo.puzzle.generate = K.generate
neo.puzzle.count_solutions = K.count_solutions
neo.puzzle.solve_board = K.solve_board

end
