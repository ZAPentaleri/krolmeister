-- Part of the Krolmeister Project (2019-2026).
-- ── the countdown and hints (a puzzle room's mode) ──────────────────────────
-- neo.countdown.start{ ms = 900000, on_end = "handler" }: shown at the top of the scene; when it runs out the handler
-- named is called (with none, the game is lost: neo.lose). It stops while a menu or panel is open.
neo.countdown = {}
-- With play = true it stops during conversations too. With the player's no_timers option on, a countdown neither
-- runs nor shows. `show` says how it shows: as minutes and seconds (true, the default), as a bar that empties ("bar":
-- no number), or not at all (false); with the player's countdown_number option on, it shows as minutes and seconds.
function neo.countdown.start(opts)
    opts = opts or {}
    local ms = opts.ms or 600000
    local show = opts.show
    if show == nil then show = true end
    S.countdown = { left = ms, total = ms, on_end = opts.on_end, play = opts.play, show = show }
end
function neo.countdown.stop() S.countdown = nil end
function neo.countdown.left() return S.countdown and S.countdown.left or nil end
function neo.countdown.add(ms) if S.countdown then S.countdown.left = math.max(0, S.countdown.left + ms) end end

function R.advance_countdown(ms)
    local c = S.countdown
    if not c or neo.relaxed() or (c.play and R.talk) then return end
    c.left = c.left - ms
    if c.left <= 0 then
        S.countdown = nil
        if c.on_end then R.handle(c.on_end) else neo.lose(R.say_text("time_up")) end
    end
end

-- Whether the countdown shows just now.
function R.countdown_shown()
    local c = S.countdown
    return c ~= nil and (c.show ~= false or neo.option("countdown_number") == true) and not neo.relaxed()
end
-- The countdown's box: at the top middle of the scene's part; while a puzzle is open, at its top right corner, out
-- of the way of the puzzle's title.
R.countdown_w, R.countdown_h = 110, 34
function R.countdown_box()
    local a, w = R.area, R.countdown_w
    if R.puzzle then return a.x + a.w - w - 10, a.y + 6, w, R.countdown_h end
    return a.x + math.floor((a.w - w) / 2), a.y + 6, w, R.countdown_h
end
function R.draw_countdown()
    if not R.countdown_shown() then return end
    local c = S.countdown
    local secs = math.max(0, math.ceil(c.left / 1000))
    local x, y, w, h = R.countdown_box()
    local T = R.theme
    R.ui.veil(x, y, w, h)
    if c.show == "bar" and not neo.option("countdown_number") then
        local share = math.max(0, math.min(1, c.left / math.max(1, c.total or c.left)))
        R.ui.box(x + 8, y + 12, w - 16, 10, 3, R.color(T.veil_text, 60))
        R.ui.box(x + 8, y + 12, math.floor((w - 16) * share), 10, 3, share > 0.2 and T.veil_text or T.danger)
        return
    end
    local text = string.format("%d:%02d", math.floor(secs / 60), secs % 60)
    R.text(text, x, y, w, h, T.text_display - 2, secs <= 60 and T.danger or T.veil_text, 0, 0, true, false)
end

-- Hints: neo.hints{ { when = function() ... end, text = "..." }, ... }, the first whose `when` holds (or that has
-- none) given when the Hint button is pressed. The button shows while a countdown runs, or always with the
-- manifest's "hints": true. With "hint_cost_ms", each hint takes that much off the countdown.
function neo.hints(list) R.D.hints = list or {} end
-- A hint may come in steps ({ id = "safe", when = ..., steps = { "a nudge", "more", "the answer" } }): each press gives
-- the next step of the first hint that holds, the last again once all are given. A puzzle open with its own `hints`
-- (a list of steps) gives those first.
function R.hint_list()
    local p = R.puzzle
    if p and type(p.def.hints) == "table" and #p.def.hints > 0 then
        return { { id = "puzzle:" .. (p.def.id or p.kind), steps = p.def.hints } }
    end
    return R.D.hints
end
function neo.hint()
    S.hint_steps = S.hint_steps or {}
    for i, h in ipairs(R.hint_list()) do
        if not h.when or R.value(h.when) then
            S.hints_used = (S.hints_used or 0) + 1
            local cost = R.manifest.hint_cost_ms
            if cost and S.countdown and not neo.relaxed() then neo.countdown.add(-cost) end
            local text = h.text
            if type(h.steps) == "table" and #h.steps > 0 then
                local id = h.id or ("hint" .. i)
                local n = math.min((S.hint_steps[id] or 0) + 1, #h.steps)
                S.hint_steps[id] = n
                text = h.steps[n]
            end
            text = R.value(text)
            neo.say(R.manifest.hint_voice or "narrator", text)
            return text
        end
    end
    neo.say(R.manifest.hint_voice or "narrator", R.say_text("no_hint"))
    return nil
end
-- Starts a stepped hint over at its first step (or every hint, with no id); the count of hints given stays.
function neo.hints_reset(id)
    if id == nil then S.hint_steps = {} elseif S.hint_steps then S.hint_steps[id] = nil end
end
-- How many hints were given; with an id, how many steps of that hint.
function neo.hints_used(id)
    if id then return (S.hint_steps or {})[id] or 0 end
    return S.hints_used or 0
end
function R.hints_shown()
    if R.puzzle and type(R.puzzle.def.hints) == "table" and #R.puzzle.def.hints > 0 then return true end
    return #R.D.hints > 0 and (S.countdown ~= nil or R.manifest.hints == true)
end

-- ── the player's options, kept apart from saved games (in "options"; the options themselves: part 11) ──
R.options = {}
function R.load_options()
    local o = R.unserialize(host.save_read("options"))
    R.options = type(o) == "table" and o or {}
end
function R.set_option(name, value)
    R.options[name] = value
    host.save_write("options", R.serialize(R.options))
    R.log("option: " .. name .. " = " .. tostring(value))
end

-- ── checkpoints, losing and winning ─────────────────────────────────────────
R.ending = nil
-- Keeps the game as it is now, to try again from if it is lost.
function neo.checkpoint(name)
    S.checkpoint_name = name
    local text = R.serialize(S)
    R.checkpoint = text
    host.save_write("checkpoint", text)
    R.log("checkpoint: " .. tostring(name or ""))
end
function neo.lose(text)
    R.talk, R.puzzle, R.captions, R.caption = nil, nil, {}, nil
    host.stop(1)
    R.ending = { kind = "lose", text = text or "" }
    R.log("lost: " .. tostring(text or ""))
end
function neo.win(text)
    R.talk, R.puzzle, R.captions, R.caption = nil, nil, {}, nil
    S.won = true
    R.ending = { kind = "win", text = text or "" }
    R.log("won: " .. tostring(text or ""))
end

function R.restore(state)
    if type(state) ~= "table" then return false end
    S = state
    R.talk, R.puzzle, R.captions, R.caption, R.panel, R.ending, R.pending = nil, nil, {}, nil, nil, nil, nil
    host.stop()
    R.music_now = nil
    local def = R.scene_def()
    if def and def.music then neo.music(def.music) end
    R.log("scene: " .. tostring(S.scene) .. (S.facing and (" (" .. S.facing .. ")") or ""))
    return true
end

-- (Trying again keeps neo.keep as it is now: what the game remembers across tries.)
function R.try_again()
    local text = R.checkpoint or host.save_read("checkpoint")
    local keep = S.keep
    if R.restore(R.unserialize(text)) then S.keep = keep or {} else R.new_game() end
end

function R.draw_ending()
    local e = R.ending
    if not e then return end
    local T = R.theme
    R.blocker("ending")
    R.fill(0, 0, R.W, R.H, R.color(T.scrim, math.min(255, math.floor(T.scrim[4] * 1.3))))
    local w, h = math.min(480, R.W - 40), 220
    local x, y = math.floor((R.W - w) / 2), math.floor((R.H - h) / 2)
    R.ui.panel(x, y, w, h)
    R.text(e.kind == "win" and R.say_text("the_end") or R.say_text("lost"), x, y + 16, w, 34, T.text_display, e.kind == "win" and T.mark or T.danger, 0, -1, true, false)
    R.text(e.text, x + 24, y + 60, w - 48, 90, T.text_body, T.text, 0, -1, false, true)
    if e.kind == "lose" then
        R.panel_button("ending:try_again", x + 24, y + h - 50, 150, 34, R.say_text("try_again"), function() R.try_again() end)
    else
        R.panel_button("ending:play_again", x + 24, y + h - 50, 150, 34, R.say_text("play_again"), function() R.new_game() end)
    end
    R.panel_button("ending:load", x + math.floor(w / 2) - 60, y + h - 50, 120, 34, R.say_text("load"), function()
        R.panel, R.slot_cache = "load", nil
    end)
    R.panel_button("ending:quit", x + w - 124, y + h - 50, 100, 34, R.say_text("quit"), function() host.quit() end)
end

-- ── saves ───────────────────────────────────────────────────────────────────
-- A save is the state written out, with a line about it (where and when) for the menu and the game's version (a
-- save of another version is carried over or refused as it loads: R.upgrade_saved, part 52). Three slots.
R.slots = 3
function neo.save(slot)
    slot = tostring(slot or 1)
    local def = R.scene_def()
    local about = (def and (def.title or def.id) or "") .. (R.manifest.clock and (" - " .. neo.clock.text()) or "")
    S.version = R.manifest.version
    local text = R.serialize({ api = neo.api, game = R.manifest.id, version = R.manifest.version, about = about, state = S })
    local ok = host.save_write("slot" .. slot, text)
    R.log((ok and "saved: slot " or "could not save: slot ") .. slot)
    return ok
end
function neo.load(slot)
    slot = tostring(slot or 1)
    local saved = R.unserialize(host.save_read("slot" .. slot))
    if type(saved) ~= "table" or type(saved.state) ~= "table" then return false end
    local state, why = saved.state, nil
    if R.upgrade_saved then state, why = R.upgrade_saved(saved) end
    if not state then
        R.refuse_save(slot, why)
        return false
    end
    R.restore(state)
    -- (A game loaded is where trying again goes back to, until the next checkpoint.)
    R.checkpoint = R.serialize(state)
    R.log("loaded: slot " .. slot)
    return true
end
function R.slot_about(slot)
    local saved = R.unserialize(host.save_read("slot" .. slot))
    if type(saved) ~= "table" then return nil end
    local note = R.saved_note and R.saved_note(saved)
    return (saved.about or "?") .. (note and (" (" .. note .. ")") or "")
end
