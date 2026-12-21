-- Part of the Krolmeister Project (2019-2026).
-- ── the bar: the inventory, the clock and the buttons ───────────────────────
R.panel = nil       -- "menu", "options", "save", "load" or "journal" while one is open
R.bar_first = 1     -- the first item shown, when there are more than fit

function R.draw_bar()
    local b = R.bar
    local T = R.theme
    R.fill(b.x, b.y, b.w, b.h, b.over and R.color(T.surface, 217) or T.surface)
    R.fill(b.x, b.y, b.w, T.line_thick, T.line)
    local size = math.min(56, b.h - 16)
    local buttons = { { "menu", R.say_text("menu"), function() R.panel = "menu" end } }
    table.insert(buttons, 1, { "journal", R.say_text("journal"), function()
        R.panel, R.journal_news = "journal", false
    end })
    if R.hints_shown() then table.insert(buttons, 1, { "hint", R.say_text("hint"), function() neo.hint() end }) end
    local bw = 84
    local buttonsLeft = b.x + b.w - #buttons * (bw + 8) - 4
    -- (Items: as many as fit before the buttons, with arrows when there are more.)
    local fit = math.max(1, math.floor((buttonsLeft - b.x - 60) / (size + 8)))
    local first = math.max(1, math.min(R.bar_first, math.max(1, #S.items - fit + 1)))
    R.bar_first = first
    local x = b.x + 30
    local y = b.y + math.floor((b.h - size) / 2)
    local mx, my = R.input.x, R.input.y
    -- (The wheel over the bar moves the items along.)
    local wheel = R.input.wheel or 0
    if wheel ~= 0 and not R.panel and my >= b.y and my < b.y + b.h and #S.items > fit then
        first = math.max(1, math.min(first - wheel, #S.items - fit + 1))
        R.bar_first = first
    end
    for i = first, math.min(#S.items, first + fit - 1) do
        local item = S.items[i]
        local held = S.hand == item
        local over = mx >= x and mx < x + size and my >= y and my < y + size
        R.ui.box(x, y, size, size, T.radius_control, over and T.control_hover or T.raised,
            held and T.mark or (over and T.accent or T.line), held and T.line_thick + 1 or T.line_thin)
        R.draw_item(item, x + 4, y + 4, size - 8)
        local def = R.D.items[item]
        R.target({ key = "item:" .. item, x = x, y = y, w = size, h = size, pointer = (def and def.activate and not S.hand) and "use" or "take",
            label = R.item_name(item), item = item,
            act = function() R.click_item(item) end,
            right = function()
                local def = R.D.items[item]
                -- (A Look function that says nothing itself, as one that phones someone, gives nothing to say.)
                local said = def and def.look and R.value(def.look)
                if said then neo.say("player", said) end
            end })
        x = x + size + 8
    end
    if first > 1 then
        R.panel_button("bar:previous", b.x + 4, y, 22, size, "icon:left", function() R.bar_first = R.bar_first - 1 end)
    end
    if first + fit - 1 < #S.items then
        R.panel_button("bar:next", x, y, 22, size, "icon:right", function() R.bar_first = R.bar_first + 1 end)
    end
    local bx = buttonsLeft
    local by = b.y + b.h - 40
    for _, button in ipairs(buttons) do
        R.panel_button("button:" .. button[1], bx, by, bw, 32, button[2], button[3])
        if button[1] == "journal" and R.journal_news then R.ellipse(bx + bw - 6, by + 6, 5, 5, true, 1, T.note) end
        bx = bx + bw + 8
    end
    if R.manifest.clock then
        R.text(neo.clock.text(), buttonsLeft, b.y + 6, b.x + b.w - buttonsLeft - 12, 20, T.text_small + 1, T.muted, 1, -1, true, false)
    end
end

-- ── the menu, and the save and load slots ───────────────────────────────────
-- Entries more in the menu, before Quit: each function returns { key, label, act, disabled } or nil (none now).
R.menu_extras = {}

function R.draw_menu()
    local T = R.theme
    R.blocker("menu")
    R.fill(0, 0, R.W, R.H, T.scrim)
    local w, rowH = 260, 40
    local entries
    if R.panel == "menu" then
        entries = {
            { "menu:resume", R.say_text("resume"), function() R.panel = nil end },
            { "menu:save", R.say_text("save"), function() R.panel, R.slot_cache = "save", nil end, R.ending ~= nil },
            { "menu:load", R.say_text("load"), function() R.panel, R.slot_cache = "load", nil end },
            { "menu:new", R.say_text("new_game"), function() R.new_game() end },
            { "menu:quit", R.say_text("quit"), function() host.quit() end },
        }
        if R.options_offered() then
            table.insert(entries, #entries, { "menu:options", R.say_text("options"), function() R.panel = "options" end })
        end
        for _, f in ipairs(R.menu_extras) do
            local e = f()
            if e then table.insert(entries, #entries, e) end
        end
    elseif R.panel == "options" then
        entries = R.options_entries()
        w = 420
    else
        entries = {}
        -- (What each slot holds, read once while the panel is open.)
        R.slot_cache = R.slot_cache or {}
        for slot = 1, R.slots do
            if R.slot_cache[slot] == nil then R.slot_cache[slot] = R.slot_about(slot) or false end
            local about = R.slot_cache[slot] or nil
            local label = R.say_text("slot") .. " " .. slot .. ": " .. (about or R.say_text("empty_slot"))
            if R.panel == "save" then
                entries[#entries + 1] = { "slot:" .. slot, label, function()
                    neo.save(slot)
                    R.panel = nil
                    neo.say("narrator", R.say_text("saved"))
                end }
            else
                entries[#entries + 1] = { "slot:" .. slot, label, function()
                    if neo.load(slot) then neo.say("narrator", R.say_text("loaded")) end
                end, about == nil }
            end
        end
        entries[#entries + 1] = { "menu:back", R.say_text("back"), function() R.panel = R.ending and nil or "menu" end }
        w = 420
    end
    local h = #entries * (rowH + 8) + 56
    local x, y = math.floor((R.W - w) / 2), math.floor((R.H - h) / 2)
    R.ui.panel(x, y, w, h, R.panel == "menu" and (R.manifest.title or "") or R.say_text(R.panel))
    for i, e in ipairs(entries) do
        R.panel_button(e[1], x + 20, y + 46 + (i - 1) * (rowH + 8), w - 40, rowH, e[2], e[3], e[4])
    end
end

-- ── the pointer, drawn by the game where the platform shows none of its own ──
function R.draw_pointer(kind, x, y)
    local white, ink = { 255, 255, 255 }, { 0, 0, 0 }
    if kind == "item" and S.hand then
        R.draw_item(S.hand, x - 20, y - 20, 40)
        return
    end
    if kind == "go" or kind == "back" then
        local d = kind == "go" and -1 or 1
        local pts = { x, y + d * 14, x - 11, y - d * 2, x - 4, y - d * 2, x - 4, y - d * 14, x + 4, y - d * 14, x + 4, y - d * 2, x + 11, y - d * 2 }
        R.poly(pts, true, 1, white)
        R.poly(pts, false, 1, ink)
    elseif kind == "turn-left" or kind == "turn-right" then
        local d = kind == "turn-left" and -1 or 1
        local pts = { x + d * 14, y, x - d * 2, y - 11, x - d * 2, y - 4, x - d * 14, y - 4, x - d * 14, y + 4, x - d * 2, y + 4, x - d * 2, y + 11 }
        R.poly(pts, true, 1, white)
        R.poly(pts, false, 1, ink)
    elseif kind == "look" or kind == "zoom" then
        R.ellipse(x - 3, y - 3, 9, 9, false, 3, white)
        R.ellipse(x - 3, y - 3, 10, 10, false, 1, ink)
        R.line(x + 4, y + 4, x + 12, y + 12, 4, white)
        if kind == "zoom" then
            R.line(x - 7, y - 3, x + 1, y - 3, 2, white)
            R.line(x - 3, y - 7, x - 3, y + 1, 2, white)
        end
    elseif kind == "talk" then
        R.ellipse(x, y - 4, 13, 9, true, 1, white)
        R.ellipse(x, y - 4, 13, 9, false, 1, ink)
        R.poly({ x - 6, y + 3, x - 10, y + 12, x + 1, y + 4 }, true, 1, white)
        R.ellipse(x - 5, y - 4, 1.5, 1.5, true, 1, ink)
        R.ellipse(x, y - 4, 1.5, 1.5, true, 1, ink)
        R.ellipse(x + 5, y - 4, 1.5, 1.5, true, 1, ink)
    elseif kind == "take" or kind == "use" then
        R.ellipse(x, y + 3, 8, 7, true, 1, white)
        R.fill(x - 7, y - 10, 4, 12, white)
        R.fill(x - 2, y - 13, 4, 14, white)
        R.fill(x + 3, y - 11, 4, 12, white)
        R.ellipse(x, y + 3, 8, 7, false, 1, ink)
        if kind == "take" then R.line(x - 9, y + 12, x + 9, y + 12, 2, ink) end
    else
        local pts = { x, y, x, y + 17, x + 4, y + 13, x + 8, y + 20, x + 11, y + 19, x + 7, y + 12, x + 12, y + 12 }
        R.poly(pts, true, 1, white)
        R.poly(pts, false, 1, ink)
    end
end

-- ── a new game ──────────────────────────────────────────────────────────────
-- (With difficulty levels declared, the player chooses one first; the game begins once chosen.)
function R.new_game()
    S = R.fresh_state()
    R.talk, R.puzzle, R.captions, R.caption, R.panel, R.ending, R.pending = nil, nil, {}, nil, nil, nil, nil
    R.checkpoint, R.music_now = nil, nil
    host.stop()
    if R.level_choice_needed() then
        R.choosing = true
        return
    end
    R.begin_game()
end
function R.begin_game()
    R.choosing = nil
    local start = R.manifest.start
    if type(start) == "table" then R.enter(start[1], start[2]) else R.enter(start) end
    for _, f in ipairs(R.D.starts) do R.run(f) end
    R.apply_pending()
    if R.manifest.checkpoint_at_start ~= false then neo.checkpoint("start") end
end

-- ── each frame ──────────────────────────────────────────────────────────────
function neo_start()
    local main = R.manifest.main or "main.lua"
    local code = host.read(main)
    if not code then error("the game's main script " .. main .. " is missing") end
    local f, why = loadstring(code, "@" .. main)
    if not f then error(why) end
    local ok, failed = pcall(f)
    if not ok then
        R.log("script error: " .. tostring(failed))
        R.error_text, R.error_left = tostring(failed), 60000
    end
    R.input = { x = -1, y = -1, keys = {}, typed = "" }
    R.load_options()
    R.new_game()
end

-- ── keys ────────────────────────────────────────────────────────────────────
-- R.keys_held: the keys down now (code to true), from the host's report (none from a host that reports presses
-- only). A key pressed again while held is the system's repeat (R.key_repeat). Keys pressed and text typed while a
-- puzzle has opened but not yet been drawn wait for the frame it is first drawn in, so that its parts take them.
R.keys_held, R.keys_repeated = {}, {}
local KEY_CODES = { left = 37, up = 38, right = 39, down = 40, space = 32, enter = 13, back = 8, tab = 9, escape = 27 }

-- A key's code from its name (left, up, right, down, space, enter, back, tab, escape), its code as text or a number,
-- or one character.
function R.key_code(name)
    if type(name) == "number" then return name end
    name = tostring(name)
    if KEY_CODES[name] then return KEY_CODES[name] end
    if tonumber(name) then return tonumber(name) end
    if #name == 1 then return name:upper():byte() end
    return nil
end

function R.key_held(code) return R.keys_held[code] == true end
function R.key_repeat(code) return R.keys_repeated[code] == true end

-- Whether a key acts this frame for one user of it (`store` keeps, under `tag`, the clock of its last act): as it is
-- pressed (not more often than `repeat_ms`), and with `hold_ms` over 0, again every `hold_ms` while it is held, the
-- system's repeats then left out.
function R.key_fires(store, tag, code, clock, hold_ms, repeat_ms)
    hold_ms, repeat_ms = hold_ms or 0, repeat_ms or 0
    local last = store[tag]
    local pressed = false
    for _, k in ipairs((R.input or {}).keys or {}) do if k == code then pressed = true end end
    if pressed and not (hold_ms > 0 and R.key_repeat(code)) then
        if last == nil or repeat_ms == 0 or clock - last >= repeat_ms then
            store[tag] = clock
            return true
        end
        return false
    end
    if hold_ms > 0 and last ~= nil and R.key_held(code) and clock - last >= hold_ms then
        store[tag] = clock
        return true
    end
    return false
end

local carried
local function take_keys(input)
    local held, rep = {}, {}
    for _, k in ipairs(input.held or {}) do held[k] = true end
    for _, k in ipairs(input.repeats or {}) do rep[k] = true end
    R.keys_held, R.keys_repeated = held, rep
    input.keys = input.keys or {}
    input.typed = input.typed or ""
    if carried then
        local keys = {}
        for _, k in ipairs(carried.keys) do keys[#keys + 1] = k end
        for _, k in ipairs(input.keys) do keys[#keys + 1] = k end
        input.keys, input.typed = keys, carried.typed .. input.typed
        carried = nil
    end
    if R.puzzle and not R.puzzle.shown and (#input.keys > 0 or input.typed ~= "") then
        carried = { keys = input.keys, typed = input.typed }
        input.keys, input.typed = {}, ""
    end
end

function neo_frame(input)
    R.input = input
    take_keys(input)
    if R.choosing then return R.choosing_frame(input) end
    local ms = input.ms or 0
    local paused = R.panel ~= nil or R.ending ~= nil
    if not paused then
        if not R.talk then S.playtime = (S.playtime or 0) + ms end
        R.advance_captions(ms)
        R.update_puzzle_pointer(input)
        R.advance_puzzle(ms)
        R.advance_timers(ms)
        R.advance_countdown(ms)
        R.advance_layers(ms)
        if not R.talk then R.advance_clock(ms) end
    end

    R.targets, R.focus_list = {}, {}
    R.layer_moves = {}
    local a = R.area
    host.clip(a.x, a.y, a.w, a.h)
    if not R.puzzle then R.draw_scene() end
    R.draw_puzzle()
    if R.puzzle then R.puzzle.shown = true end
    R.draw_talk()
    if R.caption or R.talk then
        R.target({ key = "caption", x = a.x, y = a.y, w = a.w, h = a.h, pointer = "arrow", act = function() R.skip_caption() end })
    end
    R.draw_caption()
    R.draw_replies()
    R.draw_countdown()
    host.clip()
    R.draw_bar()
    if R.panel == "journal" then R.draw_journal() elseif R.panel then R.draw_menu() end
    if not R.panel then R.draw_ending() end
    if R.error_text then
        R.ui.notice(4, 4, R.W - 8, 44, R.error_text, "danger")
        R.error_left = (R.error_left or 0) - ms
        if R.error_left <= 0 then R.error_text = nil end
    end

    -- (What the pointer is over: its label over a picture scene, and the pointer's shape.)
    local over = R.target_at(input.x, input.y)
    R.hovered_key = over and over.key or nil
    if over and over.label and (over.place or over.item) and not R.panel then
        local _, widest = R.measure(over.label, 400, 14, true)
        local w = math.floor((widest or 60) + 16)
        local lx = math.max(4, math.min(R.W - w - 4, input.x - math.floor(w / 2)))
        local ly = over.item and (R.bar.y - 26) or math.max(a.y + 4, input.y - 40)
        if over.item or (R.current_view and R.current_view.picture and not R.puzzle) then
            R.ui.label(over.label, lx, ly, w, 22, false, 14)
        end
    end
    if input.pointer and input.x >= 0 then
        local kind = (over and over.pointer) or "arrow"
        if S.hand and not R.panel and not R.ending and not (over and over.key and over.key:sub(1, 5) == "item:") then kind = "item" end
        R.draw_pointer(kind, input.x, input.y)
    end

    -- (The click goes to the topmost target under the pointer, unless a puzzle closed while it was held.)
    if not input.down and not input.released then R.release_taken = nil end
    if input.released and R.release_taken then
        R.release_taken = nil
    elseif input.released then
        local t = R.target_at(input.x, input.y)
        if t and t.act then R.run(t.act) end
    elseif input.right_released then
        local t = R.target_at(input.x, input.y)
        if R.caption then
            R.skip_caption()
        elseif t and t.right then
            R.run(t.right)
        elseif S.hand then
            S.hand = nil
        elseif R.panel then
            R.panel = nil
        end
    end
    local taken = R.focus_keys(input)
    for _, key in ipairs(input.keys or {}) do
        if taken[key] then
        elseif key == 27 then
            if R.panel then R.panel = nil elseif not R.ending then R.panel = "menu" end
        elseif (key == 32 or key == 13) and R.caption then
            R.skip_caption()
        end
    end
    R.apply_pending()
end

-- A frame while the player chooses the level of a new game: the choice alone.
function R.choosing_frame(input)
    R.targets, R.focus_list = {}, {}
    R.draw_level_choice()
    local over = R.target_at(input.x, input.y)
    R.hovered_key = over and over.key or nil
    if input.pointer and input.x >= 0 then R.draw_pointer((over and over.pointer) or "arrow", input.x, input.y) end
    if input.released then
        local t = R.target_at(input.x, input.y)
        if t and t.act then R.run(t.act) end
    end
    R.focus_keys(input)
    R.apply_pending()
end

-- The keyboard in a panel, an ending, the level choice or a conversation's replies: Tab, Down or Right moves the
-- focus to the next control drawn this frame, Up or Left to the one before, and Enter or Space presses the one in
-- focus. Gives the keys it took, so that they do nothing else.
function R.focus_keys(input)
    local taken = {}
    local live = R.panel or R.ending or R.choosing or (R.talk and R.talk.phase == "replies" and not R.caption)
    if not live or #R.focus_list == 0 then
        R.focus_key = nil
        return taken
    end
    local at
    for i, f in ipairs(R.focus_list) do if f.key == R.focus_key then at = i end end
    for _, key in ipairs(input.keys or {}) do
        local step = (key == 9 or key == 40 or key == 39) and 1 or ((key == 38 or key == 37) and -1 or nil)
        if step then
            if at then at = (at - 1 + step) % #R.focus_list + 1 else at = step > 0 and 1 or #R.focus_list end
            R.focus_key = R.focus_list[at].key
            taken[key] = true
        elseif (key == 13 or key == 32) and at then
            taken[key] = true
            local f = R.focus_list[at]
            R.run(f.act)
        end
    end
    return taken
end
