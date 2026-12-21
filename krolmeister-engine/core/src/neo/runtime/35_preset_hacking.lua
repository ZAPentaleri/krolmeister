-- Part of the Krolmeister Project (2019-2026).
-- ── presets: hacking ────────────────────────────────────────────────────────
-- memory_dump: a password found in a screen of scrambled data: candidate words among symbols; a word clicked is a
-- guess, a wrong one tells how many letters are right in place; tries run out to a lockout (B5's lose); bracket
-- pairs remove a dud or restore the tries. The board is made from a seed (the generator `memory_dump`).
-- trace_race: reach a target node of a network before a trace reaches the player: the player hops along links
-- (B3's step_to), the trace follows the shortest way on a timer (B6's mover); firewalls take clicks, a flag or a
-- puzzle to pass, proxies stall the trace, decoys draw it off, data nodes give something on the first visit.
-- signal_align: waves (sine, square, saw, triangle or the maker's points; any number) turned, shifted and scaled by
-- dials, sliders or arrows until they line up with their targets; a meter shows the match, solved within a tolerance.
do
local K = R.kit

K.add_event("breach")

local DEFAULT_TEXTS = {
    dump_tries = "Attempts left:", dump_denied = "Entry denied.", dump_likeness = "Likeness={n}",
    dump_dud = "Dud removed.", dump_restored = "Tries reset.", dump_locked = "Locked out.", dump_granted = "Password accepted.",
    race_you = "You", race_trace = "!", signal_match = "Match {n}%",
}
for k, v in pairs(DEFAULT_TEXTS) do
    if R.default_texts[k] == nil then R.default_texts[k] = v end
end

local function list_of(v)
    if v == nil then return {} end
    if type(v) == "table" then return v end
    return { v }
end

local THEME_HELP_ALL = {}
local function helped(schema, help)
    for _, o in ipairs(schema) do
        o.help = o.help or help[o.id] or THEME_HELP_ALL[o.id]
        if not o.help then R.log("kit: option " .. o.id .. " has no help line") end
    end
    return schema
end

local function theme_of(o)
    local themes = K.terminal_themes or {}
    local t = themes[o.theme] or themes.green or { text = { 70, 255, 120 }, screen = { 6, 16, 8 } }
    return o.text_color or t.text, o.screen_color or t.screen
end

local THEME_OPTIONS = {
    { id = "theme", type = "choice", default = "green", choices = { "green", "amber", "white", "blue" }, group = "look", label = "Theme" },
    { id = "text_color", type = "text", group = "look", label = "Text color" },
    { id = "screen_color", type = "text", group = "look", label = "Screen color" },
}
local THEME_HELP = {
    theme = "The colors: green on black, amber, white or blue (text_color and screen_color override them)",
    text_color = "The text's color (else the theme's)",
    screen_color = "The screen's color (else the theme's)",
    on_lose = "What happens on losing: an outcome such as { leave = true, flag = \"x\" }; nothing given resets the puzzle",
}
for k, v in pairs(THEME_HELP) do THEME_HELP_ALL[k] = v end

local function with(a, b)
    local out = {}
    for _, x in ipairs(a) do
        local c = {}
        for k, v in pairs(x) do c[k] = v end
        out[#out + 1] = c
    end
    for _, x in ipairs(b or {}) do out[#out + 1] = x end
    return out
end

-- ── memory_dump ─────────────────────────────────────────────────────────────
-- Parts: `dump` (the lines of symbols, with addresses; values `left`, the tries left, and `found`), `word:N` (each
-- candidate word, over its letters; value `dud` 1 once removed, `guessed` 1 once tried), `bracket:N` (each bracket
-- pair; value `used` 1 once used), `tries` (the tries left as boxes) and `log` (the guesses and their likeness).
local DUMP_WORDS = {
    "CODE", "DATA", "FILE", "GATE", "HOST", "KEYS", "LINK", "LOCK", "NODE", "PORT", "ROOT", "SCAN", "USER", "WIRE",
    "ADMIN", "AGENT", "ALARM", "BADGE", "CABLE", "CLOCK", "GUARD", "LASER", "MODEM", "ORBIT", "PANEL", "PROXY", "RADAR",
    "RELAY", "SHELL", "TOKEN", "VAULT", "VIRUS",
    "ACCESS", "BRIDGE", "CIPHER", "DECODE", "FILTER", "KERNEL", "MATRIX", "PACKET", "ROUTER", "SCRIPT", "SECRET",
    "SIGNAL", "SOCKET", "SYSTEM", "TUNNEL", "VECTOR",
    "ANTENNA", "ARCHIVE", "CHANNEL", "CONSOLE", "DISPLAY", "GATEWAY", "MACHINE", "NETWORK", "PASSKEY", "PROGRAM",
    "SCANNER", "STATION", "TERMINAL",
}
local BRACKETS = { "()", "[]", "{}", "<>" }

local function dump_board(o, rng)
    local cols, rows, columns = o.cols, o.rows, o.columns
    local nlines = rows * columns
    local given = type(o.words) == "table" and #o.words > 0
    local src = given and o.words or ((type(o.word_list) == "table" and #o.word_list > 0) and o.word_list or DUMP_WORDS)
    local pool = {}
    for _, w in ipairs(src) do
        w = tostring(w):upper()
        if given or (o.word_length or 0) <= 0 or #w == o.word_length then pool[#pool + 1] = w end
    end
    if #pool == 0 then return nil, "no words of that length" end
    local words = {}
    if given then
        for i, w in ipairs(pool) do words[i] = w end
    else
        rng.shuffle(pool)
        for i = 1, math.min(o.count, #pool) do words[i] = pool[i] end
    end
    local answer = o.answer and tostring(o.answer):upper() or nil
    if answer then
        local there = false
        for _, w in ipairs(words) do if w == answer then there = true end end
        if not there then words[1] = answer end
    else
        answer = words[rng.random(#words)]
    end
    local grid, used = {}, {}
    for l = 1, nlines do
        grid[l], used[l] = {}, {}
    end
    local placed = {}
    for _, w in ipairs(words) do
        if #w > cols then return nil, "the word " .. w .. " is longer than a row" end
        local ok = false
        for _ = 1, 400 do
            local l, c = rng.random(nlines), rng.random(cols - #w + 1)
            local free = true
            for k = c - 1, c + #w do
                if k >= 1 and k <= cols and used[l][k] then free = false break end
            end
            if free then
                for k = 0, #w - 1 do
                    grid[l][c + k] = w:sub(k + 1, k + 1)
                    used[l][c + k] = true
                end
                placed[#placed + 1] = { word = w, line = l, col = c }
                ok = true
                break
            end
        end
        if not ok then return nil, "the words do not fit the rows" end
    end
    local symbols = {}
    for ch in tostring(o.symbols):gmatch(".") do
        if not ch:find("[%(%)%[%]{}<>]") then symbols[#symbols + 1] = ch end
    end
    if #symbols == 0 then symbols = { "." } end
    local brackets = {}
    for i = 1, o.brackets do
        for _ = 1, 400 do
            local len = rng.random(2, math.min(6, cols))
            local l, c = rng.random(nlines), rng.random(cols - len + 1)
            local free = true
            for k = c, c + len - 1 do if used[l][k] then free = false break end end
            if free then
                local pair = BRACKETS[rng.random(#BRACKETS)]
                grid[l][c], grid[l][c + len - 1] = pair:sub(1, 1), pair:sub(2, 2)
                for k = c, c + len - 1 do used[l][k] = true end
                for k = c + 1, c + len - 2 do grid[l][k] = symbols[rng.random(#symbols)] end
                local does = o.bracket_does
                if does == "mixed" then does = (i == 1 or rng.random(3) > 1) and "dud" or "restore" end
                brackets[#brackets + 1] = { line = l, col = c, len = len, does = does }
                break
            end
        end
    end
    local lines, addresses = {}, {}
    local base = 0xF000 + rng.random(0, 0x7F) * 16
    for l = 1, nlines do
        local row = {}
        for c = 1, cols do row[c] = grid[l][c] or symbols[rng.random(#symbols)] end
        lines[l] = table.concat(row)
        addresses[l] = string.format("0x%04X", (base + (l - 1) * cols) % 0x10000)
    end
    for _, b in ipairs(brackets) do b.text = lines[b.line]:sub(b.col, b.col + b.len - 1) end
    return { lines = lines, addresses = addresses, words = placed, answer = answer, brackets = brackets,
        rows = rows, cols = cols, columns = columns }
end

local DUMP_GEN_SCHEMA = {
    { id = "words", type = "list", group = "words", label = "Candidate words (else drawn from word_list)" },
    { id = "word_list", type = "list", group = "words", label = "Words to draw from (else the kit's)" },
    { id = "answer", type = "text", group = "words", label = "The password (else drawn)" },
    { id = "word_length", type = "int", default = 0, min = 0, by_level = true, group = "words", label = "Word length drawn (0: any)" },
    { id = "count", type = "int", default = 8, min = 2, by_level = true, group = "words", label = "Words drawn" },
    { id = "rows", type = "int", default = 16, min = 2, group = "board", label = "Lines a column" },
    { id = "cols", type = "int", default = 12, min = 4, group = "board", label = "Characters a line" },
    { id = "columns", type = "int", default = 2, min = 1, group = "board", label = "Columns" },
    { id = "brackets", type = "int", default = 2, min = 0, by_level = true, group = "board", label = "Bracket pairs" },
    { id = "bracket_does", type = "choice", default = "mixed", choices = { "dud", "restore", "mixed" }, group = "board", label = "A bracket pair" },
    { id = "symbols", type = "text", default = "!@#$%^&*-_=+;:'\",./?|\\~", group = "board", label = "Symbols" },
}

K.register_generator("memory_dump", { schema = DUMP_GEN_SCHEMA, make = function(spec, rng) return dump_board(spec, rng) end })

local function make_board(o, seed)
    local spec = { kind = "memory_dump", seed = seed }
    for _, opt in ipairs(DUMP_GEN_SCHEMA) do spec[opt.id] = o[opt.id] end
    return K.generate(spec)
end

local function dump_geom(o)
    local cw, lh = o.cell_w, o.line_h
    local addr = o.addresses and 7 or 0
    local block_w = (addr + o.cols) * cw + o.gap
    local function at(line, col)
        local block = math.floor((line - 1) / o.rows)
        local r = (line - 1) % o.rows
        return o.x + block * block_w + (addr + col - 1) * cw, o.y + r * lh
    end
    return { cw = cw, lh = lh, addr = addr, block_w = block_w, at = at,
        w = o.columns * block_w - o.gap, h = o.rows * lh }
end

local function dump_parts(o, board)
    local g = dump_geom(o)
    local fg, bg = theme_of(o)
    local out = {}
    for i, w in ipairs(board.words) do
        local x, y = g.at(w.line, w.col)
        out[#out + 1] = { id = "word:" .. i, x = x, y = y, w = #w.word * g.cw, h = g.lh, look_kind = "dump_word",
            label = w.word, color = bg, text_color = fg, size = o.text_size, font = o.font, cell_w = g.cw }
    end
    for i, b in ipairs(board.brackets) do
        local x, y = g.at(b.line, b.col)
        out[#out + 1] = { id = "bracket:" .. i, x = x, y = y, w = b.len * g.cw, h = g.lh, look_kind = "dump_word",
            label = b.text, color = bg, text_color = fg, size = o.text_size, font = o.font, cell_w = g.cw }
    end
    return out
end

-- Characters drawn one to a cell, so that columns stay straight in any typeface.
local function draw_cells(s, sx, sy, cw, lh, size, c, font)
    for i = 1, #s do
        local ch = s:sub(i, i)
        if ch ~= " " then
            host.text(ch, math.floor(sx + (i - 1) * cw), sy, math.ceil(cw) + 2, lh, size, c[1], c[2], c[3], c[4], 0, 0, font, false, false)
        end
    end
end

K.register("look", "memory_dump", {
    draw = function(p, part, look, on, x, y, w, h)
        local sx, sy = R.area.x + x, R.area.y + y
        local bg = R.color(look.color or { 6, 16, 8 })
        R.fill(sx - 6, sy - 6, w + 12, h + 12, bg)
        local lines = part.lines or {}
        local c = R.color(look.text_color or { 70, 255, 120 })
        local dim = { c[1], c[2], c[3], math.floor(c[4] * 0.6) }
        local cw, lh, size, font = part.cell_w or 11, part.line_h or 20, look.size or 16, part.font or "courier"
        local rows, cols = part.rows or 16, part.cols or 12
        local addr = part.addresses and 7 or 0
        local block_w = (addr + cols) * cw + (part.gap or 24)
        for l, s in ipairs(lines) do
            local block = math.floor((l - 1) / rows)
            local r = (l - 1) % rows
            local lx, ly = sx + block * block_w, sy + r * lh
            if addr > 0 and type(part.addresses) == "table" and part.addresses[l] then
                host.text(part.addresses[l], math.floor(lx), ly, math.floor(addr * cw), lh, size, dim[1], dim[2], dim[3], dim[4], -1, 0, font, false, false)
            end
            draw_cells(s, lx + addr * cw, ly, cw, lh, size, c, font)
        end
    end,
})

-- dump_word: a word or bracket pair over its letters: shown inverted while the pointer is over it, as dots once
-- removed as a dud, dimmed once guessed or used.
K.register("look", "dump_word", {
    draw = function(p, part, look, on, x, y, w, h)
        local sx, sy = R.area.x + x, R.area.y + y
        local fg, bg = R.color(look.text_color or { 70, 255, 120 }), R.color(look.color or { 6, 16, 8 })
        local cw, size, font = part.cell_w or 11, look.size or 16, part.font or "courier"
        local label = tostring(look.label or "")
        local dud = tonumber(K.get(p, part.id, "dud")) == 1
        local spent = tonumber(K.get(p, part.id, "guessed")) == 1 or tonumber(K.get(p, part.id, "used")) == 1
        if dud then
            R.fill(sx, sy, w, h, bg)
            draw_cells(string.rep(".", #label), sx, sy, cw, h, size, { fg[1], fg[2], fg[3], math.floor(fg[4] * 0.5) }, font)
        elseif on.hover and not spent then
            R.fill(sx, sy, w, h, fg)
            draw_cells(label, sx, sy, cw, h, size, bg, font)
        elseif spent then
            R.fill(sx, sy, w, h, bg)
            draw_cells(label, sx, sy, cw, h, size, { fg[1], fg[2], fg[3], math.floor(fg[4] * 0.45) }, font)
        end
    end,
})

K.register("look", "dump_tries", {
    draw = function(p, part, look, on, x, y, w, h)
        local sx, sy = R.area.x + x, R.area.y + y
        local c = R.color(look.text_color or { 70, 255, 120 })
        local size = look.size or 16
        local left = tonumber(K.get(p, part.from or "dump", "left")) or 0
        local _, tw = host.text(R.say_text("dump_tries"), sx, sy, w, h, size, c[1], c[2], c[3], c[4], -1, 0, part.font or "courier", false, false)
        local bx = sx + (tonumber(tw) or 160) + 12
        for i = 1, left do R.fill(bx + (i - 1) * (size + 6), sy + (h - size) / 2, size * 0.7, size, c) end
    end,
})

K.register("look", "dump_log", {
    draw = function(p, part, look, on, x, y, w, h)
        local sx, sy = R.area.x + x, R.area.y + y
        local st = p.kit and p.kit.dump
        local lines = st and st.log or {}
        local c = R.color(look.text_color or { 70, 255, 120 })
        local size = look.size or 16
        local lh = math.floor(size * 1.3 + 0.5)
        local fit = math.max(1, math.floor(h / lh))
        local first = math.max(1, #lines - fit + 1)
        for i = first, #lines do
            host.text("> " .. lines[i], sx, sy + h - (#lines - i + 1) * lh, w, lh, size, c[1], c[2], c[3], c[4], -1, 0, part.font or "courier", false, false)
        end
    end,
})

local function options_of(name, p) return K.with_defaults(K.presets[name].schema, p.def) end

-- Parts made as the puzzle opens (a board drawn from the kit's random numbers), and the dump's lines on it.
K.base_hook("hacking", {
    parts = function(p, m, out)
        local st = p.kit.dump
        if not (st and st.dynamic and st.board) then return end
        for _, part in ipairs(out) do
            if part.id == "dump" then
                part.lines, part.addresses = st.board.lines, st.board.addresses
            end
        end
        for _, part in ipairs(dump_parts(st.o, st.board)) do out[#out + 1] = part end
    end,
})

local DUMP_HELP = {
    words = "The candidate words shown (all of them); else they are drawn from word_list",
    word_list = "Words to draw the candidates from (else the kit's own list)",
    answer = "The password among the words (else one drawn)",
    word_length = "Only words of this length are drawn (0: any; by level)",
    count = "How many words are drawn (by level)",
    rows = "Lines in each column of the dump",
    cols = "Characters in each line",
    columns = "Columns of lines side by side",
    brackets = "Bracket pairs hidden in the symbols; a click on one removes a dud or restores the tries (by level)",
    bracket_does = "What a bracket pair does: removes a dud, restores the tries, or mixed (the first removes a dud)",
    symbols = "The symbols the words hide among",
    tries = "Wrong guesses before the lockout (by level)",
    seed = "The board's seed: the same seed gives the same board (0: drawn from the kit's random numbers as it opens)",
    x = "The dump's left edge", y = "The dump's top edge",
    cell_w = "A character's width in the dump", line_h = "A line's height",
    gap = "The space between columns",
    addresses = "Each line begins with its address",
    text_size = "The size of the dump's text",
    font = "The typeface",
    log_w = "The width of the log of guesses (at the right)",
    answer_var = "A variable set to the password once it is found",
    on_lose = THEME_HELP.on_lose,
}
for _, o in ipairs(DUMP_GEN_SCHEMA) do o.help = o.help or DUMP_HELP[o.id] end

K.preset("memory_dump", {
    about = "A password hidden in a screen of scrambled memory: candidate words among symbols, each wrong guess telling how many letters are right in place.",
    player = "Clicks the words to guess the password, using the likeness of each wrong guess, and the bracket pairs to remove duds or win back tries, before the system locks out.",
    examples = { "a password guessed from a memory dump", "a terminal hacked by letter likeness", "a code word deduced from clues of matching letters" },
    start = { title = "Memory", words = { "VAULT", "PANEL", "RELAY", "TOKEN", "BADGE", "GUARD" }, answer = "VAULT", seed = 3 },
    schema = helped(with(with(DUMP_GEN_SCHEMA, THEME_OPTIONS), {
        { id = "tries", type = "int", default = 4, min = 1, by_level = true, group = "losing", label = "Wrong guesses before the lockout" },
        { id = "on_lose", type = "function", form = "list", group = "losing", label = "Outcome on losing (else it resets)" },
        { id = "seed", type = "int", default = 0, min = 0, group = "board", label = "Seed (0: the kit's)" },
        { id = "x", type = "int", default = 60, group = "look", label = "Left" },
        { id = "y", type = "int", default = 110, group = "look", label = "Top" },
        { id = "cell_w", type = "int", default = 12, min = 4, group = "look", label = "Character width" },
        { id = "line_h", type = "int", default = 22, min = 6, group = "look", label = "Line height" },
        { id = "gap", type = "int", default = 28, min = 0, group = "look", label = "Space between columns" },
        { id = "addresses", type = "bool", default = true, group = "look", label = "Addresses" },
        { id = "text_size", type = "int", default = 17, min = 6, group = "look", label = "Text size" },
        { id = "font", type = "choice", default = "courier", choices = { "courier", "courier-bold", "arial" }, group = "look", label = "Typeface" },
        { id = "log_w", type = "int", default = 260, min = 40, group = "look", label = "Log width" },
        { id = "answer_var", type = "text", group = "words", label = "Variable set to the password" },
    }), DUMP_HELP),
    expand = function(o)
        local g = dump_geom(o)
        local fg, bg = theme_of(o)
        local dump = { id = "dump", x = o.x, y = o.y, w = g.w, h = g.h, look_kind = "memory_dump", color = bg, text_color = fg,
            size = o.text_size, font = o.font, cell_w = g.cw, line_h = g.lh, rows = o.rows, cols = o.cols, gap = o.gap,
            addresses = o.addresses, values = { left = o.tries, found = false } }
        local m = { check = "every_change", reset = { "parts", "values", "hand" } }
        m.parts = { dump,
            { id = "tries", x = o.x, y = o.y - 40, w = g.w, h = 28, look_kind = "dump_tries", text_color = fg, size = o.text_size, font = o.font },
            { id = "log", x = o.x + g.w + 24, y = o.y, w = o.log_w, h = g.h, look_kind = "dump_log", text_color = fg, size = o.text_size, font = o.font } }
        if (o.seed or 0) > 0 then
            local board = make_board(o, o.seed)
            if board then
                dump.lines, dump.addresses = board.lines, o.addresses and board.addresses or nil
                for _, part in ipairs(dump_parts(o, board)) do m.parts[#m.parts + 1] = part end
            end
        end
        m.takes = { { take = "press", parts = { "word:*", "bracket:*" } } }
        m.goals = { kind = "values", parts = { dump = true }, name = "found" }
        m.lose = { when = { kind = "compare", part = "dump", name = "left", at_most = 0 }, outcome = o.on_lose }
        return m
    end,
    enter = function(p)
        local o = options_of("memory_dump", p)
        local dynamic = (o.seed or 0) <= 0
        local board = make_board(o, not dynamic and o.seed or nil)
        if not board then
            R.log("kit: memory_dump " .. tostring(p.def.id) .. " has no board")
            return
        end
        if not o.addresses then board.addresses = nil end
        local st = { board = board, log = {}, dynamic = dynamic, o = o }
        p.kit.dump = st
        local function log(s) st.log[#st.log + 1] = s end
        local function guess(i)
            local w = board.words[i]
            if not w or tonumber(K.get(p, "word:" .. i, "dud")) == 1 or tonumber(K.get(p, "word:" .. i, "guessed")) == 1 then return end
            log(w.word)
            if w.word == board.answer then
                log(R.say_text("dump_granted"))
                if o.answer_var then S.vars[o.answer_var] = board.answer end
                K.set(p, "dump", "found", true)
                return
            end
            local n = 0
            for k = 1, math.min(#w.word, #board.answer) do
                if w.word:sub(k, k) == board.answer:sub(k, k) then n = n + 1 end
            end
            K.set(p, "word:" .. i, "guessed", 1)
            log(R.say_text("dump_denied"))
            log((R.say_text("dump_likeness"):gsub("{n}", tostring(n))))
            local left = (tonumber(K.get(p, "dump", "left")) or 0) - 1
            if left <= 0 then log(R.say_text("dump_locked")) end
            K.wrong(p, nil, true)
            if R.puzzle == p then K.set(p, "dump", "left", math.max(0, left)) end
        end
        local function bracket(i)
            local b = board.brackets[i]
            if not b or tonumber(K.get(p, "bracket:" .. i, "used")) == 1 then return end
            K.set(p, "bracket:" .. i, "used", 1)
            log(b.text)
            if b.does == "restore" then
                K.set(p, "dump", "left", o.tries)
                log(R.say_text("dump_restored"))
                return
            end
            local duds = {}
            for k, w in ipairs(board.words) do
                if w.word ~= board.answer and tonumber(K.get(p, "word:" .. k, "dud")) ~= 1 then duds[#duds + 1] = k end
            end
            if #duds > 0 then
                K.set(p, "word:" .. duds[K.random(#duds)], "dud", 1)
                log(R.say_text("dump_dud"))
            end
        end
        K.on(p, "press", function(pp, _, id)
            if R.puzzle ~= pp or pp.solving or not id then return end
            local w = tostring(id):match("^word:(%d+)$")
            if w then guess(tonumber(w)) return end
            local b = tostring(id):match("^bracket:(%d+)$")
            if b then bracket(tonumber(b)) end
        end)
    end,
    reset = function(p)
        local st = p.kit.dump
        if st then st.log = {} end
    end,
})

-- ── trace_race ──────────────────────────────────────────────────────────────
-- A B2 graph (`graph`: nodes and links); the player's piece `piece:me` steps along links (step_to), the trace
-- `piece:trace` is a B6 mover chasing the part `lure`, which stands where the player is (where a decoy is while it
-- draws the trace off; nowhere while a proxy stalls it). Firewalls are pieces `firewall:N` on their nodes: the
-- player cannot step there until a firewall is passed (`clicks` clicks, its `flag` set, or its `puzzle` solved).
-- Reaching `target` solves; the trace on the player's node loses (the value `caught` of piece:me).
local function node_id(v)
    if v == nil then return nil end
    v = tostring(v)
    if v:match("^node:") then return v end
    return "node:" .. v
end

local RACE_HELP = {
    graph = "The network: { nodes = { { x, y } or { x, y, id }, ... }, links = { { A, B }, ... } } (B2's graph)",
    start = "The node the player starts on (a number or id)",
    target = "The node to reach",
    trace_from = "The node the trace starts from",
    trace_ms = "The time the trace takes for each link (by level)",
    trace_after_ms = "The time before the trace starts (by level)",
    firewalls = "Firewalls: { { node, clicks, flag, puzzle } }: passed after so many clicks, once the flag is set, or once that defined puzzle is solved (a click opens it)",
    proxies = "Proxies: { { node, ms } }: the player passing one stalls the trace so long",
    decoys = "Decoys: { { node, ms } }: the player passing one draws the trace toward it for so long (or until it gets there)",
    data = "Data nodes: { { node, outcome, item, label } }: the first visit runs the outcome (B5's) and gives the item",
    node_size = "A node's size",
    you_color = "The player's color", trace_color = "The trace's color",
    target_color = "The target node's color",
    on_lose = THEME_HELP.on_lose,
}

local RACE_SCHEMA = helped({
    { id = "graph", type = "graph", group = "network", label = "Nodes and links" },
    { id = "start", type = "text", default = "1", group = "network", label = "Player's start" },
    { id = "target", type = "text", group = "network", label = "Target" },
    { id = "trace_from", type = "text", default = "1", group = "network", label = "Trace's start" },
    { id = "trace_ms", type = "int", default = 1200, min = 50, by_level = true, group = "trace", label = "A link's time (ms)" },
    { id = "trace_after_ms", type = "int", default = 2000, min = 0, by_level = true, group = "trace", label = "Starts after (ms)" },
    { id = "firewalls", type = "list", group = "nodes", label = "Firewalls", items = {
        { id = "node", type = "text", help = "The node the firewall stands on: the player cannot step there until it is passed." },
        { id = "clicks", type = "int", help = "Clicks that pass it (its count shows on it)." },
        { id = "flag", type = "text", help = "A flag that passes it once set." },
        { id = "puzzle", type = "text", help = "A defined puzzle a click on it opens: solved, the firewall is passed and the race comes back as it was." } } },
    { id = "proxies", type = "list", group = "nodes", label = "Proxies", items = {
        { id = "node", type = "text", help = "The proxy's node." },
        { id = "ms", type = "int", help = "How long the player's first pass through it stalls the trace (ms)." } } },
    { id = "decoys", type = "list", group = "nodes", label = "Decoys", items = {
        { id = "node", type = "text", help = "The decoy's node." },
        { id = "ms", type = "int", help = "How long the player's first pass draws the trace toward it, or until the trace gets there (ms)." } } },
    { id = "data", type = "list", group = "nodes", label = "Data nodes", items = {
        { id = "node", type = "text", help = "The data's node." },
        { id = "outcome", type = "function", form = "list", help = "What happens on the first visit (an outcome)." },
        { id = "item", type = "text", help = "An item given on the first visit." },
        { id = "label", type = "text", help = "The node's label." } } },
    { id = "node_size", type = "int", default = 44, min = 8, group = "look", label = "Node size" },
    { id = "you_color", type = "text", default = "sky", group = "look", label = "Player's color" },
    { id = "trace_color", type = "text", default = "red", group = "look", label = "Trace's color" },
    { id = "target_color", type = "text", default = "gold", group = "look", label = "Target's color" },
    { id = "on_lose", type = "function", form = "list", group = "losing", label = "Outcome on losing (else it resets)" },
}, RACE_HELP)

K.preset("trace_race", {
    about = "A race across a network: hop from node to node toward a target before an intrusion trace, following the shortest way on a timer, catches up.",
    player = "Clicks linked nodes to move, breaks firewalls, uses proxies and decoys to slow or draw off the trace, and reaches the target first.",
    examples = { "an intrusion traced through a network", "a courier racing a pursuer across a map", "a signal routed ahead of a counter-trace" },
    start = { title = "Trace", graph = { nodes = { { 100, 200 }, { 300, 200 }, { 500, 200 } }, links = { { 1, 2 }, { 2, 3 } } },
        start = "1", target = "3", trace_from = "1", trace_after_ms = 3000 },
    schema = RACE_SCHEMA,
    expand = function(o)
        local graph = type(o.graph) == "table" and o.graph or { nodes = {}, links = {} }
        local start, target, from = node_id(o.start), node_id(o.target), node_id(o.trace_from)
        local pieces = {
            { id = "piece:me", kind = "runner", color = o.you_color, label = R.say_text("race_you"), at = start },
            { id = "piece:trace", kind = "trace", color = o.trace_color, label = R.say_text("race_trace"), at = from },
        }
        for i, f in ipairs(type(o.firewalls) == "table" and o.firewalls or {}) do
            pieces[#pieces + 1] = { id = "firewall:" .. i, kind = "firewall", color = "brick",
                label = f.clicks and tostring(f.clicks) or "#", at = node_id(f.node), count = f.clicks or 0 }
        end
        local m = { check = "every_change", reset = { "parts", "values", "hand" } }
        m.structures = { { kind = "graph", nodes = graph.nodes, links = graph.links, directed = graph.directed, node_size = o.node_size, capacity = 0 } }
        for _, s in ipairs(m.structures) do s.pieces = pieces end
        m.parts = { { id = "lure", x = -40, y = -40, w = 1, h = 1, values = { pos = start } } }
        m.takes = {
            { take = "step_to", parts = "node:*", piece = "piece:me", reach = "linked", free = true },
            { take = "press", parts = "firewall:*" },
        }
        m.runners = { { kind = "mover", id = "trace", parts = "piece:trace", rule = "chase", space = "steps", target = "lure",
            step_ms = o.trace_ms, after_ms = o.trace_after_ms, glide = true } }
        m.goals = { kind = "values", parts = { ["piece:me"] = target }, name = "pos" }
        m.lose = { when = { kind = "values", parts = { ["piece:me"] = true }, name = "caught" }, outcome = o.on_lose }
        m.layout = {}
        if target then m.layout[target] = { color = o.target_color } end
        for _, x in ipairs(type(o.proxies) == "table" and o.proxies or {}) do m.layout[node_id(x.node)] = { color = "sky", label = "P" } end
        for _, x in ipairs(type(o.decoys) == "table" and o.decoys or {}) do m.layout[node_id(x.node)] = { color = "plum", label = "D" } end
        for _, x in ipairs(type(o.data) == "table" and o.data or {}) do m.layout[node_id(x.node)] = { color = "teal", label = x.label or "$" } end
        return m
    end,
    enter = function(p)
        local o = options_of("trace_race", p)
        local st = { stall = 0, decoy = nil, decoy_ms = 0, used = {}, o = o }
        p.kit.race = st
        local firewalls = type(o.firewalls) == "table" and o.firewalls or {}
        local key = tostring(p.def.id or "trace_race")
        local saved = S.hack_races and S.hack_races[key]
        if saved then
            S.hack_races[key] = nil
            for id, pos in pairs(saved.at or {}) do
                if pos == false then K.remove(p, id) else K.put(p, id, pos, { force = true }) end
            end
            for k, v in pairs(saved.used or {}) do st.used[k] = v end
        end
        if neo.relaxed() then K.runner_stop(p, "trace") end
        local function me() return K.get(p, "piece:me", "pos") end
        local function check_caught()
            if R.puzzle ~= p or p.solving then return end
            local t = K.get(p, "piece:trace", "pos")
            if t ~= nil and t == me() then K.set(p, "piece:me", "caught", true) end
        end
        local function arrive(node)
            for i, x in ipairs(type(o.proxies) == "table" and o.proxies or {}) do
                if node_id(x.node) == node and not st.used["proxy" .. i] then
                    st.used["proxy" .. i] = true
                    st.stall = math.max(st.stall, x.ms or 2000)
                end
            end
            for i, x in ipairs(type(o.decoys) == "table" and o.decoys or {}) do
                if node_id(x.node) == node and not st.used["decoy" .. i] then
                    st.used["decoy" .. i] = true
                    st.decoy, st.decoy_ms = node, x.ms or 3000
                end
            end
            for i, x in ipairs(type(o.data) == "table" and o.data or {}) do
                if node_id(x.node) == node and not st.used["data" .. i] then
                    st.used["data" .. i] = true
                    K.set(p, node, "visited", true)
                    if x.item then neo.give(x.item) end
                    if x.outcome ~= nil then K.run_outcome(p, x.outcome) end
                end
            end
        end
        local function pass(i)
            local id = "firewall:" .. i
            if K.where(p, id) == nil then return end
            K.remove(p, id)
            K.emit(p, "breach", id, { firewall = i })
        end
        K.on(p, "move", function(pp, _, id, d)
            if R.puzzle ~= pp then return end
            if id == "piece:me" and d and d.to then arrive(d.to) end
            if (id == "piece:me" or id == "piece:trace") and d and d.to and d.to ~= d.from then check_caught() end
        end)
        K.on(p, "caught", function(pp, _, id)
            if id ~= "piece:trace" or R.puzzle ~= pp then return end
            if st.decoy and K.get(pp, "piece:trace", "pos") == st.decoy then st.decoy, st.decoy_ms = nil, 0 end
            check_caught()
        end)
        K.on(p, "press", function(pp, _, id)
            if R.puzzle ~= pp or pp.solving then return end
            local i = tonumber(tostring(id or ""):match("^firewall:(%d+)$"))
            local f = i and firewalls[i]
            if not f then return end
            if f.puzzle then
                S.hack_races = S.hack_races or {}
                local at = {}
                for _, pid in ipairs({ "piece:me", "piece:trace" }) do at[pid] = K.where(pp, pid) end
                for k = 1, #firewalls do if K.where(pp, "firewall:" .. k) == nil then at["firewall:" .. k] = false end end
                local used = {}
                for k, v in pairs(st.used) do used[k] = v end
                S.hack_races[key] = { at = at, used = used }
                K.hack_open(pp, f.puzzle, true)
                return
            end
            if (f.clicks or 0) > 0 then
                local left = (tonumber(K.get(pp, id, "count")) or f.clicks) - 1
                K.set(pp, id, "count", left)
                K.set(pp, id, "label", tostring(math.max(0, left)))
                if left <= 0 then pass(i) end
            end
        end)
        st.pass = pass
    end,
    tick = function(p, ms)
        local st = p.kit.race
        if not st or R.puzzle ~= p or p.solving then return end
        for i, f in ipairs(type(st.o.firewalls) == "table" and st.o.firewalls or {}) do
            local open = (f.flag and S.flags[f.flag]) or (f.puzzle and S.flags["solved." .. tostring(f.puzzle)])
            if open and K.where(p, "firewall:" .. i) ~= nil then st.pass(i) end
        end
        if st.stall > 0 then st.stall = math.max(0, st.stall - ms) end
        if st.decoy then
            st.decoy_ms = st.decoy_ms - ms
            if st.decoy_ms <= 0 then st.decoy = nil end
        end
        local lure
        if st.stall > 0 then lure = nil elseif st.decoy then lure = st.decoy else lure = K.get(p, "piece:me", "pos") end
        K.set(p, "lure", "pos", lure)
    end,
    reset = function(p)
        local st = p.kit.race
        if not st then return end
        st.stall, st.decoy, st.decoy_ms, st.used = 0, nil, 0, {}
        if neo.relaxed() then K.runner_stop(p, "trace") end
    end,
})

-- ── signal_align ────────────────────────────────────────────────────────────
-- Waves `{ shape, points, amp, freq, phase, offset, target = { amp, freq, phase, offset }, color, from }`: the scope
-- `scope` draws the targets (faint) and the player's waves; each control `ctl:N` (a dial, a slider, or a value with
-- arrows `ctl:N:up` and `ctl:N:down`) holds one wave's setting as its value, stepped through its allowed values. The
-- meter `meter` holds `match` (0 to 100); the goal is the match at least `tolerance`.
local PARAM = {
    amp = { min = 0, max = 5, step = 0.5 },
    freq = { min = 1, max = 6, step = 1 },
    phase = { min = 0, max = 345, step = 15, wrap = true },
    offset = { min = -3, max = 3, step = 0.5 },
}

local function shape_at(w, t)
    t = t - math.floor(t)
    local s = w.shape or "sine"
    if s == "square" then return t < 0.5 and 1 or -1
    elseif s == "saw" then return 2 * t - 1
    elseif s == "triangle" then return t < 0.5 and (4 * t - 1) or (3 - 4 * t)
    elseif s == "points" and type(w.points) == "table" and #w.points > 0 then
        local n = #w.points
        local f = t * n
        local i = math.floor(f)
        local a, b = tonumber(w.points[i % n + 1]) or 0, tonumber(w.points[(i + 1) % n + 1]) or 0
        return a + (b - a) * (f - i)
    end
    return math.sin(2 * math.pi * t)
end

local function control_id(c, i) return c.id or ("ctl:" .. i) end

-- A wave's settings now: its own, each replaced by its control's value, the amplitude scaled by `from` (a part's
-- value out of 100, such as a media band's `heard`).
local function wave_now(p, o, i)
    local w = o.waves[i]
    local v = { amp = w.amp or 1, freq = w.freq or 1, phase = w.phase or 0, offset = w.offset or 0 }
    for k, c in ipairs(type(o.controls) == "table" and o.controls or {}) do
        if (c.wave or 1) == i and v[c.param] ~= nil then
            local x = tonumber(K.get(p, control_id(c, k), "value"))
            if x then v[c.param] = x end
        end
    end
    if type(w.from) == "table" and w.from.part then
        v.amp = v.amp * (tonumber(K.get(p, w.from.part, w.from.name or "value")) or 0) / 100
    end
    return v
end

local function wave_target(o, i)
    local w = o.waves[i]
    local t = type(w.target) == "table" and w.target or {}
    return { amp = t.amp or w.amp or 1, freq = t.freq or w.freq or 1, phase = t.phase or w.phase or 0, offset = t.offset or w.offset or 0 }
end

local function y_of(w, v, x) return v.offset + v.amp * shape_at(w, v.freq * x + v.phase / 360) end

local SAMPLES = 96

-- The match, 0 to 100: one less the root of the mean squared gap over a scale. `match_by` "range": the scale is the
-- height of the targets from lowest to highest (at least 1). "flat": the scale is the gap a flat line at the
-- targets' mean height would leave, so that a flat line scores 0 against any wave; a target that is itself flat
-- (gap under 0.05) falls back to the range.
local function match_of(p, o)
    local waves = type(o.waves) == "table" and o.waves or {}
    if #waves == 0 then return 0 end
    local function score(list)
        local err, lo, hi = 0, math.huge, -math.huge
        local bs, sum = {}, 0
        for s = 0, SAMPLES - 1 do
            local x = s / SAMPLES
            local a, b = 0, 0
            for _, i in ipairs(list) do
                local w = waves[i]
                a = a + y_of(w, wave_now(p, o, i), x)
                b = b + y_of(w, wave_target(o, i), x)
            end
            err = err + (a - b) ^ 2
            lo, hi = math.min(lo, b), math.max(hi, b)
            bs[#bs + 1], sum = b, sum + b
        end
        local scale = math.max(1, hi - lo)
        if o.match_by == "flat" then
            local mean, spread = sum / SAMPLES, 0
            for _, b in ipairs(bs) do spread = spread + (b - mean) ^ 2 end
            spread = math.sqrt(spread / SAMPLES)
            if spread >= 0.05 then scale = spread end
        end
        return math.max(0, 100 * (1 - math.sqrt(err / SAMPLES) / scale))
    end
    if o.combine == "sum" then
        local all = {}
        for i = 1, #waves do all[i] = i end
        return math.floor(score(all) + 0.5)
    end
    local worst = 100
    for i = 1, #waves do worst = math.min(worst, score({ i })) end
    return math.floor(worst + 0.5)
end

local WAVE_COLORS = { "green", "sky", "rose", "gold", "teal", "orange" }

K.register("look", "signal_scope", {
    draw = function(p, part, look, on, x, y, w, h)
        local sx, sy = R.area.x + x, R.area.y + y
        R.fill(sx, sy, w, h, look.color or { 6, 14, 10 })
        local grid = { 60, 90, 70, 120 }
        for k = 1, 7 do R.line(sx + w * k / 8, sy, sx + w * k / 8, sy + h, 1, grid) end
        for k = 1, 3 do R.line(sx, sy + h * k / 4, sx + w, sy + h * k / 4, 1, grid) end
        local o = options_of("signal_align", p)
        local waves = type(o.waves) == "table" and o.waves or {}
        local range = o.range or 6
        local function py(v) return sy + h / 2 - v / range * (h / 2) end
        local function plot(list_fn, color, width)
            local px, pyy
            for s = 0, SAMPLES do
                local xx = s / SAMPLES
                local v = list_fn(xx)
                local qx, qy = sx + xx * w, math.max(sy, math.min(sy + h, py(v)))
                if px then R.line(px, pyy, qx, qy, width, color) end
                px, pyy = qx, qy
            end
        end
        local sum = o.combine == "sum"
        if o.show_target ~= false then
            if sum then
                plot(function(xx) local t = 0 for i, wv in ipairs(waves) do t = t + y_of(wv, wave_target(o, i), xx) end return t end, { 255, 255, 255, 90 }, 3)
            else
                for i, wv in ipairs(waves) do
                    local c = R.color(wv.color or WAVE_COLORS[(i - 1) % #WAVE_COLORS + 1])
                    plot(function(xx) return y_of(wv, wave_target(o, i), xx) end, { c[1], c[2], c[3], 80 }, 4)
                end
            end
        end
        if sum then
            plot(function(xx) local t = 0 for i, wv in ipairs(waves) do t = t + y_of(wv, wave_now(p, o, i), xx) end return t end, "green", 2)
        else
            for i, wv in ipairs(waves) do
                plot(function(xx) return y_of(wv, wave_now(p, o, i), xx) end, wv.color or WAVE_COLORS[(i - 1) % #WAVE_COLORS + 1], 2)
            end
        end
        R.frame(sx, sy, w, h, 1, { 120, 200, 140, 160 })
    end,
})

-- signal_dial: a knob turned to its value's place among its allowed values; signal_slider: a track with a handle.
local function value_share(p, part)
    local list = K.allowed(p, part.id) or {}
    local v = K.get(p, part.id, "value")
    for i, x in ipairs(list) do
        if tostring(x) == tostring(v) then return #list > 1 and (i - 1) / (#list - 1) or 0, i, #list end
    end
    return 0, 1, #list
end

local function control_label(p, part, look, sx, sy, w, h)
    local T = R.theme
    local c = R.color(look.text_color or T.scene_text)
    local v = K.get(p, part.id, "value")
    host.text(tostring(look.label or "") .. " " .. tostring(v == nil and "" or v), sx, sy + h + 2, w, 20, T.text_small, c[1], c[2], c[3], c[4], 0, -1,
        T.font, false, false)
end

K.register("look", "signal_dial", {
    draw = function(p, part, look, on, x, y, w, h)
        local sx, sy = R.area.x + x, R.area.y + y
        local share, i, n = value_share(p, part)
        local cx, cy, r = sx + w / 2, sy + h / 2, math.min(w, h) / 2 - 2
        local face, edge, ink, width = K.face(look, on)
        local pts = {}
        for k = 0, 23 do
            local a = k / 24 * 2 * math.pi
            pts[#pts + 1] = cx + math.cos(a) * r
            pts[#pts + 1] = cy + math.sin(a) * r
        end
        R.poly(pts, true, 1, face)
        R.poly(pts, false, width, edge)
        local a
        if part.wrap_dial then a = (i - 1) / math.max(1, n) * 2 * math.pi - math.pi / 2
        else a = (-135 + share * 270) / 180 * math.pi - math.pi / 2 end
        R.line(cx, cy, cx + math.cos(a) * r * 0.85, cy + math.sin(a) * r * 0.85, 3, ink)
        control_label(p, part, look, sx, sy, w, h)
    end,
})

K.register("look", "signal_slider", {
    draw = function(p, part, look, on, x, y, w, h)
        local sx, sy = R.area.x + x, R.area.y + y
        local share = value_share(p, part)
        local face, edge, _, width = K.face(look, on)
        R.fill(sx, sy + h / 2 - 3, w, 6, R.theme.control_line)
        local hx = sx + share * (w - 16)
        R.fill(hx, sy, 16, h, face)
        R.frame(hx, sy, 16, h, width, edge)
        control_label(p, part, look, sx, sy, w, h)
    end,
})

local function allowed_of(c)
    local d = PARAM[c.param] or PARAM.amp
    local lo, hi, step = c.min or d.min, c.max or d.max, c.step or d.step
    local out = {}
    local n = math.floor((hi - lo) / step + 0.5)
    for k = 0, n do
        local v = lo + k * step
        if math.abs(v - math.floor(v + 0.5)) < 1e-9 then v = math.floor(v + 0.5) end
        out[#out + 1] = v
    end
    return out
end

local function nearest(list, v)
    local best, gap = list[1], math.huge
    for _, x in ipairs(list) do
        if math.abs(x - v) < gap then best, gap = x, math.abs(x - v) end
    end
    return best
end

local SIGNAL_HELP = {
    waves = "The waves: { shape (sine, square, saw, triangle, points), points (a list of heights, -1 to 1, for points), amp, freq, phase (degrees), offset, target = { amp, freq, phase, offset } (the settings to reach; those left out stay), color, from = { part, name } (the amplitude scaled by that part's value out of 100: a media band's heard) }",
    controls = "The controls: { wave (1), param (amp, freq, phase, offset), form (dial, slider, arrows), min, max, step, id, label, x, y, w, h }",
    tolerance = "The match (0 to 100) that solves (by level)",
    combine = "each: every wave matched to its own target (the worst counts); sum: the waves added together matched to the targets added together",
    check = "every_change: solved as soon as the match is close enough; try: judged on a Try part (a wrong try when not)",
    show_target = "The targets are drawn faintly behind the waves",
    range = "The heights the scope shows above and below its middle",
    x = "The scope's left edge", y = "The scope's top edge", w = "The scope's width", h = "The scope's height",
    media = "A media structure (G4) added to the puzzle, whose bands a wave's from can follow",
    show_meter = "The match is shown as a meter",
    match_by = "range: the gap measured against the targets' height from lowest to highest (a flat line still scores well against a low wave); flat: against the gap a flat line would leave, so a flat line scores 0 and the match reads the wave's shape and height",
}

-- The answer, for the solver: each control set to the allowed value nearest its wave's target for that setting
-- (arrows clicked, a slider's halves clicked, a dial clicked or right-clicked, the shortest way round where it wraps),
-- then Try where there is one. A wave whose height another part drives: none.
local function signal_answer(p)
    local o = p.kit and p.kit.signal and p.kit.signal.o
    if not o then return nil end
    local out = {}
    for k, c in ipairs(type(o.controls) == "table" and o.controls or {}) do
        local w = o.waves and o.waves[c.wave or 1]
        -- (A height scaled by another part's value has no setting of its own to aim at; the other settings still do.)
        if not w or (c.param == "amp" and type(w.from) == "table" and w.from.part) then return nil end
        local goal = type(w.target) == "table" and tonumber(w.target[c.param]) or nil
        if goal then
            local id = control_id(c, k)
            local list = allowed_of(c)
            local want = nearest(list, goal)
            local at, to
            for i, v in ipairs(list) do
                if v == tonumber(K.get(p, id, "value")) then at = i end
                if v == want then to = i end
            end
            if not at or not to then return nil end
            local d = to - at
            if c.param == "phase" and #list > 0 then
                d = d % #list
                if d > #list / 2 then d = d - #list end
            end
            if d ~= 0 then
                local x, y, bw, bh = K.solve_box(id)
                for _ = 1, math.abs(d) do
                    if c.form == "slider" then
                        if not x then return nil end
                        out[#out + 1] = string.format("click %d %d", math.floor(x + (d > 0 and 0.75 or 0.25) * bw), math.floor(y + bh / 2))
                    elseif c.form == "dial" then
                        out[#out + 1] = (d > 0 and "click" or "right") .. " puzzle:" .. id
                    else
                        out[#out + 1] = "click puzzle:" .. id .. (d > 0 and ":up" or ":down")
                    end
                end
            end
        end
    end
    return K.solve_try(out)
end

K.preset("signal_align", {
    solve = function(p) return signal_answer(p) end,
    about = "Waveforms on a scope, turned, shifted and scaled by dials, sliders or arrows until they line up with their targets.",
    player = "Turns dials, moves sliders or presses arrows to change each wave's height, frequency, phase or offset, watching the match meter until it is close enough.",
    examples = { "a radio signal tuned to a carrier", "an oscilloscope matched to a reference", "an encryption key aligned as a waveform", "a heartbeat monitor calibrated" },
    start = { title = "Signal", waves = { { shape = "sine", amp = 1, freq = 1, phase = 0, target = { amp = 3, freq = 2 } } },
        controls = { { param = "amp", form = "arrows" }, { param = "freq", form = "dial" } } },
    schema = helped({
        { id = "waves", type = "list", group = "waves", label = "Waves" },
        { id = "controls", type = "list", group = "controls", label = "Controls", items = {
            { id = "wave", type = "int", help = "The wave it sets (1: the first of waves)." },
            { id = "param", type = "choice", choices = { "amp", "freq", "phase", "offset" }, help = "What of the wave it sets: its height, its frequency, its phase or its offset." },
            { id = "form", type = "choice", choices = { "dial", "slider", "arrows" }, help = "dial: a click steps it on, a right click back, or drag it; slider: a click on its right or left half; arrows: up and down beside the value." },
            { id = "min", type = "number", help = "Its lowest setting (none: amp 0, freq 1, phase 0, offset -3)." },
            { id = "max", type = "number", help = "Its highest setting (none: amp 5, freq 6, phase 345, offset 3)." },
            { id = "step", type = "number", help = "How far one step moves it (none: amp 0.5, freq 1, phase 15, offset 0.5)." },
            { id = "id", type = "text", help = "Its part id (none: ctl:N in order)." },
            { id = "label", type = "text", help = "Its label (none: the setting's name)." } } },
        { id = "tolerance", type = "int", default = 95, min = 1, max = 100, by_level = true, group = "goal", label = "Match that solves" },
        { id = "combine", type = "choice", default = "each", choices = { "each", "sum" }, group = "goal", label = "Matched" },
        { id = "match_by", type = "choice", default = "range", choices = { "range", "flat" }, group = "goal", label = "Match measured" },
        { id = "check", type = "choice", default = "every_change", choices = { "every_change", "try" }, group = "goal", label = "Judged", help = "every_change: judged after each move; try: judged only when Try is pressed." },
        { id = "show_target", type = "bool", default = true, group = "look", label = "Targets shown" },
        { id = "show_meter", type = "bool", default = true, group = "look", label = "Meter shown" },
        { id = "range", type = "number", default = 6, min = 1, group = "look", label = "Height shown" },
        { id = "x", type = "int", default = 80, group = "look", label = "Left" },
        { id = "y", type = "int", default = 70, group = "look", label = "Top" },
        { id = "w", type = "int", default = 640, min = 40, group = "look", label = "Width" },
        { id = "h", type = "int", default = 260, min = 40, group = "look", label = "Height" },
        { id = "media", type = "list", group = "media", label = "A media structure" },
    }, SIGNAL_HELP),
    expand = function(o)
        local m = { check = o.check, reset = { "parts", "values", "hand" } }
        m.parts = { { id = "scope", x = o.x, y = o.y, w = o.w, h = o.h, look_kind = "signal_scope", color = { 6, 14, 10 } } }
        if o.show_meter then
            m.parts[#m.parts + 1] = { id = "meter", x = o.x, y = o.y + o.h + 8, w = o.w, h = 24, look_kind = "signal_meter",
                values = { match = 0 } }
        else
            m.parts[#m.parts + 1] = { id = "meter", x = -40, y = -40, w = 1, h = 1, values = { match = 0 } }
        end
        m.takes = {}
        local controls = type(o.controls) == "table" and o.controls or {}
        local n = #controls
        local cw = n > 0 and math.min(150, math.floor(o.w / n)) or 150
        for k, c in ipairs(controls) do
            local id = control_id(c, k)
            local w = o.waves and o.waves[c.wave or 1] or {}
            local list = allowed_of(c)
            local start = nearest(list, tonumber(w[c.param]) or (PARAM[c.param] or PARAM.amp).min)
            local wrap = c.param == "phase"
            local bx = c.x or (o.x + (k - 1) * cw + math.floor((cw - 90) / 2))
            local by = c.y or (o.y + o.h + 48)
            local label = c.label or (c.param .. ((o.waves and #o.waves > 1) and (" " .. (c.wave or 1)) or ""))
            if c.form == "dial" then
                m.parts[#m.parts + 1] = { id = id, x = bx + 15, y = by, w = c.w or 60, h = c.h or 60, look_kind = "signal_dial", label = label,
                    value = start, allowed = list, wrap = wrap, wrap_dial = wrap }
                m.takes[#m.takes + 1] = { take = "cycle", parts = id, values = list, wrap = wrap, areas = "right_click", drag_to_turn = true }
            elseif c.form == "slider" then
                m.parts[#m.parts + 1] = { id = id, x = bx - 20, y = by + 14, w = c.w or 130, h = c.h or 28, look_kind = "signal_slider", label = label,
                    value = start, allowed = list, wrap = false }
                m.takes[#m.takes + 1] = { take = "cycle", parts = id, values = list, wrap = false, areas = "halves_x" }
            else
                m.parts[#m.parts + 1] = { id = id, x = bx + 20, y = by + 12, w = c.w or 50, h = c.h or 36, look_kind = "text_face", show = "value",
                    value = start, allowed = list, wrap = wrap, color = R.theme.raised, text_color = R.theme.text,
                    size = R.theme.text_body }
                m.parts[#m.parts + 1] = { id = id .. ":down", x = bx - 18, y = by + 12, w = 34, h = 36, label = "icon:left", look_kind = "button_face" }
                m.parts[#m.parts + 1] = { id = id .. ":up", x = bx + 74, y = by + 12, w = 34, h = 36, label = "icon:right", look_kind = "button_face" }
                m.parts[#m.parts + 1] = { id = id .. ":label", x = bx - 18, y = by + 52, w = 126, h = 20, label = label, look_kind = "text_face",
                    text_color = R.theme.scene_text, size = R.theme.text_small }
                m.takes[#m.takes + 1] = { take = "cycle", parts = id .. ":up", target = id, values = list, wrap = wrap, step = 1 }
                m.takes[#m.takes + 1] = { take = "cycle", parts = id .. ":down", target = id, values = list, wrap = wrap, step = -1 }
            end
        end
        if type(o.media) == "table" then m.structures = { o.media } end
        m.goals = { kind = "compare", part = "meter", name = "match", at_least = o.tolerance }
        return m
    end,
    enter = function(p)
        local o = options_of("signal_align", p)
        p.kit.signal = { o = o }
        K.set(p, "meter", "match", match_of(p, o))
        K.on(p, "step", function(pp)
            if R.puzzle == pp then K.set(pp, "meter", "match", match_of(pp, o)) end
        end)
    end,
    tick = function(p)
        local st = p.kit.signal
        if st and R.puzzle == p and not p.solving then K.set(p, "meter", "match", match_of(p, st.o)) end
    end,
})

K.register("look", "signal_meter", {
    draw = function(p, part, look, on, x, y, w, h)
        local sx, sy = R.area.x + x, R.area.y + y
        local o = options_of("signal_align", p)
        local v = tonumber(K.get(p, part.id, "match")) or 0
        local T = R.theme
        R.fill(sx, sy, w, h, look.color or T.raised)
        local good = v >= (o.tolerance or 95)
        R.fill(sx, sy, w * v / 100, h, good and T.success or (v >= 70 and T.warning or T.danger))
        local tx = sx + w * (o.tolerance or 95) / 100
        R.line(tx, sy - 2, tx, sy + h + 2, T.line_thick, T.text)
        local c = R.color(look.text_color or T.text)
        host.text((R.say_text("signal_match"):gsub("{n}", tostring(v))), sx, sy, w, h, T.text_reply, c[1], c[2], c[3], c[4], 0, 0, T.font_bold,
            false, false)
    end,
})
end
