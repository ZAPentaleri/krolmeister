-- Part of the Krolmeister Project (2019-2026).
-- ── presets: code, order, match and sequence ─────────────────────────────────
-- The puzzle kit's four stock kinds as presets over the base kind `make` (replacing the kinds of the same names).
-- Each expands into a `make` definition whose board is a structure of its own (`code_board`, `order_row`,
-- `match_columns`, `sequence_buttons`): the board's parts, ids and play are the stock kind's (08_puzzle_kinds.lua),
-- its options kept in the structure (`options`), so a detached puzzle plays the same. The base's other keys given
-- with a stock puzzle (goals, answers, lose, progress, wrong_on, reset, takes, effects, runners, services, more
-- structures) are its own, as in any `make` puzzle; and the board's state is shown as part values (a dial's symbol,
-- the keypad's display, the piece in each slot, the right one joined to each left one), so that goals and looks by
-- value can read it.
do
local K = R.kit

-- The stock kinds, as the puzzle kit defines them, before the presets take their names over.
local stock = {}
for _, name in ipairs({ "code", "order", "match", "sequence" }) do stock[name] = R.puzzle_kinds[name] end

local function piece_id(piece) return type(piece) == "table" and (piece.id or piece.label) or tostring(piece) end

local function symbols_of(def)
    local s = def.symbols or "0123456789"
    if type(s) == "table" then return s end
    local out = {}
    for ch in tostring(s):gmatch(".") do out[#out + 1] = ch end
    return out
end

-- ── options ─────────────────────────────────────────────────────────────────
local CODE = {
    { id = "input", type = "choice", choices = { "dials", "keys" }, default = "dials", group = "Answer", label = "Input", help = "dials: a row of dials turned to the symbols; keys: a keypad the code is typed on." },
    { id = "answer", type = "function", form = "answer", group = "Answer",
      label = "Answer (symbols in order, a list, or a function of the text and list)", help = "The code: its symbols in order as a text or a list, or a function given the text and the list that says whether it is right." },
    { id = "symbols", type = "answer", default = "0123456789", group = "Answer", label = "Symbols (a text, or a list)", help = "The symbols a dial shows or the keys offer, in order: a text (a symbol a character) or a list." },
    { id = "length", type = "int", min = 1, group = "Answer", label = "Length (blank: the answer's)", help = "How many dials or symbols the code has; blank takes the answer's length." },
    { id = "given", type = "int", default = 0, min = 0, by_level = true, group = "Answer",
      label = "Given (dials set right and fixed, or keys typed and kept)", help = "How many dials start set right and fixed (or symbols typed and kept), counted from the first." },
    { id = "try_label", type = "text", group = "Answer", label = "Try or Enter label", help = "The label of the Try button (dials) or the Enter key (keys)." },
    { id = "check", type = "choice", choices = { "try", "auto" }, default = "try", group = "Dials",
      label = "Check (try: a Try button; auto: solved once every dial is right)", help = "try: judged when Try is pressed; auto: solved as soon as every dial is right." },
    { id = "tolerance", type = "int", default = 0, min = 0, by_level = true, group = "Dials",
      label = "Tolerance (symbols off that still count)", help = "How many symbols a dial may be off and still count as right." },
    { id = "wrap", type = "bool", default = true, group = "Dials", label = "Dials go round", help = "A dial goes round from the last symbol to the first; without it, it stops at the ends." },
    { id = "turn", type = "choice", choices = { "arrows", "face", "drag" }, default = "arrows", group = "Dials", label = "Turned by", help = "arrows: up and down arrows by each dial; face: a click on the dial steps it; drag: dragged up or down." },
    { id = "reverse", type = "bool", default = false, group = "Dials", label = "Up turns back", help = "The up arrow (or a drag up) steps a dial back instead of on." },
    { id = "drag_step", type = "int", default = 24, min = 1, group = "Dials", label = "Points dragged a symbol", help = "How far a drag moves to step a dial by one symbol." },
    { id = "keys", type = "list", group = "Keys", label = "Keys (symbols, or { symbol, label, part fields })", help = "The keys: symbols, or tables of a symbol, its label and any part fields (none: the symbols)." },
    { id = "columns", type = "int", default = 3, min = 1, group = "Keys", label = "Keys a row", help = "How many keys stand in a row." },
    { id = "key_w", type = "int", default = 64, min = 1, group = "Keys", label = "Key width", help = "A key's width." },
    { id = "key_h", type = "int", default = 64, min = 1, group = "Keys", label = "Key height", help = "A key's height." },
    { id = "gap", type = "int", default = 12, min = 0, group = "Keys", label = "Between keys", help = "The space between keys." },
    { id = "display", type = "bool", default = true, group = "Keys", label = "Display", help = "A display shows what has been typed." },
    { id = "mask", type = "answer", default = false, group = "Keys", label = "Mask (a character; true: *)", help = "Each typed symbol is shown as this character (true: an asterisk); no: shown as typed." },
    { id = "clear", type = "bool", default = true, group = "Keys", label = "Clear key", help = "A Clear key that rubs out what has been typed." },
    { id = "enter", type = "function", form = "bool", group = "Keys",
      label = "Enter key (no: tried as soon as the length is typed)", help = "An Enter key tries what was typed; without one, it is tried as soon as the code's length is typed." },
}

local ORDER = {
    { id = "pieces", type = "list", group = "Pieces", label = "Pieces (labels, or { id, label, picture, shape, color })", help = "The pieces: labels, or tables with an id, label, picture, shape and color." },
    { id = "answer", type = "list", group = "Pieces", label = "Answer (ids or labels in order)", help = "The right order, by the pieces' ids or labels." },
    { id = "start", type = "list", group = "Pieces", label = "Start (piece numbers in order)", help = "The order they start in, by piece numbers; none: shuffled." },
    { id = "shuffle", type = "bool", default = true, by_level = true, group = "Pieces", label = "Shuffled (with no start)", help = "With no start, the pieces start in an order by chance." },
    { id = "given", type = "int", default = 0, min = 0, by_level = true, group = "Pieces", label = "Given (places fixed right)", help = "How many places, counted from the first, start right and cannot be moved." },
    { id = "move", type = "choice", choices = { "swap", "slide" }, default = "swap", group = "Play", label = "Move", help = "swap: two pieces clicked change places; slide: a piece is slid along the row to another place." },
    { id = "lock_right", type = "bool", default = false, by_level = true, group = "Play", label = "A piece put right stays", help = "A piece that reaches its right place stays there." },
    { id = "check", type = "choice", choices = { "auto", "try" }, default = "auto", group = "Play",
      label = "Check (auto: solved once in order; try: a Try button)", help = "auto: solved as soon as the order is right; try: judged when Try is pressed." },
    { id = "show_correct", type = "bool", default = false, by_level = true, group = "Play", label = "Right pieces show correct", help = "Pieces in their right places show the correct look." },
    { id = "piece_height", type = "int", default = 110, min = 1, group = "Play", label = "Piece height", help = "A piece's height." },
    { id = "try_label", type = "text", group = "Play", label = "Try label", help = "The label of the Try button." },
}

local MATCH = {
    { id = "left", type = "list", group = "Pairs", label = "Left (labels or pieces)", help = "The things on the left: labels, or pieces with an id, label and look." },
    { id = "right", type = "list", group = "Pairs", label = "Right (labels or pieces)", help = "The things on the right, as the left." },
    { id = "pairs", type = "list", group = "Pairs", label = "Pairs (left id = right id)", help = "The right pairs: each left id given the right id it is joined to." },
    { id = "given", type = "int", default = 0, min = 0, by_level = true, group = "Pairs", label = "Given (pairs joined at the start)", help = "How many pairs start joined, counted from the first." },
    { id = "many", type = "bool", default = false, group = "Play", label = "A right one takes several", help = "One thing on the right may be joined to several on the left." },
    { id = "on_wrong", type = "choice", choices = { "keep", "clear" }, default = "keep", group = "Play",
      label = "On a wrong pair (keep; clear: every pair not given undone)", help = "keep: a wrong pair stays until changed; clear: every pair not given is undone." },
    { id = "line_color", type = "text", default = "green", group = "Play", label = "Line color", help = "The color of the lines joining pairs." },
    { id = "line_width", type = "int", default = 3, min = 1, group = "Play", label = "Line width", help = "The width of the lines joining pairs." },
}

local SEQUENCE = {
    { id = "buttons", type = "list", group = "Steps", label = "Buttons (colors, or pieces with part fields)", help = "The buttons: colors, or pieces with an id and part fields." },
    { id = "steps", type = "list", group = "Steps", label = "Steps (button ids in order)", help = "The order to press, by the buttons' ids." },
    { id = "length", type = "int", min = 1, by_level = true, group = "Steps", label = "Length (only the first steps)", help = "Only so many of the first steps are asked for." },
    { id = "show", type = "bool", default = true, by_level = true, group = "Show", label = "Shown first", help = "The order is shown (the buttons lit in turn) before the player presses." },
    { id = "show_ms", type = "int", default = 700, min = 1, by_level = true, group = "Show", label = "Each step shown (ms)", help = "How long each step is lit as the order is shown." },
    { id = "time_ms", type = "int", min = 1, by_level = true, group = "Play", label = "Time to press them (ms)", help = "The time to press the whole order; none: no limit." },
    { id = "late_text", type = "text", group = "Play", label = "Said when the time is up", help = "What is said when the time runs out." },
    { id = "on_wrong_press", type = "choice", choices = { "restart", "flash", "fail" }, default = "restart", group = "Play",
      label = "A wrong press (restart: said, begun again; flash: the parts flash; fail: the puzzle is left)", help = "restart: said wrong, and shown or begun again; flash: the parts flash; fail: the puzzle is left." },
    { id = "tolerance", type = "int", default = 0, min = 0, by_level = true, group = "Play", label = "Wrong presses let pass", help = "How many wrong presses are let pass before one counts." },
}

-- The base's keys a stock puzzle may carry beside its board.
local BASE_KEYS = { "goals", "answers", "lose", "progress", "wrong_on", "reset", "takes", "effects", "runners", "services" }

-- ── the board's state as part values ────────────────────────────────────────
local SHOWN = {
    code = function(p)
        local def, st = p.def, p.state
        if st.dials then
            local syms = symbols_of(def)
            for i, v in ipairs(st.dials) do K.set(p, "dial:" .. i, "value", syms[v]) end
        elseif st.typed and def.display ~= false then
            K.set(p, "display", "value", table.concat(st.typed))
        end
    end,
    order = function(p)
        local pieces = p.def.pieces or {}
        for slot, at in ipairs(p.state.order or {}) do K.set(p, "slot:" .. slot, "value", piece_id(pieces[at])) end
    end,
    match = function(p)
        local right = p.def.right or {}
        for i in ipairs(p.def.left or {}) do
            local ri = p.state.joined and p.state.joined[i]
            K.set(p, "left:" .. i, "value", ri and piece_id(right[ri]) or nil)
        end
    end,
}

-- ── the boards ──────────────────────────────────────────────────────────────
local BOARD = { code = "code_board", order = "order_row", match = "match_columns", sequence = "sequence_buttons" }
local SCHEMA = { code = CODE, order = ORDER, match = MATCH, sequence = SEQUENCE }

-- The board a puzzle plays, when its first structure of that kind is there: its options.
local function board_of(p, name)
    for _, s in ipairs(type(p.make.structures) == "table" and p.make.structures or {}) do
        if type(s) == "table" and s.kind == BOARD[name] then return type(s.options) == "table" and s.options or {} end
    end
    return nil
end

local function playing(p, name) return p.kit and p.kit.board == name end

for name, kind in pairs(BOARD) do
    K.register("structure", kind, {
        schema = { { id = "options", type = "list", group = "board", label = "The " .. name .. " puzzle's options",
            help = "The stock " .. name .. " puzzle's own definition keys, as its kind takes them, which this board is built from." } },
        build = function(p, spec)
            if playing(p, name) then return stock[name].parts(p) end
            return {}
        end,
    })
end

-- ── opening ─────────────────────────────────────────────────────────────────
-- A preset's options turned into its `make` definition: the board with every option, the base's keys as given.
local function expand_of(name)
    return function(o)
        local opts = {}
        for _, opt in ipairs(SCHEMA[name]) do opts[opt.id] = o[opt.id] end
        local m = { structures = { { kind = BOARD[name], id = "board", options = opts } } }
        if type(opts.enter) == "function" then
            opts.enter = nil
            m.enter = o.enter
        end
        local more = o.structures
        if type(more) == "table" and more.kind then more = { more } end
        for _, s in ipairs(type(more) == "table" and more or {}) do m.structures[#m.structures + 1] = s end
        for _, k in ipairs(BASE_KEYS) do m[k] = o[k] end
        return m
    end
end

-- As the puzzle opens: the board's options where the definition gives none (a detached puzzle's), lent to it while
-- the puzzle is open (R.kit.lend), then the stock kind's opening. Opened as the preset, the maker's parts are drawn after the spots, as the puzzle kit draws them.
local function enter_of(name)
    local defaults = {}
    for _, opt in ipairs(SCHEMA[name]) do defaults[opt.id] = opt.default end
    return function(p)
        local options = board_of(p, name)
        if not options then return end
        p.kit.board = name
        local def = p.def
        for k, v in pairs(options) do
            if def[k] == nil and v ~= defaults[k] then K.lend(p, k, v) end
        end
        if options.enter == false then K.lend(p, "enter", false) end
        if p.kit.preset then
            p.kit.parts_taken = nil
            p.make.parts = {}
        end
        if stock[name].enter then stock[name].enter(p) end
        if SHOWN[name] then SHOWN[name](p) end
    end
end

-- The words of the editor's puzzle types page for each stock kind.
local DOCS = {
    code = {
        about = "The stock code lock: dials of symbols turned to the code, or a keypad typed on.",
        player = "Turns each dial to its symbol and presses Try, or types the code on the keys.",
        examples = { "a combination lock on a case", "a door keypad", "a padlock of letter wheels", "a phone number dialed on buttons" },
        start = { title = "Lock", answer = "314" },
    },
    order = {
        about = "The stock order puzzle: pieces swapped or slid until they stand in the right order.",
        player = "Clicks two pieces to swap them, or slides a piece along, until the row is in order.",
        examples = { "books put in order on a shelf", "photos put in the order things happened", "a family tree's portraits arranged",
            "letters swapped to spell a word" },
        start = { title = "In order", pieces = { "A", "B", "C" }, start = { 3, 1, 2 }, answer = { "A", "B", "C" } },
    },
    match = {
        about = "The stock match puzzle: things on the left joined to things on the right in pairs.",
        player = "Clicks one on the left, then its partner on the right, until every pair is joined.",
        examples = { "names joined to faces", "keys to the locks they open", "words joined to their meanings", "flags joined to countries" },
        start = { title = "Pairs", left = { "cat", "dog" }, right = { "woof", "meow" }, pairs = { cat = "meow", dog = "woof" } },
    },
    sequence = {
        about = "Buttons pressed in an order, shown first or clued elsewhere, against a time if wanted; widened by the sequence family with floors, slots, stages, ranges, needs and playback.",
        player = "Watches the order (or works it out from clues) and presses the buttons in it.",
        examples = { "stepping stones crossed in a clued order", "colored buttons pressed as they lit", "organ pipes played as a tune",
            "switches thrown in the order a note gives" },
        start = { title = "Buttons", buttons = { "red", "green", "blue" }, steps = { "red", "blue", "green" } },
    },
}

for name in pairs(BOARD) do
    local shown = SHOWN[name]
    local docs = DOCS[name] or {}
    K.preset(name, {
        replaces = true,
        about = docs.about, player = docs.player, examples = docs.examples, start = docs.start,
        schema = SCHEMA[name],
        expand = expand_of(name),
        enter = enter_of(name),
        tick = function(p, ms)
            if not playing(p, name) then return end
            if stock[name].tick then stock[name].tick(p, ms) end
            if shown then shown(p) end
        end,
        reset = function(p)
            if not playing(p, name) then return end
            if stock[name].reset then stock[name].reset(p) end
            if shown then shown(p) end
        end,
        draw_extra = function(p, by_id)
            if playing(p, name) and stock[name].under then stock[name].under(p, by_id) end
        end,
    })
end
end
