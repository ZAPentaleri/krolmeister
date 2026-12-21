-- Part of the Krolmeister Project (2019-2026).
-- ── presets: board and card games ────────────────────────────────────────────
-- neo.puzzle.board_game{ rules = ..., ... } and neo.puzzle.card_game{ rules = ..., ... }: a game against the table
-- engine's opponent (42_kit_tables.lua), from a rule set chosen from a list. Each rule set is a board (structures) and
-- a `table` structure (sides, dice, spinner or deck, move patterns, win rules); every option changes that data, and
-- the maker's layout, looks and parts apply to every place, piece and button as to any kit puzzle.
--
-- Board rule sets:
--   capture_color  a grid of colored cells; each side floods from its corner by naming a color; more than half wins
--   ring_race      pieces raced round a ring by a throw, entering from outside; landing on a rival sends it back;
--                  all round and off first wins
--   fox_geese      one fox against a flock on a cross board: the fox jumps to capture, the geese hem it in
--   monsters_cows  the same hunt on a square board with corner steps: monsters jump cows, the herd pens them
--   senet          a track of thirty in three rows by a throw of sticks: a rival alone is swapped, two together are
--                  guarded, three block; the water sends back; 1, 4 and 5 throw again; borne off past the end
--   track_race     racers along a track by spinner, cards or dice; places that carry on or back; first off wins
-- Card rule sets:
--   go_fish        ask for a rank; take every card of it, or draw; books of four; most books wins
--   scopa          capture table cards of a card's value (one card first, else a set that sums to it); clearing
--                  the table scores; most cards and points wins
-- The opponent plays its own way, at the strength the level gives (1 weakest to 3), or `strength`.
do
local K = R.kit

-- ── shared options ───────────────────────────────────────────────────────────
local function common(rules, default_rules)
    return {
        { id = "rules", type = "choice", choices = rules, default = default_rules, group = "Game", label = "Rule set", help = "The rule set the game is played by." },
        { id = "strength", type = "int", min = 1, max = 3, by_level = true, group = "Opponent",
          label = "Strength (1 weakest; none: by the level)", help = "How strong the kit's opponent plays (1 the weakest; none: by the level)." },
        { id = "first", type = "choice", choices = { "player", "opponent", "random" }, group = "Game",
          label = "Who begins (none: the rule set's)", help = "Who moves first: the player, the opponent, or by chance (none: the rule set's own)." },
        { id = "delay_ms", type = "int", min = 0, default = 400, group = "Opponent",
          label = "Pause before its move (ms)", help = "The opponent pauses so long before each of its moves." },
        { id = "x", type = "number", group = "Board", label = "Left", help = "The board's left edge." },
        { id = "y", type = "number", group = "Board", label = "Top", help = "The board's top." },
        { id = "panel_x", type = "number", group = "Board", label = "Turn panel left", help = "The left edge of the panel that shows whose turn it is." },
        { id = "panel_y", type = "number", group = "Board", label = "Turn panel top", help = "The top of the panel that shows whose turn it is." },
        { id = "on_draw", type = "choice", choices = { "reset", "solve", "lose" }, default = "reset",
          group = "Ending", label = "On a draw", help = "A drawn game: reset (played again), solve, or lose." },
        { id = "turn_limit", type = "int", min = 0, default = 0, group = "Ending",
          label = "The game ends after so many moves (0: never)", help = "The game ends after so many moves (0: never)." },
        { id = "scored", type = "bool", default = false, group = "Ending",
          label = "Scored win (played again for a better score)", help = "The game keeps a score for a win, and may be played again for a better one." },
        { id = "tutorial", type = "list", group = "Tutorial",
          label = "Demonstration steps (shown as it opens, and on Show)", help = "Steps of a demonstration, shown as it opens and on Show." },
        { id = "tutorial_ms", type = "int", min = 100, default = 900, group = "Tutorial", label = "Time a step", help = "How long each step of the demonstration takes." },
        { id = "guided", type = "bool", default = false, group = "Tutorial",
          label = "Guided game (the best move lit each turn)", help = "The best move is lit each turn (a guided game)." },
    }
end

local function with(list, more)
    local out = {}
    for _, o in ipairs(list) do out[#out + 1] = o end
    for _, o in ipairs(more) do out[#out + 1] = o end
    return out
end

local function pick(v, d) if v == nil then return d end return v end

local function range(n)
    local out = {}
    for i = 1, n do out[i] = i end
    return out
end

local YOU = { id = "player", control = "player", color = "white" }
local THEM = { id = "opponent", control = "opponent", color = "black" }
local function sides(a, b)
    local out = {}
    for n, base in ipairs({ YOU, THEM }) do
        local t = {}
        for k, v in pairs(base) do t[k] = v end
        for k, v in pairs((n == 1 and a) or b or {}) do t[k] = v end
        out[n] = t
    end
    return out
end

-- The opponent, the ending, the tutorial and the score, joined into a make definition (`m`, its table spec `t`).
local function finish_common(o, m, t, first)
    t.first = o.first or first or "player"
    t.opponent = { strength = o.strength, delay_ms = o.delay_ms, choose = o.choose }
    t.finish = true
    t.on_draw = o.on_draw
    t.turn_limit = o.turn_limit
    t.x, t.y = o.panel_x, o.panel_y
    if type(o.tutorial) == "table" and #o.tutorial > 0 then
        m.parts = m.parts or {}
        m.parts[#m.parts + 1] = { id = "show", label = "Show", x = 20, y = 470, w = 90, h = 36, look_kind = "button_face",
            takes = { "press" } }
        m.runners = m.runners or {}
        m.runners[#m.runners + 1] = { kind = "show", id = "tutorial", steps = o.tutorial, step_ms = o.tutorial_ms,
            start_on = { event = "press", part = "show" } }
    end
    if o.scored then
        m.services = m.services or {}
        m.services.replay = { score = "var:" .. tostring(o.id or "table") .. "_score" }
    end
    return m
end

-- A throw of four two-sided sticks or kernels: the marked sides counted, none marked counting five.
local STICKS = { 1, 2, 3, 4, 5 }
local STICK_WEIGHTS = { 4, 6, 4, 1, 1 }

local function dice_of(o, count, faces, weights)
    return { count = pick(o.dice_count, count), faces = pick(o.dice_faces, faces),
        weights = pick(o.dice_weights, weights), use = "sum" }
end

-- ── board rule sets ──────────────────────────────────────────────────────────
-- Each makes the board's structures, the table spec over them, and who begins.
local BOARD = {}

-- Capture by color: a grid of colored cells (letter rows, else at random by the kit's seed); the player floods
-- from the bottom left corner, the opponent from the top right; neither may name its own color or the rival's.
function BOARD.capture_color(o)
    local rows, cols = pick(o.rows, 7), pick(o.cols, 7)
    if type(o.board) == "table" then rows, cols = #o.board, #(o.board[1] or "") end
    local size = pick(o.cell_size, 44)
    local colors = pick(o.colors, { "red", "yellow", "green", "blue", "plum", "orange" })
    local board = { kind = "grid", id = "board", rows = rows, cols = cols, cell_size = size, gap = 2,
        x = pick(o.x, 300 - cols * (size + 2) / 2), y = pick(o.y, 70) }
    local flood = { move = "flood", colors = colors, forbid = "both" }
    if type(o.board) == "table" then flood.rows, flood.letters = o.board, o.letters end
    local t = { kind = "table", board = "board",
        sides = sides({ home = "cell:" .. rows .. ":1" }, { home = "cell:1:" .. cols }),
        moves = { flood },
        win = { { kind = "majority" }, { kind = "most", of = "owned" } },
        end_when = { "all_owned", "no_moves" },
        show = "owned", score = { owned = 1 } }
    return { structures = { board, t } }, t
end

-- A track's places in rows that turn at each end (`rows` of them).
local function track_points(n, rows, x, y, size)
    local per = math.ceil(n / rows)
    local pts = {}
    for i = 1, n do
        local r = math.floor((i - 1) / per)
        local c = (i - 1) % per
        if r % 2 == 1 then c = per - 1 - c end
        pts[i] = { x + c * (size + 4) + size / 2, y + r * (size + 16) + size / 2 }
    end
    return pts
end

-- The place list of a track from place `from`, all the way round.
local function route_from(n, from)
    local out = {}
    for i = 0, n - 1 do out[#out + 1] = "track:" .. ((from - 1 + i) % n + 1) end
    return out
end

-- Pieces of two sides on the places named (one list a side).
local function side_pieces(kinds, colors, labels, places)
    local out = {}
    for s = 1, 2 do
        for i, at in ipairs(places[s]) do
            out[#out + 1] = { id = kinds[s] .. ":" .. i, kind = kinds[s], color = colors[s], label = labels[s],
                at = at }
        end
    end
    return out
end

-- A race round a ring by a throw; each side enters from outside at its own start, the opponent's across the ring,
-- goes once round and off; landing on a rival sends it back out.
function BOARD.ring_race(o)
    local n = pick(o.track_length, 16)
    local count = pick(o.pieces, 2)
    local track = { kind = "track", id = "ring", count = n, loop = true, capacity = 0, special = o.specials,
        ring = { pick(o.x, 300), pick(o.y, 270), pick(o.radius, 180) }, place_size = pick(o.cell_size, 40) }
    local half = math.floor(n / 2) + 1
    local t = { kind = "table", board = "ring",
        sides = sides({ kinds = { "mine" }, waiting = count, route = route_from(n, 1) },
            { kinds = { "theirs" }, waiting = count, route = route_from(n, half) }),
        dice = dice_of(o, 1, STICKS, STICK_WEIGHTS),
        turn = { roll = pick(o.roll, "button"), sources = { "dice" }, again = o.again and { rolls = o.again } or nil },
        moves = { { move = "step", n = "roll", along = "route", capture = pick(o.capture, "send_back"),
            bear_off = true, exact = pick(o.exact, false) } },
        win = { { kind = "reach", places = "off" } },
        show = "off", score = { off = 10, progress = 1, waiting = -2 } }
    return { structures = { track, t } }, t
end

-- A hunt: one side's few hunters jump the many to take them; the many win when the hunters have no move. The
-- player plays the many unless `play_as = "hunter"`.
local function hunt(o, d)
    local rows, cols = pick(o.rows, d.rows), pick(o.cols, d.cols)
    local size = pick(o.cell_size, d.size)
    local grid = { kind = "grid", id = "board", rows = rows, cols = cols, cell_size = size, gap = 4,
        mask = pick(o.mask, d.mask), x = pick(o.x, 300 - cols * (size + 4) / 2), y = pick(o.y, 60) }
    grid.pieces = side_pieces({ d.hunter, d.herd }, { "red", "white" }, { d.hunter_label, "" },
        { pick(o.hunters_at, d.hunters_at), pick(o.herd_at, d.herd_at) })
    local me_hunter = o.play_as == "hunter"
    local hunter_id = me_hunter and "player" or "opponent"
    local herd_id = me_hunter and "opponent" or "player"
    local hunter = { id = hunter_id, control = hunter_id, name = d.hunter_name, kinds = { d.hunter }, color = "red",
        score = { captured = 5, mobility = 1 } }
    local herd = { id = herd_id, control = herd_id, name = d.herd_name, kinds = { d.herd }, color = "white",
        score = { pieces = 5, progress = 0 } }
    local diagonal = pick(o.diagonal, d.diagonal)
    local t = { kind = "table", board = "board",
        sides = me_hunter and { hunter, herd } or { herd, hunter },
        moves = {
            { move = "step", side = hunter_id, pieces = { d.hunter }, diagonal = diagonal },
            { move = "jump", side = hunter_id, pieces = { d.hunter }, over = "enemy", capture = "remove",
              chain = pick(o.chain, "may"), diagonal = diagonal },
            { move = "step", side = herd_id, pieces = { d.herd }, diagonal = diagonal,
              dirs = pick(o.herd_dirs, d.herd_dirs) },
        },
        must_capture = pick(o.must_capture, false),
        win = { { kind = "capture", side = hunter_id, count = pick(o.hunters_win, d.hunters_win) },
            { kind = "stuck", side = hunter_id } },
        end_when = { "no_moves" },
        show = "pieces" }
    return { structures = { grid, t } }, t, d.herd_first and herd_id or hunter_id
end

local function places_in(rows)
    local out = {}
    for _, rc in ipairs(rows) do
        for c = rc[2], rc[3] do out[#out + 1] = "cell:" .. rc[1] .. ":" .. c end
    end
    return out
end

function BOARD.fox_geese(o)
    return hunt(o, { rows = 7, cols = 7, size = 46, diagonal = false, hunter = "fox", herd = "goose",
        hunter_name = "Fox", herd_name = "Geese", hunter_label = "F", herd_first = true,
        mask = { "  ###  ", "  ###  ", "#######", "#######", "#######", "  ###  ", "  ###  " },
        hunters_at = { "cell:3:4" },
        herd_at = places_in({ { 5, 1, 7 }, { 6, 3, 5 }, { 7, 3, 5 } }),
        herd_dirs = { "up", "left", "right" }, hunters_win = 6 })
end

function BOARD.monsters_cows(o)
    return hunt(o, { rows = 5, cols = 5, size = 64, diagonal = true, hunter = "monster", herd = "cow",
        hunter_name = "Monsters", herd_name = "Cows", hunter_label = "M", herd_first = true,
        hunters_at = { "cell:1:2", "cell:1:4" },
        herd_at = places_in({ { 4, 1, 5 }, { 5, 1, 5 } }),
        herd_dirs = { "up", "left", "right", "up_left", "up_right" }, hunters_win = 5 })
end

-- Senet: thirty places in three rows that turn at each end; the sides' pieces alternate on the first places.
function BOARD.senet(o)
    local n = 30
    local count = pick(o.pieces, 5)
    local size = pick(o.cell_size, 44)
    local track = { kind = "track", id = "senet", capacity = 1, place_size = size,
        special = pick(o.specials, { [27] = { to = 15 } }),
        points = track_points(n, 3, pick(o.x, 300 - 10 * (size + 4) / 2), pick(o.y, 120), size) }
    local starts = { {}, {} }
    for i = 1, count do
        starts[1][i] = "track:" .. (2 * i - 1)
        starts[2][i] = "track:" .. (2 * i)
    end
    track.pieces = side_pieces({ "cone", "spool" }, { "white", "black" }, { "", "" }, starts)
    local route = route_from(n, 1)
    local t = { kind = "table", board = "senet",
        sides = sides({ kinds = { "cone" }, route = route }, { kinds = { "spool" }, route = route }),
        dice = dice_of(o, 1, STICKS, STICK_WEIGHTS),
        turn = { roll = pick(o.roll, "button"), sources = { "dice" }, again = { rolls = pick(o.again, { 1, 4, 5 }) } },
        moves = { { move = "step", n = "roll", along = "route", capture = pick(o.capture, "swap"),
            protect = pick(o.protect, true), block = pick(o.block, 3), bear_off = true,
            exact = pick(o.exact, false) } },
        win = { { kind = "reach", places = "off" } },
        show = "off", score = { off = 10, progress = 1 } }
    return { structures = { track, t } }, t
end

-- A track race: racers enter at the track's start and go off past its end, by spinner, cards or dice; the track's
-- `specials` carry a racer on or back; landing on a rival sends it back (`capture`).
function BOARD.track_race(o)
    local n = pick(o.track_length, 20)
    local size = pick(o.cell_size, 44)
    local rows = pick(o.track_rows, 2)
    local track = { kind = "track", id = "race", place_size = size, capacity = 0, special = o.specials,
        points = track_points(n, rows, pick(o.x, 300 - math.ceil(n / rows) * (size + 4) / 2), pick(o.y, 150), size) }
    local count = pick(o.pieces, 1)
    local source = pick(o.source, "spinner")
    local route = route_from(n, 1)
    local t = { kind = "table", board = "race",
        sides = sides({ kinds = { "runner" }, waiting = count, route = route },
            { kinds = { "rival" }, waiting = count, route = route }),
        turn = { roll = pick(o.roll, "button"), sources = { source == "cards" and "card" or source } },
        moves = { { move = "step", n = "roll", along = "route", capture = pick(o.capture, "send_back"),
            bear_off = true, exact = pick(o.exact, false) } },
        win = { { kind = "reach", places = "off" } },
        end_when = {},
        show = "off", score = { off = 20, progress = 1 } }
    if source == "spinner" then
        t.spinner = { faces = pick(o.spinner, { 1, 2, 3, 4 }) }
    elseif source == "dice" then
        t.dice = dice_of(o, 1, 6, nil)
    else
        local cards = {}
        for _, v in ipairs(pick(o.cards, { 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3 })) do
            cards[#cards + 1] = { value = v, label = tostring(v) }
        end
        t.deck = { cards = cards, shuffle = true, deal = 0, hidden = false }
        t.end_when = { "deck_empty" }
    end
    return { structures = { track, t } }, t
end

local BOARD_RULES = { "capture_color", "ring_race", "fox_geese", "monsters_cows", "senet", "track_race" }

local BOARD_SCHEMA = with(common(BOARD_RULES, "capture_color"), {
    { id = "rows", type = "int", min = 2, max = 20, by_level = true, group = "Board", label = "Rows", help = "How many rows the board has." },
    { id = "cols", type = "int", min = 2, max = 20, by_level = true, group = "Board", label = "Columns", help = "How many columns the board has." },
    { id = "cell_size", type = "number", min = 8, group = "Board", label = "Place size", help = "Each place's size." },
    { id = "radius", type = "number", min = 20, group = "Board", label = "Ring radius (ring race)", help = "The ring's radius (ring race)." },
    { id = "mask", type = "grid", group = "Board", label = "Board shape (text rows, a space or . a hole)", help = "The board's shape as text rows (a space or . a hole)." },
    { id = "board", type = "grid", group = "Colors", label = "Colors by cell (text rows of letters; none: at random)", help = "The color of each cell as text rows of letters (none: by chance)." },
    { id = "letters", type = "list", group = "Colors", label = "Letter to color", help = "Which color each letter of the board stands for." },
    { id = "colors", type = "list", by_level = true, group = "Colors", label = "Colors", help = "The colors the cells may be." },
    { id = "track_length", type = "int", min = 4, max = 80, by_level = true, group = "Track", label = "Places", help = "How many places the track has." },
    { id = "track_rows", type = "int", min = 1, max = 8, group = "Track", label = "Rows (track race)", help = "How many rows the track turns in (track race)." },
    { id = "pieces", type = "int", min = 1, max = 12, by_level = true, group = "Pieces", label = "Pieces a side", help = "How many pieces each side has." },
    { id = "specials", type = "list", group = "Track",
      label = "Places that carry on or back ({ [N] = { to = M } or { by = n } })", help = "Places that carry a piece on or back: { [N] = { to = M } or { by = n } }." },
    { id = "capture", type = "choice", choices = { "send_back", "swap", "remove", "none" }, group = "Pieces",
      label = "Landing on a rival", help = "Landing on a rival's piece: send_back (to its start), swap, remove, or none." },
    { id = "exact", type = "bool", group = "Track", label = "Exact throw to go off", help = "A piece goes off the end only with an exact throw." },
    { id = "source", type = "choice", choices = { "spinner", "cards", "dice" }, group = "Chance",
      label = "Moves by (track race)", help = "What a move is counted by: a spinner, cards, or dice (track race)." },
    { id = "roll", type = "choice", choices = { "button", "auto" }, group = "Chance", label = "The player throws by", help = "button: the player presses to throw; auto: thrown at once." },
    { id = "dice_count", type = "int", min = 1, max = 8, group = "Chance", label = "Dice", help = "How many dice are thrown." },
    { id = "dice_faces", type = "list", group = "Chance", label = "A die's faces (a count or a list)", help = "A die's faces: a count, or a list of values." },
    { id = "dice_weights", type = "list", group = "Chance", label = "Each face's weight", help = "How often each face comes up." },
    { id = "spinner", type = "list", group = "Chance", label = "Spinner faces", help = "The spinner's faces." },
    { id = "cards", type = "list", group = "Chance", label = "Card values (track race by cards)", help = "The card values drawn to move (track race by cards)." },
    { id = "again", type = "list", group = "Chance", label = "Throws that go again", help = "Throws that give another throw." },
    { id = "protect", type = "bool", group = "Pieces", label = "Two together are guarded (senet)", help = "Two pieces of a side together cannot be taken (senet)." },
    { id = "block", type = "int", min = 2, group = "Pieces", label = "So many together block (senet)", help = "So many pieces of a side together cannot be passed (senet)." },
    { id = "play_as", type = "choice", choices = { "herd", "hunter" }, default = "herd", group = "Hunt",
      label = "The player plays", help = "Which side the player plays: the herd or the hunters." },
    { id = "hunters_win", type = "int", min = 1, by_level = true, group = "Hunt", label = "Captures the hunters need", help = "How many captures the hunters need to win." },
    { id = "hunters_at", type = "list", group = "Hunt", label = "Hunters' places", help = "The places the hunters start on." },
    { id = "herd_at", type = "list", group = "Hunt", label = "Herd's places", help = "The places the herd starts on." },
    { id = "herd_dirs", type = "list", group = "Hunt", label = "Ways the herd may step", help = "The ways a herd piece may step." },
    { id = "diagonal", type = "bool", group = "Hunt", label = "Corner steps", help = "Pieces may step to the corners too." },
    { id = "chain", type = "choice", choices = { "may", "must", "none" }, group = "Hunt", label = "Jumps in a row", help = "Jumps in a row: may (if wanted), must (while there is one), or none." },
    { id = "must_capture", type = "bool", group = "Hunt", label = "A capture must be taken", help = "A capture that can be taken must be." },
})

local function expand_board(o)
    local opts = {}
    for k, v in pairs(o) do opts[k] = v end
    if opts.capture == "none" then opts.capture = false end
    if opts.chain == "none" then opts.chain = false end
    local build = BOARD[opts.rules] or BOARD.capture_color
    local m, t, first = build(opts)
    return finish_common(opts, m, t, first)
end

-- ── card rule sets ───────────────────────────────────────────────────────────
local CARDS = {}

local function deck_of(o, ranks, suits)
    return { ranks = pick(o.ranks, ranks), suits = pick(o.suits, suits), copies = pick(o.copies, 1), shuffle = true,
        hidden = pick(o.hidden, true) }
end

function CARDS.go_fish(o)
    local deck = deck_of(o, { "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K" },
        { "hearts", "diamonds", "clubs", "spades" })
    deck.deal = pick(o.hand, 7)
    deck.refill = 1
    local t = { kind = "table", deck = deck, sides = sides(),
        moves = { { move = "ask", again = true, fish = true, again_on_fish = pick(o.again_on_fish, true),
            book = pick(o.book, 4) } },
        win = { { kind = "most", of = "books" } },
        show = "books" }
    return { structures = { t } }, t
end

function CARDS.scopa(o)
    local deck = deck_of(o, range(10), { "coins", "cups", "swords", "clubs" })
    deck.deal = pick(o.hand, 3)
    deck.table = pick(o.table_cards, 4)
    deck.redeal = true
    deck.last_takes = pick(o.last_takes, true)
    local points = pick(o.sweep_points, 3)
    local t = { kind = "table", deck = deck, sides = sides(),
        moves = { { move = "capture_sum", single_first = pick(o.single_first, true), sweep = pick(o.sweep, 1) } },
        win = { { kind = "most", of = { cards = 1, score = points } } },
        show = "cards", score = { cards = 1, score = points } }
    return { structures = { t } }, t
end

-- A race by spinner along a track of places that act as a racer lands: draw a card, give one up, take one from a
-- rival, on to the next place of the same letter or back to the last, or a battle on one of the cards' values. In a
-- battle the higher value wins: the mover goes on by its card's `forward` or back by the rival card's `backward`.
-- A racer's step stops on the place before the end; a battle won there reaches the end, and wins.
local RACE_STATS = { "power", "skill", "speed", "wits" }
local RACE_COLORS = { "red", "blue", "green", "gold" }
local RACE_CARDS = {
    { label = "Bear", count = 4, values = { power = 13, skill = 3, speed = 6, wits = 5, forward = 5, backward = 7 } },
    { label = "Fox", count = 5, values = { power = 5, skill = 9, speed = 11, wits = 12, forward = 4, backward = 4 } },
    { label = "Owl", count = 5, values = { power = 3, skill = 8, speed = 7, wits = 14, forward = 6, backward = 3 } },
    { label = "Hare", count = 5, values = { power = 4, skill = 6, speed = 14, wits = 7, forward = 7, backward = 2 } },
    { label = "Boar", count = 5, values = { power = 12, skill = 5, speed = 8, wits = 3, forward = 3, backward = 6 } },
    { label = "Crow", count = 6, values = { power = 6, skill = 12, speed = 9, wits = 9, forward = 4, backward = 5 } },
}
local RACE_TRACK = { "s", "1", "2", "-3", "b", "t", "+4", "a", "1", "b", "-2", "4", "a", "+1", "t", "3", "e" }

-- What each letter of a place does: `act` (battle:VALUE, draw, draw:N, discard, steal, advance, back, none), its color
-- and its mark.
local function race_letters(o, stats, colors)
    local L = {
        s = { color = "sand", label = "" }, e = { color = "gold", label = "*" },
        a = { color = "white", act = "advance", label = ">" }, b = { color = "slate", act = "back", label = "<" },
        ["+"] = { act = "draw", label = "+" }, ["-"] = { act = "discard", label = "-" },
        t = { color = "plum", act = "steal", label = "?" },
    }
    for n, name in ipairs(stats) do L[tostring(n)] = { color = colors[n] or "stone", act = "battle:" .. name, label = "" } end
    for ch, d in pairs(type(o.letters) == "table" and o.letters or {}) do L[ch] = d end
    return L
end

local function card_text(c, stats)
    local nums = {}
    for _, name in ipairs(stats) do nums[#nums + 1] = tostring(c.values and c.values[name] or 0) end
    local v = c.values or {}
    return (c.label or "") .. "\n" .. table.concat(nums, " ") .. "\n+" .. tostring(v.forward or 0) .. " -" .. tostring(v.backward or 0)
end

function CARDS.battle_race(o)
    local stats = pick(o.stats, RACE_STATS)
    local colors = pick(o.stat_colors, RACE_COLORS)
    local codes = pick(o.track, RACE_TRACK)
    local L = race_letters(o, stats, colors)
    local n = #codes
    local size = pick(o.cell_size, 40)
    local track = { kind = "track", id = "race", place_size = size, capacity = 0,
        points = track_points(n, pick(o.track_rows, 2), pick(o.x, 20), pick(o.y, 140), size) }
    local acts, special, layout = {}, {}, {}
    local function first_of(letter, from, to, by)
        for k = from, to, by do if codes[k]:find(letter, 1, true) then return k end end
    end
    for k, code in ipairs(codes) do
        local steps, color, mark = {}, nil, ""
        for ch in tostring(code):gmatch(".") do
            local d = L[ch] or {}
            color = d.color or color
            mark = mark .. tostring(d.label or "")
            local act = d.act or "none"
            local stat = act:match("^battle:(.+)$")
            local draws = act:match("^draw:(%d+)$")
            if stat then steps[#steps + 1] = { battle = stat }
            elseif draws then steps[#steps + 1] = { act = "draw", n = tonumber(draws) }
            elseif act == "draw" or act == "discard" or act == "steal" then steps[#steps + 1] = act
            elseif act == "advance" then
                local to = first_of(ch, k + 1, n, 1)
                if to then special[k] = { to = to } else steps[#steps + 1] = "draw" end
            elseif act == "back" then
                special[k] = { to = first_of(ch, k - 1, 1, -1) or 1 }
            end
        end
        if #steps > 0 then acts["track:" .. k] = steps end
        layout["track:" .. k] = { color = color or "stone", label = mark }
    end
    track.special = special
    local cards = {}
    for _, c in ipairs(pick(o.cards, RACE_CARDS)) do
        local t = {}
        for key, v in pairs(c) do t[key] = v end
        t.label = c.text or card_text(c, stats)
        t.w, t.h = t.w or 64, t.h or 76
        cards[#cards + 1] = t
    end
    local names = pick(o.rivals, { "Rival 1", "Rival 2" })
    local side_specs = { { id = "player", control = "player", color = "white", kinds = { "mine" } } }
    local colors_of = { "white", "black", "red", "blue" }
    track.pieces = { { id = "mine:1", kind = "mine", color = "white", at = "track:1" } }
    for r, name in ipairs(names) do
        local kind = "rival" .. r
        side_specs[#side_specs + 1] = { id = kind, name = name, control = "opponent", color = colors_of[r + 1] or "stone",
            kinds = { kind } }
        track.pieces[#track.pieces + 1] = { id = kind .. ":1", kind = kind, color = colors_of[r + 1] or "stone", at = "track:1" }
    end
    for r = 1, #names do
        layout["cards:rival" .. r] = { x = 20 + (r - 1) * 300, y = 40, w = 290, h = 80 }
    end
    layout.deck = { x = 20, y = 140 + 2 * (size + 16) + 8 }
    layout.pile = { x = 100, y = 140 + 2 * (size + 16) + 8, w = 200 }
    local t = { kind = "table", board = "race", sides = side_specs,
        deck = { cards = cards, shuffle = true, deal = pick(o.hand, 3), hidden = pick(o.hidden, true),
            max_hand = pick(o.max_hand, 8), recycle = true },
        spinner = { faces = pick(o.spinner, { 1, 2, 3, 4, 5 }) },
        turn = { roll = pick(o.roll, "button"), sources = { "spinner" } },
        moves = { { move = "step", n = "roll", along = "route", share = true, stop_short = 1 } },
        route = route_from(n, 1),
        acts = acts,
        battle = { win_by = pick(o.win_by, "forward"), lose_by = pick(o.lose_by, "backward"), redraw = 1 },
        win = { { kind = "reach", places = { "track:" .. n }, count = 1 } },
        end_when = {},
        show = "place", score = { progress = 1, pieces = 0, cards = 0 } }
    return { structures = { track, t }, layout = layout }, t
end

local CARD_RULES = { "go_fish", "scopa", "battle_race" }

local CARD_SCHEMA = with(common(CARD_RULES, "go_fish"), {
    { id = "ranks", type = "list", group = "Deck", label = "Ranks (none: the rule set's)", help = "The cards' ranks (none: the rule set's own)." },
    { id = "suits", type = "list", group = "Deck", label = "Suits", help = "The cards' suits." },
    { id = "copies", type = "int", min = 1, max = 8, group = "Deck", label = "Copies of each card", help = "How many copies of each card are in the deck." },
    { id = "hand", type = "int", min = 1, max = 13, by_level = true, group = "Deck", label = "Cards dealt", help = "How many cards each hand is dealt." },
    { id = "table_cards", type = "int", min = 0, max = 10, group = "Deck",
      label = "Cards face up on the table (scopa)", help = "How many cards are dealt face up on the table (scopa)." },
    { id = "hidden", type = "bool", group = "Deck", label = "The opponent's hand face down", help = "The opponent's hand is face down." },
    { id = "book", type = "int", min = 2, max = 8, group = "Go fish", label = "Cards to a book", help = "How many cards of a rank make a book." },
    { id = "again_on_fish", type = "bool", group = "Go fish", label = "Drawing the rank asked goes again", help = "Drawing the rank that was asked for gives another turn." },
    { id = "single_first", type = "bool", group = "Scopa", label = "A single card of the value is taken first", help = "A single card of the value played must be taken before a sum of several." },
    { id = "sweep", type = "int", min = 0, group = "Scopa", label = "Points for clearing the table", help = "Points for clearing the table in one capture." },
    { id = "sweep_points", type = "int", min = 0, group = "Scopa", label = "A point's weight against a card won", help = "In judging the winner, each sweep point counts as so many cards won (3 by default)." },
    { id = "last_takes", type = "bool", group = "Scopa", label = "The last to capture takes what is left", help = "The last side to capture takes the cards left on the table." },
    { id = "stats", type = "list", group = "Battle race", label = "The card values battles compare",
      help = "Names of the values every card has; a place's digit 1, 2... battles on the first, second..." },
    { id = "stat_colors", type = "list", group = "Battle race", label = "The color of each value's places", help = "The color of the places that start a battle on each value." },
    { id = "cards", type = "list", group = "Battle race", label = "The deck ({ label, count, values = { NAME = n, forward, backward }, text })",
      help = "Each kind of card with how many there are and its numbers; text: what the card shows (else its label and numbers)." },
    { id = "track", type = "list", by_level = true, group = "Battle race", label = "The track, a code a place",
      help = "Each place's letters in order: 1 to 4 a battle on that value, + draw a card, - give one up, t take one from a rival, a on to the next a, b back to the last b (else the start), s the start, e the end." },
    { id = "letters", type = "list", group = "Battle race", label = "What a letter does ({ [CH] = { act, color, label } })",
      help = "act: battle:VALUE, draw, draw:N, discard, steal, advance, back or none; added to the letters above or replacing them." },
    { id = "track_rows", type = "int", min = 1, max = 6, group = "Battle race", label = "Rows the track turns in", help = "How many rows the track turns in." },
    { id = "cell_size", type = "number", min = 16, group = "Battle race", label = "Place size", help = "Each place's size." },
    { id = "max_hand", type = "int", min = 0, max = 20, group = "Battle race", label = "Most cards a hand draws up to (0: no limit)", help = "The most cards a hand may draw up to (0: no limit)." },
    { id = "rivals", type = "list", group = "Battle race", label = "The rivals' names (one a rival)", help = "The rivals' names, one a rival." },
    { id = "spinner", type = "list", group = "Battle race", label = "Spinner faces", help = "The spinner's faces." },
    { id = "roll", type = "choice", choices = { "button", "auto" }, group = "Battle race", label = "The player spins by", help = "button: the player presses to spin; auto: spun at once." },
    { id = "win_by", type = "text", group = "Battle race", label = "The value a won battle goes on by (forward)", help = "The card value a won battle moves the winner on by." },
    { id = "lose_by", type = "text", group = "Battle race", label = "The value a lost battle goes back by (backward)", help = "The card value a lost battle moves the loser back by." },
    { id = "choose", type = "list", group = "Opponent", label = "How the rivals choose cards ({ attack, defend, discard }, weights by strength)",
      help = "For each strength 1 to 3, weights of a card's values (a name, stat, all, max:a,b, min:a,b); the card scoring highest is played or given up." },
})

local function expand_cards(o)
    local build = CARDS[o.rules] or CARDS.go_fish
    local m, t = build(o)
    return finish_common(o, m, t)
end

-- ── behavior shared by both presets ──────────────────────────────────────────
-- The score of a scored win, kept in a variable for replay; the best move lit for the player in a guided game.
local function table_spec(p)
    for _, s in ipairs(p.make and p.make.structures or {}) do
        if s.kind == "table" then return s end
    end
end

local function light_best(p)
    local g = p.kit.tables_preset
    for id in pairs(g.lit) do R.part_state(p, id).lit = nil end
    g.lit = {}
    local tb = p.table
    if not tb or tb.winner() or tb.side() ~= "player" then return end
    local best = tb.best("player", 3)
    if type(best) ~= "table" then return end
    local ids = { best.piece, best.to, best.card, best.color and ("color:" .. best.color) or nil }
    for _, c in ipairs(best.takes or {}) do ids[#ids + 1] = c end
    for _, id in pairs(ids) do
        if type(id) == "string" then
            R.part_state(p, id).lit = true
            g.lit[id] = true
        end
    end
end

local function enter(p)
    p.kit.tables_preset = { lit = {} }
    local def = p.def
    K.on(p, "won", function(pp)
        local t = table_spec(pp)
        neo.var[tostring(def.id or "table") .. "_score"] = K.get(pp, "side:player", t and t.show or "pieces") or 0
    end)
    if def.guided then
        local function again(pp) pp.kit.tables_preset.dirty = true end
        K.on(p, "turn", again)
        K.on(p, "roll", again)
        K.on(p, "played", again)
        p.kit.tables_preset.dirty = true
    end
end

local function tick(p)
    local g = p.kit and p.kit.tables_preset
    if g and g.dirty and p.def.guided then
        g.dirty = false
        light_best(p)
    end
end

K.preset("board_game", { schema = BOARD_SCHEMA, expand = expand_board, enter = enter, tick = tick,
    about = "A board game played against the table's opponent, from a rule set: capture by color, a ring race, fox and geese, monsters and cows, senet, or a track race; every rule set's board, chance and rules can be changed.",
    player = "Takes turns with the opponent: throws or spins where the game asks, then clicks a piece and a lit place (or a color), until one side wins.",
    examples = { "a race game with dice or a spinner", "a hunt where one side hems the other in", "a territory game won by color",
        "an old board game with a demonstration and a guided first game" },
    start = { rules = "track_race", track_length = 12, strength = 1 } })
K.preset("card_game", { schema = CARD_SCHEMA, expand = expand_cards, enter = enter, tick = tick,
    about = "A card game played against the table's opponents, from a rule set: go fish, scopa, or a battle race (racers moved by a spinner along a track whose places deal, take and steal cards and start battles on the cards' values).",
    player = "Takes turns: asks for a rank, plays a card to capture, or spins and moves, then chooses the cards and rivals the place asks for, until the game is won.",
    examples = { "asking for cards to make sets", "capturing table cards by their sum", "a race won by card battles on a track",
        "a parlor game against two rivals" },
    start = { rules = "battle_race", strength = 1 } })
end
