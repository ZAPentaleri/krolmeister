-- Part of the Krolmeister Project (2019-2026).
-- ── releases: the game's version in its saves, upgrades between versions, the credits and achievements ──────
-- Every addition is optional: a game that declares none of it plays as before.

for k, v in pairs({
    credits = "Credits",
    achievements = "Achievements",
    achievement_earned = "Achievement earned",
    achievement_hidden = "Hidden achievement",
    achievement_hidden_about = "Keep playing to find it.",
    achievements_count = "%d of %d earned",
    close = "Close",
    next = "Next",
    previous = "Previous",
    ok = "OK",
    saved_in = "saved in %s",
    save_newer = "This game was saved with version %s, which is newer than this one (%s). Update the game to load it.",
    save_not_upgraded = "This game was saved with version %s, and it can't be carried over to version %s.",
}) do
    if R.default_texts[k] == nil then R.default_texts[k] = v end
end

-- ── versions ────────────────────────────────────────────────────────────────
-- A version's parts: "1.2.10" as {1, 2, 10}; a part that is not a number is kept as text.
function R.version_parts(v)
    local out = {}
    for part in tostring(v or "0"):gmatch("[^%.%-%+]+") do out[#out + 1] = tonumber(part) or part end
    if #out == 0 then out[1] = 0 end
    return out
end
-- -1, 0 or 1 as version a is before, the same as, or after version b (missing parts count as 0).
function R.version_compare(a, b)
    local pa, pb = R.version_parts(a), R.version_parts(b)
    for i = 1, math.max(#pa, #pb) do
        local x, y = pa[i] or 0, pb[i] or 0
        if type(x) ~= type(y) then x, y = tostring(x), tostring(y) end
        if x < y then return -1 end
        if x > y then return 1 end
    end
    return 0
end
function neo.version() return R.manifest.version end
function neo.version_compare(a, b) return R.version_compare(a, b) end

-- ── upgrades: a save from an earlier version carried over to this one ───────
-- The manifest's "upgrades": a list of steps, each for the saves made before its version `to`:
--   rename = { flags = { old = "new" }, vars = {...}, keep = {...}, items = {...}, scenes = {...}, journal = {...}, tasks = {...} }
--   remove = { flags = { "gone" }, ... }          (the same kinds)
--   map    = { vars = { mood = { ["1"] = "calm" } }, flags = {...}, keep = {...} }   (old values, as text, to new ones)
--   set    = { flags = { added = true }, vars = { count = 0 } }   (values a save does not have yet)
--   scene  = "hall"                               (where a save goes whose scene was removed; the start if not said)
--   refuse = "why"                                (saves before `to` cannot be carried over: the text tells the player)
-- The steps run in the order of their versions, each that the save is before; then the game's own neo.upgrade
-- functions, given the version the save was made with and its state (returning false or a text refuses it).
R.upgrade_fns = {}
function neo.upgrade(fn)
    if type(fn) == "function" then R.upgrade_fns[#R.upgrade_fns + 1] = fn end
end

R.upgrade_kinds = { "flags", "vars", "keep", "items", "scenes", "journal", "tasks" }

-- The renames and removals of one kind applied to a state; `gone` (true) removes, a text renames.
function R.upgrade_names(state, kind, change)
    if type(change) ~= "table" then return end
    local function new_name(name)
        local to = change[name]
        if to == nil then return name end
        if to == true or to == false then return nil end
        return to
    end
    if kind == "flags" or kind == "vars" or kind == "keep" then
        local t = state[kind]
        if type(t) ~= "table" then return end
        local out = {}
        for k, v in pairs(t) do
            local to = new_name(k)
            if to ~= nil then out[to] = v end
        end
        state[kind] = out
    elseif kind == "items" then
        local list = {}
        for _, item in ipairs(state.items or {}) do
            local to = new_name(item)
            if to ~= nil then list[#list + 1] = to end
        end
        state.items = list
        local got = {}
        for k, v in pairs(state.got or {}) do
            local to = new_name(k)
            if to ~= nil then got[to] = v end
        end
        state.got = got
        if state.hand ~= nil then state.hand = new_name(state.hand) end
    elseif kind == "scenes" then
        local visited = {}
        for k, v in pairs(state.visited or {}) do
            local to = new_name(k)
            if to ~= nil then visited[to] = v end
        end
        state.visited = visited
        local stack = {}
        for _, entry in ipairs(state.stack or {}) do
            local to = new_name(entry[1])
            if to ~= nil then stack[#stack + 1] = { to, entry[2] } end
        end
        state.stack = stack
        if state.scene ~= nil then
            local to = new_name(state.scene)
            if to == nil then state.scene_removed = true end
            state.scene = to
        end
    elseif kind == "journal" or kind == "tasks" then
        local list = {}
        for _, e in ipairs(state[kind] or {}) do
            local to = new_name(e.id)
            if to ~= nil then
                e.id = to
                list[#list + 1] = e
            end
        end
        state[kind] = list
    end
end

-- One step applied to a state; gives false and the reason when the step refuses the save.
function R.upgrade_step(state, step)
    if step.refuse then return false, step.refuse end
    for _, kind in ipairs(R.upgrade_kinds) do
        local change = {}
        for k, v in pairs(type(step.rename) == "table" and step.rename[kind] or {}) do change[k] = v end
        for _, k in ipairs(type(step.remove) == "table" and step.remove[kind] or {}) do change[k] = true end
        if next(change) then R.upgrade_names(state, kind, change) end
    end
    for kind, by_name in pairs(type(step.map) == "table" and step.map or {}) do
        local t = state[kind]
        if type(t) == "table" and type(by_name) == "table" then
            for name, values in pairs(by_name) do
                local now = t[name]
                if now ~= nil and type(values) == "table" then
                    local to = values[tostring(now)]
                    if to ~= nil then t[name] = to end
                end
            end
        end
    end
    for kind, values in pairs(type(step.set) == "table" and step.set or {}) do
        state[kind] = type(state[kind]) == "table" and state[kind] or {}
        for name, v in pairs(values) do
            if state[kind][name] == nil then state[kind][name] = v end
        end
    end
    if state.scene_removed then
        state.scene_removed = nil
        local start = R.manifest.start
        state.scene = step.scene or (type(start) == "table" and start[1] or start)
        state.facing = nil
        state.stack = {}
    end
    return true
end

-- A save read from a slot (or a checkpoint's state) as this version plays it: the state, or nil and the words that
-- tell the player why it cannot be loaded. `saved` is { version, state }.
function R.upgrade_saved(saved)
    local state = saved.state
    local from = saved.version or (type(state) == "table" and state.version) or nil
    local now = R.manifest.version
    if type(state) ~= "table" then return nil, "" end
    if from ~= nil and now ~= nil and R.version_compare(from, now) > 0 then
        return nil, string.format(R.say_text("save_newer"), tostring(from), tostring(now))
    end
    local same = from ~= nil and now ~= nil and R.version_compare(from, now) == 0
    if not same then
        local steps = {}
        for _, step in ipairs(type(R.manifest.upgrades) == "table" and R.manifest.upgrades or {}) do
            if type(step) == "table" and step.to and (from == nil or R.version_compare(from, step.to) < 0)
                and (now == nil or R.version_compare(step.to, now) <= 0) then
                steps[#steps + 1] = step
            end
        end
        table.sort(steps, function(a, b) return R.version_compare(a.to, b.to) < 0 end)
        local cannot = string.format(R.say_text("save_not_upgraded"), tostring(from or "?"), tostring(now or "?"))
        for _, step in ipairs(steps) do
            local ok, why = R.upgrade_step(state, step)
            if not ok then return nil, cannot .. (why and why ~= "" and (" " .. why) or "") end
        end
        for _, fn in ipairs(R.upgrade_fns) do
            local ok, answer = pcall(fn, from or "0", state)
            if not ok then
                R.log("script error: " .. tostring(answer))
                return nil, cannot
            end
            if answer == false then return nil, cannot end
            if type(answer) == "string" then return nil, cannot .. " " .. answer end
        end
        if #steps > 0 or #R.upgrade_fns > 0 then R.log("save upgraded: " .. tostring(from or "?") .. " -> " .. tostring(now)) end
    end
    state.version = now
    return state
end

-- A save refused: said to the player in a notice over the game, and logged.
function R.refuse_save(slot, why)
    R.log("could not load: slot " .. tostring(slot) .. ": " .. tostring(why))
    if why and why ~= "" then R.notice(why) end
end

-- What the load panel adds to a slot's line: the version it was saved in, when it is another.
function R.saved_note(saved)
    local v = type(saved) == "table" and (saved.version or (type(saved.state) == "table" and saved.state.version))
    if v and R.manifest.version and R.version_compare(v, R.manifest.version) ~= 0 then
        return string.format(R.say_text("saved_in"), tostring(v))
    end
    return nil
end

-- (A game loaded while a new game waits for its level to be chosen is that game: the choice is over.)
do
    local restore = R.restore
    function R.restore(state)
        local ok = restore(state)
        if ok then R.choosing = nil end
        return ok
    end
end

do
    local fresh = R.fresh_state
    function R.fresh_state()
        local s = fresh()
        s.version = R.manifest.version
        return s
    end
end

-- ── notices: a box over the game that waits for OK, and short notes that pass by themselves ──────────────────
R.notices, R.toasts = {}, {}
function R.notice(text) R.notices[#R.notices + 1] = tostring(text) end
-- A passing note at the top right: { title, text, icon (a picture), ms }.
function R.toast(t)
    t.left = t.ms or 4000
    R.toasts[#R.toasts + 1] = t
end

function R.draw_notices(ms)
    local T = R.theme
    local y = 12
    for i = #R.toasts, 1, -1 do
        if i > 3 then break end
        local t = R.toasts[i]
        local w, h = 320, 64
        local x = R.W - w - 12
        R.ui.box(x, y, w, h, T.radius_control, T.surface, T.line, T.line_thin)
        R.fill(x, y, 4, h, T.mark)
        if t.icon and R.picture_size(t.icon) and not R.sketch_only() then
            R.picture(t.icon, x + 12, y + 8, 48, 48)
        else
            R.medal(x + 36, y + 32, 20, true)
        end
        R.text(t.title or "", x + 68, y + 8, w - 76, 18, T.text_small, T.muted, -1, -1, true, false)
        R.text(t.text or "", x + 68, y + 28, w - 76, 30, T.text_body, T.text, -1, -1, true, false)
        y = y + h + 8
    end
    for i = #R.toasts, 1, -1 do
        local t = R.toasts[i]
        t.left = t.left - (ms or 0)
        if t.left <= 0 then table.remove(R.toasts, i) end
    end
    local text = R.notices[1]
    if not text then return false end
    R.blocker("notice")
    R.fill(0, 0, R.W, R.H, T.scrim)
    local w = math.min(520, R.W - 40)
    local th = R.measure(text, w - 48, T.text_body, false)
    local h = math.floor(th + 100)
    local x, by = math.floor((R.W - w) / 2), math.floor((R.H - h) / 2)
    R.ui.panel(x, by, w, h)
    R.text(text, x + 24, by + 22, w - 48, th + 4, T.text_body, T.text, -1, -1, false, true)
    R.panel_button("notice:ok", x + w - 124, by + h - 52, 100, 34, R.say_text("ok"), function() table.remove(R.notices, 1) end)
    return true
end

-- An achievement's medal, when it has no icon of its own: a disk in the mark color (earned) or the line color.
function R.medal(cx, cy, r, earned)
    local T = R.theme
    R.ellipse(cx, cy, r, r, true, 1, earned and T.mark or T.raised)
    R.ellipse(cx, cy, r - 6, r - 6, false, 2, earned and T.accent_text or T.line)
    if earned then R.ui.icon("check", cx - 8, cy - 8, 16, T.accent_text) end
end

-- ── the credits ─────────────────────────────────────────────────────────────
-- The manifest's "credits" (or neo.credits.set{...}):
--   sections = { { title = "Story", picture = "x.png", lines = { { role = "Writer", names = { "A. Name" }, note = "" }, "a line" } } }
--   style = "scroll" (the default: moving up the screen) or "pages" (a section a page)
--   speed = points a second (scroll, 40 if not said); page_ms = a page's time before the next (0: a click)
--   music = the credits' own music; background = a color or a picture; title = the heading (the text "credits")
--   closing = the last line; after_ending = false: not shown when the game is won; in_menu = false: not in the menu
R.credits_def = nil
neo.credits = {}
function neo.credits.set(def) R.credits_def = type(def) == "table" and def or nil end
function neo.credits.get() return R.credits() end
function neo.credits.show(on_done) R.open_credits(on_done) end
function neo.credits.showing() return R.overlay == "credits" end

function R.credits()
    local c = R.credits_def or R.manifest.credits
    if type(c) ~= "table" or type(c.sections) ~= "table" or #c.sections == 0 then return nil end
    return c
end

-- The rows the credits are drawn from, in order: { kind, text, role, h, picture }.
function R.credit_rows(c)
    local rows = {}
    local function add(r) rows[#rows + 1] = r end
    add({ kind = "title", text = c.title or R.say_text("credits"), h = 64, section = 1 })
    for si, s in ipairs(c.sections) do
        local block = {}
        if s.picture then block[#block + 1] = { kind = "picture", picture = s.picture, h = 140 } end
        if s.title and s.title ~= "" then block[#block + 1] = { kind = "heading", text = s.title, h = 40 } end
        for _, line in ipairs(type(s.lines) == "table" and s.lines or {}) do
            if type(line) == "string" then
                block[#block + 1] = { kind = "line", text = line, h = 26 }
            elseif type(line) == "table" then
                local names = type(line.names) == "table" and line.names or { line.name or "" }
                for i, name in ipairs(names) do
                    block[#block + 1] = { kind = "name", role = i == 1 and (line.role or "") or "", text = name, h = 26 }
                end
                if line.note and line.note ~= "" then block[#block + 1] = { kind = "note", text = line.note, h = 22 } end
            end
        end
        for _, r in ipairs(block) do r.section = si; add(r) end
        add({ kind = "gap", h = 36, section = si })
    end
    if c.closing and c.closing ~= "" then add({ kind = "closing", text = c.closing, h = 60, section = #c.sections }) end
    return rows
end

function R.open_credits(on_done)
    local c = R.credits()
    if not c then
        if on_done then R.run(on_done) end
        return false
    end
    R.overlay = "credits"
    R.credits_now = { def = c, rows = R.credit_rows(c), scroll = 0, page = 1, page_left = c.page_ms, on_done = on_done,
        music_before = R.music_now }
    if c.music then neo.music(c.music) end
    R.log("credits")
    return true
end

function R.close_credits()
    local now = R.credits_now
    R.overlay, R.credits_now = nil, nil
    if now and now.def.music then neo.music(now.music_before) end
    R.log("credits closed")
    if now and now.on_done then R.run(now.on_done) end
end

function R.draw_credit_row(r, x, y, w)
    local T = R.theme
    if r.kind == "title" then
        R.text(r.text, x, y, w, r.h, T.text_display + 8, T.mark, 0, 0, true, false)
    elseif r.kind == "heading" then
        R.text(r.text, x, y + 8, w, r.h - 8, T.text_title, T.mark, 0, -1, true, false)
    elseif r.kind == "name" then
        local half = math.floor(w / 2)
        if r.role ~= "" then R.text(r.role, x, y, half - 12, r.h, T.text_body, T.muted, 1, 0, false, false) end
        R.text(r.text, x + half + 12, y, half - 12, r.h, T.text_body, T.text, -1, 0, true, false)
    elseif r.kind == "line" then
        R.text(r.text, x, y, w, r.h, T.text_body, T.text, 0, 0, false, false)
    elseif r.kind == "note" then
        R.text(r.text, x, y, w, r.h, T.text_small, T.muted, 0, 0, false, false)
    elseif r.kind == "closing" then
        R.text(r.text, x, y, w, r.h, T.text_title, T.mark, 0, 0, true, false)
    elseif r.kind == "picture" then
        local pw, ph = R.picture_size(r.picture)
        if pw and not R.sketch_only() then
            local k = math.min(w / pw, (r.h - 10) / ph, 1)
            local dw, dh = math.floor(pw * k), math.floor(ph * k)
            R.picture(r.picture, x + math.floor((w - dw) / 2), y + math.floor((r.h - dh) / 2), dw, dh)
        end
    end
end

function R.draw_credits(ms)
    local now = R.credits_now
    local c = now.def
    R.blocker("credits")
    local bg = c.background
    if type(bg) == "string" and bg:match("%.png$") and R.picture_size(bg) and not R.sketch_only() then
        R.picture(bg, 0, 0, R.W, R.H)
    else
        R.fill(0, 0, R.W, R.H, bg and R.color(bg) or R.theme.ground)
    end
    local w = math.min(760, R.W - 80)
    local x = math.floor((R.W - w) / 2)
    local last_label = R.say_text("close")
    if c.style == "pages" then
        -- (A page for each section: the heading of the credits on the first, the last line on the last.)
        local by, list = {}, {}
        for _, r in ipairs(now.rows) do
            if r.kind ~= "gap" then
                by[r.section] = by[r.section] or {}
                table.insert(by[r.section], r)
            end
        end
        for i = 1, #c.sections do if by[i] then list[#list + 1] = by[i] end end
        now.page = math.max(1, math.min(now.page, #list))
        local rows = list[now.page]
        local total = 0
        for _, r in ipairs(rows) do total = total + r.h end
        local y = math.max(40, math.floor((R.H - total) / 2) - 30)
        for _, r in ipairs(rows) do
            R.draw_credit_row(r, x, y, w)
            y = y + r.h
        end
        if c.page_ms and c.page_ms > 0 then
            now.page_left = (now.page_left or c.page_ms) - (ms or 0)
            if now.page_left <= 0 then
                now.page_left = c.page_ms
                if now.page >= #list then return R.close_credits() end
                now.page = now.page + 1
            end
        end
        local by = R.H - 60
        if now.page > 1 then
            R.panel_button("credits:previous", x, by, 130, 36, R.say_text("previous"), function() now.page = now.page - 1; now.page_left = c.page_ms end)
        end
        if now.page < #list then
            R.panel_button("credits:next", x + w - 130, by, 130, 36, R.say_text("next"), function() now.page = now.page + 1; now.page_left = c.page_ms end)
        else
            R.panel_button("credits:close", x + w - 130, by, 130, 36, last_label, function() R.close_credits() end)
        end
        R.text(now.page .. " / " .. #list, x, by, w, 36, R.theme.text_small, R.theme.muted, 0, 0, false, false)
        return
    end
    local speed = tonumber(c.speed) or 40
    now.scroll = now.scroll + speed * (ms or 0) / 1000
    local total = 0
    for _, r in ipairs(now.rows) do total = total + r.h end
    local y = R.H - math.floor(now.scroll)
    host.clip(0, 0, R.W, R.H - 70)
    for _, r in ipairs(now.rows) do
        if y + r.h > 0 and y < R.H then R.draw_credit_row(r, x, y, w) end
        y = y + r.h
    end
    host.clip()
    R.panel_button("credits:close", R.W - 150, R.H - 54, 130, 36, last_label, function() R.close_credits() end)
    if now.scroll > total + R.H - 70 then R.close_credits() end
end

-- Credits after the ending: a game won rolls them before its ending box.
do
    local win = neo.win
    function neo.win(text)
        win(text)
        local c = R.credits()
        if c and c.after_ending ~= false then R.open_credits() end
    end
    local draw_ending = R.draw_ending
    function R.draw_ending()
        draw_ending()
        local e = R.ending
        if e and e.kind == "win" and R.credits() and not R.overlay then
            local w, h = math.min(480, R.W - 40), 220
            local x, y = math.floor((R.W - w) / 2), math.floor((R.H - h) / 2)
            R.panel_button("ending:credits", x + w - 110, y + 12, 96, 30, R.say_text("credits"), function() R.open_credits() end, false, 14)
        end
    end
end

-- ── achievements ────────────────────────────────────────────────────────────
-- Each: { id, name, description, icon (a picture), hidden (true: unnamed until earned), when (a function: earned once
-- it holds), flag (earned once the flag is set), count = { var = "photos", goal = 5 } (earned once the variable
-- reaches the goal; the list shows how far), win (true: earned when the game is won) }. The manifest's
-- "achievements" lists them in order; neo.achievement(id, def) adds one or adds to one (a `when` the manifest cannot
-- hold). neo.award(id) earns one from a step. They are the player's, kept apart from saved games (in "achievements"),
-- so a new game or a load leaves them as they are.
R.achievement_list, R.achievement_by_id = {}, {}
R.earned = nil
function R.achievement_def(id, def)
    local a = R.achievement_by_id[id]
    if not a then
        a = { id = id }
        R.achievement_by_id[id] = a
        R.achievement_list[#R.achievement_list + 1] = a
    end
    for k, v in pairs(type(def) == "table" and def or {}) do a[k] = v end
    a.id = id
    return a
end
for _, a in ipairs(type(R.manifest.achievements) == "table" and R.manifest.achievements or {}) do
    if type(a) == "table" and a.id then R.achievement_def(a.id, a) end
end
function neo.achievement(id, def) return R.achievement_def(id, def) end

function R.load_earned()
    if R.earned then return R.earned end
    local kept = R.unserialize(host.save_read("achievements"))
    R.earned = type(kept) == "table" and type(kept.earned) == "table" and kept.earned or {}
    return R.earned
end
function R.keep_earned()
    host.save_write("achievements", R.serialize({ earned = R.earned or {} }))
end

function neo.award(id)
    local a = R.achievement_by_id[id]
    if not a then
        R.log("no achievement named " .. tostring(id))
        return false
    end
    local earned = R.load_earned()
    if earned[id] then return false end
    local n = 0
    for _ in pairs(earned) do n = n + 1 end
    earned[id] = { order = n + 1, playtime = S.playtime or 0 }
    R.keep_earned()
    R.log("achievement: " .. id)
    R.toast({ title = R.say_text("achievement_earned"), text = R.value(a.name) or id, icon = a.icon })
    return true
end
function neo.achieved(id) return R.load_earned()[id] ~= nil end
function neo.achievements()
    local out, earned = {}, R.load_earned()
    for _, a in ipairs(R.achievement_list) do
        out[#out + 1] = { id = a.id, name = R.value(a.name), description = R.value(a.description), hidden = a.hidden == true,
            earned = earned[a.id] ~= nil }
    end
    return out
end

-- How far toward a counted achievement: now, goal (nil for one that is not counted).
function R.achievement_progress(a)
    if type(a.count) ~= "table" then return nil end
    local goal = tonumber(a.count.goal) or 1
    local now = tonumber(S.vars and S.vars[a.count.var]) or 0
    return math.min(now, goal), goal
end

-- Achievements whose conditions now hold are earned (checked each frame the game runs).
function R.check_achievements()
    if #R.achievement_list == 0 or R.choosing then return end
    local earned = R.load_earned()
    for _, a in ipairs(R.achievement_list) do
        if not earned[a.id] then
            local holds = false
            if type(a.when) == "function" then
                holds = R.run(a.when, a) and true or false
            elseif a.flag then
                holds = S.flags[a.flag] and true or false
            elseif type(a.count) == "table" then
                local now, goal = R.achievement_progress(a)
                holds = now >= goal
            end
            if holds then neo.award(a.id) end
        end
    end
end

do
    local win = neo.win
    function neo.win(text)
        for _, a in ipairs(R.achievement_list) do
            if a.win then neo.award(a.id) end
        end
        win(text)
    end
end

R.achievements_page = 1
function R.open_achievements()
    R.overlay, R.achievements_page = "achievements", 1
end
function R.draw_achievements()
    local T = R.theme
    R.blocker("achievements")
    R.fill(0, 0, R.W, R.H, T.scrim)
    local w, h = math.min(720, R.W - 40), math.min(620, R.H - 40)
    local x, y = math.floor((R.W - w) / 2), math.floor((R.H - h) / 2)
    R.ui.panel(x, y, w, h, R.say_text("achievements"))
    local earned = R.load_earned()
    local got = 0
    for _, a in ipairs(R.achievement_list) do if earned[a.id] then got = got + 1 end end
    R.text(string.format(R.say_text("achievements_count"), got, #R.achievement_list), x, y + 42, w, 20, T.text_small, T.muted, 0, -1, false, false)
    local rowH = 66
    local per = math.max(1, math.floor((h - 140) / rowH))
    local pages = math.max(1, math.ceil(#R.achievement_list / per))
    R.achievements_page = math.max(1, math.min(R.achievements_page, pages))
    local first = (R.achievements_page - 1) * per + 1
    for i = first, math.min(#R.achievement_list, first + per - 1) do
        local a = R.achievement_list[i]
        local ry = y + 72 + (i - first) * rowH
        local on = earned[a.id] ~= nil
        local secret = a.hidden and not on
        R.ui.box(x + 16, ry, w - 32, rowH - 8, T.radius_control, on and T.raised or nil, T.line, T.line_thin)
        if a.icon and on and R.picture_size(a.icon) and not R.sketch_only() then
            R.picture(a.icon, x + 24, ry + 5, 48, 48)
        else
            R.medal(x + 48, ry + 29, 21, on)
            if secret then R.text("?", x + 27, ry + 8, 42, 42, T.text_title, T.muted, 0, 0, true, false) end
        end
        local name = secret and R.say_text("achievement_hidden") or (R.value(a.name) or a.id)
        local about = secret and R.say_text("achievement_hidden_about") or (R.value(a.description) or "")
        R.text(name, x + 84, ry + 6, w - 230, 22, T.text_body, on and T.text or T.muted, -1, -1, true, false)
        R.text(about, x + 84, ry + 28, w - 230, 30, T.text_small, T.muted, -1, -1, false, true)
        local now, goal = R.achievement_progress(a)
        if on then
            R.text(R.say_text("achievement_earned"), x + w - 156, ry + 6, 130, 22, T.text_small, T.success, 1, -1, true, false)
        elseif now and not secret then
            R.ui.box(x + w - 126, ry + 32, 100, 8, 3, T.raised, T.line, T.line_thin)
            if now > 0 then R.ui.box(x + w - 126, ry + 32, math.max(6, math.floor(100 * now / math.max(1, goal))), 8, 3, T.mark) end
            R.text(now .. " / " .. goal, x + w - 126, ry + 6, 100, 22, T.text_small, T.muted, 1, -1, false, false)
        end
        R.target({ key = "achievement:" .. a.id, x = x + 16, y = ry, w = w - 32, h = rowH - 8, pointer = "arrow", act = function() end })
    end
    local by = y + h - 50
    if R.achievements_page > 1 then
        R.panel_button("achievements:previous", x + 16, by, 120, 34, R.say_text("previous"), function() R.achievements_page = R.achievements_page - 1 end)
    end
    if R.achievements_page < pages then
        R.panel_button("achievements:next", x + 144, by, 120, 34, R.say_text("next"), function() R.achievements_page = R.achievements_page + 1 end)
    end
    R.panel_button("achievements:close", x + w - 136, by, 120, 34, R.say_text("back"), function() R.overlay = nil end)
end

-- ── the menu's entries, and each frame ──────────────────────────────────────
table.insert(R.menu_extras, function()
    if #R.achievement_list == 0 then return nil end
    return { "menu:achievements", R.say_text("achievements"), function() R.open_achievements() end }
end)
table.insert(R.menu_extras, function()
    local c = R.credits()
    if not c or c.in_menu == false then return nil end
    return { "menu:credits", R.say_text("credits"), function() R.open_credits() end }
end)

-- A frame while the credits, the achievements or a notice are shown: the game drawn standing still beneath (no
-- time passes and nothing of it takes the pointer or keys), then that over it, alone taking the input.
function R.view_frame(input, frame)
    local ms = input.ms or 0
    frame({ ms = 0, x = -1, y = -1, keys = {}, typed = "", held = input.held, repeats = input.repeats, pointer = false })
    R.input = input
    R.targets, R.focus_list = {}, {}
    if R.overlay == "credits" then R.draw_credits(ms) elseif R.overlay == "achievements" then R.draw_achievements() end
    R.draw_notices(ms)
    local over = R.target_at(input.x, input.y)
    R.hovered_key = over and over.key or nil
    if input.pointer and input.x >= 0 then R.draw_pointer((over and over.pointer) or "arrow", input.x, input.y) end
    if input.released then
        local t = R.target_at(input.x, input.y)
        if t and t.act then R.run(t.act) end
    end
    local taken = R.focus_keys(input)
    for _, key in ipairs(input.keys or {}) do
        if taken[key] then
        elseif #R.notices > 0 then
            if key == 13 or key == 27 or key == 32 then table.remove(R.notices, 1) end
        elseif key == 27 then
            if R.overlay == "credits" then R.close_credits() else R.overlay = nil end
        end
    end
    R.apply_pending()
end

do
    local frame = neo_frame
    function neo_frame(input)
        if (R.overlay or #R.notices > 0) and not R.choosing then return R.view_frame(input, frame) end
        frame(input)
        if not R.panel and not R.ending and not R.overlay then R.check_achievements() end
        if #R.toasts > 0 then R.draw_notices(input.ms or 0) end
    end
end
