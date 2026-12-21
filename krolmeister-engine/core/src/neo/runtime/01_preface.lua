-- Part of the Krolmeister Project (2019-2026).
-- NEO's runtime: what plays a NEO game, written in Lua and run before the game's own scripts. A game describes its
-- scenes, items, characters, conversations and puzzles through the table `neo` (docs/spec/neo-package-format.md
-- lists the API); this plays them. The table `host` holds the engine's own functions (neogame.cpp): drawing,
-- sounds, the babble voice, files and saves, physics (physics.cpp: host.phys_*) and media playback
-- (mediaparts.cpp: host.media_seek, media_rate, media_volume, media_position, media_length). Everything a game's progress is made of is kept in one table, S, so
-- that a save is that table written out.
--
-- The screen is the scene's part (R.area, the top) and the bar (R.bar, below it: the inventory and the buttons).
-- Click places are given in the scene's own points, the scene's part being as large as the scene.

local R = {}
local host = host
neo = { api = host.api }

-- ── chance, the same on every platform ──────────────────────────────────────
math.random = function(m, n)
    local r = host.random() / 2147483648
    if m == nil then return r end
    if n == nil then m, n = 1, m end
    return m + math.floor(r * (n - m + 1))
end
math.randomseed = function() end
neo.random = math.random

-- ── small helpers ───────────────────────────────────────────────────────────
function R.copy(v)
    if type(v) ~= "table" then return v end
    local out = {}
    for k, x in pairs(v) do out[k] = R.copy(x) end
    return out
end

-- A value written as Lua, keys in order, so that the same state always reads the same.
function R.serialize(v, indent)
    indent = indent or ""
    local t = type(v)
    if t == "number" or t == "boolean" or t == "nil" then return tostring(v) end
    if t == "string" then return string.format("%q", v) end
    if t ~= "table" then return "nil" end
    local keys = {}
    for k in pairs(v) do
        if type(k) == "string" or type(k) == "number" then keys[#keys + 1] = k end
    end
    table.sort(keys, function(a, b)
        if type(a) == type(b) then return a < b end
        return type(a) == "number"
    end)
    local inner = indent .. "  "
    local parts = {}
    for _, k in ipairs(keys) do
        local key = type(k) == "number" and ("[" .. k .. "]") or ("[" .. string.format("%q", k) .. "]")
        parts[#parts + 1] = inner .. key .. " = " .. R.serialize(v[k], inner)
    end
    if #parts == 0 then return "{}" end
    return "{\n" .. table.concat(parts, ",\n") .. "\n" .. indent .. "}"
end

-- A value written by R.serialize read back, with nothing else allowed to run; nil if it cannot be read.
function R.unserialize(text)
    if type(text) ~= "string" then return nil end
    local f = loadstring("return " .. text, "=saved")
    if not f then return nil end
    setfenv(f, {})
    local ok, value = pcall(f)
    if ok then return value end
    return nil
end

function R.value(v, ...)
    if type(v) == "function" then return v(...) end
    return v
end

function R.log(line) host.log(line) end

-- A maker's function run so that a mistake in it is reported and the game goes on.
function R.run(f, ...)
    if type(f) ~= "function" then return nil end
    local ok, a, b = pcall(f, ...)
    if not ok then
        R.log("script error: " .. tostring(a))
        R.error_text = tostring(a)
        R.error_left = 8000
        return nil
    end
    return a, b
end

-- ── the screen's parts ──────────────────────────────────────────────────────
R.manifest = host.manifest or {}
R.W, R.H = host.screen()
do
    local scene = R.manifest.scene
    local sw, sh = R.W, R.H - 80
    if type(scene) == "table" and scene[1] and scene[2] then sw, sh = scene[1], scene[2] end
    R.area = { x = math.floor((R.W - sw) / 2), y = 0, w = sw, h = sh }
    local barH = R.H - sh
    if barH < 48 then
        R.bar = { x = 0, y = R.H - 64, w = R.W, h = 64, over = true }
    else
        R.bar = { x = 0, y = sh, w = R.W, h = barH }
    end
end

-- ── colors ──────────────────────────────────────────────────────────────────
-- By name (the sketch scenes' palette), as "#rrggbb" or "#rrggbbaa", or as {r, g, b[, a]}.
R.palette = {
    slate = { 74, 85, 104 }, sand = { 196, 176, 140 }, sage = { 132, 150, 120 }, rose = { 186, 120, 128 },
    night = { 34, 40, 62 }, cream = { 236, 226, 200 }, brick = { 150, 72, 56 }, sea = { 64, 118, 140 },
    plum = { 110, 72, 110 }, moss = { 88, 110, 64 }, wood = { 128, 88, 56 }, stone = { 140, 140, 132 },
    gold = { 214, 172, 64 }, silver = { 186, 190, 196 }, ink = { 28, 30, 38 }, paper = { 244, 238, 220 },
    sky = { 150, 196, 226 }, red = { 196, 64, 56 }, green = { 72, 156, 88 }, blue = { 64, 104, 196 },
    yellow = { 230, 200, 80 }, white = { 255, 255, 255 }, black = { 0, 0, 0 }, gray = { 128, 128, 128 },
    teal = { 56, 140, 132 }, orange = { 222, 132, 56 }, brass = { 181, 148, 80 }, steel = { 112, 124, 138 },
}

function R.color(c, alpha)
    local r, g, b, a = 255, 255, 255, 255
    if type(c) == "string" then
        if c:sub(1, 1) == "#" and #c >= 7 then
            r, g, b = tonumber(c:sub(2, 3), 16) or 255, tonumber(c:sub(4, 5), 16) or 255, tonumber(c:sub(6, 7), 16) or 255
            if #c >= 9 then a = tonumber(c:sub(8, 9), 16) or 255 end
        elseif R.palette[c] then
            r, g, b = R.palette[c][1], R.palette[c][2], R.palette[c][3]
        end
    elseif type(c) == "table" then
        r, g, b, a = c[1] or 255, c[2] or 255, c[3] or 255, c[4] or 255
    end
    return { r, g, b, alpha or a }
end

function R.shade(c, by)
    local k = R.color(c)
    local function f(x) return math.max(0, math.min(255, math.floor(x * by + 0.5))) end
    return { f(k[1]), f(k[2]), f(k[3]), k[4] }
end

-- ── drawing, in the screen's points ─────────────────────────────────────────
function R.fill(x, y, w, h, c)
    c = R.color(c)
    host.fill(x, y, w, h, c[1], c[2], c[3], c[4])
end
function R.frame(x, y, w, h, t, c)
    c = R.color(c)
    host.frame(x, y, w, h, t or 1, c[1], c[2], c[3], c[4])
end
function R.line(x1, y1, x2, y2, t, c)
    c = R.color(c)
    host.line(x1, y1, x2, y2, t or 1, c[1], c[2], c[3], c[4])
end
function R.poly(points, filled, t, c)
    c = R.color(c)
    host.poly(points, filled and true or false, t or 1, c[1], c[2], c[3], c[4])
end
function R.ellipse(cx, cy, rx, ry, filled, t, c)
    c = R.color(c)
    host.ellipse(cx, cy, rx, ry, filled and true or false, t or 1, c[1], c[2], c[3], c[4])
end
-- Text in a box: size in points of line height, align -1/0/1 across and down; gives the height it takes.
function R.text(s, x, y, w, h, size, c, ax, ay, bold, wrap, measure)
    c = R.color(c or "white")
    local kind = bold and R.theme.font_bold or R.theme.font
    if wrap == nil then wrap = true end
    s = tostring(s)
    -- (In the language chosen: 53_languages_and_voices.lua.)
    if R.shown_text then s = R.shown_text(s) end
    return host.text(s, x, y, w, h, size or 16, c[1], c[2], c[3], c[4], ax or -1, ay or -1, kind, wrap, measure and true or false)
end
function R.measure(s, w, size, bold)
    local h, widest = R.text(s, 0, 0, w, 1000, size, "white", -1, -1, bold, true, true)
    return h, widest
end
-- ── the interface's theme (docs/spec/neo-design.md) ─────────────────────────
-- One table of tokens that every part of the default interface draws with: color roles, sizes and typefaces. The
-- manifest's "theme" picks a scheme ("dark", the default, or "light") and may change any token by name; colors are
-- "#rrggbb", "#rrggbbaa", a palette name or {r, g, b[, a]}.
R.theme_schemes = {
    dark = {
        ground = "#16171b", surface = "#202228", raised = "#2a2d35", line = "#3c404b", text = "#e8e7e3", muted = "#a3a6ae",
        accent = "#7ba6e8", accent_text = "#0e1420", selected = "#2e3c52", mark = "#f2c94c",
        danger = "#f07f73", warning = "#e8b04e", success = "#7cc68c", note = "#92b2d4",
        control = "#30343f", control_hover = "#3f4656", control_line = "#545b6b", control_text = "#e8e7e3",
        disabled = "#2a2c32", disabled_text = "#7d8089",
        veil = "#0c0d10cc", veil_text = "#f2f1ec", scrim = "#00000099",
        page = "#f4eedc", page_text = "#1c1e26", page_muted = "#6b655a", page_line = "#80583a", page_tab = "#e2d8bf",
        scene_text = "#f2f1ec", scene_title = "#f2c94c", graybox = "#ff50c8",
    },
    light = {
        ground = "#f4f3ef", surface = "#ffffff", raised = "#ecebe6", line = "#d6d3cb", text = "#22242a", muted = "#5f626a",
        accent = "#3a6bb0", accent_text = "#ffffff", selected = "#dbe6f6", mark = "#94670a",
        danger = "#b3362b", warning = "#8f5a00", success = "#2c7a3c", note = "#4f6a86",
        control = "#ffffff", control_hover = "#eef3fb", control_line = "#c9c5bb", control_text = "#22242a",
        disabled = "#ecebe6", disabled_text = "#808289",
        veil = "#ffffffe0", veil_text = "#22242a", scrim = "#14141873",
        page = "#fffdf6", page_text = "#1c1e26", page_muted = "#6b655a", page_line = "#80583a", page_tab = "#ece4cc",
        scene_text = "#f2f1ec", scene_title = "#f2c94c", graybox = "#ff50c8",
    },
}
R.theme_sizes = {
    radius_control = 4, radius_panel = 6, line_thin = 1, line_thick = 2, focus_width = 2,
    text_small = 13, text_body = 16, text_reply = 15, text_title = 20, text_display = 26,
    font = "arial", font_bold = "arial-bold",
}
function R.make_theme(spec)
    spec = type(spec) == "table" and spec or {}
    local scheme = R.theme_schemes[spec.scheme] or R.theme_schemes.dark
    local t = { scheme = R.theme_schemes[spec.scheme] and spec.scheme or "dark" }
    for k, v in pairs(scheme) do t[k] = R.color(spec[k] ~= nil and spec[k] or v) end
    for k, v in pairs(R.theme_sizes) do
        local given = spec[k]
        if type(v) == "number" then t[k] = tonumber(given) or v else t[k] = type(given) == "string" and given or v end
    end
    return t
end
R.theme = R.make_theme(R.manifest.theme)
function neo.theme() return R.theme end
-- Whether the graybox is on: every place drawn as its sketch, every puzzle part and spot outlined with its id (the
-- manifest's "graybox").
function R.graybox() return R.manifest.graybox == true end

-- ── the interface's components: boxes, buttons, tabs, labels, notices, icons ──
R.ui = {}

-- A box's outline as points: its corners rounded by r (none for r 0), inset by `inset` on every side.
function R.ui.outline(x, y, w, h, r, inset)
    inset = inset or 0
    x, y, w, h = x + inset, y + inset, w - 2 * inset, h - 2 * inset
    r = math.max(0, math.min(r or 0, math.floor(math.min(w, h) / 2)))
    if r == 0 then return { x, y, x + w, y, x + w, y + h, x, y + h } end
    local pts = {}
    local corners = { { x + w - r, y + r, -90 }, { x + w - r, y + h - r, 0 }, { x + r, y + h - r, 90 }, { x + r, y + r, 180 } }
    for _, c in ipairs(corners) do
        for i = 0, 4 do
            local a = math.rad(c[3] + i * 22.5)
            pts[#pts + 1] = c[1] + math.cos(a) * r
            pts[#pts + 1] = c[2] + math.sin(a) * r
        end
    end
    return pts
end

-- A box filled with `face` and edged inside with `edge` `t` points thick, its corners rounded by r.
function R.ui.box(x, y, w, h, r, face, edge, t)
    if face then
        if (r or 0) <= 0 then R.fill(x, y, w, h, face) else R.poly(R.ui.outline(x, y, w, h, r), true, 1, face) end
    end
    if edge and (t or 0) > 0 then
        if (r or 0) <= 0 then
            R.frame(x, y, w, h, t, edge)
        else
            local half = math.floor(t / 2)
            local ex, ey, ew, eh = x + half, y + half, w - t, h - t
            R.poly(R.ui.outline(ex, ey, ew, eh, math.max(0, r - half)), false, t, edge)
        end
    end
end

-- The keyboard's focus ring around a box.
function R.ui.focus_ring(x, y, w, h, r)
    local T = R.theme
    local g = T.focus_width + 1
    R.ui.box(x - g, y - g, w + 2 * g, h + 2 * g, (r or T.radius_control) + g, nil, T.accent, T.focus_width)
end

-- A button: `state` holds hover, disabled, focus, on and primary.
function R.ui.button(x, y, w, h, label, state, size)
    local T = R.theme
    state = state or {}
    local face, edge, ink = T.control, T.control_line, T.control_text
    if state.disabled then
        face, edge, ink = T.disabled, T.line, T.disabled_text
    elseif state.primary then
        face, edge, ink = T.accent, T.accent, T.accent_text
    elseif state.on then
        face, edge = T.selected, T.accent
    end
    if state.hover and not state.disabled then
        if not state.primary then face = T.control_hover end
        edge = T.accent
    end
    R.ui.box(x, y, w, h, T.radius_control, face, edge, T.line_thin)
    if state.focus then R.ui.focus_ring(x, y, w, h, T.radius_control) end
    local icon = type(label) == "string" and label:match("^icon:(%w+)$")
    if icon then
        local s = math.min(w, h) - 12
        R.ui.icon(icon, x + math.floor((w - s) / 2), y + math.floor((h - s) / 2), s, ink)
    else
        R.text(label, x + 4, y, w - 8, h, size or math.min(T.text_body, h - 8), ink, 0, 0, true, false)
    end
end

-- A panel: the surface with its edge, and its title (in the mark color) at the top when given.
function R.ui.panel(x, y, w, h, title)
    local T = R.theme
    R.ui.box(x, y, w, h, T.radius_panel, T.surface, T.control_line, T.line_thick)
    if title and title ~= "" then R.text(title, x, y + 10, w, 30, T.text_title, T.mark, 0, -1, true, false) end
end

-- The veil: the box behind text laid over a scene.
function R.ui.veil(x, y, w, h)
    R.ui.box(x, y, w, h, R.theme.radius_panel, R.theme.veil)
end

-- A label on the veil (a place's or item's name, a sketch's tag); `on` draws it in the mark color.
function R.ui.label(text, x, y, w, h, on, size)
    local T = R.theme
    R.ui.box(x, y, w, h, T.radius_control, on and T.mark or T.veil)
    R.text(text, x + 2, y, w - 4, h, size or T.text_small, on and T.accent_text or T.veil_text, 0, 0, true, false)
end

-- A notice: text on the surface with a rule at its left in the role's color (danger, warning, note, success).
function R.ui.notice(x, y, w, h, text, role, size)
    local T = R.theme
    R.ui.box(x, y, w, h, T.radius_control, T.surface, T.line, T.line_thin)
    R.fill(x, y, 4, h, T[role or "note"] or T.note)
    return R.text(text, x + 12, y + 4, w - 20, h - 8, size or T.text_small, T.text, -1, -1, false, true)
end

-- A row of tabs: `tabs` a list of { key, label }, `on` the key chosen, `act(key)` when one is clicked. On paper
-- (paper = true) a tab not chosen is the page's tab color.
function R.ui.tabs(x, y, w, h, tabs, on, act, paper)
    local T = R.theme
    for i, tab in ipairs(tabs) do
        local tx = x + (i - 1) * (w + 10)
        local chosen = on == tab[1]
        local over = R.input.x >= tx and R.input.x < tx + w and R.input.y >= y and R.input.y < y + h
        local face = chosen and (paper and T.page_line or T.selected) or (paper and T.page_tab or T.control)
        if over and not chosen then face = paper and R.shade(T.page_tab, 0.92) or T.control_hover end
        R.ui.box(tx, y, w, h, T.radius_control, face)
        if chosen then R.fill(tx + 2, y + h - 3, w - 4, 3, paper and T.page or T.accent) end
        local ink = chosen and (paper and T.page or T.text) or (paper and T.page_text or T.control_text)
        R.text(tab[2], tx, y, w, h, T.text_body, ink, 0, 0, true, false)
        local key = tab[3] or tab[1]
        if R.focused(key) then R.ui.focus_ring(tx, y, w, h, T.radius_control) end
        R.focusable(key, function() act(tab[1]) end)
        R.target({ key = key, x = tx, y = y, w = w, h = h, pointer = "use", act = function() act(tab[1]) end })
    end
end

-- The interface's icons, one set shared with the editor (js/theme.js, NeoTheme.ICONS): strokes on a 16 by 16 grid,
-- each { "line", x1, y1, x2, y2, ... } (a path), { "fill", x1, y1, ... } (a filled shape) or { "dot", x, y, r }.
R.ui.ICONS = {
    add = { { "line", 8, 3, 8, 13 }, { "line", 3, 8, 13, 8 } },
    remove = { { "line", 4, 4, 12, 12 }, { "line", 12, 4, 4, 12 } },
    close = { { "line", 4, 4, 12, 12 }, { "line", 12, 4, 4, 12 } },
    minus = { { "line", 3, 8, 13, 8 } },
    up = { { "fill", 8, 4, 13, 11, 3, 11 } },
    down = { { "fill", 3, 5, 13, 5, 8, 12 } },
    left = { { "fill", 11, 3, 11, 13, 4, 8 } },
    right = { { "fill", 5, 3, 12, 8, 5, 13 } },
    play = { { "fill", 5, 3, 13, 8, 5, 13 } },
    check = { { "line", 3, 8, 7, 12, 13, 4 } },
    dot = { { "dot", 8, 8, 4 } },
    menu = { { "line", 3, 4, 13, 4 }, { "line", 3, 8, 13, 8 }, { "line", 3, 12, 13, 12 } },
}
function R.ui.icon(name, x, y, size, color)
    local icon = R.ui.ICONS[name]
    if not icon then return end
    local k = size / 16
    local weight = math.max(1, math.floor(1.75 * k + 0.5))
    for _, s in ipairs(icon) do
        if s[1] == "dot" then
            R.ellipse(x + s[2] * k, y + s[3] * k, s[4] * k, s[4] * k, true, 1, color)
        else
            local pts = {}
            for i = 2, #s do pts[#pts + 1] = (i % 2 == 0 and x or y) + s[i] * k end
            if s[1] == "fill" then
                R.poly(pts, true, 1, color)
            else
                for i = 1, #pts - 2, 2 do R.line(pts[i], pts[i + 1], pts[i + 2], pts[i + 3], weight, color) end
            end
        end
    end
end

-- The keyboard's way through the open panel: each frame the controls that take it are listed in drawing order
-- (R.focusable), and R.focus_key, once Tab or an arrow key has been pressed, names the one in focus.
R.focus_list, R.focus_key = {}, nil
function R.focusable(key, act) R.focus_list[#R.focus_list + 1] = { key = key, act = act } end
function R.focused(key) return R.focus_key ~= nil and R.focus_key == key end

-- A button: a rounded box with a word (or "icon:NAME") in it.
function R.button_box(x, y, w, h, label, hovered, disabled, size, focus)
    R.ui.button(x, y, w, h, label, { hover = hovered, disabled = disabled, focus = focus }, size)
end

-- ── texts of NEO's own interface, which a game may word otherwise in its manifest ("texts") ──
R.default_texts = {
    cannot_use = "That doesn't work here.",
    nothing_happens = "Nothing happens.",
    time_up = "Time is up.",
    menu = "Menu", journal = "Journal", tasks = "Tasks", hint = "Hint",
    resume = "Resume", save = "Save", load = "Load", new_game = "New game", quit = "Quit", back = "Back",
    try_again = "Try again", play_again = "Play again", leave = "Leave", try = "Try",
    empty_slot = "(empty)", slot = "Slot", saved = "Game saved.", loaded = "Game loaded.",
    no_hint = "No hint just now.", the_end = "The End", lost = "Not this time", day = "Day",
    no_entries = "Nothing yet.", wrong = "That isn't right.", play = "Play", relaxed = "Relaxed: no countdowns",
    on = "on", off = "off", options = "Options", difficulty = "Difficulty", choose_difficulty = "Choose how to play",
    no_timers = "No timers", countdown_number = "Countdown shown as a number", easier_puzzles = "Easier puzzles",
    caption_hold = "Captions wait for a click", caption_speed = "Caption speed", speed_normal = "normal",
    speed_slower = "slower", speed_slowest = "slowest", skip = "Skip", clear = "Clear", enter = "Enter",
}
function R.say_text(key)
    local texts = R.manifest.texts
    if type(texts) == "table" and texts[key] then return texts[key] end
    return R.default_texts[key] or key
end
