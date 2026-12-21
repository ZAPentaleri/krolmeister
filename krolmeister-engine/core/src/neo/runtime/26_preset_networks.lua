-- Part of the Krolmeister Project (2019-2026).
-- ── presets: networks and paths ──────────────────────────────────────────────
-- toggles (linked toggles, lights-out, charge counts), connect (pipes turned to join, or wires drawn between nodes),
-- beams (mirrors sending beams to sensors), gears (gears set on pegs to mesh from a driver to an output),
-- graph_path (a route drawn along links), dots (dots joined into a path or a pattern), untangle (points dragged until
-- no two links cross) and walkers (movers walking by their own rule, steered by switches and doors). Each expands into
-- the base: B2's structures, B3's takes, B4's effects, B5's goals, B6's runners. This file adds a goal kind
-- (`route_match`), effect kinds (`exclusive`, `begin_again`) and a runner kind (`walkers`) that the presets use and any `make`
-- puzzle may use too.
do
local K = R.kit

-- ── shared helpers ──────────────────────────────────────────────────────────
local function same(a, b) return a ~= nil and b ~= nil and tostring(a) == tostring(b) end

local function as_list(v)
    if v == nil then return {} end
    if type(v) ~= "table" then return { v } end
    return v
end

local function append(list, more)
    for _, x in ipairs(as_list(more)) do list[#list + 1] = x end
    return list
end

-- A board given as text: a string of lines, or a list of rows, each a string (one character a cell) or a list of
-- tokens. Returns rows of tokens.
local function rows_of(board)
    if type(board) == "string" then
        local t = {}
        for line in board:gmatch("[^\n]+") do t[#t + 1] = line end
        board = t
    end
    local out = {}
    for r, row in ipairs(type(board) == "table" and board or {}) do
        local cells = {}
        if type(row) == "string" then
            for ch in row:gmatch(".") do cells[#cells + 1] = ch end
        elseif type(row) == "table" then
            for c, v in ipairs(row) do cells[c] = v end
        else
            cells[1] = row
        end
        out[r] = cells
    end
    return out
end

local function blank(t) return t == nil or t == false or t == "." or t == " " or t == "" end

local function token_value(t)
    if type(t) == "string" and tonumber(t) then return tonumber(t) end
    return t
end

-- A place's id from "R:C", "R:C" with its family, or a number: "2:3" -> "cell:2:3"; 4 -> "node:4".
local function id_of(v, family)
    if v == nil then return nil end
    if type(v) == "number" then return family .. ":" .. v end
    if type(v) == "table" then
        if v.at ~= nil then return id_of(v.at, family) end
        if v[1] and v[2] then return family .. ":" .. v[1] .. ":" .. v[2] end
        return nil
    end
    v = tostring(v)
    if v:match("^%d") then return family .. ":" .. v end
    return v
end

local function ids_of(list, family)
    local out = {}
    for _, v in ipairs(as_list(list)) do out[#out + 1] = id_of(v, family) end
    return out
end

-- ── the board: a grid of cells ──────────────────────────────────────────────
local function board_schema(rows, cols, size)
    return {
        { id = "rows", type = "int", min = 1, default = rows, by_level = true, group = "Board", label = "Rows (none: the board's)",
            help = "How many rows the board has; none: as many as the text board has." },
        { id = "cols", type = "int", min = 1, default = cols, by_level = true, group = "Board", label = "Columns (none: the board's)",
            help = "How many columns; none: the longest row of the text board." },
        { id = "shape", type = "choice", choices = { "square", "hex", "free" }, default = "square", group = "Board", label = "Shape",
            help = "square: rows and columns; hex: hexagons in offset rows; free: cells placed where `cells` says." },
        { id = "cells", type = "list", group = "Board", label = "Cells of a free board ({ x, y } each)",
            help = "The cells of a free board, each { x, y } (and an id)." },
        { id = "cell_size", type = "int", min = 8, default = size or 60, group = "Board", label = "Cell size (points)",
            help = "The width and height of a cell, in points." },
        { id = "gap", type = "int", min = 0, default = 8, group = "Board", label = "Gap between cells",
            help = "The space between two cells, in points." },
        { id = "x", type = "int", group = "Board", label = "Left (none: centered)",
            help = "The board's left edge; none: centered on the screen." },
        { id = "y", type = "int", group = "Board", label = "Top (none: centered)",
            help = "The board's top edge; none: centered on the screen." },
        { id = "walls", type = "list", group = "Board", label = "Walls (R:C:side, or pairs of cells)",
            help = "Walls between cells (R:C:side, as 2:3:right, or a pair of cells): nothing crosses them." },
        { id = "holes", type = "list", group = "Board", label = "Cells left out (R:C)",
            help = "Cells left out of the board (R:C)." },
        { id = "grid", type = "grid", group = "Board", label = "More grid options (B2)",
            help = "Any of B2's grid options, passed to the board as they are." },
    }
end

-- The board's size from its options and its text board.
local function board_size(o, board)
    local rows, cols = o.rows, o.cols
    local b = rows_of(board)
    if not rows and #b > 0 then rows = #b end
    if not cols then
        local n = 0
        for _, r in ipairs(b) do n = math.max(n, #r) end
        if n > 0 then cols = n end
    end
    return rows or 3, cols or 3
end

-- The grid's cell ids in order, and the set of holes.
local function cell_ids(o, rows, cols)
    local out = {}
    if o.shape == "free" then
        for i, c in ipairs(type(o.cells) == "table" and o.cells or {}) do
            out[#out + 1] = "cell:" .. tostring(type(c) == "table" and c.id or i)
        end
        return out
    end
    local hole = {}
    for _, h in ipairs(as_list(o.holes)) do hole["cell:" .. tostring(h):gsub("^cell:", "")] = true end
    local g = type(o.grid) == "table" and o.grid or {}
    for r, row in ipairs(rows_of(g.mask)) do
        for c, ch in ipairs(row) do if ch == "." or ch == " " then hole["cell:" .. r .. ":" .. c] = true end end
    end
    for r = 1, rows do
        for c = 1, cols do
            local id = "cell:" .. r .. ":" .. c
            if not hole[id] then out[#out + 1] = id end
        end
    end
    return out
end

local function grid_spec(o, rows, cols)
    local g = { kind = "grid", shape = o.shape, rows = rows, cols = cols, cell_size = o.cell_size, gap = o.gap, x = o.x,
        y = o.y, walls = o.walls, holes = o.holes, cells = o.cells }
    for k, v in pairs(type(o.grid) == "table" and o.grid or {}) do g[k] = v end
    return g
end

-- A board's tokens by cell id: text rows on a square or hex board; on a free board, a list in cell order.
local function tokens_by_cell(o, board, cells)
    local out = {}
    if board == nil then return out end
    if o.shape == "free" then
        for i, v in ipairs(as_list(board)) do
            if cells[i] then out[cells[i]] = v end
        end
        return out
    end
    for r, row in ipairs(rows_of(board)) do
        for c, t in ipairs(row) do
            if not blank(t) then out["cell:" .. r .. ":" .. c] = t end
        end
    end
    return out
end

local function entry(layout, id)
    local e = layout[id]
    if not e then
        e = {}
        layout[id] = e
    end
    return e
end

local function set_values(layout, id, vals)
    local e = entry(layout, id)
    e.values = e.values or {}
    for k, v in pairs(vals) do e.values[k] = v end
end

-- ── the rules every preset here passes on ───────────────────────────────────
local function rules_schema(check)
    return {
        { id = "check", type = "text", default = check or "every_change", group = "Rules",
            label = "Judged: every_change, try (a test run), full, on:EVENT",
            help = "When the goals are judged: every_change, try (on a Try press), full (once every part is set) or on:EVENT." },
        { id = "goals", type = "list", group = "Rules", label = "Goals (in place of the preset's)",
            help = "Goals of the maker's own, in place of the ones the preset makes." },
        { id = "answers", type = "list", group = "Rules", label = "More answers",
            help = "More answers beside the first, each with its own goals and outcome." },
        { id = "lose", type = "list", group = "Rules", label = "Lost when (tries, moves, errors, time_ms, when, outcome)",
            help = "When the puzzle is lost: tries, moves, errors or time_ms reached, or a condition `when`; `outcome` after." },
        { id = "progress", type = "list", group = "Rules", label = "Progress shown",
            help = "A progress readout: what is counted and how it is shown." },
        { id = "reset", type = "list", group = "Rules", label = "A reset clears",
            help = "What a reset clears: parts, values, hand, counters (none: all four)." },
        { id = "wrong_on", type = "list", group = "Rules", label = "Wrong tries on events",
            help = "Events that count as wrong tries ({ event, part })." },
        { id = "more_structures", type = "list", group = "Base", label = "More structures",
            help = "More structures beside the preset's own." },
        { id = "more_takes", type = "list", group = "Base", label = "More takes",
            help = "More takes beside the preset's own." },
        { id = "more_effects", type = "list", group = "Base", label = "More effects",
            help = "More effects beside the preset's own." },
        { id = "more_runners", type = "list", group = "Base", label = "More runners",
            help = "More runners beside the preset's own." },
    }
end

local function schema_of(...)
    local out = {}
    for _, list in ipairs({ ... }) do
        for _, opt in ipairs(list) do out[#out + 1] = opt end
    end
    return out
end

-- The preset's make definition with the maker's rules and additions joined in.
local function finish(o, m)
    if o.goals ~= nil then m.goals = o.goals end
    m.answers = o.answers
    m.check = o.check or m.check
    m.progress = o.progress
    m.reset = o.reset
    local lose = {}
    for k, v in pairs(type(m.lose) == "table" and m.lose or {}) do lose[k] = v end
    for k, v in pairs(type(o.lose) == "table" and o.lose or {}) do lose[k] = v end
    m.lose = next(lose) and lose or nil
    local wrong = {}
    for _, src in ipairs({ m.wrong_on, o.wrong_on }) do
        if type(src) == "string" or (type(src) == "table" and src.event) then src = { src } end
        append(wrong, src)
    end
    m.wrong_on = #wrong > 0 and wrong or nil
    m.structures = append(m.structures or {}, o.more_structures)
    m.takes = append(m.takes or {}, o.more_takes)
    m.effects = append(m.effects or {}, o.more_effects)
    m.runners = append(m.runners or {}, o.more_runners)
    return m
end

local PALETTE = { "slate", "yellow", "sky", "green", "red", "blue", "brass", "gold" }

local DIRS = { "up", "right", "down", "left" }
local DIR_WORDS = { up = "up", n = "up", ["^"] = "up", right = "right", e = "right", [">"] = "right",
    down = "down", s = "down", v = "down", left = "left", w = "left", ["<"] = "left" }
local ARROW = { up = "^", right = ">", down = "v", left = "<" }
local ARROW_CHARS = { ["^"] = "up", [">"] = "right", v = "down", ["<"] = "left" }
local function dir_of(v)
    if type(v) == "number" then return DIRS[(math.floor(v / 90 + 0.5) % 4) + 1] end
    if type(v) == "string" then return DIR_WORDS[v:lower()] or DIR_WORDS[v] end
end
local function turned(dir, n)
    for i, d in ipairs(DIRS) do
        if d == dir then return DIRS[((i - 1 + n) % 4) + 1] end
    end
    return dir
end

-- A Clear part that begins the puzzle again (a drawn route, joined dots): pressed, the effect `begin_again` resets.
local function clear_part(o, m)
    if not o.clear then return nil end
    m.effects = m.effects or {}
    m.effects[#m.effects + 1] = { kind = "begin_again", on = "press", from = "clear" }
    return { id = "clear", x = o.clear_x or 20, y = o.clear_y or 440, w = 100, h = 40, look_kind = "button_face",
        label = o.clear_label or "Clear", takes = { "press" } }
end
local CLEAR_SCHEMA = {
    { id = "clear", type = "bool", default = true, group = "Parts", label = "A Clear part",
        help = "A Clear part that begins the puzzle again." },
    { id = "clear_label", type = "text", default = "Clear", group = "Parts", label = "Clear's label",
        help = "The words on the Clear part." },
    { id = "clear_x", type = "int", group = "Parts", label = "Clear's left",
        help = "The Clear part's left edge (none: 20)." },
    { id = "clear_y", type = "int", group = "Parts", label = "Clear's top",
        help = "The Clear part's top edge (none: 440)." },
}

-- ── goal kind: route_match ──────────────────────────────────────────────────
-- Holds when the route drawn (a draw_path take's, `name`) is `order` (ids or numbers of `family`), or that order
-- backward with `reverse`; and/or when the links used (the route's steps, or with `source = "connect"` the links the
-- connect take drew) are those of `links` (pairs; `exact` false: at least those); and/or when every node of `visit`
-- is on the route (`once`: none twice).
local function link_key(a, b) a, b = tostring(a), tostring(b) if a < b then return a .. "|" .. b end return b .. "|" .. a end

K.register("goal", "route_match", {
    schema = {
        { id = "name", type = "text", default = "path", group = "goal", label = "Route drawn",
            help = "The draw_path take's id whose route is judged." },
        { id = "source", type = "choice", choices = { "path", "connect" }, default = "path", group = "goal", label = "Links from",
            help = "path: the links of the drawn route; connect: the links the connect take drew." },
        { id = "family", type = "text", default = "node", group = "goal", label = "Ids of numbers given",
            help = "The family put before plain numbers (node: 3 is node:3)." },
        { id = "order", type = "list", group = "goal", label = "The route, in order",
            help = "The route asked for, node by node." },
        { id = "reverse", type = "bool", default = false, group = "goal", label = "Either way",
            help = "The route asked for may be drawn from either end." },
        { id = "links", type = "list", group = "goal", label = "The links asked for (pairs)",
            help = "The links asked for, as pairs of nodes." },
        { id = "exact", type = "bool", default = true, group = "goal", label = "Those links only",
            help = "true: exactly those links; false: at least those." },
        { id = "visit", type = "list", group = "goal", label = "Nodes each visited",
            help = "Nodes that must each be on the route." },
        { id = "once", type = "bool", default = false, group = "goal", label = "No node twice",
            help = "No node on the route twice." },
    },
    check = function(p, spec)
        local fam = spec.family or "node"
        local route = K.path_drawn and K.path_drawn(p, spec.name or "path") or {}
        local ok, shares = true, {}
        if spec.order then
            local want = ids_of(spec.order, fam)
            local function fits(list)
                if #route ~= #list then return false end
                for i, id in ipairs(list) do if route[i] ~= id then return false end end
                return true
            end
            local back = {}
            for i = #want, 1, -1 do back[#back + 1] = want[i] end
            local good = fits(want) or (spec.reverse and fits(back))
            local n = 0
            for i = 1, math.min(#route, #want) do
                if route[i] == want[i] or (spec.reverse and route[i] == back[i]) then n = n + 1 else break end
            end
            shares[#shares + 1] = #want > 0 and n / #want or 1
            if not good then ok = false end
        end
        if spec.links then
            local used, count = {}, 0
            if spec.source == "connect" then
                for _, l in ipairs(K.links_drawn and K.links_drawn(p) or {}) do
                    local k = link_key(l.a, l.b)
                    if not used[k] then used[k], count = true, count + 1 end
                end
            else
                for i = 2, #route do
                    local k = link_key(route[i - 1], route[i])
                    if not used[k] then used[k], count = true, count + 1 end
                end
            end
            local have, total = 0, 0
            for _, l in ipairs(spec.links) do
                total = total + 1
                if used[link_key(id_of(l[1] or l.a, fam), id_of(l[2] or l.b, fam))] then have = have + 1 end
            end
            if have < total or (spec.exact ~= false and count ~= total) then ok = false end
            shares[#shares + 1] = total > 0 and have / total or 1
        end
        if spec.visit then
            local seen, twice = {}, false
            for _, id in ipairs(route) do
                if seen[id] then twice = true end
                seen[id] = true
            end
            local n, want = 0, ids_of(spec.visit, fam)
            for _, id in ipairs(want) do if seen[id] then n = n + 1 end end
            if n < #want or (spec.once and twice) then ok = false end
            shares[#shares + 1] = #want > 0 and n / #want or 1
        end
        local share = 1
        for _, s in ipairs(shares) do share = math.min(share, s) end
        return ok and #route + (spec.source == "connect" and 1 or 0) > 0, share
    end,
})

-- ── effect kind: begin_again ────────────────────────────────────────────────
-- One of its events (a press, by default) on a part `from` names begins the puzzle again, as a reset does.
K.register("effect", "begin_again", {
    schema = {
        { id = "on", type = "list", default = { "press" }, label = "When (events)", group = "Trigger",
            help = "The events that begin the puzzle again." },
        { id = "from", type = "text", label = "Parts it hears (selector; none: any)", group = "Trigger",
            help = "The parts whose events count; none: any." },
    },
    bind = function(p, spec)
        for _, e in ipairs(as_list(spec.on or "press")) do
            K.add_event(e)
            K.on(p, e, function(pp, _, id)
                if spec.from ~= nil and spec.from ~= "all" and not (id and K.matches(pp, spec.from, id)) then return end
                pp.reset()
            end)
        end
    end,
})

-- ── effect kind: exclusive ──────────────────────────────────────────────────
-- When a part's value (`name`) is set to anything but `off` by one of its events, the others `among` its row, its
-- column, its groups, or a selector (with `self` the part) go back to `off`: one switch on in each group.
K.register("effect", "exclusive", {
    schema = {
        { id = "on", type = "list", default = { "press", "step", "toggle" }, label = "When (events)", group = "Trigger",
            help = "The events that set a switch on." },
        { id = "from", type = "text", label = "Parts it hears (selector; none: any)", group = "Trigger",
            help = "The parts whose events count; none: any." },
        { id = "among", type = "text", default = "row", label = "Its group: row, col, groups, or a selector",
            help = "Who else goes off: row, col (the grid's), groups (the part's groups), or a selector." },
        { id = "name", type = "text", default = "value", label = "Value",
            help = "The value that is on or off." },
        { id = "off", type = "answer", default = 0, label = "Value when off",
            help = "The value a part holds when off." },
    },
    bind = function(p, spec)
        local busy = false
        local family = function(id) return tostring(id):match("^([^:]+):") or tostring(id) end
        local function peers(pp, id)
            local among = spec.among or "row"
            if among == "row" or among == "col" then
                local r, c = K.grid_place(pp, id)
                if not r then return {} end
                return K.select(pp, (among == "row" and ("row:" .. r) or ("col:" .. c)) .. " & " .. family(id) .. ":*", id)
            elseif among == "groups" then
                local out = {}
                local part = K.part(pp, id) or {}
                for _, g in ipairs(as_list(part.groups)) do append(out, K.select(pp, "group:" .. g, id)) end
                return out
            end
            return K.select(pp, among, id)
        end
        for _, e in ipairs(as_list(spec.on or { "press" })) do
            K.add_event(e)
            K.on(p, e, function(pp, _, id)
                if busy or not id then return end
                if spec.from and not K.matches(pp, spec.from, id) then return end
                local off = spec.off == nil and 0 or spec.off
                local name = spec.name or "value"
                local v = K.get(pp, id, name)
                if v == nil or same(v, off) or v == false then return end
                busy = true
                for _, other in ipairs(peers(pp, id)) do
                    if other ~= id and K.get(pp, other, name) ~= nil and not same(K.get(pp, other, name), off) then
                        K.set(pp, other, name, off)
                    end
                end
                busy = false
            end)
        end
    end,
})

-- ── effect kind: revisit ────────────────────────────────────────────────────
-- When a step of a drawn route (`name`) lands on a node already on it (not one of `allow`), that step is an error and
-- a wrong try (`text` said): with `lose = { errors = 1 }` the puzzle is lost. A step back is not a landing.
K.register("effect", "revisit", {
    schema = {
        { id = "name", type = "text", default = "path", label = "Route drawn", help = "The draw_path take's id." },
        { id = "allow", type = "list", label = "Nodes that may be landed on again", help = "Ids exempt (the start, to close a loop)." },
        { id = "text", type = "text", label = "Said when it happens",
            help = "Said as a node already on the route is landed on." },
    },
    bind = function(p, spec)
        local allow = {}
        for _, id in ipairs(as_list(spec.allow)) do allow[tostring(id)] = true end
        K.on(p, "path", function(pp, _, node, data)
            if type(data) ~= "table" or data.undo or not node or allow[tostring(node)] then return end
            local route = data.path or (K.path_drawn and K.path_drawn(pp, spec.name or "path")) or {}
            if route[#route] ~= node then return end
            for i = 1, #route - 1 do
                if route[i] == node then
                    K.error(pp)
                    K.wrong(pp, spec.text)
                    return
                end
            end
        end)
    end,
})

-- Lost as B5's rules lose: the lose outcome when there is one, else begun again.
local function lose_by_rules(p)
    local r = p.kit and p.kit.rules
    local o = r and type(r.lose) == "table" and r.lose.outcome
    if r then r.tries, r.moves, r.errors, r.time = 0, 0, 0, 0 end
    if o ~= nil and o ~= "reset" and K.run_outcome then K.lose(p, function(pp) K.run_outcome(pp, o) end) else K.lose(p) end
end

-- ── effect kind: path_runs ──────────────────────────────────────────────────
-- A route drawn in runs: each run is as many presses as `runs` has kinds, on unused nodes whose kind (their value
-- `kind_name`) is the one due ("*": any), each node linked to the one pressed before it; a run may begin on any
-- unused node. A node pressed is used (its value `name` true) and lit while its run goes on. The nodes of `order`
-- must end runs in that order: a run ended on a later one first is out of order: `on_order` "reset" (said
-- `order_text`, begun again) or "wrong" (a wrong try, begun again), and `cost_ms` is added to the time the puzzle
-- has used (toward `lose.time_ms`). A press that does not fit is ignored, or with `on_misfit = "wrong"` a wrong try.
-- Raises `run` ({ step, run }) on each press that fits and `run_done` ({ run }) as a run ends.
K.register("effect", "path_runs", {
    schema = {
        { id = "on", type = "list", default = { "press" }, label = "When (events)", group = "Trigger",
            help = "The events on a node that press it." },
        { id = "from", type = "text", default = "node:*", label = "The nodes (selector)", group = "Trigger",
            help = "The parts a run goes over." },
        { id = "runs", type = "list", label = "A run's kinds, in order", help = "The kind each press of a run must be on; * any." },
        { id = "kind_name", type = "text", default = "kind", label = "A node's kind (value)", help = "The value naming a node's kind." },
        { id = "name", type = "text", default = "used", label = "Value set on a node used", help = "Set true as a node is pressed in a run." },
        { id = "order", type = "list", label = "Nodes ending runs, in order", help = "Their runs must end in this order." },
        { id = "on_order", type = "choice", choices = { "reset", "wrong" }, default = "reset", label = "A run ended out of order",
            help = "reset: begun again; wrong: a wrong try, then begun again." },
        { id = "cost_ms", type = "int", min = 0, default = 0, label = "Time lost (ms)",
            help = "Added to the time the puzzle has used when a run ends out of order." },
        { id = "order_text", type = "text", label = "Said when a run ends out of order",
            help = "Said as a run ends out of order (with on_order reset)." },
        { id = "on_misfit", type = "choice", choices = { "ignore", "wrong" }, default = "ignore", label = "A press that does not fit",
            help = "On a used node, a node of another kind, or one not linked to the last: ignored, or a wrong try." },
        { id = "misfit_text", type = "text", label = "Said on a press that does not fit",
            help = "Said on a press that does not fit (with on_misfit wrong)." },
    },
    bind = function(p, spec)
        -- (Its runs are kept in the puzzle's own state, p.kit.fx.path_runs, so that a puzzle put back as it was is.)
        p.kit.fx.path_runs = p.kit.fx.path_runs or {}
        local slot = #p.kit.fx.path_runs + 1
        p.kit.fx.path_runs[slot] = { run = {}, runs = 0, next = 1 }
        local function state(pp) return pp.kit.fx.path_runs[slot] end
        K.add_event("run")
        K.add_event("run_done")
        p.kit.fx.resets[#p.kit.fx.resets + 1] = function(pp)
            local st = state(pp or p)
            st.run, st.runs, st.next = {}, 0, 1
        end
        local kinds = as_list(spec.runs)
        local order = {}
        for i, id in ipairs(as_list(spec.order)) do order[id_of(id, "node")] = i end
        local name, kind_name = spec.name or "used", spec.kind_name or "kind"
        local function misfit(pp)
            if spec.on_misfit == "wrong" then K.wrong(pp, spec.misfit_text) end
        end
        for _, e in ipairs(as_list(spec.on or "press")) do
            K.add_event(e)
            K.on(p, e, function(pp, _, id)
                if not id or not K.matches(pp, spec.from or "node:*", id) or #kinds == 0 then return end
                local st = state(pp)
                if K.get(pp, id, name) == true then return misfit(pp) end
                local k = #st.run + 1
                local want = kinds[k]
                if want ~= nil and want ~= "*" and not same(K.get(pp, id, kind_name), want) then return misfit(pp) end
                if k > 1 then
                    local ok = false
                    for _, n in ipairs(K.neighbors(pp, st.run[k - 1]) or {}) do if n == id then ok = true end end
                    if not ok then return misfit(pp) end
                end
                K.set(pp, id, name, true)
                R.part_state(pp, id).lit = true
                st.run[k] = id
                K.emit(pp, "run", id, { step = k, run = st.runs + 1 })
                if k < #kinds then return end
                local at = order[id]
                if at and at ~= st.next then
                    if spec.on_order == "wrong" then K.wrong(pp, spec.order_text)
                    elseif spec.order_text then neo.say("player", spec.order_text) end
                    if R.puzzle == pp then pp.reset() end
                    st.run, st.runs, st.next = {}, 0, 1
                    local r = pp.kit.rules
                    if r and spec.cost_ms and spec.cost_ms > 0 then r.time = (r.time or 0) + spec.cost_ms end
                    return
                end
                if at then st.next = st.next + 1 end
                for _, n in ipairs(st.run) do R.part_state(pp, n).lit = nil end
                st.run, st.runs = {}, st.runs + 1
                K.emit(pp, "run_done", id, { run = st.runs })
            end)
        end
    end,
})

-- ── effect kind: path_stuck ─────────────────────────────────────────────────
-- When a drawn route (`name`) can go nowhere more (its last node has no linked node off the route), or has reached
-- `to` while the puzzle is not solved, then `after_ms` later, if still not solved: `stuck` "reset" (said `text`,
-- begun again), "wrong" (a wrong try, begun again) or "lose" (lost: the lose outcome, else begun again).
K.register("effect", "path_stuck", {
    schema = {
        { id = "name", type = "text", default = "path", label = "Route drawn", help = "The draw_path take's id." },
        { id = "stuck", type = "choice", choices = { "reset", "wrong", "lose" }, default = "reset", label = "When stuck",
            help = "reset: begun again; wrong: a wrong try, then begun again; lose: lost." },
        { id = "to", type = "part", label = "The route's end", help = "Reached while not solved, it is stuck too." },
        { id = "after_ms", type = "int", min = 0, default = 600, label = "Wait before it acts (ms)",
            help = "How long after being stuck it acts, so the last step is seen first." },
        { id = "text", type = "text", label = "Said when stuck",
            help = "Said as it is stuck." },
    },
    bind = function(p, spec)
        local due
        p.kit.fx.resets[#p.kit.fx.resets + 1] = function() due = nil end
        K.on(p, "path", function(pp, _, node, data)
            if type(data) ~= "table" or data.undo or not node then due = nil return end
            local route = data.path or (K.path_drawn and K.path_drawn(pp, spec.name or "path")) or {}
            local on = {}
            for _, n in ipairs(route) do on[n] = true end
            local free = false
            for _, n in ipairs(K.neighbors(pp, node) or {}) do if not on[n] then free = true end end
            local to = spec.to and id_of(spec.to, "node")
            if not free or (to and node == to) then due = (pp.clock or 0) + (spec.after_ms or 600) else due = nil end
        end)
        K.on(p, "tick", function(pp)
            if not due or (pp.clock or 0) < due then return end
            due = nil
            if R.puzzle ~= pp or pp.solving then return end
            if spec.stuck == "lose" then lose_by_rules(pp) return end
            if spec.stuck == "wrong" then K.wrong(pp, spec.text)
            elseif spec.text then neo.say("player", spec.text) end
            if R.puzzle == pp then pp.reset() end
        end)
    end,
})

-- ── effect kind: drop_walker ────────────────────────────────────────────────
-- A press on an entry (a part `from` names, usually a cell) drops a walker there: `walker` (a selector, its first
-- match) is put on that place facing `dir` (or the entry's own value `dir`), and the walkers runner `runner` starts
-- again. While that runner is going, presses wait. `drops` (0: any) limits the drops: once they are used up and the
-- run has ended, `after_ms` later, if the puzzle is not solved, it is lost (the lose outcome, else begun again).
-- Raises `drop` on the entry.
K.register("effect", "drop_walker", {
    schema = {
        { id = "on", type = "list", default = { "press" }, label = "When (events)", group = "Trigger",
            help = "The events on an entry that drop a walker." },
        { id = "from", type = "selector", default = "entry:*", label = "The entries (selector)", group = "Trigger",
            help = "The places a walker may be dropped on." },
        { id = "walker", type = "selector", default = "kind:walker", label = "The walker dropped",
            help = "The walker that is dropped (a selector; its first match)." },
        { id = "dir", type = "text", default = "down", label = "Facing as it is dropped",
            help = "up, right, down or left; an entry's own value dir wins." },
        { id = "runner", type = "text", default = "walkers", label = "The walkers runner started",
            help = "The id of the walkers runner started by a drop." },
        { id = "drops", type = "int", min = 0, default = 0, by_level = true, label = "Drops allowed (0: any)",
            help = "Once every drop is used and the last run has ended, an unsolved puzzle is lost." },
        { id = "after_ms", type = "int", min = 0, default = 400, label = "Wait before judging the last drop (ms)",
            help = "How long after the last drop's run it is judged lost." },
    },
    bind = function(p, spec)
        local st = { used = 0 }
        K.add_event("drop")
        p.kit.fx.resets[#p.kit.fx.resets + 1] = function() st.used, st.due = 0, nil end
        for _, e in ipairs(as_list(spec.on or "press")) do
            K.add_event(e)
            K.on(p, e, function(pp, _, id)
                if not id or not K.matches(pp, spec.from or "entry:*", id) then return end
                if K.runner_running and K.runner_running(pp, spec.runner or "walkers") then return end
                if spec.drops and spec.drops > 0 and st.used >= spec.drops then return end
                local w = K.select(pp, spec.walker or "kind:walker")[1]
                local there = (K.place(pp, id) and id) or K.where(pp, id)
                if not w or not there then return end
                local dir = dir_of(K.get(pp, id, "dir")) or dir_of(spec.dir) or "down"
                K.put(pp, w, there, { force = true })
                K.set(pp, w, "start_dir", dir)
                K.set(pp, w, "dir", dir)
                st.used = st.used + 1
                K.emit(pp, "drop", id, { walker = w })
                if K.runner_start then K.runner_start(pp, spec.runner or "walkers") end
            end)
        end
        K.on(p, "finished", function(pp, _, _, data)
            if type(data) ~= "table" or data.runner ~= (spec.runner or "walkers") then return end
            if spec.drops and spec.drops > 0 and st.used >= spec.drops then st.due = (pp.clock or 0) + (spec.after_ms or 400) end
        end)
        K.on(p, "tick", function(pp)
            if not st.due or (pp.clock or 0) < st.due then return end
            st.due = nil
            if R.puzzle == pp and not pp.solving then lose_by_rules(pp) end
        end)
    end,
})

-- ── effect kind: beam_route ─────────────────────────────────────────────────
-- The way a beam takes from a source, read as a route: the places it passes in order, stepping as B4's `beam` does
-- (a mirror `/` or `\` in a place's value `name`, or the piece on top there, turns it; a splitter's beam goes on
-- straight; a value of `blockers` stops it after that place; the edge, or a place crossed again the same way, ends
-- it). Set on each source as the value `as` (a list of ids), so the `path` goal (`part` = the source) can judge it:
-- `spells` reads the letters passed. With `keep`, only places holding that value are listed (the letters, not the
-- mirrors).
local BEAM_TURN = {
    ["/"] = { up = "right", right = "up", down = "left", left = "down" },
    ["\\"] = { up = "left", left = "up", down = "right", right = "down" },
}

local function held_value(p, place, name)
    local v = K.get(p, place, name)
    if v == nil and K.top then
        local top = K.top(p, place)
        if top then v = K.get(p, top, name) end
    end
    return v
end

local function beam_way(p, spec, source)
    local d = dir_of(K.get(p, source, "dir") or spec.dir)
    local at = K.place(p, source) and source or K.where(p, source)
    local out = {}
    if not d or not at then return out end
    local block = {}
    for _, b in ipairs(as_list(spec.blockers)) do block[tostring(b)] = true end
    local seen = {}
    local x = K.step(p, at, d)
    while x and #out < 10000 do
        local key = x .. ">" .. d
        if seen[key] then break end
        seen[key] = true
        if spec.keep == nil or spec.keep == "" or held_value(p, x, spec.keep) ~= nil then out[#out + 1] = x end
        local v = held_value(p, x, spec.name or "value")
        if v ~= nil and block[tostring(v)] then break end
        if type(v) == "string" then
            if BEAM_TURN[v] then d = BEAM_TURN[v][d] end
        end
        x = K.step(p, x, d)
    end
    return out
end

K.register("effect", "beam_route", {
    schema = {
        { id = "sources", type = "text", default = "group:source", label = "Sources (selector)",
            help = "The parts a beam comes out of (a selector)." },
        { id = "dir", type = "choice", choices = { "up", "down", "left", "right" }, default = "right", label = "Way out (unless the source says)",
            help = "The way a beam leaves a source whose value `dir` is not set." },
        { id = "blockers", type = "list", default = { "#" }, label = "Values that stop a beam",
            help = "Values of a place that stop a beam there." },
        { id = "name", type = "text", default = "value", label = "Value read for mirrors",
            help = "The value of a place read for its mirror (/ or \\)." },
        { id = "keep", type = "text", label = "Only places holding this value (none: every place passed)",
            help = "letter keeps the lettered places (the beams preset sets it); none lists every place the beam crosses." },
        { id = "as", type = "text", default = "route", label = "Value set on each source", help = "The list of place ids, in order." },
    },
    bind = function(p, spec)
        local fx = p.kit.fx
        fx.boards[#fx.boards + 1] = function()
            for _, s in ipairs(K.select(p, spec.sources or "group:source")) do
                local way, was = beam_way(p, spec, s), K.get(p, s, spec.as or "route")
                local same_way = type(was) == "table" and #was == #way
                if same_way then for i = 1, #way do if was[i] ~= way[i] then same_way = false break end end end
                if not same_way then K.set(p, s, spec.as or "route", way) end
            end
        end
    end,
})

-- ── look kind: gear ─────────────────────────────────────────────────────────
-- A round gear in its color, with teeth round its edge (its `teeth` value, else one for each 5 points of radius),
-- turned by its `angle` value, and its label in the middle. Drawn for a part with `look_kind = "gear"` that has no
-- picture shown, so a sketch shows gears round.
K.register("look", "gear", {
    draw = function(p, part, look, on, x, y, w, h)
        local r = math.min(w, h) / 2
        local cx, cy = x + w / 2, y + h / 2
        local teeth = math.floor(tonumber(K.get(p, part.id, "teeth")) or math.max(6, math.floor(r / 5)))
        teeth = math.max(3, math.min(teeth, 120))
        local turn = math.rad(tonumber(K.get(p, part.id, "angle")) or 0)
        local inner, pts = r * 0.82, {}
        for i = 0, teeth - 1 do
            local a = turn + (i / teeth) * 2 * math.pi
            local s = 2 * math.pi / teeth
            for _, q in ipairs({ { 0, inner }, { 0.2, r }, { 0.5, r }, { 0.7, inner } }) do
                local ang = a + q[1] * s - math.pi / 2
                pts[#pts + 1] = cx + math.cos(ang) * q[2]
                pts[#pts + 1] = cy + math.sin(ang) * q[2]
            end
        end
        local c = R.color(look.color or part.color or "brass")
        neo.draw.poly(pts, c, true)
        neo.draw.poly(pts, (on.hover or on.pressed) and R.theme.mark or R.shade(c, 0.5), false, R.theme.line_thick)
        neo.draw.circle(cx, cy, math.max(2, r * 0.18), R.shade(c, 0.6), true)
        local label = look.label
        if label ~= nil and label ~= false and label ~= "" then
            local sx, sy = R.scene_point(x, y)
            R.text(tostring(label), sx, sy, w, h, look.size or R.theme.text_body, look.text_color or R.theme.scene_text, 0, 0, true, false)
        end
    end,
})

-- ── runner kind: walkers ────────────────────────────────────────────────────
-- Pieces that walk the board's places on their own, one step every `step_ms`. `rule`: "straight" (on the way they
-- face; at a wall, a closed door or the edge `at_wall`: reverse, right, left, stop, or exit: off the edge or into a
-- hole it leaves the board, its value `exited` true and the event `exited`, and at a wall it stops) or "shortest" (the shortest
-- open way to their target). A place's `dir` value (an arrow, a switch) turns a walker entering it that way; its
-- `turn_after` value (quarter turns) turns that place's `dir` once a walker has passed (a spinner). A place whose
-- `open` value is false or 0 is not entered (a door shut). Each walker's `dir` and `target` values say where it faces
-- and where it is going; on its target it stops (`arrived` true, the event `arrived`). With `solid`, walkers do not
-- share a place (one waits). When every walker has arrived the runner ends; when none can move, or after
-- `max_steps`, `on_fail` runs: "wrong" (a wrong try, and the puzzle begins again), "reset" or "none".
local function walker_blocked(p, place, st, self, spec)
    if place == nil then return true end
    local open = K.get(p, place, "open")
    if open == false or open == 0 then return true end
    if K.get(p, place, "block") == true then return true end
    if spec.solid then
        for _, other in ipairs(st.ids) do
            if other ~= self and K.where(p, other) == place then return true end
        end
    end
    return false
end

local function walker_way(p, from, to, st, self, spec)
    if from == to then return nil end
    local came, queue, head = { [from] = from }, { from }, 1
    while head <= #queue do
        local at = queue[head]
        head = head + 1
        for _, n in ipairs(K.neighbors(p, at) or {}) do
            if not came[n] and (n == to or not walker_blocked(p, n, st, self, spec)) then
                came[n] = at
                if n == to then
                    local step = n
                    while came[step] ~= from do step = came[step] end
                    return step
                end
                queue[#queue + 1] = n
            end
        end
    end
    return nil
end

local function walker_step(p, spec, st, id)
    local pos = K.where(p, id)
    if pos == nil then return false end
    local target = K.get(p, id, "target")
    if target ~= nil and pos == target then return false end
    local nxt
    if spec.rule == "shortest" then
        if target == nil then return false end
        nxt = walker_way(p, pos, target, st, id, spec)
        if nxt and walker_blocked(p, nxt, st, id, spec) then return "wait" end
    else
        local dir = st.dir[id]
        local n = K.step(p, pos, dir)
        if walker_blocked(p, n, st, id, spec) then
            local how = spec.at_wall or "reverse"
            if how == "exit" and n == nil then
                if K.get(p, id, "exited") == true then return false end
                K.set(p, id, "exited", true)
                K.emit(p, "exited", id, { runner = st.runner, from = pos })
                return "exit"
            end
            if how == "stop" or how == "exit" then return false end
            local tries
            if how == "right" then tries = { turned(dir, 1), turned(dir, -1), turned(dir, 2) }
            elseif how == "left" then tries = { turned(dir, -1), turned(dir, 1), turned(dir, 2) }
            else tries = { turned(dir, 2) } end
            n = nil
            for _, d in ipairs(tries) do
                local c = K.step(p, pos, d)
                if not walker_blocked(p, c, st, id, spec) then st.dir[id], n = d, c break end
            end
        end
        nxt = n
    end
    if not nxt then return false end
    K.put(p, id, nxt, { force = true })
    local turn = dir_of(K.get(p, nxt, "dir"))
    if turn then st.dir[id] = turn end
    local after = tonumber(K.get(p, nxt, "turn_after"))
    if after and after ~= 0 and turn then K.set(p, nxt, "dir", turned(turn, after)) end
    K.set(p, id, "dir", st.dir[id])
    if target ~= nil and nxt == target then
        K.set(p, id, "arrived", true)
        K.emit(p, "arrived", id, { runner = st.runner })
    end
    return true
end

local function walkers_ready(p, spec, st)
    st.ids = K.select(p, spec.walkers or "kind:walker")
    if #st.ids == 0 then return false end
    for _, id in ipairs(st.ids) do
        local home = K.home(p, id)
        if spec.from_home ~= false and home and K.where(p, id) ~= home then K.put(p, id, home, { force = true }) end
        st.dir[id] = dir_of(K.get(p, id, "start_dir") or K.get(p, id, "dir")) or "right"
        if K.get(p, id, "start_dir") == nil then K.set(p, id, "start_dir", st.dir[id]) end
        K.set(p, id, "dir", st.dir[id])
        K.set(p, id, "arrived", K.where(p, id) ~= nil and K.where(p, id) == K.get(p, id, "target"))
        K.set(p, id, "exited", false)
    end
    st.ready = true
    return true
end

K.register("runner", "walkers", {
    schema = {
        { id = "id", type = "text", label = "Name",
            help = "The runner's name, for start_on, stop_on and events." },
        { id = "start", type = "choice", choices = { "open", "event", "never" }, default = "open", group = "Start",
            help = "open: as the puzzle opens; event: when start_on happens; never: only when started by another part of the kit." },
        { id = "start_on", type = "list", group = "Start", label = "Starts on (event, part)",
            help = "{ event, part } (or a list): starts it again from the beginning." },
        { id = "stop_on", type = "list", group = "Start", label = "Stops on (event, part)",
            help = "{ event, part } (or a list): stops it." },
        { id = "after_ms", type = "int", min = 0, default = 0, group = "Start", by_level = true,
            help = "Time after it starts before the first step." },
        { id = "then", type = "list", group = "When it ends", label = "Steps",
            help = "Steps run once it has ended." },
        { id = "keep_on_reset", type = "bool", default = false, group = "Start",
            help = "A reset of the puzzle leaves it going." },
        { id = "walkers", type = "selector", default = "kind:walker", group = "Walkers", label = "The walkers",
            help = "The pieces that walk (a selector)." },
        { id = "rule", type = "choice", choices = { "straight", "shortest" }, default = "straight", group = "Walkers",
            help = "straight: on the way they face, turned by places; shortest: the shortest open way to their target." },
        { id = "at_wall", type = "choice", choices = { "reverse", "right", "left", "stop", "exit" }, default = "reverse", group = "Walkers",
            help = "What a straight walker does at a wall, a shut door or the edge; exit: it leaves off the edge or into a hole, and stops at a wall." },
        { id = "step_ms", type = "int", min = 10, default = 400, by_level = true, group = "Walkers", label = "Time a step (ms)",
            help = "How long one step takes." },
        { id = "solid", type = "bool", default = true, group = "Walkers", label = "Walkers do not share a place",
            help = "Two walkers never stand on one place (one waits)." },
        { id = "max_steps", type = "int", min = 1, default = 200, group = "Walkers", label = "Most steps before it fails",
            help = "After this many steps a run fails." },
        { id = "on_fail", type = "choice", choices = { "wrong", "reset", "none" }, default = "wrong", group = "Walkers",
            help = "When the walkers can go no further: wrong (a wrong try, begun again), reset, or none." },
        { id = "fail_text", type = "text", group = "Walkers", label = "Said when it fails",
            help = "Said when a run fails." },
        { id = "from_home", type = "bool", default = true, group = "Walkers", label = "Each run begins where they began",
            help = "Each run puts the walkers back where they began first." },
        { id = "kind", type = "text",
            help = "The runner's kind (walkers)." },
    },
    start = function(p, spec)
        K.add_event("exited")
        return { clock = 0, steps = 0, dir = {}, ids = {}, ready = false }
    end,
    tick = function(p, ms, spec, st, r)
        if not st.ready then
            if not walkers_ready(p, spec, st) then return end
            st.runner = r and r.id
        end
        st.clock = st.clock + ms
        local every = spec.step_ms or 400
        while st.clock >= every do
            st.clock = st.clock - every
            st.steps = st.steps + 1
            local moved, waiting, arrived = false, false, 0
            for _, id in ipairs(st.ids) do
                local res = walker_step(p, spec, st, id)
                if R.puzzle ~= p then return end
                if res == true or res == "exit" then moved = true elseif res == "wait" then waiting = true end
            end
            for _, id in ipairs(st.ids) do
                if K.get(p, id, "arrived") == true or K.get(p, id, "exited") == true then arrived = arrived + 1 end
            end
            if arrived == #st.ids then return "done" end
            if (not moved and not waiting) or st.steps >= (spec.max_steps or 200) then
                if spec.on_fail == "wrong" then
                    K.wrong(p, spec.fail_text)
                    if R.puzzle == p then p.reset() end
                elseif spec.on_fail == "reset" then
                    p.reset()
                end
                return "done"
            end
        end
    end,
})

-- ══ toggles: linked toggles, lights-out, charge counts ═════════════════════
-- A press on a cell changes the cells its pattern names: each steps to its next state (two or more), or, with
-- `mode = "charge"`, gains a count that fires past `max` and cascades. Solved when every cell holds its goal.
local PATTERNS = { "cross", "self", "square", "ring8", "x", "row_col", "neighbors", "linked" }

local function pattern_links(o, cells, rows, cols)
    local fam = {}
    local per = {}
    local pat = o.pattern
    if pat == "cross" then fam = { "self", "neighbors4" }
    elseif pat == "self" then fam = { "self" }
    elseif pat == "square" then fam = { "self", "neighbors8" }
    elseif pat == "ring8" then fam = { "neighbors8" }
    elseif pat == "x" then fam = { "self", "neighbors8 & !neighbors4" }
    elseif pat == "neighbors" then fam = { "self", "neighbors" }
    elseif pat == "row_col" then
        local present = {}
        for _, id in ipairs(cells) do present[id] = true end
        for _, id in ipairs(cells) do
            local r, c = id:match("^cell:(%d+):(%d+)$")
            local list = {}
            if r then
                for cc = 1, cols do local x = "cell:" .. r .. ":" .. cc if present[x] then list[#list + 1] = x end end
                for rr = 1, rows do local x = "cell:" .. rr .. ":" .. c if present[x] and rr ~= tonumber(r) then list[#list + 1] = x end end
            end
            per[id] = list
        end
        fam = nil
    else
        fam = nil
    end
    return fam, per
end

K.preset("toggles", {
    about = "A board of cells with states: a press changes the pressed cell and the cells its pattern names (lights-out), or adds a charge that fires on past a limit; cells may wait on others, one per row may be on.",
    player = "Presses cells until every cell holds the state wanted.",
    examples = { "lights out", "levers that each move only when the one before is set", "switch panels with one on in each row",
        "charges that cascade along arrows", "a music box drum of pins" },
    start = { rows = 3, cols = 3, pattern = "cross", title = "Lights" },
    schema = schema_of(board_schema(nil, nil), {
        { id = "mode", type = "choice", choices = { "toggle", "charge" }, default = "toggle", group = "Toggles", label = "A press steps states, or adds a charge",
            help = "toggle: a press steps the cells to their next state; charge: a press adds a charge that fires past max." },
        { id = "states", type = "int", min = 2, default = 2, by_level = true, group = "Toggles", label = "States a cell has",
            help = "How many states a cell goes through (2: off and on)." },
        { id = "pattern", type = "choice", choices = PATTERNS, default = "cross", by_level = true, group = "Toggles", label = "Cells a press changes",
            help = "The cells a press changes: cross, self, square, ring8, x, row_col, neighbors or linked." },
        { id = "targets", type = "selector", group = "Toggles", label = "Cells a press changes (selector, in place of the pattern)",
            help = "In place of the pattern: the parts a press changes (a selector; self the pressed cell)." },
        { id = "by", type = "int", default = 1, group = "Toggles", label = "States stepped by a press",
            help = "How many states a press steps a cell on." },
        { id = "wrap", type = "bool", default = true, group = "Toggles", label = "The last state goes round to the first",
            help = "Past the last state a cell goes round to the first; false: it stays at the last." },
        { id = "start", type = "grid", by_level = true, group = "Toggles", label = "Starting states (rows of digits)",
            help = "The states the cells begin in, as rows of digits." },
        { id = "goal_board", type = "grid", by_level = true, group = "Toggles", label = "The states wanted (rows; none: every cell at the goal value)",
            help = "The states asked for, as rows of digits; none: every cell at goal_value." },
        { id = "goal_value", type = "int", min = 0, group = "Toggles", label = "The state wanted (none: the last)",
            help = "The one state every cell must reach (none: the last state)." },
        { id = "fixed", type = "list", group = "Toggles", label = "Cells not pressed (R:C)",
            help = "Cells a press does not reach and that cannot be pressed (R:C)." },
        { id = "colors", type = "list", group = "Looks", label = "A color for each state",
            help = "The color of each state, in order." },
        { id = "max", type = "int", min = 1, default = 3, by_level = true, group = "Charge", label = "Most a cell holds before it fires",
            help = "A cell holding more than this fires." },
        { id = "amount", type = "int", default = 1, group = "Charge", label = "Charge a press adds",
            help = "How much charge a press adds." },
        { id = "cascade", type = "choice", choices = { "pattern", "direction", "none" }, default = "pattern", group = "Charge", label = "A fired cell charges",
            help = "Where a fired cell sends its charge: pattern (as a press does), direction (the cell its arrow points to), none." },
        { id = "dirs", type = "grid", group = "Charge", label = "Arrows of the cells (rows of ^ > v <)",
            help = "The arrow of each cell (rows of ^ > v <), for cascade = direction." },
        { id = "one_per", type = "choice", choices = { "none", "row", "col", "groups" }, default = "none", group = "Toggles", label = "Only one on in each",
            help = "Only one cell on in each row, column or group: turning one on turns the others off." },
        { id = "gates", type = "list", by_level = true, group = "Gates",
            label = "Cells that take a press only while another part holds a value ({ cell, part, value, name })",
            help = "Each gate: the cell (R:C) that waits; the part it waits on (R:C, or any part's id); the value that part must hold (a list: any of them); the value's name (none: the cells' own)." },
        { id = "chain", type = "choice", choices = { "none", "goal", "moved" }, default = "none", by_level = true, group = "Gates",
            label = "Each cell waits on the one before it",
            help = "none: no chain; goal: a cell takes a press only while the cell before it (reading order) holds its goal state; moved: only while the cell before it is off its starting state." },
        { id = "moves", type = "int", min = 1, by_level = true, group = "Rules", label = "Most presses (then lost)",
            help = "The puzzle is lost after this many presses." },
    }, rules_schema()),
    expand = function(o)
        local rows, cols = board_size(o, o.start or o.goal_board)
        local cells = cell_ids(o, rows, cols)
        local charge = o.mode == "charge"
        local name = charge and "count" or "value"
        local states = o.states or 2
        local layout = {}
        local fam, per = pattern_links(o, cells, rows, cols)
        local all = entry(layout, "cell:*")
        local colors = type(o.colors) == "table" and o.colors or PALETTE
        local looks = {}
        local top = charge and (o.max or 3) or (states - 1)
        for v = 0, top do looks[v] = { color = colors[v + 1] or colors[#colors] } end
        if charge then
            all.count, all.show = 0, "count"
            all.looks = { by_count = looks }
        else
            all.value = 0
            local allowed = {}
            for v = 0, states - 1 do allowed[#allowed + 1] = v end
            all.allowed = allowed
            all.looks = { by_value = looks }
        end
        if fam then all.links = fam end
        for id, list in pairs(per) do entry(layout, id).links = list end
        for id, t in pairs(tokens_by_cell(o, o.start, cells)) do entry(layout, id)[charge and "count" or "value"] = token_value(t) end
        if charge then
            for id, t in pairs(tokens_by_cell(o, o.dirs, cells)) do
                local d = dir_of(t)
                if d then set_values(layout, id, { dir = d }) entry(layout, id).label = ARROW[d] end
            end
        end
        local fixed = {}
        for _, f in ipairs(ids_of(o.fixed, "cell")) do fixed[f] = true end
        local pressed = {}
        for _, id in ipairs(cells) do if not fixed[id] then pressed[#pressed + 1] = id end end
        local targets = o.targets or "linked:self"
        local effects = {}
        if charge then
            effects[1] = { kind = "charge", on = { "press" }, from = "cell:*", pattern = targets, max = o.max,
                amount = o.amount, cascade = o.cascade, name = "count" }
        else
            effects[1] = { kind = "step_targets", on = { "press" }, from = "cell:*", targets = targets, self = true,
                by = o.by, count = states, wrap = o.wrap, name = "value" }
        end
        if o.one_per and o.one_per ~= "none" then
            effects[#effects + 1] = { kind = "exclusive", on = { "press" }, from = "cell:*", among = o.one_per, name = name, off = 0 }
        end
        local want = {}
        local wanted = tokens_by_cell(o, o.goal_board, cells)
        local goal_value = o.goal_value or top
        for _, id in ipairs(cells) do
            local t = wanted[id]
            want[id] = t ~= nil and token_value(t) or (o.goal_board == nil and goal_value or nil)
        end
        local gate_of = {}
        local function add_gate(cell, part, value, vname)
            if not cell or not part then return end
            local c = { part = part, value = value, name = vname or name }
            if type(value) == "table" then
                c = { any = {} }
                for _, v in ipairs(value) do c.any[#c.any + 1] = { part = part, value = v, name = vname or name } end
            end
            if gate_of[cell] then gate_of[cell] = { all = { gate_of[cell], c } } else gate_of[cell] = c end
        end
        if o.chain and o.chain ~= "none" then
            local starts = tokens_by_cell(o, o.start, cells)
            for i = 2, #cells do
                local before = cells[i - 1]
                if o.chain == "goal" and want[before] ~= nil then
                    add_gate(cells[i], before, want[before])
                elseif o.chain == "moved" then
                    local s = starts[before] ~= nil and token_value(starts[before]) or 0
                    gate_of[cells[i]] = gate_of[cells[i]] and { all = { gate_of[cells[i]], { none = { { part = before, value = s, name = name } } } } }
                        or { none = { { part = before, value = s, name = name } } }
                end
            end
        end
        for _, g in ipairs(as_list(o.gates)) do
            if type(g) == "table" then
                add_gate(id_of(g.cell or g[1], "cell"), id_of(g.part or g[2], "cell"), g.value == nil and g[3] or g.value, g.name)
            end
        end
        local takes = {}
        local free = {}
        for _, id in ipairs(pressed) do
            if gate_of[id] then
                takes[#takes + 1] = { take = "press", parts = id, when = gate_of[id] }
            else
                free[#free + 1] = id
            end
        end
        if #free > 0 then table.insert(takes, 1, { take = "press", parts = #free == #cells and "cell:*" or free }) end
        local m = {
            structures = { grid_spec(o, rows, cols) },
            takes = takes,
            effects = effects,
            goals = { { kind = "values", parts = want, name = name } },
            lose = o.moves and { moves = o.moves, moves_on = { "press" } } or nil,
            layout = layout,
        }
        return finish(o, m)
    end,
})

-- ══ connect: pipes turned to join, or wires drawn between nodes ════════════
-- `mode = "turn"`: a board of pipe pieces (letters S straight, C corner, T tee, X cross, E end, each with a digit of
-- quarter turns: "C1"; or a pipe kind's name, "corner:1"); a click turns a pipe a quarter. Power runs from the
-- sources along open sides; solved when every target is reached (or every pipe, by `goal`). Loose pipes (`tray`) are
-- dragged onto empty cells. `mode = "wire"`: nodes joined by drawn wires; solved when the sources reach every target
-- through them, or when the wires are those of `pattern`.
local PIPE_LETTERS = { S = "straight", C = "corner", T = "tee", X = "cross", E = "end", L = "corner", I = "straight" }

local PIPE_SIDES = { straight = "NS", corner = "NE", tee = "NES", cross = "NESW", ["end"] = "N" }

-- The open sides of a pipe kind turned n quarters, as letters (a sketch's label).
local function sides_label(kind, n)
    local order = "NESW"
    local out = {}
    for ch in (PIPE_SIDES[kind] or ""):gmatch(".") do
        local i = order:find(ch, 1, true)
        out[#out + 1] = order:sub(((i - 1 + n) % 4) + 1, ((i - 1 + n) % 4) + 1)
    end
    table.sort(out, function(a, b) return order:find(a, 1, true) < order:find(b, 1, true) end)
    return table.concat(out)
end

local function pipe_of(t, letters)
    if blank(t) then return nil end
    t = tostring(t)
    local word, n = t:match("^(%a[%a_]+):?(%d*)$")
    if word and #word > 1 then return word, tonumber(n) or 0 end
    local ch, d = t:match("^(.)(%d*)$")
    if not ch then return nil end
    local kind = (type(letters) == "table" and letters[ch]) or PIPE_LETTERS[ch:upper()]
    if not kind then return nil end
    return kind, tonumber(d) or 0
end

K.preset("connect", {
    solve_moves = function(p, targets) return K.solve_placing(p, targets) end,
    about = "Pipes on a board turned (or placed from a tray) to carry power from sources to targets, or wires drawn between nodes, to the targets or to a pattern of wires; or turns passed on from pipe to pipe in a chain until enough have turned.",
    player = "Turns or places pipes, or draws wires, until the power reaches every target.",
    examples = { "water pipes joined from a tank to a fountain", "a power grid wired up", "circuit boards with turned tiles",
        "air ducts", "wires joined between terminals", "relay nodes turned to set off a chain reaction" },
    start = { board = { { "E1", "S0", "E3" } }, sources = { "1:1" }, targets = { "1:3" }, title = "Pipes" },
    schema = schema_of(board_schema(nil, nil), {
        { id = "mode", type = "choice", choices = { "turn", "wire" }, default = "turn", group = "Connect", label = "Pipes turned, or wires drawn",
            help = "turn: pipes turned in place to join sources to targets; wire: wires drawn between nodes." },
        { id = "board", type = "grid", by_level = true, group = "Pipes", label = "The pipes (rows of tokens: C1, S0, T2, X, E3, .)",
            help = "The pipes as rows of tokens: a kind letter (C corner, S straight, T tee, X cross, E end) and its turns; . empty." },
        { id = "pipes", type = "list", group = "Pipes", label = "Letters for pipe kinds (letter = kind)",
            help = "Letters of the maker's own for pipe kinds (letter = kind)." },
        { id = "sources", type = "list", group = "Connect", label = "Sources (cells R:C, or node numbers)",
            help = "Where the power comes from: cells R:C, or node numbers with wires." },
        { id = "targets", type = "list", group = "Connect", label = "Targets",
            help = "Where the power must reach." },
        { id = "fixed", type = "list", group = "Pipes", label = "Pipes that do not turn",
            help = "Pipes that cannot be turned (R:C)." },
        { id = "turn_ends", type = "bool", default = false, group = "Pipes", label = "Sources and targets turn too",
            help = "Sources and targets may be turned too." },
        { id = "back", type = "bool", default = true, group = "Pipes", label = "A right click turns back",
            help = "A right click turns a pipe back." },
        { id = "goal", type = "choice", choices = { "targets", "all" }, default = "targets", group = "Connect", label = "Solved when the targets are reached, or every pipe",
            help = "targets: solved when every target has power; all: when every pipe carries it as well." },
        { id = "tray", type = "list", group = "Pipes", label = "Loose pipes to place (tokens)",
            help = "Loose pipes to place on empty cells, as tokens." },
        { id = "tray_box", type = "list", group = "Pipes", label = "The tray's box { x, y, w, h }",
            help = "Where the tray of loose pipes lies { x, y, w, h }." },
        { id = "nodes", type = "list", group = "Wires", label = "Nodes ({ x, y, label, id })",
            help = "The nodes wires are drawn between ({ x, y, label, id })." },
        { id = "node_size", type = "int", min = 8, default = 60, group = "Wires",
            help = "A node's size in points." },
        { id = "links_mode", type = "choice", choices = { "many", "one_to_one" }, default = "many", group = "Wires", label = "Wires a node may have",
            help = "many: a node may have several wires; one_to_one: one wire a node." },
        { id = "cross", type = "bool", default = true, group = "Wires", label = "Wires may cross",
            help = "Wires may cross one another." },
        { id = "pattern", type = "list", group = "Wires", label = "The wires asked for (pairs; none: sources to targets)",
            help = "The wires asked for (pairs); none: every target joined to a source." },
        { id = "line_color", type = "text", default = "yellow", group = "Wires",
            help = "The wires' color." },
        { id = "colors", type = "list", group = "Looks", label = "Colors: pipe, powered, source, target",
            help = "Colors of a pipe, a powered pipe, a source and a target." },
        { id = "chain", type = "bool", default = false, group = "Chain", label = "Turns passed on in a chain",
            help = "On (turn mode): a turned pipe, as it stops, turns each neighbor its open sides meet, and so on (effect chain_turn); solved when a chain ends with `chain_target` turns." },
        { id = "chain_ms", type = "int", min = 0, default = 200, group = "Chain", label = "Time a turn takes (ms)",
            help = "How long a pipe turns before it passes the turn on." },
        { id = "chain_target", type = "int", min = 1, default = 10, by_level = true, group = "Chain", label = "Turns wanted",
            help = "The turns counted as a chain ends that solve the puzzle." },
        { id = "chain_count", type = "choice", choices = { "total", "chain" }, default = "total", group = "Chain", label = "Turns counted",
            help = "total: every turn since the puzzle opened or was reset; chain: the turns of the one chain that just ended." },
        { id = "chain_mutual", type = "bool", default = true, group = "Chain", label = "Only where both sides meet",
            help = "On: a neighbor turns only where it is open back toward the pipe; off: wherever the pipe is open toward it." },
        { id = "chain_wait", type = "bool", default = true, group = "Chain", label = "Clicks wait for the chain",
            help = "On: while a chain runs, clicks do nothing (no charge spent); off: a pipe clicked then joins the running chain." },
        { id = "charges", type = "int", min = 0, default = 0, by_level = true, group = "Chain", label = "Charges (0: no limit)",
            help = "Turns the player may make; as the chain of the last one ends unsolved, the puzzle is lost (by default it starts again)." },
        { id = "meter", type = "list", default = { 20, 20, 220, 40 }, group = "Chain", label = "The turn meter's box { x, y, w, h }",
            help = "Where the part `chain` shows the turns counted (layout key chain moves it); false: none." },
    }, rules_schema()),
    expand = function(o)
        local colors = type(o.colors) == "table" and o.colors or {}
        local layout = {}
        if o.mode == "wire" then
            local parts = {}
            local size = o.node_size or 60
            for i, n in ipairs(as_list(o.nodes)) do
                local id = "node:" .. tostring(n.id or i)
                parts[#parts + 1] = { id = id, x = (n.x or n[1] or 0) - size / 2, y = (n.y or n[2] or 0) - size / 2, w = size, h = size,
                    color = n.color or colors[1] or "steel", label = n.label or tostring(n.id or i) }
            end
            for _, s in ipairs(ids_of(o.sources, "node")) do entry(layout, s).color = colors[3] or "green" end
            for _, t in ipairs(ids_of(o.targets, "node")) do entry(layout, t).color = colors[4] or "yellow" end
            local goal
            if o.pattern then
                goal = { kind = "route_match", source = "connect", links = o.pattern, exact = true }
            else
                goal = { kind = "connected", sources = ids_of(o.sources, "node"), targets = ids_of(o.targets, "node"), via = "links" }
            end
            return finish(o, {
                parts = parts,
                takes = { { take = "connect", parts = "node:*", from = "node:*", to = "node:*", mode = o.links_mode,
                    cross = o.cross, line_color = o.line_color } },
                goals = { goal },
                layout = layout,
            })
        end
        local rows, cols = board_size(o, o.board)
        local cells = cell_ids(o, rows, cols)
        local ends = {}
        local sources, targets = ids_of(o.sources, "cell"), ids_of(o.targets, "cell")
        for _, s in ipairs(sources) do ends[s] = true entry(layout, s).groups = { "source" } entry(layout, s).color = colors[3] or "green" end
        for _, t in ipairs(targets) do ends[t] = true entry(layout, t).groups = { "target" } entry(layout, t).color = colors[4] or "yellow" end
        local fixed = {}
        for _, f in ipairs(ids_of(o.fixed, "cell")) do fixed[f] = true end
        local turnable, pipes = {}, {}
        for id, t in pairs(tokens_by_cell(o, o.board, cells)) do
            local kind, n = pipe_of(t, o.pipes)
            if kind then
                local e = entry(layout, id)
                e.kind = kind
                set_values(layout, id, { turn = n % 4 })
                local by = {}
                for q = 0, 3 do by[q] = { label = sides_label(kind, q) } end
                e.looks = { by_turn = by }
                pipes[#pipes + 1] = id
                if not fixed[id] and (o.turn_ends or not ends[id]) then turnable[#turnable + 1] = id end
            end
        end
        table.sort(turnable)
        table.sort(pipes)
        entry(layout, "cell:*").looks = { lit = { color = colors[2] or "sky" } }
        local structures = { grid_spec(o, rows, cols) }
        local takes = {}
        if #turnable > 0 then
            takes[1] = { take = "cycle", parts = turnable, name = "turn", values = { 0, 1, 2, 3 },
                areas = o.back and "right_click" or "whole" }
        end
        if type(o.tray) == "table" and #o.tray > 0 then
            local b = type(o.tray_box) == "table" and o.tray_box or { 100, 440, 600, 70 }
            local loose = {}
            for i, t in ipairs(o.tray) do
                local kind, n = pipe_of(t, o.pipes)
                loose[#loose + 1] = { id = "pipe:" .. i, kind = kind or tostring(t), angle = (n or 0) * 90, label = tostring(t) }
            end
            structures[#structures + 1] = { kind = "tray", x = b[1] or b.x, y = b[2] or b.y, w = b[3] or b.w, h = b[4] or b.h,
                piece_w = o.cell_size, piece_h = o.cell_size, pieces = loose }
            takes[#takes + 1] = { take = "drag", parts = "pipe:*", snap_to = "places" }
        end
        local goal
        if o.goal == "all" then
            local want = {}
            for _, id in ipairs(pipes) do want[id] = true end
            goal = { kind = "values", parts = want, name = "powered" }
        else
            goal = { kind = "values", select = "group:target", name = "powered", value = true }
        end
        local effects = { { kind = "flow", sources = "group:source", targets = "group:target", as = "powered" } }
        local parts, lose
        if o.chain then
            for _, id in ipairs(turnable) do
                local e = entry(layout, id)
                e.groups = append(e.groups or {}, { "turning" })
            end
            effects[#effects + 1] = { kind = "chain_turn", parts = "group:turning", turn_ms = o.chain_ms,
                mutual = o.chain_mutual, count = "chain", charges = o.charges, wait_for_chain = o.chain_wait }
            local count = o.chain_count == "chain" and "ended" or "ended_total"
            goal = { kind = "compare", part = "chain", name = count, at_least = o.chain_target }
            if type(o.meter) == "table" then
                local b = o.meter
                parts = { { id = "chain", x = b[1] or b.x, y = b[2] or b.y, w = b[3] or b.w, h = b[4] or b.h,
                    show = "spins", color = R.theme.raised, text_color = R.theme.text } }
            end
            if (o.charges or 0) > 0 then
                lose = { when = { kind = "compare", part = "chain", name = "spent", equals = true }, outcome = "reset" }
            end
        end
        return finish(o, {
            structures = structures,
            parts = parts,
            takes = takes,
            effects = effects,
            goals = { goal },
            layout = layout,
            lose = lose,
        })
    end,
})

-- ══ beams: mirrors sending beams to sensors ════════════════════════════════
-- A board of mirrors (/ and \), blockers (#), splitters ("split/") and filters ("filter:red"); sources send beams
-- (a way and a color each); a click turns a mirror through `mirror_values`. Loose mirrors (`tray`) are dragged onto
-- empty cells. Solved when every target is hit in its color, and no cell of `avoid` is crossed.
K.preset("beams", {
    solve_moves = function(p, targets) return K.solve_placing(p, targets) end,
    about = "Beams of light from sources, turned by mirrors, split, colored by filters and stopped by walls, to reach targets (in a color), keep cells dark, or spell a word along the way.",
    player = "Turns mirrors (or places them from a tray) until every target is lit.",
    examples = { "a laser bounced off mirrors to a sensor", "sunlight steered into a temple's gem", "colored light through filters",
        "a beam spelling a word over lettered tiles" },
    start = { board = { "../", "...", "..." }, sources = { { at = "1:1", dir = "right" } }, targets = { "3:3" }, title = "Mirrors" },
    schema = schema_of(board_schema(nil, nil), {
        { id = "board", type = "grid", by_level = true, group = "Beams", label = "The board (rows: / \\ # . or tokens)",
            help = "The board as rows: / and \\ mirrors, # walls, . empty, or tokens (split, filter:COLOR)." },
        { id = "sources", type = "list", group = "Beams", label = "Sources ({ at = R:C, dir, color })",
            help = "The beam sources ({ at = R:C, dir, color })." },
        { id = "targets", type = "list", group = "Beams", label = "Targets ({ at = R:C, color })",
            help = "The targets a beam must reach ({ at = R:C, color })." },
        { id = "avoid", type = "list", group = "Beams", label = "Cells no beam may cross",
            help = "Cells no beam may cross (R:C)." },
        { id = "turn", type = "choice", choices = { "mirrors", "listed", "none" }, default = "mirrors", group = "Beams", label = "What turns",
            help = "mirrors: every mirror turns on a click; listed: only the turnable cells; none: nothing turns." },
        { id = "turnable", type = "list", group = "Beams", label = "Cells that turn (with turn = listed)",
            help = "The cells that turn, with turn = listed (R:C)." },
        { id = "mirror_values", type = "list", default = { "/", "\\" }, group = "Beams", label = "What a click steps through",
            help = "The values a click steps a mirror through." },
        { id = "back", type = "bool", default = true, group = "Beams", label = "A right click turns back",
            help = "A right click turns a mirror back." },
        { id = "dir", type = "choice", choices = { "up", "down", "left", "right" }, default = "right", group = "Beams", label = "Way out (unless the source says)",
            help = "The way a source beams unless it says." },
        { id = "color", type = "text", default = "white", group = "Beams", label = "Beam color (unless the source says)",
            help = "The beam's color unless the source says." },
        { id = "blockers", type = "list", default = { "#" }, group = "Beams", label = "Values that stop a beam",
            help = "Values that stop a beam." },
        { id = "tray", type = "list", group = "Beams", label = "Loose mirrors to place",
            help = "Loose mirrors to place on empty cells." },
        { id = "tray_box", type = "list", group = "Beams", label = "The tray's box { x, y, w, h }",
            help = "Where the tray of loose mirrors lies { x, y, w, h }." },
        { id = "colors", type = "list", group = "Looks", label = "Colors: cell, beam, source, target, target hit",
            help = "Colors of a cell, a beam, a source, a target and a target hit." },
        { id = "letters", type = "grid", by_level = true, group = "Letters", label = "A letter on each cell (rows; . none)",
            help = "Letters the beam may pass; each lettered cell holds its letter as its letter and label values." },
        { id = "spells", type = "text", by_level = true, group = "Letters", label = "The letters the beam passes spell",
            help = "Read along the beam's way from the first source, in order; mirrors and unlettered cells are left out." },
        { id = "route_all", type = "bool", default = false, group = "Letters", label = "The route lists every cell passed",
            help = "Off: only lettered cells; on: every cell the beam crosses (for a goal of your own on the route)." },
    }, rules_schema()),
    expand = function(o)
        local rows, cols = board_size(o, o.board or o.letters)
        local cells = cell_ids(o, rows, cols)
        local colors = type(o.colors) == "table" and o.colors or {}
        local layout = {}
        entry(layout, "cell:*").show = "value"
        entry(layout, "cell:*").looks = { lit = { color = colors[2] or "sky" } }
        local mirror = {}
        for _, v in ipairs(as_list(o.mirror_values)) do mirror[tostring(v)] = true end
        local turnable = {}
        for id, t in pairs(tokens_by_cell(o, o.board, cells)) do
            entry(layout, id).value = t
            if o.turn == "mirrors" and mirror[tostring(t)] then turnable[#turnable + 1] = id end
        end
        if o.turn == "listed" then turnable = ids_of(o.turnable, "cell") end
        table.sort(turnable)
        for i, s in ipairs(as_list(o.sources)) do
            local id = id_of(s, "cell")
            local e = entry(layout, id)
            e.groups = { "source" }
            e.color = colors[3] or "green"
            e.show = "label"
            set_values(layout, id, { dir = type(s) == "table" and s.dir or o.dir, color = type(s) == "table" and s.color or nil,
                label = type(s) == "table" and s.label or "S" })
        end
        local want = {}
        for _, t in ipairs(as_list(o.targets)) do
            local id = id_of(t, "cell")
            local e = entry(layout, id)
            e.groups = { "target" }
            e.color = colors[4] or "red"
            e.show = "label"
            e.looks = { by_hit = { ["true"] = { color = colors[5] or "yellow" } } }
            set_values(layout, id, { label = type(t) == "table" and t.label or "T", color = type(t) == "table" and t.color or nil })
            want[id] = true
        end
        local goals = {}
        if next(want) or not o.spells then goals[1] = { kind = "values", parts = want, name = "hit" } end
        if o.avoid then
            local none = {}
            for _, id in ipairs(ids_of(o.avoid, "cell")) do none[id] = false end
            goals[#goals + 1] = { kind = "values", parts = none, name = "beam" }
        end
        for id, t in pairs(tokens_by_cell(o, o.letters, cells)) do
            local e = entry(layout, id)
            set_values(layout, id, { label = tostring(t), letter = tostring(t) })
            if e.value == nil then e.show = "label" end
        end
        local route_effect
        if o.letters or o.spells or o.route_all then
            route_effect = { kind = "beam_route", sources = "group:source", dir = o.dir, blockers = o.blockers,
                keep = not o.route_all and "letter" or nil }
        end
        if o.spells then
            local first = as_list(o.sources)[1]
            goals[#goals + 1] = { kind = "path", part = id_of(first, "cell"), links = {}, spells = o.spells }
        end
        local structures = { grid_spec(o, rows, cols) }
        local takes = {}
        if #turnable > 0 then
            takes[1] = { take = "cycle", parts = turnable, name = "value", values = o.mirror_values,
                areas = o.back and "right_click" or "whole" }
        end
        if type(o.tray) == "table" and #o.tray > 0 then
            local b = type(o.tray_box) == "table" and o.tray_box or { 100, 440, 600, 70 }
            local loose = {}
            for i, t in ipairs(o.tray) do loose[#loose + 1] = { id = "mirror:" .. i, kind = "mirror", value = t, label = tostring(t) } end
            structures[#structures + 1] = { kind = "tray", x = b[1] or b.x, y = b[2] or b.y, w = b[3] or b.w, h = b[4] or b.h,
                piece_w = o.cell_size, piece_h = o.cell_size, pieces = loose }
            takes[#takes + 1] = { take = "drag", parts = "mirror:*", snap_to = "places" }
        end
        return finish(o, {
            structures = structures,
            takes = takes,
            effects = { { kind = "beam", sources = "group:source", targets = "group:target", dir = o.dir, color = o.color,
                blockers = o.blockers }, route_effect },
            goals = goals,
            layout = layout,
        })
    end,
})

-- ══ gears: gears set on pegs to mesh from a driver to an output ════════════
-- Pegs (`pegs`, each { x, y, max }: the largest radius that fits there) and gears (`gears`, each { r, teeth, at = a
-- peg's number, else loose in the tray }). Loose gears are dragged onto pegs; a gear larger than a peg's `max` does
-- not go there. The driver may be turned by a click. Solved when every output is driven (turning the way `dir` says,
-- 1 or -1, if not 0).
K.preset("gears", {
    solve_moves = function(p, targets) return K.solve_placing(p, targets) end,
    about = "Gears put on pegs from a tray so that they mesh into a train from the driving gear to the outputs, which may have to turn a given way.",
    player = "Places gears on pegs until turning the driver turns the outputs.",
    examples = { "a clockwork mechanism", "a music box's gear train", "a drawbridge winch", "a mill's gears" },
    start = { pegs = { { x = 150, y = 230 }, { x = 240, y = 230, max = 50 }, { x = 330, y = 230 } },
        gears = { { r = 40, at = 1, label = "D" }, { r = 50, label = "50" }, { r = 40, at = 3, label = "O" } },
        driver = "gear:1", outputs = { "gear:3" }, title = "Gears" },
    schema = schema_of({
        { id = "pegs", type = "list", group = "Gears", label = "Pegs ({ x, y, max })",
            help = "The pegs gears go on ({ x, y, max }: max the largest radius it takes)." },
        { id = "gears", type = "list", group = "Gears", label = "Gears ({ r, teeth, at, label, color, id })",
            help = "The gears ({ r, teeth, at, label, color, id }); at puts one on a peg from the start." },
        { id = "driver", type = "text", default = "gear:1", group = "Gears", label = "The driving gear",
            help = "The gear that is turned." },
        { id = "outputs", type = "list", group = "Gears", label = "The gears to drive (none: the last)",
            help = "The gears that must turn; none: the last gear." },
        { id = "dir", type = "int", min = -1, max = 1, default = 0, group = "Gears", label = "Way the outputs turn (1, -1; 0: either)",
            help = "The way the outputs must turn against the driver: 1 the same, -1 the other way, 0 either." },
        { id = "spin", type = "bool", default = true, group = "Gears", label = "A click turns the driver",
            help = "A click on the driver turns the train." },
        { id = "steps", type = "int", min = 1, default = 8, group = "Gears", label = "Steps a turn of the driver",
            help = "Steps a full turn of the driver is drawn in." },
        { id = "peg_size", type = "int", min = 4, default = 16, group = "Gears",
            help = "A peg's size in points." },
        { id = "tolerance", type = "number", min = 0, default = 4, group = "Gears", label = "Meshing tolerance (points)",
            help = "How far apart two gears' edges may be and still mesh." },
        { id = "tray_box", type = "list", group = "Gears", label = "The tray's box { x, y, w, h }",
            help = "Where the tray of loose gears lies { x, y, w, h }." },
        { id = "look", type = "choice", choices = { "gear", "plain" }, default = "gear", group = "Looks", label = "Gears drawn",
            help = "gear: round, toothed and turning with the train wherever no picture is shown (a sketch); plain: the kit's own box." },
    }, rules_schema()),
    expand = function(o)
        local gears = as_list(o.gears)
        local size = o.peg_size or 16
        local radii = {}
        for i, g in ipairs(gears) do radii[i] = g.r or g.radius or 30 end
        local places = {}
        for i, pg in ipairs(as_list(o.pegs)) do
            local accepts
            if pg.max then
                accepts = {}
                local seen = {}
                for _, r in ipairs(radii) do
                    if r <= pg.max and not seen[r] then seen[r] = true accepts[#accepts + 1] = "gear" .. r end
                end
                if #accepts == 0 then accepts = { "none" } end
            end
            places[i] = { x = (pg.x or pg[1] or 0) - size / 2, y = (pg.y or pg[2] or 0) - size / 2, w = size, h = size,
                accepts = accepts }
        end
        local on_pegs, loose, loose_ids, ids = {}, {}, {}, {}
        for i, g in ipairs(gears) do
            local id = g.id and ("gear:" .. tostring(g.id):gsub("^gear:", "")) or ("gear:" .. i)
            ids[i] = id
            local r = radii[i]
            local piece = { id = id, kind = "gear" .. r, w = 2 * r, h = 2 * r, color = g.color or "brass",
                label = g.label or tostring(g.teeth or r) }
            if o.look ~= "plain" then piece.look_kind = "gear" end
            if g.at ~= nil then
                piece.at = id_of(g.at, "peg")
                on_pegs[#on_pegs + 1] = piece
            else
                loose[#loose + 1] = piece
                if not g.fixed then loose_ids[#loose_ids + 1] = id end
            end
        end
        local layout = {}
        for i, g in ipairs(gears) do
            local vals = { radius = radii[i] }
            if g.teeth then vals.teeth = g.teeth end
            set_values(layout, ids[i], vals)
        end
        local b = type(o.tray_box) == "table" and o.tray_box or { 60, 380, 680, 130 }
        local widest = 0
        for _, r in ipairs(radii) do widest = math.max(widest, 2 * r) end
        local structures = {
            { kind = "slots", id = "pegs", prefix = "peg", places = places, pieces = on_pegs },
            { kind = "tray", x = b[1] or b.x, y = b[2] or b.y, w = b[3] or b.w, h = b[4] or b.h, pieces = loose,
                piece_w = widest, piece_h = widest },
        }
        local driver = id_of(o.driver or "gear:1", "gear")
        if driver and not driver:find(":") then driver = "gear:" .. driver end
        local takes = {}
        if #loose_ids > 0 then takes[#takes + 1] = { take = "drag", parts = loose_ids, snap_to = "places" } end
        if o.spin then takes[#takes + 1] = { take = "rotate", parts = driver, steps = o.steps } end
        local outs = o.outputs and ids_of(o.outputs, "gear") or { ids[#ids] }
        local driven, dirs = {}, {}
        for _, id in ipairs(outs) do driven[id] = true dirs[id] = o.dir end
        local goals = { { kind = "values", parts = driven, name = "driven" } }
        if o.dir and o.dir ~= 0 then goals[2] = { kind = "values", parts = dirs, name = "dir" } end
        return finish(o, {
            structures = structures,
            takes = takes,
            effects = { { kind = "gears", on = { "rotate" }, gears = "gear:*", drivers = driver, tolerance = o.tolerance } },
            goals = goals,
            layout = layout,
        })
    end,
})

-- ══ graph_path: a route drawn along links ══════════════════════════════════
-- A graph of nodes and links; the route is drawn node to node. Rules: every link once (one stroke), every node once,
-- an exact length, no crossing, the letters passed spelling a word, from and to, a route in a given order (either
-- way with `reverse`). Landing on a `forbidden` node is a wrong try (with `on_forbidden = "lose"`: the puzzle is lost
-- and begins again). `undo` limits steps back.
local function node_id(v) return id_of(v, "node") end

local function graph_rules(o, m)
    local path = { kind = "path", every_link_once = o.every_link_once or nil, length = o.length, by = o.by, no_crossing = o.no_crossing or nil,
        spells = o.spells, from = node_id(o.from), to = node_id(o.to) }
    local forbidden = ids_of(o.forbidden, "node")
    local goals = {}
    if o.every_node_once and #forbidden > 0 then
        local skip, visit = {}, {}
        for _, f in ipairs(forbidden) do skip[f] = true end
        for i = 1, #as_list(o.nodes) do
            local n = as_list(o.nodes)[i]
            local id = "node:" .. tostring(type(n) == "table" and n.id or i)
            if not skip[id] then visit[#visit + 1] = id end
        end
        goals[#goals + 1] = { kind = "route_match", visit = visit, once = true }
    elseif o.every_node_once then
        path.every_node_once = true
    end
    goals[#goals + 1] = path
    if o.order then goals[#goals + 1] = { kind = "route_match", order = o.order, reverse = o.reverse } end
    m.goals = goals
    if #forbidden > 0 then
        local wrong = {}
        for _, f in ipairs(forbidden) do wrong[#wrong + 1] = { event = "path", part = f } end
        m.wrong_on = wrong
        if o.on_forbidden == "lose" then m.lose = { errors = 1 } end
    end
    if o.on_revisit and o.on_revisit ~= "none" then
        m.effects = m.effects or {}
        m.effects[#m.effects + 1] = { kind = "revisit", name = "path", allow = ids_of(o.revisit_ok, "node"),
            text = o.revisit_text }
        if o.on_revisit == "lose" then m.lose = { errors = 1 } end
    end
end

local PATH_RULES = {
    { id = "every_link_once", type = "bool", default = false, by_level = true, group = "Route", label = "Every link once",
        help = "The route uses every link once." },
    { id = "every_node_once", type = "bool", default = false, by_level = true, group = "Route", label = "Every node once",
        help = "The route lands on every node once." },
    { id = "length", type = "int", min = 0, by_level = true, group = "Route", label = "Exact length (steps, or the links' lengths)",
        help = "The route's exact length: steps, or with by = length the links' lengths added up." },
    { id = "by", type = "choice", choices = { "steps", "length" }, default = "steps", by_level = true, group = "Route",
        label = "Length counted in",
        help = "steps: one a step; length: each link's own length added up (a link's `length` or third number, else the distance between its nodes)." },
    { id = "no_crossing", type = "bool", default = false, group = "Route", label = "The route never crosses itself",
        help = "The route never crosses itself." },
    { id = "spells", type = "text", by_level = true, group = "Route", label = "The letters passed spell",
        help = "The letters of the nodes passed, in order, spell this." },
    { id = "from", type = "part", group = "Route", label = "Starts at",
        help = "The route must begin on this node." },
    { id = "to", type = "part", group = "Route", label = "Ends at",
        help = "The route must end on this node." },
    { id = "order", type = "list", by_level = true, group = "Route", label = "The route, node by node",
        help = "The route asked for, node by node." },
    { id = "reverse", type = "bool", default = false, group = "Route", label = "That route either way",
        help = "The route asked for may be drawn from either end." },
    { id = "forbidden", type = "list", by_level = true, group = "Route", label = "Nodes never landed on",
        help = "Nodes the route may never land on (numbers or ids)." },
    { id = "on_forbidden", type = "choice", choices = { "wrong", "lose" }, default = "lose", group = "Route", label = "Landing on one",
        help = "wrong: a wrong try; lose: lost, then the lose outcome or a reset." },
    { id = "on_revisit", type = "choice", choices = { "none", "wrong", "lose" }, default = "none", by_level = true, group = "Route",
        label = "Landing on a node already on the route",
        help = "none: allowed (only not a solution where every node once is asked); wrong: a wrong try; lose: lost, then the lose outcome or a reset." },
    { id = "revisit_ok", type = "list", group = "Route", label = "Nodes that may be landed on again",
        help = "Node numbers or ids exempt from on_revisit (the start, to close a loop)." },
    { id = "revisit_text", type = "text", group = "Route", label = "Said on landing on a node again",
        help = "Said as a node already on the route is landed on." },
    { id = "undo", type = "int", min = -1, default = -1, by_level = true, group = "Route", label = "Steps back allowed (-1: any)",
        help = "How many steps may be taken back (-1: any)." },
    { id = "retrace", type = "bool", default = false, group = "Route", label = "A link used again",
        help = "A link may be used again." },
    { id = "start", type = "part", group = "Route", label = "The route must begin on",
        help = "The route may begin only on this node." },
    { id = "stuck", type = "choice", choices = { "none", "reset", "wrong", "lose" }, default = "none", by_level = true, group = "Route",
        label = "When the route can go no further",
        help = "When no linked node is left off the route (or `to` is reached unsolved): none: nothing; reset: begun again; wrong: a wrong try, begun again; lose: lost." },
    { id = "stuck_text", type = "text", group = "Route", label = "Said when it is stuck",
        help = "Said as the route is stuck (with stuck reset or wrong)." },
    { id = "runs", type = "list", by_level = true, group = "Runs", label = "Drawn in runs: a run's node kinds, in order",
        help = "With it, nodes are pressed in runs of these kinds (a node's `kind`; * any), each linked to the last; a run begins on any unused node; solved when every node is used." },
    { id = "run_order", type = "list", by_level = true, group = "Runs", label = "Nodes that end runs, in this order",
        help = "Node numbers or ids; a run ended on a later one first is out of order." },
    { id = "on_run_order", type = "choice", choices = { "reset", "wrong" }, default = "reset", group = "Runs",
        label = "A run ended out of order", help = "reset: begun again; wrong: a wrong try, then begun again." },
    { id = "run_cost_ms", type = "int", min = 0, default = 0, by_level = true, group = "Runs", label = "Time lost on a run out of order (ms)",
        help = "Added to the time used, toward lose.time_ms." },
    { id = "run_text", type = "text", group = "Runs", label = "Said when a run ends out of order",
        help = "Said as a run ends out of order." },
    { id = "on_misfit", type = "choice", choices = { "ignore", "wrong" }, default = "ignore", group = "Runs",
        label = "A press that does not fit the run", help = "On a used node, one of the wrong kind or not linked: ignored, or a wrong try." },
    { id = "misfit_text", type = "text", group = "Runs", label = "Said on a press that does not fit (wrong)",
        help = "Said on a press that does not fit, with on_misfit wrong." },
    { id = "used_color", type = "text", default = "slate", group = "Runs", label = "A used node's color",
        help = "The color a node takes once it is used in a run." },
    { id = "line_color", type = "text", default = "yellow", group = "Looks",
        help = "The drawn route's color." },
    { id = "line_width", type = "int", min = 1, default = 4, group = "Looks",
        help = "The drawn route's width." },
}

K.preset("graph_path", {
    about = "A route drawn over a graph of nodes and links: every link or every node once, an exact length (in steps or along the links), letters spelling a word, nodes never landed on, or drawn in runs of node kinds that end in order; it may begin again by itself when stuck.",
    player = "Draws the route node by node (or presses the nodes run by run) until it meets every rule.",
    examples = { "a figure drawn without lifting the pen", "a star lit point by point", "a rope through every pulley to a length",
        "stepping stones that sink once left", "buttons pressed in runs against a countdown" },
    start = { nodes = { { 150, 150 }, { 450, 150 }, { 450, 400 }, { 150, 400 } }, links = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 1 } },
        every_link_once = true, title = "One stroke" },
    schema = schema_of({
        { id = "nodes", type = "graph", group = "Graph", label = "Nodes ({ x, y } or { x, y, id, letter })",
            help = "The nodes ({ x, y } or { x, y, id, letter, size, kind })." },
        { id = "links", type = "graph", group = "Graph", label = "Links (pairs by number or id)",
            help = "The links, as pairs of node numbers or ids (a third number: its length)." },
        { id = "letters", type = "text", group = "Graph", label = "A letter a node",
            help = "A letter for each node, in order." },
        { id = "directed", type = "bool", default = false, group = "Graph",
            help = "Links go one way only, first to second." },
        { id = "node_size", type = "int", min = 8, default = 40, group = "Graph",
            help = "A node's size in points." },
        { id = "x", type = "int", default = 0, group = "Graph", label = "Left (the nodes' points are from here)",
            help = "Where the nodes' points are measured from (left)." },
        { id = "y", type = "int", default = 0, group = "Graph", label = "Top",
            help = "Where the nodes' points are measured from (top)." },
    }, PATH_RULES, CLEAR_SCHEMA, rules_schema()),
    expand = function(o)
        local layout = {}
        for _, f in ipairs(ids_of(o.forbidden, "node")) do entry(layout, f).color = "red" end
        local m = {
            structures = { { kind = "graph", nodes = o.nodes, links = o.links, letters = o.letters, directed = o.directed,
                node_size = o.node_size, x = o.x, y = o.y } },
            parts = {},
            layout = layout,
        }
        if type(o.runs) == "table" and #o.runs > 0 then
            m.takes = { { take = "press", parts = "node:*" } }
            m.effects = { { kind = "path_runs", from = "node:*", runs = o.runs, order = ids_of(o.run_order, "node"),
                on_order = o.on_run_order, cost_ms = o.run_cost_ms, order_text = o.run_text, on_misfit = o.on_misfit,
                misfit_text = o.misfit_text } }
            entry(layout, "node:*").looks = { by_used = { ["true"] = { color = o.used_color or "slate" } } }
            m.goals = { { kind = "values", select = "node:*", name = "used", value = true } }
            m.parts[1] = clear_part(o, m)
            return finish(o, m)
        end
        m.takes = { { take = "draw_path", parts = "node:*", nodes = "node:*", undo = o.undo, retrace = o.retrace,
            start = node_id(o.start) or "any", line_color = o.line_color, line_width = o.line_width } }
        m.parts[1] = clear_part(o, m)
        graph_rules(o, m)
        if o.stuck and o.stuck ~= "none" then
            m.effects = m.effects or {}
            m.effects[#m.effects + 1] = { kind = "path_stuck", name = "path", stuck = o.stuck, to = node_id(o.to), text = o.stuck_text }
        end
        return finish(o, m)
    end,
})

-- ══ dots: dots joined into a path or a pattern ═════════════════════════════
-- Dots joined by lines: `draw = "path"` (one route, dot to dot, any two joined unless `links` says which) or
-- `"lines"` (lines drawn between any two). Solved by the route `order` (from either end with `reverse`, the
-- default) or by the lines of `pattern`.
K.preset("dots", {
    about = "Dots joined by lines: one route in an order asked for, or lines between dots to a pattern.",
    player = "Joins the dots until the route or the pattern is drawn.",
    examples = { "join the dots", "a constellation traced star by star", "a shape copied from a drawing" },
    start = { dots = { { x = 150, y = 150 }, { x = 350, y = 150 }, { x = 350, y = 350 }, { x = 150, y = 350 } }, order = { 1, 2, 3, 4 },
        title = "Dots" },
    schema = schema_of({
        { id = "dots", type = "list", group = "Dots", label = "Dots ({ x, y, label, id })",
            help = "The dots ({ x, y, label, id })." },
        { id = "dot_size", type = "int", min = 8, default = 30, group = "Dots",
            help = "A dot's size in points." },
        { id = "draw", type = "choice", choices = { "path", "lines" }, default = "path", group = "Dots", label = "One route, or lines",
            help = "path: one route from dot to dot; lines: lines drawn between any two dots." },
        { id = "links", type = "graph", group = "Dots", label = "The pairs that may be joined (none: any)",
            help = "The pairs that may be joined; none: any two." },
        { id = "order", type = "list", by_level = true, group = "Dots", label = "The route asked for",
            help = "The route asked for, dot by dot." },
        { id = "reverse", type = "bool", default = true, group = "Dots", label = "From either end",
            help = "The route may be drawn from either end." },
        { id = "pattern", type = "list", by_level = true, group = "Dots", label = "The lines asked for (pairs)",
            help = "The lines asked for, as pairs of dots." },
        { id = "numbers", type = "bool", default = true, group = "Dots", label = "Dots show their numbers",
            help = "Each dot shows its number." },
        { id = "undo", type = "int", min = -1, default = -1, group = "Dots", label = "Steps back allowed (-1: any)",
            help = "How many steps may be taken back (-1: any)." },
        { id = "retrace", type = "bool", default = false, group = "Dots",
            help = "A line may be drawn again over one already drawn." },
        { id = "cross", type = "bool", default = true, group = "Dots", label = "Lines may cross",
            help = "Lines may cross one another." },
        { id = "line_color", type = "text", default = "yellow", group = "Looks",
            help = "The lines' color." },
        { id = "line_width", type = "int", min = 1, default = 4, group = "Looks",
            help = "The lines' width." },
    }, CLEAR_SCHEMA, rules_schema()),
    expand = function(o)
        local parts, ids = {}, {}
        local size = o.dot_size or 30
        for i, d in ipairs(as_list(o.dots)) do
            local id = "dot:" .. tostring(d.id or i)
            ids[i] = id
            parts[#parts + 1] = { id = id, x = (d.x or d[1] or 0) - size / 2, y = (d.y or d[2] or 0) - size / 2, w = size, h = size,
                color = d.color or "sky", label = d.label or (o.numbers and tostring(d.id or i) or false) }
        end
        local m = { parts = parts, effects = {} }
        parts[#parts + 1] = clear_part(o, m)
        local pairs_ = {}
        if o.links then
            for _, l in ipairs(o.links) do pairs_[#pairs_ + 1] = { id_of(l[1] or l.a, "dot"), id_of(l[2] or l.b, "dot") } end
        else
            for i = 1, #ids do for j = i + 1, #ids do pairs_[#pairs_ + 1] = { ids[i], ids[j] } end end
        end
        local takes, goals = {}, {}
        if o.draw == "lines" then
            takes[1] = { take = "connect", parts = "dot:*", from = "dot:*", to = "dot:*", mode = "many", cross = o.cross,
                line_color = o.line_color, line_width = o.line_width }
        else
            takes[1] = { take = "draw_path", parts = "dot:*", nodes = "dot:*", links = pairs_, undo = o.undo,
                retrace = o.retrace, line_color = o.line_color, line_width = o.line_width }
        end
        if o.order then goals[#goals + 1] = { kind = "route_match", family = "dot", order = o.order, reverse = o.reverse } end
        if o.pattern then
            goals[#goals + 1] = { kind = "route_match", family = "dot", links = o.pattern, exact = true,
                source = o.draw == "lines" and "connect" or "path" }
        end
        m.takes, m.goals = takes, goals
        return finish(o, m)
    end,
})

-- ══ untangle: points dragged until no two links cross ══════════════════════
-- The answer, for the solver: a round through every point along the lines (its first found), and the points dragged
-- onto a circle in that order, in the middle of where they may go; lines of such a round never cross, and other
-- lines across it are judged by the game. Nil where no round passes every point.
local function untangle_answer(p)
    local goal
    for _, g in ipairs(type(p.make.goals) == "table" and p.make.goals or {}) do
        if type(g) == "table" and g.kind == "no_crossing" then goal = g end
    end
    if not goal then return nil end
    local adj, nodes = {}, {}
    for _, l in ipairs(goal.links or {}) do
        for _, id in ipairs({ l[1], l[2] }) do
            if not adj[id] then adj[id] = {} nodes[#nodes + 1] = id end
        end
        adj[l[1]][l[2]], adj[l[2]][l[1]] = true, true
    end
    table.sort(nodes)
    if #nodes < 3 then return nil end
    local round, used = { nodes[1] }, { [nodes[1]] = true }
    local function go()
        if #round == #nodes then return adj[round[#round]][round[1]] == true end
        for _, n in ipairs(nodes) do
            if not used[n] and adj[round[#round]][n] then
                round[#round + 1], used[n] = n, true
                if go() then return true end
                round[#round], used[n] = nil, nil
            end
        end
        return false
    end
    if not go() then return nil end
    local a = R.area
    local bx, by, bw, bh = 0, 0, a.w, a.h
    local o = p.def or {}
    if type(o.bounds) == "table" then bx, by, bw, bh = o.bounds[1] or o.bounds.x, o.bounds[2] or o.bounds.y, o.bounds[3] or o.bounds.w, o.bounds[4] or o.bounds.h end
    local cx, cy, r = bx + bw / 2, by + bh / 2, math.min(bw, bh) * 0.3
    local out = {}
    for i, id in ipairs(round) do
        local t = 2 * math.pi * (i - 1) / #round
        out[#out + 1] = string.format("drag puzzle:%s %d %d", id, math.floor(a.x + cx + r * math.cos(t)), math.floor(a.y + cy + r * math.sin(t)))
    end
    return K.solve_try(out)
end

K.preset("untangle", {
    solve = function(p) return untangle_answer(p) end,
    about = "Points joined by lines that cross; the points are dragged until no two lines cross.",
    player = "Drags the points until no lines cross.",
    examples = { "a tangle of strings undone", "a map's roads laid out with no crossings", "a circuit with no crossed wires" },
    start = { points = { { 120, 120 }, { 420, 320 }, { 420, 120 }, { 120, 320 } }, links = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 1 } },
        title = "Untangle" },
    schema = schema_of({
        { id = "points", type = "list", by_level = true, group = "Untangle", label = "Points ({ x, y })",
            help = "The points that are dragged ({ x, y })." },
        { id = "links", type = "graph", by_level = true, group = "Untangle", label = "Links (pairs of point numbers)",
            help = "The lines between points (pairs of point numbers)." },
        { id = "dot_size", type = "int", min = 8, default = 36, group = "Untangle",
            help = "A point's size in points." },
        { id = "bounds", type = "list", group = "Untangle", label = "Where points may go { x, y, w, h }",
            help = "Where points may be dragged { x, y, w, h }." },
        { id = "numbers", type = "bool", default = false, group = "Untangle", label = "Points show their numbers",
            help = "Each point shows its number." },
        { id = "line_color", type = "text", default = "sky", group = "Looks",
            help = "The lines' color." },
        { id = "line_width", type = "int", min = 1, default = 3, group = "Looks",
            help = "The lines' width." },
    }, rules_schema()),
    expand = function(o)
        local parts, lines, links = {}, {}, {}
        local size = o.dot_size or 36
        for _, l in ipairs(as_list(o.links)) do
            local a, b = id_of(l[1] or l.a, "dot"), id_of(l[2] or l.b, "dot")
            links[#links + 1] = { a, b }
            local line = K.line_part("line:" .. a:gsub("^dot:", "") .. ":" .. b:gsub("^dot:", ""), a, b, o.line_color, o.line_width)
            lines[#lines + 1] = line
        end
        for _, l in ipairs(lines) do parts[#parts + 1] = l end
        for i, pt in ipairs(as_list(o.points)) do
            parts[#parts + 1] = { id = "dot:" .. i, x = (pt.x or pt[1] or 0) - size / 2, y = (pt.y or pt[2] or 0) - size / 2,
                w = size, h = size, color = pt.color or "brass", label = o.numbers and tostring(i) or false }
        end
        local drag = { take = "drag", parts = "dot:*" }
        if type(o.bounds) == "table" then
            local b = o.bounds
            drag.bounds = { x = b[1] or b.x, y = b[2] or b.y, w = b[3] or b.w, h = b[4] or b.h }
        end
        return finish(o, { parts = parts, takes = { drag }, goals = { { kind = "no_crossing", links = links } } })
    end,
})

-- ══ walkers: movers steered by switches and doors ══════════════════════════
-- A board of floor (.), holes (#) and fixed arrows (^ > v <); walkers ({ at, dir, target }) walk on their own by
-- `rule`; switches ({ at, dir, choices, turn_after }) are clicked through their ways and turn a walker entering
-- them; doors ({ at, open }) are clicked open and shut. With `run = "go"` the walkers start when Go is pressed, each
-- run from where they began (a test run); with `"open"` they walk from the start while the player steers. Solved
-- when every walker stands on its target.
K.preset("walkers", {
    about = "Pieces that walk the board by themselves, straight on and turned by arrows and switches, or by the shortest way, through doors the player opens; or a walker dropped in at an entry that runs down through switches it flips as it passes.",
    player = "Sets switches and doors (or picks where to drop) so the walkers reach their targets, or the switches end the way wanted.",
    examples = { "lemmings steered to the exit", "a toy train on switched tracks", "a marble run of flip-flop switches",
        "robots that walk until they hit a wall" },
    start = { board = { "....." }, walkers = { { at = "1:1", dir = "right", target = "1:5" } }, doors = { { at = "1:3", open = false } },
        title = "Walkers" },
    schema = schema_of(board_schema(nil, nil), {
        { id = "board", type = "grid", by_level = true, group = "Walkers", label = "The board (rows: . floor, # hole, ^ > v < arrows)",
            help = "The board as rows: . floor, # hole, ^ > v < arrows that turn a walker." },
        { id = "walkers", type = "list", by_level = true, group = "Walkers", label = "Walkers ({ at, dir, target, label, color })",
            help = "The walkers ({ at, dir, target, label, color })." },
        { id = "switches", type = "list", by_level = true, group = "Walkers", label = "Switches ({ at, dir, choices, turn_after })",
            help = "Switches ({ at, dir, choices, turn_after, want }): a walker entering turns its way; turn_after flips it after; want for goal = switches." },
        { id = "doors", type = "list", by_level = true, group = "Walkers", label = "Doors ({ at, open })",
            help = "Doors ({ at, open }): a shut door is not entered; a click opens or shuts it." },
        { id = "rule", type = "choice", choices = { "straight", "shortest" }, default = "straight", group = "Walkers",
            help = "straight: on the way they face, turned by arrows and switches; shortest: the shortest open way to the target." },
        { id = "at_wall", type = "choice", choices = { "reverse", "right", "left", "stop", "exit" }, default = "reverse", group = "Walkers",
            help = "What a straight walker does at a wall, a shut door or the edge (exit: it leaves off the edge; drop runs always exit)." },
        { id = "step_ms", type = "int", min = 10, default = 400, by_level = true, group = "Walkers", label = "Time a step (ms)",
            help = "How long one step takes." },
        { id = "run", type = "choice", choices = { "go", "open", "drop" }, default = "go", group = "Walkers", label = "Walk on Go, from the start, or dropped in",
            help = "go: the walkers walk when Go is pressed; open: from the start; drop: a press on an entry drops the walker in there and it walks until it leaves the board." },
        { id = "entries", type = "list", by_level = true, group = "Drop", label = "Entries ({ at, dir, label })",
            help = "Run drop: the cells a walker is dropped in on, and the way it then faces (default down)." },
        { id = "drops", type = "int", min = 0, default = 0, by_level = true, group = "Drop", label = "Drops allowed (0: any)",
            help = "Run drop: once every drop is used and the last has run, an unsolved puzzle is lost." },
        { id = "turn_switches", type = "bool", default = true, group = "Walkers", label = "The player turns the switches",
            help = "false: switches turn only as walkers pass them (a flip-flop run)." },
        { id = "goal", type = "choice", choices = { "arrive", "switches", "both" }, default = "arrive", by_level = true, group = "Walkers",
            label = "Solved when", help = "arrive: every walker on its target; switches: every switch facing its `want`; both." },
        { id = "go_label", type = "text", default = "Go", group = "Walkers",
            help = "The words on the Go part." },
        { id = "solid", type = "bool", default = true, group = "Walkers", label = "Walkers do not share a place",
            help = "Two walkers never stand on one place (one waits)." },
        { id = "max_steps", type = "int", min = 1, default = 200, group = "Walkers",
            help = "After this many steps a run fails." },
        { id = "fail_text", type = "text", group = "Walkers", label = "Said when a run fails",
            help = "Said when a run fails." },
        { id = "colors", type = "list", group = "Looks", label = "Colors: floor, switch, door shut, target",
            help = "Colors of the floor, a switch, a shut door and a target." },
    }, rules_schema()),
    expand = function(o)
        local rows, cols = board_size(o, o.board)
        local colors = type(o.colors) == "table" and o.colors or {}
        local holes = {}
        for _, h in ipairs(as_list(o.holes)) do holes[#holes + 1] = h end
        local layout = {}
        entry(layout, "cell:*").color = colors[1] or "stone"
        for r, row in ipairs(rows_of(o.board)) do
            for c, t in ipairs(row) do
                local id = "cell:" .. r .. ":" .. c
                if t == "#" then holes[#holes + 1] = r .. ":" .. c
                elseif ARROW_CHARS[t] then
                    set_values(layout, id, { dir = ARROW_CHARS[t] })
                    entry(layout, id).label = t
                end
            end
        end
        local g = grid_spec(o, rows, cols)
        g.holes = holes
        local pieces, want = {}, {}
        for i, w in ipairs(as_list(o.walkers)) do
            local id = "walker:" .. tostring(w.id or i)
            local target = id_of(w.target, "cell")
            pieces[#pieces + 1] = { id = id, kind = "walker", at = id_of(w.at, "cell"), color = w.color or "red",
                label = w.label or tostring(w.id or i) }
            set_values(layout, id, { dir = dir_of(w.dir) or "right", target = target })
            if target then
                want[id] = true
                local e = entry(layout, target)
                e.color = colors[4] or "green"
                e.label = e.label or ("T" .. tostring(w.id or i))
            end
        end
        g.pieces = pieces
        local drop = o.run == "drop"
        local entries = {}
        if drop then
            for i, en in ipairs(as_list(o.entries)) do
                local id = id_of(type(en) == "table" and (en.at or en[1]) or en, "cell")
                if id then
                    entries[#entries + 1] = id
                    if type(en) == "table" and en.dir then set_values(layout, id, { dir = dir_of(en.dir) }) end
                    local e = entry(layout, id)
                    e.label = type(en) == "table" and en.label or e.label or "In"
                end
            end
            if #pieces == 0 and entries[1] then
                pieces[1] = { id = "walker:1", kind = "walker", at = entries[1], color = "red", label = "o" }
            end
        end
        local turnable, doors, wanted = {}, {}, {}
        for _, s in ipairs(as_list(o.switches)) do
            local id = id_of(s, "cell")
            local choices = s.choices or DIRS
            set_values(layout, id, { dir = dir_of(s.dir) or dir_of(choices[1]), turn_after = s.turn_after })
            local e = entry(layout, id)
            e.color = colors[2] or "sky"
            e.allowed = { dir = choices }
            if o.turn_switches ~= false then turnable[#turnable + 1] = { id = id, choices = choices } end
            if type(s) == "table" and s.want then wanted[id] = dir_of(s.want) end
        end
        for _, d in ipairs(as_list(o.doors)) do
            local id = id_of(d, "cell")
            set_values(layout, id, { open = d.open and 1 or 0 })
            doors[#doors + 1] = id
        end
        entry(layout, "cell:*").looks = { by_dir = { up = { label = "^" }, right = { label = ">" }, down = { label = "v" },
            left = { label = "<" } }, by_open = { ["0"] = { color = colors[3] or "red", label = "#" }, ["1"] = { label = "" } } }
        local takes = {}
        for _, s in ipairs(turnable) do
            takes[#takes + 1] = { take = "cycle", parts = s.id, name = "dir", values = s.choices, areas = "right_click" }
        end
        if #doors > 0 then takes[#takes + 1] = { take = "cycle", parts = doors, name = "open", values = { 0, 1 } } end
        local runner = { kind = "walkers", id = "walkers", walkers = "kind:walker", rule = o.rule, at_wall = o.at_wall,
            step_ms = o.step_ms, solid = o.solid, max_steps = o.max_steps, fail_text = o.fail_text,
            on_fail = o.run == "go" and "wrong" or "none" }
        local parts, effects = {}, {}
        if o.run == "go" then
            runner.start, runner.start_on = "event", { event = "press", part = "go" }
            parts[1] = { id = "go", x = 20, y = 440, w = 100, h = 40, look_kind = "button_face", label = o.go_label or "Go" }
            takes[#takes + 1] = { take = "press", parts = "go" }
        elseif drop then
            runner.start, runner.at_wall, runner.from_home = "never", "exit", false
            if #entries > 0 then takes[#takes + 1] = { take = "press", parts = entries } end
            effects[1] = { kind = "drop_walker", from = entries, walker = "kind:walker", runner = "walkers", drops = o.drops }
        end
        local goals = {}
        if o.goal ~= "switches" and next(want) then goals[#goals + 1] = { kind = "values", parts = want, name = "arrived" } end
        if o.goal ~= "arrive" and next(wanted) then goals[#goals + 1] = { kind = "values", parts = wanted, name = "dir" } end
        if #goals == 0 then goals[1] = { kind = "values", parts = want, name = "arrived" } end
        return finish(o, {
            structures = { g },
            parts = parts,
            takes = takes,
            effects = effects,
            runners = { runner },
            goals = goals,
            layout = layout,
        })
    end,
})
end
