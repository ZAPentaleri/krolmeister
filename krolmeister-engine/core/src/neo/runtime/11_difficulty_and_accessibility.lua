-- Part of the Krolmeister Project (2019-2026).
-- ── difficulty: the levels a game declares, one chosen by the player at each new game ──────────────────────────
-- The manifest's "difficulty": { "levels": [ { "id", "name", "about" }, ... ], "default": "id", "menu": "show" |
-- "change" | "lower" | false }. Levels are listed in their order, easiest first by custom; with more than one, a new game
-- begins with the player's choice. The level is part of the game's state (kept in saves; trying again keeps it).
-- Scripts read it with neo.difficulty() and decide what each level changes; a puzzle maps its settings per level
-- in its `levels` table (08_puzzles.lua).
function R.level_list()
    local d = R.manifest.difficulty
    if R.levels_cache then return R.levels_cache end
    local out = {}
    if type(d) == "table" and type(d.levels) == "table" then
        for i, l in ipairs(d.levels) do
            if type(l) == "string" then l = { id = l } end
            if type(l) == "table" then
                local id = tostring(l.id or ("level" .. i))
                out[#out + 1] = { id = id, name = l.name or id, about = l.about }
            end
        end
    end
    R.levels_cache = out
    return out
end
function R.level_by_id(id)
    for i, l in ipairs(R.level_list()) do
        if l.id == id then return l, i end
    end
    return nil
end
function R.default_level()
    local list = R.level_list()
    if #list == 0 then return nil end
    local d = R.manifest.difficulty
    if R.level_by_id(d.default) then return d.default end
    return list[1].id
end
-- Whether a new game begins with the player choosing a level.
function R.level_choice_needed() return #R.level_list() > 1 end
-- How the menu shows the level: "show" (the default), "change" (a click moves to the next level), "lower" (a click
-- moves to the one before, down to the first), or false.
function R.level_in_menu()
    if #R.level_list() == 0 then return false end
    local m = R.manifest.difficulty.menu
    if m == nil then return "show" end
    return m
end

-- neo.difficulty(): the level's id (nil when the game declares none); neo.difficulty(id) sets it.
function neo.difficulty(id)
    if id ~= nil and R.level_by_id(id) then
        S.difficulty = id
        R.log("difficulty: " .. id)
    end
    if S.difficulty and R.level_by_id(S.difficulty) then return S.difficulty end
    return R.default_level()
end
-- The levels declared, in order: { {id, name, about}, ... }.
function neo.difficulty_levels() return R.copy(R.level_list()) end
-- A value by level: neo.by_difficulty{ easy = 90, hard = 30, default = 60 } gives the level's own, else `default`.
function neo.by_difficulty(t)
    if type(t) ~= "table" then return t end
    local v = t[neo.difficulty() or ""]
    if v == nil then v = t.default end
    return v
end

-- The choice at a new game: every level as a button, its `about` under its name.
function R.draw_level_choice()
    local T = R.theme
    R.blocker("difficulty")
    R.fill(0, 0, R.W, R.H, T.ground)
    local list = R.level_list()
    local rowH, gap = 64, 10
    local w = math.min(560, R.W - 40)
    local h = #list * (rowH + gap) + 100
    local x, y = math.floor((R.W - w) / 2), math.floor((R.H - h) / 2)
    R.ui.panel(x, y, w, h)
    R.text(R.manifest.title or "", x, y + 12, w, 30, T.text_title, T.mark, 0, -1, true, false)
    R.text(R.say_text("choose_difficulty"), x, y + 44, w, 24, T.text_body, T.muted, 0, -1, false, false)
    for i, l in ipairs(list) do
        local by = y + 80 + (i - 1) * (rowH + gap)
        R.panel_button("difficulty:" .. l.id, x + 20, by, w - 40, l.about and 34 or rowH, l.name, function()
            S.difficulty = l.id
            R.log("difficulty: " .. l.id)
            R.begin_game()
        end)
        if l.about then
            R.text(l.about, x + 24, by + 36, w - 48, rowH - 36, T.text_small + 1, T.muted, 0, -1, false, true)
        end
    end
end

-- ── accessibility: the options a game declares, set by the player at any time ───────────────────────────────
-- The manifest's "accessibility": a list of options, each a stock id or { "id", "name", "default", "values" }.
-- Stock options (the engine does what their names say; a game reads them too):
--   no_timers         no countdown runs or shows, and no puzzle is timed (the old "Relaxed")
--   countdown_number  a countdown shown as a bar, or not shown, is shown as minutes and seconds
--   easier_puzzles    puzzles take their `easier` settings; what else it eases is the game's own choice
--   caption_hold      captions stay until clicked
--   caption_speed     captions stay longer: values 1, 1.5, 2 (normal, slower, slowest)
-- A game's own options are on/off, or with `values` ([value, ...] or [[value, "name"], ...]) a choice. They are kept
-- with the player's options, apart from saved games. The manifest's old "relaxed_option" declares no_timers (named
-- by the text "relaxed"), and "relaxed_default" is its default.
R.stock_options = {
    no_timers = { default = false },
    countdown_number = { default = false },
    easier_puzzles = { default = false },
    caption_hold = { default = false },
    caption_speed = { default = 1, values = { { 1, "speed_normal" }, { 1.5, "speed_slower" }, { 2, "speed_slowest" } } },
}
function R.option_list()
    if R.options_cache then return R.options_cache end
    local out, seen = {}, {}
    local function add(o)
        if type(o) == "string" then o = { id = o } end
        if type(o) ~= "table" or o.id == nil or seen[tostring(o.id)] then return end
        local id = tostring(o.id)
        local stock = R.stock_options[id] or {}
        local opt = { id = id, name = o.name, default = o.default, values = o.values or stock.values }
        if opt.default == nil then opt.default = stock.default end
        if opt.default == nil then opt.default = (opt.values and opt.values[1]) or false end
        if type(opt.default) == "table" then opt.default = opt.default[1] end
        seen[id] = true
        out[#out + 1] = opt
    end
    local a = R.manifest.accessibility
    if type(a) == "table" then
        local list = a.options or a
        for _, o in ipairs(list) do add(o) end
    end
    if R.manifest.relaxed_option then
        if seen.no_timers then
            for _, o in ipairs(out) do
                if o.id == "no_timers" and R.manifest.relaxed_default ~= nil and o.default == false then
                    o.default = R.manifest.relaxed_default == true
                end
            end
        else
            add({ id = "no_timers", name = R.say_text("relaxed"), default = R.manifest.relaxed_default == true })
        end
    end
    R.options_cache = out
    return out
end
function R.option_def(id)
    for _, o in ipairs(R.option_list()) do
        if o.id == id then return o end
    end
    return nil
end
-- A choice option's values as { {value, name}, ... }.
function R.option_values(o)
    local out = {}
    for _, v in ipairs(o.values or {}) do
        if type(v) == "table" then out[#out + 1] = { v[1], v[2] } else out[#out + 1] = { v } end
    end
    return out
end
function R.option_name(o)
    if o.name then return o.name end
    return R.say_text(o.id)
end
function R.option_value_text(o, v)
    if not o.values then return R.say_text(v and "on" or "off") end
    for _, pair in ipairs(R.option_values(o)) do
        if pair[1] == v then
            local name = pair[2] or tostring(pair[1])
            return R.default_texts[name] and R.say_text(name) or name
        end
    end
    return tostring(v)
end

-- neo.option(id): the option's value (an option the game does not declare is at its stock default: off);
-- neo.option(id, value) sets it, as the menu does.
function neo.option(id, value)
    local o = R.option_def(id)
    if value ~= nil and o then R.set_option(id, value) end
    if not o then
        local stock = R.stock_options[id]
        if stock then return stock.default end
        return nil
    end
    local v = R.options[id]
    -- (A choice kept by an older engine under "relaxed".)
    if v == nil and id == "no_timers" then v = R.options.relaxed end
    if v == nil then return o.default end
    return v
end
-- The options declared, in order: { {id, name, default, values}, ... }.
function neo.options()
    local out = {}
    for _, o in ipairs(R.option_list()) do
        out[#out + 1] = { id = o.id, name = R.option_name(o), default = o.default, values = R.copy(o.values) }
    end
    return out
end
-- Another name for the no_timers option.
function neo.relaxed() return neo.option("no_timers") == true end

-- The option's next value, as a click in the menu gives it.
function R.next_option_value(o)
    local now = neo.option(o.id)
    if not o.values then return not now end
    local values = R.option_values(o)
    for i, pair in ipairs(values) do
        if pair[1] == now then return values[i % #values + 1][1] end
    end
    return values[1] and values[1][1]
end

-- The menu's options panel: the level (shown, or changed by a click) and each option.
function R.options_offered() return #R.option_list() > 0 or R.level_in_menu() ~= false end
function R.options_entries()
    local entries = {}
    local shown = R.level_in_menu()
    if shown then
        local l = R.level_by_id(neo.difficulty())
        local label = R.say_text("difficulty") .. ": " .. (l and l.name or "")
        local list = R.level_list()
        local _, at = R.level_by_id(neo.difficulty())
        at = at or 1
        local fixed = not (shown == "change" or (shown == "lower" and at > 1))
        entries[#entries + 1] = { "option:difficulty", label, function()
            if shown == "change" then neo.difficulty(list[at % #list + 1].id) end
            if shown == "lower" and at > 1 then neo.difficulty(list[at - 1].id) end
        end, fixed }
    end
    for _, o in ipairs(R.option_list()) do
        entries[#entries + 1] = { "option:" .. o.id, R.option_name(o) .. ": " .. R.option_value_text(o, neo.option(o.id)),
            function() R.set_option(o.id, R.next_option_value(o)) end }
    end
    entries[#entries + 1] = { "menu:back", R.say_text("back"), function() R.panel = "menu" end }
    return entries
end
