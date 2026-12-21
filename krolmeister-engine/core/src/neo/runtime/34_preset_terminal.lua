-- Part of the Krolmeister Project (2019-2026).
-- ── presets: the terminal ───────────────────────────────────────────────────
-- terminal: a command-line screen. A prompt and a scrolling transcript in a theme (green on black, amber, white,
-- blue, or the maker's colors), a blinking cursor, a scanline or glow look; typed commands with a history, or an
-- on-screen keyboard. Commands are data (names, aliases, arguments, help, replies, steps, outcomes, puzzles they
-- open); a small file system of folders and readable files, files locked behind passwords; built-in commands to list,
-- read, change folder, ask for help and clear, all renamed by the manifest's texts. Replies are typed out at a set
-- speed, with a skip.
-- Also for every kit puzzle: R.kit.hack_open (a puzzle opened from another, which comes back once it closes).
do
local K = R.kit

K.add_event("command")
K.add_event("read")

local DEFAULT_TEXTS = {
    term_list = "ls dir", term_open = "cat type read open", term_folder = "cd", term_help = "help ?", term_clear = "clear cls",
    term_unknown = "Unknown command: {name}", term_no_file = "No such file: {name}", term_no_folder = "No such folder: {name}",
    term_is_folder = "{name} is a folder.", term_password = "Password:", term_denied = "Access denied.",
    term_granted = "Access granted.", term_empty = "(empty)", term_usage = "Usage: {usage}", term_help_head = "Commands:",
    term_list_help = "lists the files here", term_open_help = "shows a file", term_folder_help = "changes the folder",
    term_help_help = "lists the commands", term_clear_help = "clears the screen",
}
for k, v in pairs(DEFAULT_TEXTS) do
    if R.default_texts[k] == nil then R.default_texts[k] = v end
end

local function list_of(v)
    if v == nil then return {} end
    if type(v) == "table" then return v end
    return { v }
end

local function words_of(s)
    local out = {}
    for w in tostring(s or ""):gmatch("%S+") do out[#out + 1] = w end
    return out
end

local function fill_in(s, vals)
    return (tostring(s):gsub("{(%w+)}", function(k) return vals[k] ~= nil and tostring(vals[k]) or "{" .. k .. "}" end))
end

-- Flags set by a `set`: a list of names (each set true), or a table of names and values.
local function set_flags(t)
    if type(t) == "string" then S.flags[t] = true return end
    if type(t) ~= "table" then return end
    for k, v in pairs(t) do
        if type(k) == "number" then S.flags[tostring(v)] = true else S.flags[k] = v end
    end
end
K.hack_set_flags = set_flags

-- ── a puzzle opened from another, and the way back ──────────────────────────
-- R.kit.hack_open(p, target, back): `target` is a defined puzzle's id (neo.puzzle.define), or a definition with
-- `kind` (a preset's name or a stock kind) and the puzzle's own keys. It opens after `delay_ms` of the game's time
-- (none: once the frame's changes are made); with `back`, and `p` still open then, `p` opens again (as it was
-- opened) once the other closes, solved or left.
local pending, returns = nil, {}

function K.hack_open(p, target, back, delay_ms)
    if target == nil then return end
    pending = { target = target, origin = p, back = back, wait = delay_ms or 0 }
end

local function open_target(t)
    if type(t) == "string" then return neo.puzzle.open(t) end
    if type(t) ~= "table" then return nil end
    local kind = t.kind
    if type(kind) ~= "string" or type(neo.puzzle[kind]) ~= "function" then
        R.log("kit: no puzzle kind " .. tostring(kind) .. " to open")
        return nil
    end
    local def = {}
    for k, v in pairs(t) do if k ~= "kind" then def[k] = v end end
    return neo.puzzle[kind](def)
end

local function busy() return R.caption ~= nil or R.talk ~= nil or R.ending ~= nil end

K.around("apply_pending", "hack_links", 34, function(apply)
    apply()
    if pending and pending.wait <= 0 and not busy() then
        local pd = pending
        pending = nil
        local from = pd.back and pd.origin and R.puzzle == pd.origin and pd.origin or nil
        local opened = open_target(pd.target)
        if opened and from then returns[#returns + 1] = { kind = from.kind, def = from.def, opened = opened } end
        return
    end
    local top = returns[#returns]
    if top and R.puzzle == nil and not busy() and not R.pending then
        returns[#returns] = nil
        K.open(top.kind, top.def)
    end
end)

K.around("advance_timers", "hack_links", 34, function(advance, ms)
    advance(ms)
    if pending and pending.wait > 0 then pending.wait = pending.wait - ms end
end)

-- ── the terminal's own state, kept with the game (a terminal opened again goes on where it was) ──
local function sessions()
    S.hack_terminals = S.hack_terminals or {}
    return S.hack_terminals
end

local function options_of(p) return K.with_defaults(K.presets.terminal.schema, p.def) end

local THEMES = {
    green = { text = { 70, 255, 120 }, screen = { 6, 16, 8 } },
    amber = { text = { 255, 176, 40 }, screen = { 18, 10, 2 } },
    white = { text = { 225, 228, 232 }, screen = { 16, 18, 22 } },
    blue = { text = { 130, 200, 255 }, screen = { 6, 12, 26 } },
}
K.terminal_themes = THEMES

-- ── the file system ─────────────────────────────────────────────────────────
-- `files`: paths to files: a text, or { text, password, unlocked_by (a condition), hidden, set, steps, outcome,
-- open, back }. Folders are the paths' folders; a path ending in "/" is an empty folder.
local function norm_path(path)
    local parts = {}
    for seg in tostring(path or ""):gmatch("[^/]+") do
        if seg == ".." then parts[#parts] = nil elseif seg ~= "." then parts[#parts + 1] = seg end
    end
    return "/" .. table.concat(parts, "/")
end

local function join_path(cwd, name)
    if tostring(name):sub(1, 1) == "/" then return norm_path(name) end
    return norm_path(cwd .. "/" .. name)
end

local function file_system(files)
    local fs = { files = {}, folders = { ["/"] = true } }
    for path, f in pairs(type(files) == "table" and files or {}) do
        local folder_only = tostring(path):sub(-1) == "/"
        local np = norm_path(path)
        if folder_only then
            fs.folders[np] = true
        else
            fs.files[np] = type(f) == "table" and f or { text = f }
        end
        local up = np:match("^(.*)/[^/]*$")
        while up and up ~= "" do
            fs.folders[up] = true
            up = up:match("^(.*)/[^/]*$")
        end
    end
    return fs
end

local function base_name(path) return path:match("([^/]*)$") end

local function entries(fs, folder)
    local out = {}
    local prefix = folder == "/" and "/" or folder .. "/"
    for path in pairs(fs.folders) do
        if path ~= folder and path:sub(1, #prefix) == prefix and not path:sub(#prefix + 1):find("/") then
            out[#out + 1] = base_name(path) .. "/"
        end
    end
    for path, f in pairs(fs.files) do
        if path:sub(1, #prefix) == prefix and not path:sub(#prefix + 1):find("/") and not f.hidden then
            out[#out + 1] = base_name(path)
        end
    end
    table.sort(out)
    return out
end

-- ── the screen's look ───────────────────────────────────────────────────────
-- terminal_screen: the transcript (the newest at the bottom), the prompt with what is typed and a blinking cursor,
-- in the part's `font`, `size`, `text_color` and `color`; `effect` scanlines, glow or both.
local function wrap_rows(text, cols, out)
    text = tostring(text)
    if text == "" then
        out[#out + 1] = ""
        return
    end
    while #text > cols do
        local cut = cols
        local space = text:sub(1, cols + 1):match(".*() ")
        if space and space > cols / 2 then cut = space - 1 end
        out[#out + 1] = text:sub(1, cut)
        text = text:sub(cut + 1):gsub("^ ", "")
    end
    out[#out + 1] = text
end

-- A character's width in a typeface at a size (a fixed-width face's columns), measured once.
local widths = {}
local function char_w(font, size)
    local key = tostring(font) .. "|" .. tostring(size)
    if not widths[key] then
        local _, widest = host.text(string.rep("M", 20), 0, 0, 100000, 1000, size, 255, 255, 255, 255, -1, -1, font, false, true)
        widths[key] = (tonumber(widest) or size * 12) / 20
        if widths[key] <= 0 then widths[key] = size * 0.6 end
    end
    return widths[key]
end
K.char_w = char_w

K.register("look", "terminal_screen", {
    draw = function(p, part, look, on, x, y, w, h)
        local st = p.kit and p.kit.term
        local sx, sy = R.area.x + x, R.area.y + y
        local bg = R.color(look.color or { 6, 16, 8 })
        R.fill(sx, sy, w, h, bg)
        if not st then return end
        local size = look.size or 16
        local cw, lh, pad = char_w(part.font or "courier", size), math.floor(size * 1.3 + 0.5), 10
        local cols = math.max(8, math.floor((w - 2 * pad) / cw))
        local fit = math.max(1, math.floor((h - 2 * pad) / lh))
        local rows = {}
        for _, l in ipairs(st.lines) do wrap_rows(l.text, cols, rows) end
        local q = st.queue[1]
        if q and q.mark then q = nil end
        if q then wrap_rows(q.text:sub(1, st.shown), cols, rows) end
        local cursor_row, cursor_col
        if #st.queue == 0 then
            local typed = tostring(K.get(p, part.id, "value") or "")
            if st.ask then typed = string.rep(part.mask_char or "*", #typed) end
            local line = (st.ask and st.ask_prompt or st.prompt or "") .. typed
            wrap_rows(line, cols, rows)
            cursor_row, cursor_col = #rows, #rows[#rows]
            if cursor_col >= cols then
                rows[#rows + 1] = ""
                cursor_row, cursor_col = #rows, 0
            end
        end
        local first = math.max(1, #rows - fit + 1)
        local c = R.color(look.text_color or { 70, 255, 120 })
        local font = part.font or "courier"
        local effect = part.effect or "none"
        local glow = effect == "glow" or effect == "both"
        for i = first, #rows do
            local ty = sy + pad + (i - first) * lh
            if rows[i] ~= "" then
                if glow then
                    for _, d in ipairs({ { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } }) do
                        host.text(rows[i], sx + pad + d[1], ty + d[2], w - 2 * pad, lh, size, c[1], c[2], c[3], 60, -1, -1, font, false, false)
                    end
                end
                host.text(rows[i], sx + pad, ty, w - 2 * pad, lh, size, c[1], c[2], c[3], c[4], -1, -1, font, false, false)
            end
        end
        if cursor_row and cursor_row >= first and part.cursor ~= "none" then
            local blink = part.blink_ms or 500
            if blink <= 0 or math.floor((p.clock or 0) / blink) % 2 == 0 then
                local cx = sx + pad + cursor_col * cw
                local cy = sy + pad + (cursor_row - first) * lh
                if part.cursor == "bar" then
                    R.fill(cx, cy + 1, 2, lh - 2, c)
                elseif part.cursor == "underline" then
                    R.fill(cx, cy + lh - 3, math.max(2, cw), 2, c)
                else
                    R.fill(cx, cy + 1, math.max(2, cw), lh - 3, c)
                end
            end
        end
        if effect == "scanlines" or effect == "both" then
            for yy = sy, sy + h - 1, 3 do R.fill(sx, yy, w, 1, { 0, 0, 0, 70 }) end
        end
        if glow then
            R.frame(sx + 1, sy + 1, w - 2, h - 2, 3, { c[1], c[2], c[3], 50 })
        end
        R.frame(sx, sy, w, h, 1, { c[1], c[2], c[3], 120 })
    end,
})

-- ── the preset ──────────────────────────────────────────────────────────────
local HELP = {
    theme = "The screen's colors: green on black, amber, white or blue (text_color and screen_color override them)",
    text_color = "The text's color (else the theme's)",
    screen_color = "The screen's color (else the theme's)",
    font = "The typeface: a fixed-width one (courier) keeps columns straight",
    text_size = "The size of the screen's text",
    cursor = "The cursor's shape: block, bar, underline or none",
    blink_ms = "The cursor's blink, on and off, in milliseconds (0: steady)",
    effect = "A look over the screen: none, scanlines, glow or both",
    x = "The screen's left edge", y = "The screen's top edge", w = "The screen's width",
    h = "The screen's height (0: the kit's, less with an on-screen keyboard)",
    warp = "The screen drawn on a warped layer: { x1, y1, x2, y2, x3, y3, x4, y4 }, the four corners the scene's part is laid onto (as a monitor in the scene)",
    layer = "The layer the screen is drawn on (one of the puzzle's layers)",
    prompt = "The prompt before what is typed ({folder}: the folder the player is in)",
    banner = "Lines shown as the terminal first opens",
    history = "Commands kept for the Up and Down keys (0: none)",
    keyboard = "physical: the player's keyboard; onscreen: keys drawn under the screen",
    keys = "The characters of the on-screen keys, in order",
    per_row = "On-screen keys in each row",
    key_size = "Each on-screen key's size, in points",
    input_case = "Letters as typed, or turned to capitals or to small letters",
    max_length = "The most characters a command takes (0: any number)",
    commands = "The commands: { name, aliases, help, usage, args (least arguments), reply (a line or lines; {args}, {arg1}...), set (flags), steps (B6 steps), outcome (B5's), open (a defined puzzle's id, or { kind, ... }), back (true: the terminal comes back after it), when (a condition: the command is there only while it holds), hidden (left out of help), cases = { { arg, reply, set, steps, outcome, open, back } } }",
    case = "Command names: ignore capitals, or match them exactly",
    files = "The file system: { [\"/home/notes.txt\"] = \"text\", [\"/vault/key.txt\"] = { text, password, unlocked_by, hidden, set, steps, outcome, open, back } }; a path ending in / is an empty folder",
    start_folder = "The folder the player starts in",
    builtins = "The built-in commands there: list, open, folder, help, clear (their names from the manifest's texts)",
    solve_on = "What solves the terminal: { command = NAME }, { file = PATH }, { flag = NAME }, or a list of them (all needed)",
    type_cps = "Characters a second that replies are typed out at (0: at once; by level)",
    skip = "A click on the screen or Escape shows the rest of a reply at once",
    open_delay_ms = "The time after a reply is shown before a puzzle a command opens comes up",
    keep_session = "The terminal opened again goes on where it was (its lines, folder, unlocked files)",
    tries = "Wrong passwords before the terminal is lost (0: never; by level)",
    on_lose = "What happens on losing: an outcome such as { leave = true, flag = \"x\" }; nothing given resets the terminal",
    mask_char = "The character shown for each letter of a password",
}

local SCHEMA = {
    { id = "theme", type = "choice", default = "green", choices = { "green", "amber", "white", "blue" }, group = "look", label = "Theme" },
    { id = "text_color", type = "text", group = "look", label = "Text color" },
    { id = "screen_color", type = "text", group = "look", label = "Screen color" },
    { id = "font", type = "choice", default = "courier", choices = { "courier", "courier-bold", "courier-italic", "arial", "arial-bold" }, group = "look", label = "Typeface" },
    { id = "text_size", type = "int", default = 16, min = 6, group = "look", label = "Text size" },
    { id = "cursor", type = "choice", default = "block", choices = { "block", "bar", "underline", "none" }, group = "look", label = "Cursor" },
    { id = "blink_ms", type = "int", default = 500, min = 0, group = "look", label = "Cursor blink (ms)" },
    { id = "effect", type = "choice", default = "none", choices = { "none", "scanlines", "glow", "both" }, group = "look", label = "Screen look" },
    { id = "x", type = "int", default = 40, group = "screen", label = "Left" },
    { id = "y", type = "int", default = 60, group = "screen", label = "Top" },
    { id = "w", type = "int", default = 720, min = 40, group = "screen", label = "Width" },
    { id = "h", type = "int", default = 0, min = 0, group = "screen", label = "Height (0: the kit's)" },
    { id = "warp", type = "list", group = "screen", label = "Warped onto corners (x1, y1, ... x4, y4)" },
    { id = "layer", type = "text", group = "screen", label = "Layer" },
    { id = "prompt", type = "text", default = "{folder}> ", group = "input", label = "Prompt" },
    { id = "banner", type = "list", group = "input", label = "Lines shown first" },
    { id = "history", type = "int", default = 20, min = 0, group = "input", label = "Commands kept for Up and Down" },
    { id = "keyboard", type = "choice", default = "physical", choices = { "physical", "onscreen" }, group = "input", label = "Keyboard" },
    { id = "keys", type = "text", default = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ./", group = "input", label = "On-screen keys" },
    { id = "per_row", type = "int", default = 13, min = 1, group = "input", label = "Keys to a row" },
    { id = "key_size", type = "int", default = 30, min = 8, group = "input", label = "Key size" },
    { id = "input_case", type = "choice", default = "keep", choices = { "keep", "upper", "lower" }, group = "input", label = "Typed as" },
    { id = "max_length", type = "int", default = 60, min = 0, group = "input", label = "Longest command (0: any)" },
    { id = "commands", type = "list", group = "commands", label = "Commands",
        items = {
            { id = "name", type = "text", help = "The word typed to run the command." },
            { id = "aliases", type = "list", help = "Other words that run it." },
            { id = "help", type = "text", help = "Its line in the help command's list." },
            { id = "usage", type = "text", help = "Said when it is given fewer words than args." },
            { id = "args", type = "int", help = "The words it needs after its name (fewer: its usage is said)." },
            { id = "reply", type = "list", help = "The line or lines it answers with ({args}, {arg1}...: the words after it)." },
            { id = "set", type = "list", help = "Flags it sets (names, or names and values)." },
            { id = "steps", type = "list", help = "Steps it runs (B6's steps)." },
            { id = "outcome", type = "function", form = "list", help = "What happens when it is run (an outcome)." },
            { id = "open", type = "function", form = "list", help = "A puzzle it opens: a defined puzzle's id, or { kind, ... }." },
            { id = "back", type = "bool", help = "On (the default): the terminal comes back once the puzzle it opened closes." },
            { id = "when", type = "function", form = "list", help = "A condition: the command is there only while it holds." },
            { id = "hidden", type = "bool", help = "On: left out of the help command's list." },
            { id = "cases", type = "list", help = "Answers by the words after it: { arg, reply, set, steps, outcome, open, back }, the first whose arg fits run instead." },
        } },
    { id = "case", type = "choice", default = "ignore", choices = { "ignore", "exact" }, group = "commands", label = "Command names' capitals" },
    { id = "files", type = "list", group = "files", label = "Files by path" },
    { id = "start_folder", type = "text", default = "/", group = "files", label = "Starting folder" },
    { id = "builtins", type = "list", default = { "list", "open", "folder", "help", "clear" }, group = "files", label = "Built-in commands" },
    { id = "solve_on", type = "list", by_level = true, group = "goal", label = "Solved by" },
    { id = "type_cps", type = "int", default = 60, min = 0, by_level = true, group = "typing", label = "Reply speed (characters a second; 0: at once)" },
    { id = "skip", type = "bool", default = true, group = "typing", label = "Click or Escape shows the rest" },
    { id = "open_delay_ms", type = "int", default = 400, min = 0, group = "typing", label = "Wait before an opened puzzle (ms)" },
    { id = "keep_session", type = "bool", default = true, group = "typing", label = "Goes on where it was" },
    { id = "tries", type = "int", default = 0, min = 0, by_level = true, group = "losing", label = "Lost after wrong passwords (0: never)" },
    { id = "on_lose", type = "function", form = "list", group = "losing", label = "Outcome on losing (else it resets)" },
    { id = "mask_char", type = "text", default = "*", group = "look", label = "Password character" },
}
for _, o in ipairs(SCHEMA) do o.help = HELP[o.id] end

local function goals_of(o)
    local list = o.solve_on
    if type(list) ~= "table" then return nil end
    if list.command or list.file or list.flag then list = { list } end
    local out = {}
    for _, g in ipairs(list) do
        if type(g) == "table" then
            if g.command then out[#out + 1] = { kind = "values", parts = { screen = true }, name = "ran:" .. tostring(g.command):lower() } end
            if g.file then out[#out + 1] = { kind = "values", parts = { screen = true }, name = "read:" .. norm_path(g.file) } end
            if g.flag then out[#out + 1] = { kind = "var", flag = g.flag } end
        end
    end
    return #out > 0 and out or nil
end

-- The answer, for the solver: what solves it, typed in turn: a command named, a file read (opened by the first
-- word that opens files, its password given when it has one), and for a flag, the command or file that sets it. Each
-- line is typed and entered (with an on-screen keyboard, its keys clicked), and the reply waited out.
local function terminal_answer(p)
    local o = options_of(p)
    local fs = file_system(o.files)
    local open = words_of(R.say_text("term_open"))[1] or "cat"
    local lines = {}
    local function sets(t, flag)
        if type(t) ~= "table" then return false end
        for _, f in ipairs(list_of(t.set)) do if f == flag then return true end end
        return type(t.outcome) == "table" and t.outcome.flag == flag
    end
    local function read(path)
        local np = norm_path(path)
        lines[#lines + 1] = open .. " " .. np
        local f = fs.files[np]
        if f and f.password ~= nil then lines[#lines + 1] = tostring(list_of(f.password)[1]) end
    end
    for _, g in ipairs(type(p.make.goals) == "table" and p.make.goals or {}) do
        local name = type(g) == "table" and g.name or nil
        if name and name:match("^ran:") then
            lines[#lines + 1] = name:sub(5)
        elseif name and name:match("^read:") then
            read(name:sub(6))
        elseif type(g) == "table" and g.kind == "var" and g.flag then
            local found = false
            for _, c in ipairs(type(o.commands) == "table" and o.commands or {}) do
                if not found and sets(c, g.flag) then lines[#lines + 1], found = tostring(c.name), true end
                for _, cs in ipairs(type(c) == "table" and type(c.cases) == "table" and c.cases or {}) do
                    if not found and sets(cs, g.flag) then lines[#lines + 1], found = tostring(c.name) .. " " .. tostring(cs.arg), true end
                end
            end
            for path, f in pairs(fs.files) do
                if not found and sets(f, g.flag) then read(path) found = true end
            end
            if not found then return nil end
        else
            return nil
        end
    end
    if #lines == 0 then return nil end
    local keys
    if o.keyboard == "onscreen" then
        keys = {}
        local list = type(o.keys) == "table" and o.keys or {}
        if type(o.keys) == "string" then for ch in o.keys:gmatch(".") do list[#list + 1] = ch end end
        for i, ch in ipairs(list) do
            local k = tostring(ch):lower()
            if keys[k] == nil then keys[k] = "typekey:" .. i end
        end
    end
    local wait = (tonumber(o.type_cps) or 0) > 0 and 2500 or 150
    local out = {}
    for _, line in ipairs(lines) do
        if keys then
            for ch in line:gmatch(".") do
                local key = keys[ch:lower()]
                if not key then return nil end
                out[#out + 1] = "click puzzle:" .. key
            end
            out[#out + 1] = "click puzzle:typekey:enter"
        else
            out[#out + 1] = "type " .. line
            out[#out + 1] = "key 13"
        end
        out[#out + 1] = "wait " .. wait
    end
    return out
end

K.preset("terminal", {
    solve = function(p) return terminal_answer(p) end,
    about = "A command-line screen: a prompt and a scrolling transcript, commands declared as data, and a small file system of folders and files, some locked behind passwords.",
    player = "Types commands and presses Enter: lists folders, reads files, unlocks them with passwords, and runs the commands that matter.",
    examples = { "a computer terminal to search", "an old mainframe's files", "a password-protected log", "a console that starts other puzzles" },
    start = { title = "Terminal", banner = { "Type help for the commands." },
        files = { ["/home/readme.txt"] = "The code word is lantern." }, solve_on = { file = "/home/readme.txt" } },
    schema = SCHEMA,
    expand = function(o)
        local theme = THEMES[o.theme] or THEMES.green
        local onscreen = o.keyboard == "onscreen"
        local h = (o.h and o.h > 0) and o.h or (onscreen and 230 or 380)
        local screen = { id = "screen", x = o.x, y = o.y, w = o.w, h = h, look_kind = "terminal_screen",
            color = o.screen_color or theme.screen, text_color = o.text_color or theme.text, size = o.text_size,
            font = o.font, cursor = o.cursor, blink_ms = o.blink_ms, effect = o.effect, mask_char = o.mask_char,
            values = { value = "", folder = norm_path(o.start_folder) } }
        local m = { reset = { "parts", "values", "hand" }, check = "every_change", parts = { screen } }
        m.takes = { { take = "type", parts = "screen", length = o.max_length, case = o.input_case, keyboard = o.keyboard,
            keys = o.keys, per_row = o.per_row, key_size = o.key_size, enter = "key" } }
        m.goals = goals_of(o)
        if (o.tries or 0) > 0 then m.lose = { tries = o.tries, outcome = o.on_lose } end
        if type(o.warp) == "table" and #o.warp >= 8 then
            screen.layer = o.layer or "screen"
            m.layers = { { id = screen.layer, warp = { quad = o.warp } } }
        elseif o.layer then
            screen.layer = o.layer
        end
        return m
    end,
    enter = function(p)
        local o = options_of(p)
        local fs = file_system(o.files)
        local key = tostring(p.def.id or "terminal")
        local st = o.keep_session and sessions()[key] or nil
        local fresh = st == nil
        if fresh then
            st = {}
            if o.keep_session then sessions()[key] = st end
        end
        p.kit.term = st
        local budget = 0
        local function names_of(text_key)
            return words_of(R.say_text(text_key))
        end
        local function same(a, b)
            if o.case == "exact" then return a == b end
            return tostring(a):lower() == tostring(b):lower()
        end
        local flush
        local function say(text)
            for line in (tostring(text) .. "\n"):gmatch("([^\n]*)\n") do
                st.queue[#st.queue + 1] = { text = line }
            end
            if (o.type_cps or 0) <= 0 and flush then flush() end
        end
        local function say_all(v)
            for _, line in ipairs(list_of(v)) do say(line) end
        end
        local function set_prompt() st.prompt = fill_in(o.prompt, { folder = st.cwd }) end
        -- (An item of the queue reaching the screen: a line shown, or a mark set once the lines before it are shown.)
        local function settle(q)
            if q.mark then
                st.marks[q.mark] = q.value
                if R.puzzle == p then K.set(p, "screen", q.mark, q.value) end
            else
                st.lines[#st.lines + 1] = q
            end
        end
        local function mark(name, value)
            local q = { mark = name, value = value, text = "" }
            if #st.queue > 0 then st.queue[#st.queue + 1] = q else settle(q) end
        end
        local function begin()
            st.lines, st.queue, st.history, st.hist_at, st.ask = {}, {}, st.history or {}, nil, nil
            st.cwd, st.unlocked, st.marks, st.shown = norm_path(o.start_folder), {}, {}, 0
            set_prompt()
            say_all(o.banner)
        end
        local function restore()
            for name, v in pairs(st.marks or {}) do K.init(p, "screen", { [name] = v }) end
            K.init(p, "screen", { folder = st.cwd })
        end
        local function act(x, vals)
            if x.reply ~= nil then
                for _, line in ipairs(list_of(x.reply)) do say(fill_in(line, vals)) end
            end
            set_flags(x.set)
            if x.steps ~= nil then K.run_steps(p, x.steps) end
            if R.puzzle ~= p or p.solving then return end
            if x.outcome ~= nil then K.run_outcome(p, x.outcome) end
            if R.puzzle ~= p or p.solving then return end
            if x.open ~= nil then
                local chars = 0
                for _, q in ipairs(st.queue) do chars = chars + #(q.text or "") end
                local typing = (o.type_cps or 0) > 0 and math.ceil((chars - st.shown) * 1000 / o.type_cps) or 0
                K.hack_open(p, x.open, x.back ~= false, o.open_delay_ms + typing)
            end
        end
        local function read_file(path, f)
            for line in (tostring(f.text or "") .. "\n"):gmatch("([^\n]*)\n") do say(line) end
            mark("read:" .. path, true)
            K.emit(p, "read", "screen", { path = path })
            if R.puzzle ~= p then return end
            act({ set = f.set, steps = f.steps, outcome = f.outcome, open = f.open, back = f.back }, { name = base_name(path) })
        end
        local function locked(path, f)
            if f.password == nil or st.unlocked[path] then return false end
            if f.unlocked_by ~= nil and K.holds(p, f.unlocked_by) then return false end
            return true
        end
        local function builtin(which, args)
            if which == "list" then
                local folder = args[1] and join_path(st.cwd, args[1]) or st.cwd
                if not fs.folders[folder] then say(fill_in(R.say_text("term_no_folder"), { name = args[1] })) return end
                local list = entries(fs, folder)
                if #list == 0 then say(R.say_text("term_empty")) end
                for _, e in ipairs(list) do say(e) end
            elseif which == "open" then
                if not args[1] then say(fill_in(R.say_text("term_usage"), { usage = names_of("term_open")[1] .. " NAME" })) return end
                local path = join_path(st.cwd, args[1])
                local f = fs.files[path]
                if not f then
                    if fs.folders[path] then say(fill_in(R.say_text("term_is_folder"), { name = args[1] }))
                    else say(fill_in(R.say_text("term_no_file"), { name = args[1] })) end
                    return
                end
                if locked(path, f) then
                    st.ask, st.ask_prompt = path, R.say_text("term_password") .. " "
                    return
                end
                read_file(path, f)
            elseif which == "folder" then
                local path = join_path(st.cwd, args[1] or "/")
                if not fs.folders[path] then say(fill_in(R.say_text("term_no_folder"), { name = args[1] })) return end
                st.cwd = path
                set_prompt()
                K.set(p, "screen", "folder", path)
            elseif which == "help" then
                say(R.say_text("term_help_head"))
                for _, c in ipairs(type(o.commands) == "table" and o.commands or {}) do
                    if not c.hidden and (c.when == nil or K.holds(p, c.when)) then
                        say("  " .. tostring(c.usage or c.name) .. (c.help and ("  - " .. c.help) or ""))
                    end
                end
                for _, b in ipairs(list_of(o.builtins)) do
                    local n = names_of("term_" .. b)[1]
                    if n then say("  " .. n .. "  - " .. R.say_text("term_" .. b .. "_help")) end
                end
            elseif which == "clear" then
                st.lines, st.queue, st.shown = {}, {}, 0
            end
        end
        local function find_command(name)
            for _, c in ipairs(type(o.commands) == "table" and o.commands or {}) do
                if type(c) == "table" and (c.when == nil or K.holds(p, c.when)) then
                    if same(c.name, name) then return c end
                    for _, a in ipairs(list_of(c.aliases)) do if same(a, name) then return c end end
                end
            end
            return nil
        end
        local function find_builtin(name)
            for _, b in ipairs(list_of(o.builtins)) do
                for _, n in ipairs(names_of("term_" .. b)) do
                    if tostring(n):lower() == tostring(name):lower() then return b end
                end
            end
            return nil
        end
        local function run(text)
            local w = words_of(text)
            if #w == 0 then return end
            local name, args = w[1], {}
            for i = 2, #w do args[#args + 1] = w[i] end
            local vals = { name = name, args = table.concat(args, " ") }
            for i, a in ipairs(args) do vals["arg" .. i] = a end
            local c = find_command(name)
            if c then
                if #args < (c.args or 0) then say(fill_in(R.say_text("term_usage"), { usage = c.usage or c.name })) return end
                local cname = tostring(c.name):lower()
                K.set(p, "screen", "last", cname)
                K.emit(p, "command", "screen", { name = cname, args = args, text = text })
                if R.puzzle ~= p then return end
                local chosen, case_mark = c, nil
                for _, cs in ipairs(type(c.cases) == "table" and c.cases or {}) do
                    for _, a in ipairs(list_of(cs.arg)) do
                        if not case_mark and (same(a, vals.args) or same(a, args[1] or "")) then
                            chosen, case_mark = cs, "ran:" .. cname .. " " .. tostring(a):lower()
                        end
                    end
                end
                act(chosen, vals)
                if R.puzzle ~= p or p.solving then return end
                mark("ran:" .. cname, true)
                if case_mark then mark(case_mark, true) end
                return
            end
            local b = find_builtin(name)
            if b then
                K.set(p, "screen", "last", b)
                builtin(b, args)
                return
            end
            say(fill_in(R.say_text("term_unknown"), vals))
        end
        local function answer(text)
            local path = st.ask
            st.ask = nil
            local f = fs.files[path]
            if not f then return end
            local ok = false
            for _, pw in ipairs(list_of(f.password)) do
                if K.text_fits then ok = ok or K.text_fits(text, pw, { case = "ignore" })
                else ok = ok or tostring(text):lower() == tostring(pw):lower() end
            end
            if ok then
                st.unlocked[path] = true
                say(R.say_text("term_granted"))
                read_file(path, f)
            else
                say(R.say_text("term_denied"))
                K.wrong(p, nil, true)
            end
        end
        flush = function()
            local q = st.queue
            st.queue, st.shown = {}, 0
            for _, x in ipairs(q) do settle(x) end
        end
        p.kit.term_fns = {
            flush = flush,
            tick = function(ms)
                if #st.queue > 0 then
                    if (o.type_cps or 0) <= 0 then
                        flush()
                    else
                        budget = budget + o.type_cps * ms / 1000
                        while #st.queue > 0 and (budget >= 1 or st.queue[1].mark) do
                            local q = st.queue[1]
                            if q.mark then
                                table.remove(st.queue, 1)
                                settle(q)
                                if R.puzzle ~= p then return end
                                q = st.queue[1]
                                if not q or budget < 1 then break end
                            end
                            local n = math.min(#q.text - st.shown, math.floor(budget))
                            st.shown = st.shown + n
                            budget = budget - n
                            if st.shown >= #q.text and not q.mark then
                                settle(table.remove(st.queue, 1))
                                st.shown = 0
                                budget = math.max(0, budget - 1)
                            end
                        end
                    end
                else
                    budget = 0
                end
                if R.puzzle == p then K.set(p, "screen", "typing", #st.queue > 0) end
                if #st.lines > 400 then
                    local keep = {}
                    for i = #st.lines - 299, #st.lines do keep[#keep + 1] = st.lines[i] end
                    st.lines = keep
                end
            end,
        }
        K.on(p, "type", function(pp, _, id, d)
            if id ~= "screen" or not (d and d.done) or R.puzzle ~= pp then return end
            local text = tostring(d.text or "")
            K.set(pp, "screen", "value", "")
            if #st.queue > 0 then flush() end
            if st.ask then
                st.lines[#st.lines + 1] = { text = st.ask_prompt .. string.rep(o.mask_char or "*", #text), input = true }
                answer(text)
                return
            end
            st.lines[#st.lines + 1] = { text = st.prompt .. text, input = true }
            if text:match("%S") and (o.history or 0) > 0 then
                st.history[#st.history + 1] = text
                while #st.history > o.history do table.remove(st.history, 1) end
            end
            st.hist_at = nil
            run(text)
        end)
        if fresh or not st.lines then begin() else restore() end
        p.kit.term_begin = begin
    end,
    tick = function(p, ms)
        local st, fns = p.kit.term, p.kit.term_fns
        if not (st and fns) then return end
        local o = options_of(p)
        if R.puzzle == p and not R.caption then
            local input = R.input or {}
            for _, key in ipairs(input.keys or {}) do
                if key == 27 and o.skip and #st.queue > 0 then
                    fns.flush()
                elseif (key == 38 or key == 40) and #st.history > 0 and not st.ask then
                    if key == 38 then
                        st.hist_at = math.max(1, (st.hist_at or (#st.history + 1)) - 1)
                    elseif st.hist_at then
                        st.hist_at = st.hist_at + 1
                        if st.hist_at > #st.history then st.hist_at = nil end
                    end
                    K.set(p, "screen", "value", st.hist_at and st.history[st.hist_at] or "")
                end
            end
            local ptr = p.pointer
            if o.skip and ptr and ptr.pressed and #st.queue > 0 then
                local part = K.part(p, "screen")
                if part and ptr.x >= part.x and ptr.x < part.x + part.w and ptr.y >= part.y and ptr.y < part.y + part.h then fns.flush() end
            end
        end
        fns.tick(ms)
    end,
    reset = function(p)
        if p.kit.term_begin then p.kit.term_begin() end
    end,
})
end
