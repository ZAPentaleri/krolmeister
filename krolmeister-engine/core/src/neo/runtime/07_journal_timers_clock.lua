-- Part of the Krolmeister Project (2019-2026).
-- ── the journal and the task list ───────────────────────────────────────────
neo.journal = {}
-- neo.journal.add([id,] text[, {photo = "x.png", recording = "x.ogg", alt = "what the photo shows or the recording says"}]):
-- an entry, with a photo shown beside it and a recording played from it; the text alternative is shown under the
-- entry and said as the recording plays.
function neo.journal.add(id, text, media)
    if type(text) == "table" or text == nil then id, text, media = tostring(#S.journal + 1), id, text end
    for _, e in ipairs(S.journal) do
        if e.id == id then return end
    end
    media = type(media) == "table" and media or {}
    S.journal[#S.journal + 1] = { id = id, text = text, day = S.clock.day, minute = S.clock.minute,
        photo = media.photo, recording = media.recording, alt = media.alt }
    R.log("journal: " .. text)
    R.journal_news = true
end
function neo.journal.has(id)
    for _, e in ipairs(S.journal) do
        if e.id == id then return true end
    end
    return false
end

neo.tasks = {}
function neo.tasks.add(id, text)
    for _, t in ipairs(S.tasks) do
        if t.id == id then return end
    end
    S.tasks[#S.tasks + 1] = { id = id, text = text, done = false }
    R.log("task: " .. text)
    R.journal_news = true
end
function neo.tasks.done(id)
    for _, t in ipairs(S.tasks) do
        if t.id == id and not t.done then
            t.done = true
            R.log("task done: " .. t.text)
        end
    end
end
function neo.tasks.is_done(id)
    for _, t in ipairs(S.tasks) do
        if t.id == id then return t.done end
    end
    return false
end
function neo.tasks.has(id)
    for _, t in ipairs(S.tasks) do
        if t.id == id then return true end
    end
    return false
end

-- ── timers: by name, each calling the handler of its name (neo.on) when it runs out ──
neo.timer = {}
-- neo.timer.start(name, ms[, every[, {play = true}]]): with every, it runs again each time that much later. Every timer
-- stops while a menu or panel is open; a play-time timer (play = true) stops during conversations too.
function neo.timer.start(name, ms, every, opts)
    S.timers[name] = { left = ms, every = every, play = type(opts) == "table" and opts.play or nil }
end
function neo.timer.stop(name) S.timers[name] = nil end
function neo.timer.left(name) return S.timers[name] and S.timers[name].left or nil end
-- The time played, in milliseconds: not counting menus and panels, nor conversations.
function neo.playtime() return S.playtime or 0 end

function R.advance_timers(ms)
    local names = {}
    for name in pairs(S.timers) do names[#names + 1] = name end
    table.sort(names)
    for _, name in ipairs(names) do
        local t = S.timers[name]
        if t and not (t.play and R.talk) then
            t.left = t.left - ms
            if t.left <= 0 then
                if t.every and t.every > 0 then t.left = t.left + t.every else S.timers[name] = nil end
                R.handle(name)
            end
        end
    end
end

-- ── the game clock: days and minutes, moved by the game (and by time passing, where the manifest says so) ──
neo.clock = {}
function neo.clock.now() return S.clock.day, S.clock.minute end
function neo.clock.day() return S.clock.day end
-- "HH:MM" of the clock now (or of a number of minutes).
function neo.clock.time(minute)
    minute = minute or S.clock.minute
    return string.format("%02d:%02d", math.floor(minute / 60) % 24, minute % 60)
end
function neo.clock.set(day, time)
    S.clock.day = day or S.clock.day
    if time then S.clock.minute = R.minutes_of(time) end
    R.check_alarms()
end
function neo.clock.advance(minutes)
    S.clock.minute = S.clock.minute + minutes
    while S.clock.minute >= 1440 do
        S.clock.minute = S.clock.minute - 1440
        S.clock.day = S.clock.day + 1
    end
    R.check_alarms()
end
-- The part of the day now, by the manifest's "periods" ([name, "HH:MM"] each, in order), else morning,
-- afternoon, evening and night.
function neo.clock.period()
    local periods = (R.manifest.clock and R.manifest.clock.periods) or
        { { "night", "00:00" }, { "morning", "06:00" }, { "afternoon", "12:00" }, { "evening", "18:00" }, { "night", "22:00" } }
    local now, name = S.clock.minute, periods[1][1]
    for _, p in ipairs(periods) do
        if now >= R.minutes_of(p[2]) then name = p[1] end
    end
    return name
end
-- Whether the clock is between two times (on the day given, or any day): neo.clock.between("09:00", "17:00").
function neo.clock.between(from, to, day)
    if day and S.clock.day ~= day then return false end
    local now, a, b = S.clock.minute, R.minutes_of(from), R.minutes_of(to)
    if a <= b then return now >= a and now < b end
    return now >= a or now < b
end
-- An alarm: the handler named is called once the clock reaches the time (on the day given, or the next time it does).
function neo.clock.at(handler, time, day)
    S.alarms[#S.alarms + 1] = { handler = handler, minute = R.minutes_of(time), day = day }
    R.check_alarms()
end
function neo.clock.text()
    local names = R.manifest.clock and R.manifest.clock.day_names
    local day = (type(names) == "table" and names[S.clock.day]) or (R.say_text("day") .. " " .. S.clock.day)
    local m = S.clock.minute
    local h = math.floor(m / 60) % 24
    if R.manifest.clock and R.manifest.clock.hours == 24 then return day .. ", " .. neo.clock.time() end
    local suffix = h < 12 and "AM" or "PM"
    local h12 = h % 12
    if h12 == 0 then h12 = 12 end
    return string.format("%s, %d:%02d %s", day, h12, m % 60, suffix)
end

function R.check_alarms()
    local i = 1
    while i <= #S.alarms do
        local a = S.alarms[i]
        local due
        if a.day then
            due = S.clock.day > a.day or (S.clock.day == a.day and S.clock.minute >= a.minute)
        else
            due = S.clock.minute >= a.minute
        end
        if due then
            table.remove(S.alarms, i)
            R.handle(a.handler)
        else
            i = i + 1
        end
    end
end

-- The clock's pace: minutes of the game a second as time passes (0: still). With a number, sets it (kept in saves);
-- with none, gives it. The manifest's clock "minutes_per_second" until a game sets it.
function neo.clock.rate(minutes_per_second)
    if minutes_per_second ~= nil then
        S.clock.rate = math.max(0, tonumber(minutes_per_second) or 0)
        R.clock_carry = 0
    end
    if S.clock.rate ~= nil then return S.clock.rate end
    local c = R.manifest.clock
    return type(c) == "table" and c.minutes_per_second or 0
end

R.clock_carry = 0
function R.advance_clock(ms)
    local rate = neo.clock.rate()
    if not rate or rate <= 0 then return end
    R.clock_carry = R.clock_carry + ms * rate / 1000
    local whole = math.floor(R.clock_carry)
    if whole > 0 then
        R.clock_carry = R.clock_carry - whole
        neo.clock.advance(whole)
    end
end

-- ── the journal's panel ─────────────────────────────────────────────────────
R.journal_tab = "journal"
R.journal_page = 1
-- Tabs more, after Journal and Tasks: { id, label (words or a function), shown = function, draw = function(x, y, w, h) }.
R.journal_tabs = {}
function R.draw_journal()
    local x, y, w, h = 40, 24, R.W - 80, R.H - 48
    local T = R.theme
    R.blocker("journal")
    R.ui.box(x, y, w, h, T.radius_panel, T.page, T.page_line, T.line_thick + 1)
    local tabs = { { "journal", R.say_text("journal") }, { "tasks", R.say_text("tasks") } }
    local extra
    for _, t in ipairs(R.journal_tabs) do
        if not t.shown or t.shown() then
            tabs[#tabs + 1] = { t.id, R.value(t.label) }
            if R.journal_tab == t.id then extra = t end
        end
    end
    if not extra and R.journal_tab ~= "journal" and R.journal_tab ~= "tasks" then R.journal_tab = "journal" end
    for _, tab in ipairs(tabs) do tab[3] = "journal:" .. tab[1] end
    R.ui.tabs(x + 16, y + 12, 120, 28, tabs, R.journal_tab, function(key) R.journal_tab, R.journal_page = key, 1 end, true)
    if extra then
        extra.draw(x, y, w, h)
        R.panel_button("journal:close", x + w - 110, y + h - 42, 96, 30, R.say_text("back"), function() R.panel = nil end)
        return
    end
    local lines = {}
    if R.journal_tab == "journal" then
        for i = #S.journal, 1, -1 do lines[#lines + 1] = { S.journal[i].text, false, S.journal[i] } end
    else
        for _, t in ipairs(S.tasks) do lines[#lines + 1] = { t.text, t.done } end
    end
    -- (An entry's height: its text, its text alternative under it, and its photo beside it.)
    local function entry_height(l)
        local e = l[3]
        local tw = w - 80 - ((e and e.photo) and 110 or 0)
        local lh = R.measure(l[1], tw, T.text_body)
        if e and e.alt then lh = lh + R.measure("[" .. e.alt .. "]", tw, T.text_small + 1) + 4 end
        if e and e.recording then lh = lh + 30 end
        if e and e.photo then lh = math.max(lh, 80) end
        return lh + 10
    end
    local top, bottom = y + 56, y + h - 50
    local ly = top
    if #lines == 0 then R.text(R.say_text("no_entries"), x + 24, ly, w - 48, 24, T.text_body, T.page_muted, -1, -1, false, true) end
    -- (Pages: as many entries as fit, the page chosen with the arrows.)
    local pages, page, at = {}, 1, top
    for i, l in ipairs(lines) do
        local lh = entry_height(l)
        if at + lh > bottom and at > top then
            page, at = page + 1, top
        end
        pages[i] = page
        at = at + lh
    end
    local last = pages[#lines] or 1
    R.journal_page = math.max(1, math.min(R.journal_page, last))
    for i, l in ipairs(lines) do
        if pages[i] == R.journal_page then
            local lh = entry_height(l)
            local e = l[3]
            local tx, tw = x + 50, w - 80
            if R.journal_tab == "tasks" then
                R.ui.box(x + 24, ly + 2, 16, 16, 2, nil, T.page_text, T.line_thick)
                if l[2] then R.ui.icon("check", x + 23, ly - 1, 20, T.page_text) end
            else
                R.ellipse(x + 32, ly + 10, 3, 3, true, 1, T.page_line)
            end
            if e and e.photo then
                if not R.picture(e.photo, tx, ly, 100, 75) then R.sketch.icon("photo", tx, ly, 75, "paper") end
                R.frame(tx, ly, 100, 75, T.line_thick, T.page_line)
                tx, tw = tx + 110, tw - 110
            end
            local th = R.text(l[1], tx, ly, tw, lh, T.text_body, l[2] and T.page_muted or T.page_text, -1, -1, false, true)
            local ny = ly + th + 2
            if e and e.alt then
                ny = ny + R.text("[" .. e.alt .. "]", tx, ny, tw, lh, T.text_small + 1, T.page_muted, -1, -1, false, true) + 4
            end
            if e and e.recording then
                R.panel_button("journal:play:" .. e.id, tx, ny, 90, 26, R.say_text("play"), function()
                    neo.sound(e.recording, { channel = 3, kind = "voice" })
                    if e.alt then neo.say("narrator", e.alt) end
                end)
            end
            ly = ly + lh
        end
    end
    if last > 1 then
        R.text(R.journal_page .. " / " .. last, x, y + h - 42, w, 30, T.text_small + 1, T.page_muted, 0, 0, false, false)
        R.panel_button("journal:previous", math.floor(x + w / 2 - 110), y + h - 42, 40, 30, "icon:left",
            function() R.journal_page = math.max(1, R.journal_page - 1) end, R.journal_page <= 1)
        R.panel_button("journal:next", math.floor(x + w / 2 + 70), y + h - 42, 40, 30, "icon:right",
            function() R.journal_page = math.min(last, R.journal_page + 1) end, R.journal_page >= last)
    end
    R.panel_button("journal:close", x + w - 110, y + h - 42, 96, 30, R.say_text("back"), function() R.panel = nil end)
end

-- A button of a panel, drawn and listed.
function R.panel_button(key, x, y, w, h, label, act, disabled, size)
    local over = R.input.x >= x and R.input.x < x + w and R.input.y >= y and R.input.y < y + h
    R.button_box(x, y, w, h, label, over and not disabled, disabled, size, R.focused(key))
    if not disabled then
        R.focusable(key, act)
        R.target({ key = key, x = x, y = y, w = w, h = h, pointer = "use", act = act })
    end
end
