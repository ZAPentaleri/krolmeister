-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: the table engine (turns, sides, dice, decks, moves, an opponent) ───
-- The structure kind `table` plays a board or card game over the puzzle's other structures: the board is their
-- places (a grid, a graph, a track...), the pieces are theirs, and each piece belongs to the side whose `kinds` hold
-- its kind. The table adds sides taking turns, dice, a spinner, a deck with hands and a pile, moves declared as
-- patterns, rules for winning, and an opponent that searches the declared moves.
--   { kind = "table", board (structure ids; default every other structure), sides = { { id, name, kinds, color,
--     control = "player" | "opponent", route, reverse, home, waiting, stock, strength, score } }, first,
--     dice = { count, faces, weights, use = "sum" | "each" }, spinner = { faces, weights },
--     deck = { cards | ranks + suits, copies, shuffle, deal, table, refill, redeal, hidden, back },
--     turn = { roll = "auto" | "button" | "none", sources, moves, again = { rolls, capture, special }, pass, no_moves },
--     moves = { { move = "place" | "step" | "jump" | "flood" | "ask" | "capture_sum" | "draw", side, pieces, when,
--                 ... } }, must_capture, win = { { kind, side, ... } }, end_when, opponent = { strength, depth, random,
--     delay_ms, budget, choose }, score = { weights }, acts = { [place] = { "draw" | "discard" | "steal" |
--     { battle = VALUE }, ... } }, battle = { win_by, lose_by, redraw, finish }, finish, on_draw, end_ms, x, y }
-- A place's `acts` run in turn when a step ends there: draw a card (under the deck's `max_hand`), give one up (the
-- mover chooses, holding more than one), take one at random from a rival holding more than one, or a battle: the
-- mover chooses a rival and a card, the rival a card; the higher card value VALUE wins, and the mover goes on by its
-- card's `win_by` value or back by the rival card's `lose_by` value.
-- The game's state is kept apart from the parts (so that the opponent can look ahead on copies of it); after every
-- move the parts are put where the state says: pieces through the structures, cards as pieces in the hands' places,
-- the turn and the sides' counts as values.
do
local K = R.kit

local TEXTS = {
    table_roll = "Roll", table_pass = "Pass", table_done = "Done", table_you = "You", table_opponent = "Opponent",
    table_your_turn = "Your turn", table_turn = "{side}'s turn", table_won = "{side} wins", table_you_won = "You win",
    table_draw = "A draw", table_rolled = "{value}", table_side = "{name}: {count}", table_deck = "{count}",
    table_draw_card = "Draw",
    table_discard = "Choose a card to give up", table_steal = "Choose whom to take a card from",
    table_attack = "Choose a rival and a card", table_defend = "Choose a card to defend with",
}
local function text(key, fill)
    local texts = R.manifest.texts
    local s = (type(texts) == "table" and texts[key]) or TEXTS[key] or key
    for k, v in pairs(fill or {}) do s = s:gsub("{" .. k .. "}", (tostring(v):gsub("%%", "%%%%"))) end
    return s
end

local INF = math.huge
local function num(v, d) return type(v) == "number" and v or d end
local function as_list(v)
    if v == nil then return {} end
    if type(v) == "table" then return v end
    return { v }
end
local function has(list, x)
    for _, v in ipairs(list or {}) do if v == x then return true end end
    return false
end
local function set_of(list)
    local out = {}
    for _, v in ipairs(as_list(list)) do out[v] = true end
    return out
end
local function copy(t)
    local out = {}
    for k, v in pairs(t) do out[k] = v end
    return out
end

local function engines(p) return p.kit and p.kit.tables end

-- ── places of a selector, as data ───────────────────────────────────────────
-- A list of place ids, "family:*" for every board place whose id begins so, "all" (or none) for the whole board.
local function places_named(E, sel)
    if sel == nil or sel == "all" or sel == "*" then return E.board end
    local out, seen = {}, {}
    for _, want in ipairs(as_list(sel)) do
        local pre = type(want) == "string" and want:match("^(.-)%*$")
        for _, id in ipairs(E.board) do
            if not seen[id] and (id == want or (pre and id:sub(1, #pre) == pre)) then
                seen[id] = true
                out[#out + 1] = id
            end
        end
    end
    return out
end

-- ── the board's geometry ────────────────────────────────────────────────────
-- Each board place's ways out (across walls never), its middle, and the place straight on past a neighbor.
local function geometry(E)
    local p = E.p
    E.adj, E.at = {}, {}
    for _, id in ipairs(E.board) do
        local info = K.place(p, id) or {}
        E.at[id] = { x = info.cx or 0, y = info.cy or 0, row = info.row, col = info.col, special = info.special,
            structure = info.structure }
        local list = {}
        for _, e in ipairs(info.adj or {}) do
            if not e.wall and E.on_board[e.to] then list[#list + 1] = { to = e.to, dir = e.dir, diag = e.diag } end
        end
        if #list == 0 and not info.adj then
            for _, to in ipairs(K.neighbors(p, id, "8")) do if E.on_board[to] then list[#list + 1] = { to = to } end end
        end
        E.adj[id] = list
    end
    E.straight_cache = {}
end

-- The place straight on from b, coming from a: b's neighbor whose way runs most nearly as a to b does.
local function straight(E, a, b)
    local key = a .. "|" .. b
    local c = E.straight_cache[key]
    if c ~= nil then return c or nil end
    local A, B = E.at[a], E.at[b]
    local dx, dy = B.x - A.x, B.y - A.y
    local len = math.sqrt(dx * dx + dy * dy)
    local best, best_cos = false, 0.95
    if len > 0 then
        for _, e in ipairs(E.adj[b] or {}) do
            if e.to ~= a then
                local C = E.at[e.to]
                local ex, ey = C.x - B.x, C.y - B.y
                local l2 = math.sqrt(ex * ex + ey * ey)
                if l2 > 0 then
                    local cos = (dx * ex + dy * ey) / (len * l2)
                    if cos > best_cos then best, best_cos = e.to, cos end
                end
            end
        end
    end
    E.straight_cache[key] = best
    return best or nil
end

-- The ways a pattern may take from a place: `dirs` (direction names), `diagonal` (corner ways of a square grid).
local function ways(E, pat, from)
    local out = {}
    local dirs = pat.dirs and set_of(pat.dirs)
    for _, e in ipairs(E.adj[from] or {}) do
        if (not e.diag or pat.diagonal) and (not dirs or (e.dir and dirs[e.dir])) then out[#out + 1] = e.to end
    end
    return out
end

-- Every line of `length` places (straight on, each counted once).
local function lines_of(E, length, diagonal)
    local out, seen = {}, {}
    local pat = { diagonal = diagonal }
    for _, a in ipairs(E.board) do
        for _, b in ipairs(ways(E, pat, a)) do
            local line = { a, b }
            local prev, cur = a, b
            while #line < length do
                local nxt = straight(E, prev, cur)
                if not nxt then break end
                line[#line + 1] = nxt
                prev, cur = cur, nxt
            end
            if #line == length then
                local sorted = copy(line)
                table.sort(sorted)
                local key = table.concat(sorted, "|")
                if not seen[key] then
                    seen[key] = true
                    out[#out + 1] = line
                end
            end
        end
    end
    return out
end

-- ── the game's state ────────────────────────────────────────────────────────
-- s = { side, order (piece ids), pos (a place, "start" waiting to come in, false gone), owner, kind, home, captured,
-- off, stock, score, books, won (cards won), color, own (flood), hands, deck, pile, discard, rolled, faces,
-- need_roll, moves_done, chain, chain_pat, passes, winner, over, draw, known, last_taker, made, pending }
-- pending: a landing place's acts under way { mover, piece, steps, at (the next step), kind (the choice awaited:
-- discard, steal, attack, defend), stat, card, target, defense }.
local COUNTS = { "captured", "off", "score", "books", "won" }
local function clone(E, s)
    local t = {}
    for k, v in pairs(s) do t[k] = v end
    t._occ = nil
    if s.pending then t.pending = copy(s.pending) end
    t.pos, t.owner, t.kind = copy(s.pos), copy(s.owner), copy(s.kind)
    for _, k in ipairs(COUNTS) do t[k] = copy(s[k]) end
    if s.stock then t.stock = copy(s.stock) end
    if s.rolled then t.rolled = copy(s.rolled) end
    if E.flood then t.color, t.own = copy(s.color), copy(s.own) end
    if E.cards then
        t.hands = {}
        for i, h in ipairs(s.hands) do t.hands[i] = copy(h) end
        t.deck, t.pile, t.discard = copy(s.deck), copy(s.pile), copy(s.discard)
        t.known = {}
        for i, k in ipairs(s.known) do t.known[i] = copy(k) end
    end
    return t
end

local function occ_of(E, s)
    if s._occ then return s._occ end
    local o = {}
    for _, piece in ipairs(s.order) do
        local at = s.pos[piece]
        if at and at ~= "start" then
            local l = o[at]
            if not l then
                l = {}
                o[at] = l
            end
            l[#l + 1] = piece
        end
    end
    s._occ = o
    return o
end

local function pieces_of(E, s, i, pat)
    local out = {}
    local kinds = pat and pat.pieces and set_of(pat.pieces)
    for _, piece in ipairs(s.order) do
        if s.owner[piece] == i and s.pos[piece] ~= false and (not kinds or kinds[s.kind[piece]]) then out[#out + 1] = piece end
    end
    return out
end

local function value_of(E, card) return E.cards[card] and E.cards[card].value end

-- ── moves ───────────────────────────────────────────────────────────────────
local function side_ok(E, pat, i)
    if pat.side == nil then return true end
    local id = E.sides[i].id
    for _, s in ipairs(as_list(pat.side)) do if s == id then return true end end
    return false
end

local function stock_left(E, s, i, pat)
    local left = s.stock and s.stock[i]
    return left == nil or left > 0
end

local function when_ok(E, s, pat, i)
    if pat.when == "stock_left" then return s.stock ~= nil and (s.stock[i] or 0) > 0 end
    if pat.when == "stock_empty" then return s.stock == nil or (s.stock[i] or 0) <= 0 end
    if type(pat.when) == "table" then return K.holds and K.holds(E.p, pat.when) end
    return true
end

-- The numbers a step may go: a number, a list, the whole roll ("roll") or each value rolled ("each").
local function steps_of(E, s, pat)
    local n = pat.n
    if n == nil then n = E.rolls and (E.each and "each" or "roll") or 1 end
    if type(n) == "number" then return { { n = n } } end
    if type(n) == "table" then
        local out = {}
        for _, v in ipairs(n) do out[#out + 1] = { n = v } end
        return out
    end
    if not s.rolled or #s.rolled == 0 then return {} end
    if n == "roll" then
        local sum = 0
        for _, v in ipairs(s.rolled) do sum = sum + v end
        return { { n = sum, use = "all" } }
    end
    local out, seen = {}, {}
    for idx, v in ipairs(s.rolled) do
        if not seen[v] then
            seen[v] = true
            out[#out + 1] = { n = v, use = idx }
        end
    end
    return out
end

-- Enemy pieces flanked from a place: in each straight way, enemies then one of the side's own.
local function flanked(E, s, i, at, pat, o)
    local out = {}
    for _, b in ipairs(ways(E, { diagonal = pat.diagonal ~= false }, at)) do
        local run, prev, cur = {}, at, b
        while cur do
            local here = o[cur]
            if not here or #here == 0 then run = nil break end
            if s.owner[here[1]] == i then break end
            for _, x in ipairs(here) do run[#run + 1] = x end
            prev, cur = cur, straight(E, prev, cur)
        end
        if run and cur and #run >= 1 then for _, x in ipairs(run) do out[#out + 1] = x end end
    end
    return out
end

-- Whether a piece may land on a place, and the enemies it takes there.
local function landing(E, s, pat, i, place, o, idx, route)
    local here = o[place]
    if not here or #here == 0 or pat.share then return true end
    if s.owner[here[1]] == i then return pat.stack == true end
    if not pat.capture then return false end
    if pat.safe then
        local safe = E.safe_sets[pat]
        if not safe then
            safe = set_of(places_named(E, pat.safe))
            E.safe_sets[pat] = safe
        end
        if safe[place] then return false end
    end
    if pat.protect and route and idx then
        for _, j in ipairs({ idx - 1, idx + 1 }) do
            local q = route[j]
            local there = q and o[q]
            if there and #there > 0 and s.owner[there[1]] == s.owner[here[1]] then return false end
        end
    end
    local out = {}
    for _, x in ipairs(here) do out[#out + 1] = x end
    return true, out
end

local GEN = {}

function GEN.place(E, s, pat, k, i, o, out)
    if not stock_left(E, s, i, pat) then return end
    for _, at in ipairs(places_named(E, pat.places)) do
        local here = o[at]
        if not here or #here == 0 then
            local flips = pat.flank and flanked(E, s, i, at, pat, o) or nil
            if not (pat.must_flank and (not flips or #flips == 0)) then
                out[#out + 1] = { move = "place", pat = k, to = at, flips = flips }
            end
        end
    end
end

local function route_step(E, s, pat, k, i, o, out, piece, st)
    local route, ix = E.route[i], E.route_ix[i]
    local at = s.pos[piece]
    local idx = at == "start" and 0 or ix[at]
    if not idx then return end
    local target = idx + st.n
    if target < 1 then return end
    local last = #route
    if pat.stop_short and target > last - pat.stop_short then target = math.max(idx, last - pat.stop_short) end
    if pat.stop_short and target == idx and at ~= "start" then
        out[#out + 1] = { move = "step", pat = k, piece = piece, from = at, to = at, use = st.use, n = 0 }
        return
    end
    if pat.block then
        local run, owner = 0, nil
        for j = idx + 1, math.min(target - 1, last) do
            local here = o[route[j]]
            local w = here and #here > 0 and s.owner[here[1]]
            if w and w ~= i then
                run = (w == owner) and run + 1 or 1
                owner = w
                if run >= pat.block then return end
            else
                run, owner = 0, nil
            end
        end
    end
    if target > last then
        if pat.bear_off and (not pat.exact or target == last + 1) then
            out[#out + 1] = { move = "step", pat = k, piece = piece, from = at, to = "off", use = st.use, n = st.n }
        end
        return
    end
    local place = route[target]
    local ok, caps = landing(E, s, pat, i, place, o, target, route)
    if ok then out[#out + 1] = { move = "step", pat = k, piece = piece, from = at, to = place, use = st.use, n = st.n, captures = caps } end
end

local function line_step(E, s, pat, k, i, o, out, piece, st)
    local at = s.pos[piece]
    if at == "start" then return end
    for _, b in ipairs(ways(E, pat, at)) do
        local prev, cur = at, b
        for d = 1, st.n do
            local here = o[cur]
            if d == st.n or pat.upto then
                local ok, caps = landing(E, s, pat, i, cur, o)
                if ok then
                    out[#out + 1] = { move = "step", pat = k, piece = piece, from = at, to = cur, use = st.use, n = d, captures = caps }
                end
            end
            if (here and #here > 0) or d == st.n then break end
            prev, cur = cur, straight(E, prev, cur)
            if not cur then break end
        end
    end
end

function GEN.step(E, s, pat, k, i, o, out)
    local steps = steps_of(E, s, pat)
    if #steps == 0 then return end
    local along = pat.along or (E.route[i] and E.routed and "route" or "links")
    for _, piece in ipairs(pieces_of(E, s, i, pat)) do
        for _, st in ipairs(steps) do
            if along == "route" then route_step(E, s, pat, k, i, o, out, piece, st)
            else line_step(E, s, pat, k, i, o, out, piece, st) end
        end
    end
end

local function jumps_from(E, s, pat, k, i, o, out, piece)
    local at = s.pos[piece]
    if not at or at == "start" then return end
    local over = pat.over or "enemy"
    for _, b in ipairs(ways(E, pat, at)) do
        local here = o[b]
        if here and #here > 0 then
            local mine = s.owner[here[1]] == i
            if over == "any" or (over == "own" and mine) or (over == "enemy" and not mine) then
                local c = straight(E, at, b)
                local there = c and o[c]
                if c and (not there or #there == 0) then
                    local caps
                    if pat.capture ~= false and not mine then caps = copy(here) end
                    out[#out + 1] = { move = "jump", pat = k, piece = piece, from = at, over = b, to = c, captures = caps }
                end
            end
        end
    end
end

function GEN.jump(E, s, pat, k, i, o, out)
    for _, piece in ipairs(pieces_of(E, s, i, pat)) do jumps_from(E, s, pat, k, i, o, out, piece) end
end

local function side_color(E, s, i)
    local home = E.home[i]
    return home and s.color[home]
end

function GEN.flood(E, s, pat, k, i, o, out)
    local forbid = pat.forbid or "both"
    local banned = {}
    if forbid ~= "none" then
        banned[side_color(E, s, i) or ""] = true
        if forbid == "both" then
            for j = 1, #E.sides do if j ~= i then banned[side_color(E, s, j) or ""] = true end end
        end
    end
    for _, c in ipairs(E.colors) do
        if not banned[c] then out[#out + 1] = { move = "flood", pat = k, color = c } end
    end
end

-- (When no other side holds a card, a side with cards draws from the deck instead.)
function GEN.ask(E, s, pat, k, i, o, out)
    local hand = s.hands[i]
    local seen = {}
    local before = #out
    for _, card in ipairs(hand) do
        local r = value_of(E, card)
        if not seen[r] then
            seen[r] = true
            for j = 1, #E.sides do
                if j ~= i and #s.hands[j] > 0 then out[#out + 1] = { move = "ask", pat = k, target = j, rank = r, card = card } end
            end
        end
    end
    if #out == before and #hand > 0 and #s.deck > 0 then out[#out + 1] = { move = "draw", pat = k } end
end

-- The sets of pile cards whose values add up to a total.
local function sums_to(E, pile, total)
    local out = {}
    local function walk(from, left, chosen)
        if left == 0 and #chosen > 0 then out[#out + 1] = copy(chosen) return end
        if left <= 0 then return end
        for j = from, #pile do
            local v = num(value_of(E, pile[j]), 0)
            if v > 0 and v <= left then
                chosen[#chosen + 1] = pile[j]
                walk(j + 1, left - v, chosen)
                chosen[#chosen] = nil
            end
        end
    end
    walk(1, total, {})
    return out
end

function GEN.capture_sum(E, s, pat, k, i, o, out)
    for _, card in ipairs(s.hands[i]) do
        local v = num(value_of(E, card), 0)
        local sets = sums_to(E, s.pile, v)
        if pat.single_first ~= false then
            local singles = {}
            for _, set in ipairs(sets) do if #set == 1 then singles[#singles + 1] = set end end
            if #singles > 0 then sets = singles end
        end
        if #sets == 0 then
            out[#out + 1] = { move = "capture_sum", pat = k, card = card, takes = {} }
        else
            for _, set in ipairs(sets) do out[#out + 1] = { move = "capture_sum", pat = k, card = card, takes = set } end
        end
    end
end

function GEN.draw(E, s, pat, k, i, o, out)
    if #s.deck > 0 then out[#out + 1] = { move = "draw", pat = k } end
end

-- ── a landing place's acts ──────────────────────────────────────────────────
local function hand_ok(E, s, i) return E.max_hand <= 0 or #s.hands[i] < E.max_hand end

local function steal_targets(E, s, i)
    local out = {}
    for j = 1, #E.sides do if j ~= i and #s.hands[j] > 1 then out[#out + 1] = j end end
    return out
end

local function battle_targets(E, s, i)
    local out = {}
    for j = 1, #E.sides do if j ~= i and #s.hands[j] > 0 then out[#out + 1] = j end end
    return out
end

-- The choices of the act awaited: a card to give up or defend with, a rival to take from, a rival and a card.
local function gen_pending(E, s)
    local pd, i, out = s.pending, s.side, {}
    if pd.kind == "discard" or pd.kind == "defend" then
        for _, card in ipairs(s.hands[i]) do out[#out + 1] = { move = pd.kind, card = card } end
    elseif pd.kind == "steal" then
        for _, j in ipairs(steal_targets(E, s, i)) do out[#out + 1] = { move = "steal", target = j } end
    elseif pd.kind == "attack" then
        for _, j in ipairs(battle_targets(E, s, i)) do
            for _, card in ipairs(s.hands[i]) do out[#out + 1] = { move = "attack", target = j, card = card } end
        end
    end
    return out
end

local function gen(E, s)
    local out = {}
    if s.over or s.need_roll then return out end
    if s.pending and s.pending.kind then return gen_pending(E, s) end
    local i = s.side
    local o = occ_of(E, s)
    if s.chain then
        local pat = E.patterns[s.chain_pat]
        local jumps = {}
        jumps_from(E, s, pat, s.chain_pat, i, o, jumps, s.chain)
        for _, m in ipairs(jumps) do if m.captures then out[#out + 1] = m end end
        if pat.chain ~= "must" or #out == 0 then out[#out + 1] = { move = "stop" } end
        return out
    end
    for k, pat in ipairs(E.patterns) do
        local fn = GEN[pat.move]
        if fn and side_ok(E, pat, i) and when_ok(E, s, pat, i) then fn(E, s, pat, k, i, o, out) end
    end
    if E.must_capture then
        local caps = {}
        for _, m in ipairs(out) do if m.captures and #m.captures > 0 then caps[#caps + 1] = m end end
        if #caps > 0 then out = caps end
    end
    if #out == 0 then return { { move = "pass", forced = true } } end
    if E.turn.pass then out[#out + 1] = { move = "pass" } end
    return out
end

-- ── rolling ─────────────────────────────────────────────────────────────────
local function faces_of(spec)
    local faces = spec.faces or 6
    if type(faces) == "number" then
        local out = {}
        for v = 1, faces do out[v] = v end
        faces = out
    end
    local weights = {}
    for j = 1, #faces do weights[j] = num(type(spec.weights) == "table" and spec.weights[j], 1) end
    return faces, weights
end

local function weighted(faces, weights)
    local total = 0
    for _, w in ipairs(weights) do total = total + w end
    local r = K.random() * total
    for j, w in ipairs(weights) do
        r = r - w
        if r < 0 then return faces[j] end
    end
    return faces[#faces]
end

local function draw_card(E, s, i)
    if #s.deck == 0 and E.recycle and s.discard and #s.discard + #s.pile > 0 then
        s.deck = s.discard
        for _, card in ipairs(s.pile) do s.deck[#s.deck + 1] = card end
        s.discard, s.pile = {}, {}
        K.shuffle(s.deck)
    end
    if #s.deck == 0 then return nil end
    local card = table.remove(s.deck)
    if i then
        local h = s.hands[i]
        h[#h + 1] = card
    end
    return card
end

-- The roll's values put into the state: rolled (what the moves use), faces (each die and the spinner, as shown).
local function set_roll(E, s, faces)
    s.faces = faces
    if E.each then s.rolled = copy(faces) else
        local sum = 0
        for _, v in ipairs(faces) do sum = sum + v end
        s.rolled = { sum }
    end
    s.roll_total = 0
    for _, v in ipairs(faces) do s.roll_total = s.roll_total + v end
    s.need_roll = false
end

local function roll_now(E, s)
    local faces = {}
    for _, src in ipairs(E.sources) do
        if src == "dice" and E.dice then
            local f, w = faces_of(E.dice)
            for _ = 1, num(E.dice.count, 1) do faces[#faces + 1] = weighted(f, w) end
        elseif src == "spinner" and E.spinner then
            local f, w = faces_of(E.spinner)
            faces[#faces + 1] = weighted(f, w)
        elseif src == "card" and E.cards then
            local card = draw_card(E, s, nil)
            if card then
                s.discard[#s.discard + 1] = card
                faces[#faces + 1] = num(value_of(E, card), 0)
            end
        end
    end
    set_roll(E, s, faces)
end

-- Every roll that may come, with its chance (at most 24, the likeliest).
local function outcomes(E, s)
    local list = { { faces = {}, p = 1, card = {} } }
    local function times(choices)
        local out = {}
        for _, a in ipairs(list) do
            for _, c in ipairs(choices) do
                local f = copy(a.faces)
                f[#f + 1] = c.v
                local cards = copy(a.card)
                if c.card then cards[#cards + 1] = c.card end
                out[#out + 1] = { faces = f, p = a.p * c.p, card = cards }
            end
        end
        list = out
    end
    for _, src in ipairs(E.sources) do
        local spec = (src == "dice" and E.dice) or (src == "spinner" and E.spinner) or nil
        if spec then
            local f, w = faces_of(spec)
            local total = 0
            for _, x in ipairs(w) do total = total + x end
            local choices = {}
            for j, v in ipairs(f) do choices[#choices + 1] = { v = v, p = w[j] / total } end
            for _ = 1, (src == "dice" and num(spec.count, 1) or 1) do times(choices) end
        elseif src == "card" and E.cards and #s.deck > 0 then
            local by, order = {}, {}
            for _, card in ipairs(s.deck) do
                local v = num(value_of(E, card), 0)
                if not by[v] then
                    by[v] = { v = v, n = 0, card = card }
                    order[#order + 1] = v
                end
                by[v].n = by[v].n + 1
            end
            local choices = {}
            for _, v in ipairs(order) do choices[#choices + 1] = { v = v, p = by[v].n / #s.deck, card = by[v].card } end
            times(choices)
        end
    end
    local merged, keys = {}, {}
    for _, o in ipairs(list) do
        local f = copy(o.faces)
        if not E.each then
            local sum = 0
            for _, v in ipairs(f) do sum = sum + v end
            f = { sum }
        else
            table.sort(f)
        end
        local key = table.concat(f, ",")
        if merged[key] then merged[key].p = merged[key].p + o.p else
            merged[key] = { faces = o.faces, p = o.p, card = o.card }
            keys[#keys + 1] = key
        end
    end
    local out = {}
    for _, key in ipairs(keys) do out[#out + 1] = merged[key] end
    table.sort(out, function(a, b) return a.p > b.p end)
    while #out > 24 do out[#out] = nil end
    local total = 0
    for _, o in ipairs(out) do total = total + o.p end
    for _, o in ipairs(out) do o.p = o.p / total end
    return out
end

local function rolled_as(E, s, o)
    local t = clone(E, s)
    for _, card in ipairs(o.card or {}) do
        for j = #t.deck, 1, -1 do
            if t.deck[j] == card then
                table.remove(t.deck, j)
                t.discard[#t.discard + 1] = card
                break
            end
        end
    end
    set_roll(E, t, copy(o.faces))
    return t
end

-- ── the game's ends ─────────────────────────────────────────────────────────
local STATS = {}
function STATS.pieces(E, s, i)
    local n = 0
    for _, piece in ipairs(s.order) do
        local at = s.pos[piece]
        if s.owner[piece] == i and at and at ~= "start" then n = n + 1 end
    end
    return n
end
function STATS.waiting(E, s, i)
    local n = 0
    for _, piece in ipairs(s.order) do if s.owner[piece] == i and s.pos[piece] == "start" then n = n + 1 end end
    return n
end
function STATS.owned(E, s, i)
    local n = 0
    if not s.own then return 0 end
    for _, id in ipairs(E.board) do if s.own[id] == i then n = n + 1 end end
    return n
end
function STATS.hand(E, s, i) return s.hands and #s.hands[i] or 0 end
function STATS.cards(E, s, i) return s.won[i] or 0 end
for _, k in ipairs({ "captured", "off", "score", "books" }) do STATS[k] = function(E, s, i) return s[k][i] or 0 end end
-- The place along its route of the side's piece furthest on.
function STATS.place(E, s, i)
    local ix = E.route_ix[i]
    if not ix then return 0 end
    local best = 0
    for _, piece in ipairs(s.order) do
        local at = s.owner[piece] == i and s.pos[piece]
        if at and at ~= "start" and (ix[at] or 0) > best then best = ix[at] end
    end
    return best
end
local STAT_ORDER = { "pieces", "waiting", "owned", "hand", "cards", "captured", "off", "score", "books", "place" }

local function stat(E, s, i, of)
    if type(of) == "table" then
        local v = 0
        for _, name in ipairs(STAT_ORDER) do if of[name] then v = v + of[name] * STATS[name](E, s, i) end end
        return v
    end
    local fn = STATS[of or "pieces"]
    return fn and fn(E, s, i) or 0
end

local function rule_side_ok(E, r, i)
    return r.side == nil or E.sides[i].id == r.side
end

local function in_line(E, s, i, r)
    local o = occ_of(E, s)
    for _, line in ipairs(E.lines[r] or {}) do
        local all = true
        for _, q in ipairs(line) do
            local here = o[q]
            if not here or #here == 0 or s.owner[here[1]] ~= i then all = false break end
        end
        if all then return true end
    end
    return false
end

local WINS = {}
function WINS.line(E, s, i, r) return in_line(E, s, i, r) end
function WINS.reach(E, s, i, r)
    local need = r.count or E.total[i]
    if r.places == "off" or r.places == nil then return (s.off[i] or 0) >= need end
    local o = occ_of(E, s)
    local n = 0
    for _, q in ipairs(places_named(E, r.places)) do
        for _, x in ipairs(o[q] or {}) do if s.owner[x] == i then n = n + 1 end end
    end
    return n >= need
end
function WINS.capture(E, s, i, r)
    if r.count == nil or r.count == "all" then
        for j = 1, #E.sides do
            if j ~= i and (STATS.pieces(E, s, j) + STATS.waiting(E, s, j) > 0 or (s.stock and (s.stock[j] or 0) > 0)) then
                return false
            end
        end
        return true
    end
    return (s.captured[i] or 0) >= r.count
end
function WINS.majority(E, s, i, r) return STATS.owned(E, s, i) * 2 > #E.board end
function WINS.score(E, s, i, r) return stat(E, s, i, r.of or "score") >= num(r.at_least, 1) end

local function end_by_most(E, s)
    for _, r in ipairs(E.win) do
        if r.kind == "most" then
            local best, who, tie = -INF, nil, false
            for i = 1, #E.sides do
                local v = stat(E, s, i, r.of)
                if v > best then best, who, tie = v, i, false elseif v == best then tie = true end
            end
            s.over = true
            if tie then s.draw = true else s.winner = who end
            return
        end
    end
    s.over, s.draw = true, true
end

local function board_full(E, s)
    local o = occ_of(E, s)
    for _, q in ipairs(E.board) do if not o[q] or #o[q] == 0 then return false end end
    return true
end

local function judge(E, s)
    if s.over then return end
    local mover = s.side
    for n = 0, #E.sides - 1 do
        local i = (mover - 1 + n) % #E.sides + 1
        for _, r in ipairs(E.win) do
            local fn = WINS[r.kind]
            if fn and rule_side_ok(E, r, i) and fn(E, s, i, r) then
                s.over, s.winner = true, i
                return
            end
        end
    end
    for _, e in ipairs(E.end_when) do
        local ended = false
        if E.turn_limit and (s.played or 0) >= E.turn_limit then ended = true
        elseif e == "board_full" then ended = board_full(E, s)
        elseif e == "deck_empty" then
            ended = E.cards ~= nil and #s.deck == 0
            for _, h in ipairs(s.hands or {}) do if #h > 0 then ended = false end end
        elseif e == "all_owned" and s.own then
            ended = true
            for _, q in ipairs(E.board) do if not s.own[q] then ended = false break end end
        elseif e == "no_moves" then ended = s.passes >= #E.sides end
        if ended then
            if E.cards and E.last_takes and s.last_taker and #s.pile > 0 then
                s.won[s.last_taker] = (s.won[s.last_taker] or 0) + #s.pile
                s.pile = {}
            end
            end_by_most(E, s)
            return
        end
    end
end

-- ── turns ───────────────────────────────────────────────────────────────────
local function books_of(E, s, i)
    if not E.book then return end
    local by, order = {}, {}
    for _, card in ipairs(s.hands[i]) do
        local r = value_of(E, card)
        if not by[r] then
            by[r] = {}
            order[#order + 1] = r
        end
        local l = by[r]
        l[#l + 1] = card
    end
    for _, r in ipairs(order) do
        if #by[r] >= E.book then
            local gone = set_of(by[r])
            local keep = {}
            for _, card in ipairs(s.hands[i]) do if not gone[card] then keep[#keep + 1] = card end end
            s.hands[i] = keep
            for _, card in ipairs(by[r]) do s.discard[#s.discard + 1] = card end
            s.books[i] = (s.books[i] or 0) + 1
            for j = 1, #E.sides do s.known[j][r] = nil end
        end
    end
end

local function turn_start(E, s)
    if not E.cards then return end
    local all_empty = true
    for _, h in ipairs(s.hands) do if #h > 0 then all_empty = false end end
    if all_empty and E.redeal and #s.deck > 0 then
        for _ = 1, E.deal do
            for n = 0, #E.sides - 1 do draw_card(E, s, (s.side - 1 + n) % #E.sides + 1) end
        end
    end
    local h = s.hands[s.side]
    if #h == 0 and E.refill > 0 then
        for _ = 1, E.refill do draw_card(E, s, s.side) end
        books_of(E, s, s.side)
    end
end

local function next_side(E, s)
    s.side = s.side % #E.sides + 1
    s.rolled, s.faces, s.moves_done, s.chain, s.chain_pat = nil, nil, 0, nil, nil
    s.need_roll = E.rolls
    turn_start(E, s)
end

local function same_side_again(E, s)
    s.rolled, s.faces, s.moves_done, s.chain, s.chain_pat = nil, nil, 0, nil, nil
    s.need_roll = E.rolls
end

local function take_piece(E, s, i, piece, how, from)
    local j = s.owner[piece]
    if how == "send_back" then s.pos[piece] = s.home[piece]
    elseif how == "swap" and from then s.pos[piece] = from
    else
        s.pos[piece] = false
        s.captured[i] = (s.captured[i] or 0) + 1
    end
    s._occ = nil
    return j
end

local function remove_card(list, card)
    for j = #list, 1, -1 do if list[j] == card then table.remove(list, j) return true end end
    return false
end

-- Runs the acts left of a landing place, in turn; true when one waits for a side's choice (pending.kind).
local function run_acts(E, t)
    local pd = t.pending
    local i = pd.mover
    if not E.cards then
        t.pending = nil
        return false
    end
    while pd.at <= #pd.steps do
        local st = pd.steps[pd.at]
        pd.at = pd.at + 1
        local kind = type(st) == "table" and (st.battle and "battle" or st.act) or st
        if kind == "draw" then
            for _ = 1, type(st) == "table" and num(st.n, 1) or 1 do
                if hand_ok(E, t, i) then draw_card(E, t, i) end
            end
        elseif kind == "discard" then
            if #t.hands[i] > 1 then pd.kind = "discard" return true end
        elseif kind == "steal" then
            if hand_ok(E, t, i) and #steal_targets(E, t, i) > 0 then pd.kind = "steal" return true end
        elseif kind == "battle" then
            if #t.hands[i] > 0 and #battle_targets(E, t, i) > 0 then
                pd.kind, pd.stat = "attack", st.battle
                return true
            end
        end
    end
    t.pending = nil
    return false
end

local function card_number(E, card, name)
    local c = E.cards[card]
    return num(c and type(c.values) == "table" and c.values[name], 0)
end

-- A battle decided: the mover's piece moved on or back along its route, both cards laid on the pile (the pile
-- before them discarded), and each side drawing again.
local function resolve(E, t, pd, info)
    local b = E.battle
    local i, j = pd.mover, pd.target
    local va, vd = card_number(E, pd.card, pd.stat), card_number(E, pd.defense, pd.stat)
    local n = 0
    if va > vd then n = card_number(E, pd.card, b.win_by) elseif va < vd then n = -card_number(E, pd.defense, b.lose_by) end
    local route, ix = E.route[i], E.route_ix[i]
    local at = t.pos[pd.piece]
    local idx = route and at and ix[at]
    local moved = 0
    if idx then
        local last = #route
        local top = last - E.stop_short
        local to
        if n > 0 and idx >= top and b.finish ~= false then to = last
        else to = math.max(1, math.min(top, idx + n)) end
        t.pos[pd.piece] = route[to]
        moved = to - idx
        t._occ = nil
    end
    for _, card in ipairs(t.pile) do t.discard[#t.discard + 1] = card end
    t.pile = { pd.card, pd.defense }
    for _ = 1, num(b.redraw, 1) do draw_card(E, t, i) end
    for _ = 1, num(b.redraw, 1) do draw_card(E, t, j) end
    info.battle = { stat = pd.stat, attacker = E.sides[i].id, defender = E.sides[j].id, attack = pd.card,
        defense = pd.defense, attack_value = va, defense_value = vd, moved = moved,
        result = (va > vd and "won") or (va < vd and "lost") or "tie" }
end

-- A choice made while a landing place's acts are under way; then the acts left, and the turn passes on.
local function apply_pending(E, t, m, info)
    local pd = t.pending
    local i = t.side
    if m.move == "discard" then
        remove_card(t.hands[i], m.card)
        t.discard[#t.discard + 1] = m.card
    elseif m.move == "steal" then
        local h = t.hands[m.target]
        local card = m.card or h[K.random(#h)]
        remove_card(h, card)
        t.hands[i][#t.hands[i] + 1] = card
        info.stolen = card
    elseif m.move == "attack" then
        remove_card(t.hands[i], m.card)
        pd.card, pd.target, pd.kind = m.card, m.target, "defend"
        t.side = m.target
        return t, info
    elseif m.move == "defend" then
        remove_card(t.hands[i], m.card)
        pd.defense = m.card
        t.side = pd.mover
        resolve(E, t, pd, info)
    end
    pd.kind = nil
    judge(E, t)
    if t.over then return t, info end
    if not run_acts(E, t) then
        next_side(E, t)
        judge(E, t)
    end
    return t, info
end

-- A move made on a copy of the state: the copy, and what happened ({ again, captured = pieces }).
local function apply(E, s, m)
    local t = clone(E, s)
    local i = t.side
    local pat = m.pat and E.patterns[m.pat] or {}
    local info = { captured = {} }
    if m.move == "pass" then
        if m.forced and not E.rolls then
            t.passes = t.passes + 1
            local lose = E.turn.no_moves == "lose"
            for _, r in ipairs(E.win) do if r.kind == "stuck" and rule_side_ok(E, r, i) then lose = true end end
            if lose and #E.sides == 2 then
                t.over, t.winner = true, i % 2 + 1
                return t, info
            elseif E.turn.no_moves == "draw" then
                t.over, t.draw = true, true
                return t, info
            end
        end
        next_side(E, t)
        judge(E, t)
        return t, info
    end
    t.passes = 0
    t.played = (t.played or 0) + 1
    if m.move == "stop" then
        next_side(E, t)
        judge(E, t)
        return t, info
    end
    if t.pending and t.pending.kind then return apply_pending(E, t, m, info) end
    if m.move == "place" then
        t.made = (t.made or 0) + 1
        local id = "+" .. t.made
        local order = copy(t.order)
        order[#order + 1] = id
        t.order, t.home = order, copy(t.home)
        t.owner[id], t.kind[id], t.pos[id], t.home[id] = i, pat.kind or E.sides[i].kinds[1], m.to, m.to
        if t.stock and t.stock[i] then t.stock[i] = t.stock[i] - 1 end
        t._occ = nil
    elseif m.move == "step" or m.move == "jump" then
        local from = t.pos[m.piece]
        for _, x in ipairs(m.captures or {}) do
            take_piece(E, t, i, x, pat.capture == true and "remove" or pat.capture, from)
            info.captured[#info.captured + 1] = x
        end
        if m.to == "off" then
            t.pos[m.piece] = false
            t.off[i] = (t.off[i] or 0) + 1
        else
            t.pos[m.piece] = m.to
            local sp = E.special[m.to]
            if sp then
                if sp.to then t.pos[m.piece] = sp.to
                elseif sp.by and E.route_ix[i][m.to] then
                    local r = E.route[i]
                    local j = math.max(1, math.min(#r, E.route_ix[i][m.to] + sp.by))
                    t.pos[m.piece] = r[j]
                end
                if sp.again then info.again = true end
            end
            local acts = not (sp and (sp.to or sp.by)) and E.acts[m.to]
            if acts and #acts > 0 then t.pending = { mover = i, piece = m.piece, steps = acts, at = 1 } end
        end
        t._occ = nil
    elseif m.move == "flood" then
        for _, q in ipairs(E.board) do if t.own[q] == i then t.color[q] = m.color end end
        local frontier = {}
        for _, q in ipairs(E.board) do if t.own[q] == i then frontier[#frontier + 1] = q end end
        while #frontier > 0 do
            local q = table.remove(frontier)
            for _, e in ipairs(E.adj[q]) do
                if not e.diag and t.own[e.to] == nil and t.color[e.to] == m.color then
                    t.own[e.to] = i
                    frontier[#frontier + 1] = e.to
                end
            end
        end
    elseif m.move == "ask" then
        local j = m.target
        local got = {}
        local keep = {}
        for _, card in ipairs(t.hands[j]) do
            if value_of(E, card) == m.rank then got[#got + 1] = card else keep[#keep + 1] = card end
        end
        t.known[i][m.rank] = true
        if #got > 0 then
            t.hands[j] = keep
            t.known[j][m.rank] = nil
            for _, card in ipairs(got) do t.hands[i][#t.hands[i] + 1] = card end
            info.again = pat.again ~= false
            info.got = #got
        elseif pat.fish ~= false then
            local card = draw_card(E, t, i)
            info.fished = card
            if card and pat.again_on_fish and value_of(E, card) == m.rank then info.again = true end
        end
        books_of(E, t, i)
    elseif m.move == "capture_sum" then
        remove_card(t.hands[i], m.card)
        if #m.takes > 0 then
            for _, card in ipairs(m.takes) do remove_card(t.pile, card) end
            t.won[i] = (t.won[i] or 0) + 1 + #m.takes
            t.last_taker = i
            info.captured = copy(m.takes)
            if #t.pile == 0 and pat.sweep ~= false then t.score[i] = (t.score[i] or 0) + num(pat.sweep, 1) end
        else
            t.pile[#t.pile + 1] = m.card
        end
    elseif m.move == "draw" then
        draw_card(E, t, i)
        books_of(E, t, i)
    end
    if m.flips and #m.flips > 0 then
        for _, x in ipairs(m.flips) do
            if pat.flank == "remove" then
                take_piece(E, t, i, x, "remove")
                info.captured[#info.captured + 1] = x
            else
                t.owner[x], t.kind[x] = i, E.sides[i].kinds[1]
            end
        end
        t._occ = nil
    end
    judge(E, t)
    if t.over then return t, info end
    if m.move == "jump" and m.captures and pat.chain then
        local more = {}
        jumps_from(E, t, pat, m.pat, i, occ_of(E, t), more, m.piece)
        local any = false
        for _, x in ipairs(more) do if x.captures then any = true end end
        if any then
            t.chain, t.chain_pat = m.piece, m.pat
            return t, info
        end
    end
    if t.pending and run_acts(E, t) then
        t.rolled = {}
        judge(E, t)
        return t, info
    end
    if m.use == "all" then t.rolled = {} elseif m.use and t.rolled then table.remove(t.rolled, m.use) end
    if E.cards and #t.hands[i] == 0 and E.refill > 0 then
        for _ = 1, E.refill do draw_card(E, t, i) end
        books_of(E, t, i)
    end
    local again = info.again
    local ag = E.turn.again or {}
    if #info.captured > 0 and ag.capture then again = true end
    if E.rolls and ag.rolls and t.roll_total and has(ag.rolls, t.roll_total) and (not t.rolled or #t.rolled == 0) then again = true end
    if again then
        same_side_again(E, t)
    elseif t.rolled and #t.rolled > 0 and E.each then
        t.moves_done = t.moves_done + 1
    else
        t.moves_done = t.moves_done + 1
        if t.moves_done >= num(E.turn.moves, 1) or E.rolls then next_side(E, t) end
    end
    judge(E, t)
    return t, info
end

-- ── the opponent ────────────────────────────────────────────────────────────
local WEIGHT_ORDER = { "pieces", "captured", "off", "owned", "books", "cards", "score", "waiting" }
local function side_value(E, s, i)
    local w = E.sides[i].score or E.score
    local v = 0
    for _, name in ipairs(WEIGHT_ORDER) do
        local wt = w[name]
        if wt and wt ~= 0 then v = v + wt * STATS[name](E, s, i) end
    end
    if (w.progress or 0) ~= 0 and E.route[i] then
        local ix = E.route_ix[i]
        local sum = 0
        for _, piece in ipairs(s.order) do
            if s.owner[piece] == i then
                local at = s.pos[piece]
                if at == false then sum = sum + #E.route[i] + 1 elseif at ~= "start" then sum = sum + (ix[at] or 0) end
            end
        end
        v = v + w.progress * sum
    end
    if (w.lines or 0) ~= 0 then
        local o = occ_of(E, s)
        for _, list in pairs(E.lines) do
            for _, line in ipairs(list) do
                local mine, theirs = 0, 0
                for _, q in ipairs(line) do
                    local here = o[q]
                    if here and #here > 0 then
                        if s.owner[here[1]] == i then mine = mine + 1 else theirs = theirs + 1 end
                    end
                end
                if theirs == 0 then v = v + w.lines * mine * mine end
            end
        end
    end
    if (w.mobility or 0) ~= 0 then
        local t = s
        if s.side ~= i then
            t = clone(E, s)
            t.side, t.need_roll, t.chain = i, false, nil
        end
        local n = 0
        for _, m in ipairs(gen(E, t)) do if m.move ~= "pass" and m.move ~= "stop" then n = n + 1 end end
        v = v + w.mobility * n
    end
    return v
end

-- (An end sooner counts for more: a win found with more depth left is the nearer one.)
local function evaluate(E, s, me, left)
    if s.over then
        if s.draw then return 0 end
        local v = 100000 + (left or 0)
        return s.winner == me and v or -v
    end
    local v = side_value(E, s, me)
    local others = math.max(1, #E.sides - 1)
    for j = 1, #E.sides do if j ~= me then v = v - side_value(E, s, j) / others end end
    return v
end

local function search(E, s, depth, me, alpha, beta, budget)
    budget.n = budget.n - 1
    if s.over or depth <= 0 or budget.n <= 0 or (s.pending and s.pending.kind) then return evaluate(E, s, me, depth) end
    if s.need_roll then
        local total = 0
        for _, o in ipairs(outcomes(E, s)) do total = total + o.p * search(E, rolled_as(E, s, o), depth, me, -INF, INF, budget) end
        return total
    end
    local moves = gen(E, s)
    local maxing = s.side == me
    local best = maxing and -INF or INF
    for _, m in ipairs(moves) do
        local v = search(E, (apply(E, s, m)), depth - 1, me, alpha, beta, budget)
        if maxing then
            if v > best then best = v end
            if best > alpha then alpha = best end
        else
            if v < best then best = v end
            if best < beta then beta = best end
        end
        if alpha >= beta then break end
    end
    return best
end

local function ask_value(E, s, i, m, strength)
    local v = 0
    for _, card in ipairs(s.hands[i]) do if value_of(E, card) == m.rank then v = v + 1 end end
    if strength >= 2 and s.known[m.target][m.rank] then v = v + 10 end
    return v
end

local function strength_of(E, i)
    local side = E.sides[i]
    local st = side.strength or E.opp.strength
    local p = E.p
    if p.easier then return 1 end
    if type(st) == "table" then st = st[p.level or ""] end
    if type(st) == "number" then return math.max(1, math.min(3, math.floor(st))) end
    local list = R.level_list and R.level_list() or {}
    if #list < 2 or not p.level then return 2 end
    local _, at = R.level_by_id(p.level)
    if not at then return 2 end
    return 1 + math.floor(2 * (at - 1) / (#list - 1) + 0.5)
end

-- A card's worth by weights of its values: a value's name, "stat" (the battle's value), "all" (every value added),
-- or "max:a,b", "min:a,b", "sum:a,b".
local function card_score(E, card, terms, stat)
    local vals = E.cards[card] and E.cards[card].values or {}
    local v = 0
    for term, w in pairs(type(terms) == "table" and terms or {}) do
        local x = 0
        if term == "stat" then x = num(vals[stat], 0)
        elseif term == "all" then
            for _, y in pairs(vals) do x = x + num(y, 0) end
        else
            local op, names = tostring(term):match("^(%a+):(.+)$")
            if op then
                local acc
                for name in names:gmatch("[^,%s]+") do
                    local y = num(vals[name], 0)
                    if acc == nil then acc = y
                    elseif op == "max" then acc = math.max(acc, y)
                    elseif op == "min" then acc = math.min(acc, y)
                    else acc = acc + y end
                end
                x = acc or 0
            else x = num(vals[term], 0) end
        end
        v = v + num(w, 0) * x
    end
    return v
end

-- The opponent's choice in a landing place's acts: the card scoring highest by its strength's weights; a rival at
-- random.
local function choose_pending(E, s, i, strength, moves)
    local pd = s.pending
    if pd.kind == "steal" then return moves[K.random(#moves)] end
    local by = E.choose[pd.kind] or {}
    local terms = by[strength] or by[#by] or by
    local target
    if pd.kind == "attack" then
        local list = battle_targets(E, s, i)
        target = list[K.random(#list)]
    end
    local best, pick = -INF, nil
    for _, m in ipairs(moves) do
        if not target or m.target == target then
            local v = card_score(E, m.card, terms, pd.stat)
            if v > best + 1e-9 then best, pick = v, m end
        end
    end
    return pick or moves[1]
end

-- The move a side would make now: searched to the strength's depth, or a random one by the strength's chance.
local function best_move(E, s, i, strength, deeper)
    local moves = gen(E, s)
    if #moves <= 1 then return moves[1] end
    strength = strength or strength_of(E, i)
    if s.pending and s.pending.kind then return choose_pending(E, s, i, strength, moves) end
    local depth = num(E.opp.depth[strength], strength) + (deeper or 0)
    local rnd = num(E.opp.random[strength], 0)
    if rnd > 0 and K.random() < rnd then return moves[K.random(#moves)] end
    if E.hidden then depth = 1 end
    local best, list = -INF, {}
    local budget = { n = num(E.opp.budget, 20000) }
    for _, m in ipairs(moves) do
        local v
        if m.move == "ask" then v = ask_value(E, s, i, m, strength)
        else v = search(E, (apply(E, s, m)), depth - 1, i, -INF, INF, budget) end
        if v > best + 1e-9 then best, list = v, { m } elseif math.abs(v - best) <= 1e-9 then list[#list + 1] = m end
    end
    return list[K.random(#list)]
end

-- ── the parts ───────────────────────────────────────────────────────────────
local function real_id(E, piece) return E.real[piece] or piece end

local function card_label(E, card)
    local c = E.cards[card]
    return c.label or tostring(c.value)
end

local function shown_count(E, s, i)
    return stat(E, s, i, E.sides[i].show or E.show)
end

local function sync(E)
    local p, s = E.p, E.s
    for _, piece in ipairs(s.order) do
        local at = s.pos[piece]
        local rid = E.real[piece]
        if rid == nil and piece:sub(1, 1) ~= "+" then rid = piece end
        if rid and (not at or at == "start") and K.where(p, rid) then K.remove(p, rid) end
    end
    for _, piece in ipairs(s.order) do
        local at = s.pos[piece]
        if at and at ~= "start" then
            local side = E.sides[s.owner[piece]]
            local rid = E.real[piece]
            if rid == nil and piece:sub(1, 1) == "+" then
                rid = K.add_piece(p, { kind = s.kind[piece], color = side.color, label = side.label, looks = side.looks }, at)
                E.real[piece], E.model[rid] = rid, piece
            else
                rid = rid or piece
                if K.where(p, rid) ~= at then K.put(p, rid, at, { force = true }) end
            end
            if K.get(p, rid, "kind") ~= s.kind[piece] then
                K.set(p, rid, "kind", s.kind[piece])
                if side.color then K.set(p, rid, "color", side.color) end
            end
        end
    end
    if E.cards then
        local where = {}
        for i, h in ipairs(s.hands) do for _, card in ipairs(h) do where[card] = { place = "cards:" .. E.sides[i].id, side = i } end end
        for _, card in ipairs(s.pile) do where[card] = { place = "pile", up = true } end
        local fight = s.pending and s.pending.kind == "defend" and s.pending.card
        if fight then where[fight] = { place = "pile", side = s.pending.mover } end
        for _, card in ipairs(E.card_order) do
            local w = where[card]
            if not w and K.where(p, card) then K.remove(p, card) end
        end
        local lists = { s.pile, { fight or nil } }
        for _, h in ipairs(s.hands) do lists[#lists + 1] = h end
        for _, list in ipairs(lists) do
            for _, card in ipairs(list) do
                local w = where[card]
                if K.where(p, card) ~= w.place then K.put(p, card, w.place, { force = true }) end
                local up = w.up or not E.hidden_side[w.side]
                local c = E.cards[card]
                K.set(p, card, "label", up and card_label(E, card) or "")
                K.set(p, card, "color", up and (c.color or "sand") or E.back)
            end
        end
        K.set(p, "deck", "count", #s.deck)
        K.set(p, "deck", "label", text("table_deck", { count = #s.deck }))
    end
    if E.flood then
        for _, q in ipairs(E.board) do
            K.set(p, q, "color", s.color[q])
            local own = s.own[q]
            K.set(p, q, "owner", own and E.sides[own].id or nil)
        end
    end
    local turn = E.sides[s.side].id
    K.set(p, E.turn_id, "turn", turn)
    K.set(p, E.turn_id, "winner", s.over and (s.draw and "draw" or E.sides[s.winner].id) or nil)
    K.set(p, E.turn_id, "rolled", s.roll_total)
    for i, side in ipairs(E.sides) do
        local id = "side:" .. side.id
        for _, name in ipairs(STAT_ORDER) do K.set(p, id, name, STATS[name](E, s, i)) end
    end
    for n, v in ipairs(s.faces or {}) do
        if n <= E.die_count then K.set(p, "die:" .. n, "value", v)
        elseif E.spinner then K.set(p, "spinner", "value", v) end
    end
end

-- ── playing for real ────────────────────────────────────────────────────────
local function summary(E, m)
    local side = E.sides[E.s.side].id
    return { side = side, move = m.move, piece = m.piece and real_id(E, m.piece), from = m.from, to = m.to, color = m.color,
        rank = m.rank, card = m.card, target = m.target and E.sides[m.target].id, takes = m.takes }
end

-- A piece the player chose: the places it may go lit (its side's readout for bearing off).
local function select_piece(E, piece, moves)
    E.ui.sel, E.ui.lit, E.ui.to = piece, {}, {}
    for _, m in ipairs(moves) do
        if m.piece == piece then
            local key = m.to == "off" and ("side:" .. E.sides[E.s.side].id) or m.to
            if not E.ui.to[key] then
                E.ui.to[key] = m
                E.ui.lit[key] = true
            end
        end
    end
end

-- Whose turn it is: the mover while a landing place's acts are under way (a rival may be choosing).
local function turn_of(s) return s.pending and s.pending.mover or s.side end

-- While the player has an act's choice to make: the cards or the rivals' hands it may click, lit.
local function light_pending(E)
    local s = E.s
    local pd = s.pending
    if not (pd and pd.kind) or E.sides[s.side].control ~= "player" then return end
    for _, m in ipairs(gen(E, s)) do
        if m.card then E.ui.lit[m.card] = true end
        if m.target and (pd.kind == "steal" or pd.kind == "attack") then E.ui.lit["cards:" .. E.sides[m.target].id] = true end
    end
end

local function after_change(E, was_side)
    local p, s = E.p, E.s
    E.ui = { lit = {}, takes = {} }
    sync(E)
    light_pending(E)
    if s.over then
        if not E.ended_at then
            E.ended_at = p.clock
            K.emit(p, "won", E.turn_id, { side = s.winner and E.sides[s.winner].id, draw = s.draw })
        end
        return
    end
    E.wait_until = p.clock + E.opp.delay_ms
    if turn_of(s) ~= was_side then K.emit(p, "turn", E.turn_id, { side = E.sides[turn_of(s)].id }) end
    if s.chain and E.sides[s.side].control == "player" then select_piece(E, s.chain, gen(E, s)) end
end

local function play(E, m)
    local p = E.p
    local was = turn_of(E.s)
    local sum = summary(E, m)
    local t, info = apply(E, E.s, m)
    E.s = t
    local caps = {}
    for _, x in ipairs(info.captured or {}) do caps[#caps + 1] = real_id(E, x) end
    sum.captured = caps
    after_change(E, was)
    if m.move == "place" and t.made then sum.piece = E.real["+" .. t.made] end
    for _, x in ipairs(caps) do K.emit(p, "capture", x, { by = sum.side }) end
    K.emit(p, "played", E.turn_id, sum)
    if info.battle then K.emit(p, "battle", E.turn_id, info.battle) end
    return true
end

local function roll(E)
    local s = E.s
    if not s.need_roll or s.over then return false end
    roll_now(E, s)
    sync(E)
    K.emit(E.p, "roll", E.turn_id, { values = copy(s.faces), side = E.sides[s.side].id })
    E.wait_until = E.p.clock + E.opp.delay_ms
    return true
end

local function legal(E, m)
    for _, x in ipairs(gen(E, E.s)) do
        local same = true
        for _, k in ipairs({ "move", "piece", "to", "color", "rank", "card", "target" }) do
            if m[k] ~= nil and x[k] ~= m[k] then same = false break end
        end
        if same and (m.takes == nil or #m.takes == #(x.takes or {})) then return x end
    end
    return nil
end

-- What the side to move may do now ({ move, piece, from, to, color, rank, card, target, takes }, real part ids).
local function moves_now(E)
    local out = {}
    for _, m in ipairs(gen(E, E.s)) do
        local t = copy(m)
        t.piece = m.piece and real_id(E, m.piece)
        out[#out + 1] = t
    end
    return out
end

-- ── the player's clicks ─────────────────────────────────────────────────────
local function player_turn(E)
    local s = E.s
    return not s.over and E.sides[s.side].control == "player"
end

-- The player's click while an act waits for a choice: a rival's hand (or a card in it) chooses the rival; a card of
-- the player's own is given up, defends, or attacks the rival chosen (or the only one).
local function click_pending(E, id, moves)
    local s, ui = E.s, E.ui
    local kind = s.pending.kind
    local holder
    if E.cards[id] then for j, h in ipairs(s.hands) do if has(h, id) then holder = j end end end
    local hand_of = id:match("^cards:(.+)$")
    local rival = (hand_of and E.ix[hand_of]) or holder
    if rival == s.side then rival = nil end
    if kind == "steal" then
        for _, m in ipairs(moves) do if rival and m.target == rival then return play(E, m) end end
        return
    end
    if rival and kind == "attack" then
        ui.target = rival
        return
    end
    if holder ~= s.side then return end
    local list = {}
    for _, m in ipairs(moves) do if m.card == id then list[#list + 1] = m end end
    if kind == "attack" then
        for _, m in ipairs(list) do if m.target == ui.target then return play(E, m) end end
        local one = list[1]
        for _, m in ipairs(list) do if m.target ~= one.target then return end end
        if one then return play(E, one) end
        return
    end
    if list[1] then return play(E, list[1]) end
end

local function click(E, id)
    local s = E.s
    if not player_turn(E) or E.ended_at then return end
    local i = s.side
    if id == "roll" then
        if s.need_roll then roll(E) end
        return
    end
    if s.need_roll then return end
    local moves = gen(E, s)
    if s.pending and s.pending.kind then return click_pending(E, id, moves) end
    if id == "pass" then
        for _, m in ipairs(moves) do if m.move == "pass" or m.move == "stop" then return play(E, m) end end
        return
    end
    if E.cards and (id == "draw" or id == "deck") then
        for _, m in ipairs(moves) do if m.move == "draw" then return play(E, m) end end
        return
    end
    local ui = E.ui
    if ui.to and ui.to[id] then return play(E, ui.to[id]) end
    local color = id:match("^color:(.+)$")
    if color then
        for _, m in ipairs(moves) do if m.move == "flood" and m.color == color then return play(E, m) end end
        return
    end
    local card = E.cards and E.cards[id] and id
    if card then
        if has(s.pile, card) then
            ui.takes[card] = not ui.takes[card] or nil
            return
        end
        local choice
        for _, m in ipairs(moves) do
            if m.card == card then
                if m.move == "ask" then
                    if not ui.target or m.target == ui.target then choice = choice or m end
                elseif m.move == "capture_sum" then
                    local want = 0
                    for _ in pairs(ui.takes) do want = want + 1 end
                    local fits = #m.takes == want
                    for _, x in ipairs(m.takes) do if not ui.takes[x] then fits = false end end
                    if fits then choice = m elseif want == 0 and not choice then choice = m end
                end
            end
        end
        if not choice then
            for _, m in ipairs(moves) do
                if m.move == "ask" and value_of(E, m.card) == value_of(E, card) and (not ui.target or m.target == ui.target) then
                    choice = m
                    break
                end
            end
        end
        if choice then return play(E, choice) end
        return
    end
    local hand_of = id:match("^cards:(.+)$")
    if hand_of and E.ix[hand_of] and E.ix[hand_of] ~= i then
        ui.target = E.ix[hand_of]
        return
    end
    local piece = E.model[id] or (s.pos[id] ~= nil and id) or nil
    if piece and s.owner[piece] == i then
        if ui.sel == piece and ui.to and ui.to[s.pos[piece]] then return play(E, ui.to[s.pos[piece]]) end
        select_piece(E, piece, moves)
        return
    end
    if id == "side:" .. E.sides[i].id then
        for _, m in ipairs(moves) do
            if m.piece and s.pos[m.piece] == "start" then return select_piece(E, m.piece, moves) end
        end
        return
    end
    local place = (piece and s.pos[piece]) or (E.on_board[id] and id)
    if place and ui.to and ui.to[place] then return play(E, ui.to[place]) end
    if place then
        for _, m in ipairs(moves) do if m.move == "place" and m.to == place then return play(E, m) end end
        if E.flood then
            for _, m in ipairs(moves) do if m.move == "flood" and m.color == s.color[place] then return play(E, m) end end
        end
    end
end

-- ── building a table as the puzzle opens ────────────────────────────────────
local function deck_cards(spec)
    local list = {}
    if type(spec.cards) == "table" then
        for _, c in ipairs(spec.cards) do
            local c2 = type(c) == "table" and c or { value = c }
            for _ = 1, num(c2.count, 1) do list[#list + 1] = c2 end
        end
    else
        local ranks = spec.ranks or { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 }
        local suits = spec.suits or { "clubs", "diamonds", "hearts", "spades" }
        for _, suit in ipairs(suits) do
            for _, r in ipairs(ranks) do
                list[#list + 1] = { value = r, suit = suit, label = tostring(r) .. string.upper(tostring(suit):sub(1, 1)) }
            end
        end
    end
    local out = {}
    for _ = 1, num(spec.copies, 1) do for _, c in ipairs(list) do out[#out + 1] = c end end
    return out
end

local function side_list(spec)
    local sides = {}
    local given = type(spec.sides) == "table" and spec.sides or { "player", "opponent" }
    for n, sd in ipairs(given) do
        local t = type(sd) == "table" and copy(sd) or { id = tostring(sd) }
        t.id = tostring(t.id or ("side" .. n))
        t.kinds = as_list(t.kinds or t.kind or t.id)
        t.control = t.control or (n == 1 and "player" or "opponent")
        if not t.name then
            t.name = (t.id == "player" and text("table_you")) or (t.id == "opponent" and text("table_opponent")) or t.id
        end
        sides[n] = t
    end
    return sides
end

local function table_places(p, spec, st)
    local a = R.area or { w = 800, h = 520 }
    if spec.deck == nil then return end
    local sides = side_list(spec)
    local others = 0
    for _, sd in ipairs(sides) do
        if sd.control == "player" then
            K.add_place(p, st, "cards:" .. sd.id, { x = 20, y = a.h - 150, w = a.w - 220, h = 90, capacity = 0, hand_of = sd.id })
        else
            K.add_place(p, st, "cards:" .. sd.id, { x = 20, y = 50 + others * 96, w = a.w - 220, h = 80, capacity = 0, hand_of = sd.id })
            others = others + 1
        end
    end
    local my = math.floor(a.h / 2) - 50
    K.add_place(p, st, "deck", { x = 20, y = my, w = 70, h = 90, capacity = 0 })
    K.add_place(p, st, "pile", { x = 100, y = my, w = a.w - 320, h = 90, capacity = 0 })
end

-- A card's piece, face down; its numbers (`values`) as part values.
local function add_card(p, E, id, c)
    K.add_piece(p, { id = id, kind = "card", value = c.value, color = E.back, label = "", w = c.w, h = c.h,
        looks = c.looks, picture = c.picture, frame = c.frame })
    for k, v in pairs(type(c.values) == "table" and c.values or {}) do K.set(p, id, k, v) end
end

local function build_engine(p, sp, st)
    local E = { p = p, spec = sp, st = st, id = st.id, real = {}, model = {}, ui = { lit = {}, takes = {} }, safe_sets = {} }
    E.turn_id = st.prefix .. ":turn"
    E.sides = side_list(sp)
    E.ix = {}
    for i, sd in ipairs(E.sides) do E.ix[sd.id] = i end
    E.player = 1
    for i, sd in ipairs(E.sides) do if sd.control == "player" then E.player = i break end end
    -- the board
    local boards = sp.board and set_of(sp.board)
    E.board, E.on_board = {}, {}
    for _, other in ipairs(p.kit.struct.list) do
        if other.kind ~= "table" and other.kind ~= "hand" and other.kind ~= "pages" and (not boards or boards[other.id]) then
            for _, id in ipairs(other.places) do
                E.board[#E.board + 1] = id
                E.on_board[id] = true
            end
        end
    end
    geometry(E)
    -- moves, rules, rolls
    E.patterns = {}
    for _, pat in ipairs(as_list(sp.moves)) do if type(pat) == "table" then E.patterns[#E.patterns + 1] = pat end end
    E.turn = type(sp.turn) == "table" and sp.turn or {}
    E.dice = type(sp.dice) == "table" and sp.dice or nil
    E.spinner = type(sp.spinner) == "table" and sp.spinner or nil
    E.each = E.dice and E.dice.use == "each" or false
    E.die_count = E.dice and num(E.dice.count, 1) or 0
    E.sources = E.turn.sources or {}
    if not E.turn.sources then
        if E.dice then E.sources[#E.sources + 1] = "dice" end
        if E.spinner then E.sources[#E.sources + 1] = "spinner" end
    end
    E.rolls = #E.sources > 0 and E.turn.roll ~= "none"
    E.must_capture = sp.must_capture == true
    E.win = {}
    for _, r in ipairs(as_list(sp.win)) do E.win[#E.win + 1] = type(r) == "table" and r or { kind = r } end
    E.lines = {}
    for _, r in ipairs(E.win) do
        if r.kind == "line" then E.lines[r] = lines_of(E, num(r.length, 3), r.diagonal ~= false) end
    end
    E.score = copy(type(sp.score) == "table" and sp.score or {})
    local d = { pieces = 1, off = 3, owned = 1, books = 3, cards = 1, score = 2, lines = next(E.lines) and 1 or 0,
        progress = 0.1 }
    for k, v in pairs(d) do if E.score[k] == nil then E.score[k] = v end end
    local o = type(sp.opponent) == "table" and sp.opponent or {}
    E.opp = { strength = o.strength, depth = o.depth or { 1, 2, 3 }, random = o.random or { 0.5, 0.2, 0 },
        delay_ms = num(o.delay_ms, 400), budget = num(o.budget, 20000) }
    E.end_ms = num(sp.end_ms, 600)
    E.turn_limit = type(sp.turn_limit) == "number" and sp.turn_limit > 0 and sp.turn_limit or nil
    -- routes and special places
    E.route, E.route_ix, E.routed = {}, {}, sp.route ~= nil
    for _, pat in ipairs(E.patterns) do if pat.along == "route" then E.routed = true end end
    for _, sd in ipairs(E.sides) do if sd.route then E.routed = true end end
    for i, sd in ipairs(E.sides) do
        local r = sd.route or sp.route
        local list
        if type(r) == "string" then
            local other = K.structure(p, r)
            list = other and copy(other.places) or {}
        elseif type(r) == "table" then list = copy(r)
        elseif E.routed then list = copy(E.board) end
        if list and sd.reverse then
            local rev = {}
            for j = #list, 1, -1 do rev[#rev + 1] = list[j] end
            list = rev
        end
        if list then
            E.route[i] = list
            E.route_ix[i] = {}
            for j, q in ipairs(list) do E.route_ix[i][q] = j end
        end
    end
    E.special = {}
    for _, q in ipairs(E.board) do
        local info = E.at[q]
        local spc = info.special
        if type(spc) == "table" then
            local other = K.structure(p, info.structure)
            local to = spc.to
            if type(to) == "number" then to = other and other.places[to]
            elseif to ~= nil and not p.kit.struct.place[to] then to = other and (other.prefix .. ":" .. tostring(to)) or nil end
            E.special[q] = { to = to, by = spc.by, again = spc.again }
        end
    end
    for _, pat in ipairs(E.patterns) do
        for q, spc in pairs(type(pat.specials) == "table" and pat.specials or {}) do E.special[q] = spc end
    end
    -- landing places' acts and battles
    E.acts = {}
    for q, list in pairs(type(sp.acts) == "table" and sp.acts or {}) do E.acts[q] = as_list(list) end
    E.battle = { win_by = "forward", lose_by = "backward", redraw = 1, finish = true }
    for k, v in pairs(type(sp.battle) == "table" and sp.battle or {}) do E.battle[k] = v end
    E.stop_short = 0
    for _, pat in ipairs(E.patterns) do E.stop_short = math.max(E.stop_short, num(pat.stop_short, 0)) end
    local wb, lb = E.battle.win_by, E.battle.lose_by
    E.choose = { attack = { { [wb] = 1 }, { stat = 1 }, { stat = 0.5, [wb] = 0.5 } },
        defend = { { [lb] = 1 }, { stat = 1 }, { stat = 0.5, [lb] = 0.5 } },
        discard = { { all = 1 }, { all = -1 }, { all = -1 } } }
    for k, v in pairs(type(o.choose) == "table" and o.choose or {}) do E.choose[k] = v end
    -- flood
    for _, pat in ipairs(E.patterns) do if pat.move == "flood" then E.flood = pat end end
    E.home = {}
    for i, sd in ipairs(E.sides) do
        E.home[i] = sd.home or (i == 1 and E.board[1]) or (i == 2 and E.board[#E.board]) or nil
    end
    if E.flood then E.colors = as_list(E.flood.colors or { "red", "green", "blue", "gold", "sea", "brick" }) end
    -- cards
    E.hidden_side = {}
    E.max_hand = 0
    if type(sp.deck) == "table" then
        local dk = sp.deck
        E.cards, E.card_order = {}, {}
        E.deal, E.refill, E.redeal = num(dk.deal, 0), num(dk.refill, 0), dk.redeal == true
        E.back = dk.back or "steel"
        E.last_takes = dk.last_takes ~= false
        E.max_hand, E.recycle = num(dk.max_hand, 0), dk.recycle == true
        for _, pat in ipairs(E.patterns) do if pat.move == "ask" then E.book = num(pat.book, 4) end end
        for n, c in ipairs(deck_cards(dk)) do
            local id = "card:" .. n
            E.cards[id] = c
            E.card_order[n] = id
            add_card(p, E, id, c)
        end
        for i, sd in ipairs(E.sides) do
            if dk.hidden ~= false and sd.control ~= "player" then E.hidden_side[i] = true end
        end
        E.hidden = next(E.hidden_side) ~= nil and E.deal > 0
    end
    E.show = sp.show or (E.cards and (E.book and "books" or "cards")) or (E.flood and "owned")
        or ((function() for _, pat in ipairs(E.patterns) do if pat.bear_off then return true end end end)() and "off") or "pieces"
    local ends = sp.end_when
    if ends == nil then
        ends = { "no_moves" }
        for _, pat in ipairs(E.patterns) do if pat.move == "place" then ends[#ends + 1] = "board_full" break end end
        if E.cards then ends[#ends + 1] = "deck_empty" end
        if E.flood then ends[#ends + 1] = "all_owned" end
    end
    E.end_when = as_list(ends)
    return E
end

-- The state as the table begins: pieces where the structures put them, waiting pieces, colors, the deal.
local function first_state(E)
    local p, sp = E.p, E.spec
    local s = { order = {}, pos = {}, owner = {}, kind = {}, home = {}, passes = 0, moves_done = 0, made = 0 }
    for _, k in ipairs(COUNTS) do s[k] = {} end
    local owner_of = {}
    for i, sd in ipairs(E.sides) do for _, k in ipairs(sd.kinds) do owner_of[k] = owner_of[k] or i end end
    for _, q in ipairs(E.board) do
        for _, piece in ipairs(K.contents(p, q)) do
            local kind = K.get(p, piece, "kind")
            local i = owner_of[kind]
            if i then
                s.order[#s.order + 1] = piece
                s.pos[piece], s.owner[piece], s.kind[piece], s.home[piece] = q, i, kind, q
            end
        end
    end
    E.total = {}
    for i, sd in ipairs(E.sides) do
        for _ = 1, num(sd.waiting, 0) do
            s.made = s.made + 1
            local id = "+" .. s.made
            s.order[#s.order + 1] = id
            s.pos[id], s.owner[id], s.kind[id], s.home[id] = "start", i, sd.kinds[1], "start"
        end
        if sd.stock then
            s.stock = s.stock or {}
            s.stock[i] = sd.stock
        end
    end
    for _, pat in ipairs(E.patterns) do
        if pat.move == "place" and pat.stock then
            s.stock = s.stock or {}
            for i = 1, #E.sides do if side_ok(E, pat, i) and s.stock[i] == nil then s.stock[i] = pat.stock end end
        end
    end
    for i = 1, #E.sides do E.total[i] = STATS.pieces(E, s, i) + STATS.waiting(E, s, i) end
    if E.flood then
        s.color, s.own = {}, {}
        local rows, letters = E.flood.rows, E.flood.letters or {}
        for _, q in ipairs(E.board) do
            local at = E.at[q]
            local c
            if type(rows) == "table" and at.row and at.col and type(rows[at.row]) == "string" then
                local ch = rows[at.row]:sub(at.col, at.col)
                c = letters[ch] or ch
            end
            s.color[q] = c or E.colors[K.random(#E.colors)]
        end
        for i = 1, #E.sides do
            local home = E.home[i]
            if home then
                s.own[home] = i
                local frontier = { home }
                while #frontier > 0 do
                    local q = table.remove(frontier)
                    for _, e in ipairs(E.adj[q]) do
                        if not e.diag and s.own[e.to] == nil and s.color[e.to] == s.color[home] then
                            s.own[e.to] = i
                            frontier[#frontier + 1] = e.to
                        end
                    end
                end
            end
        end
    end
    local first = E.spec.first
    s.side = 1
    if first == "random" then s.side = K.random(#E.sides) elseif first and E.ix[first] then s.side = E.ix[first] end
    if E.cards then
        s.hands, s.known, s.pile, s.discard = {}, {}, {}, {}
        for i = 1, #E.sides do s.hands[i], s.known[i] = {}, {} end
        s.deck = copy(E.card_order)
        if E.spec.deck.shuffle ~= false then K.shuffle(s.deck) end
        for _ = 1, E.deal do
            for n = 0, #E.sides - 1 do draw_card(E, s, (s.side - 1 + n) % #E.sides + 1) end
        end
        for _ = 1, num(E.spec.deck.table, 0) do
            local card = draw_card(E, s, nil)
            if card then s.pile[#s.pile + 1] = card end
        end
        for i = 1, #E.sides do books_of(E, s, i) end
    end
    s.need_roll = E.rolls
    return s
end

local function start(E)
    E.s = first_state(E)
    E.started = (E.started or 0) + 1
    E.ui = { lit = {}, takes = {} }
    E.ended_at, E.finished = nil, nil
    E.wait_until = E.p.clock + E.opp.delay_ms
    sync(E)
    K.emit(E.p, "turn", E.turn_id, { side = E.sides[E.s.side].id })
end

local function find(p, id)
    local T = engines(p)
    if not T then return nil end
    if id then return T.by[id] end
    return T.list[1]
end

-- A table's handle for the kit's other files and the maker: moves(), play(move), state(), roll(), best(side,
-- strength), side(), winner(), restart().
local function handle(E)
    return {
        id = E.id,
        moves = function() return moves_now(E) end,
        play = function(m)
            local x = legal(E, m)
            if not x then return false end
            return play(E, x)
        end,
        roll = function() return roll(E) end,
        best = function(side, strength)
            local i = E.ix[side or ""] or E.s.side
            if i ~= E.s.side then return nil end
            local m = best_move(E, E.s, i, strength)
            if not m then return nil end
            local t = copy(m)
            t.piece = m.piece and real_id(E, m.piece)
            return t
        end,
        state = function() return clone(E, E.s) end,
        side = function() return E.sides[E.s.side].id end,
        winner = function()
            if not E.s.over then return nil end
            return E.s.draw and "draw" or E.sides[E.s.winner].id
        end,
        restart = function() start(E) end,
    }
end

function K.table(p, id)
    local E = find(p, id)
    return E and handle(E)
end

-- ── each frame ──────────────────────────────────────────────────────────────
local function finish(E)
    local p, s = E.p, E.s
    E.finished = true
    if E.spec.finish == false then return end
    if s.draw then
        local d = E.spec.on_draw or "reset"
        if d == "solve" then K.solve(p, { table = E.id, draw = true })
        elseif d == "lose" then K.lose(p)
        elseif d == "reset" then p.reset() end
    elseif s.winner == E.player and E.sides[E.player].control == "player" then
        K.solve(p, { table = E.id, winner = E.sides[s.winner].id })
    else
        K.lose(p)
    end
end

local function tick(E)
    local p, s = E.p, E.s
    if s.over then
        if not E.finished and p.clock - (E.ended_at or p.clock) >= E.end_ms then finish(E) end
        return
    end
    if p.clock < (E.wait_until or 0) then return end
    local side = E.sides[s.side]
    if s.need_roll then
        if side.control ~= "player" or E.turn.roll ~= "button" then roll(E) end
        return
    end
    if side.control == "player" then
        local moves = gen(E, s)
        if #moves == 1 and moves[1].move == "pass" then play(E, moves[1]) end
        return
    end
    local m = best_move(E, s, s.side)
    if m then play(E, m) end
end

-- ── the structure kind, its parts and looks ─────────────────────────────────
local function readout_draw(look, on, x, y, w, h)
    local T = R.theme
    neo.draw.fill(x, y, w, h, look.color or T.surface)
    local edge = (on.selected or on.lit) and T.mark or T.control_line
    neo.draw.frame(x, y, w, h, edge, (on.selected or on.lit) and 3 or T.line_thin)
    if look.label and look.label ~= "" then
        local sx, sy = R.scene_point(x, y)
        R.text(tostring(look.label), sx + 4, sy, w - 8, h, look.size or T.text_reply, look.text_color or T.text, 0, 0, true, false)
    end
end

local function build(p, spec)
    local T = engines(p)
    local E = T and T.of_spec[spec]
    if not E or not E.s then return {} end
    local s = E.s
    local a = R.area or { w = 800, h = 520 }
    local px = num(spec.x, a.w - 180)
    local y = num(spec.y, 50)
    local out = {}
    local label
    if s.over then
        if s.draw then label = text("table_draw")
        elseif E.sides[s.winner].control == "player" then label = text("table_you_won")
        else label = text("table_won", { side = E.sides[s.winner].name }) end
    elseif s.pending and s.pending.kind and E.sides[s.side].control == "player" then label = text("table_" .. s.pending.kind)
    elseif E.sides[s.side].control == "player" then label = text("table_your_turn")
    else label = text("table_turn", { side = E.sides[s.side].name }) end
    out[#out + 1] = { id = E.turn_id, x = px, y = y, w = 170, h = 30, label = label, draw = readout_draw }
    y = y + 36
    for i, sd in ipairs(E.sides) do
        local id = "side:" .. sd.id
        out[#out + 1] = { id = id, x = px, y = y, w = 170, h = 26, draw = readout_draw, color = sd.color,
            label = text("table_side", { name = sd.name, count = shown_count(E, s, i) }) }
        y = y + 30
    end
    y = y + 6
    if E.dice then
        for n = 1, E.die_count do
            local v = s.faces and s.faces[n]
            out[#out + 1] = { id = "die:" .. n, x = px + (n - 1) * 46, y = y, w = 40, h = 40, color = E.dice.color or "sand",
                text_color = "night", label = v and text("table_rolled", { value = v }) or "", draw = readout_draw }
        end
        y = y + 46
    end
    if E.spinner then
        local v = s.faces and s.faces[E.die_count + 1]
        out[#out + 1] = { id = "spinner", x = px, y = y, w = 60, h = 60, color = E.spinner.color or "gold",
            label = v and text("table_rolled", { value = v }) or "", draw = readout_draw }
        y = y + 66
    end
    if E.rolls and E.turn.roll == "button" then
        out[#out + 1] = { id = "roll", x = px, y = y, w = 82, h = 34, label = text("table_roll"), draw = R.button_part_face }
    end
    if E.turn.pass or E.chain_may then
        out[#out + 1] = { id = "pass", x = px + 88, y = y, w = 82, h = 34, label = text(s.chain and "table_done" or "table_pass"),
            draw = R.button_part_face }
    end
    y = y + 40
    if E.flood then
        for n, c in ipairs(E.colors) do
            out[#out + 1] = { id = "color:" .. c, x = px + ((n - 1) % 4) * 42, y = y + math.floor((n - 1) / 4) * 42, w = 36, h = 36,
                color = c, label = "", draw = readout_draw }
        end
    end
    local t = p.kit.struct
    local deck = E.cards and t.place.deck
    if deck and player_turn(E) and not s.need_roll then
        for _, m in ipairs(gen(E, s)) do
            if m.move == "draw" then
                out[#out + 1] = { id = "draw", x = deck.x, y = deck.y + deck.h + 10, w = deck.w, h = 30,
                    label = text("table_draw_card"), draw = R.button_part_face }
                break
            end
        end
    end
    for _, id in ipairs(E.st.places) do
        local info = t.place[id]
        out[#out + 1] = { id = id, x = info.x, y = info.y, w = info.w, h = info.h, place = true, structure = E.st.id, draw = readout_draw,
            color = R.color(R.theme.scene_text, 22) }
    end
    return out
end

local function own_part(E, part)
    local id = part.id
    if not id then return false end
    if id == E.turn_id or id:match("^side:") or id:match("^die:") or id == "spinner" then return true end
    if id == "roll" or id == "pass" or id:match("^color:") or id:match("^cards:") then return true end
    if E.cards and (id == "draw" or id == "deck") then return true end
    if E.on_board[id] then return true end
    if E.cards and E.cards[id] then return true end
    if E.model[id] or (E.s and E.s.pos[id] ~= nil) then return true end
    return false
end

local SIDE_SCHEMA = {
    { id = "id", type = "text" }, { id = "name", type = "text" }, { id = "kinds", type = "list" },
    { id = "color", type = "text" }, { id = "label", type = "text" },
    { id = "control", type = "choice", choices = { "player", "opponent" } },
    { id = "route", type = "list" }, { id = "reverse", type = "bool", default = false }, { id = "home", type = "part" },
    { id = "waiting", type = "int", default = 0, min = 0 }, { id = "stock", type = "int", min = 0 },
    { id = "strength", type = "int", min = 1, max = 3, by_level = true }, { id = "score", type = "list" },
    { id = "show", type = "choice", choices = STAT_ORDER },
}
local MOVE_SCHEMA = {
    { id = "move", type = "choice", choices = { "place", "step", "jump", "flood", "ask", "capture_sum", "draw" } },
    { id = "side", type = "list" }, { id = "pieces", type = "list" }, { id = "when", type = "choice", choices = { "stock_left", "stock_empty" } },
    { id = "places", type = "selector" }, { id = "kind", type = "text" }, { id = "stock", type = "int", min = 0 },
    { id = "flank", type = "choice", choices = { "flip", "remove" } }, { id = "must_flank", type = "bool", default = false },
    { id = "n", type = "list" }, { id = "along", type = "choice", choices = { "links", "route" } }, { id = "dirs", type = "list" },
    { id = "diagonal", type = "bool", default = false }, { id = "upto", type = "bool", default = false },
    { id = "capture", type = "choice", choices = { "remove", "send_back", "swap" } }, { id = "stack", type = "bool", default = false },
    { id = "safe", type = "selector" }, { id = "protect", type = "bool", default = false }, { id = "block", type = "int", min = 2 },
    { id = "bear_off", type = "bool", default = false }, { id = "exact", type = "bool", default = false }, { id = "specials", type = "list" },
    { id = "over", type = "choice", choices = { "enemy", "own", "any" }, default = "enemy" },
    { id = "chain", type = "choice", choices = { "may", "must" } },
    { id = "colors", type = "list" }, { id = "forbid", type = "choice", choices = { "both", "own", "none" }, default = "both" },
    { id = "rows", type = "grid" }, { id = "letters", type = "list" },
    { id = "again", type = "bool", default = true }, { id = "fish", type = "bool", default = true },
    { id = "again_on_fish", type = "bool", default = false }, { id = "book", type = "int", default = 4, min = 2 },
    { id = "single_first", type = "bool", default = true }, { id = "sweep", type = "int", default = 1, min = 0 },
    { id = "share", type = "bool", default = false, label = "Any side's pieces may share a place (none taken)" },
    { id = "stop_short", type = "int", min = 0, label = "A step stops so many places before the route's end",
      help = "A step that would go further stops there (and a step of none stays, its place's acts again)." },
}
local WIN_SCHEMA = {
    { id = "kind", type = "choice", choices = { "line", "reach", "capture", "stuck", "most", "majority", "score" } },
    { id = "side", type = "text" }, { id = "length", type = "int", default = 3, min = 2 },
    { id = "diagonal", type = "bool", default = true }, { id = "count", type = "int", min = 1 },
    { id = "places", type = "selector" }, { id = "of", type = "choice", choices = STAT_ORDER }, { id = "at_least", type = "int" },
}

K.register("structure", "table", {
    prefix = "table",
    capacity = 0,
    places = table_places,
    build = build,
    schema = {
        { id = "id", type = "text", group = "Table", help = "The table's name, which its readouts and parts begin with." },
        { id = "board", type = "list", group = "Table", label = "Board structures (all others when empty)", help = "The structures the game is played on; none: every other structure." },
        { id = "sides", type = "list", default = { "player", "opponent" }, group = "Sides", items = SIDE_SCHEMA, help = "The sides playing: the player and the opponents, each with its pieces, color and strength." },
        { id = "first", type = "text", group = "Sides", label = "Side to move first (or random)", help = "The side that moves first, or random." },
        { id = "dice", type = "list", group = "Chance", label = "Dice (count, faces, weights, use: sum or each)", help = "The dice rolled: { count, faces, weights, use = sum or each }." },
        { id = "spinner", type = "list", group = "Chance", label = "Spinner (faces, weights)", help = "A spinner in place of dice: { faces, weights }." },
        { id = "deck", type = "list", group = "Cards", label = "Deck (cards or ranks and suits, copies, shuffle, deal, table, refill, redeal, hidden, back, last_takes, max_hand, recycle)",
          help = "A card is { value, suit, label, color, count, values = { NAME = number }, looks, picture }; max_hand: the most a hand holds by drawing; recycle: an empty deck takes the shuffled discards." },
        { id = "turn", type = "list", group = "Turns", label = "Turn (roll, sources, moves, again, pass, no_moves)", help = "What a turn is: { roll, sources, moves, again, pass, no_moves }." },
        { id = "route", type = "list", group = "Moves", label = "Route for every side (places, or a structure id)", help = "The route every side's pieces go along: places in order, or a structure's id." },
        { id = "moves", type = "list", default = {}, group = "Moves", items = MOVE_SCHEMA, help = "The moves a piece may make, as move patterns (step, jump, slide, place, capture...)." },
        { id = "must_capture", type = "bool", default = false, group = "Moves", help = "On: a side that can capture must." },
        { id = "acts", type = "list", group = "Moves", label = "Acts of landing places ({ [place] = { draw, discard, steal, { battle = VALUE } } })",
          help = "Run in turn when a step ends on the place (not when a special carries it on): draw a card (under max_hand), give one up (holding more than one), take one at random from a rival holding more than one, a battle on a card value." },
        { id = "battle", type = "list", group = "Moves", label = "Battles (win_by, lose_by, redraw, finish)",
          help = "The higher card value wins: on by the mover's card's win_by value (forward), or back by the rival's lose_by value (backward); a tie stays. Both cards go on the pile; each side draws redraw (1). finish: a battle won on the last place a step reaches goes onto the route's end." },
        { id = "win", type = "list", default = {}, group = "Winning", items = WIN_SCHEMA, help = "How a side wins: the conditions, each a winning rule of the table engine." },
        { id = "end_when", type = "list", group = "Winning", label = "The game ends (board_full, deck_empty, no_moves, all_owned)", help = "When the game ends: board_full, deck_empty, no_moves, all_owned." },
        { id = "turn_limit", type = "int", min = 0, default = 0, group = "Winning", label = "The game ends after so many moves (0: never)", help = "The game ends after so many moves; 0: never." },
        { id = "opponent", type = "list", group = "Opponent", label = "Opponent (strength 1 to 3 or by level, depth, random, delay_ms, budget, choose)",
          help = "choose = { attack, defend, discard }: for each strength 1 to 3, weights of a card's values (a name, stat, all, max:a,b, min:a,b, sum:a,b); the card scoring highest is played (or given up)." },
        { id = "score", type = "list", group = "Opponent", label = "What the opponent counts (pieces, captured, off, progress, owned, books, cards, score, lines, mobility)", help = "What the opponent counts as it weighs its moves." },
        { id = "show", type = "choice", choices = STAT_ORDER, group = "Shown", help = "What each side's readout shows." },
        { id = "finish", type = "bool", default = true, group = "Ends", label = "The player's win solves, a loss loses", help = "On: the player's win solves the puzzle and a loss loses it." },
        { id = "on_draw", type = "choice", choices = { "reset", "solve", "lose", "none" }, default = "reset", group = "Ends", help = "A drawn game: begin again, solve, lose, or nothing." },
        { id = "end_ms", type = "int", default = 600, min = 0, group = "Ends", help = "How long the end of the game is shown before its outcome, in milliseconds." },
        { id = "x", type = "number", group = "Shown", label = "Panel left", help = "The left of the sides' panel, in points." },
        { id = "y", type = "number", group = "Shown", label = "Panel top", help = "The top of the sides' panel, in points." },
    },
})

K.register("goal", "table_won", {
    schema = { { id = "side", type = "text", label = "Side (the player's when none)", help = "The side that must have won; none: the player's." }, { id = "table", type = "text", help = "The table read; none: the first." } },
    check = function(p, spec)
        local E = find(p, spec.table)
        if not E or not E.s or not E.s.over or E.s.draw then return false end
        local i = spec.side and E.ix[spec.side] or E.player
        return E.s.winner == i
    end,
})

K.register("goal", "table_over", {
    schema = { { id = "result", type = "choice", choices = { "any", "win", "loss", "draw" }, default = "any", help = "The result wanted: any end, a win, a loss or a draw." },
        { id = "table", type = "text", help = "The table read; none: the first." } },
    check = function(p, spec)
        local E = find(p, spec.table)
        if not E or not E.s or not E.s.over then return false end
        local r = spec.result or "any"
        if r == "any" then return true end
        if r == "draw" then return E.s.draw == true end
        if E.s.draw then return false end
        return (E.s.winner == E.player) == (r == "win")
    end,
})

for _, e in ipairs({ "turn", "roll", "played", "capture", "won", "battle" }) do K.add_event(e) end

K.base_hook("tables", {
    enter = function(p, m)
        local t = p.kit.struct
        p.kit.tables = nil
        if not t then return end
        local T = { list = {}, by = {}, of_spec = {} }
        for _, st in ipairs(t.list) do
            if st.kind == "table" then
                local E = build_engine(p, st.spec, st)
                for _, pat in ipairs(E.patterns) do if pat.chain == "may" or (pat.move == "jump" and pat.chain) then E.chain_may = true end end
                T.list[#T.list + 1] = E
                T.by[st.id] = E
                T.of_spec[st.spec] = E
            end
        end
        if #T.list == 0 then return end
        p.kit.tables = T
        for _, E in ipairs(T.list) do start(E) end
        p.table = handle(T.list[1])
    end,
    dress = function(p, m, out)
        local T = engines(p)
        if not T then return end
        for _, E in ipairs(T.list) do
            local sel = E.ui.sel and real_id(E, E.ui.sel)
            if E.ui.sel and E.s.pos[E.ui.sel] == "start" then sel = "side:" .. E.sides[E.s.side].id end
            for _, part in ipairs(out) do
                if own_part(E, part) then
                    if E.ui.lit[part.id] then part.lit = true end
                    if part.id == sel or E.ui.takes[part.id] or (E.ui.target and part.id == "cards:" .. E.sides[E.ui.target].id) then
                        part.selected = true
                    end
                    if not part.act and not part.in_hand then
                        local id = part.id
                        part.act = function() click(E, id) end
                    end
                end
            end
        end
    end,
    tick = function(p, ms, m)
        local T = engines(p)
        if not T then return end
        for _, E in ipairs(T.list) do tick(E) end
    end,
    reset = function(p, m)
        local T = engines(p)
        if not T then return end
        for _, E in ipairs(T.list) do
            for _, rid in pairs(E.real) do
                if p.state.parts[rid] and K.where(p, rid) then K.remove(p, rid, { quiet = true }) end
            end
            E.real, E.model = {}, {}
            if E.cards then
                for _, id in ipairs(E.card_order) do
                    local c = E.cards[id]
                    if p.state.parts[id] == nil then add_card(p, E, id, c) end
                end
            end
            start(E)
        end
    end,
})

-- ── the solver's answer: the game played ────────────────────────────────────
-- Played (R.solver.play_out): on the player's turn, the move the strongest opponent would make for the player's side
-- (the declared moves searched to that strength's depth), taken as the player takes it: the dice rolled by Roll;
-- a piece clicked (or its side's start), then its place; a place clicked to put a piece there; a color clicked to
-- flood; Pass, Draw; a rival's hand then a card to ask or attack; the cards of the pile to take, then the card
-- played; while a landing place's acts wait, the rival or the card. Otherwise it waits. A game lost or drawn that
-- begins again is played again, up to four more times, each looked into a ply deeper (up to three).
local function table_click(E, m)
    local s, out = E.s, {}
    local function click(id) out[#out + 1] = "click puzzle:" .. tostring(id) end
    local pd = s.pending and s.pending.kind
    if pd then
        if m.target and (pd == "steal" or pd == "attack") then click("cards:" .. E.sides[m.target].id) end
        if m.card and pd ~= "steal" then click(m.card) end
        return out
    end
    if m.move == "pass" or m.move == "stop" then click("pass")
    elseif m.move == "draw" then click("draw")
    elseif m.move == "flood" then click("color:" .. tostring(m.color))
    elseif m.move == "ask" then
        if m.target then click("cards:" .. E.sides[m.target].id) end
        click(m.card)
    elseif m.move == "capture_sum" then
        for _, x in ipairs(m.takes or {}) do click(x) end
        click(m.card)
    elseif m.piece and s.pos[m.piece] ~= nil then
        if s.pos[m.piece] == "start" then click("side:" .. E.sides[s.side].id) else click(real_id(E, m.piece)) end
        click(m.to == "off" and ("side:" .. E.sides[s.side].id) or m.to)
    elseif m.to then
        click(m.to)
    elseif m.card then
        click(m.card)
    end
    return out
end

local function table_answer(p, spec)
    if not (R.solver and R.solver.play_out) then return nil end
    local games
    return R.solver.play_out(p, function(pp)
        local T = engines(pp)
        local E = T and (T.of_spec[spec] or T.list[1])
        if not E or not E.s then return nil end
        local s = E.s
        -- (A game begun again after a loss or a draw that resets it is played too, up to four more times.)
        games = games or E.started
        if (E.started or 0) - (games or 0) > 4 then return nil end
        -- (A game over: waited on while it ends in the player's win; a loss or a draw ends the play.)
        if s.over then return { "wait 200" } end
        -- (An act's choice waiting on a side (a card to defend with) is that side's to make, whoever's turn it is.)
        local chooser = (s.pending and s.pending.kind) and s.side or turn_of(s)
        if pp.clock < (E.wait_until or 0) or chooser ~= E.player then return { "wait 100" } end
        if s.need_roll then
            if E.turn.roll == "button" then return { "click puzzle:roll", "wait 100" } end
            return { "wait 100" }
        end
        -- (Each game begun again is looked into a ply deeper than the last.)
        local m = best_move(E, s, E.player, 3, math.max(0, math.min(3, (E.started or 1) - (games or 1))))
        if not m then return { "wait 100" } end
        local out = table_click(E, m)
        -- (A part not yet there to click (a landing place's act still coming up): waited for.)
        local first = out[1] and out[1]:match("^click puzzle:(.+)$")
        if first and K.solve_target and not K.solve_target(first) then return { "wait 100" } end
        out[#out + 1] = "wait 100"
        return out
    end, 1500)
end
K.solve_by_structure.table = table_answer
-- (Whether the table judges a win the player can play for: a side of the player's own; otherwise the sides play
-- each other and there is nothing for the player to solve.)
K.structure_judges = K.structure_judges or {}
K.structure_judges.table = function(p, spec)
    for _, side in ipairs(type(spec.sides) == "table" and spec.sides or {}) do
        if type(side) ~= "table" or side.control ~= "opponent" then return true end
    end
    return false
end
end
