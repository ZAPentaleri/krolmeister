-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's board generators. "Same" makes a board of every kind twice from one seed and writes whether
-- the two agree (`same`), each board's print (`fp_<kind>`) and how many solutions its clues allow (`u_<kind>`).
-- "Auto" makes a board with no seed of its own, so it follows the kit's seed (`auto`). "Nonogram" opens a 6 by 6
-- nonogram made from a seed: cells are toggled lit, the clues are shown beside the rows and above the columns, and
-- Try judges the lit cells against the board (`pattern`, x for a filled cell); "Nonogram moved" is the same board
-- placed elsewhere, cell 5:6 moved apart.

local KINDS = {
    { "sudoku", { size = 9 } },
    { "sudoku6", { kind = "sudoku", size = 6 } },
    { "nonogram", { rows = 6, cols = 6 } },
    { "number_chain", { rows = 5, cols = 5 } },
    { "minesweeper", { rows = 6, cols = 6, mines = 6, safe = "1:1", reveal = 12 } },
    { "mines_graph", { kind = "minesweeper", nodes = 6, mines = 2, links = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 5 }, { 5, 6 }, { 6, 1 } } } },
    { "slider", { rows = 3, cols = 3 } },
    { "tiles", { rows = 6, cols = 6, values = { "red", "green", "blue", "gold" } } },
    { "toggles", { rows = 5, cols = 5, presses = 4 } },
    { "bridges", { rows = 7, cols = 7, islands = 8 } },
}

local function rows_of(m)
    local out = {}
    for r, row in ipairs(m) do
        local t = {}
        for c = 1, #row do
            local v = row[c]
            t[c] = v == false and "." or v == true and "#" or tostring(v)
        end
        out[r] = table.concat(t, ",")
    end
    return table.concat(out, "/")
end

local function runs_of(list)
    local out = {}
    for i, r in ipairs(list) do out[i] = table.concat(r, ",") end
    return table.concat(out, "/")
end

local function print_of(b)
    if not b then return "none" end
    local k = b.kind
    if k == "sudoku" or k == "number_chain" then return rows_of(b.givens) end
    if k == "nonogram" then return runs_of(b.row_clues) .. "|" .. runs_of(b.col_clues) end
    if k == "minesweeper" then
        if b.nodes then return table.concat(b.list, ",") end
        return rows_of(b.mines) .. "|" .. rows_of(b.shown)
    end
    if k == "slider" then return rows_of(b.order) end
    if k == "tiles" then return rows_of(b.values) end
    if k == "toggles" then return table.concat(b.presses, ",") end
    if k == "bridges" then
        local t = {}
        for i, s in ipairs(b.islands) do t[i] = s.r .. ":" .. s.c .. "=" .. s.n end
        return table.concat(t, ",")
    end
    return "?"
end

local function spec_of(name, more, seed)
    local s = { kind = name, seed = seed }
    for key, v in pairs(more) do s[key] = v end
    return s
end

local function same()
    local differ = {}
    for _, k in ipairs(KINDS) do
        local a = neo.puzzle.generate(spec_of(k[1], k[2], 41))
        local b = neo.puzzle.generate(spec_of(k[1], k[2], 41))
        local fa, fb = print_of(a), print_of(b)
        if fa ~= fb or fa == "none" then differ[#differ + 1] = k[1] end
        neo.var["fp_" .. k[1]] = fa
        neo.var["u_" .. k[1]] = a and neo.puzzle.count_solutions(a) or "none"
    end
    neo.var.same = #differ == 0 and "yes" or table.concat(differ, ",")
    local other = neo.puzzle.generate({ kind = "sudoku", size = 9, seed = 42 })
    neo.var.other_seed = print_of(other) ~= neo.var.fp_sudoku and "differs" or "same"
end

local function nonogram(id, moved)
    local b = neo.puzzle.generate({ kind = "nonogram", rows = 6, cols = 6, seed = 5 })
    local size, x0, y0 = 50, moved and 380 or 260, moved and 140 or 110
    local parts = {}
    for r = 1, 6 do
        parts[#parts + 1] = { id = "row:" .. r, x = x0 - 130, y = y0 + (r - 1) * size, w = 120, h = size - 4, color = "night",
            label = table.concat(b.row_clues[r], " ") }
    end
    for c = 1, 6 do
        parts[#parts + 1] = { id = "col:" .. c, x = x0 + (c - 1) * size, y = y0 - 70, w = size - 4, h = 64, color = "night",
            label = table.concat(b.col_clues[c], " ") }
    end
    neo.var.pattern = (table.concat(b.pattern, "/"):gsub("#", "x"))
    neo.puzzle.make({ id = id, title = "A generated nonogram", parts = parts, check = "try",
        structures = { { kind = "grid", rows = 6, cols = 6, cell_size = size, x = x0, y = y0 } },
        takes = { { take = "toggle", parts = "cell:*", show = "lit" } },
        layout = moved and { ["cell:5:6"] = { x = 720, y = 420 } } or nil,
        goals = { { kind = "states", grid = b.pattern } } })
end

local places = {
    { "same", same },
    { "auto", function() neo.var.auto = print_of(neo.puzzle.generate({ kind = "sudoku", size = 4 })) end },
    { "nonogram", function() nonogram("nonogram") end },
    { "nonogram_moved", function() nonogram("nonogram_moved", true) end },
}

local list = {}
for i, pl in ipairs(places) do
    list[i] = { id = pl[1], label = pl[1], rect = { 20 + ((i - 1) % 4) * 190, 10, 170, 30 }, shape = "panel", on_click = pl[2] }
end

neo.scene("room", {
    description = "A test room: boards made by the kit's generators.",
    color = "night",
    places = list,
})
