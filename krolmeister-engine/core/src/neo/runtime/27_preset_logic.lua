-- Part of the Krolmeister Project (2019-2026).
-- ── presets: logic, words and ciphers ────────────────────────────────────────
-- Presets: `logic` (a grid or graph filled under a rule set: sudoku, nonogram, number chain, bridges, queens,
-- Shikaku, magnets, counts, light-up, lines of sight, projections, row and column clues, number link, minesweeper,
-- pattern hints, or the maker's own), `word_search`, `hangman`, `anagram`, `cipher` (a table, rotors, discs, a
-- cryptogram, a kept alphabet) and `code_breaking`.
-- Each expands into the base: a grid structure (14), takes (15; `fill` and `spell` are added here), goals (17; the
-- goal kinds runs, chain, bridges, apart, rectangles, around, sight, views, link_pairs, every and relations are added
-- here) and the rules' answers, losing and progress. The file also adds the look kind `text_face` and the part key
-- `shown_when` (a part there only while a condition holds).
do
local K = R.kit

-- Words the presets show or say; the manifest's `texts` replace any of them.
local TEXTS = {
    logic_clear = "Clear", logic_notes = "Notes", hangman_misses = "Misses", code_guess = "Guess",
    cipher_back = "<", cipher_clear = "Clear",
}
local function text(key)
    local texts = R.manifest.texts
    return (type(texts) == "table" and texts[key]) or TEXTS[key] or key
end

-- The presets' own state in an open puzzle (focus, anchor, brush, selection, round...).
local function LS(p)
    local kit = p.kit
    kit.logic = kit.logic or {}
    return kit.logic
end

-- ── boards as data ──────────────────────────────────────────────────────────
-- A board is a list of text rows (or one text, its rows split at "/" or new lines). A row with commas is split at
-- them, else one with spaces at the spaces, else into characters. ".", "_" and "-" are blank.
local BLANK = { ["."] = true, ["_"] = true, ["-"] = true, [""] = true, [" "] = true }

local function trim(s) return (tostring(s):gsub("^%s+", ""):gsub("%s+$", "")) end

local function split_row(row)
    if type(row) == "table" then
        local out = {}
        for i, t in ipairs(row) do out[i] = t end
        return out
    end
    row = tostring(row)
    local out = {}
    if row:find(",", 1, true) then
        for t in (row .. ","):gmatch("([^,]*),") do out[#out + 1] = trim(t) end
    elseif row:find("%S%s+%S") then
        for t in row:gmatch("%S+") do out[#out + 1] = t end
    else
        for ch in row:gmatch(".") do out[#out + 1] = ch end
    end
    return out
end

local function board_rows(b)
    if b == nil then return nil end
    local list = {}
    if type(b) == "string" then
        for r in b:gmatch("[^/\n]+") do list[#list + 1] = r end
    elseif type(b) == "table" then
        for i, r in ipairs(b) do list[i] = r end
    end
    local out = {}
    for i, r in ipairs(list) do out[i] = split_row(r) end
    return out
end

local function token(t)
    if t == nil or t == false or BLANK[tostring(t)] then return nil end
    return tonumber(t) or t
end

-- Numbers from a clue: a number, a list, or a text of numbers ("3 1"); nil for none.
local function numbers(x)
    if x == nil or x == false then return nil end
    if type(x) == "number" then return { x } end
    local out = {}
    if type(x) == "table" then
        for _, v in ipairs(x) do out[#out + 1] = tonumber(v) end
    else
        for v in tostring(x):gmatch("%-?%d+") do out[#out + 1] = tonumber(v) end
    end
    return out
end

-- A clue list with its blanks as false (so that a rule skips that line).
local function clue_list(list)
    if type(list) ~= "table" then return nil end
    local out = {}
    for i = 1, #list do
        local v = list[i]
        out[i] = (v ~= nil and v ~= false and not BLANK[tostring(v)]) and (tonumber(v) or v) or false
    end
    return out
end

local function cell_id(prefix, r, c) return prefix .. ":" .. r .. ":" .. c end

local function esc(s) return (tostring(s):gsub("%p", "%%%0")) end

local function parse_cell(id, prefix)
    local r, c = tostring(id):match("^" .. esc(prefix or "cell") .. ":(%d+):(%d+)$")
    if r then return tonumber(r), tonumber(c) end
end

-- "R:C" (or a full id) as an id of the grid.
local function as_id(prefix, s)
    s = tostring(s)
    if s:match("^%d+:%d+$") then return prefix .. ":" .. s end
    if s:match("^%d+$") then return prefix .. ":" .. s end
    return s
end

local function blank(v) return v == nil or v == "" or v == 0 or v == false end

local function same(a, b)
    if a == nil or b == nil then return a == b end
    return tostring(a) == tostring(b)
end

-- ── a grid's cells, read from the puzzle ────────────────────────────────────
local function all_ids(p)
    local seen, out = {}, {}
    local function add(id) if id ~= nil and not seen[id] then seen[id] = true out[#out + 1] = id end end
    for _, id in ipairs(K.places and K.places(p) or {}) do add(id) end
    for id in pairs(p.by_id or {}) do add(id) end
    for id in pairs(p.state.parts) do add(id) end
    return out
end

-- The cells PREFIX:R:C as rows of ids, the size, and the list in order (kept for the frame).
local function grid(p, prefix)
    prefix = prefix or "cell"
    local L = LS(p)
    L.grids = L.grids or {}
    local g = L.grids[prefix]
    if g and g.at == p.clock then return g.cells, g.rows, g.cols, g.list end
    local cells, rows, cols, list = {}, 0, 0, {}
    for _, id in ipairs(all_ids(p)) do
        local r, c = parse_cell(id, prefix)
        if r then
            cells[r] = cells[r] or {}
            cells[r][c] = id
            if r > rows then rows = r end
            if c > cols then cols = c end
            list[#list + 1] = id
        end
    end
    if K.sort_ids then K.sort_ids(list) else table.sort(list) end
    L.grids[prefix] = { at = p.clock, cells = cells, rows = rows, cols = cols, list = list }
    return cells, rows, cols, list
end

-- Every cell of the grid PREFIX, or the ids a selector names.
local function cells_of(p, spec)
    if spec.select then return K.select(p, spec.select) end
    local _, _, _, list = grid(p, spec.prefix)
    return list
end

-- Whether a part meets a test: a selector (a text); { value = V or a list, name = N }; { filled = bool, name };
-- { select = SEL }; a list of tests (any); a bare value. nil: the value 1.
local function has(p, id, of)
    if of == nil then return same(K.get(p, id), 1) end
    if type(of) == "string" then return K.matches(p, of, id) end
    if type(of) ~= "table" then return same(K.get(p, id), of) end
    if of[1] ~= nil and type(of[1]) == "table" then
        for _, t in ipairs(of) do if has(p, id, t) then return true end end
        return false
    end
    local v = K.get(p, id, of.name)
    if of.value ~= nil then
        if type(of.value) == "table" then
            for _, x in ipairs(of.value) do if same(v, x) then return true end end
            return false
        end
        return v ~= nil and same(v, of.value)
    end
    if of.filled ~= nil then return (not blank(v)) == of.filled end
    if of.select then return K.matches(p, of.select, id) end
    return not blank(v)
end

-- The places beside a cell: its structure's (by sides, or with corners for "8"), else by row and column.
local function near(p, id, how, prefix)
    local list = K.neighbors and K.neighbors(p, id, how == "8" and "8" or "4")
    if type(list) == "table" and #list > 0 then return list end
    local r, c = parse_cell(id, prefix)
    if not r then return {} end
    local out = {}
    for dr = -1, 1 do
        for dc = -1, 1 do
            if (dr ~= 0 or dc ~= 0) and (how == "8" or dr == 0 or dc == 0) then
                out[#out + 1] = cell_id(prefix or "cell", r + dr, c + dc)
            end
        end
    end
    return out
end

local function beside(p, a, b, how, prefix)
    for _, x in ipairs(near(p, a, how, prefix)) do if x == b then return true end end
    return false
end

local function middle(p, id)
    local info = K.place and K.place(p, id)
    if info and info.cx then return info.cx, info.cy end
    local part = p.by_id and p.by_id[id]
    if part then return part.x + part.w / 2, part.y + part.h / 2 end
    return nil
end

local function segments_cross(ax, ay, bx, by, cx, cy, dx, dy)
    local function side(px, py, qx, qy, rx, ry) return (qx - px) * (ry - py) - (qy - py) * (rx - px) end
    local d1, d2 = side(cx, cy, dx, dy, ax, ay), side(cx, cy, dx, dy, bx, by)
    local d3, d4 = side(ax, ay, bx, by, cx, cy), side(ax, ay, bx, by, dx, dy)
    return ((d1 > 1e-6 and d2 < -1e-6) or (d1 < -1e-6 and d2 > 1e-6)) and ((d3 > 1e-6 and d4 < -1e-6) or (d3 < -1e-6 and d4 > 1e-6))
end

-- ── goal kinds ──────────────────────────────────────────────────────────────
local function reg(name, entry) return K.register("goal", name, entry) end
local PREFIX_OPT = { id = "prefix", type = "text", default = "cell", group = "goal", label = "Cells' id prefix", help = "The id prefix of the cells judged (cell gives cell:R:C)." }
local OF_OPT = { id = "of", type = "list", group = "goal", label = "What counts (a value test; default: value 1)", help = "Which cells count as filled: a value test (default: value 1)." }

-- runs: the runs of cells that meet `of` along each row and column are the clue's lengths, in order (a nonogram).
local function runs_in(p, ids, of)
    local out, n = {}, 0
    for _, id in ipairs(ids) do
        if id and has(p, id, of) then n = n + 1
        elseif n > 0 then out[#out + 1] = n n = 0 end
    end
    if n > 0 then out[#out + 1] = n end
    return out
end
local function same_runs(got, want)
    local w = {}
    for _, x in ipairs(numbers(want) or {}) do if x > 0 then w[#w + 1] = x end end
    if #got ~= #w then return false end
    for i = 1, #w do if got[i] ~= w[i] then return false end end
    return true
end
reg("runs", {
    schema = { { id = "rows", type = "list", group = "goal", label = "Row clues (runs, in order)", help = "Each row's clue: its runs of filled cells, in order." },
        { id = "cols", type = "list", group = "goal", label = "Column clues", help = "Each column's clue: its runs of filled cells, in order." }, OF_OPT, PREFIX_OPT },
    check = function(p, spec)
        local cells, rows, cols = grid(p, spec.prefix)
        local lines, right = 0, 0
        local function line(ids, want)
            if want == nil or want == false then return end
            lines = lines + 1
            if same_runs(runs_in(p, ids, spec.of), want) then right = right + 1 end
        end
        for r = 1, rows do
            local ids = {}
            for c = 1, cols do ids[c] = cells[r] and cells[r][c] or false end
            line(ids, type(spec.rows) == "table" and spec.rows[r] or nil)
        end
        for c = 1, cols do
            local ids = {}
            for r = 1, rows do ids[r] = cells[r] and cells[r][c] or false end
            line(ids, type(spec.cols) == "table" and spec.cols[c] or nil)
        end
        return lines > 0 and right == lines, lines > 0 and right / lines or 0
    end,
})

-- chain: the numbers 1 to N each once, every number beside the next (by sides, or with corners); N is the number of
-- cells unless `length` says.
reg("chain", {
    schema = { { id = "diagonal", type = "bool", default = false, group = "goal", label = "Corners touch too", help = "Cells touching at a corner count as beside each other too." },
        { id = "length", type = "int", min = 1, group = "goal", label = "Numbers (default: every cell)", help = "The numbers 1 to this must each be there once (default: as many as there are cells)." },
        { id = "name", type = "text", default = "value", group = "goal", label = "Value", help = "The cell value read for the numbers." }, PREFIX_OPT },
    check = function(p, spec)
        local list = cells_of(p, spec)
        local at, n = {}, 0
        for _, id in ipairs(list) do
            local v = tonumber(K.get(p, id, spec.name))
            if v then
                if at[v] then return false, 0 end
                at[v], n = id, n + 1
            end
        end
        local total = spec.length or #list
        local good = 0
        for k = 1, total - 1 do
            if at[k] and at[k + 1] and beside(p, at[k], at[k + 1], spec.diagonal and "8" or "4", spec.prefix) then good = good + 1 end
        end
        local ok = n == total and at[1] ~= nil and at[total] ~= nil and good == total - 1
        return ok, total > 1 and good / (total - 1) or (ok and 1 or 0)
    end,
})

-- bridges: each island holds as many bridges as its clue; no two bridges cross; every island joined to every other.
-- A bridge is a part with values a and b (its islands) and value (its count).
reg("bridges", {
    schema = { { id = "bridges", type = "selector", default = "bridge:*", group = "goal", label = "Bridges", help = "The bridge parts (each with values a, b and a count)." },
        { id = "islands", type = "selector", default = "value:island=1", group = "goal", label = "Islands", help = "The islands: a value test (default: value island = 1)." },
        { id = "connected", type = "bool", default = true, group = "goal", label = "All joined", help = "Every island must be joined to every other by the bridges." } },
    check = function(p, spec)
        local islands = K.select(p, spec.islands or "value:island=1")
        local sum, links = {}, {}
        for _, id in ipairs(islands) do sum[id] = 0 end
        for _, b in ipairs(K.select(p, spec.bridges or "bridge:*")) do
            local n = tonumber(K.get(p, b)) or 0
            if n > 0 then
                local a, z = K.get(p, b, "a"), K.get(p, b, "b")
                if a and z then
                    sum[a] = (sum[a] or 0) + n
                    sum[z] = (sum[z] or 0) + n
                    links[#links + 1] = { a, z }
                end
            end
        end
        local right = 0
        for _, id in ipairs(islands) do
            if sum[id] == tonumber(K.get(p, id, "clue")) then right = right + 1 end
        end
        local ok = right == #islands and #islands > 0
        for i = 1, #links do
            local ax, ay = middle(p, links[i][1])
            local bx, by = middle(p, links[i][2])
            for j = i + 1, #links do
                local cx, cy = middle(p, links[j][1])
                local dx, dy = middle(p, links[j][2])
                if ax and cx and segments_cross(ax, ay, bx, by, cx, cy, dx, dy) then ok = false end
            end
        end
        if ok and spec.connected ~= false and #islands > 1 then
            local adj = {}
            for _, l in ipairs(links) do
                adj[l[1]] = adj[l[1]] or {}
                adj[l[2]] = adj[l[2]] or {}
                table.insert(adj[l[1]], l[2])
                table.insert(adj[l[2]], l[1])
            end
            local seen, stack, count = { [islands[1]] = true }, { islands[1] }, 1
            while #stack > 0 do
                local at = table.remove(stack)
                for _, x in ipairs(adj[at] or {}) do
                    if not seen[x] then seen[x], count = true, count + 1 stack[#stack + 1] = x end
                end
            end
            ok = count == #islands
        end
        return ok, #islands > 0 and right / #islands or 0
    end,
})

-- apart: no two cells that meet `of` reach each other by `moves`: side (beside by a side), king (touching, corners
-- too), rook (same row or column), bishop (same diagonal), queen (either), knight.
local function reaches(moves, r1, c1, r2, c2)
    local dr, dc = math.abs(r1 - r2), math.abs(c1 - c2)
    if moves == "side" then return dr + dc == 1 end
    if moves == "king" then return math.max(dr, dc) == 1 end
    if moves == "rook" then return dr == 0 or dc == 0 end
    if moves == "bishop" then return dr == dc end
    if moves == "queen" then return dr == 0 or dc == 0 or dr == dc end
    if moves == "knight" then return (dr == 1 and dc == 2) or (dr == 2 and dc == 1) end
    return false
end
reg("apart", {
    schema = { OF_OPT, { id = "moves", type = "choice", default = "king", choices = { "side", "king", "rook", "bishop", "queen", "knight" },
        group = "goal", label = "Reach by", help = "How a cell reaches another: side, king, rook, bishop, queen or knight." }, PREFIX_OPT },
    check = function(p, spec)
        local _, _, _, list = grid(p, spec.prefix)
        local at = {}
        for _, id in ipairs(list) do
            if has(p, id, spec.of) then
                local r, c = parse_cell(id, spec.prefix)
                at[#at + 1] = { r, c }
            end
        end
        local bad = 0
        for i = 1, #at do
            for j = i + 1, #at do
                if reaches(spec.moves or "king", at[i][1], at[i][2], at[j][1], at[j][2]) then bad = bad + 1 end
            end
        end
        return bad == 0, bad == 0 and 1 or 0
    end,
})

-- rectangles: the cells are split into regions (their value `name`) that are each a rectangle holding exactly one
-- clue (value `clue`) equal to its number of cells (Shikaku). With `cover` (default) every cell is in one.
reg("rectangles", {
    schema = { { id = "name", type = "text", default = "region", group = "goal", label = "Region value", help = "The cell value that names a cell's region." },
        { id = "cover", type = "bool", default = true, group = "goal", label = "Every cell in a region", help = "Every cell must be in one of the regions." }, PREFIX_OPT },
    check = function(p, spec)
        local name, prefix = spec.name or "region", spec.prefix or "cell"
        local cells, _, _, list = grid(p, prefix)
        local regions, clues = {}, 0
        local ok = true
        for _, id in ipairs(list) do
            local reg_id = K.get(p, id, name)
            if tonumber(K.get(p, id, "clue")) then clues = clues + 1 end
            if blank(reg_id) then
                if spec.cover ~= false then ok = false end
            else
                local r, c = parse_cell(id, prefix)
                local g = regions[tostring(reg_id)] or { r1 = r, r2 = r, c1 = c, c2 = c, n = 0, clues = {} }
                g.r1, g.r2, g.c1, g.c2 = math.min(g.r1, r), math.max(g.r2, r), math.min(g.c1, c), math.max(g.c2, c)
                g.n = g.n + 1
                local clue = tonumber(K.get(p, id, "clue"))
                if clue then g.clues[#g.clues + 1] = clue end
                regions[tostring(reg_id)] = g
            end
        end
        local right = 0
        for key, g in pairs(regions) do
            local good = #g.clues == 1 and g.clues[1] == g.n and (g.r2 - g.r1 + 1) * (g.c2 - g.c1 + 1) == g.n
            if good then
                for r = g.r1, g.r2 do
                    for c = g.c1, g.c2 do
                        local id = cells[r] and cells[r][c]
                        if not id or tostring(K.get(p, id, name)) ~= key then good = false end
                    end
                end
            end
            if good then right = right + 1 else ok = false end
        end
        return ok and right > 0, clues > 0 and right / clues or 0
    end,
})

-- around: each clue (a cell's value `clue`, or the parts `clues` names) is the number of its neighbors that meet
-- `of` (by sides with "4", corners too with "8").
reg("around", {
    schema = { { id = "clues", type = "selector", group = "goal", label = "Clue parts (default: cells with a clue)", help = "The clue parts (default: the cells that hold a clue)." }, OF_OPT,
        { id = "neighbors", type = "choice", default = "8", choices = { "4", "8" }, group = "goal", label = "Neighbors", help = "A clue counts its 4 side neighbors or all 8." },
        { id = "name", type = "text", default = "clue", group = "goal", label = "Clue value", help = "The value that holds a clue." }, PREFIX_OPT },
    check = function(p, spec)
        local list = spec.clues and K.select(p, spec.clues) or cells_of(p, spec)
        local total, right = 0, 0
        for _, id in ipairs(list) do
            local want = tonumber(K.get(p, id, spec.name or "clue"))
            if want then
                total = total + 1
                local n = 0
                for _, x in ipairs(near(p, id, spec.neighbors or "8", spec.prefix)) do
                    if has(p, x, spec.of) then n = n + 1 end
                end
                if n == want then right = right + 1 end
            end
        end
        return total > 0 and right == total, total > 0 and right / total or 0
    end,
})

-- sight: lines of sight from the seers (`seers`), each way its value `dir` says (up, right, down, left, or all; else
-- `dirs`), stopped by `blockers`. `must_see`: "open" (every cell not a blocker) or a selector; `must_not_see`: a
-- selector; `no_mutual`: no seer sees another (light-up).
local ALL_DIRS = { "up", "right", "down", "left" }
reg("sight", {
    schema = { { id = "seers", type = "list", group = "goal", label = "Seers (a value test; default: value 1)", help = "Which cells see along their ways: a value test (default: value 1)." },
        { id = "blockers", type = "list", group = "goal", label = "Blockers (a value test)", help = "Which cells stop sight: a value test." },
        { id = "dirs", type = "list", group = "goal", label = "Ways seen (default all four)", help = "The ways a seer sees (default all four); a seer's own dir wins." },
        { id = "must_see", type = "selector", group = "goal", label = "Seen (open, or a selector)", help = "What must be seen: open (every cell not a blocker), or a selector." },
        { id = "must_not_see", type = "selector", group = "goal", label = "Never seen (a selector)", help = "What must never be seen (a selector)." },
        { id = "no_mutual", type = "bool", default = false, group = "goal", label = "No seer sees another", help = "No seer may see another." }, PREFIX_OPT },
    check = function(p, spec)
        local _, _, _, list = grid(p, spec.prefix)
        local seer, block = {}, {}
        for _, id in ipairs(list) do
            seer[id] = has(p, id, spec.seers)
            block[id] = spec.blockers ~= nil and has(p, id, spec.blockers) or false
        end
        local seen, ok = {}, true
        for _, id in ipairs(list) do
            if seer[id] then
                seen[id] = true
                local d = K.get(p, id, "dir")
                local dirs = (d and d ~= "all") and { d } or (type(spec.dirs) == "table" and spec.dirs) or ALL_DIRS
                for _, dir in ipairs(dirs) do
                    local at = K.step and K.step(p, id, dir) or nil
                    while at and not block[at] do
                        seen[at] = true
                        if spec.no_mutual and seer[at] then ok = false end
                        at = K.step(p, at, dir)
                    end
                end
            end
        end
        local total, right = 0, 0
        local want = spec.must_see
        if want == "open" then
            for _, id in ipairs(list) do
                if not block[id] then
                    total = total + 1
                    if seen[id] then right = right + 1 end
                end
            end
        elseif want then
            for _, id in ipairs(K.select(p, want)) do
                total = total + 1
                if seen[id] then right = right + 1 end
            end
        end
        if spec.must_not_see then
            for _, id in ipairs(K.select(p, spec.must_not_see)) do
                total = total + 1
                if not seen[id] then right = right + 1 end
            end
        end
        return ok and right == total, total > 0 and right / total or (ok and 1 or 0)
    end,
})

-- views: clues at the grid's edges about the line of cells seen from there: `visible` (how many stand out over all
-- before them: skyscrapers), `sum` (their values added, to a blocker), `first` (the first value not blank) or `count`
-- (cells not blank, to a blocker). Lists `top`, `bottom` (a clue a column), `left`, `right` (a clue a row).
reg("views", {
    schema = { { id = "top", type = "list", group = "goal", label = "From the top", help = "The clues from the top, one a column." }, { id = "bottom", type = "list", group = "goal", label = "From the bottom", help = "The clues from the bottom, one a column." },
        { id = "left", type = "list", group = "goal", label = "From the left", help = "The clues from the left, one a row." }, { id = "right", type = "list", group = "goal", label = "From the right", help = "The clues from the right, one a row." },
        { id = "mode", type = "choice", default = "visible", choices = { "visible", "sum", "first", "count" }, group = "goal", label = "Clue is", help = "visible: how many are taller than all before; sum: the total of those visible; first: the first one; count: how many are filled." },
        { id = "blockers", type = "list", group = "goal", label = "Blockers (a value test)", help = "Which cells stop the view: a value test." },
        { id = "name", type = "text", default = "value", group = "goal", label = "Value", help = "The cell value read." }, PREFIX_OPT },
    check = function(p, spec)
        local cells, rows, cols = grid(p, spec.prefix)
        local total, right = 0, 0
        local function look(ids, want)
            want = tonumber(want)
            if not want then return end
            total = total + 1
            local n, top = 0, -math.huge
            for _, id in ipairs(ids) do
                if spec.blockers and has(p, id, spec.blockers) then break end
                local v = K.get(p, id, spec.name)
                if spec.mode == "sum" then n = n + (tonumber(v) or 0)
                elseif spec.mode == "count" then if not blank(v) then n = n + 1 end
                elseif spec.mode == "first" then if not blank(v) then n = tonumber(v) or 0 break end
                else
                    local h = tonumber(v)
                    if h and h > top then top, n = h, n + 1 end
                end
            end
            if n == want then right = right + 1 end
        end
        local function line(r0, c0, dr, dc)
            local ids, r, c = {}, r0, c0
            while r >= 1 and c >= 1 and r <= rows and c <= cols do
                if cells[r] and cells[r][c] then ids[#ids + 1] = cells[r][c] end
                r, c = r + dr, c + dc
            end
            return ids
        end
        for c = 1, cols do
            if type(spec.top) == "table" then look(line(1, c, 1, 0), spec.top[c]) end
            if type(spec.bottom) == "table" then look(line(rows, c, -1, 0), spec.bottom[c]) end
        end
        for r = 1, rows do
            if type(spec.left) == "table" then look(line(r, 1, 0, 1), spec.left[r]) end
            if type(spec.right) == "table" then look(line(r, cols, 0, -1), spec.right[r]) end
        end
        return total > 0 and right == total, total > 0 and right / total or 0
    end,
})

-- link_pairs: each symbol's two ends (cells whose `ends` test holds) are joined by one line of cells of that symbol,
-- cell to cell by sides; with `fill` every cell is on a line (number link).
reg("link_pairs", {
    schema = { { id = "ends", type = "list", group = "goal", label = "Ends (a value test; default: value end = 1)", help = "Which cells are a symbol's two ends: a value test (default: value end = 1)." },
        { id = "fill", type = "bool", default = true, group = "goal", label = "Every cell filled", help = "Every cell must be used by a line." },
        { id = "name", type = "text", default = "value", group = "goal", label = "Value", help = "The cell value holding a cell's symbol." }, PREFIX_OPT },
    check = function(p, spec)
        local _, _, _, list = grid(p, spec.prefix)
        local ends_of = spec.ends or { name = "end", value = 1 }
        local by, ends, ok = {}, {}, true
        for _, id in ipairs(list) do
            local v = K.get(p, id, spec.name)
            if blank(v) then
                if spec.fill ~= false then ok = false end
            else
                local key = tostring(v)
                by[key] = by[key] or {}
                by[key][id] = true
                if has(p, id, ends_of) then
                    ends[key] = ends[key] or {}
                    table.insert(ends[key], id)
                end
            end
        end
        local total, right = 0, 0
        for key, set in pairs(by) do
            local e = ends[key] or {}
            if #e > 0 then total = total + 1 end
            local good = #e == 2
            local count = 0
            for id in pairs(set) do
                count = count + 1
                local n = 0
                for _, x in ipairs(near(p, id, "4", spec.prefix)) do if set[x] then n = n + 1 end end
                local is_end = id == e[1] or id == e[2]
                if (is_end and n ~= 1) or (not is_end and n ~= 2) then good = false end
            end
            if good then
                local seen, stack, reached = { [e[1]] = true }, { e[1] }, 1
                while #stack > 0 do
                    local at = table.remove(stack)
                    for _, x in ipairs(near(p, at, "4", spec.prefix)) do
                        if set[x] and not seen[x] then seen[x], reached = true, reached + 1 stack[#stack + 1] = x end
                    end
                end
                good = reached == count
            end
            if good then right = right + 1 elseif #e > 0 then ok = false end
        end
        return ok and total > 0 and right == total, total > 0 and right / total or 0
    end,
})

-- every: every part `select` names (else the grid's cells), but those meeting `unless`, meets `has`; with
-- `at_least`, that many do.
reg("every", {
    schema = { { id = "select", type = "selector", group = "goal", label = "Parts (default: the grid's cells)", help = "The parts judged (default: the grid's cells)." },
        { id = "has", type = "list", group = "goal", label = "Each meets (a value test)", help = "The test each part must meet." },
        { id = "unless", type = "list", group = "goal", label = "Except those meeting (a value test)", help = "Parts meeting this test are left out." },
        { id = "at_least", type = "int", min = 0, group = "goal", label = "At least (default: all)", help = "So many must meet it (default: every one)." }, PREFIX_OPT },
    check = function(p, spec)
        local total, right = 0, 0
        for _, id in ipairs(cells_of(p, spec)) do
            if not (spec.unless and has(p, id, spec.unless)) then
                total = total + 1
                if has(p, id, spec.has) then right = right + 1 end
            end
        end
        local need = spec.at_least or total
        return total > 0 and right >= need, need > 0 and math.min(1, right / need) or 1
    end,
    count = function(p, spec)
        local total, right = 0, 0
        for _, id in ipairs(cells_of(p, spec)) do
            if not (spec.unless and has(p, id, spec.unless)) then
                total = total + 1
                if has(p, id, spec.has) then right = right + 1 end
            end
        end
        return right, spec.at_least or total
    end,
})

-- relations: marks between pairs of cells: `list` = { { a, b, rule } } with rule less, greater, differ, match or
-- next (one apart), a and b ids or "R:C".
reg("relations", {
    schema = { { id = "list", type = "list", group = "goal", label = "Pairs and their rule", help = "The pairs and the rule each holds: { a, b, rule } with rule less, greater, differ, match or next." },
        { id = "name", type = "text", default = "value", group = "goal", label = "Value", help = "The cell value compared." }, PREFIX_OPT },
    check = function(p, spec)
        local prefix = spec.prefix or "cell"
        local total, right = 0, 0
        for _, rel in ipairs(type(spec.list) == "table" and spec.list or {}) do
            local a, b = as_id(prefix, rel[1] or rel.a), as_id(prefix, rel[2] or rel.b)
            local rule = rel[3] or rel.rule or "differ"
            local x, y = K.get(p, a, spec.name), K.get(p, b, spec.name)
            total = total + 1
            local nx, ny = tonumber(x), tonumber(y)
            local good = x ~= nil and x ~= "" and y ~= nil and y ~= ""
            if good then
                if rule == "less" then good = nx ~= nil and ny ~= nil and nx < ny
                elseif rule == "greater" then good = nx ~= nil and ny ~= nil and nx > ny
                elseif rule == "match" then good = same(x, y)
                elseif rule == "next" then good = nx ~= nil and ny ~= nil and math.abs(nx - ny) == 1
                else good = not same(x, y) end
            end
            if good then right = right + 1 end
        end
        return total > 0 and right == total, total > 0 and right / total or 0
    end,
})

-- ── the take `fill`: cells filled by a mode ─────────────────────────────────
-- `mode`: cycle (each click steps through `values`, past the last to blank unless `blank = false`), toggle
-- (`values` = { off, on }), type (a click puts the typing there; keys or the puzzle's keypad set the value), paint (a
-- click sets the brush chosen; a click on an end, a cell with value end = 1, chooses its symbol as the brush), rect
-- (a click on one corner and one on the other give the cells between a region of their own; a click on the same
-- cell twice, or a right click, clears its region), reveal (minesweeper: a mine revealed runs `on_mine`; a cell with
-- no mines round it opens its neighbors; a right click flags), domino (the cell and its `partner` cycle through
-- + and -, - and +, blank). `marks`: cross (a right click marks the cell `mark`), or pencil (with the part `pencil`
-- down, typing toggles the cell's notes). Cells whose value `given` is 1 are not changed.
local FILL_MODES = { "cycle", "toggle", "type", "paint", "rect", "reveal", "domino" }

local function fill_set(p, id, name, v, event, data)
    local from = K.get(p, id, name)
    if same(from, v) then return false end
    K.set(p, id, name, v)
    if event then K.emit(p, event, id, data or { from = from, to = v }) end
    return true
end

local function values_of(o)
    if type(o.values) == "table" and #o.values > 0 then return o.values end
    if o.mode == "toggle" then return { 0, 1 } end
    return { 1 }
end

local function given(p, id) return same(K.get(p, id, "given"), 1) end

local function fill_cycle(p, id, o, by)
    local list = values_of(o)
    local now = K.get(p, id, o.name)
    local at = 0
    for i, v in ipairs(list) do if same(v, now) then at = i end end
    local i = at + (by or 1)
    local to
    if o.blank ~= false then
        if i > #list then i = 0 elseif i < 0 then i = #list end
        to = i > 0 and list[i] or nil
    else
        to = list[(i - 1) % #list + 1]
    end
    fill_set(p, id, o.name, to, "step", { from = now, to = to, by = by or 1 })
end

local function fill_toggle(p, id, o)
    local list = values_of(o)
    local off, on = list[1], list[2] ~= nil and list[2] or 1
    local now = K.get(p, id, o.name)
    local to = same(now, on) and off or on
    fill_set(p, id, o.name, to, "toggle", { on = same(to, on), value = to })
end

-- How many mines lie round a cell.
local function mines_round(p, id, o)
    local n = 0
    for _, x in ipairs(near(p, id, o.neighbors or "8", o.prefix)) do
        if same(K.get(p, x, "mine"), 1) then n = n + 1 end
    end
    return n
end

local function open_cell(p, id, o)
    K.set(p, id, "open", 1)
    if same(K.get(p, id, "mine"), 1) then
        K.set(p, id, "label", o.mine_label or "*")
        return 0
    end
    local n = mines_round(p, id, o)
    K.set(p, id, "around", n)
    K.set(p, id, "label", n > 0 and tostring(n) or "")
    return n
end

local function fill_reveal(p, id, o)
    if same(K.get(p, id, "open"), 1) or same(K.get(p, id, "flag"), 1) then return end
    local L = LS(p)
    if same(K.get(p, id, "mine"), 1) and o.first_safe ~= false and not L.opened then
        -- (The first cell opened is never a mine: the mine moves to the first free cell.)
        for _, x in ipairs(cells_of(p, { prefix = o.prefix })) do
            if x ~= id and not same(K.get(p, x, "mine"), 1) then
                K.set(p, x, "mine", 1)
                break
            end
        end
        K.set(p, id, "mine", nil)
    end
    L.opened = true
    if same(K.get(p, id, "mine"), 1) then
        open_cell(p, id, o)
        K.emit(p, "step", id, { mine = true })
        K.run_outcome(p, o.on_mine or "lose")
        return
    end
    local stack = { id }
    while #stack > 0 do
        local at = table.remove(stack)
        if not same(K.get(p, at, "open"), 1) and not same(K.get(p, at, "flag"), 1) then
            if open_cell(p, at, o) == 0 and o.flood ~= false then
                for _, x in ipairs(near(p, at, o.neighbors or "8", o.prefix)) do
                    if (p.state.parts[x] or (K.place and K.place(p, x))) and not same(K.get(p, x, "open"), 1) then stack[#stack + 1] = x end
                end
            end
        end
    end
    K.emit(p, "step", id, { open = true })
end

local function fill_rect(p, id, o)
    local L = LS(p)
    local prefix = o.prefix or "cell"
    if not L.anchor then
        L.anchor = id
        return
    end
    local a = L.anchor
    L.anchor = nil
    local name = o.name ~= "value" and o.name or "region"
    if a == id then
        local was = K.get(p, id, name)
        if blank(was) then return end
        for _, x in ipairs(cells_of(p, { prefix = prefix })) do
            if same(K.get(p, x, name), was) then K.set(p, x, name, nil) end
        end
        K.emit(p, "step", id, { from = was, to = nil })
        return
    end
    local r1, c1 = parse_cell(a, prefix)
    local r2, c2 = parse_cell(id, prefix)
    if not (r1 and r2) then return end
    L.next_region = (L.next_region or 0) + 1
    local new = L.next_region
    for r = math.min(r1, r2), math.max(r1, r2) do
        for c = math.min(c1, c2), math.max(c1, c2) do K.set(p, cell_id(prefix, r, c), name, new) end
    end
    K.emit(p, "step", id, { from = a, to = new })
end

local function fill_domino(p, id, o)
    local mate = K.get(p, id, "partner")
    local now = K.get(p, id, o.name)
    local a, b
    if blank(now) then a, b = "+", "-" elseif now == "+" then a, b = "-", "+" else a, b = nil, nil end
    K.set(p, id, o.name, a)
    if mate then K.set(p, mate, o.name, b) end
    K.emit(p, "step", id, { from = now, to = a })
end

-- A character typed into a cell: a digit or a symbol of `values`; back clears. With the part `pencil` down, it
-- toggles among the cell's notes.
local function type_into(p, id, o, ch)
    if not id or given(p, id) then return end
    local name = o.name or "value"
    local now = K.get(p, id, name)
    if ch == "\b" then
        if fill_set(p, id, name, nil, "type", { text = "", char = ch }) then return end
        K.set(p, id, "notes", nil)
        K.set(p, id, "label", nil)
        K.set(p, id, "noted", nil)
        return
    end
    local list = values_of(o)
    local function allowed(v)
        for _, x in ipairs(list) do if same(x, v) then return true end end
        return false
    end
    local v
    if ch:match("%d") and (o.max or 0) > 9 then
        local joined = tonumber(tostring(tonumber(now) or "") .. ch)
        if joined and joined <= o.max then v = joined else v = tonumber(ch) end
        if v == 0 then v = nil end
    else
        v = tonumber(ch) or ch:upper()
        if not allowed(v) then return end
    end
    if R.part_state(p, "pencil").down then
        local notes = tostring(K.get(p, id, "notes") or "")
        local s = tostring(v)
        if notes:find(s, 1, true) then notes = notes:gsub(esc(s), "") else notes = notes .. s end
        local sorted = {}
        for c in notes:gmatch(".") do sorted[#sorted + 1] = c end
        table.sort(sorted)
        notes = table.concat(sorted)
        K.set(p, id, "notes", notes ~= "" and notes or nil)
        K.set(p, id, "label", notes)
        K.set(p, id, "noted", notes ~= "" and 1 or nil)
        return
    end
    if fill_set(p, id, name, v, "type", { text = tostring(v), char = ch }) then
        K.set(p, id, "notes", nil)
        K.set(p, id, "label", nil)
        K.set(p, id, "noted", nil)
    end
end
K.logic_type_into = type_into

K.register("take", "fill", {
    schema = K.take_common({
        { id = "mode", type = "choice", default = "cycle", choices = FILL_MODES, group = "fill", label = "Fills by", help = "cycle: each click steps through the values; toggle: filled or empty; type: typed numbers; paint: a brush painted on; rect: a region from corner to corner; reveal: opened as in minesweeper; domino: a magnet turned through its poles." },
        { id = "values", type = "list", group = "fill", label = "Values (in order; toggle: off, on)", help = "The values a click steps through, in order (toggle: off and on)." },
        { id = "blank", type = "bool", default = true, group = "fill", label = "Blank after the last value", help = "After the last value, a click empties the cell again." },
        { id = "name", type = "text", default = "value", group = "fill", label = "Value", help = "The cell value set." },
        { id = "marks", type = "choice", default = "none", choices = { "none", "cross", "pencil" }, group = "fill", label = "Marks", help = "none; cross: a right click marks a cell x; pencil: notes typed small with Notes down." },
        { id = "mark", type = "text", default = "x", group = "fill", label = "Mark (a right click)", help = "The mark a right click sets." },
        { id = "max", type = "int", default = 0, min = 0, group = "fill", label = "Largest number typed (0: one character)", help = "The largest number that may be typed, digit by digit (0: one character)." },
        { id = "prefix", type = "text", default = "cell", group = "fill", label = "Cells' id prefix", help = "The id prefix of the cells filled." },
        { id = "neighbors", type = "choice", default = "8", choices = { "4", "8" }, group = "reveal", label = "Neighbors", help = "Minesweeper's neighbors: 4 by the sides or all 8." },
        { id = "on_mine", type = "answer", default = "lose", group = "reveal", label = "A mine revealed", help = "What a mine revealed does (an outcome; lose by default)." },
        { id = "first_safe", type = "bool", default = true, group = "reveal", label = "The first cell is never a mine", help = "The first cell opened is never a mine (a mine there moves away)." },
        { id = "flood", type = "bool", default = true, group = "reveal", label = "Open round an empty cell", help = "A cell with no mine around it opens its neighbors in turn." },
    }),
    attach = function(p, part, o)
        local L = LS(p)
        if L.anchor == part.id or (o.mode == "type" and L.focus == part.id) then part.selected = true end
        K.take_click(p, part.id, o, function(pp, rp)
            local id = rp.id
            local mode = o.mode
            if mode == "paint" and same(K.get(pp, id, "end"), 1) then
                LS(pp).brush = K.get(pp, id, o.name)
                return
            end
            if given(pp, id) then return end
            if mode == "cycle" then fill_cycle(pp, id, o, 1)
            elseif mode == "toggle" then fill_toggle(pp, id, o)
            elseif mode == "type" then LS(pp).focus = id
            elseif mode == "paint" then
                local brush = LS(pp).brush
                if brush == nil then return end
                local now = K.get(pp, id, o.name)
                local to = brush
                if same(now, brush) then to = nil end
                fill_set(pp, id, o.name, to, "step")
            elseif mode == "rect" then fill_rect(pp, id, o)
            elseif mode == "reveal" then fill_reveal(pp, id, o)
            elseif mode == "domino" then fill_domino(pp, id, o)
            end
        end, "left")
        K.take_click(p, part.id, o, function(pp, rp)
            local id = rp.id
            if given(pp, id) and o.mode ~= "rect" then return end
            if o.mode == "reveal" then
                if same(K.get(pp, id, "open"), 1) then return end
                local on = not same(K.get(pp, id, "flag"), 1)
                K.set(pp, id, "flag", on and 1 or nil)
                K.set(pp, id, "label", on and (o.flag_label or "F") or "")
                K.emit(pp, "toggle", id, { on = on, value = on and 1 or nil })
            elseif o.mode == "rect" then
                LS(pp).anchor = id
                fill_rect(pp, id, o)
            elseif o.mode == "paint" then
                fill_set(pp, id, o.name, nil, "step")
            elseif o.marks == "cross" then
                local now = K.get(pp, id, o.name)
                local to = o.mark
                if same(now, o.mark) then to = o.mode == "toggle" and values_of(o)[1] or nil end
                fill_set(pp, id, o.name, to, "step")
            elseif o.mode == "cycle" then
                fill_cycle(pp, id, o, -1)
            end
        end, "right")
    end,
    tick = function(p)
        local L = LS(p)
        if not L.focus then return end
        local o
        for _, l in ipairs(K.take_parts(p, "fill")) do if l.id == L.focus then o = l.o end end
        if not o or o.mode ~= "type" or not K.take_gate(p, L.focus, o) then return end
        local input = R.input or {}
        for ch in tostring(input.typed or ""):gmatch(".") do type_into(p, L.focus, o, ch) end
        for _, key in ipairs(input.keys or {}) do
            if key == 8 or key == 127 then type_into(p, L.focus, o, "\b") end
        end
    end,
})

-- ── the take `spell`: letters chosen along a line or a path ─────────────────
-- along = line: a click on the first letter and one on the last (or a drag from one to the other) choose the line
-- between, straight in the ways `dirs` allows (8: any; 4: across and down, either way; forward: right, down and
-- down-right); along = path: letters clicked one after another, each touching the last (a click on the last takes it
-- back). Raises `spell` ({ text, cells, partial }) with the letters' values `name` joined.
K.add_event("spell")

local function letter(p, id, name)
    local v = K.get(p, id, name or "value")
    if v == nil then v = K.get(p, id, "label") end
    return tostring(v or "")
end

local function spell_emit(p, cells, o, partial)
    local t = {}
    for i, id in ipairs(cells) do t[i] = letter(p, id, o.name) end
    K.emit(p, "spell", cells[#cells], { text = table.concat(t), cells = cells, partial = partial or nil })
end

local function spell_line(p, a, b, o)
    local fam, r1, c1 = tostring(a):match("^(.-):(%d+):(%d+)$")
    local fam2, r2, c2 = tostring(b):match("^(.-):(%d+):(%d+)$")
    if not fam or fam ~= fam2 then return false end
    r1, c1, r2, c2 = tonumber(r1), tonumber(c1), tonumber(r2), tonumber(c2)
    local dr, dc = r2 - r1, c2 - c1
    local straight = dr == 0 or dc == 0 or math.abs(dr) == math.abs(dc)
    if o.dirs == "4" then straight = dr == 0 or dc == 0 end
    if o.dirs == "forward" then straight = (dr == 0 and dc > 0) or (dc == 0 and dr > 0) or (dr == dc and dr > 0) end
    if not straight then return false end
    local n = math.max(math.abs(dr), math.abs(dc))
    local sr, sc = dr == 0 and 0 or dr / math.abs(dr), dc == 0 and 0 or dc / math.abs(dc)
    local cells = {}
    for i = 0, n do cells[#cells + 1] = fam .. ":" .. (r1 + sr * i) .. ":" .. (c1 + sc * i) end
    if #cells < (o.min or 2) then return false end
    spell_emit(p, cells, o)
    return true
end

K.register("take", "spell", {
    schema = K.take_common({
        { id = "along", type = "choice", default = "line", choices = { "line", "path" }, group = "spell", label = "Letters along", help = "line: from a first letter to a last in a straight line; path: letter by letter, each touching the last." },
        { id = "dirs", type = "choice", default = "8", choices = { "8", "4", "forward" }, group = "spell", label = "Ways a line runs", help = "The ways a line may run: all 8, the 4 sides, or forward only (right, down, and down to the right)." },
        { id = "min", type = "int", default = 2, min = 1, group = "spell", label = "Fewest letters", help = "The fewest letters a choice must have." },
        { id = "name", type = "text", default = "value", group = "spell", label = "Letter value", help = "The cell value read as its letter." },
    }),
    attach = function(p, part, o)
        local L = LS(p)
        local sel = L.spell
        if sel then
            if sel.anchor == part.id then part.selected = true end
            for _, id in ipairs(sel.cells or {}) do if id == part.id then part.selected = true end end
        end
        K.take_click(p, part.id, o, function(pp, rp)
            local LL = LS(pp)
            local s = LL.spell or { cells = {} }
            LL.spell = s
            local id = rp.id
            if o.along == "path" then
                local last = s.cells[#s.cells]
                if last == id then
                    table.remove(s.cells)
                    return
                end
                local inside = false
                for _, x in ipairs(s.cells) do if x == id then inside = true end end
                if last and not inside and beside(pp, last, id, "8") then
                    s.cells[#s.cells + 1] = id
                else
                    s.cells = { id }
                end
                spell_emit(pp, s.cells, o, true)
                return
            end
            if not s.anchor then s.anchor = id return end
            local a = s.anchor
            s.anchor = nil
            if a == id then return end
            if not spell_line(pp, a, id, o) then s.anchor = id end
        end, "left")
        K.take_click(p, part.id, o, function(pp) LS(pp).spell = nil end, "right")
    end,
    tick = function(p)
        local up = K.take_up(p)
        if not (up and up.moved and K.place_at) then return end
        local o
        for _, l in ipairs(K.take_parts(p, "spell")) do if l.id == up.id then o = l.o end end
        if not o or o.along ~= "line" then return end
        local to = K.place_at(p, up.x2, up.y2)
        if to and to ~= up.id then
            LS(p).spell = nil
            K.take_swallow(p)
            spell_line(p, up.id, to, o)
        end
    end,
})

-- ── shared drawing ──────────────────────────────────────────────────────────
-- A part that only shows text (clues, readouts): its fill if it has a color, its label.
local function text_face(look, on, x, y, w, h)
    if look.color then neo.draw.fill(x, y, w, h, look.color) end
    if look.label and look.label ~= "" then
        local sx, sy = R.scene_point(x, y)
        R.text(tostring(look.label), sx, sy, w, h, look.size or R.theme.text_body, look.text_color or R.theme.scene_text, 0, 0, false, true)
    end
end

-- The look kind `text_face`: a part drawn as its label on a fill of its color (none: no fill), in its `size` and
-- `text_color`, with no button edge.
K.register("look", "text_face", {
    draw = function(p, part, look, on, x, y, w, h) text_face(look, on, x, y, w, h) end,
})

-- A part's `shown_when`: the part is there (drawn, and taking clicks) only while the condition holds. The condition
-- is a take's `when` ({ part, name, value }, flag, var, solved, item, all / any / none), and a part's value may be
-- compared as a number with `min` and `max` ({ part = "misses", name = "count", min = 3 }).
local function shown(p, c, id)
    if type(c) ~= "table" then return c ~= false end
    if c.part and (c.min ~= nil or c.max ~= nil) and c.var == nil then
        local v = tonumber(K.get(p, c.part == "self" and id or c.part, c.name)) or 0
        if c.min ~= nil and v < c.min then return false end
        if c.max ~= nil and v > c.max then return false end
        if c.value == nil then return true end
    end
    if c.all then
        for _, x in ipairs(c.all) do if not shown(p, x, id) then return false end end
        return true
    end
    if c.any then
        for _, x in ipairs(c.any) do if shown(p, x, id) then return true end end
        return false
    end
    if c.none then
        for _, x in ipairs(c.none) do if shown(p, x, id) then return false end end
        return true
    end
    return K.holds(p, c, id)
end

K.base_hook("shown_when", {
    parts = function(p, m, out)
        local i = 1
        while i <= #out do
            local part = out[i]
            if part.shown_when ~= nil and not shown(p, part.shown_when, part.id) then table.remove(out, i) else i = i + 1 end
        end
    end,
})

local REGION_COLORS = { "sky", "sage", "rose", "sand", "teal", "plum", "gold", "sea", "orange", "moss", "brick", "silver" }
local SYMBOL_COLORS = { "red", "blue", "green", "yellow", "orange", "plum", "teal", "rose", "sky", "brass", "moss", "sand" }

local function with_options(list, extra)
    local out = {}
    for _, o in ipairs(list) do out[#out + 1] = o end
    for _, o in ipairs(extra or {}) do out[#out + 1] = o end
    return out
end

-- The options every logic and word preset takes for its rules.
local RULE_OPTIONS = {
    { id = "check", type = "choice", default = "every_change", choices = { "every_change", "try" }, group = "rules", label = "Judged", help = "every_change: judged after each move; try: judged only when Try is pressed." },
    { id = "goals", type = "list", group = "rules", label = "More goals (predicates)", help = "Predicates (the base's goal kinds) that must hold too, beside the preset's own." },
    { id = "answers", type = "list", group = "rules", label = "More answers", help = "Other answers, each with its own goals or answer and its own outcome (a flag, a reward, or the solve)." },
    { id = "lose", type = "list", group = "rules", label = "Lose rule (joined with the preset's)", help = "When the puzzle is lost (after so many tries, moves, errors or ms, or when a condition holds) and the outcome then; without an outcome it resets." },
    { id = "lose_outcome", type = "answer", default = "reset", group = "rules", label = "On losing", help = "What happens as it is lost (an outcome; reset by default)." },
    { id = "progress", type = "list", group = "rules", label = "Progress shown", help = "Readouts of how far along the player is ({ show, of, on })." },
    { id = "x", type = "number", group = "place", label = "Left", help = "Where the board begins, left (none: centered)." },
    { id = "y", type = "number", group = "place", label = "Top", help = "Where the board begins, top (none: centered)." },
}

local function rules_into(m, o, goals, lose)
    m.goals = {}
    for _, g in ipairs(goals or {}) do m.goals[#m.goals + 1] = g end
    if type(o.goals) == "table" then
        if o.goals.kind then m.goals[#m.goals + 1] = o.goals else
            for _, g in ipairs(o.goals) do m.goals[#m.goals + 1] = g end
        end
    end
    m.answers = o.answers
    m.check = o.check
    m.progress = o.progress
    local l = nil
    for _, src in ipairs({ lose or {}, type(o.lose) == "table" and o.lose or {} }) do
        for k, v in pairs(src) do
            l = l or {}
            l[k] = v
        end
    end
    if l and l.outcome == nil then l.outcome = o.lose_outcome end
    m.lose = l
    return m
end

-- ── logic: rule sets ────────────────────────────────────────────────────────
-- Each rule set: how a cell's input works (`input`, its values and marks), what a board's tokens mean (`token`),
-- and its goals (`goals`, from the options and the board read). Every goal is a base goal kind, so a maker may add
-- more (`goals`) or use `custom` and give them all.
local function symbols_of(o, n)
    if type(o.symbols) == "table" and #o.symbols > 0 then return o.symbols end
    local out = {}
    for i = 1, n do out[i] = i end
    return out
end

local function default_box(n)
    for h = math.floor(math.sqrt(n)), 2, -1 do
        if n % h == 0 then return { h, math.floor(n / h) } end
    end
    return false
end

local function number_token(tok)
    if tok == nil then return nil end
    return { value = tok, given = 1 }
end

local function filled_token(tok)
    if tok == nil or tok == 0 or tok == "0" then return nil end
    return { value = 1, given = 1 }
end

local function clue_token(tok)
    if type(tok) ~= "number" then return nil end
    return { clue = tok, given = 1, label = tostring(tok) }
end

local RULES = {}

RULES.sudoku = {
    input = "type", numbers = true,
    token = number_token,
    goals = function(o, b)
        local n = b.size
        local bh, bw
        local box = o.box
        if box == nil then box = default_box(n) end
        if type(box) == "table" then bh, bw = box[1] or box.height, box[2] or box.width end
        local groups = {}
        local function add(list) if #list > 0 then groups[#groups + 1] = list end end
        for _, g in ipairs(b.grids) do
            local r0, c0 = g[1], g[2]
            local diag1, diag2 = {}, {}
            for i = 0, n - 1 do
                local row, col = {}, {}
                for j = 0, n - 1 do
                    row[#row + 1] = cell_id("cell", r0 + i, c0 + j)
                    col[#col + 1] = cell_id("cell", r0 + j, c0 + i)
                end
                add(row)
                add(col)
                diag1[#diag1 + 1] = cell_id("cell", r0 + i, c0 + i)
                diag2[#diag2 + 1] = cell_id("cell", r0 + i, c0 + n - 1 - i)
            end
            if o.diagonals then add(diag1) add(diag2) end
            if bh and not o.regions then
                for br = 0, n - 1, bh do
                    for bc = 0, n - 1, bw do
                        local list = {}
                        for r = br, br + bh - 1 do
                            for c = bc, bc + bw - 1 do list[#list + 1] = cell_id("cell", r0 + r, c0 + c) end
                        end
                        add(list)
                    end
                end
            end
        end
        for _, list in pairs(b.regions or {}) do add(list) end
        local goals = { { kind = "distinct", groups = groups, filled = true } }
        if type(o.cages) == "table" and #o.cages > 0 then
            local sums = {}
            for _, cage in ipairs(o.cages) do
                local ids = {}
                for _, c in ipairs(cage.cells or cage) do ids[#ids + 1] = as_id("cell", c) end
                sums[#sums + 1] = { select = ids, total = cage.total }
                if o.cage_distinct ~= false then groups[#groups + 1] = ids end
            end
            goals[#goals + 1] = { kind = "sums", groups = sums }
        end
        return goals
    end,
}

RULES.nonogram = {
    input = "toggle", marks = "cross", clues = "runs",
    token = filled_token,
    goals = function(o, b)
        return { { kind = "runs", rows = b.row_clues, cols = b.col_clues, of = { value = 1 } } }
    end,
}

RULES.chain = {
    input = "type", numbers = true, chain = true,
    token = number_token,
    goals = function(o, b) return { { kind = "chain", diagonal = o.diagonal == true } } end,
}

RULES.bridges = {
    input = "bridges",
    token = function(tok)
        if type(tok) ~= "number" then return nil end
        return { clue = tok, island = 1, given = 1, label = tostring(tok) }
    end,
    goals = function(o, b) return { { kind = "bridges", connected = o.connected ~= false } } end,
}

RULES.queens = {
    input = "toggle", marks = "cross",
    token = function() return nil end,
    goals = function(o, b)
        local per = o.per or 1
        local rows, cols = {}, {}
        for r = 1, b.rows do rows[r] = per end
        for c = 1, b.cols do cols[c] = per end
        local goals = { { kind = "counts", rows = rows, cols = cols, of = { value = 1 } } }
        if b.regions then
            local groups = {}
            for _, list in pairs(b.regions) do groups[#groups + 1] = { select = list, count = per } end
            goals[#goals + 1] = { kind = "counts", groups = groups, of = { value = 1 } }
        end
        if (o.attack or "king") ~= "none" then goals[#goals + 1] = { kind = "apart", moves = o.attack or "king", of = { value = 1 } } end
        return goals
    end,
}

RULES.shikaku = {
    input = "rect", takes_clues = true,
    token = function(tok)
        if type(tok) ~= "number" then return nil end
        return { clue = tok, label = tostring(tok) }
    end,
    goals = function(o, b) return { { kind = "rectangles" } } end,
}

RULES.magnets = {
    input = "domino",
    token = function(tok)
        if tok == "#" then return { value = nil, given = 1, neutral = 1 } end
        return nil
    end,
    goals = function(o, b)
        local goals = {}
        local function counts(rows, cols, v)
            if rows or cols then goals[#goals + 1] = { kind = "counts", rows = rows, cols = cols, of = { value = v } } end
        end
        counts(clue_list(o.plus_rows), clue_list(o.plus_cols), "+")
        counts(clue_list(o.minus_rows), clue_list(o.minus_cols), "-")
        goals[#goals + 1] = { kind = "apart", moves = "side", of = { value = "+" } }
        goals[#goals + 1] = { kind = "apart", moves = "side", of = { value = "-" } }
        return goals
    end,
}

RULES.counts = {
    input = "toggle", marks = "cross",
    token = clue_token,
    goals = function(o, b)
        local goals = { { kind = "around", neighbors = o.neighbors or "8", of = { value = 1 } } }
        if type(o.relations) == "table" then goals[#goals + 1] = { kind = "relations", list = o.relations } end
        return goals
    end,
}

RULES.light_up = {
    input = "toggle", marks = "cross",
    token = function(tok)
        if tok == "#" then return { wall = 1, given = 1 } end
        if type(tok) == "number" then return { wall = 1, given = 1, clue = tok, label = tostring(tok) } end
        return nil
    end,
    goals = function(o, b)
        return { { kind = "sight", seers = { value = 1 }, blockers = { name = "wall", value = 1 }, must_see = "open", no_mutual = true },
            { kind = "around", neighbors = "4", of = { value = 1 } } }
    end,
}

local CAMERA_DIRS = { ["^"] = "up", [">"] = "right", v = "down", ["<"] = "left", C = "all" }
RULES.sight = {
    input = "toggle", marks = "cross",
    token = function(tok)
        if tok == "#" then return { wall = 1, given = 1 } end
        if CAMERA_DIRS[tok] then return { camera = 1, given = 1, dir = CAMERA_DIRS[tok], label = tostring(tok) } end
        if tok == "T" then return { target = 1, given = 1, label = "T" } end
        return nil
    end,
    goals = function(o, b)
        local place = o.place or "blockers"
        local seers = { { name = "camera", value = 1 } }
        local blockers = { { name = "wall", value = 1 } }
        if place == "seers" then seers[2] = { value = 1 } else blockers[2] = { value = 1 } end
        local g = { kind = "sight", seers = seers, blockers = blockers }
        if (o.targets_must or "unseen") == "seen" then g.must_see = "value:target=1" else g.must_not_see = "value:target=1" end
        local goals = { g }
        if o.place_count then
            goals[#goals + 1] = { kind = "counts", groups = { { select = "cell:*", count = o.place_count } }, of = { value = 1 } }
        end
        return goals
    end,
}

RULES.projections = {
    input = "type", numbers = true, views = true,
    token = number_token,
    goals = function(o, b)
        local goals = {}
        if o.distinct ~= false then goals[1] = { kind = "distinct", rows = true, cols = true, filled = true } end
        goals[#goals + 1] = { kind = "views", top = clue_list(o.top), bottom = clue_list(o.bottom), left = clue_list(o.left),
            right = clue_list(o.right), mode = o.view_mode or "visible" }
        return goals
    end,
}

RULES.clues = {
    input = "toggle", marks = "cross", clues = "totals",
    token = function(tok) return nil end,
    goals = function(o, b)
        if o.clue_kind == "sum" then
            return { { kind = "sums", rows = clue_list(o.row_clues), cols = clue_list(o.col_clues) } }
        end
        return { { kind = "counts", rows = clue_list(o.row_clues), cols = clue_list(o.col_clues), of = { value = 1 } } }
    end,
}

RULES.flow = {
    input = "paint",
    token = function(tok)
        if tok == nil or type(tok) == "number" then return nil end
        return { value = tok, ["end"] = 1, given = 1, label = tostring(tok) }
    end,
    goals = function(o, b) return { { kind = "link_pairs", fill = o.fill ~= false } } end,
}

RULES.minesweeper = {
    input = "reveal",
    token = function(tok)
        if tok == "*" then return { mine = 1 } end
        return nil
    end,
    goals = function(o, b)
        return { { kind = "every", select = "cell:*", unless = { name = "mine", value = 1 }, has = { name = "open", value = 1 } } }
    end,
}

RULES.patterns = {
    input = "toggle", marks = "cross",
    token = filled_token,
    goals = function(o, b)
        local goals = { { kind = "contains", patterns = o.patterns or {}, chars = { ["#"] = { value = 1 } }, rotations = o.rotations } }
        if o.place_count then
            goals[2] = { kind = "counts", groups = { { select = "cell:*", count = o.place_count } }, of = { value = 1 } }
        end
        return goals
    end,
}

RULES.custom = {
    input = "toggle",
    token = function(tok)
        if tok == nil then return nil end
        if tok == "#" then return { value = 1, given = 1 } end
        return { value = tok, given = 1 }
    end,
    goals = function() return {} end,
}

local RULE_NAMES = { "sudoku", "nonogram", "chain", "bridges", "queens", "shikaku", "magnets", "counts", "light_up", "sight",
    "projections", "clues", "flow", "minesweeper", "patterns", "custom" }

-- Runs of a solution's rows and columns (cells not blank and not 0 are filled).
local function runs_of_rows(rows, nr, nc, by_col)
    local out = {}
    for i = 1, by_col and nc or nr do
        local list, n = {}, 0
        for j = 1, by_col and nr or nc do
            local t = by_col and (rows[j] or {})[i] or (rows[i] or {})[j]
            local v = token(t)
            if v ~= nil and v ~= 0 then n = n + 1
            elseif n > 0 then list[#list + 1] = n n = 0 end
        end
        if n > 0 then list[#list + 1] = n end
        out[i] = list
    end
    return out
end

local function clue_text(x)
    if x == nil or x == false then return "" end
    local list = numbers(x)
    if type(x) == "number" or (list and #list > 0) then
        local t = {}
        for i, v in ipairs(list) do t[i] = tostring(v) end
        return table.concat(t, " ")
    end
    return tostring(x)
end

-- The board read from the options: its size, cells' starting values, regions and clues, and the parts round it.
-- The options with a generated board in place of the given one (G7's generators), when `generate` is given: a
-- generator's spec (its `kind` defaults to the rule set's generator, and `rows`, `cols` and `size` to the options').
local GENERATORS = { sudoku = "sudoku", nonogram = "nonogram", chain = "number_chain", minesweeper = "minesweeper", bridges = "bridges" }

local function bool_rows(rows, yes, no)
    local out = {}
    for r, row in ipairs(rows or {}) do
        local t = {}
        for c, v in ipairs(row) do t[c] = v == true and yes or (v == false and no or v) end
        out[r] = t
    end
    return out
end

local function generated(o)
    if type(o.generate) ~= "table" then return o end
    if not K.generate then
        R.log("kit: logic: no generators; the board given is used")
        return o
    end
    local spec = {}
    for k, v in pairs(o.generate) do spec[k] = v end
    spec.kind = spec.kind or GENERATORS[o.rules]
    spec.rows, spec.cols, spec.size = spec.rows or o.rows, spec.cols or o.cols, spec.size or o.size
    local g, why = K.generate(spec)
    if type(g) ~= "table" then
        R.log("kit: logic: no board generated (" .. tostring(why) .. "); the board given is used")
        return o
    end
    local out = setmetatable({}, { __index = o })
    out.generated = g
    if spec.kind == "sudoku" or spec.kind == "number_chain" then
        out.board = g.givens
        out.solution = g.solution
        out.size = g.size or out.size
        if g.box_rows and g.box_cols then out.box = { g.box_rows, g.box_cols } end
        out.rows, out.cols = g.rows or #(g.solution or {}), g.cols or #((g.solution or {})[1] or {})
    elseif spec.kind == "nonogram" then
        out.solution = bool_rows(g.solution, "#", ".")
        out.board = nil
        out.row_clues, out.col_clues = g.row_clues, g.col_clues
    elseif spec.kind == "minesweeper" then
        local mines = {}
        for _, at in ipairs(g.list or {}) do mines[#mines + 1] = type(at) == "number" and ("cell:" .. at) or at end
        out.mines, out.mine_count, out.board = mines, nil, nil
        local shown = {}
        if type(g.shown) == "table" then
            for r, row in ipairs(g.shown) do
                if type(row) == "table" then
                    for c, v in ipairs(row) do if v == true then shown[#shown + 1] = r .. ":" .. c end end
                elseif row == true then
                    shown[#shown + 1] = "cell:" .. r
                end
            end
        end
        out.shown = shown
        if type(g.mines) == "table" and type(g.mines[1]) == "table" then out.rows, out.cols = #g.mines, #g.mines[1] end
    elseif spec.kind == "bridges" then
        local rows, cols = g.rows or spec.rows or 7, g.cols or spec.cols or 7
        local board = {}
        for r = 1, rows do
            board[r] = {}
            for c = 1, cols do board[r][c] = "." end
        end
        for _, isl in ipairs(g.islands or {}) do
            local r, c, n = isl[1] or isl.r, isl[2] or isl.c, isl[3] or isl.n
            if board[r] then board[r][c] = n end
        end
        out.board, out.rows, out.cols = board, rows, cols
        out.max_bridges = g.max or spec.max or out.max_bridges
    end
    return out
end

local function read_board(o, rs)
    local board = board_rows(o.board)
    local solution = board_rows(o.solution)
    local b = { rules = o.rules, start = {}, solution = {}, givens = {} }
    local rows, cols = 0, 0
    for _, src in ipairs({ board or {}, solution or {}, board_rows(o.regions) or {}, board_rows(o.dominoes) or {} }) do
        rows = math.max(rows, #src)
        for _, r in ipairs(src) do cols = math.max(cols, #r) end
    end
    local size = o.size
    local grids = {}
    if type(o.grids) == "table" and #o.grids > 0 then
        size = size or 9
        for _, g in ipairs(o.grids) do
            local r0, c0 = g[1] or g.row or 1, g[2] or g.col or 1
            grids[#grids + 1] = { r0, c0 }
            rows, cols = math.max(rows, r0 + size - 1), math.max(cols, c0 + size - 1)
        end
    end
    rows, cols = o.rows or (rows > 0 and rows) or size or 4, o.cols or (cols > 0 and cols) or size or 4
    size = size or math.max(rows, cols)
    if #grids == 0 then grids = { { 1, 1 } } end
    b.rows, b.cols, b.size, b.grids = rows, cols, size, grids
    -- (Cells outside every grid of an overlapping board are holes.)
    if #grids > 1 then
        local mask = {}
        for r = 1, rows do
            local line = {}
            for c = 1, cols do
                local inside = false
                for _, g in ipairs(grids) do
                    if r >= g[1] and r < g[1] + size and c >= g[2] and c < g[2] + size then inside = true end
                end
                line[c] = inside and "#" or "."
                if not inside then b.givens[cell_id("cell", r, c)] = "hole" end
            end
            mask[r] = table.concat(line)
        end
        b.mask = mask
    end
    for r = 1, rows do
        for c = 1, cols do
            local id = cell_id("cell", r, c)
            if b.givens[id] ~= "hole" then
                local tok = token(board and board[r] and board[r][c])
                local vals = rs.token(tok) or {}
                if next(vals) then b.start[id] = vals end
                if vals.given then b.givens[id] = true end
                local s = token(solution and solution[r] and solution[r][c])
                if solution then b.solution[id] = s or false end
            end
        end
    end
    if solution then b.has_solution = true end
    -- (Regions: letters naming each cell's region; for queens the board may give them.)
    local regions = board_rows(o.regions)
    if not regions and o.rules == "queens" and board then regions = board end
    if regions then
        b.regions = {}
        for r, row in ipairs(regions) do
            for c, t in ipairs(row) do
                local key = token(t)
                if key ~= nil then
                    b.regions[tostring(key)] = b.regions[tostring(key)] or {}
                    table.insert(b.regions[tostring(key)], cell_id("cell", r, c))
                end
            end
        end
    end
    -- (Dominoes: two cells sharing a letter are one magnet.)
    local dominoes = board_rows(o.dominoes)
    if dominoes then
        local seen = {}
        for r, row in ipairs(dominoes) do
            for c, t in ipairs(row) do
                local key = token(t)
                if key ~= nil and key ~= "#" then
                    local id = cell_id("cell", r, c)
                    local mate = seen[tostring(key)]
                    if mate then
                        b.start[id] = b.start[id] or {}
                        b.start[mate] = b.start[mate] or {}
                        b.start[id].partner, b.start[mate].partner = mate, id
                    else
                        seen[tostring(key)] = id
                    end
                end
            end
        end
    end
    -- (Mines given as ids, or as "R:C".)
    for _, m in ipairs(type(o.mines) == "table" and o.mines or {}) do
        local id = as_id("cell", m)
        b.start[id] = b.start[id] or {}
        b.start[id].mine = 1
    end
    b.mine_count = o.mine_count
    b.shown = {}
    for _, at in ipairs(type(o.shown) == "table" and o.shown or {}) do b.shown[#b.shown + 1] = as_id("cell", at) end
    -- (Nonogram and totals clues: given, else from the solution.)
    if rs.clues == "runs" then
        b.row_clues = o.row_clues or (solution and runs_of_rows(solution, rows, cols, false)) or {}
        b.col_clues = o.col_clues or (solution and runs_of_rows(solution, rows, cols, true)) or {}
    else
        b.row_clues, b.col_clues = o.row_clues, o.col_clues
    end
    return b
end

-- The logic preset's options (beside RULE_OPTIONS).
local LOGIC_SCHEMA = with_options({
    { id = "rules", type = "choice", default = "sudoku", choices = RULE_NAMES, group = "board", label = "Rule set", help = "The rule set the board is judged by: sudoku, nonogram, chain, bridges, queens, shikaku, magnets, counts, light_up, sight, projections, clues, flow, minesweeper, patterns or custom." },
    { id = "board", type = "grid", by_level = true, group = "board", label = "Board (givens and clues)", help = "The givens and clues as text rows (commas or spaces split a row, else a cell a character; . _ - are blank)." },
    { id = "solution", type = "grid", by_level = true, group = "board", label = "Solution (clues and errors from it)", help = "The finished board: clues are made from it where a rule set needs them, and wrong entries are found by it." },
    { id = "judge", type = "choice", default = "rules", choices = { "rules", "solution" }, group = "board", label = "Solved by", help = "rules: any board that keeps the rules solves it; solution: only the board equal to the solution." },
    { id = "generate", type = "list", group = "board", label = "Generated board (seed, size, ...)", help = "A generator spec (seed, size...) that makes the board for this rule set." },
    { id = "rows", type = "int", min = 1, group = "board", label = "Rows", help = "How many rows, for a board given no rows." },
    { id = "cols", type = "int", min = 1, group = "board", label = "Columns", help = "How many columns, for a board given no rows." },
    { id = "size", type = "int", min = 1, group = "board", label = "Numbers a line (sudoku)", help = "How many numbers a line holds (sudoku)." },
    { id = "symbols", type = "list", group = "board", label = "Symbols (default 1 to the size)", help = "The symbols used in place of 1 to the size." },
    { id = "box", type = "list", group = "sudoku", label = "Box height and width (false: none)", help = "The boxes' height and width (default by the size; {} for none)." },
    { id = "grids", type = "list", group = "sudoku", label = "Overlapping grids: their top left cells", help = "Overlapping grids, each the size square, by their top left cells." },
    { id = "regions", type = "grid", group = "board", label = "Regions (letters)", help = "Regions as letters in rows, in place of boxes (sudoku), or the regions a queen a region counts (queens)." },
    { id = "cages", type = "list", group = "sudoku", label = "Cages: cells and totals", help = "Cages: { cells = { R:C ... }, total }, each adding to its total." },
    { id = "cage_distinct", type = "bool", default = true, group = "sudoku", label = "No repeats in a cage", help = "No number repeats within a cage." },
    { id = "diagonals", type = "bool", default = false, group = "sudoku", label = "Diagonals too", help = "The two long diagonals hold no repeats either." },
    { id = "row_clues", type = "list", by_level = true, group = "clues", label = "Row clues", help = "Each row's clue (nonogram: its runs; clues: its count or sum)." },
    { id = "col_clues", type = "list", by_level = true, group = "clues", label = "Column clues", help = "Each column's clue (nonogram: its runs; clues: its count or sum)." },
    { id = "clue_kind", type = "choice", default = "count", choices = { "count", "sum" }, group = "clues", label = "Row and column clues are", help = "count: how many cells are filled; sum: the numbers' total." },
    { id = "clue_size", type = "number", min = 8, group = "clues", label = "Clue space", help = "The space the clues take beside the grid." },
    { id = "top", type = "list", group = "projections", label = "Clues from the top", help = "The clues from the top, one a column (projections)." },
    { id = "bottom", type = "list", group = "projections", label = "Clues from the bottom", help = "The clues from the bottom, one a column (projections)." },
    { id = "left", type = "list", group = "projections", label = "Clues from the left", help = "The clues from the left, one a row (projections)." },
    { id = "right", type = "list", group = "projections", label = "Clues from the right", help = "The clues from the right, one a row (projections)." },
    { id = "view_mode", type = "choice", default = "visible", choices = { "visible", "sum", "first", "count" }, group = "projections", label = "Edge clues are", help = "visible: how many are taller than all before; sum: their total; first: the first seen; count: how many filled." },
    { id = "distinct", type = "bool", default = true, group = "projections", label = "No repeats in a line", help = "No number repeats in a row or a column (projections)." },
    { id = "diagonal", type = "bool", default = false, group = "chain", label = "Corners touch (chain, bridges)", help = "Cells touching at a corner count as beside each other (chain, bridges)." },
    { id = "max_bridges", type = "int", default = 2, min = 1, group = "bridges", label = "Bridges between two islands", help = "The most bridges between two islands." },
    { id = "connected", type = "bool", default = true, group = "bridges", label = "Every island joined", help = "Every island must be joined to the others." },
    { id = "per", type = "int", default = 1, min = 1, group = "queens", label = "A row, column and region holds", help = "How many a row, a column and a region must hold (queens)." },
    { id = "attack", type = "choice", default = "king", choices = { "none", "side", "king", "rook", "bishop", "queen", "knight" }, group = "queens", label = "May not reach by", help = "How two placed cells may not reach each other: king (not touching), queen, rook, bishop, knight, side, or none." },
    { id = "dominoes", type = "grid", group = "magnets", label = "Dominoes (a letter a magnet)", help = "The magnets as letter rows (a letter a magnet; # a neutral cell)." },
    { id = "plus_rows", type = "list", group = "magnets", label = "+ a row", help = "How many + poles each row holds." },
    { id = "plus_cols", type = "list", group = "magnets", label = "+ a column", help = "How many + poles each column holds." },
    { id = "minus_rows", type = "list", group = "magnets", label = "- a row", help = "How many - poles each row holds." },
    { id = "minus_cols", type = "list", group = "magnets", label = "- a column", help = "How many - poles each column holds." },
    { id = "neighbors", type = "choice", default = "8", choices = { "4", "8" }, group = "counts", label = "Neighbors counted", help = "A number counts its 4 side neighbors or all 8." },
    { id = "relations", type = "list", group = "counts", label = "Marks between cells (a, b, rule)", help = "Marks between two cells, each { a, b, rule } with rule less, greater, differ, match or next." },
    { id = "place", type = "choice", default = "blockers", choices = { "blockers", "seers" }, group = "sight", label = "The player places", help = "What the player places: blockers (to hide the targets) or seers (to see them)." },
    { id = "targets_must", type = "choice", default = "unseen", choices = { "unseen", "seen" }, group = "sight", label = "Targets must be", help = "The targets must end unseen or seen." },
    { id = "place_count", type = "int", min = 0, group = "sight", label = "Cells placed (exactly)", help = "Exactly so many cells are placed." },
    { id = "fill", type = "bool", default = true, group = "flow", label = "Every cell filled", help = "Every cell must be used by a line (flow)." },
    { id = "colors", type = "list", group = "flow", label = "A color a symbol", help = "The color each symbol's line is painted in (flow)." },
    { id = "mines", type = "list", by_level = true, group = "minesweeper", label = "Mines (cells)", help = "The cells that hold mines (R:C)." },
    { id = "mine_count", type = "int", min = 0, by_level = true, group = "minesweeper", label = "Mines placed at random", help = "So many mines placed by the kit's random numbers." },
    { id = "on_mine", type = "answer", default = "lose", group = "minesweeper", label = "A mine revealed", help = "What a mine revealed does (an outcome; lose by default)." },
    { id = "first_safe", type = "bool", default = true, group = "minesweeper", label = "The first cell is never a mine", help = "The first cell opened is never a mine." },
    { id = "shape", type = "choice", default = "square", choices = { "square", "hex", "ring" }, group = "minesweeper", label = "Grid shape", help = "The grid's shape: square, hex or ring (minesweeper)." },
    { id = "rings", type = "int", min = 1, group = "minesweeper", label = "Rings (ring grid)", help = "How many rings (ring grid)." },
    { id = "sectors", type = "int", min = 1, group = "minesweeper", label = "Sectors (ring grid)", help = "How many sectors a ring (ring grid)." },
    { id = "structure", type = "graph", group = "minesweeper", label = "Any structure (its places: cell:...)", help = "Any structure (B2) whose places are named cell:..., such as a graph, in place of the grid." },
    { id = "patterns", type = "list", group = "patterns", label = "Patterns the grid holds", help = "The patterns (text rows, # filled) the grid must hold." },
    { id = "rotations", type = "bool", default = false, group = "patterns", label = "Patterns may be turned", help = "A pattern also counts turned." },
    { id = "input", type = "choice", default = "auto", choices = { "auto", "cycle", "toggle", "type", "paint", "rect", "reveal", "domino" }, group = "input", label = "Cells filled by", help = "How cells are filled (auto: the rule set's own): cycle, toggle, type, paint, rect, reveal or domino." },
    { id = "marks", type = "choice", default = "auto", choices = { "auto", "none", "cross", "pencil" }, group = "input", label = "Marks", help = "Marks (auto: the rule set's own): none, cross (a right click), pencil (notes)." },
    { id = "keypad", type = "bool", default = true, group = "input", label = "Keys on screen (typed numbers)", help = "Number keys on the screen for typing." },
    { id = "error_limit", type = "int", default = 0, min = 0, by_level = true, group = "rules", label = "Errors before losing (0: none; needs a solution)", help = "So many wrong entries lose the puzzle (0: never; needs a solution)." },
    { id = "show_errors", type = "bool", default = true, group = "rules", label = "Wrong entries flash (needs a solution)", help = "A wrong entry flashes (needs a solution)." },
    { id = "cell_size", type = "number", min = 8, group = "place", label = "Cell size", help = "A cell's size." },
    { id = "gap", type = "number", default = 4, min = 0, group = "place", label = "Gap", help = "The space between cells." },
}, RULE_OPTIONS)

local function logic_expand(o)
    o = generated(o)
    local rs = RULES[o.rules] or RULES.custom
    local b = read_board(o, rs)
    local a = R.area
    local rows, cols = b.rows, b.cols
    local gap = o.gap or 4
    local clues_side = rs.clues or (o.rules == "magnets" and "totals") or nil
    local cs = o.cell_size or math.max(24, math.min(64, math.floor((a.h - 200) / math.max(rows, 1))))
    local margin = clues_side == "runs" and (o.clue_size or 80) or ((clues_side or rs.views) and (o.clue_size or 32) or 0)
    local tw, th = cols * (cs + gap) - gap, rows * (cs + gap) - gap
    local x0 = o.x or math.floor((a.w - tw) / 2 + margin / 2)
    local y0 = o.y or math.floor((a.h - th) / 2 + margin / 2) + 10
    local function box(r, c) return x0 + (c - 1) * (cs + gap), y0 + (r - 1) * (cs + gap) end
    local m = { parts = {}, layout = {}, logic_board = b }
    b.x0, b.y0, b.cs, b.gap = x0, y0, cs, gap

    -- (The grid, or the maker's structure whose places are cells.)
    if type(o.structure) == "table" then
        local st = {}
        for k, v in pairs(o.structure) do st[k] = v end
        st.prefix = st.prefix or "cell"
        st.id = st.id or "board"
        m.structures = { st }
    else
        m.structures = { { kind = "grid", id = "board", rows = rows, cols = cols, cell_size = cs, gap = gap, x = x0, y = y0,
            shape = o.shape ~= "square" and o.shape or nil, rings = o.rings, sectors = o.sectors, mask = b.mask } }
    end

    -- (How cells are filled.)
    local input = o.input ~= "auto" and o.input or rs.input
    local marks = o.marks ~= "auto" and o.marks or rs.marks or (rs.numbers and "pencil") or "none"
    local symbols = symbols_of(o, rs.chain and rows * cols or b.size)
    local cell_looks = { by_given = { [1] = { color = "slate", text_color = "cream" } } }
    local cell_layout = { looks = cell_looks }
    if rs.numbers or input == "cycle" or input == "type" then cell_layout.show = "value" end
    cell_looks.by_noted = { [1] = { size = 11, text_color = "sky" } }
    local take = { take = "fill", parts = "cell:* & !group:given", mode = input, values = symbols, marks = marks,
        neighbors = o.neighbors, on_mine = o.on_mine, first_safe = o.first_safe }
    if rs.chain then take.max = rows * cols end
    if (input == "type" or input == "cycle") and not rs.chain then
        local biggest = 0
        for _, s in ipairs(symbols) do if tonumber(s) and tonumber(s) > biggest then biggest = tonumber(s) end end
        if biggest > 9 then take.max = biggest end
    end
    if input == "toggle" then
        take.values = { 0, 1 }
        cell_looks.by_value = { [1] = { color = "ink" }, x = { label = "x", text_color = "stone" } }
    elseif input == "paint" then
        take.parts = "cell:*"
        take.values = nil
        cell_looks.by_value = {}
        local letters = {}
        for _, vals in pairs(b.start) do
            if vals["end"] then letters[#letters + 1] = tostring(vals.value) end
        end
        table.sort(letters)
        local seen = {}
        b.brushes = {}
        for i, l in ipairs(letters) do
            if not seen[l] then
                seen[l] = true
                local color = (type(o.colors) == "table" and (o.colors[l] or o.colors[#b.brushes + 1])) or SYMBOL_COLORS[(#b.brushes % #SYMBOL_COLORS) + 1]
                b.brushes[#b.brushes + 1] = l
                cell_looks.by_value[l] = { color = color }
            end
        end
        cell_looks.by_given = nil
    elseif input == "rect" then
        take.parts = "cell:*"
        take.name = "region"
        cell_looks.by_region = {}
        for i = 1, 60 do cell_looks.by_region[i] = { color = REGION_COLORS[(i - 1) % #REGION_COLORS + 1] } end
    elseif input == "reveal" then
        take.parts = "cell:*"
        cell_layout.color = "stone"
        cell_looks.by_open = { [1] = { color = "paper", text_color = "ink" } }
        cell_looks.by_flag = { [1] = { color = "brick" } }
    elseif input == "domino" then
        take.values = nil
        cell_layout.show = "value"
        cell_looks.by_value = { ["+"] = { color = "red" }, ["-"] = { color = "blue" } }
    elseif input == "bridges" then
        take.parts = "bridge:*"
        take.mode = "cycle"
        take.blank = false
        take.values = {}
        for i = 0, o.max_bridges or 2 do take.values[#take.values + 1] = i end
        cell_looks.by_island = { [1] = { color = "sand", text_color = "ink" } }
        cell_looks.by_given = nil
    end
    m.layout["cell:*"] = cell_layout
    for id in pairs(b.givens) do
        if b.givens[id] == true and input ~= "rect" then m.layout[id] = { groups = { "given" } } end
    end
    m.takes = { take }
    b.take = take

    -- (Clues round the grid.)
    local function text_part(id, x, y, w, h, label)
        m.parts[#m.parts + 1] = { id = id, x = x, y = y, w = w, h = h, label = label, look_kind = "text_face", text_color = R.theme.scene_text, size = R.theme.text_small + 1 }
    end
    if clues_side == "runs" or clues_side == "totals" then
        local mw = clues_side == "runs" and (o.clue_size or 80) or (o.clue_size or 32)
        for r = 1, rows do
            local x, y = box(r, 1)
            local rc = b.row_clues
            if o.rules == "magnets" then rc = o.plus_rows end
            if type(rc) == "table" and rc[r] ~= nil then text_part("clue:row:" .. r, x0 - gap - mw, y, mw, cs, clue_text(rc[r])) end
            if o.rules == "magnets" and type(o.minus_rows) == "table" and o.minus_rows[r] ~= nil then
                text_part("clue:minus_row:" .. r, x0 + tw + gap, y, mw, cs, clue_text(o.minus_rows[r]))
            end
        end
        for c = 1, cols do
            local x = box(1, c)
            local cc = b.col_clues
            if o.rules == "magnets" then cc = o.plus_cols end
            if type(cc) == "table" and cc[c] ~= nil then text_part("clue:col:" .. c, x, y0 - gap - mw, cs, mw, clue_text(cc[c])) end
            if o.rules == "magnets" and type(o.minus_cols) == "table" and o.minus_cols[c] ~= nil then
                text_part("clue:minus_col:" .. c, x, y0 + th + gap, cs, mw, clue_text(o.minus_cols[c]))
            end
        end
    end
    if rs.views then
        local mw = o.clue_size or 32
        for c = 1, cols do
            local x = box(1, c)
            if type(o.top) == "table" and token(o.top[c]) then text_part("view:top:" .. c, x, y0 - gap - mw, cs, mw, tostring(o.top[c])) end
            if type(o.bottom) == "table" and token(o.bottom[c]) then text_part("view:bottom:" .. c, x, y0 + th + gap, cs, mw, tostring(o.bottom[c])) end
        end
        for r = 1, rows do
            local _, y = box(r, 1)
            if type(o.left) == "table" and token(o.left[r]) then text_part("view:left:" .. r, x0 - gap - mw, y, mw, cs, tostring(o.left[r])) end
            if type(o.right) == "table" and token(o.right[r]) then text_part("view:right:" .. r, x0 + tw + gap, y, mw, cs, tostring(o.right[r])) end
        end
    end

    -- (Bridges: one part a pair of islands that see each other along a row, a column or, with `diagonal`, a diagonal,
    -- with no island between.)
    if input == "bridges" then
        local dirs = { { 0, 1 }, { 1, 0 } }
        if o.diagonal then dirs[3], dirs[4] = { 1, 1 }, { 1, -1 } end
        local size = math.max(12, math.floor(cs * 0.45))
        for r = 1, rows do
            for c = 1, cols do
                local here = cell_id("cell", r, c)
                if b.start[here] and b.start[here].island then
                    for _, d in ipairs(dirs) do
                        local r2, c2 = r + d[1], c + d[2]
                        while r2 >= 1 and c2 >= 1 and r2 <= rows and c2 <= cols do
                            local there = cell_id("cell", r2, c2)
                            if b.start[there] and b.start[there].island then
                                local id = "bridge:" .. r .. ":" .. c .. ":" .. r2 .. ":" .. c2
                                local ax, ay = box(r, c)
                                local bx, by = box(r2, c2)
                                local mx, my = (ax + bx) / 2 + cs / 2, (ay + by) / 2 + cs / 2
                                m.parts[#m.parts + 1] = { id = id, x = math.floor(mx - size / 2), y = math.floor(my - size / 2), w = size, h = size,
                                    color = "night", looks = { by_value = { [0] = { label = "" }, [1] = { label = "1", color = "brass" },
                                        [2] = { label = "2", color = "gold" }, [3] = { label = "3", color = "gold" } } } }
                                b.start[id] = { a = here, b = there, value = 0 }
                                break
                            end
                            r2, c2 = r2 + d[1], c2 + d[2]
                        end
                    end
                end
            end
        end
    end

    -- (Keys on screen for typed numbers, the notes key, and brushes for painting.)
    local kx = x0 + tw + gap + (rs.views and (o.clue_size or 32) + gap or 0) + 24
    if input == "type" and o.keypad ~= false then
        local keys = {}
        if take.max and take.max > 9 then
            for i = 1, 9 do keys[#keys + 1] = i end
            keys[#keys + 1] = 0
        else
            for _, s in ipairs(symbols) do keys[#keys + 1] = s end
        end
        local ks = 40
        for i, k in ipairs(keys) do
            local col, row = (i - 1) % 3, math.floor((i - 1) / 3)
            m.parts[#m.parts + 1] = { id = "digit:" .. tostring(k), x = kx + col * (ks + 4), y = y0 + row * (ks + 4), w = ks, h = ks,
                label = tostring(k), look_kind = "button_face", takes = { "press" } }
        end
        local after = math.floor((#keys - 1) / 3) + 1
        m.parts[#m.parts + 1] = { id = "digit:clear", x = kx, y = y0 + after * (ks + 4), w = 3 * ks + 8, h = 32, label = text("logic_clear"),
            look_kind = "button_face", takes = { "press" } }
        if marks == "pencil" then
            m.parts[#m.parts + 1] = { id = "pencil", x = kx, y = y0 + after * (ks + 4) + 40, w = 3 * ks + 8, h = 32, label = text("logic_notes"),
                look_kind = "button_face", press = "sticky", looks = { pressed = { color = R.theme.selected, edge_color = R.theme.accent } }, inert = true }
        end
    end
    if input == "paint" then
        for i, l in ipairs(b.brushes or {}) do
            m.parts[#m.parts + 1] = { id = "brush:" .. l, x = kx, y = y0 + (i - 1) * 44, w = 40, h = 40, label = l,
                color = cell_looks.by_value[l].color, takes = { "press" } }
        end
    end

    -- (The rules.)
    local goals
    if o.judge == "solution" and b.has_solution then
        local want = {}
        for id, s in pairs(b.solution) do
            if not b.givens[id] then
                if input == "toggle" then want[id] = (s and s ~= 0) and 1 or 0 else want[id] = s or nil end
            end
        end
        goals = {}
        for id, v in pairs(want) do
            goals[#goals + 1] = { kind = "values", parts = { [id] = v } }
        end
        if #goals == 0 then goals = rs.goals(o, b) end
    else
        goals = rs.goals(o, b)
    end
    local lose
    if (o.error_limit or 0) > 0 then lose = { errors = o.error_limit } end
    rules_into(m, o, goals, lose)
    return m
end

local function logic_enter(p)
    local b = p.def.logic_board
    if not b then return end
    local L = LS(p)
    L.board = b
    for id, vals in pairs(b.start) do K.init(p, id, vals) end
    -- (Mines placed at random, the kit's random numbers, when none are given.)
    if (b.mine_count or 0) > 0 then
        local any = false
        for _, vals in pairs(b.start) do if vals.mine then any = true end end
        if not any then
            local list = cells_of(p, {})
            K.shuffle(list)
            for i = 1, math.min(b.mine_count, #list) do K.init(p, list[i], { mine = 1 }) end
        end
    end
    -- (Cells a generated board shows open at first.)
    for _, id in ipairs(b.shown or {}) do
        local n = mines_round(p, id, b.take)
        K.init(p, id, { open = 1, around = n, label = n > 0 and tostring(n) or "" })
        L.opened = true
    end
    -- (Entries against the solution: a wrong one counts an error and flashes.)
    if b.has_solution then
        local toggle = b.take.mode == "toggle"
        K.on(p, "changed", function(pp, event, id, data)
            if data.name ~= "value" or b.solution[id] == nil or b.givens[id] then return end
            local v = data.to
            if blank(v) or same(v, b.take.mark) then return end
            local want = b.solution[id]
            local bad
            if toggle then bad = same(v, 1) and (want == false or want == 0) else bad = not same(v, want) end
            if bad then
                K.error(pp)
                if p.def.show_errors ~= false then R.part_state(pp, id).wrong_until = pp.clock + 600 end
            end
        end)
    end
    K.on(p, "press", function(pp, event, id)
        local key = tostring(id or ""):match("^digit:(.+)$")
        if key then
            local LL = LS(pp)
            if key == "clear" then K.logic_type_into(pp, LL.focus, b.take, "\b")
            else K.logic_type_into(pp, LL.focus, b.take, key) end
            return
        end
        local brush = tostring(id or ""):match("^brush:(.+)$")
        if brush then LS(pp).brush = tonumber(brush) or brush end
    end)
end

-- Bridges drawn as lines between their islands (two for a double bridge), under the parts.
local function logic_draw(p, by_id)
    local b = LS(p).board
    if not (b and b.take and b.take.parts == "bridge:*") then return end
    for id, part in pairs(by_id) do
        if id:match("^bridge:") then
            local n = tonumber(K.get(p, id)) or 0
            local A, B = by_id[K.get(p, id, "a") or ""], by_id[K.get(p, id, "b") or ""]
            if n > 0 and A and B then
                local ax, ay = A.x + A.w / 2, A.y + A.h / 2
                local bx, by = B.x + B.w / 2, B.y + B.h / 2
                local dx, dy = bx - ax, by - ay
                local len = math.sqrt(dx * dx + dy * dy)
                local nx, ny = -dy / len * 4, dx / len * 4
                if n == 1 then
                    neo.draw.line(ax, ay, bx, by, "cream", 3)
                else
                    neo.draw.line(ax + nx, ay + ny, bx + nx, by + ny, "cream", 3)
                    neo.draw.line(ax - nx, ay - ny, bx - nx, by - ny, "cream", 3)
                end
            end
        end
    end
end

-- A filling of the board found from its own goals, for a board that gives no solution: every cell not given takes
-- one of the values its fill take offers (toggled: filled or not), and the goals of the kinds distinct, sums, counts
-- and apart are kept as the cells are filled, the cell with the fewest values left first; the first full filling is
-- given (cell id to value); runs (a nonogram's clues) are kept too, each line still able to end as its clue says.
-- Nil where a goal is of another kind or reads something but values, where none exists, or past so many tries.
local BOARD_GOALS = { distinct = true, sums = true, counts = true, apart = true, runs = true }
local BOARD_TRIES = 400000
local FOUND = setmetatable({}, { __mode = "k" })
local function board_solution(p, b)
    local goals = p.make and p.make.goals
    if type(goals) ~= "table" then return nil end
    if goals.kind then goals = { goals } end
    local toggled = b.take.mode == "toggle"
    local domain = toggled and { 1, 0 } or b.take.values
    if type(domain) ~= "table" or #domain == 0 then return nil end
    local at, value, vars = {}, {}, {}
    for r = 1, b.rows do
        for c = 1, b.cols do
            local id = cell_id("cell", r, c)
            if b.givens[id] ~= "hole" then
                at[id] = { r, c }
                if b.givens[id] then value[id] = K.get(p, id, "value") else vars[#vars + 1] = id end
            end
        end
    end
    local function key(v) return v ~= nil and tostring(v) or nil end
    local function empty(v) return v == nil or v == 0 or v == "" or v == "0" end
    local lo, hi = math.huge, -math.huge
    for _, v in ipairs(domain) do
        local n = tonumber(v)
        if n then lo, hi = math.min(lo, n), math.max(hi, n) end
    end
    local cons, by_cell = {}, {}
    local function add(con)
        cons[#cons + 1] = con
        for _, id in ipairs(con.ids) do
            by_cell[id] = by_cell[id] or {}
            table.insert(by_cell[id], con)
        end
    end
    local all = {}
    for id in pairs(at) do all[#all + 1] = id end
    for _, g in ipairs(goals) do
        if type(g) ~= "table" or not BOARD_GOALS[g.kind] then return nil end
        if g.name ~= nil and g.name ~= "value" then return nil end
        local of
        if g.kind == "counts" or g.kind == "apart" then
            if type(g.of) ~= "table" or g.of.value == nil or g.of.state ~= nil or g.of.kind ~= nil then return nil end
            of = key(g.of.value)
        end
        if g.kind == "apart" then
            add({ kind = "apart", ids = all, of = of, moves = g.moves or "king" })
        elseif g.kind == "runs" then
            if g.of ~= nil and (type(g.of) ~= "table" or g.of.value == nil or g.of.state ~= nil) then return nil end
            local filled = key(g.of and g.of.value or 1)
            local function line(ids, clue)
                if clue == nil or clue == false then return end
                local want = {}
                for _, x in ipairs(numbers(clue) or {}) do if x > 0 then want[#want + 1] = x end end
                add({ kind = "runs", ids = ids, want = want, of = filled })
            end
            for r = 1, b.rows do
                local ids = {}
                for c = 1, b.cols do ids[#ids + 1] = cell_id("cell", r, c) end
                line(ids, type(g.rows) == "table" and g.rows[r] or nil)
            end
            for c = 1, b.cols do
                local ids = {}
                for r = 1, b.rows do ids[#ids + 1] = cell_id("cell", r, c) end
                line(ids, type(g.cols) == "table" and g.cols[c] or nil)
            end
        else
            for _, grp in ipairs(K.goal_groups(p, g)) do
                if g.kind == "distinct" or grp.want ~= nil then
                    add({ kind = g.kind, ids = grp.ids, want = tonumber(grp.want) or grp.want, of = of, filled = g.filled ~= false })
                end
            end
        end
    end
    local function reach(moves, a, c2)
        local dr, dc = math.abs(a[1] - c2[1]), math.abs(a[2] - c2[2])
        if moves == "side" then return dr + dc == 1 end
        if moves == "king" then return math.max(dr, dc) == 1 end
        if moves == "rook" then return dr == 0 or dc == 0 end
        if moves == "bishop" then return dr == dc end
        if moves == "queen" then return dr == 0 or dc == 0 or dr == dc end
        if moves == "knight" then return (dr == 1 and dc == 2) or (dr == 2 and dc == 1) end
        return false
    end
    local set = {}
    local function holds(con, id)
        if con.kind == "distinct" then
            local seen = {}
            for _, x in ipairs(con.ids) do
                local v = value[x]
                if v ~= nil and not empty(v) then
                    if seen[key(v)] then return false end
                    seen[key(v)] = true
                end
            end
            return true
        elseif con.kind == "sums" then
            local sum, left = 0, 0
            for _, x in ipairs(con.ids) do
                if value[x] == nil then left = left + 1 else sum = sum + (tonumber(value[x]) or 0) end
            end
            if left == 0 then return math.abs(sum - con.want) < 1e-9 end
            return sum + left * math.min(lo, 0) <= con.want + 1e-9 and sum + left * math.max(hi, 0) >= con.want - 1e-9
        elseif con.kind == "counts" then
            local n, left = 0, 0
            for _, x in ipairs(con.ids) do
                if value[x] == nil then left = left + 1 elseif key(value[x]) == con.of then n = n + 1 end
            end
            return n <= con.want and n + left >= con.want
        elseif con.kind == "runs" then
            -- (Whether the line, its open cells filled or left either way, can still read the clue.)
            local ids, want, n = con.ids, con.want, #con.ids
            local memo = {}
            local function full(i) local v = value[ids[i]] return v ~= nil and key(v) == con.of end
            local function bare(i) local v = value[ids[i]] return v ~= nil and key(v) ~= con.of end
            local function can(i, j)
                local mk = i * 64 + j
                if memo[mk] ~= nil then return memo[mk] end
                local ok = false
                if i > n then
                    ok = j > #want
                elseif j > #want then
                    ok = true
                    for k = i, n do if full(k) then ok = false break end end
                else
                    if not full(i) and can(i + 1, j) then ok = true end
                    if not ok then
                        local len = want[j]
                        if i + len - 1 <= n then
                            local fits = true
                            for k = i, i + len - 1 do if bare(k) then fits = false break end end
                            if fits and (i + len > n or not full(i + len)) and can(i + len + 1, j + 1) then ok = true end
                        end
                    end
                end
                memo[mk] = ok
                return ok
            end
            return can(1, 1)
        elseif con.kind == "apart" then
            if key(value[id]) ~= con.of then return true end
            for _, x in ipairs(con.ids) do
                if x ~= id and key(value[x]) == con.of and reach(con.moves, at[id], at[x]) then return false end
            end
            return true
        end
        return true
    end
    local function fits(id)
        for _, con in ipairs(by_cell[id] or {}) do
            if not holds(con, id) then return false end
        end
        return true
    end
    for id in pairs(value) do if not fits(id) then return nil end end
    local tries = 0
    local function choices(id)
        local out = {}
        for _, v in ipairs(domain) do
            value[id] = v
            tries = tries + 1
            if fits(id) then out[#out + 1] = v end
        end
        value[id] = nil
        return out
    end
    local function search(left)
        if left == 0 then return true end
        if tries > BOARD_TRIES then return false end
        local best, best_list
        for _, id in ipairs(vars) do
            if not set[id] then
                local list = choices(id)
                if #list == 0 then return false end
                if not best or #list < #best_list then best, best_list = id, list end
                if #list == 1 then break end
            end
        end
        set[best] = true
        for _, v in ipairs(best_list) do
            value[best] = v
            if search(left - 1) then return true end
        end
        value[best], set[best] = nil, nil
        return false
    end
    if not search(#vars) then return nil end
    local out = {}
    for _, id in ipairs(vars) do out[id] = value[id] end
    return out
end

-- The answer, for the solver: each cell not given that differs from the board's solution (else a filling found from
-- its goals, board_solution) set, by a click on the cell and its digit (typed numbers: the key on the screen, else
-- typed) or by a click (cells toggled filled), then Try where there is one. Other ways of filling, or no solution
-- found: none (the solver searches).
local function logic_answer(p)
    local b = p.def.logic_board
    if not (b and b.take) then return nil end
    local mode = b.take.mode
    if mode ~= "type" and mode ~= "toggle" then return nil end
    local solution = b.has_solution and b.solution or nil
    if not solution then
        if FOUND[b] == nil then FOUND[b] = board_solution(p, b) or false end
        solution = FOUND[b] or nil
        if not solution then return nil end
    end
    local ids = {}
    for id in pairs(solution) do ids[#ids + 1] = id end
    table.sort(ids)
    local out = {}
    for _, id in ipairs(ids) do
        if not b.givens[id] then
            local want, have = solution[id], K.get(p, id, "value")
            if mode == "toggle" then
                local filled = want ~= false and want ~= nil and want ~= 0 and want ~= "0"
                if filled ~= (tostring(have) == "1") then out[#out + 1] = "click puzzle:" .. id end
            elseif want ~= false and want ~= nil and tostring(have) ~= tostring(want) then
                out[#out + 1] = "click puzzle:" .. id
                if K.solve_target("digit:" .. tostring(want)) then out[#out + 1] = "click puzzle:digit:" .. tostring(want)
                else out[#out + 1] = "type " .. tostring(want) end
            end
        end
    end
    return K.solve_try(out)
end

K.preset("logic", {
    solve = function(p) return logic_answer(p) end,
    about = "A grid or graph filled under a rule set chosen from a list: sudoku, nonogram, number chain, bridges, queens, rectangles, magnets, counts, light-up, lines of sight, row and column clues, number link, minesweeper and pattern hints. Boards fixed or generated.",
    player = "Fills in the grid until every rule holds.",
    examples = { "a number grid where no row repeats", "a picture drawn from row and column counts", "islands joined by bridges", "mines found from the counts beside them" },
    start = { title = "Nonogram", rules = "nonogram", solution = { ".#.#.", "#####", "#####", ".###.", "..#.." }, cell_size = 44 },
    schema = LOGIC_SCHEMA,
    expand = logic_expand,
    enter = logic_enter,
    reset = function(p)
        local L = LS(p)
        L.anchor, L.focus, L.spell = nil, nil, nil
        L.opened = (L.board and #(L.board.shown or {}) > 0) or nil
    end,
    draw_extra = logic_draw,
})

-- Whether the kept alphabet in variable `var` reads a text: each letter it knows put in, the rest as `unknown`.
function K.cipher_read(var, s, unknown)
    local known = {}
    for a, b in tostring(S.vars[var] or ""):gmatch("(%S)=(%S)") do known[a] = b end
    return (tostring(s):gsub("%S", function(ch) return known[ch:upper()] or known[ch] or (unknown or "_") end))
end

-- ── word_search ─────────────────────────────────────────────────────────────
local WORD_SCHEMA = with_options({
    { id = "grid", type = "grid", by_level = true, group = "board", label = "Letters (rows)", help = "The letters, as text rows." },
    { id = "words", type = "list", by_level = true, group = "board", label = "Words to find", help = "The words to find." },
    { id = "rounds", type = "list", by_level = true, group = "board", label = "Rounds (each a grid and words)", help = "Rounds in turn, each { grid, words }." },
    { id = "need", type = "int", default = 0, min = 0, group = "board", label = "Words to find a round (0: all)", help = "How many words end a round (0: all)." },
    { id = "along", type = "choice", default = "line", choices = { "line", "path" }, group = "board", label = "Words run along", help = "line: from the first letter to the last in a straight line; path: letter by letter, each touching the last." },
    { id = "dirs", type = "choice", default = "8", choices = { "8", "4", "forward" }, group = "board", label = "Ways a word runs", help = "The ways a word may run: all 8, the 4 sides, or forward only (right, down, and down to the right)." },
    { id = "either_end", type = "bool", default = true, group = "board", label = "Chosen from either end", help = "A word may be chosen from its last letter to its first too." },
    { id = "wrong_on_miss", type = "bool", default = false, group = "rules", label = "A choice that is no word is a wrong try", help = "A choice that is no word counts as a wrong try." },
    { id = "show_list", type = "bool", default = true, group = "board", label = "The words listed", help = "The words to find are listed beside the grid." },
    { id = "cell_size", type = "number", min = 8, default = 44, group = "place", label = "Letter size", help = "A letter's size." },
    { id = "gap", type = "number", default = 2, min = 0, group = "place", label = "Gap", help = "The space between letters." },
}, RULE_OPTIONS)

local function rounds_of(o)
    local list = {}
    if type(o.rounds) == "table" and #o.rounds > 0 then
        for _, r in ipairs(o.rounds) do list[#list + 1] = { grid = board_rows(r.grid or r[1]) or {}, words = r.words or r[2] or {} } end
    else
        list[1] = { grid = board_rows(o.grid) or {}, words = o.words or {} }
    end
    return list
end

local function upper_words(list)
    local out = {}
    for i, w in ipairs(list) do out[i] = tostring(w):upper():gsub("%s", "") end
    return out
end

-- The answer, for the solver: in each round from the one going on, each word not yet found (as many as end the
-- round) looked for in the round's letters, the ways the spell take lets a word run (along a line in the ways `dirs`
-- allows, either end first where that counts; along a path, letter by letter, each touching the last), and chosen:
-- its first letter and its last clicked (a line), or each letter in turn (a path).
local LINE_DIRS = {
    ["8"] = { { 0, 1 }, { 1, 0 }, { 1, 1 }, { 1, -1 }, { 0, -1 }, { -1, 0 }, { -1, -1 }, { -1, 1 } },
    ["4"] = { { 0, 1 }, { 1, 0 }, { 0, -1 }, { -1, 0 } },
    forward = { { 0, 1 }, { 1, 0 }, { 1, 1 } },
}
local function word_cells(grid, word, along, dirs, either)
    local function at(r, c) local row = grid[r] return row and row[c] and tostring(row[c]):upper() or nil end
    local tries = { word }
    if either and #word > 1 then tries[2] = word:reverse() end
    for _, w in ipairs(tries) do
        for r = 1, #grid do
            for c = 1, #(grid[r] or {}) do
                if at(r, c) == w:sub(1, 1) then
                    if along == "path" then
                        local path, used = { { r, c } }, { [r .. ":" .. c] = true }
                        local function walk(k)
                            if k > #w then return true end
                            local pr, pc = path[#path][1], path[#path][2]
                            for dr = -1, 1 do
                                for dc = -1, 1 do
                                    local nr, nc = pr + dr, pc + dc
                                    if (dr ~= 0 or dc ~= 0) and not used[nr .. ":" .. nc] and at(nr, nc) == w:sub(k, k) then
                                        path[#path + 1], used[nr .. ":" .. nc] = { nr, nc }, true
                                        if walk(k + 1) then return true end
                                        path[#path], used[nr .. ":" .. nc] = nil, nil
                                    end
                                end
                            end
                            return false
                        end
                        if walk(2) then return path end
                    else
                        for _, d in ipairs(LINE_DIRS[dirs or "8"] or LINE_DIRS["8"]) do
                            local ok = true
                            for k = 2, #w do
                                if at(r + d[1] * (k - 1), c + d[2] * (k - 1)) ~= w:sub(k, k) then ok = false break end
                            end
                            if ok then return { { r, c }, { r + d[1] * (#w - 1), c + d[2] * (#w - 1) } } end
                        end
                    end
                end
            end
        end
    end
    return nil
end

local function word_answer(p)
    local w = p.def.word_rounds
    local L = LS(p)
    if not (w and L.round) then return nil end
    local take
    for _, t in ipairs(p.make and p.make.takes or {}) do if t.take == "spell" then take = t end end
    local along, dirs = take and take.along or "line", take and take.dirs or "8"
    local out = {}
    for n = L.round, #w.rounds do
        local r = w.rounds[n]
        local need = (w.need or 0) > 0 and math.min(w.need, #r.words) or #r.words
        local found = 0
        for i in pairs(n == L.round and L.found or {}) do found = found + (r.words[i] and 1 or 0) end
        for i, word in ipairs(r.words) do
            if found >= need then break end
            if not (n == L.round and L.found[i]) then
                local cells = word_cells(r.grid, word, along, dirs, w.either_end ~= false)
                if not cells then return nil end
                -- (A right click lets go of what was chosen before.)
                out[#out + 1] = "right puzzle:" .. cell_id("cell", cells[1][1], cells[1][2])
                for _, rc in ipairs(cells) do out[#out + 1] = "click puzzle:" .. cell_id("cell", rc[1], rc[2]) end
                found = found + 1
            end
        end
    end
    out[#out + 1] = "wait 200"
    return out
end

K.preset("word_search", {
    solve = function(p) return word_answer(p) end,
    about = "A grid of letters with words to find along lines, or along a path of touching letters; rounds.",
    player = "Clicks (or drags) from a word's first letter to its last.",
    examples = { "a word search in a newspaper", "names hidden in a carpet's pattern", "a path of letters spelling a word" },
    start = { title = "Word search", grid = { "CATS", "OXOX", "DOGX", "XXXX" }, words = { "cat", "dog", "cod" } },
    schema = WORD_SCHEMA,
    expand = function(o)
        local rounds = rounds_of(o)
        local rows, cols, most = 0, 0, 0
        for _, r in ipairs(rounds) do
            rows = math.max(rows, #r.grid)
            for _, row in ipairs(r.grid) do cols = math.max(cols, #row) end
            most = math.max(most, #r.words)
        end
        local a = R.area
        local cs, gap = o.cell_size or 44, o.gap or 2
        local tw, th = cols * (cs + gap) - gap, rows * (cs + gap) - gap
        local x0 = o.x or math.floor((a.w - tw - 180) / 2)
        local y0 = o.y or math.floor((a.h - th) / 2) + 10
        local m = { parts = {}, layout = {} }
        m.structures = { { kind = "grid", id = "board", rows = rows, cols = cols, cell_size = cs, gap = gap, x = x0, y = y0 } }
        m.layout["cell:*"] = { show = "value", size = 20, looks = { by_found = { [1] = { color = "sage" } } } }
        m.takes = { { take = "spell", parts = "cell:*", along = o.along, dirs = o.dirs } }
        if o.show_list ~= false then
            for i = 1, most do
                m.parts[#m.parts + 1] = { id = "word:" .. i, x = x0 + tw + 30, y = y0 + (i - 1) * 30, w = 150, h = 26, color = R.theme.raised,
                    text_color = R.theme.text, look_kind = "text_face", size = R.theme.text_reply,
                    looks = { by_found = { [1] = { color = R.theme.success, text_color = R.theme.accent_text } } } }
            end
        end
        local data = {}
        for i, r in ipairs(rounds) do data[i] = { grid = r.grid, words = upper_words(r.words) } end
        m.word_rounds = { rounds = data, need = o.need, either_end = o.either_end, wrong_on_miss = o.wrong_on_miss, rows = rows, cols = cols, most = most }
        rules_into(m, o, { { kind = "values", parts = { round = #rounds }, name = "done" } })
        return m
    end,
    enter = function(p)
        local w = p.def.word_rounds
        local L = LS(p)
        local function load(n, first)
            local set = first and function(id, vals) K.init(p, id, vals) end or function(id, vals)
                for k, v in pairs(vals) do K.set(p, id, k, v) end
            end
            local r = w.rounds[n]
            L.round, L.found = n, {}
            for row = 1, w.rows do
                for col = 1, w.cols do
                    local t = r.grid[row] and r.grid[row][col]
                    set(cell_id("cell", row, col), { value = t and tostring(t):upper() or "", found = 0 })
                end
            end
            for i = 1, w.most do set("word:" .. i, { label = r.words[i] or "", found = 0 }) end
        end
        L.load_round = load
        load(1, true)
        K.init(p, "round", { done = 0 })
        K.on(p, "spell", function(pp, event, id, data)
            local LL = LS(pp)
            local r = w.rounds[LL.round]
            local t = tostring(data.text or ""):upper()
            local back = t:reverse()
            for i, word in ipairs(r.words) do
                if not LL.found[i] and (word == t or (w.either_end ~= false and word == back)) then
                    LL.found[i] = true
                    LL.spell = nil
                    for _, c in ipairs(data.cells) do K.set(pp, c, "found", 1) end
                    K.set(pp, "word:" .. i, "found", 1)
                    local n = 0
                    for _ in pairs(LL.found) do n = n + 1 end
                    local need = (w.need or 0) > 0 and math.min(w.need, #r.words) or #r.words
                    if n >= need then
                        K.set(pp, "round", "done", LL.round)
                        if LL.round < #w.rounds then load(LL.round + 1) end
                    end
                    return
                end
            end
            if not data.partial and w.wrong_on_miss then K.wrong(pp) end
        end)
    end,
    reset = function(p)
        local L = LS(p)
        L.round, L.found, L.spell = 1, {}, nil
    end,
})

-- ── hangman ─────────────────────────────────────────────────────────────────
local HANGMAN_SCHEMA = with_options({
    { id = "words", type = "list", by_level = true, group = "board", label = "Words (one a round)", help = "The words to guess, one a round." },
    { id = "misses", type = "int", default = 6, min = 1, by_level = true, group = "rules", label = "Misses that lose", help = "So many misses lose the puzzle." },
    { id = "letters", type = "text", default = "ABCDEFGHIJKLMNOPQRSTUVWXYZ", group = "board", label = "Letters", help = "The letters offered as keys." },
    { id = "shown", type = "text", default = " -'", group = "board", label = "Characters shown at once", help = "Characters of the word shown from the start." },
    { id = "typing", type = "bool", default = true, group = "board", label = "Letters typed on the keyboard too", help = "Letters typed on the keyboard choose too." },
    { id = "figure", type = "list", group = "looks", label = "Figure pictures (one a miss)", help = "The figure's pictures, one shown for each miss." },
    { id = "sequences", type = "list", group = "rules", label = "Letter sequences with outcomes", help = "Letters chosen in an order, each with an outcome: { letters, outcome } (extra answers)." },
    { id = "per_row", type = "int", default = 13, min = 1, group = "place", label = "Letters a row", help = "How many letter keys stand in a row." },
    { id = "key_size", type = "number", default = 36, min = 8, group = "place", label = "Key size", help = "A letter key's size." },
}, RULE_OPTIONS)

-- The answer, for the solver: the letters of the word going on not yet shown, and of each word after it, picked in
-- turn (each word's letters once).
local function hangman_answer(p)
    local h = p.def.hangman
    local L = LS(p)
    if not (h and L.round) then return nil end
    local out = {}
    for n = L.round, #h.words do
        local word, seen = h.words[n], {}
        for i = 1, #word do
            local ch = word:sub(i, i)
            local shown = h.shown:find(ch, 1, true) ~= nil
            if not seen[ch] and not shown and not (n == L.round and K.get(p, "slot:" .. i, "value") ~= nil) then
                seen[ch] = true
                if not p.by_id or not p.by_id["letter:" .. ch] then return nil end
                out[#out + 1] = "click puzzle:letter:" .. ch
            end
        end
    end
    out[#out + 1] = "wait 200"
    return out
end

K.preset("hangman", {
    solve = function(p) return hangman_answer(p) end,
    about = "A hidden word guessed letter by letter, with misses allowed and a figure drawn as they grow; rounds.",
    player = "Picks letters until the word is shown.",
    examples = { "a word guessed letter by letter", "a password worked out by trying letters", "a gallows game on a chalkboard" },
    start = { title = "Guess the word", words = { "lantern" } },
    schema = HANGMAN_SCHEMA,
    expand = function(o)
        local words = upper_words(o.words or {})
        local longest = 0
        for _, w in ipairs(words) do longest = math.max(longest, #w) end
        local a = R.area
        local ks = o.key_size or 36
        local per = o.per_row or 13
        local x0 = o.x or math.floor((a.w - per * (ks + 4)) / 2)
        local y0 = o.y or 120
        local m = { parts = {}, layout = {} }
        local sw = 34
        local sx = math.floor((a.w - longest * (sw + 6)) / 2)
        for i = 1, longest do
            m.parts[#m.parts + 1] = { id = "slot:" .. i, x = sx + (i - 1) * (sw + 6), y = y0, w = sw, h = 40, label = "_", show = "value",
                look_kind = "text_face", size = 26, shown_when = { part = "slot:" .. i, name = "used", value = 1 } }
        end
        local letters = {}
        for ch in tostring(o.letters or ""):upper():gmatch("%S") do letters[#letters + 1] = ch end
        for i, ch in ipairs(letters) do
            local col, row = (i - 1) % per, math.floor((i - 1) / per)
            m.parts[#m.parts + 1] = { id = "letter:" .. ch, x = x0 + col * (ks + 4), y = y0 + 80 + row * (ks + 4), w = ks, h = ks, label = ch,
                look_kind = "button_face", takes = { "press" } }
        end
        local misses = o.misses or 6
        local fy = y0 + 80 + (math.floor((#letters - 1) / per) + 1) * (ks + 4) + 20
        for i = 1, misses do
            local pic = type(o.figure) == "table" and o.figure[i] or nil
            m.parts[#m.parts + 1] = { id = "figure:" .. i, x = math.floor(a.w / 2) - misses * 14 + (i - 1) * 28, y = fy, w = 24, h = 24,
                color = "brick", picture = pic, shown_when = { part = "misses", name = "count", min = i } }
        end
        m.parts[#m.parts + 1] = { id = "misses", x = 20, y = 56, w = 160, h = 24, show = "count", label = "0", look_kind = "text_face", size = R.theme.text_reply }
        m.hangman = { words = words, misses = misses, letters = letters, shown = o.shown or " -'", typing = o.typing ~= false }
        local answers = {}
        for _, a2 in ipairs(type(o.answers) == "table" and o.answers or {}) do answers[#answers + 1] = a2 end
        for i, s in ipairs(type(o.sequences) == "table" and o.sequences or {}) do
            local list = {}
            for ch in tostring(s.letters or s[1] or ""):upper():gmatch("%S") do list[#list + 1] = ch end
            answers[#answers + 1] = { id = s.id or ("sequence" .. i), goals = { kind = "sequence", list = list, match = "label", among = "letter:*",
                mode = "rolling" }, outcome = s.outcome or s[2] or "none" }
        end
        local opts = {}
        for k, v in pairs(o) do opts[k] = v end
        opts.answers = #answers > 0 and answers or nil
        rules_into(m, opts, { { kind = "values", parts = { word = #words }, name = "done" } }, { errors = misses })
        return m
    end,
    enter = function(p)
        local h = p.def.hangman
        local L = LS(p)
        local function load(n, first)
            local set = first and function(id, vals) K.init(p, id, vals) end or function(id, vals)
                for k, v in pairs(vals) do K.set(p, id, k, v) end
            end
            L.round = n
            local word = h.words[n] or ""
            for i = 1, 64 do
                if not p.state.parts["slot:" .. i] and i > #word then break end
                local ch = word:sub(i, i)
                local shown = ch ~= "" and h.shown:find(ch, 1, true) ~= nil
                set("slot:" .. i, { used = i <= #word and 1 or 0, value = shown and ch or nil })
            end
            for _, ch in ipairs(h.letters) do R.part_state(p, "letter:" .. ch).disabled = nil end
        end
        L.load_word = load
        load(1, true)
        K.init(p, "misses", { count = 0 })
        K.init(p, "word", { done = 0 })
        local function guess(pp, ch)
            local id = "letter:" .. ch
            local ps = R.part_state(pp, id)
            if ps.disabled then return end
            ps.disabled = true
            local LL = LS(pp)
            local word = h.words[LL.round] or ""
            local hit, left = false, 0
            for i = 1, #word do
                local c = word:sub(i, i)
                if c == ch then
                    hit = true
                    K.set(pp, "slot:" .. i, "value", c)
                end
                if K.get(pp, "slot:" .. i, "value") == nil then left = left + 1 end
            end
            if not hit then
                K.set(pp, "misses", "count", (tonumber(K.get(pp, "misses", "count")) or 0) + 1)
                K.error(pp)
            elseif left == 0 then
                K.set(pp, "word", "done", LL.round)
                if LL.round < #h.words then load(LL.round + 1) end
            end
        end
        K.on(p, "press", function(pp, event, id)
            local ch = tostring(id or ""):match("^letter:(.+)$")
            if ch then guess(pp, ch) end
        end)
        L.guess = guess
    end,
    tick = function(p)
        local h = p.def.hangman
        if not h.typing then return end
        local input = R.input or {}
        for ch in tostring(input.typed or ""):upper():gmatch("%S") do
            local id = "letter:" .. ch
            if p.by_id[id] and not R.part_state(p, id).disabled then K.emit(p, "press", id, { typed = true }) end
        end
    end,
    reset = function(p)
        local h = p.def.hangman
        local L = LS(p)
        L.round = 1
        for _, ch in ipairs(h.letters) do R.part_state(p, "letter:" .. ch).disabled = nil end
    end,
})

-- ── anagram ─────────────────────────────────────────────────────────────────
local ANAGRAM_SCHEMA = with_options({
    { id = "words", type = "list", by_level = true, group = "board", label = "Words wanted", help = "The words wanted, one a row." },
    { id = "start", type = "list", by_level = true, group = "board", label = "Letters as they begin (else shuffled)", help = "The letters as they begin, a word a row (none: shuffled, never solved as they start)." },
    { id = "across", type = "bool", default = true, group = "board", label = "Letters move between words", help = "Letters may move between words." },
    { id = "move", type = "choice", default = "swap", choices = { "swap", "insert" }, group = "board", label = "A letter put elsewhere", help = "swap: two letters change places; insert: the first is taken out and put in at the second's place." },
    { id = "accept", type = "list", group = "rules", label = "Other arrangements that solve (lists of words)", help = "Other arrangements that solve too (lists of words), each an extra answer." },
    { id = "tile_size", type = "number", default = 44, min = 8, group = "place", label = "Tile size", help = "A letter tile's size." },
}, RULE_OPTIONS)

K.preset("anagram", {
    about = "Letters swapped within words (or across them, or moved and inserted) until each word is right.",
    player = "Clicks two letters to swap them, until every word spells.",
    examples = { "a scrambled name put right", "letters of a sign rearranged", "two jumbled words unscrambled" },
    start = { title = "Anagram", words = { "tar", "ace" }, start = { "rat", "eac" } },
    schema = ANAGRAM_SCHEMA,
    expand = function(o)
        local words = upper_words(o.words or {})
        local a = R.area
        local ts = o.tile_size or 44
        local m = { parts = {}, layout = {} }
        local y0 = o.y or math.floor((a.h - #words * (ts + 16)) / 2)
        local want = {}
        for wi, w in ipairs(words) do
            local x0 = o.x or math.floor((a.w - #w * (ts + 4)) / 2)
            for i = 1, #w do
                local id = "tile:" .. wi .. ":" .. i
                m.parts[#m.parts + 1] = { id = id, x = x0 + (i - 1) * (ts + 4), y = y0 + (wi - 1) * (ts + 16), w = ts, h = ts, color = "wood",
                    show = "value", size = 22, takes = { "press" }, looks = { lit = { color = R.theme.mark, text_color = R.theme.ground } } }
                want[id] = w:sub(i, i)
            end
        end
        local answers = {}
        for _, a2 in ipairs(type(o.answers) == "table" and o.answers or {}) do answers[#answers + 1] = a2 end
        for i, list in ipairs(type(o.accept) == "table" and o.accept or {}) do
            local parts = {}
            for wi, w in ipairs(upper_words(list)) do
                for j = 1, #w do parts["tile:" .. wi .. ":" .. j] = w:sub(j, j) end
            end
            answers[#answers + 1] = { id = "accept" .. i, goals = { kind = "values", parts = parts }, outcome = "solve" }
        end
        local start
        if type(o.start) == "table" then start = upper_words(o.start) end
        m.anagram = { words = words, start = start, across = o.across ~= false, move = o.move or "swap" }
        local opts = {}
        for k, v in pairs(o) do opts[k] = v end
        opts.answers = #answers > 0 and answers or nil
        rules_into(m, opts, { { kind = "values", parts = want } })
        return m
    end,
    enter = function(p)
        local g = p.def.anagram
        local words = g.words
        local function arrangement()
            if g.start then return g.start end
            local out = {}
            for attempt = 1, 20 do
                out = {}
                if g.across then
                    local all = {}
                    for _, w in ipairs(words) do for ch in w:gmatch(".") do all[#all + 1] = ch end end
                    K.shuffle(all)
                    local k = 0
                    for wi, w in ipairs(words) do
                        local t = {}
                        for i = 1, #w do k = k + 1 t[i] = all[k] end
                        out[wi] = table.concat(t)
                    end
                else
                    for wi, w in ipairs(words) do
                        local t = {}
                        for ch in w:gmatch(".") do t[#t + 1] = ch end
                        K.shuffle(t)
                        out[wi] = table.concat(t)
                    end
                end
                local solved = true
                for wi, w in ipairs(words) do if out[wi] ~= w then solved = false end end
                if not solved then break end
            end
            return out
        end
        local start = arrangement()
        for wi, w in ipairs(words) do
            for i = 1, #w do K.init(p, "tile:" .. wi .. ":" .. i, { value = (start[wi] or ""):sub(i, i) }) end
        end
        K.on(p, "press", function(pp, event, id)
            local wi, i = tostring(id or ""):match("^tile:(%d+):(%d+)$")
            if not wi then return end
            local L = LS(pp)
            local was = L.picked
            if not was then
                L.picked = id
                pp.light(id)
                return
            end
            L.picked = nil
            pp.unlight(was)
            if was == id then return end
            local w1, i1 = was:match("^tile:(%d+):(%d+)$")
            if not g.across and w1 ~= wi then return end
            if g.move == "insert" and w1 == wi then
                local wn = tonumber(wi)
                local a, b = tonumber(i1), tonumber(i)
                local t = {}
                for j = 1, #words[wn] do t[j] = K.get(pp, "tile:" .. wn .. ":" .. j) end
                local ch = table.remove(t, a)
                table.insert(t, b, ch)
                for j = 1, #t do K.set(pp, "tile:" .. wn .. ":" .. j, "value", t[j]) end
            else
                local a, b = K.get(pp, was), K.get(pp, id)
                K.set(pp, was, "value", b)
                K.set(pp, id, "value", a)
            end
            K.emit(pp, "move", id, { from = was, to = id })
        end)
    end,
    reset = function(p)
        local L = LS(p)
        if L.picked then p.unlight(L.picked) end
        L.picked = nil
    end,
})

-- ── cipher ──────────────────────────────────────────────────────────────────
-- Historical rotor wirings (rotors I, II and III and reflector B of the Enigma machine), the defaults.
local ROTORS = { "EKMFLGDQVZNTOWYHXUSPAIBRCJ", "AJDKSIRUXBLHWTMCQGZNPYFVOE", "BDFHJLCPRTXVZNYEIWGAKMUSQO" }
local REFLECTOR = "YRUHQSLDPXNGOKMIEBFZCWVJAT"

local function letters_of(s)
    local out = {}
    for ch in tostring(s or ""):gmatch(".") do out[#out + 1] = ch end
    return out
end

local function index_of(list)
    local at = {}
    for i, ch in ipairs(list) do at[ch] = i - 1 end
    return at
end

-- A text through rotors (each a wiring of the alphabet, right to left, then the reflector and back), the rightmost
-- rotor stepping before each letter and carrying on at its notch (default: as it passes its last letter).
local function rotor_run(s, alphabet, wirings, reflector, positions, stepping, notches)
    local n = #alphabet
    local at = index_of(alphabet)
    local fw, bw = {}, {}
    for i, w in ipairs(wirings) do
        fw[i], bw[i] = {}, {}
        local list = letters_of(w)
        for k = 1, n do
            local to = at[list[k]] or (k - 1)
            fw[i][k - 1] = to
            bw[i][to] = k - 1
        end
    end
    local refl = {}
    local rl = letters_of(reflector)
    for k = 1, n do refl[k - 1] = at[rl[k]] or (k - 1) end
    local pos = {}
    for i = 1, #wirings do pos[i] = positions[i] or 0 end
    local out = {}
    for ch in tostring(s):upper():gmatch(".") do
        local x = at[ch]
        if x == nil then
            out[#out + 1] = ch
        else
            if stepping ~= false then
                local i = #wirings
                while i >= 1 do
                    local notch = notches and notches[i] and at[notches[i]] or (n - 1)
                    local turn = pos[i] == notch
                    pos[i] = (pos[i] + 1) % n
                    if not turn then break end
                    i = i - 1
                end
            end
            for i = #wirings, 1, -1 do x = (fw[i][(x + pos[i]) % n] - pos[i]) % n end
            x = refl[x]
            for i = 1, #wirings do x = (bw[i][(x + pos[i]) % n] - pos[i]) % n end
            out[#out + 1] = alphabet[x + 1]
        end
    end
    return table.concat(out)
end

-- A text through turning discs: the k-th letter shifted back by disc ((k - 1) mod discs) + 1's setting.
local function disc_run(s, alphabet, shifts, dir)
    local n = #alphabet
    local at = index_of(alphabet)
    local out, k = {}, 0
    for ch in tostring(s):upper():gmatch(".") do
        local x = at[ch]
        if x == nil then out[#out + 1] = ch else
            k = k + 1
            local sh = shifts[((k - 1) % math.max(1, #shifts)) + 1] or 0
            out[#out + 1] = alphabet[((x + dir * sh) % n) + 1]
        end
    end
    return table.concat(out)
end

local function table_of(spec, alphabet)
    local map = {}
    if type(spec) == "table" then
        if spec.from and spec.to then
            local f, t = letters_of(tostring(spec.from):upper()), letters_of(tostring(spec.to):upper())
            for i, ch in ipairs(f) do map[ch] = t[i] end
        else
            for k, v in pairs(spec) do
                if type(k) == "string" then map[k:upper()] = tostring(v):upper() end
            end
            for _, pair in ipairs(spec) do
                local a2, b2 = tostring(pair):match("(%S)%s*=%s*(%S)")
                if a2 then map[a2:upper()] = b2:upper() end
            end
        end
    elseif type(spec) == "string" then
        for a2, b2 in spec:gmatch("(%S)%s*=%s*(%S)") do map[a2:upper()] = b2:upper() end
    end
    return map
end

local CIPHER_SCHEMA = with_options({
    { id = "mode", type = "choice", default = "table", choices = { "table", "rotors", "discs", "cryptogram" }, group = "cipher", label = "Kind", help = "table: keys looked up in a table; rotors: a rotor machine; discs: discs that shift letters; cryptogram: an alphabet of glyphs filled in." },
    { id = "alphabet", type = "text", default = "ABCDEFGHIJKLMNOPQRSTUVWXYZ", group = "cipher", label = "Alphabet", help = "The letters the cipher works on." },
    { id = "target", type = "text", by_level = true, group = "cipher", label = "The text wanted", help = "The text the output must read." },
    { id = "text", type = "text", by_level = true, group = "cipher", label = "The text in cipher (else made from the key)", help = "The text in cipher (none: made from the target with the key)." },
    { id = "key", type = "text", by_level = true, group = "cipher", label = "The settings that read it (rotors, discs)", help = "The settings that read the text right (rotors, discs)." },
    { id = "table", type = "list", group = "table", label = "Table (A=Q pairs, or from and to)", help = "The table: A=Q pairs, a map, or { from, to } alphabets." },
    { id = "rotors", type = "list", group = "rotors", label = "Rotor wirings", help = "Each rotor's wiring (default: the historical rotors I to III)." },
    { id = "reflector", type = "text", group = "rotors", label = "Reflector wiring", help = "The reflector's wiring (default: the historical reflector B)." },
    { id = "notches", type = "list", group = "rotors", label = "Notches (a letter a rotor)", help = "Where each rotor turns the next, a letter a rotor." },
    { id = "stepping", type = "bool", default = true, group = "rotors", label = "Rotors step", help = "The rotors step as letters go through." },
    { id = "positions", type = "text", group = "rotors", label = "Settings as they begin", help = "The rotors' settings as they begin." },
    { id = "typed", type = "bool", default = false, group = "rotors", label = "Letters typed through the machine (else the text is read)", help = "Letters typed go through the machine one by one (none: the text is read through it)." },
    { id = "discs", type = "int", default = 1, min = 1, group = "discs", label = "Discs", help = "How many discs." },
    { id = "given", type = "list", group = "cryptogram", label = "Letters known at first (Q=E pairs)", help = "Letters known at first, as Q=E pairs." },
    { id = "keep", type = "text", group = "cryptogram", label = "Kept in variable (the alphabet the player keeps)", help = "A game variable that keeps the alphabet found, so another cryptogram with the same keep begins with it." },
    { id = "glyphs", type = "list", group = "cryptogram", label = "A picture a cipher letter", help = "A picture for each cipher letter." },
    { id = "legend", type = "bool", default = false, group = "cryptogram", label = "The letters known listed", help = "The letters known so far are listed." },
    { id = "page_size", type = "int", default = 0, min = 0, group = "cryptogram", label = "Letters a page (0: all)", help = "So many glyphs a page, with page buttons (0: all on one)." },
    { id = "keys", type = "bool", default = true, group = "cipher", label = "Keys on screen", help = "Letter keys on the screen." },
    { id = "typing", type = "bool", default = true, group = "cipher", label = "Typed on the keyboard too", help = "Letters typed on the keyboard work too." },
    { id = "key_size", type = "number", default = 34, min = 8, group = "place", label = "Key size", help = "A key's size." },
}, RULE_OPTIONS)

local function keys_parts(m, alphabet, x0, y0, ks, per, extra)
    for i, ch in ipairs(alphabet) do
        local col, row = (i - 1) % per, math.floor((i - 1) / per)
        m.parts[#m.parts + 1] = { id = "key:" .. ch, x = x0 + col * (ks + 4), y = y0 + row * (ks + 4), w = ks, h = ks, label = ch,
            look_kind = "button_face", takes = { "press" } }
    end
    local rows = math.floor((#alphabet - 1) / per) + 1
    for i, e in ipairs(extra or {}) do
        m.parts[#m.parts + 1] = { id = "key:" .. e[1], x = x0 + (i - 1) * (ks * 2 + 8), y = y0 + rows * (ks + 4), w = ks * 2 + 4, h = ks,
            label = e[2], look_kind = "button_face", takes = { "press" } }
    end
    return y0 + (rows + 1) * (ks + 4)
end

-- The answer, for the solver, by the cipher's kind: a table's or typed rotors' letters, each found by putting every
-- letter through the cipher as it stands and keeping the one that gives the next letter wanted (the output cleared
-- first unless it begins the target); rotors read through, each setting of the rotors tried until the text reads the
-- target, then each rotor clicked round to it; discs, each disc's setting found alone from the letters it turns; a
-- cryptogram, each glyph matched to the target's letter at its place, then each one not yet right picked and its
-- letter clicked (its page turned to first).
local MOST_SETTINGS = 200000
local function cipher_answer(p)
    local c = p.def.cipher
    if not c then return nil end
    local n = #c.alphabet
    local at = index_of(c.alphabet)
    local out = {}
    local function key(ch)
        if p.by_id and p.by_id["key:" .. ch] then return "click puzzle:key:" .. ch end
        if c.typing then return "type " .. ch end
        return nil
    end
    local function turn_to(part, have, want)
        local steps = ((at[want] or 0) - (at[have] or 0)) % n
        if steps <= n / 2 then
            for _ = 1, steps do out[#out + 1] = "click puzzle:" .. part end
        else
            for _ = 1, n - steps do out[#out + 1] = "right puzzle:" .. part end
        end
    end
    if c.mode == "table" or (c.mode == "rotors" and c.typed) then
        local now = tostring(K.get(p, "output") or "")
        if now ~= "" and c.target:sub(1, #now) == now then
            -- (What is typed already begins the target: it is kept.)
        elseif now ~= "" then
            if not (p.by_id and p.by_id["key:clear"]) then return nil end
            out[#out + 1] = "click puzzle:key:clear"
            now = ""
        end
        local pos = {}
        for i = 1, #(c.rotors or {}) do pos[i] = at[K.get(p, "rotor:" .. i) or ""] or 0 end
        for i = #now + 1, #c.target do
            local want = c.target:sub(i, i)
            local pick
            for _, ch in ipairs(c.alphabet) do
                local got = c.mode == "table" and (c.table[ch] or ch) or rotor_run(ch, c.alphabet, c.rotors, c.reflector, pos, c.stepping, c.notches)
                if got == want then pick = ch break end
            end
            if not pick then return nil end
            local k = key(pick)
            if not k then return nil end
            out[#out + 1] = k
            if c.mode == "rotors" and c.stepping then
                local r = #c.rotors
                while r >= 1 do
                    local notch = c.notches and c.notches[r] and at[c.notches[r]] or (n - 1)
                    local turn = pos[r] == notch
                    pos[r] = (pos[r] + 1) % n
                    if not turn then break end
                    r = r - 1
                end
            end
        end
    elseif c.mode == "rotors" then
        local count = #c.rotors
        if n ^ count > MOST_SETTINGS then return nil end
        local pos, found = {}, nil
        local function try(i)
            if found then return end
            if i > count then
                if rotor_run(c.text, c.alphabet, c.rotors, c.reflector, pos, c.stepping, c.notches) == c.target then
                    found = {}
                    for k, v in ipairs(pos) do found[k] = v end
                end
                return
            end
            for v = 0, n - 1 do
                pos[i] = v
                try(i + 1)
                if found then return end
            end
            pos[i] = nil
        end
        try(1)
        if not found then return nil end
        for i = 1, count do turn_to("rotor:" .. i, K.get(p, "rotor:" .. i), c.alphabet[found[i] + 1]) end
    elseif c.mode == "discs" then
        local letters = {}
        for ch in c.text:gmatch(".") do letters[#letters + 1] = ch end
        local targets = {}
        for ch in c.target:gmatch(".") do targets[#targets + 1] = ch end
        for d = 1, c.discs do
            local pick
            for sh = 0, n - 1 do
                local ok, k = true, 0
                for i, ch in ipairs(letters) do
                    local x = at[ch]
                    if x ~= nil then
                        k = k + 1
                        if ((k - 1) % math.max(1, c.discs)) + 1 == d and c.alphabet[((x - sh) % n) + 1] ~= targets[i] then ok = false break end
                    end
                end
                if ok then pick = sh break end
            end
            if not pick then return nil end
            turn_to("disc:" .. d, K.get(p, "disc:" .. d), c.alphabet[pick + 1])
        end
    elseif c.mode == "cryptogram" then
        local want = {}
        for i = 1, #c.text do
            local g, t = c.text:sub(i, i), c.target:sub(i, i)
            if g:match("%w") and t ~= "" and t ~= "_" then want[g] = t end
        end
        local L = LS(p)
        local page, chosen = L.page or 1, L.glyph
        for i, g in ipairs(c.glyphs) do
            if want[g] and K.get(p, "plain:" .. g) ~= want[g] then
                local pg = (c.page_size or 0) > 0 and (math.floor((i - 1) / c.page_size) + 1) or 1
                while page < pg do out[#out + 1] = "click puzzle:page:on" page = page + 1 end
                while page > pg do out[#out + 1] = "click puzzle:page:back" page = page - 1 end
                if chosen ~= g then out[#out + 1] = "click puzzle:glyph:" .. g end
                chosen = g
                local k = key(want[g])
                if not k then return nil end
                out[#out + 1] = k
            end
        end
    else
        return nil
    end
    return K.solve_try(out)
end

K.preset("cipher", {
    solve = function(p) return cipher_answer(p) end,
    about = "A text read or written through a cipher: a substitution table, rotors with a reflector, turning discs, or a cryptogram whose alphabet the player fills in and keeps.",
    player = "Types or clicks letters through the cipher until the output reads the target.",
    examples = { "a message decoded with a cipher wheel", "a rotor machine set to a key", "a cryptogram of strange glyphs", "an alphabet of symbols learned and read elsewhere" },
    start = { title = "Cipher table", mode = "table", target = "EQZ", table = { from = "ABCDEFGHIJKLMNOPQRSTUVWXYZ", to = "QWERTYUIOPASDFGHJKLZXCVBNM" } },
    schema = CIPHER_SCHEMA,
    expand = function(o)
        local alphabet = letters_of(tostring(o.alphabet or ""):upper())
        local target = tostring(o.target or ""):upper()
        local mode = o.mode or "table"
        local a = R.area
        local ks = o.key_size or 34
        local per = 13
        local m = { parts = {}, layout = {} }
        local x0 = o.x or math.floor((a.w - per * (ks + 4)) / 2)
        local y0 = o.y or 100
        local c = { mode = mode, alphabet = alphabet, target = target, typing = o.typing ~= false }
        local cipher_text = o.text and tostring(o.text):upper() or nil
        if mode == "rotors" then
            c.rotors = type(o.rotors) == "table" and #o.rotors > 0 and o.rotors or ROTORS
            c.reflector = o.reflector or REFLECTOR
            c.notches, c.stepping, c.typed = o.notches, o.stepping ~= false, o.typed == true
            local function positions(s)
                local at, out = index_of(alphabet), {}
                local l = letters_of(tostring(s or ""):upper())
                for i = 1, #c.rotors do out[i] = at[l[i] or ""] or 0 end
                return out
            end
            c.start = positions(o.positions)
            if not cipher_text and o.key then
                cipher_text = rotor_run(target, alphabet, c.rotors, c.reflector, positions(o.key), c.stepping, c.notches)
            end
            for i = 1, #c.rotors do
                m.parts[#m.parts + 1] = { id = "rotor:" .. i, x = math.floor(a.w / 2) - #c.rotors * 30 + (i - 1) * 60, y = y0, w = 52, h = 64,
                    color = "brass", show = "value", size = 26 }
            end
            m.takes = { { take = "cycle", parts = "rotor:*", values = alphabet, areas = "right_click" } }
        elseif mode == "discs" then
            c.discs = o.discs or 1
            local function shifts(s)
                local at, out = index_of(alphabet), {}
                local l = letters_of(tostring(s or ""):upper())
                for i = 1, c.discs do out[i] = at[l[i] or ""] or 0 end
                return out
            end
            c.start = shifts(o.positions)
            if not cipher_text and o.key then cipher_text = disc_run(target, alphabet, shifts(o.key), 1) end
            for i = 1, c.discs do
                m.parts[#m.parts + 1] = { id = "disc:" .. i, x = math.floor(a.w / 2) - c.discs * 40 + (i - 1) * 80, y = y0, w = 72, h = 72,
                    color = "sea", show = "value", size = 26, shape = nil }
            end
            m.takes = { { take = "cycle", parts = "disc:*", values = alphabet, areas = "right_click" } }
        elseif mode == "table" then
            c.table = table_of(o.table, alphabet)
        elseif mode == "cryptogram" then
            c.given = table_of(o.given, alphabet)
            c.keep, c.legend = o.keep, o.legend
            local seen, glyphs = {}, {}
            for ch in tostring(cipher_text or ""):gmatch("%S") do
                if not seen[ch] and ch:match("%w") then seen[ch] = true glyphs[#glyphs + 1] = ch end
            end
            c.glyphs = glyphs
            local page = o.page_size or 0
            c.page_size = page
            local gs = 40
            local per_g = page > 0 and page or #glyphs
            local pages = page > 0 and math.ceil(#glyphs / page) or 1
            for i, ch in ipairs(glyphs) do
                local k = (i - 1) % math.max(1, per_g)
                local pg = page > 0 and (math.floor((i - 1) / page) + 1) or 1
                local gx = math.floor(a.w / 2) - math.min(per_g, 12) * (gs + 6) / 2 + (k % 12) * (gs + 6)
                local gy = y0 + math.floor(k / 12) * (gs * 2 + 12)
                local when = pages > 1 and { part = "page:on", name = "page", value = pg } or nil
                local pic = type(o.glyphs) == "table" and o.glyphs[ch] or nil
                m.parts[#m.parts + 1] = { id = "glyph:" .. ch, x = gx, y = gy, w = gs, h = gs, label = ch, picture = pic, color = "plum",
                    takes = { "press" }, looks = { lit = { color = R.theme.mark, text_color = R.theme.ground } }, shown_when = when }
                m.parts[#m.parts + 1] = { id = "plain:" .. ch, x = gx, y = gy + gs + 4, w = gs, h = gs, label = "_", show = "value",
                    look_kind = "text_face", size = 22, shown_when = when }
            end
            if pages > 1 then
                c.pages = pages
                m.parts[#m.parts + 1] = { id = "page:back", x = 20, y = y0 + 20, w = 40, h = 40, label = "<", look_kind = "button_face", takes = { "press" } }
                m.parts[#m.parts + 1] = { id = "page:on", x = a.w - 60, y = y0 + 20, w = 40, h = 40, label = ">", look_kind = "button_face", takes = { "press" },
                    values = { page = 1 } }
            end
            if o.legend then
                m.parts[#m.parts + 1] = { id = "legend", x = 20, y = a.h - 150, w = 260, h = 50, look_kind = "text_face", size = R.theme.text_small, color = R.theme.raised, text_color = R.theme.text }
            end
            y0 = y0 + 2 * (gs * 2 + 12)
        end
        c.text = cipher_text or ""
        if mode ~= "table" and not (mode == "rotors" and c.typed) then
            m.parts[#m.parts + 1] = { id = "source", x = 40, y = y0 + 80, w = a.w - 80, h = 30, label = c.text, look_kind = "text_face", size = R.theme.text_title,
                text_color = R.theme.muted }
        end
        m.parts[#m.parts + 1] = { id = "output", x = 40, y = y0 + 116, w = a.w - 80, h = 34, show = "value", label = "", look_kind = "text_face",
            size = 24, color = R.theme.raised, text_color = R.theme.text }
        local key_y = y0 + 170
        if o.keys ~= false and (mode == "table" or mode == "cryptogram" or (mode == "rotors" and c.typed)) then
            local extra = mode == "cryptogram" and { { "back", text("cipher_back") } } or { { "back", text("cipher_back") }, { "clear", text("cipher_clear") } }
            keys_parts(m, alphabet, x0, key_y, ks, per, extra)
        end
        -- (What is typed is judged without its spaces; a text read through the cipher keeps them.)
        if mode == "table" or (mode == "rotors" and c.typed) then c.target = (target:gsub("%s", "")) end
        m.cipher = c
        rules_into(m, o, { { kind = "values", parts = { output = c.target } } })
        return m
    end,
    enter = function(p)
        local c = p.def.cipher
        local L = LS(p)
        local function output_now(pp)
            if c.mode == "rotors" and not c.typed then
                local pos, at = {}, index_of(c.alphabet)
                for i = 1, #c.rotors do pos[i] = at[K.get(pp, "rotor:" .. i) or ""] or 0 end
                K.set(pp, "output", "value", rotor_run(c.text, c.alphabet, c.rotors, c.reflector, pos, c.stepping, c.notches))
            elseif c.mode == "discs" then
                local sh, at = {}, index_of(c.alphabet)
                for i = 1, c.discs do sh[i] = at[K.get(pp, "disc:" .. i) or ""] or 0 end
                K.set(pp, "output", "value", disc_run(c.text, c.alphabet, sh, -1))
            elseif c.mode == "cryptogram" then
                local known = {}
                for _, g in ipairs(c.glyphs) do known[g] = K.get(pp, "plain:" .. g) end
                local s = c.text:gsub("%w", function(ch) return known[ch] or "_" end)
                K.set(pp, "output", "value", s)
                if c.keep then
                    local pairs_text = {}
                    for _, g in ipairs(c.glyphs) do if known[g] then pairs_text[#pairs_text + 1] = g .. "=" .. known[g] end end
                    local kept = {}
                    for a2, b2 in tostring(S.vars[c.keep] or ""):gmatch("(%S)=(%S)") do kept[a2] = b2 end
                    for _, g in ipairs(c.glyphs) do kept[g] = known[g] end
                    local list = {}
                    for a2, b2 in pairs(kept) do list[#list + 1] = a2 .. "=" .. b2 end
                    table.sort(list)
                    S.vars[c.keep] = table.concat(list, ",")
                end
                if c.legend then K.set(pp, "legend", "label", c.keep and (tostring(S.vars[c.keep] or ""):gsub(",", "   ")) or "") end
            end
        end
        L.output_now = output_now
        if c.mode == "rotors" then
            for i = 1, #c.rotors do K.init(p, "rotor:" .. i, { value = c.alphabet[(c.start[i] or 0) + 1] }) end
        elseif c.mode == "discs" then
            for i = 1, c.discs do K.init(p, "disc:" .. i, { value = c.alphabet[(c.start[i] or 0) + 1] }) end
        elseif c.mode == "cryptogram" then
            local kept = {}
            if c.keep then for a2, b2 in tostring(S.vars[c.keep] or ""):gmatch("(%S)=(%S)") do kept[a2] = b2 end end
            for _, g in ipairs(c.glyphs) do
                local v = c.given[g] or kept[g]
                if v then K.init(p, "plain:" .. g, { value = v }) end
            end
            L.page = 1
        end
        if c.mode ~= "table" and not (c.mode == "rotors" and c.typed) then
            local first = ""
            if c.mode == "cryptogram" then
                local known = {}
                for _, g in ipairs(c.glyphs) do known[g] = K.get(p, "plain:" .. g) end
                first = c.text:gsub("%w", function(ch) return known[ch] or "_" end)
            end
            K.init(p, "output", { value = first })
            output_now(p)
        else
            K.init(p, "output", { value = "" })
        end
        -- (A letter in: through the table or the machine onto the output; judged as the output reaches the length.)
        local function put(pp, ch)
            local LL = LS(pp)
            local out = tostring(K.get(pp, "output") or "")
            if ch == "back" then
                if c.mode == "cryptogram" then
                    if LL.glyph then K.set(pp, "plain:" .. LL.glyph, "value", nil) output_now(pp) end
                    return
                end
                K.set(pp, "output", "value", out:sub(1, -2))
                K.emit(pp, "type", "output", { text = out:sub(1, -2), char = "\b" })
                return
            end
            if ch == "clear" then
                K.set(pp, "output", "value", "")
                K.emit(pp, "type", "output", { text = "", char = "" })
                return
            end
            if c.mode == "cryptogram" then
                local g = LL.glyph
                if not g then return end
                for _, other in ipairs(c.glyphs) do
                    if other ~= g and K.get(pp, "plain:" .. other) == ch then K.set(pp, "plain:" .. other, "value", nil) end
                end
                K.set(pp, "plain:" .. g, "value", ch)
                output_now(pp)
                K.emit(pp, "type", "plain:" .. g, { text = ch, char = ch })
                return
            end
            local add = ch
            if c.mode == "table" then add = c.table[ch] or ch
            elseif c.mode == "rotors" then
                local at, n = index_of(c.alphabet), #c.alphabet
                local pos = {}
                for i = 1, #c.rotors do pos[i] = at[K.get(pp, "rotor:" .. i) or ""] or 0 end
                add = rotor_run(ch, c.alphabet, c.rotors, c.reflector, pos, c.stepping, c.notches)
                -- (The machine's rotors move on as each letter goes through.)
                if c.stepping then
                    local i = #c.rotors
                    while i >= 1 do
                        local notch = c.notches and c.notches[i] and at[c.notches[i]] or (n - 1)
                        local turn = pos[i] == notch
                        pos[i] = (pos[i] + 1) % n
                        K.set(pp, "rotor:" .. i, "value", c.alphabet[pos[i] + 1])
                        if not turn then break end
                        i = i - 1
                    end
                end
            end
            local now = out .. add
            K.set(pp, "output", "value", now)
            K.emit(pp, "type", "output", { text = now, char = add })
            if (p.def.check or "every_change") ~= "try" and #now >= #c.target and now ~= c.target then
                K.wrong(pp)
                K.set(pp, "output", "value", "")
            end
        end
        L.put = put
        K.on(p, "press", function(pp, event, id)
            id = tostring(id or "")
            local ch = id:match("^key:(.+)$")
            if ch then put(pp, ch) return end
            local g = id:match("^glyph:(.+)$")
            if g then
                local LL = LS(pp)
                if LL.glyph then pp.unlight("glyph:" .. LL.glyph) end
                LL.glyph = LL.glyph ~= g and g or nil
                if LL.glyph then pp.light("glyph:" .. g) end
                return
            end
            if id == "page:back" or id == "page:on" then
                local LL = LS(pp)
                LL.page = math.max(1, math.min(c.pages or 1, (LL.page or 1) + (id == "page:on" and 1 or -1)))
                K.set(pp, "page:on", "page", LL.page)
            end
        end)
        K.on(p, "changed", function(pp, event, id, data)
            if data.name == "value" and tostring(id):match("^rotor:") and not c.typed then output_now(pp)
            elseif data.name == "value" and tostring(id):match("^disc:") then output_now(pp) end
        end)
    end,
    tick = function(p)
        local c = p.def.cipher
        if not c or not c.typing or not (c.mode == "table" or c.mode == "cryptogram" or (c.mode == "rotors" and c.typed)) then return end
        local input = R.input or {}
        for ch in tostring(input.typed or ""):upper():gmatch("%S") do
            if p.by_id["key:" .. ch] then K.emit(p, "press", "key:" .. ch, { typed = true }) end
        end
        for _, key in ipairs(input.keys or {}) do
            if key == 8 then K.emit(p, "press", "key:back", { typed = true }) end
        end
    end,
    reset = function(p)
        local c = p.def.cipher
        local L = LS(p)
        if L.glyph then p.unlight("glyph:" .. L.glyph) end
        L.glyph, L.page = nil, 1
        if c and (c.pages or 1) > 1 then K.set(p, "page:on", "page", 1) end
    end,
})

-- ── code_breaking ───────────────────────────────────────────────────────────
local CODE_SCHEMA = with_options({
    { id = "colors", type = "list", default = { "red", "blue", "green", "yellow", "orange", "plum" }, group = "board", label = "Colors", help = "The colors a peg steps through." },
    { id = "length", type = "int", default = 4, min = 1, by_level = true, group = "board", label = "Pegs a row", help = "How many pegs a row." },
    { id = "tries", type = "int", default = 8, min = 1, by_level = true, group = "rules", label = "Tries", help = "How many rows (tries) there are; using them all loses." },
    { id = "code", type = "list", by_level = true, group = "board", label = "The hidden row (else at random)", help = "The hidden row (none: drawn by the kit's random numbers)." },
    { id = "repeats", type = "bool", default = true, group = "board", label = "A color may repeat (random rows)", help = "A color may come more than once in a drawn row." },
    { id = "time_ms", type = "int", default = 0, min = 0, by_level = true, group = "rules", label = "Time (ms; 0: none)", help = "The time to find it (0: no limit)." },
    { id = "say_wrong", type = "bool", default = false, group = "rules", label = "A wrong row is said", help = "A wrong row is said wrong." },
    { id = "place_color", type = "text", default = "red", group = "looks", label = "Marker: right place", help = "The color of a marker for a right color in its right place." },
    { id = "color_color", type = "text", default = "white", group = "looks", label = "Marker: right color", help = "The color of a marker for a right color in another place." },
    { id = "peg_size", type = "number", default = 34, min = 8, group = "place", label = "Peg size", help = "A peg's size." },
}, RULE_OPTIONS)

-- The answer, for the solver: the hidden code set on the row going on (each peg clicked through the colors to its
-- own), then the guess given.
local function code_answer(p)
    local g, L = p.def.code_breaking, LS(p)
    if not (g and L.code and L.row) then return nil end
    local out = {}
    for i, want in ipairs(L.code) do
        local id = "peg:" .. L.row .. ":" .. i
        local at, to = 0, nil
        for k, col in ipairs(g.colors) do
            if tostring(col) == tostring(K.get(p, id)) then at = k end
            if tostring(col) == want then to = k end
        end
        if not to then return nil end
        for _ = 1, at == 0 and to or (to - at) % #g.colors do out[#out + 1] = "click puzzle:" .. id end
    end
    out[#out + 1] = "click puzzle:submit"
    out[#out + 1] = "wait 200"
    return out
end

K.preset("code_breaking", {
    solve = function(p) return code_answer(p) end,
    about = "A hidden row of colors guessed, each guess answered by right-place and right-color markers; tries and a countdown.",
    player = "Guesses rows of colors and reads the markers until the code is found.",
    examples = { "a code of colored pegs worked out", "a lock's code found from its clicks", "a sequence of symbols guessed" },
    start = { title = "Code", colors = { "red", "blue", "green", "yellow" }, code = { "red", "blue", "green", "yellow" } },
    schema = CODE_SCHEMA,
    expand = function(o)
        local a = R.area
        local n, tries, ps = o.length or 4, o.tries or 8, o.peg_size or 34
        local colors = o.colors or { "red", "blue", "green", "yellow", "orange", "plum" }
        local m = { parts = {}, layout = {} }
        local x0 = o.x or math.floor((a.w - n * (ps + 6) - 120) / 2)
        local y0 = o.y or 70
        local rh = math.min(ps + 6, math.floor((a.h - 160) / tries))
        local peg_looks = { by_value = {} }
        for _, col in ipairs(colors) do peg_looks.by_value[col] = { color = col } end
        local ms = math.max(6, math.floor(rh / 2) - 2)
        for t = 1, tries do
            for i = 1, n do
                m.parts[#m.parts + 1] = { id = "peg:" .. t .. ":" .. i, x = x0 + (i - 1) * (ps + 6), y = y0 + (t - 1) * rh, w = ps, h = rh - 4,
                    color = "night", looks = peg_looks }
                local mc, mr = (i - 1) % 2, math.floor((i - 1) / 2)
                m.parts[#m.parts + 1] = { id = "mark:" .. t .. ":" .. i, x = x0 + n * (ps + 6) + 10 + mc * (ms + 2), y = y0 + (t - 1) * rh + mr * (ms + 2),
                    w = ms, h = ms, color = "slate", looks = { by_mark = { place = { color = o.place_color or "red" }, color = { color = o.color_color or "white" } } } }
            end
        end
        m.parts[#m.parts + 1] = { id = "submit", x = x0 + n * (ps + 6) + 50, y = y0, w = 90, h = 34, label = text("code_guess"),
            look_kind = "button_face", takes = { "press" } }
        m.takes = { { take = "cycle", parts = "peg:*", values = colors, when = { part = "self", value = 1, name = "active" } } }
        m.code_breaking = { colors = colors, length = n, tries = tries, code = o.code, repeats = o.repeats ~= false, say_wrong = o.say_wrong }
        local lose = { tries = tries }
        if (o.time_ms or 0) > 0 then lose.time_ms = o.time_ms end
        rules_into(m, o, { { kind = "values", parts = { guess = n }, name = "exact" } }, lose)
        return m
    end,
    enter = function(p)
        local g = p.def.code_breaking
        local L = LS(p)
        local code = {}
        if type(g.code) == "table" and #g.code > 0 then
            for i, v in ipairs(g.code) do code[i] = tostring(v) end
        else
            local pool = {}
            for _, col in ipairs(g.colors) do pool[#pool + 1] = col end
            for i = 1, g.length do
                if g.repeats then code[i] = g.colors[K.random(#g.colors)]
                else
                    local j = K.random(#pool)
                    code[i] = table.remove(pool, j)
                end
            end
        end
        L.code, L.row = code, 1
        for t = 1, g.tries do
            for i = 1, g.length do K.init(p, "peg:" .. t .. ":" .. i, { active = t == 1 and 1 or 0 }) end
        end
        K.init(p, "guess", { exact = 0 })
        K.on(p, "press", function(pp, event, id)
            if id ~= "submit" then return end
            local LL = LS(pp)
            local row = LL.row
            if row > g.tries then return end
            local guess = {}
            for i = 1, g.length do
                guess[i] = K.get(pp, "peg:" .. row .. ":" .. i)
                if guess[i] == nil then return end
            end
            local exact, partial = 0, 0
            local left_code, left_guess = {}, {}
            for i = 1, g.length do
                if same(guess[i], LL.code[i]) then exact = exact + 1 else
                    left_code[tostring(LL.code[i])] = (left_code[tostring(LL.code[i])] or 0) + 1
                    left_guess[#left_guess + 1] = tostring(guess[i])
                end
            end
            for _, v in ipairs(left_guess) do
                if (left_code[v] or 0) > 0 then partial, left_code[v] = partial + 1, left_code[v] - 1 end
            end
            for i = 1, g.length do
                local mark = i <= exact and "place" or (i <= exact + partial and "color" or nil)
                K.set(pp, "mark:" .. row .. ":" .. i, "mark", mark)
                K.set(pp, "peg:" .. row .. ":" .. i, "active", 0)
            end
            K.set(pp, "guess", "exact", exact)
            if exact < g.length then
                LL.row = row + 1
                if LL.row <= g.tries then
                    for i = 1, g.length do K.set(pp, "peg:" .. LL.row .. ":" .. i, "active", 1) end
                end
                K.wrong(pp, nil, not g.say_wrong)
            end
        end)
    end,
    reset = function(p) LS(p).row = 1 end,
})
end
