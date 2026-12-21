-- Part of the Krolmeister Project (2019-2026).
-- Languages and voices.
--
-- Lines: every line a game says or shows (a caption, a reply, a Look line, an item's name, a journal entry, a task,
-- a hint, a document's text, a puzzle's words, the credits) is known by an id: the one the game gives it (`id` on a
-- line, neo.lines for the rest; the editor gives every line one), else one made from its text ("x" and eight
-- hexadecimal digits of its hash, host.text_id).
--
-- Languages: the manifest's "languages" lists them, its source language first. Each other language is a table of
-- translations by line id (a JSON file, languages/ID.json unless another is named), with the interface's own words,
-- changes to the manifest's words, a typeface of its own and pictures of its own. Text is translated as it is said
-- (a caption, so that its voice and its time are the translation's) and as it is drawn (everything else); a line the
-- table lacks stays as it is. The player chooses the language in the options, and at the first start when the game
-- has more than one, the system's language chosen first where the client knows it.
--
-- Recorded voices: a line with a recording (voices/LANGUAGE/ID.ogg or .wav; voices/LANGUAGE/SPEAKER/ID first) is heard
-- from it, through its speaker's filter, instead of the babble; its caption lasts as long as the recording. A line with
-- no recording has its babble, or silence when the game says so. Music is lowered under a recorded line. Cue marks
-- ("|" in a line) split it into parts shown in turn: at the recording's cue times, else spread over its length.

-- ── the languages declared ──────────────────────────────────────────────────
R.lang = {
    list = {}, by_id = {}, source = "en", now = nil, data = nil, source_data = nil,
    source_lines = {}, id_of = {}, memo = {}, files = {}, no_file = {}, overlay_undo = {}, initial = nil, ask = false,
    duck_level = 100, duck_set = nil, fonts = {},
}
local LG = R.lang

-- Languages' own names, for a list that does not name them.
R.language_names = {
    en = "English", de = "Deutsch", fr = "Français", es = "Español", it = "Italiano", nl = "Nederlands", pt = "Português",
    sv = "Svenska", nb = "Norsk", no = "Norsk", da = "Dansk", fi = "Suomi", is = "Íslenska", pl = "Polski", cs = "Čeština",
    sk = "Slovenčina", hu = "Magyar", ro = "Română", el = "Ελληνικά", tr = "Türkçe", ru = "Русский", uk = "Українська",
    ja = "日本語", zh = "中文", ko = "한국어", he = "עברית", ar = "العربية", ca = "Català", eu = "Euskara", ga = "Gaeilge",
}

for k, v in pairs({ language = "Language", voice_volume = "Voice volume", choose_language = "Choose a language" }) do
    if R.default_texts[k] == nil then R.default_texts[k] = v end
end

do
    local spec = R.manifest.languages
    local list = type(spec) == "table" and (spec.list or (spec[1] ~= nil and spec)) or nil
    if type(list) ~= "table" or #list == 0 then list = { R.manifest.language or "en" } end
    for i, e in ipairs(list) do
        if type(e) == "string" then e = { id = e } end
        if type(e) == "table" and e.id then
            local id = tostring(e.id)
            local entry = { id = id, name = e.name, file = e.file, font = e.font, font_bold = e.font_bold, voices = e.voices }
            if not LG.by_id[id] then
                LG.list[#LG.list + 1] = entry
                LG.by_id[id] = entry
            end
        end
    end
    LG.source = LG.list[1].id
    LG.now = LG.source
    LG.settings = type(spec) == "table" and spec or {}
end

-- A language's table, read once: its file as JSON with the list's settings over it; nil when it has none.
function R.language_data(id)
    if LG.files[id] ~= nil then return LG.files[id] or nil end
    local entry = LG.by_id[id]
    local data = false
    if entry then
        local path = entry.file or ("languages/" .. id .. ".json")
        local text = host.read(path)
        if text then
            local t, why = host.json(text)
            if type(t) == "table" then
                data = t
            else
                R.log("language " .. id .. ": " .. path .. " is not a table of JSON: " .. tostring(why))
            end
        elseif entry.file or id ~= LG.source then
            R.log("language " .. id .. ": " .. path .. " is missing")
        end
        if data or id ~= LG.source then
            data = data or {}
            for _, k in ipairs({ "name", "font", "font_bold", "voices" }) do
                if entry[k] ~= nil then data[k] = entry[k] end
            end
            if type(data.lines) ~= "table" then data.lines = {} end
            if type(data.texts) ~= "table" then data.texts = {} end
        end
    end
    LG.files[id] = data
    return data or nil
end

function R.language_name(id)
    local entry = LG.by_id[id]
    if not entry then return tostring(id) end
    local data = R.language_data(id)
    return entry.name or (data and data.name) or R.language_names[id] or R.language_names[id:match("^(%a+)") or ""] or id
end

-- The language of the list a tag names ("de-AT" takes "de-AT", else "de"); nil when none does.
function R.language_for(tag)
    if type(tag) ~= "string" or tag == "" then return nil end
    tag = tag:gsub("_", "-")
    local lower = tag:lower()
    for _, e in ipairs(LG.list) do
        if e.id:lower() == lower then return e.id end
    end
    local first = lower:match("^(%a+)")
    for _, e in ipairs(LG.list) do
        if e.id:lower() == first or e.id:lower():match("^(%a+)") == first then return e.id end
    end
    return nil
end

-- ── lines and their ids ─────────────────────────────────────────────────────
-- neo.lines{ id = "text", ... }: the game's lines by id (the editor writes every line so); a text is then known by
-- its id wherever it is said or shown.
function neo.lines(t)
    if type(t) ~= "table" then return end
    for id, text in pairs(t) do
        if type(text) == "table" then text = text.text end
        if type(text) == "string" then
            LG.source_lines[tostring(id)] = text
            if LG.id_of[text] == nil then LG.id_of[text] = tostring(id) end
        end
    end
    LG.memo = {}
end

-- A text said or shown with an id of its own is known by that id where it is shown without it (a reply in the list).
function R.learn_line_id(text, id)
    if type(text) == "string" and id ~= nil and id ~= "" and LG.id_of[text] == nil then
        LG.id_of[text] = tostring(id)
        LG.memo[text] = nil
    end
end
local function learn_lines(say)
    if type(say) ~= "table" then return end
    for _, line in ipairs(say) do
        if type(line) == "table" and line.id then R.learn_line_id(line[2] or line.text, line.id) end
    end
end
local base_conversation = neo.conversation
neo.conversation = function(id, def)
    local function learn(d)
        for _, node in pairs(type(d.nodes) == "table" and d.nodes or {}) do
            if type(node) == "table" then
                learn_lines(node.say)
                for _, r in ipairs(type(node.replies) == "table" and node.replies or {}) do
                    if type(r) == "table" and r.id then R.learn_line_id(r[1] or r.text, r.id) end
                    if type(r) == "table" then learn_lines(r.say) end
                end
            end
        end
        return d
    end
    if def == nil then return function(d) return base_conversation(id, learn(d)) end end
    return base_conversation(id, learn(def))
end

-- The text of a line the game gave an id (neo.lines), in the language it is written in.
function R.line_text(id) return LG.source_lines[tostring(id)] end

function R.line_id(text, id)
    if id ~= nil and id ~= "" then return tostring(id) end
    text = tostring(text)
    return LG.id_of[text] or host.text_id(text)
end
neo.line_id = function(text) return R.line_id(text) end

local function text_of(e)
    if type(e) == "string" then return e end
    if type(e) == "table" and type(e.text) == "string" then return e.text end
    return nil
end

-- A text in the language now: the translation, its line's id, and its entry in the table (nil when there is none);
-- the text as it is when the table lacks it.
function R.translate(text, id)
    text = tostring(text)
    local key = R.line_id(text, id)
    local data = LG.data
    if not data then
        local src = LG.source_data
        return text, key, src and src.lines and src.lines[key] or nil
    end
    local e = data.lines[key]
    local t = text_of(e)
    if (t == nil or t == "") and id ~= nil and id ~= "" then
        local other = LG.id_of[text] or host.text_id(text)
        if other ~= key and text_of(data.lines[other]) then e, t = data.lines[other], text_of(data.lines[other]) end
    end
    if t == nil or t == "" then return text, key, nil end
    return t, key, e
end

-- Text as it is drawn: in the language now (kept, so that each text is looked up once a language).
function R.shown_text(s)
    if not LG.data then return s end
    local m = LG.memo[s]
    if m then return m end
    m = R.translate(s)
    LG.memo[s] = m
    return m
end

-- neo.text(text[, values]): the text in the language now, each "{name}" in it filled from values.
-- (What each text made so came from, for the log of a caption made of one.)
LG.made = {}
function neo.text(text, values)
    text = tostring(text)
    local t = R.translate(text)
    local function filled(s)
        if type(values) ~= "table" then return s end
        return (s:gsub("{([%w_]+)}", function(k)
            if values[k] == nil then return nil end
            return tostring(values[k])
        end))
    end
    local out = filled(t)
    if t ~= text then LG.made[out] = filled(text) end
    return out
end

-- ── the interface's words, and the manifest's ───────────────────────────────
local base_say_text = R.say_text
function R.say_text(key)
    local data = LG.data
    local t = data and data.texts[key]
    if type(t) == "string" and t ~= "" then return t end
    return base_say_text(key)
end

-- A language's changes to the manifest (its "manifest"), laid over it; the last ones taken back first.
local function undo_overlay()
    for i = #LG.overlay_undo, 1, -1 do
        local u = LG.overlay_undo[i]
        u[1][u[2]] = u[3]
    end
    LG.overlay_undo = {}
end
local function overlay(into, over)
    for k, v in pairs(over) do
        if type(v) == "table" and type(into[k]) == "table" then
            overlay(into[k], v)
        else
            LG.overlay_undo[#LG.overlay_undo + 1] = { into, k, into[k] }
            into[k] = R.copy(v)
        end
    end
end

-- Words made of parts (an option's name and value, the clock): each part in the language now.
local base_option_name = R.option_name
function R.option_name(o) return R.translate(base_option_name(o)) end
local base_value_text = R.option_value_text
function R.option_value_text(o, v)
    if o.id == "language" then return R.language_name(v) end
    return R.translate(base_value_text(o, v))
end
local base_clock_text = neo.clock.text
function neo.clock.text()
    if not LG.data then return base_clock_text() end
    local clock = R.manifest.clock
    local names = clock and clock.day_names
    if type(names) ~= "table" then return base_clock_text() end
    local saved = {}
    for i, n in ipairs(names) do
        saved[i] = n
        names[i] = R.translate(n)
    end
    local text = base_clock_text()
    for i, n in ipairs(saved) do names[i] = n end
    return text
end

-- ── choosing the language ───────────────────────────────────────────────────
function R.use_language(id)
    local entry = LG.by_id[id] or LG.list[1]
    LG.now = entry.id
    LG.source_data = R.language_data(LG.source)
    if LG.source_data and type(LG.source_data.lines) == "table" then
        for k, v in pairs(LG.source_data.lines) do
            local t = text_of(v)
            if t and LG.source_lines[k] == nil then neo.lines({ [k] = t }) end
        end
    end
    local data = entry.id ~= LG.source and R.language_data(entry.id) or nil
    LG.data = data
    LG.memo = {}
    undo_overlay()
    if data and type(data.manifest) == "table" then overlay(R.manifest, data.manifest) end
    R.levels_cache, R.options_cache = nil, nil
    R.use_language_fonts(entry.id, data)
    if data or LG.swapped then
        LG.swapped = data ~= nil
        host.picture_swaps(data and type(data.pictures) == "table" and data.pictures or {}, data and ("languages/" .. entry.id .. "/") or "")
    end
    if #LG.list > 1 then R.log("language: " .. entry.id) end
end

-- A language's typeface: its font (and font_bold) as the interface's text, every other typeface the game has taken
-- for a character the one in use cannot draw. A font is a file of the game's, or a kind already known by its name
-- ("arial", "courier", one of the manifest's "fonts").
LG.base_font, LG.base_font_bold = R.theme.font, R.theme.font_bold
local function is_kind(name) return not name:find("[./]") end
function R.use_language_fonts(id, data)
    local font, bold = LG.base_font, LG.base_font_bold
    if data and type(data.font) == "string" and is_kind(data.font) then
        font = data.font
        bold = type(data.font_bold) == "string" and is_kind(data.font_bold) and data.font_bold or data.font
        LG.fonts[font], LG.fonts[bold] = true, true
    elseif data and type(data.font) == "string" then
        local kind = "language-" .. id
        if LG.fonts[kind] == nil then LG.fonts[kind] = host.font(kind, data.font) and true or false end
        if LG.fonts[kind] then
            font, bold = kind, kind
            if type(data.font_bold) == "string" then
                local bkind = kind .. "-bold"
                if LG.fonts[bkind] == nil then LG.fonts[bkind] = host.font(bkind, data.font_bold) and true or false end
                if LG.fonts[bkind] then bold = bkind end
            end
        else
            R.log("language " .. id .. ": the typeface " .. data.font .. " cannot be read")
        end
    end
    if data and type(data.fallback_fonts) == "table" then
        for i, path in ipairs(data.fallback_fonts) do
            local kind = "language-" .. id .. "-fallback" .. i
            if LG.fonts[kind] == nil then LG.fonts[kind] = host.font(kind, tostring(path)) and true or false end
        end
    end
    R.theme.font, R.theme.font_bold = font, bold
    if #LG.list < 2 and not data then return end
    local kinds, seen = {}, {}
    local function add(k)
        if k and not seen[k] then
            seen[k] = true
            kinds[#kinds + 1] = k
        end
    end
    add(font)
    add(bold)
    for _, e in ipairs(LG.list) do
        local k = "language-" .. e.id
        if LG.fonts[k] then add(k) end
        if LG.fonts[k .. "-bold"] then add(k .. "-bold") end
        for i = 1, 8 do if LG.fonts[k .. "-fallback" .. i] then add(k .. "-fallback" .. i) end end
    end
    add(LG.base_font)
    add(LG.base_font_bold)
    local own = {}
    for kind in pairs(type(R.manifest.fonts) == "table" and R.manifest.fonts or {}) do own[#own + 1] = tostring(kind) end
    table.sort(own)
    for _, kind in ipairs(own) do add(kind) end
    add("arial")
    add("arial-bold")
    host.font_fallbacks(kinds)
end

function neo.language(id)
    if id ~= nil and LG.by_id[tostring(id)] then R.set_option("language", tostring(id)) end
    return LG.now
end
function neo.languages()
    local out = {}
    for _, e in ipairs(LG.list) do out[#out + 1] = { id = e.id, name = R.language_name(e.id) } end
    return out
end

-- ── the player's options: the language, and the voices' loudness ────────────
local base_option_list = R.option_list
function R.option_list()
    if R.options_cache then return R.options_cache end
    local out = base_option_list()
    local has = {}
    for _, o in ipairs(out) do has[o.id] = true end
    if #LG.list > 1 and not has.language then
        local values = {}
        for _, e in ipairs(LG.list) do values[#values + 1] = { e.id, e.id } end
        table.insert(out, 1, { id = "language", default = LG.initial or LG.source, values = values })
    end
    if R.manifest.recordings and not has.voice_volume then
        out[#out + 1] = { id = "voice_volume", default = 100, values = { { 100, "100%" }, { 75, "75%" }, { 50, "50%" }, { 25, "25%" }, { 0, "0%" } } }
    end
    R.options_cache = out
    return out
end

local base_set_option = R.set_option
function R.set_option(name, value)
    base_set_option(name, value)
    if name == "language" and LG.by_id[tostring(value)] and tostring(value) ~= LG.now then R.use_language(tostring(value)) end
    if name == "voice_volume" then host.volume("voice", tonumber(value) or 100) end
end

-- The language a game begins in: one a test or client fixes; else the player's choice kept; else the system's (or
-- the manifest's "default", or the first), asked at a first start when there are several.
local base_load_options = R.load_options
function R.load_options()
    base_load_options()
    local system, fixed = host.language()
    if fixed == "first" then fixed = LG.source end
    -- (The manifest's "start": a language the game always begins in, as the editor's Play in a language writes it.)
    if not fixed and LG.by_id[tostring(LG.settings.start or "")] then fixed = tostring(LG.settings.start) end
    local chosen = R.options.language
    local initial
    if fixed and LG.by_id[fixed] then
        initial = fixed
    elseif fixed and R.language_for(fixed) then
        initial = R.language_for(fixed)
    elseif chosen ~= nil and LG.by_id[tostring(chosen)] then
        initial = tostring(chosen)
    else
        initial = R.language_for(system) or (LG.by_id[LG.settings.default or ""] and LG.settings.default) or LG.source
        LG.ask = #LG.list > 1 and LG.settings.ask ~= false and not fixed
    end
    LG.initial = initial
    R.options_cache = nil
    R.use_language(initial)
    if R.manifest.recordings and neo.option("voice_volume") ~= nil then host.volume("voice", tonumber(neo.option("voice_volume")) or 100) end
end

local base_new_game = R.new_game
function R.new_game()
    if LG.ask then
        R.choosing_language = true
        R.focus_key = "language:" .. LG.now
        return
    end
    return base_new_game()
end

-- The choice at a first start: every language as a button in its own name; the system's first.
function R.draw_language_choice()
    local T = R.theme
    R.blocker("language")
    R.fill(0, 0, R.W, R.H, T.ground)
    local rowH, gap = 44, 8
    local w = math.min(480, R.W - 40)
    local h = #LG.list * (rowH + gap) + 100
    local x, y = math.floor((R.W - w) / 2), math.floor((R.H - h) / 2)
    R.ui.panel(x, y, w, h)
    R.text(R.manifest.title or "", x, y + 12, w, 30, T.text_title, T.mark, 0, -1, true, false)
    R.text(R.say_text("choose_language"), x, y + 44, w, 24, T.text_body, T.muted, 0, -1, false, false)
    for i, e in ipairs(LG.list) do
        local by = y + 80 + (i - 1) * (rowH + gap)
        R.panel_button("language:" .. e.id, x + 20, by, w - 40, rowH, R.language_name(e.id), function()
            LG.ask = false
            R.choosing_language = nil
            R.set_option("language", e.id)
            if LG.now ~= e.id then R.use_language(e.id) end
            base_new_game()
        end)
    end
end

local base_frame = neo_frame
function neo_frame(input)
    if R.choosing_language then
        R.input = input
        R.targets, R.focus_list = {}, {}
        R.draw_language_choice()
        local over = R.target_at(input.x, input.y)
        R.hovered_key = over and over.key or nil
        if input.pointer and input.x >= 0 then R.draw_pointer((over and over.pointer) or "arrow", input.x, input.y) end
        if input.released then
            local t = R.target_at(input.x, input.y)
            if t and t.act then R.run(t.act) end
        end
        R.focus_keys(input)
        return
    end
    base_frame(input)
    R.update_ducking(input.ms or 0)
end
-- (The choice's keys: R.focus_keys works while a panel, an ending or a choice is open.)
local base_focus_keys = R.focus_keys
function R.focus_keys(input)
    if not R.choosing_language then return base_focus_keys(input) end
    local was = R.choosing
    R.choosing = true
    local taken = base_focus_keys(input)
    R.choosing = was
    return taken
end

-- ── recorded voices ─────────────────────────────────────────────────────────
-- The manifest's "recordings": { "folder": "voices", "fallback": "babble" | "silence", "duck": { "to": 40, "ms": 250,
-- "under": "recordings" | "voices" } or false }.
function R.recordings()
    local r = R.manifest.recordings
    if r == nil or r == false then return nil end
    return type(r) == "table" and r or {}
end

-- Whose recordings the language now is heard with: its own, another language's (its "voices"), or none (false).
function R.voice_language()
    local data = LG.data
    local v = data and data.voices
    if LG.now == LG.source then
        local e = LG.by_id[LG.source]
        v = e and e.voices
    end
    if v == false then return nil end
    if type(v) == "string" and LG.by_id[v] then return v end
    return LG.now
end

-- The recording of a line by its id and speaker, played on the voices' channel: its length, or nil when it has none.
function R.play_recording(id, who, filter, volume)
    local rec = R.recordings()
    if not rec then return nil end
    local lang = R.voice_language()
    if not lang then return nil end
    local folder = (rec.folder or "voices") .. "/" .. lang .. "/"
    local names = {}
    if who then
        names[#names + 1] = folder .. who .. "/" .. id .. ".ogg"
        names[#names + 1] = folder .. who .. "/" .. id .. ".wav"
    end
    names[#names + 1] = folder .. id .. ".ogg"
    names[#names + 1] = folder .. id .. ".wav"
    for _, path in ipairs(names) do
        if not LG.no_file[path] then
            local ms = host.voice(1, path, filter or "", volume or 100)
            if ms then return ms, path end
            LG.no_file[path] = true
        end
    end
    return nil
end

-- ── captions, timed by their voice ──────────────────────────────────────────
-- A caption's parts, split at its cue marks ("|"), each with its text and its length in letters.
local function parts_of(text)
    if not text:find("|", 1, true) then return { { text = text, letters = #text } } end
    local out = {}
    for piece in (text .. "|"):gmatch("(.-)|") do
        piece = piece:gsub("^%s+", ""):gsub("%s+$", "")
        if piece ~= "" then out[#out + 1] = { text = piece, letters = #piece } end
    end
    if #out == 0 then out[1] = { text = text, letters = #text } end
    return out
end

function R.start_caption(c)
    local ch = R.character(c.who)
    R.learn_line_id(c.text, c.id)
    local text, key, entry = R.translate(c.text, c.id)
    if text ~= c.text then c.source = c.text elseif LG.made[c.text] then c.source = LG.made[c.text] end
    c.line = key
    local parts = parts_of(text)
    local whole = {}
    for i, p in ipairs(parts) do whole[i] = p.text end
    whole = table.concat(whole, " ")
    local filter = c.filter or ch.filter or ""
    local voice = ch.voice
    local rec = R.recordings()
    local ms = R.play_recording(key, c.who, filter, type(voice) == "table" and voice.volume or 100)
    c.recorded = ms ~= nil
    if not ms then
        ms = 0
        if voice ~= false and R.manifest.babble ~= false and not (rec and rec.fallback == "silence") then
            ms = R.babble(1, whole, c.who, voice, filter)
        end
    end
    -- (The player's caption speed stretches the reading time; the voice is never cut short. A recording sets the
    -- time at the normal speed.)
    local speed = tonumber(neo.option("caption_speed")) or 1
    local reading = (900 + 45 * #whole) * speed
    if c.recorded then
        c.left = speed > 1 and math.max(ms + 300, reading) or (ms + 300)
    else
        c.left = math.max(ms + 350, reading)
    end
    if #parts > 1 then
        local cues = (type(entry) == "table" and type(entry.cues) == "table" and entry.cues) or (type(c.cues) == "table" and c.cues) or nil
        local total = 0
        for _, p in ipairs(parts) do total = total + p.letters end
        local span = c.recorded and ms or (ms > 0 and ms or (c.left - 350))
        local at = 0
        for i, p in ipairs(parts) do
            if i == 1 then
                p.at = 0
            elseif cues and c.recorded and tonumber(cues[i - 1]) then
                p.at = tonumber(cues[i - 1])
            else
                p.at = math.floor(span * at / math.max(1, total))
            end
            at = at + p.letters
        end
        if not c.recorded then
            local last = parts[#parts]
            c.left = math.max(c.left, last.at + (900 + 45 * last.letters) * speed)
        end
        c.parts = parts
    end
    c.whole = whole
    c.text = parts[1].text
    c.elapsed = 0
    c.character = ch
    R.caption = c
    local name = ch.name ~= "" and R.translate(ch.name) or ""
    R.log("caption: " .. (name ~= "" and (name .. ": ") or "") .. whole)
    if c.source then R.log("caption source: " .. (ch.name ~= "" and (ch.name .. ": ") or "") .. c.source:gsub("%s*|%s*", " ")) end
    if c.recorded then R.log("caption voice: " .. key .. " " .. math.floor(ms) .. " ms") end
end

local base_advance = R.advance_captions
function R.advance_captions(ms)
    local c = R.caption
    if c and c.parts then
        c.elapsed = (c.elapsed or 0) + ms
        local at = 1
        for i, p in ipairs(c.parts) do if c.elapsed >= p.at then at = i end end
        if c.part ~= at then
            c.part = at
            c.text = c.parts[at].text
        end
    end
    base_advance(ms)
end

-- Music lowered under a voice: to the manifest's duck "to" (a share of its own loudness, 40 if not said) over "ms".
local base_music = neo.music
function neo.music(name, opts)
    local was = R.music_now
    base_music(name, opts)
    if R.music_now ~= was or not name then
        R.music_volume = (opts and opts.volume) or 70
        LG.duck_set = nil
    end
end
function R.update_ducking(ms)
    local rec = R.recordings()
    local duck = rec and rec.duck
    if not rec or duck == false or not R.music_now then return end
    duck = type(duck) == "table" and duck or {}
    local under = duck.under or "recordings"
    local c = R.caption
    local voiced = c ~= nil and (c.recorded or under == "voices") and host.playing(1)
    local target = voiced and math.max(0, math.min(100, tonumber(duck.to) or 40)) or 100
    local step = 100 * ms / math.max(1, tonumber(duck.ms) or 250)
    local level = LG.duck_level
    if level < target then level = math.min(target, level + step) elseif level > target then level = math.max(target, level - step) end
    LG.duck_level = level
    local volume = math.floor((R.music_volume or 70) * level / 100 + 0.5)
    if volume ~= LG.duck_set then
        LG.duck_set = volume
        host.media_volume(2, volume)
    end
end
